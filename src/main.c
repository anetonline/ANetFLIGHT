/* ANetFLIGHT -- a flight simulator door for BBS systems.
 * by StingRay - A-Net Online BBS
 *
 * Entry point: OpenDoors set-up and the menus.  The flying is flight.c,
 * the physics sim.c, the pictures view.c, the world world.c. */
#include "OpenDoor.h"
#include "term.h"
#include "pad.h"
#include "gfx.h"
#include "world.h"
#include "sim.h"
#include "view.h"
#include "pilot.h"
#include "seat.h"
#include "flight.h"
#include "ibbs.h"
#include "caps.h"
#include "snd.h"
#include "pal.h"
#include "hd.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#include <process.h>
#include <io.h>
#define getpid _getpid
#define strcasecmp _stricmp
#else
#include <strings.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include "exepath.h"
#endif

#include "version.h"
#define MENU_IDLE_MS       (5 * 60 * 1000)

static Pilot g_pilot;
static int   g_have_pilot = 0;

/* ------------------------------------------------------------------ */
/*  DOOR32.SYS fix-ups (the same as ANetRACE's)                        */
/* ------------------------------------------------------------------ */
/* 1. A negative handle (written by some BBSes for "use stdio") becomes a
 *    local/stdio session: lines 1-2 become 0 / 0.
 * 2. On Windows, comm type 0 still carries a baud rate, which makes
 *    OpenDoors try a serial port; line 3 becomes 0.
 * 3. OpenDoors keeps only 59 characters of the drop file's path, so a
 *    longer one was "Unable to read door information (drop) file": it gets
 *    a copy with a short name.
 * A real handle is never touched; OpenDoors gets a copy, not the BBS's file. */
static char g_fixed_drop[128];
#ifndef _WIN32
static char g_drop_dir[64];
#endif

/* the private copy goes as soon as OpenDoors has read it, and on any exit */
static void drop_cleanup(void)
{
    if (g_fixed_drop[0]) { remove(g_fixed_drop); g_fixed_drop[0] = 0; }
#ifndef _WIN32
    if (g_drop_dir[0]) { rmdir(g_drop_dir); g_drop_dir[0] = 0; }
#endif
}

/* Only a file named *door32.sys is ever rewritten: a DOOR.SYS starts with
   "COM0:", which also reads as 0, and turning it into a DOOR32.SYS copy
   made the door quit at once (errorlevel 3) on Windows. */
static int is_door32(const char *path)
{
    size_t n = strlen(path);
    return n >= 10 && strcasecmp(path + n - 10, "door32.sys") == 0;
}

static void fix_drop_file(int argc, char *argv[])
{
    int i;
    for (i = 1; i < argc - 1; i++) {
        if (strcasecmp(argv[i], "-D") == 0 || strcasecmp(argv[i], "-DROPFILE") == 0) {
            FILE *in = fopen(argv[i + 1], "r"), *out;
            char line[256], l1[64] = "", l2[64] = "", l3[64] = "";
            int n = 0, neg, local_win = 0, no_speed, ok;
            int too_long = strlen(argv[i + 1]) >= sizeof od_control.info_path;
            if (!in) return;
            if (!is_door32(argv[i + 1])) { fclose(in); return; }
            if (!fgets(l1, sizeof l1, in) || !fgets(l2, sizeof l2, in)) { fclose(in); return; }
            if (!fgets(l3, sizeof l3, in)) l3[0] = 0;
            neg = atoi(l2) < 0;
            /* a caller on a socket whose speed is 0: OpenDoors would take that for
             * a local session, and the caller would see nothing */
            no_speed = atoi(l1) == 2 && atoi(l2) > 0 && atoi(l3) == 0;
#ifdef _WIN32
            local_win = neg || atoi(l1) == 0;
#endif
            if (!neg && !local_win && !too_long && !no_speed) { fclose(in); return; }
            rewind(in);
#ifdef _WIN32
            snprintf(g_fixed_drop, sizeof g_fixed_drop, "od%ddoor32.sys", (int)getpid());
            out = fopen(g_fixed_drop, "w");
#else
            /* a private folder and a file that must not exist yet: nothing
             * another account put in /tmp can be followed or read */
            strcpy(g_drop_dir, "/tmp/anetflight-drop-XXXXXX");
            if (!mkdtemp(g_drop_dir)) { fclose(in); g_drop_dir[0] = 0; return; }
            snprintf(g_fixed_drop, sizeof g_fixed_drop, "%s/door32.sys", g_drop_dir);
            {
                int fd = open(g_fixed_drop, O_WRONLY | O_CREAT | O_EXCL, 0600);
                out = fd < 0 ? NULL : fdopen(fd, "w");
                if (fd >= 0 && !out) close(fd);
            }
#endif
            atexit(drop_cleanup);
            if (!out) { fclose(in); drop_cleanup(); return; }
            while (fgets(line, sizeof line, in)) {
                n++;
                if (n <= 2) fputs(neg ? "0\n" : line, out);
                else if (n == 3 && local_win) fputs("0\n", out);
                else if (n == 3 && no_speed) fputs("38400\n", out);
                else fputs(line, out);
            }
            ok = !ferror(in) && !ferror(out);
            fclose(in);
            if (fclose(out)) ok = 0;
            if (!ok) { drop_cleanup(); return; }
            argv[i + 1] = g_fixed_drop;
            return;
        }
    }
}

/* ------------------------------------------------------------------ */
/*  Start in the door's own folder                                     */
/* ------------------------------------------------------------------ */
/* Every file the door keeps (data/, hub/sync.json) is relative to the
 * working directory.  Synchronet starts a door in its own folder, but Mystic
 * and some others start it in the BBS's folder.  Unless the working folder
 * already holds the door's files (data/pilots, hub/sync.json) or its
 * program, move to the program's folder, first making the drop-file path
 * (and OpenDoors' DOORDROP_INI / BBSDEV_DRP) absolute so they still point at
 * the right files. */
static int exists(const char *p)
{
#ifdef _WIN32
    return _access(p, 0) == 0;
#else
    return access(p, F_OK) == 0;
#endif
}

static char g_abs_path[3][1100];

static const char *absolute(const char *path, int slot)
{
#ifdef _WIN32
    if (!_fullpath(g_abs_path[slot], path, sizeof g_abs_path[slot])) return path;
    return g_abs_path[slot];
#else
    char cwd[512];
    if (path[0] == '/' || !getcwd(cwd, sizeof cwd) || strlen(cwd) + strlen(path) + 2 > sizeof g_abs_path[slot]) return path;
    snprintf(g_abs_path[slot], sizeof g_abs_path[slot], "%s/%s", cwd, path);
    return g_abs_path[slot];
#endif
}

