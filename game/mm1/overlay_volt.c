/* overlay_volt.c - Mega Man (MM1): VOLT.BIN, Voltman's stage. Door tiles start events that bring
 * enemies in (sparks running to and fro or falling from spouts, things that swing round the
 * player, droppers, walkers, hoppers, a runner that throws four bolts), stretches of tiles that
 * come and go (the first one hurts), a gate and the boss, who jumps about behind a shield of four
 * bolts that he throws when he lands.
 * Source: decomp/mm1/overlays/VOLT.ASM.
 *
 * Plain C (overlay.h, docs/CONVERTING.md): each routine is a static function with parameters
 * and results. The game reaches the entries (the start, can break, touch, the enemies' frame,
 * and the events and no transition as the screen transition), the overlay its events' ends
 * through EVENT_END and the restarts through RESTART: they are in the table at the end, by their
 * offset. The @lift functions are the rig's (#if GAME_LIFT). */
#include "overlay.h"

/* the overlay's objects */
#define ITEMS           0x035C          /* items: 035C-03B0 dropped, to 043C placed */
#define ITEMS_DROPPED   0x03B0
#define ITEMS_LAST      0x043C
#define SPARKS          0x0458          /* nine sparks that run to and fro, or fall from a spout */
#define SPARKS_LAST     0x0538
#define FLIER           0x0554          /* one that flies in waves from the right */
#define RUNNER          0x0570          /* one that runs right and throws bolts */
#define BOLTS           0x058C          /* its four bolts */
#define BOLTS_LAST      0x05E0
#define DROPPERS        0x05FC          /* four that drop down and walk */
#define DROPPERS_LAST   0x0650
#define SWINGERS        0x066C          /* three that swing about, drifting at the player */
#define SWINGERS_LAST   0x06A4
#define WALKERS         0x06C0          /* four big walkers */
#define WALKERS_LAST    0x0714
#define HOPPERS         0x0730          /* four that hop at the player */
#define HOPPERS_LAST    0x0784
#define BOSS            0x07A0          /* Voltman */
#define SHIELD          0x07BC          /* his four bolts (a shield, then thrown) */
#define SIDE_SHOTS      0x082C          /* and two shots to the sides when he throws */
#define SHOTS_LAST      0x0848
/* tables */
#define DOOR_TILES      0x0864          /* map offsets of the door tiles, FFFFh at the end */
#define DOOR_EVENTS     0x0888          /* the routine for each */
#define FLASH_FIRST     0x08AC          /* the scripts of the tiles that come and go: the first (hurts) */
#define FLASH_SECOND    0x0B2D
#define BLOCKS          0x0BEE          /* one breakable block (OvlBlock) */
/* variables */
#define SEED            0x0BF4
#define NEXT_DROP       0x0BF6          /* the item slot the next drop goes in */
#define EVENT_END       C16(0x0BF8)     /* routine that ends the event running now */
#define RESTART         C16(0x0BFA)     /* routine that sets things up again after a death */
#define EVENT_STEP_AT   0x0BFC
#define EVENT_STEP      C8(EVENT_STEP_AT)
#define SCREEN_STATE    0x0BFD          /* as the game gave it to the enemies */
#define GATE_COL_AT     0x0BFE          /* the gate's tile being drawn: map column, row */
#define GATE_ROW_AT     0x0C00
#define GATE_COL        C16(GATE_COL_AT)
#define GATE_ROW        C16(GATE_ROW_AT)
#define MOVE_X          0x0C02          /* the hoppers' move this frame (and +2: up) */
#define FLASH_VARS      0x0C06          /* tiles that come and go (OvlFlash), with the camera's tile */
#define SELF_CALL       0x0C12          /* a far pointer to one of the overlay's own events */

/* routines the variables point at */
enum { A_NO_TRANSITION = 0x0C84, A_NOTHING = 0x0C87, A_FIRST = 0x0C88, A_END_FIRST = 0x0EBF,
       A_END_SWINGERS = 0x10A8, A_RUNNER = 0x10E6, A_END_RUNNER = 0x1196, A_END_DROPPERS = 0x12C8,
       A_END_SWINGERS_LOW = 0x1477, A_END_FLASH = 0x14E0, A_LOWER = 0x14E8, A_END_LOWER = 0x172B,
       A_GATE_NOTHING = 0x1837, A_END_BOSS = 0x19A9, A_RESTART_START = 0x25C5,
       A_RESTART_RUNNER = 0x25DD, A_RESTART_LOWER = 0x25FA, A_RESTART_GATE = 0x2612 };

/* frames */
#define FR_SPARK        0x011C          /* and the next */
#define FR_BOLT         0x0140          /* the runner's bolts: three */
#define FR_FLIER        0x0176          /* three */
#define FR_RUNNER       0x01AC          /* running (two), then throwing (two) */
#define FR_DROPPER      0x01F4          /* falling; walking: FR_DROPPER_WALK and the next */
#define FR_DROPPER_WALK 0x0206
#define FR_SWINGER      0x022A
#define FR_WALKER       0x024E          /* four */
#define FR_HOPPER       0x0296          /* standing; hopping the next */
#define FR_HOPPER_HOP   0x02A8
#define FR_VOLTMAN      0x02BA
#define FR_VOLT_BOLT    0x02F0

/* the objects' own words */
#define spark_right     var[0]          /* a running spark turns at these */
#define spark_left      var[1]
#define spout_vx        var[0]          /* a falling spark starts again from its spout, thrown so */
#define spout_x         var[1]
#define spout_y         var[3]
#define swing_back      var[0]          /* a swinger comes back this far across; its speeds swing by */
#define swing_x         var[1]
#define swing_y         var[3]
#define run_end         var[0]          /* the runner runs from run_start round to run_end */
#define run_start       var[1]
#define dropper_floor   var[2]
#define hop_right       var[0]          /* a hopper turns back at these */
#define hop_left        var[1]
#define walk_speed      vy              /* a walker walks at this */

/* the gates: where their tiles start (going up), their tiles; the boss's corridor */
#define GATE_AT_ROW     0x33
#define GATE_AT_COL     0x3A
#define BOSS_GATE_COL   0x4F
#define BOSS_ROOM_X     0x04F0          /* past the boss's gate the camera goes right up to here */
#define BOSS_ROOM_Y     0x0290          /* and then up to here */

/* sounds */
#define SND_SPARK       6               /* a spark turns or starts again, on screen */
#define SND_HUM         0x0C            /* a walker, every 16 frames on screen */

/* the map tiles the lower swingers' end puts back, and where */
#define LOW_TILE_A_AT   0x36EA
#define LOW_TILE_B_AT   0x37DA
enum { LOW_TILE_A = 0xD0, LOW_TILE_B = 0xD2 };

