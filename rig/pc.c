/* pc.c - the PC's devices for now (P3.b): keyboard and joystick ports, the video cards (EGA, CGA,
 * Tandy, text) and the video BIOS. Moving to engine/display and engine/ports (P3.c). */
#include "../engine/display/display.h"
#include "../engine/dos.h"
#include "../engine/ports.h"
#include "../engine/cpu.h"
#include "../engine/clock.h"
#include "../engine/machine.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


#define S eng_m
#define mem S.mem
#define exited S.exited
#define pic_mask S.pic_mask
#define pic_isr S.pic_isr
#define pic_irr S.pic_irr
#define pit_div S.pit_div
#define pit_latch S.pit_latch
#define pit_lohi S.pit_lohi
#define pit_mode S.pit_mode
#define pit_wstate S.pit_wstate
#define pit_rstate S.pit_rstate
#define pit0_next S.pit0_next
#define port61 S.port61
#define kq S.kq
#define kq_n S.kq_n
#define port60 S.port60
#define bios_keys S.bios_keys
#define bk_n S.bk_n
#define shift_state S.shift_state
#define plane S.plane
#define latch S.latch
#define seq_idx S.seq_idx
#define seq S.seq
#define gc_idx S.gc_idx
#define gc S.gc
#define crtc_idx S.crtc_idx
#define crtc S.crtc
#define attr_idx S.attr_idx
#define attr S.attr
#define attr_ff S.attr_ff
#define vmode S.vmode
#define frame_no S.frame_no
#define joy_buttons S.joy_buttons
#define joy_fired S.joy_fired
#define joy_x S.joy_x
#define joy_y S.joy_y
#define blocks S.blocks
#define nblocks S.nblocks
#define cursor_x S.cursor_x
#define cursor_y S.cursor_y
#define psp_seg S.psp_seg
#define next_frame_us S.next_frame_us


static double now_us(void) { return eng_clock_us(); }

/* ---------------- keyboard ---------------- */

void eng_input_key(uint8_t sc)
{
    if (kq_n < 64) kq[kq_n++] = sc;
}


/* ---------------- EGA ---------------- */






static const uint8_t ega_default_pal[16] = { 0, 1, 2, 3, 4, 5, 20, 7, 56, 57, 58, 59, 60, 61, 62, 63 };

static uint8_t ega_read(uint32_t a)
{
    uint16_t o = a - 0xA0000;
    for (int p = 0; p < 4; p++) latch[p] = plane[p][o];
    if (gc[5] & 8) {   /* read mode 1: colour compare */
        uint8_t r = 0;
        for (int b = 0; b < 8; b++) {
            int hit = 1;
            for (int p = 0; p < 4; p++)
                if ((gc[7] >> p) & 1)
                    if (((latch[p] >> b) & 1) != ((gc[2] >> p) & 1)) hit = 0;
            r |= hit << b;
        }
        return r;
    }
    return latch[gc[4] & 3];
}

static void ega_write(uint32_t a, uint8_t v)
{
    uint16_t o = a - 0xA0000;
    int wm = gc[5] & 3;
    uint8_t rot = gc[3] & 7, fn = (gc[3] >> 3) & 3;
    for (int p = 0; p < 4; p++) {
        if (!((seq[2] >> p) & 1)) continue;
        uint8_t d;
        if (wm == 1) { plane[p][o] = latch[p]; continue; }
        if (wm == 2) d = (v >> p) & 1 ? 0xFF : 0;
        else {
            d = (uint8_t)((v >> rot) | (v << (8 - rot)));
            if ((gc[1] >> p) & 1) d = (gc[0] >> p) & 1 ? 0xFF : 0;
        }
        switch (fn) {
        case 1: d &= latch[p]; break;
        case 2: d |= latch[p]; break;
        case 3: d ^= latch[p]; break;
        }
        plane[p][o] = (d & gc[8]) | (latch[p] & ~gc[8]);
    }
}

uint8_t eng_display_read(uint32_t a)
{
    if (a < 0xB0000) return vmode >= 0x0D ? ega_read(a) : mem[a];
    return mem[a];
}
void eng_display_write(uint32_t a, uint8_t v)
{
    if (a < 0xB0000) { if (vmode >= 0x0D) ega_write(a, v); else mem[a] = v; return; }
    mem[a] = v;
}

