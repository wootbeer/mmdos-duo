/* lift.c - runs the converted C routines in place of the original code (engine/lift.h).
 *
 * The games are all C (game/), but they keep the original's calling convention and its control
 * flow (call_asm, call_far, dos_int, interrupt vectors): when the machine reaches the start of a
 * routine that has a C version (the generated tables, game/<game>/lifted.c), the C runs instead
 * and the routine's return is done for it, with the original's time charged (pre and post, from
 * the cost tables). Interrupts that come due while C runs are taken through spend() and idle(),
 * as the original would take them between two instructions.
 *
 * The test rig links the same dispatch and adds its checker (rig/verify.c): -v runs each call of
 * the original, then the C from the same state, and compares the two machines.
 */
#include "../game/x86.h"
#include "lift.h"
#include "image.h"
#include "dos.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>

uint16_t game_dseg;
uint16_t lift_code_seg;
const Lifted **lift_by_lin;
const Lifted *lift_table;
int lift_ntable;
int lift_mode, lift_busy, lift_verifying;
uint64_t lift_vcharged;
const LiftChecker *lift_checker;
#define code_seg lift_code_seg
#define by_lin lift_by_lin
#define table lift_table
#define ntable lift_ntable
#define mode lift_mode
#define busy lift_busy
#define verifying lift_verifying
static char overlay[16];          /* the overlay loaded now */

void lift_overlay(const char *name)
{
    snprintf(overlay, sizeof overlay, "%s", name);
    if (!by_lin) return;
    /* the overlay's routines take the place of the last one's */
    for (int i = 0; i < ntable; i++) if (table[i].overlay) {
        uint16_t seg = eng_load_seg + table[i].para;
        const Lifted **slot = &by_lin[LIN(seg, table[i].off)];
        if (!strcmp(table[i].overlay, overlay)) *slot = &table[i];
        else if (*slot == &table[i]) *slot = NULL;
    }
}
#define SENTINEL LIFT_SENTINEL

static void do_return(int how)
{
    cpu.ip = pop16();
    if (how >= RET_FAR) cpu.s[CS] = pop16();
    if (how == RET_IRET) cpu.flags = (pop16() & 0x0FD5) | 0xF002;
}

static int jumped;                /* the routine left with jmp_far */
const GameVar lift_vars[] = { { overlay, sizeof overlay }, { &jumped, sizeof jumped }, { 0, 0 } };
const char *lift_overlay_now(void) { return overlay; }

static void poll_interrupts(void);

/* the original's time for a routine that runs as C (-c only: the verifier compares state, and
   its runs keep the timing they always had). Charged in steps, taking interrupts as they come
   due, as spend() does: a long routine sees every timer tick */
static void charge(int n)
{
    if (verifying) lift_vcharged += n;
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

uint16_t lift_enter_arg;

void lift_call_by(const Lifted *l, void (*fn)(void))
{
    lift_enter_arg = cpu.r[DI];
    if (lift_enter_hook) lift_enter_hook(l);
    charge(l->pre);
    fn();
    charge(l->post);
}

void lift_call(const Lifted *l) { lift_call_by(l, l->fn); }

/* CHARGED (x86.h): a plain call in place of call_asm, charged as the hook would charge it */
void lift_charge(const Lifted *l, int after)
{
    if (!l) { fprintf(stderr, "lift_charge: not a converted routine\n"); exit(4); }
    if (!after) { if (lift_enter_hook) lift_enter_hook(l); charge(l->pre); return; }
    charge(l->post);
    poll_interrupts();            /* what call_asm's service() does after the routine */
}

void lift_run_c(const Lifted *l)
{
    int outer = jumped;           /* a C routine can run inside another one's call_asm */
    jumped = 0;
    lift_call(l);
    if (!jumped) do_return(l->ret & 0xFF);
    jumped = outer;
}

const Lifted *lift_at(uint16_t seg, uint16_t off) { return by_lin ? by_lin[LIN(seg, off)] : NULL; }
uint16_t lift_code(void) { return code_seg; }

void jmp_far(uint16_t seg, uint16_t off) { cpu.s[CS] = seg; cpu.ip = off; jumped = 1; }

/* at each step of the machine (eng_clock_step_hook): a converted routine's start runs as C */
int lift_hook(void)
{
    if (lift_checker && lift_checker->probe && lift_checker->probe()) return 0;
    if (!mode || busy) return 0;
    const Lifted *l = by_lin[LIN(cpu.s[CS], cpu.ip)];
    if (l && !l->fn) {            /* the client: a routine it calls only as plain C */
        fprintf(stderr, "%s (%04X:%04X) reached through the machine: the client calls it only directly\n", l->name, cpu.s[CS], cpu.ip);
        exit(3);
    }
    if (!l) {
        if (lift_checker && lift_checker->original) lift_checker->original();
        return 0;
    }
    if (lift_checker && lift_checker->check && lift_checker->check(l)) return 1;
    lift_run_c(l);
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
        if (!lift_hook()) eng_step();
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
        if (!lift_hook()) eng_step();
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
        if (!lift_hook()) eng_step();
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
        if (!lift_hook()) eng_step();
        service();
    }
    cpu.ip = ip0; cpu.s[CS] = cs0;
}

void lift_init(const Lifted *t, int n, uint16_t code_para, uint16_t data_para, int m)
{
    code_seg = eng_load_seg + code_para;
    game_dseg = eng_load_seg + data_para;
    if (!by_lin) by_lin = calloc(1 << 20, sizeof *by_lin);
    else memset(by_lin, 0, (1 << 20) * sizeof *by_lin);
    table = t;
    if (n > LIFT_MAX) { fprintf(stderr, "too many routines\n"); exit(1); }
    ntable = n;
    for (int i = 0; i < n; i++) if (!t[i].overlay) {
        uint16_t seg = t[i].para == LIFT_CODE ? code_seg : eng_load_seg + t[i].para;
        by_lin[LIN(seg, t[i].off)] = &t[i];
    }
    overlay[0] = 0;
    mode = m;
    eng_clock_step_hook = mode ? lift_hook : NULL;
}
