/* pc.h - the rest of the test rig's PC: keyboard, EGA, BIOS and DOS. Time, the timer and the
 * interrupt controller are the engine's clock (engine/clock.h). */
#ifndef PC_H
#define PC_H
#include <stdint.h>
#include "../engine/clock.h"

void pc_init(const char *gamedir);
int pc_load(const char *exe);                  /* returns 0 on success */
/* an EXEPACKed program (CS:IP at LINK's stub): unpack it in C as the stub would, registers, time
   and all, and stand at the program's entry. 1 done, 0 not packed, -1 corrupt (exepack.c) */
int pc_unpack(void);
int pc_exited(void);

void key_event(uint8_t scancode);               /* make or break code (break = make | 0x80) */
void pc_joystick(int x, int y, int b1, int b2);   /* PC joystick: x, y -1, 0 or 1; buttons 1 and 2 held */
void pc_render(uint8_t *rgb);                   /* 320x200 RGB of the current graphics screen */
void pc_text(char *out);                        /* text mode screen as lines */
int pc_video_mode(void);
void pc_attrs(void);
void pc_debug(void);
void pc_prof_init(void);                        /* RIG_PROF: sample where the time goes */
void pc_prof_dump(void);
extern uint16_t pc_load_seg;                    /* where the program was loaded */
void *pc_snap_new(void);
void pc_snap_take(void *m);
void pc_snap_put(const void *m);
int pc_snap_diff(const void *ref, uint16_t flag_mask, int max);
uint8_t *pc_mem(void);
#endif
