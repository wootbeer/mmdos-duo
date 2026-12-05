/* player_move.c - Mega Man 3: sound effects, the map under an object, and the player's
 * movement: running, ice and conveyors, gravity, ladders, sliding, getting hurt, scrolling. */
#include "player_control.h"

// @lift BA9B near
/* start sound effect ax (0..12) on the PC speaker, if the sound is on. bx kept */
void sound_play(void)
{
    if (!sound_on) { set_cf(0); set_zf(1); return; }
    if (ax > 12) { set_cf(0); set_zf(0); return; }
    uint16_t divisors = V16(0x256 + ax * 2);
    set_if(0);
    sound_ptr = divisors;
    al = inb(0x61) | 3;                     /* speaker on, driven by the timer */
    ah = divisors >> 8;
    outb(0x61, al);
    set_if(1);
    set_cf(0); set_zf(0);
}

// @lift BABD near
/* the map tile at bx = x, di = y (pixels): bx = tile number, di = its map index */
void map_tile_at(void)
{
    uint16_t col = bx >> 4, row2 = (di & 0xFFF0) >> 3;
    di = col + map_row_offset(row2);
    bx = MAP_TILE(di);
    set_cf(0); set_zf(1);                   /* from xor bh,bh */
}

/* clamp a signed value to [lo, hi]; the flags are left by the last compare, with hi */
static uint16_t clamp_signed(uint16_t v, uint16_t lo, uint16_t hi)
{
    if ((int16_t)v < (int16_t)lo) v = lo;
    flags_cmp16(v, hi);
    if ((int16_t)v > (int16_t)hi) v = hi;
    return v;
}

// @lift BADC near
/* the object's x speed carries on (si = object, ah = the kind of tile under it, al = input).
   A move this frame adds to it; without one it slows by the tile's friction (ice slows
   less). cx = new speed (also in move_dx when it changes), dl = 1 if there was a move */
void apply_friction(void)
{
    uint16_t want = move_dx, speed = OW(si, O_VX);
    dl = 0;
    cx = want;
    bx = speed;
    if (speed == 0) { set_cf(0); set_zf(1); OW(si, O_VX) = cx; return; }
    if (want != 0) {
        dl = 1;
        bx = speed ^ want;
        if (!(bx & 0x8000)) {               /* same way: speed up, within the limits */
            cx = clamp_signed(want + speed, move_dx_min, move_dx_max);
            move_dx = cx;
            OW(si, O_VX) = cx;
            return;
        }
    }
    if (ah & 0x80) { set_cf(0); set_zf(0); OW(si, O_VX) = cx; return; }   /* conveyor: no friction */
    cx = speed;
    al &= 0xFE;
    bx = V16(0x109D + ((ah & 0x70) >> 3));  /* friction of this kind of tile */
    if (bl & 0x80) {                        /* slows only on some frames */
        dh = bl & 0x7F;
        bx = 1;
        if (frame_count & dh) { bx = 0; dl = 0; }
    }
    dh = 0;
    bx += dx;
    if ((int16_t)cx >= 0) {
        uint16_t r = cx - bx;
        flags_cmp16(cx, bx);
        cx = r;
        if (r & 0x8000) { cx = 0; flags_logic(0); }
    } else {
        uint16_t r = cx + bx;
        flags_add16(cx, bx);
        cx = r;
        if (!(r & 0x8000)) { cx = 0; flags_logic(0); }
    }
    move_dx = cx;
    OW(si, O_VX) = cx;
}

// @lift BB59 near
/* conveyor belts: a tile kind with bit 80h (in ah) pushes move_dx by its speed (bits 4-6) */
void conveyor_push(void)
{
    if (!(ah & 0x80)) { set_cf(0); set_zf(1); return; }
    int16_t push = (int16_t)((ah & 0x70) - 0x40);
    if (push >= 0) push += 0x10;
    bx = clamp_signed((uint16_t)((push >> 4) + move_dx), move_dx_min, move_dx_max);
    move_dx = bx;
}

