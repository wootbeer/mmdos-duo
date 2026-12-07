/* enemies.c - Mega Man 3: handlers of the ordinary stage enemies (turrets, walkers, falling
 * blocks, a lift). Each runs once a frame for its object: the first time it sets the object up
 * from where the stage placed it, after that it draws it, moves it, fires, and takes the
 * player's hits. The object loop runs only objects marked present, so the "not present" exits
 * are never taken.
 *
 * Plain C (see enemy.h): a plain function per enemy, and its routine for the object loop. */
#include "enemy.h"

/* frames (the first of each enemy's animation frames; its shots' frames follow) */
#define SHOOTER_FRAMES          0x1E31
#define SPREAD_SHOOTER_FRAMES   0x1E67
#define LAUNCHER_FRAMES         0x1E9D
#define AIMING_TURRET_FRAMES    0x2101
#define THROWER_FRAMES          0x1F2D
#define TURNING_THROWER_FRAMES  0x1F75
#define LIFT_FRAMES             0x1F1B
#define FALLING_BLOCK_FRAMES    0x1B61
#define BOUNCING_A_FRAMES       0x1BCD
#define BOUNCING_B_FRAMES       0x1C39
#define BOUNCING_C_FRAMES       0x1CA5
#define SHOOTING_WALKER_FRAMES  0x2095
#define WALKER_B_FRAMES         0x1DFB
#define WALKER_A_FRAMES         0x1D11
#define AMBUSHER_FRAMES         0x1B2B
/* damage tables (what each weapon does to it, a byte per weapon) */
#define SHOOTER_DAMAGE          0x1994
#define SPREAD_SHOOTER_DAMAGE   0x199B
#define THROWER_DAMAGE          0x19B0
#define SHOOTING_WALKER_DAMAGE  0x19D3
#define WALKER_B_DAMAGE         0x198D
#define WALKER_A_DAMAGE         0x197F
#define AMBUSHER_DAMAGE         0x1978

/* ---- turrets ---- */

/* a turret that opens to fire at the player when he is in front; the spread one fires three
   shots. Only hurt while open (count and step) */
static int shooter_frame(Mm3Obj *o, uint16_t frames)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        o->flags |= OBJ_ACTIVE;
        o->damage = 4;
        o->health = 15;
        o->timer = 0; o->step = 0; o->count = 0;
        o->vx = 0;
        o->phys = 0;
        o->anim = frames;
        obj_place_home(o, frames);
        return ENDED_BY_STEP;
    }
    if (!enemy_blinks(o)) {
        uint16_t anim = o->anim;
        if (o->count && o->step) {                  /* open */
            o->step--;
            anim += FRAME_SIZE;
        }
        obj_box(o, anim);
        obj_draw(o, anim, 0);
    }
    if (enemies_held()) return ENDED_HELD;
    if (o->count) o->count--;
    else obj_face_player(o);
    uint8_t hits = enemy_touched(o, TOUCH_SHOOTABLE);
    if (hits && o->count && o->step
        && enemy_damage(o, o->anim == SHOOTER_FRAMES ? SHOOTER_DAMAGE : SPREAD_SHOOTER_DAMAGE, hits))
        return ENDED_BY_STEP;
    if (!shot_ahead_charged(o, SLOT(1), 10, 0, SHOT_ANIM(2))) return ENDED_BY_STEP;
    o->step = 12;                                   /* open for 12 frames */
    o->count = 20;
    if (o->anim != SPREAD_SHOOTER_FRAMES) return ENDED_CMP(o->anim, SPREAD_SHOOTER_FRAMES);
    int16_t speed = ahead(o, 8);                    /* two more shots, up and down */
    shot_put_charged(o, SLOT(2), speed, -4, SHOT_ANIM(2));
    shot_put_charged(o, SLOT(3), speed, 4, SHOT_ANIM(2));
    return ENDED_BY_STEP;
}

#if GAME_LIFT
// @lift 8339 near plain=spread_shooter_run_frame
/* object type 6: a turret firing three shots. si = the object; cx, di kept */
void spread_shooter_run(void) { ENEMY_RUN(shooter_frame(obj_at(si), SPREAD_SHOOTER_FRAMES)); }

