/* ANetFLIGHT -- the soundtrack (src/music_data.c, made by tools/make_music.py) */
#ifndef ANF_MUSIC_H
#define ANF_MUSIC_H

#include <stddef.h>

typedef struct { const char *file; const unsigned char *data; size_t size; long ms; } MusicTrack;   /* ms: one time through */

/* MUS_TITLE, MUS_CRUISE, MUS_RESULTS (snd.h); NULL for anything else */
const MusicTrack *music_track(int track);

#endif
