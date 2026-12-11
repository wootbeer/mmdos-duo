/* enemy_walkers.c - Mega Man 3: the robots of the levels (9D45-A7BA).
 *
 * Each is an object handler, run every frame for its object. On the first frame (OBJ_PRESENT
 * without OBJ_ACTIVE) it sets itself up at its home position; after that it is drawn (blinking
 * while its timer counts down after a hit), and unless the enemies are held it moves, takes the
 * player's hits and may fire.
 *
 * Plain C (see enemy.h): a plain function per robot, and its routine for the object loop. These
 * draw with spr_queue as C, and call the box, damage and spawners as the original's C did. */
#include "enemy.h"

#define FLYER_GUARD_FRAMES      0x1EF7
#define PINCERS_FRAMES          0x2071
#define SQUID_FRAMES            0x21B5
#define MINE_LAYER_FRAMES       0x2149
#define WALKER_SHOOTER_FRAMES   0x1FBD
#define TURRET_FRAMES           0x1AAD
#define PATROLLER_FRAMES        0x1AE3
#define PUNCHER_FRAMES          0x1D47
#define STOP_SHOOT_FRAMES       0x2017
#define WANDERER_SLOW_FRAMES    0x1FF3
#define WANDERER_FAST_FRAMES    0x1ED3
/* damage tables */
#define FLYER_GUARD_DAMAGE      0x19A9
#define PINCERS_DAMAGE          0x19CC
#define SQUID_DAMAGE            0x19E1
#define MINE_LAYER_DAMAGE       0x19DA
#define WALKER_DAMAGE           0x19B7
#define TURRET_DAMAGE           0x196A
#define PATROLLER_DAMAGE        0x1971
#define PUNCHER_DAMAGE          0x1986
#define STOP_SHOOT_DAMAGE       0x19C5
#define WANDERER_SLOW_DAMAGE    0x19BE
#define WANDERER_FAST_DAMAGE    0x19A2

/* first frame: stands it on its home spot with its first frame and sets its box (the box
   through call_asm). ax = its y */
static void robot_setup(Mm3Obj *o, uint16_t frames, uint8_t health, uint8_t damage, uint8_t phys)
{
    o->flags |= OBJ_ACTIVE;
    o->anim = frames;
    o->health = health;
    o->damage = damage;
    o->phys = phys;
    o->timer = 0;
    o->x = o->home_x;
    o->y = o->home_y - frame_at(frames)->bottom;
    REGS(ax = o->y);
    obj_box_charged(o, frames);
}

/* draw it unless it blinks after a hit: two frames, the second while the step (counted up as
   it is drawn) has bit set (or clear, when second_if_clear). *in_cx: what the original has in
   cx after it (spr_queue's, if it drew; else as it was) */
static void robot_draw_cx(Mm3Obj *o, uint8_t bit, int second_if_clear, uint16_t *in_cx)
{
    if (enemy_blinks(o)) return;
    int second = (++o->step & bit) != 0;
    if (second_if_clear) second = !second;
    ShQueued q = obj_queue_direct(o, o->anim + (second ? FRAME_SIZE : 0), 0);
    *in_cx = queued_cx(&q);
}
static void robot_draw(Mm3Obj *o, uint8_t bit, int second_if_clear)
{
    uint16_t cx_ = 0;
    robot_draw_cx(o, bit, second_if_clear, &cx_);
}

/* going from p towards t, but not out of lo..hi: 1 = the way up the coordinates */
static int toward(uint16_t p, uint16_t t, uint16_t lo, uint16_t hi)
{
    return p < t ? p <= hi : p < lo;
}

/* walk on at speed if there is floor 16 pixels ahead at the height of feet; turn round at a
   ledge or a wall (the move's reach either side) */
static void walk_or_turn(Mm3Obj *o, int16_t speed, int16_t reach, uint16_t feet)
{
    uint16_t i = enemy_map_index((uint16_t)(o->x + ahead(o, 16)), feet);
    if (mm3_map()->solid[mm3_map()->cell[i]] & TILE_FLOOR) {
        move_reach_x(-reach, reach);
        Mm3Move m = enemy_move_x(o, ahead(o, speed));
        obj_step_x(o, m.move);
        if (!m.hit) return;
    }
    o->facing = ~o->facing;
}

