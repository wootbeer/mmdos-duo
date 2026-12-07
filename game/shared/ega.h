/* ega.h - what both games' EGA drivers do the same way (ega.c): mode 0Dh with 42-byte rows, the
 * tiles kept in video memory past the pages and copied with the latches (write mode 1), a mask
 * copy of each page at the same offsets for sprites to go behind tiles, sprites as 5 bytes per 8
 * pixels (a mask and 4 planes) with a copy shifted 4 pixels, energy bars through set/reset.
 *
 * What differs is in a ShEga per game: where the tiles and the masks are (MM1 A000:67F0 and its
 * data segment, MM3 A000:6E40 and the block at 592A), the row table, the mirror table, the rows
 * in view (13, 14) and the original's instruction counts. The pages themselves (MM1's three
 * rotating, MM3's two), showing them, the animated tiles and the loaders' formats stay per game. */
#ifndef SHARED_EGA_H
#define SHARED_EGA_H
#include "shared.h"

#define SH_EGA_ROW      0x2A            /* bytes a row (336 pixels), both */
#define SH_EGA_TILE     32              /* a tile's bytes in a plane, and its mask's */

typedef struct {
    ShAddr screen;              /* the ShScreen (and the ShScreenMap after it) */
    ShAddr map;                 /* the map: the byte at a view's map_at + i */
    uint16_t (*mask_seg)(void); /* the masks: tile n's at tiles + 32 n, a page's at its offsets */
    int (*page_of)(uint16_t at);/* the scene tap: the page an offset in A000 is in, or -1 */
    uint16_t tiles;             /* the tiles in A000 (and their masks in mask_seg) */
    uint16_t rows;              /* words: the offset of each pixel row in a page (by the row times 2) */
    uint16_t flip;              /* 256 bytes: each byte's 8 pixels in the other order */
    uint16_t page_size;         /* a page's bytes (the scroll copies a page) */
    uint8_t  view_rows;         /* tile rows in the view */
    uint8_t  scroll_split;      /* the scroll spends the tile crossings' instructions on their own */
    /* the original's instructions */
    int t_tile[2];              /* a tile, without and with its mask */
    int t_sprite, t_sprite_over;            /* drawing a sprite: at the start, past the left cut */
    int t_blit[2], t_blit_byte[2];          /* a blit, unmasked and masked: at the start, a byte */
} ShEga;

static inline ShScreen *sh_ega_screen(const ShEga *g) { return sh_screen(g->screen); }
static inline uint16_t sh_ega_row(const ShEga *g, uint16_t line) { return V16((uint16_t)(g->rows + line)); }
static inline int sh_ega_masking(const ShEga *g) { return !(sh_ega_screen(g)->vflags & SH_VF_NO_MASKING); }
static inline int sh_ega_sprite_masked(const ShEga *g) { return !(sh_ega_screen(g)->vflags & (SH_VF_NO_MASKING | SH_VF_OPAQUE)); }

/* mode 0Dh, the palette (list at the data segment's palette), rows of 42 bytes (and the vertical
   display end, if vde), the row table (n rows) and the mirror table */
void sh_ega_mode(const ShEga *g, uint16_t palette, int n, uint8_t vde);

/* the copy shifted 4 pixels right of a sprite's rows (rows of cols columns of 5 bytes at
   seg:src): at dst, each row a column wider; returns the end */
uint16_t sh_ega_shifted(uint16_t seg, uint16_t src, uint16_t dst, uint16_t cols, uint16_t rows);

/* tile at seg:at (write mode 1 set: latched copies from the tile in video memory), and with
   masking on its mask into the page's mask copy. Returns the last byte read */
uint8_t sh_ega_tile(const ShEga *g, uint8_t tile, uint16_t seg, uint16_t at);
/* the tile alone (no mask, no tap), with write mode 1 around it: a screen drawn straight */
void sh_ega_tile_put(const ShEga *g, uint8_t tile, uint16_t at);
/* every tile of the view, from map byte map, onto the page at at (through tile: the game's, which
   calls sh_ega_tile) */
void sh_ega_view(const ShEga *g, uint16_t at, uint16_t map, ShTileFn *tile);
/* the next view moved right and down by so many pixels: the drawn page copied into the next
   one (a tile over when the camera crossed one; the masks too) and the new edges drawn */
void sh_ega_scroll(const ShEga *g, int16_t right, int16_t down, ShTileFn *tile);

/* an energy bar from at up: the pixels of its two bytes (left, right), 32 units, each two rows
   (in colour while units last, else black) and a black one */
void sh_ega_bar_put(uint16_t at, uint8_t left, uint8_t right, uint8_t units, uint8_t colour);
/* where an energy bar at column col starts on the drawn page (it keeps still on the screen) */
uint16_t sh_ega_bar_at(const ShEga *g, uint16_t col);
/* an energy bar at column col of the drawn page: units of 32, colour */
void sh_ega_bar(const ShEga *g, uint16_t col, uint8_t units, uint8_t colour);

/* blit the sprite set up in the screen's spr from seg:src to at on the drawn page (at without
   the page); masked (not VF_NO_MASKING, VF_OPAQUE), only where the page's masks let it */
void sh_ega_blit(const ShEga *g, uint16_t seg, uint16_t src, uint16_t at);
/* draw a sprite queue entry on the drawn page: the shifted copy if it starts half a byte in, cut
   at the edges, its image mirrored in place if it faces the other way; blit: the game's (which
   calls sh_ega_blit) */
ShDrawn sh_ega_sprite(const ShEga *g, const ShSprite *q, void (*blit)(uint16_t seg, uint16_t src, uint16_t at));
#endif
