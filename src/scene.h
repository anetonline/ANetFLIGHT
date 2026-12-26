/* ANetFLIGHT -- the HD view: the same scenes as view.c, drawn as a real
 * picture (one screen pixel at a time) instead of half blocks.  It goes to
 * SyncTERM as a JPEG XL (pic.h, term.h). */
#ifndef ANF_SCENE_H
#define ANF_SCENE_H

#include "sim.h"
#include "world.h"

/* The view is laid out on 640 x 272: 80 x 17 cells of 8 x 16.  The picture
 * can have any size (other cells, half size for a slow machine): it is the
 * same view, sampled in W x H places. */
#define SC_W 640
#define SC_H 272
#define SC_WMAX 720                   /* the largest picture: 9 x 16 cells */
#define SC_HMAX 272

/* The view into rgb (W x H x 3 bytes, sRGB). */
void scene_cockpit(uint8_t *rgb, int W, int H, const Sim *s, const Weather *w, double t);
/* From the side: the airplane is at view position (px, py), meters per
 * unit of the view in mpp; ax, ay: the unit vector left to right; the glide path to
 * `target` (may be NULL) is drawn when gp is set.  facing: 1 right, -1 left. */
void scene_side(uint8_t *rgb, int W, int H, const Sim *s, const Weather *w, const RunwayEnd *target, int gp,
                double px, double py, double mpp, double ax, double ay, int facing, double t);
/* a world point in the last cockpit view, in units of the view; 0 if behind */
int  scene_project(double x, double y, double z, double *px, double *py);

#endif