static void absolute_env(const char *var, int slot)
{
    const char *v = getenv(var);
    if (!v || !*v) return;
    v = absolute(v, slot);
#ifdef _WIN32
    {
        static char kv[2][1200];
        snprintf(kv[slot - 1], sizeof kv[0], "%s=%s", var, v);
        _putenv(kv[slot - 1]);
    }
#else
    setenv(var, v, 1);
#endif
}

static void go_home(int argc, char *argv[])
{
    char exe[1024], *slash;
    int i;
    if (exists("hub/sync.json") || exists("data/pilots")) return;
#ifdef _WIN32
    {
        DWORD n = GetModuleFileNameA(NULL, exe, sizeof exe);
        if (n == 0 || n >= sizeof exe) return;
        slash = strrchr(exe, '\\');
        if (!slash) slash = strrchr(exe, '/');
    }
#else
    {
        ssize_t n = anf_exe_path(exe, sizeof exe);
        if (n <= 0) return;
        exe[n] = 0;
        slash = strrchr(exe, '/');
    }
#endif
    if (!slash || exists(slash + 1)) return;           /* already in the program's folder */
    slash[slash == exe ? 1 : 0] = 0;
    for (i = 1; i < argc - 1; i++)
        if (strcasecmp(argv[i], "-D") == 0 || strcasecmp(argv[i], "-DROPFILE") == 0) { argv[i + 1] = (char *)absolute(argv[i + 1], 0); break; }
    absolute_env("DOORDROP_INI", 1);
    absolute_env("BBSDEV_DRP", 2);
#ifdef _WIN32
    if (_chdir(exe) != 0) return;
#else
    if (chdir(exe) != 0) return;
#endif
}

/* ------------------------------------------------------------------ */
/*  helpers                                                            */
/* ------------------------------------------------------------------ */
static int wait_key(int ms)
{
    uint64_t end = term_now() + (uint64_t)ms;
    for (;;) {
        int k;
        int64_t left = (int64_t)(end - term_now());
        if (left <= 0 || !term_online()) return KEY_NONE;
        snd_poll();                                   /* keeps the music going round */
        k = term_key(left > 500 ? 500 : (int)left);
        if (k != KEY_NONE) return k;
    }
}

static void comma(long v, char *out, size_t n)
{
    char t[24];
    int len, i, j = 0;
    snprintf(t, sizeof t, "%ld", v < 0 ? -v : v);
    len = (int)strlen(t);
    for (i = 0; i < len && j + 2 < (int)n; i++) {
        out[j++] = t[i];
        if ((len - i - 1) % 3 == 0 && i < len - 1) out[j++] = ',';
    }
    out[j] = 0;
}

static void frame(const char *title)
{
    int x;
    scr_clear(ATTR(GRAY, BLACK));
    for (x = 1; x <= SCR_W; x++) scr_putc(x, 1, ' ', ATTR(WHITE, BLUE));
    scr_put(2, 1, "\xFE ANETFLIGHT", ATTR(YELLOW, BLUE));
    if (title) scr_printf(SCR_W - (int)strlen(title) - 1, 1, ATTR(WHITE, BLUE), "%s", title);
    for (x = 1; x <= SCR_W; x++) scr_putc(x, 2, 0xDF, ATTR(BLUE, BLACK));
}

static void footer(const char *keys)
{
    scr_fill(1, 23, 80, 1, ' ', ATTR(GRAY, BLACK));
    scr_put(2, 23, keys, ATTR(DGRAY, BLACK));
}

static void key_label(int x, int y, const char *s, int selected)
{
    uint8_t base = selected ? ATTR(BLACK, CYAN) : ATTR(GRAY, BLACK);
    uint8_t hot = selected ? ATTR(BLUE, CYAN) : ATTR(YELLOW, BLACK);
    int i;
    for (i = 0; s[i]; i++) scr_putc(x + i, y, (unsigned char)s[i], (s[i] != '[' && s[i] != ']' && i > 0 && s[i - 1] == '[') ? hot : base);
}

/* prints text with \n line breaks; returns the next row */
static int put_lines(int x, int y, const char *text, uint8_t attr, int max_row)
{
    while (*text && y <= max_row) {
        const char *nl = strchr(text, '\n');
        int len = nl ? (int)(nl - text) : (int)strlen(text);
        char line[100];
        snprintf(line, sizeof line, "%.*s", len > 78 ? 78 : len, text);
        scr_put(x, y++, line, attr);
        if (!nl) break;
        text = nl + 1;
    }
    return y;
}

static const char *grade_letter(long s)
{
    return s >= 950 ? "A+" : s >= 850 ? "A" : s >= 700 ? "B" : s >= 550 ? "C" : s >= 400 ? "D" : s > 0 ? "E" : "-";
}

static void weather_text(const Weather *w, char *out, size_t n)
{
    char wind[32];
    int wd = (int)floor(w->wind_dir + 0.5) % 360;
    if (w->wind_kt < 1) snprintf(wind, sizeof wind, "calm");
    else if (w->gust_kt > w->wind_kt + 2) snprintf(wind, sizeof wind, "wind %03d at %d gusting %d", wd ? wd : 360, (int)w->wind_kt, (int)w->gust_kt);
    else snprintf(wind, sizeof wind, "wind %03d at %d kt", wd ? wd : 360, (int)w->wind_kt);
    snprintf(out, n, "%s%s, %s%s%s", w->night ? "Night" : "Day",
             w->rain ? ", rain" : "", wind,
             w->clouds == 2 ? ", overcast" : w->clouds == 1 ? ", some cloud" : ", clear",
             w->vis < 5000 ? ", poor visibility" : w->turb > 0.4 ? ", bumpy" : "");
}

