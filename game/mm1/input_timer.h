/* input_timer.h - Mega Man: keyboard, joystick, timer and PC speaker (input_timer.c).
 * Variables are in the code segment (V8/V16). Names are ours. */
#ifndef MM1_INPUT_TIMER_H
#define MM1_INPUT_TIMER_H
#include "mm1.h"

/* input */
#define input_bits      V8(0x1204)      /* see INPUT_* */
#define last_scancode   V8(0x1205)      /* last byte from the keyboard port, make or break */
#define slowdown        V16(0x1206)     /* F1 lowers, F2 raises (0-64) */
#define old_int9_off    V16(0x13C0)
#define old_int9_seg    V16(0x13C2)
#define joy_center_x    V8(0x114A)      /* joystick counts with the stick centred */
#define joy_center_y    V8(0x114B)

/* input_bits: each button sets a pair, the low bit while held and the high bit as
   "pressed" for the game to clear when it has acted on it (as in Mega Man 3) */
#define INPUT_RIGHT     0x01
#define INPUT_LEFT      0x02
#define INPUT_DOWN      0x04
#define INPUT_UP        0x08
#define INPUT_JUMP      0x50            /* J, joystick button 2 */
#define INPUT_FIRE      0xA0            /* Space, joystick button 1 */

/* timer and sound */
#define sound_ptr       V16(0x0260)     /* next PC speaker divisor in the current sound (0 = silence) */
#define tick_div        V16(0x0262)     /* counts 4 timer ticks down to one BIOS tick */
#define old_int8_off    V16(0x13C4)
#define old_int8_seg    V16(0x13C6)

void keyboard_isr(void);
void keyboard_install(void);
void keyboard_restore(void);
void joystick_poll(void);
void joystick_center(void);
void pit_isr(void);
void pit_install(void);
void pit_restore(void);
#endif
