/* ANetFLIGHT -- sound.  See snd.h.  Every string here was checked against
 * SyncTERM's docs/cterm.adoc (Audio APCs, "ANSI" Music). */
#include "snd.h"
#include "caps.h"
#include "term.h"
#include "music.h"
#include "sfx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

SndPrefs g_snd = { 1, 1, 1 };

#define APC "\x1b_SyncTERM:"
#define ST  "\x1b\\"

static int s_started = 0, s_synth = 0, s_ansi = 0, s_midi = 0, s_samples = 0;
static int s_track = MUS_NONE, s_uploaded[MUS_COUNT], s_seen_events = 0, s_music_vol = 100;
static uint64_t s_flushed_at = 0;        /* our own Flush: its "went idle" is expected */
static uint64_t s_next_due = 0;           /* when the copy playing now ends: queue another then */
static int s_chan = 0, s_temp = 0;

/* Channels: 2-9 effects (in turn, so they overlap), 10 jingles, 11 the stall
 * horn, 12 tires on the runway, 13 wind, 15 the engine.  Slots: 1..SFX_COUNT
 * effect masters, 20.. engine notes, 40 wind, 41 rumble, 42 horn; an effect
 * plays a copy from 100-163, a loop from 230-249 (Queue empties the slot). */
#define ENG_SLOT 20
#define ENG_N    SFX_ENGINE_N
#define WIND_SLOT 40
#define ROLL_SLOT 41
#define HORN_SLOT 42
#define C_HORN 11
#define C_ROLL 12
#define C_WIND 13
#define C_ENG  15

/* the loops playing: the engine note (-1 none), the wind and rumble
 * volume steps (0 silent), the horn */
static int s_eng = -1, s_wind = 0, s_roll = 0, s_horn = 0;
static uint64_t s_eng_at = 0, s_wind_at = 0, s_roll_at = 0;

/* Audio APCs arrived in SyncTERM 1.10, CTerm revision 1.329; 2.0 is 2.x.
 * Like every APC they need SyncTERM's cache to work. */
static int has_audio_apc(void)
{
    return g_caps.cterm && caps_cache_ok() && (g_caps.rev_major >= 2 || (g_caps.rev_major == 1 && g_caps.rev_minor >= 329));
}

int snd_kind(void) { return !g_snd.sound ? 0 : s_samples ? 3 : s_synth ? 2 : s_ansi ? 1 : 0; }

const char *snd_describe(void)
{
    if (s_samples) return s_midi ? "full sound: engine, wind, effects; MIDI music" : "full sound: engine, wind, effects (no MIDI)";
    if (s_synth) return s_midi ? "synthesized sound and engine; MIDI music" : "synthesized sound and engine (no MIDI)";
    if (s_ansi) return "ANSI music beeps";
    return "none on this terminal";
}

/* ------------------------------------------------------------------ */
/*  Patches                                                            */
/* ------------------------------------------------------------------ */
/* the synthesized stand-ins, when SyncTERM can't decode sound files */
typedef struct { const char *wave; int hz, ms, vol; } Patch;
static const Patch PATCHES[SFX_COUNT] = {
    { "SIN",           1319,  25, 25 },   /* click */
    { "SAW",            220, 500, 14 },   /* flaps motor */
    { "SAW",            150, 900, 16 },   /* gear motor */
    { "SINE_HARM",     1760,  90, 22 },   /* tire chirp */
    { "SQ",              70, 160, 45 },   /* hard landing */
    { "SINE_SAW_CHORD",  55, 900, 75 },   /* crash */
    { "SQ",             988, 180, 30 },   /* warning */
    { "SINE_HARM",     1175, 380, 34 },   /* chime */
    { "SQ",              60, 420, 40 },   /* engine coughs */
    { "SAW",           1480, 160,  8 },   /* brakes */
};
static const int SAMPLE_VOL[SFX_COUNT] = { 30, 45, 50, 60, 70, 85, 45, 45, 70, 35 };

