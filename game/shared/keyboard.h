/* keyboard.h - the keyboard interrupt's work, shared by both games (keyboard.c). Arrows, Space
 * and J set input_bits, F1/F2 change the slowdown, Ctrl, Alt and Del go to the BIOS. */
#ifndef SHARED_KEYBOARD_H
#define SHARED_KEYBOARD_H
#include "shared.h"

typedef struct {
    uint16_t input_loc;         /* byte: input_bits */
    uint16_t scancode_loc;      /* byte: the last byte from the keyboard */
    uint16_t slowdown_loc;      /* word: F1 lowers it, F2 raises it (0-40h) */
} ShKeys;

/* handles a scancode (bit 7: released). Returns 1 for Ctrl, Alt and Del, which go on to the BIOS
   handler so Ctrl+Alt+Del still works */
int sh_key(const ShKeys *k, uint8_t code);
/* ends the handler for other keys: clears the BIOS shift locks, acknowledges the keyboard,
   disables interrupts and sends EOI */
void sh_key_done(void);
#endif