/* a flying robot: hovers home, and chases the player while the player is in its area */
static int flyer_guard_frame(Mm3Obj *o)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        o->step = 0;
        o->vx = 0;
        robot_setup(o, FLYER_GUARD_FRAMES, 15, 3, PHYS_FRICTION | PHYS_GRAVITY);
        return ENDED_BY_STEP;
    }
    robot_draw(o, 4, 1);
    if (enemies_held()) return ENDED_HELD;
    const Mm3Obj *p = player_obj();
    int chase = p->x >= o->area_left && p->x <= o->area_right && p->y >= o->area_top && p->y <= o->area_bottom;
    int right = toward(o->x, chase ? p->x : o->home_x, o->area_left, o->area_right);
    o->facing = right ? 0 : 0xFF;
    move_reach_x(-3, 3);
    Mm3Move m = enemy_move_x(o, right ? 1 : -1);
    obj_step_x(o, m.move);
    /* up or down by its gravity's pull */
    int down = toward(o->y, chase ? p->y : o->home_y, o->area_top, o->area_bottom);
    move_reach_y(-2, 2);
    m = enemy_move_y(o, m.move, 0, down ? 1 : -1);
    obj_step_y(o, m.move);
    uint8_t hits = enemy_touched(o, TOUCH_SHOOTABLE);
    if (!hits) return ENDED_TEST(0);
    obj_face_player(o);
    enemy_damage_charged(o, FLYER_GUARD_DAMAGE, hits);
    return ENDED_BY_STEP;
}

#if GAME_LIFT
// @lift 9D45 near plain=flyer_guard_frame
/* flying robot (frames 1EF7h). si = the object; cx, di kept */
void robot_flyer_guard(void) { ENEMY_RUN(flyer_guard_frame(obj_at(si))); }
#endif /* GAME_LIFT */

/* walking robots: walk, turn at ledges and walls; two of them fire. (enemies.c has a walker_frame
   too: tools/c_calls.py reads the two as one, as it read the two files' walker() before, so the
   time table (costs.txt) still counts the calls it counted: see docs/CONVERTING.md, Plain C) */
static int walker_frame(Mm3Obj *o, uint16_t frames, uint8_t health)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        o->step = 0;
        o->vx = 0;
        robot_setup(o, frames, health, 4, 0);
        return ENDED_BY_STEP;
    }
    robot_draw(o, 4, 1);
    if (enemies_held()) return ENDED_HELD;
    walk_or_turn(o, 2, 6, o->bottom + 1);
    uint8_t hits = enemy_touched(o, TOUCH_SHOOTABLE);
    if (hits) {
        obj_face_player(o);
        uint16_t table;
        switch (o->anim) {                          /* what it leaves behind */
        case PINCERS_FRAMES: table = PINCERS_DAMAGE; break;
        case SQUID_FRAMES:   table = SQUID_DAMAGE; break;
        case MINE_LAYER_FRAMES:  table = MINE_LAYER_DAMAGE; break;
        default:                 table = WALKER_DAMAGE; break;
        }
        if (enemy_damage_charged(o, table, hits)) return ENDED_BY_STEP;
    }
    if (o->anim == MINE_LAYER_FRAMES) {             /* drops a hovering mine */
        mine_launch_direct(o, SLOT(1), SHOT_FLAGS, SHOT_ANIM(2));
        return ENDED_BY_STEP;
    }
    if (o->anim == WALKER_SHOOTER_FRAMES) {         /* shoots ahead */
        shot_ahead_direct(o, SLOT(1), 8, 0, SHOT_ANIM(2));
        return ENDED_BY_STEP;
    }
    REGS(bx = SLOT(1));                             /* (as the original leaves it) */
    return ENDED_CMP(o->anim, WALKER_SHOOTER_FRAMES);
}

/* the routines: al = 4 (the damage) and bl = the health, as the original has them */
static int walker_robot_run(Mm3Obj *o, uint16_t frames, uint8_t health)
{
    REGS(al = 4; bl = health);
    return walker_frame(o, frames, health);
}

#if GAME_LIFT
// @lift 9E7C near plain=walker_pincers_frame
/* the refinery's walker with raised pincers (frames 2071h), 1 hit */
void walker_pincers(void) { ENEMY_RUN(walker_robot_run(obj_at(si), PINCERS_FRAMES, 1)); }

