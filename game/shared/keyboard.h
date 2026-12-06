/* keyboard.h - the keyboard interrupt's work, the same in both games (keyboard.c): the arrows,
 * Space and J to input_bits (a pair of bits each, held and pressed), F1/F2 the slowdown, and
 * Ctrl, Alt and Del left to the BIOS. Only where the variables are differs (a ShKeys per game);
 * each game's handler keeps its own registers and chaining. */
#ifndef SHARED_KEYBOARD_H
#define SHARED_KEYBOARD_H
#include "shared.h"

typedef struct {
    uint16_t input_loc;         /* byte: input_bits */
    uint16_t scancode_loc;      /* byte: the last byte from the keyboard */
    uint16_t slowdown_loc;      /* word: F1 lowers it, F2 raises it (0-40h) */
} ShKeys;

/* a byte from the keyboard (a key pressed, or let go with bit 7). 1 for Ctrl, Alt and Del,
   which go on to the BIOS's handler (so Ctrl+Alt+Del still works) */
int sh_key(const ShKeys *k, uint8_t code);
/* the rest of the handler for the others: the BIOS's shift locks off, the keyboard acknowledged,
   interrupts off and the interrupt controller told it is done */
void sh_key_done(void);
#endif
