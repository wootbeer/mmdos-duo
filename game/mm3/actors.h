/* actors.h - Mega Man 3: the CGA setup (cga_setup.c). (The objects of a stage, which this header
 * named for their register-era code, are Mm3Obj in object.h; the enemies' shared steps are in
 * enemy.h.) Names are ours; the address is where the original keeps it. */
#ifndef MM3_ACTORS_H
#define MM3_ACTORS_H
#include "object.h"

/* ---- routines of the other parts, called through call_asm ---- */
#define ASM_EXIT_TO_DOS    0xB044       /* text mode, error message, exit */

/* cga_setup.c */
void cga_setup(void);
#endif