/* what the tiles scanned have: dh = the worst damage, dl = their solid bits ORed,
   hit_map_index = the last one with bit 80h. Returns with bx = the last tile */
static void scan_tile(void)
{
    bx = MAP_TILE(di);
    al = TILE_HARM(bx) & 0x7F;
    if ((int8_t)al > (int8_t)dh) dh = al;
    al = TILE_SOLID(bx);
    dl |= al;
    if (al & 0x80) hit_map_index = di;
}

// @lift BB90 near
/* scan the map down a column: di = x, bx = top y, cx = bottom y. dl/dh as scan_tile */
void scan_column(void)
{
    bx &= 0xFFF0;
    cx = ((uint16_t)(cx - 1 - bx) >> 4) + 1;
    di = (di >> 4) + map_row_offset(bx >> 3);
    dx = 0; bx = 0;
    do {
        scan_tile();
        flags_add16(di, map_stride);
        di += map_stride;
    } while (--cx);
}

// @lift BBDD near
/* move the object (si) sideways by cx, stopping at walls: friction, conveyors and the
   object's own hook first. Returns cx = the move, dh = damage from the tiles touched */
void move_x(void)
{
    move_dx = cx;
    al = OB(si, O_PHYS);
    dx = 0;
    bx = OW(si, O_VX);
    if (OW(si, O_STATE) & ST_LADDER) { set_cf(0); set_zf(0); cx = move_dx; return; }
    bx = OW(si, O_X); di = OW(si, O_BOTTOM);
    map_tile_at();
    ah = TILE_KIND(bx);
    if (al & 2) apply_friction();
    if (al & 1) conveyor_push();
    if (al & 8) { call_asm(0xADA8); dx = 0; }
    cx = OW(si, O_BOTTOM);
    bx = OW(si, O_VX);
    flags_cmp16(move_dx, 0);
    if (move_dx != 0) {
        int right = (int16_t)move_dx > 0;
        uint16_t edge = OW(si, right ? O_RIGHT : O_LEFT);
        bx = OW(si, O_TOP);
        di = edge + move_dx;
        scan_column();
        di = edge;
        bx = OW(si, O_VX);
        dl &= right ? 0x20 : 0x10;
        flags_logic(dl);
        if (dl) {                           /* a wall: stop at it */
            OW(si, O_VX) = 0;
            if (right) { di = (di & 0xF) ^ 0xF; flags_logic(di); }
            else { di &= 0xF; flags_neg16(di); di = -di; }
            move_dx = di;
        }
    }
    cx = move_dx;
}

// @lift BC79 near
/* gravity: the y speed grows by ah (signed), plus move_dy, within move_dy_min/max. dx = ax */
void gravity(void)
{
    dx = ax;
    bx = OW(si, O_VY) + (int8_t)ah + move_dy;
    bx = clamp_signed(bx, move_dy_min, move_dy_max);
    move_dy = bx;
    OW(si, O_VY) = bx;
}

// @lift BCA5 near
/* scan the map along a row: bx = y, di = left x, cx = right x. dl/dh as scan_tile,
   al = the kind of the last tile */
void scan_row(void)
{
    di &= 0xFFF0;
    cx = ((uint16_t)(cx - di) >> 4) + 1;
    di = (di >> 4) + map_row_offset((bx & 0xFFF0) >> 3);
    dx = 0; bx = 0;
    do {
        scan_tile();
        di++;
        al = TILE_KIND(bx);
    } while (--cx);
    set_cf(0); set_zf(di == 0);
}

// @lift BCF6 near
/* move the object (si) up or down: bx = x move, cx = y move. Gravity first; lands on floors
   (and ladder tops), bumps heads. Returns cx = the y move, dl = 4 landed / 8 bumped, the state
   word updated */
