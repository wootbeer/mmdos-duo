/* enemy_shots.c - Mega Man 3: what the robots fire (A7BB-ADA7).
 *
 * Plain C (see enemy.h). The spawners put a shot in a slot s after the shooter o (its own
 * followers in the object list) with frames + the shooter's frames and speeds vx, vy (except
 * where said); 1 if the shot went out, 0 if the slot was busy or the player was not where the
 * shooter looks. The enemies call them as the original did, through the forms further down that
 * leave the registers (only those calls reach them: the spawners' wrappers are not run). The
 * movers are the shots' object handlers, run by the object loop (their wrappers are checked). */
#include "enemy.h"

/* the shots' handlers */
#define SHOT_STRAIGHT   0xAA85
#define SHOT_MINE       0xAB0D
#define SHOT_HOMING     0xAB95
#define SHOT_RICOCHET   0xAC35
#define SHOT_BOUNCER    0xACC7
#define SHOT_LOB        0xAD36
#define SHOT_LIFE       0x14            /* frames a freed slot waits (count) */

/* ---- the spawners ---- */

static int slot_busy(const Mm3Obj *s) { return (s->flags & SHOT_FLAGS) != 0; }

/* is the player on the side the shooter faces? */
static int player_ahead(const Mm3Obj *o)
{
    return !(((uint16_t)(player_obj()->x - o->x) >> 8 ^ o->facing) & 0x80);
}

/* within 18h pixels of the shooter's height? */
static int player_level_near(const Mm3Obj *o)
{
    uint16_t y = player_obj()->y;
    return (uint16_t)(o->top - 0x18) < y && (uint16_t)(o->bottom + 0x18) > y;
}

/* a shot of handler h at the shooter, with frames + its frames */
static void shot_common(const Mm3Obj *o, Mm3Obj *s, uint16_t h, uint8_t flags, uint8_t phys, uint8_t damage, uint16_t frames)
{
    s->handler = h;
    s->flags |= flags;
    s->phys = phys;
    s->damage = damage;
    s->anim = frames + o->anim;
    s->x = o->x;
    s->y = o->y;
}

/* the shot's box (obj_set_box through call_asm) */
static void shot_box(Mm3Obj *s)
{
    CHARGED(obj_set_box, obj_box_from_frame(s, s->anim));
}

/* a straight shot (facing: the high byte of vx) */
static void straight_shot(const Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames, uint8_t flags)
{
    s->count = SHOT_LIFE;
    s->facing = (uint8_t)((uint16_t)vx >> 8);
    s->vx = vx;
    s->vy = vy;
    shot_common(o, s, SHOT_STRAIGHT, flags, 0, 2, frames);
    shot_box(s);
}

/* a straight shot */
int shot_put(Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames)
{
    straight_shot(o, s, vx, vy, frames, SHOT_FLAGS);
    return 1;
}

/* the same if the slot is free */
int shot_put_if_free(Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames)
{
    return !slot_busy(s) && shot_put(o, s, vx, vy, frames);
}

/* a straight shot ahead (vx the way it faces) if the player is in front and overlaps the
   shooter's height */
int shot_ahead(Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames)
{
    const Mm3Obj *p = player_obj();
    if (slot_busy(s) || !player_ahead(o) || o->top >= p->bottom || o->bottom <= p->top) return 0;
    return shot_put(o, s, ahead(o, vx), vy, frames);
}

/* a straight shot of two frames (OBJ_FLASHING) */
int shot_put_flashing(Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames)
{
    straight_shot(o, s, vx, vy, frames, SHOT_FLAGS | OBJ_FLASHING);
    return 1;
}

int shot_put_flashing_if_free(Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames)
{
    return !slot_busy(s) && shot_put_flashing(o, s, vx, vy, frames);
}

/* a flashing shot ahead if the player is in front and within 18h of the shooter's height */
int shot_ahead_near(Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames)
{
    if (slot_busy(s) || !player_ahead(o) || !player_level_near(o)) return 0;
    return shot_put_flashing(o, s, ahead(o, vx), vy, frames);
}

