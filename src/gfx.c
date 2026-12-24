/* ANetFLIGHT -- pixel layer. See gfx.h. */
#include "gfx.h"
#include "term.h"
#include <string.h>
#include <stdlib.h>

uint8_t g_px[PX_H][PX_W];

void gfx_clear(uint8_t c) { memset(g_px, c, sizeof g_px); }

void gfx_plot(int x, int y, uint8_t c)
{
    if (x >= 0 && x < PX_W && y >= 0 && y < PX_H) g_px[y][x] = c;
}

void gfx_hline(int y, int x0, int x1, uint8_t c)
{
    if (y < 0 || y >= PX_H) return;
    if (x0 < 0) x0 = 0;
    if (x1 >= PX_W) x1 = PX_W - 1;
    if (x0 > x1) return;
    memset(&g_px[y][x0], c, (size_t)(x1 - x0 + 1));
}

void gfx_rect(int x, int y, int w, int h, uint8_t c)
{
    int j;
    for (j = 0; j < h; j++) gfx_hline(y + j, x, x + w - 1, c);
}

/* Two pixels per cell.  The background of a cell can only be one of the 8
 * dark colors, so a bright lower pixel goes in the foreground of a lower
 * half block instead.  When both are bright the cell can show only one of
 * them: it becomes a full block of whichever pixel is the thin feature (the
 * one unlike its neighbour outside the cell), so an edge moves half a pixel
 * rather than a third colour appearing that isn't in the picture. */
void gfx_resolve(int first_row)
{
    int x, r;
    for (r = 0; r < PX_H / 2; r++) {
        for (x = 0; x < PX_W; x++) {
            uint8_t t = g_px[r * 2][x], b = g_px[r * 2 + 1][x];
            if (t == b) {
                if (t < 8) scr_putc(x + 1, first_row + r, ' ', ATTR(GRAY, t));
                else       scr_putc(x + 1, first_row + r, 0xDB, ATTR(t, BLACK));
            } else if (b < 8) {
                scr_putc(x + 1, first_row + r, 0xDF, ATTR(t, b));
            } else if (t < 8) {
                scr_putc(x + 1, first_row + r, 0xDC, ATTR(b, t));
            } else {
                uint8_t above = r > 0 ? g_px[r * 2 - 1][x] : t;
                uint8_t below = r * 2 + 2 < PX_H ? g_px[r * 2 + 2][x] : b;
                uint8_t keep = (t != above && b == below) ? t : (b != below && t == above) ? b : t;
                scr_putc(x + 1, first_row + r, 0xDB, ATTR(keep, BLACK));
            }
        }
    }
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
                        int mono, uint8_t a, uint8_t b, uint8_t c)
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
            int x = x0 + dx, v;
            char ch;
            if (x < 0 || x >= PX_W) continue;
            ch = row[dx * sw / dest_w];
            if (ch == '.') continue;
            if (mono) { g_px[y][x] = a; continue; }
            if (ch == 'C') v = a;
            else if (ch == 'D') v = b;
            else if (ch == 'E') v = c;
            else v = hexval(ch);
            if (v >= 0) g_px[y][x] = (uint8_t)v;
        }
    }
}

void gfx_sprite(const Sprite *s, int cx, int bottom_y, int dest_w, int clip_y,
                uint8_t main_c, uint8_t dark_c, uint8_t trim_c)
{
    sprite_draw(s, cx, bottom_y, dest_w, clip_y, 0, main_c, dark_c, trim_c);
}

void gfx_sprite_mono(const Sprite *s, int cx, int bottom_y, int dest_w, int clip_y, uint8_t c)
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

int gfx_text(int x, int y, const char *s, int scale, uint8_t c, uint8_t shadow)
{
    return gfx_text2(x, y, s, scale, scale, c, shadow);
}

int gfx_text2(int x, int y, const char *s, int sx, int sy, uint8_t c, uint8_t shadow)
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

void gfx_text_center2(int y, const char *s, int sx, int sy, uint8_t c, uint8_t shadow)
{
    gfx_text2((PX_W - gfx_text_w2(s, sx)) / 2, y, s, sx, sy, c, shadow);
}

void gfx_text_center(int y, const char *s, int scale, uint8_t c, uint8_t shadow)
{
    gfx_text((PX_W - gfx_text_w(s, scale)) / 2, y, s, scale, c, shadow);
}
