/* ANetFLIGHT -- pixel layer. See gfx.h. */
#include "gfx.h"
#include "term.h"
#include "hd.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>

Color g_px[PX_H][PX_W];

void gfx_clear(Color c)
{
    int x, y;
    for (y = 0; y < PX_H; y++) for (x = 0; x < PX_W; x++) g_px[y][x] = c;
}

void gfx_plot(int x, int y, Color c)
{
    if (x >= 0 && x < PX_W && y >= 0 && y < PX_H) g_px[y][x] = c;
}

void gfx_hline(int y, int x0, int x1, Color c)
{
    if (y < 0 || y >= PX_H) return;
    if (x0 < 0) x0 = 0;
    if (x1 >= PX_W) x1 = PX_W - 1;
    for (; x0 <= x1; x0++) g_px[y][x0] = c;
}

void gfx_rect(int x, int y, int w, int h, Color c)
{
    int j;
    for (j = 0; j < h; j++) gfx_hline(y + j, x, x + w - 1, c);
}

/* HD sprites queued for this frame */
typedef struct { int dx, dy, sx, sy, sw, sh, zoom, flip; } HdBlit;
#define MAXHD 64
static int g_hd = 0, g_nhb = 0;
static HdBlit g_hb[MAXHD];

void gfx_set_hd(int on) { g_hd = !!on; g_nhb = 0; }
int  gfx_hd(void) { return g_hd; }

static int g_scene = 0, g_pic_zoom = 1;
static const uint8_t *g_pic = NULL;
static size_t g_picn = 0;
void gfx_set_scene(int on) { g_scene = !!on; g_pic = NULL; }
int  gfx_scene_on(void) { return g_scene; }
void gfx_picture(const uint8_t *jxl, size_t size, int zoom) { g_pic = jxl; g_picn = size; g_pic_zoom = zoom; }

/* Callers place sprites on a screen of 8 x 16 cells; the sheet in use may be
 * for others. */
static int sx_of(int x) { return (int)floor((double)x * g_hds->cw / 8 + 0.5); }
static int sy_of(int y) { return (int)floor((double)y * g_hds->ch / 16 + 0.5); }

void gfx_hd_add(int id, int X, int Y, int zoom, int flip)
{
    const HdRect *r = &g_hd_rect[id];
    HdBlit h;
    int k, VW = PX_W * g_hds->cw, VH = PX_H / 2 * g_hds->ch;
    if (!g_hd || g_nhb >= MAXHD || zoom < 1) return;
    h.sx = r->x; h.sy = r->y; h.sw = r->w; h.sh = r->h; h.zoom = zoom; h.flip = flip;
    h.dx = sx_of(X) + ((flip & 1) ? r->fw - r->ox - r->w : r->ox) * zoom;
    h.dy = sy_of(Y) + ((flip & 2) ? r->fh - r->oy - r->h : r->oy) * zoom;
    /* clipped to the view, a whole source pixel at a time (a mirrored
     * sprite loses the other end of its source) */
    if (h.dy < 0) { k = (-h.dy + zoom - 1) / zoom; if (!(flip & 2)) h.sy += k; h.sh -= k; h.dy += k * zoom; }
    if (h.dy + h.sh * zoom > VH) { k = (h.dy + h.sh * zoom - VH + zoom - 1) / zoom; if (flip & 2) h.sy += k; h.sh -= k; }
    if (h.dx < 0) { k = (-h.dx + zoom - 1) / zoom; if (!(flip & 1)) h.sx += k; h.sw -= k; h.dx += k * zoom; }
    if (h.dx + h.sw * zoom > VW) { k = (h.dx + h.sw * zoom - VW + zoom - 1) / zoom; if (flip & 1) h.sx += k; h.sw -= k; }
    if (h.sh <= 0 || h.sw <= 0) return;
    g_hb[g_nhb++] = h;
}

