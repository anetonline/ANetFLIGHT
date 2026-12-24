/* ANetFLIGHT -- the flight model.  See sim.h. */
#include "sim.h"
#include "world.h"
#include "term.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define G 9.81

const Plane g_planes[PLANE_COUNT] = {
    { "Pipit 150", "two-seat trainer",
      "Slow, steady and forgiving. Fixed gear: nothing to forget.",
      760, 15.0, 10.0,  0.35, 0.090, 1.45, 0.50,  0.032, 0.055, 0.035, 0.000,
      2100, 90,   95, 32, 0,   52, 62,  85, 145,  95,  1.6, WHITE, LRED },
    { "Heron STOL", "bush plane",
      "Huge flaps and a big engine: in and out of very short strips.",
      1150, 21.0, 14.0, 0.40, 0.090, 1.60, 0.90,  0.040, 0.050, 0.050, 0.000,
      4200, 100, 200, 50, 0,   45, 55,  90, 150, 100,  2.0, YELLOW, BLUE },
    { "Swift RG", "fast tourer",
      "Quick and slippery, with retractable gear. Plan ahead.",
      1300, 15.0, 10.5, 0.28, 0.085, 1.40, 0.60,  0.024, 0.055, 0.035, 0.014,
      4600, 120, 220, 65, 1,   70, 80, 110, 200, 150,  1.4, LRED, WHITE },
};

