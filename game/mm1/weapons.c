/* weapons.c - Mega Man (MM1): firing and moving the shots of the four weapons (the buster and
 * the three bosses' weapons), blocks that shots break, explosions, items, and what touches the
 * player. Objects are in the code segment, the map in the data segment (es). */
#include "stage_play.h"

/* the shot frames */
enum { FR_BUSTER = 0x08AF, FR_SONIC = 0x08C1, FR_VOLT = 0x0963, FR_VOLT_LAST = 0x0987, FR_DYNA = 0x0999,
       FR_DYNA2 = 0x09AB };

#define S(o)    V8(SHOT0 + (o))
#define SW(o)   V16(SHOT0 + (o))

/* where a shot starts, in front of player si: bx = speed (cx, dx = offsets), facing taken in */
static void shot_start_offsets(uint16_t speed)
{
    bx = speed;
    cx = 0xFFFC;
    dx = 0x18;
    if (V16(si + O_STATE) & 0x3FF) cx = 0xFFF8;    /* higher in the air */
    if (V8(si + O_FACE) & 0x80) { bx = -bx; dx = -dx; }
}

// @lift 3F0D near
/* fire the current weapon from player si into free shot slot di (ds = code segment) */
void fire_weapon(void)
{
    ax = weapon - 1;
    switch (weapon) {
    case 0:                                         /* the buster: any free slot */
        V8(di + O_FLAGS) |= 0x80;
        V8(di + O_PHYS) = 0;
        shot_start_offsets(0x0C);
        V8(di + O_FACE) = bh;
        V16(di + O_FRAME) = FR_BUSTER;
        V16(di + O_VX) = bx;
        V16(di + O_Y) = cx += V16(si + O_Y);
        V16(di + O_X) = dx += V16(si + O_X);
        break;
    case 1:                                         /* Sonic: one at a time, 3 units */
        ax = weapon - 2;
        if (di != SHOT0) { set_cf(di < SHOT0); set_zf(0); return; }
        if (weapon_energy(0) < 3) { set_cf(1); set_zf(0); return; }
        weapon_energy(0) -= 3;
        S(O_FLAGS) |= 0x80;
        S(O_PHYS) = 0;
        shot_start_offsets(0x0C);
        S(O_FACE) = bh;
        SW(O_FRAME) = FR_SONIC;
        SW(O_VX) = bx;
        SW(O_VY) = 0;
        SW(O_Y) = cx += V16(si + O_Y);
        SW(O_X) = dx += V16(si + O_X);
        S(O_ANIM) = 2;
        S(O_COUNT) = 4;                             /* bounces */
        break;
    case 2:                                         /* Volt: a shield around the player */
        ax = weapon - 3;
        if (di != SHOT0) S(O_FLAGS) &= 0x7F;        /* fire again: let it go */
        else {
            if (weapon_energy(1) == 0) { set_cf(0); set_zf(1); return; }
            S(O_FLAGS) |= 0x80;
            S(O_FACE) = 0;
            S(O_COUNT) = 1;
            SW(O_FRAME) = FR_VOLT;
        }
        break;
    default:                                        /* Dyna: a bomb, set off by firing again */
        ax = weapon - 3;
        if (di != SHOT0) {
            uint16_t sdi = di, ssi = si;
            if (S(O_COUNT) > 0x50) { set_cf(0); set_zf(0); }
            else {
                S(O_COUNT) = 1;                     /* set it off */
                di = SW(O_X) + 0x10;
                if (S(O_FACE) & 0x80) di -= 0x20;
                bx = SW(O_Y);
                si = SHOT0;
                shot_hits_block();
                if (!(cpu.flags & F_ZF)) {
                    start_explosion();
                    S(O_FLAGS) &= 0x7F;
                    set_cf(0); set_zf(S(O_FLAGS) == 0);
                }
            }
            si = ssi; di = sdi;
            return;
        }
        if (S(O_COUNT) != 0) {
            if (explode_timer != 0) { set_cf(0); set_zf(0); return; }
            S(O_COUNT) = 0;
        }
        if (weapon_energy(2) < 4) { set_cf(1); set_zf(0); return; }
        weapon_energy(2) -= 4;
        S(O_FLAGS) |= 0x80;
        S(O_PHYS) = 4;                              /* falls */
        shot_start_offsets(4);
        S(O_FACE) = bh;
        SW(O_FRAME) = FR_DYNA;
        SW(O_VX) = bx;
        SW(O_VY) = 0xFFFA;
        SW(O_STATE) = 0x100;
        SW(O_Y) = cx += V16(si + O_Y);
        SW(O_X) = dx += V16(si + O_X);
        S(O_ANIM) = 0;
        S(O_COUNT) = 0x60;                          /* fuse */
        break;
    }
    ax = SND_SHOT;
    play_sound();
}

