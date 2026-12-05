/* cpu.c - 8086 interpreter (with the 80186 additions) for the test rig.
 * Only what real-mode DOS games need: no protected mode, no FPU. Opcode 0F nn calls back
 * into C (the rig's BIOS and DOS live behind those). */
#include "cpu.h"
#include <stdio.h>
#include <stdlib.h>

Cpu cpu;

static int seg_ovr;      /* -1 or ES/CS/SS/DS */
static int rep;          /* 0, 0xF2, 0xF3 */
static uint16_t ip0;

uint8_t rb(uint32_t a)
{
    a &= 0xFFFFF;
    if (cpu.rd && a >= cpu.io_lo && a < cpu.io_hi) return cpu.rd(a);
    return cpu.memory[a];
}
uint64_t cpu_writes;
void wb(uint32_t a, uint8_t v)
{
    a &= 0xFFFFF;
    cpu_writes++;
    if (cpu.wr && a >= cpu.io_lo && a < cpu.io_hi) { cpu.wr(a, v); return; }
    if (a >= 0xF0000) return;                    /* ROM */
    cpu.memory[a] = v;
}
uint16_t rw(uint32_t a) { return rb(a) | rb(a + 1) << 8; }
void ww(uint32_t a, uint16_t v) { wb(a, v); wb(a + 1, v >> 8); }

static uint8_t fetch8(void) { uint8_t v = rb(LIN(cpu.s[CS], cpu.ip)); cpu.ip++; return v; }
static uint16_t fetch16(void) { uint16_t v = fetch8(); return v | fetch8() << 8; }

static void push(uint16_t v) { cpu.r[SP] -= 2; ww(LIN(cpu.s[SS], cpu.r[SP]), v); }
static uint16_t pop(void) { uint16_t v = rw(LIN(cpu.s[SS], cpu.r[SP])); cpu.r[SP] += 2; return v; }

static uint8_t *r8p(int n) { return n < 4 ? (uint8_t *)&cpu.r[n] : (uint8_t *)&cpu.r[n - 4] + 1; }

/* ---- flags ---- */
static int parity(uint8_t v) { v ^= v >> 4; v ^= v >> 2; v ^= v >> 1; return !(v & 1); }
static void setf(uint16_t f, int on) { if (on) cpu.flags |= f; else cpu.flags &= ~f; }
static void szp8(uint8_t v) { setf(F_ZF, !v); setf(F_SF, v & 0x80); setf(F_PF, parity(v)); }
static void szp16(uint16_t v) { setf(F_ZF, !v); setf(F_SF, v & 0x8000); setf(F_PF, parity(v)); }

static uint32_t alu(int op, uint32_t a, uint32_t b, int w)
{
    uint32_t m = w ? 0xFFFF : 0xFF, sb = w ? 0x8000 : 0x80, r = 0;
    int c = cpu.flags & F_CF ? 1 : 0;
    switch (op) {
    case 0: case 2: /* add adc */
        if (op == 0) c = 0;
        r = a + b + c;
        setf(F_CF, r > m);
        setf(F_OF, (~(a ^ b) & (a ^ r)) & sb);
        setf(F_AF, (a ^ b ^ r) & 0x10);
        break;
    case 5: case 3: case 7: /* sub sbb cmp */
        if (op != 3) c = 0;
        r = a - b - c;
        setf(F_CF, (uint32_t)b + c > a);
        setf(F_OF, ((a ^ b) & (a ^ r)) & sb);
        setf(F_AF, (a ^ b ^ r) & 0x10);
        break;
    case 1: r = a | b; goto logic;
    case 4: r = a & b; goto logic;
    case 6: r = a ^ b;
    logic:
        setf(F_CF, 0); setf(F_OF, 0); setf(F_AF, 0);
        break;
    }
    r &= m;
    if (w) szp16(r); else szp8(r);
    return r;
}

/* ---- modrm ---- */
static int mod, reg, rm;
static uint32_t ea;
static int ea_reg;          /* operand is a register */

