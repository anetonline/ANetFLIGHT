#!/usr/bin/env python3
"""ANetFLIGHT -- the sound effects, made from scratch (no recordings).

Writes src/sfx.h and src/sfx_data.c: every sound as FLAC (for SyncTERMs whose
libsndfile has it) and as 16-bit WAV, mono 22050 Hz.  SyncTERM resamples to
its own 44.1 kHz stereo when it loads them.  Loops are built in the
frequency domain over exactly their own length, so they wrap without a click.

Needs numpy and ffmpeg (for FLAC).

    python3 tools/make_sfx.py [--wav DIR]     (DIR: also write the files out to listen to)
"""
import hashlib, io, os, subprocess, sys, tempfile, wave
import numpy as np

RATE = 22050
rng = np.random.default_rng(20261223)


# ---------------------------------------------------------------- helpers
def secs(n): return int(round(n * RATE))
def t_axis(n): return np.arange(n) / RATE

def noise(n): return rng.standard_normal(n)

def band(x, lo, hi, slope=0.0):
    """circular band-pass through the FFT: the result wraps seamlessly"""
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / RATE)
    g = ((f >= lo) & (f <= hi)).astype(float)
    # soft edges over a third of an octave
    for edge, up in ((lo, True), (hi, False)):
        if edge <= 0: continue
        r = f / edge
        w = (r > 0.79) & (r < 1.26)
        g[w] = np.clip((np.log2(r[w]) + 1 / 3) * 1.5, 0, 1) if up else np.clip((1 / 3 - np.log2(r[w])) * 1.5, 0, 1)
    if slope:                      # dB per octave above lo (negative: darker)
        with np.errstate(divide='ignore'):
            g *= np.where(f > max(lo, 1), (f / max(lo, 1)) ** (slope / 6.02), 1)
    return np.fft.irfft(X * g, len(x))

def env(n, a, d, sustain=1.0, r=None):
    """attack, decay to sustain, then a release over the last r seconds"""
    e = np.full(n, float(sustain))
    na, nd = secs(a), secs(d)
    e[:na] = np.linspace(0, 1, na, endpoint=False) if na else e[:0]
    if nd: e[na:na + nd] = np.linspace(1, sustain, min(nd, n - na), endpoint=False)[:max(0, min(nd, n - na))]
    if r:
        nr = min(secs(r), n)
        e[n - nr:] *= np.linspace(1, 0, nr)
    return e

def decay(n, tau): return np.exp(-t_axis(n) / tau)

def norm(x, peak=0.89):
    m = np.max(np.abs(x))
    return x * (peak / m) if m > 0 else x

def tone(freq, n, phase=0.0):
    """freq may be an array (a sweep)"""
    f = np.broadcast_to(np.asarray(freq, float), (n,))
    return np.sin(2 * np.pi * np.cumsum(f) / RATE + phase)


# ---------------------------------------------------------------- loops
ENGINE_N = 8
def engine(k):
    """a flat-four at idle (k 0) .. full power (k 7), with its propeller.
    Four firings in two turns of the crank, each cylinder a little
    different; the loop is a whole number of those cycles."""
    rpm = 700 + k * (2700 - 700) / (ENGINE_N - 1)
    fire = rpm / 60 * 2                      # firings a second; a two-blade prop passes at the same rate
    cyc = 2 / fire                           # one cycle of the four cylinders
    ncyc = max(4, int(round(0.62 / cyc)))
    n = int(round(ncyc * cyc * RATE))
    t = t_axis(n)
    per = n / (ncyc * 4)                     # samples per firing (fractional)
    out = np.zeros(n)
    amp = [1.0, 0.86, 0.95, 0.8]
    pulse_len = int(per * 1.6)
    # one exhaust pulse: a thump and a burst of dark noise
    for i in range(ncyc * 4):
        start = int(round(i * per))
        L = min(pulse_len, n - start) if start < n else 0
        if L <= 0: continue
        tt = np.arange(L) / RATE
        p = (np.sin(2 * np.pi * fire * 0.98 * tt) * np.exp(-tt * fire * 2.2)
             + 0.55 * rng.standard_normal(L) * np.exp(-tt * fire * 4.5))
        idx = (start + np.arange(L)) % n      # wraps round: the loop stays seamless
        out[idx] += p * amp[i % 4] * (0.9 + 0.2 * rng.random())
    out = band(out, 30, 1800, slope=-4)
    # the propeller: a buzz at the blade rate and its overtones, and air
    prop = sum(np.sin(2 * np.pi * fire * h * t + h) / h ** 1.3 for h in range(1, 7))
    air = band(noise(n), 150, 3000, slope=-5) * (0.6 + 0.4 * np.sin(2 * np.pi * fire * t) ** 2)
    mix = out * 1.0 + prop * (0.35 + 0.05 * k) + air * (0.10 + 0.06 * k)
    return norm(mix, 0.8)