// @lift 40C1 near
/* fire was pressed: fire into the first free shot slot (not while knocked back) */
void check_fire(void)
{
    uint16_t sds = ds;
    ax = SEG_CODE0;
    ds = ax;
    if (!(input_bits & INPUT_FIRE)) { set_cf(0); set_zf(1); goto done; }
    input_bits &= 0x7F;
    if ((V8(PLAYER + O_FLAGS) & 0x20) && !(V8(PLAYER + O_TIMER) & 0x10)) { set_cf(0); set_zf(1); goto done; }
    si = PLAYER;
    for (di = SHOT0; di <= SHOT_LAST; di += OBJ_SIZE) {
        if (!(V8(di + O_FLAGS) & 0x80)) { fire_weapon(); goto done; }
    }
    set_cf(0); set_zf(0);
done:
    ds = sds;
}

// @lift 40FC near
/* an explosion at object si (through ds): five pieces flying out from it */
void start_explosion(void)
{
    explode_timer = 0x1C;
    al = 0x80;
    for (int i = 0; i < 5; i++) V8(BLAST0 + i * OBJ_SIZE + O_FLAGS) = al;
    al = 1;
    for (int i = 0; i < 5; i++) V8(BLAST0 + i * OBJ_SIZE + 7) = al;
    ax = D16(si + O_X);
    V16(0x0AF7) = ax;                               /* the middle piece */
    ax -= 5;
    V16(0x0A87) = ax; V16(0x0ABF) = ax;
    ax += 0x0A;
    V16(0x0AA3) = ax; V16(0x0ADB) = ax;
    ax = D16(si + O_Y);
    V16(0x0AF9) = ax;
    ax -= 5;
    V16(0x0A89) = ax; V16(0x0ADD) = ax;
    ax += 0x0A;
    V16(0x0AA5) = ax; V16(0x0AC1) = ax;
    ax = SND_EXPLODE;
    play_sound();
}

// @lift 4170 near
/* shot si at pixel di (x), bx (y): a breakable block there breaks if the weapon can break it
   (the overlay says), with the blocks above and below it in the same column. The shot ends.
   Returns zf clear while the shot goes on */
void shot_hits_block(void)
{
    di >>= 4;
    cx = di;                                        /* the column */
    bx = (bx & 0xFFF0) >> 3;
    dx = bx >> 1;                                   /* the row */
    di += E16(map_rows + bx);
    bx = E8(stage_map + di);
    if (!(E8(tile_kind + bx) & 0x40)) goto done;
    if (D8(0x0B75) == 0) {                          /* (not during an explosion) */
        do {                                        /* up to the top of the blocks */
            di -= map_width;
            dx--;
            bl = E8(stage_map + di);
        } while (E8(tile_kind + bx) & 0x40);
        di += map_width;
        dx++;
        ax = D16(0x1215);
        call_far(M16(SEG_CODE0, STAGE_BREAK + 2), V16(STAGE_BREAK), 0);
        if (get_cf()) {
            start_explosion();
            for (;;) {                              /* down the column, a step of breaking each */
                bx = E8(stage_map + di);
                al = E8(tile_kind + bx);
                if (!(al & 0x40)) break;
                bl++;
                if (al & 0x20) {
                    bl++;
                    if (al & 0x10) bl++;
                }
                E8(stage_map + di) = bl;
                uint16_t scx = cx, sdx = dx, sdi = di, ssi = si, sds = ds, ses = es;
                ah = bl; di = cx; bx = dx;
                call_far(M16(SEG_CODE0, 0x1386), V16(0x1384), 0);     /* draw the tile */
                es = ses; ds = sds; si = ssi; di = sdi; dx = sdx; cx = scx;
                di += map_width;
                dx++;
            }
        }
    }
    D8(si + O_FLAGS) &= 0x7F;
done:
    set_cf(0); set_zf(!(D8(si + O_FLAGS) & 0x80));
}