static void modrm(void)
{
    uint8_t b = fetch8();
    mod = b >> 6; reg = (b >> 3) & 7; rm = b & 7;
    if (mod == 3) { ea_reg = 1; return; }
    ea_reg = 0;
    uint16_t off = 0; int seg = DS;
    switch (rm) {
    case 0: off = cpu.r[BX] + cpu.r[SI]; break;
    case 1: off = cpu.r[BX] + cpu.r[DI]; break;
    case 2: off = cpu.r[BP] + cpu.r[SI]; seg = SS; break;
    case 3: off = cpu.r[BP] + cpu.r[DI]; seg = SS; break;
    case 4: off = cpu.r[SI]; break;
    case 5: off = cpu.r[DI]; break;
    case 6: if (mod == 0) off = fetch16(); else { off = cpu.r[BP]; seg = SS; } break;
    case 7: off = cpu.r[BX]; break;
    }
    if (mod == 1) off += (int8_t)fetch8();
    else if (mod == 2) off += fetch16();
    if (seg_ovr >= 0) seg = seg_ovr;
    ea = ((uint32_t)cpu.s[seg] << 16) | off;  /* seg:off packed */
}
static uint32_t ea_lin(int add) { return LIN(ea >> 16, (uint16_t)((ea & 0xFFFF) + add)); }
static uint8_t get_rm8(void) { return ea_reg ? *r8p(rm) : rb(ea_lin(0)); }
static uint16_t get_rm16(void) { return ea_reg ? cpu.r[rm] : (rb(ea_lin(0)) | rb(ea_lin(1)) << 8); }
static void set_rm8(uint8_t v) { if (ea_reg) *r8p(rm) = v; else wb(ea_lin(0), v); }
static void set_rm16(uint16_t v) { if (ea_reg) cpu.r[rm] = v; else { wb(ea_lin(0), v); wb(ea_lin(1), v >> 8); } }

static uint16_t dseg(void) { return cpu.s[seg_ovr >= 0 ? seg_ovr : DS]; }

/* ---- shifts and rotates ---- */
static uint32_t shift(int op, uint32_t v, int n, int w)
{
    uint32_t sb = w ? 0x8000 : 0x80, m = w ? 0xFFFF : 0xFF;
    int bits = w ? 16 : 8;
    uint32_t v0 = v;
    if (!n) return v;
    for (int i = 0; i < n; i++) {
        int cf = cpu.flags & F_CF ? 1 : 0, out;
        switch (op) {
        case 0: out = !!(v & sb); v = ((v << 1) | out) & m; setf(F_CF, out); break;          /* rol */
        case 1: out = v & 1; v = (v >> 1) | (out ? sb : 0); setf(F_CF, out); break;           /* ror */
        case 2: out = !!(v & sb); v = ((v << 1) | cf) & m; setf(F_CF, out); break;           /* rcl */
        case 3: out = v & 1; v = (v >> 1) | (cf ? sb : 0); setf(F_CF, out); break;            /* rcr */
        case 4: case 6: out = !!(v & sb); v = (v << 1) & m; setf(F_CF, out); break;          /* shl */
        case 5: out = v & 1; v >>= 1; setf(F_CF, out); break;                                 /* shr */
        case 7: out = v & 1; v = (v >> 1) | (v & sb); setf(F_CF, out); break;                 /* sar */
        }
    }
    (void)bits;
    switch (op) {
    case 0: case 2: setf(F_OF, !!(v & sb) ^ !!(cpu.flags & F_CF)); break;
    case 1: case 3: setf(F_OF, !!(v & sb) ^ !!(v & (sb >> 1))); break;
    case 4: case 6: setf(F_OF, !!(v & sb) ^ !!(cpu.flags & F_CF)); goto szp;
    case 5: setf(F_OF, v0 & sb); goto szp;
    case 7: setf(F_OF, 0);
    szp: if (w) szp16(v); else szp8(v); break;
    }
    return v;
}

void cpu_interrupt(int n)
{
    push(cpu.flags);
    push(cpu.s[CS]);
    push(cpu.ip);
    cpu.flags &= ~(F_IF | F_TF);
    cpu.ip = rw(n * 4);
    cpu.s[CS] = rw(n * 4 + 2);
    cpu.halted = 0;
}

static void bad(uint8_t op)
{
    fprintf(stderr, "cpu: unknown opcode %02X at %04X:%04X\n", op, cpu.s[CS], ip0);
    exit(3);
}

