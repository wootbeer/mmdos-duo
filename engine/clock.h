/* clock.h - the engine's time (engine/clock.c): a virtual clock in place of the PC's timer (PIT),
 * interrupt controller (PIC) and the display's retrace. Time is the instructions charged
 * (eng_icount: the cost tables, game/<game>/costs.txt, through spend() and the routines' charges),
 * 5 million a second; the timer interrupt comes at the rate the game programs (72.8 Hz), keys are
 * delivered as the keyboard interrupt, a display frame ends every 1/60 s with the retrace in its
 * last 1.3 ms. Deterministic: the same input gives the same run. */
#ifndef ENG_CLOCK_H
#define ENG_CLOCK_H
#include <stdint.h>
#include "../game/resume.h"

#define US_PER_INS 0.2                  /* virtual time: 5 million instructions a second */
extern uint64_t eng_icount;             /* instructions charged so far */

double eng_clock_us(void);              /* machine time now, in microseconds */
uint64_t eng_clock_frame(void);
void eng_clock_report(char *out, int n);
/* a stop at the end of this frame's retrace, for the picture (engine.c's eng_picture) */
void eng_clock_on_picture(void (*fn)(void));
void eng_clock_picture_arm(void);   /* frames, instructions, interrupts, timer divisor */         /* display frames so far (60 a second of machine time) */
uint64_t eng_clock_irqs(void);          /* hardware interrupts taken so far */
/* called at the end of each display frame, wherever the game is (deep in its C, too) */
void eng_clock_on_frame(void (*fn)(void));
/* run the game until the next display frame starts; 0 once it has gone back to DOS */
int eng_clock_run_frame(void);
void eng_clock_run_us(double us);       /* run for this much machine time */
/* what is due now, as between two of the original's instructions: the timer tick, a key, the
   interrupt they raise, the end of a display frame */
void eng_clock_service(void);
void eng_clock_reset(void);             /* power on: the timer and controller as the BIOS leaves them */

/* called before each step of the run (the rig's routine dispatch, engine/lift.c): 1 = it ran
   something instead */
extern int (*eng_clock_step_hook)(void);
/* called at each step of eng_clock_run_frame that is not a halt (the rig's RIG_PROF sampling) */
extern void (*eng_clock_probe)(void);
/* the PC speaker changed: on = gate and data both on, div = PIT channel 2 divisor (1193182 Hz / div) */
extern void (*eng_clock_speaker)(double us, int on, uint16_t div);

/* the devices behind the clock's ports (engine/ports.c sends them here) */
uint8_t eng_pic_in(uint16_t port);              /* 20h, 21h */
void eng_pic_out(uint16_t port, uint8_t v);
uint8_t eng_pit_in(uint16_t port);              /* 40h-42h */
void eng_pit_out(uint16_t port, uint8_t v);     /* 40h-43h */
uint8_t eng_speaker_in(void);                   /* 61h */
void eng_speaker_out(uint8_t v);
uint8_t eng_retrace_status(void);               /* the display's status bits (3DAh): retrace, blanking */

/* what a snapshot holds of the clock besides the machine (engine/state.c) */
extern const GameVar eng_clock_vars[];
#endif
