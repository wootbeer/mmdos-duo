/* display.c - the video cards' device models: the EGA's planes, latches and registers, CGA and
 * Tandy memory at B800, text mode, the video BIOS, and the picture as the CRTC and attribute
 * controller show it. The rig links it too. */
#include "display.h"
#include "../machine.h"
#include "../clock.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define M eng_m

/* ---------------- EGA ---------------- */
static const uint8_t ega_default_pal[16] = { 0, 1, 2, 3, 4, 5, 20, 7, 56, 57, 58, 59, 60, 61, 62, 63 };
static const uint8_t ega200_default_pal[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 16, 17, 18, 19, 20, 21, 22, 23 };

static uint8_t ega_read(uint32_t a)
{
    uint16_t o = a - 0xA0000;
    for (int p = 0; p < 4; p++) M.latch[p] = M.plane[p][o];
    if (M.gc[5] & 8) {   /* read mode 1: colour compare */
        uint8_t r = 0;
        for (int b = 0; b < 8; b++) {
            int hit = 1;
            for (int p = 0; p < 4; p++)
                if ((M.gc[7] >> p) & 1)
                    if (((M.latch[p] >> b) & 1) != ((M.gc[2] >> p) & 1)) hit = 0;
            r |= hit << b;
        }
        return r;
    }
    return M.latch[M.gc[4] & 3];
}

static void ega_write(uint32_t a, uint8_t v)
{
    uint16_t o = a - 0xA0000;
    int wm = M.gc[5] & 3;
    uint8_t rot = M.gc[3] & 7, fn = (M.gc[3] >> 3) & 3;
    for (int p = 0; p < 4; p++) {
        if (!((M.seq[2] >> p) & 1)) continue;
        uint8_t d;
        if (wm == 1) { M.plane[p][o] = M.latch[p]; continue; }
        if (wm == 2) d = (v >> p) & 1 ? 0xFF : 0;
        else {
            d = (uint8_t)((v >> rot) | (v << (8 - rot)));
            if ((M.gc[1] >> p) & 1) d = (M.gc[0] >> p) & 1 ? 0xFF : 0;
        }
        switch (fn) {
        case 1: d &= M.latch[p]; break;
        case 2: d |= M.latch[p]; break;
        case 3: d ^= M.latch[p]; break;
        }
        M.plane[p][o] = (d & M.gc[8]) | (M.latch[p] & ~M.gc[8]);
    }
}

/* video memory: the EGA's planes in mode 0Dh, else plain memory */
uint8_t eng_display_read(uint32_t a)
{
    if (a < 0xB0000) return M.vmode >= 0x0D ? ega_read(a) : M.mem[a];
    return M.mem[a];
}
void eng_display_write(uint32_t a, uint8_t v)
{
    if (a < 0xB0000) { if (M.vmode >= 0x0D) ega_write(a, v); else M.mem[a] = v; return; }
    M.mem[a] = v;
}

/* the cards' registers */
uint8_t eng_display_in(uint16_t p)
{
    switch (p) {
    case 0x3C1: return M.attr[M.attr_idx & 31];
    case 0x3C5: return M.seq[M.seq_idx & 7];
    case 0x3CF: return M.gc[M.gc_idx & 15];
    case 0x3D5: return M.crtc[M.crtc_idx & 31];
    case 0x3DA: case 0x3BA: M.attr_ff = 0; return eng_retrace_status();
    }
    return 0xFF;
}

void eng_display_out(uint16_t p, uint8_t v)
{
    switch (p) {
    case 0x3C0:
        if (!M.attr_ff) M.attr_idx = v; else M.attr[M.attr_idx & 31] = v;
        M.attr_ff ^= 1; return;
    case 0x3C4: M.seq_idx = v; return;
    case 0x3C5: M.seq[M.seq_idx & 7] = v; return;
    case 0x3CE: M.gc_idx = v; return;
    case 0x3CF: M.gc[M.gc_idx & 15] = v; return;
    case 0x3D4: M.crtc_idx = v; return;
    case 0x3D5: M.crtc[M.crtc_idx & 31] = v; return;
    }
}

