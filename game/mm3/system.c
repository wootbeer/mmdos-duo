/* system.c - Mega Man 3: random numbers, keyboard, joystick, timer and PC speaker. */
#include "mm3.h"

// @lift 5F0A near
/* next random number in ax (dx kept) */
void rand_next(void)
{
    uint32_t p = (uint32_t)0xE51D * rand_seed;
    ax = (uint16_t)p + 0x3619;
    rand_seed = ax;
    /* flags are from the add */
    set_cf((uint16_t)p > 0xFFFF - 0x3619);
}

// @lift 5F1A iret
/* keyboard interrupt. Arrows, Space and J go to input_bits, F1/F2 change the slowdown.
   Ctrl, Alt and Del go on to the BIOS (so Ctrl+Alt+Del still works). */
void kb_isr(void)
{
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
            call_far(old_int9_seg, old_int9_off, 1);
            return;
        }
    }
    if (bits) {
        if (code & 0x80) input_bits &= ~bits;
        else if (!(input_bits & bits)) input_bits |= bits;
    }
    M8(0x40, 0x17); SET8(0x40, 0x17, M8(0x40, 0x17) & 0x0F);    /* no shift locks */
    SET8(0x40, 0x18, M8(0x40, 0x18) & 0x0F);
    uint8_t p = inb(0x61);                                      /* acknowledge the keyboard */
    outb(0x61, p | 0x80);
    outb(0x61, p);
    set_if(0);
    outb(0x20, 0x20);
}

// @lift 5FBA near
void kb_install(void)
{
    slowdown = 0;
    uint16_t sds = ds;
    ax = 0x3509; dos_int(0x21);
    old_int9_off = bx; old_int9_seg = es;
    ds = game_dseg; dx = 0x5F1A;
    ax = 0x2509; dos_int(0x21);
    ds = sds;
}

// @lift 5FE0 near
void kb_restore(void)
{
    uint16_t sds = ds;
    ax = old_int9_seg | old_int9_off;
    if (ax) {
        ds = old_int9_seg; dx = old_int9_off;
        ax = 0x2509; dos_int(0x21);
    }
    ds = sds;
}

// @lift 5FFD near timed
/* read the joystick four times; di = x, si = y (averaged). Each read times the
   one-shots on port 201h by counting loop rounds, so the time spent here is kept exact. */
void joy_read(void)
{
    joy_x_sum = 0; joy_y_sum = 0;
    dx = 0x201;
    spend(4);
    for (int k = 0; k < 4; k++) {
        cx = 0; di = 0; si = 0; al = 0;
        spend(6);                          /* push, xor x4, cli */
        spend(1); outb(0x201, al);
        do {
            spend(1); al = inb(0x201);
            spend(2); if (al & 1) { spend(1); di++; }
            spend(2); if (al & 2) { spend(1); si++; }
            spend(2); cx--;
        } while (cx && (al & 3));
        spend(5);                          /* sti, add x2, pop, loop */
        joy_x_sum += di; joy_y_sum += si;
    }
    cx = 0;                                /* the outer loop's count */
    di = joy_x_sum >> 2;
    si = joy_y_sum >> 2;
    spend(6);
}

// @lift 6046 near
/* joystick to input_bits, like the keyboard handler does for keys */
void joy_poll(void)
{
    joy_read();
    input_bits &= 0xF0;
    if (di <= joy_left_below) input_bits |= INPUT_LEFT;
    if (di >= joy_right_from) input_bits |= INPUT_RIGHT;
    if (si <= joy_up_below) input_bits |= INPUT_UP;
    if (si >= joy_down_from) input_bits |= INPUT_DOWN;
    spend(1); al = inb(dx);
    bl = INPUT_JUMP;
    if (al & 0x20) { bl = ~bl; input_bits &= bl; }
    else if (!(input_bits & bl)) input_bits |= bl;
    bl = INPUT_FIRE;
    if (al & 0x10) { bl = ~bl; input_bits &= bl; set_zf(input_bits == 0); }
    else { if (!(input_bits & bl)) input_bits |= bl; set_zf(0); }
}

// @lift 60AC near
/* the stick is centred now; set the dead zone to a quarter either side */
void joy_calibrate(void)
{
    joy_read();
    joy_left_below = di - (di >> 2);
    joy_right_from = di + (di >> 2);
    joy_up_below = si - (si >> 2);
    joy_down_from = si + (si >> 2);
    di >>= 2; si >>= 2;
}

// @lift 60D8 iret
/* timer interrupt, 72.8 a second. Plays the current sound on the PC speaker, one
   divisor per tick, and every fourth tick counts a game tick and goes on to the old handler. */
void timer_isr(void)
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
        al = 0xB6;
    }
    if (--tick_div == 0) {
        tick_div = 4;
        game_ticks++;
        ax = sax; bx = sbx;
        jmp_far(old_int8_seg, old_int8_off);
        return;
    }
    set_if(0);
    outb(0x20, 0x20);
    ax = sax; bx = sbx;
}

// @lift 6124 near
/* start the timer at 72.8 Hz (divisor 4000h) with our handler */
void timer_install(void)
{
    uint16_t sds = ds;
    sound_ptr = 0x10;
    tick_div = 4;
    ax = 0x3508; dos_int(0x21);
    old_int8_off = bx; old_int8_seg = es;
    set_if(0);
    outb(0x43, 0x36);
    outb(0x40, 0x00);
    outb(0x40, 0x40);
    ds = game_dseg; dx = 0x60D8;
    ax = 0x2508; dos_int(0x21);
    set_if(1);
    ds = sds;
}

// @lift 615F near
/* speaker off, timer back to 18.2 Hz and the old handler */
void timer_restore(void)
{
    uint16_t sds = ds;
    ax = old_int8_off | old_int8_seg;
    if (ax) {
        set_if(0);
        outb(0x61, inb(0x61) & 0xFC);
        outb(0x43, 0x36);
        outb(0x40, 0);
        outb(0x40, 0);
        ds = old_int8_seg; dx = old_int8_off;
        ax = 0x2508; dos_int(0x21);
        set_if(1);
    }
    ds = sds;
}
