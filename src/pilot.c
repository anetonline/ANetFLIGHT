/* ANetFLIGHT -- pilots and local leaderboards.  See pilot.h.
 *
 * Every file is rewritten through a temporary copy and renamed into place,
 * so a dropped caller or a second node never leaves half a file. */
#include "pilot.h"
#include "seat.h"
#include "sim.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#include <process.h>
#define MKDIR(d) _mkdir(d)
#define getpid _getpid
#else
#include <sys/stat.h>
#include <unistd.h>
#define MKDIR(d) mkdir(d, 0755)
#endif

#define KEEP 15                        /* entries kept per board file */

static void ensure_dirs(void) { MKDIR("data"); MKDIR("data/pilots"); MKDIR("data/boards"); }

static unsigned hash_name(const char *s)
{
    unsigned h = 2166136261u;
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + 32);
        h = (h ^ c) * 16777619u;
    }
    return h;
}

static FILE *open_tmp(const char *path, char *tmp, size_t n)
{
    snprintf(tmp, n, "%s.%d.tmp", path, (int)getpid());
    return fopen(tmp, "w");
}

static void commit_tmp(FILE *f, const char *tmp, const char *path)
{
    if (fclose(f) != 0) { remove(tmp); return; }
#ifdef _WIN32
    remove(path);
#endif
    if (rename(tmp, path) != 0) remove(tmp);
}

long today(void)
{
    time_t t = time(NULL);
    struct tm *tm = gmtime(&t);                 /* UTC: the same Daily Challenge on every BBS */
    return tm ? (tm->tm_year + 1900) * 10000L + (tm->tm_mon + 1) * 100L + tm->tm_mday : 20260101L;
}

static void pilot_path(const char *name, char *out, size_t n) { snprintf(out, n, "data/pilots/%08x.txt", hash_name(name)); }

void pilot_load(const char *name, Pilot *p)
{
    char path[64], line[256];
    FILE *f;
    memset(p, 0, sizeof *p);
    snprintf(p->name, sizeof p->name, "%s", name);
    p->hud = 1;
    p->sound = p->engine = p->music = 1;
    ensure_dirs();
    pilot_path(name, path, sizeof path);
    seat_take(path);
    f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '='), *v;
        if (!eq) continue;
        *eq = 0; v = eq + 1;
        v[strcspn(v, "\r\n")] = 0;
        if (!strcmp(line, "career")) p->career = atol(v);
        else if (!strcmp(line, "done")) p->done = (unsigned)strtoul(v, NULL, 10);
        else if (!strcmp(line, "flights")) p->flights = atol(v);
        else if (!strcmp(line, "landings")) p->landings = atol(v);
        else if (!strcmp(line, "crashes")) p->crashes = atol(v);
        else if (!strcmp(line, "daily_day")) p->daily_day = atol(v);
        else if (!strcmp(line, "daily_best")) p->daily_best = atol(v);
        else if (!strcmp(line, "invert")) p->invert = atoi(v) != 0;
        else if (!strcmp(line, "hud")) p->hud = atoi(v) != 0;
        else if (!strcmp(line, "colors")) { p->colors = atoi(v); if (p->colors < 0 || p->colors > 4) p->colors = 0; }
        else if (!strcmp(line, "sound")) p->sound = atoi(v) != 0;
        else if (!strcmp(line, "engine")) p->engine = atoi(v) != 0;
        else if (!strcmp(line, "music")) p->music = atoi(v) != 0;
        else if (!strncmp(line, "best", 4)) {
            int m = atoi(line + 4);
            if (m >= 0 && m < MISSION_COUNT) p->best[m] = atol(v);
        }
    }
    fclose(f);
    {   /* career is always the sum of the bests */
        long sum = 0;
        int m;
        for (m = 0; m < MISSION_COUNT; m++) { if (p->best[m] < 0 || p->best[m] > 1000) p->best[m] = 0; sum += p->best[m]; }
        p->career = sum;
    }
}

