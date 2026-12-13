/* screen.h - frame end and video driver helpers both games share (screen.c), working on the
 * screen state (ShScreen, shared.h). */
#ifndef SHARED_SCREEN_H
#define SHARED_SCREEN_H
#include "shared.h"

/* ends a frame: flushes the sprite queue, steps the animation counters, shows the frame (show
   returns the page to draw on next) and makes the next view the current one */
void sh_frame_end(ShScreen *s, void (*flush)(void), uint16_t (*show)(void));

/* moves the next view right and down by so many pixels. When it crosses a tile, it moves the map
   position, sets the page copy one tile over (col_bytes, row_bytes: a tile column, a tile row)
   and marks the edge to draw in edges */
void sh_scroll_track(ShScreen *s, int16_t right, int16_t down, uint16_t col_bytes, uint16_t row_bytes);
/* the original's instructions for the tile crossings in edges: 7 for right or down, 6 for left or up */
int sh_scroll_insns(uint8_t edges);

/* mirrors an image in place (seg:data, its flag byte just before) through the 256-byte table at
   flip, and toggles the flag. t_*: the original's instructions at the start, a row, a part, a swap */
void sh_mirror(uint16_t seg, uint16_t data, uint16_t cols, uint16_t rows, int unit, uint16_t flip,
               int t_start, int t_row, int t_part, int t_swap);

#include "machine.h"                /* the drivers' DOS memory: sh_dos_free, sh_dos_alloc */
/* puts a driver's n routines in the game's table at slots[i]; with skip_zero, 0 entries are skipped */
void sh_driver_install(const uint16_t *slots, int n, const uint16_t *entries, int skip_zero);
#endif
