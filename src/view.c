/* ANetFLIGHT -- the views.  See view.h.
 *
 * The cockpit view casts a ray through every pixel: down to the ground
 * (marched over the hills, a flat plane elsewhere), up into the sky or a
 * cloud layer.  Lights and the PAPI are projected afterwards as points. */
#include "view.h"
#include "gfx.h"
#include "term.h"
#include <math.h>
#include <string.h>

#define FX 100.0
#define CY     13.0            /* the row straight ahead (more ground than sky) */
#define FAR    26000.0
#define CLOUD_FAR 11000.0      /* scattered cloud beyond this would only be streaks */

typedef struct { double x, y, z; } V3;
static V3 v3(double x, double y, double z) { V3 v; v.x = x; v.y = y; v.z = z; return v; }
static double dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

static uint8_t fog_color(const Weather *w) { return w->night ? BLACK : w->clouds == 2 || w->rain ? GRAY : LBLUE; }

/* Solid bands, no dithering: at two pixels per character a dither is a
 * checkerboard that crawls as the view moves. */
static uint8_t sky_color(const Weather *w, double e, double eye_z, V3 d)
{
    if (w->clouds == 2 && w->ceiling > 0 && eye_z < w->ceiling) return w->night ? BLACK : (w->rain ? DGRAY : GRAY);
    if (w->night) {
        if (e < 0.03) return BLUE;
        if ((hash2((int)floor(d.x * 300), (int)floor(d.y * 300 + d.z * 211)) & 255) == 0) return e > 0.3 ? WHITE : GRAY;
        return BLACK;
    }
    if (e < 0.025) return LCYAN;
    if (e < 0.40) return LBLUE;
    return BLUE;
}

/* The colour of a ground pixel.  Far away one pixel covers a lot of
 * ground: a single sample there picks a different field, shore or runway
 * edge every frame and the picture crawls.  Beyond NEAR_ONE the pixel takes
 * the colour most of four samples across its footprint agree on (the
 * centre's wins a tie), on a plane at the height the centre ray hit. */
#define NEAR_ONE 900.0
static uint8_t ground_pixel(V3 eye, V3 d, double tg, double a, double b, V3 f, V3 r, V3 u, int night, double t)
{
    static const double OFF[4][2] = { { -0.25, -0.25 }, { 0.25, -0.25 }, { -0.25, 0.25 }, { 0.25, 0.25 } };
    double hz = eye.z + d.z * tg;
    uint8_t c0 = ground_color(eye.x + d.x * tg, eye.y + d.y * tg, tg, night, t), cs[4];
    int k, n = 0, best = 0, bestn = 0;
    if (tg < NEAR_ONE) return c0;
    for (k = 0; k < 4; k++) {
        double sa = a + OFF[k][0] / FX, sb = b + OFF[k][1] / FX, len, ts;
        V3 e = v3(f.x + r.x * sa + u.x * sb, f.y + r.y * sa + u.y * sb, f.z + r.z * sa + u.z * sb);
        len = sqrt(dot(e, e));
        e.x /= len; e.y /= len; e.z /= len;
        if (e.z > -1e-5) continue;                       /* above the horizon */
        ts = (hz - eye.z) / e.z;
        if (ts <= 0 || ts > FAR) continue;
        cs[n++] = ground_color(eye.x + e.x * ts, eye.y + e.y * ts, ts, night, t);
    }
    for (k = 0; k < n; k++) {
        int m, votes = 0;
        for (m = 0; m < n; m++) votes += cs[m] == cs[k];
        votes += cs[k] == c0;
        if (votes > bestn) { bestn = votes; best = cs[k]; }
    }
    if (!n || bestn <= 2) return c0;                    /* no clear majority: the centre */
    return (uint8_t)best;
}

