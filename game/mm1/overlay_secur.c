/* overlay_secur.c - Mega Man (MM1): SECUR.BIN, the intro stage's overlay (the security area
 * before the stage select). One guard who jumps at the player, a hatch that opens at the start,
 * and the gate at the end that opens, lets the player through and closes: then the stage is over.
 * Source: decomp/mm1/overlays/SECUR.ASM.
 *
 * Plain C (overlay.h, docs/CONVERTING.md): each routine's work is a static function with
 * parameters, and its @lift function a thin wrapper that gives register code the registers and
 * flags the original leaves. The game reaches the entry points (start_position, can_break,
 * touch, enemies, and the events and no_transition as the screen transition), and the events'
 * ends through EVENT_END; the rest only this file's C calls. */
#define GAME_MACHINE                    /* register code in both builds (overlay.h) */
#include "overlay.h"

/* the overlay's objects and variables */
#define ITEMS           0x01AC          /* nine item slots: 01AC-0200 dropped, the rest placed */
#define ITEMS_DROPPED   0x0200
#define ITEMS_LAST      0x028C
#define HATCH           0x02A8          /* the hatch (only drawn) */
#define GUARD           0x02C4          /* the guard */
#define DOOR_TILES      0x02E0          /* map offsets of the door tiles, FFFFh at the end */
#define DOOR_EVENTS     0x02EE          /* the routine for each */
#define SEED            0x02FC
#define NEXT_DROP       0x02FE          /* the item slot the next drop goes in */
#define EVENT_END       C16(0x0300)     /* routine that ends the event running now */
#define RESTART         C16(0x0302)     /* routine that sets the stage up again after a death */
#define STAGE_DONE      C8(0x0304)
#define EVENT_STEP_AT   0x0305
#define EVENT_STEP      C8(EVENT_STEP_AT)
#define SCREEN_STATE    0x0306          /* as the game gave it to the enemies */
#define GATE_COL        C16(0x0307)     /* the gate's tile being drawn: map column, row */
#define GATE_ROW        C16(0x0309)
#define CAM_TILE_X      C16(0x030F)     /* the camera's tile, as the game gave it to the enemies */
#define CAM_TILE_Y      C16(0x0311)
#define SELF_CALL       0x0313          /* a far pointer to the overlay's own no_transition */

/* routines the variables point at */
enum { A_NO_TRANSITION = 0x0359, A_NOTHING = 0x035C, A_CALM_GUARD = 0x03E4 };

/* frames */
#define FR_HATCH_SHUT   0x011C          /* and two more as it opens */
#define FR_HATCH_OPEN   0x0140
#define FR_GUARD_RUN    0x0152          /* to FR_GUARD_RUN_LAST */
#define FR_GUARD_RUN_LAST 0x0188
#define FR_GUARD_JUMP   0x019A
#define guard_y         var[3]          /* the guard: the height he comes in at */

/* the gate at the end: its column, the row it starts at (going up), its tiles */
#define GATE_AT_COL     0x00B8
#define GATE_AT_ROW     9
enum { GATE_OPEN_EVEN = 0x29, GATE_OPEN_ODD = 3, GATE_SHUT_EVEN = 2, GATE_SHUT_ODD = 3 };

static const OvlDrops drops = { SEED, NEXT_DROP, ITEMS, ITEMS_DROPPED, SCREEN_STATE };
void secur_no_transition(void);

/* end the event running now (its routine at EVENT_END), and say what ends the next */
static void event_end(uint16_t next)
{
    ovl_call(EVENT_END);
    EVENT_END = next;
}

/* ---- random numbers, drops, the guard and the hatch ---- */

static uint16_t secur_rand_next(void)
{
    return ovl_rand_next(SEED);
}

// @lift 2FB0:0317 near overlay=SECUR plain=secur_rand_next
/* next random number in ax. dx kept */
void secur_rand(void)
{
    ovl_rand(SEED);
}

static void secur_drop(Mm1Obj *o)
{
    ovl_drop(&drops, o);
}

// @lift 2FB0:04D0 near overlay=SECUR plain=secur_drop
/* enemy si is gone: maybe it leaves an item */
void secur_drop_item(void)
{
    secur_drop(ovl_obj(si));
}

static OvlHit secur_hit(Mm1Obj *o, uint8_t kind)
{
    return ovl_collide_obj(o, kind);
}

