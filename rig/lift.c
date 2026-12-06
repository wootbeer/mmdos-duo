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
#include "../engine/clock.h"
#include "../engine/image.h"
#include "../engine/dos.h"
#include "../engine/ports.h"
#include "../engine/display/display.h"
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
        uint16_t seg = eng_load_seg + table[i].para;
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

static void poll_interrupts(void);

/* the original's time for a routine that runs as C (-c only: the verifier compares state, and
   its runs keep the timing they always had). Charged in steps, taking interrupts as they come
   due, as spend() does: a long routine sees every timer tick */
static int timecheck;             /* RIG_TIMECHECK: -v also compares the time the C charges with the original's */
static uint64_t vcharged;          /* what charge() would have charged while the C runs for a check */
static uint64_t tc_calls[4096], tc_exact[4096];
static double tc_orig[4096], tc_c[4096], tc_abs[4096];

static void charge(int n)
{
    if (verifying && timecheck) vcharged += n;
    if (mode != 1 || verifying || busy) return;
    while (n > 0) {
        int k = n < 512 ? n : 512;
        eng_icount += k;
        n -= k;
        poll_interrupts();
    }
}

/* the engine's view of the game (engine/context.h): told of each converted routine as it is
   entered, by call_asm or CHARGED; it only reads. NULL in the rig */
void (*lift_enter_hook)(const Lifted *l);

void lift_call(const Lifted *l)
{
    if (lift_enter_hook) lift_enter_hook(l);
    charge(l->pre);
    l->fn();
    charge(l->post);
}

/* CHARGED (x86.h): a plain call in place of call_asm, charged as the hook would charge it */
void lift_charge(void (*w)(void), int after)
{
    static const Lifted *last;
    const Lifted *l = last && last->fn == w ? last : NULL;
    for (int i = 0; !l && i < ntable; i++) if (table[i].fn == w) l = &table[i];
    if (!l) { fprintf(stderr, "lift_charge: not a converted routine\n"); exit(4); }
    last = l;
    if (!after) { if (lift_enter_hook) lift_enter_hook(l); charge(l->pre); return; }
    charge(l->post);
    poll_interrupts();            /* what call_asm's service() does after the routine */
}

static void run_c(const Lifted *l)
{
    int outer = jumped;           /* a C routine can run inside another one's call_asm */
    jumped = 0;
    lift_call(l);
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
    eng_image_snap_take(snap_a);
    busy = 1;
    uint64_t n = 0, ic0 = eng_icount;
    while (!(cpu.s[CS] == rcs && cpu.ip == rip && sp == rsp)) {
        eng_step();
        if (++n > 100000000) {
            /* the original waits for something that can't come with interrupts off (a key):
               this call can't be checked. Go back and run the C as in -c. */
            busy = 0;
            eng_image_snap_put(snap_a);
            skipped[IDX(l)]++;
            run_c(l);
            return;
        }
    }
    busy = 0;
    uint64_t t_orig = eng_icount - ic0;
    eng_image_snap_take(snap_b);
    eng_image_snap_put(snap_a);
    verifying = 1;
    vcharged = 0;
    run_c(l);
    n = 0;
    while (!(cpu.s[CS] == rcs && cpu.ip == rip && sp == rsp)) {     /* after a jmp_far: run to the same point */
        if (!hook()) eng_step();
        if (++n > 200000000) { fprintf(stderr, "verify: C %s does not return\n", l->name); exit(4); }
    }
    verifying = 0;
    if (timecheck) {
        uint64_t t_c = eng_icount - ic0 + vcharged;
        int i = IDX(l);
        tc_calls[i]++; tc_orig[i] += (double)t_orig; tc_c[i] += (double)t_c;
        tc_abs[i] += t_c > t_orig ? (double)(t_c - t_orig) : (double)(t_orig - t_c);
        if (t_c == t_orig) tc_exact[i]++;
    }
    checks[IDX(l)]++;
    if (eng_image_snap_diff(snap_b, 0, 0)) {
        fails[IDX(l)]++;
        if (fails[IDX(l)] <= 3) {
            fprintf(stderr, "MISMATCH %s (%04X) call %d:\n", l->name, l->off, checks[IDX(l)]);
            eng_image_snap_diff(snap_b, flag_mask, 12);
        }
    }
    eng_image_snap_put(snap_b);
}

static uint8_t *cov;              /* RIG_COV=file: which code offsets ran */
static uint64_t *asm_ran;         /* RIG_ASM: original instructions run in -c, by linear address */
static uint64_t asm_total;