// @lift 9E87 near plain=walker_squid_frame
/* the ocean's squid-like walker (frames 21B5h), 3 hits */
void walker_squid(void) { ENEMY_RUN(walker_robot_run(obj_at(si), SQUID_FRAMES, 3)); }

// @lift 9E92 near plain=walker_mine_layer_frame
/* walker, frames 2149h, 5 hits, drops mines when the player is ahead */
void walker_mine_layer(void) { ENEMY_RUN(walker_robot_run(obj_at(si), MINE_LAYER_FRAMES, 5)); }

// @lift 9E9D near plain=walker_shooter_frame
/* walker, frames 1FBDh, 5 hits, shoots when the player is ahead */
void walker_shooter(void) { ENEMY_RUN(walker_robot_run(obj_at(si), WALKER_SHOOTER_FRAMES, 5)); }
#endif /* GAME_LIFT */

/* a turret: stands still, fires four ways while the player is in its area */
static int turret_frame(Mm3Obj *o)
{
    static const struct { int16_t vx, vy; } shots[4] = { { 4, -1 }, { 1, -2 }, { -1, -2 }, { -4, -1 } };
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        robot_setup(o, TURRET_FRAMES, 5, 2, 0);
        return ENDED_BY_STEP;
    }
    robot_draw(o, 8, 0);
    if (enemies_held()) return ENDED_HELD;
    uint8_t hits = enemy_touched(o, TOUCH_SHOOTABLE);
    if (hits && enemy_damage_charged(o, TURRET_DAMAGE, hits)) return ENDED_BY_STEP;
    if (o->anim != TURRET_FRAMES) return ENDED_CMP(o->anim, TURRET_FRAMES);
    for (int k = 0; k < 4; k++) homing_launch_direct(o, SLOT(k + 1), shots[k].vx, shots[k].vy, SHOT_ANIM(2));
    return ENDED_BY_STEP;
}

#if GAME_LIFT
// @lift 9FC3 near plain=turret_frame
/* turret (frames 1AADh) */
void turret_four_way(void) { ENEMY_RUN(turret_frame(obj_at(si))); }
#endif /* GAME_LIFT */

/* the patroller's move: paces 78h pixels ahead of its target (the player when he is in its
   area, else home) and turns at random, rising or sinking (state 3: back down). The original
   works it out in ax, bx and dl, and what it leaves there can reach the return, so this does too */
static void patroller_move(Mm3Obj *o)
{
    const Mm3Obj *p = player_obj();
    uint16_t a = o->home_x, b = p->y;               /* the original's ax and bx */
    int chase = 0;
    if (b >= o->area_top && b <= o->area_bottom) {
        b = p->x;
        if (b >= o->area_left && b <= o->area_right) { chase = 1; a = b; }
    }
    REGS(dl = (uint8_t)chase);
    int16_t rise = 0;
    if (o->state != 3) {
        int16_t speed = ahead(o, 10);
        int turn;
        if (!faces_left(o)) {
            if (a <= o->x) { b = o->top; if (b > o->area_top) rise = -10; }
            a += 0x78;
            turn = a <= o->x;
        } else {
            if (a >= o->x) { b = o->top; if (b > o->area_top) rise = -10; }
            a -= 0x78;
            turn = a >= o->x;
        }
        if (!turn) {
            a = o->x;
            turn = a >= o->area_right;              /* the same edge both ways */
        }
        if (turn) {
            o->facing = ~o->facing;
            speed = -speed;
            uint16_t r = enemy_random();
            a = (uint8_t)(r | r >> 8) & 2;          /* up or not, at random */
            o->state ^= a;
            o->state |= 1;
        }
        obj_step_x(o, speed);
    }
    if (rise == 0 && o->state == 3) {               /* sink back */
        b = chase ? p->y : o->home_y;
        if (b > o->bottom) {
            rise = 10;
            b = o->bottom;
            if (b >= o->area_bottom) { rise = 0; o->state &= ~1; }
        } else o->state &= ~1;
    }
    REGS(ax = a; bx = b);
    obj_step_y(o, rise);
}

