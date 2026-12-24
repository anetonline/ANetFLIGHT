/* ANetFLIGHT -- sound effects, the engine, wind, and music.  Only for a
 * terminal that says it can:
 *
 *   SyncTERM with libsndfile               recorded-style sounds: the engine
 *   (SyncTERM 1.10 and later, cache)       and propeller, the wind, tires on
 *                                          the runway, the stall horn...
 *   SyncTERM, audio APCs, no libsndfile    the same moments, synthesized
 *   SyncTERM 2.0 with MIDI                 + music (menus, cruise, results)
 *   any other SyncTERM                     "ANSI music" beeps: warnings and
 *                                          the landing tune
 *
 * Every other terminal is sent none of it.  SyncTERM reference:
 * docs/cterm.adoc (Audio APCs, "ANSI" Music). */
#ifndef ANF_SND_H
#define ANF_SND_H

enum {
    SFX_CLICK, SFX_FLAPS, SFX_GEAR, SFX_CHIRP, SFX_THUMP, SFX_CRASH, SFX_WARN, SFX_CHIME,
    SFX_COUGH, SFX_BRAKE, SFX_COUNT
};
enum { MUS_NONE, MUS_TITLE, MUS_CRUISE, MUS_RESULTS, MUS_COUNT };

typedef struct { int sound, engine, music; } SndPrefs;
extern SndPrefs g_snd;           /* the player's settings */

void snd_start(void);            /* after caps_detect(): load the sounds */
void snd_stop(void);             /* fade out, put the terminal back */
void snd_apply(void);            /* after a setting changed */
int  snd_kind(void);             /* 0 none, 1 ANSI music beeps, 2 synthesized, 3 sampled */
void snd_sfx(int id);
void snd_jingle(int good);       /* after a landing: good / bad */
void snd_music(int track);       /* MUS_*; MUS_NONE stops; the same track keeps playing */
void snd_music_volume(int pct);  /* quieter under the engine while flying */
/* in flight, every frame: rpm 0..1 (< 0: engine silent), airspeed in
 * knots (wind), ground speed in knots when the wheels are on a surface
 * (else < 0), the stall horn; snd_flight_off() silences all of it */
void snd_flight(double rpm, double kt, double roll_kt, int stall);
void snd_flight_off(void);
void snd_poll(void);             /* between frames: loops the music */
const char *snd_describe(void);  /* for the options screen */

#endif