void move_y(void)
{
    move_dx = bx;
    move_dy = cx;
    al = OB(si, O_PHYS);
    if (!(OW(si, O_STATE) & ST_LADDER)) {
        if (al & 4) gravity();
        if (al & 8) call_asm(0xAE7D);
    }
    di = move_dx + OW(si, O_LEFT);
    cx = move_dx + OW(si, O_RIGHT);
    flags_cmp16(move_dy, 0);
    if (move_dy == 0) { dx = 0; bx = OW(si, O_VY); cx = move_dy; return; }
    if ((int16_t)move_dy > 0) {             /* falling: the row under the feet */
        uint16_t bottom = OW(si, O_BOTTOM);
        bx = bottom + move_dy;
        scan_row();
        bx = bottom;
        cx = OW(si, O_STATE);
        int land;
        if (!(dl & 4)) {
            land = 0;
            if (!(cx & 0x8160)) cx = 8;     /* nothing under: falling */
        } else if (cl & ST_LADDER) {
            land = !(dl & 0x40);            /* climbing down onto a ladder top keeps climbing */
            if (land) cx = 0;
        } else {
            land = !(cl & ST_KNOCKBACK) || (dl & 8);
        }
        if (land) {                         /* stand on the floor */
            cl &= 0xE0;
            bx = (bx + move_dy) & 0xF;
            move_dy -= bx;
            bx = OW(si, O_VY);
            OW(si, O_VY) = 0;
            dl &= 4;
            ch |= 1;
            al &= 0xF;
            flags_cmp8(al, 0xF);
            if (al != 0xF) { ch &= 0xFE; flags_logic(ch); }
        } else {
            dl &= 4; flags_logic(dl);
            bx = OW(si, O_VY);
        }
        OW(si, O_STATE) = cx;
    } else {                                /* rising: the row above the head */
        uint16_t top = OW(si, O_TOP);
        bx = top + move_dy;
        scan_row();
        bx = top;
        cx = OW(si, O_STATE);
        if (!(dl & 8) || ((cl & ST_LADDER) && (dl & 0x40))) {
            dl &= 8; flags_logic(dl);
            bx = OW(si, O_VY);
            cx = move_dy;
            return;
        }
        ax = -(bx & 0xF);                   /* head bump: stop under the ceiling */
        bx = OW(si, O_VY);
        OW(si, O_VY) = 0;
        dl &= 8;
        set_cf(0); set_zf(!(ch & 1));
        if (!(ch & 1)) cx = 8;
        move_dy = ax;
        OW(si, O_STATE) = cx;
    }
    cx = move_dy;
}

// @lift BDE2 near
/* set the object's (si) animation to di; a new one moves the box top by its offset. bx kept */
void set_anim(void)
{
    flags_cmp16(OW(si, O_ANIM), di);
    if (OW(si, O_ANIM) != di) {
        OW(si, O_ANIM) = di;
        flags_add16(OW(si, O_Y), V16(di + 4));
        OW(si, O_TOP) = OW(si, O_Y) + V16(di + 4);
    }
}

// @lift BDF6 near
/* a scripted move of the player (status 80h): the move and the scroll come from
   auto_move_*. cf = it was one */
void auto_move(void)
{
    if (!(player_status & 0x80)) { set_cf(0); set_zf(1); return; }
    move_dx = auto_move_dx;
    move_dy = auto_move_dy;
    bx = auto_scroll_x;
    cx = auto_scroll_y;
    uint16_t sdi = di;
    call_vector(VID_SCROLL);
    di = sdi;
    set_cf(1);
}

// @lift BE1F near
/* a vertical screen change in progress: scroll 16 lines more (scroll_y_left counts up to 0)
   - not reached by the tests */
void scroll_step(void)
{
    ax = scroll_y_left;
    cx = 0xFFF0;
    if (al & 0xF) { cx = ax | 0xFFF0; ax &= 0xFFF0; }
    ax += 0x10;
    scroll_y_left = ax;
    bx = 0;
    call_vector(VID_SCROLL);
}

// @lift BE3E near
/* hurt: the player is pushed back for 16 frames, then blinks to frame 32.
   cf = still pushed back (move_dx set); ah = 8 (under a low ceiling) becomes FFh */
