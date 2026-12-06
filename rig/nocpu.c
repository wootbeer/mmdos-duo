/* nocpu.c - what the client links instead of the 8086 interpreter (cpu.c). Every routine of both
 * games is C and the EXE is unpacked in C (exepack.c), so no original instruction should ever
 * run: if one would, say where and stop. */
#include "../engine/cpu.h"
#include <stdio.h>
#include <stdlib.h>

void cpu_step(void)
{
    fprintf(stderr, "no 8086 interpreter in this build: original code reached at %04X:%04X\n", cpu.s[CS], cpu.ip);
    exit(3);
}