/* ---- string instructions ---- */
static void string_op(uint8_t op)
{
    int w = op & 1, d = cpu.flags & F_DF ? -(1 + w) : (1 + w);
    uint16_t src = dseg();
    for (;;) {
        if (rep && !cpu.r[CX]) return;
        switch (op) {
        case 0xA4: case 0xA5:
            if (w) ww(LIN(cpu.s[ES], cpu.r[DI]), rw(LIN(src, cpu.r[SI])));
            else wb(LIN(cpu.s[ES], cpu.r[DI]), rb(LIN(src, cpu.r[SI])));
            cpu.r[SI] += d; cpu.r[DI] += d; break;
        case 0xA6: case 0xA7:
            if (w) alu(7, rw(LIN(src, cpu.r[SI])), rw(LIN(cpu.s[ES], cpu.r[DI])), 1);
            else alu(7, rb(LIN(src, cpu.r[SI])), rb(LIN(cpu.s[ES], cpu.r[DI])), 0);
            cpu.r[SI] += d; cpu.r[DI] += d; break;
        case 0xAA: case 0xAB:
            if (w) ww(LIN(cpu.s[ES], cpu.r[DI]), cpu.r[AX]); else wb(LIN(cpu.s[ES], cpu.r[DI]), AL);
            cpu.r[DI] += d; break;
        case 0xAC: case 0xAD:
            if (w) cpu.r[AX] = rw(LIN(src, cpu.r[SI])); else AL = rb(LIN(src, cpu.r[SI]));
            cpu.r[SI] += d; break;
        case 0xAE: case 0xAF:
            if (w) alu(7, cpu.r[AX], rw(LIN(cpu.s[ES], cpu.r[DI])), 1);
            else alu(7, AL, rb(LIN(cpu.s[ES], cpu.r[DI])), 0);
            cpu.r[DI] += d; break;
        case 0x6C: case 0x6D:
            wb(LIN(cpu.s[ES], cpu.r[DI]), cpu.in8(cpu.r[DX]));
            if (w) wb(LIN(cpu.s[ES], cpu.r[DI] + 1), cpu.in8(cpu.r[DX] + 1));
            cpu.r[DI] += d; break;
        case 0x6E: case 0x6F:
            cpu.out8(cpu.r[DX], rb(LIN(src, cpu.r[SI])));
            if (w) cpu.out8(cpu.r[DX] + 1, rb(LIN(src, cpu.r[SI] + 1)));
            cpu.r[SI] += d; break;
        }
        if (!rep) return;
        cpu.r[CX]--;
        cpu.icount++;
        if ((op & 0xF6) == 0xA6) {  /* cmps, scas */
            int z = !!(cpu.flags & F_ZF);
            if (rep == 0xF3 && !z) return;
            if (rep == 0xF2 && z) return;
        }
    }
}

static int cond(int c)
{
    uint16_t f = cpu.flags;
    int r;
    switch (c >> 1) {
    case 0: r = f & F_OF; break;
    case 1: r = f & F_CF; break;
    case 2: r = f & F_ZF; break;
    case 3: r = (f & F_CF) || (f & F_ZF); break;
    case 4: r = f & F_SF; break;
    case 5: r = f & F_PF; break;
    case 6: r = !!(f & F_SF) != !!(f & F_OF); break;
    default: r = (f & F_ZF) || (!!(f & F_SF) != !!(f & F_OF)); break;
    }
    return (c & 1) ? !r : !!r;
}

static void out16(uint16_t p, uint16_t v) { cpu.out8(p, v); cpu.out8(p + 1, v >> 8); }
static uint16_t in16(uint16_t p) { return cpu.in8(p) | cpu.in8(p + 1) << 8; }

void cpu_reset(void)
{
    for (int i = 0; i < 8; i++) cpu.r[i] = 0;
    for (int i = 0; i < 4; i++) cpu.s[i] = 0;
    cpu.flags = 0xF002;
    cpu.halted = 0;
}

