/* input_timer.h - Mega Man: keyboard, joystick, timer and PC speaker (input_timer.c).
 * Variables are in the code segment (V8/V16). Names are ours. */
#ifndef MM1_INPUT_TIMER_H
#define MM1_INPUT_TIMER_H
#include "mm1.h"

/* input */
#define input_bits      V8(0x1204)      /* see INPUT_* (stage_play.h) */
#define last_scancode   V8(0x1205)      /* last byte from the keyboard port, make or break */
#define slowdown        V16(0x1206)     /* F1 lowers, F2 raises (0-64) */
#define SLOWDOWN_MAX    0x40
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
#define INPUT_JUMP_PAIR 0x50            /* J, joystick button 2 */
#define INPUT_FIRE_PAIR 0xA0            /* Space, joystick button 1 */

/* timer and sound */
#define SOUND_PTR       0x0260
#define sound_ptr       V16(0x0260)     /* next PC speaker divisor in the current sound (0 = silence) */
#define TICK_DIV        0x0262
#define tick_div        V16(TICK_DIV)   /* counts 4 timer ticks down to one BIOS tick */
#define SOUND_ON        0x114C          /* byte: the setup screen's choice */
#define SOUND_LISTS     0x0246          /* words: sound n's speaker divisors */
#define SOUND_LAST      12
#define old_int8_off    V16(0x13C4)
#define old_int8_seg    V16(0x13C6)

/* the hardware */
#define KBD_DATA        0x60            /* the keyboard's scancode */
#define PORT_B          0x61            /* 8255 port B: 80h acknowledges the keyboard, 3 the speaker */
#define SPEAKER_ON      0x03            /*   the timer's channel 2 to the speaker */
#define PIC_CMD         0x20            /* the interrupt controller */
#define PIC_EOI         0x20
#define PIT_CH0         0x40            /* the timer's channel 0 (the tick) */
#define PIT_CH2         0x42            /*             channel 2 (the speaker) */
#define PIT_CTRL        0x43
#define PIT_CH0_SQUARE  0x36            /*   channel 0, both bytes, square wave */
#define PIT_CH2_SQUARE  0xB6            /*   channel 2, the same */
#define TICK_FAST       0x4000          /* the timer's divisor in the game: 72.8 Hz, 4 BIOS ticks */
#define JOY_PORT        0x201           /* the game port: one-shots in bits 0-1, buttons in 4-5 */
#define JOY_BUTTON1     0x10            /*   0 while pressed */
#define JOY_BUTTON2     0x20
#define BIOS_KB_FLAGS   0x17            /* BIOS data (40h): shift states, the locks in the high nibble */
#define BIOS_KB_FLAGS2  0x18

/* ---- plain C (docs/CONVERTING.md) ---- */
void mm1_keyboard_install(void);
void mm1_keyboard_restore(void);
/* a reading of the joystick: the one-shots' counts, and what the wrappers leave */
typedef struct {
    uint8_t x, y;               /* the counts, 0-255 */
    uint16_t running;           /* the one-shots still running at the end (bit 0 x, bit 8 y) */
    uint8_t last;               /* the port as last read in the count */
    uint8_t buttons;            /* mm1_joystick_read: the port read for the buttons */
} Mm1Joy;
Mm1Joy mm1_joystick_read(void);         /* the stick and the buttons to input_bits */
Mm1Joy mm1_joystick_center(void);       /* the stick is centred: remember its counts */
void mm1_pit_install(void);
void mm1_pit_restore(void);

/* ---- the routines ---- */
void keyboard_isr(void);
void keyboard_install(void);
void keyboard_restore(void);
void joystick_poll(void);
void joystick_center(void);
void pit_isr(void);
void pit_install(void);
void pit_restore(void);
#endif