/* ---------------- ports ---------------- */
uint8_t eng_port_in(uint16_t p)
{
    switch (p) {
    case 0x20: case 0x21: return eng_pic_in(p);
    case 0x40: case 0x41: case 0x42: return eng_pit_in(p);
    case 0x60: return port60;
    case 0x61: return eng_speaker_in();
    case 0x201: { uint64_t d = eng_icount - joy_fired; return joy_buttons | (d < (uint64_t)joy_x * 4 ? 1 : 0) | (d < (uint64_t)joy_y * 4 ? 2 : 0); }
    case 0x3C1: return attr[attr_idx & 31];
    case 0x3C5: return seq[seq_idx & 7];
    case 0x3CF: return gc[gc_idx & 15];
    case 0x3D5: return crtc[crtc_idx & 31];
    case 0x3DA: case 0x3BA: attr_ff = 0; return eng_retrace_status();
    }
    return 0xFF;
}

void eng_port_out(uint16_t p, uint8_t v)
{
    switch (p) {
    case 0x20: case 0x21: eng_pic_out(p, v); return;
    case 0x40: case 0x41: case 0x42: case 0x43: eng_pit_out(p, v); return;
    case 0x61: eng_speaker_out(v); return;
    case 0x201: joy_fired = eng_icount; return;
    case 0x3C0:
        if (!attr_ff) attr_idx = v; else attr[attr_idx & 31] = v;
        attr_ff ^= 1; return;
    case 0x3C4: seq_idx = v; return;
    case 0x3C5: seq[seq_idx & 7] = v; return;
    case 0x3CE: gc_idx = v; return;
    case 0x3CF: gc[gc_idx & 15] = v; return;
    case 0x3D4: crtc_idx = v; return;
    case 0x3D5: crtc[crtc_idx & 31] = v; return;
    }
}

static void set_mode(int m)
{
    vmode = m & 0x7F;
    if (vmode <= 3 || vmode == 7) {
        for (int i = 0; i < 80 * 25; i++) { mem[0xB8000 + i * 2] = ' '; mem[0xB8000 + i * 2 + 1] = 7; }
    } else if (!(m & 0x80)) {
        memset(mem + 0xB8000, 0, 0x8000);
        memset(plane, 0, sizeof plane);
    }
    for (int i = 0; i < 16; i++) attr[i] = vmode == 0x0D ? (i & 8 ? i + 8 : i) : ega_default_pal[i];
    if (vmode == 0x0D) for (int i = 0; i < 16; i++) attr[i] = (i & 7) | (i & 8 ? 0x10 : 0) | (i == 6 ? 0x14 : 0);
    if (vmode == 0x0D) for (int i = 0; i < 16; i++) attr[i] = (uint8_t[]){0,1,2,3,4,5,20,7,56,57,58,59,60,61,62,63}[i];
    seq[2] = 0x0F; memset(gc, 0, sizeof gc); gc[8] = 0xFF; gc[7] = 0x0F;
    crtc[0x0C] = crtc[0x0D] = 0; crtc[0x13] = vmode == 0x0D ? 20 : 40;
    crtc[0x12] = 0xC7; crtc[0x07] = 0x1F; crtc[0x18] = 0xFF;
    mem[0x449] = vmode;
    cursor_x = cursor_y = 0;
}

