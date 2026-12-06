/* screen.h - what both games' frame end and video drivers do the same way with the screen state
 * (ShScreen, shared.h; screen.c): the end of a frame, the scroll's bookkeeping, mirroring a
 * sprite image in place, the drivers' DOS memory and their table of routines. */
#ifndef SHARED_SCREEN_H
#define SHARED_SCREEN_H
#include "shared.h"

/* the end of a frame: draw the queued sprites (flush), step the animation counters (the frame
   count, and four counters of 2..0 each carrying into the next), show the frame through the
   driver (show: returns the page to draw the next one on) and make the next view the current one */
void sh_frame_end(ShScreen *s, void (*flush)(void), uint16_t (*show)(void));

/* the scroll's bookkeeping, the same in the drivers of both games: the next view moves right and
   down by so many pixels; when a whole tile is crossed its map position moves and the page copy
   is set one tile over (col_bytes: a tile column in the page, row_bytes: a tile row), with edges
   saying which edge to draw */
void sh_scroll_track(ShScreen *s, int16_t right, int16_t down, uint16_t col_bytes, uint16_t row_bytes);
/* the original's instructions for the tile crossings sh_scroll_track found (edges): 7 for right
   or down, 6 for left or up */
int sh_scroll_insns(uint8_t edges);

/* mirror an image in place (seg:data, its flag byte before): each row's columns (unit bytes) in
   the other order, each byte through the 256-byte table at flip (data segment), the flag toggled.
   Timed with the original's instructions: at the start, a row, a part of a column, a swap */
void sh_mirror(uint16_t seg, uint16_t data, uint16_t cols, uint16_t rows, int unit, uint16_t flip,
               int t_start, int t_row, int t_part, int t_swap);

/* DOS: free the block at seg (ah = 49h; the registers as DOS leaves them); 1 if refused */
int sh_dos_free(uint16_t seg);
/* DOS: allocate paras paragraphs (ah = 48h, bx); 0 if there is not that much */
int sh_dos_alloc(uint16_t paras, uint16_t *seg);
/* put a driver's routines (n) in the game's table: entry i at slots[i] (data segment); with
   skip_zero, an entry of 0 leaves its slot as it is */
void sh_driver_install(const uint16_t *slots, int n, const uint16_t *entries, int skip_zero);
#endif