/* ---------------- the video BIOS ---------------- */
static void set_mode(int m)
{
    M.vmode = m & 0x7F;
    if (M.vmode <= 3 || M.vmode == 7) {
        for (int i = 0; i < 80 * 25; i++) { M.mem[0xB8000 + i * 2] = ' '; M.mem[0xB8000 + i * 2 + 1] = 7; }
    } else if (!(m & 0x80)) {
        memset(M.mem + 0xB8000, 0, 0x8000);
        memset(M.plane, 0, sizeof M.plane);
    }
    memcpy(M.attr, M.vmode == 0x0D ? ega200_default_pal : ega_default_pal, 16);
    M.seq[2] = 0x0F; memset(M.gc, 0, sizeof M.gc); M.gc[8] = 0xFF; M.gc[7] = 0x0F;
    M.crtc[0x0C] = M.crtc[0x0D] = 0; M.crtc[0x13] = M.vmode == 0x0D ? 20 : 40;
    M.crtc[0x12] = 0xC7; M.crtc[0x07] = 0x1F; M.crtc[0x18] = 0xFF;
    M.mem[0x449] = M.vmode;
    M.cursor_x = M.cursor_y = 0;
}

void eng_display_bios(void)
{
    if (getenv("RIG_TRACE")) fprintf(stderr, "[%.0f ms] int10 ax=%04X bx=%04X\n", eng_clock_us() / 1000, cpu.r[AX], cpu.r[BX]);
    switch (AH) {
    case 0x00: set_mode(AL); break;
    case 0x01: break;
    case 0x02: M.cursor_y = cpu.r[DX] >> 8; M.cursor_x = cpu.r[DX] & 0xFF; break;
    case 0x03: cpu.r[DX] = M.cursor_y << 8 | M.cursor_x; cpu.r[CX] = 0x0607; break;
    case 0x05: case 0x06: case 0x07: case 0x08: break;
    case 0x09: case 0x0A:
        for (int i = 0; i < cpu.r[CX]; i++) {
            int pos = M.cursor_y * 80 + M.cursor_x + i;
            if (pos < 2000 && M.vmode <= 3) { M.mem[0xB8000 + pos * 2] = AL; if (AH == 9) M.mem[0xB8000 + pos * 2 + 1] = cpu.r[BX]; }
        }
        break;
    case 0x0B: break;
    case 0x0E:
        if (M.vmode <= 3) {
            if (AL == '\r') M.cursor_x = 0;
            else if (AL == '\n') M.cursor_y++;
            else { int pos = M.cursor_y * 80 + M.cursor_x; if (pos < 2000) M.mem[0xB8000 + pos * 2] = AL; M.cursor_x++; }
            if (M.cursor_x >= 80) { M.cursor_x = 0; M.cursor_y++; }
            if (M.cursor_y >= 25) M.cursor_y = 24;
        }
        break;
    case 0x0F: AL = M.vmode; AH = 80; cpu.r[BX] &= 0xFF; break;
    case 0x10:
        if (AL == 0) M.attr[cpu.r[BX] & 15] = cpu.r[BX] >> 8;
        else if (AL == 2) { uint32_t a = LIN(cpu.s[ES], cpu.r[DX]); for (int i = 0; i < 17; i++) M.attr[i] = rb(a + i); }
        break;
    case 0x11: break;
    case 0x12: if ((cpu.r[BX] & 0xFF) == 0x10) { cpu.r[BX] = 0x0003; cpu.r[CX] = 0x0009; } break;
    case 0x1A: AL = 0; break;    /* no VGA BIOS: report an EGA */
    default: fprintf(stderr, "int 10h ah=%02X\n", AH);
    }
}

void eng_display_init(void)
{
    M.vmode = 3;
    set_mode(3);
}
int eng_display_mode(void) { return M.vmode; }

/* ---------------- output ---------------- */
static void ega_rgb(uint8_t c, uint8_t *o)
{
    o[0] = ((c >> 2) & 1) * 0xAA + ((c >> 5) & 1) * 0x55;
    o[1] = ((c >> 1) & 1) * 0xAA + ((c >> 4) & 1) * 0x55;
    o[2] = ((c >> 0) & 1) * 0xAA + ((c >> 3) & 1) * 0x55;
}

/* In the 200-line modes (0Dh) the EGA drives a CGA-type monitor: bits 0-2 are blue, green and
   red, bit 4 the intensity, bits 3 and 5 unused. The monitor shows dark yellow as brown. A VGA
   loads its DAC with the same colours for these modes. */
void eng_display_rgb200(uint8_t c, uint8_t *o)
{
    int i = (c >> 4) & 1;
    o[0] = ((c >> 2) & 1) * 0xAA + i * 0x55;
    o[1] = ((c & 7) == 6 && !i) ? 0x55 : ((c >> 1) & 1) * 0xAA + i * 0x55;
    o[2] = (c & 1) * 0xAA + i * 0x55;
}