/* a shot gone off the screen, or done */
static void end_shot(void)
{
    S(O_FLAGS) &= 0x7F;
    set_cf(0); set_zf(S(O_FLAGS) == 0);
}

/* a Sonic shot: bounces off walls and floors, three times */
static void update_sonic(void)
{
    si = SHOT0;
    if (!(S(O_FLAGS) & 0x80)) { set_cf(0); set_zf(1); return; }
    di = SW(O_FRAME);
    al = 0;
    queue_sprite();
    if (!get_cf()) {                                /* not drawn: gone if far from the player */
        uint16_t px = V16(PLAYER + O_X), py = V16(PLAYER + O_Y);
        uint16_t lo = px - 0x140;
        if (lo & 0x8000) lo = 0;
        ax = lo; bx = px;
        if (ax >= SW(O_X)) { end_shot(); return; }
        bx += 0x140;
        if (bx <= SW(O_X)) { end_shot(); return; }
        lo = py - 0xC8;
        if (lo & 0x8000) lo = 0;
        ax = lo; bx = py;
        if (ax >= SW(O_Y)) { end_shot(); return; }
        bx += 0xC8;
        if (bx <= SW(O_Y)) { end_shot(); return; }
    }
    cx = SW(O_VX);
    uint16_t vx = cx;
    move_object_x();
    SW(O_X) += cx;
    cx = vx;
    if (dl) {                                       /* a wall: back */
        if (--S(O_COUNT) & 0x80) { end_shot(); return; }
        cx = -cx;
        SW(O_VX) = cx;
        S(O_FACE) = ch;
        if (S(O_COUNT) == 3) SW(O_VY) = 0xFFF4;
        di = SW(O_X) - cx;
        bx = SW(O_Y);
        shot_hits_block();
        if (cpu.flags & F_ZF) return;
    }
    bx = 0;
    cx = SW(O_VY);
    uint16_t vy = cx;
    move_object_y();
    SW(O_Y) += cx;
    cx = vy;
    if (dl) {                                       /* a floor or ceiling: back */
        if (--S(O_COUNT) & 0x80) { end_shot(); return; }
        cx = -cx;
        SW(O_VY) = cx;
    }
    bx = FR_SONIC;                                  /* the frame by direction, animated */
    ax = SW(O_VY);
    if (ax) bx = (ax & 0x8000) ? 0x08F7 : 0x092D;
    al = --S(O_ANIM);
    if (al == 1) { set_cf(0); set_zf(1); }
    else {
        bx += 0x12;
        if (al == 0) { set_cf(0); set_zf(1); }
        else {
            bx += 0x12;
            set_cf(bx < 0x12); set_zf(bx == 0);
            S(O_ANIM) = 2;
        }
    }
    SW(O_FRAME) = bx;
}

/* the Volt shield: stays on the player, uses energy */
static void update_volt(void)
{
    si = SHOT0;
    if (!(S(O_FLAGS) & 0x80)) { set_cf(0); set_zf(1); return; }
    ax = prev_x; SW(O_X) = ax;
    ax = prev_y; SW(O_Y) = ax;
    di = SW(O_FRAME);
    al = 0;
    queue_sprite();
    bx = SW(O_FRAME) + 0x12;
    set_cf(bx < 0x987);
    if (bx > FR_VOLT_LAST) { bx = FR_VOLT; set_cf(0); }
    SW(O_FRAME) = bx;
    if (--S(O_COUNT)) { set_zf(0); return; }
    S(O_COUNT) = 5;
    if (--weapon_energy(1)) { set_zf(0); return; }
    S(O_FLAGS) &= 0x7F;
    set_cf(0); set_zf(S(O_FLAGS) == 0);
}

