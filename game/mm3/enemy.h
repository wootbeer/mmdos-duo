/* enemy.h - Mega Man 3: what the enemies, the bosses, the boss doors and the enemies' shots share
 * (enemies.c, enemy_walkers.c, robot_masters.c, boss_door.c, enemy_shots.c).
 *
 * Plain C (docs/CONVERTING.md). An enemy is an object handler: the object loop runs it through
 * call_asm with si = the object, so each handler's wrapper is checked and leaves every register
 * as the original. The original keeps cx and di and leaves the others as the routines it called
 * last left them, so the handlers' plain functions make their calls through the steps below:
 * each one does what the original's call did and also leaves the registers and flags that call
 * leaves (and the registers the original set for it), because any of them can reach the return.
 * A step's name says how the original called the routine: through call_asm (CHARGED here, the
 * routine charges its own time) or as C (a direct call, which the time table counts). The
 * wrappers then save cx and di and set the flags of the handler's own last test. */
#ifndef MM3_ENEMY_H
#define MM3_ENEMY_H
#include "player.h"

/* ---- the stage ---- */
#define ENEMIES_HELD    (STATUS_AUTO | STATUS_DYING)    /* in player_status: nothing moves */
static inline int enemies_held(void) { return (player_status & ENEMIES_HELD) != 0; }
#define boss_obj()      stage_obj(0)    /* the boss, in slot 0; its shots in the slots after it */
#define RAND_NEXT       0x5F0A          /* register code: ax = the next random number */
#define STATE_ENEMY_AIR STATE_FALL      /* Mm3Obj.state of an enemy: jumping or falling */
#define view_x          V16(0x5950)     /* the left of the view, in map pixels */
#define door_state      V8(0x53BB)      /* DOOR_*: the boss room */
#define DOOR_BOSS_BEATEN 0x20
#define DOOR_WAY_OUT    0x80            /* the exit door may open */
#define boss_bar_skip   V16(0x4E0F)
#define STATUS_DOOR     (STATUS_AUTO | STATUS_CAMERA_HELD)  /* player_status: walked through a door */

/* the tile at map index i, as the original reads it (es:400h+i, wrapping at 64K) */
static inline uint8_t map_cell(uint16_t i) { return M8(map_seg(), (uint16_t)(offsetof(Mm3Map, cell) + i)); }

/* ---- an object ---- */
static inline int faces_left(const Mm3Obj *o) { return (o->facing & 0x80) != 0; }
/* a speed v the way the object faces */
static inline int16_t ahead(const Mm3Obj *o, int16_t v) { return faces_left(o) ? (int16_t)-v : v; }
/* the object at slot bytes after o (its shots follow it in the object list) */
static inline Mm3Obj *obj_after(const Mm3Obj *o, uint16_t slot) { return obj_at((uint16_t)(obj_off(o) + slot)); }
/* move the object and its box by d across / down (flags of the original's last add, to the
   right / bottom edge) */
static inline void obj_step_x(Mm3Obj *o, int16_t d)
{
    o->left += d; o->x += d;
    REGS(flags_add16(o->right, (uint16_t)d)); o->right += d;
}
static inline void obj_step_y(Mm3Obj *o, int16_t d)
{
    o->top += d; o->y += d;
    REGS(flags_add16(o->bottom, (uint16_t)d)); o->bottom += d;
}
/* after a hit it blinks (timer counts down): 1 on the frames it is not drawn */
static inline int enemy_blinks(Mm3Obj *o)
{
    if (o->timer == 0) return 0;
    return --o->timer & 1;
}

/* how a handler's frame ended, for the flags its wrapper leaves: as its last step left them
   (ENDED_BY_STEP), or as its own last test leaves them */
#define ENDED_BY_STEP   0
#define ENDED(cf, zf)   (0x10 | ((cf) ? 2 : 0) | ((zf) ? 1 : 0))
#define ENDED_TEST(v)   ENDED(0, (v) == 0)                  /* and, or, test */
#define ENDED_CMP(a, b) ENDED((a) < (b), (a) == (b))        /* cmp, sub (unsigned) */
#define ENDED_HELD      ENDED(0, 0)     /* the test of player_status that found enemies held */
#if GAME_LIFT
static inline void enemy_end(int ended)
{
    if (ended & 0x10) { set_cf(ended & 2); set_zf(ended & 1); }
}

