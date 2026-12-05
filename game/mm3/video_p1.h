/* video_p1.h - Mega Man 3's video drivers (EGA, Tandy, and the CGA routines at 75C5-7889):
 * their shared variables, and small helpers for the flags the converted routines leave.
 *
 * The game picks a driver from the setup screen (table at 5054: CGA, EGA, Tandy). Each
 * driver's init fills the table of near routine pointers at 5E09 that the game calls through.
 * In EGA the "pages" are offsets in A000; in Tandy and CGA they are segments of buffers in
 * main memory that are copied to the screen. */
#ifndef VIDEO_P1_H
#define VIDEO_P1_H
#include "mm3.h"

/* memory blocks the drivers allocate (paragraph segments) */
#define block_590a_seg  V16(0x590A)
#define block_590c_seg  V16(0x590C)
#define block_590e_seg  V16(0x590E)
#define block_590e_size V16(0x5910)     /* bytes */
#define block_5912_seg  V16(0x5912)
#define block_5912_size V16(0x5914)
#define block_5916_seg  V16(0x5916)
#define block_5916_size V16(0x5918)
#define block_591a_seg  V16(0x591A)
#define block_591a_size V16(0x591C)
#define block_591e_seg  V16(0x591E)
#define block_591e_size V16(0x5920)
#define tiles_seg       V16(0x592A)     /* EGA: copy of the screen's background (for masking); Tandy/CGA: tile graphics */
#define tandy_page0     V16(0x592C)     /* Tandy/CGA screen buffers: two pages, and a background copy of each */
#define tandy_page1     V16(0x592E)
#define tandy_back0     V16(0x5930)
#define tandy_back1     V16(0x5932)
#define cga_tiles_seg   V16(0x592E)     /* CGA: tile graphics (pixels, and the masks at +4000h) */

#define video_flags     V8(0x593C)      /* VF_* */
#define VF_NO_MASKING   0x01            /* setup: Masking off */
#define VF_SPRITE_OPAQUE 0x02           /* set by a sprite header for one draw */
#define VF_NO_ANIMATION 0x04            /* setup: Animation off */
#define VF_EGA          0x08
#define VF_WAIT_RETRACE 0x20

/* the sprite being drawn */
#define spr_flags       V8(0x593D)      /* 80h: draw mirrored */
#define spr_cols        V8(0x593E)      /* columns of 8 (EGA) or 4 (Tandy) pixels to draw */
#define spr_rows        V8(0x593F)
#define spr_height      V16(0x5940)     /* rows in each frame */
#define spr_stride      V16(0x5942)     /* columns in each row */
#define spr_shift_size  V16(0x5944)     /* bytes from the frames to their copies shifted by 4 pixels */
#define spr_src_skip    V16(0x5946)     /* bytes from the end of a drawn row to the next */
#define spr_dst_skip    V16(0x5948)

#define map_screen      V16(0x594A)     /* map byte at the screen's top left */
#define draw_page       V16(0x594C)     /* page being drawn: EGA offset in A000, Tandy segment */
#define draw_back       V16(0x594E)     /* Tandy: background copy of the draw page */
#define view_x          V16(0x5950)     /* camera x in pixels */
#define fine_scroll     V16(0x5954)     /* pixel offset in the first tile: 8 = byte, 4 = half byte */
#define view_row        V16(0x595A)     /* first screen row shown */
#define scroll_map      V16(0x595C)     /* map byte at the top left, as the scroll moves it */
#define show_page       V16(0x595E)     /* page shown (EGA offset, Tandy segment) */
#define show_back       V16(0x5960)
#define scroll_x        V16(0x5962)     /* pixels scrolled */
#define scroll_tile_x   V16(0x5964)     /* tiles scrolled */
#define scroll_x_frac   V16(0x5966)     /* pixels into the tile, 0-15 */
#define scroll_y        V16(0x5968)
#define scroll_tile_y   V16(0x596A)
#define scroll_y_frac   V16(0x596C)
#define scroll_copy_src V16(0x596E)
#define scroll_copy_dst V16(0x5970)
#define scroll_copy_len V16(0x5972)
#define scroll_dirs     V8(0x5974)      /* SCROLL_*: which edges need new tiles */
#define SCROLL_RIGHT    1
#define SCROLL_LEFT     2
#define SCROLL_DOWN     4
#define SCROLL_UP       8
#define anim_clock      V8(0x5975)      /* counts frames for the animated tiles */
#define anim_frames     0x5976          /* 4 bytes: frame for tiles that animate by the clock */
#define map_stride      V16(0x597A)     /* bytes in a map row */
#define map_bottom_ofs  V16(0x5982)     /* from the top row of the screen in the map to the row below it */
#define row_offset      0x5989          /* words: offset of each pixel row in a page */
#define bit_reverse     0x5D09          /* 256 bytes: each byte with its bits in reverse order */
#define driver_table    0x5E09          /* near pointers to the driver's routines */
#define drv_draw_tile   V16(0x5E13)

#define load_buf        0x53C4          /* a block of graphics as read from the file */
#define load_ptr        V16(0x55C8)     /* where the next converted block goes */
#define load_frames     V16(0x55CA)
#define load_cols       V16(0x55CC)
#define load_count      V16(0x55CE)
#define exit_error      V8(0x53C1)      /* 1: a DOS memory call failed */

#define EGA_TILES       0x6E40          /* the tile graphics, in the EGA's memory past the pages */
#define EGA_PAGE_SIZE   0x24C0          /* 42 bytes x 224 rows */
#define EGA_ROW         0x2A            /* bytes in a row (336 pixels) */
#define EXIT_WITH_ERROR 0xB044          /* where the game ends with a message */

/* the segment of the map and the tile attributes (a relocated constant in the original) */
#define MAP_SEG         ((uint16_t)(game_dseg + 0x0D8A))

/* flags as an add or sub of 16 or 8 bits leaves them (CF and ZF) */
static inline void flags_add16(uint16_t a, uint16_t b) { set_cf((uint32_t)a + b > 0xFFFF); set_zf((uint16_t)(a + b) == 0); }
static inline void flags_sub16(uint16_t a, uint16_t b) { set_cf(a < b); set_zf(a == b); }
static inline void flags_logic(unsigned r) { set_cf(0); set_zf(r == 0); }
static inline void cld(void) { cpu.flags &= ~F_DF; }

/* rep movsb from ds:si to es:di between two segments (through the EGA if they are video memory) */
static inline void copy_bytes(uint16_t sseg, uint16_t s, uint16_t dseg, uint16_t d, uint16_t n)
{
    while (n--) SET8(dseg, d++, M8(sseg, s++));
}
#endif
