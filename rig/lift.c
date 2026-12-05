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
#include <setjmp.h>

uint16_t game_dseg;
static uint16_t code_seg;
static const Lifted **by_lin;     /* routine at each linear address */
static const Lifted *table;
static int ntable;
static char overlay[16];          /* the overlay loaded now */

void lift_overlay(const char *name)
{
    snprintf(overlay, sizeof overlay, "%s", name);
    if (!by_lin) return;
    /* the overlay's routines take the place of the last one's */
    for (int i = 0; i < ntable; i++) if (table[i].fn && table[i].overlay) {
        uint16_t seg = pc_load_seg + table[i].para;
        const Lifted **slot = &by_lin[LIN(seg, table[i].off)];
        if (!strcmp(table[i].overlay, overlay)) *slot = &table[i];
        else if (*slot == &table[i]) *slot = NULL;
    }
}
static int mode;                 /* 0 off, 1 C, 2 verify */
static int busy;                 /* running original code for a check: no C */
static int verifying;            /* running C for a check: no nested checks, no interrupts */
static uint16_t flag_mask = F_CF | F_ZF;
static int limit = 100;          /* checks per routine */
static int checks[4096], fails[4096], skipped[4096];
#define IDX(l) ((int)((l) - table))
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
    int outer = jumped;           /* a C routine can run inside another one's call_asm */
    jumped = 0;
    l->fn();
    if (!jumped) do_return(l->ret & 0xFF);
    jumped = outer;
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
        if (++n > 100000000) {
            /* the original waits for something that can't come with interrupts off (a key):
               this call can't be checked. Go back and run the C as in -c. */
            busy = 0;
            pc_snap_put(snap_a);
            skipped[IDX(l)]++;
            run_c(l);
            return;
        }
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
    checks[IDX(l)]++;
    if (pc_snap_diff(snap_b, 0, 0)) {
        fails[IDX(l)]++;
        if (fails[IDX(l)] <= 3) {
            fprintf(stderr, "MISMATCH %s (%04X) call %d:\n", l->name, l->off, checks[IDX(l)]);
            pc_snap_diff(snap_b, flag_mask, 12);
        }
    }
    pc_snap_put(snap_b);
}

static uint8_t *cov;              /* RIG_COV=file: which code offsets ran */
static uint64_t *asm_ran;         /* RIG_ASM: original instructions run in -c, by linear address */
static uint64_t asm_total;

static int hook(void)
{
    if (cov && cpu.s[CS] == code_seg) cov[cpu.ip] = 1;
    if (!mode || busy) return 0;
    const Lifted *l = by_lin[LIN(cpu.s[CS], cpu.ip)];
    if (!l) {
        if (asm_ran && !verifying && cpu.s[CS] != 0xF000 && !(cpu.s[CS] == code_seg && cpu.ip == SENTINEL)) {
            asm_ran[LIN(cpu.s[CS], cpu.ip)]++;
            asm_total++;
        }
        return 0;
    }
    if (mode == 2 && !verifying && !(l->ret & LIFT_NOCHECK) && checks[IDX(l)] < limit) verify(l);
    else run_c(l);
    return 1;
}

static jmp_buf *exit_to;          /* where to go when the program exits to DOS inside C */
void lift_on_exit(jmp_buf *j) { exit_to = j; }

/* timer, keyboard and frame end, as between two instructions of the original */
static void service(void)
{
    if (verifying || busy) return;
    pc_service();
    if (pc_exited() && exit_to) longjmp(*exit_to, 2);
}

/* take any interrupt that is due now and run its handler to the end, as the original would
   between two instructions. C code gets here through spend() and idle(). */
static void poll_interrupts(void)
{
    if (verifying || busy) return;
    uint16_t s0 = sp, ip0 = cpu.ip, cs0 = cpu.s[CS];
    cpu.s[CS] = code_seg; cpu.ip = SENTINEL;
    service();
    while (!(cpu.s[CS] == code_seg && cpu.ip == SENTINEL && sp == s0)) {
        if (!hook()) cpu_step();
        service();
    }
    cpu.ip = ip0; cpu.s[CS] = cs0;
}

void spend(int n)
{
    cpu.icount += n;
    poll_interrupts();
}