/* a falling flashing shot (vy 10) at (x, y) with frame anim (not relative to the shooter's) */
void shot_drop(Mm3Obj *o, Mm3Obj *s, uint16_t x, uint16_t y, uint16_t anim)
{
    (void)o;
    s->handler = SHOT_STRAIGHT;
    s->flags |= SHOT_FLAGS | OBJ_FLASHING;
    s->phys = 0;
    s->facing = 0;
    s->damage = 4;
    s->count = SHOT_LIFE;
    s->anim = anim;
    s->x = x;
    s->y = y;
    s->vx = 0;
    s->vy = 10;
    shot_box(s);
}

/* a hovering mine (its flags as given, lives 50 frames) if the player is in front and within
   18h of the shooter's height */
int mine_launch(Mm3Obj *o, Mm3Obj *s, uint8_t flags, uint16_t frames)
{
    if (slot_busy(s) || !player_ahead(o) || !player_level_near(o)) return 0;
    s->handler = SHOT_MINE;
    s->flags = flags;
    s->phys = PHYS_FRICTION;
    s->vx = 0;
    s->damage = 2;
    s->timer = 0x32;
    s->count = SHOT_LIFE;
    s->facing = 0;
    s->anim = frames + o->anim;
    s->x = o->x;
    s->y = o->y;
    shot_box(s);
    return 1;
}

/* a homing shot (60 frames; it remembers where it started, in area_left and area_top) if the
   player is inside the shooter's area */
int homing_launch(Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames)
{
    const Mm3Obj *p = player_obj();
    if (slot_busy(s) || o->area_left > p->x || o->area_right < p->x || o->area_top > p->y || o->area_bottom < p->y)
        return 0;
    s->timer = 0x3C;
    s->count = SHOT_LIFE;
    s->area_left = o->x;
    s->area_top = o->y;
    s->facing = (uint8_t)((uint16_t)vx >> 8);
    s->vx = vx;
    s->vy = vy;
    shot_common(o, s, SHOT_HOMING, SHOT_FLAGS, PHYS_FRICTION | PHYS_GRAVITY, 2, frames);
    shot_box(s);
    return 1;
}

/* a ricochet towards the player (it bounces three times), if the slot is free */
int ricochet_launch(Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames)
{
    if (slot_busy(s)) return 0;
    const Mm3Obj *p = player_obj();
    s->step = 0x1E;
    s->count = 3;
    s->vx = o->x >= p->x ? (int16_t)-vx : vx;
    s->vy = o->y >= p->y ? (int16_t)-vy : vy;
    shot_common(o, s, SHOT_RICOCHET, SHOT_FLAGS, 0, 2, frames);
    shot_box(s);
    return 1;
}

/* a falling shot ahead (vx the way it faces) */
int bouncer_launch(Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames)
{
    vx = ahead(o, vx);
    s->step = 0x1E;
    s->count = 3;
    s->state = 0;
    s->facing = (uint8_t)((uint16_t)vx >> 8);
    s->vx = vx;
    s->vy = vy;
    shot_common(o, s, SHOT_BOUNCER, SHOT_FLAGS, PHYS_GRAVITY, 2, frames);
    shot_box(s);
    return 1;
}

int bouncer_launch_if_free(Mm3Obj *o, Mm3Obj *s, int16_t vx, int16_t vy, uint16_t frames)
{
    return !slot_busy(s) && bouncer_launch(o, s, vx, vy, frames);
}

/* lob a shot (60 frames, vy -15) from across pixels across the shooter's home, 8 above it,
   at vx, facing as given; it flies through walls */
void lob_launch(Mm3Obj *o, Mm3Obj *s, int16_t across, int16_t vx, uint8_t facing, uint16_t frames)
{
    s->handler = SHOT_LOB;
    s->flags |= SHOT_FLAGS;
    s->phys = PHYS_GRAVITY;
    s->damage = 4;
    s->count = 0x3C;
    s->state = 0;
    s->anim = frames + o->anim;
    s->x = o->home_x + across;
    s->y = o->home_y - 8;
    s->facing = facing;
    s->vx = vx;
    s->vy = -15;
    shot_box(s);
}