static const OvlDrops drops = { SEED, NEXT_DROP, ITEMS, ITEMS_DROPPED, SCREEN_STATE };
static const OvlDoors doors = { DOOR_TILES, DOOR_EVENTS, A_NO_TRANSITION, EVENT_STEP_AT };
static const Gate gate = { EVENT_STEP_AT, GATE_COL_AT, GATE_ROW_AT, 0x11, 6, 6, 0x11, 0x10, 8 };
static OvlFlash *volt_flash_vars(void) { return (OvlFlash *)&C8(FLASH_VARS); }

/* end the event running now (its routine at EVENT_END, which may change the answer), and say
   what ends the next */
static void volt_event_end(Mm1Transition *t, uint16_t next)
{
    ovl_run_end(EVENT_END, t);
    EVENT_END = next;
}

/* ---- random numbers, entries ---- */

static uint16_t volt_rand_next(void)
{
    return ovl_rand_next(SEED);
}

/* can a weapon break the block at a map offset? */
static int volt_breaks(uint16_t arm, uint16_t at)
{
    return ovl_breaks(BLOCKS, BLOCKS, arm, at);
}

/* the player touches a door tile: its event */
static Mm1Touched volt_touched(uint8_t state, uint16_t door)
{
    return ovl_touched(&doors, state, door);
}

/* the screen transition when there is none (the scroll entry itself) */
static void volt_none(Mm1Transition *t, const OvlCamera *cam)
{
    ovl_none(t, cam);
}

/* the end of an event that needs no tidying up */
static void volt_end_nothing(Mm1Transition *t)
{
    (void)t;
}

/* ---- what the events set up ---- */

/* the events end with xor ax, ax: nothing more to do */
static void volt_no_more(Mm1Transition *t)
{
    ovl_answer(t, 0);
    REGS(flags_zc(1, 0));
}

/* a spark running to and fro at x, y between left and right, 12 a frame */
static void volt_spark_runs(Mm1Obj *o, uint16_t x, uint16_t y, uint16_t left, uint16_t right)
{
    o->flags |= OBJ_ACTIVE;
    o->damage = 2;
    o->frame = FR_SPARK;
    o->x = x;
    o->y = y;
    o->vx = -0x0C;
    o->spark_left = left;
    o->spark_right = right;
}

/* a spark that falls from a spout at x, y, thrown out at speed vx */
static void volt_spark_spouts(Mm1Obj *o, uint16_t x, int16_t vx, uint16_t y)
{
    o->flags |= OBJ_ACTIVE | OBJ_AGAIN;
    o->spout_x = x;
    o->spout_vx = (uint16_t)vx;
    o->spout_y = y;
}

/* a swinger at x, y facing face: its speeds vx, vy swing by sx, sy a frame; destroyed, it comes
   back `back` across */
static void volt_swinger_comes(Mm1Obj *o, uint8_t face, uint16_t x, uint16_t y, int16_t vx, int16_t vy,
                               int16_t sx, int16_t sy, int16_t back)
{
    o->flags |= OBJ_ACTIVE | OBJ_AGAIN;
    o->energy = 1;
    o->damage = 1;
    o->facing = face;
    o->frame = FR_SWINGER;
    o->x = x;
    o->y = y;
    o->vx = vx;
    o->vy = vy;
    o->swing_x = (uint16_t)sx;
    o->swing_y = (uint16_t)sy;
    o->swing_back = (uint16_t)back;
}

/* the runner at x, y, going round from start to end; its bolts' damage and frame */
static void volt_runner_comes(uint16_t x, uint16_t y, uint16_t start, uint16_t end)
{
    Mm1Obj *r = ovl_obj(RUNNER);
    r->flags |= OBJ_ACTIVE | OBJ_AGAIN;
    r->energy = 2;
    r->damage = 8;
    r->frame = FR_RUNNER;
    r->x = x;
    r->y = y;
    r->run_start = start;
    r->run_end = end;
    for (Mm1Obj *b = ovl_obj(BOLTS); b <= ovl_obj(BOLTS_LAST); b++) {
        b->damage = 4;
        b->frame = FR_BOLT;
    }
}

/* a dropper at x, y facing face, walking at vx, landing at height floor */
static void volt_dropper_comes(Mm1Obj *o, uint8_t face, uint16_t x, uint16_t y, int16_t vx, uint16_t floor)
{
    o->flags |= OBJ_ACTIVE;
    o->facing = face;
    o->energy = 1;
    o->damage = 2;
    o->frame = FR_DROPPER;
    o->x = x;
    o->y = y;
    o->vx = vx;
    o->dropper_floor = floor;
}

/* a walker at x, y walking at speed v */
static void volt_walker_comes(Mm1Obj *o, uint16_t x, uint16_t y, int16_t v)
{
    o->flags |= OBJ_ACTIVE;
    o->energy = 8;
    o->damage = 6;
    o->frame = FR_WALKER;
    o->x = x;
    o->y = y;
    o->walk_speed = v;
}

/* a hopper at x, y, turning back at left and right */
static void volt_hopper_comes(Mm1Obj *o, uint16_t x, uint16_t y, uint16_t left, uint16_t right)
{
    o->flags |= OBJ_ACTIVE;
    o->state = 0;
    o->vy = 0;
    o->energy = 1;
    o->damage = 4;
    o->frame = FR_HOPPER;
    o->x = x;
    o->y = y;
    o->hop_left = left;
    o->hop_right = right;
}

/* tiles that come and go by the script at script, the count going round at wrap */
static void volt_flash_starts(uint16_t script, uint8_t wrap)
{
    OvlFlash *f = volt_flash_vars();
    f->start = script;
    f->at = script;
    f->wrap = wrap;
    f->count = 0;
}

/* event at the start (run by the restart too): the flier and nine running sparks. No
   transition */
static void volt_first(Mm1Transition *t, const OvlCamera *cam)
{
    static const uint16_t sparks[9][4] = {      /* x, y, left, right */
        { 0x0AC, 0x090, 0x0A0, 0x1D8 }, { 0x21C, 0x090, 0x1E0, 0x39C }, { 0x638, 0x090, 0x560, 0x71C },
        { 0x2D0, 0x0C0, 0x1E0, 0x39C }, { 0x4A8, 0x0C0, 0x3A0, 0x55C }, { 0x7C8, 0x0C0, 0x720, 0x8A0 },
        { 0x1A8, 0x0F0, 0x0A0, 0x1D8 }, { 0x400, 0x0F0, 0x3A0, 0x55C }, { 0x578, 0x0F0, 0x560, 0x71C },
    };
    (void)cam;
    volt_event_end(t, A_END_FIRST);
    RESTART = A_RESTART_START;
    Mm1Obj *f = ovl_obj(FLIER);
    f->flags |= OBJ_ACTIVE | OBJ_AGAIN;
    f->energy = 4;
    f->damage = 4;
    f->facing = 0xFF;
    f->frame = FR_FLIER;
    f->x = 0x1E0;
    f->y = 0xA0;
    f->vy = 0;
    f->vx = 1;
    Mm1Obj *s = ovl_obj(SPARKS);
    for (int k = 0; k < 9; k++) volt_spark_runs(&s[k], sparks[k][0], sparks[k][1], sparks[k][2], sparks[k][3]);
    volt_no_more(t);
}

