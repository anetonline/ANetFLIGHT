/* ANetFLIGHT -- the Saltwind Coast: terrain, surfaces, airports, lights.
 *
 * World units are meters. x runs east, y north, z up (above sea level).
 * Headings are compass degrees: 0 north, 90 east. */
#ifndef ANF_WORLD_H
#define ANF_WORLD_H

#include <stdint.h>

#define DEG (3.14159265358979 / 180.0)
#define FT_PER_M 3.28084
#define KT_PER_MS 1.943844

enum { SURF_WATER, SURF_FIELD, SURF_GRASS, SURF_FOREST, SURF_TOWN, SURF_BEACH, SURF_ROCK, SURF_RUNWAY };

typedef struct {
    const char *code, *name;
    double x, y;          /* the low-numbered threshold */
    double hdg;           /* heading from that threshold, degrees */
    double len, wid;      /* meters */
    double elev;          /* set by world_init */
    int lights;           /* edge, threshold and approach lights */
    double gs;            /* glide path angle, degrees (3; steeper in the hills) */
} Airport;

#define AIRPORT_COUNT 5
enum { AP_HARBOR, AP_GULL, AP_SALTMARSH, AP_CEDAR, AP_ALDER };
extern Airport g_ap[AIRPORT_COUNT];

/* the two runway ends of airport a: end 0 lands on the low heading */
typedef struct {
    int ap, end;
    double x, y, hdg;     /* threshold and landing heading */
    char num[4];          /* "09", "27" */
} RunwayEnd;
void runway_end(int ap, int end, RunwayEnd *e);
/* position relative to a runway end: along (from threshold, landing direction), across (right +) */
void runway_local(const RunwayEnd *e, double x, double y, double *along, double *across);

void   world_init(void);
double ground_h(double x, double y);                  /* terrain height (m) */
int    surface_at(double x, double y, int *ap);       /* SURF_*; ap set for SURF_RUNWAY */
int    world_hilly(double x, double y, double range); /* is high ground within range? */
/* a color (DOS 0-15) for the ground at (x,y) seen from `dist` meters away;
 * night picks the night palette, t is the time in seconds (water glitter) */
uint8_t ground_color(double x, double y, double dist, int night, double t);
/* the same in full color (an RGB Color, term.h), before any haze: fields,
 * hedges, roofs, sand, sunlit and shaded hillsides */
uint32_t ground_rgb(double x, double y, double dist, int night, double t);
/* The same ground in close detail, for the HD view: furrows, hedges, tree
 * crowns, roofs, sand and foam.  px: the size in meters of the spot being
 * colored; anything finer fades out.  c: 0-255 each, daylight, sunlit and
 * shaded.  Returns 1 for water (the waves are the caller's). */
int ground_detail(double x, double y, double px, float c[3]);
/* the sun: a unit vector toward it (from the south-west, fairly low) */
extern const double SUN_X, SUN_Y, SUN_Z;

/* lights: runway edges, thresholds, approach bars, PAPI, town windows */
enum { LT_EDGE, LT_THRESH, LT_APPROACH, LT_PAPI, LT_TOWN };
typedef struct {
    float x, y, z;
    uint8_t kind, color, idx;    /* idx: PAPI unit 0-3, or the runway end */
    uint8_t ap;
    float hdg;                   /* PAPI / threshold: the landing heading they face */
} Light;
extern Light *g_lights;
extern int    g_nlights;

/* 0..1 smooth value noise */
double vnoise(double x, double y);
uint32_t hash2(int32_t x, int32_t y);

#endif
