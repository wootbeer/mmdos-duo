/* input_timer.c - Mega Man: keyboard, joystick, timer and PC speaker.
 * The keyboard and timer handlers are nearly those of Mega Man 3 (game/mm3/system.c);
 * the joystick is read differently, with one fixed 255-round loop.
 *
 * Plain C (docs/CONVERTING.md): the routines the screens call are plain functions (mm1_*) with
 * a wrapper each for register code (the main loop and the screens reach them by address). The
 * two interrupt handlers are reached through the interrupt vectors and stay exact routines. */
#include "input_timer.h"

/* scancodes (make codes; a key's release adds 80h) */
enum {
    SC_CTRL = 0x1D, SC_J = 0x24, SC_ALT = 0x38, SC_SPACE = 0x39, SC_F1 = 0x3B, SC_F2 = 0x3C,
    SC_UP = 0x48, SC_LEFT = 0x4B, SC_RIGHT = 0x4D, SC_DOWN = 0x50, SC_DEL = 0x53,
};
#define SC_RELEASE      0x80

/* ---- DOS ---- */

/* the interrupt vector n (DOS 35h) */
static void dos_vector_get(uint8_t n, uint16_t *seg, uint16_t *off)
{
    ax = (uint16_t)(0x3500 | n);
    dos_int(0x21);
    *off = bx; *seg = es;
}

/* set the interrupt vector n (DOS 25h; ds:dx as the original leaves them) */
static void dos_vector_set(uint8_t n, uint16_t seg, uint16_t off)
{
    ds = seg; dx = off;
    ax = (uint16_t)(0x2500 | n);
    dos_int(0x21);
}

/* ---- the keyboard ---- */

/* a byte from the keyboard: the arrows, Space and J to input_bits, F1/F2 the slowdown.
   1 for Ctrl, Alt and Del, which the BIOS must see (so Ctrl+Alt+Del still works) */
static int key_event(uint8_t code)
{
    uint8_t bits = 0;
    last_scancode = code;
    switch (code & ~SC_RELEASE) {
    case SC_SPACE: bits = INPUT_FIRE_PAIR; break;
    case SC_J:     bits = INPUT_JUMP_PAIR; break;
    case SC_UP:    bits = INPUT_UP; break;
    case SC_DOWN:  bits = INPUT_DOWN; break;
    case SC_LEFT:  bits = INPUT_LEFT; break;
    case SC_RIGHT: bits = INPUT_RIGHT; break;
    case SC_F1:    if (slowdown != 0) slowdown--; break;
    case SC_F2:    if (slowdown < SLOWDOWN_MAX) slowdown++; break;
    case SC_CTRL: case SC_ALT: case SC_DEL: return 1;
    }
    if (bits) {
        if (code & SC_RELEASE) input_bits &= ~bits;
        else if (!(input_bits & bits)) input_bits |= bits;
    }
    return 0;
}

// @lift 1668 iret
/* keyboard interrupt (IRQ 1): the key to input_bits, the shift locks off, the keyboard
   acknowledged. Ctrl, Alt and Del go on to the BIOS's handler instead */
void keyboard_isr(void)
{
    uint16_t sax = ax, sbx = bx, sds = ds;
    if (key_event(inb(KBD_DATA))) {
        ds = game_dseg;
        call_far(old_int9_seg, old_int9_off, 1);
        ax = sax; bx = sbx; ds = sds;
        return;
    }
    SET8(0x40, BIOS_KB_FLAGS, M8(0x40, BIOS_KB_FLAGS) & 0x0F);     /* no shift locks */
    SET8(0x40, BIOS_KB_FLAGS2, M8(0x40, BIOS_KB_FLAGS2) & 0x0F);
    uint8_t p = inb(PORT_B);                                        /* acknowledge the keyboard */
    outb(PORT_B, p | 0x80);
    outb(PORT_B, p);
    set_if(0);
    outb(PIC_CMD, PIC_EOI);
    ax = sax; bx = sbx; ds = sds;
}

/* hook the keyboard interrupt; no slowdown */
void mm1_keyboard_install(void)
{
    uint16_t seg, off;
    dos_vector_get(9, &seg, &off);
    old_int9_off = off; old_int9_seg = seg;
    dos_vector_set(9, game_dseg, 0x1668);           /* keyboard_isr */
    slowdown = 0;
}

// @lift 1708 near plain=mm1_keyboard_install
/* ds = code segment after (es:bx the old vector, dx the new) */
void keyboard_install(void)
{
    mm1_keyboard_install();
}

/* give the keyboard interrupt back to the BIOS */
void mm1_keyboard_restore(void)
{
    dos_vector_set(9, old_int9_seg, old_int9_off);
}

// @lift 172C near plain=mm1_keyboard_restore
/* ds:dx is left at the old vector */
void keyboard_restore(void)
{
    mm1_keyboard_restore();
}

/* ---- the joystick ---- */

/* time the joystick one-shots: 255 rounds, each adding 1 to x while the x one-shot is still
   running and 1 to y while y is (once one ends it is not counted again). The loop is timed by
   the CPU, so the original's instructions are spent around each read of the port */
static Mm1Joy joystick_count(void)
{
    uint8_t port = (uint8_t)game_dseg;              /* what goes to the port, and the first "read" */
    uint16_t running = 0x101, counts = 0;
    set_if(0);
    spend(9); outb(JOY_PORT, port);                 /* push .. cli, out */
    spend(1);                                       /* jmp into the loop */
    for (int n = 0xFF;;) {
        running &= (uint16_t)((port >> 1) << 8 | port);
        counts += running;
        spend(5);                                   /* mov, shr, and, add, loop */
        if (--n == 0) break;
        spend(1); port = inb(JOY_PORT);
    }
    set_if(1);
    return (Mm1Joy){ .x = (uint8_t)counts, .y = (uint8_t)(counts >> 8), .running = running, .last = port };
}

