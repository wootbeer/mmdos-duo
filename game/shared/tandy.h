/* tandy.h - Tandy driver code both games share (tandy.c). Pages live in main memory, 168 bytes a
 * row, 208 rows, each with its own mask buffer (ShView.aux); tiles are 128 bytes with masks 8000h
 * after them. The caller picks the mask buffer: MM1 draws the next page's tile masks into the
 * shown page's (a quirk of the original). */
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
/* draws every tile of the view, from map byte map, onto page seg through the game's tile function */
void sh_tandy_view(const ShTandy *g, uint16_t seg, uint16_t map, ShTileFn *tile);
/* scrolls the next view: copies the drawn page and masks into it, then draws the new edges */
void sh_tandy_scroll(const ShTandy *g, int16_t right, int16_t down, ShTileFn *tile);

/* where an energy bar at column col starts on the drawn page (it keeps still on the screen) */
uint16_t sh_tandy_bar_at(const ShTandy *g, uint16_t col);
/* energy bar at column col of the drawn page: units of 32, each a lit and a dark row (white) */
void sh_tandy_bar(const ShTandy *g, uint16_t col, uint8_t units);

/* where screen row line / 4, tile column col is on the screen */
uint16_t sh_tandy_screen_at(const ShTandy *g, uint16_t line, uint16_t col);
/* tile straight on the screen at screen row line / 4, tile column col */
void sh_tandy_tile_shown(const ShTandy *g, uint8_t tile, uint16_t line, uint16_t col);
/* a screen offset moved back by bytes, wrapping past the first bank to the row above */
uint16_t sh_tandy_banks_up(uint16_t at, uint16_t by);
/* where an energy bar straight on the screen at row line / 4, column col starts */
uint16_t sh_tandy_bar_shown_at(const ShTandy *g, uint16_t line, uint16_t col);
/* an energy bar straight on the screen at row line / 4, column col: units of 32 */
void sh_tandy_bar_shown(const ShTandy *g, uint16_t line, uint16_t col, uint8_t units);
#endif
