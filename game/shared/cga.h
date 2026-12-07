/* cga.h - what both games' CGA drivers do the same way (cga.c): pages in main memory, 84 bytes
 * (336 pixels, 2 bits a pixel) a row, each with its tile masks a page after it; tiles 64 bytes
 * (4 a row) with their masks 4000h after them; energy bars of lit and dark rows; tiles and bars
 * drawn straight on the screen (B800, 80 bytes a row, the odd rows in the bank at 2000h).
 *
 * What differs is in a ShCga per game: where the tiles are (MM1 its data segment at 190h, MM3 a
 * block of their own), the row table, a page's size (MM1 208 rows, MM3 224), the rows in view and
 * the original's instruction counts. Showing the page (MM1 copies it to the screen, MM3 by rows),
 * the sprites (MM3 draws pictures straight on the screen through them) and the loaders' formats
 * stay per game. */
#ifndef SHARED_CGA_H
#define SHARED_CGA_H
#include "shared.h"

#define SH_CGA_ROW      0x54            /* bytes a row of a page */
#define SH_CGA_TILE     64              /* a tile's bytes */
#define SH_CGA_MASKS    0x4000          /* from a tile to its mask */

typedef struct ShCga {
    ShAddr screen;              /* the ShScreen (and the ShScreenMap after it) */
    ShAddr map;                 /* the map: the byte at a view's map_at + i */
    uint16_t (*tiles_seg)(void);/* the tiles' segment */
    uint16_t tiles;             /* their offset in it */
    uint16_t rows;              /* words: the offset of each pixel row in a page (by the row times 2) */
    uint16_t page_size;         /* a page's bytes (its masks follow) */
    uint8_t  view_rows;         /* tile rows in the view */
    uint8_t  scroll_split;      /* the scroll spends the tile crossings' instructions on their own */
    int t_tile;                 /* the original's instructions for a tile, but its rows */
} ShCga;

static inline ShScreen *sh_cga_screen(const ShCga *g) { return sh_screen(g->screen); }
static inline uint16_t sh_cga_row(const ShCga *g, uint16_t line) { return V16((uint16_t)(g->rows + line)); }

/* tile at seg:at (a page), and with masking on its mask into the page's masks */
void sh_cga_tile(const ShCga *g, uint8_t tile, uint16_t seg, uint16_t at);
/* every tile of the view, from map byte map, onto the page seg (through tile: the game's, which
   calls sh_cga_tile) */
void sh_cga_view(const ShCga *g, uint16_t seg, uint16_t map, ShTileFn *tile);
/* the next view moved right and down by so many pixels: the drawn page copied into the next one
   (a tile over when the camera crossed one; the masks too) and the new edges drawn */
void sh_cga_scroll(const ShCga *g, int16_t right, int16_t down, ShTileFn *tile);

/* where an energy bar at column col starts on the drawn page (it keeps still on the screen) */
uint16_t sh_cga_bar_at(const ShCga *g, uint16_t col);
/* an energy bar at column col of the drawn page: units of 32, from the bottom a lit row and a
   dark one each (colour 3) */
void sh_cga_bar(const ShCga *g, uint16_t col, uint8_t units);

/* where screen row line / 2 (even), tile column col is on the screen */
uint16_t sh_cga_screen_at(const ShCga *g, uint16_t line, uint16_t col);
/* tile straight on the screen at screen row line / 2 (even), tile column col */
void sh_cga_tile_shown(const ShCga *g, uint8_t tile, uint16_t line, uint16_t col);
/* an energy bar straight on the screen, its bottom two bytes at at (an even row): units of 32 */
void sh_cga_bar_shown(uint16_t at, uint8_t units);
#endif