void hurt_knockback(void)
{
    uint8_t t = ++OB(si, O_TIMER);
    if (t & 0x20) {
        OB(si, O_FLAGS) &= ~FL_HURT;
        set_zf(OB(si, O_FLAGS) == 0); set_cf(0);
        return;
    }
    if (t & 0x10) { set_zf(0); set_cf(0); return; }
    if (ah == 8) { ah = 0xFF; di = (t & 2) ? 0xBB1 : 0xB69; }
    else di = (t & 2) ? 0xB57 : 0xB45;
    set_anim();
    OW(si, O_VX) = 0;
    move_dx = (OB(si, O_FACING) & 0x80) ? 2 : (uint16_t)-2;
    set_zf(0); set_cf(1);
}

/* is there a wall (these solid bits) beside the object, side = +16 or -16, at its top or
   its bottom? Leaves bx, di as the original's two lookups do */
static int wall_beside(int side, uint8_t bits)
{
    uint16_t x = OW(si, O_X) + side;
    bx = x; di = OW(si, O_TOP);
    map_tile_at();
    int hit = TILE_SOLID(bx) & bits;
    bx = x;
    if (hit) return 1;
    di = OW(si, O_BOTTOM);
    map_tile_at();
    return (TILE_SOLID(bx) & bits) != 0;
}

/* jump off a ladder or a ledge: dx = in the air, move up 12, facing the arrow pressed */
static void jump_up(void)
{
    dx = 8;
    move_dy = (uint16_t)-12;
    di = 0xB21;
    input_bits &= ~0x40;
    if (al & 3) {
        cx = (al & 1) ? 2 : (uint16_t)-2;
        OB(si, O_FACING) = ch;
        move_dx = cx;
    }
}

// @lift BE8E near
/* on a ladder (dl = state 20h/40h, al = input): climb, get off at the top or the bottom,
   jump off sideways, shoot. dx = the new state */
void ladder_control(void)
{
    if (dl & ST_LADDER_TOP) {               /* getting off at the top, over 4 frames */
        OW(si, O_VY) = 0;
        if (--OB(si, O_COUNT) != 0) { set_cf(0); set_zf(0); return; }
        move_dy = 0x10;
        di = 0xA6D;
        if (!(dl & 0x20)) { move_dy = (uint16_t)-13; di = 0xA25; OB(si, O_STEP) = 0; }
        set_anim();
        return;
    }
    if (al & 0x20) {                        /* shooting: turn to the arrow pressed */
        if (al & 3) { bl = (al & 1) ? 0 : 0xFF; OB(si, O_FACING) = bl; }
        di = 0xAA3;
        set_anim();
        return;
    }
    if (al & 8) {                           /* up */
        uint16_t top = OW(si, O_TOP);
        bx = OW(si, O_X); di = top;
        map_tile_at();
        di = top;
        if (TILE_SOLID(bx) & 0x40) { move_dy = (uint16_t)-4; OB(si, O_COUNT)++; goto climb; }
        dx = 0x40;                          /* the ladder ends: climb over the top */
        di = (di & 0xFFF0) + 0x10 - OW(si, O_Y);
        move_dy = di;
        OW(si, O_VY) = 0;
        OB(si, O_COUNT) = 4;
        di = 0xA91;
        set_anim();
        return;
    }
    if (al & 4) {                           /* down */
        bx = OW(si, O_X); di = OW(si, O_BOTTOM);
        map_tile_at();
        if (TILE_SOLID(bx) & 0x40) { move_dy = 4; OB(si, O_COUNT)++; goto climb; }
        dx = 8;                             /* off the bottom: fall */
        di = 0xB21;
        set_anim();
        return;
    }
    if (al & 0x40) {                        /* jump: only if nothing is in the way */
        if ((al & 1) || !(al & 2)) {        /* (with right held it never jumps: as the original) */
            if (wall_beside(0x10, 0x10)) goto climb;
            if (al & 1) goto climb;
        }
        if (wall_beside(-0x10, 0x20)) goto climb;
        jump_up();
        set_anim();
        return;
    }
climb:
    di = (OB(si, O_COUNT) & 4) ? 0xA7F : 0xA6D;
    set_anim();
}

