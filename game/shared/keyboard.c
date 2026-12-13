/* keyboard.c - the keyboard interrupt's work: MM1's keyboard_isr (input_timer.c) and MM3's
 * kb_isr (system.c). */
#include "keyboard.h"

#if !GAME_LIFT
int game_god_mode;                      /* shared.h: set by the client */

/* God mode and pits (shared.h): the frames in a row the player has fallen through deadly tiles */
#define GOD_PIT_FRAMES 3
static int god_pit_frames;

void god_pit_frame(int falling_deadly)
{
    god_pit_frames = falling_deadly ? god_pit_frames + 1 : 0;
}

int god_spared(void)
{
    return GOD_MODE && god_pit_frames < GOD_PIT_FRAMES;
}
#endif

#define PORT_B          0x61            /* 8255 port B: 80h acknowledges the keyboard */
#define PIC_CMD         0x20
#define PIC_EOI         0x20
#define BIOS_SEG        0x40
#define BIOS_KB_FLAGS   0x17            /* and 18h: the shift states, the locks in the high nibble */
#define SLOWDOWN_MAX    0x40
#define SC_RELEASE      0x80
enum {
    SC_CTRL = 0x1D, SC_J = 0x24, SC_ALT = 0x38, SC_SPACE = 0x39, SC_F1 = 0x3B, SC_F2 = 0x3C,
    SC_UP = 0x48, SC_LEFT = 0x4B, SC_RIGHT = 0x4D, SC_DOWN = 0x50, SC_DEL = 0x53,
};
/* input_bits (the same in both): a pair for each button, the low bit held, the high pressed */
enum { IN_RIGHT = 0x01, IN_LEFT = 0x02, IN_DOWN = 0x04, IN_UP = 0x08, IN_JUMP = 0x50, IN_FIRE = 0xA0 };

int sh_key(const ShKeys *k, uint8_t code)
{
    uint8_t bits = 0;
    V8(k->scancode_loc) = code;
    switch (code & ~SC_RELEASE) {
    case SC_SPACE: bits = IN_FIRE; break;
    case SC_J:     bits = IN_JUMP; break;
    case SC_UP:    bits = IN_UP; break;
    case SC_DOWN:  bits = IN_DOWN; break;
    case SC_LEFT:  bits = IN_LEFT; break;
    case SC_RIGHT: bits = IN_RIGHT; break;
    case SC_F1:    if (V16(k->slowdown_loc) != 0) V16(k->slowdown_loc)--; break;
    case SC_F2:    if (V16(k->slowdown_loc) < SLOWDOWN_MAX) V16(k->slowdown_loc)++; break;
    case SC_CTRL: case SC_ALT: case SC_DEL: return 1;
    }
    if (bits) {
        if (code & SC_RELEASE) V8(k->input_loc) &= (uint8_t)~bits;
        else if (!(V8(k->input_loc) & bits)) V8(k->input_loc) |= bits;
    }
    return 0;
}

void sh_key_done(void)
{
    SET8(BIOS_SEG, BIOS_KB_FLAGS, M8(BIOS_SEG, BIOS_KB_FLAGS) & 0x0F);                 /* no shift locks */
    SET8(BIOS_SEG, BIOS_KB_FLAGS + 1, M8(BIOS_SEG, BIOS_KB_FLAGS + 1) & 0x0F);
    uint8_t p = inb(PORT_B);                                                            /* acknowledge */
    outb(PORT_B, p | 0x80);
    outb(PORT_B, p);
    set_if(0);
    outb(PIC_CMD, PIC_EOI);
}