/* a Dyna bomb: bounces along, then blows up the blocks in front of it */
static void update_dyna(void)
{
    si = SHOT0;
    if (!(S(O_FLAGS) & 0x80)) { set_cf(0); set_zf(1); return; }
    di = SW(O_FRAME);
    al = 0;
    queue_sprite();
    cx = SW(O_VX);
    move_object_x();
    SW(O_X) += cx;
    cx = SW(O_VY);
    uint16_t vy = cx;
    ah = 1;
    bx = 0; cx = 0;
    move_object_y();
    SW(O_Y) += cx;
    cx = vy;
    if (dl) {
        if ((int16_t)cx > 1) {                      /* bounce, a bit lower */
            cx = -(uint16_t)(cx - 1);
            SW(O_VY) = cx;
            SW(O_STATE) = 0x100;
        } else SW(O_VX) = 0;                        /* stops */
    }
    bx = FR_DYNA;
    if (--S(O_ANIM) & 4) bx = FR_DYNA2;
    SW(O_FRAME) = bx;
    uint8_t fuse = --S(O_COUNT);
    if (fuse > 1) { set_cf(0); set_zf(0); return; }
    set_cf(fuse < 1); set_zf(fuse == 1);
    di = SW(O_X) + 0x10;
    if (S(O_FACE) & 0x80) di -= 0x20;
    bx = SW(O_Y);
    si = SHOT0;
    shot_hits_block();
    if (cpu.flags & F_ZF) return;
    start_explosion();
    S(O_FLAGS) &= 0x7F;
    set_cf(0); set_zf(S(O_FLAGS) == 0);
}

// @lift 4217 near
/* move and draw the shots of the current weapon. Leaves ds = code, es = data segment */
void update_shots(void)
{
    ax = SEG_CODE0; ds = ax;
    ax = SEG_DATA0; es = ax;
    ax = weapon - 1;
    switch (weapon) {
    case 0:                                         /* buster shots fly straight */
        for (si = SHOT0; si <= SHOT_LAST; si += OBJ_SIZE) {
            if (!(V8(si + O_FLAGS) & 0x80)) continue;
            di = FR_BUSTER;
            al = 0;
            queue_sprite();
            if (!get_cf()) { V8(si + O_FLAGS) &= 0x7F; continue; }   /* off the screen */
            di = V16(si + O_X);
            bx = V16(si + O_Y);
            shot_hits_block();
            if (cpu.flags & F_ZF) continue;
            ax = V16(si + O_VX);
            V16(si + O_X) += ax;
        }
        set_cf(0); set_zf(0);
        break;
    case 1: ax = weapon - 2; update_sonic(); break;
    case 2: ax = weapon - 3; update_volt(); break;
    default: ax = weapon - 3; update_dyna(); break;
    }
}

// @lift 441A near
/* the player picked up item al: 1 a life, 2 an energy tank, 3/4 big/small energy, 5/6 big/small
   weapon energy (for the weapon in use). not reached by the tests (no item is picked up) */
void collect_item(void)
{
    uint16_t sdi = di;
    uint8_t *e = NULL, add = 0, max = 0x20;
    switch (al) {
    case 1: if (lives < 8) lives++; break;
    case 2: if (energy_tanks < 8) energy_tanks++; break;
    case 3: e = &V8(PLAYER + O_ENERGY); add = 0x0A; break;
    case 4: e = &V8(PLAYER + O_ENERGY); add = 2; break;
    default:
        di = weapon - 1;
        if (di & 0x8000) break;                     /* the buster has no energy */
        e = &V8(di + 0x1217);
        add = al == 5 ? 0x0A : 2;
        break;
    }
    if (e) {
        *e += add;
        if (*e > max) *e = max;
    }
    ax = SND_ITEM;
    play_sound();
    di = sdi;
}

/* the box of object si (its frame's hit box moved to its place): ax left, bx right, cx top, dx bottom */
static void object_box(void)
{
    ax = V16(si + O_X); bx = ax;
    cx = V16(si + O_Y); dx = cx;
    di = V16(si + O_FRAME);
    ax += V16(di + F_LEFT);
    bx += V16(di + F_RIGHT);
    cx += V16(di + F_TOP);
    dx += V16(di + F_BOTTOM);
}