static void synth(int slot, const char *wave, int hz, const char *dur)
{
    char b[160];
    snprintf(b, sizeof b, APC "A;Synth;S=%d;W=%s;F=%d;T=%s" ST, slot, wave, hz, dur);
    term_ctl(b);
}

static void play_slot(int slot, int vol)
{
    char b[220];
    int temp = 100 + (s_temp++ % 64), chan = 2 + (s_chan++ % 8);
    snprintf(b, sizeof b, APC "A;Copy;S=%d;D=%d" ST APC "A;Queue;C=%d;S=%d;I=3;O=25;V=%d" ST, slot, temp, chan, temp, vol);
    term_ctl(b);
}

/* a looping copy of `slot` on `chan`, crossfading from whatever loops there */
static void loop_slot(int slot, int chan, int fade_ms, int vol)
{
    char b[260];
    int temp = 230 + (s_temp++ % 20);
    snprintf(b, sizeof b, APC "A;Copy;S=%d;D=%d" ST APC "A;Queue;C=%d;S=%d;L;X;I=%d;V=%d" ST, slot, temp, chan, temp, fade_ms, vol);
    term_ctl(b);
}

static void flush_chan(int chan, int fade_ms)
{
    char b[80];
    snprintf(b, sizeof b, APC "A;Flush;C=%d;O=%d" ST, chan, fade_ms);
    term_ctl(b);
}

/* "ANSI" music: CSI | <music> SO, then SI to undo SO on terminals that
 * don't play it (the CTerm manual's own advice).  MB: background. */
static void ansi_music(const char *tune)
{
    char b[200];
    snprintf(b, sizeof b, "\x1b[|MB%s\x0e\x0f", tune);
    term_ctl(b);
}

void snd_sfx(int id)
{
    if (!s_started || !g_snd.sound || id < 0 || id >= SFX_COUNT) return;
    if (s_synth) { play_slot(1 + id, s_samples ? SAMPLE_VOL[id] : PATCHES[id].vol); return; }
    if (s_ansi) {                             /* beeps for the moments that matter */
        if (id == SFX_WARN) ansi_music("T220L16O5CC");
        else if (id == SFX_CRASH) ansi_music("T120L8O2C<C");
        else if (id == SFX_CHIME) ansi_music("T200L16O5EC");
    }
}

void snd_jingle(int good)
{
    if (!s_started || !g_snd.sound) return;
    if (s_synth) {
        static const int up[5] = { 523, 659, 784, 1047, 1319 }, down[4] = { 392, 330, 262, 196 };
        int i;
        char b[200], dur[16];
        for (i = 0; i < (good ? 5 : 4); i++) {      /* queued on one channel, so the notes follow each other */
            snprintf(dur, sizeof dur, "%d", good ? (i == 4 ? 520 : 130) : 230);
            synth(170 + i, good ? "SINE_HARM" : "SINE_SAW", good ? up[i] : down[i], dur);
            snprintf(b, sizeof b, APC "A;Queue;C=10;S=%d;I=3;O=30;V=%d" ST, 170 + i, good ? 40 : 34);
            term_ctl(b);
        }
    } else if (s_ansi) ansi_music(good ? "T180L16O4CEG>C8.<G>C2" : "T120L8O3GE-C<G2");
}

/* ------------------------------------------------------------------ */
/*  In flight: the engine, the wind, the runway, the stall horn        */
/* ------------------------------------------------------------------ */
/* Engine notes from idle to full power, each a whole number of periods
 * (synthesized) or a seamless loop (sampled).  A new note crossfades in and
 * ends the previous loop; nothing is sent while the note stays the same.
 * Wind and rumble change level the same way, a step at a time. */
static int synth_engine_hz(int k) { return 38 + k * 9; }

static void engine(double rpm)
{
    int k;
    if (rpm < 0 || !g_snd.engine) {
        if (s_eng >= 0) { flush_chan(C_ENG, 300); s_eng = -1; }
        return;
    }
    k = (int)(rpm * (ENG_N - 1) + 0.5);
    if (k < 0) k = 0;
    if (k >= ENG_N) k = ENG_N - 1;
    if (k == s_eng) return;
    if (s_eng >= 0 && term_now() - s_eng_at < 120 && abs(k - s_eng) < 2) return;   /* not every frame */
    loop_slot(ENG_SLOT + k, C_ENG, s_eng < 0 ? 400 : 90, s_samples ? 44 + k * 3 : 14 + k * 2);
    s_eng = k;
    s_eng_at = term_now();
}