// @lift 8340 near plain=shooter_run_frame
/* object type 5: a turret firing one shot */
void shooter_run(void) { ENEMY_RUN(shooter_frame(obj_at(si), SHOOTER_FRAMES)); }
#endif /* GAME_LIFT */

/* a launcher (can't be hurt) that sends a ricochet whenever its slot is free; it flashes after
   a launch */
static int launcher_frame(Mm3Obj *o)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        o->flags |= OBJ_ACTIVE;
        o->damage = 0;
        o->timer = 0; o->step = 0;
        o->phys = 0;
        o->anim = LAUNCHER_FRAMES;
        obj_place_home(o, LAUNCHER_FRAMES);
        return ENDED_BY_STEP;
    }
    uint16_t anim = o->anim;
    if (o->step & 2) {
        o->step--;
        anim += FRAME_SIZE;
    }
    obj_draw(o, anim, 0);
    if (enemies_held()) return ENDED_HELD;
    ricochet_launch_charged(o, SLOT(1), 8, 8, SHOT_ANIM(2));
    return ENDED_BY_STEP;
}

#if GAME_LIFT
// @lift 844C near plain=launcher_frame
/* object type 7: a launcher */
void homing_launcher_run(void) { ENEMY_RUN(launcher_frame(obj_at(si))); }
#endif /* GAME_LIFT */

/* a turret that turns through its three frames and fires in one of eight directions, towards
   the player, whenever its slot is free */
static int aiming_turret_frame(Mm3Obj *o)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        o->flags |= OBJ_ACTIVE;
        o->damage = 0;
        o->timer = 0; o->step = 2;
        o->phys = 0;
        o->anim = AIMING_TURRET_FRAMES;
        obj_place_home(o, AIMING_TURRET_FRAMES);
        return ENDED_BY_STEP;
    }
    /* frames 2, 1, 0 in turn as step counts 1, 0, 2 */
    uint16_t k = --o->step == 0 ? 1 : o->step == 1 ? 2 : (o->step = 2, 0);
    obj_draw(o, o->anim + k * FRAME_SIZE, 0);
    if (enemies_held()) return ENDED_HELD;
    const Mm3Obj *p = player_obj();
    int16_t step_x = 8, step_y = 8;
    uint16_t dist_x = p->x - o->x, dist_y = p->y - o->y;
    if (dist_x & 0x8000) { step_x = -8; dist_x = -dist_x; }
    if (dist_y & 0x8000) { step_y = -8; dist_y = -dist_y; }
    if ((dist_x >> 1) >= dist_y) step_y = 0;        /* mostly level */
    else if ((dist_y >> 1) >= dist_x) step_x = 0;   /* mostly up or down */
    REGS(ax = (uint16_t)step_y);                    /* (as the original leaves it if the slot is busy) */
    shot_put_if_free_charged(o, SLOT(1), step_x, step_y, SHOT_ANIM(3));
    return ENDED_BY_STEP;
}

#if GAME_LIFT
// @lift 84B7 near plain=aiming_turret_frame
/* object type 17: a turret aiming at the player */
void aiming_turret_run(void) { ENEMY_RUN(aiming_turret_frame(obj_at(si))); }
#endif /* GAME_LIFT */

/* ---- throwers of falling shots ---- */

