/* ANetFLIGHT -- the HD view.  See scene.h.
 *
 * The ground is a texture painted as it is first seen: ground_detail()
 * colors a spot once, at the size it appears on screen, and the spot is
 * kept.  It stays fixed to the land, so the picture holds still while the
 * airplane moves, and a frame mostly looks up what is already painted.
 * Heights are kept the same way, on a 32 m grid. */
#include "scene.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define FOCAL 800.0f                  /* view.c's 100 half-block pixels, 8 to each */
#define CX    320.0f
#define CYP   108.0f                  /* straight ahead: view.c's row 13, its middle */
#define FAR_M 26000.0f
#define LOW_Y 3900.0f                 /* no hills south of here (world.c), and nothing above LOW_H */
#define LOW_H 7.0f

typedef struct { float x, y, z; } F3;
typedef struct { float r, g, b; } Rgb;

static float dot3(F3 a, F3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static float sat(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float sstep(float a, float b, float v) { v = sat((v - a) / (b - a)); return v * v * (3 - 2 * v); }
static Rgb rgb3(float r, float g, float b) { Rgb c; c.r = r; c.g = g; c.b = b; return c; }
static Rgb mix(Rgb a, Rgb b, float t) { return rgb3(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t); }
static Rgb mul(Rgb a, float k) { return rgb3(a.r * k, a.g * k, a.b * k); }
static uint8_t u8(float v) { return v <= 0 ? 0 : v >= 255 ? 255 : (uint8_t)(v + 0.5f); }
static void put(uint8_t *p, Rgb c) { p[0] = u8(c.r); p[1] = u8(c.g); p[2] = u8(c.b); }

/* a quicker vnoise, for the sky and the water */
static float noise(float x, float y)
{
    float fx = floorf(x), fy = floorf(y), tx = x - fx, ty = y - fy;
    int32_t ix = (int32_t)fx, iy = (int32_t)fy;
    float a = (float)(hash2(ix, iy) & 0xFFFF), b = (float)(hash2(ix + 1, iy) & 0xFFFF);
    float c = (float)(hash2(ix, iy + 1) & 0xFFFF), d = (float)(hash2(ix + 1, iy + 1) & 0xFFFF);
    tx = tx * tx * (3 - 2 * tx); ty = ty * ty * (3 - 2 * ty);
    return ((a + (b - a) * tx) * (1 - ty) + (c + (d - c) * tx) * ty) * (1.0f / 65535.0f);
}

/* ------------------------------------------------------------------ */
/*  heights                                                            */
/* ------------------------------------------------------------------ */
#define HG 32.0f
#define HX0 -48000.0f
#define HY0 -32000.0f
#define HNX 3000
#define HNY 2600
static float *g_hgt;                  /* height + 1000; 0: not looked up yet */

static float hpoint(int ix, int iy)
{
    float *p = &g_hgt[(size_t)iy * HNX + (size_t)ix];
    if (*p == 0) *p = (float)ground_h(HX0 + ix * HG, HY0 + iy * HG) + 1000.0f;
    return *p;
}
static float height(float x, float y)
{
    float gx = (x - HX0) / HG, gy = (y - HY0) / HG, tx, ty, a, b;
    int ix, iy;
    if (!g_hgt || !(gx >= 0 && gy >= 0 && gx < HNX - 1 && gy < HNY - 1)) return (float)ground_h(x, y);
    ix = (int)gx; iy = (int)gy; tx = gx - ix; ty = gy - iy;
    a = hpoint(ix, iy); a += (hpoint(ix + 1, iy) - a) * tx;
    b = hpoint(ix, iy + 1); b += (hpoint(ix + 1, iy + 1) - b) * tx;
    return a + (b - a) * ty - 1000.0f;
}

/* distance along the unit ray to the ground, or -1; from t0 on */
static float march(F3 eye, F3 d, float t0, float grow)
{
    float t1, prev, above, t;
    int k;
    if (d.z < 0) {
        if (eye.z > 1400) t0 = fmaxf(t0, (eye.z - 1400) / -d.z);
        t1 = fminf(FAR_M, (eye.z + 1.0f) / -d.z);
    } else {
        if (eye.z > 1400 || d.z > 0.35f) return -1;
        t1 = d.z > 1e-6f ? fminf(FAR_M, (1400 - eye.z) / d.z) : FAR_M;
    }
    if (t0 >= t1) return -1;
    prev = t0;
    above = eye.z + d.z * t0 - height(eye.x + d.x * t0, eye.y + d.y * t0);
    if (above <= 0) return t0 > 0 ? t0 : 0.5f;
    for (k = 0; k < 400 && prev < t1; k++) {
        float step = fmaxf(3.0f, prev * grow), h;
        /* well clear of the ground it can only be so far away (slopes stay under 1:1) */
        step = fmaxf(step, above * 0.7f / (1.0f + fabsf(d.z)));
        if (eye.y + d.y * prev < LOW_Y) {                     /* the lowlands are all but level: stride across */
            float z = eye.z + d.z * prev, far = d.y > 1e-6f ? (LOW_Y - eye.y) / d.y + 1 : FAR_M;
            if (z > LOW_H) { if (d.z < 0) far = fminf(far, (LOW_H - eye.z) / d.z); step = fmaxf(step, far - prev); }
            else step = fmaxf(step, fminf(prev * 0.10f, far - prev));
        }
        t = fminf(prev + step, t1);
        h = eye.z + d.z * t - height(eye.x + d.x * t, eye.y + d.y * t);
        if (h <= 0) {
            float lo = prev, hi = t, a = above, b = h;
            int i;
            for (i = 0; i < 3; i++) {
                float m = lo + (hi - lo) * sat(a / (a - b)), v;
                v = eye.z + d.z * m - height(eye.x + d.x * m, eye.y + d.y * m);
                if (v <= 0) { hi = m; b = v; } else { lo = m; a = v; }
            }
            return lo + (hi - lo) * sat(a / (a - b));
        }
        prev = t; above = h;
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/*  the painted ground                                                 */
/* ------------------------------------------------------------------ */
#define TS 32                         /* spots along a tile's side */
#define SETS 2048                     /* x 4 tiles x 4 KB: 32 MB at the most */
#define LV_MIN -3                     /* spots of 2^level meters: 12 cm .. */
#define LV_MAX 7                      /* .. 128 m */
#define T_SET 0x80000000u
#define T_WATER 0x40000000u
typedef struct { int32_t ix, iy; int lv; uint32_t used; uint32_t *px; } Tile;
static Tile (*g_tiles)[4];
static uint32_t g_tick;

static uint32_t *tile(int lv, int32_t ix, int32_t iy)
{
    static Tile *last;
    Tile *s, *old;
    uint32_t h;
    int i;
    if (last && last->px && last->ix == ix && last->iy == iy && last->lv == lv) return last->px;
    h = hash2(ix * 16 + lv, iy) % SETS;
    s = g_tiles[h]; old = &s[0];
    for (i = 0; i < 4; i++) {
        if (s[i].px && s[i].ix == ix && s[i].iy == iy && s[i].lv == lv) { s[i].used = g_tick; last = &s[i]; return s[i].px; }
        if (!s[i].px || (old->px && s[i].used < old->used)) old = &s[i];
    }
    if (!old->px && !(old->px = (uint32_t *)malloc(TS * TS * sizeof(uint32_t)))) return NULL;
    memset(old->px, 0, TS * TS * sizeof(uint32_t));
    old->ix = ix; old->iy = iy; old->lv = lv; old->used = g_tick;
    last = old;
    return old->px;
}

static uint32_t spot(int lv, float size, int32_t x, int32_t y)
{
    uint32_t *p = tile(lv, x >> 5, y >> 5), v;
    float c[3];
    if (!p) return T_SET | 0x507840;
    p += (y & 31) * TS + (x & 31);
    if (*p) return *p;
    if (ground_detail((x + 0.5) * size, (y + 0.5) * size, size, c)) v = T_SET | T_WATER; else v = T_SET;
    return *p = v | ((uint32_t)u8(c[0]) << 16) | ((uint32_t)u8(c[1]) << 8) | u8(c[2]);
}

/* between the four nearest spots, added to *sum; *water: how much is water */
static void paint(int lv, float per, float size, float x, float y, Rgb *sum, float *water)
{
    float u = x * per - 0.5f + 1048576.0f, v = y * per - 0.5f + 1048576.0f;      /* positive, so (int) rounds down */
    int32_t ix = (int32_t)u, iy = (int32_t)v;
    uint32_t fu = (uint32_t)((u - ix) * 256), fv = (uint32_t)((v - iy) * 256), w[4], q[4], rb, g;
    ix -= 1048576; iy -= 1048576;
    if ((ix & 31) != 31 && (iy & 31) != 31) {                 /* all in one tile, as nearly always */
        uint32_t *p = tile(lv, ix >> 5, iy >> 5);
        if (!p) return;
        p += (iy & 31) * TS + (ix & 31);
        q[0] = p[0]; q[1] = p[1]; q[2] = p[TS]; q[3] = p[TS + 1];
        if (!q[0]) q[0] = spot(lv, size, ix, iy);
        if (!q[1]) q[1] = spot(lv, size, ix + 1, iy);
        if (!q[2]) q[2] = spot(lv, size, ix, iy + 1);
        if (!q[3]) q[3] = spot(lv, size, ix + 1, iy + 1);
    } else {
        q[0] = spot(lv, size, ix, iy); q[1] = spot(lv, size, ix + 1, iy);
        q[2] = spot(lv, size, ix, iy + 1); q[3] = spot(lv, size, ix + 1, iy + 1);
    }
    w[3] = (fu * fv) >> 8; w[1] = fu - w[3]; w[2] = fv - w[3]; w[0] = 256 - fu - w[2];
    rb = 0; g = 0;
    rb = (((q[0] & 0xFF00FF) * w[0]) >> 8 & 0xFF00FF) + (((q[1] & 0xFF00FF) * w[1]) >> 8 & 0xFF00FF)
       + (((q[2] & 0xFF00FF) * w[2]) >> 8 & 0xFF00FF) + (((q[3] & 0xFF00FF) * w[3]) >> 8 & 0xFF00FF);
    g = ((q[0] >> 8) & 255) * w[0] + ((q[1] >> 8) & 255) * w[1] + ((q[2] >> 8) & 255) * w[2] + ((q[3] >> 8) & 255) * w[3];
    sum->r += (float)(rb >> 16) + 1.5f; sum->g += g * (1.0f / 256); sum->b += (float)(rb & 0xFFFF) + 1.5f;       /* 1.5: what the four shifts drop, on average */
    if ((q[0] | q[1] | q[2] | q[3]) & T_WATER) {
        int i;
        for (i = 0; i < 4; i++) if (q[i] & T_WATER) *water += w[i] * (1.0f / 256);
    }
}

static int ready(void)
{
    if (!g_hgt) g_hgt = (float *)calloc((size_t)HNX * HNY, sizeof(float));
    if (!g_tiles) g_tiles = (Tile (*)[4])calloc(SETS, sizeof *g_tiles);
    g_tick++;
    return g_tiles != NULL;
}

/* ------------------------------------------------------------------ */
/*  sky                                                                */
/* ------------------------------------------------------------------ */
static Rgb haze(const Weather *w)
{
    if (w->night) return rgb3(14, 18, 38);
    if (w->rain) return rgb3(112, 116, 126);
    if (w->clouds == 2) return rgb3(150, 154, 164);
    return rgb3(186, 210, 232);
}
static float fog(const Weather *w, float dist)
{
    float v = w->vis > 100 ? (float)w->vis : 100;
    return dist > v ? 1 : fmaxf(1 - expf(-dist / (v * 0.55f)), sstep(v * 0.75f, v, dist));
}

static Rgb sky(const Weather *w, F3 eye, F3 d)
{
    float e = d.z;
    Rgb c;
    if (w->night) {
        c = mix(rgb3(22, 30, 62), rgb3(3, 5, 16), sstep(0, 0.45f, e));
        if (e > 0.03f) {                                      /* stars: small and round */
            float az = atan2f(d.x, d.y) * 95.0f, el = asinf(sat(e)) * 95.0f, fx = floorf(az), fy = floorf(el);
            uint32_t h = hash2((int32_t)fx, (int32_t)fy);
            if ((h & 15) == 0) {
                float dx = az - fx - 0.2f - 0.6f * ((h >> 8) & 255) / 255.0f, dy = el - fy - 0.2f - 0.6f * ((h >> 16) & 255) / 255.0f;
                float m = (0.35f + 0.65f * (h >> 24) / 255.0f) * sstep(0.03f, 0.2f, e) * expf(-(dx * dx + dy * dy) * 90.0f);
                c = mix(c, rgb3(236, 238, 255), m);
            }
        }
        return c;
    }
    if (w->clouds == 2 && w->ceiling > 0 && eye.z < w->ceiling) {
        float n = 0;
        if (d.z > 0.02f) {
            float tc = ((float)w->ceiling - eye.z) / d.z, x = eye.x + d.x * tc, y = eye.y + d.y * tc;
            n = (noise(x / 700, y / 700) * 0.6f + noise(x / 230, y / 230) * 0.4f - 0.5f) * sstep(9000, 1500, tc);
        }
        c = w->rain ? mix(rgb3(112, 116, 126), rgb3(84, 88, 98), sstep(0, 0.5f, e)) : mix(rgb3(156, 160, 170), rgb3(122, 128, 140), sstep(0, 0.5f, e));
        return mul(c, 1 + 0.30f * n);
    }
    {
        float sun = d.x * (float)SUN_X + d.y * (float)SUN_Y + d.z * (float)SUN_Z;
        c = mix(rgb3(186, 210, 232), rgb3(44, 98, 194), powf(sstep(-0.02f, 0.6f, e), 0.7f));
        if (sun > 0.92f) c = mix(c, rgb3(255, 244, 214), 0.7f * powf((sun - 0.92f) / 0.08f, 3));
        if (sun > 0.9990f) c = mix(c, rgb3(255, 252, 238), sstep(0.9990f, 0.9993f, sun));
        return c;
    }
}

/* the cloud layer over whatever is behind it (tg: how far that is, < 0 sky) */
static Rgb clouds(const Weather *w, F3 eye, F3 d, float tg, Rgb back)
{
    float tc, x, y, far, n, edge, al, shade;
    Rgb c;
    if (!w->clouds || w->ceiling <= 0 || fabsf(d.z) < 1e-4f) return back;
    tc = ((float)w->ceiling - eye.z) / d.z;
    if (tc <= 0 || (tg >= 0 && tc > tg) || tc > (w->clouds == 2 ? FAR_M : 15400.0f)) return back;
    x = eye.x + d.x * tc; y = eye.y + d.y * tc;
    if (w->clouds == 2) {
        if (eye.z <= w->ceiling) return back;
        n = noise(x / 900, y / 900) * 0.6f + noise(x / 260, y / 260) * 0.4f;
        return mix(w->night ? rgb3(30, 32, 44) : mix(rgb3(206, 212, 224), rgb3(252, 252, 254), n), haze(w), fog(w, tc));
    }
    far = sstep(6000, 15400, tc);
    n = noise(x / 1100, y / 1100);
    if (n < 0.42f) return back;
    {
        float k = sstep(7000, 1500, tc);                      /* the fine curls, near enough to see */
        n += 0.13f * (noise(x / 260 + 5, y / 260) - 0.5f) + 0.07f * (noise(x / 96, y / 96) - 0.5f) + 0.045f * k * (noise(x / 37, y / 37) - 0.5f);
    }
    edge = 0.60f + 0.14f * far;
    al = sstep(edge, edge + 0.07f, n);
    if (al <= 0) return back;
    if (w->night) c = rgb3(40, 42, 54);
    else if (eye.z > w->ceiling) { shade = noise(x / 260 + 5, y / 260); c = mix(rgb3(250, 250, 253), rgb3(204, 210, 224), shade * 0.6f); }
    else {                                                    /* bright rims, gray bases */
        shade = sstep(edge + 0.02f, edge + 0.24f, n) * (0.75f + 0.5f * noise(x / 180, y / 180));
        c = mix(rgb3(250, 250, 252), rgb3(158, 164, 178), sat(shade));
    }
    return mix(back, mix(c, haze(w), fog(w, tc)), al * (1 - 0.65f * far));
}

/* ------------------------------------------------------------------ */
/*  the cockpit view                                                   */
/* ------------------------------------------------------------------ */
static F3 V_eye, V_f, V_r, V_u;

int scene_project(double x, double y, double z, double *px, double *py)
{
    F3 v;
    float zf;
    v.x = (float)x - V_eye.x; v.y = (float)y - V_eye.y; v.z = (float)z - V_eye.z;
    zf = dot3(v, V_f);
    if (zf < 2) return 0;
    *px = CX + dot3(v, V_r) / zf * FOCAL;
    *py = CYP - dot3(v, V_u) / zf * FOCAL;
    return 1;
}

static F3 ray(float sx, float sy)                             /* through (sx, sy) of the view */
{
    float a = (sx - CX) / FOCAL, b = (CYP - sy) / FOCAL, l;
    F3 d;
    d.x = V_f.x + V_r.x * a + V_u.x * b; d.y = V_f.y + V_r.y * a + V_u.y * b; d.z = V_f.z + V_r.z * a + V_u.z * b;
    l = 1 / sqrtf(dot3(d, d));
    d.x *= l; d.y *= l; d.z *= l;
    return d;
}

static Rgb water(const Weather *w, Rgb base, F3 d, float x, float y, float tg, float t)
{
    float g = sat(-d.z), fres = powf(1 - g, 5) * 0.75f, near = sstep(2600, 300, tg), n;
    n = noise(x / 60, y / 60 + t * 0.05f) - 0.5f;
    n = n * 0.12f * sstep(9000, 3000, tg);
    if (near > 0) n += near * (0.20f * (noise(x / 13 + t * 0.15f, y / 7 + t * 0.25f) - 0.5f) + 0.12f * (noise(x / 4 - t * 0.3f, y / 2.6f + t * 0.5f) - 0.5f) * sstep(700, 120, tg));
    if (w->night) return mul(rgb3(10, 17, 40), 1 + 2 * n);
    base = mix(mul(base, 1 + n * 1.6f), haze(w), fres);
    if (w->clouds != 2) {                                     /* the sun on the sea */
        float s = d.x * (float)SUN_X + d.y * (float)SUN_Y - d.z * (float)SUN_Z;
        if (s > 0.80f) base = mix(base, rgb3(255, 246, 220), sat(powf((s - 0.80f) / 0.20f, 2) * (0.35f + 3.0f * fmaxf(0, n + 0.04f))));
    }
    return base;
}

static Rgb land(const Weather *w, F3 eye, F3 d, float tg, float t)
{
    /* the ground a pixel covers: `lat` meters across, `along` away from us */
    float lat = tg / FOCAL, gz = -d.z, along, size, per, wat = 0, x = eye.x + d.x * tg, y = eye.y + d.y * tg;
    float hx, hy, hl = sqrtf(d.x * d.x + d.y * d.y) + 1e-6f;
    int lv = LV_MIN, taps, i;
    Rgb c = { 0, 0, 0 };
    if (y > 3500) {                                           /* a hillside may face us squarely */
        float e = 24 + lat, h = eye.z + d.z * tg, nx = height(x + e, y) - h, ny = height(x, y + e) - h;
        gz = -(d.z * e - d.x * nx - d.y * ny) / sqrtf(nx * nx + ny * ny + e * e);
    }
    along = lat / fmaxf(0.025f, gz);
    size = fmaxf(lat, along / 9) * 0.80f;
    per = 1.0f / (1 << -LV_MIN);
    while (lv < LV_MAX && per < size) { lv++; per *= 2; }
    size = per; per = 1 / size;
    taps = (int)(along / size + 0.6f);
    if (taps < 1) taps = 1;
    if (taps > 6) taps = 6;
    hx = d.x / hl * along / taps; hy = d.y / hl * along / taps;
    for (i = 0; i < taps; i++) {
        float k = i - (taps - 1) * 0.5f;
        paint(lv, per, size, x + hx * k, y + hy * k, &c, &wat);
    }
    c = mul(c, 1.0f / taps); wat /= taps;
    if (w->night) c = mul(c, 0.13f);
    else if (w->clouds == 2) { float g = c.r * 0.3f + c.g * 0.59f + c.b * 0.11f; c = mul(mix(c, rgb3(g, g, g), 0.22f), 0.86f); }
    if (wat > 0.02f) c = mix(c, water(w, w->night ? rgb3(10, 17, 40) : mul(c, 1.0f), d, x, y, tg, t), wat);
    return mix(c, haze(w), fog(w, tg));
}

/* a soft round light, radius rx by ry in picture pixels */
static void glow(uint8_t *rgb, int W, int H, float x, float y, float rx, float ry, Rgb c, float power)
{
    int i, j, x0 = (int)floorf(x - rx * 2), x1 = (int)ceilf(x + rx * 2), y0 = (int)floorf(y - ry * 2), y1 = (int)ceilf(y + ry * 2);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= W) x1 = W - 1;
    if (y1 >= H) y1 = H - 1;
    for (j = y0; j <= y1; j++) for (i = x0; i <= x1; i++) {
        float dx = i + 0.5f - x, dy = j + 0.5f - y, k = power * expf(-(dx * dx / (rx * rx) + dy * dy / (ry * ry)));
        uint8_t *p = rgb + (j * W + i) * 3;
        if (k < 0.02f) continue;
        if (k > 1) k = 1;
        put(p, mix(rgb3(p[0], p[1], p[2]), c, k));
    }
}

static Rgb light_rgb(int color)
{
    switch (color) {
        case 10: return rgb3(120, 255, 140);                  /* LGREEN */
        case 12: return rgb3(255, 70, 56);                    /* LRED */
        case 14: return rgb3(255, 222, 130);                  /* YELLOW */
    }
    return rgb3(255, 252, 240);
}

static void lights(uint8_t *rgb, int W, int H, const Weather *w)
{
    float fx = (float)SC_W / W, fy = (float)SC_H / H;         /* units of the view to a picture pixel */
    int i, lit = w->night || w->vis < 4000 || (w->clouds == 2 && w->rain);
    float vmax = fminf((float)w->vis * 1.6f, 15000);
    for (i = 0; i < g_nlights; i++) {
        const Light *l = &g_lights[i];
        float dx = l->x - V_eye.x, dy = l->y - V_eye.y, dist, r, pw;
        double px, py;
        int color = l->color;
        if (l->kind == LT_TOWN && !w->night) continue;
        if (l->kind != LT_TOWN && l->kind != LT_PAPI && !lit) continue;
        dist = sqrtf(dx * dx + dy * dy);
        if (dist > vmax) continue;
        if (l->kind == LT_PAPI) {
            float h = l->hdg * (float)DEG, before = dx * sinf(h) + dy * cosf(h), ang;
            if (before < 50 || dist > (w->night ? 9000 : 6000) || fabsf(dx * cosf(h) - dy * sinf(h)) > before * 0.6f) continue;
            ang = atan2f(V_eye.z - l->z, dist) / (float)DEG;
            color = ang > g_ap[l->ap].gs - 0.5 + l->idx * 0.333 ? 15 : 12;
            if (!scene_project(l->x, l->y, l->z, &px, &py)) continue;
            /* the four units stay apart far out, so they can always be counted */
            {
                double qx, qy, step;
                const Light *o = l - l->idx + 3;              /* unit 3 is next to the runway: the others stand off from it */
                int n = 3 - l->idx;
                if (!scene_project(o->x, o->y, o->z, &qx, &qy)) continue;
                step = n ? (px - qx) / n : 0;
                if (n && fabs(step) < 6) px = qx + (step > 0 ? 6.0 : -6.0) * n;
            }
            r = fmaxf(2.0f, fminf(5.0f, 1400 / dist)); pw = 1.7f;
        } else {
            if (l->kind == LT_THRESH) {
                float h = l->hdg * (float)DEG;
                color = dx * sinf(h) + dy * cosf(h) > 0 ? 10 : 12;    /* green as you approach, red at the far end */
            }
            if (!scene_project(l->x, l->y, l->z, &px, &py)) continue;
            r = fmaxf(l->kind == LT_TOWN ? 0.8f : 1.1f, fminf(5.0f, (l->kind == LT_TOWN ? 500 : 700) / dist));
            pw = 1.3f * (1 - 0.7f * dist / vmax);
        }
        if (px < -20 || px > SC_W + 20 || py < -20 || py > SC_H + 20) continue;
        glow(rgb, W, H, (float)px / fx, (float)py / fy, fmaxf(0.8f, r / fx), fmaxf(0.8f, r / fy), light_rgb(color), pw);
    }
}

static void rain(uint8_t *rgb, int W, int H, double t, float slant)
{
    int i, k;
    uint32_t s = (uint32_t)(t * 12.5) * 2654435761u;
    for (i = 0; i < 70; i++) {
        float x, y, len;
        s = s * 1664525u + 1013904223u; x = (float)((s >> 8) % (unsigned)W);
        s = s * 1664525u + 1013904223u; y = (float)((s >> 8) % (unsigned)H);
        s = s * 1664525u + 1013904223u; len = (0.05f + 0.05f * ((s >> 8) & 255) / 255.0f) * H;
        for (k = 0; k < (int)len; k++) {
            int xx = (int)(x + slant * k), yy = (int)y + k;
            uint8_t *p;
            if (xx < 0 || xx >= W || yy >= H) continue;
            p = rgb + (yy * W + xx) * 3;
            put(p, mix(rgb3(p[0], p[1], p[2]), rgb3(206, 214, 226), 0.30f));
        }
    }
}

#define GRID 8                        /* units of the view between the rays cast in full */
/* the first of n picture pixels with its middle in square k, of `size` units in all: ceil(k * GRID * n / size - 1/2) */
#define FIRST(k, n, size) ((2 * (k) * GRID * (n) + (size) - 1) / (2 * (size)))
void scene_cockpit(uint8_t *rgb, int W, int H, const Sim *s, const Weather *w, double time)
{
    static float grid[SC_H / GRID + 3][SC_W / GRID + 3];
    double ch = cos(s->hdg), sh = sin(s->hdg), cp = cos(s->theta), sp = sin(s->theta), cr = cos(s->phi), sr = sin(s->phi);
    float fx = (float)SC_W / W, fy = (float)SC_H / H;         /* units of the view to a picture pixel */
    int i, j, gi, gj, gw = SC_W / GRID + 1, gh = SC_H / GRID + 1;
    float t = (float)fmod(time, 4096.0);
    if (!ready()) { memset(rgb, 90, (size_t)W * (size_t)H * 3); return; }
    V_f.x = (float)(sh * cp); V_f.y = (float)(ch * cp); V_f.z = (float)sp;
    V_r.x = (float)(ch * cr + sh * sp * sr); V_r.y = (float)(-sh * cr + ch * sp * sr); V_r.z = (float)(-cp * sr);
    V_u.x = (float)(-sh * sp * cr + ch * sr); V_u.y = (float)(-ch * sp * cr - sh * sr); V_u.z = (float)(cp * cr);
    V_eye.x = (float)s->x; V_eye.y = (float)s->y; V_eye.z = (float)(s->z + s->pl->eye);
    {   /* never under the ground's own surface */
        float g = height(V_eye.x, V_eye.y) + 0.8f;
        if (V_eye.z < g) V_eye.z = g;
    }
    if (w->clouds == 2 && w->ceiling > 0 && V_eye.z > w->ceiling && V_eye.z < w->ceiling + 300) {      /* in cloud */
        for (j = 0; j < H; j++) for (i = 0; i < W; i++) {
            float n = noise(i * fx / 170.0f + t * 0.8f, j * fy / 90.0f + t * 0.3f) - 0.5f;
            put(rgb + (j * W + i) * 3, mul(w->night ? rgb3(20, 22, 30) : rgb3(206, 208, 214), 1 + 0.07f * n));
        }
        return;
    }
    for (j = 0; j < gh; j++) for (i = 0; i < gw; i++) grid[j][i] = march(V_eye, ray((float)i * GRID, (float)j * GRID), 0, 0.03f);
    for (gj = 0; gj < SC_H / GRID; gj++) for (gi = 0; gi < SC_W / GRID; gi++) {
        /* one GRID x GRID square at a time.  Across flat ground 1 / distance
         * runs straight from corner to corner: when the middle agrees, the
         * whole square is read off instead of traced. */
        float g00 = grid[gj][gi], g10 = grid[gj][gi + 1], g01 = grid[gj + 1][gi], g11 = grid[gj + 1][gi + 1], lo = 1e9f;
        int miss = (g00 < 0) + (g10 < 0) + (g01 < 0) + (g11 < 0), hits = 4 - miss, flat = 0, a, b;
        /* the picture pixels whose middles are in this square */
        int a0 = FIRST(gi, W, SC_W), a1 = FIRST(gi + 1, W, SC_W), b0 = FIRST(gj, H, SC_H), b1 = FIRST(gj + 1, H, SC_H);
        float i00 = 0, i10 = 0, i01 = 0, i11 = 0;
        if (g00 >= 0 && g00 < lo) lo = g00;
        if (g10 >= 0 && g10 < lo) lo = g10;
        if (g01 >= 0 && g01 < lo) lo = g01;
        if (g11 >= 0 && g11 < lo) lo = g11;
        if (!miss) {
            float mid, m = march(V_eye, ray(gi * GRID + GRID * 0.5f, gj * GRID + GRID * 0.5f), lo * 0.94f, 0.02f);
            i00 = 1 / g00; i10 = 1 / g10; i01 = 1 / g01; i11 = 1 / g11;
            mid = 4 / (i00 + i10 + i01 + i11);
            flat = m > 0 && fabsf(m - mid) < 0.012f * mid;
        } else if (!hits) {                                   /* sky, unless a hilltop pokes in from next door */
            for (b = -1; b <= 2; b++) for (a = -1; a <= 2; a++) {
                int y = gj + b, x = gi + a;
                if (y >= 0 && y < gh && x >= 0 && x < gw && grid[y][x] >= 0) { hits = 1; if (grid[y][x] < lo) lo = grid[y][x]; }
            }
        }
        for (b = b0; b < b1; b++) for (a = a0; a < a1; a++) {
            float u = (a + 0.5f) * fx / GRID - gi, v = (b + 0.5f) * fy / GRID - gj, tg = -1;
            F3 d = ray((gi + u) * GRID, (gj + v) * GRID);
            Rgb c;
            if (flat) tg = 1 / ((i00 + (i10 - i00) * u) * (1 - v) + (i01 + (i11 - i01) * u) * v);
            else if (hits) tg = march(V_eye, d, lo * (miss ? 0.90f : 0.96f), miss ? 0.02f : 0.03f);
            c = tg < 0 ? sky(w, V_eye, d) : land(w, V_eye, d, tg, t);
            c = clouds(w, V_eye, d, tg, c);
            put(rgb + (b * W + a) * 3, c);
        }
    }
    lights(rgb, W, H, w);
    if (w->rain) rain(rgb, W, H, time, 0.12f);
}

/* ------------------------------------------------------------------ */
/*  the side view                                                      */
/* ------------------------------------------------------------------ */
void scene_side(uint8_t *rgb, int W, int H, const Sim *s, const Weather *w, const RunwayEnd *target, int gp,
                double px, double py, double mpp, double ax, double ay, int facing, double t)
{
    int i, j;
    float fx = (float)SC_W / W, fy = (float)SC_H / H;         /* units of the view to a picture pixel */
    float mx = (float)(mpp * fx), m = (float)(mpp * fy);      /* meters to a picture pixel, across and down */
    float X = (float)(px / fx), Y = (float)(py / fy);
    double sp = s->x * ax + s->y * ay, gps = target ? target->x * ax + target->y * ay : 0;
    Rgb hz = haze(w);
    if (!ready()) { memset(rgb, 90, (size_t)W * (size_t)H * 3); return; }
    for (i = 0; i < W; i++) {
        double off = (i + 0.5 - X) * mx, si = sp + off, wx = s->x + ax * off, wy = s->y + ay * off;
        int ap = 0, surf = surface_at(wx, wy, &ap);
        float gh = height((float)wx, (float)wy), yg = Y + ((float)s->z - gh) / m, dist = fabsf((float)off), fg = sstep((float)w->vis * 0.35f, (float)w->vis, dist);
        float top[3], tall = 0;                               /* what stands here, in meters */
        Rgb face = { 0, 0, 0 }, g;
        float foot = 0;                                       /* bare trunk up to here: only its middle is drawn */
        int windows = 0, trunk = 0;
        uint32_t hb = 0;
        ground_detail(wx, wy, fmax(mx, 1.0), top);
        g = rgb3(top[0], top[1], top[2]);
        if (w->night) g = mul(g, 0.14f);
        if (surf == SURF_FOREST || surf == SURF_FIELD || surf == SURF_GRASS) {
            int k, c0 = (int)floor(si / 9.0);
            for (k = -1; k <= 1; k++) {                       /* round tops on trunks, some taller */
                uint32_t h = hash2(c0 + k, 71);
                float cx, r, hh, dx;
                if ((h & 255) >= (surf == SURF_FOREST ? 225u : surf == SURF_FIELD ? 14u : 0u)) continue;
                cx = (c0 + k + 0.3f + 0.4f * ((h >> 8) & 255) / 255.0f) * 9.0f; r = 4.0f + 2.6f * ((h >> 16) & 255) / 255.0f; hh = 9.0f + 7.0f * (h >> 24) / 255.0f;
                dx = ((float)(si - cx)) / r;
                if (fabsf(dx) < 1 && hh - r + r * sqrtf(1 - dx * dx) > tall) {
                    float l = 0.95f - 0.28f * dx;
                    tall = hh - r + r * sqrtf(1 - dx * dx); hb = h;
                    foot = hh * 0.30f - 0.8f * r * (1 - fabsf(dx)) * 0.35f; trunk = fabsf(dx) < 0.13f;
                    face = (h & 0x1000) ? rgb3(56 * l, 110 * l, 52 * l) : rgb3(42 * l, 88 * l, 44 * l);
                }
            }
        } else if (surf == SURF_TOWN) {
            double lot = floor(si / 24.0), in = si - lot * 24.0;
            hb = hash2((int)lot, 11);
            if (in > 4) {
                static const float WALL[4][3] = { { 212, 196, 168 }, { 176, 178, 186 }, { 190, 104, 80 }, { 226, 220, 206 } };
                tall = 6.0f + (hb % 5 == 0 ? 12.0f : hb % 7);
                face = rgb3(WALL[(hb >> 8) & 3][0], WALL[(hb >> 8) & 3][1], WALL[(hb >> 8) & 3][2]);
                windows = 1;
                if (hb % 5) tall += 3.5f * (1 - fabsf((float)(in - 14) / 10.0f));                      /* a pitched roof */
            }
        }
        for (j = 0; j < H; j++) {
            float z = (float)s->z + (Y - (j + 0.5f)) * m, up = z - gh, cover, e = 1 - (float)j / H;
            Rgb c;
            if (w->night) {
                c = mix(rgb3(24, 32, 64), rgb3(3, 5, 16), sstep(0.2f, 1, e));
                {
                    uint32_t h = hash2((int)(i + sp / mx * 0.02), j);
                    if ((h & 1023) == 0 && e > 0.3f) c = mix(c, rgb3(236, 238, 255), 0.3f + 0.7f * ((h >> 16) & 255) / 255.0f);
                }
            } else if (w->clouds == 2 && z < w->ceiling) c = w->rain ? rgb3(104, 108, 118) : mix(rgb3(156, 160, 170), rgb3(126, 132, 144), e);
            else c = mix(rgb3(186, 210, 232), rgb3(56, 110, 204), sstep(0.1f, 1, e));
            if (w->clouds && w->ceiling > 0 && z > w->ceiling - 40 && z < w->ceiling + 330) {
                float h = (z - (float)w->ceiling) / 250.0f, a = 1, n;
                if (w->clouds != 2) {                         /* heaped clouds: flat base, billowing top */
                    n = noise((float)si / 700, 3.7f) + 0.22f * (noise((float)si / 150, z / 110) - 0.5f) + 0.10f * (noise((float)si / 48, z / 40) - 0.5f);
                    a = sstep(0, 0.05f, n - 0.55f - 0.22f * h * h) * sstep(-0.04f, 0.03f, h);
                } else a = sstep(-0.05f, 0.05f, h);
                if (a > 0) c = mix(c, w->night ? rgb3(40, 42, 54) : mix(rgb3(160, 166, 180), rgb3(250, 250, 252), sstep(0, 0.6f, h + 0.25f * (noise((float)si / 90, z / 60) - 0.5f))), a);
            }
            c = mix(c, hz, fg);
            if (up < tall && up > -m && (up >= foot || trunk)) {
                Rgb f = face;
                if (windows) {
                    double in = si - floor(si / 24.0) * 24.0;
                    float wall = 6.0f + (hb % 5 == 0 ? 12.0f : hb % 7);
                    if (up > wall) f = (hb & 0x10000) ? rgb3(150, 72, 54) : rgb3(98, 100, 112);
                    else if (m < 1.6f && fmod(in, 4.0) > 1.2 && fmod(in, 4.0) < 2.9 && fmodf(up, 3.2f) > 1.0f && fmodf(up, 3.2f) < 2.4f)
                        f = w->night && (hash2((int)(si / 4), (int)(up / 3.2f)) & 3) == 0 ? rgb3(1900, 1500, 800) : rgb3(70, 84, 104);
                } else f = up < foot ? rgb3(84, 64, 44) : mul(f, 0.72f + 0.42f * up / (tall + 0.1f) + 0.22f * (noise((float)si / 1.3f, up / 1.3f) - 0.5f));
                if (w->night) f = mul(f, 0.13f);
                cover = sat((tall - up) / m + 0.5f);
                c = mix(c, mix(f, hz, fg), cover);
            }
            if (up < m) {                                     /* the ground: turf, soil, stones; or the sea */
                float deep = (yg - (j + 0.5f)) * -m, a = sat(deep / m + 0.5f);
                Rgb f = g;
                if (surf == SURF_WATER) f = mix(g, w->night ? rgb3(4, 8, 22) : rgb3(8, 30, 66), sstep(0, 14 * (m > 1 ? m : 1), deep));
                else {
                    float turf = fmaxf(1.2f, 1.6f * m), sn = noise((float)si / 5, z / 2.5f) - 0.5f;
                    Rgb soil = mix(rgb3(116, 84, 56), rgb3(74, 54, 40), sstep(0, 22 * (m > 1 ? m : 1), deep + 4 * sn));
                    soil = mul(soil, 1 + 0.30f * sn);
                    if (surf == SURF_BEACH) soil = mul(rgb3(196, 172, 122), 0.9f + 0.2f * sn);
                    if (w->night) soil = mul(soil, 0.12f);
                    f = mix(g, soil, sstep(turf * 0.7f, turf * 1.4f, deep));
                }
                c = mix(c, mix(f, hz, fg), a);
            }
            put(rgb + (j * W + i) * 3, c);
        }
        if (surf == SURF_RUNWAY && fmod(fabs(si), 60.0) < fmax(mx, 0.8) && yg > 2 && yg < H + 2 && (w->night || w->vis < 4000 || m < 1.5f))
            glow(rgb, W, H, i + 0.5f, yg - 1.5f, 1.6f / fx + 0.6f, 1.6f / fy + 0.6f, rgb3(255, 226, 130), w->night || w->vis < 4000 ? 1.6f : 0.6f);
        if (gp && target) {                                   /* the glide path, dashed */
            double along = (gps - si) * facing;
            if (along > 0 && along < 9000 && ((int)(i * fx) / 6) % 3 == 0) {
                double gz = g_ap[target->ap].elev + along * tan(g_ap[target->ap].gs * DEG) + 15;
                float gy = Y - 20.0f / fy + (float)(s->z - gz) / m;       /* measured from the middle of the airplane */
                for (j = (int)gy - 1; j <= (int)gy + (fy < 1.5f ? 1 : 0); j++)
                    if (j >= 0 && j < H && j < yg) put(rgb + (j * W + i) * 3, w->night ? rgb3(255, 130, 255) : rgb3(255, 222, 50));
            }
        }
    }
    if (s->agl < 80 && !w->night) {                           /* its shadow */
        float ys = Y + (float)s->agl / m, rx = 5.0f / mx + 14.0f / fx, k0 = 0.5f * (1 - sstep(0, 80, (float)s->agl));
        for (j = (int)ys; j < (int)ys + (int)(5 / fy) + 1; j++) for (i = (int)(X - rx); i <= (int)(X + rx); i++) {
            float d = (i + 0.5f - X) / rx;
            uint8_t *p;
            if (i < 0 || i >= W || j < 0 || j >= H) continue;
            p = rgb + (j * W + i) * 3;
            put(p, mul(rgb3(p[0], p[1], p[2]), 1 - k0 * sat(1 - d * d)));
        }
    }
    if (w->rain) rain(rgb, W, H, t, 0.25f * facing);
}