static double rnd01(Sim *s) { s->seed = s->seed * 1664525u + 1013904223u; return ((s->seed >> 8) & 0xFFFF) / 65535.0; }
static double clampd(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
static double approach(double v, double target, double step)
{
    if (v < target) return v + step > target ? target : v + step;
    return v - step < target ? target : v - step;
}

void wind_at(const Weather *w, double gust, double *wx, double *wy)
{
    double spd = (w->wind_kt + gust) / KT_PER_MS, d = w->wind_dir * DEG;
    *wx = -sin(d) * spd;                 /* the wind blows FROM wind_dir */
    *wy = -cos(d) * spd;
}

static double mass(const Sim *s) { return s->pl->mass + s->fuel * 0.72; }

double sim_stall_kt(const Sim *s)
{
    double ff = s->flaps / (double)FLAP_NOTCHES, rho = 1.225 * exp(-s->z / 8500.0);
    return sqrt(2 * mass(s) * G / (rho * s->pl->S * (s->pl->clmax + s->pl->flap_cl * ff))) * KT_PER_MS;
}

static void reset(Sim *s, const Plane *pl, uint32_t seed)
{
    memset(s, 0, sizeof *s);
    s->pl = pl;
    s->engine = 1;
    s->gear_down = 1;
    s->fuel = pl->fuel_l * 0.8;
    s->seed = seed ? seed : 12345u;
}

void sim_place_on_runway(Sim *s, const Plane *pl, int ap, int end, uint32_t seed)
{
    RunwayEnd e;
    double h;
    reset(s, pl, seed);
    runway_end(ap, end, &e);
    h = e.hdg * DEG;
    s->x = e.x + sin(h) * 15;
    s->y = e.y + cos(h) * 15;
    s->z = g_ap[ap].elev;
    s->hdg = h;
    s->on_ground = 1;
    s->surface = SURF_RUNWAY;
    if (pl == &g_planes[PL_HERON]) s->flaps = 1;
}

void sim_place_in_air(Sim *s, const Plane *pl, double x, double y, double z, double hdg_deg, double kt, uint32_t seed)
{
    double rho, q, cl, alpha, cd, d;
    reset(s, pl, seed);
    s->x = x; s->y = y; s->z = z;
    s->hdg = hdg_deg * DEG;
    s->V = kt / KT_PER_MS;
    rho = 1.225 * exp(-z / 8500.0);
    q = 0.5 * rho * s->V * s->V;
    cl = mass(s) * G / (q * pl->S);
    alpha = (cl - pl->cl0) / pl->cla;
    s->theta = s->theta_t = alpha * DEG;
    s->gear_down = !pl->retract || kt < pl->vref + 15;
    cd = pl->cd0 + pl->k * cl * cl + (pl->retract && s->gear_down ? pl->gear_cd : 0);
    d = q * pl->S * cd;
    s->thr = clampd(d / (pl->tmax * fmax(0.05, 1 - s->V / pl->vprop)), 0, 1);
    s->agl = z - ground_h(x, y);
}

static void crash(Sim *s, const char *why)
{
    if (s->crashed) return;
    s->crashed = 1;
    s->ev_crash = 1;
    snprintf(s->crash_why, sizeof s->crash_why, "%s", why);
    s->gs = 0; s->V = 0; s->vx = s->vy = s->vz = 0;
}

static const char *surface_crash(int surf, int rolling)
{
    switch (surf) {
        case SURF_WATER:  return rolling ? "You ran off into the water." : "You came down in the water.";
        case SURF_FOREST: return rolling ? "You ran off into the trees." : "You flew into the trees.";
        case SURF_TOWN:   return rolling ? "You ran into the buildings." : "You came down in the town.";
        case SURF_ROCK:   return "You hit the rocks.";
    }
    return NULL;
}

/* the lift coefficient at `a` degrees; sets the stall flags */
static double lift_coef(Sim *s, double a)
{
    const Plane *p = s->pl;
    double ff = s->flaps / (double)FLAP_NOTCHES;
    double a_stall = (p->clmax - p->cl0) / p->cla;
    double cl = p->cl0 + p->cla * a + p->flap_cl * ff, clmax = p->clmax + p->flap_cl * ff;
    s->stall_warn = a > a_stall - 2.5;
    if (a > a_stall) {
        if (!s->stalled && !s->on_ground) s->phi += (rnd01(s) < 0.5 ? -1 : 1) * (6 + 8 * rnd01(s)) * DEG;  /* a wing drops */
        if (!s->on_ground) s->stalled = 1;
        cl = clmax - 0.06 * (a - a_stall) * clmax;
        if (cl < 0.35 * clmax) cl = 0.35 * clmax;
    } else if (a < a_stall - 1.0) s->stalled = 0;
    if (cl < -0.8) cl = -0.8;
    return cl;
}

static void touchdown(Sim *s, double gh)
{
    double fpm = s->vz < 0 ? -s->vz * 60.0 * FT_PER_M : 0, h = s->hdg;
    int ap = -1, surf = surface_at(s->x, s->y, &ap);
    const char *why;
    /* the wheels follow the way the aeroplane is moving: landing in a
     * steady crab lines it up with its track (the "kick" a pilot gives
     * with the rudder, done for you) */
    if (s->vx * s->vx + s->vy * s->vy > 4.0) {
        s->hdg = atan2(s->vx, s->vy);
        if (s->hdg < 0) s->hdg += 2 * M_PI;
        h = s->hdg;
    }
    s->td_fpm = fpm; s->td_x = s->x; s->td_y = s->y; s->td_hdg = s->hdg / DEG;
    s->td_phi = s->phi / DEG; s->td_theta = s->theta / DEG; s->td_kt = s->V * KT_PER_MS;
    s->td_surface = surf; s->td_ap = surf == SURF_RUNWAY ? ap : -1;
    s->z = gh;
    if ((why = surface_crash(surf, 0)) != NULL) { crash(s, why); return; }
    if (fpm > 950) { crash(s, "You hit the ground far too hard."); return; }
    if (fabs(s->phi) > 12 * DEG) { crash(s, "A wingtip hit the ground and you cartwheeled."); return; }
    if (s->theta < -2.5 * DEG && fpm > 150) { crash(s, "You landed nose-first and the propeller struck."); return; }
    if (s->pl->retract && !s->gear_down) { crash(s, "You landed with the gear up."); return; }
    {
        double ahead = ground_h(s->x + sin(h) * 6, s->y + cos(h) * 6);
        if (ahead - gh > 1.2 && fpm < 2000) { crash(s, "You flew into the hillside."); return; }
    }
    s->on_ground = 1;
    s->ev_touchdown = 1;
    s->gs = s->vx * sin(h) + s->vy * cos(h);
    if (s->gs < 0) s->gs = 0;
    s->gamma = 0;
    if (s->theta < 0) s->theta = 0;
    s->vz = 0;
    s->stalled = 0;
}

void sim_step(Sim *s, const Weather *w, double dt)
{
    const Plane *p = s->pl;
    double rho = 1.225 * exp(-s->z / 8500.0), m = mass(s), W = m * G;
    double ff = s->flaps / (double)FLAP_NOTCHES;
    double wx, wy, dwx, dwy, sh, ch, cl, cd, q, L, D, T, gh, a;
    if (s->crashed) return;
    s->t += dt;

    /* ---- weather ---- */
    if (rnd01(s) < dt / 2.0) s->gust_tgt = (w->gust_kt > w->wind_kt ? (w->gust_kt - w->wind_kt) * rnd01(s) : 0);
    s->gust = approach(s->gust, s->gust_tgt, 6.0 * dt);
    if (rnd01(s) < dt / 1.2) s->wvert_tgt = (rnd01(s) - 0.5) * 2 * (0.4 + 2.6 * w->turb) * (s->agl < 30 ? s->agl / 30 : 1);
    s->wvert = approach(s->wvert, s->wvert_tgt, 3.0 * dt);
    if (w->turb > 0 && !s->on_ground) {
        s->turb_r = clampd(s->turb_r + (rnd01(s) - 0.5) * w->turb * 1.6 * dt * 10, -w->turb * 0.25, w->turb * 0.25);
        s->turb_p = clampd(s->turb_p + (rnd01(s) - 0.5) * w->turb * 0.6 * dt * 10, -w->turb * 0.08, w->turb * 0.08);
        s->phi += s->turb_r * dt;
        s->theta += s->turb_p * dt;
    }
    wind_at(w, s->gust, &wx, &wy);
    dwx = wx - s->wx; dwy = wy - s->wy;
    s->wx = wx; s->wy = wy;

    /* ---- engine and fuel ---- */
    if (s->engine) {
        s->fuel -= p->burn_lph * (0.12 + 0.88 * s->thr) * dt / 3600.0;
        if (s->fuel <= 0) { s->fuel = 0; s->engine = 0; }
    }
    T = s->engine ? s->thr * p->tmax * fmax(0, 1 - s->V / p->vprop) * rho / 1.225 : 0;

    /* ---- attitude follows the controls ---- */
    s->theta_t = clampd(s->theta_t, -20 * DEG, 20 * DEG);
    s->phi_t = clampd(s->phi_t, -60 * DEG, 60 * DEG);
    if (s->stalled) s->theta_t -= 9 * DEG * dt;        /* the nose drops in a stall */
    sh = sin(s->hdg); ch = cos(s->hdg);

    if (!s->on_ground) {
        double kf, cg = cos(s->gamma);
        s->theta = approach(s->theta, s->theta_t, 7 * DEG * dt);
        s->phi = approach(s->phi, s->phi_t, 30 * DEG * dt);
        s->V -= (dwx * sh + dwy * ch) * cg;           /* a gust from behind costs airspeed */
        if (s->V < 3) s->V = 3;
        a = (s->theta - s->gamma) / DEG;
        s->alpha = a;
        cl = lift_coef(s, a);
        q = 0.5 * rho * s->V * s->V;
        kf = s->agl < p->span ? 0.35 + 0.65 * s->agl / p->span : 1.0;   /* ground effect */
        cd = p->cd0 + p->flap_cd * ff + (p->retract && s->gear_down ? p->gear_cd : 0) + p->k * kf * cl * cl + (s->engine ? 0 : 0.012);
        L = q * p->S * cl;
        D = q * p->S * cd;
        s->V += ((T * cos(a * DEG) - D) / m - G * sin(s->gamma)) * dt;
        s->gamma += (L * cos(s->phi) + T * sin(a * DEG) - W * cg) / (m * s->V) * dt;
        s->gamma = clampd(s->gamma, -1.3, 1.3);
        s->hdg += L * sin(s->phi) / (m * s->V * fmax(0.2, cg)) * dt;
        s->hdg = fmod(s->hdg + 4 * 3.14159265358979, 2 * 3.14159265358979);
        if (s->V < 3) s->V = 3;
        sh = sin(s->hdg); ch = cos(s->hdg);
        s->vx = s->V * cos(s->gamma) * sh + wx;
        s->vy = s->V * cos(s->gamma) * ch + wy;
        s->vz = s->V * sin(s->gamma) + s->wvert;
        s->x += s->vx * dt; s->y += s->vy * dt; s->z += s->vz * dt;
        gh = ground_h(s->x, s->y);
        s->agl = s->z - gh;
        s->surface = -1;
        {
            double kt = s->V * KT_PER_MS;
            s->overspeed = kt > p->vne;
            s->flap_overspeed = s->flaps > 0 && kt > p->vfe;
            if (kt > p->vne * 1.15) { crash(s, "You went far too fast and the airframe broke up."); return; }
        }
        if (s->agl <= 0) touchdown(s, gh);
        return;
    }

    /* ---- on the ground ---- */
    {
        double wa = wx * sh + wy * ch, cross = wx * ch - wy * sh, va, N, mu;
        int ap;
        s->surface = surface_at(s->x, s->y, &ap);
        va = s->gs - wa;                             /* airspeed along the nose */
        s->V = va > 0 ? va : 0;
        if (va > 0.55 * p->vr / KT_PER_MS) s->theta = approach(s->theta, clampd(s->theta_t, 0, 12 * DEG), 6 * DEG * dt);
        else s->theta = approach(s->theta, 0, 6 * DEG * dt);
        s->phi = approach(s->phi, 0, 40 * DEG * dt);
        s->gamma = 0;
        a = s->theta / DEG;
        s->alpha = a;
        cl = lift_coef(s, a);
        q = 0.5 * rho * s->V * s->V;
        L = q * p->S * cl;
        D = q * p->S * (p->cd0 + p->flap_cd * ff + p->k * 0.4 * cl * cl);
        N = W - L > 0 ? W - L : 0;
        mu = s->surface == SURF_RUNWAY ? 0.02 : 0.05;
        if (s->brakes) mu += s->surface == SURF_RUNWAY ? 0.40 : 0.25;
        s->gs += ((T - D) / m - (s->gs > 0.05 ? mu * N / m : 0)) * dt;
        if (s->gs < 0.05 && T < mu * N) s->gs = 0;
        if (s->gs < 0) s->gs = 0;
        if (s->gs > 1) s->hdg -= 0.004 * cross * dt * fmin(1.0, 8.0 / s->gs);   /* weathervaning */
        s->x += s->gs * sh * dt;
        s->y += s->gs * ch * dt;
        s->z = ground_h(s->x, s->y);
        s->vx = s->gs * sh; s->vy = s->gs * ch; s->vz = 0;
        s->agl = 0;
        {
            const char *why = surface_crash(s->surface, 1);
            if (why && s->gs > 1.5) { crash(s, why); return; }
        }
        if (L > W && va > 0.8 * p->vr / KT_PER_MS) {
            s->on_ground = 0;
            s->ev_liftoff = 1;
            s->gamma = 0.02;
            s->V = va;
            s->z += 0.05;
        }
    }
}
