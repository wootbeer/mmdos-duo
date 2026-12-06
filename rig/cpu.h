/* cpu.h - the 8086: registers and memory (machine.c), and the interpreter (cpu.c, the test rig only; the client links nocpu.c). */
#ifndef CPU_H
#define CPU_H
#include <stdint.h>

enum { AX, CX, DX, BX, SP, BP, SI, DI };
enum { ES, CS, SS, DS };

#define F_CF 0x0001
#define F_PF 0x0004
#define F_AF 0x0010
#define F_ZF 0x0040
#define F_SF 0x0080
#define F_TF 0x0100
#define F_IF 0x0200
#define F_DF 0x0400
#define F_OF 0x0800

typedef struct Cpu {
    uint16_t r[8];
    uint16_t s[4];
    uint16_t ip, flags;
    uint8_t *memory;             /* 1 MB + 64K for wrap-around-free access */
    uint64_t icount;            /* instructions executed */
    int halted;
    /* hooks into the machine */
    uint8_t (*in8)(uint16_t port);
    void (*out8)(uint16_t port, uint8_t v);
    void (*callback)(int n);    /* opcode 0F n: BIOS/DOS services in C */
    uint8_t (*rd)(uint32_t a);  /* memory with side effects (video RAM); NULL = plain */
    void (*wr)(uint32_t a, uint8_t v);
    uint32_t io_lo, io_hi;      /* linear range that goes through rd/wr */
} Cpu;

extern Cpu cpu;
extern uint64_t cpu_writes;     /* memory writes so far (the rig's time measuring tells loops that wait from loops that work) */
extern void (*cpu_write_hook)(uint32_t a);  /* each write through wb() (the interpreter's, DOS's), for RIG_WRITERS */

void cpu_reset(void);
void cpu_step(void);
void cpu_interrupt(int n);      /* hardware or software interrupt now */
uint8_t rb(uint32_t a);
void wb(uint32_t a, uint8_t v);
uint16_t rw(uint32_t a);
void ww(uint32_t a, uint16_t v);

#define AL (*(uint8_t *)&cpu.r[AX])
#define AH (((uint8_t *)&cpu.r[AX])[1])
#define LIN(seg, off) ((((uint32_t)(seg) << 4) + (uint16_t)(off)) & 0xFFFFF)
#endif