/* the end of the first event: the flier stops coming back, the sparks go */
static void volt_first_ends(Mm1Transition *t)
{
    (void)t;
    ovl_obj(FLIER)->flags &= ~OBJ_AGAIN;
    for (Mm1Obj *o = ovl_obj(SPARKS); o <= ovl_obj(SPARKS_LAST); o++) o->flags &= ~OBJ_ACTIVE;
    REGS(flags_zc(ovl_obj(SPARKS_LAST)->flags == 0, 0));
}

/* event (two doors): three swingers, and six sparks falling from spouts (if the swingers are not
   about already). No transition */
static void volt_swingers_come(Mm1Transition *t, const OvlCamera *cam)
{
    static const struct { uint16_t x; int16_t vx; uint16_t y; } spouts[6] = {
        { 0x9D2, -2, 0xC8 }, { 0x9E2, 2, 0xC8 }, { 0xA32, 4, 0xC8 },
        { 0xB6E, 2, 0xC2 }, { 0xBF0, -2, 0xC8 }, { 0xC42, 2, 0xD8 },
    };
    (void)cam;
    Mm1Obj *w = ovl_obj(SWINGERS), *s = ovl_obj(SPARKS);
    if (!(w->flags & OBJ_AGAIN)) {
        volt_event_end(t, A_END_SWINGERS);
        volt_swinger_comes(&w[0], 0xFF, 0xB80, 0x100, 6, 6, -2, 2, 0x280);
        volt_swinger_comes(&w[1], 0xFF, 0xB6C, 0x120, 0, -8, 2, -2, 0x280);
        volt_swinger_comes(&w[2], 0xFF, 0xB76, 0x11E, 8, 2, 2, -2, 0x280);
        for (int k = 0; k < 6; k++) volt_spark_spouts(&s[k], spouts[k].x, spouts[k].vx, spouts[k].y);
    }
    volt_no_more(t);
}

/* the end of that event (and of the tiles that come and go) */
static void volt_swingers_end(Mm1Transition *t)
{
    (void)t;
    for (Mm1Obj *o = ovl_obj(SWINGERS); o <= ovl_obj(SWINGERS_LAST); o++) o->flags &= ~(OBJ_ACTIVE | OBJ_AGAIN);
    Mm1Obj *s = ovl_obj(SPARKS);
    for (int k = 0; k < 6; k++) s[k].flags &= ~(OBJ_ACTIVE | OBJ_AGAIN);
    REGS(flags_zc(s[5].flags == 0, 0));
    volt_flash_vars()->at = 0;
}

/* event (two doors): the runner, and tiles that come and go and hurt, if the runner is not
   about already. No transition */
static void volt_runner_starts(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    if (!(ovl_obj(RUNNER)->flags & OBJ_AGAIN)) {
        volt_event_end(t, A_END_RUNNER);
        RESTART = A_RESTART_RUNNER;
        volt_runner_comes(0xBB8, 0x1A0, 0x8A8, 0xE68);
        volt_flash_starts(FLASH_FIRST, 0x1F);
        volt_flash_vars()->hurts = 1;
        volt_flash_vars()->damage = 1;
    }
    volt_no_more(t);
}

/* the end of that: the runner goes, the tiles stop */
static void volt_runner_ends(Mm1Transition *t)
{
    (void)t;
    Mm1Obj *r = ovl_obj(RUNNER);
    r->flags &= ~(OBJ_ACTIVE | OBJ_AGAIN);
    REGS(flags_zc(r->flags == 0, 0));
    volt_flash_vars()->at = 0;
}

/* a dropper's door: dropper k comes (walking left) if it is not about already; the first ends
   the event before. No transition */
static void volt_dropper_door(Mm1Transition *t, int k, uint16_t x)
{
    Mm1Obj *d = ovl_obj(DROPPERS) + k;
    if (!(d->flags & OBJ_ACTIVE)) {
        if (k == 0) volt_event_end(t, A_END_DROPPERS);
        volt_dropper_comes(d, 0xFF, x, 0x228, -4, 0x288);
    }
    volt_no_more(t);
}

/* events: the first of four droppers, and the others */
static void volt_dropper_a_comes(Mm1Transition *t, const OvlCamera *cam) { (void)cam; volt_dropper_door(t, 0, 0x990); }
static void volt_dropper_b_comes(Mm1Transition *t, const OvlCamera *cam) { (void)cam; volt_dropper_door(t, 1, 0xA60); }
static void volt_dropper_c_comes(Mm1Transition *t, const OvlCamera *cam) { (void)cam; volt_dropper_door(t, 2, 0xBF0); }
static void volt_dropper_d_comes(Mm1Transition *t, const OvlCamera *cam) { (void)cam; volt_dropper_door(t, 3, 0xCC1); }

/* the end of the droppers' event */
static void volt_droppers_end(Mm1Transition *t)
{
    (void)t;
    for (Mm1Obj *o = ovl_obj(DROPPERS); o <= ovl_obj(DROPPERS_LAST); o++) o->flags &= ~OBJ_ACTIVE;
    REGS(flags_zc(ovl_obj(DROPPERS_LAST)->flags == 0, 0));
}

/* event (two doors): three swingers further down (if they are not about already). No
   transition */
static void volt_low_swingers_come(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    Mm1Obj *w = ovl_obj(SWINGERS);
    if (!(w->flags & OBJ_AGAIN)) {
        volt_event_end(t, A_END_SWINGERS_LOW);
        volt_swinger_comes(&w[0], 0, 0xCAC, 0x30C, 6, 6, -2, 2, -0x1E0);
        volt_swinger_comes(&w[1], 0, 0xC98, 0x30C, 0, -8, 2, -2, -0x1E0);
        volt_swinger_comes(&w[2], 0, 0xCA2, 0x30C, 8, 2, 2, -2, -0x1E0);
    }
    volt_no_more(t);
}

/* dropper k comes down there, walking right, if it is not about already. No transition */
static void volt_low_dropper(Mm1Transition *t, int k, uint16_t x)
{
    Mm1Obj *d = ovl_obj(DROPPERS) + k;
    if (!(d->flags & OBJ_ACTIVE)) volt_dropper_comes(d, 0, x, 0x2C8, 4, 0x338);
    volt_no_more(t);
}

/* events: a dropper facing right, and another */
static void volt_dropper_e_comes(Mm1Transition *t, const OvlCamera *cam) { (void)cam; volt_low_dropper(t, 0, 0xC10); }
static void volt_dropper_f_comes(Mm1Transition *t, const OvlCamera *cam) { (void)cam; volt_low_dropper(t, 1, 0x9B0); }

/* the end of the lower swingers' event: they and two droppers go, two map tiles are put back,
   the block gets its energy back. The original puts the tiles through ds:si = the map with al,
   ah (which the event that ends it may answer with), and pushes di but pops si: si is left at
   di */