/* ---- measuring the original's time per routine (RIG_MEASURE=file, the original running) ----
   Each instruction is charged to the innermost converted routine running ("exclusive": a nested
   converted routine charges its own). Busy-waits are told apart: an instruction reached again with
   every register the same, no interrupt and no memory write between and within a few instructions is a spin of a wait
   loop (on the retrace, a timer tick, a key); the C has its own spend()/idle() for those. The work
   before a routine's first wait and after it are kept apart. A delay loop (loop $: only cx
   changes, nothing is written) counts as a wait too: the C has spend() for those. tools/gen_costs.py makes the table. */
typedef struct { int idx; uint16_t rip, rcs, rss, rsp; uint64_t pre, post, wait; int waited; } MFrame;
static MFrame mst[512];
static int mn;
typedef struct { uint64_t calls, pre, post, wait, unret; double sq; } MStat;
static MStat *mstat;
static uint32_t *spin_h; static uint64_t *spin_ic, *spin_irq, *spin_wr;
static uint64_t m_last_ic; static int m_last_f000;
static uint16_t m_last_cs;
static uint32_t *edge_key; static uint64_t *edge_n;     /* (caller+1) << 12 | callee: calls */
#define EDGES (1 << 16)
static void (*overlay_probe)(void);
static uint16_t overlay_seg;
void lift_measure_overlays(uint16_t para, void (*probe)(void)) { overlay_seg = eng_load_seg + para; overlay_probe = probe; }

static void m_edge(int from, int to)
{
    uint32_t k = (uint32_t)(from + 1) << 12 | (uint32_t)to, h = (k * 2654435761u) >> 16;
    while (edge_key[h] && edge_key[h] != k) h = (h + 1) & (EDGES - 1);
    edge_key[h] = k; edge_n[h]++;
}

static void m_pop(int unret)
{
    MFrame *f = &mst[--mn];
    MStat *s = &mstat[f->idx];
    s->calls++; s->pre += f->pre; s->post += f->post; s->wait += f->wait; s->unret += unret;
    double c = (double)(f->pre + f->post);
    s->sq += c * c;
}

static void measure(void)
{
    uint64_t d = eng_icount - m_last_ic;
    m_last_ic = eng_icount;
    if (mn && !m_last_f000) { MFrame *f = &mst[mn - 1]; if (f->waited) f->post += d; else f->pre += d; }
    m_last_f000 = cpu.s[CS] == 0xF000;
    if (m_last_f000) return;
    if (overlay_probe && cpu.s[CS] == overlay_seg && m_last_cs != overlay_seg) overlay_probe();
    m_last_cs = cpu.s[CS];
    /* returns, and stacks unwound past a frame */
    while (mn && ss == mst[mn - 1].rss && sp >= mst[mn - 1].rsp)
        m_pop(!(sp == mst[mn - 1].rsp && cpu.ip == mst[mn - 1].rip && cpu.s[CS] == mst[mn - 1].rcs));
    uint32_t lin = LIN(cpu.s[CS], cpu.ip);
    /* spins */
    uint32_t h = 2166136261u;
    for (int i = 0; i < 8; i++) if (i != CX) h = (h ^ cpu.r[i]) * 16777619u;
    for (int i = 0; i < 4; i++) h = (h ^ cpu.s[i]) * 16777619u;
    h = (h ^ (cpu.flags & 0x0FD5)) * 16777619u;
    if (mn && spin_h[lin] == h && eng_icount - spin_ic[lin] <= 48 && spin_irq[lin] == eng_clock_irqs() && spin_wr[lin] == cpu_writes) {
        MFrame *f = &mst[mn - 1];
        uint64_t w = eng_icount - spin_ic[lin];
        uint64_t *from = f->waited ? &f->post : &f->pre;
        if (*from >= w) { *from -= w; f->wait += w; }
        f->waited = 1;
    }
    spin_h[lin] = h; spin_ic[lin] = eng_icount; spin_irq[lin] = eng_clock_irqs(); spin_wr[lin] = cpu_writes;
    const Lifted *l = by_lin[lin];
    if (!l) return;
    int ret = l->ret & 0xFF, size = ret == RET_NEAR ? 2 : ret == RET_FAR ? 4 : 6;
    MFrame *t = mn ? &mst[mn - 1] : NULL;
    if (t && t->idx == IDX(l) && sp == t->rsp - size) return;    /* a jump back to its own start */
    if (mn == 512) { fprintf(stderr, "measure: too deep\n"); exit(5); }
    m_edge(t ? t->idx : -1, IDX(l));
    mst[mn++] = (MFrame){ IDX(l), M16(ss, sp), ret == RET_NEAR ? cpu.s[CS] : M16(ss, sp + 2), ss, (uint16_t)(sp + size), 0, 0, 0, 0 };
}

