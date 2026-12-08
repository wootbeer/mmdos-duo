/* ports.h - the PC's I/O ports (engine/ports.c): each port to the model behind it (the clock's
 * timer, interrupt controller and speaker gate, the keyboard, the joystick, the video cards), and
 * the input devices: the keyboard's port and the joystick's. */
#ifndef ENG_PORTS_H
#define ENG_PORTS_H
#include <stdint.h>

void eng_ports_init(void);              /* power on: the joystick centred, no buttons */
uint8_t eng_port_in(uint16_t port);
void eng_port_out(uint16_t port, uint8_t v);

/* input: a key (PC scancode, set 1; break = make | 80h), delivered as the keyboard interrupt by
   the clock; the PC joystick: x, y -1, 0 or 1, buttons 1 and 2 held */
void eng_input_key(uint8_t scancode);
void eng_input_joystick(int x, int y, int b1, int b2);
/* the joystick's travel for the game (GameModule's joy_mid, joy_reach), the stick centred */
void eng_ports_joystick_range(int mid, int reach);
#endif
