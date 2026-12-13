/* x86.h - the machine as the converted C code sees it: register names (ax, al, ...), the flags
 * callers test (cf, zf), and the game's memory at the original addresses (V8/V16 for the data
 * segment, M8/M16 for anything else). `cpu` is the engine's (engine/cpu.h). Only the rig has an
 * 8086 interpreter, so in the client call_asm() must land on C.
 */
#ifndef X86_H
#define X86_H
#include <stdint.h>
#include <string.h>
#include "../engine/cpu.h"
#include "../engine/clock.h"
#include "../engine/ports.h"

/* One source, two builds. The rig (GAME_LIFT) has the @lift wrappers, register calls and the
   register leftovers its verifier checks. In the client, plain functions call each other directly
   and the register names do not exist, except in GAME_MACHINE files (interrupt handlers, entry,
   DOS and BIOS calls) and files not yet plain (no GAME_PLAIN). */
#if defined(GAME_LIFT) || defined(GAME_MACHINE) || !defined(GAME_PLAIN)
#define GAME_REGS 1
#else
#define GAME_REGS 0
#endif
/* register work only the rig does: leftovers the verifier compares and the client never reads */
#if GAME_LIFT
#define REGS(...) do { __VA_ARGS__; } while (0)
#else
#define REGS(...) ((void)0)
#endif

#if GAME_REGS
#define ax cpu.r[AX]
#define cx cpu.r[CX]
#define dx cpu.r[DX]
#define bx cpu.r[BX]
#define sp cpu.r[SP]
#define bp cpu.r[BP]
#define si cpu.r[SI]
#define di cpu.r[DI]
#define al (((uint8_t *)&cpu.r[AX])[0])
#define ah (((uint8_t *)&cpu.r[AX])[1])
#define cl (((uint8_t *)&cpu.r[CX])[0])
#define ch (((uint8_t *)&cpu.r[CX])[1])
#define dl (((uint8_t *)&cpu.r[DX])[0])
#define dh (((uint8_t *)&cpu.r[DX])[1])
#define bl (((uint8_t *)&cpu.r[BX])[0])
#define bh (((uint8_t *)&cpu.r[BX])[1])
#define es cpu.s[ES]
#define ds cpu.s[DS]
#define ss cpu.s[SS]

static inline int get_cf(void) { return cpu.flags & F_CF ? 1 : 0; }
static inline void set_cf(int on) { if (on) cpu.flags |= F_CF; else cpu.flags &= ~F_CF; }
static inline void set_zf(int on) { if (on) cpu.flags |= F_ZF; else cpu.flags &= ~F_ZF; }
#endif
/* the interrupt flag (cli, sti), which plain code keeps as the original does */
static inline void set_if(int on) { if (on) cpu.flags |= F_IF; else cpu.flags &= ~F_IF; }

/* memory at seg:off; video memory goes through the EGA */
static inline uint8_t M8(uint16_t s, uint16_t o) { return rb(LIN(s, o)); }
static inline uint16_t M16(uint16_t s, uint16_t o) { return rb(LIN(s, o)) | rb(LIN(s, (uint16_t)(o + 1))) << 8; }
static inline void SET8(uint16_t s, uint16_t o, uint8_t v) { wb(LIN(s, o), v); }
static inline void SET16(uint16_t s, uint16_t o, uint16_t v) { wb(LIN(s, o), v); wb(LIN(s, (uint16_t)(o + 1)), v >> 8); }

/* a byte or word in the game's data segment, as an lvalue */
extern uint16_t game_dseg;              /* paragraph of the data segment */
#ifdef _MSC_VER
typedef uint16_t u16a;                  /* MSVC: no strict aliasing, unaligned access is fine on x86/x64/ARM64 */
#else
typedef uint16_t __attribute__((may_alias, aligned(1))) u16a;
#endif
#define V8(off) (cpu.memory[LIN(game_dseg, (off))])
#define V16(off) (*(u16a *)&cpu.memory[LIN(game_dseg, (off))])
#define VPTR(off) (&cpu.memory[LIN(game_dseg, (off))])
/* signed views, for variables the game treats as signed (speeds, moves) */
#ifdef _MSC_VER
typedef int16_t s16a;
typedef int8_t s8a;
#else
typedef int16_t __attribute__((may_alias, aligned(1))) s16a;
typedef int8_t __attribute__((may_alias)) s8a;
#endif
#define VS8(off) (*(s8a *)&cpu.memory[LIN(game_dseg, (off))])
#define VS16(off) (*(s16a *)&cpu.memory[LIN(game_dseg, (off))])

