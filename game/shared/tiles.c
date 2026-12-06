/* tiles.c - moving through the stage map: what MM1 (tile_collision.c) and MM3 (player_move.c)
 * do the same way, with their differences in a ShTileRules (tiles.h). */
#include "tiles.h"

static int16_t clamp(int16_t v, int16_t lo, int16_t hi) { return v < lo ? lo : v > hi ? hi : v; }

/* the limits of a speed: -fixed..fixed, or the two words at limits */
static int16_t lim_lo(int16_t fixed, ShAddr limits) { return fixed ? (int16_t)-fixed : *sh_sword(limits, 0); }
static int16_t lim_hi(int16_t fixed, ShAddr limits) { return fixed ? fixed : *sh_sword(limits, 2); }
static int16_t clamp_dx(const ShTileRules *r, int16_t v) { return clamp(v, lim_lo(r->dx_limit, r->dx_limits), lim_hi(r->dx_limit, r->dx_limits)); }

/* the map index of the tile at pixel (x, y) */
uint16_t sh_map_index(const ShTileRules *r, uint16_t x, uint16_t y)
{
    return (uint16_t)((x >> 4) + *sh_word(r->row_start_loc, (uint16_t)(2 * (y >> 4))));
}

/* n tiles from map index i, step apart: their solid bits, the worst damage, the last tile.
   The last one with mark_bit goes to mark_loc */
static ShScan scan_tiles(const ShTileRules *r, uint16_t i, uint16_t n, uint16_t step)
{
    ShScan s = { 0, 0, 0, 0 };
    do {
        uint8_t t = sh_cell(r, i);
        uint8_t harm = sh_byte(r->harm_loc, t) & 0x7F, bits = sh_byte(r->solid_loc, t);
        if (harm > s.damage) s.damage = harm;
        s.bits |= bits;
        if (bits & r->mark_bit) *sh_word(r->mark_loc, 0) = i;
        s.last = t;
        i += step;
    } while (--n);
    s.end = i;
    return s;
}

ShScan sh_scan_down(const ShTileRules *r, uint16_t x, uint16_t top, uint16_t bottom)
{
    uint16_t rows = (uint16_t)(bottom - 1 - (top & 0xFFF0)) >> 4;
    return scan_tiles(r, sh_map_index(r, x, top), (uint16_t)(rows + 1), *sh_word(r->stride_loc, 0));
}

ShScan sh_scan_across(const ShTileRules *r, uint16_t y, uint16_t left, uint16_t right)
{
    uint16_t cols = (uint16_t)(right - (left & 0xFFF0)) >> 4;
    return scan_tiles(r, sh_map_index(r, left, y), (uint16_t)(cols + 1), 1);
}

/* The speed carries on from frame to frame. This frame's move (move_dx) adds to it, within the
   limits. Without one, or against it, it falls toward 0 by the friction of the ground (one more
   against a move; on some ground only on some frames), but not on a conveyor. move_dx gets the
   new speed where it changes */
int sh_friction(const ShTileRules *r, int16_t *speed, uint8_t kind, uint8_t *slowed)
{
    s16a *move_dx = sh_sword(r->move_dx_loc, 0);
    int16_t want = *move_dx, v = *speed;
    if (v == 0) { *speed = want; return 0; }
    int push = want != 0;
    if (push && (v ^ want) >= 0) {                  /* the same way: faster */
        *speed = *move_dx = clamp_dx(r, (int16_t)(want + v));
        return 1;
    }
    if (kind & r->conv_bit) { *speed = want; return push; }
    if (slowed) *slowed = 1;
    uint16_t slow = *sh_word(r->friction_loc, (uint16_t)((kind & 0x70) >> 3));
    if (slow & 0x80) {                              /* only on some frames */
        slow = !(sh_byte(r->tick_loc, 0) & (slow & 0x7F));
        if (!slow) push = 0;
    }
    slow += push;
    if (v >= 0) { v = (int16_t)(v - slow); if (v < 0) v = 0; }
    else { v = (int16_t)(v + slow); if (v >= 0) v = 0; }
    *speed = *move_dx = v;
    return push;
}

void sh_conveyor(const ShTileRules *r, uint8_t kind)
{
    if (!(kind & r->conv_bit)) return;
    s16a *move_dx = sh_sword(r->move_dx_loc, 0);
    int16_t push = (int16_t)((kind & 0x70) - 0x40);
    if (push >= 0) push += 0x10;
    *move_dx = clamp_dx(r, (int16_t)((push >> r->conv_shift) + *move_dx));
}

/* the speed grows by pull and this frame's move_dy, within the limits */
int16_t sh_gravity(const ShTileRules *r, int16_t vy, int8_t pull)
{
    s16a *move_dy = sh_sword(r->move_dy_loc, 0);
    int16_t v = clamp((int16_t)(vy + pull + *move_dy), lim_lo(r->dy_limit, r->dy_limits), lim_hi(r->dy_limit, r->dy_limits));
    *move_dy = v;
    return v;
}