/* ------------------------------------------------------------------ */
/*  results                                                            */
/* ------------------------------------------------------------------ */
static void show_result(const char *title, const FlightResult *r, long best_before, long career_before, int rank, int scored)
{
    static const char *PARTS[6] = { "Smoothness", "Touchdown zone", "Center line", "Lined up", "Stopped on runway", "Approach and speed" };
    static const int MAXP[6] = { 300, 200, 150, 100, 100, 150 };
    char t[100], a[24], upbuf[40];
    const char *big_fallback = NULL;
    uint8_t big_attr = 0;
    int i, y;
    frame(title);
    gfx_clear(BLACK);
    {
        uint8_t c = r->outcome == OUT_CRASHED ? LRED : r->score >= 780 ? YELLOW : r->outcome == OUT_LANDED ? LGREEN : LCYAN;
        const char *h = r->outcome == OUT_CRASHED ? "CRASHED" : r->outcome == OUT_QUIT ? "ABANDONED" : r->head;
        char *up = upbuf;
        int k;
        for (k = 0; h[k] && k < 39; k++) up[k] = (char)((h[k] >= 'a' && h[k] <= 'z') ? h[k] - 32 : h[k]);
        up[k] = 0;
        if (gfx_text_w2(up, 1) <= PX_W) gfx_text_center2(0, up, 1, 1, c, BLACK);   /* 7 pixels tall: only 8 are shown below */
        else big_fallback = up, big_attr = ATTR(c, BLACK);
    }
    {
        int j;
        for (j = 0; j < 8; j++) {
            int x;
            for (x = 0; x < PX_W; x++) {
                scr_putc(x + 1, 3 + j / 2, ' ', ATTR(GRAY, BLACK));
            }
        }
        gfx_resolve_rows(3, 8);                          /* only the top 8 pixel rows */
    }
    if (big_fallback) scr_center(5, big_fallback, big_attr);
    if (r->outcome == OUT_LANDED && r->score >= 700)            /* wings: gold for an A, silver B, bronze... */
        gfx_hd_screen(HD_BADGE_0 + (r->score >= 850 ? 0 : 1), 544, 32, 1, 0);
    scr_center(8, r->line, ATTR(WHITE, BLACK));
    y = 10;
    if (r->outcome == OUT_LANDED || r->outcome == OUT_WRONG || r->outcome == OUT_NOTDONE) {
        for (i = 0; i < 6; i++, y++) {
            scr_put(18, y, PARTS[i], ATTR(GRAY, BLACK));
            scr_put(38, y, "", 0);
            {
                int k, n = (int)(20.0 * r->part[i] / MAXP[i] + 0.5);
                for (k = 0; k < 20; k++) scr_putc(38 + k, y, k < n ? 0xFE : 0xFA, ATTR(k < n ? (r->part[i] * 10 >= MAXP[i] * 8 ? LGREEN : YELLOW) : DGRAY, BLACK));
            }
            scr_printf(60, y, ATTR(WHITE, BLACK), "%4d / %d", r->part[i], MAXP[i]);
        }
        y++;
        snprintf(t, sizeof t, "Touchdown %d fpm at %d kt, %.0f m along, %.1f m off center, %.0f\xF8 off line",
                 (int)floor(r->fpm + 0.5), (int)floor(r->kt + 0.5), r->along, fabs(r->across), r->align);
        scr_center(y++, t, ATTR(DGRAY, BLACK));
    } else if (r->outcome == OUT_FIELD) {
        scr_center(y++, "No runway, no grade - but nobody was hurt.", ATTR(GRAY, BLACK));
        y++;
    }
    y++;
    if (scored) {
        snprintf(t, sizeof t, "Score %ld  (grade %s)", r->score, grade_letter(r->score));
        scr_center(y++, t, ATTR(r->score > 0 ? YELLOW : GRAY, BLACK));
        if (r->score > best_before && best_before > 0) {
            snprintf(t, sizeof t, "A new personal best! (was %ld)", best_before);
            scr_center(y++, t, ATTR(LGREEN, BLACK));
        } else if (best_before > 0) {
            snprintf(t, sizeof t, "Your best on this one: %ld", best_before);
            scr_center(y++, t, ATTR(GRAY, BLACK));
        }
        if (g_pilot.career > career_before) {
            comma(g_pilot.career, a, sizeof a);
            snprintf(t, sizeof t, "+%ld career points: %s  (%s)", g_pilot.career - career_before, a, pilot_rank(g_pilot.career));
            scr_center(y++, t, ATTR(LCYAN, BLACK));
            if (strcmp(pilot_rank(career_before), pilot_rank(g_pilot.career))) {
                const char *rk = pilot_rank(g_pilot.career);
                snprintf(t, sizeof t, "Promoted: you're now %s %s!", strchr("AEIOU", rk[0]) ? "an" : "a", rk);
                scr_center(y++, t, ATTR(YELLOW, BLACK));
            }
        }
        if (rank > 0) {
            snprintf(t, sizeof t, "That's number %d on this board.", rank);
            scr_center(y++, t, ATTR(LMAGENTA, BLACK));
        }
    } else if (r->outcome == OUT_LANDED) {
        snprintf(t, sizeof t, "Practice score %ld  (grade %s)", r->score, grade_letter(r->score));
        scr_center(y++, t, ATTR(YELLOW, BLACK));
    }
    footer("Press ENTER");
    scr_flush();
    if (r->outcome != OUT_QUIT) {
        int good = r->outcome == OUT_LANDED && r->score >= 600;
        snd_jingle(good);
        if (good) snd_music(MUS_RESULTS);
    }
    while (term_online()) {
        int k = wait_key(MENU_IDLE_MS);
        if (k == KEY_NONE || k == KEY_ENTER || k == ' ' || k == 'Q' || k == KEY_ESC) break;
    }
}

/* records a mission or daily result; returns the board rank */
static int record(int mission, long daily, const FlightResult *r)      /* daily: the day it was for, or 0 */
{
    char key[40];
    int rank = 0;
    if (r->score <= 0 || !seat_mine()) return 0;           /* title_loop says so */
    if (daily) {
        long d = daily;
        board_key_daily(d, key, sizeof key);
        rank = board_submit(key, g_pilot.name, r->score);
        if (g_pilot.daily_day != d) { g_pilot.daily_day = d; g_pilot.daily_best = 0; }
        if (r->score > g_pilot.daily_best) {
            g_pilot.daily_best = r->score;
            if (d == today()) ibbs_queue(g_pilot.name, r->score, IBBS_DAILY);      /* landed after midnight: that day's hub board is closed */
        }
    } else {
        board_key_mission(mission, key, sizeof key);
        rank = board_submit(key, g_pilot.name, r->score);
        g_pilot.done |= 1u << mission;
        if (r->score > g_pilot.best[mission]) {
            int m;
            long sum = 0;
            g_pilot.best[mission] = r->score;
            for (m = 0; m < MISSION_COUNT; m++) sum += g_pilot.best[m];
            g_pilot.career = sum;
            board_submit(BOARD_CAREER, g_pilot.name, g_pilot.career);
            ibbs_queue(g_pilot.name, g_pilot.career, IBBS_CAREER);
        }
    }
    pilot_save(&g_pilot);
    return rank;
}

/* ------------------------------------------------------------------ */
/*  briefing                                                           */
/* ------------------------------------------------------------------ */
static int briefing(const Mission *m, const char *title)
{
    char t[120];
    const Plane *pl = &g_planes[m->plane];
    int y;
    frame("Briefing");
    scr_printf(3, 4, ATTR(YELLOW, BLACK), "%s", title);
    scr_printf(3, 5, ATTR(GRAY, BLACK), "%s", m->place);
    snprintf(t, sizeof t, "Aircraft: %s (%s)", pl->name, pl->kind);
    scr_put(3, 7, t, ATTR(LCYAN, BLACK));
    weather_text(&m->wx, t, sizeof t);
    scr_printf(3, 8, ATTR(LCYAN, BLACK), "Weather:  %s", t);
    y = put_lines(3, 10, m->brief, ATTR(WHITE, BLACK), 20);
    (void)y;
    gfx_hd_screen(HD_SIDE(m->plane, 4), 416, 24, 2, 0);       /* the aircraft, level, twice the size */
    snprintf(t, sizeof t, "Rotate %d kt   approach %d kt   flaps below %d kt   never exceed %d kt",
             (int)pl->vr, (int)pl->vref, (int)pl->vfe, (int)pl->vne);
    scr_put(3, 21, t, ATTR(DGRAY, BLACK));
    footer("ENTER fly   Q back      in flight: arrows fly, A/Z power, F/R flaps, V view, P pause");
    scr_flush();
    for (;;) {
        int k = wait_key(MENU_IDLE_MS);
        if (k == KEY_NONE || k == 'Q' || k == KEY_ESC) return 0;
        if (k == KEY_ENTER || k == ' ' || k == 'F') return 1;
    }
}