void cpu_step(void)
{
    seg_ovr = -1; rep = 0;
    ip0 = cpu.ip;
    cpu.icount++;
    uint8_t op;
    for (;;) {
        op = fetch8();
        if (op == 0x26) seg_ovr = ES;
        else if (op == 0x2E) seg_ovr = CS;
        else if (op == 0x36) seg_ovr = SS;
        else if (op == 0x3E) seg_ovr = DS;
        else if (op == 0xF2 || op == 0xF3) rep = op;
        else if (op == 0xF0) ;
        else break;
    }
    uint16_t t16; uint8_t t8; uint32_t t;
    if (op < 0x40 && (op & 7) < 6) {
        int a = op >> 3, w = op & 1;
        switch (op & 7) {
        case 0: modrm(); t = alu(a, get_rm8(), *r8p(reg), 0); if (a != 7) set_rm8(t); break;
        case 1: modrm(); t = alu(a, get_rm16(), cpu.r[reg], 1); if (a != 7) set_rm16(t); break;
        case 2: modrm(); t = alu(a, *r8p(reg), get_rm8(), 0); if (a != 7) *r8p(reg) = t; break;
        case 3: modrm(); t = alu(a, cpu.r[reg], get_rm16(), 1); if (a != 7) cpu.r[reg] = t; break;
        case 4: t = alu(a, AL, fetch8(), 0); if (a != 7) AL = t; break;
        case 5: t = alu(a, cpu.r[AX], fetch16(), 1); if (a != 7) cpu.r[AX] = t; break;
        }
        (void)w;
        return;
    }
    switch (op) {
    case 0x06: push(cpu.s[ES]); break;
    case 0x07: cpu.s[ES] = pop(); break;
    case 0x0E: push(cpu.s[CS]); break;
    case 0x0F: cpu.callback(fetch8()); break;
    case 0x16: push(cpu.s[SS]); break;
    case 0x17: cpu.s[SS] = pop(); break;
    case 0x1E: push(cpu.s[DS]); break;
    case 0x1F: cpu.s[DS] = pop(); break;
    case 0x27: { /* daa */
        uint8_t a = AL; int cf = cpu.flags & F_CF;
        if ((a & 0xF) > 9 || (cpu.flags & F_AF)) { AL += 6; setf(F_AF, 1); } else setf(F_AF, 0);
        if (a > 0x99 || cf) { AL += 0x60; setf(F_CF, 1); } else setf(F_CF, 0);
        szp8(AL); break; }
    case 0x2F: { /* das */
        uint8_t a = AL; int cf = cpu.flags & F_CF;
        if ((a & 0xF) > 9 || (cpu.flags & F_AF)) { AL -= 6; setf(F_AF, 1); } else setf(F_AF, 0);
        if (a > 0x99 || cf) { AL -= 0x60; setf(F_CF, 1); } else setf(F_CF, 0);
        szp8(AL); break; }
    case 0x37: /* aaa */
        if ((AL & 0xF) > 9 || (cpu.flags & F_AF)) { AL += 6; AH++; setf(F_AF, 1); setf(F_CF, 1); }
        else { setf(F_AF, 0); setf(F_CF, 0); }
        AL &= 0xF; break;
    case 0x3F: /* aas */
        if ((AL & 0xF) > 9 || (cpu.flags & F_AF)) { AL -= 6; AH--; setf(F_AF, 1); setf(F_CF, 1); }
        else { setf(F_AF, 0); setf(F_CF, 0); }
        AL &= 0xF; break;
    default:
        if (op >= 0x40 && op <= 0x4F) {   /* inc/dec r16 */
            int cf = cpu.flags & F_CF;
            cpu.r[op & 7] = alu(op < 0x48 ? 0 : 5, cpu.r[op & 7], 1, 1);
            setf(F_CF, cf); break;
        }
        if (op >= 0x50 && op <= 0x57) { push(op == 0x54 ? cpu.r[SP] - 2 : cpu.r[op & 7]); break; }
        if (op >= 0x58 && op <= 0x5F) { cpu.r[op & 7] = pop(); break; }
        if (op >= 0x70 && op <= 0x7F) { int8_t d = fetch8(); if (cond(op & 15)) cpu.ip += d; break; }
        if (op >= 0x91 && op <= 0x97) { t16 = cpu.r[op & 7]; cpu.r[op & 7] = cpu.r[AX]; cpu.r[AX] = t16; break; }
        if (op >= 0xB0 && op <= 0xB7) { *r8p(op & 7) = fetch8(); break; }
        if (op >= 0xB8 && op <= 0xBF) { cpu.r[op & 7] = fetch16(); break; }
        if (op >= 0xD8 && op <= 0xDF) { modrm(); break; }   /* FPU escape: ignored */
        switch (op) {
        case 0x60: { uint16_t sp = cpu.r[SP]; for (int i = 0; i < 8; i++) push(i == SP ? sp : cpu.r[i]); break; }
        case 0x61: for (int i = 7; i >= 0; i--) { t16 = pop(); if (i != SP) cpu.r[i] = t16; } break;
        case 0x68: push(fetch16()); break;
        case 0x6A: push((int8_t)fetch8()); break;
        case 0x69: case 0x6B: {
            modrm(); int32_t a = (int16_t)get_rm16();
            int32_t b = op == 0x69 ? (int16_t)fetch16() : (int8_t)fetch8();
            int32_t r = a * b; cpu.r[reg] = r;
            setf(F_CF, r != (int16_t)r); setf(F_OF, r != (int16_t)r); break; }
        case 0x6C: case 0x6D: case 0x6E: case 0x6F: string_op(op); break;
        case 0x80: case 0x82: modrm(); t8 = fetch8(); t = alu(reg, get_rm8(), t8, 0); if (reg != 7) set_rm8(t); break;
        case 0x81: modrm(); t16 = fetch16(); t = alu(reg, get_rm16(), t16, 1); if (reg != 7) set_rm16(t); break;
        case 0x83: modrm(); t16 = (int8_t)fetch8(); t = alu(reg, get_rm16(), t16, 1); if (reg != 7) set_rm16(t); break;
        case 0x84: modrm(); alu(4, get_rm8(), *r8p(reg), 0); break;
        case 0x85: modrm(); alu(4, get_rm16(), cpu.r[reg], 1); break;
        case 0x86: modrm(); t8 = get_rm8(); set_rm8(*r8p(reg)); *r8p(reg) = t8; break;
        case 0x87: modrm(); t16 = get_rm16(); set_rm16(cpu.r[reg]); cpu.r[reg] = t16; break;
        case 0x88: modrm(); set_rm8(*r8p(reg)); break;
        case 0x89: modrm(); set_rm16(cpu.r[reg]); break;
        case 0x8A: modrm(); *r8p(reg) = get_rm8(); break;
        case 0x8B: modrm(); cpu.r[reg] = get_rm16(); break;
        case 0x8C: modrm(); set_rm16(cpu.s[reg & 3]); break;
        case 0x8D: modrm(); cpu.r[reg] = ea & 0xFFFF; break;
        case 0x8E: modrm(); cpu.s[reg & 3] = get_rm16(); if ((reg & 3) == SS) { cpu_step(); cpu.icount--; } break;
        case 0x8F: modrm(); set_rm16(pop()); break;
        case 0x90: break;
        case 0x98: cpu.r[AX] = (int8_t)AL; break;
        case 0x99: cpu.r[DX] = (cpu.r[AX] & 0x8000) ? 0xFFFF : 0; break;
        case 0x9A: { uint16_t o = fetch16(), s = fetch16(); push(cpu.s[CS]); push(cpu.ip); cpu.s[CS] = s; cpu.ip = o; break; }
        case 0x9B: break;
        case 0x9C: push(cpu.flags | 0xF002); break;
        case 0x9D: cpu.flags = (pop() & 0x0FD5) | 0xF002; break;
        case 0x9E: cpu.flags = (cpu.flags & 0xFF00) | (AH & 0xD5) | 2; break;
        case 0x9F: AH = cpu.flags; break;
        case 0xA0: AL = rb(LIN(dseg(), fetch16())); break;
        case 0xA1: cpu.r[AX] = rw(LIN(dseg(), fetch16())); break;
        case 0xA2: wb(LIN(dseg(), fetch16()), AL); break;
        case 0xA3: { uint16_t o = fetch16(); wb(LIN(dseg(), o), AL); wb(LIN(dseg(), o + 1), AH); break; }
        case 0xA4: case 0xA5: case 0xA6: case 0xA7: case 0xAA: case 0xAB: case 0xAC: case 0xAD: case 0xAE: case 0xAF:
            string_op(op); break;
        case 0xA8: alu(4, AL, fetch8(), 0); break;
        case 0xA9: alu(4, cpu.r[AX], fetch16(), 1); break;
        case 0xC0: case 0xC1: case 0xD0: case 0xD1: case 0xD2: case 0xD3: {
            modrm();
            int w = op & 1;
            int n = op <= 0xC1 ? fetch8() : (op <= 0xD1 ? 1 : (cpu.r[CX] & 0xFF));
            if (op <= 0xC1) n &= 31;
            if (w) set_rm16(shift(reg, get_rm16(), n, 1)); else set_rm8(shift(reg, get_rm8(), n, 0));
            break; }
        case 0xC2: t16 = fetch16(); cpu.ip = pop(); cpu.r[SP] += t16; break;
        case 0xC3: cpu.ip = pop(); break;
        case 0xC4: case 0xC5: modrm(); cpu.r[reg] = rw(ea_lin(0)); cpu.s[op == 0xC4 ? ES : DS] = rw(ea_lin(2)); break;
        case 0xC6: modrm(); set_rm8(fetch8()); break;
        case 0xC7: modrm(); set_rm16(fetch16()); break;
        case 0xC8: { uint16_t sz = fetch16(); uint8_t lv = fetch8(); push(cpu.r[BP]); uint16_t fp = cpu.r[SP];
            for (int i = 1; i < lv; i++) { cpu.r[BP] -= 2; push(rw(LIN(cpu.s[SS], cpu.r[BP]))); }
            if (lv) push(fp);
            cpu.r[BP] = fp; cpu.r[SP] -= sz; break; }
        case 0xC9: cpu.r[SP] = cpu.r[BP]; cpu.r[BP] = pop(); break;
        case 0xCA: t16 = fetch16(); cpu.ip = pop(); cpu.s[CS] = pop(); cpu.r[SP] += t16; break;
        case 0xCB: cpu.ip = pop(); cpu.s[CS] = pop(); break;
        case 0xCC: cpu_interrupt(3); break;
        case 0xCD: t8 = fetch8(); cpu_interrupt(t8); break;
        case 0xCE: if (cpu.flags & F_OF) cpu_interrupt(4); break;
        case 0xCF: cpu.ip = pop(); cpu.s[CS] = pop(); cpu.flags = (pop() & 0x0FD5) | 0xF002; break;
        case 0xD4: { t8 = fetch8(); if (!t8) { cpu_interrupt(0); break; } AH = AL / t8; AL %= t8; szp8(AL); break; }
        case 0xD5: { t8 = fetch8(); AL = AL + AH * t8; AH = 0; szp8(AL); break; }
        case 0xD6: AL = (cpu.flags & F_CF) ? 0xFF : 0; break;
        case 0xD7: AL = rb(LIN(dseg(), cpu.r[BX] + AL)); break;
        case 0xE0: case 0xE1: case 0xE2: {
            int8_t d = fetch8(); cpu.r[CX]--;
            int z = !!(cpu.flags & F_ZF);
            if (cpu.r[CX] && (op == 0xE2 || (op == 0xE1 && z) || (op == 0xE0 && !z))) cpu.ip += d;
            break; }
        case 0xE3: { int8_t d = fetch8(); if (!cpu.r[CX]) cpu.ip += d; break; }
        case 0xE4: AL = cpu.in8(fetch8()); break;
        case 0xE5: cpu.r[AX] = in16(fetch8()); break;
        case 0xE6: cpu.out8(fetch8(), AL); break;
        case 0xE7: out16(fetch8(), cpu.r[AX]); break;
        case 0xE8: t16 = fetch16(); push(cpu.ip); cpu.ip += t16; break;
        case 0xE9: t16 = fetch16(); cpu.ip += t16; break;
        case 0xEA: { uint16_t o = fetch16(), s = fetch16(); cpu.ip = o; cpu.s[CS] = s; break; }
        case 0xEB: { int8_t d = fetch8(); cpu.ip += d; break; }
        case 0xEC: AL = cpu.in8(cpu.r[DX]); break;
        case 0xED: cpu.r[AX] = in16(cpu.r[DX]); break;
        case 0xEE: cpu.out8(cpu.r[DX], AL); break;
        case 0xEF: out16(cpu.r[DX], cpu.r[AX]); break;
        case 0xF4: cpu.halted = 1; break;
        case 0xF5: cpu.flags ^= F_CF; break;
        case 0xF6: case 0xF7: {
            int w = op & 1;
            modrm();
            switch (reg) {
            case 0: case 1: if (w) alu(4, get_rm16(), fetch16(), 1); else alu(4, get_rm8(), fetch8(), 0); break;
            case 2: if (w) set_rm16(~get_rm16()); else set_rm8(~get_rm8()); break;
            case 3: if (w) set_rm16(alu(5, 0, get_rm16(), 1)); else set_rm8(alu(5, 0, get_rm8(), 0)); break;
            case 4: if (w) { uint32_t r = (uint32_t)cpu.r[AX] * get_rm16(); cpu.r[AX] = r; cpu.r[DX] = r >> 16; setf(F_CF, r >> 16); setf(F_OF, r >> 16); }
                    else { uint16_t r = AL * get_rm8(); cpu.r[AX] = r; setf(F_CF, r >> 8); setf(F_OF, r >> 8); }
                    break;
            case 5: if (w) { int32_t r = (int32_t)(int16_t)cpu.r[AX] * (int16_t)get_rm16(); cpu.r[AX] = r; cpu.r[DX] = (uint32_t)r >> 16; setf(F_CF, r != (int16_t)r); setf(F_OF, r != (int16_t)r); }
                    else { int16_t r = (int8_t)AL * (int8_t)get_rm8(); cpu.r[AX] = r; setf(F_CF, r != (int8_t)r); setf(F_OF, r != (int8_t)r); }
                    break;
            case 6: if (w) { uint32_t n = (uint32_t)cpu.r[DX] << 16 | cpu.r[AX]; uint16_t d = get_rm16();
                        if (!d || n / d > 0xFFFF) { cpu.ip = ip0; cpu_interrupt(0); break; }
                        cpu.r[AX] = n / d; cpu.r[DX] = n % d; }
                    else { uint16_t n = cpu.r[AX]; uint8_t d = get_rm8();
                        if (!d || n / d > 0xFF) { cpu.ip = ip0; cpu_interrupt(0); break; }
                        AL = n / d; AH = n % d; }
                    break;
            case 7: if (w) { int32_t n = (int32_t)((uint32_t)cpu.r[DX] << 16 | cpu.r[AX]); int16_t d = get_rm16();
                        if (!d || n / d > 32767 || n / d < -32768) { cpu.ip = ip0; cpu_interrupt(0); break; }
                        cpu.r[AX] = n / d; cpu.r[DX] = n % d; }
                    else { int16_t n = cpu.r[AX]; int8_t d = get_rm8();
                        if (!d || n / d > 127 || n / d < -128) { cpu.ip = ip0; cpu_interrupt(0); break; }
                        AL = n / d; AH = n % d; }
                    break;
            }
            break; }
        case 0xF8: setf(F_CF, 0); break;
        case 0xF9: setf(F_CF, 1); break;
        case 0xFA: setf(F_IF, 0); break;
        case 0xFB: setf(F_IF, 1); break;
        case 0xFC: setf(F_DF, 0); break;
        case 0xFD: setf(F_DF, 1); break;
        case 0xFE: {
            modrm(); int cf = cpu.flags & F_CF;
            if (reg == 0) set_rm8(alu(0, get_rm8(), 1, 0));
            else if (reg == 1) set_rm8(alu(5, get_rm8(), 1, 0));
            else bad(op);
            setf(F_CF, cf); break; }
        case 0xFF: {
            modrm(); int cf = cpu.flags & F_CF;
            switch (reg) {
            case 0: set_rm16(alu(0, get_rm16(), 1, 1)); setf(F_CF, cf); break;
            case 1: set_rm16(alu(5, get_rm16(), 1, 1)); setf(F_CF, cf); break;
            case 2: t16 = get_rm16(); push(cpu.ip); cpu.ip = t16; break;
            case 3: { uint16_t o = rw(ea_lin(0)), s = rw(ea_lin(2)); push(cpu.s[CS]); push(cpu.ip); cpu.s[CS] = s; cpu.ip = o; break; }
            case 4: cpu.ip = get_rm16(); break;
            case 5: { uint16_t o = rw(ea_lin(0)), s = rw(ea_lin(2)); cpu.s[CS] = s; cpu.ip = o; break; }
            case 6: push(get_rm16()); break;
            default: bad(op);
            }
            break; }
        default: bad(op);
        }
    }
}
