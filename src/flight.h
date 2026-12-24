/* ANetFLIGHT -- missions, the flight itself, and landing grades. */
#ifndef ANF_FLIGHT_H
#define ANF_FLIGHT_H

#include "sim.h"
#include "pilot.h"

typedef struct {
    const char *name, *place;
    const char *brief;                 /* lines separated by \n */
    int plane;
    int air;                           /* 1: start in the air */
    int start_ap, start_end;           /* on a runway */
    double sx, sy, salt_ft, shdg, skt; /* in the air: where, how high, which way, how fast */
    int target;                        /* airport to land at; -1 any runway (or a field) */
    int pattern;                       /* climb to 1,000 ft and fly a circuit first */
    int deadstick;                     /* the engine quits after this many seconds */
    Weather wx;
} Mission;

extern const Mission g_missions[MISSION_COUNT];

/* today's Daily Challenge: one of the missions with the day's weather */
void mission_daily(long day, Mission *m, char *title, int n);

enum { OUT_LANDED, OUT_CRASHED, OUT_QUIT, OUT_HANGUP, OUT_WRONG, OUT_FIELD, OUT_NOTDONE };

typedef struct {
    int outcome;
    long score;
    int part[6];                       /* smooth, zone, centre line, lined up, stopped, approach */
    double fpm, along, across, align, kt;
    long secs;
    int ap;                            /* where you came to rest */
    char head[40], line[90];
} FlightResult;

/* flies it; free_flight lands anywhere for practice. Returns the outcome. */
int fly(const Mission *m, const char *title, int free_flight, Pilot *p, FlightResult *r);

#endif