/* up/down at a ladder (top or bottom of the body by the arrow): line up on it and stop
   falling. 1 if there is one */
static int grab_ladder(void)
{
    bx = OW(si, O_X);
    di = (al & 8) ? OW(si, O_TOP) : OW(si, O_BOTTOM);
    map_tile_at();
    if (!(TILE_SOLID(bx) & 0x40)) return 0;
    cx = OW(si, O_X);
    cx = -((cx & 0xF) - 8);
    move_dx = cx;
    OW(si, O_VY) = 0;
    return 1;
}

// @lift BFD2 near
/* in the air (dl = state 1..1Fh, al = input, ah = the tile kind - 7): grab a ladder with
   up/down, steer, shoot. dx = the new state */
void airborne_control(void)
{
    if (ah == 8) {                          /* under a low ceiling: keep sliding */
        dx = 0x100;
        ah = 0xFF;
        OW(si, O_VY) = 4;
        if (OB(si, O_FLAGS) & FL_HURT) OW(si, O_VY) = 0;
        set_cf(0); set_zf(!(OB(si, O_FLAGS) & FL_HURT));
        return;
    }
    if ((al & 0xC) && grab_ladder()) {
        dx = 0x20;
        move_dy = 0;
        OB(si, O_COUNT) = 0;
        di = 0xA6D;
        set_anim();
        return;
    }
    if (!(dl & 0x18)) {                     /* the jump starts */
        dl++;
        move_dy = (uint16_t)-10;
        OW(si, O_VY) = 0;
        if (!(al & 0x10)) { dl = 8; move_dy = (uint16_t)-6; }
    }
    di = 0xB21;
    input_bits &= ~0x40;
    if (al & 3) {
        cx = (al & 1) ? 2 : (uint16_t)-2;
        OB(si, O_FACING) = ch;
        move_dx = cx;
    }
    if (al & 0x20) di = 0xB33;              /* shooting */
    set_anim();
}

// @lift C076 near
/* sliding (state 100h; al = input): jump out of it if there is room, grab a ladder,
   keep going while the ceiling is low. dx = the new state */
void slide_control(void)
{
    if ((al & 0x40) && (al & 8)) {          /* up + jump: stand up if there is room */
        bx = OW(si, O_X); di = OW(si, O_Y) - 12;
        map_tile_at();
        cl = TILE_KIND(bx) & 0xF;
        if (cl != 0xF) {
            dx = 0;
            cl -= 7;
            dl = cl;
            OW(si, O_VY) = 0;
            move_dy = (uint16_t)-12;
            input_bits &= ~0x40;
            di = 0xB21;
            goto walk;
        }
    }
    ah = 0xFF;
    if (!(al & 0xC)) {
        if ((int16_t)OW(si, O_VY) < -1) OW(si, O_VY)++;
    } else {
        move_dy = (uint16_t)-1;
        if (!(al & 8)) move_dy = 2;
        if (grab_ladder()) {
            dx = 0x20;
            move_dy = 0;
            OB(si, O_COUNT) = 0;
            di = 0xA6D;
            set_anim();
            return;
        }
    }
    if ((int16_t)move_dy <= 0) {            /* still under a low ceiling? */
        bx = OW(si, O_X);
        di = OW(si, O_Y) + OW(si, O_VY) + move_dy - 1;
        uint16_t y = di;
        map_tile_at();
        di = y;
        cl = TILE_KIND(bx) & 0xF;
        if (cl != 0xF) { OW(si, O_VY) = 1; move_dy = 0; }
    }
walk:
    if (al & 0xF) {
        if (al & 3) {
            cx = (al & 1) ? 2 : (uint16_t)-2;
            OB(si, O_FACING) = ch;
            move_dx = cx;
        }
        if (!(dx & 0x1F)) {
            bx = (OB(si, O_STEP) >> 1) & 6;
            di = V16(0x10B7 + bx);
            OB(si, O_STEP) = (OB(si, O_STEP) + 1) & 0xF;
            if (al & 0x20) di = 0xB9F;
        }
    } else {
        OB(si, O_STEP) = 0;
        if (!(dx & 0x1F)) di = (al & 0x20) ? 0xB9F : 0xB69;
    }
    set_anim();
}