/* throws a falling shot whenever its slot is free, and waits; the turning one faces the player */
static int thrower_frame(Mm3Obj *o, uint16_t frames)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        o->flags |= OBJ_ACTIVE;
        o->anim = frames;
        o->damage = 2;
        o->health = 1;
        o->phys = 0;
        o->count = 0; o->timer = 0;
        obj_place_home(o, frames);
        return ENDED_BY_STEP;
    }
    if (!enemy_blinks(o)) {
        uint16_t anim = o->anim + 2 * FRAME_SIZE;   /* throwing */
        if (o->count == 0) {                        /* or idle, two frames */
            anim -= FRAME_SIZE;
            if (++o->step & 4) anim -= FRAME_SIZE;
        }
        obj_draw(o, anim, 0);
    }
    if (enemies_held()) return ENDED_HELD;
    if (o->count) o->count--;
    else if (o->anim == TURNING_THROWER_FRAMES) {
        uint16_t d = player_obj()->x - o->x;
        REGS(ax = d);                               /* (left in ax, as the original) */
        o->facing = (uint8_t)(d >> 8);
    }
    uint8_t hits = enemy_touched(o, TOUCH_SHOOTABLE);
    if (hits && enemy_damage(o, THROWER_DAMAGE, hits)) return ENDED_BY_STEP;
    int far = o->anim == THROWER_FRAMES;            /* straight ahead, or high */
    if (bouncer_launch_if_free_charged(o, SLOT(1), far ? 10 : 3, far ? -4 : -10, SHOT_ANIM(3))) o->count = 10;
    return ENDED_BY_STEP;
}

#if GAME_LIFT
// @lift 8565 near plain=thrower_run_frame
/* object type 10: throws falling shots straight ahead */
void thrower_run(void) { ENEMY_RUN(thrower_frame(obj_at(si), THROWER_FRAMES)); }

// @lift 856C near plain=turning_thrower_run_frame
/* object type 11: throws falling shots high, facing the player */
void turning_thrower_run(void) { ENEMY_RUN(thrower_frame(obj_at(si), TURNING_THROWER_FRAMES)); }
#endif /* GAME_LIFT */

/* a platform going up and down between the top and bottom of its area */
static int lift_frame(Mm3Obj *o)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        o->flags |= OBJ_ACTIVE | OBJ_SOLID;
        o->vy = -2;
        o->damage = 4;
        o->anim = LIFT_FRAMES;
        obj_place_home(o, LIFT_FRAMES);
        if (o->y <= o->area_top) o->vy = -o->vy;
        return ENDED_BY_STEP;
    }
    obj_draw(o, o->anim, 0x80);
    if (enemies_held()) return ENDED_HELD;
    obj_step_y(o, o->vy);
    REGS(ax = o->bottom);                           /* (as the original leaves it) */
    if (o->bottom > o->area_top && o->bottom < o->area_bottom) return ENDED(1, 0);
    o->vy = -o->vy;                                 /* turn at either end */
    return ENDED(o->vy != 0, o->vy == 0);
}

#if GAME_LIFT
// @lift 951F near plain=lift_frame
/* object type 24: a lift */
void vertical_lift_run(void) { ENEMY_RUN(lift_frame(obj_at(si))); }
#endif /* GAME_LIFT */

/* ---- blocks that fall when the player is near ---- */

/* a block placed on a map tile goes away if the tile changed (it was broken): 0 then */
static int tile_still_there(Mm3Obj *o)
{
    if (!(o->flags & OBJ_TOUCHED)) return 1;
    uint8_t t = map_cell(o->home_cell);
    REGS(bx = o->home_cell; al = t);                /* (as the original leaves them) */
    if (t == o->home_tile) return 1;
    o->flags &= ~(OBJ_ACTIVE | OBJ_PRESENT);
    return 0;
}

#define BLOCK_GOES_ON   (-1)
/* a block's step (was) when it is not falling: it shakes (0-3) or crumbles (5 on), a frame on
   every second step; shown until it is gone after the last. BLOCK_GOES_ON for a crumbling step
   before gone_at that goes on (to hurt the player) */
static int block_step(Mm3Obj *o, uint8_t was, uint8_t shakes_to, uint8_t gone_at)
{
    o->step++;
    REGS(al = was);                                 /* (as the original leaves it) */
    if (!(was & 1)) return ENDED_TEST(0);
    o->anim += FRAME_SIZE;
    obj_box(o, o->anim);
    if (was < shakes_to) return ENDED(1, 0);
    if (was < gone_at) return BLOCK_GOES_ON;
    o->flags &= ~OBJ_ACTIVE;
    return ENDED_TEST(o->flags);
}