/* does that box overlap the one given to collide_with_player? */
static int box_overlaps(void)
{
    return !(ax > V16(0x1376) || bx < V16(0x1374) || cx > V16(0x137A) || dx < V16(0x1378));
}

// @lift 44B5 far
/* an enemy (or an item) at x cx-dx, y si-di against the player and his shots. al = damage,
   ah: low 6 bits an item's kind, 80h shots can hit it, 40h a shot goes through it.
   Returns cl: 1 = item taken; else shots that hit (80h: an explosion piece), ah = weapon */
void collide_with_player(void)
{
    uint16_t sds = ds;
    V8(0x1372) = al;
    V8(0x1373) = ah;
    V16(0x1374) = cx; V16(0x1376) = dx;
    V16(0x1378) = si; V16(0x137A) = di;
    bx = SEG_DATA0; es = bx;
    bx = SEG_CODE0; ds = bx;
    si = PLAYER;
    uint8_t kind = V8(0x1373);
    if ((kind & 0x3F) || (!(vid_flags & 8) && !(V8(PLAYER + O_FLAGS) & 0x20))) {
        object_box();
        if (box_overlaps()) {
            if (kind & 0x3F) {                      /* an item */
                al = kind;
                collect_item();
                cl = 1;
                goto done;
            }
            if (!(weapon == 2 && (V8(SHOT0 + O_FLAGS) & 0x80))) {   /* (the shield protects) */
                ax = SND_HURT;
                play_sound();
                V16(si + O_STATE) = 0x100;
                V8(si + O_TIMER) = 0;
                V8(si + O_FLAGS) |= 0x20;
                al = V8(0x1372);
                V8(si + O_ENERGY) -= al;
                if (V8(si + O_ENERGY) & 0x80) V8(si + O_ENERGY) = 0;
            }
        }
    }
    cl = 0;
    if (!(V8(0x1373) & 0x80)) { set_cf(0); set_zf(1); goto done; }
    V8(0x1372) = cl;                                /* the shots (and explosion pieces) */
    for (si = SHOT0; (int16_t)si <= BLAST_LAST; si += OBJ_SIZE) {
        if (!(V8(si + O_FLAGS) & 0x80) || (V8(si + O_PHYS) & 4)) continue;
        object_box();
        if (!box_overlaps()) continue;
        if (!(si == SHOT0 && weapon == 2 && !(V8(0x1373) & 0x40))) V8(si + O_FLAGS) &= 0x7F;
        ax = SND_HIT_ENEMY;
        play_sound();
        V8(0x1372)++;
        if (si >= BLAST0) {
            V8(0x1372)--;
            V8(0x1372) |= 0x80;
        }
    }
    set_cf(0); set_zf(0);
    cl = V8(0x1372);
    ah = (uint8_t)weapon;
done:
    ds = sds;
}

// @lift 45F6 near
/* the explosion: move and draw its five pieces, they hurt what they touch, count it down */
void update_explosion(void)
{
    ax = SEG_CODE0; ds = ax;
    if (explode_timer == 0) {
        al = 0x7F;
        for (int i = 0; i < 5; i++) V8(BLAST0 + i * OBJ_SIZE + O_FLAGS) &= al;
        set_cf(0); set_zf(V8(BLAST_LAST + O_FLAGS) == 0);
        return;
    }
    for (si = BLAST0; si <= BLAST_LAST; si += OBJ_SIZE) {
        bl = explode_timer - V8(si + O_PHYS);       /* each piece starts at its own time */
        if (bl & 0x80) {
            bl += 0x0A;
            if (bl & 0x80) continue;
            if (bl == 9) {                          /* flying out */
                ax = V16(si + 0x0A); V16(si + O_X) += ax;
                ax = V16(si + 0x0C); V16(si + O_Y) += ax;
            }
        }
        if (bl > 9) continue;
        bx &= 0xFE;
        di = V16(0x0B76 + bx);
        al = 2;
        queue_sprite();
    }
    ax = 4;                                         /* hurts in a box around the middle */
    cx = V16(0x0AF7); dx = cx;
    si = V16(0x0AF9); di = si;
    cx -= 0x14; dx += 0x14; si -= 0x14; di += 0x14;
    collide_with_player();
    set_zf(--explode_timer == 0);
}
