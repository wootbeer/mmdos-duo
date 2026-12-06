/* dos.c - the BIOS and DOS services in C (dos.h): timer and keyboard interrupts, the keyboard
 * BIOS, the clock, DOS's files, memory blocks, vectors and exit. Ported from the test rig's PC. */
#include "dos.h"
#include "machine.h"
#include "clock.h"
#include "image.h"
#include "files.h"
#include "display/display.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define M eng_m

static const char sc_ascii[] =
    "\0\x1b" "1234567890-=\b\tqwertyuiop[]\r\0asdfghjkl;'`\0\\zxcvbnm,./\0*\0 ";

/* every vector points at F000:n*4, which holds 0F n CF: callback, iret */
void eng_bios_init(void)
{
    uint8_t *mem = M.mem;
    for (int n = 0; n < 256; n++) {
        uint32_t a = 0xF0000 + n * 4;
        mem[a] = 0x0F; mem[a + 1] = n; mem[a + 2] = 0xCF;
        mem[n * 4] = (n * 4) & 0xFF; mem[n * 4 + 1] = (n * 4) >> 8; mem[n * 4 + 2] = 0x00; mem[n * 4 + 3] = 0xF0;
    }
    mem[0x410] = 0x21; mem[0x413] = 640 & 0xFF; mem[0x414] = 640 >> 8;
    mem[0x463] = 0xD4; mem[0x464] = 0x03;          /* CRTC base port */
    mem[0x44A] = 80; mem[0x484] = 24; mem[0x487] = 0x60; mem[0x488] = 0x09;
    mem[0xFFFFE] = 0xFF;            /* PC machine id */
}

int eng_dos_exited(void) { return M.exited; }

/* the caller's flags, on the stack under the stub's return address */
static uint16_t stack_flags_addr(void) { return cpu.r[SP] + 4; }
static void set_cf(int on)
{
    uint32_t a = LIN(cpu.s[SS], stack_flags_addr());
    uint16_t f = rw(a);
    if (on) f |= F_CF; else f &= ~F_CF;
    M.mem[a] = f; M.mem[a + 1] = f >> 8;
}
static void set_zf(int on)
{
    uint32_t a = LIN(cpu.s[SS], stack_flags_addr());
    uint16_t f = rw(a);
    if (on) f |= F_ZF; else f &= ~F_ZF;
    M.mem[a] = f; M.mem[a + 1] = f >> 8;
}

static void bios_keyboard(void)
{
    switch (AH) {
    case 0x00: case 0x10:
        if (!M.bk_n) { cpu.ip -= 2; cpu.flags |= F_IF; return; }   /* the BIOS waits with interrupts on */
        cpu.r[AX] = M.bios_keys[0]; memmove(M.bios_keys, M.bios_keys + 1, --M.bk_n * 2); break;
    case 0x01: case 0x11:
        if (M.bk_n) { cpu.r[AX] = M.bios_keys[0]; set_zf(0); } else set_zf(1);
        break;
    case 0x02: AL = M.shift_state; break;
    }
}

static int trace_dos = -1;
static void dos(void)
{
    uint16_t largest;
    if (trace_dos < 0) trace_dos = getenv("RIG_TRACE") != NULL;
    if (trace_dos) fprintf(stderr, "[%.0f ms] int21 ax=%04X bx=%04X cx=%04X dx=%04X ds=%04X\n", eng_clock_us() / 1000, cpu.r[AX], cpu.r[BX], cpu.r[CX], cpu.r[DX], cpu.s[DS]);
    switch (AH) {
    case 0x02: putchar(cpu.r[DX] & 0xFF); break;
    case 0x09: { uint32_t a = LIN(cpu.s[DS], cpu.r[DX]); while (rb(a) != '$') putchar(rb(a++)); break; }
    case 0x19: AL = 2; break;
    case 0x1A: break;
    case 0x25: ww(AL * 4, cpu.r[DX]); ww(AL * 4 + 2, cpu.s[DS]); break;
    case 0x2A: cpu.r[CX] = 1992; cpu.r[DX] = 0x0801; AL = 6; break;
    case 0x2C: {
        uint64_t cs = (uint64_t)(eng_clock_us() / 10000);
        cpu.r[CX] = (uint16_t)((12 + cs / 360000 % 24) << 8 | (cs / 6000 % 60));
        cpu.r[DX] = (uint16_t)((cs / 100 % 60) << 8 | (cs % 100)); break; }
    case 0x30: cpu.r[AX] = 0x1E03; break;
    case 0x35: cpu.r[BX] = rw(AL * 4); cpu.s[ES] = rw(AL * 4 + 2); break;
    case 0x3D: {
        char name[128]; uint32_t a = LIN(cpu.s[DS], cpu.r[DX]); int i;
        for (i = 0; i < 127 && rb(a + i); i++) name[i] = rb(a + i);
        name[i] = 0;
        int h = eng_files_open(name, (AL & 3) ? "r+b" : "rb");
        if (h < 0) { fprintf(stderr, "dos: cannot open %s\n", name); cpu.r[AX] = 2; set_cf(1); break; }
        cpu.r[AX] = h; set_cf(0); break; }
    case 0x3E: eng_files_close(cpu.r[BX]); set_cf(0); break;
    case 0x3F: {
        FILE *f = eng_files_get(cpu.r[BX]);
        if (!f) { cpu.r[AX] = 6; set_cf(1); break; }
        uint16_t n = cpu.r[CX], got = 0; uint8_t c;
        while (got < n && fread(&c, 1, 1, f) == 1) { wb(LIN(cpu.s[DS], cpu.r[DX] + got), c); got++; }
        cpu.r[AX] = got; set_cf(0); break; }
    case 0x40: {
        uint16_t n = cpu.r[CX];
        if (cpu.r[BX] <= 2) { for (int i = 0; i < n; i++) putchar(rb(LIN(cpu.s[DS], cpu.r[DX] + i))); cpu.r[AX] = n; set_cf(0); break; }
        FILE *f = eng_files_get(cpu.r[BX]);
        if (!f) { cpu.r[AX] = 6; set_cf(1); break; }
        for (int i = 0; i < n; i++) { uint8_t c = rb(LIN(cpu.s[DS], cpu.r[DX] + i)); fwrite(&c, 1, 1, f); }
        cpu.r[AX] = n; set_cf(0); break; }
    case 0x42: {
        FILE *f = eng_files_get(cpu.r[BX]);
        if (!f) { cpu.r[AX] = 6; set_cf(1); break; }
        long off = (long)((uint32_t)cpu.r[CX] << 16 | cpu.r[DX]);
        fseek(f, off, AL == 0 ? SEEK_SET : AL == 1 ? SEEK_CUR : SEEK_END);
        long p = ftell(f); cpu.r[AX] = p; cpu.r[DX] = p >> 16; set_cf(0); break; }
    case 0x48: {
        uint16_t seg;
        if (eng_mem_alloc(cpu.r[BX], &seg, &largest)) { cpu.r[AX] = seg; set_cf(0); }
        else { cpu.r[AX] = 8; cpu.r[BX] = largest; set_cf(1); }
        break; }
    case 0x49: if (eng_mem_free(cpu.s[ES])) set_cf(0); else { cpu.r[AX] = 9; set_cf(1); } break;
    case 0x4A: if (eng_mem_resize(cpu.s[ES], cpu.r[BX], &largest)) set_cf(0); else { cpu.r[AX] = 8; cpu.r[BX] = largest; set_cf(1); } break;
    case 0x4C: M.exited = 1 + AL; cpu.halted = 1; break;
    case 0x0B: AL = M.bk_n ? 0xFF : 0; break;
    default: fprintf(stderr, "int 21h ah=%02X at %04X:%04X\n", AH, rw(LIN(cpu.s[SS], cpu.r[SP] + 2)), rw(LIN(cpu.s[SS], cpu.r[SP])));
    }
}

