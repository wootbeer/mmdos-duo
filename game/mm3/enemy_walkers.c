/* enemy_walkers.c - Mega Man 3: the robots of the levels (9D45-A7BA).
 *
 * Each is an object handler, called every frame with si = the object. On the first frame
 * (OBJ_PRESENT without OBJ_ACTIVE) it sets itself up at its home position; after that it is
 * drawn (blinking while O_HURT counts down after a hit), and unless objects_frozen it moves,
 * checks for hits from the player's shots and may fire. They keep di and cx; ax, bx, dx and
 * es are left as the routines they call leave them, so those are set as the original does. */
#include "level_objects.h"

/* first frame: di = its frames. Stands it on its home spot and sets its box. */
static void enemy_setup(uint8_t hp, uint8_t damage, uint8_t kind)
{
    ME8(O_FLAGS) |= OBJ_ACTIVE;
    ME16(O_FRAMES) = di;
    ME8(O_HP) = hp;
    ME8(O_DAMAGE) = damage;
    ME8(O_KIND) = kind;
    ME8(O_HURT) = 0;
    ME16(O_X) = ME16(O_HOME_X);
    ax = ME16(O_HOME_Y) - V16(di + 6);
    ME16(O_Y) = ax;
    call_asm(OBJ_SET_BOX);
}

/* after a hit it blinks: 1 on the frames it is not drawn */
static int blinked_off(void)
{
    if (ME8(O_HURT) == 0) return 0;
    return --ME8(O_HURT) & 1;
}

/* 1 if nothing may move now (with the flags of the test) */
static int frozen(void)
{
    flags_logic(objects_frozen & 0xC0);
    return (objects_frozen & 0xC0) != 0;
}

/* turn to the player; ax = x */
static void face_player(void)
{
    ME8(O_FACING) = 0;
    ax = ME16(O_X);
    if (ax >= player_x) ME8(O_FACING) = 0xFF;
}

/* go towards t from p, but not out of lo..hi: 1 = upwards */
static int toward(uint16_t p, uint16_t t, uint16_t lo, uint16_t hi)
{
    return p < t ? p <= hi : p < lo;
}

/* walk on: cx = speed, box = how far either side the mover tests, probe_y = where to look
   for the floor. Turns round at a ledge (no floor 16 pixels ahead) or a wall. */
static void walk_or_turn(uint16_t speed, uint16_t box, uint16_t probe_y)
{
    bx = (ME8(O_FACING) & 0x80 ? -16 : 16) + ME16(O_X);
    di = probe_y;
    call_asm(MAP_CELL);
    if (M8(es, bx + 0x100) & 4) {
        cx = ME8(O_FACING) & 0x80 ? -speed : speed;
        ah = 2;
        move_x_lo = -box;
        move_x_hi = box;
        call_asm(MOVE_X);
        obj_shift_x();
        if (dl == 0) return;
    }
    ME8(O_FACING) = ~ME8(O_FACING);
}

// @lift 9D45 near
/* flying robot (frames 1EF7h): hovers home, and chases the player while the player is in
   its area. si = object */
void robot_flyer_guard(void)
{
    uint16_t sdi = di, scx = cx;
    di = 0x1EF7;
    if (!(ME8(O_FLAGS) & OBJ_ACTIVE)) {
        if (ME8(O_FLAGS) & OBJ_PRESENT) {
            ME8(O_ANIM) = 0;
            ME16(O_VX) = 0;
            enemy_setup(15, 3, 6);
        } else flags_logic(0);
        goto out;
    }
    if (!blinked_off()) {
        di = ME16(O_FRAMES);
        if (!(++ME8(O_ANIM) & 4)) di += FRAME_SIZE;
        al = 0;
        spr_queue();
    }
    if (frozen()) goto out;

    int in_area = player_x >= ME16(O_XMIN) && player_x <= ME16(O_XMAX) &&
                  player_y >= ME16(O_YMIN) && player_y <= ME16(O_YMAX);
    dl = in_area;
    uint16_t tx = in_area ? player_x : ME16(O_HOME_X);
    cx = 1;
    ME8(O_FACING) = 0;
    if (!toward(ME16(O_X), tx, ME16(O_XMIN), ME16(O_XMAX))) {
        cx = -1;
        ME8(O_FACING) = 0xFF;
    }
    ax = 0x100 | (tx & 0xFF);
    bx = ME16(O_X);
    move_x_lo = -3;
    move_x_hi = 3;
    uint16_t sdx = dx;
    call_asm(MOVE_X);
    obj_shift_x();
    dx = sdx;

    uint16_t ty = in_area ? player_y : ME16(O_HOME_Y);
    dh = toward(ME16(O_Y), ty, ME16(O_YMIN), ME16(O_YMAX)) ? 1 : 0xFF;
    ax = dh << 8 | (ty & 0xFF);
    bx = cx;
    cx = 0;
    move_y_lo = -2;
    move_y_hi = 2;
    call_asm(MOVE_Y);
    obj_shift_y();

    ah = 0x80;
    call_asm(OBJ_HITS);
    if (cl == 0) {
        flags_logic(0);
        goto out;
    }
    face_player();
    bx = 0x19A9;
    call_asm(OBJ_DIE);
out:
    cx = scx; di = sdi;
}

