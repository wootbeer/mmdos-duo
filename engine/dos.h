/* dos.h - the BIOS and DOS services the games call (engine/dos.c), in C: every interrupt vector
 * points at a stub in the BIOS "ROM" (F000:n*4: 0F n, iret) that calls service n here. Files go
 * through engine/files, memory blocks through engine/image, the video BIOS is the display's. */
#ifndef ENG_DOS_H
#define ENG_DOS_H
#include <stdint.h>

void eng_bios_init(void);               /* the vectors, the ROM's stubs, the BIOS data area */
void eng_bios_call(int n);              /* service n, as its stub (0F n) calls it */
/* if CS:IP is in the ROM, run its instruction (the call or the iret) as the interpreter would,
   one instruction of time; 0 if not */
int eng_rom_step(void);
int eng_dos_exited(void);               /* the program went back to DOS: 1 + its exit code */
#endif
