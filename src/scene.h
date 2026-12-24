/* ANetFLIGHT -- the HD view: the same scenes as view.c, drawn as a real
 * picture (one screen pixel at a time) instead of half blocks.  It goes to
 * SyncTERM as a JPEG XL (pic.h, term.h). */
#ifndef ANF_SCENE_H
#define ANF_SCENE_H

#include "sim.h"
#include "world.h"

#define SC_W 640                      /* the view at full size: 80 x 17 cells of 8 x 16 */
#define SC_H 272

/* The view into rgb (SC_W/div x SC_H/div x 3 bytes, sRGB); div 1 or 2. */
void scene_cockpit(uint8_t *rgb, int div, const Sim *s, const Weather *w, double t);
/* From the side: the airplane is at view pixel (px, py), meters per view
 * pixel in mpp; ax, ay: the unit vector left to right; the glide path to
 * `target` (may be NULL) is drawn when gp is set.  facing: 1 right, -1 left. */
void scene_side(uint8_t *rgb, int div, const Sim *s, const Weather *w, const RunwayEnd *target, int gp,
                double px, double py, double mpp, double ax, double ay, int facing, double t);
/* a world point in the last cockpit view, in full-size pixels; 0 if behind */
int  scene_project(double x, double y, double z, double *px, double *py);

#endif