/* the flags as spr_queue leaves them, kept by the original in dx (pushf, pop dx): bit 0 the
   block is on the screen (on: what obj_draw said, the carry it left) */
static uint16_t drawn_flags(int on)
{
#if GAME_LIFT
    (void)on;
    dx = cpu.flags | 0xF002;
    return dx;
#else
    return (uint16_t)on;
#endif
}

/* a block that shakes for a few frames, then falls until it lands on solid ground (thudding if
   it is on the screen) and crumbles away */
static int falling_block_frame(Mm3Obj *o)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        if (!tile_still_there(o)) return ENDED_TEST(o->flags);
        o->flags |= OBJ_ACTIVE;
        o->step = 0;
        o->vx = 0; o->vy = 0;
        o->phys = PHYS_CONVEYORS | PHYS_FRICTION | PHYS_GRAVITY;
        o->damage = 0;
        o->anim = FALLING_BLOCK_FRAMES;
        o->x = o->home_x;
        o->y = o->home_y - 8;
        REGS(ax = o->y);
        obj_box(o, FALLING_BLOCK_FRAMES);
        return ENDED_BY_STEP;
    }
    uint16_t seen = drawn_flags(obj_draw(o, o->anim, 0));
    if (enemies_held()) return ENDED_HELD;
    if (o->step != 4) return block_step(o, o->step, 0x0B, 0x0B);
    move_reach_x(-4, 4);
    Mm3Move m = enemy_move_x(o, 0);
    obj_step_x(o, m.move);
    move_reach_y(-15, 15);
    m = enemy_move_y(o, m.move, 0, -1);
    REGS(dx = seen);
    int stop = m.hit != 0;
    if (!stop) {                                    /* or the tile at its feet is a stopper */
        uint16_t i = enemy_map_index(o->x, o->y);
        uint8_t kind = mm3_map()->kind[map_cell(i)] & 0x0F;
        REGS(ah = kind);                            /* (as the original leaves it) */
        stop = kind != KIND_LOW_CEILING;
    }
    if (stop) {
        o->step++;
        if (seen & 1) {
            enemy_sound(SOUND_THUD);
            sh_sound_at(SOUND_THUD, o->x);
        }
    }
    obj_step_y(o, m.move);
    return ENDED_BY_STEP;
}

#if GAME_LIFT
// @lift 97E9 near plain=falling_block_frame
/* table 799h, type 0: a falling block */
void falling_block_run(void) { ENEMY_RUN(falling_block_frame(obj_at(si))); }
#endif /* GAME_LIFT */

/* a block that drops when the player comes near, bounces once and crumbles */
static int bouncing_block_frame(Mm3Obj *o, uint16_t frames)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        if (!tile_still_there(o)) return ENDED_TEST(o->flags);
        o->flags |= OBJ_ACTIVE;
        o->step = 0;
        o->count = 1;                               /* the first landing bounces */
        o->vy = 0;
        o->phys = PHYS_GRAVITY;
        o->damage = 1;
        o->anim = frames;
        o->y = o->home_y - 8;
        o->x = o->home_x;
        REGS(ax = o->x);
        obj_box(o, frames);
        return ENDED_BY_STEP;
    }
    uint16_t seen = drawn_flags(obj_draw(o, o->anim, 0));
    if (enemies_held()) return ENDED_HELD;
    if (o->step != 4) {
        int ended = block_step(o, o->step, 4, 0x0B);
        if (ended != BLOCK_GOES_ON) return ended;
    } else {
        move_reach_y(-15, 15);
        Mm3Move m = enemy_move_y(o, 0, 0, 1);
        REGS(dx = seen);
        int16_t by = m.speed;                       /* the original moves it by bx: the speed, */
        if (!m.hit) o->count = 0;
        else {
            o->vy = m.speed;
            if (!(o->count & 1)) {                  /* or where it landed */
                by = m.move;
                REGS(bx = (uint16_t)by);
                o->vy = 0;
                o->step++;
                if (seen & 1) {
                    enemy_sound(SOUND_THUD);
                    sh_sound_at(SOUND_THUD, o->x);
                }
            }
        }
        obj_step_y(o, by);
    }
    enemy_touched(o, 0);                            /* it hurts the player on touch */
    return ENDED_BY_STEP;
}

