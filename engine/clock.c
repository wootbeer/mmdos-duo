/* clock.c - the virtual clock (clock.h): time, the timer (PIT) and interrupt controller (PIC), the
 * speaker's gate, the retrace, and the service that runs between two of the original's
 * instructions (the timer tick, a key, the interrupt, the display frame's end). Ported from the
 * test rig's PC line for line: the pacing is the reference's. */
#include "clock.h"
#include "machine.h"
#include <string.h>
#include <stdio.h>

#define M eng_m

uint64_t eng_icount;
double eng_clock_us(void) { return eng_icount * US_PER_INS; }
static double now_us(void) { return eng_icount * US_PER_INS; }
uint64_t eng_clock_frame(void) { return M.frame_no; }

/* ---------------- PIC, PIT ---------------- */
static double pit_period_us(int ch) { return (M.pit_div[ch] ? M.pit_div[ch] : 65536) * 1e6 / 1193182.0; }

static void irq(int n) { M.pic_irr |= 1 << n; }
static uint64_t irqs_taken;
uint64_t eng_clock_irqs(void) { return irqs_taken; }
const GameVar eng_clock_vars[] = { { &irqs_taken, sizeof irqs_taken }, { 0, 0 } };
static void (*on_frame)(void);
void eng_clock_on_frame(void (*fn)(void)) { on_frame = fn; }

static void check_irqs(void)
{
    if (!(cpu.flags & F_IF)) return;
    for (int n = 0; n < 8; n++) {
        if (M.pic_isr & ((2 << n) - 1)) return;     /* same or higher priority in service */
        if ((M.pic_irr & ~M.pic_mask) & (1 << n)) {
            M.pic_irr &= ~(1 << n);
            M.pic_isr |= 1 << n;
            cpu_interrupt(8 + n);
            irqs_taken++;
            return;
        }
    }
}

uint8_t eng_pic_in(uint16_t p) { return p == 0x20 ? M.pic_isr : M.pic_mask; }
void eng_pic_out(uint16_t p, uint8_t v)
{
    if (p == 0x20) { if (v == 0x20) { for (int n = 0; n < 8; n++) if (M.pic_isr & (1 << n)) { M.pic_isr &= ~(1 << n); break; } } return; }
    M.pic_mask = v;
}

uint8_t eng_pit_in(uint16_t p)
{
    int ch = p - 0x40;
    uint16_t v = M.pit_latch[ch];
    if (ch == 0 && !M.pit_rstate[ch]) {
        double per = pit_period_us(0), left = M.pit0_next - now_us();
        if (left < 0) left = 0;
        v = (uint16_t)(left / per * (M.pit_div[0] ? M.pit_div[0] : 65536));
        M.pit_latch[0] = v;
    }
    uint8_t r = M.pit_rstate[ch] ? v >> 8 : v;
    M.pit_rstate[ch] ^= 1;
    return r;
}

void (*eng_clock_speaker)(double us, int on, uint16_t div);
static void speaker_changed(void)
{
    if (eng_clock_speaker) eng_clock_speaker(now_us(), (M.port61 & 3) == 3, M.pit_div[2]);
}

void eng_pit_out(uint16_t p, uint8_t v)
{
    if (p == 0x43) {
        int ch = v >> 6;
        if (ch == 3) return;
        if (((v >> 4) & 3) == 0) { M.pit_latch[ch] = 0; M.pit_rstate[ch] = 0; return; }
        M.pit_lohi[ch] = (v >> 4) & 3; M.pit_mode[ch] = (v >> 1) & 7; M.pit_wstate[ch] = 0; M.pit_rstate[ch] = 0;
        return;
    }
    int ch = p - 0x40;
    if (M.pit_lohi[ch] == 3) {
        if (!M.pit_wstate[ch]) M.pit_div[ch] = (M.pit_div[ch] & 0xFF00) | v;
        else M.pit_div[ch] = (M.pit_div[ch] & 0xFF) | v << 8;
        M.pit_wstate[ch] ^= 1;
    } else if (M.pit_lohi[ch] == 1) M.pit_div[ch] = v;
    else M.pit_div[ch] = v << 8;
    if (ch == 0) M.pit0_next = now_us() + pit_period_us(0);
    if (ch == 2) speaker_changed();
}

