/* tiles.h - moving through the stage map, the part both games do the same way (tiles.c): the map
 * index of a pixel, scanning a column or a row of tiles, friction, conveyors and gravity.
 *
 * Both maps are a byte a 16x16 tile, row after row, with a word table of where each row starts
 * and four tables by tile number. The games name and use the tables' bits differently (MM1's
 * flags/damage/attr, MM3's solid/harm/kind), so what the shared code reads is given by a
 * ShTileRules per game: where the tables are, which bit the scans remember, the friction table,
 * the speed limits (MM1 fixed at 8 and 15, MM3 variables the player's state changes) and the
 * conveyor's push (MM1 an eighth of bits 4-6, MM3 a sixteenth). */
#ifndef SHARED_TILES_H
#define SHARED_TILES_H
#include "shared.h"

typedef struct {
    ShAddr cells_loc;           /* the map: cell i at cells_loc + i */
    ShAddr solid_loc;           /* tables by tile number: the bits the scans OR (MM1 flags, MM3 solid) */
    ShAddr harm_loc;            /*   low 7 bits: the damage (MM1 damage, MM3 harm) */
    ShAddr kind_loc;            /*   bits 4-6 friction or conveyor push, conv_bit (MM1 attr, MM3 kind) */
    ShAddr row_start_loc;       /* a word a row: the map index of its first cell */
    ShAddr stride_loc;          /* word: cells a row */
    ShAddr tick_loc;            /* byte: the frame counter (ShScreen.tick) */
    ShAddr mark_loc;            /* word: the last map index a scan found with mark_bit */
    uint8_t mark_bit;
    uint8_t conv_bit;           /* in kind: a conveyor */
    uint8_t conv_shift;         /* a conveyor's push: ((kind & 70h) - 40h, 50h up to 70h) >> conv_shift */
    ShAddr move_dx_loc, move_dy_loc;    /* words: this frame's move */
    ShAddr friction_loc;        /* 8 words by bits 4-6 of kind: the slowing a frame; 80h + n: 1 on the
                                   frames where tick & n is 0 */
    int16_t dx_limit, dy_limit; /* the speed limits, -n..n; 0: read from dx_limits, dy_limits */
    ShAddr dx_limits, dy_limits;/* words: min, max */
} ShTileRules;

/* what a scan of the map found */
typedef struct {
    uint8_t bits;               /* the tiles' solid bits, ORed */
    uint8_t damage;             /* the worst damage of them */
    uint8_t last;               /* the last tile */
    uint16_t end;               /* the map index after it */
} ShScan;

uint16_t sh_map_index(const ShTileRules *r, uint16_t x, uint16_t y);
static inline uint8_t sh_cell(const ShTileRules *r, uint16_t i) { return sh_byte(r->cells_loc, i); }
/* the tiles down the column at x, from the row of top to the row of bottom - 1 */
ShScan sh_scan_down(const ShTileRules *r, uint16_t x, uint16_t top, uint16_t bottom);
/* the tiles along the row of y, from the column of left to that of right */
ShScan sh_scan_across(const ShTileRules *r, uint16_t y, uint16_t left, uint16_t right);
/* friction on an x speed (*speed: the object's, updated) over ground of this kind; 1 if it
   pushed with a move; *slowed = 1 if friction slowed it (slowed may be NULL) */
int sh_friction(const ShTileRules *r, int16_t *speed, uint8_t kind, uint8_t *slowed);
/* a conveyor under it (kind) pushes this frame's move_dx */
void sh_conveyor(const ShTileRules *r, uint8_t kind);
/* gravity on a y speed: the new speed (move_dy gets it too) */
int16_t sh_gravity(const ShTileRules *r, int16_t vy, int8_t pull);
#endif