#if GAME_LIFT
/* ---- the spawners as routines: the registers they leave ----
   In: si = the shooter, bx = the slot (bytes after it), cx = vx, dx = vy, di = frames.
   They leave bx, the speeds in cx and dx (turned round as they turned them), di = the shot's
   frame, ax = the shooter's y, cf set and zf clear (from the box: the shooter's offset is not
   0) if the shot went out; if not, cf and zf clear, or the flags of the test that failed, and ax
   as that test leaves it. */

static void spawn_in(uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{
    bx = slot; cx = (uint16_t)vx; dx = (uint16_t)vy; di = frames;
}
/* the shot went out */
static int spawned(const Mm3Obj *o, int16_t vx, int16_t vy, uint16_t frames)
{
    cx = (uint16_t)vx; dx = (uint16_t)vy;
    di = frames + o->anim;
    ax = o->y;
    set_cf(1); set_zf(0);
    return 1;
}
/* it did not: cf clear, zf of the last test */
static int not_spawned(int zf)
{
    set_cf(0); set_zf(zf);
    return 0;
}
/* the player-ahead test as the original works it out in ax: 1 if ahead */
static int ahead_test(const Mm3Obj *o)
{
    ax = (uint16_t)(player_obj()->x - o->x);
    ah ^= o->facing;
    not_spawned(ah == 0);
    return !(ah & 0x80);
}
/* the height test of shot_ahead_near and mine_launch: 1 if near */
static int near_test(const Mm3Obj *o)
{
    uint16_t y = player_obj()->y;
    ax = o->top - 0x18;
    if (ax >= y) return not_spawned(ax == y);
    ax = o->bottom + 0x18;
    if (ax <= y) return not_spawned(ax == y);
    return 1;
}

static int shot_ahead_r(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{
    Mm3Obj *s = obj_after(o, slot), *p = player_obj();
    spawn_in(slot, vx, vy, frames);
    if (slot_busy(s)) return not_spawned(0);
    if (!ahead_test(o)) return 0;
    ax = o->top;
    if (ax >= p->bottom) return not_spawned(ax == p->bottom);
    ax = o->bottom;
    if (ax <= p->top) return not_spawned(ax == p->top);
    shot_ahead(o, s, vx, vy, frames);
    return spawned(o, ahead(o, vx), vy, frames);
}

static int shot_ahead_near_r(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{
    Mm3Obj *s = obj_after(o, slot);
    spawn_in(slot, vx, vy, frames);
    if (slot_busy(s)) return not_spawned(0);
    if (!ahead_test(o) || !near_test(o)) return 0;
    shot_ahead_near(o, s, vx, vy, frames);
    return spawned(o, ahead(o, vx), vy, frames);
}

static int shot_put_r(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{
    spawn_in(slot, vx, vy, frames);
    shot_put(o, obj_after(o, slot), vx, vy, frames);
    return spawned(o, vx, vy, frames);
}

static int shot_put_if_free_r(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{
    spawn_in(slot, vx, vy, frames);
    if (!shot_put_if_free(o, obj_after(o, slot), vx, vy, frames)) return not_spawned(0);
    return spawned(o, vx, vy, frames);
}

static int shot_put_flashing_r(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{
    spawn_in(slot, vx, vy, frames);
    shot_put_flashing(o, obj_after(o, slot), vx, vy, frames);
    return spawned(o, vx, vy, frames);
}

static int shot_put_flashing_if_free_r(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{
    spawn_in(slot, vx, vy, frames);
    if (!shot_put_flashing_if_free(o, obj_after(o, slot), vx, vy, frames)) return not_spawned(0);
    return spawned(o, vx, vy, frames);
}

/* the flags of the original's si + bx and back, around the box: no result in cf */
static void box_add_flags(const Mm3Obj *o, uint16_t slot)
{
    uint16_t at = obj_off(o);
    set_cf((uint32_t)at + slot > 0xFFFF);
    set_zf(at == 0);
}

/* cx = x, dx = y, di = the frame; ax kept */
static void shot_drop_r(Mm3Obj *o, uint16_t slot, uint16_t x, uint16_t y, uint16_t anim)
{
    bx = slot; cx = x; dx = y; di = anim;
    shot_drop(o, obj_after(o, slot), x, y, anim);
    box_add_flags(o, slot);
}

/* cl = the flags (ch, dx kept) */
static int mine_launch_r(Mm3Obj *o, uint16_t slot, uint8_t flags, uint16_t frames)
{
    Mm3Obj *s = obj_after(o, slot);
    bx = slot; cl = flags; di = frames;
    if (slot_busy(s)) return not_spawned(0);
    if (!ahead_test(o) || !near_test(o)) return 0;
    mine_launch(o, s, flags, frames);
    di = frames + o->anim;
    ax = o->y;
    set_cf(1); set_zf(0);
    return 1;
}

static int homing_launch_r(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{
    Mm3Obj *s = obj_after(o, slot), *p = player_obj();
    spawn_in(slot, vx, vy, frames);
    if (slot_busy(s)) return not_spawned(0);
    ax = o->area_left;
    if (ax > p->x) return not_spawned(0);
    ax = o->area_right;
    if (ax < p->x) return not_spawned(0);
    ax = o->area_top;
    if (ax > p->y) return not_spawned(0);
    ax = o->area_bottom;
    if (ax < p->y) return not_spawned(0);
    homing_launch(o, s, vx, vy, frames);
    return spawned(o, vx, vy, frames);
}

static int ricochet_launch_r(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{
    Mm3Obj *s = obj_after(o, slot);
    spawn_in(slot, vx, vy, frames);
    if (!ricochet_launch(o, s, vx, vy, frames)) return not_spawned(0);
    return spawned(o, s->vx, s->vy, frames);
}

static int bouncer_launch_r(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{
    spawn_in(slot, vx, vy, frames);
    bouncer_launch(o, obj_after(o, slot), vx, vy, frames);
    return spawned(o, ahead(o, vx), vy, frames);
}

static int bouncer_launch_if_free_r(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{
    spawn_in(slot, vx, vy, frames);
    if (!bouncer_launch_if_free(o, obj_after(o, slot), vx, vy, frames)) return not_spawned(0);
    return spawned(o, ahead(o, vx), vy, frames);
}

/* cx = across + the home x, dx = vx, ax = the shot's y */
static void lob_launch_r(Mm3Obj *o, uint16_t slot, int16_t across, int16_t vx, uint8_t facing, uint16_t frames)
{
    Mm3Obj *s = obj_after(o, slot);
    bx = slot;
    lob_launch(o, s, across, vx, facing, frames);
    cx = s->x; dx = (uint16_t)vx;
    di = s->anim; ax = s->y;
    box_add_flags(o, slot);
}


// @lift A7EE near plain=shot_put
/* si = the shooter; bx, cx, dx, di as above */
void shot_place(void) { shot_put_r(obj_at(si), bx, cx, dx, di); }

// @lift A7E8 near plain=shot_put_if_free
void shot_place_if_free(void) { shot_put_if_free_r(obj_at(si), bx, cx, dx, di); }

// @lift A7BB near plain=shot_ahead
void shot_fire_ahead(void) { shot_ahead_r(obj_at(si), bx, cx, dx, di); }

// @lift A861 near plain=shot_put_flashing
void shot_place_flashing(void) { shot_put_flashing_r(obj_at(si), bx, cx, dx, di); }

// @lift A85B near plain=shot_put_flashing_if_free
void shot_place_flashing_if_free(void) { shot_put_flashing_if_free_r(obj_at(si), bx, cx, dx, di); }

// @lift A828 near plain=shot_ahead_near
void shot_fire_ahead_near(void) { shot_ahead_near_r(obj_at(si), bx, cx, dx, di); }

// @lift A89B near plain=shot_drop
/* cx, dx = where, di = the frame */
void shot_drop_at(void) { shot_drop_r(obj_at(si), bx, cx, dx, di); }

// @lift A8CE near plain=mine_launch
/* cl = the mine's flags */
void shot_hover_launch(void) { mine_launch_r(obj_at(si), bx, cl, di); }

// @lift A934 near plain=homing_launch
void shot_spread(void) { homing_launch_r(obj_at(si), bx, cx, dx, di); }

// @lift A9A2 near plain=ricochet_launch
void shot_aimed(void) { ricochet_launch_r(obj_at(si), bx, cx, dx, di); }

// @lift A9F9 near plain=bouncer_launch
void shot_bouncer(void) { bouncer_launch_r(obj_at(si), bx, cx, dx, di); }

// @lift A9F3 near plain=bouncer_launch_if_free
void shot_bouncer_if_free(void) { bouncer_launch_if_free_r(obj_at(si), bx, cx, dx, di); }

// @lift AA44 near plain=lob_launch
/* cx = across, dx = vx, dh = its facing */
void shot_lob(void) { lob_launch_r(obj_at(si), bx, cx, dx, dh, di); }
#endif /* GAME_LIFT */

/* as the original's C called them (direct calls) */
#if GAME_LIFT
int shot_ahead_direct(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ return shot_ahead_r(o, slot, vx, vy, frames); }
int shot_ahead_near_direct(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ return shot_ahead_near_r(o, slot, vx, vy, frames); }
int mine_launch_direct(Mm3Obj *o, uint16_t slot, uint8_t flags, uint16_t frames)
{ return mine_launch_r(o, slot, flags, frames); }
int homing_launch_direct(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ return homing_launch_r(o, slot, vx, vy, frames); }
#else
int shot_ahead_direct(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ return shot_ahead(o, obj_after(o, slot), vx, vy, frames); }
int shot_ahead_near_direct(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ return shot_ahead_near(o, obj_after(o, slot), vx, vy, frames); }
int mine_launch_direct(Mm3Obj *o, uint16_t slot, uint8_t flags, uint16_t frames)
{ return mine_launch(o, obj_after(o, slot), flags, frames); }
int homing_launch_direct(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ return homing_launch(o, obj_after(o, slot), vx, vy, frames); }
#endif

/* through call_asm */
#if GAME_LIFT
int shot_ahead_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ int r; CHARGED(shot_fire_ahead, r = shot_ahead_r(o, slot, vx, vy, frames)); return r; }
int shot_put_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ int r; CHARGED(shot_place, r = shot_put_r(o, slot, vx, vy, frames)); return r; }
int shot_put_if_free_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ int r; CHARGED(shot_place_if_free, r = shot_put_if_free_r(o, slot, vx, vy, frames)); return r; }
int shot_ahead_near_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ int r; CHARGED(shot_fire_ahead_near, r = shot_ahead_near_r(o, slot, vx, vy, frames)); return r; }
int shot_put_flashing_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ int r; CHARGED(shot_place_flashing, r = shot_put_flashing_r(o, slot, vx, vy, frames)); return r; }
int shot_put_flashing_if_free_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ int r; CHARGED(shot_place_flashing_if_free, r = shot_put_flashing_if_free_r(o, slot, vx, vy, frames)); return r; }
void shot_drop_charged(Mm3Obj *o, uint16_t slot, uint16_t x, uint16_t y, uint16_t anim)
{ CHARGED(shot_drop_at, shot_drop_r(o, slot, x, y, anim)); }
int mine_launch_charged(Mm3Obj *o, uint16_t slot, uint8_t flags, uint16_t frames)
{ int r; CHARGED(shot_hover_launch, r = mine_launch_r(o, slot, flags, frames)); return r; }
int ricochet_launch_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ int r; CHARGED(shot_aimed, r = ricochet_launch_r(o, slot, vx, vy, frames)); return r; }
int bouncer_launch_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ int r; CHARGED(shot_bouncer, r = bouncer_launch_r(o, slot, vx, vy, frames)); return r; }
int bouncer_launch_if_free_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ int r; CHARGED(shot_bouncer_if_free, r = bouncer_launch_if_free_r(o, slot, vx, vy, frames)); return r; }
void lob_launch_charged(Mm3Obj *o, uint16_t slot, int16_t across, int16_t vx, uint8_t facing, uint16_t frames)
{ CHARGED(shot_lob, lob_launch_r(o, slot, across, vx, facing, frames)); }
#else
int shot_ahead_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ int r; CHARGED(shot_fire_ahead, r = shot_ahead(o, obj_after(o, slot), vx, vy, frames)); return r; }
int shot_put_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ int r; CHARGED(shot_place, r = shot_put(o, obj_after(o, slot), vx, vy, frames)); return r; }
int shot_put_if_free_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ int r; CHARGED(shot_place_if_free, r = shot_put_if_free(o, obj_after(o, slot), vx, vy, frames)); return r; }
int shot_ahead_near_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ int r; CHARGED(shot_fire_ahead_near, r = shot_ahead_near(o, obj_after(o, slot), vx, vy, frames)); return r; }
int shot_put_flashing_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ int r; CHARGED(shot_place_flashing, r = shot_put_flashing(o, obj_after(o, slot), vx, vy, frames)); return r; }
int shot_put_flashing_if_free_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ int r; CHARGED(shot_place_flashing_if_free, r = shot_put_flashing_if_free(o, obj_after(o, slot), vx, vy, frames)); return r; }
void shot_drop_charged(Mm3Obj *o, uint16_t slot, uint16_t x, uint16_t y, uint16_t anim)
{ CHARGED(shot_drop_at, shot_drop(o, obj_after(o, slot), x, y, anim)); }
int mine_launch_charged(Mm3Obj *o, uint16_t slot, uint8_t flags, uint16_t frames)
{ int r; CHARGED(shot_hover_launch, r = mine_launch(o, obj_after(o, slot), flags, frames)); return r; }
int ricochet_launch_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ int r; CHARGED(shot_aimed, r = ricochet_launch(o, obj_after(o, slot), vx, vy, frames)); return r; }
int bouncer_launch_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ int r; CHARGED(shot_bouncer, r = bouncer_launch(o, obj_after(o, slot), vx, vy, frames)); return r; }
int bouncer_launch_if_free_charged(Mm3Obj *o, uint16_t slot, int16_t vx, int16_t vy, uint16_t frames)
{ int r; CHARGED(shot_bouncer_if_free, r = bouncer_launch_if_free(o, obj_after(o, slot), vx, vy, frames)); return r; }
void lob_launch_charged(Mm3Obj *o, uint16_t slot, int16_t across, int16_t vx, uint8_t facing, uint16_t frames)
{ CHARGED(shot_lob, lob_launch(o, obj_after(o, slot), across, vx, facing, frames)); }
#endif

