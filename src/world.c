/* ANetFLIGHT -- the Saltwind Coast.  See world.h.
 *
 * The map, west to east: Port Alder's long runway and harbor town; the
 * town of Harbor Point and its field; Gull Bay with Gull Island's strip in
 * the middle of it; the marshes around Saltmarsh.  Inland (north) the land
 * climbs into the Cedar Hills, and Cedar Ridge's short strip sits on a
 * shelf just past the ridge line.  The open sea is to the south. */
#include "world.h"
#include "term.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

Airport g_ap[AIRPORT_COUNT] = {
    /* code   name            x        y      hdg   len    wid  elev lights glide */
    { "HPT", "Harbor Point",   0.0,     0.0,  90.0, 1400.0, 30.0, 0, 1, 3.0 },
    { "GUL", "Gull Island",  6100.0,    0.0,  90.0,  800.0, 20.0, 0, 1, 3.0 },
    { "SLT", "Saltmarsh",   17000.0,  800.0,  90.0, 1100.0, 25.0, 0, 1, 3.0 },
    { "CDR", "Cedar Ridge", 15500.0, 9500.0,  90.0,  550.0, 15.0, 0, 0, 6.0 },
    { "PAL", "Port Alder", -17600.0, 1800.0,  90.0, 1600.0, 30.0, 0, 1, 3.0 },
};

Light *g_lights;
int    g_nlights;

/* ------------------------------------------------------------------ */
/*  noise                                                              */
/* ------------------------------------------------------------------ */
uint32_t hash2(int32_t x, int32_t y)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

double vnoise(double x, double y)
{
    double fx = floor(x), fy = floor(y), tx = x - fx, ty = y - fy;
    int32_t ix = (int32_t)fx, iy = (int32_t)fy;
    double a = (hash2(ix, iy) & 0xFFFF) / 65535.0, b = (hash2(ix + 1, iy) & 0xFFFF) / 65535.0;
    double c = (hash2(ix, iy + 1) & 0xFFFF) / 65535.0, d = (hash2(ix + 1, iy + 1) & 0xFFFF) / 65535.0;
    tx = tx * tx * (3 - 2 * tx);
    ty = ty * ty * (3 - 2 * ty);
    return (a + (b - a) * tx) * (1 - ty) + (c + (d - c) * tx) * ty;
}