/* a patrolling robot: moves (patroller_move), fires ahead and pauses */
static int patroller_frame(Mm3Obj *o)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        o->step = 0;
        o->vx = 0; o->vy = 0;
        o->state = 0;
        o->count = 0;
        robot_setup(o, PATROLLER_FRAMES, 5, 2, 0);
        return ENDED_BY_STEP;
    }
    if (!enemy_blinks(o)) {
        uint16_t anim = o->anim + 2 * FRAME_SIZE;   /* firing */
        if (o->count == 0) {
            anim -= FRAME_SIZE;
            if (!(++o->step & 2)) anim -= FRAME_SIZE;
        }
        obj_draw_direct(o, anim, 2);
    }
    if (enemies_held()) return ENDED_HELD;
    if (o->count) o->count--;
    else patroller_move(o);
    uint8_t hits = enemy_touched(o, TOUCH_SHOOTABLE);
    if (hits && enemy_damage_charged(o, PATROLLER_DAMAGE, hits)) return ENDED_BY_STEP;
    if (o->anim != PATROLLER_FRAMES) return ENDED_CMP(o->anim, PATROLLER_FRAMES);
    if (shot_ahead_direct(o, SLOT(1), 12, 0, SHOT_ANIM(3))) o->count = 4;
    return ENDED_BY_STEP;
}

#if GAME_LIFT
// @lift A085 near plain=patroller_frame
/* patrolling robot (frames 1AE3h) */
void robot_patroller(void) { ENEMY_RUN(patroller_frame(obj_at(si))); }
#endif /* GAME_LIFT */

/* is the player in front, within 20h across and 18h up or down? (*in). The original tests in
   ax: it stays there, with the flags of the last test */
static int punch_reach(const Mm3Obj *o, int *in)
{
    const Mm3Obj *p = player_obj();
    *in = 0;
    uint16_t a = (uint16_t)((p->x - o->x) ^ (o->facing << 8));
    REGS(ax = a);
    if (a & 0x8000) return ENDED_TEST(a >> 8);
    a = o->x - 0x20;
    REGS(ax = a);
    if (a >= p->right) return ENDED_CMP(a, p->right);
    a = o->x + 0x20;
    REGS(ax = a);
    if (a <= p->left) return ENDED_CMP(a, p->left);
    a = o->top - 0x18;
    REGS(ax = a);
    if (a >= p->y) return ENDED_CMP(a, p->y);
    a = o->bottom + 0x18;
    REGS(ax = a);
    if (a <= p->y) return ENDED_CMP(a, p->y);
    *in = 1;
    return ENDED_CMP(a, p->y);
}

/* a walking robot that punches when the player comes close in front (count: the punch) */
static int puncher_frame(Mm3Obj *o)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        o->step = 0;
        o->vx = 0;
        robot_setup(o, PUNCHER_FRAMES, 5, 4, 0);
        return ENDED_BY_STEP;
    }
    if (!enemy_blinks(o)) {
        uint16_t anim = o->anim;
        if (o->count >= 10) {                       /* punching */
            anim += 3 * FRAME_SIZE;
            if (o->count >= 15) anim -= FRAME_SIZE;
        } else if (!(++o->step & 4)) anim += FRAME_SIZE;
        obj_draw_direct(o, anim, 0);
    }
    if (enemies_held()) return ENDED_HELD;
    if (o->count && --o->count >= 9) {
        /* the arm goes out 16 pixels at 14 and comes back at 9 (the box's front edge) */
        int16_t arm = o->count == 9 ? -0x10 : 0x10;
        REGS(ax = (uint16_t)arm);                   /* (as the original leaves it) */
        if (o->count == 9 || o->count == 14) {
            if (!faces_left(o)) o->right += arm;
            else o->left -= arm;
        }
    }
    walk_or_turn(o, 6, 8, o->bottom + 1);
    uint8_t hits = enemy_touched(o, TOUCH_SHOOTABLE);
    if (hits) {
        obj_face_player(o);
        if (enemy_damage_charged(o, PUNCHER_DAMAGE, hits)) return ENDED_BY_STEP;
    }
    if (o->anim != PUNCHER_FRAMES) return ENDED_CMP(o->anim, PUNCHER_FRAMES);
    if (o->count != 0) return ENDED_CMP(o->count, 0);
    int in;
    int ended = punch_reach(o, &in);
    if (in) o->count = 0x12;
    return ended;
}