/* ---- the shots' handlers ---- */

/* a shot slot not in flight: count *left down while OBJ_PRESENT, then free the slot */
static int shot_idle(Mm3Obj *o, uint8_t *left)
{
    if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
    if (--*left) return ENDED(0, 0);
    o->flags &= ~SHOT_FLAGS;
    return ENDED_TEST(o->flags);
}

/* the shot is gone (off the screen, against a wall, time up) */
static int shot_gone(Mm3Obj *o)
{
    o->flags &= ~OBJ_ACTIVE;
    return ENDED_TEST(o->flags);
}

/* the shot hurts the player if it touches him */
static int shot_touch(Mm3Obj *o)
{
    enemy_touched(o, 0);
    return ENDED_BY_STEP;
}

/* straight shot: flies at vx, vy until it leaves the screen or hits something */
static int straight_frame(Mm3Obj *o)
{
    if (!(o->flags & OBJ_ACTIVE)) return shot_idle(o, &o->count);
    uint16_t anim = o->anim;
    if ((o->flags & OBJ_FLASHING) && (++o->step & 2)) anim += FRAME_SIZE;
    if (!obj_draw_direct(o, anim, 0)) return shot_gone(o);
    move_reach_x(-12, 12);
    Mm3Move m = enemy_move_x(o, o->vx);
    obj_step_x(o, m.move);
    if (m.hit) return shot_gone(o);
    move_reach_y(-15, 15);
    /* the original passes what move_x left in ah (the tile kind) ^ 2 as the pull; without
       gravity (its spawners give it none) only ah keeps it, so the client passes 0 */
    m = enemy_move_y(o, m.move, o->vy, VIA_REGS((int8_t)(ah ^ 2), 0));
    obj_step_y(o, m.move);
    if (m.hit) return shot_gone(o);
    return shot_touch(o);
}

