/* ANetFLIGHT -- pixel layer.
 *
 * The view is an 80x34 pixel buffer: every text cell holds two
 * pixels, drawn with the CP437 half blocks (0xDF upper, 0xDC lower).
 * gfx_resolve() turns the pixels into cells in term.c's back buffer, so
 * only the cells that changed go out over the wire. */
#ifndef ANF_GFX_H
#define ANF_GFX_H

#include <stdint.h>
#include "term.h"

#define PX_W 80
#define PX_H 34
#define PX_NONE 0xFF                 /* transparent in sprites */

/* Any Color (term.h): the 16 DOS colors, xterm 256 colors, or RGB.  In 16
 * colors everything is shown as the nearest DOS color. */
extern Color g_px[PX_H][PX_W];

void gfx_clear(Color c);
void gfx_hline(int y, int x0, int x1, Color c);      /* inclusive, clipped */
void gfx_rect(int x, int y, int w, int h, Color c);
void gfx_plot(int x, int y, Color c);
/* cells for pixel rows 0..PX_H-1 go to text rows first_row.., then this
 * frame's HD sprites are pasted over them */
void gfx_resolve(int first_row);
void gfx_resolve_rows(int first_row, int px_rows);   /* only the top px_rows (even) */

/* HD (SyncTERM pixel sprites from the sheet, hd.h): gfx_hd_add() queues
 * sprite `id` with its frame's top left at view pixel (X, Y) in screen
 * pixels (8 x 16 per cell, so 8 x 8 per half-block pixel), `zoom` times,
 * mirrored if `flip`; gfx_resolve() pastes the queue and empties it.
 * Sprites are drawn in the order queued, over everything in the view. */
void gfx_set_hd(int on);
/* The whole view as a picture (scene.h) behind the sprites: gfx_scene_on()
 * says the terminal can; gfx_picture() hands this frame's to the next
 * gfx_resolve(), which then ignores the pixel buffer. */
void gfx_set_scene(int on);
int  gfx_scene_on(void);
void gfx_picture(const uint8_t *jxl, size_t size, int zoom);
int  gfx_hd(void);
void gfx_hd_add(int id, int X, int Y, int zoom, int flip);
/* Outside the view (the panel, menus): straight to the screen, at screen
 * pixel (X, Y), after the text under it is drawn.  _slice pastes the part
 * of a sprite at (ox, oy) in its frame, w x h; _needle the needle family
 * starting at `first` pointing `deg` clockwise from 12 o'clock, in the
 * gauge whose top left is (X, Y). */
void gfx_hd_screen(int id, int X, int Y, int zoom, int flip);
void gfx_hd_slice(int id, int X, int Y, int ox, int oy, int w, int h, int flip);
void gfx_hd_needle(int first, int X, int Y, double deg);

/* Sprites: rows of characters, '.' transparent, '0'-'9' 'a'-'f' a DOS
 * color, 'C' / 'D' / 'E' the three recolorable shades (main, dark, trim). */
typedef struct {
    int w, h;
    const char *const *rows;
} Sprite;

/* Draw `s` scaled to dest_w pixels wide (height keeps the aspect),
 * centered on cx with its bottom row on bottom_y.  Rows at or below
 * clip_y are not drawn (they are hidden behind nearer road). */
void gfx_sprite(const Sprite *s, int cx, int bottom_y, int dest_w, int clip_y,
                Color main_c, Color dark_c, Color trim_c);
/* the same, with every opaque pixel in one color (ghost car, fog) */
void gfx_sprite_mono(const Sprite *s, int cx, int bottom_y, int dest_w, int clip_y, Color c);

/* 5x7 pixel font (A-Z 0-9 and a few signs), scaled by `scale`.  Returns
 * the width drawn.  gfx_text_w() measures without drawing. */
int  gfx_text(int x, int y, const char *s, int scale, Color c, Color shadow);
int  gfx_text_w(const char *s, int scale);
void gfx_text_center(int y, const char *s, int scale, Color c, Color shadow);
/* separate horizontal / vertical scale (pixels are square, cells are 1x2) */
int  gfx_text2(int x, int y, const char *s, int sx, int sy, Color c, Color shadow);
int  gfx_text_w2(const char *s, int sx);
void gfx_text_center2(int y, const char *s, int sx, int sy, Color c, Color shadow);

#endif