/* distance along the unit ray from eye to the ground, or -1 */
static double hit_ground(V3 eye, V3 d, int hilly, double flat_h)
{
    double t0, t1, t, step, prev;
    int k;
    if (!hilly) {
        if (d.z >= -1e-4) return -1;
        t = (eye.z - flat_h) / -d.z;
        return t < FAR ? t : -1;
    }
    /* between the highest hilltop and the sea */
    if (d.z < 0) {
        t0 = eye.z > 1400 ? (eye.z - 1400) / -d.z : 0;
        t1 = eye.z / -d.z;
        if (t1 > FAR) t1 = FAR;
    } else {
        if (eye.z > 1400 || d.z > 0.2) return -1;
        t0 = 0;
        t1 = d.z > 0 ? fmin(FAR, (1400 - eye.z) / d.z) : FAR;
    }
    if (t0 >= t1) return -1;
    prev = t0;
    step = 8.0;
    for (k = 0, t = t0 + step; k < 90 && prev < t1; k++) {
        double px = eye.x + d.x * t, py = eye.y + d.y * t, pz = eye.z + d.z * t;
        if (pz <= ground_h(px, py)) {
            double lo = prev, hi = t;
            int b;
            for (b = 0; b < 5; b++) {
                double mid = (lo + hi) / 2;
                if (eye.z + d.z * mid <= ground_h(eye.x + d.x * mid, eye.y + d.y * mid)) hi = mid; else lo = mid;
            }
            return hi;
        }
        prev = t;
        step = fmax(8.0, t * 0.07);
        t += step;
        if (t > t1) t = t1 + 0.01;
    }
    return -1;
}

static void plot(int x, int y, uint8_t c)
{
    if (x >= 0 && x < PX_W && y >= 0 && y < PX_H) g_px[y][x] = c;
}

/* projects a world point; returns the distance in front, 0 if behind */
static double project(V3 eye, V3 f, V3 r, V3 u, double x, double y, double z, int *px, int *py)
{
    V3 v = v3(x - eye.x, y - eye.y, z - eye.z);
    double zf = dot(v, f);
    if (zf < 2) return 0;
    *px = (int)floor(39.5 + dot(v, r) / zf * FX + 0.5);
    *py = (int)floor(CY - dot(v, u) / zf * FX + 0.5);
    return zf;
}

static double wrap_deg(double a) { while (a > 180) a -= 360; while (a < -180) a += 360; return a; }

static void draw_lights(const Sim *s, const Weather *w, V3 eye, V3 f, V3 r, V3 u)
{
    int i, px, py;
    int lit = w->night || w->vis < 4000 || (w->clouds == 2 && w->rain);
    double vmax = w->vis * 1.6;
    (void)s;
    for (i = 0; i < g_nlights; i++) {
        const Light *l = &g_lights[i];
        double dx = l->x - eye.x, dy = l->y - eye.y, dist = sqrt(dx * dx + dy * dy);
        uint8_t c = l->color;
        if (dist > vmax || dist > 15000) continue;
        if (l->kind == LT_TOWN && !w->night) continue;
        if ((l->kind == LT_EDGE || l->kind == LT_APPROACH || l->kind == LT_THRESH) && !lit) continue;
        if (l->kind == LT_PAPI) {
            /* the four units drawn side by side, outermost on the left */
            double h = l->hdg * DEG, ang, before;
            int k;
            if (l->idx != 0) continue;
            before = -(dx * sin(h) + dy * cos(h));       /* > 0: we are on the approach side */
            if (before < 50 || dist > (w->night ? 9000 : 6000)) continue;
            if (fabs(dx * cos(h) - dy * sin(h)) > before * 0.6) continue;
            ang = atan2(eye.z - l->z, dist) / DEG;
            if (!project(eye, f, r, u, l->x, l->y, l->z, &px, &py)) continue;
            {
                /* the bar ends just left of the runway's left edge, wherever that projects */
                RunwayEnd e;
                double al, ac, rx = cos(h), ry = -sin(h);   /* to the right of the landing direction */
                int ex, ey, end;
                for (end = 0; end < 2; end++) { runway_end(l->ap, end, &e); if (fabs(wrap_deg(e.hdg - l->hdg)) < 1) break; }
                runway_local(&e, l->x, l->y, &al, &ac);
                if (project(eye, f, r, u, l->x + rx * (-ac - g_ap[l->ap].wid / 2), l->y + ry * (-ac - g_ap[l->ap].wid / 2), l->z, &ex, &ey) && ex - 1 < px)
                    px = ex - 1;
            }
            for (k = 0; k < 4; k++) plot(px - 3 + k, py, ang > g_ap[l->ap].gs - 0.5 + k * 0.333 ? WHITE : LRED);
            continue;
        }
        if (l->kind == LT_THRESH) {
            double h = l->hdg * DEG;
            c = (-(dx * sin(h) + dy * cos(h)) > 0) ? LGREEN : LRED;   /* green as you approach, red at the far end */
        }
        if (!project(eye, f, r, u, l->x, l->y, l->z, &px, &py)) continue;
        plot(px, py, c);
    }
}