void eng_display_bios(void)
{
    if (getenv("RIG_TRACE")) fprintf(stderr, "[%.0f ms] int10 ax=%04X bx=%04X\n", now_us() / 1000, cpu.r[AX], cpu.r[BX]);
    switch (AH) {
    case 0x00: set_mode(AL); break;
    case 0x01: break;
    case 0x02: cursor_y = cpu.r[DX] >> 8; cursor_x = cpu.r[DX] & 0xFF; break;
    case 0x03: cpu.r[DX] = cursor_y << 8 | cursor_x; cpu.r[CX] = 0x0607; break;
    case 0x05: case 0x06: case 0x07: case 0x08: break;
    case 0x09: case 0x0A:
        for (int i = 0; i < cpu.r[CX]; i++) {
            int pos = cursor_y * 80 + cursor_x + i;
            if (pos < 2000 && vmode <= 3) { mem[0xB8000 + pos * 2] = AL; if (AH == 9) mem[0xB8000 + pos * 2 + 1] = cpu.r[BX]; }
        }
        break;
    case 0x0B: break;
    case 0x0E:
        if (vmode <= 3) {
            if (AL == '\r') cursor_x = 0;
            else if (AL == '\n') cursor_y++;
            else { int pos = cursor_y * 80 + cursor_x; if (pos < 2000) mem[0xB8000 + pos * 2] = AL; cursor_x++; }
            if (cursor_x >= 80) { cursor_x = 0; cursor_y++; }
            if (cursor_y >= 25) cursor_y = 24;
        }
        break;
    case 0x0F: AL = vmode; AH = 80; cpu.r[BX] &= 0xFF; break;
    case 0x10:
        if (AL == 0) attr[cpu.r[BX] & 15] = cpu.r[BX] >> 8;
        else if (AL == 2) { uint32_t a = LIN(cpu.s[ES], cpu.r[DX]); for (int i = 0; i < 17; i++) attr[i] = rb(a + i); }
        break;
    case 0x11: break;
    case 0x12: if ((cpu.r[BX] & 0xFF) == 0x10) { cpu.r[BX] = 0x0003; cpu.r[CX] = 0x0009; } break;
    case 0x1A: AL = 0; break;    /* no VGA BIOS: report an EGA */
    default: fprintf(stderr, "int 10h ah=%02X\n", AH);
    }
}

void eng_ports_init(void)
{
    joy_buttons = 0xF0; joy_x = joy_y = 40;
    cpu.in8 = eng_port_in; cpu.out8 = eng_port_out; cpu.callback = eng_bios_call;
    cpu.rd = eng_display_read; cpu.wr = eng_display_write; cpu.io_lo = 0xA0000; cpu.io_hi = 0xC0000;
}
void eng_display_init(void)
{
    vmode = 3;
    set_mode(3);
}
void eng_input_joystick(int x, int y, int b1, int b2)
{
    joy_x = 40 + x * 30; joy_y = 40 + y * 30;
    joy_buttons = 0xC0 | (b1 ? 0 : 0x10) | (b2 ? 0 : 0x20);
}
int eng_display_mode(void) { return vmode; }



/* ---------------- output ---------------- */
static void ega_rgb(uint8_t c, uint8_t *o)
{
    o[0] = ((c >> 2) & 1) * 0xAA + ((c >> 5) & 1) * 0x55;
    o[1] = ((c >> 1) & 1) * 0xAA + ((c >> 4) & 1) * 0x55;
    o[2] = ((c >> 0) & 1) * 0xAA + ((c >> 3) & 1) * 0x55;
}

void eng_display_render(uint8_t *rgb)
{
    if (vmode == 0x0D) {
        uint16_t start = crtc[0x0C] << 8 | crtc[0x0D];
        int pitch = crtc[0x13] * 2;
        int pan = attr[0x13] & 7;
        int vde = crtc[0x12] | (crtc[0x07] & 2) << 7;           /* last displayed line */
        int lc = crtc[0x18] | (crtc[0x07] & 0x10) << 4;          /* split screen: address restarts at 0 */
        for (int y = 0; y < 200; y++)
            for (int x = 0; x < 320; x++) {
                if (y > vde) { memset(rgb + (y * 320 + x) * 3, 0, 3); continue; }
                if (y > lc) { int xx = x; uint16_t o = (y - lc - 1) * pitch + xx / 8; int b = 7 - (xx & 7), c = 0;
                    for (int p = 0; p < 4; p++) c |= ((plane[p][o] >> b) & 1) << p;
                    ega_rgb(attr[c] & 0x3F, rgb + (y * 320 + x) * 3); continue; }
                int xx = x + pan;
                uint16_t o = start + y * pitch + xx / 8;
                int b = 7 - (xx & 7), c = 0;
                for (int p = 0; p < 4; p++) c |= ((plane[p][o] >> b) & 1) << p;
                ega_rgb(attr[c] & 0x3F, rgb + (y * 320 + x) * 3);
            }
    } else if (vmode == 4 || vmode == 5) {
        static const uint8_t cga[4][3] = { {0,0,0}, {0x55,0xFF,0xFF}, {0xFF,0x55,0xFF}, {0xFF,0xFF,0xFF} };
        for (int y = 0; y < 200; y++)
            for (int x = 0; x < 320; x++) {
                uint8_t v = mem[0xB8000 + (y & 1) * 0x2000 + (y >> 1) * 80 + x / 4];
                int c = (v >> (6 - (x & 3) * 2)) & 3;
                memcpy(rgb + (y * 320 + x) * 3, cga[c], 3);
            }
    } else if (vmode == 9) {
        for (int y = 0; y < 200; y++)
            for (int x = 0; x < 320; x++) {
                uint8_t v = mem[0xB8000 + (y & 3) * 0x2000 + (y >> 2) * 160 + x / 2];
                int c = x & 1 ? v & 15 : v >> 4;
                ega_rgb(ega_default_pal[c], rgb + (y * 320 + x) * 3);
            }
    } else memset(rgb, 0, 320 * 200 * 3);
}