#if GAME_LIFT
// @lift 98E5 near plain=bouncing_block_a_run_frame
/* table 799h, type 1: a dropping block */
void bouncing_block_a_run(void) { ENEMY_RUN(bouncing_block_frame(obj_at(si), BOUNCING_A_FRAMES)); }

// @lift 98EC near plain=bouncing_block_b_run_frame
/* table 799h, type 2: a dropping block */
void bouncing_block_b_run(void) { ENEMY_RUN(bouncing_block_frame(obj_at(si), BOUNCING_B_FRAMES)); }

// @lift 98F3 near plain=bouncing_block_c_run_frame
/* table 799h, type 3: a dropping block */
void bouncing_block_c_run(void) { ENEMY_RUN(bouncing_block_frame(obj_at(si), BOUNCING_C_FRAMES)); }
#endif /* GAME_LIFT */

/* ---- walkers ---- */

/* the solid bits of the map tile at index i (bx = the tile, as the original leaves it) */
static uint8_t solid_of(uint16_t i)
{
    uint8_t t = map_cell(i);
    REGS(bx = t);
    return mm3_map()->solid[t];
}

/* what a walker does on the ground: walk on, jump up a step, or turn (at a wall or an edge) */
enum { LOOK_WALK, LOOK_JUMP, LOOK_TURN, LOOK_WAIT };
#define WALL_SIDES      (TILE_WALL_LEFT | TILE_WALL_RIGHT)

/* look at the ground ahead: the tile in front of its feet, and three further */
static int walker_look(Mm3Obj *o)
{
    uint16_t dir = (uint16_t)ahead(o, 1), w = map_stride;
    REGS(ax = dir);                                 /* (as the original leaves it) */
    uint16_t i = enemy_map_index(o->x, o->bottom) + dir;
    if (solid_of(i) & TILE_FLOOR) {                 /* a wall right in front: a step to jump? */
        i -= w;
        if (solid_of(i) & WALL_SIDES) return LOOK_WALK;
        i += dir;
        if (!(solid_of(i) & WALL_SIDES)) return LOOK_WALK;
        i -= w;
        if (solid_of(i) & WALL_SIDES) return LOOK_WALK;
        i += dir;
        if (solid_of(i) & WALL_SIDES) return LOOK_WALK;
        return LOOK_JUMP;
    }
    i += 3 * dir;
    if (solid_of(i) & TILE_FLOOR) {                 /* a wall further on: jump if it is a step */
        i -= w;
        return solid_of(i) & WALL_SIDES ? LOOK_TURN : LOOK_JUMP;
    }
    i -= 3 * dir;
    i += w;
    return solid_of(i) & TILE_FLOOR ? LOOK_WALK : LOOK_TURN;      /* ground under the next step, or an edge */
}

/* walks along, turns at walls and edges it can't climb, hops up single steps. The shooting one
   also fires along the ground. damage, health: what it is set up with. (The name is shared with
   enemy_walkers.c's walkers, for tools/c_calls.py: see there) */