// @lift C194 near
/* on the ground (al = input, ah = the tile kind - 7): jump, slide, climb, walk, stand.
   dx = the new state */
void ground_control(void)
{
    if (al & 0x40) {                        /* jump */
        input_bits &= ~0x40;
        if (ah == 8) {                      /* under a low ceiling: slide instead */
            dx = 0x100;
            di = V16(0x10B7);
            ah = 0xFF;
        } else {
            dx = 0x10;
            di = 0xB21;
            if (!(al & 4)) {
                dl = ah;
                OW(si, O_VY) = 0;
                move_dy = (uint16_t)-12;
            }
        }
    } else if (al & 0xC) {                  /* up/down onto a ladder */
        bx = OW(si, O_X);
        di = (al & 8) ? OW(si, O_TOP) : OW(si, O_BOTTOM);
        map_tile_at();
        if (TILE_SOLID(bx) & 0x40) {
            cx = OW(si, O_X);
            cx = -((cx & 0xF) - 8);
            move_dx = cx;
            OW(si, O_VY) = 0;
            if (al & 8) {
                dx = 0x20;
                move_dy = (uint16_t)-4;
                OB(si, O_COUNT) = 0;
                di = 0xA6D;
            } else {                        /* down from a ladder top */
                dx = 0x60;
                move_dy = 0xD;
                OW(si, O_VY) = 0;
                OB(si, O_COUNT) = 4;
                di = 0xA91;
            }
            set_anim();
            return;
        }
    }
    if (al & 3) {                           /* walk */
        cx = (al & 1) ? 2 : (uint16_t)-2;
        OB(si, O_FACING) = ch;
        move_dx = cx;
        if (!(dx & 0x11F)) {
            bx = (OB(si, O_STEP) >> 1) & 0xFE;
            di = V16(0x10AD + bx);
            if (++OB(si, O_STEP) >= 0x14) OB(si, O_STEP) = 4;
            if (al & 0x20) di += 0x12;
        }
    } else {                                /* stand */
        OB(si, O_STEP) = 0;
        if (!(dx & 0x11F)) {
            di = 0xA5B;
            if (!(al & 0x20)) {
                di = 0xA25;
                al = frame_count & 0x3F;
                if (al <= 6) di = 0xA37;    /* blink */
            }
        }
    }
    set_anim();
}

// @lift C284 near
/* the player takes dh damage (20h and up even when blinking or invincible). Dead at 0 */
void player_damage(void)
{
    if (dh < 0x20) {
        if (OB(si, O_FLAGS) & FL_HURT) { set_cf(0); set_zf(0); return; }
        if (cheats & 8) { set_cf(0); set_zf(0); return; }
    }
    ax = 4;
    sound_play();
    OB(si, O_FLAGS) |= FL_HURT;
    OB(si, O_TIMER) = 0;
    if (!(OW(si, O_STATE) & ST_SLIDE)) OW(si, O_STATE) = ST_KNOCKBACK;
    uint8_t h = OB(si, O_HEALTH);
    flags_cmp8(h, dh);
    OB(si, O_HEALTH) = h - dh;
    if ((int8_t)h <= (int8_t)dh) {
        OB(si, O_HEALTH) = 0;
        player_status = 0x41;
    }
}

// @lift C2BF near
/* scroll to follow the player: x by move_dx, y when the feet leave the middle band of the
   screen; a step into a passage (ah > 0) starts a screen change */