/* walking robots: walk, turn at ledges and walls. al = damage (4), bl = hits it takes. */
static void walker(uint16_t frames, uint8_t hp)
{
    uint16_t sdi = di, scx = cx;
    di = frames;
    al = 4;
    bl = hp;
    if (!(ME8(O_FLAGS) & OBJ_ACTIVE)) {
        if (ME8(O_FLAGS) & OBJ_PRESENT) {
            ME8(O_ANIM) = 0;
            ME16(O_VX) = 0;
            enemy_setup(hp, 4, 0);
        } else flags_logic(0);
        goto out;
    }
    if (!blinked_off()) {
        di = ME16(O_FRAMES);
        if (!(++ME8(O_ANIM) & 4)) di += FRAME_SIZE;
        al = 0;
        spr_queue();
    }
    if (frozen()) goto out;
    walk_or_turn(2, 6, ME16(O_BOTTOM) + 1);

    ah = 0x80;
    call_asm(OBJ_HITS);
    if (cl) {
        face_player();
        switch (ME16(O_FRAMES)) {               /* what it leaves behind */
        case 0x2071: bx = 0x19CC; break;
        case 0x21B5: bx = 0x19E1; break;
        case 0x2149: bx = 0x19DA; break;
        default:     bx = 0x19B7; break;
        }
        call_asm(OBJ_DIE);
        if (get_cf()) goto out;
    }
    di = 0x24;
    bx = 0x2E;
    if (ME16(O_FRAMES) == 0x2149) {            /* drops a hovering mine */
        cl = 0xC0;
        shot_hover_launch();
    } else if (ME16(O_FRAMES) == 0x1FBD) {     /* shoots ahead */
        cx = 8;
        dx = 0;
        shot_fire_ahead();
    } else flags_cmp(ME16(O_FRAMES), 0x1FBD);
out:
    cx = scx; di = sdi;
}

// @lift 9E7C near
/* walker, frames 2071h, 1 hit */
void walker_2071(void) { walker(0x2071, 1); }

// @lift 9E87 near
/* walker, frames 21B5h, 3 hits */
void walker_21b5(void) { walker(0x21B5, 3); }

// @lift 9E92 near
/* walker, frames 2149h, 5 hits, drops mines when the player is ahead */
void walker_mine_layer(void) { walker(0x2149, 5); }

// @lift 9E9D near
/* walker, frames 1FBDh, 5 hits, shoots when the player is ahead */
void walker_shooter(void) { walker(0x1FBD, 5); }