/* a handler's routine: si = the object; cx and di kept, the flags of how it ended */
#define ENEMY_RUN(frame) do { uint16_t sdi_ = di, scx_ = cx; enemy_end(frame); cx = scx_; di = sdi_; } while (0)
#endif

/* an enemy's shots: in the slots after it (SLOT(1) the next), their frames after its own */
#define SLOT(n)         ((n) * OBJ_SIZE)
#define SHOT_ANIM(n)    ((n) * FRAME_SIZE)
#define SHOT_FLAGS      (OBJ_ACTIVE | OBJ_PRESENT)     /* a shot in flight */

/* ---- the steps: the original's calls, leaving its registers (see above) ---- */
/* queue the object's sprite with frame anim (spr_queue as C: draw_charged is obj_draw, player.h):
   how it went (the rig leaves spr_queue's registers too) */
#if GAME_LIFT
void spr_queue_leave(ShQueued q, uint8_t mode);     /* sprite_list.c */
#endif
static inline ShQueued obj_queue_direct(Mm3Obj *o, uint16_t anim, uint8_t mode)
{
    ShQueued q = sprite_queue(obj_off(o), anim, mode);
    REGS(si = obj_off(o); di = anim; al = mode; spr_queue_leave(q, mode));
    return q;
}
/* the same: 1 if it was queued (spr_queue's carry) */
static inline int obj_draw_direct(Mm3Obj *o, uint16_t anim, uint8_t mode)
{
    return obj_queue_direct(o, anim, mode).got == SQ_QUEUED;
}
/* what spr_queue leaves in cx (which the original can read later) */
static inline uint16_t queued_cx(const ShQueued *q)
{
    return q->got == SQ_LEFT ? (uint16_t)(q->left + q->width) : q->left;
}
/* the box from frame anim (obj_set_box as C / through call_asm); its flags */
static inline void obj_box(Mm3Obj *o, uint16_t anim)
{
    obj_box_from_frame(o, anim);
    REGS(obj_box_flags(o, anim));
}
static inline void obj_box_charged(Mm3Obj *o, uint16_t anim)
{
    CHARGED(obj_set_box, obj_box_from_frame(o, anim));
    REGS(obj_box_flags(o, anim));
}
/* stand the object where the stage placed it (feet on home_y) with frame anim: ax = its y */
static inline void obj_place_home(Mm3Obj *o, uint16_t anim)
{
    o->x = o->home_x;
    o->y = o->home_y - frame_at(anim)->bottom;
    REGS(ax = o->y);
    obj_box(o, anim);
}
/* face the player: ax = its x */
static inline void obj_face_player(Mm3Obj *o)
{
    o->facing = o->x >= player_obj()->x ? 0xFF : 0;
    REGS(ax = o->x);
}
/* the limits of the moves below (move_x, move_y take a move to them) */
static inline void move_reach_x(int16_t lo, int16_t hi) { move_dx_min = lo; move_dx_max = hi; }
static inline void move_reach_y(int16_t lo, int16_t hi) { move_dy_min = lo; move_dy_max = hi; }
/* move_x and move_y through call_asm (the object is not moved: obj_step_x / obj_step_y) */
static inline Mm3Move enemy_move_x(Mm3Obj *o, int16_t step)
{
    Mm3Move m;
    CHARGED(move_x, m = VIA_REGS(obj_move_x_regs, obj_move_x)(o, step));
    return m;
}
static inline Mm3Move enemy_move_y(Mm3Obj *o, int16_t across, int16_t step, int8_t pull)
{
    Mm3Move m;
    CHARGED(move_y, m = VIA_REGS(obj_move_y_regs, obj_move_y)(o, across, step, pull));
    return m;
}
/* the player and his shots against the enemy (enemy_touch through call_asm): the hits it took */
static inline uint8_t enemy_touched(Mm3Obj *o, uint8_t type)
{
    uint8_t n;
    REGS(ah = type);                    /* (in ah, as the original has it: it can stay there) */
    CHARGED(enemy_touch, n = VIA_REGS(touch_player_regs, touch_player)(o, type));
    return n;
}
#define TOUCH_SHOOTABLE 0x80            /* enemy_touch's type: the player's shots hit it */
/* it takes the hits (obj_take_damage as C): 1 if destroyed */
static inline int enemy_damage(Mm3Obj *o, uint16_t table, uint8_t hits)
{
    return VIA_REGS(obj_hit_regs, obj_hit)(o, table, hits);
}
/* the same through call_asm */
static inline int enemy_damage_charged(Mm3Obj *o, uint16_t table, uint8_t hits)
{
    int r;
    CHARGED(obj_take_damage, r = VIA_REGS(obj_hit_regs, obj_hit)(o, table, hits));
    return r;
}
/* a sound (sound_play through call_asm) */
static inline void enemy_sound(uint16_t n)
{
    CHARGED(sound_play, sound_start(n));
    REGS(sound_regs(n); set_cf(0); set_zf(!sound_on));
}
#define SOUND_THUD      0x0B            /* a falling block lands */
#define SOUND_BOSS_SHOT 0x0A
/* the map index at (x, y) (map_tile_at through call_asm): di = it, bx = its tile */
static inline uint16_t enemy_map_index(uint16_t x, uint16_t y)
{
    uint16_t i;
    CHARGED(map_tile_at, i = map_index_at(x, y));
    REGS(di = i; bx = mm3_map()->cell[i]; set_cf(0); set_zf(1));
    return i;
}
/* the next random number (register code) */
static inline uint16_t enemy_random(void)
{
#if GAME_LIFT
    call_asm(RAND_NEXT);
    return ax;
#else
    uint16_t r;
    CHARGED(rand_next, r = sys_rand_step());
    return r;
#endif
}