static void volt_low_swingers_end(Mm1Transition *t)
{
    for (Mm1Obj *o = ovl_obj(SWINGERS); o <= ovl_obj(SWINGERS_LAST); o++) o->flags &= ~(OBJ_ACTIVE | OBJ_AGAIN);
    Mm1Obj *d = ovl_obj(DROPPERS);
    d[0].flags &= ~OBJ_ACTIVE;
    d[1].flags &= ~OBJ_ACTIVE;
    REGS(flags_zc(d[1].flags == 0, 0));
    MAP8(LOW_TILE_A_AT) = LOW_TILE_A;
    MAP8(LOW_TILE_B_AT) = LOW_TILE_B;
    ((OvlBlock *)&C8(BLOCKS))->energy = 1;
    ovl_answer(t, LOW_TILE_B << 8 | LOW_TILE_A);    /* (as the original leaves them) */
    REGS(si = di);
}

/* event (two doors): tiles that come and go, harmless. No transition */
static void volt_flash_second(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    volt_event_end(t, A_END_FLASH);
    volt_flash_starts(FLASH_SECOND, 0x3F);
    volt_flash_vars()->hurts = 0;
    volt_no_more(t);
}

/* the end of that: the tiles stop */
static void volt_flash_ends(Mm1Transition *t)
{
    (void)t;
    volt_flash_vars()->at = 0;
}

/* event: the lower part, the runner again, four walkers, four hoppers. No transition */
static void volt_lower(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    volt_event_end(t, A_END_LOWER);
    RESTART = A_RESTART_LOWER;
    volt_runner_comes(0x200, 0x3B0, 0x80, 0x830);
    Mm1Obj *w = ovl_obj(WALKERS), *h = ovl_obj(HOPPERS);
    volt_walker_comes(&w[0], 0x8A8, 0x4B0, 0x0C);
    volt_walker_comes(&w[1], 0x590, 0x480, 8);
    volt_walker_comes(&w[2], 0x3A0, 0x480, 8);
    volt_walker_comes(&w[3], 0x120, 0x470, 8);
    volt_hopper_comes(&h[0], 0xA00, 0x4C0, 0x8E0, 0xB40);
    volt_hopper_comes(&h[1], 0x700, 0x480, 0x680, 0x760);
    volt_hopper_comes(&h[2], 0x480, 0x440, 0x430, 0x4D0);
    volt_hopper_comes(&h[3], 0x2C0, 0x430, 0x1F0, 0x2C0);
    volt_no_more(t);
}

/* the end of that */
static void volt_lower_ends(Mm1Transition *t)
{
    (void)t;
    ovl_obj(RUNNER)->flags &= ~(OBJ_ACTIVE | OBJ_AGAIN);
    for (Mm1Obj *o = ovl_obj(WALKERS); o <= ovl_obj(WALKERS_LAST); o++) o->flags &= ~OBJ_ACTIVE;
    for (Mm1Obj *o = ovl_obj(HOPPERS); o <= ovl_obj(HOPPERS_LAST); o++) o->flags &= ~OBJ_ACTIVE;
    REGS(flags_zc(ovl_obj(HOPPERS_LAST)->flags == 0, 0));
}

/* ---- the gates ---- */

/* the first step of a gate's event (after the event before has ended): the gate's tiles start
   at column col, and its sound (the answer as the touch gave it, or as the end left it;
   play_sound's flags) */
static void volt_gate_opens(uint16_t col)
{
    GATE_ROW = GATE_AT_ROW;
    GATE_COL = col;
    EVENT_STEP++;
    ovl_sound_keep_ax(SND_GATE);
}

/* event: the gate before the boss's corridor (overlay.h: ovl_gate_step) */
static void volt_gate_event(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    if (EVENT_STEP != 0) {
        ovl_gate_step(&gate, t);
        return;
    }
    volt_event_end(t, A_GATE_NOTHING);
    RESTART = A_RESTART_GATE;
    volt_gate_opens(GATE_AT_COL);
}

/* the end of the gate's event: nothing */
static void volt_gate_ends(Mm1Transition *t)
{
    (void)t;
}

/* Voltman comes in, his bolts and shots off */
static void volt_boss_comes(void)
{
    Mm1Obj *b = ovl_obj(BOSS), *s = ovl_obj(SHIELD);
    b->flags |= OBJ_ACTIVE;
    b->energy = 0x20;
    b->damage = 6;
    b->frame = FR_VOLTMAN;
    b->facing = 0xFF;
    b->x = 0x5F0;
    b->y = 0x32A;
    for (int k = 0; k < 6; k++) {
        s[k].damage = k < 4 ? 2 : 8;
        s[k].flags &= ~OBJ_ACTIVE;
    }
}

/* event: the boss's gate. Voltman comes in, the gate opens and shuts behind the player
   (overlay.h: ovl_gate_step); then past it the camera moves (the game waits): right to the next
   tile boundary from its x until it is at BOSS_ROOM_X, then up 8 a frame while its y is below
   BOSS_ROOM_Y; then it is over (1) */
static void volt_boss_gate_event(Mm1Transition *t, const OvlCamera *cam)
{
    if (EVENT_STEP == 0) {
        volt_event_end(t, A_END_BOSS);
        volt_boss_comes();
        volt_gate_opens(BOSS_GATE_COL);
        return;
    }
    if (ovl_gate_step(&gate, t)) return;
    if (cam->x < BOSS_ROOM_X) {
        ovl_answer_walk(t, SCREEN_CHANGING, (uint16_t)(((cam->x & 7) ^ 7) + 1), 0);
        REGS(flags_zc(0, 0));
        return;
    }
    ovl_answer(t, 1);
    REGS(flags_cmp(cam->y, BOSS_ROOM_Y));
    if (cam->y <= BOSS_ROOM_Y) return;
    ovl_answer_walk(t, SCREEN_CHANGING, 0, (uint16_t)-8);
}

/* the end of the boss's event: he goes */
static void volt_boss_ends(Mm1Transition *t)
{
    (void)t;
    Mm1Obj *b = ovl_obj(BOSS);
    b->flags &= ~OBJ_ACTIVE;
    REGS(flags_zc(b->flags == 0, 0));
}

/* ---- the tiles that come and go, drops, hits ---- */

/* the tiles that come and go */
static void volt_tiles_flash(void)
{
    ovl_flash_tiles(FLASH_VARS);
}

static void volt_drop(Mm1Obj *o)
{
    ovl_drop(&drops, o);
}

static OvlHit volt_hit(Mm1Obj *o, uint8_t kind)
{
    return ovl_collide_obj(o, kind);
}

/* les bx, the player: es:bx (as the original leaves them) */
static void volt_les_player(void)
{
    REGS(es = ovl_header()->player.seg);
    ovl_leaves_bx(ovl_header()->player.off);
}

/* ---- the flier ---- */

/* the flier is placed 140h right of the player at his height (Widescreen "Wide": and the view's
   extension, so it comes in from beyond the wider view), if it is to keep coming */
