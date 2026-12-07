/* system.c - Mega Man 3: random numbers, keyboard, joystick, timer and PC speaker
 * (5F0A-618F).
 *
 * The keyboard and timer handlers are reached through the interrupt vectors, so they stay
 * exact routines (registers kept, the original's order of port accesses, chaining to the
 * old handler); the work they do on the game's variables is in plain functions, the same as
 * Mega Man 1's (game/shared/keyboard.c, sound.c). The joystick
 * read is timed (the one-shots on port 201h are measured by counting loop rounds), so its
 * spend() calls stay where the original's instructions were. */
#define GAME_MACHINE                    /* the machine's interface: registers in both builds */
#include "main_loop.h"
#include "../shared/keyboard.h"

/* ---- random numbers ---- */

#define RAND_MUL        0xE51Du         /* (unsigned: the product wraps, as the 8086's mul keeps its low word) */
#define RAND_ADD        0x3619

/* the next random number */
uint16_t sys_rand_step(void)
{
    rand_seed = (uint16_t)((uint16_t)(RAND_MUL * rand_seed) + RAND_ADD);
    return rand_seed;
}

#if GAME_LIFT
// @lift 5F0A near plain=sys_rand_step
/* ax = the next random number (dx kept); the flags of the add */
void rand_next(void)
{
    uint16_t low = (uint16_t)(RAND_MUL * rand_seed);
    ax = sys_rand_step();
    set_cf(low > 0xFFFF - RAND_ADD);
    set_zf(ax == 0);
}
#endif /* GAME_LIFT */

/* ---- the keyboard ---- */

#define KB_PORT         0x60
#define KB_CTRL_PORT    0x61            /* the speaker's bits too */
#define PIC_PORT        0x20
#define PIC_EOI         0x20

/* the keys (game/shared/keyboard.c): the same as Mega Man 1's, with the variables here */
static const ShKeys mm3_keys = { .input_loc = 0x538E, .scancode_loc = 0x538F, .slowdown_loc = 0x5390 };   /* input_bits, last_scancode, slowdown */

/* a byte from the keyboard (a key pressed, or let go with bit 7): last_scancode, the held and
   pressed input_bits, F1/F2 the slowdown. 1 for Ctrl, Alt and Del, which go on to the BIOS
   (so Ctrl+Alt+Del still works) */
static int sys_key(uint8_t code)
{
    return sh_key(&mm3_keys, code);
}

// @lift 5F1A iret entry plain=sys_key
/* the keyboard interrupt (int 9): registers kept */
void kb_isr(void)
{
    if (sys_key(inb(KB_PORT))) {
        call_far(old_int9_seg, old_int9_off, 1);
        return;
    }
    sh_key_done();
}

#define KB_ISR          0x5F1A
#define TIMER_ISR       0x60D8

/* set interrupt vector n to seg:off (int 21h function 25h) */
static void sys_set_vector(uint8_t n, uint16_t seg, uint16_t off)
{
    ds = seg; dx = off;
    ax = (uint16_t)(0x2500 | n);
    dos_int(0x21);
}

// @lift 5FBA near machine
/* take the keyboard interrupt (the old vector kept); no slowdown */
void kb_install(void)
{
    slowdown = 0;
    uint16_t sds = ds;
    ax = 0x3509; dos_int(0x21);
    old_int9_off = bx; old_int9_seg = es;
    sys_set_vector(9, game_dseg, KB_ISR);
    ds = sds;
}

// @lift 5FE0 near machine
/* the old keyboard vector back, if it was taken */
void kb_restore(void)
{
    uint16_t sds = ds;
    ax = old_int9_seg | old_int9_off;
    if (ax) sys_set_vector(9, old_int9_seg, old_int9_off);
    ds = sds;
}

/* ---- the joystick ---- */

#define JOY_PORT        0x201
#define JOY_BUTTON1     0x10            /* low while pressed: fire */
#define JOY_BUTTON2     0x20            /* jump */

/* the stick's position (x, y, averaged over four reads), and the port's last byte */
typedef struct { uint16_t x, y; uint8_t last; } SysStick;

/* read the stick four times. Each read times the one-shots on port 201h by counting loop
   rounds (up to 64K), so the time spent here is kept exact */
static SysStick sys_stick(void)
{
    uint8_t v = 0;
    joy_x_sum = 0; joy_y_sum = 0;
    spend(4);
    for (int k = 0; k < 4; k++) {
        uint16_t n = 0, x = 0, y = 0;
        v = 0;
        spend(6);                          /* push, xor x4, cli */
        spend(1); outb(JOY_PORT, v);
        do {
            spend(1); v = inb(JOY_PORT);
            spend(2); if (v & 1) { spend(1); x++; }
            spend(2); if (v & 2) { spend(1); y++; }
            spend(2); n--;
        } while (n && (v & 3));
        spend(5);                          /* sti, add x2, pop, loop */
        joy_x_sum += x; joy_y_sum += y;
    }
    spend(6);
    return (SysStick){ (uint16_t)(joy_x_sum >> 2), (uint16_t)(joy_y_sum >> 2), v };
}

#if GAME_LIFT
/* the registers joy_read leaves */
static void sys_stick_regs(SysStick s)
{
    dx = JOY_PORT;
    cx = 0;                                /* the outer loop's count */
    al = s.last;
    di = s.x;
    si = s.y;
}

// @lift 5FFD near timed plain=sys_stick
/* di = x, si = y (averaged); dx = the port */
void joy_read(void)
{
    sys_stick_regs(sys_stick());
}
#endif /* GAME_LIFT */

