/* pc.c - the test rig's PC. Deterministic: time comes from the instruction count only. */
#include "pc.h"
#include "cpu.h"
#include <ctype.h>
#ifndef _WIN32
#include <dirent.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


typedef struct { uint16_t seg, size; int used; } Block;

/* everything the machine is, so it can be saved and restored (pc_save / pc_restore) */
typedef struct {
    uint8_t mem[0x110000];
    int exited;
    uint8_t pic_mask, pic_isr, pic_irr;
    uint16_t pit_div[3], pit_latch[3];
    int pit_lohi[3], pit_mode[3], pit_wstate[3], pit_rstate[3];
    double pit0_next;
    uint8_t port61;
    uint8_t kq[64]; int kq_n;
    uint8_t port60;
    uint16_t bios_keys[32]; int bk_n;
    int shift_state;
    uint8_t plane[4][0x10000];
    uint8_t latch[4];
    uint8_t seq_idx, seq[8], gc_idx, gc[16], crtc_idx, crtc[32], attr_idx, attr[32];
    int attr_ff;
    int vmode;
    uint64_t frame_no;
    uint8_t joy_buttons;
    uint64_t joy_fired;
    int joy_x, joy_y;
    Block blocks[64]; int nblocks;
    int cursor_x, cursor_y;
    uint16_t psp_seg;
    double next_frame_us;
    Cpu cpu;
    long fpos[32];
} Machine;

static Machine S;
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
static char gamedir[512];
uint16_t pc_load_seg;


/* ---------------- time, PIC, PIT ---------------- */
static double now_us(void) { return cpu.icount * US_PER_INS; }
double pc_time_us(void) { return now_us(); }







static double pit_period_us(int ch) { return (pit_div[ch] ? pit_div[ch] : 65536) * 1e6 / 1193182.0; }

static void irq(int n) { pic_irr |= 1 << n; }
static uint64_t irqs_taken;
uint64_t pc_irqs_taken(void) { return irqs_taken; }
void (*pc_on_frame)(void);

static void check_irqs(void)
{
    if (!(cpu.flags & F_IF)) return;
    for (int n = 0; n < 8; n++) {
        if (pic_isr & ((2 << n) - 1)) return;     /* same or higher priority in service */
        if ((pic_irr & ~pic_mask) & (1 << n)) {
            pic_irr &= ~(1 << n);
            pic_isr |= 1 << n;
            cpu_interrupt(8 + n);
            irqs_taken++;
            return;
        }
    }
}

/* ---------------- keyboard ---------------- */





void key_event(uint8_t sc)
{
    if (kq_n < 64) kq[kq_n++] = sc;
}

static const char sc_ascii[] =
    "\0\x1b" "1234567890-=\b\tqwertyuiop[]\r\0asdfghjkl;'`\0\\zxcvbnm,./\0*\0 ";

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

static uint8_t vga_rd(uint32_t a)
{
    if (a < 0xB0000) return vmode >= 0x0D ? ega_read(a) : mem[a];
    return mem[a];
}
static void vga_wr(uint32_t a, uint8_t v)
{
    if (a < 0xB0000) { if (vmode >= 0x0D) ega_write(a, v); else mem[a] = v; return; }
    mem[a] = v;
}

/* vertical retrace: 60 Hz frames, retrace in the last 1.3 ms */
#define FRAME_US (1e6 / 60.0)
#define RETRACE_US 1300.0

static int in_retrace(void) { double t = now_us(); double f = t - (uint64_t)(t / FRAME_US) * FRAME_US; return f >= FRAME_US - RETRACE_US; }

/* ---------------- ports ---------------- */