static void fly_mission(int mi, int daily)
{
    Mission m;
    char title[64];
    FlightResult r;
    long best_before, career_before = g_pilot.career;
    int rank = 0;
    long day = daily ? today() : 0;                        /* past midnight it's still that day's flight */
    if (daily) mission_daily(day, &m, title, sizeof title);
    else { m = g_missions[mi]; snprintf(title, sizeof title, "Mission %d: %s", mi + 1, m.name); }
    if (!briefing(&m, title)) return;
    best_before = daily ? (g_pilot.daily_day == day ? g_pilot.daily_best : 0) : g_pilot.best[mi];
    fly(&m, title, 0, &g_pilot, &r);
    if (r.outcome == OUT_HANGUP || !term_online()) return;
    if (r.outcome == OUT_QUIT) return;
    rank = record(mi, day, &r);
    show_result(title, &r, best_before, career_before, rank, 1);
}

/* ------------------------------------------------------------------ */
/*  missions screen                                                    */
/* ------------------------------------------------------------------ */
static void missions_menu(void)
{
    int sel = 0, i;
    for (i = 0; i < MISSION_COUNT; i++) if (mission_unlocked(&g_pilot, i)) sel = i;
    for (;;) {
        const Mission *m = &g_missions[sel];
        int k, un = mission_unlocked(&g_pilot, sel);
        char t[100];
        frame("Missions");
        for (i = 0; i < MISSION_COUNT; i++) {
            int u = mission_unlocked(&g_pilot, i);
            uint8_t a = i == sel ? ATTR(BLACK, CYAN) : ATTR(u ? WHITE : DGRAY, BLACK);
            scr_printf(2, 4 + i, a, " %d %-23s", i + 1, g_missions[i].name);
            if (!u) scr_put(29, 4 + i, "locked", ATTR(DGRAY, BLACK));
            else if (g_pilot.best[i] > 0) scr_printf(29, 4 + i, ATTR(LGREEN, BLACK), "%4ld %-2s", g_pilot.best[i], grade_letter(g_pilot.best[i]));
            else if ((g_pilot.done >> i) & 1) scr_put(29, 4 + i, "done", ATTR(GRAY, BLACK));
            else scr_put(29, 4 + i, "new", ATTR(YELLOW, BLACK));
        }
        scr_printf(39, 4, ATTR(YELLOW, BLACK), "%s", m->name);
        scr_printf(39, 5, ATTR(GRAY, BLACK), "%s", m->place);
        snprintf(t, sizeof t, "%s", g_planes[m->plane].name);
        scr_printf(39, 7, ATTR(LCYAN, BLACK), "Aircraft  %s", t);
        weather_text(&m->wx, t, sizeof t);
        {
            /* wrap the weather onto two lines if needed */
            char l1[42];
            int cut = (int)strlen(t);
            if (cut > 30) { cut = 30; while (cut > 0 && t[cut] != ' ') cut--; }
            snprintf(l1, sizeof l1, "%.*s", cut, t);
            scr_printf(39, 8, ATTR(LCYAN, BLACK), "Weather   %s", l1);
            if (t[cut]) scr_printf(49, 9, ATTR(LCYAN, BLACK), "%.30s", t + cut + 1);
        }
        if (g_pilot.best[sel] > 0) scr_printf(39, 11, ATTR(LGREEN, BLACK), "Your best %ld (grade %s)", g_pilot.best[sel], grade_letter(g_pilot.best[sel]));
        if (!un) scr_put(39, 13, "Land the mission before this one to unlock it.", ATTR(DGRAY, BLACK));
        else scr_put(39, 13, "ENTER for the briefing.", ATTR(WHITE, BLACK));
        scr_printf(2, 14, ATTR(DGRAY, BLACK), "Career points: %ld  -  %s", g_pilot.career, pilot_rank(g_pilot.career));
        scr_put(2, 16, "Each mission scores up to 1000 for the landing. Your career is the sum", ATTR(DGRAY, BLACK));
        scr_put(2, 17, "of your best score on each one, so flying one again can only help.", ATTR(DGRAY, BLACK));
        footer("Up/Down choose   ENTER briefing   Q back");
        scr_flush();
        k = wait_key(MENU_IDLE_MS);
        if (k == KEY_NONE || k == 'Q' || k == KEY_ESC) return;
        if (k == KEY_UP) sel = (sel + MISSION_COUNT - 1) % MISSION_COUNT;
        else if (k == KEY_DOWN) sel = (sel + 1) % MISSION_COUNT;
        else if (k >= '1' && k <= '0' + MISSION_COUNT) sel = k - '1';
        else if ((k == KEY_ENTER || k == ' ') && un) { fly_mission(sel, 0); if (!term_online()) return; }
    }
}

/* ------------------------------------------------------------------ */
/*  daily challenge                                                    */
/* ------------------------------------------------------------------ */
static void daily_menu(void)
{
    Mission m;
    char title[64], t[100], key[40];
    BoardEntry e[BOARD_MAX];
    int n, i, k;
    long d = today();
    mission_daily(d, &m, title, sizeof title);
    board_key_daily(d, key, sizeof key);
    for (;;) {
        frame("Daily Challenge");
        scr_printf(3, 4, ATTR(YELLOW, BLACK), "%s", title);
        scr_printf(3, 5, ATTR(GRAY, BLACK), "%s, in the %s", m.place, g_planes[m.plane].name);
        weather_text(&m.wx, t, sizeof t);
        scr_printf(3, 6, ATTR(LCYAN, BLACK), "%s", t);
        scr_put(3, 8, "The same flight and weather for everyone today. Fly it as often as", ATTR(GRAY, BLACK));
        scr_put(3, 9, "you like: your best landing counts, here and on the InterBBS board.", ATTR(GRAY, BLACK));
        if (g_pilot.daily_day == d && g_pilot.daily_best > 0) scr_printf(3, 11, ATTR(LGREEN, BLACK), "Your best today: %ld", g_pilot.daily_best);
        scr_put(3, 13, "Today's best", ATTR(YELLOW, BLACK));
        n = board_load(key, e, BOARD_MAX);
        for (i = 0; i < n; i++) scr_printf(5, 14 + i % 10, ATTR(i == 0 ? WHITE : GRAY, BLACK), "%2d. %-24.24s %5ld", i + 1, e[i].name, e[i].value);
        if (!n) scr_put(5, 14, "Nobody has flown it yet today.", ATTR(DGRAY, BLACK));
        footer("ENTER fly it   Q back");
        scr_flush();
        k = wait_key(MENU_IDLE_MS);
        if (k == KEY_NONE || k == 'Q' || k == KEY_ESC) return;
        if (k == KEY_ENTER || k == ' ') { fly_mission(0, 1); if (!term_online()) return; }
    }
}