// @lift 2FB0:0530 near overlay=SECUR plain=secur_hit
/* object si against the player and his shots (ah = what it is): cl, ah */
void secur_collide(void)
{
    secur_hit(ovl_obj(si), ah);
}

static void secur_hatch_draw(void)
{
    OvlSaved s = ovl_enter();
    Mm1Obj *h = ovl_obj(HATCH);
    ovl_queue(h, h->frame, QUEUE_BACK);
    ovl_leave(s);
}

// @lift 2FB0:0556 near overlay=SECUR plain=secur_hatch_draw
/* draw the hatch */
void secur_draw_hatch(void)
{
    secur_hatch_draw();
}

/* the guard comes in from the right of the screen, at his height */
static void guard_comes(Mm1Obj *g)
{
    g->flags |= OBJ_ACTIVE;
    g->frame = FR_GUARD_RUN;
    g->energy = 8;
    g->state = 0;
    g->vy = 0;
    g->x = (uint16_t)((CAM_TILE_X + 0x1C) << 4);
    g->y = g->guard_y;
}

/* running at the player, he faces him (unless he is close), and jumps when he is near
   enough: 0Eh across from far behind him, 8 from in front. The move across, 4 running */
static int16_t guard_runs(Mm1Obj *g)
{
    if (parity_even(--g->anim)) {
        g->frame += FRAME_SIZE;
        if (g->frame > FR_GUARD_RUN_LAST) g->frame = FR_GUARD_RUN;
    }
    uint16_t px = ovl_player()->x;
    if (!((uint16_t)(px + 0x20) >= g->x && (uint16_t)(px - 0x20) < g->x)) g->facing = px > g->x ? 0 : 0xFF;
    uint16_t jump;
    if ((uint16_t)(px + 0x78) < g->x) return 4;     /* far: run */
    if ((uint16_t)(px - 0x70) > g->x) jump = 0x0E;
    else if ((uint16_t)(px + 0x3C) > g->x) return 4;
    else jump = 8;
    g->state = OVL_IN_AIR;                          /* jump */
    g->vx = (int16_t)jump;
    g->vy = -0x0F;
    g->frame = FR_GUARD_JUMP;
    return g->vx;
}

static void secur_guard_frame(void)
{
    OvlSaved s = ovl_enter();
    Mm1Obj *g = ovl_obj(GUARD);
    si = GUARD;                                     /* (as the original has it) */
    if (!(g->flags & OBJ_ACTIVE)) {
        if (!(g->flags & OBJ_AGAIN)) goto done;     /* not woken */
        guard_comes(g);
    }
    ovl_queue(g, g->frame, QUEUE_FRONT);
    if (ovl_frozen(&drops)) goto done;
    if (g->energy == 0) {                           /* bursting: frames back and forth, then gone */
        uint8_t t = --g->timer;
        if (t & 0x80) secur_drop(g);
        else if (parity_even(t)) g->frame -= FRAME_SIZE;
        goto done;
    }
    int16_t step = (g->state & OVL_IN_AIR) ? g->vx : guard_runs(g);
    if (g->facing & 0x80) step = (int16_t)-step;
    g->x += ovl_move_x(g, step).move;
    g->y += ovl_move_y(g, 0, 0, PULL_JUMP).move;
    if (secur_hit(g, HIT_SHOTS).hits && --g->energy == 0) {   /* eight hits: he bursts */
        g->frame = FR_BURST;
        g->timer = BURST_STEPS;
    }
done:
    ovl_leave(s);
}

// @lift 2FB0:056C near overlay=SECUR plain=secur_guard_frame
/* the guard: comes in from the right of the screen once woken, runs at the player and jumps
   when close, takes eight hits and bursts */
void secur_update_guard(void)
{
    secur_guard_frame();
}

// @lift 2FB0:0685 near overlay=SECUR
/* the items (never called in this stage) */
void secur_update_items(void)
{
    ovl_update_items(ITEMS, ITEMS_DROPPED, ITEMS_LAST, SCREEN_STATE);
}

/* the enemies' frame, with the screen state and the camera's tile: 1 when the stage is over */
static uint8_t secur_frame(uint8_t screen, uint16_t col, uint16_t row)
{
    C8(SCREEN_STATE) = screen;
    CAM_TILE_X = col;
    CAM_TILE_Y = row;
    secur_rand_next();
    secur_hatch_draw();
    secur_guard_frame();
    return STAGE_DONE;
}