static uint8_t in8(uint16_t p)
{
    switch (p) {
    case 0x20: return pic_isr;
    case 0x21: return pic_mask;
    case 0x40: case 0x41: case 0x42: {
        int ch = p - 0x40;
        uint16_t v = pit_latch[ch];
        if (ch == 0 && !pit_rstate[ch]) {
            double per = pit_period_us(0), left = pit0_next - now_us();
            if (left < 0) left = 0;
            v = (uint16_t)(left / per * (pit_div[0] ? pit_div[0] : 65536));
            pit_latch[0] = v;
        }
        uint8_t r = pit_rstate[ch] ? v >> 8 : v;
        pit_rstate[ch] ^= 1;
        return r; }
    case 0x60: return port60;
    case 0x61: return port61;
    case 0x201: { uint64_t d = cpu.icount - joy_fired; return joy_buttons | (d < (uint64_t)joy_x * 4 ? 1 : 0) | (d < (uint64_t)joy_y * 4 ? 2 : 0); }
    case 0x3C1: return attr[attr_idx & 31];
    case 0x3C5: return seq[seq_idx & 7];
    case 0x3CF: return gc[gc_idx & 15];
    case 0x3D5: return crtc[crtc_idx & 31];
    case 0x3DA: case 0x3BA: {
        attr_ff = 0;
        double t = now_us(), f = t - (uint64_t)(t / FRAME_US) * FRAME_US;
        int line = (int)(f / FRAME_US * 262);
        int disp = ((int)(f * 10) % 635) > 510;     /* rough horizontal blanking */
        return (in_retrace() ? 8 : 0) | (in_retrace() || disp ? 1 : 0) | (line & 0);
    }
    }
    return 0xFF;
}

void (*pc_speaker)(double us, int on, uint16_t div);
static void speaker_changed(void)
{
    if (pc_speaker) pc_speaker(now_us(), (port61 & 3) == 3, pit_div[2]);
}