static double clamp01(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static double smooth01(double a, double b, double v) { v = clamp01((v - a) / (b - a)); return v * v * (3 - 2 * v); }

/* ------------------------------------------------------------------ */
/*  runways                                                            */
/* ------------------------------------------------------------------ */
void runway_end(int ap, int end, RunwayEnd *e)
{
    const Airport *a = &g_ap[ap];
    double h = a->hdg * DEG;
    int n;
    e->ap = ap; e->end = end;
    if (!end) { e->x = a->x; e->y = a->y; e->hdg = a->hdg; }
    else {
        e->x = a->x + sin(h) * a->len;
        e->y = a->y + cos(h) * a->len;
        e->hdg = fmod(a->hdg + 180.0, 360.0);
    }
    n = (int)floor(e->hdg / 10.0 + 0.5);
    if (n == 0) n = 36;
    e->num[0] = (char)('0' + n / 10); e->num[1] = (char)('0' + n % 10); e->num[2] = 0;
}

void runway_local(const RunwayEnd *e, double x, double y, double *along, double *across)
{
    double h = e->hdg * DEG, dx = x - e->x, dy = y - e->y;
    *along = dx * sin(h) + dy * cos(h);
    *across = dx * cos(h) - dy * sin(h);
}

/* meters from the runway's paved rectangle (0 inside), and the local position */
static double runway_dist(int ap, double x, double y, double *along, double *across)
{
    const Airport *a = &g_ap[ap];
    static double sn[AIRPORT_COUNT], cs[AIRPORT_COUNT], built;
    double dx = x - a->x, dy = y - a->y, al, ac, ox, oy;
    if (built == 0) {
        int i;
        for (i = 0; i < AIRPORT_COUNT; i++) { sn[i] = sin(g_ap[i].hdg * DEG); cs[i] = cos(g_ap[i].hdg * DEG); }
        built = 1;
    }
    al = dx * sn[ap] + dy * cs[ap]; ac = dx * cs[ap] - dy * sn[ap];
    ox = al < 0 ? -al : al > a->len ? al - a->len : 0;
    oy = fabs(ac) > a->wid / 2 ? fabs(ac) - a->wid / 2 : 0;
    if (along) *along = al;
    if (across) *across = ac;
    return sqrt(ox * ox + oy * oy);
}

/* ------------------------------------------------------------------ */
/*  land and water                                                     */
/* ------------------------------------------------------------------ */
static double coast_y(double x) { return -2600.0 + 500.0 * sin(x / 5300.0) + 250.0 * sin(x / 1700.0 + 1.0); }

static double bay_val(double x, double y)        /* < 1 inside Gull Bay */
{
    double dx = (x - 6300.0) / 3200.0, dy = (y + 800.0) / 2600.0;
    double ang = atan2(dy, dx);
    return (dx * dx + dy * dy) / (1.0 + 0.07 * sin(ang * 5.0) + 0.04 * sin(ang * 9.0 + 2.0));
}

static double island_val(double x, double y)     /* < 1 on Gull Island */
{
    double dx = (x - 6500.0) / 650.0, dy = y / 220.0;
    return dx * dx + dy * dy;
}

static int is_water(double x, double y)
{
    if (y < coast_y(x)) return 1;
    if (bay_val(x, y) < 1.0 && island_val(x, y) >= 1.0) return 1;
    if (x > 13000 && x < 23000 && y > -1500 && y < 3500 && vnoise(x / 300.0, y / 300.0) > 0.70
        && runway_dist(AP_SALTMARSH, x, y, NULL, NULL) > 250) return 1;
    if (x < -15000 && y < coast_y(x) + 700 && x > -20500 && fabs(x + 16800) < 900 && y < 600) return 1;  /* Alder harbor */
    return 0;
}

static double hills(double x, double y)
{
    double hf = clamp01((y - 4000.0) / 2500.0), h;
    if (hf <= 0) return 0;
    h = fmin(800.0, 0.16 * (y - 4000.0));
    h += 280.0 * (vnoise(x / 1500.0, y / 1500.0) - 0.5) + 90.0 * (vnoise(x / 520.0 + 7, y / 520.0) - 0.5);
    h += 380.0 * exp(-((x - 11800.0) / 700.0) * ((x - 11800.0) / 700.0)) * clamp01((y - 6500.0) / 1500.0) * clamp01((13500.0 - y) / 1500.0)
         * (1.0 - 0.75 * exp(-((y - 9500.0) / 800.0) * ((y - 9500.0) / 800.0)));      /* the pass on the Cedar Ridge approach */
    return h * hf;
}

static double raw_h(double x, double y)
{
    if (is_water(x, y)) return 0;
    return 2.0 + 4.0 * vnoise(x / 900.0, y / 900.0) + hills(x, y);
}

double ground_h(double x, double y)
{
    double h = raw_h(x, y);
    int i;
    for (i = 0; i < AIRPORT_COUNT; i++) {           /* every field sits on a level pad */
        double d = runway_dist(i, x, y, NULL, NULL);
        if (d < 400.0) {
            double t = d / 400.0;
            t = t * t * (3 - 2 * t);
            h = g_ap[i].elev + (h - g_ap[i].elev) * t;
        }
    }
    return h;
}

int world_hilly(double x, double y, double range)
{
    (void)x;
    return y + range > 4000.0;
}

/* ------------------------------------------------------------------ */
/*  surfaces                                                           */
/* ------------------------------------------------------------------ */
static const struct { double x0, y0, x1, y1; } TOWNS[] = {
    { -2600, 300, -400, 2200 },          /* Harbor Point */
    { -19800, 2600, -17000, 4400 },      /* Port Alder */
    { 18600, 1900, 19700, 2700 },        /* Saltmarsh */
};
#define NTOWNS ((int)(sizeof TOWNS / sizeof TOWNS[0]))

static int in_town(double x, double y)
{
    int i;
    for (i = 0; i < NTOWNS; i++)
        if (x > TOWNS[i].x0 && x < TOWNS[i].x1 && y > TOWNS[i].y0 && y < TOWNS[i].y1) return 1;
    return 0;
}

int surface_at(double x, double y, int *ap)
{
    int i;
    double h;
    for (i = 0; i < AIRPORT_COUNT; i++)
        if (runway_dist(i, x, y, NULL, NULL) <= 0) { if (ap) *ap = i; return SURF_RUNWAY; }
    if (is_water(x, y)) return SURF_WATER;
    if (y < coast_y(x) + 70.0 || (bay_val(x, y) < 1.10 && island_val(x, y) >= 1.0) || (island_val(x, y) > 0.72 && island_val(x, y) < 1.0))
        return SURF_BEACH;
    for (i = 0; i < AIRPORT_COUNT; i++)              /* mown grass around every field */
        if (runway_dist(i, x, y, NULL, NULL) < 120.0) return SURF_GRASS;
    if (in_town(x, y)) return SURF_TOWN;
    h = hills(x, y);
    if (h > 1050.0) return SURF_ROCK;
    if (y > 4500.0) return vnoise(x / 600.0, y / 600.0) > 0.42 ? SURF_FOREST : SURF_GRASS;
    if (vnoise(x / 700.0 + 31, y / 700.0) > 0.68) return SURF_FOREST;
    return SURF_FIELD;
}

uint8_t ground_color(double x, double y, double dist, int night, double t)
{
    int ap = 0, s = surface_at(x, y, &ap);
    int near = dist < 2500.0;
    /* far runways are drawn a little wider than they are, or at this
     * resolution they vanish until you're nearly on them */
    if (s != SURF_RUNWAY && dist > 400.0 && dist < 9000.0) {
        int i;
        for (i = 0; i < AIRPORT_COUNT; i++) {
            double rd = runway_dist(i, x, y, NULL, NULL);
            if (rd < dist * 0.012) return night ? (dist < 1800 ? DGRAY : BLACK) : (rd > dist * 0.007 ? GRAY : DGRAY);
        }
    }
    if (night) {
        if (s == SURF_WATER) return (near && (hash2((int)(x / 9), (int)(y / 9 + t * 2)) & 63) == 0) ? DGRAY : BLUE;
        if (s == SURF_RUNWAY) return dist < 1800 ? DGRAY : BLACK;
        return BLACK;
    }
    switch (s) {
        case SURF_WATER:
            if (dist < 1200.0 && (hash2((int)floor(x / 12.0), (int)floor(y / 12.0 + t * 0.7)) & 127) == 0) return LCYAN;
            return BLUE;
        case SURF_BEACH:  return YELLOW;
        case SURF_GRASS:  return GREEN;
        case SURF_ROCK:   return vnoise(x / 160.0, y / 160.0) > 0.58 ? DGRAY : GRAY;      /* scree and shadow */
        case SURF_FOREST: return near && vnoise(x / 70.0 + 9, y / 70.0) > 0.62 ? BLACK : GREEN;
        case SURF_TOWN: {
            double bx = fmod(fabs(x), 120.0), by = fmod(fabs(y), 120.0);
            if (!near) return DGRAY;
            if (bx < 14 || by < 14) return DGRAY;
            switch (hash2((int)floor(x / 120.0), (int)floor(y / 120.0)) % 4) {
                case 0: return RED;
                case 1: return GRAY;
                case 2: return BROWN;
                default: return LGREEN;     /* a park */
            }
        }
        case SURF_RUNWAY: {
            const Airport *a = &g_ap[ap];
            double al, ac, w;
            runway_dist(ap, x, y, &al, &ac);
            w = a->wid / 2;
            if (dist > 3500) return DGRAY;
            /* markings are widened with distance so they stay visible */
            if (fabs(ac) > w - fmax(1.0, dist * 0.004)) return WHITE;                          /* edge lines */
            if ((al < 28 || al > a->len - 28) && fabs(ac) < w - 3) return ((int)floor((ac + w) / 3.0) & 1) ? WHITE : DGRAY;   /* piano keys */
            if (fabs(ac) < fmax(0.6, dist * 0.003) && fmod(al, 60.0) < 30.0) return WHITE;     /* center line */
            if (((al > 300 && al < 350) || (al > a->len - 350 && al < a->len - 300)) && fabs(ac) > w * 0.35 && fabs(ac) < w * 0.75) return WHITE;  /* aiming points */
            return DGRAY;
        }
        default: {
            uint32_t hcell = hash2((int)floor(x / 420.0), (int)floor(y / 300.0));
            if (!near) return GREEN;
            switch (hcell % 20) {
                case 0: case 1: case 2: case 3: return BROWN;
                case 4: case 5: case 6: case 7: case 8: return LGREEN;
                case 9: return YELLOW;
                default: return GREEN;
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/*  full color                                                         */
/* ------------------------------------------------------------------ */
const double SUN_X = -0.55, SUN_Y = -0.62, SUN_Z = 0.56;        /* about 230 degrees, 34 up */

static uint32_t rgb(double r, double g, double b)
{
    int R = (int)(r + 0.5), G = (int)(g + 0.5), B = (int)(b + 0.5);
    R = R < 0 ? 0 : R > 255 ? 255 : R; G = G < 0 ? 0 : G > 255 ? 255 : G; B = B < 0 ? 0 : B > 255 ? 255 : B;
    return TC(R, G, B);
}

static uint32_t scale(const double c[3], double k) { return rgb(c[0] * k, c[1] * k, c[2] * k); }

/* the patchwork: each field its own crop */
static const double CROPS[6][3] = {
    { 104, 150, 62 }, { 76, 128, 52 }, { 198, 176, 92 }, { 132, 100, 64 }, { 132, 170, 78 }, { 170, 168, 84 } };

uint32_t ground_rgb(double x, double y, double dist, int night, double t)
{
    int ap = 0, s = surface_at(x, y, &ap);
    double c[3] = { 90, 140, 60 }, k = 1.0;
    int near = dist < 3000.0;
    if (s != SURF_RUNWAY && dist > 400.0 && dist < 9000.0) {          /* far runways stay visible (as above) */
        int i;
        for (i = 0; i < AIRPORT_COUNT; i++)
            if (runway_dist(i, x, y, NULL, NULL) < dist * 0.010) return night ? rgb(26, 26, 32) : rgb(84, 86, 92);
    }
    switch (s) {
        case SURF_WATER: {
            double depth = fmin(1.0, fabs(y - coast_y(x)) / 900.0), n = vnoise(x / 60.0, y / 60.0 + t * 0.05);
            if (bay_val(x, y) < 1.0) depth = fmin(depth, fmin(1.0, (1.0 - bay_val(x, y)) * 2.0 + 0.15));
            c[0] = 24 + 26 * (1 - depth); c[1] = 70 + 60 * (1 - depth); c[2] = 118 + 30 * (1 - depth);
            k = 0.92 + 0.12 * n;
            if (night) return rgb(8 + 6 * n, 14 + 8 * n, 34 + 12 * n);
            if (dist < 1500.0 && (hash2((int)floor(x / 10.0), (int)floor(y / 10.0 + t * 0.7)) & 63) == 0) return rgb(220, 236, 244);   /* glints */
            break;
        }
        case SURF_BEACH:  c[0] = 218; c[1] = 200; c[2] = 146; k = 0.94 + 0.1 * vnoise(x / 40.0, y / 40.0); break;
        case SURF_GRASS:  c[0] = 96; c[1] = 152; c[2] = 66; k = 0.95 + 0.08 * ((int)floor(x / 14.0) & 1); break;   /* mown stripes */
        case SURF_ROCK:   c[0] = 132; c[1] = 122; c[2] = 108; k = 0.80 + 0.35 * vnoise(x / 120.0, y / 120.0); break;
        case SURF_FOREST: {
            double n = vnoise(x / 45.0 + 9, y / 45.0);
            c[0] = 40; c[1] = 86; c[2] = 42;
            k = near ? 0.70 + 0.45 * n : 0.88;
            break;
        }
        case SURF_TOWN: {
            double bx = fmod(fabs(x), 120.0), by = fmod(fabs(y), 120.0);
            if (!near) { c[0] = 128; c[1] = 118; c[2] = 112; break; }
            if (bx < 14 || by < 14) { c[0] = 74; c[1] = 74; c[2] = 80; break; }        /* streets */
            switch (hash2((int)floor(x / 120.0), (int)floor(y / 120.0)) % 5) {
                case 0: c[0] = 176; c[1] = 82; c[2] = 60; break;    /* tiled roofs */
                case 1: c[0] = 112; c[1] = 114; c[2] = 124; break;  /* slate */
                case 2: c[0] = 160; c[1] = 150; c[2] = 134; break;  /* concrete */
                case 3: c[0] = 150; c[1] = 96; c[2] = 70; break;
                default: c[0] = 92; c[1] = 150; c[2] = 70; break;   /* a park */
            }
            k = (bx < 22 || by < 22) ? 0.72 : 1.0;                 /* the shady side of each block */
            break;
        }
        case SURF_RUNWAY: {
            const Airport *a = &g_ap[ap];
            double al, ac, w;
            int white = 0;
            runway_dist(ap, x, y, &al, &ac);
            w = a->wid / 2;
            if (dist < 3500) {
                if (fabs(ac) > w - fmax(1.0, dist * 0.004)) white = 1;
                else if ((al < 28 || al > a->len - 28) && fabs(ac) < w - 3) white = ((int)floor((ac + w) / 3.0) & 1);
                else if (fabs(ac) < fmax(0.6, dist * 0.003) && fmod(al, 60.0) < 30.0) white = 1;
                else if (((al > 300 && al < 350) || (al > a->len - 350 && al < a->len - 300)) && fabs(ac) > w * 0.35 && fabs(ac) < w * 0.75) white = 1;
            }
            if (night) return white && dist < 900 ? rgb(70, 70, 74) : rgb(22, 22, 28);
            if (white) return rgb(232, 232, 228);
            {   /* asphalt, darker down the middle where the tires run */
                double wear = 1.0 - 0.12 * exp(-(ac / (w * 0.35)) * (ac / (w * 0.35)));
                return rgb(78 * wear, 80 * wear, 86 * wear);
            }
        }
        default: {                                     /* farmland */
            double fx = x / 420.0, fy = y / 300.0;
            uint32_t h = hash2((int)floor(fx), (int)floor(fy));
            double ex = (fx - floor(fx)) * 420.0, ey = (fy - floor(fy)) * 300.0;
            const double *cr = CROPS[h % 6];
            c[0] = cr[0]; c[1] = cr[1]; c[2] = cr[2];
            k = 0.94 + 0.10 * vnoise(x / 90.0, y / 90.0);
            if (near && (ex < 7 || ey < 7)) { c[0] = 52; c[1] = 92; c[2] = 42; k = 1.0; }    /* hedgerows */
            else if (near && (h & 0x100) && ((int)floor((h & 0x200 ? ex : ey) / 9.0) & 1)) k *= 0.93;   /* furrows */
            break;
        }
    }
    if (night) return scale(c, 0.10);
    if (y > 3500.0 && s != SURF_WATER) {                  /* hillsides: lit by the sun, or in shade */
        double hx = ground_h(x + 25, y) - ground_h(x - 25, y), hy = ground_h(x, y + 25) - ground_h(x, y - 25);
        double nx = -hx / 50.0, ny = -hy / 50.0, len = sqrt(nx * nx + ny * ny + 1);
        double lit = (nx * SUN_X + ny * SUN_Y + SUN_Z) / len;
        k *= 0.55 + 0.75 * fmax(0.0, lit);
    }
    return scale(c, k);
}

/* ------------------------------------------------------------------ */
/*  close detail (the HD view)                                         */
/* ------------------------------------------------------------------ */
/* how much of a feature `size` meters across shows at px meters a spot */
static double shows(double size, double px) { return clamp01(2.0 - px / (size * 0.45)); }
static void put3(float c[3], double r, double g, double b) { c[0] = (float)r; c[1] = (float)g; c[2] = (float)b; }
static void mul3(float c[3], double k) { c[0] *= (float)k; c[1] *= (float)k; c[2] *= (float)k; }
static void mix3(float c[3], double r, double g, double b, double t)
{
    c[0] += (float)((r - c[0]) * t); c[1] += (float)((g - c[1]) * t); c[2] += (float)((b - c[2]) * t);
}

/* Round tree crowns, one to a `cell` meter square (chance in 256), lit from
 * the south-west with a shadow to the north-east.  1: a crown (k its light),
 * -1: shadow, 0: between them. */
static int crown(double x, double y, double cell, int chance, double *k)
{
    int cx = (int)floor(x / cell), cy = (int)floor(y / cell), i, j, hit = 0;
    double best = 1.0;
    for (j = -1; j <= 1; j++) for (i = -1; i <= 1; i++) {
        uint32_t h = hash2(cx + i + 7919, cy + j - 4409);
        double r, dx, dy, d;
        if ((int)(h & 255) >= chance) continue;
        r = cell * (0.38 + 0.20 * ((h >> 8) & 255) / 255.0);
        dx = (x - (cx + i + 0.25 + 0.5 * ((h >> 16) & 255) / 255.0) * cell) / r;
        dy = (y - (cy + j + 0.25 + 0.5 * (h >> 24) / 255.0) * cell) / r;
        d = dx * dx + dy * dy;
        if (d < best) { best = d; hit = 1; *k = 1.02 - 0.30 * (dx + dy) - 0.30 * d + 0.14 * (((h >> 12) & 15) / 15.0 - 0.5); }
        if (!hit) { dx -= 0.75; dy -= 0.75; if (dx * dx + dy * dy < 0.9) hit = -1; }
    }
    return hit;
}

/* 3 x 5 numerals, painted on the runway ends */
static int numeral(int d, double u, double v)          /* u 0-1 left to right, v 0-1 bottom to top */
{
    static const unsigned char ROWS[10][5] = {
        {7,5,5,5,7}, {2,6,2,2,7}, {7,1,7,4,7}, {7,1,7,1,7}, {5,5,7,1,1}, {7,4,7,1,7}, {7,4,7,5,7}, {7,1,1,2,2}, {7,5,7,5,7}, {7,5,7,1,7} };
    int col = (int)(u * 3), row = 4 - (int)(v * 5);
    if (u < 0 || v < 0 || col > 2 || row < 0 || row > 4) return 0;
    return (ROWS[d][row] >> (2 - col)) & 1;
}

static void runway_detail(int ap, double x, double y, double px, float c[3])
{
    const Airport *a = &g_ap[ap];
    double al, ac, w = a->wid / 2, end, side, n = vnoise(x / 3.0, y / 3.0);
    int white = 0, e;
    runway_dist(ap, x, y, &al, &ac);
    e = al > a->len / 2;                                /* which end we're nearer, seen landing on it */
    end = e ? a->len - al : al; side = e ? -ac : ac;
    if (fabs(ac) > w - 1.2 && fabs(ac) < w - 0.3) white = 1;
    else if (end > 6 && end < 36 && fabs(ac) < w - 2 && fabs(ac) > 0.8) white = ((int)floor((fabs(ac) - 0.8) / 1.7) & 1) == 0;
    else if (end > 44 && end < 56) {
        int num = (int)floor(fmod(a->hdg + (e ? 180 : 0), 360.0) / 10.0 + 0.5);
        if (!num) num = 36;
        if (side < 0) white = numeral(num / 10, (side + 5.0) / 4.0, (end - 44) / 12.0);
        else white = numeral(num % 10, (side - 1.0) / 4.0, (end - 44) / 12.0);
    } else if (fabs(ac) < 0.45 && end > 66 && fmod(al, 50.0) < 30.0) white = 1;
    else if (a->len > 700 && end > 300 && end < 345 && fabs(ac) > w * 0.30 && fabs(ac) < w * 0.62) white = 1;
    {
        double wear = 1.0 - 0.16 * exp(-(ac / (w * 0.35)) * (ac / (w * 0.35))) * (0.6 + 0.8 * vnoise(al / 60.0, ac / 1.5));
        double grain = 1.0 + (n - 0.5) * 0.16 * shows(3, px);
        put3(c, 80 * wear * grain, 82 * wear * grain, 88 * wear * grain);
        if (fmod(al, 90.0) < 0.5) mul3(c, 0.82);        /* the joints */
    }
    if (white) mix3(c, 232, 232, 226, 0.92 - 0.25 * n);
    else if (end > 60 && end < 420 && fabs(fabs(ac) - w * 0.2) < w * 0.12) mix3(c, 34, 34, 38, 0.35 * vnoise(al / 25.0, ac / 0.7));   /* rubber */
}

static void field_detail(double x, double y, double px, float c[3])
{
    double fx = x / 420.0, fy = y / 300.0, ex, ey, k, hw, d;
    uint32_t h = hash2((int)floor(fx), (int)floor(fy));
    const double *cr = CROPS[h % 6];
    ex = (fx - floor(fx)) * 420.0; ey = (fy - floor(fy)) * 300.0;
    put3(c, cr[0], cr[1], cr[2]);
    k = 0.88 + 0.14 * vnoise(x / 90.0, y / 90.0) + 0.10 * vnoise(x / 23.0, y / 23.0) * shows(23, px) + 0.08 * (vnoise(x / 3.1, y / 3.1) - 0.5) * 2 * shows(3.1, px);
    {   /* rows of crop, and the tracks of the tractor every so often */
        double v = (h & 0x200) ? ex : ey;
        k *= 1.0 - 0.13 * shows(5, px) * (0.5 + 0.5 * cos(v * 2 * 3.14159265 / 5.0)) * ((h & 0x100) ? 1.0 : 0.35);
        if (fmod(v, 36.0) < 1.6) k *= 1.0 - 0.16 * shows(6, px);
    }
    mul3(c, k);
    if (h % 6 == 3 || h % 6 == 2) mix3(c, 120, 150, 70, 0.25 * vnoise(x / 60.0 + 3, y / 60.0));       /* weeds in the stubble */
    /* a tree here and there in the pastures */
    if (h % 6 < 2 && px < 12) {
        double cl;
        int t = crown(x, y, 34.0, 26, &cl);
        double a = shows(12, px);
        if (t > 0) mix3(c, 52 * cl, 96 * cl, 44 * cl, a);
        else if (t < 0) mix3(c, 34, 62, 30, 0.6 * a);
    }
    /* hedgerows: uneven, with a shadow on the side away from the sun */
    hw = 3.6 + 2.4 * vnoise(x / 11.0, y / 11.0);
    d = fmin(fmin(ex, 420.0 - ex), fmin(ey, 300.0 - ey));
    if ((ex < hw * 0.6 || ey < hw * 0.6 || 420.0 - ex < hw * 0.6 || 300.0 - ey < hw * 0.6) && d < 6) {
        double leaf = 0.78 + 0.5 * vnoise(x / 2.4, y / 2.4) * shows(2.4, px);
        mix3(c, 50 * leaf, 92 * leaf, 42 * leaf, fmin(1.0, 9.0 / (px + 6.0)));
    } else if (ex < hw * 0.6 + 4.0 || ey < hw * 0.6 + 4.0) mul3(c, 1.0 - 0.32 * shows(8, px));
}

static void town_detail(double x, double y, double px, float c[3])
{
    double bx = x / 120.0, by = y / 120.0, lx, ly, u, v, a = shows(16, px);
    uint32_t hb = hash2((int)floor(bx), (int)floor(by)), h;
    lx = (bx - floor(bx)) * 120.0; ly = (by - floor(by)) * 120.0;
    put3(c, 128, 124, 112);                                          /* the town from far away */
    if (lx < 11 || ly < 11) {                                        /* streets: asphalt, pavements, a white line */
        double s = lx < 11 && ly < 11 ? 5.5 : lx < 11 ? lx : ly;
        float r[3];
        put3(r, 84, 85, 90);
        if (s < 1.6 || s > 9.4) put3(r, 158, 155, 148);
        else if (fabs(s - 5.5) < 0.3 && fmod(lx < 11 ? ly : lx, 8.0) < 4 && !(lx < 11 && ly < 11)) put3(r, 214, 212, 204);
        mix3(c, r[0], r[1], r[2], a);
        return;
    }
    if (hb % 6 == 0) {                                               /* a park */
        double cl;
        int t = crown(x, y, 13.0, 110, &cl);
        float g[3];
        put3(g, 98, 152, 72);
        mul3(g, 0.92 + 0.16 * vnoise(x / 4.0, y / 4.0));
        if (t > 0) put3(g, 54 * cl, 102 * cl, 46 * cl); else if (t < 0) mul3(g, 0.66);
        mix3(c, g[0], g[1], g[2], a);
        return;
    }
    {   /* houses, 4 x 4 to a block, in gardens; or a few big sheds */
        double lot = hb % 6 == 1 ? 54.5 : 27.25, qx = (lx - 11) / lot, qy = (ly - 11) / lot, hw, hh;
        static const double ROOF[5][3] = { { 178, 84, 60 }, { 156, 70, 54 }, { 110, 112, 122 }, { 190, 116, 78 }, { 134, 122, 110 } };
        const double *rf;
        float g[3];
        h = hash2((int)floor(bx) * 8 + (int)qx, (int)floor(by) * 8 + (int)qy + 555);
        u = (qx - floor(qx)) * lot; v = (qy - floor(qy)) * lot;
        hw = lot * (0.28 + 0.10 * ((h >> 4) & 15) / 15.0); hh = lot * (0.24 + 0.10 * ((h >> 8) & 15) / 15.0);
        u -= lot / 2; v -= lot / 2;
        rf = ROOF[h % 5];
        put3(g, 94, 142, 70);
        mul3(g, 0.90 + 0.2 * vnoise(x / 3.0, y / 3.0));
        if (fabs(u) < hw && fabs(v) < hh) {
            int along = (h >> 12) & 1;
            double k = (along ? v : u) < 0 ? 1.12 : 0.80;            /* the sunny and the shady slope */
            if (hb % 6 == 1) { put3(g, 168, 172, 178); k = 0.95 + 0.06 * ((int)floor(u / 3) & 1); }
            else put3(g, rf[0], rf[1], rf[2]);
            mul3(g, k);
        } else if (fabs(u - 4) < hw && fabs(v - 4) < hh) mul3(g, 0.60);   /* its shadow */
        else {
            double cl;
            int t = crown(x, y, 9.0, 40, &cl);
            if (t > 0) put3(g, 56 * cl, 104 * cl, 46 * cl);
        }
        mix3(c, g[0], g[1], g[2], a);
    }
}

int ground_detail(double x, double y, double px, float c[3])
{
    int ap = 0, s = surface_at(x, y, &ap);
    double k = 1.0;
    /* woods and rock have ragged edges, not straight ones */
    if (s == SURF_FOREST || s == SURF_FIELD || s == SURF_ROCK || (s == SURF_GRASS && y > 4400)) {
        double j = 90.0 * (vnoise(x / 70.0, y / 70.0) - 0.5) + 26.0 * (vnoise(x / 17.0, y / 17.0) - 0.5) * shows(17, px);
        int s2 = surface_at(x + j, y + j, NULL);
        if (s2 == SURF_FOREST || s2 == SURF_FIELD || s2 == SURF_ROCK || s2 == SURF_GRASS) s = s2;
    }
    switch (s) {
        case SURF_WATER: {
            double off = coast_y(x) - y, b = bay_val(x, y), depth = off > 0 ? fmin(1.0, off / 900.0) : 0.35;
            if (b < 1.0) depth = fmin(depth > 0.35 ? depth : 1.0, fmin(1.0, (1.0 - b) * 2.0 + 0.10));
            put3(c, 20 + 34 * (1 - depth), 66 + 72 * (1 - depth), 112 + 40 * (1 - depth));
            mul3(c, 0.94 + 0.10 * vnoise(x / 140.0, y / 140.0));
            /* surf along the shore */
            {
                double surf = off > 0 && off < 26 ? 1 - off / 26 : 0;
                if (b < 1.0 && b > 0.985 && off < 0) surf = (b - 0.985) / 0.015;
                if (surf > 0) mix3(c, 232, 240, 240, surf * smooth01(0.30, 0.62, vnoise(x / 14.0, y / 6.0)));
            }
            return 1;
        }
        case SURF_BEACH:
            put3(c, 220, 202, 150);
            k = 0.92 + 0.10 * vnoise(x / 40.0, y / 40.0) + 0.08 * vnoise(x / 4.0, y / 4.0) * shows(4, px);
            break;
        case SURF_GRASS: {
            double cut = shows(14, px);
            put3(c, 94, 150, 64);
            k = 0.93 + 0.09 * vnoise(x / 30.0, y / 30.0) + 0.10 * (vnoise(x / 1.7, y / 1.7) - 0.5) * shows(1.7, px);
            if (y < 4400) k += 0.035 * cut * (((int)floor(x / 14.0) & 1) ? 1 : -1);          /* mown stripes */
            else {                                                                                  /* hill pasture: gorse and lone trees */
                double cl;
                int t = px < 14 ? crown(x, y, 26.0, 60, &cl) : 0;
                mix3(c, 150, 146, 78, 0.35 * vnoise(x / 120.0, y / 120.0));
                if (t > 0) { put3(c, 50 * cl, 94 * cl, 44 * cl); k = 1; } else if (t < 0) k *= 0.72;
            }
            break;
        }
        case SURF_ROCK: {
            double n = vnoise(x / 120.0, y / 120.0), m = vnoise(x / 28.0, y / 28.0), f = vnoise(x / 6.0, y / 6.0);
            put3(c, 136, 126, 112);
            k = 0.66 + 0.30 * n + 0.22 * m * shows(28, px) + 0.16 * f * shows(6, px);
            if (m > 0.62) mix3(c, 110, 134, 76, 0.5);
            break;
        }
        case SURF_FOREST: {
            double n = vnoise(x / 45.0 + 9, y / 45.0), a = shows(11, px), cl = 0;
            int t = a > 0 ? crown(x, y, 11.0, 235, &cl) : 0;
            double mean = 0.80 + 0.30 * n, near1 = t > 0 ? cl * (0.92 + 0.3 * n) : 0.42;
            put3(c, 44, 92, 44);
            mix3(c, 74, 104, 44, 0.45 * vnoise(x / 210.0, y / 210.0));                       /* oak among the pine */
            k = mean + (near1 - mean) * a;
            break;
        }
        case SURF_TOWN:   town_detail(x, y, px, c); break;
        case SURF_RUNWAY: runway_detail(ap, x, y, px, c); break;
        default:          field_detail(x, y, px, c); break;
    }
    if (y > 3500.0) {                                    /* hillsides: lit by the sun, or in shade */
        double e = px < 12 ? 12 : px;
        double nx = -(ground_h(x + e, y) - ground_h(x - e, y)) / (2 * e), ny = -(ground_h(x, y + e) - ground_h(x, y - e)) / (2 * e);
        double lit = (nx * SUN_X + ny * SUN_Y + SUN_Z) / sqrt(nx * nx + ny * ny + 1);
        k *= 0.50 + 0.88 * fmax(0.0, lit);
    }
    mul3(c, k);
    return 0;
}

/* ------------------------------------------------------------------ */
/*  set-up                                                             */
/* ------------------------------------------------------------------ */
static int g_cap;
static void add_light(double x, double y, double z, int kind, int color, int idx, int ap, double hdg)
{
    Light *l;
    if (g_nlights == g_cap) {
        int n = g_cap ? g_cap * 2 : 512;
        Light *p = (Light *)realloc(g_lights, sizeof *p * (size_t)n);
        if (!p) return;
        g_lights = p; g_cap = n;
    }
    l = &g_lights[g_nlights++];
    l->x = (float)x; l->y = (float)y; l->z = (float)z;
    l->kind = (uint8_t)kind; l->color = (uint8_t)color; l->idx = (uint8_t)idx; l->ap = (uint8_t)ap; l->hdg = (float)hdg;
}

void world_init(void)
{
    int i, end, k;
    static int done = 0;
    if (done) return;
    done = 1;
    for (i = 0; i < AIRPORT_COUNT; i++) {
        Airport *a = &g_ap[i];
        double h = a->hdg * DEG;
        a->elev = raw_h(a->x + sin(h) * a->len / 2, a->y + cos(h) * a->len / 2);
        if (a->elev < 2) a->elev = 2;
    }
    for (i = 0; i < AIRPORT_COUNT; i++) {
        const Airport *a = &g_ap[i];
        for (end = 0; end < 2; end++) {
            RunwayEnd e;
            double h, sx, sy, rx, ry;
            runway_end(i, end, &e);
            h = e.hdg * DEG; sx = sin(h); sy = cos(h); rx = cos(h); ry = -sin(h);
            for (k = 0; k < 4; k++) {                    /* PAPI, left of the runway */
                double off = -(a->wid / 2 + 14.0 + (3 - k) * 9.0);
                add_light(e.x + sx * 280 + rx * off, e.y + sy * 280 + ry * off, a->elev + 1, LT_PAPI, WHITE, k, i, e.hdg);
            }
            if (!a->lights) continue;
            for (k = -3; k <= 3; k++)                   /* threshold bar */
                add_light(e.x + rx * k * a->wid / 7.0 - sx * 2, e.y + ry * k * a->wid / 7.0 - sy * 2, a->elev + 0.5, LT_THRESH, LGREEN, (uint8_t)end, i, e.hdg);
            for (k = 1; k <= 6; k++) {                  /* approach lights */
                int j;
                for (j = -1; j <= 1; j++)
                    add_light(e.x - sx * k * 75 + rx * j * 4, e.y - sy * k * 75 + ry * j * 4, a->elev + 2, LT_APPROACH, k == 6 ? YELLOW : WHITE, 0, i, e.hdg);
            }
        }
        if (a->lights) {
            double h = a->hdg * DEG, sx = sin(h), sy = cos(h), rx = cos(h), ry = -sin(h), al;
            for (al = 0; al <= a->len + 0.1; al += 60) {
                int side;
                for (side = -1; side <= 1; side += 2) {
                    double off = side * (a->wid / 2 + 2);
                    add_light(a->x + sx * al + rx * off, a->y + sy * al + ry * off, a->elev + 0.5, LT_EDGE, YELLOW, 0, i, a->hdg);
                }
            }
        }
    }
    for (i = 0; i < NTOWNS; i++) {
        uint32_t s = 1234u + (uint32_t)i * 977u;
        for (k = 0; k < 90; k++) {
            double x, y;
            int c;
            s = s * 1664525u + 1013904223u; x = TOWNS[i].x0 + (TOWNS[i].x1 - TOWNS[i].x0) * ((s >> 8) & 0xFFFF) / 65535.0;
            s = s * 1664525u + 1013904223u; y = TOWNS[i].y0 + (TOWNS[i].y1 - TOWNS[i].y0) * ((s >> 8) & 0xFFFF) / 65535.0;
            s = s * 1664525u + 1013904223u; c = (s >> 20) % 10;
            add_light(x, y, raw_h(x, y) + 4, LT_TOWN, c < 6 ? YELLOW : c < 9 ? WHITE : LRED, 0, 0, 0);
        }
    }
}
