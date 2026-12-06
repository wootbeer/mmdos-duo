/* clock.h - the engine's time (engine/clock.c): virtual time and display frames. Phase 1: a thin
 * interface over today's emulated PC (rig/pc.c), whose time comes from the instructions charged
 * (the cost tables), with the timer at 72.8 Hz and retraces at 60 Hz. Phase 3 puts a virtual
 * clock in its place (docs/ENGINE.md). */
#ifndef ENG_CLOCK_H
#define ENG_CLOCK_H
#include <stdint.h>

double eng_clock_us(void);              /* machine time now, in microseconds */
uint64_t eng_clock_frame(void);         /* display frames so far (60 a second of machine time) */
/* called at the end of each display frame, wherever the game is (deep in its C, too) */
void eng_clock_on_frame(void (*fn)(void));
/* run the game until the next display frame starts; 0 once it has gone back to DOS */
int eng_clock_run_frame(void);
#endif
