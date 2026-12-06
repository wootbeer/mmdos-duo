/* clock.c - the engine's time over the emulated PC (clock.h) */
#include "clock.h"
#include "../rig/pc.h"

double eng_clock_us(void) { return pc_time_us(); }
uint64_t eng_clock_frame(void) { return pc_frame(); }
void eng_clock_on_frame(void (*fn)(void)) { pc_on_frame = fn; }
int eng_clock_run_frame(void) { return pc_run_frame(); }