#if GAME_LIFT
// @lift A220 near plain=puncher_frame
/* walking robot (frames 1D47h) that punches */
void walker_puncher(void) { ENEMY_RUN(puncher_frame(obj_at(si))); }
#endif /* GAME_LIFT */

/* a walking robot that stops to shoot when the player is ahead */
static int stop_shoot_frame(Mm3Obj *o)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        o->step = 0;
        o->vx = 0;
        o->count = 0;
        robot_setup(o, STOP_SHOOT_FRAMES, 3, 4, 0);
        return ENDED_BY_STEP;
    }
    if (!enemy_blinks(o)) {
        uint16_t anim = o->anim + 2 * FRAME_SIZE;   /* shooting */
        if (o->count == 0) {
            anim -= FRAME_SIZE;
            if (!(++o->step & 4)) anim -= FRAME_SIZE;
        }
        obj_draw_direct(o, anim, 0);
    }
    if (enemies_held()) return ENDED_HELD;
    if (o->count) o->count--;
    else walk_or_turn(o, 2, 6, o->bottom);
    uint8_t hits = enemy_touched(o, TOUCH_SHOOTABLE);
    if (hits) {
        obj_face_player(o);
        if (enemy_damage_charged(o, STOP_SHOOT_DAMAGE, hits)) return ENDED_BY_STEP;
    }
    if (o->anim != STOP_SHOOT_FRAMES) return ENDED_CMP(o->anim, STOP_SHOOT_FRAMES);
    if (shot_ahead_near_direct(o, SLOT(1), 8, 0, SHOT_ANIM(3))) o->count = 8;
    return ENDED_BY_STEP;
}

#if GAME_LIFT
// @lift A390 near plain=stop_shoot_frame
/* walking robot (frames 2017h) that stops to shoot */
void walker_stop_shoot(void) { ENEMY_RUN(stop_shoot_frame(obj_at(si))); }
#endif /* GAME_LIFT */

/* count: bit 0 moving across, bit 1 down, bit 2 up */
#define WANDER_ACROSS   1
#define WANDER_DOWN     2
#define WANDER_UP       4
#define WANDER_UPDOWN   (WANDER_DOWN | WANDER_UP)

/* flying robots that wander in their area: at an edge or a wall they turn and pick new
   directions at random. The original's edge tests leave ax and bx, so these do too. in_cx: what
   the original has in cx when it is called (the objects left, from the object loop); the move
   down or up takes what it has in cx there as its move across */
static int wanderer_frame(Mm3Obj *o, uint16_t frames, uint16_t in_cx)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        o->step = 0;
        o->vx = 0; o->vy = 0;
        o->count = WANDER_ACROSS;
        robot_setup(o, frames, 1, 1, 0);
        return ENDED_BY_STEP;
    }
    robot_draw_cx(o, 2, 1, &in_cx);
    if (enemies_held()) return ENDED_HELD;
    int16_t speed = o->anim == WANDERER_SLOW_FRAMES ? 4 : 8;

    int turn = 0;
    if (o->count & WANDER_ACROSS) {                 /* at the edge of its area? */
        uint16_t a, b;
        if (!faces_left(o)) { b = o->right; a = o->area_right; }
        else { a = o->left; b = o->area_left; }
        REGS(ax = a; bx = b);
        turn = a < b;
    }
    if (!turn) {
        move_reach_x(-12, 12);
        Mm3Move m = enemy_move_x(o, o->count & WANDER_ACROSS ? ahead(o, speed) : 0);
        in_cx = (uint16_t)m.move;                   /* (move_x leaves the move in cx) */
        obj_step_x(o, m.move);
        turn = m.hit != 0;
    }
    if (turn) {                                     /* a third each: level, down, up */
        o->facing = ~o->facing;
        uint8_t r = (uint8_t)enemy_random();
        o->count &= ~WANDER_UPDOWN;
        if (r >= 0x55) {
            o->count |= WANDER_DOWN;
            if (r >= 0xAA) o->count ^= WANDER_UPDOWN;
        }
    }

    turn = 0;
    if (o->count & WANDER_UPDOWN) {
        uint16_t a, b;
        if (o->count & WANDER_UP) { a = o->top; b = o->area_top; }
        else { b = o->bottom; a = o->area_bottom; }
        REGS(ax = a; bx = b);
        turn = a < b;
    }
    if (!turn) {
        int16_t step = 0;
        if (o->count & WANDER_UPDOWN) {
            step = speed;
            if (!(o->count & WANDER_DOWN)) {        /* up (going down keeps the last reach) */
                step = -step;
                move_reach_y(-12, 12);
            }
        }
        /* across: what the original has in cx, the move just made (or what was there before
           if it did not move across) */
        Mm3Move m = enemy_move_y(o, (int16_t)in_cx, step, 2);
        obj_step_y(o, m.move);
        turn = m.hit != 0;
    }
    if (turn) {                                     /* a third each: still, left, right */
        o->count ^= WANDER_UPDOWN;
        uint8_t r = (uint8_t)enemy_random();
        o->count &= ~WANDER_ACROSS;
        if (r >= 0x55) {
            o->facing = 0xFF;
            o->count |= WANDER_ACROSS;
            if (r >= 0xAA) o->facing = 0;
        }
    }

    uint8_t hits = enemy_touched(o, TOUCH_SHOOTABLE);
    if (!hits) return ENDED_TEST(0);
    enemy_damage_charged(o, o->anim == WANDERER_SLOW_FRAMES ? WANDERER_SLOW_DAMAGE : WANDERER_FAST_DAMAGE, hits);
    return ENDED_BY_STEP;
}