static int walker_frame(Mm3Obj *o, uint16_t frames, uint8_t damage, uint8_t health)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        if (o->flags & OBJ_PRESENT) {
            o->flags |= OBJ_ACTIVE;
            o->damage = damage;
            o->health = health;
            o->phys = PHYS_GRAVITY;
            o->step = 0; o->count = 0; o->timer = 0;
            o->state = 0; o->vx = 0; o->vy = 0;
            o->anim = frames;
            obj_place_home(o, frames);
            return ENDED_BY_STEP;
        }
    } else {
        if (!enemy_blinks(o)) {
            uint16_t anim = o->anim + 3 * FRAME_SIZE;   /* firing */
            if (o->count == 0) {
                anim -= FRAME_SIZE;                     /* in the air */
                if (!(o->state & STATE_ENEMY_AIR)) {    /* walking: three frames */
                    o->step++;
                    anim -= FRAME_SIZE;
                    if (!(o->step & 2)) {
                        anim -= FRAME_SIZE;
                        if (o->step & 4) anim += 2 * FRAME_SIZE;
                    }
                }
            }
            obj_draw(o, anim, 0);
        }
        if (!enemies_held()) {
            int look = LOOK_WALK;                       /* in the air it moves on */
            if (o->count) {                             /* firing: it waits */
                o->count--;
                look = LOOK_WAIT;
            } else if (!(o->state & STATE_ENEMY_AIR))
                look = walker_look(o);
            if (look == LOOK_JUMP) {
                o->state |= STATE_ENEMY_AIR;
                o->vy = -15;
            } else if (look == LOOK_TURN) {
                o->facing = ~o->facing;
            } else if (look == LOOK_WALK) {
                move_reach_x(-6, 6);
                Mm3Move m = enemy_move_x(o, ahead(o, 4));
                obj_step_x(o, m.move);
                if (m.hit) o->facing = ~o->facing;
                move_reach_y(-15, 15);
                m = enemy_move_y(o, m.move, 0, 2);
                obj_step_y(o, m.move);
                if (m.hit) o->state = 0;                /* landed */
            }
            uint8_t hits = enemy_touched(o, TOUCH_SHOOTABLE);
            if (hits) {
                obj_face_player(o);
                uint16_t table = o->anim == SHOOTING_WALKER_FRAMES ? SHOOTING_WALKER_DAMAGE
                               : o->anim == WALKER_B_FRAMES ? WALKER_B_DAMAGE : WALKER_A_DAMAGE;
                if (enemy_damage(o, table, hits)) return ENDED_BY_STEP;
            }
        }
    }
    /* the shooting one fires along the ground when the player is level with it */
    if (o->anim != SHOOTING_WALKER_FRAMES) return ENDED_CMP(o->anim, SHOOTING_WALKER_FRAMES);
    if (o->state & STATE_ENEMY_AIR) return ENDED_TEST(1);
    if (shot_ahead_near_charged(o, SLOT(1), 8, 0, SHOT_ANIM(4))) o->count = 10;
    return ENDED_BY_STEP;
}

/* the walkers' routines: al = the damage and bl = the health they are set up with, as the
   original has them (they stay there until something else is called) */
static int walker_run(Mm3Obj *o, uint16_t frames, uint8_t damage, uint8_t health)
{
    REGS(al = damage; bl = health);
    return walker_frame(o, frames, damage, health);
}

#if GAME_LIFT
// @lift 99DA near plain=shooting_walker_run_frame
/* object type 16: a walker that fires along the ground when the player is level with it */
void shooting_walker_run(void) { ENEMY_RUN(walker_run(obj_at(si), SHOOTING_WALKER_FRAMES, 8, 10)); }

// @lift 99E5 near plain=walker_b_run_frame
/* object type 4: a walker */
void walker_b_run(void) { ENEMY_RUN(walker_run(obj_at(si), WALKER_B_FRAMES, 6, 3)); }

// @lift 99F0 near plain=walker_a_run_frame
/* object type 1: a walker (the code at 9B11 is the inside of this one, not a routine) */
void walker_a_run(void) { ENEMY_RUN(walker_run(obj_at(si), WALKER_A_FRAMES, 6, 5)); }
#endif /* GAME_LIFT */

/* sits still until the player enters its area, then leaps at him; leaps again while falling if
   he is above it. Only hurt in the air */