#if GAME_LIFT
// @lift AA85 near plain=straight_frame
/* si = the shot. cx, di kept */
void shot_straight_move(void)
{ ENEMY_RUN(straight_frame(obj_at(si))); }
#endif /* GAME_LIFT */

/* hovering mine: four frames (three when flashing); drifts across after the player for its
   timer's frames */
static int mine_frame(Mm3Obj *o)
{
    if (!(o->flags & OBJ_ACTIVE)) return shot_idle(o, &o->count);
    uint8_t k = ++o->step & 3;
    uint16_t anim = o->anim + k * FRAME_SIZE;
    if (k == 3 && (o->flags & OBJ_FLASHING)) anim -= 2 * FRAME_SIZE;
    if (!obj_draw_direct(o, anim, 0x80)) return shot_gone(o);
    if (--o->timer == 0) return shot_gone(o);
    int left = player_obj()->x < o->x;
    o->facing = left ? 0xFF : 0;
    move_reach_x(-6, 6);
    Mm3Move m = enemy_move_x(o, left ? -1 : 1);
    obj_step_x(o, m.move);
    return shot_touch(o);
}

#if GAME_LIFT
// @lift AB0D near plain=mine_frame
void shot_hover_move(void)
{ ENEMY_RUN(mine_frame(obj_at(si))); }
#endif /* GAME_LIFT */