/* a button's pair of input_bits from the port (low: pressed) */
static void sys_button(uint8_t port, uint8_t line, uint8_t bits)
{
    if (port & line) input_bits &= (uint8_t)~bits;
    else if (!(input_bits & bits)) input_bits |= bits;
}

/* the stick and its buttons to input_bits, as the keyboard handler does for keys: the
   arrows outside the dead zone, the buttons held and pressed. Returns the stick and the
   buttons' byte */
static SysStick sys_joy_input(void)
{
    SysStick s = sys_stick();
    input_bits &= 0xF0;
    if (s.x <= joy_left_below) input_bits |= INPUT_LEFT;
    if (s.x >= joy_right_from) input_bits |= INPUT_RIGHT;
    if (s.y <= joy_up_below) input_bits |= INPUT_UP;
    if (s.y >= joy_down_from) input_bits |= INPUT_DOWN;
    spend(1); s.last = inb(JOY_PORT);
    sys_button(s.last, JOY_BUTTON2, INPUT_JUMP);
    sys_button(s.last, JOY_BUTTON1, INPUT_FIRE);
    return s;
}

/* the same, for the client's call (joy_poll's work) */
void sys_joy_poll(void) { sys_joy_input(); }

#if GAME_LIFT
// @lift 6046 near plain=sys_joy_input
/* the joystick to input_bits. al = the buttons' byte, bl the fire bits (inverted if let go),
   zf from the last change of input_bits */
void joy_poll(void)
{
    SysStick s = sys_joy_input();
    sys_stick_regs(s);
    if (s.last & JOY_BUTTON1) { bl = (uint8_t)~INPUT_FIRE; set_zf(input_bits == 0); }
    else { bl = INPUT_FIRE; set_zf(0); }
    set_cf(0);
}
#endif /* GAME_LIFT */

/* the stick is centred now: the dead zone a quarter either side */
static SysStick sys_joy_centre(void)
{
    SysStick s = sys_stick();
    joy_left_below = s.x - (s.x >> 2);
    joy_right_from = s.x + (s.x >> 2);
    joy_up_below = s.y - (s.y >> 2);
    joy_down_from = s.y + (s.y >> 2);
    return s;
}

/* the same, for the client's call (joy_calibrate's work) */
void sys_joy_calibrate(void) { sys_joy_centre(); }

#if GAME_LIFT
// @lift 60AC near plain=sys_joy_centre
/* di, si = a quarter of the stick's x, y */
void joy_calibrate(void)
{
    SysStick s = sys_joy_centre();
    sys_stick_regs(s);
    di = s.x >> 2;
    si = s.y >> 2;
}
#endif /* GAME_LIFT */

/* ---- the timer and the PC speaker ---- */

#define PIT_CH0         0x40
#define PIT_MODE        0x43
#define PIT_CH0_SQUARE  0x36
#define SPEAKER_BITS    0x03            /* port 61h: the speaker driven by channel 2 */
#define TICKS_PER_GAME_TICK 4           /* 72.8 Hz, 4 to the BIOS's 18.2 */

/* MM3's sound effects (game/shared/sound.c): started with interrupts off, game ticks counted */
const ShSound mm3_sound = {
    .lists_loc = SOUND_LISTS, .last = SOUND_LAST, .on_loc = SOUND_ON, .ptr_loc = SOUND_PTR, .tick_div_loc = TICK_DIV,
    .ticks_loc = GAME_TICKS, .cli = 1,
};

/* a tick of the timer: the speaker's next divisor (or off at the sound's end); 1 every
   fourth tick, which counts a game tick and goes on to the old handler */
static int sys_tick(void)
{
    return sh_sound_tick(&mm3_sound);
}

// @lift 60D8 iret entry plain=sys_tick
/* the timer interrupt (int 8), 72.8 a second: registers kept */
void timer_isr(void)
{
    if (sys_tick()) {
        jmp_far(old_int8_seg, old_int8_off);
        return;
    }
    set_if(0);
    outb(PIC_PORT, PIC_EOI);
}

// @lift 6124 near machine
/* start the timer at 72.8 Hz (divisor 4000h) with our handler, the old vector kept */
void timer_install(void)
{
    uint16_t sds = ds;
    sound_ptr = 0x10;
    tick_div = TICKS_PER_GAME_TICK;
    ax = 0x3508; dos_int(0x21);
    old_int8_off = bx; old_int8_seg = es;
    set_if(0);
    outb(PIT_MODE, PIT_CH0_SQUARE);
    outb(PIT_CH0, 0x00);
    outb(PIT_CH0, 0x40);
    sys_set_vector(8, game_dseg, TIMER_ISR);
    set_if(1);
    ds = sds;
}

// @lift 615F near machine
/* the speaker off, the timer back to 18.2 Hz and the old handler */
void timer_restore(void)
{
    uint16_t sds = ds;
    ax = old_int8_off | old_int8_seg;
    if (ax) {
        set_if(0);
        outb(KB_CTRL_PORT, inb(KB_CTRL_PORT) & (uint8_t)~SPEAKER_BITS);
        sh_sound_stop();
        outb(PIT_MODE, PIT_CH0_SQUARE);
        outb(PIT_CH0, 0);
        outb(PIT_CH0, 0);
        sys_set_vector(8, old_int8_seg, old_int8_off);
        set_if(1);
    }
    ds = sds;
}