/* ------------------------------------------------------------------ */
/*  free flight                                                        */
/* ------------------------------------------------------------------ */
static const struct { const char *name; Weather w; } PRESETS[] = {
    { "Clear and calm",   { 90, 3, 0, 0.05, 30000, 1500, 1, 0, 0 } },
    { "Breezy",           { 250, 12, 18, 0.30, 25000, 1200, 1, 0, 0 } },
    { "Crosswind",        { 0, 15, 22, 0.35, 25000, 1300, 1, 0, 0 } },
    { "Low cloud and fog",{ 240, 6, 0, 0.10, 2500, 280, 2, 0, 0 } },
    { "Clear night",      { 120, 5, 0, 0.05, 30000, 0, 0, 0, 1 } },
    { "Storm",            { 40, 18, 30, 0.70, 5000, 500, 2, 1, 0 } },
};
#define NPRESETS ((int)(sizeof PRESETS / sizeof PRESETS[0]))

static void free_flight(void)
{
    static int ap = 0, wx = 0, pl = 0, end = 0;
    int row = 0, k;
    for (;;) {
        char t[100];
        int i;
        frame("Free Flight");
        scr_put(3, 4, "Fly anywhere, land anywhere. Nothing is scored for the boards.", ATTR(GRAY, BLACK));
        scr_put(3, 6, "Start at", ATTR(row == 0 ? YELLOW : GRAY, BLACK));
        {
            RunwayEnd e;
            runway_end(ap, end, &e);
            snprintf(t, sizeof t, "\xAE %s, runway %s \xAF", g_ap[ap].name, e.num);
        }
        scr_put(16, 6, t, ATTR(row == 0 ? BLACK : WHITE, row == 0 ? CYAN : BLACK));
        scr_put(3, 7, "Weather", ATTR(row == 1 ? YELLOW : GRAY, BLACK));
        snprintf(t, sizeof t, "\xAE %s \xAF", PRESETS[wx].name);
        scr_put(16, 7, t, ATTR(row == 1 ? BLACK : WHITE, row == 1 ? CYAN : BLACK));
        scr_put(3, 8, "Aircraft", ATTR(row == 2 ? YELLOW : GRAY, BLACK));
        snprintf(t, sizeof t, "\xAE %s \xAF", g_planes[pl].name);
        scr_put(16, 8, t, ATTR(row == 2 ? BLACK : WHITE, row == 2 ? CYAN : BLACK));
        scr_put(3, 10, g_planes[pl].blurb, ATTR(DGRAY, BLACK));
        gfx_hd_screen(HD_SIDE(pl, 4), 416, 56, 2, 0);
        scr_put(3, 12, "Airfields of the Saltwind Coast:", ATTR(YELLOW, BLACK));
        for (i = 0; i < AIRPORT_COUNT; i++) {
            char el[16];
            comma((long)floor(g_ap[i].elev * FT_PER_M + 0.5), el, sizeof el);
            scr_printf(5, 13 + i, ATTR(GRAY, BLACK), "%s  %-13s %5d m runway   %s ft", g_ap[i].code, g_ap[i].name, (int)g_ap[i].len, el);
        }
        scr_put(5, 19, "The Heron unlocks with mission 4, the Swift with mission 6.", ATTR(DGRAY, BLACK));
        footer("Up/Down choose   Left/Right change   ENTER fly   Q back");
        scr_flush();
        k = wait_key(MENU_IDLE_MS);
        if (k == KEY_NONE || k == 'Q' || k == KEY_ESC) return;
        if (k == KEY_UP) row = (row + 2) % 3;
        else if (k == KEY_DOWN) row = (row + 1) % 3;
        else if (k == KEY_LEFT || k == KEY_RIGHT) {
            int d = k == KEY_RIGHT ? 1 : -1;
            if (row == 0) {
                int idx = ap * 2 + end + d;
                idx = (idx + AIRPORT_COUNT * 2) % (AIRPORT_COUNT * 2);
                ap = idx / 2; end = idx % 2;
            } else if (row == 1) wx = (wx + d + NPRESETS) % NPRESETS;
            else {
                int tries;
                for (tries = 0; tries < PLANE_COUNT; tries++) {
                    pl = (pl + d + PLANE_COUNT) % PLANE_COUNT;
                    if (plane_unlocked(&g_pilot, pl)) break;
                }
            }
        } else if (k == KEY_ENTER || k == ' ') {
            Mission m;
            FlightResult r;
            char title[64];
            memset(&m, 0, sizeof m);
            m.name = "Free Flight"; m.place = g_ap[ap].name; m.brief = "";
            m.plane = pl; m.start_ap = ap; m.start_end = end; m.target = -1;
            m.wx = PRESETS[wx].w;
            snprintf(title, sizeof title, "Free Flight from %s", g_ap[ap].name);
            fly(&m, title, 1, &g_pilot, &r);
            if (!term_online()) return;
            if (r.outcome != OUT_QUIT) show_result(title, &r, 0, g_pilot.career, 0, 0);
        }
    }
}

/* ------------------------------------------------------------------ */
/*  leaderboards                                                       */
/* ------------------------------------------------------------------ */
static void show_interbbs(void)
{
    static const char *BOARDS[2] = { IBBS_CAREER, IBBS_DAILY };
    static const char *NAMES[2] = { "Career points", "Best Daily Challenge landing" };
    int which = 0;
    for (;;) {
        IbbsRow rows[15];
        long age;
        int n = ibbs_board(BOARDS[which], rows, 15, &age), i, k;
        frame("InterBBS");
        scr_printf(3, 4, ATTR(YELLOW, BLACK), "A-Net Score Hub: %s", NAMES[which]);
        if (!n) scr_put(5, 6, "No scores yet: the board is fetched when the door starts and ends.", ATTR(DGRAY, BLACK));
        for (i = 0; i < n; i++)
            scr_printf(5, 6 + i, ATTR(i == 0 ? WHITE : GRAY, BLACK), "%2d. %-24.24s %-28.28s %7ld", i + 1, rows[i].player, rows[i].bbs, rows[i].score);
        if (age >= 0) scr_printf(3, 22, ATTR(DGRAY, BLACK), "Fetched %ld minute%s ago.", age / 60, age / 60 == 1 ? "" : "s");
        footer("Left/Right other board   Q back");
        scr_flush();
        k = wait_key(MENU_IDLE_MS);
        if (k == KEY_NONE || k == 'Q' || k == KEY_ESC) return;
        if (k == KEY_LEFT || k == KEY_RIGHT) which = !which;
    }
}