void scroll_follow(void)
{
    bx = 0; cx = 0;
    if (!(player_status & 1)) {
        cx = OW(si, O_BOTTOM) + move_dy - camera_y - 0x40;
        if (!(cx & 0x8000)) {
            cx -= 0x40;
            if (cx & 0x8000) {
                if ((int8_t)ah > 0 && !(OW(si, O_STATE) & 0x817F)) scroll_y_left = cx;
                cx = 0;
            }
        }
        bx = move_dx;
    }
    call_vector(VID_SCROLL);
}

// @lift C2FA near
/* the player's frame: read the controls, move with the map, take damage, scroll, draw
   the player and the health bars */
void player_update(void)
{
    si = map_seg();
    es = si;
    hit_map_index = 0;
    si = PLAYER;
    move_dx = 0; move_dy = 0;
    move_dx_min = (uint16_t)-8; move_dx_max = 8;
    move_dy_min = (uint16_t)-15; move_dy_max = 15;
    auto_move();
    if (get_cf()) goto moved;
    if (scroll_y_left != 0) { scroll_step(); goto moved; }

    al = input_bits;
    dx = OW(si, O_STATE);
    bx = OW(si, O_X); di = OW(si, O_Y);
    map_tile_at();
    ah = (TILE_KIND(bx) & 0xF) - 7;
    int pushed_back = 0;
    if (OB(si, O_FLAGS) & FL_HURT) { hurt_knockback(); pushed_back = get_cf(); }
    if (!pushed_back) {
        if (dl & 0x1F) airborne_control();
        else if (dl & ST_LADDER) ladder_control();
        else if (dh & 1) {
            slide_control();
            move_dy_min = (uint16_t)-4; move_dy_max = 4;
            move_dx_min = (uint16_t)-6; move_dx_max = 6;
        } else {
            ground_control();
            if (ah == 8) { move_dx_min = (uint16_t)-4; move_dx_max = 4; }
        }
    }
    OW(si, O_STATE) = dx;
    {
        uint16_t input = ax, player = si;
        cx = move_dx;
        move_x();
        move_dx = cx;
        ax = input;
        uint16_t x_hits = dx, old_state = OW(si, O_STATE);
        bx = move_dx; cx = move_dy;
        move_y();
        move_dy = cx;
        ax = old_state;
        if (!(OB(si, O_FLAGS) & FL_HURT) && (al & 0x18) && !(OW(si, O_STATE) & 0x18)) {
            ax = 2;                         /* landed */
            sound_play();
        }
        ax = x_hits;
        si = player;
        if (dh < ah) dh = ah;               /* the worse of the two damages */
        if (dh) player_damage();
        ax = input;
        scroll_follow();
    }
moved:
    if ((OW(si, O_STATE) & ST_LADDER_TOP) && OW(si, O_ANIM) != 0xA91) {
        OW(si, O_STATE) &= 0xFFBF;
        OW(si, O_VY) = 0;
    }
    /* hurt: blink, drawn every other frame from frame 16 */
    if (!(OB(si, O_FLAGS) & FL_HURT) || !(OB(si, O_TIMER) & 0x10) || (OB(si, O_TIMER) & 1)) {
        di = OW(si, O_ANIM);
        al = 0x40;
        call_asm(0xB6FB);
    }
    ax = OW(si, O_X); bx = OW(si, O_Y);
    player_prev_x = ax; player_prev_y = bx;
    ax = move_dx; bx = move_dy;
    OW(si, O_LEFT) += ax; OW(si, O_X) += ax; OW(si, O_RIGHT) += ax;
    OW(si, O_TOP) += bx; OW(si, O_Y) += bx; OW(si, O_BOTTOM) += bx;
    di = 0xBD2;
    ch = OB(si, O_HEALTH); cl = 3;
    call_vector(VID_DRAW_BAR);
    di = weapon - 1;
    if (!(di & 0x8000)) {
        ch = weapon_energy(di); cl = weapon_color(di);
        di = 0xBD4;
        call_vector(VID_DRAW_BAR);
    }
    al = player_status;
    set_cf(0); set_zf(!(al & 0xC0));
    if (!(al & 0xC0)) call_asm(0x8121);
}