// @lift 2FB0:0721 far overlay=SECUR plain=secur_frame
/* the enemies' frame: al = the screen state, bx, cx = the camera's tile. Returns cf set when the
   stage is over (al = 1) */
void secur_enemies(void)
{
    al = secur_frame(al, bx, cx);
    flags_zc(al == 0, al != 0);
}

/* ---- the stage's start ---- */

// @lift 2FB0:0329 far overlay=SECUR
/* can weapon ax break the block at di? Never here: cf clear */
void secur_can_break(void)
{
    set_cf(0);
}

// @lift 2FB0:0742 near overlay=SECUR
/* set the stage up after a death: no transition running (through a far pointer to it); the
   start is at column 1, row 2 (ax, bx) */
void secur_restart(void)
{
    C16(SELF_CALL + 2) = OVL_SEG;
    C16(SELF_CALL) = A_NO_TRANSITION;
    secur_no_transition();
    ax = 1;
    bx = 2;
}

/* the stage starts afresh: gravity for the items and the guard, the hatch shut */
static void secur_setup(void)
{
    for (Mm1Obj *it = ovl_obj(ITEMS); it <= ovl_obj(ITEMS_LAST); it++) it->phys |= PHYS_GRAVITY;
    ovl_obj(GUARD)->phys |= PHYS_GRAVITY;
    STAGE_DONE = 0;
    Mm1Obj *h = ovl_obj(HATCH);
    h->x = 0xC4;
    h->y = 0x94;
    h->frame = FR_HATCH_SHUT;
}

// @lift 2FB0:075A far overlay=SECUR
/* where the player starts (ax = column, bx = row). al != 0: the stage starts afresh */
void secur_start_position(void)
{
    if (al == 0) {
        ovl_call(RESTART);
        return;
    }
    secur_setup();
    secur_restart();
}

/* ---- doors and events (the screen transitions: overlay.h) ---- */

// @lift 2FB0:032B far overlay=SECUR
/* the player touches door tile dx: its event */
void secur_touch(void)
{
    ovl_touch(DOOR_TILES, DOOR_EVENTS, A_NO_TRANSITION, EVENT_STEP_AT);
}

// @lift 2FB0:0359 far overlay=SECUR
/* the screen transition when there is none */
void secur_no_transition(void)
{
    ovl_no_transition();
}

// @lift 2FB0:035C near overlay=SECUR
/* the end of an event that needs no tidying up */
void secur_nothing(void)
{
}

/* how an event's step went */
enum { EV_OVER, EV_BEGUN, EV_WAIT, EV_STEP, EV_WALK, EV_TILE };

/* the hatch opens: a frame every four steps, with a sound at the first */
static int hatch_opens(void)
{
    Mm1Obj *h = ovl_obj(HATCH);
    if (h->frame == FR_HATCH_OPEN) return EV_OVER;
    if (EVENT_STEP == 0) {
        event_end(A_NOTHING);
        EVENT_STEP++;
        ovl_sound_keep_ax(SND_GATE);
        return EV_BEGUN;
    }
    if (++EVENT_STEP & 3) return EV_WAIT;
    h->frame += FRAME_SIZE;
    return EV_STEP;
}

// @lift 2FB0:035D far overlay=SECUR
/* event: the hatch opens, the game waiting meanwhile (al = 80h; ax = 0 when it is open; the
   first step leaves play_sound's flags) */
void secur_open_hatch(void)
{
    uint16_t frame = ovl_obj(HATCH)->frame;
    int r = hatch_opens();
    if (r == EV_BEGUN) return;
    if (r == EV_OVER) { ax = 0; flags_zc(1, 0); return; }
    al = SCREEN_CHANGING; bx = 0; cx = 0;
    if (r == EV_WAIT) flags_zc(0, 0);
    else flags_add(frame, FRAME_SIZE);
}

/* the guard is to wake up, unless he is about already */
static void guard_wakes(void)
{
    Mm1Obj *g = ovl_obj(GUARD);
    if (g->flags & OBJ_ACTIVE) return;
    event_end(A_CALM_GUARD);
    g->flags |= OBJ_AGAIN;
    g->damage = 4;
    g->guard_y = 0x92;
}

// @lift 2FB0:03AB far overlay=SECUR
/* event: the guard wakes up. ax = 0: no transition */
void secur_wake_guard(void)
{
    guard_wakes();
    ax = 0;
    flags_zc(1, 0);
}

