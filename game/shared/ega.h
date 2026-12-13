/* ega.h - EGA driver code both games share (ega.c): mode 0Dh with 42-byte rows, tiles in video
 * memory copied through the latches, a mask copy of each page so sprites can go behind tiles,
 * sprites as 5 bytes per 8 pixels (mask and 4 planes). What differs per game is in ShEga. */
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

/* sets mode 0Dh, the palette, 42-byte rows (and the vertical display end if vde), and fills the
   row table (n rows) and the mirror table */
void sh_ega_mode(const ShEga *g, uint16_t palette, int n, uint8_t vde);

/* writes at dst a copy of a sprite's rows shifted 4 pixels right (each row a column wider);
   returns the end */
uint16_t sh_ega_shifted(uint16_t seg, uint16_t src, uint16_t dst, uint16_t cols, uint16_t rows);

/* tile at seg:at (write mode 1 must be set), and its mask into the page's masks when masking.
   Returns the last byte read */
uint8_t sh_ega_tile(const ShEga *g, uint8_t tile, uint16_t seg, uint16_t at);
/* the tile alone (no mask, no tap), setting write mode 1 around it */
void sh_ega_tile_put(const ShEga *g, uint8_t tile, uint16_t at);
/* draws every tile of the view, from map byte map, onto the page at at through the game's tile function */
void sh_ega_view(const ShEga *g, uint16_t at, uint16_t map, ShTileFn *tile);
/* scrolls the next view: copies the drawn page (and masks) into it, then draws the new edges */
void sh_ega_scroll(const ShEga *g, int16_t right, int16_t down, ShTileFn *tile);

/* energy bar from at upward, using pixel masks left and right: 32 units, each two rows in colour
   (black once units run out) and a black row */
void sh_ega_bar_put(uint16_t at, uint8_t left, uint8_t right, uint8_t units, uint8_t colour);
/* where an energy bar at column col starts on the drawn page (it keeps still on the screen) */
uint16_t sh_ega_bar_at(const ShEga *g, uint16_t col);
/* an energy bar at column col of the drawn page: units of 32, colour */
void sh_ega_bar(const ShEga *g, uint16_t col, uint8_t units, uint8_t colour);

/* blits the sprite set up in the screen's spr from seg:src to at on the drawn page. When masked,
   it draws only where the page's masks allow */
void sh_ega_blit(const ShEga *g, uint16_t seg, uint16_t src, uint16_t at);
/* draws a sprite queue entry on the drawn page through the game's blit: uses the shifted copy at
   half-byte positions, clips at the edges and mirrors the image in place if needed */
ShDrawn sh_ega_sprite(const ShEga *g, const ShSprite *q, void (*blit)(uint16_t seg, uint16_t src, uint16_t at));
#endif
