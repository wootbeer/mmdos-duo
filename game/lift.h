/* lift.h - the table of converted routines (game/<game>/lifted.c, generated) */
#ifndef LIFT_H
#define LIFT_H
#include <stdint.h>
#include "resume.h"

/* a converted routine, and how it returns */
enum { RET_NEAR, RET_FAR, RET_IRET };
#define LIFT_NOCHECK 0x100           /* or'd into ret: run as C under -v, never compared (waits for keys) */
/* para: segment relative to the load segment, or LIFT_CODE for the game's code segment */
#define LIFT_CODE 0xFFFF
/* overlay: for code loaded from a data file (MM1's stage .BIN files), the file's name: the routine
   is used only while that overlay is loaded (see lift_overlay). NULL for the EXE's own code. */
/* pre, post: the original's instructions to charge in -c before the C runs and after it (the
   routine's own work before and after its first wait, see tools/gen_costs.py) */
typedef struct Lifted { uint16_t para, off; void (*fn)(void); const char *name; int ret; const char *overlay; int pre, post; } Lifted;

extern const Lifted mm1_lifted[], mm3_lifted[];
extern const int mm1_nlifted, mm3_nlifted;
/* the table in use (engine/lift.c), the code and data segments relative to the load segment;
   m: 0 off, 1 run the C, 2 check the C against the original (the rig's verify_init then) */
void lift_init(const Lifted *t, int n, uint16_t code_para, uint16_t data_para, int m);
#include <setjmp.h>
/* when the program exits to DOS from inside C, longjmp here (with 2) */
void lift_on_exit(jmp_buf *j);
/* the game has loaded this overlay (e.g. "SONIC"): its converted routines are used from now on */
void lift_overlay(const char *name);
const char *lift_overlay_now(void);     /* the overlay loaded now ("" none) */
/* what a snapshot holds of the dispatch (save states, engine/state.c): the overlay, a jump */
extern const GameVar lift_vars[];
/* run a converted routine found by its address, as the rig would: with its time (ovl_call) */
void lift_call(const Lifted *l);
/* the same with the routine's function given (the client's table has none: MM1's overlays keep
   their own) */
void lift_call_by(const Lifted *l, void (*fn)(void));
/* the routine at seg:off (NULL if none): its record, in either build; the function only where the
   build has its wrapper (the rig: all; the client: the entries) */
const Lifted *lift_at(uint16_t seg, uint16_t off);
uint16_t lift_code(void);               /* the game's code segment */
#endif