// @lift 9FC3 near
/* turret (frames 1AADh): stands still, fires four ways while the player is in its area */
void turret_four_way(void)
{
    static const struct { uint16_t slot, vx, vy; } shots[4] = {
        { 0x2E, 4, 0xFFFF }, { 0x5C, 1, 0xFFFE }, { 0x8A, 0xFFFF, 0xFFFE }, { 0xB8, 0xFFFC, 0xFFFF },
    };
    uint16_t sdi = di, scx = cx;
    di = 0x1AAD;
    if (!(ME8(O_FLAGS) & OBJ_ACTIVE)) {
        if (ME8(O_FLAGS) & OBJ_PRESENT) enemy_setup(5, 2, 0);
        else flags_logic(0);
        goto out;
    }
    if (!blinked_off()) {
        di = ME16(O_FRAMES);
        if (++ME8(O_ANIM) & 8) di += FRAME_SIZE;
        al = 0;
        spr_queue();
    }
    if (frozen()) goto out;
    ah = 0x80;
    call_asm(OBJ_HITS);
    if (cl) {
        bx = 0x196A;
        call_asm(OBJ_DIE);
        if (get_cf()) goto out;
    }
    if (ME16(O_FRAMES) != 0x1AAD) {
        flags_cmp(ME16(O_FRAMES), 0x1AAD);
        goto out;
    }
    for (int i = 0; i < 4; i++) {
        bx = shots[i].slot;
        cx = shots[i].vx;
        dx = shots[i].vy;
        di = 0x24;
        shot_spread();
    }
out:
    cx = scx; di = sdi;
}

// @lift A085 near
/* patrolling robot (frames 1AE3h): paces 78h pixels ahead of its target (the player when
   in its area, else home), now and then rising and sinking; fires ahead and pauses */
void robot_patroller(void)
{
    uint16_t sdi = di, scx = cx;
    di = 0x1AE3;
    if (!(ME8(O_FLAGS) & OBJ_ACTIVE)) {
        if (ME8(O_FLAGS) & OBJ_PRESENT) {
            ME8(O_ANIM) = 0;
            ME16(O_VX) = 0;
            ME16(O_VY) = 0;
            ME16(O_STATE) = 0;
            ME8(O_TIMER) = 0;
            enemy_setup(5, 2, 0);
        } else flags_logic(0);
        goto out;
    }
    if (!blinked_off()) {
        di = ME16(O_FRAMES) + 2 * FRAME_SIZE;        /* firing */
        if (ME8(O_TIMER) == 0) {
            di -= FRAME_SIZE;
            if (!(++ME8(O_ANIM) & 2)) di -= FRAME_SIZE;
        }
        al = 2;
        spr_queue();
    }
    if (frozen()) goto out;

    if (ME8(O_TIMER)) {
        ME8(O_TIMER)--;
    } else {
        /* the target: the player if in the area */
        dl = 0;
        ax = ME16(O_HOME_X);
        bx = player_y;
        if (bx >= ME16(O_YMIN) && bx <= ME16(O_YMAX)) {
            bx = player_x;
            if (bx >= ME16(O_XMIN) && bx <= ME16(O_XMAX)) {
                dl = 1;
                ax = bx;
            }
        }
        uint16_t sdx = dx, rise = 0;
        if (ME16(O_STATE) != 3) {
            int turn;
            cx = 10;
            if (!(ME8(O_FACING) & 0x80)) {
                if (ax <= ME16(O_X)) {
                    bx = ME16(O_TOP);
                    if (bx > ME16(O_YMIN)) rise = -10;
                }
                ax += 0x78;
                turn = ax <= ME16(O_X);
            } else {
                cx = -10;
                if (ax >= ME16(O_X)) {
                    bx = ME16(O_TOP);
                    if (bx > ME16(O_YMIN)) rise = -10;
                }
                ax -= 0x78;
                turn = ax >= ME16(O_X);
            }
            if (!turn) {
                ax = ME16(O_X);
                turn = ax >= ME16(O_XMAX);      /* the same edge both ways */
            }
            if (turn) {
                ME8(O_FACING) = ~ME8(O_FACING);
                cx = -cx;
                call_asm(RAND_NEXT);
                al = (al | ah) & 2;
                ah = 0;
                ME16(O_STATE) ^= ax;
                ME16(O_STATE) |= 1;
            }
            obj_shift_x();
        }
        cx = rise;
        dx = sdx;
        if (cx == 0 && ME16(O_STATE) == 3) {    /* sink back */
            bx = dl ? player_y : ME16(O_HOME_Y);
            if (bx > ME16(O_BOTTOM)) {
                cx = 10;
                bx = ME16(O_BOTTOM);
                if (bx >= ME16(O_YMAX)) {
                    cx = 0;
                    ME16(O_STATE) &= ~1;
                }
            } else ME16(O_STATE) &= ~1;
        }
        obj_shift_y();
    }

    ah = 0x80;
    call_asm(OBJ_HITS);
    if (cl) {
        bx = 0x1971;
        call_asm(OBJ_DIE);
        if (get_cf()) goto out;
    }
    if (ME16(O_FRAMES) != 0x1AE3) {
        flags_cmp(ME16(O_FRAMES), 0x1AE3);
        goto out;
    }
    bx = 0x2E;
    cx = 12;
    dx = 0;
    di = 0x36;
    shot_fire_ahead();
    if (get_cf()) ME8(O_TIMER) = 4;
out:
    cx = scx; di = sdi;
}