/* ---- enemy_shots.c: the spawners, plain, and as the enemies call them (leaving the
   registers: bx = the slot, cx and dx the speeds, di the frame, ax as the routine leaves it) ---- */
int shot_put(Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames);
int shot_put_if_free(Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames);
int shot_ahead(Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames);
int shot_put_flashing(Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames);
int shot_put_flashing_if_free(Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames);
int shot_ahead_near(Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames);
void shot_drop(Mm3Obj *o, Mm3Obj *s, uint16_t x, uint16_t y, uint16_t anim);
int mine_launch(Mm3Obj *o, Mm3Obj *s, uint8_t flags, uint16_t frames);
int homing_launch(Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames);
int ricochet_launch(Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames);
int bouncer_launch(Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames);
int bouncer_launch_if_free(Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames);
void lob_launch(Mm3Obj *o, Mm3Obj *s, int16_t across, int16_t vx, uint8_t facing, uint16_t frames);
/* the spawners, called as the original's C called them (direct) */
int shot_ahead_direct(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames);
int shot_ahead_near_direct(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames);
int mine_launch_direct(Mm3Obj *o, uint16_t slot, uint8_t flags, uint16_t frames);
int homing_launch_direct(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames);
/* through call_asm */
int shot_ahead_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames);
int shot_put_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames);
int shot_put_if_free_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames);
int shot_ahead_near_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames);
int shot_put_flashing_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames);
int shot_put_flashing_if_free_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames);
void shot_drop_charged(Mm3Obj *o, uint16_t slot, uint16_t x, uint16_t y, uint16_t anim);
int mine_launch_charged(Mm3Obj *o, uint16_t slot, uint8_t flags, uint16_t frames);
int ricochet_launch_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames);
int bouncer_launch_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames);
int bouncer_launch_if_free_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames);
void lob_launch_charged(Mm3Obj *o, uint16_t slot, int16_t across, int16_t vx, uint8_t facing, uint16_t frames);
#endif