/* the registers the count leaves: bx the counts, si the one-shots running, cx 0, dx the port,
   ax the last read (ah shifted) */
static void joystick_count_regs(const Mm1Joy *j)
{
    bl = j->x; bh = j->y;
    si = j->running;
    cx = 0; dx = JOY_PORT;
    ax = (uint16_t)((j->last >> 1) << 8 | j->last);
}

/* a button pair from the port (bit clear: pressed); 1 if nothing changed */
static int joystick_button(uint8_t port, uint8_t button, uint8_t pair)
{
    if (port & button) { input_bits &= ~pair; return 0; }
    if (!(input_bits & pair)) { input_bits |= pair; return 0; }
    return 1;
}

/* the stick to input_bits (32 counts either side of the centre are dead), the buttons as keys.
   (The time: the original's instructions, counted, here and in joystick_count) */
Mm1Joy mm1_joystick_read(void)
{
    Mm1Joy j = joystick_count();
    int n = 31;                                     /* sti .. ret without the ors */
    input_bits &= 0xF0;
    uint8_t lo = (uint8_t)(joy_center_x - 0x20), hi = (uint8_t)(lo + 0x40);
    if (j.x <= lo) { input_bits |= INPUT_LEFT; n++; }
    if (j.x >= hi) { input_bits |= INPUT_RIGHT; n++; }
    lo = (uint8_t)(joy_center_y - 0x20); hi = (uint8_t)(lo + 0x40);
    if (j.y <= lo) { input_bits |= INPUT_UP; n++; }
    if (j.y >= hi) { input_bits |= INPUT_DOWN; n++; }
    j.buttons = inb(JOY_PORT);
    n -= joystick_button(j.buttons, JOY_BUTTON2, INPUT_JUMP_PAIR);
    n -= joystick_button(j.buttons, JOY_BUTTON1, INPUT_FIRE_PAIR);
    spend(n);
    return j;
}

// @lift 173C near timed plain=mm1_joystick_read
/* ds kept; al = the buttons read, bl the fire pair's mask, the rest as the count leaves them,
   cf clear, zf: fire is up and no input is left */
void joystick_poll(void)
{
    Mm1Joy j = mm1_joystick_read();
    joystick_count_regs(&j);
    al = j.buttons;
    int up = (j.buttons & JOY_BUTTON1) != 0;
    bl = up ? (uint8_t)~INPUT_FIRE_PAIR : INPUT_FIRE_PAIR;
    set_cf(0); set_zf(up && input_bits == 0);
}

/* the stick is centred now: remember its counts */
Mm1Joy mm1_joystick_center(void)
{
    Mm1Joy j = joystick_count();
    joy_center_x = j.x;
    joy_center_y = j.y;
    spend(5);                                       /* sti .. ret */
    return j;
}

// @lift 17C8 near timed plain=mm1_joystick_center
/* ds kept; the registers and flags as the count leaves them */
void joystick_center(void)
{
    Mm1Joy j = mm1_joystick_center();
    joystick_count_regs(&j);
    set_cf(0); set_zf(bx == 0);
}

/* ---- the timer and the speaker ---- */

// @lift 17F4 iret
/* timer interrupt (IRQ 0), 72.8 a second. Plays the current sound on the PC speaker, one
   divisor per tick, and every fourth tick goes on to the old handler */
void pit_isr(void)
{
    uint16_t sax = ax, sbx = bx;
    uint16_t note = V16(sound_ptr);
    if (note == 0) {
        outb(PORT_B, inb(PORT_B) & ~SPEAKER_ON);
    } else {
        sound_ptr += 2;
        outb(PIT_CTRL, PIT_CH2_SQUARE);
        outb(PIT_CH2, note & 0xFF);
        outb(PIT_CH2, note >> 8);
    }
    ax = sax; bx = sbx;
    if (--tick_div == 0) {
        tick_div = 4;
        jmp_far(old_int8_seg, old_int8_off);
        return;
    }
    set_if(0);
    outb(PIC_CMD, PIC_EOI);
}

/* the timer at 72.8 Hz with our handler, in silence */
void mm1_pit_install(void)
{
    uint16_t seg, off;
    sound_ptr = 0;
    tick_div = 4;
    dos_vector_get(8, &seg, &off);
    old_int8_off = off; old_int8_seg = seg;
    set_if(0);
    outb(PIT_CTRL, PIT_CH0_SQUARE);
    outb(PIT_CH0, TICK_FAST & 0xFF);
    outb(PIT_CH0, TICK_FAST >> 8);
    dos_vector_set(8, game_dseg, 0x17F4);           /* pit_isr */
    set_if(1);
}

// @lift 183B near plain=mm1_pit_install
/* ds = code segment after (es:bx the old vector, dx the new) */
void pit_install(void)
{
    mm1_pit_install();
}

/* speaker off, the timer back to 18.2 Hz and the old handler */
void mm1_pit_restore(void)
{
    set_if(0);
    outb(PORT_B, inb(PORT_B) & ~SPEAKER_ON);
    outb(PIT_CTRL, PIT_CH0_SQUARE);
    outb(PIT_CH0, 0);
    outb(PIT_CH0, 0);
    dos_vector_set(8, old_int8_seg, old_int8_off);
    set_if(1);
}

// @lift 1874 near plain=mm1_pit_restore
/* ds:dx is left at the old vector */
void pit_restore(void)
{
    mm1_pit_restore();
}
