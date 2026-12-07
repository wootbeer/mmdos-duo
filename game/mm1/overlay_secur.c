/* overlay_secur.c - Mega Man (MM1): SECUR.BIN, the intro stage's overlay (the security area
 * before the stage select). One guard who jumps at the player, a hatch that opens at the start,
 * and the gate at the end that opens, lets the player through and closes: then the stage is over.
 * Source: decomp/mm1/overlays/SECUR.ASM.
 *
 * Plain C (overlay.h, docs/CONVERTING.md): each routine is a static function with parameters
 * and results. The game reaches the entries (the start, can break, touch, the enemies' frame,
 * and the events and no transition as the screen transition), the overlay its events' ends
 * through EVENT_END and the restart through RESTART: they are in the table at the end, by their
 * offset. The @lift functions are the rig's (#if GAME_LIFT): they give the plain functions the
 * registers and leave the registers the original leaves. */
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
static const OvlDoors doors = { DOOR_TILES, DOOR_EVENTS, A_NO_TRANSITION, EVENT_STEP_AT };

/* end the event running now (its routine at EVENT_END, which may change the answer), and say
   what ends the next */
static void event_end(Mm1Transition *t, uint16_t next)
{
    ovl_run_end(EVENT_END, t);
    EVENT_END = next;
}

/* ---- random numbers, drops, the guard and the hatch ---- */

static uint16_t secur_rand_next(void)
{
    return ovl_rand_next(SEED);
}

static void secur_drop(Mm1Obj *o)
{
    ovl_drop(&drops, o);
}

static OvlHit secur_hit(Mm1Obj *o, uint8_t kind)
{
    return ovl_collide_obj(o, kind);
}

