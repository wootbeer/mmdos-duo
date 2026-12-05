/* x86.h - the machine as the converted C code sees it.
 *
 * The games were written in assembly with registers for arguments and results and all
 * state at fixed addresses. While the conversion is in progress the C code keeps that
 * interface: lowercase register names (ax, bx, al, ...), the flags the callers test
 * (cf, zf), and the game's memory at the original addresses (V8/V16 for the data
 * segment, M8/M16 for anything else). Converted functions call each other as plain C;
 * calls into code not yet converted go through call_asm() (test rig only).
 *
 * In the test rig this is the emulated CPU. The client has the same `cpu` (rig/machine.c)
 * without the interpreter (rig/nocpu.c), so there call_asm() must land on C.
 */
#ifndef X86_H
#define X86_H
#include <stdint.h>
#include <string.h>
#include "../rig/cpu.h"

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
static inline void set_if(int on) { if (on) cpu.flags |= F_IF; else cpu.flags &= ~F_IF; }

/* memory at seg:off; video memory goes through the EGA */
static inline uint8_t M8(uint16_t s, uint16_t o) { return rb(LIN(s, o)); }
static inline uint16_t M16(uint16_t s, uint16_t o) { return rb(LIN(s, o)) | rb(LIN(s, (uint16_t)(o + 1))) << 8; }
static inline void SET8(uint16_t s, uint16_t o, uint8_t v) { wb(LIN(s, o), v); }
static inline void SET16(uint16_t s, uint16_t o, uint16_t v) { wb(LIN(s, o), v); wb(LIN(s, (uint16_t)(o + 1)), v >> 8); }

/* the game's own variables: a byte or word in its data segment, as an lvalue */
extern uint16_t game_dseg;              /* paragraph of the data segment */
#ifdef _MSC_VER
typedef uint16_t u16a;                  /* MSVC: no strict aliasing, unaligned access is fine on x86/x64/ARM64 */
#else
typedef uint16_t __attribute__((may_alias, aligned(1))) u16a;
#endif
#define V8(off) (cpu.memory[LIN(game_dseg, (off))])
#define V16(off) (*(u16a *)&cpu.memory[LIN(game_dseg, (off))])
#define VPTR(off) (&cpu.memory[LIN(game_dseg, (off))])

/* hardware */
static inline uint8_t inb(uint16_t p) { return cpu.in8(p); }
static inline void outb(uint16_t p, uint8_t v) { cpu.out8(p, v); }
static inline void outw(uint16_t p, uint16_t v) { cpu.out8(p, v); cpu.out8(p + 1, v >> 8); }
void dos_int(int n);                    /* int n through the vector table (BIOS, DOS, the game's own) */

/* stack, for code that passes things on it */
static inline void push16(uint16_t v) { sp -= 2; SET16(ss, sp, v); }
static inline uint16_t pop16(void) { uint16_t v = M16(ss, sp); sp += 2; return v; }

/* run an original routine that has no C version yet (test rig only) */
void call_asm(uint16_t off);
/* call a far routine, as "pushf; call far" when pushf is set (chaining to an old interrupt handler) */
void call_far(uint16_t seg, uint16_t off, int pushf);
/* leave by jumping to seg:off (a far jmp to an old interrupt handler); the routine's own return is skipped */
void jmp_far(uint16_t seg, uint16_t off);
/* time passes as if n instructions ran (only matters where the hardware is timed by the CPU).
   An interrupt that comes due meanwhile is taken, as it would be between the original's
   instructions (unless interrupts are off). */
void spend(int n);
/* wait for the next interrupt, as the original's busy-waits on a variable an interrupt changes
   (a key, a timer tick): use it in every such loop, e.g. while (!key) idle(); */
void idle(void);

#include "lift.h"
#endif