def wind():
    n = secs(2.4)
    t = t_axis(n)
    x = band(noise(n), 120, 4000, slope=-6)
    gust = 0.75 + 0.25 * np.sin(2 * np.pi * t / 2.4) + 0.08 * np.sin(2 * np.pi * 3 * t / 2.4 + 1)
    whistle = band(noise(n), 900, 1300) * 0.25
    return norm((x + whistle) * gust, 0.75)

def rumble():
    """tires on a runway: a low roar and the joints in the concrete"""
    n = secs(1.2)
    x = band(noise(n), 25, 400, slope=-6)
    for i in range(6):                        # a joint every 0.2 s
        s = int(i * n / 6)
        L = secs(0.06)
        tt = np.arange(L) / RATE
        idx = (s + np.arange(L)) % n
        x[idx] += 2.2 * np.sin(2 * np.pi * 55 * tt) * np.exp(-tt * 60)
    return norm(x, 0.8)

def horn():
    """the stall warning: a reed horn, a whole number of periods long"""
    f = 470.0
    per = int(round(RATE / f))
    n = per * 60
    f = RATE / per
    t = t_axis(n)
    x = sum(np.sin(2 * np.pi * f * h * t) * (0.9 ** h) / h for h in range(1, 12))
    x += 0.15 * np.sign(np.sin(2 * np.pi * f * t))
    return norm(x, 0.7)


# ---------------------------------------------------------------- one-shots
def click():
    n = secs(0.03)
    return norm(band(noise(n), 2000, 7000) * decay(n, 0.004), 0.6)

def motor(length, f0, f1, clunk=False):
    n = secs(length)
    t = t_axis(n)
    f = np.linspace(f0, f1, n)
    whine = sum(tone(f * h, n, h) / h for h in range(1, 6))
    mech = band(noise(n), 300, 2500) * (0.5 + 0.5 * np.sin(2 * np.pi * f * t / 4) ** 2)
    x = (0.6 * whine + 0.4 * mech) * env(n, 0.06, 0.0, 1.0, 0.12)
    if clunk:
        L = secs(0.3)
        tt = t_axis(L)
        c = (np.sin(2 * np.pi * 90 * tt) + 0.5 * np.sin(2 * np.pi * 410 * tt)) * np.exp(-tt * 18) + 0.5 * band(noise(L), 200, 3000) * np.exp(-tt * 40)
        x = np.concatenate([x * 0.55, c])
    return norm(x, 0.75)

def chirp():
    n = secs(0.22)
    f = np.linspace(2300, 1500, n)
    x = tone(f, n) * 0.6 + band(noise(n), 1200, 4500) * 0.6
    return norm(x * env(n, 0.005, 0.0, 1.0, 0.15) * decay(n, 0.12), 0.8)

def thump():
    n = secs(0.5)
    tt = t_axis(n)
    x = np.sin(2 * np.pi * 52 * tt) * np.exp(-tt * 9) + 0.6 * band(noise(n), 40, 600) * np.exp(-tt * 14)
    x += 0.3 * np.sin(2 * np.pi * 380 * tt) * np.exp(-tt * 20)          # the airframe rattles
    return norm(x, 0.9)