static void volt_flier_again(Mm1Obj *o)
{
    if (!(o->flags & OBJ_AGAIN)) return;
    Mm1Obj *pl = ovl_player();
    o->flags |= OBJ_ACTIVE;
    o->energy = 4;
    o->x = (uint16_t)(pl->x + 0x140 + mm1_view_extra());
    o->y = pl->y;
    ovl_leaves_ax(o->y);                            /* (as the original leaves it) */
}

/* the flier's frame: it flies left 4 a frame, its height swinging (the speed by vx every other
   frame, up to 7 either way), and comes again at the right when it is A0h behind the player (the
   screen's half; Wide: and the view's extension) or destroyed. The buster takes a unit a hit, Sonic and explosions destroy it */
static void volt_flier_moves(Mm1Obj *o)
{
    ovl_queue(o, o->frame, QUEUE_BACK);
    if (ovl_frozen(&drops)) return;
    if (o->energy == 0) {
        if (ovl_burst(&drops, o)) {
            volt_les_player();
            volt_flier_again(o);
        }
        return;
    }
    uint8_t a = ++o->anim;
    o->frame = !(a & 3) ? FR_FLIER + 2 * FRAME_SIZE : !(a & 2) ? FR_FLIER + FRAME_SIZE : FR_FLIER;
    o->x -= 4;
    if (!(a & 1)) {
        o->y += (uint16_t)o->vy;
        o->vy += o->vx;
        if (o->vy >= 7 || o->vy <= -7) {
            o->vy = o->vy >= 7 ? 7 : -7;
            o->vx = -o->vx;
        }
    }
    volt_les_player();
    uint16_t behind = (uint16_t)(ovl_player()->x - 0xA0 - mm1_view_extra());
    ovl_leaves_ax(behind);                          /* (as the original leaves it) */
    if (behind >= o->x) {
        volt_flier_again(o);
        return;
    }
    if (ovl_hit_sonic_kills_obj(o, volt_hit(o, HIT_SHOTS))) ovl_beaten(o);
}

/* the flier */
static void volt_flier_frame(void)
{
    OvlSaved s = ovl_enter();
    Mm1Obj *o = ovl_obj(FLIER);
    if (o->flags & OBJ_ACTIVE) volt_flier_moves(o);
    ovl_loop_end(FLIER, FLIER);
    ovl_leave(s);
}

/* ---- the walkers ---- */

/* hits on a tough enemy: explosions take two units, then as ovl_hit_sonic_kills_obj (the
   buster a unit a hit, Sonic destroys it). 1 if it is beaten */
static int volt_tough_beaten(Mm1Obj *o, OvlHit h)
{
    if (h.hits & HIT_BLAST) {
        int8_t e = (int8_t)o->energy;
        o->energy -= 2;
        if (e <= 2) return 1;
        h.hits &= ~HIT_BLAST;
        REGS(cl = h.hits);                          /* (as the original leaves it) */
    }
    return ovl_hit_sonic_kills_obj(o, h);
}

/* the walkers: walk at their speed, turning back at walls, humming every 16 frames on screen.
   Explosions take two units, the buster one a hit, Sonic destroys them */
static void volt_walkers_frame(void)
{
    OvlSaved s = ovl_enter();
    for (Mm1Obj *o = ovl_obj(WALKERS); o <= ovl_obj(WALKERS_LAST); o++) {
        if (!(o->flags & OBJ_ACTIVE)) continue;
        Mm1Queued q = ovl_queue(o, o->frame, QUEUE_BACK);
        if (ovl_frozen(&drops)) continue;
        ovl_leaves_bx(ovl_queue_pushf(&q));         /* (pushf, pop bx: the flags stay in bx) */
        if (o->energy == 0) { ovl_burst(&drops, o); continue; }
        uint8_t a = ++o->anim;
        if (!(a & 0x0F) && q.got == QS_QUEUED) {
            ovl_sound(SND_HUM);
            sh_sound_at(SND_HUM, o->x);
        }
        o->frame = (uint16_t)(FR_WALKER + (a & 4 ? FRAME_SIZE : 0) + (a & 8 ? 2 * FRAME_SIZE : 0));
        Mm1Move m = ovl_move_x(o, o->walk_speed);
        if (m.hit) {
            o->facing = ~o->facing;
            o->walk_speed = -o->walk_speed;
        }
        o->x += m.move;
        if (volt_tough_beaten(o, volt_hit(o, HIT_SHOTS | HIT_THROUGH))) ovl_beaten(o);
    }
    ovl_loop_end(WALKERS, WALKERS_LAST);
    ovl_leave(s);
}

/* ---- the runner and its bolts ---- */

/* the bolts: after their wait they fly (a sound as they start), and are gone off screen */
static void volt_bolts_fly(void)
{
    for (Mm1Obj *b = ovl_obj(BOLTS); b <= ovl_obj(BOLTS_LAST); b++) {
        if (!(b->flags & OBJ_ACTIVE)) continue;
        if (ovl_queue(b, b->frame, QUEUE_OPAQUE).got != QS_QUEUED) { b->flags &= ~OBJ_ACTIVE; continue; }
        if (ovl_frozen(&drops)) continue;
        uint8_t a = --b->anim;                      /* 2, 1, 0, round */
        if (a > 1) b->anim = 2;
        b->frame = a == 1 ? FR_BOLT + 2 * FRAME_SIZE : a == 0 ? FR_BOLT + FRAME_SIZE : FR_BOLT;
        ovl_leaves_ax(b->frame);                    /* (as the original leaves it) */
        if ((int8_t)--b->count >= 0) continue;     /* waiting */
        if (b->count == 0xFF) {
            ovl_sound(SND_THROW);
            sh_sound_at(SND_THROW, b->x);
        }
        b->x += (uint16_t)b->vx;
        b->y += (uint16_t)b->vy;
        volt_hit(b, 0);
    }
}

/* the runner throws its four bolts one after another from its place, their speed across from
   how far above the player it is */
static void volt_runner_throws(Mm1Obj *o)
{
    static const uint8_t wait[4] = { 1, 3, 5, 7 };
    static const int16_t vy[4] = { 0x0A, 0x0C, 0x0A, 6 };
    Mm1Obj *b = ovl_obj(BOLTS);
    uint16_t x = (uint16_t)(o->x - 8), y = (uint16_t)(o->y + 4);
    int16_t vx = (int16_t)(uint16_t)(y - ovl_player()->y) >> 4;
    for (int k = 0; k < 4; k++) {
        b[k].flags |= OBJ_ACTIVE;
        b[k].count = wait[k];
        b[k].anim = 2;
        b[k].x = x;
        b[k].y = y;
        vx += 4;
        b[k].vx = vx;
        b[k].vy = vy[k];
    }
}

/* the runner runs right 12 a frame from run_start to run_end, round and round; when the player
   is just ahead of it and no bolts are out it stops, and throws them. Explosions take two units,
   the buster one a hit, Sonic destroys it (and its bolts); destroyed, it runs on unseen, and
   comes back at run_start */