static void out8(uint16_t p, uint8_t v)
{
    switch (p) {
    case 0x20: if (v == 0x20) { for (int n = 0; n < 8; n++) if (pic_isr & (1 << n)) { pic_isr &= ~(1 << n); break; } } return;
    case 0x21: pic_mask = v; return;
    case 0x40: case 0x41: case 0x42: {
        int ch = p - 0x40;
        if (pit_lohi[ch] == 3) {
            if (!pit_wstate[ch]) pit_div[ch] = (pit_div[ch] & 0xFF00) | v;
            else pit_div[ch] = (pit_div[ch] & 0xFF) | v << 8;
            pit_wstate[ch] ^= 1;
        } else if (pit_lohi[ch] == 1) pit_div[ch] = v;
        else pit_div[ch] = v << 8;
        if (ch == 0) pit0_next = now_us() + pit_period_us(0);
        if (ch == 2) speaker_changed();
        return; }
    case 0x43: {
        int ch = v >> 6;
        if (ch == 3) return;
        if (((v >> 4) & 3) == 0) { pit_latch[ch] = 0; pit_rstate[ch] = 0; return; }
        pit_lohi[ch] = (v >> 4) & 3; pit_mode[ch] = (v >> 1) & 7; pit_wstate[ch] = 0; pit_rstate[ch] = 0;
        return; }
    case 0x61: port61 = v; speaker_changed(); return;
    case 0x201: joy_fired = cpu.icount; return;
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

/* ---------------- files ---------------- */
static FILE *files[32];

static FILE *open_game_file(const char *dosname, const char *mode)
{
    char want[128]; int n = 0;
    for (const char *s = dosname; *s && n < 127; s++) {
        char c = *s;
        if (c == '\\' || c == '/' || c == ':') { n = 0; continue; }
        want[n++] = toupper((unsigned char)c);
    }
    want[n] = 0;
#ifdef _WIN32
    /* file names are not case sensitive here: open it if it is there */
    char path[1024]; snprintf(path, sizeof path, "%s/%s", gamedir, want);
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fclose(f);
    return fopen(path, mode);
#else
    DIR *d = opendir(gamedir);
    if (!d) return NULL;
    struct dirent *e; FILE *f = NULL;
    while ((e = readdir(d))) {
        char up[256]; int i;
        for (i = 0; e->d_name[i] && i < 255; i++) up[i] = toupper((unsigned char)e->d_name[i]);
        up[i] = 0;
        if (!strcmp(up, want)) {
            char path[1024]; snprintf(path, sizeof path, "%s/%s", gamedir, e->d_name);
            f = fopen(path, mode); break;
        }
    }
    closedir(d);
    return f;
#endif
}

/* ---------------- DOS memory ---------------- */
#define MEM_TOP 0xA000


static void mem_init(uint16_t start)
{
    nblocks = 1; blocks[0].seg = start; blocks[0].size = MEM_TOP - start; blocks[0].used = 0;
}
static void mem_merge(void)
{
    for (int i = 0; i + 1 < nblocks; i++)
        if (!blocks[i].used && !blocks[i + 1].used) {
            blocks[i].size += blocks[i + 1].size;
            memmove(&blocks[i + 1], &blocks[i + 2], (nblocks - i - 2) * sizeof(Block));
            nblocks--; i--;
        }
}
static int mem_alloc(uint16_t paras, uint16_t *seg, uint16_t *largest)
{
    uint16_t big = 0;
    for (int i = 0; i < nblocks; i++) {
        if (blocks[i].used) continue;
        if (blocks[i].size > big) big = blocks[i].size;
        if (blocks[i].size >= paras) {
            if (blocks[i].size > paras) {
                memmove(&blocks[i + 2], &blocks[i + 1], (nblocks - i - 1) * sizeof(Block));
                nblocks++;
                blocks[i + 1].seg = blocks[i].seg + paras;
                blocks[i + 1].size = blocks[i].size - paras;
                blocks[i + 1].used = 0;
                blocks[i].size = paras;
            }
            blocks[i].used = 1; *seg = blocks[i].seg; return 1;
        }
    }
    *largest = big; return 0;
}
static int mem_free(uint16_t seg)
{
    for (int i = 0; i < nblocks; i++)
        if (blocks[i].seg == seg && blocks[i].used) { blocks[i].used = 0; mem_merge(); return 1; }
    return 0;
}
static int mem_resize(uint16_t seg, uint16_t paras, uint16_t *largest)
{
    for (int i = 0; i < nblocks; i++) {
        if (blocks[i].seg != seg || !blocks[i].used) continue;
        if (paras <= blocks[i].size) {
            if (paras < blocks[i].size) {
                memmove(&blocks[i + 2], &blocks[i + 1], (nblocks - i - 1) * sizeof(Block));
                nblocks++;
                blocks[i + 1].seg = seg + paras; blocks[i + 1].size = blocks[i].size - paras; blocks[i + 1].used = 0;
                blocks[i].size = paras; mem_merge();
            }
            return 1;
        }
        if (i + 1 < nblocks && !blocks[i + 1].used && blocks[i].size + blocks[i + 1].size >= paras) {
            uint16_t total = blocks[i].size + blocks[i + 1].size;
            blocks[i].size = paras;
            if (total > paras) { blocks[i + 1].seg = seg + paras; blocks[i + 1].size = total - paras; }
            else { memmove(&blocks[i + 1], &blocks[i + 2], (nblocks - i - 2) * sizeof(Block)); nblocks--; }
            return 1;
        }
        *largest = blocks[i].size + (i + 1 < nblocks && !blocks[i + 1].used ? blocks[i + 1].size : 0);
        return 0;
    }
    *largest = 0; return 0;
}

/* ---------------- BIOS and DOS in C ---------------- */
/* every vector points at F000:n*4, which holds 0F n CF: callback, iret */
static uint16_t stack_flags_addr(void) { return cpu.r[SP] + 4; }
static void set_cf(int on)
{
    uint32_t a = LIN(cpu.s[SS], stack_flags_addr());
    uint16_t f = rw(a);
    if (on) f |= F_CF; else f &= ~F_CF;
    mem[a] = f; mem[a + 1] = f >> 8;
}
static void set_zf(int on)
{
    uint32_t a = LIN(cpu.s[SS], stack_flags_addr());
    uint16_t f = rw(a);
    if (on) f |= F_ZF; else f &= ~F_ZF;
    mem[a] = f; mem[a + 1] = f >> 8;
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

static void bios_video(void)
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

static void bios_keyboard(void)
{
    switch (AH) {
    case 0x00: case 0x10:
        if (!bk_n) { cpu.ip -= 2; cpu.flags |= F_IF; return; }   /* the BIOS waits with interrupts on */
        cpu.r[AX] = bios_keys[0]; memmove(bios_keys, bios_keys + 1, --bk_n * 2); break;
    case 0x01: case 0x11:
        if (bk_n) { cpu.r[AX] = bios_keys[0]; set_zf(0); } else set_zf(1);
        break;
    case 0x02: AL = shift_state; break;
    }
}

static int trace_dos = -1;
static void dos(void)
{
    uint16_t largest;
    if (trace_dos < 0) trace_dos = getenv("RIG_TRACE") != NULL;
    if (trace_dos) fprintf(stderr, "[%.0f ms] int21 ax=%04X bx=%04X cx=%04X dx=%04X ds=%04X\n", now_us() / 1000, cpu.r[AX], cpu.r[BX], cpu.r[CX], cpu.r[DX], cpu.s[DS]);
    switch (AH) {
    case 0x02: putchar(cpu.r[DX] & 0xFF); break;
    case 0x09: { uint32_t a = LIN(cpu.s[DS], cpu.r[DX]); while (rb(a) != '$') putchar(rb(a++)); break; }
    case 0x19: AL = 2; break;
    case 0x1A: break;
    case 0x25: ww(AL * 4, cpu.r[DX]); ww(AL * 4 + 2, cpu.s[DS]); break;
    case 0x2A: cpu.r[CX] = 1992; cpu.r[DX] = 0x0801; AL = 6; break;
    case 0x2C: {
        uint64_t cs = (uint64_t)(now_us() / 10000);
        cpu.r[CX] = (uint16_t)((12 + cs / 360000 % 24) << 8 | (cs / 6000 % 60));
        cpu.r[DX] = (uint16_t)((cs / 100 % 60) << 8 | (cs % 100)); break; }
    case 0x30: cpu.r[AX] = 0x1E03; break;
    case 0x35: cpu.r[BX] = rw(AL * 4); cpu.s[ES] = rw(AL * 4 + 2); break;
    case 0x3D: {
        char name[128]; uint32_t a = LIN(cpu.s[DS], cpu.r[DX]); int i;
        for (i = 0; i < 127 && rb(a + i); i++) name[i] = rb(a + i);
        name[i] = 0;
        FILE *f = open_game_file(name, (AL & 3) ? "r+b" : "rb");
        if (!f) { fprintf(stderr, "dos: cannot open %s\n", name); cpu.r[AX] = 2; set_cf(1); break; }
        for (i = 5; i < 32 && files[i]; i++) ;
        files[i] = f; cpu.r[AX] = i; set_cf(0); break; }
    case 0x3E: if (cpu.r[BX] < 32 && files[cpu.r[BX]]) { fclose(files[cpu.r[BX]]); files[cpu.r[BX]] = NULL; } set_cf(0); break;
    case 0x3F: {
        FILE *f = cpu.r[BX] < 32 ? files[cpu.r[BX]] : NULL;
        if (!f) { cpu.r[AX] = 6; set_cf(1); break; }
        uint16_t n = cpu.r[CX], got = 0; uint8_t c;
        while (got < n && fread(&c, 1, 1, f) == 1) { wb(LIN(cpu.s[DS], cpu.r[DX] + got), c); got++; }
        cpu.r[AX] = got; set_cf(0); break; }
    case 0x40: {
        uint16_t n = cpu.r[CX];
        if (cpu.r[BX] <= 2) { for (int i = 0; i < n; i++) putchar(rb(LIN(cpu.s[DS], cpu.r[DX] + i))); cpu.r[AX] = n; set_cf(0); break; }
        FILE *f = cpu.r[BX] < 32 ? files[cpu.r[BX]] : NULL;
        if (!f) { cpu.r[AX] = 6; set_cf(1); break; }
        for (int i = 0; i < n; i++) { uint8_t c = rb(LIN(cpu.s[DS], cpu.r[DX] + i)); fwrite(&c, 1, 1, f); }
        cpu.r[AX] = n; set_cf(0); break; }
    case 0x42: {
        FILE *f = cpu.r[BX] < 32 ? files[cpu.r[BX]] : NULL;
        if (!f) { cpu.r[AX] = 6; set_cf(1); break; }
        long off = (long)((uint32_t)cpu.r[CX] << 16 | cpu.r[DX]);
        fseek(f, off, AL == 0 ? SEEK_SET : AL == 1 ? SEEK_CUR : SEEK_END);
        long p = ftell(f); cpu.r[AX] = p; cpu.r[DX] = p >> 16; set_cf(0); break; }
    case 0x48: {
        uint16_t seg;
        if (mem_alloc(cpu.r[BX], &seg, &largest)) { cpu.r[AX] = seg; set_cf(0); }
        else { cpu.r[AX] = 8; cpu.r[BX] = largest; set_cf(1); }
        break; }
    case 0x49: if (mem_free(cpu.s[ES])) set_cf(0); else { cpu.r[AX] = 9; set_cf(1); } break;
    case 0x4A: if (mem_resize(cpu.s[ES], cpu.r[BX], &largest)) set_cf(0); else { cpu.r[AX] = 8; cpu.r[BX] = largest; set_cf(1); } break;
    case 0x4C: exited = 1 + AL; cpu.halted = 1; break;
    case 0x0B: AL = bk_n ? 0xFF : 0; break;
    default: fprintf(stderr, "int 21h ah=%02X at %04X:%04X\n", AH, rw(LIN(cpu.s[SS], cpu.r[SP] + 2)), rw(LIN(cpu.s[SS], cpu.r[SP])));
    }
}

static void bios_timer(void)
{
    uint32_t t = rw(0x46C) | rw(0x46E) << 16;
    t++; ww(0x46C, t); ww(0x46E, t >> 16);
    out8(0x20, 0x20);
}

static void bios_kbd_irq(void)
{
    uint8_t sc = in8(0x60);
    if (sc == 0x2A || sc == 0x36) shift_state |= 3;
    else if (sc == 0xAA || sc == 0xB6) shift_state &= ~3;
    else if (!(sc & 0x80) && bk_n < 32) {
        char a = sc < sizeof sc_ascii ? sc_ascii[sc] : 0;
        if ((shift_state & 3) && a >= 'a' && a <= 'z') a -= 32;
        bios_keys[bk_n++] = sc << 8 | (uint8_t)a;
    }
    out8(0x20, 0x20);
}

static void callback(int n)
{
    switch (n) {
    case 0x08: bios_timer(); break;
    case 0x09: bios_kbd_irq(); break;
    case 0x10: bios_video(); break;
    case 0x11: cpu.r[AX] = 0x0021; break;
    case 0x12: cpu.r[AX] = 640; break;
    case 0x16: bios_keyboard(); break;
    case 0x1A: if (AH == 0) { cpu.r[CX] = rw(0x46E); cpu.r[DX] = rw(0x46C); AL = 0; } break;
    case 0x21: dos(); break;
    case 0x1C: case 0x23: case 0x24: case 0x1B: break;
    case 0x0A: case 0x0B: case 0x0C: case 0x0D: case 0x0E: case 0x0F: out8(0x20, 0x20); break;
    default: break;
    }
}

/* ---------------- setup, loading, running ---------------- */
void pc_init(const char *dir)
{
    snprintf(gamedir, sizeof gamedir, "%s", dir);
    memset(&S, 0, sizeof S);
    vmode = 3; joy_buttons = 0xF0; joy_x = joy_y = 40;
    next_frame_us = FRAME_US - RETRACE_US;
    cpu.memory = mem;
    cpu.in8 = in8; cpu.out8 = out8; cpu.callback = callback;
    cpu.rd = vga_rd; cpu.wr = vga_wr; cpu.io_lo = 0xA0000; cpu.io_hi = 0xC0000;
    for (int n = 0; n < 256; n++) {
        uint32_t a = 0xF0000 + n * 4;
        mem[a] = 0x0F; mem[a + 1] = n; mem[a + 2] = 0xCF;
        mem[n * 4] = (n * 4) & 0xFF; mem[n * 4 + 1] = (n * 4) >> 8; mem[n * 4 + 2] = 0x00; mem[n * 4 + 3] = 0xF0;
    }
    mem[0x410] = 0x21; mem[0x413] = 640 & 0xFF; mem[0x414] = 640 >> 8;
    mem[0x463] = 0xD4; mem[0x464] = 0x03;          /* CRTC base port */
    mem[0x44A] = 80; mem[0x484] = 24; mem[0x487] = 0x60; mem[0x488] = 0x09;
    mem[0xFFFFE] = 0xFF;            /* PC machine id */
    pic_mask = 0xB8;                /* timer, keyboard on */
    pit0_next = pit_period_us(0);
    set_mode(3);
    cpu_reset();
}

int pc_load(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 1;
    static uint8_t buf[0x100000];
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    if (n < 28 || buf[0] != 'M' || buf[1] != 'Z') return 2;
    uint16_t lastp = buf[2] | buf[3] << 8, pages = buf[4] | buf[5] << 8, nrel = buf[6] | buf[7] << 8;
    uint16_t hdrp = buf[8] | buf[9] << 8, minal = buf[10] | buf[11] << 8, maxal = buf[12] | buf[13] << 8;
    uint16_t ss = buf[14] | buf[15] << 8, sp = buf[16] | buf[17] << 8, ip = buf[20] | buf[21] << 8, cs = buf[22] | buf[23] << 8;
    uint16_t relo = buf[24] | buf[25] << 8;
    size_t size = (pages - 1) * 512 + (lastp ? lastp : 512) - hdrp * 16;
    uint16_t paras = (size + 15) / 16 + 0x10;
    uint16_t want = paras + (maxal > minal ? maxal : minal);
    mem_init(0x0800);
    uint16_t largest;
    if (!mem_alloc(want, &psp_seg, &largest)) { if (!mem_alloc(largest, &psp_seg, &largest)) return 3; }
    uint16_t load = psp_seg + 0x10;
    pc_load_seg = load;
    memcpy(mem + load * 16, buf + hdrp * 16, size);
    for (int i = 0; i < nrel; i++) {
        uint16_t o = buf[relo + i * 4] | buf[relo + i * 4 + 1] << 8, s = buf[relo + i * 4 + 2] | buf[relo + i * 4 + 3] << 8;
        uint32_t a = (load + s) * 16 + o;
        uint16_t v = mem[a] | mem[a + 1] << 8; v += load;
        mem[a] = v; mem[a + 1] = v >> 8;
    }
    uint32_t p = psp_seg * 16;
    mem[p] = 0xCD; mem[p + 1] = 0x20;
    mem[p + 2] = (MEM_TOP) & 0xFF; mem[p + 3] = MEM_TOP >> 8;
    mem[p + 0x80] = 0; mem[p + 0x81] = 0x0D;
    cpu.s[CS] = cs + load; cpu.ip = ip; cpu.s[SS] = ss + load; cpu.r[SP] = sp;
    cpu.s[DS] = cpu.s[ES] = psp_seg;
    cpu.flags = 0xF202;
    return 0;
}

int pc_exited(void) { return exited; }
void pc_joystick(int x, int y, int b1, int b2)
{
    joy_x = 40 + x * 30; joy_y = 40 + y * 30;
    joy_buttons = 0xC0 | (b1 ? 0 : 0x10) | (b2 ? 0 : 0x20);
}
uint64_t pc_frame(void) { return frame_no; }
int pc_video_mode(void) { return vmode; }



void pc_service(void)
{
    double t = now_us();
    if (t >= pit0_next) { irq(0); pit0_next += pit_period_us(0); if (pit0_next < t) pit0_next = t + pit_period_us(0); }
    if (kq_n && !(pic_irr & 2) && !(pic_isr & 2)) {
        port60 = kq[0]; memmove(kq, kq + 1, --kq_n); irq(1);
    }
    check_irqs();
    /* a frame ends: the host shows it and gives the next frame's input, wherever the game is */
    if (t >= next_frame_us) {
        next_frame_us += FRAME_US;
        frame_no++;
        if (pc_on_frame) pc_on_frame();
    }
}

/* the BIOS "ROM": every vector points at F000:n*4, which holds 0F n (call the C service n) and
   CF (iret). Run one of those two instructions as the interpreter would (one instruction of time
   each), so BIOS and DOS calls need no interpreter. 0 if CS:IP is not there. */
int pc_rom_step(void)
{
    if (cpu.s[CS] != 0xF000 || cpu.ip >= 0x400) return 0;
    uint32_t a = 0xF0000 + cpu.ip;
    if (mem[a] == 0x0F) { cpu.icount++; cpu.ip += 2; callback(mem[a + 1]); return 1; }
    if (mem[a] == 0xCF) {
        cpu.icount++;
        cpu.ip = rw(LIN(cpu.s[SS], cpu.r[SP])); cpu.s[CS] = rw(LIN(cpu.s[SS], cpu.r[SP] + 2));
        cpu.flags = (rw(LIN(cpu.s[SS], cpu.r[SP] + 4)) & 0x0FD5) | 0xF002;
        cpu.r[SP] += 6;
        return 1;
    }
    return 0;
}

void pc_step(void)
{
    if (!pc_rom_step()) cpu_step();
}

void pc_run_us(double us)
{
    double end = now_us() + us;
    while (now_us() < end && !exited) {
        if (cpu.halted) { cpu.icount += 8; pc_service(); continue; }
        if (pc_hook && pc_hook()) { pc_service(); continue; }
        pc_step();
        pc_service();
    }
}

int (*pc_hook)(void);
static uint32_t prof[0x10000]; static int prof_on = -1;
void pc_prof_dump(void)
{
    if (prof_on != 1) return;
    for (int k = 0; k < 15; k++) { int best = 0; for (int i = 1; i < 0x10000; i++) if (prof[i] > prof[best]) best = i; if (!prof[best]) break; fprintf(stderr, "prof %04X: %u\n", best, prof[best]); prof[best] = 0; }
}
int pc_run_frame(void)
{
    if (prof_on < 0) prof_on = getenv("RIG_PROF") != NULL;
    uint64_t f0 = frame_no;
    while (frame_no == f0 && !exited) {
        if (cpu.halted) { cpu.icount += 8; pc_service(); continue; }
        if (prof_on && !(cpu.icount & 255)) prof[cpu.ip]++;
        if (pc_hook && pc_hook()) { pc_service(); continue; }
        pc_step();
        pc_service();
    }
    return !exited;
}

/* ---------------- output ---------------- */
static void ega_rgb(uint8_t c, uint8_t *o)
{
    o[0] = ((c >> 2) & 1) * 0xAA + ((c >> 5) & 1) * 0x55;
    o[1] = ((c >> 1) & 1) * 0xAA + ((c >> 4) & 1) * 0x55;
    o[2] = ((c >> 0) & 1) * 0xAA + ((c >> 3) & 1) * 0x55;
}

void pc_render(uint8_t *rgb)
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

void pc_attrs(void)
{
    for (int y = 0; y < 25; y++) { int any = 0; for (int x = 0; x < 80; x++) { uint8_t a = mem[0xB8000 + (y * 80 + x) * 2 + 1]; if (a != 7) any = 1; } if (!any) continue; printf("%2d: ", y); for (int x = 24; x < 64; x++) printf("%X", mem[0xB8000 + (y * 80 + x) * 2 + 1] >> 4); printf("  "); for (int x = 24; x < 64; x++) printf("%X", mem[0xB8000 + (y * 80 + x) * 2 + 1] & 15); printf("\n"); }
}

void pc_text(char *out)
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

void pc_debug(void)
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

/* ---------------- snapshots ---------------- */
void *pc_snap_new(void) { return malloc(sizeof(Machine)); }
void pc_snap_take(void *m)
{
    S.cpu = cpu;
    for (int i = 0; i < 32; i++) S.fpos[i] = files[i] ? ftell(files[i]) : -1;
    memcpy(m, &S, sizeof S);
}
void pc_snap_put(const void *m)
{
    memcpy(&S, m, sizeof S);
    cpu.icount = S.cpu.icount; memcpy(cpu.r, S.cpu.r, sizeof cpu.r); memcpy(cpu.s, S.cpu.s, sizeof cpu.s);
    cpu.ip = S.cpu.ip; cpu.flags = S.cpu.flags; cpu.halted = S.cpu.halted;
    for (int i = 0; i < 32; i++) if (files[i] && S.fpos[i] >= 0) fseek(files[i], S.fpos[i], SEEK_SET);
}

/* compare the current machine with a snapshot; prints up to `max` differences, returns how many */
int pc_snap_diff(const void *ref, uint16_t flag_mask, int max)
{
    const Machine *b = ref;
    int n = 0;
    S.cpu = cpu;
    static const char *rn[] = { "ax", "cx", "dx", "bx", "sp", "bp", "si", "di" }, *sn[] = { "es", "cs", "ss", "ds" };
#define REPORT(...) do { if (n++ < max) fprintf(stderr, "    " __VA_ARGS__); } while (0)
    for (int i = 0; i < 8; i++) if (cpu.r[i] != b->cpu.r[i]) REPORT("%s %04X, original %04X\n", rn[i], cpu.r[i], b->cpu.r[i]);
    for (int i = 0; i < 4; i++) if (cpu.s[i] != b->cpu.s[i]) REPORT("%s %04X, original %04X\n", sn[i], cpu.s[i], b->cpu.s[i]);
    if (cpu.ip != b->cpu.ip) REPORT("ip %04X, original %04X\n", cpu.ip, b->cpu.ip);
    if ((cpu.flags ^ b->cpu.flags) & flag_mask) REPORT("flags %04X, original %04X\n", cpu.flags & flag_mask, b->cpu.flags & flag_mask);
    uint32_t stk = LIN(b->cpu.s[SS], b->cpu.r[SP]);            /* below the stack pointer is dead */
    for (uint32_t a = 0; a < 0x100000; a++)
        if (S.mem[a] != b->mem[a] && !(a < stk && a + 0x1000 >= stk)) { REPORT("mem %05X %02X, original %02X\n", a, S.mem[a], b->mem[a]); }
    for (int p = 0; p < 4; p++)
        for (int a = 0; a < 0x10000; a++)
            if (S.plane[p][a] != b->plane[p][a]) REPORT("plane %d %04X %02X, original %02X\n", p, a, S.plane[p][a], b->plane[p][a]);
    if (memcmp(S.latch, b->latch, 4)) REPORT("EGA latches\n");
    if (memcmp(S.seq, b->seq, sizeof S.seq) || memcmp(S.gc, b->gc, sizeof S.gc) || memcmp(S.crtc, b->crtc, sizeof S.crtc) ||
        memcmp(S.attr, b->attr, sizeof S.attr) || S.seq_idx != b->seq_idx || S.gc_idx != b->gc_idx || S.crtc_idx != b->crtc_idx ||
        S.attr_idx != b->attr_idx || S.attr_ff != b->attr_ff) REPORT("EGA registers\n");
    if (memcmp(S.pit_div, b->pit_div, sizeof S.pit_div) || S.port61 != b->port61) REPORT("timer or speaker\n");
    if (S.pic_mask != b->pic_mask || S.pic_isr != b->pic_isr || S.pic_irr != b->pic_irr) REPORT("PIC\n");
    if (S.kq_n != b->kq_n || S.port60 != b->port60 || S.bk_n != b->bk_n) REPORT("keyboard\n");
    if (S.vmode != b->vmode) REPORT("video mode\n");
    if (S.nblocks != b->nblocks || memcmp(S.blocks, b->blocks, sizeof S.blocks)) REPORT("DOS memory\n");
    for (int i = 0; i < 32; i++) if (files[i] && ftell(files[i]) != b->fpos[i]) REPORT("file %d position\n", i);
    if (S.exited != b->exited) REPORT("exit\n");
#undef REPORT
    return n;
}
uint8_t *pc_mem(void) { return S.mem; }