/* homing shot: a pixel a frame towards the player, and for its last 30 frames back to where
   it started (area_left, area_top) */
static int homing_frame(Mm3Obj *o)
{
    if (!(o->flags & OBJ_ACTIVE)) return shot_idle(o, &o->count);
    if (!obj_draw_direct(o, o->anim, 0x80)) return shot_gone(o);
    if (--o->timer == 0) return shot_gone(o);
    int going_back = o->timer < 0x1E;
    const Mm3Obj *p = player_obj();
    int left = (going_back ? o->area_left : p->x) < o->x;
    o->facing = left ? 0xFF : 0;
    move_reach_x(-4, 4);
    Mm3Move m = enemy_move_x(o, left ? -1 : 1);
    obj_step_x(o, m.move);
    int up = (going_back ? o->area_top : p->y) < o->y;
    move_reach_y(-4, 4);
    m = enemy_move_y(o, m.move, up ? -1 : 1, 0);
    obj_step_y(o, m.move);
    return shot_touch(o);
}

#if GAME_LIFT
// @lift AB95 near plain=homing_frame
void shot_homing_move(void)
{ ENEMY_RUN(homing_frame(obj_at(si))); }
#endif /* GAME_LIFT */

/* ricochet: bounces off walls, floors and ceilings; gone at the count's last bounce */
static int ricochet_frame(Mm3Obj *o)
{
    if (!(o->flags & OBJ_ACTIVE)) return shot_idle(o, &o->step);
    o->facing = (uint8_t)((uint16_t)(o->vx ^ o->vy) >> 8);
    if (!obj_draw_direct(o, o->anim, 0)) return shot_gone(o);
    /* the speeds are kept from before each move (the move can stop vy), turned on a hit */
    int16_t vx = o->vx;
    move_reach_x(-12, 12);
    Mm3Move m = enemy_move_x(o, vx);
    obj_step_x(o, m.move);
    if (m.hit) {
        if (--o->count == 0) return shot_gone(o);
        vx = -vx;
    }
    o->vx = vx;
    move_reach_y(-12, 12);
    /* the pull: what move_x left in ah (the tile kind), as the original passes it; no gravity */
    int16_t vy = o->vy;
    m = enemy_move_y(o, 0, vy, VIA_REGS((int8_t)ah, 0));    /* (the client: no gravity, as above) */
    obj_step_y(o, m.move);
    if (m.hit) {
        if (--o->count == 0) return shot_gone(o);
        vy = -vy;
    }
    o->vy = vy;
    return shot_touch(o);
}

