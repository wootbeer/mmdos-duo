/* tile_collision.c - Mega Man (MM1): moving an object through the stage map. The map is one byte
 * per 16x16 tile; the tile tables in the data segment say what each tile is. es = data segment
 * in all of these, si = the object (through ds). */
#include "stage_play.h"

/* flags after "cmp v, 8" following "if v < -8 then v = -8": the clamp's last compare */
static uint16_t clamp8(uint16_t v)
{
    if ((int16_t)v < -8) v = 0xFFF8;
    set_cf(v < 8);
    set_zf(v == 8);
    if ((int16_t)v > 8) v = 8;
    return v;
}

// @lift 376C near
/* the tile at pixel bx (x), di (y): bx = the tile, di = the row table index */
void tile_under(void)
{
    bx >>= 4;
    di = (di & 0xFFF0) >> 3;
    bx += E16(map_rows + di);
    bx = E8(stage_map + bx);
    set_cf(0); set_zf(1);                           /* xor bh, bh */
}

// @lift 378A near
/* horizontal speed on slippery or sticky ground: move_dx = the wanted move, ah = the tile's
   attributes, al = the object's physics flags. The object's own speed (+18h) is
   kept, eased towards zero by the tile's friction. dl = 1 if moving with the speed */
void mm1_apply_friction(void)
{
    dl = 0;
    cx = move_dx;
    bx = D16(si + O_VX);
    if (bx == 0) { set_cf(0); set_zf(1); D16(si + O_VX) = cx; return; }
    if (cx != 0) {
        dl++;
        bx ^= cx;
        if (!(bx & 0x8000)) {                       /* pushing the same way: speed up, up to 8 */
            cx = clamp8(cx + D16(si + O_VX));
            move_dx = cx;
            D16(si + O_VX) = cx;
            return;
        }
    }
    if (ah & 0x80) { set_cf(0); set_zf(0); D16(si + O_VX) = cx; return; }   /* conveyor: no friction */
    bl = ah;
    cx = D16(si + O_VX);
    al &= 0xFE;
    bx &= 0x70;
    bx >>= 3;
    bx = V16(0x0B13 + bx);                          /* friction per tile kind */
    if (bl & 0x80) {                                /* only on some frames */
        dh = bl & 0x7F;
        bx = 1;
        if (anim_tick & dh) { bx = 0; dl = 0; }
    }
    dh = 0;
    bx += dx;
    if ((int16_t)cx >= 0) {
        uint16_t r = cx - bx;
        set_cf(cx < bx); set_zf(r == 0);
        cx = r;
        if (r & 0x8000) { cx = 0; set_cf(0); set_zf(1); }
    } else {
        uint32_t r = (uint32_t)cx + bx;
        set_cf(r > 0xFFFF); set_zf((uint16_t)r == 0);
        cx = (uint16_t)r;
        if (!(cx & 0x8000)) { cx = 0; set_cf(0); set_zf(1); }
    }
    move_dx = cx;
    D16(si + O_VX) = cx;
}

// @lift 3807 near
/* a conveyor belt (ah bit 80h, speed in bits 4-6) adds to move_dx, which stays within 8.
   The belt itself is not reached by the tests */
void apply_conveyor(void)
{
    if (!(ah & 0x80)) { set_cf(0); set_zf(1); return; }
    bx = ah & 0x70;
    bx -= 0x40;
    if (!(bx & 0x8000)) bx += 0x10;
    bx = (uint16_t)((int16_t)bx >> 3);
    bx = clamp8(bx + move_dx);
    move_dx = bx;
}

/* what the tiles from di on say, cx of them, di stepping by `step` (map_width or 1):
   dl = their flags or'ed, dh = the highest damage, door_tile = where a door is */
static void scan_tiles(int down_column)
{
    dx = 0;
    bx = 0;
    uint16_t step;
    do {
        bl = E8(stage_map + di);
        al = E8(tile_damage + bx) & 0x7F;
        if ((int8_t)al > (int8_t)dh) dh = al;
        al = E8(tile_flags + bx);
        dl |= al;
        if (al & 0x80) door_tile = di;
        step = down_column ? map_width : 1;
        uint16_t r = di + step;
        if (down_column) set_cf(r < di);            /* add (inc leaves cf from "test") */
        else set_cf(0);
        di = r;
        set_zf(di == 0);
    } while (--cx);
}

// @lift 383A near
/* the tiles in column di (x) from y bx to y cx: see scan_tiles */
void scan_tiles_down_column(void)
{
    bx &= 0xFFF0;
    cx = ((uint16_t)(cx - 1 - bx) >> 4) + 1;
    bx >>= 3;
    di >>= 4;
    di += E16(map_rows + bx);
    scan_tiles(1);
}

// @lift 3953 near
/* the tiles in row bx (y) from x di to x cx: see scan_tiles */
void scan_tiles_along_row(void)
{
    di &= 0xFFF0;
    cx = ((uint16_t)(cx - di) >> 4) + 1;
    di >>= 4;
    bx = (bx & 0xFFF0) >> 3;
    di += E16(map_rows + bx);
    scan_tiles(0);
}

// @lift 388A far
/* move object si across by cx pixels, stopping at walls (and with the ground's friction and
   conveyors when its physics flags say so). Returns cx = the move made, dl = tile flags met */