static void volt_runner_moves(Mm1Obj *o)
{
    int throwing = 0;
    REGS(si = RUNNER);                              /* (as the original has it) */
    if (o->flags & OBJ_ACTIVE) {
        ovl_queue(o, o->frame, QUEUE_OPAQUE);
        if (ovl_frozen(&drops)) return;
        if (o->energy == 0) {                       /* bursting, then gone (it will come again) */
            if ((int8_t)--o->timer < 0) {
                volt_drop(o);
                o->energy = 2;
            } else if (parity_even(o->timer)) o->frame -= FRAME_SIZE;
            return;
        }
        throwing = o->count != 0;
    } else if (!(o->flags & OBJ_AGAIN)) return;
    uint16_t frame, step;
    if (throwing) {                                 /* stopped: throwing */
        frame = parity_even(--o->count) ? FR_RUNNER : FR_RUNNER + FRAME_SIZE;
        if (o->count == 0x0D) volt_runner_throws(o);
        frame += 2 * FRAME_SIZE;
        step = 0;
    } else {
        step = 0x0C;
        frame = ++o->anim & 1 ? FR_RUNNER + FRAME_SIZE : FR_RUNNER;
    }
    o->frame = frame;
    uint16_t x = (uint16_t)(o->x + step);
    if (x >= o->run_end) {                          /* round to the start */
        x = o->run_start;
        if (o->flags & OBJ_AGAIN) o->flags |= OBJ_ACTIVE;
    }
    o->x = x;
    uint16_t px = ovl_player()->x;
    ovl_leaves_ax(x);                               /* (as the original leaves them, and les) */
    ovl_leaves_bx(frame);
    REGS(es = ovl_header()->player.seg);
    if (x <= px) {
        uint16_t ahead = (uint16_t)(x + 0x46);
        ovl_leaves_ax(ahead);
        if (ahead >= px) {                          /* the player is just ahead: stop and throw */
            Mm1Obj *b = ovl_obj(BOLTS);
            uint8_t out = b[0].flags | b[1].flags | b[2].flags | b[3].flags;
            REGS(al = out);
            if (!(out & OBJ_ACTIVE)) o->count = 0x0E;
        }
    }
    if (!(o->flags & OBJ_ACTIVE)) return;
    if (!ovl_hit_sonic_kills_obj(o, volt_hit(o, HIT_SHOTS))) return;
    ovl_beaten(o);
    for (Mm1Obj *b = ovl_obj(BOLTS); b <= ovl_obj(BOLTS_LAST); b++) b->flags &= ~OBJ_ACTIVE;
}

/* the runner and its bolts */
static void volt_runner_frame(void)
{
    OvlSaved s = ovl_enter();
    volt_bolts_fly();
    volt_runner_moves(ovl_obj(RUNNER));
    ovl_leave(s);
}

/* ---- the enemies the overlays share ---- */

/* the hoppers */
static void volt_hoppers_frame(void)
{
    ovl_hoppers(&drops, HOPPERS, HOPPERS_LAST, MOVE_X, FR_HOPPER, FR_HOPPER_HOP);
}

/* the swingers: their speeds swing, and they drift toward the player; one hit destroys them,
   and they come back */
static void volt_swingers_frame(void)
{
    ovl_swingers(&drops, SWINGERS, SWINGERS_LAST, FR_SWINGER);
}

/* ---- the sparks ---- */

/* the sparks. Running ones go to and fro at their speed between spark_left and spark_right;
   falling ones fall and, landed, start again from their spout. A sound when they turn or start
   again on screen. They can't be hurt */
static void volt_sparks_frame(void)
{
    OvlSaved s = ovl_enter();
    for (Mm1Obj *o = ovl_obj(SPARKS); o <= ovl_obj(SPARKS_LAST); o++) {
        if (!(o->flags & OBJ_ACTIVE)) continue;
        Mm1Queued q = ovl_queue(o, o->frame, QUEUE_FRONT);
        if (ovl_frozen(&drops)) continue;
        o->frame = ++o->anim & 1 ? FR_SPARK + FRAME_SIZE : FR_SPARK;
        if (!(o->flags & OBJ_AGAIN)) {              /* running */
            o->x += (uint16_t)o->vx;
            if (o->x > o->spark_right || o->x <= o->spark_left) {
                o->vx = -o->vx;
                if (q.got == QS_QUEUED) {
                    ovl_sound(SND_SPARK);
                    sh_sound_at(SND_SPARK, o->x);
                }
            }
            volt_hit(o, 0);
            continue;
        }
        o->x += (uint16_t)o->vx;                    /* falling */
        Mm1Move m = ovl_move_y(o, 0, 0, PULL_JUMP);
        o->y += m.move;
        ovl_leaves_bx(ovl_queue_pushf(&q));         /* (pushf after the queue, pop bx: the flags stay in bx) */
        if (m.hit == 0) {
            volt_hit(o, 0);
            continue;
        }
        o->x = o->spout_x;                          /* landed: again from the spout */
        o->y = o->spout_y;
        o->vx = (int16_t)o->spout_vx;
        o->vy = -6;
        ovl_leaves_ax(o->spout_vx);                 /* (as the original leaves it) */
        if (q.got == QS_QUEUED) {
            ovl_sound(SND_SPARK);
            sh_sound_at(SND_SPARK, o->x);
        }
    }
    ovl_loop_end(SPARKS, SPARKS_LAST);
    ovl_leave(s);
}

/* ---- the droppers, the boss, the items ---- */

/* the droppers: fall 8 a frame down to their floor, then walk 4 a frame, turning at walls; one
   hit destroys them */
static void volt_droppers_frame(void)
{
    ovl_droppers(&drops, DROPPERS, DROPPERS_LAST, FR_DROPPER_WALK);
}

static const OvlVoltman voltman = { BOSS, SHIELD, FR_VOLTMAN, FR_VOLT_BOLT, 0, 0 };

/* Voltman (overlay.h: ovl_voltman). Beaten: the frame is over, where he was */
static OvlFrame volt_boss_frame(void)
{
    return ovl_voltman(&drops, &voltman);
}

/* the items */
static void volt_items_frame(void)
{
    ovl_update_items(ITEMS, ITEMS_DROPPED, ITEMS_LAST, SCREEN_STATE);
}

/* the enemies' frame, with the screen state and the camera's tile. The boss's, last, says
   whether it is over */
static OvlFrame volt_stage_frame(uint8_t screen, uint16_t col, uint16_t row)
{
    C8(SCREEN_STATE) = screen;
    volt_flash_vars()->cam_col = col;
    volt_flash_vars()->cam_row = row;
    volt_rand_next();
    volt_tiles_flash();
    volt_flier_frame();
    volt_walkers_frame();
    volt_runner_frame();
    volt_hoppers_frame();
    volt_swingers_frame();
    volt_sparks_frame();
    volt_droppers_frame();
    volt_items_frame();
    return volt_boss_frame();
}

/* ---- restarts and the start ---- */

