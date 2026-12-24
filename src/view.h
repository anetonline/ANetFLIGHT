/* ANetFLIGHT -- the two views, drawn into the pixel buffer (gfx.h). */
#ifndef ANF_VIEW_H
#define ANF_VIEW_H

#include "sim.h"
#include "world.h"

/* out of the windscreen; hud adds the flight-path marker */
void view_cockpit(const Sim *s, const Weather *w, int hud, double t);
/* from the side, along the target runway's line; target may be NULL */
void view_side(const Sim *s, const Weather *w, const RunwayEnd *target, double t);
/* a still frame for the title screen: on final approach to Harbor Point */
void view_title(double t);

#endif
