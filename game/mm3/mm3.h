/* mm3.h - Mega Man 3's variables, at their addresses in MM3.EXE's one segment, and its routines.
 * Names are ours. The address is where the original keeps it. */
#ifndef MM3_H
#define MM3_H
#include "../x86.h"
#include "../shared/sound.h"

/* input */
#define last_scancode   V8(0x538F)      /* last byte from the keyboard port, make or break */
#define input_bits      V8(0x538E)      /* see INPUT_* */
#define slowdown        V16(0x5390)     /* F1 lowers, F2 raises (0-64) */
#define old_int9_off    V16(0x5934)
#define old_int9_seg    V16(0x5936)
#define joystick_on     V8(0x505B)      /* setup screen choice */
#define SOUND_ON        0x505A
#define sound_on        V8(SOUND_ON)
#define joy_x_sum       V16(0x505C)     /* four joystick reads added up */
#define joy_y_sum       V16(0x505E)
#define joy_left_below  V16(0x5060)     /* calibration: x at or below is left */
#define joy_right_from  V16(0x5062)
#define joy_up_below    V16(0x5064)
#define joy_down_from   V16(0x5066)

/* input_bits: each button sets a pair, the low bit while held and the high bit as
   "pressed" for the game to clear when it has acted on it */
#define INPUT_RIGHT     0x01
#define INPUT_LEFT      0x02
#define INPUT_DOWN      0x04
#define INPUT_UP        0x08
#define INPUT_JUMP      0x50            /* J, joystick button 2 */
#define INPUT_FIRE      0xA0            /* Space, joystick button 1 */

/* timer and sound */
#define SOUND_PTR       0x0270
#define sound_ptr       V16(SOUND_PTR)  /* next PC speaker divisor in the current sound */
#define TICK_DIV        0x0272
#define tick_div        V16(TICK_DIV)   /* counts 4 timer ticks down to one game tick */
#define GAME_TICKS      0x0274
#define game_ticks      V16(GAME_TICKS) /* game ticks (18.2 a second) */
#define SOUND_LISTS     0x0256          /* words: sound n's speaker divisors */
/* the sound effects (the shared code, game/shared/sound.c; defined in system.c) */
extern const ShSound mm3_sound;
#define old_int8_off    V16(0x5938)
#define old_int8_seg    V16(0x593A)

#define rand_seed       V16(0x5987)

void rand_next(void);
void kb_isr(void);
void kb_install(void);
void kb_restore(void);
void joy_read(void);
void joy_poll(void);
void joy_calibrate(void);
void timer_isr(void);
void timer_install(void);
void timer_restore(void);
#endif