#if GAME_LIFT
// @lift AC35 near plain=ricochet_frame
void shot_ricochet_move(void)
{
    uint16_t sdi = di, scx = cx;
    Mm3Obj *o = obj_at(si);
    if (o->flags & OBJ_ACTIVE) ax = (uint16_t)(o->vx ^ o->vy);    /* the original works the facing out in ax */
    enemy_end(ricochet_frame(o));
    cx = scx; di = sdi;
}
#endif /* GAME_LIFT */

/* falling shot: flies across at vx and falls; gone when it lands */
static int bouncer_frame(Mm3Obj *o)
{
    if (!(o->flags & OBJ_ACTIVE)) return shot_idle(o, &o->step);
    if (!obj_draw_direct(o, o->anim, 0)) return shot_gone(o);
    move_reach_x(-8, 8);
    Mm3Move m = enemy_move_x(o, o->vx);
    obj_step_x(o, m.move);
    move_reach_y(-15, 8);
    m = enemy_move_y(o, m.move, 0, 1);
    obj_step_y(o, m.move);
    if (m.hit & TILE_FLOOR) return shot_gone(o);
    return shot_touch(o);
}

#if GAME_LIFT
// @lift ACC7 near plain=bouncer_frame
void shot_falling_move(void)
{ ENEMY_RUN(bouncer_frame(obj_at(si))); }
#endif /* GAME_LIFT */

