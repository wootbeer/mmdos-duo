/* player_weapons.c - Mega Man 3: firing the Mega Buster and the six weapons, moving the
 * shots, shots breaking blocks, items, and enemies touching the player or being shot. */
#include "player_control.h"

/* set up shot s: physics, animation, facing, speed, at (dx, cx) */
static void shot_place(uint16_t s, uint8_t phys, uint16_t anim, uint8_t facing, uint16_t vx, uint16_t vy)
{
    OB(s, O_FLAGS) |= FL_ACTIVE;
    OB(s, O_PHYS) = phys;
    OB(s, O_FACING) = facing;
    OW(s, O_ANIM) = anim;
    OW(s, O_VX) = vx;
    OW(s, O_VY) = vy;
    OW(s, O_Y) = cx;
    OW(s, O_X) = dx;
}

/* the box of shot s from its animation, as 8143 does */
static void shot_box(uint16_t s)
{
    si = s;
    di = OW(si, O_ANIM);
    call_asm(0x8143);
}

/* fire one shot from slot s (si = the player) */
static void fire_one(uint16_t s, uint8_t phys, uint16_t anim, uint16_t vx)
{
    cx += OW(si, O_Y);
    dx += OW(si, O_X);
    shot_place(s, phys, anim, bh, vx, 0);
}

/* fire three shots at once, the second and third slower by a quarter each, rising by
   vy1/vy2/vy3; uses all three slots */
static void fire_three(uint8_t phys, uint16_t anim, uint16_t vy1, uint16_t vy2, uint16_t vy3)
{
    uint8_t facing = bh;
    ax = sar16(bx, 2);
    cx += OW(si, O_Y);
    dx += OW(si, O_X);
    shot_place(SHOT0, phys, anim, facing, bx, vy1);
    bx -= ax;
    shot_place(SHOT0 + OBJ_SIZE, phys, anim, facing, bx, vy2);
    bx -= ax;
    shot_place(SHOT0 + 2 * OBJ_SIZE, phys, anim, facing, bx, vy3);
    for (int k = 0; k < 3; k++) OB(SHOT0 + k * OBJ_SIZE, O_STEP) = 6;
    for (int k = 0; k < 3; k++) shot_box(SHOT0 + k * OBJ_SIZE);
}

/* weapon w needs the first slot free (di) and this much energy; flags as the failed test */
static int can_fire(int w, uint8_t cost)
{
    flags_cmp16(di, SHOT0);
    if (di != SHOT0) return 0;
    flags_cmp8(weapon_energy(w - 1), cost);
    if (weapon_energy(w - 1) < cost) return 0;
    weapon_energy(w - 1) -= cost;
    return 1;
}

/* a three-shot weapon needs all three slots free */
static int can_fire_three(int w, uint8_t cost)
{
    flags_cmp16(di, SHOT0);
    if (di != SHOT0) return 0;
    set_cf(0); set_zf(0);
    if (OB(SHOT0 + OBJ_SIZE, O_FLAGS) & FL_ACTIVE) return 0;
    if (OB(SHOT0 + 2 * OBJ_SIZE, O_FLAGS) & FL_ACTIVE) return 0;
    flags_cmp8(weapon_energy(w - 1), cost);
    if (weapon_energy(w - 1) < cost) return 0;
    weapon_energy(w - 1) -= cost;
    return 1;
}

