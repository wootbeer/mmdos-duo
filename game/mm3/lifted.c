/* lifted.c - Mega Man 3 routines that have a C version, by original address. */
#include "mm3.h"

const Lifted mm3_lifted[] = {
    { 0x5F0A, rand_next, "rand_next", RET_NEAR },
    { 0x5F1A, kb_isr, "kb_isr", RET_IRET },
    { 0x5FBA, kb_install, "kb_install", RET_NEAR },
    { 0x5FE0, kb_restore, "kb_restore", RET_NEAR },
    { 0x5FFD, joy_read, "joy_read", RET_NEAR },
    { 0x6046, joy_poll, "joy_poll", RET_NEAR },
    { 0x60AC, joy_calibrate, "joy_calibrate", RET_NEAR },
    { 0x60D8, timer_isr, "timer_isr", RET_IRET },
    { 0x6124, timer_install, "timer_install", RET_NEAR },
    { 0x615F, timer_restore, "timer_restore", RET_NEAR },
};
const int mm3_nlifted = sizeof mm3_lifted / sizeof mm3_lifted[0];
