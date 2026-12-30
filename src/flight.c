/* ANetFLIGHT -- missions and the flight loop.  See flight.h. */
#include "flight.h"
#include "world.h"
#include "view.h"
#include "gfx.h"
#include "term.h"
#include "pad.h"
#include "caps.h"
#include "hd.h"
#include "snd.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FRAME_MS  80                   /* 12.5 frames a second, kind to slow links */
#define SUBSTEPS  4
#define DT        (FRAME_MS / 1000.0 / SUBSTEPS)
#define PI        3.14159265358979

/*                 wind dir kt gust turb   vis   ceiling clouds rain night */
const Mission g_missions[MISSION_COUNT] = {
    { "First Hop", "Harbor Point to Gull Island",
      "Your first solo! Take off from Harbor Point on runway 09 and land on\n"
      "the strip at Gull Island, five kilometers straight ahead across the bay.\n"
      "\n"
      "Full power (A), and at 52 knots raise the nose (Down arrow) to about\n"
      "8 degrees. Climb at 65 knots. Over the bay, ease the power back and let\n"
      "the nose down. Put the flaps out (F), slow to about 62 knots and aim at\n"
      "the white bars. The PAPI lights beside the runway show two white and\n"
      "two red when you are on the glide path. Just above the runway, power\n"
      "off and raise the nose a little: let it settle. Then brake (B).",
      PL_PIPIT, 0, AP_HARBOR, 0, 0, 0, 0, 0, 0, AP_GULL, 0, 0,
      { 90, 4, 0, 0.05, 30000, 1200, 1, 0, 0 } },
    { "Pattern Work", "Harbor Point circuit",
      "Take off, climb to 1,000 feet, fly a circuit and land back at Harbor\n"
      "Point. Either end of the runway will do: the wind favors 27.\n"
      "\n"
      "Turn with the Left and Right arrows (bank) and SPACE to roll level.\n"
      "Climb out, turn round, fly back along the coast downwind, then turn in\n"
      "to line up with the runway a couple of kilometers out. The ALIGN and\n"
      "GLIDE needles on the panel help, and V switches to the side view.\n"
      "You must reach 1,000 feet and fly 2 km from the field first.",
      PL_PIPIT, 0, AP_HARBOR, 0, 0, 0, 0, 0, 0, AP_HARBOR, 1, 0,
      { 260, 8, 12, 0.15, 30000, 1100, 1, 0, 0 } },
    { "Crosswind at Saltmarsh", "final approach, runway 09",
      "You're on a long final for Saltmarsh runway 09, and the wind is\n"
      "blowing hard from the north, straight across the runway.\n"
      "\n"
      "The wind pushes you sideways: point the nose a little into it (left)\n"
      "so that the runway stays straight ahead. That's called crabbing.\n"
      "Just before touchdown, straighten up with the runway so the wheels\n"
      "land rolling the right way. Expect gusts. Don't land in the marsh.",
      PL_PIPIT, 1, 0, 0, 10500, 800, 1200, 90, 85, AP_SALTMARSH, 0, 0,
      { 360, 13, 21, 0.30, 25000, 1300, 1, 0, 0 } },
    { "Cedar Ridge Mail", "the strip behind the ridge",
      "The mail for Cedar Ridge goes in the bush plane. The strip is only\n"
      "550 meters long and sits on a shelf in the hills, just past a high\n"
      "ridge. Clear the ridge, then get down quickly: full flaps, power back,\n"
      "nose down, and keep the speed near 55 knots.\n"
      "\n"
      "Fly through the pass in the ridge. There's no PAPI up here: the glide\n"
      "path is a steep 6 degrees, so use the GLIDE needle and the side view's\n"
      "yellow guide (V). Don't run off the end: there's a forest there.",
      PL_HERON, 1, 0, 0, 6000, 9500, 4900, 90, 90, AP_CEDAR, 0, 0,
      { 80, 10, 16, 0.45, 25000, 2400, 1, 0, 0 } },
    { "Fog at Port Alder", "instrument approach, runway 27",
      "Port Alder is fogged in: cloud down to 850 feet, and two kilometers\n"
      "of visibility below that. You can't see the runway, so fly the needles.\n"
      "\n"
      "ALIGN shows the runway's center line: fly toward the needle, so if it\n"
      "is to the left, turn a little left. GLIDE shows the glide path: if it\n"
      "says HIGH, ease the nose down; LOW, ease it up and add power. Keep the\n"
      "needles centered and the runway's lights will appear out of the murk.",
      PL_PIPIT, 1, 0, 0, -8500, 1800, 2000, 270, 85, AP_ALDER, 0, 0,
      { 250, 6, 0, 0.10, 2200, 260, 2, 0, 0 } },
    { "Night Freight", "Harbor Point to Saltmarsh",
      "The night freight run in the Swift: fast, with retractable gear.\n"
      "Take off from Harbor Point 09 and land at Saltmarsh, 17 km east.\n"
      "\n"
      "Raise the gear (G) once you're climbing, and remember to put it down\n"
      "again before you land! The runways are outlined in yellow lights; the\n"
      "green bar is the near end. T speeds up time in the cruise.",
      PL_SWIFT, 0, AP_HARBOR, 0, 0, 0, 0, 0, 0, AP_SALTMARSH, 0, 0,
      { 120, 6, 0, 0.05, 30000, 0, 0, 0, 1 } },
    { "Dead Stick", "over Gull Bay",
      "A routine flight over Gull Bay... until the engine stops. With no power\n"
      "you're a glider: lower the nose to keep about 65 knots, or you'll\n"
      "stall. You can reach Gull Island below you, or Harbor Point to the west\n"
      "if you're careful. Any runway will do; a field is better than the bay.\n"
      "\n"
      "Don't put the flaps out until you're sure you'll make it.",
      PL_PIPIT, 1, 0, 0, 7600, -1200, 3000, 270, 90, -1, 0, 12,
      { 270, 7, 0, 0.10, 30000, 1500, 1, 0, 0 } },
    { "Storm Run", "Harbor Point in the rain",
      "The last flight of the day, and the weather has turned: rain, low\n"
      "cloud, turbulence and a gusty crosswind. Bring the Swift into Harbor\n"
      "Point runway 09.\n"
      "\n"
      "You start in the cloud. Fly the needles down, break out below 1,600\n"
      "feet, and land. Carry a few knots extra in the gusts, gear down, and\n"
      "keep it straight. Do this well and you're a real pilot.",
      PL_SWIFT, 1, 0, 0, -9000, 0, 2500, 90, 130, AP_HARBOR, 0, 0,
      { 40, 18, 30, 0.70, 5000, 500, 2, 1, 0 } },
};

void mission_daily(long day, Mission *m, char *title, int n)
{
    static const int POOL[] = { 0, 2, 3, 4, 7 };
    uint32_t s = (uint32_t)day * 2654435761u;
    int pick;
    double rh;
    s = s * 1664525u + 1013904223u;
    pick = POOL[(s >> 16) % 5];
    *m = g_missions[pick];
    rh = g_ap[m->target].hdg + (m->target == AP_ALDER ? 180 : 0);
    s = s * 1664525u + 1013904223u; m->wx.wind_dir = fmod(rh + ((int)((s >> 16) % 141) - 70) + 360, 360);
    s = s * 1664525u + 1013904223u; m->wx.wind_kt = 3 + (s >> 16) % 16;
    s = s * 1664525u + 1013904223u; m->wx.gust_kt = m->wx.wind_kt + (s >> 16) % 11;
    s = s * 1664525u + 1013904223u; m->wx.turb = ((s >> 16) % 60) / 100.0;
    s = s * 1664525u + 1013904223u;
    if (pick != 4 && pick != 7) m->wx.night = ((s >> 16) % 4) == 0;
    snprintf(title, (size_t)n, "Daily Challenge: %s", m->name);
}