static void draw_rain(double t)
{
    int i;
    uint32_t s = (uint32_t)(t * 12.5) * 2654435761u;
    for (i = 0; i < 30; i++) {
        int x, y;
        s = s * 1664525u + 1013904223u; x = (int)((s >> 8) % PX_W);
        s = s * 1664525u + 1013904223u; y = (int)((s >> 8) % (PX_H - 2));
        plot(x, y, GRAY); plot(x, y + 1, DGRAY);
    }
}

static void cockpit_frame(const Sim *s, int hud, V3 eye, V3 f, V3 r, V3 u)
{
    int j, x, px, py;
    /* the cowling over the engine */
    for (j = PX_H - 4; j < PX_H; j++) {
        int half = 7 + (j - (PX_H - 4)) * 5;
        for (x = 40 - half; x < 40 + half; x++)
            plot(x, j, (x == 40 - half || x == 40 + half - 1 || j == PX_H - 4) ? DGRAY : s->pl->c_main == WHITE ? GRAY : s->pl->c_main);
    }
    /* the fixed reference: a little "-v-" straight ahead */
    plot(34, (int)CY, YELLOW); plot(35, (int)CY, YELLOW); plot(36, (int)CY, YELLOW);
    plot(43, (int)CY, YELLOW); plot(44, (int)CY, YELLOW); plot(45, (int)CY, YELLOW);
    if (hud && (s->vx * s->vx + s->vy * s->vy) > 25) {
        /* the flight-path marker: where the aeroplane is actually going */
        if (project(eye, f, r, u, eye.x + s->vx * 50, eye.y + s->vy * 50, eye.z + s->vz * 50, &px, &py)) {
            /* a ring with wings and a fin: -o- */
            static const signed char M[][2] = { {-1,0},{1,0},{0,-1},{0,1},{-2,0},{2,0},{-3,0},{3,0},{0,-2} };
            uint8_t under[9];
            int k;
            for (k = 0; k < 9; k++) {
                int x = px + M[k][0], y = py + M[k][1];
                under[k] = (x >= 0 && x < PX_W && y >= 0 && y < PX_H) ? g_px[y][x] : BLACK;
            }
            /* bright green over dark ground, dark green over bright sky or
             * cloud (a character cell can't hold two bright colours), one
             * shade for the whole marker */
            {
                int bright = 0;
                for (k = 0; k < 9; k++) bright += under[k] >= 8;
                for (k = 0; k < 9; k++) plot(px + M[k][0], py + M[k][1], bright > 4 ? GREEN : LGREEN);
            }
        }
    }
}