void gfx_hd_screen(int id, int X, int Y, int zoom, int flip)
{
    const HdRect *r = &g_hd_rect[id];
    if (!g_hd || zoom < 1) return;
    scr_blit(sx_of(X) + ((flip & 1) ? r->fw - r->ox - r->w : r->ox) * zoom, sy_of(Y) + ((flip & 2) ? r->fh - r->oy - r->h : r->oy) * zoom,
             r->x, r->y, r->w, r->h, zoom, flip);
}

/* The horizon in the attitude gauge at (X, Y): as much of the strip as the
 * hole in the face shows, `shift` up from its middle. */
void gfx_hd_horizon(int id, int X, int Y, int shift, int flip)
{
    const HdRect *r = &g_hd_rect[id];          /* never cropped: frame == sheet rectangle */
    int h = sy_of(HD_AI_HOLE), oy = (r->h - h) / 2 - sy_of(shift);
    if (!g_hd) return;
    if (oy < 0) oy = 0;
    if (oy > r->h - h) oy = r->h - h;
    scr_blit(sx_of(X) + (sx_of(HD_GAUGE) - r->w) / 2, sy_of(Y) + (sy_of(HD_GAUGE) - h) / 2, r->x, r->y + oy, r->w, h, 1, flip);
}

/* A quarter turn of needles in HD_NEEDLE_STEPS steps; the other quarters
 * are the same images mirrored. */
void gfx_hd_needle(int first, int X, int Y, double deg)
{
    int q, i, flip;
    double a;
    deg = fmod(deg, 360.0);
    if (deg < 0) deg += 360.0;
    q = (int)(deg / 90.0);
    a = deg - q * 90.0;
    switch (q) {
        case 0:  flip = 0; break;                     /* 0..90 */
        case 1:  a = 90.0 - a; flip = 2; break;       /* 90..180: 180 - deg, upside down */
        case 2:  flip = 3; break;                     /* 180..270: deg - 180, turned round */
        default: a = 90.0 - a; flip = 1; break;       /* 270..360: 360 - deg, mirrored */
    }
    i = (int)floor(a / (90.0 / HD_NEEDLE_STEPS) + 0.5);
    if (i > HD_NEEDLE_STEPS) i = HD_NEEDLE_STEPS;
    gfx_hd_screen(first + i, X, Y, 1, flip);
}

/* Two pixels per cell.  In 256 / 24-bit color either half can be any
 * color.  In 16 colors a cell's background is one of the 8 dark colors
 * (all 16 with SyncTERM's bright backgrounds), so a bright lower pixel
 * goes in the foreground of a lower half block instead.  When both are
 * bright and there are no bright backgrounds the cell can show only one of
 * them: it becomes a full block of whichever pixel is the thin feature
 * (the one unlike its neighbor outside the cell), so an edge moves half a
 * pixel rather than a third color appearing that isn't in the picture. */
void gfx_resolve(int first_row) { gfx_resolve_rows(first_row, PX_H); }