// @lift A220 near
/* walking robot (frames 1D47h) that punches when the player comes close in front */
void walker_puncher(void)
{
    uint16_t sdi = di, scx = cx;
    di = 0x1D47;
    if (!(ME8(O_FLAGS) & OBJ_ACTIVE)) {
        if (ME8(O_FLAGS) & OBJ_PRESENT) {
            ME8(O_ANIM) = 0;
            ME16(O_VX) = 0;
            enemy_setup(5, 4, 0);
        } else flags_logic(0);
        goto out;
    }
    if (!blinked_off()) {
        di = ME16(O_FRAMES);
        if (ME8(O_TIMER) >= 10) {               /* punching */
            di += 3 * FRAME_SIZE;
            if (ME8(O_TIMER) >= 15) di -= FRAME_SIZE;
        } else if (!(++ME8(O_ANIM) & 4)) di += FRAME_SIZE;
        al = 0;
        spr_queue();
    }
    if (frozen()) goto out;

    if (ME8(O_TIMER) && --ME8(O_TIMER) >= 9) {
        /* the arm goes out 16 pixels at 14 and comes back at 9 */
        ax = 0xFFF0;
        int arm = ME8(O_TIMER) == 9;
        if (!arm) {
            ax = 0x10;
            arm = ME8(O_TIMER) == 14;
        }
        if (arm) {
            if (!(ME8(O_FACING) & 0x80)) ME16(O_RIGHT) += ax;
            else ME16(O_LEFT) -= ax;
        }
    }
    walk_or_turn(6, 8, ME16(O_BOTTOM) + 1);

    ah = 0x80;
    call_asm(OBJ_HITS);
    if (cl) {
        face_player();
        bx = 0x1986;
        call_asm(OBJ_DIE);
        if (get_cf()) goto out;
    }
    if (ME16(O_FRAMES) != 0x1D47) {
        flags_cmp(ME16(O_FRAMES), 0x1D47);
        goto out;
    }
    if (ME8(O_TIMER) != 0) {
        flags_cmp(ME8(O_TIMER), 0);
        goto out;
    }
    /* the player in front, within 20h across and 18h up or down: punch */
    ax = player_x - ME16(O_X);
    ah ^= ME8(O_FACING);
    flags_logic(ah);
    if (ah & 0x80) goto out;
    ax = ME16(O_X) - 0x20;
    flags_cmp(ax, player_right);
    if (ax >= player_right) goto out;
    ax = ME16(O_X) + 0x20;
    flags_cmp(ax, player_left);
    if (ax <= player_left) goto out;
    ax = ME16(O_TOP) - 0x18;
    flags_cmp(ax, player_y);
    if (ax >= player_y) goto out;
    ax = ME16(O_BOTTOM) + 0x18;
    flags_cmp(ax, player_y);
    if (ax <= player_y) goto out;
    ME8(O_TIMER) = 0x12;
out:
    cx = scx; di = sdi;
}