/* lobbed shot: flies across through walls and falls, its frame from its y speed; when it lands
   or leaves the screen its slot is free */
static int lob_frame(Mm3Obj *o)
{
    if (!(o->flags & OBJ_ACTIVE)) return ENDED_TEST(0);
    uint16_t anim = o->anim;
    if (o->vy > -8 && o->vy < 8) {
        anim += FRAME_SIZE;
        if (o->vy > -4) {
            anim += FRAME_SIZE;
            if (o->vy > 4) anim += FRAME_SIZE;
        }
    }
    if (obj_draw_direct(o, anim, 0)) {
        obj_step_x(o, o->vx);
        move_reach_y(-15, 15);
        Mm3Move m = enemy_move_y(o, o->vx, 0, 1);
        obj_step_y(o, m.move);
        if (!(m.hit & TILE_FLOOR)) return shot_touch(o);
    }
    o->flags &= ~SHOT_FLAGS;
    return ENDED_TEST(o->flags);
}

#if GAME_LIFT
// @lift AD36 near plain=lob_frame
void shot_lob_move(void)
{ ENEMY_RUN(lob_frame(obj_at(si))); }
#endif /* GAME_LIFT */

#if !GAME_LIFT
/* the client's handlers, by the routine's address (platform_contact.c runs them) */
const Mm3Handler mm3_shots_handlers[] = {
    { 0xAA85, straight_frame }, { 0xAB0D, mine_frame }, { 0xAB95, homing_frame },
    { 0xAC35, ricochet_frame }, { 0xACC7, bouncer_frame }, { 0xAD36, lob_frame },
    { 0, 0 },
};
#endif