void eng_display_render(uint8_t *rgb)
{
    if (M.vmode == 0x0D) {
        uint16_t start = M.crtc[0x0C] << 8 | M.crtc[0x0D];
        int pitch = M.crtc[0x13] * 2;
        int pan = M.attr[0x13] & 7;
        int vde = M.crtc[0x12] | (M.crtc[0x07] & 2) << 7;           /* last displayed line */
        int lc = M.crtc[0x18] | (M.crtc[0x07] & 0x10) << 4;          /* split screen: address restarts at 0 */
        for (int y = 0; y < 200; y++)
            for (int x = 0; x < 320; x++) {
                if (y > vde) { memset(rgb + (y * 320 + x) * 3, 0, 3); continue; }
                if (y > lc) { int xx = x; uint16_t o = (y - lc - 1) * pitch + xx / 8; int b = 7 - (xx & 7), c = 0;
                    for (int p = 0; p < 4; p++) c |= ((M.plane[p][o] >> b) & 1) << p;
                    eng_display_rgb200(M.attr[c], rgb + (y * 320 + x) * 3); continue; }
                int xx = x + pan;
                uint16_t o = start + y * pitch + xx / 8;
                int b = 7 - (xx & 7), c = 0;
                for (int p = 0; p < 4; p++) c |= ((M.plane[p][o] >> b) & 1) << p;
                eng_display_rgb200(M.attr[c], rgb + (y * 320 + x) * 3);
            }
    } else if (M.vmode == 4 || M.vmode == 5) {
        static const uint8_t cga[4][3] = { {0,0,0}, {0x55,0xFF,0xFF}, {0xFF,0x55,0xFF}, {0xFF,0xFF,0xFF} };
        for (int y = 0; y < 200; y++)
            for (int x = 0; x < 320; x++) {
                uint8_t v = M.mem[0xB8000 + (y & 1) * 0x2000 + (y >> 1) * 80 + x / 4];
                int c = (v >> (6 - (x & 3) * 2)) & 3;
                memcpy(rgb + (y * 320 + x) * 3, cga[c], 3);
            }
    } else if (M.vmode == 9) {
        for (int y = 0; y < 200; y++)
            for (int x = 0; x < 320; x++) {
                uint8_t v = M.mem[0xB8000 + (y & 3) * 0x2000 + (y >> 2) * 160 + x / 2];
                int c = x & 1 ? v & 15 : v >> 4;
                ega_rgb(ega_default_pal[c], rgb + (y * 320 + x) * 3);
            }
    } else memset(rgb, 0, 320 * 200 * 3);
}

/* the text attributes of each line that has any but 7: background, then foreground, columns 24-63 */
void eng_display_attrs(void)
{
    const uint8_t *t = M.mem + 0xB8000;
    for (int y = 0; y < 25; y++) {
        int any = 0;
        for (int x = 0; x < 80; x++) if (t[(y * 80 + x) * 2 + 1] != 7) any = 1;
        if (!any) continue;
        printf("%2d: ", y);
        for (int x = 24; x < 64; x++) printf("%X", t[(y * 80 + x) * 2 + 1] >> 4);
        printf("  ");
        for (int x = 24; x < 64; x++) printf("%X", t[(y * 80 + x) * 2 + 1] & 15);
        printf("\n");
    }
}

void eng_display_text(char *out)
{
    int k = 0;
    for (int y = 0; y < 25; y++) {
        for (int x = 0; x < 80; x++) {
            uint8_t c = M.mem[0xB8000 + (y * 80 + x) * 2], a = M.mem[0xB8000 + (y * 80 + x) * 2 + 1];
            uint8_t pa = x ? M.mem[0xB8000 + (y * 80 + x) * 2 - 1] : 0;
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
    for (int p = 0; p < 4; p++) { int n = 0; for (int i = 0; i < 0x10000; i++) n += M.plane[p][i] != 0; fprintf(stderr, "plane %d: %d nonzero\n", p, n); }
    fprintf(stderr, "start %02X%02X offset %d pan %d linecmp %02X ovf %02X maxscan %02X vde %02X palette:", M.crtc[0x0C], M.crtc[0x0D], M.crtc[0x13], M.attr[0x13], M.crtc[0x18], M.crtc[0x07], M.crtc[0x09], M.crtc[0x12]);
    for (int i = 0; i < 17; i++) fprintf(stderr, " %02X", M.attr[i]);
    fprintf(stderr, "\nseq2 %02X gc: ", M.seq[2]); for (int i = 0; i < 9; i++) fprintf(stderr, "%02X ", M.gc[i]);
    fprintf(stderr, "\npit0 div %d, pic mask %02X isr %02X\n", M.pit_div[0], M.pic_mask, M.pic_isr);
}