/* a loop whose loudness is set in steps (0 off .. 6) */
static void level(int *cur, uint64_t *at, int want, int slot, int chan, int base, int per)
{
    if (want == *cur) return;
    if (*cur && want && term_now() - *at < 250) return;
    if (!want) flush_chan(chan, 400);
    else loop_slot(slot, chan, *cur ? 220 : 400, base + want * per);
    *cur = want;
    *at = term_now();
}

void snd_flight(double rpm, double kt, double roll_kt, int stall)
{
    int w, r;
    if (!s_started || !s_synth) return;
    if (!g_snd.sound) { snd_flight_off(); return; }
    engine(rpm);
    if (!s_samples) return;                    /* wind, tires and the horn need the recorded sounds */
    w = kt < 25 ? 0 : kt < 45 ? 1 : kt < 65 ? 2 : kt < 85 ? 3 : kt < 105 ? 4 : kt < 130 ? 5 : 6;
    level(&s_wind, &s_wind_at, w, WIND_SLOT, C_WIND, 6, 7);
    r = roll_kt < 3 ? 0 : roll_kt < 15 ? 1 : roll_kt < 30 ? 2 : roll_kt < 45 ? 3 : 4;
    level(&s_roll, &s_roll_at, r, ROLL_SLOT, C_ROLL, 10, 10);
    if (stall && !s_horn) { loop_slot(HORN_SLOT, C_HORN, 30, 42); s_horn = 1; }
    else if (!stall && s_horn) { flush_chan(C_HORN, 60); s_horn = 0; }
}

void snd_flight_off(void)
{
    if (!s_started || !s_synth) return;
    if (s_eng >= 0) { flush_chan(C_ENG, 400); s_eng = -1; }
    if (s_wind) { flush_chan(C_WIND, 400); s_wind = 0; }
    if (s_roll) { flush_chan(C_ROLL, 200); s_roll = 0; }
    if (s_horn) { flush_chan(C_HORN, 60); s_horn = 0; }
}

/* ------------------------------------------------------------------ */
/*  Files in SyncTERM's cache                                          */
/* ------------------------------------------------------------------ */
static void b64(const unsigned char *in, size_t n, char *out)
{
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t i, o = 0;
    for (i = 0; i + 2 < n; i += 3) {
        out[o++] = T[in[i] >> 2]; out[o++] = T[((in[i] & 3) << 4) | (in[i + 1] >> 4)];
        out[o++] = T[((in[i + 1] & 15) << 2) | (in[i + 2] >> 6)]; out[o++] = T[in[i + 2] & 63];
    }
    if (n - i == 1) { out[o++] = T[in[i] >> 2]; out[o++] = T[(in[i] & 3) << 4]; out[o++] = '='; out[o++] = '='; }
    else if (n - i == 2) { out[o++] = T[in[i] >> 2]; out[o++] = T[((in[i] & 3) << 4) | (in[i + 1] >> 4)]; out[o++] = T[(in[i + 1] & 15) << 2]; out[o++] = '='; }
    out[o] = 0;
}

static int store(const char *name, const unsigned char *data, size_t size)
{
    size_t n = strlen(APC "C;S;") + strlen(name) + 1 + (size + 2) / 3 * 4 + strlen(ST) + 1;
    char *s = malloc(n);
    if (!s) return 0;
    snprintf(s, n, APC "C;S;%s;", name);
    b64(data, size, s + strlen(s));
    strcat(s, ST);
    term_ctl(s);
    free(s);
    return 1;
}

/* the names a cache listing reply holds, one per line */
static int listed(const char *name)
{
    const char *p = g_caps.cache;
    size_t n = strlen(name);
    while (*p) {
        if (!strncmp(p, name, n) && (p[n] == '\n' || !p[n])) return 1;
        if (!(p = strchr(p, '\n'))) break;
        p++;
    }
    return 0;
}