void gfx_resolve_rows(int first_row, int px_rows)
{
    int x, r, i, ice = scr_ice_ok(), rich = term_256();
    if (px_rows > PX_H) px_rows = PX_H;
    if (g_pic) {
        scr_fill(1, first_row, PX_W, px_rows / 2, ' ', ATTR(GRAY, BLACK));
        term_blit_clear();
        term_picture(g_pic, g_picn, first_row, px_rows / 2, g_pic_zoom);
        g_pic = NULL;
        for (i = 0; i < g_nhb; i++) {
            const HdBlit *h = &g_hb[i];
            scr_blit(h->dx, h->dy + (first_row - 1) * g_hds->ch, h->sx, h->sy, h->sw, h->sh, h->zoom, h->flip);
        }
        g_nhb = 0;
        return;
    }
    term_picture_off();
    for (r = 0; r < px_rows / 2; r++) {
        for (x = 0; x < PX_W; x++) {
            Color tc = g_px[r * 2][x], bc = g_px[r * 2 + 1][x];
            uint8_t t, b;
            if (rich) {
                if (tc == bc) scr_putc2(x + 1, first_row + r, ' ', GRAY, tc);
                else scr_putc2(x + 1, first_row + r, 0xDF, tc, bc);
                continue;
            }
            t = tc < 16 ? (uint8_t)tc : term_dos_of(term_x256_of(tc));
            b = bc < 16 ? (uint8_t)bc : term_dos_of(term_x256_of(bc));
            if (t == b) {
                if (t < 8) scr_putc(x + 1, first_row + r, ' ', ATTR(GRAY, t));
                else       scr_putc(x + 1, first_row + r, 0xDB, ATTR(t, BLACK));
            } else if (ice || b < 8) {
                scr_putc(x + 1, first_row + r, 0xDF, ATTR(t, b));
            } else if (t < 8) {
                scr_putc(x + 1, first_row + r, 0xDC, ATTR(b, t));
            } else {
                Color ac = r > 0 ? g_px[r * 2 - 1][x] : tc, wc = r * 2 + 2 < PX_H ? g_px[r * 2 + 2][x] : bc;
                uint8_t above = ac < 16 ? (uint8_t)ac : term_dos_of(term_x256_of(ac));
                uint8_t below = wc < 16 ? (uint8_t)wc : term_dos_of(term_x256_of(wc));
                uint8_t keep = (t != above && b == below) ? t : (b != below && t == above) ? b : t;
                scr_putc(x + 1, first_row + r, 0xDB, ATTR(keep, BLACK));
            }
        }
    }
    term_blit_clear();                               /* this frame's sprites, over the cells just drawn */
    for (i = 0; i < g_nhb; i++) {
        const HdBlit *h = &g_hb[i];
        scr_blit(h->dx, h->dy + (first_row - 1) * g_hds->ch, h->sx, h->sy, h->sw, h->sh, h->zoom, h->flip);
    }
    g_nhb = 0;
}

/* ------------------------------------------------------------------ */
/*  Sprites                                                            */
/* ------------------------------------------------------------------ */
int gfx_sprite_w(const Sprite *s) { return s->w ? s->w : (int)strlen(s->rows[0]); }

static int hexval(char ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    return -1;
}

static void sprite_draw(const Sprite *s, int cx, int bottom_y, int dest_w, int clip_y,
                        int mono, Color a, Color b, Color c)
{
    int dest_h, dx, dy, x0, y0, sw = gfx_sprite_w(s);
    if (dest_w < 1) return;
    if (dest_w > 4 * PX_W) dest_w = 4 * PX_W;
    dest_h = (s->h * dest_w + sw / 2) / sw;
    if (dest_h < 1) dest_h = 1;
    x0 = cx - dest_w / 2;
    y0 = bottom_y - dest_h + 1;
    if (clip_y > PX_H) clip_y = PX_H;
    for (dy = 0; dy < dest_h; dy++) {
        int y = y0 + dy, sy;
        const char *row;
        if (y < 0) continue;
        if (y >= clip_y) break;
        sy = dy * s->h / dest_h;
        row = s->rows[sy];
        for (dx = 0; dx < dest_w; dx++) {
            int x = x0 + dx;
            Color v;
            char ch;
            if (x < 0 || x >= PX_W) continue;
            ch = row[dx * sw / dest_w];
            if (ch == '.') continue;
            if (mono) { g_px[y][x] = a; continue; }
            if (ch == 'C') v = a;
            else if (ch == 'D') v = b;
            else if (ch == 'E') v = c;
            else if (hexval(ch) >= 0) v = (Color)hexval(ch);
            else continue;
            g_px[y][x] = v;
        }
    }
}

void gfx_sprite(const Sprite *s, int cx, int bottom_y, int dest_w, int clip_y,
                Color main_c, Color dark_c, Color trim_c)
{
    sprite_draw(s, cx, bottom_y, dest_w, clip_y, 0, main_c, dark_c, trim_c);
}