void move_object_x(void)
{
    uint16_t ses = es;
    dx = SEG_DATA0;
    es = dx;
    move_dx = cx;
    al = D8(si + O_PHYS);
    if (!(D16(si + O_STATE) & 0x600)) {             /* not on a ladder: the ground counts */
        bx = D16(si + O_X);
        di = D16(D16(si + O_FRAME) + F_BOTTOM) + D16(si + O_Y);
        tile_under();
        ah = E8(tile_attr + bx);
        if (al & 2) mm1_apply_friction();
        if (al & 1) apply_conveyor();
    }
    dx = 0;
    di = D16(si + O_FRAME);
    bx = D16(si + O_Y);
    cx = bx;
    bx += D16(di + F_TOP);
    cx += D16(di + F_BOTTOM);
    if (move_dx == 0) { set_cf(0); set_zf(1); }
    else if (!(move_dx & 0x8000)) {                 /* right: the column the right edge goes to */
        di = D16(di + F_RIGHT) + D16(si + O_X);
        uint16_t edge = di;
        di += move_dx;
        scan_tiles_down_column();
        di = edge;
        dl &= 0x20;
        set_cf(0); set_zf(dl == 0);
        if (dl) {                                   /* wall: stop against it */
            D16(si + O_VX) = 0;
            di = (di & 0x0F) ^ 0x0F;
            set_zf(di == 0);
            move_dx = di;
        }
    } else {                                        /* left */
        di = D16(di + F_LEFT) + D16(si + O_X);
        uint16_t edge = di;
        di += move_dx;
        scan_tiles_down_column();
        di = edge;
        dl &= 0x10;
        set_cf(0); set_zf(dl == 0);
        if (dl) {
            D16(si + O_VX) = 0;
            di = -(uint16_t)(di & 0x0F);
            set_cf(di != 0); set_zf(di == 0);
            move_dx = di;
        }
    }
    cx = move_dx;
    es = ses;
}

// @lift 3929 near
/* gravity: ah (signed) more speed down, plus move_dy, at most 15 either way; to move_dy and
   the object's speed. dx = ax */
void apply_gravity(void)
{
    bx = D16(si + O_VY);
    dx = ax;
    bx += (uint16_t)(int16_t)(int8_t)ah;
    bx += move_dy;
    if ((int16_t)bx < -15) bx = 0xFFF1;
    set_cf(bx < 15); set_zf(bx == 15);
    if ((int16_t)bx > 15) bx = 15;
    move_dy = bx;
    D16(si + O_VY) = bx;
}

// @lift 39A1 far
/* move object si down (cx > 0) or up (cx < 0) by cx pixels, bx = its move across, landing on
   floors (and ladder tops) and stopping at ceilings; gravity first if its physics flags say so.
   Returns cx = the move made, dl = the tile flags met */
void move_object_y(void)
{
    uint16_t ses = es;
    dx = SEG_DATA0;
    es = dx;
    move_dx = bx;
    move_dy = cx;
    al = D8(si + O_PHYS);
    if ((al & 4) && !(D16(si + O_STATE) & 0x600)) apply_gravity();
    di = move_dx + D16(si + O_X);
    cx = di;
    bx = D16(si + O_FRAME);
    di += D16(bx + F_LEFT);
    cx += D16(bx + F_RIGHT);
    if (move_dy == 0) {
        dx = 0;
        set_cf(0); set_zf(1);
    } else if (!(move_dy & 0x8000)) {               /* down: the row the feet go to */
        bx = D16(bx + F_BOTTOM) + D16(si + O_Y);
        uint16_t edge = bx;
        bx += move_dy;
        scan_tiles_along_row();
        bx = edge;
        cx = D16(si + O_STATE);
        int lands;
        if (!(dl & 4)) {                            /* no floor: falling */
            if (!(ch & 6)) { ch &= 0xF8; cl = 0x80; }
            lands = 0;
        } else if (ch & 6) {                        /* on a ladder: only a solid floor stops it */
            lands = !(dl & 1);
            if (lands) cx &= 0xF800;
        } else if (ch & 1) lands = (dl & 2) != 0;   /* only a ladder top stops a falling jump */
        else lands = 1;
        if (lands) {
            D16(si + O_VY) = 0;
            cx &= 0xFE00;
            ax = move_dy;
            bx = (bx + ax) & 0x0F;
            ax -= bx;                               /* down to the floor's top */
            move_dy = ax;
        }
        dl &= 6;
        D16(si + O_STATE) = cx;
        set_cf(0); set_zf(dl == 0);
    } else {                                        /* up: the row the head goes to */
        bx = D16(bx + F_TOP) + D16(si + O_Y);
        uint16_t edge = bx;
        bx += move_dy;
        scan_tiles_along_row();
        bx = edge;
        cx = D16(si + O_STATE);
        if ((dl & 8) && !((ch & 6) && (dl & 1))) {  /* a ceiling (not while on a ladder in it) */
            D16(si + O_VY) = 0;
            ax = -(uint16_t)(bx & 0x0F);
            ch &= 0xFE;
            cl = 0x80;
            dl &= 8;
            move_dy = ax;
            D16(si + O_STATE) = cx;
        } else dl &= 8;
        set_cf(0); set_zf(dl == 0);
    }
    cx = move_dy;
    es = ses;
}