static int ambusher_frame(Mm3Obj *o)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        o->flags |= OBJ_ACTIVE;
        o->anim = AMBUSHER_FRAMES;
        o->damage = 2;
        o->health = 10;
        o->step = 0;
        o->vx = 0; o->vy = 0;
        o->phys = PHYS_FRICTION | PHYS_GRAVITY;
        o->state = 0;
        o->count = 0; o->timer = 0;
        obj_place_home(o, AMBUSHER_FRAMES);
        return ENDED_BY_STEP;
    }
    if (!enemy_blinks(o)) {
        uint16_t anim = o->anim;
        if (o->state & STATE_ENEMY_AIR) {           /* rising, then falling */
            anim += FRAME_SIZE;
            if (o->vy <= 0) anim += FRAME_SIZE;
        }
        obj_draw(o, anim, 0x80);
    }
    if (enemies_held()) return ENDED_HELD;
    const Mm3Obj *p = player_obj();
    int16_t across = 0, leap = 0;
    if (p->x > o->area_left && p->x < o->area_right && p->y > o->area_top && p->y < o->area_bottom
        && (!(o->state & STATE_ENEMY_AIR) || (p->y < o->top && o->vy >= 3))) {
        o->state = STATE_ENEMY_AIR;
        leap = -9;
        across = 4;
        o->facing = 0;
        if (p->x < o->x) { across = -4; o->facing = 0xFF; }
    }
    move_reach_x(-4, 4);
    Mm3Move m = enemy_move_x(o, across);
    obj_step_x(o, m.move);
    move_reach_y(-9, 3);
    m = enemy_move_y(o, m.move, leap, 1);
    obj_step_y(o, m.move);
    uint8_t hits = enemy_touched(o, TOUCH_SHOOTABLE);
    if (!hits || !(o->state & STATE_ENEMY_AIR)) return ENDED_TEST(0);
    obj_face_player(o);
    enemy_damage(o, AMBUSHER_DAMAGE, hits);
    return ENDED_BY_STEP;
}

#if GAME_LIFT
// @lift 9C12 near plain=ambusher_frame
/* object type 0: an ambusher */
void ambusher_run(void) { ENEMY_RUN(ambusher_frame(obj_at(si))); }
#endif /* GAME_LIFT */

#if !GAME_LIFT
/* the client's handlers, by the routine's address (platform_contact.c runs them) */
static int spread_shooter_run_frame(Mm3Obj *o) { return shooter_frame(o, SPREAD_SHOOTER_FRAMES); }
static int shooter_run_frame(Mm3Obj *o) { return shooter_frame(o, SHOOTER_FRAMES); }
static int thrower_run_frame(Mm3Obj *o) { return thrower_frame(o, THROWER_FRAMES); }
static int turning_thrower_run_frame(Mm3Obj *o) { return thrower_frame(o, TURNING_THROWER_FRAMES); }
static int bouncing_block_a_run_frame(Mm3Obj *o) { return bouncing_block_frame(o, BOUNCING_A_FRAMES); }
static int bouncing_block_b_run_frame(Mm3Obj *o) { return bouncing_block_frame(o, BOUNCING_B_FRAMES); }
static int bouncing_block_c_run_frame(Mm3Obj *o) { return bouncing_block_frame(o, BOUNCING_C_FRAMES); }
static int shooting_walker_run_frame(Mm3Obj *o) { return walker_run(o, SHOOTING_WALKER_FRAMES, 8, 10); }
static int walker_b_run_frame(Mm3Obj *o) { return walker_run(o, WALKER_B_FRAMES, 6, 3); }
static int walker_a_run_frame(Mm3Obj *o) { return walker_run(o, WALKER_A_FRAMES, 6, 5); }
const Mm3Handler mm3_enemies_handlers[] = {
    { 0x8339, spread_shooter_run_frame },
    { 0x8340, shooter_run_frame },
    { 0x844C, launcher_frame },
    { 0x84B7, aiming_turret_frame },
    { 0x8565, thrower_run_frame },
    { 0x856C, turning_thrower_run_frame },
    { 0x951F, lift_frame },
    { 0x97E9, falling_block_frame },
    { 0x98E5, bouncing_block_a_run_frame },
    { 0x98EC, bouncing_block_b_run_frame },
    { 0x98F3, bouncing_block_c_run_frame },
    { 0x99DA, shooting_walker_run_frame },
    { 0x99E5, walker_b_run_frame },
    { 0x99F0, walker_a_run_frame },
    { 0x9C12, ambusher_frame },
    { 0, 0 },
};
#endif