static void secur_hatch_draw(void)
{
    OvlSaved s = ovl_enter();
    Mm1Obj *h = ovl_obj(HATCH);
    ovl_queue(h, h->frame, QUEUE_BACK);
    ovl_leave(s);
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

/* the guard: comes in from the right of the screen once woken, runs at the player and jumps
   when close, takes eight hits and bursts */
static void secur_guard_frame(void)
{
    OvlSaved s = ovl_enter();
    Mm1Obj *g = ovl_obj(GUARD);
    REGS(si = GUARD);                               /* (as the original has it) */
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

/* the items (the original's: never called in this stage) */
void secur_items_frame(void)
{
    ovl_update_items(ITEMS, ITEMS_DROPPED, ITEMS_LAST, SCREEN_STATE);
}

/* the enemies' frame, with the screen state and the camera's tile: over when the stage is
   (the gate's event ended it), with ah and bx as they are left (overlay.h: OvlLeft) */
static OvlFrame secur_frame(uint8_t screen, uint16_t col, uint16_t row)
{
    C8(SCREEN_STATE) = screen;
    CAM_TILE_X = col;
    CAM_TILE_Y = row;
    secur_rand_next();
    secur_hatch_draw();
    secur_guard_frame();
    return (OvlFrame){ STAGE_DONE != 0, (uint16_t)(ovl_left.ax_high << 8 | STAGE_DONE), ovl_left.bx_word };
}

/* ---- the stage's start ---- */

/* can a weapon break the block at a map offset? Never here */
static int secur_breaks(uint16_t arm, uint16_t at)
{
    (void)arm; (void)at;
    return 0;
}

static void secur_none(Mm1Transition *t, const OvlCamera *cam);

/* set the stage up after a death: no transition running (through a far pointer to it, which
   it runs: to no effect); the start is at column 1, row 2 */
static OvlStart secur_restart_at(void)
{
    C16(SELF_CALL + 2) = OVL_SEG;
    C16(SELF_CALL) = A_NO_TRANSITION;
    Mm1Transition none;
    secur_none(&none, NULL);
    return (OvlStart){ 1, 2 };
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

/* where the player starts: afresh, or after a death (RESTART) */
static OvlStart secur_start(int afresh)
{
    if (!afresh) return ovl_run_restart(RESTART);
    secur_setup();
    return secur_restart_at();
}

/* ---- doors and events (the screen transitions: overlay.h) ---- */

/* the player touches a door tile: its event */
static Mm1Touched secur_touched(uint8_t state, uint16_t door)
{
    return ovl_touched(&doors, state, door);
}

/* the screen transition when there is none */
static void secur_none(Mm1Transition *t, const OvlCamera *cam)
{
    ovl_none(t, cam);
}

/* the end of an event that needs no tidying up */
static void secur_end_nothing(Mm1Transition *t)
{
    (void)t;
}

/* event: the hatch opens, a frame every four steps, the game waiting meanwhile; over when it is
   open. The first step (at the touch) ends the event before and plays its sound, the answer as
   the touch gave it (play_sound's flags) */
static void secur_hatch_event(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    Mm1Obj *h = ovl_obj(HATCH);
    if (h->frame == FR_HATCH_OPEN) {
        ovl_answer(t, 0);
        REGS(flags_zc(1, 0));
        return;
    }
    if (EVENT_STEP == 0) {
        event_end(t, A_NOTHING);
        EVENT_STEP++;
        ovl_sound_keep_ax(SND_GATE);
        return;
    }
    ovl_answer_wait(t);
    if (++EVENT_STEP & 3) {
        REGS(flags_zc(0, 0));
        return;
    }
    REGS(flags_add(h->frame, FRAME_SIZE));
    h->frame += FRAME_SIZE;
}

/* event: the guard wakes up, unless he is about already. No transition */
static void secur_guard_event(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    Mm1Obj *g = ovl_obj(GUARD);
    if (!(g->flags & OBJ_ACTIVE)) {
        event_end(t, A_CALM_GUARD);
        g->flags |= OBJ_AGAIN;
        g->damage = 4;
        g->guard_y = 0x92;
    }
    ovl_answer(t, 0);
    REGS(flags_zc(1, 0));
}

/* event: end the event before. No transition */
static void secur_ends_event(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    event_end(t, A_NOTHING);
    ovl_answer(t, 0);
    REGS(flags_zc(1, 0));
}

/* the end of the guard's event: he is not to come any more (if he is not about yet) */
static void secur_guard_calms(Mm1Transition *t)
{
    (void)t;
    Mm1Obj *g = ovl_obj(GUARD);
    g->flags &= ~OBJ_AGAIN;
    REGS(flags_zc(g->flags == 0, 0));
}

/* event: the gate at the end opens upwards a tile at a time (steps 1-6: the game waits, a tile
   to draw), the player walks through to the next tile boundary from the camera's x (7-14), it
   closes behind him (15-20), and the stage is over (state 1). The first step (at the touch)
   ends the event before and plays its sound, the answer as the touch gave it */
static void secur_gate_event(Mm1Transition *t, const OvlCamera *cam)
{
    uint8_t s = EVENT_STEP;
    if (s == 0) {
        event_end(t, A_NOTHING);
        GATE_ROW = GATE_AT_ROW;
        GATE_COL = GATE_AT_COL;
        EVENT_STEP++;
        ovl_sound_keep_ax(SND_GATE);                /* (play_sound's flags) */
        return;
    }
    if (s >= 7 && s < 0x0F) {                       /* the player walks in */
        EVENT_STEP++;
        ovl_answer_walk(t, SCREEN_CHANGING | SCREEN_MOVES_PLAYER, (uint16_t)(((cam->x & 7) ^ 7) + 1), 0);
        REGS(flags_zc(1, 0));
        return;
    }
    if (s == 0x0F) ovl_sound_keep_ax(SND_GATE);
    if (s >= 0x15) {                                /* closed: the stage is over */
        STAGE_DONE++;
        ovl_answer(t, 1);
        REGS(flags_zc(STAGE_DONE == 0, 0));
        return;
    }
    uint16_t row = GATE_ROW;                        /* the tile goes at the row before it moves */
    uint8_t tile;
    if (s < 7) {                                    /* opening, upwards */
        tile = s & 1 ? GATE_OPEN_ODD : GATE_OPEN_EVEN;
        s = ++EVENT_STEP;
        if ((s & 1) && s != 7) GATE_ROW--;
    } else {                                        /* closing, downwards */
        tile = s & 1 ? GATE_SHUT_ODD : GATE_SHUT_EVEN;
        s = ++EVENT_STEP;
        if (s & 1) GATE_ROW++;
    }
    ovl_answer_tile(t, tile, GATE_COL, row);
    REGS(if (!(s & 1) || s == 7) flags_zc(1, 0); else flags_zc(GATE_ROW == 0, s < 7));
}

#if GAME_LIFT
/* ---- the rig's wrappers ---- */

// @lift 2FB0:0317 near overlay=SECUR plain=secur_rand_next
/* next random number in ax. dx kept */
void secur_rand(void)
{
    ovl_rand(SEED);
}

// @lift 2FB0:04D0 near overlay=SECUR plain=secur_drop
/* enemy si is gone: maybe it leaves an item */
void secur_drop_item(void)
{
    secur_drop(ovl_obj(si));
}

// @lift 2FB0:0530 near overlay=SECUR plain=secur_hit
/* object si against the player and his shots (ah = what it is): cl, ah */
void secur_collide(void)
{
    secur_hit(ovl_obj(si), ah);
}

// @lift 2FB0:0556 near overlay=SECUR plain=secur_hatch_draw
/* draw the hatch */
void secur_draw_hatch(void)
{
    secur_hatch_draw();
}

// @lift 2FB0:056C near overlay=SECUR plain=secur_guard_frame
void secur_update_guard(void)
{
    secur_guard_frame();
}

// @lift 2FB0:0685 near overlay=SECUR plain=secur_items_frame
void secur_update_items(void)
{
    secur_items_frame();
}

// @lift 2FB0:0721 far overlay=SECUR plain=secur_frame
/* the enemies' frame: al = the screen state, bx, cx = the camera's tile. Returns cf set when the
   stage is over (al = 1, ah and bx as they are: the boss's place) */
void secur_enemies(void)
{
    ovl_enemies_regs(secur_frame);
    al = STAGE_DONE;
    set_zf(al == 0);
}

// @lift 2FB0:0329 far overlay=SECUR plain=secur_breaks
/* can weapon ax break the block at di? Never here: cf clear */
void secur_can_break(void)
{
    ovl_break_regs(secur_breaks);
}

// @lift 2FB0:0742 near overlay=SECUR plain=secur_restart_at
/* ax, bx = the start */
void secur_restart(void)
{
    ovl_restart_regs(secur_restart_at);
}

// @lift 2FB0:075A far overlay=SECUR plain=secur_start
/* where the player starts (ax = column, bx = row). al != 0: the stage starts afresh */
void secur_start_position(void)
{
    ovl_start_regs(secur_start);
}

// @lift 2FB0:032B far overlay=SECUR plain=secur_touched
/* the player touches door tile dx: its event (al, bx) */
void secur_touch(void)
{
    ovl_touch_regs(secur_touched);
}

// @lift 2FB0:0359 far overlay=SECUR plain=secur_none
void secur_no_transition(void)
{
    ovl_event_regs(secur_none);
}

// @lift 2FB0:035C near overlay=SECUR plain=secur_end_nothing
void secur_nothing(void)
{
    ovl_end_regs(secur_end_nothing);
}

// @lift 2FB0:035D far overlay=SECUR plain=secur_hatch_event
void secur_open_hatch(void)
{
    ovl_event_regs(secur_hatch_event);
}

// @lift 2FB0:03AB far overlay=SECUR plain=secur_guard_event
void secur_wake_guard(void)
{
    ovl_event_regs(secur_guard_event);
}

// @lift 2FB0:03D5 far overlay=SECUR plain=secur_ends_event
void secur_end_event(void)
{
    ovl_event_regs(secur_ends_event);
}

// @lift 2FB0:03E4 near overlay=SECUR plain=secur_guard_calms
void secur_calm_guard(void)
{
    ovl_end_regs(secur_guard_calms);
}

// @lift 2FB0:03EB far overlay=SECUR plain=secur_gate_event
void secur_gate(void)
{
    ovl_event_regs(secur_gate_event);
}
#endif /* GAME_LIFT */

/* ---- the routines the game and the overlay reach by their offset (overlay_common.c) ---- */
const OvlRoutine ovl_secur_routines[] = {
    { .off = 0x0329, .can_break = secur_breaks },
    { .off = 0x032B, .touch = secur_touched },
    { .off = 0x0359, .event = secur_none },
    { .off = 0x035C, .end = secur_end_nothing },
    { .off = 0x035D, .event = secur_hatch_event },
    { .off = 0x03AB, .event = secur_guard_event },
    { .off = 0x03D5, .event = secur_ends_event },
    { .off = 0x03E4, .end = secur_guard_calms },
    { .off = 0x03EB, .event = secur_gate_event },
    { .off = 0x0721, .enemies = secur_frame },
    { .off = 0x0742, .restart = secur_restart_at },
    { .off = 0x075A, .start = secur_start },
    { .off = 0 },
};
