/* ports.c - the PC's I/O ports (ports.h): each to the model behind it, the clock's (timer,
 * interrupt controller, speaker gate, retrace), the video cards' (engine/display), the keyboard's
 * and the joystick's. Moved from the test rig's PC; the rig links it too. */
#include "ports.h"
#include "machine.h"
#include "clock.h"
#include "dos.h"
#include "display/display.h"

#define M eng_m

void eng_ports_init(void)
{
    M.joy_buttons = 0xF0; M.joy_x = M.joy_y = 40;
}

uint8_t eng_port_in(uint16_t p)
{
    switch (p) {
    case 0x20: case 0x21: return eng_pic_in(p);
    case 0x40: case 0x41: case 0x42: return eng_pit_in(p);
    case 0x60: return M.port60;
    case 0x61: return eng_speaker_in();
    case 0x201: { uint64_t d = eng_icount - M.joy_fired; return M.joy_buttons | (d < (uint64_t)M.joy_x * 4 ? 1 : 0) | (d < (uint64_t)M.joy_y * 4 ? 2 : 0); }
    case 0x3C1: case 0x3C5: case 0x3CF: case 0x3D5: case 0x3DA: case 0x3BA: return eng_display_in(p);
    }
    return 0xFF;
}

void eng_port_out(uint16_t p, uint8_t v)
{
    switch (p) {
    case 0x20: case 0x21: eng_pic_out(p, v); return;
    case 0x40: case 0x41: case 0x42: case 0x43: eng_pit_out(p, v); return;
    case 0x61: eng_speaker_out(v); return;
    case 0x201: M.joy_fired = eng_icount; return;
    case 0x3C0: case 0x3C4: case 0x3C5: case 0x3CE: case 0x3CF: case 0x3D4: case 0x3D5: eng_display_out(p, v); return;
    }
}

/* ---------------- input ---------------- */
/* a key: queued, the clock delivers it to port 60h with the keyboard interrupt */
void eng_input_key(uint8_t sc)
{
    if (M.kq_n < 64) M.kq[M.kq_n++] = sc;
}

/* the joystick: its axes time out after the one-shot at port 201h fires */
static int joy_mid = 40, joy_reach = 30;

void eng_ports_joystick_range(int mid, int reach)
{
    joy_mid = mid; joy_reach = reach;
    M.joy_x = M.joy_y = mid;
}

void eng_input_joystick(int x, int y, int b1, int b2)
{
    M.joy_x = joy_mid + x * joy_reach; M.joy_y = joy_mid + y * joy_reach;
    M.joy_buttons = 0xC0 | (b1 ? 0 : 0x10) | (b2 ? 0 : 0x20);
}