void gfx_sprite_mono(const Sprite *s, int cx, int bottom_y, int dest_w, int clip_y, Color c)
{
    sprite_draw(s, cx, bottom_y, dest_w, clip_y, 1, c, c, c);
}


/* ------------------------------------------------------------------ */
static const unsigned char FONT_DIG[10][7] = {
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
    {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}, {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E},
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},
};
static const unsigned char FONT_AZ[26][7] = {
    {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},
    {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C},
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
    {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, {0x11,0x11,0x11,0x1F,0x11,0x11,0x11},
    {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, {0x07,0x02,0x02,0x02,0x02,0x12,0x0C},
    {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
    {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, {0x11,0x11,0x19,0x15,0x13,0x11,0x11},
    {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},
    {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
    {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, {0x1F,0x04,0x04,0x04,0x04,0x04,0x04},
    {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x11,0x11,0x11,0x11,0x11,0x0A,0x04},
    {0x11,0x11,0x11,0x15,0x15,0x15,0x0A}, {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
    {0x11,0x11,0x11,0x0A,0x04,0x04,0x04}, {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F},
};

static const unsigned char *glyph(char ch)
{
    static const unsigned char bang[7]  = {0x04,0x04,0x04,0x04,0x04,0x00,0x04};
    static const unsigned char colon[7] = {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00};
    static const unsigned char dot[7]   = {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C};
    static const unsigned char dash[7]  = {0x00,0x00,0x00,0x1F,0x00,0x00,0x00};
    static const unsigned char slash[7] = {0x01,0x02,0x02,0x04,0x08,0x08,0x10};
    static const unsigned char blank[7] = {0};
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
    if (ch >= '0' && ch <= '9') return FONT_DIG[ch - '0'];
    if (ch >= 'A' && ch <= 'Z') return FONT_AZ[ch - 'A'];
    switch (ch) {
        case '!': return bang;
        case ':': return colon;
        case '.': return dot;
        case '-': return dash;
        case '/': return slash;
    }
    return blank;
}

int gfx_text_w(const char *s, int scale) { return gfx_text_w2(s, scale); }
int gfx_text_w2(const char *s, int sx)
{
    int n = (int)strlen(s);
    return n ? n * 6 * sx - sx : 0;
}

int gfx_text(int x, int y, const char *s, int scale, Color c, Color shadow)
{
    return gfx_text2(x, y, s, scale, scale, c, shadow);
}

int gfx_text2(int x, int y, const char *s, int sx, int sy, Color c, Color shadow)
{
    int x0 = x, pass;
    for (pass = shadow == PX_NONE ? 1 : 0; pass < 2; pass++) {
        const char *p;
        int cx = x;
        for (p = s; *p; p++, cx += 6 * sx) {
            const unsigned char *g = glyph(*p);
            int r, b, i, j;
            for (r = 0; r < 7; r++)
                for (b = 0; b < 5; b++)
                    if (g[r] & (0x10 >> b))
                        for (j = 0; j < sy; j++)
                            for (i = 0; i < sx; i++)
                                gfx_plot(cx + b * sx + i + (pass ? 0 : 1), y + r * sy + j + (pass ? 0 : 1), pass ? c : shadow);
        }
        if (pass) x0 = cx - x0 + x0;
    }
    return (int)strlen(s) * 6 * sx;
}

void gfx_text_center2(int y, const char *s, int sx, int sy, Color c, Color shadow)
{
    gfx_text2((PX_W - gfx_text_w2(s, sx)) / 2, y, s, sx, sy, c, shadow);
}

void gfx_text_center(int y, const char *s, int scale, Color c, Color shadow)
{
    gfx_text((PX_W - gfx_text_w(s, scale)) / 2, y, s, scale, c, shadow);
}