/* ------------------------------------------------------------------ */
/*  helpers                                                            */
/* ------------------------------------------------------------------ */
static double clampd(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
static double wrap_pi(double a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }

static void comma(long v, char *out, size_t n)
{
    char t[24];
    int len, i, j = 0;
    snprintf(t, sizeof t, "%ld", v < 0 ? -v : v);
    len = (int)strlen(t);
    if (v < 0 && n > 1) out[j++] = '-';
    for (i = 0; i < len && j + 2 < (int)n; i++) {
        out[j++] = t[i];
        if ((len - i - 1) % 3 == 0 && i < len - 1) out[j++] = ',';
    }
    out[j] = 0;
}

/* the runway end you'd land on: the one whose heading is closest to yours */
static void pick_end(int ap, double hdg_rad, RunwayEnd *e)
{
    RunwayEnd a, b;
    runway_end(ap, 0, &a);
    runway_end(ap, 1, &b);
    *e = fabs(wrap_pi(a.hdg * DEG - hdg_rad)) <= fabs(wrap_pi(b.hdg * DEG - hdg_rad)) ? a : b;
}

static int nearest_airport(double x, double y)
{
    int i, best = 0;
    double bd = 1e18;
    for (i = 0; i < AIRPORT_COUNT; i++) {
        double h = g_ap[i].hdg * DEG;
        double cx = g_ap[i].x + sin(h) * g_ap[i].len / 2, cy = g_ap[i].y + cos(h) * g_ap[i].len / 2;
        double d = (cx - x) * (cx - x) + (cy - y) * (cy - y);
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

/* ------------------------------------------------------------------ */
/*  the state of one flight                                            */
/* ------------------------------------------------------------------ */
typedef struct {
    const Mission *m;
    const char *title;
    int free_flight;
    Sim s;
    Weather w;
    Pilot *p;
    int view, hud, warp, paused;
    RunwayEnd tgt;
    int have_tgt, tgt_ap;
    char msg[80]; int msg_c; double msg_t;
    int landed;                        /* touched down, still rolling */
    double stop_t;
    int engine_failed;
    double max_agl_ft, max_dist;
    int circuit_done;
    long frames;
    int samples, good;                 /* stable-approach samples */
    /* the test autopilot */
    int ap_on, ap_est, ap_end_locked, ap_climb, ap_dead_go;
    uint64_t last_key;
    int pad_bank;                          /* the gamepad's stick is holding the bank */
    RunwayEnd ap_end;
} Flight;

static void say(Flight *f, const char *s, int color, double secs)
{
    snprintf(f->msg, sizeof f->msg, "%s", s);
    f->msg_c = color;
    f->msg_t = secs;
}

/* ------------------------------------------------------------------ */
/*  panel                                                              */
/* ------------------------------------------------------------------ */
static void bar(int x, int y, int width, double frac, uint8_t on, uint8_t off)
{
    int i, n = (int)(frac * width + 0.5);
    if (n < 0) n = 0;
    if (n > width) n = width;
    for (i = 0; i < width; i++) scr_putc(x + i, y, i < n ? 0xDB : 0xB0, i < n ? on : off);
}

/* a needle on a dotted scale; dev -1..+1 (beyond: pinned) */
static void needle(int x, int y, int width, double dev, uint8_t c)
{
    int i, mid = width / 2, pos = mid + (int)floor(clampd(dev, -1, 1) * mid + 0.5);
    for (i = 0; i < width; i++) scr_putc(x + i, y, i == mid ? 0xC5 : 0xFA, ATTR(i == mid ? GRAY : DGRAY, BLACK));
    scr_putc(x + pos, y, 0xFE, ATTR(c, BLACK));
}

static void draw_status(Flight *f)
{
    char t[90];
    long secs = (long)f->s.t;
    int x;
    for (x = 1; x <= SCR_W; x++) scr_putc(x, 1, ' ', ATTR(WHITE, BLUE));
    scr_printf(2, 1, ATTR(YELLOW, BLUE), "%.44s", f->title);
    snprintf(t, sizeof t, "%s%s  %ld:%02ld", f->warp > 1 ? (f->warp == 2 ? "TIME x2  " : f->warp == 4 ? "TIME x4  " : "TIME x8  ") : "",
             f->view ? "SIDE VIEW" : "COCKPIT", secs / 60, secs % 60);
    scr_put(SCR_W - (int)strlen(t), 1, t, ATTR(f->warp > 1 ? LCYAN : WHITE, BLUE));
}

/* the warnings (or the latest message) on row y, the keys under it */
static void panel_bottom(Flight *f, int y)
{
    const Sim *s = &f->s;
    const Plane *p = s->pl;
    {
        const char *warn = NULL;
        int wc = LRED;
        if (s->stall_warn && !s->on_ground) warn = (f->frames / 3) % 2 ? "** STALL **" : "   STALL   ";
        else if (s->overspeed) warn = "OVERSPEED - nose up, power back";
        else if (!s->on_ground && s->vz < -4 && s->agl < 120 && s->agl / -s->vz < 7) {
            double along = 0, across = 0;
            if (f->have_tgt) runway_local(&f->tgt, s->x, s->y, &along, &across);
            if (!(f->have_tgt && along > -2500 && along < 300 && fabs(across) < 150 && s->vz > -6)) warn = "TERRAIN - PULL UP";
        }
        else if (p->retract && !s->gear_down && !s->on_ground && s->agl < 180 && s->thr < 0.4) warn = "GEAR UP! - press G";
        else if (s->flap_overspeed) { warn = "Too fast for flaps"; wc = YELLOW; }
        else if (!s->engine && !s->on_ground && !s->crashed) { warn = s->fuel <= 0 ? "OUT OF FUEL - glide!" : "ENGINE OUT - glide!"; wc = YELLOW; }
        if (warn) {
            scr_center(y, warn, ATTR(wc, BLACK));
            /* the urgent ones beep (the stall has its horn) */
            if (wc == LRED && !s->stall_warn && f->frames % 19 == 0) snd_sfx(SFX_WARN);
        }
        else if (f->msg_t > 0 && f->msg[0]) scr_center(y, f->msg, ATTR(f->msg_c, BLACK));
    }
    y++;                                              /* the keys */
    scr_put(2, y, s->on_ground ? pad_present() ? "Gamepad: stick steers/pitches  triggers power  LB/RB flaps  A brakes  Y view"
                               : "Arrows steer/pitch  A/Z power  F/R flaps  B brakes  V view  P pause  Q quit"
                               : pad_present() ? "Gamepad: stick flies  triggers power  LB/RB flaps  B gear  Y view  START pause"
                               : "Arrows fly  SPC level  A/Z power  F/R flaps  G gear  V view  T time  P pause",
            ATTR(DGRAY, BLACK));
}


/* ------------------------------------------------------------------ */
/*  the HD panel: round gauges on rows 19-22, a read-out beside them   */
/* ------------------------------------------------------------------ */
#define PANEL_Y ((19 - 1) * 16)               /* in 8 x 16 cells: the top of row 19 */
static double rpm_of(const Sim *s)            /* 0 idle .. 1 full power; < 0 stopped */
{
    if (!s->engine || s->crashed) return -1;
    return clampd(0.08 + 0.80 * s->thr + 0.25 * s->V / (s->pl->vne / KT_PER_MS), 0, 1);
}

static void draw_panel_hd(Flight *f)
{
    const Sim *s = &f->s;
    const Plane *p = s->pl;
    int plane = (int)(p - g_planes), x = 0;
    double kt = s->V * KT_PER_MS, vs = s->vz * 60 * FT_PER_M, alt = s->z * FT_PER_M, rpm = rpm_of(s);
    double stall = sim_stall_kt(s);
    char t[40], a[24];
    uint8_t spd_c = kt < stall * 1.1 && !s->on_ground ? LRED : kt > p->vne ? LRED : (s->flaps && kt > p->vfe) ? YELLOW : LGREEN;
    int hdg = (int)floor(s->hdg / DEG + 0.5) % 360;

    scr_fill(1, 19, 80, 6, ' ', ATTR(GRAY, BLACK));
    /* the read-out, beside the gauges */
    scr_fill(57, 19, 24, 4, ' ', ATTR(GRAY, BLUE));
    scr_put(58, 19, "SPD", ATTR(LCYAN, BLUE));
    scr_printf(62, 19, ATTR(spd_c == LGREEN ? WHITE : spd_c, BLUE), "%3d kt", (int)floor(kt + 0.5));
    comma((long)floor(alt + 0.5), a, sizeof a);
    scr_put(69, 19, "ALT", ATTR(LCYAN, BLUE));
    scr_printf(73, 19, ATTR(WHITE, BLUE), "%6s", a);
    scr_put(58, 20, "CLB", ATTR(LCYAN, BLUE));
    scr_printf(62, 20, ATTR(vs < -1000 ? LRED : vs < -700 ? YELLOW : WHITE, BLUE), "%c%d", vs >= 0 ? '+' : '-', (int)fabs(floor(vs / 10 + 0.5) * 10));
    scr_put(69, 20, "HDG", ATTR(LCYAN, BLUE));
    scr_printf(73, 20, ATTR(WHITE, BLUE), "%03d\xF8", hdg == 0 ? 360 : hdg);
    scr_printf(77, 20, ATTR(DGRAY, BLUE), "%s", s->on_ground ? "GND" : "");
    if (f->have_tgt) {
        double dx = f->tgt.x - s->x, dy = f->tgt.y - s->y, dist = sqrt(dx * dx + dy * dy);
        snprintf(t, sizeof t, "\xAF %s %s", g_ap[f->tgt.ap].code, f->tgt.num);
        scr_put(58, 21, t, ATTR(YELLOW, BLUE));
        if (dist >= 10000) snprintf(t, sizeof t, "%3.0f km", dist / 1000); else snprintf(t, sizeof t, "%4.1f km", dist / 1000);
        scr_put(67, 21, t, ATTR(WHITE, BLUE));
    }
    {
        int wd = (int)floor(f->w.wind_dir + 0.5) % 360;
        if (f->w.wind_kt < 1) snprintf(t, sizeof t, "calm");
        else snprintf(t, sizeof t, "%03d/%d", wd == 0 ? 360 : wd, (int)f->w.wind_kt);
        scr_put(75, 21, t, ATTR(LCYAN, BLUE));
    }
    snprintf(t, sizeof t, "F%d", s->flaps);
    scr_put(58, 22, t, ATTR(s->flaps ? (s->flap_overspeed ? LRED : YELLOW) : GRAY, BLUE));
    if (!p->retract) scr_put(61, 22, "FIXED", ATTR(GRAY, BLUE));
    else scr_put(61, 22, s->gear_down ? "GEAR\x19" : "GEAR\x18", ATTR(s->gear_down ? LGREEN : (!s->on_ground && s->agl < 300 ? LRED : GRAY), BLUE));
    scr_put(67, 22, s->brakes ? "BRK" : "   ", ATTR(LRED, BLUE));
    scr_printf(71, 22, ATTR(s->fuel < p->fuel_l * 0.15 ? LRED : GRAY, BLUE), "FUEL %3d", (int)s->fuel);
    panel_bottom(f, 23);

    /* the gauges: faces, then what moves over them */
    gfx_hd_screen(HD_ASI(plane), x, PANEL_Y, 1, 0);
    {
        int top = g_hd_asi_top[plane < 3 ? plane : 0];
        gfx_hd_needle(HD_NLONG_0, x, PANEL_Y, -150 + 300 * clampd(kt, 0, top) / top);
    }
    x += HD_GAUGE;
    {   /* the attitude: a strip banked by 5-degree steps, slid for pitch; left bank is right bank mirrored */
        double roll = s->phi / DEG, pitch = s->theta / DEG;
        int k = (int)floor(fabs(clampd(roll, -60, 60)) / 5.0 + 0.5), shift;
        double c = cos(k * 5 * DEG);
        shift = (int)floor(clampd(pitch, -15, 15) * HD_AI_PX_PER_DEG / c + 0.5);
        if (shift > HD_AI_SHIFT) shift = HD_AI_SHIFT;
        if (shift < -HD_AI_SHIFT) shift = -HD_AI_SHIFT;
        gfx_hd_horizon(HD_AIS_0 + k, x, PANEL_Y, shift, roll > 0 ? 1 : 0);
        gfx_hd_screen(HD_AI, x, PANEL_Y, 1, 0);
    }
    x += HD_GAUGE;
    gfx_hd_screen(HD_ALT, x, PANEL_Y, 1, 0);
    gfx_hd_needle(HD_NSHORT_0, x, PANEL_Y, fmod(fmax(alt, 0), 10000.0) / 10000.0 * 360.0);
    gfx_hd_needle(HD_NLONG_0, x, PANEL_Y, fmod(fmax(alt, 0), 1000.0) / 1000.0 * 360.0);
    x += HD_GAUGE;
    gfx_hd_screen(HD_VSI, x, PANEL_Y, 1, 0);
    gfx_hd_needle(HD_NLONG_0, x, PANEL_Y, -90 + 170 * clampd(vs, -2000, 2000) / 2000);
    x += HD_GAUGE;
    gfx_hd_screen(HD_HDG, x, PANEL_Y, 1, 0);
    if (f->have_tgt) gfx_hd_needle(HD_NBUG_0, x, PANEL_Y, atan2(f->tgt.x - s->x, f->tgt.y - s->y) / DEG);
    gfx_hd_needle(HD_NLONG_0, x, PANEL_Y, s->hdg / DEG);
    x += HD_GAUGE;
    gfx_hd_screen(HD_NAV, x, PANEL_Y, 1, 0);
    if (f->have_tgt) {
        double along, across;
        runway_local(&f->tgt, s->x, s->y, &along, &across);
        if (along < 0 && -along < 16000) {
            double loc = atan2(across, -along) / DEG;
            double gsd = atan2(s->z - g_ap[f->tgt.ap].elev, -along) / DEG - g_ap[f->tgt.ap].gs;
            /* right of the line: the needle sits left (fly to it); high: it sits low */
            gfx_hd_screen(HD_NAVV, x + 31 - (int)floor(clampd(loc / 5.0, -1, 1) * 16 + 0.5), PANEL_Y + 12, 1, 0);
            gfx_hd_screen(HD_NAVH, x + 12, PANEL_Y + 31 + (int)floor(clampd(gsd / 1.4, -1, 1) * 16 + 0.5), 1, 0);
        }
    }
    x += HD_GAUGE;
    gfx_hd_screen(HD_TACH, x, PANEL_Y, 1, 0);
    gfx_hd_needle(HD_NLONG_0, x, PANEL_Y, -135 + 270 * (rpm < 0 ? 0 : 700 + 2000 * rpm) / 3000);
}

static void draw_panel_text(Flight *f)
{
    const Sim *s = &f->s;
    const Plane *p = s->pl;
    char a[24], b[24], line[100];
    double kt = s->V * KT_PER_MS, vs = s->vz * 60 * FT_PER_M, stall = sim_stall_kt(s);
    long alt = (long)floor(s->z * FT_PER_M + 0.5), agl = (long)floor(s->agl * FT_PER_M + 0.5);
    int hdg = (int)floor(s->hdg / DEG + 0.5) % 360;
    uint8_t spd_c = kt < stall * 1.1 && !s->on_ground ? LRED : kt > p->vne ? LRED : (s->flaps && kt > p->vfe) ? YELLOW : LGREEN;
    int y = 19, i;

    scr_fill(1, 19, 80, 6, ' ', ATTR(GRAY, BLACK));
    /* row 1: speed, height, climb, heading */
    scr_put(2, y, "SPEED", ATTR(DGRAY, BLACK));
    scr_printf(8, y, ATTR(spd_c, BLACK), "%3d kt", (int)floor(kt + 0.5));
    bar(15, y, 12, kt / p->vne, ATTR(spd_c, BLACK), ATTR(DGRAY, BLACK));
    comma(alt, a, sizeof a);
    scr_put(29, y, "ALT", ATTR(DGRAY, BLACK));
    scr_printf(33, y, ATTR(WHITE, BLACK), "%6s ft", a);
    comma(agl < 0 ? 0 : agl, b, sizeof b);
    scr_put(44, y, "AGL", ATTR(DGRAY, BLACK));
    scr_printf(48, y, ATTR(agl < 200 && !s->on_ground ? YELLOW : GRAY, BLACK), "%5s", b);
    scr_put(55, y, "CLIMB", ATTR(DGRAY, BLACK));
    scr_printf(61, y, ATTR(vs < -1000 ? LRED : vs < -700 ? YELLOW : WHITE, BLACK), "%c%4d", vs >= 0 ? '+' : '-', (int)fabs(floor(vs / 10 + 0.5) * 10));
    scr_put(67, y, "HDG", ATTR(DGRAY, BLACK));
    scr_printf(71, y, ATTR(WHITE, BLACK), "%03d\xF8", hdg == 0 ? 360 : hdg);
    scr_printf(76, y, ATTR(DGRAY, BLACK), "%s", s->on_ground ? "GND" : "");

    /* row 2: power, flaps, gear, brakes, fuel */
    y++;
    scr_put(2, y, "POWER", ATTR(DGRAY, BLACK));
    bar(8, y, 10, s->thr, ATTR(s->engine ? LCYAN : LRED, BLACK), ATTR(DGRAY, BLACK));
    scr_printf(19, y, ATTR(s->engine ? WHITE : LRED, BLACK), s->engine ? "%3d%%" : " OFF", (int)floor(s->thr * 100 + 0.5));
    scr_put(25, y, "FLAPS", ATTR(DGRAY, BLACK));
    for (i = 0; i < FLAP_NOTCHES; i++) scr_putc(31 + i, y, i < s->flaps ? 0xFE : 0xFA, ATTR(i < s->flaps ? (s->flap_overspeed ? LRED : YELLOW) : DGRAY, BLACK));
    scr_put(36, y, "GEAR", ATTR(DGRAY, BLACK));
    if (!p->retract) scr_put(41, y, "FIXED", ATTR(DGRAY, BLACK));
    else scr_put(41, y, s->gear_down ? "DOWN " : "UP   ", ATTR(s->gear_down ? LGREEN : (!s->on_ground && s->agl < 300 ? LRED : GRAY), BLACK));
    scr_put(48, y, "BRAKES", ATTR(DGRAY, BLACK));
    scr_put(55, y, s->brakes ? "ON " : "off", ATTR(s->brakes ? LRED : DGRAY, BLACK));
    scr_put(60, y, "FUEL", ATTR(DGRAY, BLACK));
    bar(65, y, 8, s->fuel / p->fuel_l, ATTR(s->fuel < p->fuel_l * 0.15 ? LRED : LGREEN, BLACK), ATTR(DGRAY, BLACK));
    scr_printf(74, y, ATTR(GRAY, BLACK), "%3dL", (int)s->fuel);

    /* row 3: wind, the runway, the needles */
    y++;
    {
        int wd = (int)floor(f->w.wind_dir + 0.5) % 360;
        if (f->w.gust_kt > f->w.wind_kt + 2) snprintf(line, sizeof line, "%03d/%dG%d", wd == 0 ? 360 : wd, (int)f->w.wind_kt, (int)f->w.gust_kt);
        else if (f->w.wind_kt < 1) snprintf(line, sizeof line, "calm");
        else snprintf(line, sizeof line, "%03d/%d kt", wd == 0 ? 360 : wd, (int)f->w.wind_kt);
        scr_put(2, y, "WIND", ATTR(DGRAY, BLACK));
        scr_put(7, y, line, ATTR(LCYAN, BLACK));
    }
    if (f->have_tgt) {
        double along, across, dist, dx = f->tgt.x - s->x, dy = f->tgt.y - s->y;
        runway_local(&f->tgt, s->x, s->y, &along, &across);
        dist = sqrt(dx * dx + dy * dy);
        snprintf(line, sizeof line, "\xAF %s %s", g_ap[f->tgt.ap].code, f->tgt.num);
        scr_put(19, y, line, ATTR(YELLOW, BLACK));
        if (dist >= 10000) snprintf(line, sizeof line, "%3.0f km", dist / 1000);
        else snprintf(line, sizeof line, "%4.1f km", dist / 1000);
        scr_put(28, y, line, ATTR(WHITE, BLACK));
        if (along < 0 && -along < 16000) {
            double loc = atan2(across, -along) / DEG;             /* + : we are right of the line */
            double gsd = atan2(s->z - g_ap[f->tgt.ap].elev, -along) / DEG - g_ap[f->tgt.ap].gs;
            scr_put(37, y, "ALIGN", ATTR(DGRAY, BLACK));
            needle(43, y, 11, -loc / 5.0, fabs(loc) < 1.5 ? LGREEN : YELLOW);
            scr_put(56, y, "GLIDE", ATTR(DGRAY, BLACK));
            scr_put(62, y, "LO", ATTR(DGRAY, BLACK));
            needle(65, y, 9, gsd / 1.4, fabs(gsd) < 0.4 ? LGREEN : YELLOW);
            scr_put(75, y, "HI", ATTR(DGRAY, BLACK));
        } else if (along >= 0 && along <= g_ap[f->tgt.ap].len + 60 && fabs(across) < 150) {
            int left = (int)(g_ap[f->tgt.ap].len - along);
            if (left > 0) snprintf(line, sizeof line, "over the runway, %d m of it left", left);
            else snprintf(line, sizeof line, "past the end of the runway");
            scr_put(37, y, line, ATTR(left > 150 ? LGREEN : YELLOW, BLACK));
        } else {
            double brg = atan2(dx, dy), turn = wrap_pi(brg - s->hdg) / DEG;
            int bd = ((int)floor(brg / DEG + 0.5) + 360) % 360;
            snprintf(line, sizeof line, "bearing %03d\xF8  %s %d\xF8", bd == 0 ? 360 : bd, turn < 0 ? "turn left" : "turn right", (int)fabs(turn));
            if (fabs(turn) < 5) snprintf(line, sizeof line, "bearing %03d\xF8  straight ahead", bd == 0 ? 360 : bd);
            scr_put(37, y, line, ATTR(GRAY, BLACK));
        }
    }

    panel_bottom(f, y + 1);
}

static void draw_panel(Flight *f)
{
    if (gfx_hd()) draw_panel_hd(f);
    else draw_panel_text(f);
}

/* ------------------------------------------------------------------ */
/*  the test autopilot (ANF_AUTOPILOT=1): presses the same controls   */
/* ------------------------------------------------------------------ */
static void autopilot(Flight *f)
{
    Sim *s = &f->s;
    const Plane *p = s->pl;
    const RunwayEnd *e = &f->ap_end;
    double along, across, dist, elev, vref = p->vref / KT_PER_MS, vr = p->vr / KT_PER_MS;
    double hdg_des, gamma_cmd, alt_t, vt, amin = 0;
    int k, final = 0;
    if (!f->ap_end_locked) return;
    elev = g_ap[e->ap].elev;
    runway_local(e, s->x, s->y, &along, &across);
    dist = -along;
    if (s->on_ground) {
        double cl = wrap_pi(e->hdg * DEG - s->hdg);
        if (f->landed) { s->thr = 0; s->brakes = 1; s->theta_t = 0; }
        else { s->thr = 1; s->brakes = 0; s->theta_t = (s->V > vr) ? 8 * DEG : 0; cl = 0; }
        if (f->landed) s->hdg += clampd(cl - across * 0.004, -0.02, 0.02);
        return;
    }
    /* lateral: to a gate 5 km out (1.5 km gliding), then down the center line */
    {
        double gd = s->engine ? 5000 : 1500;
        double gx = e->x - sin(e->hdg * DEG) * gd, gy = e->y - cos(e->hdg * DEG) * gd;
        double dx = gx - s->x, dy = gy - s->y;
        hdg_des = atan2(dx, dy);
        if (!s->engine && !f->ap_dead_go) {
            /* gliding: spiral down near the gate until the height fits a 6 degree glide */
            if (s->z - elev < gd * 0.11 + 190) f->ap_dead_go = 1;
            else {
                f->ap_est = 0;
                if (dx * dx + dy * dy < 300.0 * 300.0) hdg_des = s->hdg + 0.8;
            }
        } else if (!f->ap_est && !s->engine) {
            if (dx * dx + dy * dy < 300.0 * 300.0 || (fabs(across) < 120 && dist > 500)) f->ap_est = 1;
        } else if (!f->ap_est) {
            if (dist > gd * 0.5 && fabs(across) < 400 && fabs(wrap_pi(s->hdg - e->hdg * DEG)) < 45 * DEG) f->ap_est = 1;
            if (dx * dx + dy * dy < 900.0 * 900.0) f->ap_est = 1;
        }
    }
    if (f->ap_est) {
        hdg_des = e->hdg * DEG - clampd(across * 0.004, -0.6, 0.6);
        if (dist < 0) hdg_des = e->hdg * DEG;
        final = dist > -g_ap[e->ap].len;
    }
    if (f->ap_climb) {                                 /* climb out before anything else */
        if (s->agl > 120) f->ap_climb = 0;
        else final = 0;
    }
    {
        double err = wrap_pi(hdg_des - s->hdg);
        s->phi_t = clampd(err * 2.2, -25 * DEG, 25 * DEG);
        if (s->agl < 40) s->phi_t = clampd(s->phi_t, -5 * DEG, 5 * DEG);
        else if (s->agl < 120 && !final) s->phi_t = clampd(s->phi_t, -12 * DEG, 12 * DEG);
        /* crab into a crosswind on final */
        if (final && s->agl < 300) {
            double drift = atan2(s->wx * cos(s->hdg) - s->wy * sin(s->hdg), s->V);
            s->phi_t = clampd((wrap_pi(e->hdg * DEG - clampd(across * 0.006, -0.3, 0.3) - drift - s->hdg)) * 2.2, -15 * DEG, 15 * DEG);
            if (s->agl < 40) s->phi_t = clampd(s->phi_t, -4 * DEG, 4 * DEG);
        }
    }
    /* vertical */
    for (k = 1; k <= 16; k++) {
        double gx = s->x + sin(s->hdg) * k * 250, gy = s->y + cos(s->hdg) * k * 250, h = ground_h(gx, gy);
        if (final && k * 250 > dist - 600) break;
        if (h > amin) amin = h;
    }
    amin += 150;
    if (final) {
        alt_t = elev + (dist + 230) * tan(g_ap[e->ap].gs * DEG);       /* aiming 230 m down the runway */
        if (dist > 3000 && alt_t < amin) alt_t = amin;
        gamma_cmd = clampd((alt_t - s->z) * 0.006, -0.10, 0.10) - g_ap[e->ap].gs * DEG;
        vt = dist < 6000 ? vref : p->vcruise * 0.8 / KT_PER_MS;
    } else {
        alt_t = fmax(elev + 330, amin);
        gamma_cmd = clampd((alt_t - s->z) * 0.004, -0.08, 0.10);
        vt = gamma_cmd > 0.05 ? (p->vr + 12) / KT_PER_MS : p->vcruise * 0.8 / KT_PER_MS;
    }
    {
        double fh = s->engine ? 7 : 12;                                 /* steeper glide: flare earlier */
        if (final && s->agl < fh) gamma_cmd = -0.7 / s->V - (s->engine ? 0 : (s->agl / fh) * 0.06);
    }
    if (!final && s->V < vt - 2.0) gamma_cmd = fmin(gamma_cmd, 0.03);        /* slow: climb less steeply */
    s->theta_t = gamma_cmd + clampd(s->alpha, -2, 9) * DEG + 0.4 * (gamma_cmd - s->gamma);
    if (s->stalled || s->stall_warn) s->theta_t = s->gamma - 2 * DEG;      /* nose down, fly out of it */
    if (!s->engine && !(final && s->agl < 12)) s->theta_t = s->alpha * DEG + clampd(0.03 * (s->V - vref * 1.1), -0.25, 0.1);
    s->thr = clampd(s->thr + 0.05 * (vt - s->V) * 4 * DT + 0.6 * (gamma_cmd - s->gamma) * DT, 0, 1);
    if (gamma_cmd > 0.06 && !final) s->thr = 1;
    if (final && s->agl < 7) s->thr = 0;
    if (final && dist < 5000) {
        int want = s->engine || s->z - elev > (dist + 300) * 0.125 || dist < 200;
        if (want && s->V * KT_PER_MS < p->vfe - 5 && s->flaps < FLAP_NOTCHES) s->flaps = FLAP_NOTCHES;
        if (!s->engine && dist > 150 && s->z - elev < (dist + 250) * 0.11) s->flaps = 0;   /* low: flaps up, stretch it */
        if (p->retract) s->gear_down = 1;
    } else if (!final && s->agl > 60) {
        s->flaps = 0;
        if (p->retract) s->gear_down = 0;
    }
}

/* ------------------------------------------------------------------ */
/*  scoring                                                            */
/* ------------------------------------------------------------------ */
static void grade(Flight *f, FlightResult *r, int ap, int on_runway_at_stop)
{
    const Sim *s = &f->s;
    RunwayEnd e;
    double along, across, half, he, fpm = s->td_fpm, vref = s->pl->vref;
    int i;
    pick_end(ap, s->td_hdg * DEG, &e);
    runway_local(&e, s->td_x, s->td_y, &along, &across);
    half = g_ap[ap].wid / 2;
    he = fabs(wrap_pi((s->td_hdg - e.hdg) * DEG)) / DEG;
    r->fpm = fpm; r->along = along; r->across = across; r->align = he; r->kt = s->td_kt;
    r->part[0] = fpm <= 100 ? 300 : fpm <= 200 ? 270 : fpm <= 300 ? 230 : fpm <= 400 ? 180 : fpm <= 600 ? 100 : 30;
    if (along >= 60 && along <= 350) r->part[1] = 200;
    else if (along < 60) r->part[1] = (int)(200 * clampd(along / 60, 0, 1));
    else r->part[1] = (int)(200 * clampd(1 - (along - 350) / (g_ap[ap].len * 0.5), 0, 1));
    r->part[2] = fabs(across) <= 2 ? 150 : (int)(150 * clampd(1 - (fabs(across) - 2) / (half - 2), 0, 1));
    r->part[3] = he <= 2 ? 100 : (int)(100 * clampd(1 - (he - 2) / 13, 0, 1));
    r->part[4] = on_runway_at_stop ? 100 : 0;
    {
        double approach = f->samples > 20 ? (double)f->good / f->samples : 0.5;
        double sp = s->td_kt < vref * 0.88 ? 0.4 : s->td_kt <= vref * 1.08 ? 1.0 : clampd(1 - (s->td_kt - vref * 1.08) / (vref * 0.25), 0, 1);
        r->part[5] = (int)(75 * approach + 75 * sp);
    }
    r->score = 0;
    for (i = 0; i < 6; i++) r->score += r->part[i];
    if (r->score > 1000) r->score = 1000;
}

static void headline(FlightResult *r)
{
    const char *h = r->score >= 900 ? "GREASED IT!" : r->score >= 780 ? "A lovely landing" : r->score >= 620 ? "A good landing"
                  : r->score >= 450 ? "Firm, but fair" : "You're down. Just.";
    snprintf(r->head, sizeof r->head, "%s", h);
}

/* ------------------------------------------------------------------ */
/*  keys                                                               */
/* ------------------------------------------------------------------ */
static int ask(const char *q)
{
    int pad = pad_present();
    scr_fill(20, 8, 40, 5, ' ', ATTR(WHITE, BLUE));
    scr_box(20, 8, 40, 5, ATTR(WHITE, BLUE), NULL);
    scr_center(10, q, ATTR(YELLOW, BLUE));
    if (pad) scr_center(11, "(A: yes   B: no)", ATTR(LCYAN, BLUE));
    scr_flush();
    for (;;) {
        int k, was = pad_mode(PAD_ASK);
        k = term_key(1000);
        pad_mode(was);
        if (!term_online()) return 1;
        if (pad && k == 'A') k = 'Y';                /* the button's letter, typed */
        if (pad && k == 'B') k = 'N';
        if (k == 'Y') return 1;
        if (k == 'N' || k == KEY_ESC || k == KEY_ENTER || k == 'Q') { scr_invalidate(); return 0; }
    }
}

/* returns 1 to quit */
/* the test hooks exist only in a test build (cmake -DANF_TESTING=ON) */
static const char *test_env(const char *name)
{
#ifdef ANF_TESTING
    return getenv(name);
#else
    (void)name;
    return NULL;
#endif
}

/* the gamepad's buttons in the air */
static const PadKey PAD_KEYS[] = {
    { PAD_A, 'B' }, { PAD_B, 'G' }, { PAD_X, ' ' }, { PAD_Y, 'V' }, { PAD_LB, 'R' }, { PAD_RB, 'F' },
    { PAD_L3, 'H' }, { PAD_R3, 'T' }, { PAD_START, 'P' }, { PAD_SELECT, 'Q' }, { 0, 0 }
};

/* The stick banks as far as it is pushed and levels the wings when let go;
 * pulling it back raises the nose, pushing it lowers it.  The triggers move
 * the throttle: right for more, left for less. */
static void read_pad(Flight *f)
{
    Sim *s = &f->s;
    double dt = FRAME_MS / 1000.0, x = pad_x(), y = pad_y(), t = pad_right() - pad_left();
    if (pad_busy()) f->last_key = term_now();
    if (s->on_ground) {
        if (x != 0 && s->gs > 0.5) s->hdg += x * 15 * DEG * dt;
        f->pad_bank = 0;
    } else if (x != 0) { s->phi_t = x * (0.4 + 0.6 * fabs(x)) * 60 * DEG; f->pad_bank = 1; }     /* gentle near the middle */
    else if (f->pad_bank) { s->phi_t = 0; f->pad_bank = 0; }
    if (y != 0) {
        double nose = (f->p->invert ? -y : y) * fabs(y);
        s->theta_t += nose * 9 * DEG * dt;
        if (s->on_ground && s->theta_t < 0) s->theta_t = 0;
    }
    if (t != 0) s->thr = clampd(s->thr + t * 0.7 * dt, 0, 1);
}

static int read_keys(Flight *f)
{
    Sim *s = &f->s;
    int k;
    if (!f->last_key) f->last_key = term_now();
    if (!test_env("ANF_AUTOPILOT") && term_now() - f->last_key > 10ull * 60 * 1000) return 1;   /* nobody there */
    while ((k = term_key(0)) != KEY_NONE) {
        int up = 0, down = 0;
        f->last_key = term_now();
        if (k == KEY_UP || k == '8') up = 1;
        else if (k == KEY_DOWN || k == '2') down = 1;
        if (up || down) {
            int nose_up = f->p->invert ? up : down;
            s->theta_t += (nose_up ? 1 : -1) * 1.0 * DEG;
            if (s->on_ground && !nose_up && s->theta_t < 0) s->theta_t = 0;
            continue;
        }
        if (k == KEY_LEFT || k == '4' || k == KEY_RIGHT || k == '6') {
            int dir = (k == KEY_LEFT || k == '4') ? -1 : 1;
            if (s->on_ground) { if (s->gs > 0.5) s->hdg += dir * 1.5 * DEG; }
            else s->phi_t = clampd(s->phi_t + dir * 5 * DEG, -60 * DEG, 60 * DEG);
            continue;
        }
        switch (k) {
            case ' ': case '5': s->phi_t = 0; break;
            case 'A': case '+': case '=': s->thr = clampd(s->thr + 0.1, 0, 1); break;
            case 'Z': case '-': case '_': s->thr = clampd(s->thr - 0.1, 0, 1); if (s->thr < 0.05) s->thr = 0; break;
            case 'F': if (s->flaps < FLAP_NOTCHES) { s->flaps++; snd_sfx(SFX_FLAPS); } break;
            case 'R': if (s->flaps > 0) { s->flaps--; snd_sfx(SFX_FLAPS); } break;
            case 'G':
                if (!s->pl->retract) say(f, "This airplane's gear doesn't retract.", GRAY, 2);
                else if (s->on_ground) say(f, "The gear lever is locked while you're on the ground.", YELLOW, 2);
                else { s->gear_down = !s->gear_down; say(f, s->gear_down ? "Gear down." : "Gear up.", LGREEN, 1.5); snd_sfx(SFX_GEAR); }
                break;
            case 'B':
                s->brakes = !s->brakes;
                if (s->brakes && s->on_ground && s->gs > 8) snd_sfx(SFX_BRAKE);
                break;
            case 'C': {                                    /* the next display (V is the view) */
                char t[48];
                const char *why = term_24bit() && caps_next_color() == COLOR_16 ? caps_hd_why_not() : NULL;      /* HD would have been next */
                f->p->colors = caps_next_color();
                caps_set_color(f->p->colors);
                snprintf(t, sizeof t, "Display: %s", caps_display_name());
                if (why) say(f, why, YELLOW, 5); else say(f, t, LCYAN, 2);
                scr_invalidate();
                break;
            }
            case 'V': f->view = !f->view; scr_invalidate(); break;
            case 'H': f->hud = !f->hud; f->p->hud = f->hud; break;
            case 'T':
                if (s->on_ground || s->agl < 150) { say(f, "Time can only be sped up above 500 feet.", GRAY, 2); f->warp = 1; }
                else f->warp = f->warp >= 8 ? 1 : f->warp * 2;
                break;
            case 'P':
                snd_flight_off();
                scr_fill(25, 8, 30, 5, ' ', ATTR(WHITE, BLUE));
                scr_box(25, 8, 30, 5, ATTR(WHITE, BLUE), NULL);
                scr_center(10, "Paused - any key", ATTR(YELLOW, BLUE));
                scr_flush();
                pad_mode(PAD_MENU);
                while (term_online() && term_key(1000) == KEY_NONE) ;
                pad_mode(PAD_PLAY);
                scr_invalidate();
                break;
            case 'Q': case KEY_ESC:
                snd_flight_off();
                if (ask("Abandon this flight? (Y/N)")) return 1;
                break;
        }
    }
    read_pad(f);
    return 0;
}

static void frame_wait(uint64_t *next)
{
    uint64_t now = term_now();
    *next += FRAME_MS;
    if (*next > now) term_sleep((int)(*next - now));
    else if (now - *next > 500) *next = now;
}

/* ------------------------------------------------------------------ */
/*  the flight                                                         */
/* ------------------------------------------------------------------ */
int fly(const Mission *m, const char *title, int free_flight, Pilot *p, FlightResult *r)
{
    static Flight F;
    Flight *f = &F;
    uint64_t next;
    uint32_t seed = (uint32_t)term_now() * 2654435761u + 7u;
    const char *autop = test_env("ANF_AUTOPILOT");
    const char *fast = test_env("ANF_FAST");         /* tests: no real-time wait */
    const char *logp = test_env("ANF_LOG");          /* tests: a line a second */
    FILE *lf = logp && *logp ? fopen(logp, "a") : NULL;
    long last_log = -1;

    world_init();
    memset(f, 0, sizeof *f);
    memset(r, 0, sizeof *r);
    f->m = m; f->title = title; f->free_flight = free_flight; f->p = p;
    f->w = m->wx;
    f->hud = p->hud;
    f->warp = 1;
    if (m->air) {
        double gh = ground_h(m->sx, m->sy), z = m->salt_ft / FT_PER_M;
        if (z < gh + 100) z = gh + 100;
        sim_place_in_air(&f->s, &g_planes[m->plane], m->sx, m->sy, z, m->shdg, m->skt, seed);
    } else sim_place_on_runway(&f->s, &g_planes[m->plane], m->start_ap, m->start_end, seed);
    f->ap_on = autop && *autop && strcmp(autop, "0");
    if (f->ap_on) {
        int ap = m->target >= 0 ? m->target : nearest_airport(f->s.x, f->s.y);
        double h = g_ap[ap].hdg * DEG;
        double cx = g_ap[ap].x + sin(h) * g_ap[ap].len / 2, cy = g_ap[ap].y + cos(h) * g_ap[ap].len / 2;
        pick_end(ap, m->air ? atan2(cx - f->s.x, cy - f->s.y) : f->s.hdg, &f->ap_end);
        if (m->pattern) runway_end(ap, 0, &f->ap_end);
        f->ap_end_locked = 1;
        f->ap_climb = !m->air;
    }
    p->flights++;
    pilot_save(p);
    if (m->air) say(f, "You have control.", LGREEN, 3);
    else say(f, pad_present() ? "Cleared for takeoff. Full power: hold the right trigger." : "Cleared for takeoff. Full power: press A.", LGREEN, 4);
    scr_clear(ATTR(GRAY, BLACK));
    snd_music(MUS_CRUISE);
    snd_music_volume(45);                              /* under the engine */
    next = term_now();
    pad_play_keys(PAD_KEYS);
    pad_mode(PAD_PLAY);

    for (;;) {
        Sim *s = &f->s;
        int step, n;
        if (!term_online()) { r->outcome = OUT_HANGUP; break; }
        if (read_keys(f)) { r->outcome = OUT_QUIT; break; }
        n = SUBSTEPS * f->warp;
        for (step = 0; step < n; step++) {
            if (f->ap_on) autopilot(f);
            if (m->deadstick && !f->engine_failed && s->t >= m->deadstick) {
                f->engine_failed = 1;
                s->engine = 0;
                say(f, "*COUGH* ... the engine has stopped!", LRED, 5);
                snd_sfx(SFX_COUGH);
            }
            sim_step(s, &f->w, DT);
            if (s->ev_liftoff) {
                s->ev_liftoff = 0;
                if (!f->landed) { say(f, "Airborne!", LGREEN, 2); snd_sfx(SFX_CHIME); }
                else say(f, "Going around.", YELLOW, 2);
                f->landed = 0;
            }
            if (s->ev_touchdown) {
                char t[60];
                s->ev_touchdown = 0;
                f->landed = 1;
                f->stop_t = 0;
                snprintf(t, sizeof t, "Touchdown: %d feet a minute down.", (int)floor(s->td_fpm + 0.5));
                say(f, t, s->td_fpm < 300 ? LGREEN : s->td_fpm < 600 ? YELLOW : LRED, 4);
                snd_sfx(s->td_fpm < 450 ? SFX_CHIRP : SFX_THUMP);
                f->warp = 1;
            }
            if (s->crashed) break;
        }
        f->frames++;
        if (f->msg_t > 0) f->msg_t -= FRAME_MS / 1000.0;

        /* the runway we're heading for, for the panel and the side view */
        {
            int ap = m->target >= 0 ? m->target : nearest_airport(s->x, s->y);
            f->tgt_ap = ap;
            if (f->ap_on) f->tgt = f->ap_end; else pick_end(ap, s->hdg, &f->tgt);
            f->have_tgt = 1;
        }
        /* the circuit, and stable approaches */
        if (!s->on_ground) {
            double hx = g_ap[m->start_ap].x, hy = g_ap[m->start_ap].y, d = sqrt((s->x - hx) * (s->x - hx) + (s->y - hy) * (s->y - hy));
            if (s->agl * FT_PER_M > f->max_agl_ft) f->max_agl_ft = s->agl * FT_PER_M;
            if (d > f->max_dist) f->max_dist = d;
            if (m->pattern && !f->circuit_done && f->max_agl_ft >= 900 && f->max_dist >= 2000) {
                f->circuit_done = 1;
                say(f, "That's a circuit: now land back at Harbor Point.", LGREEN, 4);
                snd_sfx(SFX_CHIME);
            }
            {
                double along, across;
                runway_local(&f->tgt, s->x, s->y, &along, &across);
                if (-along > 150 && -along < 1500) {
                    double loc = atan2(across, -along) / DEG, gsd = atan2(s->z - g_ap[f->tgt.ap].elev, -along) / DEG - g_ap[f->tgt.ap].gs;
                    f->samples++;
                    if (fabs(loc) < 3 && fabs(gsd) < 1.0) f->good++;
                }
            }
            if (f->warp > 1) {
                double dx = f->tgt.x - s->x, dy = f->tgt.y - s->y;
                if (s->agl < 120 || s->stall_warn || dx * dx + dy * dy < 3000.0 * 3000.0) { f->warp = 1; say(f, "Back to normal time.", GRAY, 2); }
            }
        }

        if (s->crashed) { snd_flight_off(); snd_sfx(SFX_CRASH); break; }
        /* the engine, the wind, tires on the runway, the stall horn */
        {
            snd_flight(rpm_of(s), s->V * KT_PER_MS, s->on_ground && s->surface != SURF_WATER ? s->gs * KT_PER_MS : -1, s->stall_warn && !s->on_ground);
        }
        /* stopped after a landing? */
        if (f->landed && s->on_ground && s->gs < 0.4) {
            f->stop_t += FRAME_MS / 1000.0;
            if (f->stop_t > 1.2) break;
        }

        if (lf && (long)s->t != last_log) {
            double along, across;
            last_log = (long)s->t;
            runway_local(&f->tgt, s->x, s->y, &along, &across);
            fprintf(lf, "t=%ld x=%.0f y=%.0f z=%.0f agl=%.0f kt=%.0f hdg=%.0f th=%.1f ph=%.1f a=%.1f g=%.1f thr=%.2f fl=%d gnd=%d tgt=%s%s along=%.0f across=%.0f est=%d\n",
                    last_log, s->x, s->y, s->z, s->agl, s->V * KT_PER_MS, s->hdg / DEG, s->theta / DEG, s->phi / DEG, s->alpha,
                    s->gamma / DEG, s->thr, s->flaps, s->on_ground, g_ap[f->tgt.ap].code, f->tgt.num, along, across, f->ap_est);
            fflush(lf);
        }
        /* HD pictures: a line (or a terminal) that is behind gets fewer of
         * them, never a queue of old ones */
        if (fast ? f->frames % 25 == 0 : term_picture_ready()) {
            if (f->view) view_side(s, &f->w, f->have_tgt ? &f->tgt : NULL, s->t);
            else view_cockpit(s, &f->w, f->hud, s->t);
            gfx_resolve(2);
            draw_status(f);
            draw_panel(f);
            scr_flush();
        }
        if (!fast) frame_wait(&next);
        if (fast && s->t > 1800) { r->outcome = OUT_QUIT; break; }
    }
    pad_mode(PAD_MENU);
    snd_flight_off();
    snd_music_volume(100);
    if (lf) {
        fprintf(lf, "END crashed=%d why=%s td_fpm=%.0f td_ap=%d landed=%d\n", f->s.crashed, f->s.crash_why, f->s.td_fpm, f->s.td_ap, f->landed);
        fclose(lf);
    }

    /* ---- how did it go? ---- */
    r->secs = (long)f->s.t;
    if (r->outcome == OUT_HANGUP || r->outcome == OUT_QUIT) { pilot_save(p); return r->outcome; }
    if (f->s.crashed) {
        r->outcome = OUT_CRASHED;
        snprintf(r->head, sizeof r->head, "CRASHED");
        snprintf(r->line, sizeof r->line, "%s", f->s.crash_why);
        p->crashes++;
        /* one last look at it */
        if (f->view) view_side(&f->s, &f->w, &f->tgt, f->s.t); else view_cockpit(&f->s, &f->w, 0, f->s.t);
        gfx_resolve(2);
        draw_status(f);
        scr_fill(1, 19, 80, 6, ' ', ATTR(GRAY, BLACK));
        scr_center(21, f->s.crash_why, ATTR(LRED, BLACK));
        scr_flush();
        term_sleep(1500);
        pilot_save(p);
        return r->outcome;
    }
    {
        Sim *s = &f->s;
        int ap = -1, stop_surf = surface_at(s->x, s->y, &ap);
        int td_ap = s->td_ap;
        r->ap = td_ap >= 0 ? td_ap : nearest_airport(s->x, s->y);
        p->landings++;
        if (td_ap < 0) {
            /* a field landing: good airmanship, if not where you were going */
            r->outcome = OUT_FIELD;
            r->fpm = s->td_fpm;
            r->part[0] = s->td_fpm <= 200 ? 300 : s->td_fpm <= 400 ? 200 : 100;
            r->part[5] = 100;
            r->score = m->deadstick ? r->part[0] + r->part[5] : 0;
            snprintf(r->head, sizeof r->head, "Down in a field");
            snprintf(r->line, sizeof r->line, m->deadstick ? "A safe forced landing. The farmer's cows are unimpressed."
                                                           : "Safe, but this isn't an airfield. The farmer is on his way.");
        } else {
            grade(f, r, td_ap, stop_surf == SURF_RUNWAY);
            headline(r);
            r->outcome = OUT_LANDED;
            if (!free_flight && m->target >= 0 && td_ap != m->target) {
                r->outcome = OUT_WRONG;
                snprintf(r->line, sizeof r->line, "Nice landing - but this is %s, not %s.", g_ap[td_ap].name, g_ap[m->target].name);
                r->score = 0;
            } else if (!free_flight && m->pattern && !f->circuit_done) {
                r->outcome = OUT_NOTDONE;
                snprintf(r->line, sizeof r->line, "You landed before flying the circuit (1,000 ft and 2 km out).");
                r->score = 0;
            } else snprintf(r->line, sizeof r->line, "%d feet a minute at touchdown, %.0f m past the threshold.", (int)floor(r->fpm + 0.5), r->along);
        }
    }
    pilot_save(p);
    return r->outcome;
}