// @lift A390 near
/* walking robot (frames 2017h) that stops to shoot when the player is ahead */
void walker_stop_shoot(void)
{
    uint16_t sdi = di, scx = cx;
    di = 0x2017;
    if (!(ME8(O_FLAGS) & OBJ_ACTIVE)) {
        if (ME8(O_FLAGS) & OBJ_PRESENT) {
            ME8(O_ANIM) = 0;
            ME16(O_VX) = 0;
            ME8(O_TIMER) = 0;
            enemy_setup(3, 4, 0);
        } else flags_logic(0);
        goto out;
    }
    if (!blinked_off()) {
        di = ME16(O_FRAMES) + 2 * FRAME_SIZE;        /* shooting */
        if (ME8(O_TIMER) == 0) {
            di -= FRAME_SIZE;
            if (!(++ME8(O_ANIM) & 4)) di -= FRAME_SIZE;
        }
        al = 0;
        spr_queue();
    }
    if (frozen()) goto out;
    if (ME8(O_TIMER)) ME8(O_TIMER)--;
    else walk_or_turn(2, 6, ME16(O_BOTTOM));

    ah = 0x80;
    call_asm(OBJ_HITS);
    if (cl) {
        face_player();
        bx = 0x19C5;
        call_asm(OBJ_DIE);
        if (get_cf()) goto out;
    }
    if (ME16(O_FRAMES) != 0x2017) {
        flags_cmp(ME16(O_FRAMES), 0x2017);
        goto out;
    }
    bx = 0x2E;
    cx = 8;
    dx = 0;
    di = 0x36;
    shot_fire_ahead_near();
    if (get_cf()) ME8(O_TIMER) = 8;
out:
    cx = scx; di = sdi;
}

/* flying robots that wander in their area: O_TIMER bit 0 = moving across, bits 1/2 = down/up.
   At an edge or a wall they turn and pick new directions at random. */
static void wanderer(uint16_t frames)
{
    uint16_t sdi = di, scx = cx;
    di = frames;
    if (!(ME8(O_FLAGS) & OBJ_ACTIVE)) {
        if (ME8(O_FLAGS) & OBJ_PRESENT) {
            ME8(O_ANIM) = 0;
            ME16(O_VX) = 0;
            ME16(O_VY) = 0;
            ME8(O_TIMER) = 1;
            enemy_setup(1, 1, 0);
        } else flags_logic(0);
        goto out;
    }
    if (!blinked_off()) {
        di = ME16(O_FRAMES);
        if (!(++ME8(O_ANIM) & 2)) di += FRAME_SIZE;
        al = 0;
        spr_queue();
    }
    if (frozen()) goto out;

    uint16_t speed = ME16(O_FRAMES) == 0x1FF3 ? 4 : 8;
    int turn = 0;
    if (ME8(O_TIMER) & 1) {                     /* at the edge of the area? */
        if (!(ME8(O_FACING) & 0x80)) { bx = ME16(O_RIGHT); ax = ME16(O_XMAX); }
        else { ax = ME16(O_LEFT); bx = ME16(O_XMIN); }
        turn = ax < bx;
    }
    if (!turn) {
        ah = 2;
        cx = 0;
        if (ME8(O_TIMER) & 1) cx = ME8(O_FACING) & 0x80 ? -speed : speed;
        move_x_lo = -12;
        move_x_hi = 12;
        call_asm(MOVE_X);
        obj_shift_x();
        turn = dl != 0;
    }
    if (turn) {
        ME8(O_FACING) = ~ME8(O_FACING);
        call_asm(RAND_NEXT);
        ME8(O_TIMER) &= 0xF9;                   /* a third each: level, down, up */
        if (al >= 0x55) {
            ME8(O_TIMER) |= 2;
            if (al >= 0xAA) ME8(O_TIMER) ^= 6;
        }
    }

    turn = 0;
    if (ME8(O_TIMER) & 6) {
        if (ME8(O_TIMER) & 4) { ax = ME16(O_TOP); bx = ME16(O_YMIN); }
        else { bx = ME16(O_BOTTOM); ax = ME16(O_YMAX); }
        turn = ax < bx;
    }
    if (!turn) {
        ah = 2;
        bx = cx;
        cx = 0;
        if (ME8(O_TIMER) & 6) {
            cx = speed;
            if (!(ME8(O_TIMER) & 2)) {          /* up (going down keeps the last box) */
                cx = -cx;
                move_y_lo = -12;
                move_y_hi = 12;
            }
        }
        call_asm(MOVE_Y);
        obj_shift_y();
        turn = dl != 0;
    }
    if (turn) {
        ME8(O_TIMER) ^= 6;
        call_asm(RAND_NEXT);
        ME8(O_TIMER) &= 0xFE;                   /* a third each: still, left, right */
        if (al >= 0x55) {
            ME8(O_FACING) = 0xFF;
            ME8(O_TIMER) |= 1;
            if (al >= 0xAA) ME8(O_FACING) = 0;
        }
    }

    ah = 0x80;
    call_asm(OBJ_HITS);
    if (cl == 0) {
        flags_logic(0);
        goto out;
    }
    bx = ME16(O_FRAMES) == 0x1FF3 ? 0x19BE : 0x19A2;
    call_asm(OBJ_DIE);
out:
    cx = scx; di = sdi;
}