#if GAME_LIFT
// @lift A4A8 near plain=wanderer_slow_frame
/* wandering flyer, frames 1FF3h, speed 4 */
void wanderer_slow(void) { ENEMY_RUN(wanderer_frame(obj_at(si), WANDERER_SLOW_FRAMES, cx)); }

// @lift A4AF near plain=wanderer_fast_frame
/* wandering flyer, frames 1ED3h, speed 8 */
void wanderer_fast(void) { ENEMY_RUN(wanderer_frame(obj_at(si), WANDERER_FAST_FRAMES, cx)); }
#endif /* GAME_LIFT */

/* ---- pieces: not reached by the tests (nothing in the game refers to them) ---- */

#define PIECE_GOES_ON   (-1)
/* the start of the pieces: draw (two frames by state, or when OBJ_FLASHING), stop when the
   enemies are held, and vanish when the timer runs out. PIECE_GOES_ON to go on moving */
static int piece_start(Mm3Obj *o, int by_state)
{
    if (!(o->flags & OBJ_ACTIVE)) return ENDED_TEST(0);
    uint16_t anim = o->anim;
    if (by_state) {
        if (o->state & STATE_ENEMY_AIR) anim += FRAME_SIZE;
    } else if (o->flags & OBJ_FLASHING) {
        if (++o->step & 2) anim += FRAME_SIZE;
    }
    obj_draw_direct(o, anim, 0);
    if (enemies_held()) return ENDED_HELD;
    if (--o->timer == 0) {
        o->flags &= ~(OBJ_ACTIVE | OBJ_PRESENT);
        return ENDED_TEST(o->flags);
    }
    return PIECE_GOES_ON;
}

/* the player picks the piece up (enemy_touch's type: an item, a life) */
#define PIECE_TYPE      ITEM_LIFE

/* a falling piece (an item, say) for its timer's frames */
static int piece_fall_frame(Mm3Obj *o)
{
    int ended = piece_start(o, 0);
    if (ended != PIECE_GOES_ON) return ended;
    move_reach_y(-8, 8);
    Mm3Move m = enemy_move_y(o, 0, 0, 2);
    obj_step_y(o, m.move);
    enemy_touched(o, PIECE_TYPE);
    return ENDED_BY_STEP;
}

#if GAME_LIFT
// @lift A630 near plain=piece_fall_frame
/* not reached by the tests: nothing in the game refers to it */
void piece_fall(void) { ENEMY_RUN(piece_fall_frame(obj_at(si))); }
#endif /* GAME_LIFT */

