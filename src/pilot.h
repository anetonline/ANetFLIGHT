/* ANetFLIGHT -- pilots, ranks and the local leaderboards. */
#ifndef ANF_PILOT_H
#define ANF_PILOT_H

#define MISSION_COUNT 8

typedef struct {
    char name[40];
    long career;                       /* the sum of the best score on every mission */
    long best[MISSION_COUNT];
    unsigned done;                     /* bit per mission landed */
    long flights, landings, crashes;
    long daily_day, daily_best;        /* yyyymmdd, best Daily Challenge score that day */
    int  invert;                       /* 1: Up arrow raises the nose */
    int  hud;                          /* flight-path marker on */
    int  colors;                       /* COLOR_* (caps.h): 0 Auto */
    int  sound, engine, music;         /* on / off (SyncTERM) */
} Pilot;

void pilot_load(const char *name, Pilot *p);
void pilot_save(const Pilot *p);
const char *pilot_rank(long career);
int  mission_unlocked(const Pilot *p, int m);
int  plane_unlocked(const Pilot *p, int plane);
long today(void);

/* boards: one per mission (best per pilot), today's Daily Challenge, career */
typedef struct { char name[40]; long value; long date; } BoardEntry;
#define BOARD_MAX 10
int  board_load(const char *key, BoardEntry *e, int max);     /* best first */
int  board_submit(const char *key, const char *name, long value);   /* rank, or 0 */
void board_key_mission(int m, char *out, int n);
void board_key_daily(long day, char *out, int n);
#define BOARD_CAREER "career"

#endif
