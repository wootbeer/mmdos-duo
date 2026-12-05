/* lift.c - runs the converted C routines in place of the original code, or checks them.
 *
 * Mode C (-c): when the CPU reaches the start of a routine that has a C version, the C runs
 * instead and the routine's return is done for it.
 * Mode verify (-v): the machine is saved, the original routine runs to its return (no
 * interrupts meanwhile), the result is saved, the machine goes back, the C version runs, and
 * the two results are compared: registers, CF/ZF (all flags with -vf), memory, EGA, timer,
 * keyboard, DOS memory and files. Then the run carries on from the original's result.
 */
#include "../game/x86.h"
#include "pc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint16_t game_dseg;
static uint16_t code_seg;
static const Lifted *by_off[65536];
static int mode;                 /* 0 off, 1 C, 2 verify */
static int busy;                 /* running original code for a check: no C */
static int verifying;            /* running C for a check: no nested checks, no interrupts */
static uint16_t flag_mask = F_CF | F_ZF;
static int limit = 100;          /* checks per routine */
static int checks[65536], fails[65536];
static void *snap_a, *snap_b;

#define SENTINEL 0xFFFF          /* return address no game code uses */

static void do_return(int how)
{
    cpu.ip = pop16();
    if (how >= RET_FAR) cpu.s[CS] = pop16();
    if (how == RET_IRET) cpu.flags = (pop16() & 0x0FD5) | 0xF002;
}

static int jumped;                /* the routine left with jmp_far */
static int hook(void);

static void run_c(const Lifted *l)
{
    jumped = 0;
    l->fn();
    if (!jumped) do_return(l->ret);
}

void jmp_far(uint16_t seg, uint16_t off) { cpu.s[CS] = seg; cpu.ip = off; jumped = 1; }

static void verify(const Lifted *l)
{
    uint16_t rsp = sp, rip, rcs;
    rip = M16(ss, rsp);
    rcs = l->ret == RET_NEAR ? cpu.s[CS] : M16(ss, rsp + 2);
    rsp += l->ret == RET_NEAR ? 2 : l->ret == RET_FAR ? 4 : 6;
    pc_snap_take(snap_a);
    busy = 1;
    uint64_t n = 0;
    while (!(cpu.s[CS] == rcs && cpu.ip == rip && sp == rsp)) {
        cpu_step();
        if (++n > 200000000) { fprintf(stderr, "verify: %s does not return\n", l->name); exit(4); }
    }
    busy = 0;
    pc_snap_take(snap_b);
    pc_snap_put(snap_a);
    verifying = 1;
    run_c(l);
    n = 0;
    while (!(cpu.s[CS] == rcs && cpu.ip == rip && sp == rsp)) {     /* after a jmp_far: run to the same point */
        if (!hook()) cpu_step();
        if (++n > 200000000) { fprintf(stderr, "verify: C %s does not return\n", l->name); exit(4); }
    }
    verifying = 0;
    checks[l->off]++;
    if (pc_snap_diff(snap_b, 0, 0)) {
        fails[l->off]++;
        if (fails[l->off] <= 3) {
            fprintf(stderr, "MISMATCH %s (%04X) call %d:\n", l->name, l->off, checks[l->off]);
            pc_snap_diff(snap_b, flag_mask, 12);
        }
    }
    pc_snap_put(snap_b);
}

static int hook(void)
{
    if (busy || cpu.s[CS] != code_seg) return 0;
    const Lifted *l = by_off[cpu.ip];
    if (!l) return 0;
    if (mode == 2 && !verifying && checks[l->off] < limit) verify(l);
    else run_c(l);
    return 1;
}

void call_asm(uint16_t off)
{
    uint16_t s0 = sp, ip0 = cpu.ip;
    push16(SENTINEL);
    cpu.ip = off;
    cpu.s[CS] = code_seg;
    while (!(cpu.s[CS] == code_seg && cpu.ip == SENTINEL && sp == s0)) {
        if (!hook()) cpu_step();
        if (!verifying && !busy) pc_service();
    }
    cpu.ip = ip0;
}

void call_far(uint16_t seg, uint16_t off, int pushf)
{
    uint16_t s0 = sp, ip0 = cpu.ip, cs0 = cpu.s[CS];
    if (pushf) push16(cpu.flags);
    push16(code_seg); push16(SENTINEL);
    cpu.ip = off; cpu.s[CS] = seg;
    while (!(cpu.s[CS] == code_seg && cpu.ip == SENTINEL && sp == s0)) {
        if (!hook()) cpu_step();
        if (!verifying && !busy) pc_service();
    }
    cpu.ip = ip0; cpu.s[CS] = cs0;
}

void dos_int(int n)
{
    uint16_t s0 = sp, f = cpu.flags, ip0 = cpu.ip, cs0 = cpu.s[CS];
    push16(f); push16(code_seg); push16(SENTINEL);
    cpu.flags &= ~(F_IF | F_TF);
    cpu.ip = M16(0, n * 4); cpu.s[CS] = M16(0, n * 4 + 2);
    while (!(cpu.s[CS] == code_seg && cpu.ip == SENTINEL && sp == s0)) {
        if (!hook()) cpu_step();
        if (!verifying && !busy) pc_service();
    }
    cpu.ip = ip0; cpu.s[CS] = cs0;
}

void lift_init(const Lifted *t, int n, uint16_t code_para, uint16_t data_para, int m, int strict_flags, int lim)
{
    code_seg = pc_load_seg + code_para;
    game_dseg = pc_load_seg + data_para;
    for (int i = 0; i < n; i++) by_off[t[i].off] = &t[i];
    mode = m;
    if (strict_flags) flag_mask = F_CF | F_ZF | F_SF | F_OF | F_PF;
    if (lim) limit = lim;
    snap_a = pc_snap_new(); snap_b = pc_snap_new();
    if (mode) pc_hook = hook;
}

void lift_report(const Lifted *t, int n)
{
    if (mode != 2) return;
    int total = 0, bad = 0, used = 0;
    for (int i = 0; i < n; i++) {
        total += checks[t[i].off]; bad += fails[t[i].off];
        if (checks[t[i].off]) used++;
        if (fails[t[i].off]) fprintf(stderr, "  %-28s %04X  %d of %d calls differ\n", t[i].name, t[i].off, fails[t[i].off], checks[t[i].off]);
    }
    fprintf(stderr, "verify: %d routines in C, %d were called, %d checks, %d differ\n", n, used, total, bad);
}
