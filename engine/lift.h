/* lift.h - the engine's dispatch of the converted routines (engine/lift.c), for the test rig's
 * checker (rig/verify.c). The games' side is game/lift.h. */
#ifndef ENG_LIFT_H
#define ENG_LIFT_H
#include "../game/lift.h"

#define LIFT_MAX 4096                   /* routines in a table */
#define LIFT_SENTINEL 0xFFFF            /* the return address call_asm pushes: no game code uses it */

extern const Lifted **lift_by_lin;      /* the routine at each linear address (1 MB) */
extern const Lifted *lift_table;        /* the table lift_init was given */
extern int lift_ntable;
extern uint16_t lift_code_seg;          /* the game's code segment */
extern int lift_mode;                   /* 0 off, 1 C, 2 verify */
extern int lift_busy;                   /* the original runs for a check: no C, no interrupts */
extern int lift_verifying;              /* the C runs for a check: no nested checks, no interrupts */
extern uint64_t lift_vcharged;          /* what the C's charges came to while lift_verifying */

/* the rig's checker, called from lift_hook; NULL in the engine */
typedef struct LiftChecker {
    int (*probe)(void);                 /* at each step first; 1: the step is the original's */
    void (*original)(void);             /* an original instruction is about to run */
    int (*check)(const Lifted *l);      /* a converted routine is reached: 1 if it checked (and ran) it */
} LiftChecker;
extern const LiftChecker *lift_checker;

/* at each step of the machine (eng_clock_step_hook): 1 if a converted routine ran as C */
int lift_hook(void);
/* run l's C and do its return (unless it left by jmp_far) */
void lift_run_c(const Lifted *l);
#endif