/* set the far pointer the original calls one of its own events through */
static void volt_self_call(uint16_t event)
{
    C16(SELF_CALL + 2) = OVL_SEG;
    C16(SELF_CALL) = event;
}

/* after a death before the runner: the first event again (its flags: xor ax, ax), the start */
static OvlStart volt_again_at_start(void)
{
    volt_self_call(A_FIRST);
    Mm1Transition again;
    volt_first(&again, NULL);
    return (OvlStart){ 2, 4 };
}

/* after a death past the runner's door: the event running ends, it runs again */
static OvlStart volt_again_at_runner(void)
{
    Mm1Transition again;
    ovl_run_end(EVENT_END, &again);
    volt_self_call(A_RUNNER);
    volt_runner_starts(&again, NULL);
    return (OvlStart){ 0xD8, 0x19 };
}

/* after a death in the lower part: it starts again */
static OvlStart volt_again_lower(void)
{
    volt_self_call(A_LOWER);
    Mm1Transition again;
    volt_lower(&again, NULL);
    return (OvlStart){ 0xD7, 0x3B };
}

/* after a death past the gate: the event running ends (its flags); the start is column 3Bh,
   row 2Ch */
static OvlStart volt_again_at_gate(void)
{
    Mm1Transition none;
    volt_event_end(&none, A_GATE_NOTHING);
    return (OvlStart){ 0x3B, 0x2C };
}

/* the stage starts afresh: gravity for the items, sparks, hoppers and boss, no tiles coming
   and going, the first event, and its items placed */
static void volt_setup(void)
{
    static const struct { int k; uint16_t frame, x, y; } placed[] = {
        { 4, IT_KIND5, 0x7A0, 0x3F0 }, { 5, IT_KIND1, 0x790, 0x3F0 }, { 6, IT_KIND3, 0x580, 0x3D0 },
        { 7, IT_KIND2, 0x890, 0x3B0 }, { 8, IT_KIND3, 0xB70, 0x260 },
    };
    Mm1Obj *it = ovl_obj(ITEMS);
    for (Mm1Obj *o = it; o < ovl_obj(ITEMS_LAST); o++) o->phys |= PHYS_GRAVITY;
    for (Mm1Obj *o = ovl_obj(SPARKS); o <= ovl_obj(SPARKS_LAST); o++) o->phys |= PHYS_GRAVITY;
    for (Mm1Obj *o = ovl_obj(HOPPERS); o <= ovl_obj(HOPPERS_LAST); o++) o->phys |= PHYS_GRAVITY;
    ovl_obj(BOSS)->phys |= PHYS_GRAVITY;
    volt_flash_vars()->at = 0;
    volt_again_at_start();
    for (int k = 0; k < 5; k++) {
        Mm1Obj *o = &it[placed[k].k];
        o->flags |= OBJ_ACTIVE;
        o->frame = placed[k].frame;
        o->x = placed[k].x;
        o->y = placed[k].y;
    }
}

/* where the player starts: afresh, with its items placed; or after a death (RESTART, after or
   al, al) */
static OvlStart volt_start(int afresh)
{
    if (!afresh) {
        REGS(flags_zc(1, 0));
        return ovl_run_restart(RESTART);
    }
    volt_setup();
    REGS(flags_zc(0, 0));
    return (OvlStart){ 2, 4 };
}

#if GAME_LIFT
/* ---- the rig's wrappers ---- */

// @lift 2FB0:0C16 near overlay=VOLT plain=volt_rand_next
/* next random number in ax. dx kept */
void volt_rand(void)
{
    ovl_rand(SEED);
}

// @lift 2FB0:0C28 far overlay=VOLT plain=volt_breaks
/* can weapon ax break the block at map offset di: cf */
void volt_can_break(void)
{
    ovl_break_regs(volt_breaks);
}

// @lift 2FB0:0C56 far overlay=VOLT plain=volt_touched
/* the player touches door tile dx: its event (al, bx) */
void volt_touch(void)
{
    ovl_touch_regs(volt_touched);
}

// @lift 2FB0:0C84 far overlay=VOLT plain=volt_none
void volt_no_transition(void)
{
    ovl_event_regs(volt_none);
}

// @lift 2FB0:0C87 near overlay=VOLT plain=volt_end_nothing
void volt_nothing(void)
{
    ovl_end_regs(volt_end_nothing);
}

// @lift 2FB0:0C88 far overlay=VOLT plain=volt_first
void volt_first_event(void)
{
    ovl_event_regs(volt_first);
}

// @lift 2FB0:0EBF near overlay=VOLT plain=volt_first_ends
void volt_end_first(void)
{
    ovl_end_regs(volt_first_ends);
}

// @lift 2FB0:0EFC far overlay=VOLT plain=volt_swingers_come
void volt_swingers_event(void)
{
    ovl_event_regs(volt_swingers_come);
}

// @lift 2FB0:10A8 near overlay=VOLT plain=volt_swingers_end
void volt_end_swingers(void)
{
    ovl_end_regs(volt_swingers_end);
}

// @lift 2FB0:10E6 far overlay=VOLT plain=volt_runner_starts
void volt_runner_event(void)
{
    ovl_event_regs(volt_runner_starts);
}

// @lift 2FB0:1196 near overlay=VOLT plain=volt_runner_ends
void volt_end_runner(void)
{
    ovl_end_regs(volt_runner_ends);
}

// @lift 2FB0:11A4 far overlay=VOLT plain=volt_dropper_a_comes
void volt_dropper_a(void)
{
    ovl_event_regs(volt_dropper_a_comes);
}

// @lift 2FB0:11F6 far overlay=VOLT plain=volt_dropper_b_comes
void volt_dropper_b(void)
{
    ovl_event_regs(volt_dropper_b_comes);
}

// @lift 2FB0:123C far overlay=VOLT plain=volt_dropper_c_comes
void volt_dropper_c(void)
{
    ovl_event_regs(volt_dropper_c_comes);
}

// @lift 2FB0:1282 far overlay=VOLT plain=volt_dropper_d_comes
void volt_dropper_d(void)
{
    ovl_event_regs(volt_dropper_d_comes);
}

// @lift 2FB0:12C8 near overlay=VOLT plain=volt_droppers_end
void volt_end_droppers(void)
{
    ovl_end_regs(volt_droppers_end);
}

// @lift 2FB0:12E1 far overlay=VOLT plain=volt_low_swingers_come
void volt_swingers_low_event(void)
{
    ovl_event_regs(volt_low_swingers_come);
}

// @lift 2FB0:13EB far overlay=VOLT plain=volt_dropper_e_comes
void volt_dropper_e(void)
{
    ovl_event_regs(volt_dropper_e_comes);
}

// @lift 2FB0:1431 far overlay=VOLT plain=volt_dropper_f_comes
void volt_dropper_f(void)
{
    ovl_event_regs(volt_dropper_f_comes);
}

// @lift 2FB0:1477 near overlay=VOLT plain=volt_low_swingers_end
void volt_end_swingers_low(void)
{
    ovl_end_regs(volt_low_swingers_end);
}