static void show_boards(void)
{
    int page = 0;                       /* 0 career, 1..8 missions, 9 today */
    for (;;) {
        BoardEntry e[BOARD_MAX];
        char key[40], title[80];
        int n, i, k;
        if (page == 0) { snprintf(key, sizeof key, "%s", BOARD_CAREER); snprintf(title, sizeof title, "Career points"); }
        else if (page <= MISSION_COUNT) { board_key_mission(page - 1, key, sizeof key); snprintf(title, sizeof title, "Mission %d: %s", page, g_missions[page - 1].name); }
        else { board_key_daily(today(), key, sizeof key); snprintf(title, sizeof title, "Today's Daily Challenge"); }
        n = board_load(key, e, BOARD_MAX);
        frame("Leaderboards");
        scr_printf(3, 4, ATTR(YELLOW, BLACK), "%s", title);
        scr_printf(60, 4, ATTR(DGRAY, BLACK), "page %d of %d", page + 1, MISSION_COUNT + 2);
        for (i = 0; i < n; i++) {
            char d[16];
            snprintf(d, sizeof d, "%04ld-%02ld-%02ld", e[i].date / 10000, (e[i].date / 100) % 100, e[i].date % 100);
            scr_printf(5, 6 + i, ATTR(!strcmp(e[i].name, g_pilot.name) ? LGREEN : i == 0 ? WHITE : GRAY, BLACK),
                       "%2d. %-28.28s %6ld  %-3s %s", i + 1, e[i].name, e[i].value, page == 0 ? pilot_rank(e[i].value) : grade_letter(e[i].value), page == 0 ? "" : d);
        }
        if (!n) scr_put(5, 6, "No scores yet.", ATTR(DGRAY, BLACK));
        footer(ibbs_enabled() ? "Left/Right other boards   I InterBBS   Q back" : "Left/Right other boards   Q back");
        scr_flush();
        k = wait_key(MENU_IDLE_MS);
        if (k == KEY_NONE || k == 'Q' || k == KEY_ESC) return;
        if (k == KEY_RIGHT || k == KEY_DOWN || k == ' ') page = (page + 1) % (MISSION_COUNT + 2);
        else if (k == KEY_LEFT || k == KEY_UP) page = (page + MISSION_COUNT + 1) % (MISSION_COUNT + 2);
        else if (k == 'I' && ibbs_enabled()) show_interbbs();
    }
}

/* ------------------------------------------------------------------ */
/*  help and options                                                   */
/* ------------------------------------------------------------------ */
static const char *const HELP[] = {
    "\x01" "FLYING",
    "You fly by attitude, like a real pilot: the arrows set where the nose",
    "points and how far the wings are banked, and the airplane holds it.",
    "",
    "  \x02" "Down\x03 nose up      \x02Up\x03 nose down     (Options can swap them)",
    "  \x02Left / Right\x03 bank (in the air) or steer (on the ground)",
    "  \x02Space\x03 roll the wings level",
    "  \x02" "A\x03 more power      \x02Z\x03 less power",
    "  \x02" "F\x03 flaps down      \x02R\x03 flaps up       \x02G\x03 gear up/down (Swift)",
    "  \x02" "B\x03 brakes on/off   \x02V\x03 cockpit or side view   \x02H\x03 flight-path marker",
    "  \x02T\x03 speed up time in the cruise   \x02P\x03 pause   \x02Q\x03 abandon the flight",
    "  \x02" "C\x03 change the display: 16, 256, 24-bit color or HD (also on the title)",
    "  \x02Gamepad\x03 (SyncTERM 2.0): stick flies, triggers power, LB/RB flaps, A brakes",
    "",
    "Pitch controls the airspeed: nose down to go faster, up to slow down.",
    "Power controls climbing: more power climbs, less descends. Too slow,",
    "or the nose too high, and the wing stalls: lower the nose at once!",
    "",
    "\x01" "LANDING",
    "Line up with the runway a few kilometers out. Flaps down, slow to the",
    "approach speed shown in the briefing, and come down the 3 degree glide",
    "path. The PAPI lights left of the runway show two white and two red when",
    "you're on it; all white is too high, all red too low. ALIGN and GLIDE on",
    "the panel say the same. Over the runway: power off, raise the nose a",
    "touch (the flare), and let it settle. Then brakes on (B).",
    "",
    "\x01" "THE PANEL",
    "  SPEED in knots, green when it's safe, red near a stall",
    "  ALT above the sea, AGL above the ground, CLIMB in feet per minute",
    "  The \xAF line names the runway you're lined up for, and how far it is.",
    "  The green marker in the cockpit view (H) shows where you're really going.",
    "  In HD the panel is real gauges: airspeed, attitude, altimeter, climb,",
    "  compass (the yellow mark points to your runway), the approach needles",
    "  (fly toward them: centered is right on the glide path) and engine RPM.",
    "",
    "\x01" "SOUND",
    "  On SyncTERM: the engine, the wind, the tires, the stall horn and music.",
    "  Options (O on the title) turns sound, the engine or music off.",
    "",
    "\x01" "SCORING",
    "Every landing is graded out of 1000: how gently (300), where on the",
    "runway (200), on the center line (150), lined up (100), stopped on the",
    "runway (100), and a steady approach at the right speed (150).",
    "Your career is the sum of your best score on each mission. Better",
    "careers earn ranks, from Student Pilot to Ace of the Coast. Missions",
    "unlock one by one, and the Daily Challenge is the same for everyone.",
};

static void show_help(void)
{
    int n = (int)(sizeof HELP / sizeof HELP[0]), first = 0, per = 19;
    for (;;) {
        int i, k, y = 3;
        frame("Help");
        for (i = first; i < n && i < first + per; i++, y++) {
            const char *s = HELP[i];
            int x = 3;
            uint8_t a = ATTR(GRAY, BLACK);
            if (*s == 1) { scr_put(3, y, s + 1, ATTR(YELLOW, BLACK)); continue; }
            for (; *s; s++) {
                if (*s == 2) { a = ATTR(WHITE, BLACK); continue; }
                if (*s == 3) { a = ATTR(GRAY, BLACK); continue; }
                scr_putc(x++, y, (unsigned char)*s, a);
            }
        }
        footer(first + per < n ? "Down / Space: more   any other key: back" : first ? "Up: previous page   any other key: back" : "Any key: back");
        scr_flush();
        k = wait_key(MENU_IDLE_MS);
        if (k == KEY_NONE) return;
        if ((k == KEY_DOWN || k == ' ' || k == KEY_ENTER) && first + per < n) { first += per; continue; }
        if (k == KEY_UP && first) { first = first >= per ? first - per : 0; continue; }
        return;
    }
}