// @lift C485 near
/* fire the current weapon from the player (si) into the free shot slot di */
void weapon_fire(void)
{
    uint16_t state = OW(si, O_STATE);
    bx = 0xC;                               /* speed */
    dx = 0x18;                              /* in front of the player */
    if (state & 0x1F) cx = (uint16_t)-5;    /* height of the gun: in the air */
    else if (state & ST_LADDER) cx = (uint16_t)-8;
    else if (state & ST_SLIDE) cx = 9;
    else cx = (uint16_t)-5;
    if (OB(si, O_FACING) & 0x80) { bx = -bx; dx = -dx; }

    int w = weapon < 6 ? weapon : 6;
    ax = weapon < 6 ? (uint16_t)-1 : weapon - 6;   /* what the original's count down leaves */
    switch (w) {
    case 0:                                 /* Mega Buster: any free slot */
        fire_one(di, 0, 0xCD1, bx);
        shot_box(di);
        break;
    case 1:
        if (!can_fire(w, 3)) return;
        bx = sar16(bx, 1);
        fire_one(SHOT0, 0, 0xBC3, bx);
        shot_box(di);
        break;
    case 2:                                 /* swings back and forth */
        if (!can_fire(w, 3)) return;
        bx = (uint16_t)(sar16(bx, 3) << 1);
        fire_one(SHOT0, 0, 0xBE7, bx);
        OW(SHOT0, O_SPEED) = bx;
        OB(SHOT0, O_STEP) = 6;
        OB(SHOT0, O_COUNT) = 2;
        shot_box(di);
        break;
    case 3:                                 /* three, falling */
        if (!can_fire_three(w, 2)) return;
        fire_three(4, 0xC1D, (uint16_t)-6, (uint16_t)-3, 0);
        break;
    case 4:
        if (!can_fire(w, 2)) return;
        fire_one(SHOT0, 0, 0xC53, bx);
        shot_box(di);
        break;
    case 5:                                 /* three, spreading up */
        if (!can_fire_three(w, 4)) return;
        fire_three(0, 0xC77, 0, (uint16_t)-2, (uint16_t)-4);
        break;
    default:
        if (!can_fire(w, 2)) return;
        fire_one(SHOT0, 0, 0xCAD, bx);
        shot_box(di);
        break;
    }
    ax = 1;
    sound_play();
}

// @lift C816 near
/* Space pressed: fire into the first free shot slot (not while pushed back by a hit) */
void fire_button(void)
{
    si = map_seg();
    es = si;
    set_cf(0); set_zf(!(input_bits & 0x80));
    if (!(input_bits & 0x80)) return;
    input_bits &= 0x7F;
    if (OB(PLAYER, O_FLAGS) & FL_HURT) {
        set_cf(0); set_zf(!(OB(PLAYER, O_TIMER) & 0x10));
        if (!(OB(PLAYER, O_TIMER) & 0x10)) return;
    }
    si = PLAYER;
    for (di = SHOT0; di <= SHOT_LAST; di += OBJ_SIZE)
        if (!(OB(di, O_FLAGS) & FL_ACTIVE)) { weapon_fire(); return; }
    set_cf(0); set_zf(0);
}

// @lift C850 near
/* a block breaks: five pieces fly out from the shot's place (si) for 1Ch frames
   - not reached by the tests */
void block_debris(void)
{
    static const uint8_t kind[5] = { 0x0B, 0x0D, 0x0F, 0x11, 0x13 };
    static const uint16_t vx[5] = { 5, 0xFFF1, 0xC, 0xFFF4, 0xA };
    static const uint16_t vy[5] = { 0xFFFB, 0xFFF9, 4, 0xE, 0xFFFD };
    block_debris_on = 0x1C;
    for (int k = 0; k < 5; k++) {
        uint16_t o = DEBRIS + k * OBJ_SIZE;
        OB(o, O_FLAGS) = 0x80;
        OB(o, O_PHYS) = kind[k];
        OB(o, O_DAMAGE) = 1;
        OW(o, 0x1C) = vx[k];                /* the pieces' own speed fields */
        OW(o, 0x1E) = vy[k];
    }
    /* positions: pieces 0, 2 left of the block, 1, 3 right; 0, 3 above, 1, 2 below */
    uint16_t x = OW(si, O_X), y = OW(si, O_Y);
    uint16_t last = DEBRIS + 4 * OBJ_SIZE;
    OW(last, O_X) = x;
    OW(DEBRIS, O_X) = x - 5;
    OW(DEBRIS + 2 * OBJ_SIZE, O_X) = x - 5;
    OW(DEBRIS + OBJ_SIZE, O_X) = x + 5;
    OW(DEBRIS + 3 * OBJ_SIZE, O_X) = x + 5;
    OW(last, O_Y) = y;
    OW(DEBRIS, O_Y) = y - 5;
    OW(DEBRIS + 3 * OBJ_SIZE, O_Y) = y - 5;
    OW(DEBRIS + OBJ_SIZE, O_Y) = y + 5;
    OW(DEBRIS + 2 * OBJ_SIZE, O_Y) = y + 5;
    /* the last piece is big: its box is 27h wide and high around the block */
    OW(last, O_LEFT) = x - 0x14;
    OW(last, O_RIGHT) = x + 0x13;
    OW(last, O_TOP) = y - 0x14;
    OW(last, O_BOTTOM) = y + 0x13;
    ax = 9;
    sound_play();
}

