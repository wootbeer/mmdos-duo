/* input_timer.c - Mega Man: keyboard, joystick, timer and PC speaker.
 * The keyboard and timer handlers are nearly those of Mega Man 3 (game/mm3/system.c): their work
 * on the keys and the speaker is shared (game/shared/keyboard.c, sound.c), the handlers keep their
 * own registers. The joystick is read differently, with one fixed 255-round loop.
 *
 * Plain C (docs/CONVERTING.md): the routines the screens call are plain functions (mm1_*) with
 * a wrapper each for register code (the main loop and the screens reach them by address). The
 * two interrupt handlers are reached through the interrupt vectors and stay exact routines.
 * DOS's vectors, the handlers, the ports: the machine's interface (GAME_MACHINE), registers in
 * both builds. The wrappers are the rig's (GAME_LIFT); the client calls the mm1_* functions. */
#define GAME_MACHINE                    /* the machine's interface: registers in both builds */
#include "input_timer.h"
#include "../shared/keyboard.h"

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

/* the keys (game/shared/keyboard.c): the same as Mega Man 3's, with the variables here */
static const ShKeys mm1_keys = { .input_loc = 0x1204, .scancode_loc = 0x1205, .slowdown_loc = 0x1206 };   /* input_bits, last_scancode, slowdown */

// @lift 1668 iret entry
/* keyboard interrupt (IRQ 1): the key to input_bits, the shift locks off, the keyboard
   acknowledged. Ctrl, Alt and Del go on to the BIOS's handler instead */
void keyboard_isr(void)
{
    uint16_t sax = ax, sbx = bx, sds = ds;
    if (sh_key(&mm1_keys, inb(KBD_DATA))) {
        ds = game_dseg;
        call_far(old_int9_seg, old_int9_off, 1);
        ax = sax; bx = sbx; ds = sds;
        return;
    }
    sh_key_done();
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

#if GAME_LIFT
// @lift 1708 near plain=mm1_keyboard_install
/* ds = code segment after (es:bx the old vector, dx the new) */
void keyboard_install(void)
{
    mm1_keyboard_install();
}
#endif /* GAME_LIFT */

/* give the keyboard interrupt back to the BIOS */
void mm1_keyboard_restore(void)
{
    dos_vector_set(9, old_int9_seg, old_int9_off);
}

#if GAME_LIFT
// @lift 172C near plain=mm1_keyboard_restore
/* ds:dx is left at the old vector */
void keyboard_restore(void)
{
    mm1_keyboard_restore();
}
#endif /* GAME_LIFT */

/* ---- the joystick ---- */

/* time the joystick one-shots: 255 rounds, each adding 1 to x while the x one-shot is still
   running and 1 to y while y is (once one ends it is not counted again). The loop is timed by
   the CPU, so the original's instructions are spent around each read of the port */
static Mm1Joy joystick_count(void)
{
    /* what goes to the port, and the first "read": al, the code segment's paragraph's low byte
       (0FAh here). Its bit 0 is x's: clear, x is never counted, and the original's joystick
       worked only where DOS loaded the game at a paragraph with both low bits set. The client
       takes it as such a load (the rig keeps the original's, which its checks compare) */
#if GAME_LIFT
    uint8_t port = (uint8_t)game_dseg;
#else
    uint8_t port = (uint8_t)(game_dseg | 3);
#endif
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

#if GAME_LIFT
/* the registers the count leaves: bx the counts, si the one-shots running, cx 0, dx the port,
   ax the last read (ah shifted) */
static void joystick_count_regs(const Mm1Joy *j)
{
    bl = j->x; bh = j->y;
    si = j->running;
    cx = 0; dx = JOY_PORT;
    ax = (uint16_t)((j->last >> 1) << 8 | j->last);
}
#endif /* GAME_LIFT */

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

#if GAME_LIFT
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
#endif /* GAME_LIFT */

/* the stick is centred now: remember its counts */
Mm1Joy mm1_joystick_center(void)
{
    Mm1Joy j = joystick_count();
    joy_center_x = j.x;
    joy_center_y = j.y;
    spend(5);                                       /* sti .. ret */
    return j;
}

#if GAME_LIFT
// @lift 17C8 near timed plain=mm1_joystick_center
/* ds kept; the registers and flags as the count leaves them */
void joystick_center(void)
{
    Mm1Joy j = mm1_joystick_center();
    joystick_count_regs(&j);
    set_cf(0); set_zf(bx == 0);
}
#endif /* GAME_LIFT */

/* ---- the timer and the speaker ---- */

/* MM1's sound effects (game/shared/sound.c): started with interrupts on, no count of ticks */
const ShSound mm1_sound = {
    .lists_loc = SOUND_LISTS, .last = SOUND_LAST, .on_loc = SOUND_ON, .ptr_loc = SOUND_PTR, .tick_div_loc = TICK_DIV,
};

// @lift 17F4 iret entry
/* timer interrupt (IRQ 0), 72.8 a second. Plays the current sound on the PC speaker, one
   divisor per tick, and every fourth tick goes on to the old handler */
void pit_isr(void)
{
    uint16_t sax = ax, sbx = bx;
    int bios = sh_sound_tick(&mm1_sound);
    ax = sax; bx = sbx;
    if (bios) {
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

#if GAME_LIFT
// @lift 183B near plain=mm1_pit_install
/* ds = code segment after (es:bx the old vector, dx the new) */
void pit_install(void)
{
    mm1_pit_install();
}
#endif /* GAME_LIFT */

/* speaker off, the timer back to 18.2 Hz and the old handler */
void mm1_pit_restore(void)
{
    set_if(0);
    outb(PORT_B, inb(PORT_B) & ~SPEAKER_ON);
    sh_sound_stop();
    outb(PIT_CTRL, PIT_CH0_SQUARE);
    outb(PIT_CH0, 0);
    outb(PIT_CH0, 0);
    dos_vector_set(8, old_int8_seg, old_int8_off);
    set_if(1);
}

#if GAME_LIFT
// @lift 1874 near plain=mm1_pit_restore
/* ds:dx is left at the old vector */
void pit_restore(void)
{
    mm1_pit_restore();
}
#endif /* GAME_LIFT */