/* Plain C views of the game's data: a packed struct laid over the emulated memory (the host is
   little-endian). Declare it like this and check its size:
       GAME_VIEW_BEGIN
       typedef struct GAME_VIEW { uint16_t x, y; int8_t vx; } Thing;
       GAME_VIEW_END
       _Static_assert(sizeof(Thing) == 5, "Thing");
       static inline Thing *thing_at(uint16_t off) { return (Thing *)VPTR(off); }
*/
#ifdef _MSC_VER
#define GAME_VIEW
#define GAME_VIEW_BEGIN __pragma(pack(push, 1))
#define GAME_VIEW_END __pragma(pack(pop))
#else
#define GAME_VIEW __attribute__((packed, may_alias))
#define GAME_VIEW_BEGIN
#define GAME_VIEW_END
#endif

/* hardware */
static inline uint8_t inb(uint16_t p) { return eng_port_in(p); }
static inline void outb(uint16_t p, uint8_t v) { eng_port_out(p, v); }
static inline void outw(uint16_t p, uint16_t v) { eng_port_out(p, v); eng_port_out(p + 1, v >> 8); }
#if GAME_REGS
void dos_int(int n);                    /* int n through the vector table (BIOS, DOS, the game's own) */

/* stack, for code that passes things on it */
static inline void push16(uint16_t v) { sp -= 2; SET16(ss, sp, v); }
static inline uint16_t pop16(void) { uint16_t v = M16(ss, sp); sp += 2; return v; }

/* runs the routine at off in the code segment: its converted C, or in the rig the original under
   -v or when there is no C */
void call_asm(uint16_t off);
/* call a far routine, as "pushf; call far" when pushf is set (chaining to an old interrupt handler) */
void call_far(uint16_t seg, uint16_t off, int pushf);
/* leave by jumping to seg:off (a far jmp to an old interrupt handler); the routine's own return is skipped */
void jmp_far(uint16_t seg, uint16_t off);
#endif
/* A plain C call in place of call_asm() of a converted routine, charged the same time as the rig
   charges it (pre before, post after). w is the routine's @lift wrapper, call the plain C:
       CHARGED(platform_push_x, platforms_x(o));
   The charge uses the routine's record (lr_<wrapper>, game/<game>/lifted.c), so the wrapper need
   not be built. tools/c_calls.py does not count the call inside as a direct call. */
struct Lifted;
void lift_charge(const struct Lifted *l, int after);
#define CHARGED(w, call) do { extern const struct Lifted *const lr_##w; lift_charge(lr_##w, 0); call; lift_charge(lr_##w, 1); } while (0)
/* the same with a label before the call, for resuming from a safe point inside it (game/resume.h) */
#define CHARGED_AT(label, w, call) do { extern const struct Lifted *const lr_##w; lift_charge(lr_##w, 0); label: call; lift_charge(lr_##w, 1); } while (0)
/* a call the rig makes through the machine (so the verifier checks it) and the client as plain C,
   charged the same:
       VIA(call_asm(JOY_POLL), joy_poll, sys_joy_input());
   The rig's side must not pass or return anything in registers the code around reads */
#if GAME_LIFT
#define VIA(rig, w, call) rig
#else
#define VIA(rig, w, call) CHARGED(w, call)
#endif
/* picks the rig's function (which also leaves the original's registers) or the client's plain one:
       m = VIA_REGS(obj_move_x_regs, obj_move_x)(o, step); */
#if GAME_LIFT
#define VIA_REGS(rig, plain) rig
#else
#define VIA_REGS(rig, plain) plain
#endif
/* CHARGED by a routine's record (lift_at), for routines found by address, e.g. through a table */
#define CHARGED_BY(l, call) do { const struct Lifted *l_ = (l); lift_charge(l_, 0); call; lift_charge(l_, 1); } while (0)
/* also sets lift_enter_arg: the register argument (a frame, a column) engine/context.h reads */
extern uint16_t lift_enter_arg;
#define CHARGED_BY_ARG(l, arg, call) do { lift_enter_arg = (arg); CHARGED_BY(l, call); } while (0)
/* time passes as if n instructions ran; interrupts that come due are taken (unless disabled) */
void spend(int n);
/* waits for the next interrupt. Use it in every busy-wait on a variable an interrupt changes,
   e.g. while (!key) idle(); */
void idle(void);

#include "lift.h"
#endif