// @lift C921 near
/* the shot si is at di = x, bx = y: a breakable column of blocks there breaks if this
   weapon breaks it (the whole column, redrawn), other solid tiles stop the shot.
   zf = the shot is gone */
void shot_hits_map(void)
{
    dx = map_seg();
    es = dx;
    di >>= 4;
    cx = di;                                /* column */
    bx = (bx & 0xFFF0) >> 3;
    dx = bx >> 1;                           /* row */
    di += map_row_offset(bx);
    bx = MAP_TILE(di);
    if (!(TILE_BREAK(bx) & 0x10)) {
        if (TILE_SOLID(bx) & 0x30) goto stopped;
        goto done;
    }
    if (block_debris_on != 0) goto stopped;
    do {                                    /* up to the top of the column */
        di -= map_stride;
        dx--;
        bl = MAP_TILE(di);
    } while (TILE_BREAK(bx) & 0x10);
    di += map_stride;
    dx++;
    ax = weapon;
    call_asm(0x80F0);                       /* cf = this weapon breaks it */
    if (!get_cf()) {
        ax = 6;                             /* clink */
        sound_play();
        goto stopped;
    }
    block_debris();
    for (;;) {                              /* each block down the column: its next tile */
        bx = MAP_TILE(di);
        al = TILE_BREAK(bx);
        if (!(al & 0x10)) break;
        bl++;
        if (al & 0xC) { bl++; if (al & 8) bl++; }
        SET8(es, (uint16_t)(0x400 + di), bl);
        uint16_t scx = cx, sdx = dx, sdi = di, ssi = si, sds = ds, ses = es;
        ah = bl;
        di = cx;
        bx = dx;
        call_vector(VID_DRAW_TILE);
        es = ses; ds = sds;
        si = ssi; di = sdi; dx = sdx; cx = scx;
        di += map_stride;
        dx++;
    }
stopped:
    OB(si, O_FLAGS) &= 0x7F;
done:
    set_cf(0); set_zf(!(OB(si, O_FLAGS) & 0x80));
}

/* animation of a shot: steps through three frames 12h apart, counting down from 5 */
static void three_frames_down(void)
{
    di = OW(si, O_ANIM);
    if ((int8_t)--OB(si, O_STEP) < 0) OB(si, O_STEP) = 5;
    if (OB(si, O_STEP) >= 2) {
        di += 0x12;
        if (OB(si, O_STEP) >= 4) di += 0x12;
    }
}

/* two frames, flipping every step (bit) */
static void two_frames(uint8_t bit)
{
    di = OW(si, O_ANIM);
    if (++OB(si, O_STEP) & bit) di += 0x12;
}

// @lift C9D4 near
/* move and draw the three shots; a shot off the screen or stopped by the map goes */
void shots_update(void)
{
    for (si = SHOT0; si <= SHOT_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & FL_ACTIVE)) continue;
        ax = weapon - 1;
        switch (weapon) {
        case 0: di = OW(si, O_ANIM); ax = (uint16_t)-1; break;
        case 1: two_frames(1); ax = (uint16_t)-1; break;
        case 2:                             /* swings: the speed turns at 10h either way */
            three_frames_down();
            ax = OW(si, O_SPEED);
            OW(si, O_VX) += ax;
            if (OW(si, O_VX) == 0 && --OB(si, O_COUNT) == 0) { OB(si, O_FLAGS) &= 0x7F; break; }
            if (OW(si, O_VX) == 0x10) OW(si, O_SPEED) = -OW(si, O_SPEED);
            if (OW(si, O_VX) == (uint16_t)-0x10) OW(si, O_SPEED) = -OW(si, O_SPEED);
            break;
        case 3: three_frames_down(); OW(si, O_VY) += 1; ax = (uint16_t)-1; break;
        case 4: two_frames(2); ax = (uint16_t)-1; break;
        case 5: three_frames_down(); ax = (uint16_t)-1; break;
        default: two_frames(2); ax = weapon - 6; break;
        }
        al = 0;
        call_asm(0xB6FB);                   /* draw; cf = on the screen */
        if (!get_cf()) { OB(si, O_FLAGS) &= 0x7F; continue; }
        di = OW(si, O_X);
        bx = OW(si, O_Y);
        shot_hits_map();
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        ax = OW(si, O_VX);
        OW(si, O_LEFT) += ax; OW(si, O_X) += ax; OW(si, O_RIGHT) += ax;
        ax = OW(si, O_VY);
        OW(si, O_TOP) += ax; OW(si, O_Y) += ax; OW(si, O_BOTTOM) += ax;
    }
    set_cf(0); set_zf(0);
}