void view_cockpit(const Sim *s, const Weather *w, int hud, double t)
{
    double ch = cos(s->hdg), sh = sin(s->hdg), cp = cos(s->theta), sp = sin(s->theta), cr = cos(s->phi), sr = sin(s->phi);
    V3 f = v3(sh * cp, ch * cp, sp), r0 = v3(ch, -sh, 0), u0 = v3(-sh * sp, -ch * sp, cp), r, u, eye;
    int i, j, hilly, in_cloud;
    double flat_h, row_t[PX_W];
    r = v3(r0.x * cr - u0.x * sr, r0.y * cr - u0.y * sr, r0.z * cr - u0.z * sr);
    u = v3(u0.x * cr + r0.x * sr, u0.y * cr + r0.y * sr, u0.z * cr + r0.z * sr);
    eye = v3(s->x, s->y, s->z + s->pl->eye);
    hilly = world_hilly(s->x, s->y, 26000);
    flat_h = ground_h(s->x, s->y);
    if (flat_h > 20) flat_h = 4;
    in_cloud = w->clouds == 2 && w->ceiling > 0 && eye.z > w->ceiling && eye.z < w->ceiling + 300;

    for (j = 0; j < PX_H; j++) {
        for (i = 0; i < PX_W; i++) {
            double a = (i - 39.5) / FX, b = (CY - j) / FX, len, tg, dist;
            V3 d = v3(f.x + r.x * a + u.x * b, f.y + r.y * a + u.y * b, f.z + r.z * a + u.z * b);
            uint8_t c;
            if (in_cloud) { g_px[j][i] = GRAY; continue; }
            len = sqrt(dot(d, d));
            d.x /= len; d.y /= len; d.z /= len;
            /* hilly ground costs a ray march: share it between pairs of pixels */
            if (hilly && (i & 1)) tg = row_t[i - 1] < 0 ? -1 : row_t[i - 1];
            else tg = hit_ground(eye, d, hilly, flat_h);
            row_t[i] = tg;
            /* the cloud layer, from above or below */
            if (w->clouds && w->ceiling > 0) {
                double tc = (w->ceiling - eye.z) / (fabs(d.z) > 1e-4 ? d.z : 1e-4);
                /* scattered cloud is drawn only out to CLOUD_FAR: further off,
                 * a pixel spans more than a whole cloud and they break up
                 * into streaks along the horizon */
                if (tc > 0 && tc < (w->clouds == 2 ? FAR : CLOUD_FAR) && (tg < 0 || tc < tg)) {
                    double cx = eye.x + d.x * tc, cy = eye.y + d.y * tc;
                    double cn = w->clouds == 2 ? 1.0 : vnoise(cx / 1100.0, cy / 1100.0);
                    /* far clouds thin to their cores before CLOUD_FAR, so
                     * none is cut off by the limit */
                    double edge = 0.64 + 0.14 * fmin(1.0, fmax(0.0, (tc - 6000.0) / (CLOUD_FAR - 6000.0)));
                    if (w->clouds == 2 || cn > edge) {
                        /* sunlit white, with a grey base seen from underneath */
                        c = w->night ? (cn > 0.70 ? DGRAY : BLACK) : (eye.z > w->ceiling || cn < edge + 0.06) ? WHITE : GRAY;
                        if (w->clouds == 2 && eye.z < w->ceiling) c = sky_color(w, d.z, eye.z, d);
                        if (tc > w->vis) c = fog_color(w);
                        g_px[j][i] = c;
                        continue;
                    }
                }
            }
            if (tg < 0) { g_px[j][i] = sky_color(w, d.z, eye.z, d); continue; }
            dist = tg;
            if (dist > w->vis * 0.8) { g_px[j][i] = fog_color(w); continue; }
            c = ground_pixel(eye, d, tg, a, b, f, r, u, w->night, t);
            g_px[j][i] = c;
        }
    }
    draw_lights(s, w, eye, f, r, u);
    if (w->rain) draw_rain(t);
    cockpit_frame(s, hud, eye, f, r, u);
}

/* ------------------------------------------------------------------ */
/*  side view                                                          */
/* ------------------------------------------------------------------ */
static double g_scale = 4.0;

