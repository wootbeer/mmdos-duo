/* machine.c - the BIOS and DOS calls the games' plain code makes (machine.h): register code by
 * nature (GAME_MACHINE), the same instructions as the original's */
#define GAME_MACHINE
#include "../x86.h"
#include "machine.h"

void sh_bios_mode(uint8_t mode)
{
    ax = mode;
    dos_int(0x10);
}

void sh_bios_palette(uint16_t seg, uint16_t list)
{
    ax = 0x1002; es = seg; dx = list;
    dos_int(0x10);
}

void sh_bios_cursor(uint8_t row, uint8_t col)
{
    bh = 0; dh = row; dl = col;
    ah = 2;
    dos_int(0x10);
}

void sh_bios_char(uint8_t c, uint8_t attr)
{
    bh = 0; bl = attr;
    cx = 1;
    al = c;
    ah = 9;
    dos_int(0x10);
}

void sh_bios_putc(uint8_t c, uint8_t colour)
{
    ax = (uint16_t)(0x0E00 | c);
    bx = colour;
    dos_int(0x10);
}

uint8_t sh_bios_key(void)
{
    ah = 0;
    dos_int(0x16);
    return al;
}

int sh_dos_free(uint16_t seg)
{
    ah = 0x49; es = seg;
    dos_int(0x21);
    return get_cf();
}

int sh_dos_alloc(uint16_t paras, uint16_t *seg)
{
    ah = 0x48; bx = paras;
    dos_int(0x21);
    if (get_cf()) return 0;
    *seg = ax;
    return 1;
}

int sh_dos_open(uint16_t seg, uint16_t name, uint16_t *handle)
{
    ds = seg; dx = name;
    ax = 0x3D00;
    dos_int(0x21);
    if (get_cf()) return 0;
    *handle = ax;
    return 1;
}

int sh_dos_read(uint16_t handle, uint16_t seg, uint16_t to, uint16_t n)
{
    bx = handle; cx = n;
    ds = seg; dx = to;
    ax = 0x3F00;
    dos_int(0x21);
    return !get_cf();
}

void sh_dos_close(uint16_t handle)
{
    bx = handle;
    ax = 0x3E00;
    dos_int(0x21);
}

uint8_t sh_dos_seconds(void)
{
    ah = 0x2C;
    dos_int(0x21);
    return dh;
}