// @lift CAF3 near
/* the player picks up item al: 1 a life, 2 an energy tank, 3/4 health +10/+2,
   5/6 weapon energy +10/+2 (max 8 lives and tanks, 20h energy)
   - not reached by the tests */
void item_pickup(void)
{
    switch (al) {
    case 1: if (lives < 8) lives++; al = 0; break;
    case 2: if (energy_tanks < 8) energy_tanks++; al = 0; break;
    case 3:
    case 4:
        OB(PLAYER, O_HEALTH) += al == 3 ? 0xA : 2;
        if (OB(PLAYER, O_HEALTH) > 0x20) OB(PLAYER, O_HEALTH) = 0x20;
        al = 0;
        break;
    default:
        bx = weapon - 1;
        al -= 4;
        if (bx & 0x8000) break;
        al--;
        weapon_energy(bx) += al == 0 ? 0xA : 2;
        if (weapon_energy(bx) > 0x20) weapon_energy(bx) = 0x20;
        break;
    }
    ax = 5;
    sound_play();
}

/* does the box of object o overlap the enemy's (si)? Loads ax..dx with o's box, as the
   original compares them */
static int overlaps(uint16_t o)
{
    ax = OW(o, O_LEFT); bx = OW(o, O_RIGHT);
    cx = OW(o, O_TOP); dx = OW(o, O_BOTTOM);
    return !(ax > OW(si, O_RIGHT) || bx < OW(si, O_LEFT) || cx > OW(si, O_BOTTOM) || dx < OW(si, O_TOP));
}

// @lift CB61 near
/* the enemy si (ah = its type: 3Fh item number, 80h can be shot) against the player and the
   shots: an item is picked up (cl = 1), the player is hurt, shots that hit go.
   cl = shots that hit, ah = the weapon */
void enemy_touch(void)
{
    touch_type = ah;
    di = PLAYER;
    if ((ah & 0x3F) || (!(cheats & 8) && !(OB(di, O_FLAGS) & FL_HURT))) {
        if (overlaps(di)) {
            if (touch_type & 0x3F) {
                al = touch_type;
                item_pickup();
                cl = 1;
                return;
            }
            if (!(weapon == 2 && (OB(SHOT0, O_FLAGS) & FL_ACTIVE))) {   /* weapon 2 shields */
                ax = 4;
                sound_play();
                OW(di, O_STATE) = ST_KNOCKBACK;
                OB(di, O_TIMER) = 0;
                OB(di, O_FLAGS) |= FL_HURT;
                al = OB(si, O_DAMAGE);
                uint8_t h = OB(di, O_HEALTH);
                OB(di, O_HEALTH) = h - al;
                if ((int8_t)h <= (int8_t)al) { OB(di, O_HEALTH) = 0; player_status = 0x41; }
            }
        }
    }
    cl = 0;
    set_cf(0); set_zf(!(touch_type & 0x80));
    if (!(touch_type & 0x80)) return;
    shots_hit = cl;
    for (di = SHOT0; di < DEBRIS; di += OBJ_SIZE) {
        if (!(OB(di, O_FLAGS) & FL_ACTIVE)) continue;
        if (!overlaps(di)) continue;
        OB(di, O_FLAGS) &= 0x7F;
        ax = 3;
        sound_play();
        shots_hit++;
    }
    cl = shots_hit;
    ah = (uint8_t)weapon;
    set_cf(0); set_zf(1);
}