static int list(const char *pattern)
{
    char q[96];
    int before = g_caps.cache_replies;
    uint64_t end = term_now() + 2500;
    snprintf(q, sizeof q, APC "C;L;%s" ST, pattern);
    term_ctl(q);
    while (g_caps.cache_replies == before && term_now() < end && term_online()) term_key(50);
    return g_caps.cache_replies != before;
}

/* The sound files go into this BBS's SyncTERM cache once (their names carry
 * a hash of the sounds), then into slots each session.  1: loaded. */
static int load_samples(void)
{
    int i, flac = g_caps.flac == 1, missing = 0;
    size_t bytes = 0;
    char b[160];
    if (!list("anfsnd-*")) return 0;
    for (i = 0; i < SF_COUNT; i++) {
        const SfxFile *f = &g_sfx_files[i];
        if (!listed(flac ? f->flac_name : f->wav_name)) { missing++; bytes += flac ? f->flac_size : f->wav_size; }
    }
    if (missing) {
        char line[80];
        scr_clear(ATTR(GRAY, BLACK));
        scr_center(11, "Sending the sounds to your terminal...", ATTR(WHITE, BLACK));
        snprintf(line, sizeof line, "about %u KB, once: SyncTERM keeps them for this BBS", (unsigned)(bytes * 4 / 3 / 1024 + 1));
        scr_center(13, line, ATTR(DGRAY, BLACK));
        scr_flush();
        for (i = 0; i < SF_COUNT; i++) {
            const SfxFile *f = &g_sfx_files[i];
            const char *name = flac ? f->flac_name : f->wav_name;
            if (!listed(name) && !store(name, flac ? f->flac : f->wav, flac ? f->flac_size : f->wav_size)) return 0;
        }
        scr_invalidate();
        /* all there now?  A full or read-only cache keeps the synthesized sounds */
        if (!list("anfsnd-*")) return 0;
        for (i = 0; i < SF_COUNT; i++) if (!listed(flac ? g_sfx_files[i].flac_name : g_sfx_files[i].wav_name)) return 0;
    }
    for (i = 0; i < SF_COUNT; i++) {
        int slot = i < SF_WIND ? ENG_SLOT + i : i == SF_WIND ? WIND_SLOT : i == SF_ROLL ? ROLL_SLOT : i == SF_HORN ? HORN_SLOT : 1 + (i - SF_FX0);
        snprintf(b, sizeof b, APC "A;Load;S=%d;%s" ST, slot, flac ? g_sfx_files[i].flac_name : g_sfx_files[i].wav_name);
        term_ctl(b);
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/*  Music (SyncTERM 2.0 MIDI)                                          */
/* ------------------------------------------------------------------ */
/* Channel 0 is a FIFO and SyncTERM starts the next file the moment one
 * ends, so the loop has no gap as long as the next copy is already queued:
 * `copies` go in now, and snd_poll() adds one each time a copy should have
 * finished.  (QueueMIDI has no crossfade -- that's for PCM channels.) */
static void queue_track(int track, int copies)
{
    const MusicTrack *m = music_track(track);
    char b[200];
    int i;
    if (!m) return;
    if (!s_uploaded[track]) {                 /* into this BBS's SyncTERM cache, once */
        if (!store(m->file, m->data, m->size)) return;
        s_uploaded[track] = 1;
    }
    for (i = 0; i < copies; i++) {
        snprintf(b, sizeof b, APC "A;QueueMIDI;%s" ST, m->file);
        term_ctl(b);
    }
    term_ctl(APC "A;Update;C=0" ST);              /* a safety net: told if it ever runs dry */
    s_next_due = term_now() + (uint64_t)m->ms;
}

void snd_music(int track)
{
    if (!s_started || !s_midi) return;
    if (!g_snd.music) track = MUS_NONE;
    if (track == s_track) return;
    s_track = MUS_NONE;
    term_ctl(APC "A;Flush;C=0;O=400" ST);
    s_flushed_at = term_now();
    if (track != MUS_NONE) { s_track = track; queue_track(track, 2); }
}

void snd_music_volume(int pct)
{
    char b[80];
    if (!s_started || !s_midi || pct == s_music_vol) return;
    s_music_vol = pct;
    snprintf(b, sizeof b, APC "A;Volume;C=0;V=%d;T=300" ST, pct);
    term_ctl(b);
}

void snd_poll(void)
{
    if (!s_started) return;
    if (s_track == MUS_NONE || !s_midi || !g_snd.music) { s_seen_events = g_caps.audio_events; return; }
    if (g_caps.audio_events != s_seen_events) {
        s_seen_events = g_caps.audio_events;
        /* channel 0 ran dry after all (a stall, a dropped command): start over.
         * Not the stop our own Flush made when the track changed: just arm the
         * report again. */
        if (g_caps.audio_chan == 0 && g_caps.audio_state == 0) {
            if (term_now() - s_flushed_at < 2000) term_ctl(APC "A;Update;C=0" ST);
            else queue_track(s_track, 2);
            return;
        }
    }
    if (term_now() >= s_next_due) {                   /* one copy done: keep one waiting */
        const MusicTrack *m = music_track(s_track);
        char b[120];
        if (!m) return;
        snprintf(b, sizeof b, APC "A;QueueMIDI;%s" ST, m->file);
        term_ctl(b);
        s_next_due += (uint64_t)m->ms;
        if (s_next_due < term_now()) s_next_due = term_now() + (uint64_t)m->ms;   /* the door was busy a long time */
    }
}

/* ------------------------------------------------------------------ */
/*  On / off                                                           */
/* ------------------------------------------------------------------ */
void snd_apply(void)
{
    if (!s_started) return;
    if (!g_snd.music && s_track != MUS_NONE) snd_music(MUS_NONE);
    if (!g_snd.sound) snd_flight_off();
    else if (!g_snd.engine && s_eng >= 0) engine(-1);
}

/* which tracks this BBS's SyncTERM cache already has (from an earlier call) */
static void music_cached(void)
{
    int t;
    if (!list("anflight-*.mid")) return;
    for (t = 1; t < MUS_COUNT; t++) {
        const MusicTrack *m = music_track(t);
        if (m && listed(m->file)) s_uploaded[t] = 1;
    }
}

void snd_start(void)
{
    int i;
    s_started = 1;
    s_seen_events = g_caps.audio_events;
    if (!g_caps.cterm) return;
    s_synth = has_audio_apc();
    s_ansi = !s_synth;
    s_midi = s_synth && g_caps.midi == 1;
    if (!s_synth) return;
    if (s_midi) music_cached();
    s_samples = g_caps.sndfile == 1 && (g_caps.flac == 1 || g_caps.wav == 1) && load_samples();
    if (s_samples) return;
    for (i = 0; i < SFX_COUNT; i++) {
        char dur[16];
        snprintf(dur, sizeof dur, "%d", PATCHES[i].ms);
        synth(1 + i, PATCHES[i].wave, PATCHES[i].hz, dur);
    }
    for (i = 0; i < ENG_N; i++) {
        char dur[16];
        snprintf(dur, sizeof dur, "%dp", synth_engine_hz(i) / 2);   /* about half a second, whole periods */
        synth(ENG_SLOT + i, "SINE_SAW_HARM", synth_engine_hz(i), dur);
    }
}

void snd_stop(void)
{
    int music;
    if (!s_started) return;
    snd_flight_off();
    music = s_midi && s_track != MUS_NONE;
    if (music) term_ctl(APC "A;Flush;C=0;O=300" ST);
    if (s_music_vol != 100 && s_midi) term_ctl(APC "A;Volume;C=0;V=100" ST);
    /* SyncTERM answers the fade with "channel idle" (CSI = 7;0;0 n): read
     * it here, or the BBS's menu gets it as typed keys after the door */
    if (music) term_drain(1500, 1);
    s_track = MUS_NONE;
    s_started = s_synth = s_ansi = s_midi = s_samples = 0;
}
