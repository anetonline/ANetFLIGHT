#!/usr/bin/env python3
"""ANetFLIGHT soundtrack: three original pieces, written as notation here and
turned into Standard MIDI Files (format 1) embedded in src/music_data.c.
SyncTERM 2.0 plays them through its MIDI synth, looping each track.

    python3 tools/make_music.py          (rewrites src/music_data.c)
    python3 tools/make_music.py --mid D  (also writes the .mid files to D, to listen)

Notation: "D5/2" = note D octave 5 for 2 eighths; "r/2" a rest; chords are
lists. Octave 4 starts at middle C (MIDI 60).  Every bar is checked to add up
to eight eighths."""
import sys, os


PPQ = 96
EIGHTH = PPQ // 2
NOTES = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}


def pitch(n):
    base = NOTES[n[0]]
    i = 1
    while n[i] in '#b':
        base += 1 if n[i] == '#' else -1
        i += 1
    return 12 * (int(n[i:]) + 1) + base


def parse(seq):
    """'D5/2 E5/1 r/1 [D4,F#4,A4]/8' -> [(pitches, eighths)]"""
    out = []
    for tok in seq.split():
        what, dur = tok.split('/')
        if what == 'r':
            out.append(([], float(dur)))
        elif what.startswith('['):
            out.append(([pitch(p) for p in what[1:-1].split(',')], float(dur)))
        else:
            out.append(([pitch(what)], float(dur)))
    return out


def vlq(v):
    b = [v & 0x7F]
    v >>= 7
    while v:
        b.insert(0, (v & 0x7F) | 0x80)
        v >>= 7
    return bytes(b)


def track(events):
    """events: (tick, priority, bytes) -> MTrk chunk"""
    events.sort(key=lambda e: (e[0], e[1]))
    data, now = b'', 0
    for t, _, ev in events:
        data += vlq(t - now) + ev
        now = t
    data += vlq(0) + b'\xff\x2f\x00'
    return b'MTrk' + len(data).to_bytes(4, 'big') + data


def voice(seq, ch, program, vel, gate=0.9, repeat=1):
    ev = [(0, 0, bytes([0xC0 | ch, program]))]
    t = 0
    for _ in range(repeat):
        for ps, d in parse(seq):
            length = int(d * EIGHTH)
            for p in ps:
                ev.append((t, 2, bytes([0x90 | ch, p, vel])))
                ev.append((t + max(1, int(length * gate)), 1, bytes([0x80 | ch, p, 0])))
            t += length
    return ev, t