def crash():
    n = secs(2.2)
    tt = t_axis(n)
    boom = band(noise(n), 30, 3000, slope=-3) * np.exp(-tt * 2.2)
    crunch = band(noise(n), 800, 6000) * np.exp(-tt * 5) * (0.5 + 0.5 * (rng.random(n) > 0.7))
    metal = sum(np.sin(2 * np.pi * f * tt + f) * np.exp(-tt * d) for f, d in ((233, 3), (517, 4), (811, 6), (1290, 7)))
    thud = np.sin(2 * np.pi * 40 * tt) * np.exp(-tt * 5)
    x = 1.2 * boom + 0.6 * crunch + 0.25 * metal + 1.0 * thud
    return norm(x, 0.92)

def warn():
    parts = []
    for f in (988, 784, 988, 784):
        n = secs(0.12)
        parts.append(np.sign(tone(f, n)) * 0.5 * env(n, 0.004, 0, 1, 0.01))
        parts.append(np.zeros(secs(0.025)))
    return norm(np.concatenate(parts), 0.6)

def chime():
    out = []
    for f, L in ((880.0, 0.32), (698.5, 0.7)):
        n = secs(L)
        tt = t_axis(n)
        x = sum(np.sin(2 * np.pi * f * m * tt) * a * np.exp(-tt * d) for m, a, d in ((1, 1, 3), (2.0, 0.4, 5), (3.0, 0.2, 7), (4.2, 0.1, 9)))
        out.append(x)
    return norm(np.concatenate(out), 0.6)

def cough():
    """the engine catching and dying: a few ragged firings"""
    n = secs(1.3)
    x = np.zeros(n)
    for s, a in ((0.0, 1.0), (0.12, 0.7), (0.21, 0.9), (0.45, 0.6), (0.52, 0.4), (0.85, 0.35)):
        L = secs(0.12)
        tt = t_axis(L)
        i = secs(s)
        x[i:i + L] += a * (np.sin(2 * np.pi * 45 * tt) * np.exp(-tt * 25) + 0.8 * band(noise(L), 80, 1500) * np.exp(-tt * 30))
    return norm(x, 0.85)

def brake():
    n = secs(0.35)
    tt = t_axis(n)
    x = tone(1480 + 30 * np.sin(2 * np.pi * 11 * tt), n) * 0.5 + band(noise(n), 1000, 5000) * 0.5
    return norm(x * env(n, 0.02, 0, 1, 0.12), 0.5)


# order: SFX_CLICK, SFX_FLAPS, SFX_GEAR, SFX_CHIRP, SFX_THUMP, SFX_CRASH, SFX_WARN, SFX_CHIME, SFX_COUGH, SFX_BRAKE (snd.h)
FX = [('click', click), ('flaps', lambda: motor(0.9, 210, 190)), ('gear', lambda: motor(1.3, 140, 120, True)),
      ('chirp', chirp), ('thump', thump), ('crash', crash), ('warn', warn), ('chime', chime), ('cough', cough), ('brake', brake)]


# ---------------------------------------------------------------- files
def wav_bytes(x):
    b = io.BytesIO()
    with wave.open(b, 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(RATE)
        w.writeframes((np.clip(x, -1, 1) * 32767).astype('<i2').tobytes())
    return b.getvalue()

def flac_bytes(wav):
    with tempfile.TemporaryDirectory() as d:
        src, dst = os.path.join(d, 'a.wav'), os.path.join(d, 'a.flac')
        open(src, 'wb').write(wav)
        subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-i', src, '-c:a', 'flac', '-compression_level', '12',
                        '-map_metadata', '-1', '-fflags', '+bitexact', '-flags:a', '+bitexact', dst], check=True)
        data = open(dst, 'rb').read()
        # the round trip must give back every sample: a loop's length matters
        subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-i', dst, '-c:a', 'pcm_s16le', src], check=True)
        back = open(src, 'rb').read()
        with wave.open(io.BytesIO(wav)) as a, wave.open(io.BytesIO(back)) as b:
            assert a.readframes(a.getnframes()) == b.readframes(b.getnframes()), 'FLAC did not round-trip'
        data = strip_flac(data)
        open(dst, 'wb').write(data)
        subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-i', dst, '-c:a', 'pcm_s16le', src], check=True)
        with wave.open(io.BytesIO(wav)) as a, wave.open(src) as b:
            assert a.readframes(a.getnframes()) == b.readframes(b.getnframes()), 'stripped FLAC did not round-trip'
        return data

