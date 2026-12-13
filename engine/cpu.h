/* cpu.h - the 8086's registers and the memory bus (cpu.c). The interpreter is only in the test
 * rig (rig/cpu.c); the engine runs only C. */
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
    int halted;
} Cpu;

extern Cpu cpu;
extern uint64_t cpu_writes;     /* memory writes so far (the rig tells waiting loops from working ones) */
extern void (*cpu_write_hook)(uint32_t a);  /* each write through wb(), for RIG_WRITERS */

void cpu_reset(void);
void cpu_interrupt(int n);      /* hardware or software interrupt now */
uint8_t rb(uint32_t a);
void wb(uint32_t a, uint8_t v);
uint16_t rw(uint32_t a);
void ww(uint32_t a, uint16_t v);

/* I/O ports (ports.c) and BIOS services (dos.c) */
uint8_t eng_port_in(uint16_t port);
void eng_port_out(uint16_t port, uint8_t v);
void eng_bios_call(int n);

/* one instruction at CS:IP: the BIOS ROM stubs run in C (dos.c), anything else in eng_interpreter
   (the rig's). The engine has none, so reaching original code stops it with a message. */
void eng_step(void);
extern void (*eng_interpreter)(void);

#define AL (*(uint8_t *)&cpu.r[AX])
#define AH (((uint8_t *)&cpu.r[AX])[1])
#define LIN(seg, off) ((((uint32_t)(seg) << 4) + (uint16_t)(off)) & 0xFFFFF)
#endif
