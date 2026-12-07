/* cpu.c - the 8086's registers and memory bus, and how an interrupt is entered (cpu.h): what the
 * converted C and the engine's machine need of the CPU. The interpreter is the rig's (rig/cpu.c). */
#include "cpu.h"
#include "display/display.h"

Cpu cpu;

uint8_t rb(uint32_t a)
{
    a &= 0xFFFFF;
    if (a >= 0xA0000 && a < 0xC0000) return eng_display_read(a);    /* video memory */
    return cpu.memory[a];
}
uint64_t cpu_writes;
void (*cpu_write_hook)(uint32_t a);
void wb(uint32_t a, uint8_t v)
{
    a &= 0xFFFFF;
    cpu_writes++;
    if (cpu_write_hook) cpu_write_hook(a);
    if (a >= 0xA0000 && a < 0xC0000) { eng_display_write(a, v); return; }
    if (a >= 0xF0000) return;                    /* ROM */
    cpu.memory[a] = v;
}
uint16_t rw(uint32_t a) { return rb(a) | rb(a + 1) << 8; }
void ww(uint32_t a, uint16_t v) { wb(a, v); wb(a + 1, v >> 8); }

static void push16(uint16_t v) { cpu.r[SP] -= 2; ww(LIN(cpu.s[SS], cpu.r[SP]), v); }

void cpu_interrupt(int n)
{
    push16(cpu.flags);
    push16(cpu.s[CS]);
    push16(cpu.ip);
    cpu.flags &= ~(F_IF | F_TF);
    cpu.ip = rw(n * 4);
    cpu.s[CS] = rw(n * 4 + 2);
    cpu.halted = 0;
}

void cpu_reset(void)
{
    for (int i = 0; i < 8; i++) cpu.r[i] = 0;
    for (int i = 0; i < 4; i++) cpu.s[i] = 0;
    cpu.flags = 0xF002;
    cpu.halted = 0;
}