static void measure_report(const Lifted *t, int n)
{
    while (mn) m_pop(1);
    FILE *f = fopen(getenv("RIG_MEASURE"), "w");
    if (!f) { perror(getenv("RIG_MEASURE")); return; }
    fprintf(f, "# seg off overlay name calls pre post wait unret sumsq\n");
    for (int i = 0; i < n; i++) if (mstat[i].calls)
        fprintf(f, "R %04X %04X %s %s %llu %llu %llu %llu %llu %.0f\n", t[i].para, t[i].off, t[i].overlay ? t[i].overlay : "-", t[i].name,
                (unsigned long long)mstat[i].calls, (unsigned long long)mstat[i].pre, (unsigned long long)mstat[i].post,
                (unsigned long long)mstat[i].wait, (unsigned long long)mstat[i].unret, mstat[i].sq);
    for (int h = 0; h < EDGES; h++) if (edge_key[h]) {
        int from = (int)(edge_key[h] >> 12) - 1, to = edge_key[h] & 4095;
        fprintf(f, "E %s %s %llu\n", from < 0 ? "-" : t[from].name, t[to].name, (unsigned long long)edge_n[h]);
    }
    fclose(f);
}

/* ---- who wrote each byte (RIG_WRITERS=file, the original running) ----
   Every write the interpreter (or DOS, for the game) makes is put down to the innermost converted
   routine running then, as RIG_MEASURE finds it; the last writer of each byte is kept, and whether
   more than one routine wrote it. The C writes the game's memory directly, not through wb(), so this
   runs on the original (no -c, no -v): the routines are the same, by name. tools/writers.py sums up. */
static uint16_t *wr_who;          /* 0: never written; idx + 1; WR_NONE outside any routine; | WR_DOS inside a BIOS/DOS call */
static uint8_t *wr_multi;
#define WR_NONE 0x0FFF
#define WR_DOS  0x8000
static void on_write(uint32_t a)
{
    uint16_t w = mn ? (uint16_t)(mst[mn - 1].idx + 1) : WR_NONE;
    if (cpu.s[CS] == 0xF000) w |= WR_DOS;
    if (wr_who[a] && wr_who[a] != w) wr_multi[a] = 1;
    wr_who[a] = w;
}

static void writers_report(const Lifted *t, int n)
{
    FILE *f = fopen(getenv("RIG_WRITERS"), "w");
    if (!f) { perror(getenv("RIG_WRITERS")); return; }
    fprintf(f, "# RIG_WRITERS: the last writer of each byte written, in runs\n");
    fprintf(f, "# load %04X code %04X data %04X ss %04X sp %04X frames %llu\n", eng_load_seg, code_seg, game_dseg, ss, sp,
            (unsigned long long)eng_clock_frame());
    fprintf(f, "# linear rel(to load) bytes multi writer\n");
    for (uint32_t a = 0; a < 0xA0000;) {
        if (!wr_who[a]) { a++; continue; }
        uint32_t b = a;
        while (b < 0xA0000 && wr_who[b] == wr_who[a] && wr_multi[b] == wr_multi[a]) b++;
        uint16_t w = wr_who[a];
        int idx = (w & ~WR_DOS) == WR_NONE ? -1 : (w & ~WR_DOS) - 1;
        char name[96];
        snprintf(name, sizeof name, "%s%s%s%s", w & WR_DOS ? "dos:" : "", idx < 0 ? "-" : t[idx].name,
                 idx >= 0 && t[idx].overlay ? "@" : "", idx >= 0 && t[idx].overlay ? t[idx].overlay : "");
        long rel = (long)a - ((long)eng_load_seg << 4);
        fprintf(f, "W %05X %c%05lX %u %d %s\n", a, rel < 0 ? '-' : '+', rel < 0 ? -rel : rel, b - a, wr_multi[a], name);
        a = b;
    }
    fclose(f);
}

static int hook(void)
{
    if (cov && cpu.s[CS] == code_seg) cov[cpu.ip] = 1;
    if (mstat && !mode) { measure(); return 0; }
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
    eng_clock_service();
    if (eng_dos_exited() && exit_to) longjmp(*exit_to, 2);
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
        if (!hook()) eng_step();
        service();
    }
    cpu.ip = ip0; cpu.s[CS] = cs0;
}