def strip_flac(data):
    """drop ffmpeg's PADDING (8 KB each) and SEEKTABLE blocks: a sound this
    short needs neither"""
    assert data[:4] == b'fLaC'
    pos, blocks = 4, []
    while True:
        hdr = data[pos]; last = hdr & 0x80; kind = hdr & 0x7F
        size = int.from_bytes(data[pos + 1:pos + 4], 'big')
        if kind not in (1, 3): blocks.append([kind, data[pos + 4:pos + 4 + size]])
        pos += 4 + size
        if last: break
    out = bytearray(b'fLaC')
    for i, (kind, body) in enumerate(blocks):
        out.append(kind | (0x80 if i == len(blocks) - 1 else 0))
        out += len(body).to_bytes(3, 'big') + body
    return bytes(out + data[pos:])

def c_array(name, data):
    lines = ['static const unsigned char %s[%d] = {' % (name, len(data))]
    for i in range(0, len(data), 20):
        lines.append('    ' + ','.join(str(v) for v in data[i:i + 20]) + ',')
    lines.append('};')
    return '\n'.join(lines)

def main():
    here = os.path.dirname(os.path.abspath(__file__))
    sounds = [('engine%d' % k, engine(k)) for k in range(ENGINE_N)] + [('wind', wind()), ('rumble', rumble()), ('horn', horn())]
    def tail(x):                              # every effect ends at silence, not mid-wave
        n = min(len(x), secs(0.012))
        x = x.copy(); x[-n:] *= np.linspace(1, 0, n)
        return x
    sounds += [(name, tail(f())) for name, f in FX]
    out_dir = sys.argv[sys.argv.index('--wav') + 1] if '--wav' in sys.argv else None
    body, table, total_f, total_w = [], [], 0, 0
    for i, (name, x) in enumerate(sounds):
        w = wav_bytes(x)
        f = flac_bytes(w)
        h = hashlib.sha256(w).hexdigest()[:8]
        fn, wn = 'anfsnd-%s-%s.flac' % (name, h), 'anfsnd-%s-%s.wav' % (name, h)
        body.append(c_array('F%d' % i, f))
        body.append(c_array('W%d' % i, w))
        table.append('    { "%s", F%d, %du, "%s", W%d, %du },' % (fn, i, len(f), wn, i, len(w)))
        total_f += len(f); total_w += len(w)
        if out_dir:
            os.makedirs(out_dir, exist_ok=True)
            open(os.path.join(out_dir, name + '.wav'), 'wb').write(w)
        print('%-8s %6.2f s  flac %6d  wav %6d' % (name, len(x) / RATE, len(f), len(w)))
    print('total: flac %d bytes, wav %d bytes' % (total_f, total_w))
    hdr = ['/* ANetFLIGHT -- the sound files (src/sfx_data.c).  Generated by tools/make_sfx.py: do not edit. */',
           '#ifndef ANF_SFX_H', '#define ANF_SFX_H', '',
           'typedef struct {', '    const char *flac_name; const unsigned char *flac; unsigned flac_size;',
           '    const char *wav_name; const unsigned char *wav; unsigned wav_size;', '} SfxFile;', '',
           '#define SFX_ENGINE_N %d' % ENGINE_N,
           '/* the engine notes (idle .. full power), the loops, then the effects in SFX_* order (snd.h) */',
           'enum { SF_ENGINE0, SF_WIND = SFX_ENGINE_N, SF_ROLL, SF_HORN, SF_FX0, SF_COUNT = SF_FX0 + %d };' % len(FX),
           'extern const SfxFile g_sfx_files[SF_COUNT];', '', '#endif', '']
    open(os.path.join(here, '..', 'src', 'sfx.h'), 'w').write('\n'.join(hdr))
    src = ['/* ANetFLIGHT -- the sound files.  Generated by tools/make_sfx.py: do not edit. */', '#include "sfx.h"', '']
    src += body
    src += ['', 'const SfxFile g_sfx_files[SF_COUNT] = {'] + table + ['};', '']
    open(os.path.join(here, '..', 'src', 'sfx_data.c'), 'w').write('\n'.join(src))


if __name__ == '__main__':
    main()