static void plane_sprite(const Sim *s, int X, int Y, int facing, int frame)
{
    double dx = cos(s->theta) * facing, dy = -sin(s->theta);
    int k;
    uint8_t body = s->pl->c_main, trim = s->pl->c_trim;
    for (k = -5; k <= 5; k++) {
        int x = (int)floor(X + k * dx + 0.5), y = (int)floor(Y + k * dy + 0.5);
        plot(x, y, body);
        if (k > -3 && k < 5) plot(x, y + 1, k == 3 ? LCYAN : body);     /* cabin window near the front */
    }
    {
        int tx = (int)floor(X - 5 * dx + 0.5), ty = (int)floor(Y - 5 * dy + 0.5);
        plot(tx, ty - 1, trim); plot(tx, ty - 2, trim);
        plot(tx - facing, ty - 2, trim);
    }
    for (k = -1; k <= 2; k++) plot((int)floor(X + k * dx + 0.5), (int)floor(Y + k * dy + 0.5) - 1, trim);   /* the wing */
    if (s->flaps) plot((int)floor(X - 2 * dx + 0.5), (int)floor(Y - 2 * dy + 0.5) + (s->flaps > 1 ? 1 : 0), trim);
    if (s->gear_down) {
        plot((int)floor(X + 2 * dx + 0.5), (int)floor(Y + 2 * dy + 0.5) + 2, BLACK);
        plot((int)floor(X - 1 * dx + 0.5), (int)floor(Y - 1 * dy + 0.5) + 2, BLACK);
    }
    if (s->engine && !s->crashed) {
        int nx = (int)floor(X + 6 * dx + 0.5), ny = (int)floor(Y + 6 * dy + 0.5);
        plot(nx, ny - 1 + (frame & 1), GRAY);
        plot(nx, ny + 1 - (frame & 1), DGRAY);
    }
}