def drums(pattern, bars, vel=90):
    """pattern: {note: 'x...x...'} one char per sixteenth, 16 per bar"""
    ev, s = [], PPQ // 4
    for bar in range(bars):
        for note, pat in pattern.items():
            for i, c in enumerate(pat):
                if c in 'xX':
                    t = (bar * 16 + i) * s
                    v = vel if c == 'x' else min(127, vel + 25)
                    ev.append((t, 2, bytes([0x99, note, v])))
                    ev.append((t + s // 2, 1, bytes([0x89, note, 0])))
    return ev


def song(bpm, parts, length):
    tempo = int(60_000_000 / bpm)
    head = [(0, 0, b'\xff\x51\x03' + tempo.to_bytes(3, 'big')), (0, 0, b'\xff\x58\x04\x04\x02\x18\x08')]
    chunks = [track(head)] + [track(p) for p in parts]
    # a silent marker at the very end so every loop is exactly `length` long
    chunks.append(track([(length, 0, b'\xff\x06\x03end')]))
    return b'MThd' + (6).to_bytes(4, 'big') + (1).to_bytes(2, 'big') + len(chunks).to_bytes(2, 'big') + PPQ.to_bytes(2, 'big') + b''.join(chunks)


def arps(chords, pattern):
    """each chord (list of note names) spread as eighths by index pattern"""
    out = []
    for ch in chords:
        for i in pattern:
            out.append(ch[i] + '/1')
    return ' '.join(out)



def bars(seq, n):
    """check a line adds up to n bars of 8 eighths"""
    total = sum(d for _, d in parse(seq))
    if abs(total - n * 8) > 1e-6: sys.exit('a part is %g eighths long, not %d' % (total, n * 8))
    return seq


def chord_line(chords, pattern):
    """a chord per bar, played in the rhythm `pattern` ('x/1 x/1 r/1 ...')"""
    out = []
    for c in chords:
        out.append(' '.join(('[%s]/%s' % (c, d)) if w == 'x' else 'r/%s' % d for w, d in (t.split('/') for t in pattern.split())))
    return ' '.join(out)


def bassline(roots, pattern):
    """per bar: each step is 'r' (root), 'o' (octave up), 'f' (fifth) or '-' (rest), an eighth each"""
    up = lambda n, k: n[:-1] + str(int(n[-1]) + k)
    fifth = {'C': 'G', 'D': 'A', 'E': 'B', 'F': 'C', 'G': 'D', 'A': 'E', 'B': 'F#'}
    out = []
    for r in roots:
        name = r[:-1]; octv = int(r[-1])
        f = fifth[name[0]] + ('b' if name.endswith('b') and name[0] != 'B' else '')
        if name == 'Bb': f = 'F'
        if name == 'B': f = 'F#'
        fo = octv + (1 if 'CDEFGAB'.index(f[0]) < 'CDEFGAB'.index(name[0]) else 0)
        for s in pattern:
            out.append({'r': r + '/1', 'o': up(r, 1) + '/1', 'f': '%s%d/1' % (f, fo), '-': 'r/1'}[s])
    return ' '.join(out)


# ---------------------------------------------------------------- title
# "Saltwind" -- D major, 96 bpm, 16 bars.  A flute over piano arpeggios,
# strings, a round bass and soft drums: the coast on a clear morning.
TI_CH = {'D': ['D3', 'A3', 'D4', 'F#4', 'A4'], 'A': ['A2', 'E3', 'A3', 'C#4', 'E4'], 'Bm': ['B2', 'F#3', 'B3', 'D4', 'F#4'],
         'G': ['G2', 'D3', 'G3', 'B3', 'D4']}
TI_PROG = ['D', 'A', 'Bm', 'G', 'D', 'A', 'G', 'A', 'Bm', 'G', 'D', 'A', 'G', 'A', 'D', 'D']
TI_MEL = bars('F#5/2 A5/2 D6/3 C#6/1 ' 'B5/2 A5/2 E5/4 '      'F#5/2 B5/2 D6/2 F#6/2 ' 'E6/3 D6/1 B5/4 '
              'A5/2 D6/2 F#6/3 E6/1 '  'C#6/2 A5/2 E6/4 '     'D6/2 B5/2 G5/2 B5/2 '   'A5/6 r/2 '
              'B5/2 D6/2 F#6/3 E6/1 '  'D6/2 B5/2 G5/4 '      'A5/2 D6/2 F#6/2 A6/2 '  'G6/3 F#6/1 E6/4 '
              'D6/2 E6/2 B5/2 G5/2 '   'A5/2 C#6/2 E6/4 '     'F#6/3 E6/1 D6/2 A5/2 '  'D6/6 r/2 ', 16)


def title():
    chords = [TI_CH[c] for c in TI_PROG]
    arp = bars(arps(chords, [0, 2, 3, 4, 3, 2, 1, 2]), 16)
    pad = bars(' '.join('[%s]/8' % ','.join(c[1:4]) for c in chords), 16)
    bass = bars(bassline([c[0][:-1] + str(int(c[0][-1]) - 1) for c in chords], 'r-r-o-f-'), 16)
    beat = {36: 'x.......x.......', 38: '....x.......x...', 42: 'x.x.x.x.x.x.x.x.'}
    parts = [voice(TI_MEL, 0, 73, 84, 0.9)[0], voice(arp, 1, 0, 58, 0.95)[0], voice(pad, 2, 48, 48, 1.0)[0],
             voice(bass, 3, 32, 80, 0.8)[0], drums(beat, 16, 52)]
    return song(96, parts, 16 * 8 * EIGHTH)


# ---------------------------------------------------------------- cruise
# "Over the Bay" -- F major, 84 bpm, 16 bars.  Vibraphone over electric
# piano and a warm pad, a fretless bass, no drums: it sits under the engine.
CR_CH = {'F': ['F2', 'C3', 'F3', 'A3', 'C4'], 'C': ['C3', 'G3', 'C4', 'E4', 'G4'], 'Dm': ['D3', 'A3', 'D4', 'F4', 'A4'],
         'Bb': ['Bb2', 'F3', 'Bb3', 'D4', 'F4']}
CR_PROG = ['F', 'C', 'Dm', 'Bb', 'F', 'C', 'Bb', 'C', 'Dm', 'Bb', 'F', 'C', 'Bb', 'C', 'F', 'F']
CR_MEL = bars('A5/4 C6/4 '             'G5/4 E5/4 '            'F5/2 A5/2 D6/4 '        'C6/2 Bb5/2 F5/4 '
              'A5/3 C6/1 F6/4 '        'E6/2 D6/2 C6/4 '       'D6/2 C6/2 Bb5/2 F5/2 '  'G5/6 r/2 '
              'F5/2 A5/2 D6/2 F6/2 '   'E6/3 D6/1 Bb5/4 '      'C6/2 F6/2 A6/4 '        'G6/3 F6/1 E6/4 '
              'D6/2 F6/2 Bb5/2 D6/2 '  'C6/2 E6/2 G5/4 '       'A5/4 C6/4 '             'F5/6 r/2 ', 16)


def cruise():
    chords = [CR_CH[c] for c in CR_PROG]
    arp = bars(arps(chords, [0, 2, 4, 3, 1, 3, 2, 4]), 16)
    pad = bars(' '.join('[%s]/8' % ','.join(c[2:5]) for c in chords), 16)
    bass = bars(bassline([c[0][:-1] + str(int(c[0][-1]) - 1) for c in chords], 'r---f---'), 16)
    parts = [voice(CR_MEL, 0, 11, 70, 0.95)[0], voice(arp, 1, 4, 50, 0.9)[0], voice(pad, 2, 89, 44, 1.0)[0],
             voice(bass, 3, 35, 70, 0.95)[0]]
    return song(84, parts, 16 * 8 * EIGHTH)


# ---------------------------------------------------------------- results
# "Wheels Down" -- C major, 120 bpm, 8 bars.  Brass, strings, bass, drums.
WD_CH = ['C3,E3,G3', 'G2,B2,D3', 'A2,C3,E3', 'F2,A2,C3', 'C3,E3,G3', 'G2,B2,D3', 'F2,A2,C3', 'G2,B2,D3']
WD_MEL = bars('E5/2 G5/2 C6/3 B5/1 '  'D6/2 B5/2 G5/4 '  'A5/2 C6/2 E6/2 A5/2 '  'G5/3 F5/1 C5/4 '
              'E5/2 G5/2 C6/3 B5/1 '  'A5/2 G5/2 D5/4 '  'F5/2 A5/2 C6/2 A5/2 '  'G5/2 D5/1 E5/1 F5/2 G5/2 ', 8)


def results():
    strings = bars(' '.join('[%s]/8' % ','.join(n[:-1] + str(int(n[-1]) + 1) for n in c.split(',')) for c in WD_CH), 8)
    bass = bars(bassline([c.split(',')[0][:-1] + str(int(c.split(',')[0][-1]) - 1) for c in WD_CH], 'r-r-r-of'), 8)
    beat = {36: 'x.......x.......', 38: '....x.......x...', 42: 'x.x.x.x.x.x.x.x.'}
    parts = [voice(WD_MEL, 0, 61, 86, 0.9)[0], voice(strings, 1, 48, 54, 1.0)[0],
             voice(bass, 2, 33, 82, 0.7)[0], drums(beat, 8, 70)]
    return song(120, parts, 8 * 8 * EIGHTH)


def main():
    import hashlib
    # (symbol, name, data, length in ms: bars * 4 beats at the tempo)
    songs = [('MUSIC_TITLE', 'title', title(), 16 * 4 * 60000 // 96), ('MUSIC_CRUISE', 'cruise', cruise(), 16 * 4 * 60000 // 84),
             ('MUSIC_RESULTS', 'results', results(), 8 * 4 * 60000 // 120)]
    # the name carries a hash of the notes: SyncTERM keeps the file in its
    # cache for the BBS, and a changed tune must not be mistaken for the old one
    songs = [(sym, 'anflight-%s-%s.mid' % (n, hashlib.sha256(d).hexdigest()[:8]), d, ms) for sym, n, d, ms in songs]
    here = os.path.dirname(os.path.abspath(__file__))
    out = ['/* Generated by tools/make_music.py -- do not edit.  Original compositions',
           ' * for ANetFLIGHT (Standard MIDI Files, format 1). */', '#include "music.h"', '']
    for sym, name, data, ms in songs:
        out.append('static const unsigned char %s[%d] = {' % (sym, len(data)))
        for i in range(0, len(data), 16):
            out.append('    ' + ','.join('0x%02x' % b for b in data[i:i + 16]) + ',')
        out.append('};')
    out.append('')
    out.append('static const MusicTrack TRACKS[] = {')
    for sym, name, data, ms in songs:
        out.append('    { "%s", %s, sizeof %s, %d },' % (name, sym, sym, ms))
    out.append('};')
    out.append('')
    out.append('const MusicTrack *music_track(int track)')
    out.append('{')
    out.append('    if (track < 1 || track > (int)(sizeof TRACKS / sizeof TRACKS[0])) return 0;')
    out.append('    return &TRACKS[track - 1];')
    out.append('}')
    with open(os.path.join(here, '..', 'src', 'music_data.c'), 'w') as f:
        f.write('\n'.join(out) + '\n')
    if '--mid' in sys.argv:
        d = sys.argv[sys.argv.index('--mid') + 1]
        os.makedirs(d, exist_ok=True)
        for sym, name, data, ms in songs:
            open(os.path.join(d, name), 'wb').write(data)
    for sym, name, data, ms in songs:
        print(name, len(data), 'bytes', ms, 'ms')


if __name__ == '__main__':
    main()