static void options(void)
{
    for (;;) {
        int k;
        frame("Options");
        scr_put(3, 4, "Your terminal:", ATTR(DGRAY, BLACK));
        scr_printf(18, 4, ATTR(LCYAN, BLACK), "%.60s", caps_describe());
        key_label(5, 6, "[C]olors", 0);
        scr_printf(22, 6, ATTR(WHITE, BLACK), "%s", caps_color_name(g_pilot.colors));
        if (term_24bit()) {                               /* a taste of it */
            int i;
            for (i = 0; i < 24; i++) scr_putc2(50 + i, 6, 0xDD, pal_hsv(180 + i * 4, 150, 120 + i * 5), pal_hsv(182 + i * 4, 150, 122 + i * 5));
        }
        if (caps_hd_why_not()) scr_put(22, 7, caps_hd_why_not(), ATTR(YELLOW, BLACK));
        else if (gfx_hd() && !gfx_scene_on()) scr_put(22, 7, "Smooth scenery needs a SyncTERM built with JPEG XL.", ATTR(YELLOW, BLACK));
        key_label(5, 8, "[S]ound", 0);
        scr_printf(22, 8, ATTR(WHITE, BLACK), "%s", g_pilot.sound ? "ON" : "OFF");
        key_label(5, 9, "[E]ngine", 0);
        scr_printf(22, 9, ATTR(WHITE, BLACK), "%s", g_pilot.engine ? "ON" : "OFF");
        key_label(5, 10, "[M]usic", 0);
        scr_printf(22, 10, ATTR(WHITE, BLACK), "%s", g_pilot.music ? "ON" : "OFF");
        scr_printf(30, 9, ATTR(DGRAY, BLACK), "(%s)", snd_describe());
        key_label(5, 12, "[P]itch keys", 0);
        scr_put(22, 12, g_pilot.invert ? "Up arrow raises the nose" : "Up arrow lowers the nose (like a real stick)", ATTR(WHITE, BLACK));
        key_label(5, 13, "[F]light-path marker", 0);
        scr_put(27, 13, g_pilot.hud ? "ON" : "OFF", ATTR(WHITE, BLACK));
        scr_put(5, 16, "Colors: Auto uses the most your terminal says it can show. 256 and", ATTR(DGRAY, BLACK));
        scr_put(5, 17, "24-bit give a real sky, sunsets and haze; HD (SyncTERM 1.10+) adds the", ATTR(DGRAY, BLACK));
        scr_put(5, 18, "cockpit, a panel of real gauges, and the aircraft in detail.", ATTR(DGRAY, BLACK));
        scr_put(5, 19, "C changes the display on the title screen and in flight too.", ATTR(DGRAY, BLACK));
        scr_put(5, 21, "On a slow connection, 16 colors sends the least.", ATTR(DGRAY, BLACK));
        footer("C colors   S sound   E engine   M music   P pitch keys   F marker   Q back");
        scr_flush();
        k = wait_key(MENU_IDLE_MS);
        if (k == 'C') { g_pilot.colors = (g_pilot.colors + 1) % NCOLOR_PREFS; caps_set_color(g_pilot.colors); }
        else if (k == 'S' || k == 'E' || k == 'M') {
            if (k == 'S') g_pilot.sound = !g_pilot.sound;
            else if (k == 'E') g_pilot.engine = !g_pilot.engine;
            else g_pilot.music = !g_pilot.music;
            g_snd.sound = g_pilot.sound; g_snd.engine = g_pilot.engine; g_snd.music = g_pilot.music;
            snd_apply();
            if (k == 'M' && g_pilot.music) snd_music(MUS_TITLE);
            snd_sfx(SFX_CLICK);
        }
        else if (k == 'P' || k == '1') g_pilot.invert = !g_pilot.invert;
        else if (k == 'F' || k == '2') g_pilot.hud = !g_pilot.hud;
        else break;
    }
    pilot_save(&g_pilot);
}

/* ------------------------------------------------------------------ */
/*  title                                                              */
/* ------------------------------------------------------------------ */
enum { M_MISSIONS, M_DAILY, M_FREE, M_BOARDS, M_HELP, M_OPTIONS, M_QUIT, M_COUNT };
static const char *const MENU[M_COUNT] = { "[M]issions", "[D]aily", "[F]ree flight", "[L]eaders", "[H]elp", "[O]ptions", "[Q]uit" };
static const char MENU_KEYS[M_COUNT] = { 'M', 'D', 'F', 'L', 'H', 'O', 'Q' };

static const char *s_title_note;        /* shown once instead of the bottom line */

static void draw_title(int sel, double t)
{
    char line[100], c[24];
    int i, x, done = 0;
    view_title(t);
    if (gfx_hd()) gfx_hd_add(HD_LOGO, (PX_W * 8 - 480) / 2, 0, 1, 0);     /* the logo, over the approach */
    else {
        {
            int tw = gfx_text_w2("ANETFLIGHT", 1), x0 = (PX_W - tw) / 2 - 3;
            gfx_rect(x0, 0, tw + 6, 18, BLUE);                    /* a clean banner behind the name */
            gfx_hline(18, x0, x0 + tw + 5, LBLUE);
        }
        gfx_text_center2(2, "ANETFLIGHT", 1, 2, YELLOW, BLACK);
        if (term_256()) {                                        /* a night-blue banner, lettering in graded gold */
            int tw = gfx_text_w2("ANETFLIGHT", 1), x0 = (PX_W - tw) / 2 - 3, x, y;
            for (y = 0; y < 19; y++)
                for (x = x0; x < x0 + tw + 6 && x < PX_W; x++) {
                    Color c = g_px[y][x];
                    if (y == 18) g_px[y][x] = TC(120, 170, 230);
                    else if (c == YELLOW) g_px[y][x] = pal_mix(TC(255, 246, 196), TC(206, 132, 30), (y - 2) * 256 / 14);
                    else if (c == BLACK) g_px[y][x] = TC(10, 16, 44);
                    else g_px[y][x] = pal_mix(TC(16, 40, 110), TC(40, 86, 170), y * 256 / 18);
                }
        } else {
            int x, y;                                            /* gold: a bright top, a darker foot */
            for (y = 2; y < 16; y++)
                for (x = 0; x < PX_W; x++)
                    if (g_px[y][x] == YELLOW) g_px[y][x] = y < 4 ? WHITE : y >= 13 ? BROWN : YELLOW;
        }
    }
    gfx_resolve(2);
    for (x = 1; x <= SCR_W; x++) scr_putc(x, 1, ' ', ATTR(WHITE, BLUE));
    scr_put(2, 1, "\xFE ANetFLIGHT", ATTR(YELLOW, BLUE));
    scr_put(SCR_W - 30, 1, "flying over the Saltwind Coast", ATTR(LCYAN, BLUE));
    scr_fill(1, 19, 80, 5, ' ', ATTR(GRAY, BLACK));
    for (i = 0; i < MISSION_COUNT; i++) done += (g_pilot.done >> i) & 1;
    comma(g_pilot.career, c, sizeof c);
    snprintf(line, sizeof line, "%s  -  %s  -  %s career points  -  %d of %d missions", g_pilot.name, pilot_rank(g_pilot.career), c, done, MISSION_COUNT);
    scr_put((80 - (int)strlen(line)) / 2, 20, line, ATTR(LCYAN, BLACK));
    {                                   /* what the screen is showing, and the key that changes it */
        char disp[40];
        snprintf(disp, sizeof disp, "Display: %s [C]", caps_display_name());
        scr_put(80 - (int)strlen(disp), 21, disp, ATTR(YELLOW, BLACK));
    }
    for (i = 0, x = 3; i < M_COUNT; i++) { key_label(x, 22, MENU[i], i == sel); x += (int)strlen(MENU[i]) + 2; }
    snprintf(line, sizeof line, "ANetFLIGHT v%s  -  by StingRay, A-Net Online BBS", ANETFLIGHT_VERSION);
    if (s_title_note) scr_put((80 - (int)strlen(s_title_note)) / 2, 23, s_title_note, ATTR(YELLOW, BLACK));
    else scr_put((80 - (int)strlen(line)) / 2, 23, line, ATTR(DGRAY, BLACK));
    s_title_note = NULL;
}