void pilot_save(const Pilot *p)
{
    char path[64], tmp[80];
    FILE *f;
    int m;
    if (!seat_mine()) return;
    ensure_dirs();
    pilot_path(p->name, path, sizeof path);
    f = open_tmp(path, tmp, sizeof tmp);
    if (!f) return;
    fprintf(f, "name=%s\ncareer=%ld\ndone=%u\nflights=%ld\nlandings=%ld\ncrashes=%ld\ndaily_day=%ld\ndaily_best=%ld\ninvert=%d\nhud=%d\ncolors=%d\nsound=%d\nengine=%d\nmusic=%d\n",
            p->name, p->career, p->done, p->flights, p->landings, p->crashes, p->daily_day, p->daily_best, p->invert, p->hud,
            p->colors, p->sound, p->engine, p->music);
    for (m = 0; m < MISSION_COUNT; m++) fprintf(f, "best%d=%ld\n", m, p->best[m]);
    commit_tmp(f, tmp, path);
}

const char *pilot_rank(long c)
{
    if (c >= 7500) return "Ace of the Coast";
    if (c >= 6500) return "Captain";
    if (c >= 5500) return "Bush Pilot";
    if (c >= 4500) return "Commercial Pilot";
    if (c >= 3000) return "Instrument Pilot";
    if (c >= 1500) return "Private Pilot";
    if (c > 0)     return "Solo Student";
    return "Student Pilot";
}

int mission_unlocked(const Pilot *p, int m) { return m <= 0 || (p->done >> (m - 1)) & 1; }

int plane_unlocked(const Pilot *p, int plane)
{
    if (plane == PL_HERON) return (p->done >> 3) & 1;      /* after Cedar Ridge Mail */
    if (plane == PL_SWIFT) return (p->done >> 5) & 1;      /* after Night Freight */
    return 1;
}

/* ------------------------------------------------------------------ */
/*  boards                                                             */
/* ------------------------------------------------------------------ */
void board_key_mission(int m, char *out, int n) { snprintf(out, (size_t)n, "mission%d", m + 1); }
void board_key_daily(long day, char *out, int n) { snprintf(out, (size_t)n, "daily-%ld", day); }

static void board_path(const char *key, char *out, size_t n) { snprintf(out, n, "data/boards/%s.txt", key); }

int board_load(const char *key, BoardEntry *e, int max)
{
    char path[96], line[160];
    FILE *f;
    int n = 0;
    board_path(key, path, sizeof path);
    f = fopen(path, "r");
    if (!f) return 0;
    while (n < max && fgets(line, sizeof line, f)) {
        char *a = strchr(line, '|'), *b;
        if (!a) continue;
        b = strchr(a + 1, '|');
        if (!b) continue;
        e[n].value = atol(line);
        e[n].date = atol(a + 1);
        b[strcspn(b, "\r\n")] = 0;
        snprintf(e[n].name, sizeof e[n].name, "%s", b + 1);
        n++;
    }
    fclose(f);
    return n;
}

int board_submit(const char *key, const char *name, long value)
{
    BoardEntry e[KEEP + 1];
    int n, i, j, rank;
    char path[96], tmp[112];
    FILE *f;
    if (value <= 0) return 0;
    ensure_dirs();
    n = board_load(key, e, KEEP);
    for (i = 0; i < n; i++)                          /* one line per pilot: their best */
        if (!strcmp(e[i].name, name)) {
            if (value <= e[i].value) return 0;
            for (j = i; j < n - 1; j++) e[j] = e[j + 1];
            n--;
            break;
        }
    for (i = 0; i < n && e[i].value >= value; i++) ;
    if (i >= KEEP) return 0;
    for (j = n; j > i; j--) e[j] = e[j - 1];
    snprintf(e[i].name, sizeof e[i].name, "%s", name);
    e[i].value = value;
    e[i].date = today();
    rank = i + 1;
    if (++n > KEEP) n = KEEP;
    board_path(key, path, sizeof path);
    f = open_tmp(path, tmp, sizeof tmp);
    if (!f) return 0;
    for (i = 0; i < n; i++) {
        char safe[40];
        size_t k;
        snprintf(safe, sizeof safe, "%s", e[i].name);
        for (k = 0; safe[k]; k++) if (safe[k] == '|' || (unsigned char)safe[k] < 32) safe[k] = ' ';
        fprintf(f, "%ld|%ld|%s\n", e[i].value, e[i].date, safe);
    }
    commit_tmp(f, tmp, path);
    return rank;
}
