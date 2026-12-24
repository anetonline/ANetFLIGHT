/* ANetFLIGHT -- aircraft and the flight model.
 *
 * The player flies by attitude: the arrow keys set the pitch and bank the
 * aeroplane holds, the way a real pilot holds an attitude with the stick,
 * and the physics (lift, drag, thrust, weight, wind) decide what the
 * aeroplane then does: where it goes, how fast, whether it climbs, and
 * whether the wing stalls.  On the ground the left/right keys steer. */
#ifndef ANF_SIM_H
#define ANF_SIM_H

#include <stdint.h>

typedef struct {
    const char *name, *kind, *blurb;
    double mass, S, span;              /* kg (empty + pilot), m^2, m */
    double cl0, cla, clmax, flap_cl;   /* lift: per degree; flap_cl at full flap */
    double cd0, k, flap_cd, gear_cd;
    double tmax, vprop;                /* static thrust (N), speed where it fades out (m/s) */
    double fuel_l, burn_lph;           /* tank, full-power burn */
    int    retract;                    /* retractable gear */
    double vr, vref, vfe, vne, vcruise;/* knots: rotate, approach, max flaps, never exceed, cruise */
    double eye;                        /* pilot's eye above the wheels (m) */
    uint8_t c_main, c_trim;
} Plane;

#define PLANE_COUNT 3
enum { PL_PIPIT, PL_HERON, PL_SWIFT };
extern const Plane g_planes[PLANE_COUNT];

typedef struct {
    double wind_dir, wind_kt, gust_kt; /* from; steady; peak in gusts */
    double turb;                       /* 0 calm .. 1 rough */
    double vis;                        /* visibility, metres */
    double ceiling;                    /* cloud base above sea level, metres; 0 none */
    int    clouds;                     /* 0 clear, 1 scattered, 2 overcast */
    int    rain, night;
} Weather;

typedef struct {
    const Plane *pl;
    double x, y, z;                    /* wheels, metres */
    double V;                          /* airspeed, m/s */
    double gamma, hdg, theta, phi;     /* radians: flight path (air), heading, pitch, bank */
    double theta_t, phi_t;             /* what the pilot is holding */
    double thr;                        /* 0..1 */
    int    flaps, gear_down, brakes, engine;
    double fuel;                       /* litres */
    int    on_ground;
    double gs;                         /* ground roll speed along the heading, m/s */
    double vx, vy, vz;                 /* ground velocity */
    double alpha;                      /* degrees */
    int    stall_warn, stalled;
    double agl, t;
    int    surface;                    /* under the wheels */
    double gust, gust_tgt, wvert, wvert_tgt, turb_p, turb_r;
    double wx, wy;                     /* wind now (towards), m/s */
    /* events, cleared by the caller */
    int    ev_touchdown, ev_liftoff, ev_crash;
    char   crash_why[64];
    int    crashed;
    /* the last touchdown */
    double td_fpm, td_x, td_y, td_hdg, td_phi, td_theta, td_kt;
    int    td_surface, td_ap;
    int    flap_overspeed, overspeed;
    uint32_t seed;
} Sim;

#define FLAP_NOTCHES 3

void sim_place_on_runway(Sim *s, const Plane *pl, int ap, int end, uint32_t seed);
void sim_place_in_air(Sim *s, const Plane *pl, double x, double y, double z, double hdg_deg, double kt, uint32_t seed);
void sim_step(Sim *s, const Weather *w, double dt);
double sim_stall_kt(const Sim *s);     /* stall speed now (flaps, 1 g) */
void wind_at(const Weather *w, double gust, double *wx, double *wy);

#endif