void view_side(const Sim *s, const Weather *w, const RunwayEnd *target, double t)
{
    double ax = 0, ay = 1, sp, want, gp_s0 = 0;
    int facing, X, Y, i, j, frame = (int)(t * 12.5), gp = 0;
    double hx = sin(s->hdg), hy = cos(s->hdg);
    if (target) { ax = sin(target->hdg * DEG); ay = cos(target->hdg * DEG); }
    else { ax = hx; ay = hy; }
    facing = (hx * ax + hy * ay) >= 0 ? 1 : -1;
    sp = s->x * ax + s->y * ay;
    want = (s->agl + 40.0) / 22.0;
    if (want < 2.5) want = 2.5;
    if (want > 160) want = 160;
    g_scale += (want - g_scale) * 0.15;
    if (fabs(g_scale - want) > want) g_scale = want;
    X = facing > 0 ? 28 : 51;
    Y = PX_H - 7 - (int)floor(s->agl / g_scale + 0.5);
    if (Y < 4) Y = 4;
    if (target) {
        gp_s0 = target->x * ax + target->y * ay;          /* the threshold, along the axis */
        gp = (gp_s0 - sp) > -200 && (gp_s0 - sp) < 9000;
    }

    for (i = 0; i < PX_W; i++) {
        double si = sp + (i - X) * g_scale;
        double wx = s->x + ax * (si - sp), wy = s->y + ay * (si - sp);
        double gh = ground_h(wx, wy);
        int ap = 0, surf = surface_at(wx, wy, &ap);
        int yg = (int)floor(Y + (s->z - gh) / g_scale + 0.5) + 2;
        double dist = fabs(si - sp);
        uint8_t top, under;
        for (j = 0; j < PX_H && j < yg; j++) {
            double z = s->z + (Y - j) * g_scale;
            uint8_t c;
            double e = (double)(PX_H - j) / PX_H;
            if (w->night) c = j > yg - 3 ? BLUE : BLACK;
            else if (w->clouds == 2 && z < w->ceiling) c = w->rain ? DGRAY : GRAY;
            else c = e > 0.7 ? BLUE : LBLUE;
            if (w->clouds && w->ceiling > 0 && z > w->ceiling && z < w->ceiling + 250) {
                if (w->clouds == 2 || vnoise(si / 700.0, 3.7) > 0.58) c = w->night ? DGRAY : ((z > w->ceiling + 120) ? WHITE : GRAY);
            }
            if (w->night && (hash2(i + (int)(sp / 400), j) & 127) == 0 && j < yg - 6) c = GRAY;
            g_px[j][i] = c;
        }
        if (yg < 0) yg = 0;
        switch (surf) {
            case SURF_WATER:  top = w->night ? BLUE : LBLUE; under = BLUE; break;
            case SURF_RUNWAY: top = w->night ? DGRAY : GRAY; under = DGRAY; break;
            case SURF_BEACH:  top = w->night ? BROWN : YELLOW; under = BROWN; break;
            case SURF_ROCK:   top = GRAY; under = DGRAY; break;
            case SURF_TOWN:   top = DGRAY; under = BROWN; break;
            default:          top = w->night ? GREEN : LGREEN; under = w->night ? BLACK : (surf == SURF_FOREST ? GREEN : BROWN); break;
        }
        for (j = yg; j < PX_H; j++) g_px[j][i] = j == yg ? top : (j == yg + 1 && surf != SURF_WATER ? (w->night ? BLACK : GREEN) : under);
        if (surf == SURF_RUNWAY && fmod(fabs(si), 60.0) < g_scale && yg - 1 >= 0) {
            if (w->night || w->vis < 4000) g_px[yg - 1 < 0 ? 0 : yg - 1][i] = YELLOW;
            else if (g_scale < 8 && yg < PX_H) g_px[yg][i] = WHITE;
        }
        /* trees and buildings stand on the ground */
        if (surf == SURF_FOREST && (hash2((int)floor(si / 18.0), 7) & 3) != 0) {
            int hpx = (int)(14.0 / g_scale + 0.5), k;
            if (hpx < 1) hpx = 1;
            for (k = 1; k <= hpx && yg - k >= 0; k++) plot(i, yg - k, w->night ? BLACK : GREEN);
        } else if (surf == SURF_TOWN) {
            uint32_t hb = hash2((int)floor(si / 45.0), 11);
            int hpx = (int)((8 + (hb % 24)) / g_scale + 0.5), k;
            if (fmod(fabs(si), 45.0) > 8) {
                for (k = 1; k <= hpx && yg - k >= 0; k++) {
                    uint8_t c = (hb >> 8) % 3 == 0 ? BROWN : (hb >> 8) % 3 == 1 ? GRAY : RED;
                    if (w->night) c = ((hash2(i, k + (int)(si / 45)) & 3) == 0) ? YELLOW : BLACK;
                    plot(i, yg - k, c);
                }
            }
        }
        if (dist > w->vis) for (j = 0; j < PX_H; j++) g_px[j][i] = fog_color(w);
        /* the glide path down to the threshold (3 degrees; steeper in the hills) */
        if (gp && i % 3 == 0) {
            double along = (gp_s0 - si) * facing;
            if (along > 0 && along < 9000) {
                double gz = (target ? g_ap[target->ap].elev : 0) + along * tan(g_ap[target->ap].gs * DEG) + 15;
                int gy = (int)floor(Y + (s->z - gz) / g_scale + 0.5);
                gy &= ~1;                                   /* a whole cell, so the colour survives */
                if (gy >= 0 && gy + 1 < PX_H && gy + 1 < yg) { plot(i, gy, w->night ? LMAGENTA : YELLOW); plot(i, gy + 1, w->night ? LMAGENTA : YELLOW); }
            }
        }
    }
    /* shadow, then the aeroplane */
    if (s->agl < 60 && !w->night) {
        int k, sy = Y + (int)floor(s->agl / g_scale + 0.5) + 2;
        for (k = -4; k <= 4; k++) if (sy < PX_H && sy >= 0 && g_px[sy][X + k] != BLUE) plot(X + k, sy, DGRAY);
    }
    plane_sprite(s, X, Y - 1, facing, frame);
    if (w->rain) draw_rain(t);
}

void view_title(double t)
{
    static Sim s;
    static Weather w;
    static int init = 0;
    if (!init) {
        RunwayEnd e;
        double h;
        world_init();
        runway_end(AP_HARBOR, 0, &e);
        h = e.hdg * DEG;
        sim_place_in_air(&s, &g_planes[PL_PIPIT], e.x - sin(h) * 1500, e.y - cos(h) * 1500 - 12, g_ap[AP_HARBOR].elev + 1500 * tan(3 * DEG) + 15, e.hdg, 62, 1);
        s.theta = -1.0 * DEG;
        s.phi = 2 * DEG;
        memset(&w, 0, sizeof w);
        w.vis = 30000; w.clouds = 1; w.ceiling = 900;
        init = 1;
    }
    view_cockpit(&s, &w, 0, t);
}