// @lift 2FB0:14B1 far overlay=VOLT plain=volt_flash_second
void volt_flash_event(void)
{
    ovl_event_regs(volt_flash_second);
}

// @lift 2FB0:14E0 near overlay=VOLT plain=volt_flash_ends
void volt_end_flash(void)
{
    ovl_end_regs(volt_flash_ends);
}

// @lift 2FB0:14E8 far overlay=VOLT plain=volt_lower
void volt_lower_event(void)
{
    ovl_event_regs(volt_lower);
}

// @lift 2FB0:172B near overlay=VOLT plain=volt_lower_ends
void volt_end_lower(void)
{
    ovl_end_regs(volt_lower_ends);
}

// @lift 2FB0:1762 far overlay=VOLT plain=volt_gate_event
void volt_gate(void)
{
    ovl_event_regs(volt_gate_event);
}

// @lift 2FB0:1837 near overlay=VOLT plain=volt_gate_ends
void volt_gate_nothing(void)
{
    ovl_end_regs(volt_gate_ends);
}

// @lift 2FB0:1838 far overlay=VOLT plain=volt_boss_gate_event
void volt_boss_gate(void)
{
    ovl_event_regs(volt_boss_gate_event);
}

// @lift 2FB0:19A9 near overlay=VOLT plain=volt_boss_ends
void volt_end_boss(void)
{
    ovl_end_regs(volt_boss_ends);
}

// @lift 2FB0:19B0 near overlay=VOLT plain=volt_tiles_flash
void volt_flash_tiles(void)
{
    volt_tiles_flash();
}

// @lift 2FB0:1A7C near overlay=VOLT plain=volt_drop
/* enemy si is gone: maybe it leaves an item */
void volt_drop_item(void)
{
    volt_drop(ovl_obj(si));
}

// @lift 2FB0:1ADC near overlay=VOLT plain=volt_hit
/* object si against the player and his shots (ah = what it is): cl, ah */
void volt_collide(void)
{
    volt_hit(ovl_obj(si), ah);
}

// @lift 2FB0:1B02 near overlay=VOLT plain=volt_flier_frame
void volt_flier(void)
{
    volt_flier_frame();
}

// @lift 2FB0:1BF3 near overlay=VOLT plain=volt_walkers_frame
void volt_walkers(void)
{
    volt_walkers_frame();
}

// @lift 2FB0:1CC0 near overlay=VOLT plain=volt_runner_frame
void volt_runner(void)
{
    volt_runner_frame();
}

// @lift 2FB0:1EEA near overlay=VOLT plain=volt_hoppers_frame
void volt_hoppers(void)
{
    volt_hoppers_frame();
}

// @lift 2FB0:1FE4 near overlay=VOLT plain=volt_swingers_frame
void volt_swingers(void)
{
    volt_swingers_frame();
}

// @lift 2FB0:20AF near overlay=VOLT plain=volt_sparks_frame
void volt_sparks(void)
{
    volt_sparks_frame();
}

// @lift 2FB0:2168 near overlay=VOLT plain=volt_droppers_frame
void volt_droppers(void)
{
    volt_droppers_frame();
}

// @lift 2FB0:2204 near overlay=VOLT plain=volt_boss_frame
/* beaten: cf set, ax, bx = where he was */
void volt_boss(void)
{
    volt_boss_frame();
}

// @lift 2FB0:24F9 near overlay=VOLT plain=volt_items_frame
void volt_update_items(void)
{
    volt_items_frame();
}

// @lift 2FB0:2595 far overlay=VOLT plain=volt_stage_frame
/* the enemies' frame: al = the screen state, bx, cx = the camera's tile. Returns cf set when
   the boss is beaten, ax, bx = where */
void volt_enemies(void)
{
    ovl_enemies_regs(volt_stage_frame);
}

// @lift 2FB0:25C5 near overlay=VOLT plain=volt_again_at_start
void volt_restart_start(void)
{
    ovl_restart_regs(volt_again_at_start);
}

// @lift 2FB0:25DD near overlay=VOLT plain=volt_again_at_runner
void volt_restart_runner(void)
{
    ovl_restart_regs(volt_again_at_runner);
}

// @lift 2FB0:25FA near overlay=VOLT plain=volt_again_lower
void volt_restart_lower(void)
{
    ovl_restart_regs(volt_again_lower);
}

// @lift 2FB0:2612 near overlay=VOLT plain=volt_again_at_gate
void volt_restart_gate(void)
{
    ovl_restart_regs(volt_again_at_gate);
}

// @lift 2FB0:2625 far overlay=VOLT plain=volt_start
/* where the player starts (ax = column, bx = row). al != 0: the stage starts afresh */
void volt_start_position(void)
{
    ovl_start_regs(volt_start);
}
#endif /* GAME_LIFT */

/* ---- the routines the game and the overlay reach by their offset (overlay_common.c) ---- */
const OvlRoutine ovl_volt_routines[] = {
    { .off = 0x0C28, .can_break = volt_breaks },
    { .off = 0x0C56, .touch = volt_touched },
    { .off = 0x0C84, .event = volt_none },
    { .off = 0x0C87, .end = volt_end_nothing },
    { .off = 0x0C88, .event = volt_first },
    { .off = 0x0EBF, .end = volt_first_ends },
    { .off = 0x0EFC, .event = volt_swingers_come },
    { .off = 0x10A8, .end = volt_swingers_end },
    { .off = 0x10E6, .event = volt_runner_starts },
    { .off = 0x1196, .end = volt_runner_ends },
    { .off = 0x11A4, .event = volt_dropper_a_comes },
    { .off = 0x11F6, .event = volt_dropper_b_comes },
    { .off = 0x123C, .event = volt_dropper_c_comes },
    { .off = 0x1282, .event = volt_dropper_d_comes },
    { .off = 0x12C8, .end = volt_droppers_end },
    { .off = 0x12E1, .event = volt_low_swingers_come },
    { .off = 0x13EB, .event = volt_dropper_e_comes },
    { .off = 0x1431, .event = volt_dropper_f_comes },
    { .off = 0x1477, .end = volt_low_swingers_end },
    { .off = 0x14B1, .event = volt_flash_second },
    { .off = 0x14E0, .end = volt_flash_ends },
    { .off = 0x14E8, .event = volt_lower },
    { .off = 0x172B, .end = volt_lower_ends },
    { .off = 0x1762, .event = volt_gate_event },
    { .off = 0x1837, .end = volt_gate_ends },
    { .off = 0x1838, .event = volt_boss_gate_event },
    { .off = 0x19A9, .end = volt_boss_ends },
    { .off = 0x2595, .enemies = volt_stage_frame },
    { .off = 0x25C5, .restart = volt_again_at_start },
    { .off = 0x25DD, .restart = volt_again_at_runner },
    { .off = 0x25FA, .restart = volt_again_lower },
    { .off = 0x2612, .restart = volt_again_at_gate },
    { .off = 0x2625, .start = volt_start },
    { .off = 0 },
};