static void bios_timer(void)
{
    uint32_t t = rw(0x46C) | rw(0x46E) << 16;
    t++; ww(0x46C, t); ww(0x46E, t >> 16);
    eng_pic_out(0x20, 0x20);
}

static void bios_kbd_irq(void)
{
    uint8_t sc = eng_port_in(0x60);
    if (sc == 0x2A || sc == 0x36) M.shift_state |= 3;
    else if (sc == 0xAA || sc == 0xB6) M.shift_state &= ~3;
    else if (!(sc & 0x80) && M.bk_n < 32) {
        char a = sc < sizeof sc_ascii ? sc_ascii[sc] : 0;
        if ((M.shift_state & 3) && a >= 'a' && a <= 'z') a -= 32;
        M.bios_keys[M.bk_n++] = sc << 8 | (uint8_t)a;
    }
    eng_pic_out(0x20, 0x20);
}

void eng_bios_call(int n)
{
    switch (n) {
    case 0x08: bios_timer(); break;
    case 0x09: bios_kbd_irq(); break;
    case 0x10: eng_display_bios(); break;
    case 0x11: cpu.r[AX] = 0x0021; break;
    case 0x12: cpu.r[AX] = 640; break;
    case 0x16: bios_keyboard(); break;
    case 0x1A: if (AH == 0) { cpu.r[CX] = rw(0x46E); cpu.r[DX] = rw(0x46C); AL = 0; } break;
    case 0x21: dos(); break;
    case 0x1C: case 0x23: case 0x24: case 0x1B: break;
    case 0x0A: case 0x0B: case 0x0C: case 0x0D: case 0x0E: case 0x0F: eng_pic_out(0x20, 0x20); break;
    default: break;
    }
}

/* the BIOS "ROM": every vector points at F000:n*4, which holds 0F n (call the C service n) and
   CF (iret). Run one of those two instructions as the interpreter would (one instruction of time
   each), so BIOS and DOS calls need no interpreter. 0 if CS:IP is not there. */
int eng_rom_step(void)
{
    if (cpu.s[CS] != 0xF000 || cpu.ip >= 0x400) return 0;
    uint32_t a = 0xF0000 + cpu.ip;
    if (M.mem[a] == 0x0F) { eng_icount++; cpu.ip += 2; eng_bios_call(M.mem[a + 1]); return 1; }
    if (M.mem[a] == 0xCF) {
        eng_icount++;
        cpu.ip = rw(LIN(cpu.s[SS], cpu.r[SP])); cpu.s[CS] = rw(LIN(cpu.s[SS], cpu.r[SP] + 2));
        cpu.flags = (rw(LIN(cpu.s[SS], cpu.r[SP] + 4)) & 0x0FD5) | 0xF002;
        cpu.r[SP] += 6;
        return 1;
    }
    return 0;
}

void (*eng_interpreter)(void);

void eng_step(void)
{
    if (eng_rom_step()) return;
    if (eng_interpreter) { eng_interpreter(); return; }
    fprintf(stderr, "no 8086 interpreter in this build: original code reached at %04X:%04X\n", cpu.s[CS], cpu.ip);
    exit(3);
}