// @lift 2FB0:03D5 far overlay=SECUR
/* event: end the event before. ax = 0 */
void secur_end_event(void)
{
    event_end(A_NOTHING);
    ax = 0;
    flags_zc(1, 0);
}

// @lift 2FB0:03E4 near overlay=SECUR
/* the guard is not to come any more (if he is not about yet) */
void secur_calm_guard(void)
{
    Mm1Obj *g = ovl_obj(GUARD);
    g->flags &= ~OBJ_AGAIN;
    flags_zc(g->flags == 0, 0);
}

/* a step of the gate's event: what it does, the tile and the row it is drawn at */
typedef struct { int what; uint8_t tile; uint16_t row, walk; } SecurGateStep;

/* the gate at the end opens upwards a tile at a time (steps 1-6), the player walks through to
   the next tile boundary from the camera's x cam_x (7-14), it closes behind him (15-20), and
   the stage is over */
static SecurGateStep secur_gate_step(uint16_t cam_x)
{
    SecurGateStep r = { EV_TILE, 0, GATE_ROW, 0 };
    uint8_t s = EVENT_STEP;
    if (s == 0) {
        event_end(A_NOTHING);
        GATE_ROW = GATE_AT_ROW;
        GATE_COL = GATE_AT_COL;
        EVENT_STEP++;
        ovl_sound_keep_ax(SND_GATE);
        r.what = EV_BEGUN;
    } else if (s < 7) {                             /* opening, upwards */
        r.tile = s & 1 ? GATE_OPEN_ODD : GATE_OPEN_EVEN;
        s = ++EVENT_STEP;
        if ((s & 1) && s != 7) GATE_ROW--;
    } else if (s < 0x0F) {                          /* the player walks in */
        EVENT_STEP++;
        r.what = EV_WALK;
        r.walk = (uint16_t)(((cam_x & 7) ^ 7) + 1);
    } else {
        if (s == 0x0F) ovl_sound_keep_ax(SND_GATE);
        if (s < 0x15) {                             /* closing, downwards */
            r.tile = s & 1 ? GATE_SHUT_ODD : GATE_SHUT_EVEN;
            if (++EVENT_STEP & 1) GATE_ROW++;
        } else {
            STAGE_DONE++;
            r.what = EV_OVER;
        }
    }
    return r;
}

// @lift 2FB0:03EB far overlay=SECUR
/* event: the gate at the end (cx = the camera's x). al = 80h and tile ah at column di, row dx
   while it opens and closes, al = C0h and bx = the walk while the player walks, ax = 1 at the
   end: the stage is over */
void secur_gate(void)
{
    SecurGateStep r = secur_gate_step(cx);
    uint8_t s = EVENT_STEP;
    switch (r.what) {
    case EV_BEGUN:                                  /* play_sound's flags, ax kept */
        break;
    case EV_WALK:
        ax = 0xC0; bx = r.walk; cx = 0;
        flags_zc(1, 0);
        break;
    case EV_OVER:
        ax = 1;
        flags_zc(STAGE_DONE == 0, 0);
        break;
    default:
        ah = r.tile; di = GATE_COL; dx = r.row;
        al = SCREEN_CHANGING; bx = 0; cx = 0;
        if (!(s & 1) || s == 7) flags_zc(1, 0);
        else flags_zc(GATE_ROW == 0, s < 7);
        break;
    }
}

/* ---- the routines by their offset (ovl_call, the entries: overlay_common.c) ---- */
const OvlRoutine ovl_secur_routines[] = {
    { 0x0317, secur_rand }, { 0x0329, secur_can_break }, { 0x032B, secur_touch },
    { 0x0359, secur_no_transition }, { 0x035C, secur_nothing }, { 0x035D, secur_open_hatch },
    { 0x03AB, secur_wake_guard }, { 0x03D5, secur_end_event }, { 0x03E4, secur_calm_guard },
    { 0x03EB, secur_gate }, { 0x04D0, secur_drop_item }, { 0x0530, secur_collide },
    { 0x0556, secur_draw_hatch }, { 0x056C, secur_update_guard }, { 0x0685, secur_update_items },
    { 0x0721, secur_enemies }, { 0x0742, secur_restart }, { 0x075A, secur_start_position },
    { 0, 0 },
};