// @lift A4A8 near
/* wandering flyer, frames 1FF3h, speed 4 */
void wanderer_slow(void) { wanderer(0x1FF3); }

// @lift A4AF near
/* wandering flyer, frames 1ED3h, speed 8 */
void wanderer_fast(void) { wanderer(0x1ED3); }

/* the start of the pieces below: draw (two frames when OBJ_FLASHING), stop when frozen,
   and vanish when O_HURT runs out. 1 = go on moving. */
static int piece_frame(int two_frames)
{
    if (!(ME8(O_FLAGS) & OBJ_ACTIVE)) {
        flags_logic(0);
        return 0;
    }
    di = ME16(O_FRAMES);
    if (two_frames) {
        if (ME16(O_STATE) & 8) di += FRAME_SIZE;
    } else if (ME8(O_FLAGS) & OBJ_FLASHING) {
        if (++ME8(O_ANIM) & 2) di += FRAME_SIZE;
    }
    al = 0;
    spr_queue();
    if (frozen()) return 0;
    if (--ME8(O_HURT) == 0) {
        ME8(O_FLAGS) &= 0x3F;
        flags_logic(ME8(O_FLAGS));
        return 0;
    }
    return 1;
}

// @lift A630 near
/* not reached by the tests: nothing in the game refers to it */
/* a falling piece (an item, say) for O_HURT frames. */
void piece_fall(void)
{
    uint16_t sdi = di, scx = cx;
    if (piece_frame(0)) {
        bx = 0;
        cx = 0;
        ah = 2;
        move_y_lo = -8;
        move_y_hi = 8;
        call_asm(MOVE_Y);
        obj_shift_y();
        ah = 1;
        call_asm(OBJ_HITS);
    }
    cx = scx; di = sdi;
}

// @lift A68A near
/* not reached by the tests: nothing in the game refers to it */
/* a piece that slides along (4 a frame, back at walls) and falls unless OBJ_FLOATS */
void piece_slide(void)
{
    uint16_t sdi = di, scx = cx;
    if (piece_frame(0)) {
        cx = ME8(O_FACING) & 0x80 ? -4 : 4;
        ah = 2;
        move_x_lo = -6;
        move_x_hi = 6;
        call_asm(MOVE_X);
        obj_shift_x();
        if (dl) ME8(O_FACING) = ~ME8(O_FACING);
        if (!(ME8(O_FLAGS) & OBJ_FLOATS)) {
            bx = cx;
            cx = 0;
            ah = 2;
            move_y_lo = -15;
            move_y_hi = 15;
            call_asm(MOVE_Y);
            obj_shift_y();
        }
        ah = 1;
        call_asm(OBJ_HITS);
    }
    cx = scx; di = sdi;
}

// @lift A719 near
/* not reached by the tests: nothing in the game refers to it */
/* a piece that waits O_ANIM frames, then jumps (vy -12) and bounces along */
void piece_hop(void)
{
    uint16_t sdi = di, scx = cx;
    if (piece_frame(1)) {
        if (!(ME16(O_STATE) & 8)) {
            if ((int8_t)--ME8(O_ANIM) < 0) {
                ME16(O_STATE) |= 8;
                ME16(O_VY) = 0xFFF4;
                ME8(O_ANIM) = 5;
            }
        } else {
            cx = ME8(O_FACING) & 0x80 ? -4 : 4;
            ah = 2;
            move_x_lo = -6;
            move_x_hi = 6;
            call_asm(MOVE_X);
            uint16_t hit_x = dx;
            obj_shift_x();
            bx = cx;
            cx = 0;
            ah = 2;
            move_y_lo = -15;
            move_y_hi = 15;
            call_asm(MOVE_Y);
            obj_shift_y();
            ax = hit_x;
            if (dl == 0 && al != 0) ME8(O_FACING) = ~ME8(O_FACING);   /* a wall, in the air */
        }
        ah = 1;
        call_asm(OBJ_HITS);
    }
    cx = scx; di = sdi;
}