void idle(void)
{
    if (verifying || busy) { cpu.icount += 8; return; }
    uint64_t n0 = pc_irqs_taken();
    while (pc_irqs_taken() == n0) {
        cpu.icount += 8;
        poll_interrupts();
    }
}

void call_asm(uint16_t off)
{
    uint16_t s0 = sp, ip0 = cpu.ip;
    push16(SENTINEL);
    cpu.ip = off;
    cpu.s[CS] = code_seg;
    while (!(cpu.s[CS] == code_seg && cpu.ip == SENTINEL && sp == s0)) {
        if (!hook()) cpu_step();
        service();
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
        service();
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
        service();
    }
    cpu.ip = ip0; cpu.s[CS] = cs0;
}

void lift_init(const Lifted *t, int n, uint16_t code_para, uint16_t data_para, int m, int strict_flags, int lim)
{
    code_seg = pc_load_seg + code_para;
    game_dseg = pc_load_seg + data_para;
    if (!by_lin) by_lin = calloc(1 << 20, sizeof *by_lin);
    else memset(by_lin, 0, (1 << 20) * sizeof *by_lin);
    table = t;
    if (n > 4096) { fprintf(stderr, "too many routines\n"); exit(1); }
    ntable = n;
    for (int i = 0; i < n; i++) if (t[i].fn && !t[i].overlay) {
        uint16_t seg = t[i].para == LIFT_CODE ? code_seg : pc_load_seg + t[i].para;
        by_lin[LIN(seg, t[i].off)] = &t[i];
    }
    overlay[0] = 0;
    mode = m;
    if (strict_flags) flag_mask = F_CF | F_ZF | F_SF | F_OF | F_PF;
    if (lim) limit = lim;
    if (!snap_a) { snap_a = pc_snap_new(); snap_b = pc_snap_new(); }
    memset(checks, 0, sizeof checks); memset(fails, 0, sizeof fails); memset(skipped, 0, sizeof skipped);
    if (getenv("RIG_COV") && !cov) cov = calloc(1, 65536);
    if (getenv("RIG_ASM") && !asm_ran) asm_ran = calloc(1 << 20, sizeof *asm_ran);
    pc_hook = mode || cov ? hook : NULL;
}

void lift_report(const Lifted *t, int n)
{
    if (cov) {
        /* merge with what an earlier run wrote, so several scripts add up */
        FILE *f = fopen(getenv("RIG_COV"), "rb");
        if (f) { uint8_t old[65536]; if (fread(old, 1, 65536, f) == 65536) for (int i = 0; i < 65536; i++) cov[i] |= old[i]; fclose(f); }
        f = fopen(getenv("RIG_COV"), "wb");
        if (f) { fwrite(cov, 1, 65536, f); fclose(f); }
    }
    if (asm_ran) {
        /* what of the original still runs: by place, the most first (BIOS stubs left out) */
        fprintf(stderr, "original instructions run: %llu\n", (unsigned long long)asm_total);
        for (int k = 0; k < 25 && asm_total; k++) {
            uint32_t best = 0;
            for (uint32_t a = 0; a < (1 << 20); a++) if (asm_ran[a] > asm_ran[best]) best = a;
            if (!asm_ran[best]) break;
            long seg = (long)best >> 4;
            fprintf(stderr, "  %05X (code+%04lX): %llu\n", best, (long)best - ((long)code_seg << 4),
                    (unsigned long long)asm_ran[best]);
            (void)seg;
            asm_ran[best] = 0;
        }
    }
    if (mode != 2) return;
    int total = 0, bad = 0, used = 0;
    for (int i = 0; i < n; i++) {
        total += checks[i]; bad += fails[i];
        if (checks[i]) used++;
        if (skipped[i]) fprintf(stderr, "  %-28s %04X  %d calls not checked (the original waits for a key)\n", t[i].name, t[i].off, skipped[i]);
        if (fails[i]) fprintf(stderr, "  %-28s %04X  %d of %d calls differ\n", t[i].name, t[i].off, fails[i], checks[i]);
    }
    fprintf(stderr, "verify: %d routines in C, %d were called, %d checks, %d differ\n", n, used, total, bad);
}
