/* tandy.h - what both games' Tandy drivers do the same way (tandy.c): pages in main memory, 168
 * bytes (336 pixels, 4 bits a pixel) a row, 208 rows, each with a mask buffer of its own (MM1
 * its "mask" pages, MM3 the pages' background copies: ShView.aux); tiles 128 bytes (8 a row) in a
 * block with their masks 8000h after them; energy bars of lit and dark rows; tiles and bars drawn
 * straight on the screen (B800, 160 bytes a row, the rows round four banks of 2000h).
 *
 * What differs is in a ShTandy per game: where the tiles' block is, the row table, and that
 * MM1's routines count the original's instructions (MM3's are charged by the cost table). Which
 * mask buffer a tile's mask goes to stays with the caller (MM1's scroll and redraw draw the masks
 * of the next page's tiles into the shown page's: its quirk), as do showing the page, the
 * sprites and the loaders. */
#ifndef SHARED_TANDY_H
#define SHARED_TANDY_H
#include "shared.h"

#define SH_TANDY_ROW    0xA8            /* bytes a row of a page */
#define SH_TANDY_TILE   128             /* a tile's bytes */
#define SH_TANDY_MASKS  0x8000          /* from a tile to its mask */

typedef struct ShTandy {
    ShAddr screen;              /* the ShScreen (and the ShScreenMap after it) */
    ShAddr map;                 /* the map: the byte at a view's map_at + i */
    uint16_t (*tiles_seg)(void);/* the tiles' block */
    uint16_t rows;              /* words: the offset of each pixel row in a page (by the row times 2) */
    uint8_t  timed;             /* the routines spend the original's instructions */
    int t_tile[2];              /* a tile (timed): without, with its mask */
} ShTandy;

static inline ShScreen *sh_tandy_screen(const ShTandy *g) { return sh_screen(g->screen); }

/* tile at seg:at (a page), and with masking on its mask at back:at */
void sh_tandy_tile(const ShTandy *g, uint8_t tile, uint16_t seg, uint16_t at, uint16_t back);
/* every tile of the view, from map byte map, onto the page seg (through tile: the game's) */
void sh_tandy_view(const ShTandy *g, uint16_t seg, uint16_t map, ShTileFn *tile);
/* the next view moved right and down by so many pixels: the drawn page and its masks copied
   into the next ones (a tile over when the camera crossed one) and the new edges drawn on the
   next page (through tile: the game's) */
void sh_tandy_scroll(const ShTandy *g, int16_t right, int16_t down, ShTileFn *tile);

/* where an energy bar at column col starts on the drawn page (it keeps still on the screen) */
uint16_t sh_tandy_bar_at(const ShTandy *g, uint16_t col);
/* an energy bar at column col of the drawn page: units of 32, from the bottom a lit row and a
   dark one each (white) */
void sh_tandy_bar(const ShTandy *g, uint16_t col, uint8_t units);

/* where screen row line / 4, tile column col is on the screen */
uint16_t sh_tandy_screen_at(const ShTandy *g, uint16_t line, uint16_t col);
/* tile straight on the screen at screen row line / 4, tile column col: four rows a bank round */
void sh_tandy_tile_shown(const ShTandy *g, uint8_t tile, uint16_t line, uint16_t col);
/* a screen offset by bytes up (banks back; past the first bank round to the row above) */
uint16_t sh_tandy_banks_up(uint16_t at, uint16_t by);
/* where an energy bar straight on the screen at row line / 4, column col starts */
uint16_t sh_tandy_bar_shown_at(const ShTandy *g, uint16_t line, uint16_t col);
/* an energy bar straight on the screen at row line / 4, column col: units of 32 */
void sh_tandy_bar_shown(const ShTandy *g, uint16_t line, uint16_t col, uint8_t units);
#endif
