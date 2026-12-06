/* verify.h - the rig's checks of the converted routines (rig/verify.c), on the engine's dispatch
 * (engine/lift.h). */
#ifndef VERIFY_H
#define VERIFY_H
#include "../game/lift.h"

/* after lift_init: -vf compares all arithmetic flags (strict_flags), lim checks per routine
   (0: 100); the RIG_* environment's tools on */
void verify_init(int strict_flags, int lim);
/* at the end: the checks, coverage, measures */
void verify_report(const Lifted *t, int n);
/* measuring the original's time (RIG_MEASURE): probe() is called when the code enters the overlay
   segment (para, relative to the load segment), to call lift_overlay for what is loaded there */
void verify_measure_overlays(uint16_t para, void (*probe)(void));
#endif
