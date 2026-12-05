/* lift.h - the table of converted routines (game/<game>/lifted.c, generated) */
#ifndef LIFT_H
#define LIFT_H
#include <stdint.h>

/* a converted routine, and how it returns */
enum { RET_NEAR, RET_FAR, RET_IRET };
#define LIFT_NOCHECK 0x100           /* or'd into ret: run as C under -v, never compared (waits for keys) */
/* para: segment relative to the load segment, or LIFT_CODE for the game's code segment */
#define LIFT_CODE 0xFFFF
/* overlay: for code loaded from a data file (MM1's stage .BIN files), the file's name: the routine
   is used only while that overlay is loaded (see lift_overlay). NULL for the EXE's own code. */
typedef struct { uint16_t para, off; void (*fn)(void); const char *name; int ret; const char *overlay; } Lifted;

extern const Lifted mm1_lifted[], mm3_lifted[];
extern const int mm1_nlifted, mm3_nlifted;
/* m: 0 off, 1 run the C, 2 check the C against the original */
void lift_init(const Lifted *t, int n, uint16_t code_para, uint16_t data_para, int m, int strict_flags, int lim);
void lift_report(const Lifted *t, int n);
#include <setjmp.h>
/* when the program exits to DOS from inside C, longjmp here (with 2) */
void lift_on_exit(jmp_buf *j);
/* the game has loaded this overlay (e.g. "SONIC"): its converted routines are used from now on */
void lift_overlay(const char *name);
#endif