void eng_display_attrs(void)
{
    for (int y = 0; y < 25; y++) { int any = 0; for (int x = 0; x < 80; x++) { uint8_t a = mem[0xB8000 + (y * 80 + x) * 2 + 1]; if (a != 7) any = 1; } if (!any) continue; printf("%2d: ", y); for (int x = 24; x < 64; x++) printf("%X", mem[0xB8000 + (y * 80 + x) * 2 + 1] >> 4); printf("  "); for (int x = 24; x < 64; x++) printf("%X", mem[0xB8000 + (y * 80 + x) * 2 + 1] & 15); printf("\n"); }
}

void eng_display_text(char *out)
{
    int k = 0;
    for (int y = 0; y < 25; y++) {
        for (int x = 0; x < 80; x++) {
            uint8_t c = mem[0xB8000 + (y * 80 + x) * 2], a = mem[0xB8000 + (y * 80 + x) * 2 + 1];
            uint8_t pa = x ? mem[0xB8000 + (y * 80 + x) * 2 - 1] : 0;
            int inv = (a & 0x70) != 0, pinv = x && (pa & 0x70) != 0;    /* inverse video: highlighted */
            if (inv && !pinv) out[k++] = '[';
            else if (!inv && pinv) out[k++] = ']';
            out[k++] = c >= 32 && c < 127 ? c : (c ? '.' : ' ');
        }
        while (k > 0 && out[k - 1] == ' ') k--;
        out[k++] = '\n';
    }
    out[k] = 0;
}

void eng_display_debug(void)
{
    for (int p = 0; p < 4; p++) { int n = 0; for (int i = 0; i < 0x10000; i++) n += plane[p][i] != 0; fprintf(stderr, "plane %d: %d nonzero\n", p, n); }
    fprintf(stderr, "start %02X%02X offset %d pan %d linecmp %02X ovf %02X maxscan %02X vde %02X palette:", crtc[0x0C], crtc[0x0D], crtc[0x13], attr[0x13], crtc[0x18], crtc[0x07], crtc[0x09], crtc[0x12]);
    for (int i = 0; i < 17; i++) fprintf(stderr, " %02X", attr[i]);
    fprintf(stderr, "\nseq2 %02X gc: ", seq[2]); for (int i = 0; i < 9; i++) fprintf(stderr, "%02X ", gc[i]);
    fprintf(stderr, "\npit0 div %d, pic mask %02X isr %02X\n", pit_div[0], pic_mask, pic_isr);
}

/* the rest uses the Machine fields by their full names */
#undef mem
#undef exited
#undef pic_mask
#undef pic_isr
#undef pic_irr
#undef pit_div
#undef pit_latch
#undef pit_lohi
#undef pit_mode
#undef pit_wstate
#undef pit_rstate
#undef pit0_next
#undef port61
#undef kq
#undef kq_n
#undef port60
#undef bios_keys
#undef bk_n
#undef shift_state
#undef plane
#undef latch
#undef seq_idx
#undef seq
#undef gc_idx
#undef gc
#undef crtc_idx
#undef crtc
#undef attr_idx
#undef attr
#undef attr_ff
#undef vmode
#undef frame_no
#undef joy_buttons
#undef joy_fired
#undef joy_x
#undef joy_y
#undef blocks
#undef nblocks
#undef cursor_x
#undef cursor_y
#undef psp_seg
#undef next_frame_us