void spend(int n)
{
    eng_icount += n;
    poll_interrupts();
}

void idle(void)
{
    if (verifying || busy) { eng_icount += 8; return; }
    uint64_t n0 = eng_clock_irqs();
    while (eng_clock_irqs() == n0) {
        eng_icount += 8;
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
        if (!hook()) eng_step();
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
        if (!hook()) eng_step();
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
        if (!hook()) eng_step();
        service();
    }
    cpu.ip = ip0; cpu.s[CS] = cs0;
}

void lift_init(const Lifted *t, int n, uint16_t code_para, uint16_t data_para, int m, int strict_flags, int lim)
{
    code_seg = eng_load_seg + code_para;
    game_dseg = eng_load_seg + data_para;
    if (!by_lin) by_lin = calloc(1 << 20, sizeof *by_lin);
    else memset(by_lin, 0, (1 << 20) * sizeof *by_lin);
    table = t;
    if (n > 4096) { fprintf(stderr, "too many routines\n"); exit(1); }
    ntable = n;
    for (int i = 0; i < n; i++) if (t[i].fn && !t[i].overlay) {
        uint16_t seg = t[i].para == LIFT_CODE ? code_seg : eng_load_seg + t[i].para;
        by_lin[LIN(seg, t[i].off)] = &t[i];
    }
    overlay[0] = 0;
    mode = m;
    if (strict_flags) flag_mask = F_CF | F_ZF | F_SF | F_OF | F_PF;
    if (lim) limit = lim;
    if (!snap_a) { snap_a = eng_image_snap_new(); snap_b = eng_image_snap_new(); }
    memset(checks, 0, sizeof checks); memset(fails, 0, sizeof fails); memset(skipped, 0, sizeof skipped);
    if (getenv("RIG_COV") && !cov) cov = calloc(1, 65536);
    if (getenv("RIG_ASM") && !asm_ran) asm_ran = calloc(1 << 20, sizeof *asm_ran);
    timecheck = getenv("RIG_TIMECHECK") != NULL;
    if ((getenv("RIG_MEASURE") || getenv("RIG_WRITERS")) && !mode && !mstat) {
        mstat = calloc(4096, sizeof *mstat);
        spin_h = calloc(1 << 20, sizeof *spin_h); spin_ic = calloc(1 << 20, sizeof *spin_ic); spin_irq = calloc(1 << 20, sizeof *spin_irq);
        spin_wr = calloc(1 << 20, sizeof *spin_wr);
        edge_key = calloc(EDGES, sizeof *edge_key); edge_n = calloc(EDGES, sizeof *edge_n);
        m_last_ic = eng_icount;
        if (getenv("RIG_WRITERS")) {
            wr_who = calloc(1 << 20, sizeof *wr_who); wr_multi = calloc(1 << 20, 1);
            cpu_write_hook = on_write;
        }
    }
    eng_clock_step_hook = mode || cov || mstat ? hook : NULL;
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
    if (mstat && getenv("RIG_MEASURE")) measure_report(t, n);
    if (wr_who) writers_report(t, n);
    if (timecheck) {
        /* the time of each routine checked: the original's (with what it called) and the C's */
        for (int i = 0; i < n; i++) if (tc_calls[i])
            fprintf(stderr, "T %s %llu %.0f %.0f %.0f %llu\n", t[i].name, (unsigned long long)tc_calls[i], tc_orig[i], tc_c[i], tc_abs[i],
                    (unsigned long long)tc_exact[i]);
    }
    if (mode != 2) return;
    int total = 0, bad = 0, used = 0;
    for (int i = 0; i < n; i++) {
        total += checks[i]; bad += fails[i];
        if (checks[i]) used++;
        if (checks[i] && getenv("RIG_VCOUNT")) fprintf(stderr, "  %-28s %04X  %d calls checked\n", t[i].name, t[i].off, checks[i]);
        if (skipped[i]) fprintf(stderr, "  %-28s %04X  %d calls not checked (the original waits for a key)\n", t[i].name, t[i].off, skipped[i]);
        if (fails[i]) fprintf(stderr, "  %-28s %04X  %d of %d calls differ\n", t[i].name, t[i].off, fails[i], checks[i]);
    }
    fprintf(stderr, "verify: %d routines in C, %d were called, %d checks, %d differ\n", n, used, total, bad);
}
