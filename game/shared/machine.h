/* machine.h - the BIOS and DOS calls the games' plain code makes (machine.c). The calls go to
 * the machine as the original makes them (int 10h, int 21h through the vector table, with the
 * registers it sets), so the rig's verifier sees the same registers after them; plain code
 * passes and gets plain values. */
#ifndef SHARED_MACHINE_H
#define SHARED_MACHINE_H
#include <stdint.h>

/* BIOS video (int 10h) */
void sh_bios_mode(uint8_t mode);                    /* ax = mode: set the video mode */
void sh_bios_palette(uint16_t seg, uint16_t list);  /* ax = 1002h, es:dx = list: the EGA palette */
void sh_bios_cursor(uint8_t row, uint8_t col);      /* ah = 2, bh = 0, dh, dl: the cursor */
void sh_bios_char(uint8_t c, uint8_t attr);         /* ah = 9, bh = 0, bl, cx = 1, al: a character */
void sh_bios_putc(uint8_t c, uint8_t colour);       /* ah = 0Eh, bx = colour: teletype */
/* BIOS keyboard (int 16h) */
uint8_t sh_bios_key(void);                          /* ah = 0: a key, its ASCII (al) */

/* DOS memory (int 21h) */
int sh_dos_free(uint16_t seg);                      /* ah = 49h, es: 1 if refused (cf) */
int sh_dos_alloc(uint16_t paras, uint16_t *seg);    /* ah = 48h, bx: 0 if there is not that much */
/* DOS files and the time (int 21h) */
int sh_dos_open(uint16_t seg, uint16_t name, uint16_t *handle);    /* ax = 3D00h, ds:dx: 1 if opened */
int sh_dos_read(uint16_t handle, uint16_t seg, uint16_t to, uint16_t n);   /* ax = 3F00h, bx, cx, ds:dx: 1 if read */
void sh_dos_close(uint16_t handle);                 /* ax = 3E00h, bx */
uint8_t sh_dos_seconds(void);                       /* ah = 2Ch: the time's seconds (dh) */
#endif
