/* cga_setup.c - Mega Man 3: the CGA video driver's start-up (the driver table at 5054h picks it
 * for CGA): mode 4, its lookup tables and entry points, and the game's memory blocks. */
#include "video.h"
#include "../shared/vtap.h"


#define CGA_SMALL       VF_NO_MASKING   /* Mm3Screen.vflags: masking off, so smaller page buffers */

const uint16_t mm3_cga_entries[DRV_ENTRIES] = {
    0x75C5, 0x7609, 0x765C, 0x76A4, 0x7721, 0x76D8, 0x7745, 0x7889, 0x7B2E, 0x7C28,
    0x7C46, 0x7CA2, 0x7E03, 0x7CE6, 0x7D29, 0x7D72, 0x7E13, 0x7E56, 0x7E8D,
};

/* the blocks, in order: where the segment goes, its size in paragraphs (0: the page size,
   small or large), where its size in bytes is noted (0: nowhere) */
static const struct { uint16_t seg_at, paras, bytes_at, bytes; } blocks[10] = {
    { BLOCK_590A, 0x0C00, 0, 0 },
    { BLOCK_590E, 0x0880, BLOCK_590E + 2, 0x8800 },
    { BLOCK_5912, 0x0520, BLOCK_5912 + 2, 0x5200 },
    { BLOCK_5916, 0x0510, BLOCK_5916 + 2, 0x5100 },
    { BLOCK_591A, 0x0630, BLOCK_591A + 2, 0x6300 },
    { BLOCK_591E, 0x0940, BLOCK_591E + 2, 0x9400 },
    { BUF_592A, 0, 0x594C, 0 },         /* the two pages; the segment is noted twice (cur.page, next.page) */
    { BUF_592C, 0, 0x595E, 0 },
    { BUF_592E, 0x0800, 0, 0 },         /* the tiles */
    { BLOCK_590C, 0x04E8, 0, 0 },
};

/* when block k can't be had, the blocks freed, from this place in the list on. The original's
   list is off by one for blocks 7 and 8: failing on block 7 frees block 7's (stale) segment
   instead of none, failing on block 8 leaks block 7 */
static const uint16_t free_list[9] = { BUF_592E, BUF_592C, BUF_592A, BLOCK_591E, BLOCK_591A, BLOCK_5916, BLOCK_5912, BLOCK_590E, BLOCK_590A };
static const int free_from[10] = { 9, 8, 7, 6, 5, 4, 3, 1, 2, 0 };

/* mode 4, the row tables, the pixel-swap table, the driver's entry points, then the memory
   blocks. Out of memory: frees what it got, sets the exit message (1 if DOS refused that too)
   and returns 0 (not reached by the tests). */
int cga_mode_setup(void)
{
    sh_bios_mode(0x04);
    for (int r = 0; r < 0xE0; r++) row_offset(r * 2) = (uint16_t)(r * CGA_ROW);
    for (int b = 0; b < 0x100; b++)              /* the 4 pixels in the other order */
        bit_reverse(b) = (uint8_t)(((b >> 2 | b << 6) & 0xCC) | ((b << 2 | b >> 6) & 0x33));
    sprite_row_bytes = CGA_ROW;
    sprite_row_table = ROW_OFFSET;
    for (int r = 0; r < 200; r++)               /* even rows, then the odd bank */
        screen_row_offset(r * 2) = (uint16_t)((r >> 1) * CGA_SCREEN_ROW + (r & 1 ? CGA_BANK : 0));
    video_install(mm3_cga_entries);
    if (VTAP_ON) {                              /* the scene tap's geometry */
        VtEvent e = { 0 };
        e.op = VT_MODE; e.card = VT_CARD_CGA; e.cols = VIEW_COLS; e.rows_v = CGA_VIEW_ROWS; e.lines = 200;
        e.row_bytes = CGA_ROW; e.col_bytes = 4; e.tile_rows_bytes = CGA_TILE_ROWS; e.page_bytes = CGA_PAGE_SIZE;
        vtap(&e);
        e.op = VT_PALETTE; e.pix = &V8(EGA_PALETTE);    /* EGA's colours, for the Colors option */
        vtap(&e);
    }

    uint16_t page_paras = mm3_screen()->vflags & CGA_SMALL ? 0x498 : 0x930;
    for (int k = 0; k < 10; k++) {
        uint16_t seg;
        if (!video_dos_alloc(blocks[k].paras ? blocks[k].paras : page_paras, &seg)) {
            for (int f = free_from[k]; f < 9; f++)
                if (video_dos_free(V16(free_list[f]))) { exit_error = 1; return 0; }
            exit_error = 0;
            return 0;
        }
        V16(blocks[k].seg_at) = seg;
        if (blocks[k].bytes_at) V16(blocks[k].bytes_at) = blocks[k].bytes ? blocks[k].bytes : seg;
    }
    return 1;
}

#if GAME_LIFT
// @lift 7EFA near plain=cga_mode_setup
/* set up CGA. Out of memory: the game ends with a message. */
void cga_setup(void)
{
    if (!cga_mode_setup()) {
        jmp_far(cpu.s[CS], EXIT_WITH_ERROR);
        return;
    }
    dl = 0;
    cx = 0;
}
#endif /* GAME_LIFT */