/* a piece that slides along (4 a frame, back at walls) and falls unless OBJ_FLOATS */
static int piece_slide_frame(Mm3Obj *o)
{
    int ended = piece_start(o, 0);
    if (ended != PIECE_GOES_ON) return ended;
    move_reach_x(-6, 6);
    Mm3Move m = enemy_move_x(o, ahead(o, 4));
    obj_step_x(o, m.move);
    if (m.hit) o->facing = ~o->facing;
    if (!(o->flags & OBJ_FLOATS)) {
        move_reach_y(-15, 15);
        m = enemy_move_y(o, m.move, 0, 2);
        obj_step_y(o, m.move);
    }
    enemy_touched(o, PIECE_TYPE);
    return ENDED_BY_STEP;
}

#if GAME_LIFT
// @lift A68A near plain=piece_slide_frame
/* not reached by the tests: nothing in the game refers to it */
void piece_slide(void) { ENEMY_RUN(piece_slide_frame(obj_at(si))); }
#endif /* GAME_LIFT */

/* a piece that waits its step's frames, then jumps (vy -12) and bounces along */
static int piece_hop_frame(Mm3Obj *o)
{
    int ended = piece_start(o, 1);
    if (ended != PIECE_GOES_ON) return ended;
    if (!(o->state & STATE_ENEMY_AIR)) {
        if ((int8_t)--o->step < 0) {
            o->state |= STATE_ENEMY_AIR;
            o->vy = -12;
            o->step = 5;
        }
    } else {
        move_reach_x(-6, 6);
        int ladder = (o->state & STATE_ON_LADDER) != 0;
        Mm3Move m = enemy_move_x(o, ahead(o, 4));
        /* what move_x leaves in dx (the original keeps it, and tests its low byte): dl the
           wall that stopped it (else its friction, or 0) */
        uint16_t across = ladder ? 0 : !m.dir ? ((o->phys & PHYS_PLATFORMS) ? 0 : m.friction)
                        : (uint16_t)(m.scan.damage << 8 | m.hit);
        obj_step_x(o, m.move);
        move_reach_y(-15, 15);
        Mm3Move n = enemy_move_y(o, m.move, 0, 2);
        obj_step_y(o, n.move);
        REGS(ax = across);                          /* (as the original leaves it) */
        uint8_t landed = n.dir ? n.hit : 0;         /* what move_y leaves in dl */
        if (landed == 0 && (uint8_t)across != 0) o->facing = ~o->facing;     /* a wall, in the air */
    }
    enemy_touched(o, PIECE_TYPE);
    return ENDED_BY_STEP;
}

#if GAME_LIFT
// @lift A719 near plain=piece_hop_frame
/* not reached by the tests: nothing in the game refers to it */
void piece_hop(void) { ENEMY_RUN(piece_hop_frame(obj_at(si))); }
#endif /* GAME_LIFT */

#if !GAME_LIFT
/* the client's handlers, by the routine's address (platform_contact.c runs them) */
static int walker_pincers_frame(Mm3Obj *o) { return walker_robot_run(o, PINCERS_FRAMES, 1); }
static int walker_squid_frame(Mm3Obj *o) { return walker_robot_run(o, SQUID_FRAMES, 3); }
static int walker_mine_layer_frame(Mm3Obj *o) { return walker_robot_run(o, MINE_LAYER_FRAMES, 5); }
static int walker_shooter_frame(Mm3Obj *o) { return walker_robot_run(o, WALKER_SHOOTER_FRAMES, 5); }
static int wanderer_slow_frame(Mm3Obj *o) { return wanderer_frame(o, WANDERER_SLOW_FRAMES, mm3_handler_cx); }
static int wanderer_fast_frame(Mm3Obj *o) { return wanderer_frame(o, WANDERER_FAST_FRAMES, mm3_handler_cx); }
const Mm3Handler mm3_walkers_handlers[] = {
    { 0x9D45, flyer_guard_frame },
    { 0x9E7C, walker_pincers_frame },
    { 0x9E87, walker_squid_frame },
    { 0x9E92, walker_mine_layer_frame },
    { 0x9E9D, walker_shooter_frame },
    { 0x9FC3, turret_frame },
    { 0xA085, patroller_frame },
    { 0xA220, puncher_frame },
    { 0xA390, stop_shoot_frame },
    { 0xA4A8, wanderer_slow_frame },
    { 0xA4AF, wanderer_fast_frame },
    { 0xA630, piece_fall_frame },
    { 0xA68A, piece_slide_frame },
    { 0xA719, piece_hop_frame },
    { 0, 0 },
};
#endif
