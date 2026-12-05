/* cga_setup.c - Mega Man 3: the CGA video driver's start-up (the driver table at 5054h picks it
 * for CGA): mode 4, its lookup tables and entry points, and the game's memory blocks. */
#include "actors.h"

#define BUF_ROW_OFS     0x5989          /* 224 words: offset of each row of the 84-byte-wide buffer */
#define PIXEL_SWAP      0x5D09          /* 256 bytes: a byte with its 2-bit pixels swapped in pairs */
#define buf_row_bytes   V16(0x78D7)
#define buf_row_table   V16(0x78DB)
#define CGA_LINE_OFS    0x78DD          /* 200 words: offset of each scan line in CGA memory */
#define VIDEO_DRIVER    0x5E09          /* the driver's 19 entry points */
#define exit_error      V8(0x53C1)      /* the message to leave with */
#define mem_config      V8(0x593C)      /* bit 0: smaller buffers */

static const uint16_t cga_entries[19] = {
    0x75C5, 0x7609, 0x765C, 0x76A4, 0x7721, 0x76D8, 0x7745, 0x7889, 0x7B2E, 0x7C28,
    0x7C46, 0x7CA2, 0x7E03, 0x7CE6, 0x7D29, 0x7D72, 0x7E13, 0x7E56, 0x7E8D,
};

/* the blocks, in order: where the segment goes, its size in paragraphs (0: the small/large
   buffer size), where its size in bytes is noted (0: nowhere) */
static const struct { uint16_t seg_at, paras, bytes_at, bytes; } blocks[10] = {
    { 0x590A, 0x0C00, 0, 0 },
    { 0x590E, 0x0880, 0x5910, 0x8800 },
    { 0x5912, 0x0520, 0x5914, 0x5200 },
    { 0x5916, 0x0510, 0x5918, 0x5100 },
    { 0x591A, 0x0630, 0x591C, 0x6300 },
    { 0x591E, 0x0940, 0x5920, 0x9400 },
    { 0x592A, 0, 0x594C, 0 },           /* two screen buffers; the segment is noted twice */
    { 0x592C, 0, 0x595E, 0 },
    { 0x592E, 0x0800, 0, 0 },
    { 0x590C, 0x04E8, 0, 0 },
};

/* when block k can't be had, the blocks freed, from this place in the list on. The original's
   list is off by one for blocks 7 and 8: failing on block 7 frees block 7's (stale) segment
   instead of none, failing on block 8 leaks block 7 */
static const uint16_t free_list[9] = { 0x592E, 0x592C, 0x592A, 0x591E, 0x591A, 0x5916, 0x5912, 0x590E, 0x590A };
static const int free_from[10] = { 9, 8, 7, 6, 5, 4, 3, 1, 2, 0 };

// @lift 7EFA near
/* CGA mode 4, the row and pixel tables, the driver's entry points, then the memory blocks.
   Out of memory: frees what it got and leaves for DOS with a message (not reached by the tests) */
void cga_setup(void)
{
    ah = 0; al = 4;
    dos_int(0x10);
    ax = 0;
    for (bx = 0; bx < 2 * 0xE0; bx += 2) { V16(bx + BUF_ROW_OFS) = ax; ax += 0x54; }
    for (bx = 0; bx < 0x100; bx++) {
        uint8_t d = bx;
        ah = (uint8_t)(d >> 2 | d << 6) & 0xCC;
        al = (uint8_t)(d << 2 | d >> 6) & 0x33;
        al |= ah;
        V8(bx + PIXEL_SWAP) = al;
    }
    dl = 0;
    buf_row_bytes = 0x54;
    buf_row_table = BUF_ROW_OFS;
    ax = 0;
    for (bx = 0; bx < 400; bx += 4) {               /* even lines, then the odd bank */
        V16(bx + CGA_LINE_OFS) = ax;
        ax += 0x2000;
        V16(bx + 2 + CGA_LINE_OFS) = ax;
        ax -= 0x1FB0;
    }
    cx = 0;
    for (int k = 0; k < 19; k++) V16(VIDEO_DRIVER + 2 * k) = cga_entries[k];

    uint16_t buf_paras = mem_config & 1 ? 0x498 : 0x930;
    for (int k = 0; k < 10; k++) {
        bx = blocks[k].paras ? blocks[k].paras : buf_paras;
        ah = 0x48;
        dos_int(0x21);
        if (blocks[k].paras == 0) bx = buf_paras;
        if (get_cf()) {
            for (int f = free_from[k]; f < 9; f++) {
                ah = 0x49;
                es = V16(free_list[f]);
                dos_int(0x21);
                if (get_cf()) { exit_error = 1; jmp_far(cpu.s[CS], ASM_EXIT_TO_DOS); return; }
            }
            exit_error = 0;
            jmp_far(cpu.s[CS], ASM_EXIT_TO_DOS);
            return;
        }
        V16(blocks[k].seg_at) = ax;
        if (blocks[k].bytes_at) V16(blocks[k].bytes_at) = blocks[k].bytes ? blocks[k].bytes : ax;
    }
}
