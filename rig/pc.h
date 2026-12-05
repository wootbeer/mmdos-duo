/* pc.h - the rest of the test rig's PC: timer, keyboard, EGA, BIOS and DOS. */
#ifndef PC_H
#define PC_H
#include <stdint.h>

#define US_PER_INS 0.2          /* virtual time: 5 million instructions a second */

void pc_init(const char *gamedir);
int pc_load(const char *exe);                  /* returns 0 on success */
/* an EXEPACKed program (CS:IP at LINK's stub): unpack it in C as the stub would, registers, time
   and all, and stand at the program's entry. 1 done, 0 not packed, -1 corrupt (exepack.c) */
int pc_unpack(void);
void pc_run_us(double us);                      /* run for this much virtual time */
int pc_run_frame(void);                         /* run until the next frame starts; 0 once the program has exited */
/* called at the end of every frame (60 a second of machine time), wherever the program is, even
   deep inside converted C: the host shows the frame and gives input here */
extern void (*pc_on_frame)(void);
uint64_t pc_irqs_taken(void);                   /* hardware interrupts taken so far */
int pc_exited(void);
double pc_time_us(void);
uint64_t pc_frame(void);

void key_event(uint8_t scancode);
void pc_joystick(int x, int y, int b1, int b2);   /* PC joystick: x, y -1, 0 or 1; buttons 1 and 2 held */               /* make or break code (break = make | 0x80) */
void pc_render(uint8_t *rgb);                   /* 320x200 RGB of the current graphics screen */
void pc_text(char *out);                        /* text mode screen as lines */
int pc_video_mode(void);
void pc_attrs(void);
void pc_debug(void);
void pc_prof_dump(void);
void pc_step(void);                             /* one instruction: the BIOS ROM's in C, else the interpreter's */
void pc_service(void);                          /* timer and keyboard interrupts due now */
extern int (*pc_hook)(void);                    /* called before each instruction; 1 = it ran something instead */
/* the PC speaker changed: on = gate and data both on, div = PIT channel 2 divisor (1193182 Hz / div) */
extern void (*pc_speaker)(double us, int on, uint16_t div);
extern uint16_t pc_load_seg;                    /* where the program was loaded */
void *pc_snap_new(void);
void pc_snap_take(void *m);
void pc_snap_put(const void *m);
int pc_snap_diff(const void *ref, uint16_t flag_mask, int max);
uint8_t *pc_mem(void);
#endif
