/* input_timer.c - Mega Man: keyboard, joystick, timer and PC speaker.
 * The keyboard and timer handlers are nearly those of Mega Man 3 (game/mm3/system.c);
 * the joystick is read differently, with one fixed 255-round loop. */
#include "input_timer.h"

// @lift 1668 iret
/* keyboard interrupt. Arrows, Space and J go to input_bits, F1/F2 change the slowdown.
   Ctrl, Alt and Del go on to the BIOS (so Ctrl+Alt+Del still works). */
void keyboard_isr(void)
{
    uint16_t sax = ax, sbx = bx, sds = ds;
    uint8_t code = inb(0x60), key = code & 0x7F, bits;
    last_scancode = code;
    switch (key) {
    case 0x39: bits = INPUT_FIRE; break;
    case 0x24: bits = INPUT_JUMP; break;
    case 0x48: bits = INPUT_UP; break;
    case 0x50: bits = INPUT_DOWN; break;
    case 0x4B: bits = INPUT_LEFT; break;
    case 0x4D: bits = INPUT_RIGHT; break;
    default:
        bits = 0;
        if (key == 0x3B && slowdown != 0) slowdown--;
        if (key == 0x3C && slowdown < 0x40) slowdown++;
        if (key == 0x1D || key == 0x38 || key == 0x53) {
            ds = game_dseg;
            call_far(old_int9_seg, old_int9_off, 1);
            ax = sax; bx = sbx; ds = sds;
            return;
        }
    }
    if (bits) {
        if (code & 0x80) input_bits &= ~bits;
        else if (!(input_bits & bits)) input_bits |= bits;
    }
    SET8(0x40, 0x17, M8(0x40, 0x17) & 0x0F);                    /* no shift locks */
    SET8(0x40, 0x18, M8(0x40, 0x18) & 0x0F);
    uint8_t p = inb(0x61);                                      /* acknowledge the keyboard */
    outb(0x61, p | 0x80);
    outb(0x61, p);
    set_if(0);
    outb(0x20, 0x20);
    ax = sax; bx = sbx; ds = sds;
}

// @lift 1708 near
/* hook the keyboard interrupt (ds = code segment after) */
void keyboard_install(void)
{
    ax = 0x3509; dos_int(0x21);
    old_int9_off = bx; old_int9_seg = es;
    ds = game_dseg; dx = 0x1668;
    ax = 0x2509; dos_int(0x21);
    slowdown = 0;
}

// @lift 172C near
/* give the keyboard interrupt back to the BIOS (ds is left at its segment) */
void keyboard_restore(void)
{
    ds = old_int9_seg; dx = old_int9_off;
    ax = 0x2509; dos_int(0x21);
}

/* time the joystick one-shots: 255 rounds, each adding 1 to bl while the x one-shot is still
   running and 1 to bh while y is (once one ends it is not counted again). The loop is timed by
   the CPU, so the instructions are counted. Leaves bx = counts, si = still-running bits,
   cx = 0, dx = 201h, ax = last port read (ah = al >> 1), and the flags of the last add. */
static void joystick_count(void)
{
    ds = game_dseg;
    ax = game_dseg;                      /* al goes to the port, and is the first "read" */
    dx = 0x201; cx = 0xFF; bx = 0; si = 0x101;
    set_if(0);
    spend(9); outb(dx, al);              /* push .. cli, out */
    spend(1);                            /* jmp into the loop */
    uint32_t sum;
    for (;;) {
        ah = al >> 1;
        si &= ax;
        sum = (uint32_t)bx + si;
        bx = sum;
        spend(5);                        /* mov, shr, and, add, loop */
        if (--cx == 0) break;
        spend(1); al = inb(dx);
    }
    set_cf(sum > 0xFFFF);
    set_zf(bx == 0);
    set_if(1);
}

// @lift 173C near timed
/* joystick to input_bits: 32 counts either side of the centre are dead, buttons as keys.
   (The time: the original's instructions, counted, here and in joystick_count) */
void joystick_poll(void)
{
    uint16_t sds = ds;
    joystick_count();
    int n = 31;                                     /* sti .. ret without the ors */
    input_bits &= 0xF0;
    uint8_t lo = joy_center_x - 0x20, hi = lo + 0x40;
    if (bl <= lo) { input_bits |= INPUT_LEFT; n++; }
    if (bl >= hi) { input_bits |= INPUT_RIGHT; n++; }
    lo = joy_center_y - 0x20; hi = lo + 0x40;
    if (bh <= lo) { input_bits |= INPUT_UP; n++; }
    if (bh >= hi) { input_bits |= INPUT_DOWN; n++; }
    al = inb(dx);
    bl = INPUT_JUMP;
    if (al & 0x20) { bl = ~bl; input_bits &= bl; }
    else if (!(input_bits & bl)) input_bits |= bl;
    else n--;
    bl = INPUT_FIRE;
    set_cf(0);
    if (al & 0x10) { bl = ~bl; input_bits &= bl; set_zf(input_bits == 0); }
    else { if (!(input_bits & bl)) input_bits |= bl; else n--; set_zf(0); }
    ds = sds;
    spend(n);
}

// @lift 17C8 near timed
/* the stick is centred now: remember its counts */
void joystick_center(void)
{
    uint16_t sds = ds;
    joystick_count();
    joy_center_x = bl;
    joy_center_y = bh;
    ds = sds;
    spend(5);                                       /* sti .. ret */
}

// @lift 17F4 iret
/* timer interrupt, 72.8 a second. Plays the current sound on the PC speaker, one
   divisor per tick, and every fourth tick goes on to the old handler. */
void pit_isr(void)
{
    uint16_t sax = ax, sbx = bx;
    uint16_t note = V16(sound_ptr);
    if (note == 0) {
        outb(0x61, inb(0x61) & 0xFC);              /* speaker off */
    } else {
        sound_ptr += 2;
        outb(0x43, 0xB6);
        outb(0x42, note & 0xFF);
        outb(0x42, note >> 8);
    }
    ax = sax; bx = sbx;
    if (--tick_div == 0) {
        tick_div = 4;
        jmp_far(old_int8_seg, old_int8_off);
        return;
    }
    set_if(0);
    outb(0x20, 0x20);
}

// @lift 183B near
/* run the timer at 72.8 Hz (divisor 4000h) with our handler, in silence (ds = code segment after) */
void pit_install(void)
{
    sound_ptr = 0;
    tick_div = 4;
    ax = 0x3508; dos_int(0x21);
    old_int8_off = bx; old_int8_seg = es;
    set_if(0);
    outb(0x43, 0x36);
    outb(0x40, 0x00);
    outb(0x40, 0x40);
    ds = game_dseg; dx = 0x17F4;
    ax = 0x2508; dos_int(0x21);
    set_if(1);
}

// @lift 1874 near
/* speaker off, timer back to 18.2 Hz and the old handler (ds is left at its segment) */
void pit_restore(void)
{
    set_if(0);
    outb(0x61, inb(0x61) & 0xFC);
    outb(0x43, 0x36);
    outb(0x40, 0);
    outb(0x40, 0);
    ds = old_int8_seg; dx = old_int8_off;
    ax = 0x2508; dos_int(0x21);
    set_if(1);
}
