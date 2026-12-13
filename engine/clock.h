/* clock.h - the engine's virtual clock (clock.c), in place of the PC's timer, interrupt controller
 * and retrace. Time is the instructions charged (game/<game>/costs.txt), 5 million a second. A
 * display frame is 1/60 s with the retrace in its last 1.3 ms. The same input gives the same run. */
#ifndef ENG_CLOCK_H
#define ENG_CLOCK_H
#include <stdint.h>
#include "../game/resume.h"

#define US_PER_INS 0.2                  /* virtual time: 5 million instructions a second */
extern uint64_t eng_icount;             /* instructions charged so far */

double eng_clock_us(void);              /* machine time now, in microseconds */
uint64_t eng_clock_frame(void);         /* display frames so far */
void eng_clock_report(char *out, int n);    /* frames, instructions, interrupts, timer divisor */
/* stop at the end of this frame's retrace, for the picture (eng_picture) */
void eng_clock_on_picture(void (*fn)(void));
void eng_clock_picture_arm(void);
uint64_t eng_clock_irqs(void);          /* hardware interrupts taken so far */
/* called at the end of each display frame, wherever the game is */
void eng_clock_on_frame(void (*fn)(void));
/* run until the next display frame starts; 0 once the game has gone back to DOS */
int eng_clock_run_frame(void);
/* what is due between two instructions: the timer tick, a key, their interrupt, the frame's end */
void eng_clock_service(void);
void eng_clock_reset(void);             /* power on: the timer and controller as the BIOS leaves them */

/* called before each step (the rig's routine dispatch, engine/lift.c); 1 if it ran something */
extern int (*eng_clock_step_hook)(void);
/* called at each step of eng_clock_run_frame that is not a halt (the rig's RIG_PROF sampling) */
extern void (*eng_clock_probe)(void);
/* the PC speaker changed: on = gate and data both on, div = PIT channel 2 divisor */
extern void (*eng_clock_speaker)(double us, int on, uint16_t div);

/* the devices behind the clock's ports (engine/ports.c) */
uint8_t eng_pic_in(uint16_t port);              /* 20h, 21h */
void eng_pic_out(uint16_t port, uint8_t v);
uint8_t eng_pit_in(uint16_t port);              /* 40h-42h */
void eng_pit_out(uint16_t port, uint8_t v);     /* 40h-43h */
uint8_t eng_speaker_in(void);                   /* 61h */
void eng_speaker_out(uint8_t v);
uint8_t eng_retrace_status(void);               /* status port 3DAh: retrace, blanking */

/* the clock's state outside the machine, for snapshots */
extern const GameVar eng_clock_vars[];
#endif