/* this caller came in again and the newer session has the progress: 1, and this one is over */
static int elsewhere(void)
{
    if (seat_mine()) return 0;
    frame("On another node");
    scr_center(10, "You came in again, so this visit ends here.", ATTR(YELLOW, BLACK));
    scr_center(12, "Nothing is lost: go on in your newer call.", ATTR(GRAY, BLACK));
    footer("Any key");
    scr_flush();
    (void)wait_key(15000);
    return 1;
}
static void title_loop(void)
{
    int sel = 0;
    double t = 0;
    for (;;) {
        int k, i, pick = -1;
        if (elsewhere()) return;
        snd_music(MUS_TITLE);
        draw_title(sel, t);
        scr_flush();
        k = wait_key(MENU_IDLE_MS);
        t += 1.0;
        if (k == KEY_NONE) return;
        if (k == 'C') {                                   /* the next display */
            if (term_24bit() && caps_next_color() == COLOR_16) s_title_note = caps_hd_why_not();      /* HD would have been next */
            g_pilot.colors = caps_next_color();
            caps_set_color(g_pilot.colors);
            pilot_save(&g_pilot);
            snd_sfx(SFX_CLICK);
            continue;
        }
        if (k == 'S') k = 'O';                            /* Settings became Options */
        if (k == KEY_LEFT || k == KEY_UP) sel = (sel + M_COUNT - 1) % M_COUNT;
        else if (k == KEY_RIGHT || k == KEY_DOWN) sel = (sel + 1) % M_COUNT;
        else if (k == KEY_ENTER || k == ' ') pick = sel;
        else if (k == KEY_ESC) pick = M_QUIT;
        else for (i = 0; i < M_COUNT; i++) if (k == MENU_KEYS[i]) pick = i;
        if (pick < 0) continue;
        sel = pick;
        if (pick != M_QUIT && elsewhere()) return;
        switch (pick) {
            case M_MISSIONS: missions_menu(); break;
            case M_DAILY:    daily_menu(); break;
            case M_FREE:     free_flight(); break;
            case M_BOARDS:   show_boards(); break;
            case M_HELP:     show_help(); break;
            case M_OPTIONS:  options(); break;
            case M_QUIT:     return;
        }
        if (!term_online()) return;
    }
}

static void goodbye(void)
{
    frame(NULL);
    gfx_clear(BLACK);
    gfx_text_center2(4, "BLUE SKIES", 1, 2, LCYAN, BLUE);
    gfx_resolve(3);
    scr_center(21, "ANetFLIGHT - A-Net Online BBS", ATTR(DGRAY, BLACK));
    scr_flush();
    term_sleep(1200);
}

/* OpenDoors calls this on every exit, a dropped line included */
static void before_exit(void)
{
    if (g_have_pilot) pilot_save(&g_pilot);
    ibbs_spawn_sync();
    pad_stop();
    snd_stop();
    caps_stop();
    term_shutdown();
}

int main(int argc, char *argv[])
{
    char name[40] = "Pilot";
    go_home(argc, argv);
#ifndef _WIN32
    /* A caller hanging up must read as lost carrier, not kill the door: two of
     * OpenDoors' socket sends (ODCom.c, the would-block retry and the one-byte
     * send) don't pass MSG_NOSIGNAL, so a frame big enough to fill the socket
     * buffer at the wrong moment raised SIGPIPE and skipped every cleanup. */
    signal(SIGPIPE, SIG_IGN);
#endif
#ifdef _WIN32
    _mkdir("data");
#else
    mkdir("data", 0755);
#endif
    if (argc == 2 && (!strcmp(argv[1], "--version") || !strcmp(argv[1], "-V"))) {
        printf("ANetFLIGHT v%s\n", ANETFLIGHT_VERSION);
        return 0;
    }
    {
        int rc = ibbs_cli(argc, argv);       /* --enroll / --sync / --interbbs-test */
        if (rc >= 0) return rc;
    }
    fix_drop_file(argc, argv);
    od_parse_cmd_line(argc, argv);
    od_control.od_disable |= DIS_NAME_PROMPT | DIS_BPS_SETTING;
    snprintf(od_control.od_prog_name, sizeof od_control.od_prog_name, "ANetFLIGHT");
    od_init();
    drop_cleanup();
    od_control.od_page_pausing = FALSE;
    od_control.od_inactivity = 0;      /* our own idle timers: a long glide is not idleness */
    od_set_statusline(STATUS_NONE);
    od_control.od_before_exit = before_exit;

    if (od_control.user_handle[0]) snprintf(name, sizeof name, "%s", od_control.user_handle);
    else if (od_control.user_name[0]) snprintf(name, sizeof name, "%s", od_control.user_name);

    if (!od_control.user_ansi && !od_control.user_avatar && !od_control.user_rip) {
        od_disp_str("\r\nANetFLIGHT needs an ANSI terminal (80x24).\r\n"
                    "Press C to try anyway, any other key to go back.\r\n");
        if ((od_get_key(TRUE) | 0x20) != 'c') od_exit(0, FALSE);
    }

    world_init();
    pilot_load(name, &g_pilot);
    g_have_pilot = 1;
    ibbs_spawn_sync();
    term_init();
    caps_detect();
    caps_start();
    pad_start();
    caps_set_color(g_pilot.colors);
    g_snd.sound = g_pilot.sound; g_snd.engine = g_pilot.engine; g_snd.music = g_pilot.music;
    snd_start();
    title_loop();
    if (term_online()) goodbye();
    od_exit(0, FALSE);
    return 0;
}