uint8_t eng_speaker_in(void) { return M.port61; }
void eng_speaker_out(uint8_t v) { M.port61 = v; speaker_changed(); }

/* ---------------- the retrace ---------------- */
/* vertical retrace: 60 Hz frames, retrace in the last 1.3 ms */
#define FRAME_US (1e6 / 60.0)
#define RETRACE_US 1300.0

static int in_retrace(void) { double t = now_us(); double f = t - (uint64_t)(t / FRAME_US) * FRAME_US; return f >= FRAME_US - RETRACE_US; }

uint8_t eng_retrace_status(void)
{
    double t = now_us(), f = t - (uint64_t)(t / FRAME_US) * FRAME_US;
    int line = (int)(f / FRAME_US * 262);
    int disp = ((int)(f * 10) % 635) > 510;     /* rough horizontal blanking */
    return (in_retrace() ? 8 : 0) | (in_retrace() || disp ? 1 : 0) | (line & 0);
}

/* ---------------- running ---------------- */
static double picture_due;
static int picture_armed;

/* power on: the clock starts again at 0, so a second game run in the same process paces like
   the first (left running, every instruction was past the frame's end: a frame per instruction) */
void eng_clock_reset(void)
{
    eng_icount = 0;
    irqs_taken = 0;
    picture_armed = 0;
    M.next_frame_us = FRAME_US - RETRACE_US;
    M.pic_mask = 0xB8;                /* timer, keyboard on */
    M.pit0_next = pit_period_us(0);
}

/* the picture: a stop at the end of the retrace, once asked for (eng_clock_picture_arm). The
   EGA takes the start address at the retrace's start and the pixel panning as it is set, so
   the games set the panning in the retrace (MM1 at its start): the picture is the one of the
   retrace's end. Only a stop: nothing of the machine changes */
static void (*on_picture)(void);
void eng_clock_on_picture(void (*fn)(void)) { on_picture = fn; }
void eng_clock_picture_arm(void)
{
    picture_due = M.next_frame_us - FRAME_US + RETRACE_US;
    picture_armed = 1;
}

void eng_clock_service(void)
{
    double t = now_us();
    if (t >= M.pit0_next) { irq(0); M.pit0_next += pit_period_us(0); if (M.pit0_next < t) M.pit0_next = t + pit_period_us(0); }
    if (M.kq_n && !(M.pic_irr & 2) && !(M.pic_isr & 2)) {
        M.port60 = M.kq[0]; memmove(M.kq, M.kq + 1, --M.kq_n); irq(1);
    }
    check_irqs();
    /* a frame ends: the host shows it and gives the next frame's input, wherever the game is */
    if (t >= M.next_frame_us) {
        M.next_frame_us += FRAME_US;
        M.frame_no++;
        if (on_frame) on_frame();
    }
    if (picture_armed && t >= picture_due) {
        picture_armed = 0;
        if (on_picture) on_picture();
    }
}

int (*eng_clock_step_hook)(void);
void (*eng_clock_probe)(void);

void eng_clock_run_us(double us)
{
    double end = now_us() + us;
    while (now_us() < end && !M.exited) {
        if (cpu.halted) { eng_icount += 8; eng_clock_service(); continue; }
        if (eng_clock_step_hook && eng_clock_step_hook()) { eng_clock_service(); continue; }
        eng_step();
        eng_clock_service();
    }
}

int eng_clock_run_frame(void)
{
    uint64_t f0 = M.frame_no;
    while (M.frame_no == f0 && !M.exited) {
        if (cpu.halted) { eng_icount += 8; eng_clock_service(); continue; }
        if (eng_clock_probe) eng_clock_probe();
        if (eng_clock_step_hook && eng_clock_step_hook()) { eng_clock_service(); continue; }
        eng_step();
        eng_clock_service();
    }
    return !M.exited;
}

/* the clock's state in a line (the client's --timing): display frames, instructions, timer
   interrupts taken, the timer's divisor and its mask */
void eng_clock_report(char *out, int n)
{
    snprintf(out, n, "frame %llu icount %llu irqs %llu pit0 %u mask %02X",
             (unsigned long long)M.frame_no, (unsigned long long)eng_icount,
             (unsigned long long)irqs_taken, (unsigned)M.pit_div[0], (unsigned)M.pic_mask);
}
