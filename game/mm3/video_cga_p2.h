/* video_cga_p2.h - names for the second half of Mega Man 3's CGA driver (7A6D-7E8D) */
#ifndef VIDEO_CGA_P2_H
#define VIDEO_CGA_P2_H
#include "video_p1.h"

/* CGA blocks: the two pages (each with its background copy at +4980h); the tiles are at 592E */
#define cga_page0       V16(0x592A)
#define cga_page1       V16(0x592C)

/* where cga_draw_sprite draws: a page (rows of 54h bytes, row_offset) or, for
   cga_draw_sprite_shown, the screen itself (rows of 50h bytes in two banks, screen_row_offset) */
#define sprite_row_bytes  V16(0x78D7)   /* bytes in a row */
#define sprite_y          V16(0x78D9)   /* the sprite's row, times 2; bit 1: starts in the odd bank */
#define sprite_row_table  V16(0x78DB)   /* row_offset or screen_row_offset */
#define screen_row_offset 0x78DD        /* 200 words: offset of each pixel row at B800 */

/* the sprite descriptor cga_draw_sprite_shown builds (the layout cga_draw_sprite reads) */
#define shown_sprite    0x0A0F
#define SPR_VFLAGS      0x00            /* byte: or'd into video_flags for this draw */
#define SPR_FLAGS       0x01            /* byte: 80h mirrored */
#define SPR_COLS        0x02            /* byte: columns of 4 pixels */
#define SPR_ROWS        0x03            /* byte */
#define SPR_STRIDE      0x04            /* word: columns in a frame's row */
#define SPR_HEIGHT      0x06            /* word: rows in a frame */
#define SPR_SHIFT       0x08            /* word */
#define SPR_X           0x0A            /* word: pixels */
#define SPR_Y           0x0C            /* word: row times 2 */
#define SPR_FRAME       0x0E            /* word */
#define SPR_DATA        0x10            /* far pointer to the graphics (the flags byte is before it) */

#define CGA_SCREEN      0xB800
#endif
