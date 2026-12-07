/* overlay_wily.c - Mega Man (MM1): WILEY.BIN, Dr. Wily's stage. It brings back enemies from the
 * other stages (hoppers, swingers, droppers, the carrier, vents) with a sniper and a turret of its
 * own, and the three bosses again behind gates: each, beaten, bursts and opens the way on (an
 * exit gate the player is walked through). Last comes Wily's machine, which walks to and fro
 * firing three shots; it takes two beatings (a stronger second body), then bursts into pieces and
 * the stage is over. Source: decomp/mm1/overlays/WILEY.ASM.
 *
 * Plain C (overlay.h, docs/CONVERTING.md): each routine is a static function with parameters
 * and results. The game reaches the entries (the start, can break, touch, the enemies' frame,
 * and the events and no transition as the screen transition), the overlay its events' ends
 * through EVENT_END and the restarts through RESTART: they are in the table at the end, by their
 * offset. The @lift functions are the rig's (#if GAME_LIFT). */
#include "overlay.h"

/* the overlay's objects */
#define ITEMS           0x04A0          /* items: 04A0-04F4 dropped, to 059C placed */
#define ITEMS_DROPPED   0x04F4
#define ITEMS_LAST      0x059C
#define HOPPERS         0x05B8          /* four hoppers */
#define HOPPERS_LAST    0x060C
#define SONICMAN        0x0628
#define WAVES           0x0644          /* his three sonic waves */
#define SWINGERS        0x0698          /* three swingers */
#define SWINGERS_LAST   0x06D0
#define DROPPERS        0x06EC          /* three droppers */
#define DROPPERS_LAST   0x0724
#define VOLTMAN         0x0740
#define SHIELD          0x075C          /* his shield's four bolts (also the explosion's pieces, drawn) */
#define CARRIER         0x0804          /* flies across with a bomb */
#define CARRIER_BOMB    0x0820          /* its bomb, then the four pieces it bursts into */
#define VENTS           0x0890          /* four vents */
#define VENTS_LAST      0x08E4
#define VENT_SHOTS      0x0900          /* two lots of three */
#define DYNA_BOMB       0x09A8          /* Dynaman's bomb */
#define DYNAMAN         0x09C4
#define SHOTS           0x09E0          /* three shots: the sniper's, the turret's and Wily's */
#define SHOTS_LAST      0x0A18
#define TURRET          0x0A34
#define SNIPER          0x0A50
#define MACHINE         0x0A6C          /* Wily's machine */
/* tables */
#define DOOR_TILES      0x0A88          /* map offsets of the door tiles, FFFFh at the end */
#define DOOR_EVENTS     0x0AC4          /* the routine for each */
/* variables */
#define SEED            0x0B00
#define NEXT_DROP       0x0B02          /* the item slot the next drop goes in */
#define EVENT_END       C16(0x0B04)     /* routine that ends the event running now */
#define RESTART         C16(0x0B06)     /* routine that sets things up again after a death */
#define WILY_DONE       C8(0x0B08)      /* set when the machine's pieces have flown: the end */
#define WILY_PHASE      C8(0x0B09)      /* how often the machine has been beaten (0-2) */
#define BURST_TIME      C16(0x0B0A)     /* the machine bursting: counts down from 30h */
#define BURST_FRAME     CS16(0x0B0C)    /* the pieces' frame, 2 to 0 round */
#define PIECES          0x0B0E          /* the eight pieces (WilyPieces) */
#define PENDING_AT      0x0B4E          /* door tile that runs next with none touched (1-4) */
#define PENDING         C16(PENDING_AT)
#define EVENT_STEP_AT   0x0B50
#define EVENT_STEP      C8(EVENT_STEP_AT)
#define SCREEN_STATE    0x0B51          /* as the game gave it to the enemies */
#define GATE_COL_AT     0x0B52          /* the gate's tile being drawn: map column, row */
#define GATE_ROW_AT     0x0B54
#define GATE_COL        C16(GATE_COL_AT)
#define GATE_ROW        C16(GATE_ROW_AT)
#define HOPPER_MOVE     0x0B56          /* a hopper's move this frame: across, up */
#define CAM_TILE_X      C16(0x0B5A)     /* the camera's tile, as the game gave it to the enemies */
#define CAM_TILE_Y      C16(0x0B5C)

/* routines the variables point at */
enum { A_NO_TRANSITION = 0x0BAD, A_NOTHING = 0x0BB0, A_END_FIRST = 0x0E4F, A_END_SONIC = 0x10C1,
       A_END_MIDDLE = 0x12EA, A_END_VOLT = 0x15A7, A_END_CARRIER = 0x1758, A_END_DYNA = 0x19CB,
       A_END_GUNS = 0x1BF5, A_END_WILY = 0x1E19, A_RESTART_START = 0x3121, A_RESTART_WILY = 0x3134 };

/* frames */
#define FR_HOPPER       0x011C          /* standing, hopping */
#define FR_HOPPER_HOP   0x012E
#define FR_SONICMAN_A   0x0188          /* falling (two frames), rising */
#define FR_SONICMAN_B   0x019A
#define FR_SONICMAN_RISE 0x01AC
#define FR_SWINGER      0x01BE
#define FR_DROPPER      0x01E2          /* falling; walking (and +12h) */
#define FR_DROPPER_WALK 0x01F4
#define FR_VOLTMAN      0x0218
#define FR_BOLT         0x024E
#define FR_CARRIER      0x02BA
#define FR_CARRIER_BOMB 0x02DE
#define FR_VENT         0x0338
#define FR_VENT_SHOT    0x0380
#define FR_DYNA_BOMB    0x03A4
#define FR_DYNAMAN      0x03B6
#define FR_SHOT         0x03DA          /* the guns' shots */
#define FR_TURRET       0x03EC          /* shut, open */
#define FR_TURRET_OPEN  0x03FE
#define FR_SNIPER       0x0410          /* crouched, standing */
#define FR_SNIPER_UP    0x0422
#define FR_MACHINE      0x0434          /* walking, to FR_MACHINE_LAST */
#define FR_MACHINE_LAST 0x046A
#define FR_MACHINE_TOP  0x047C          /* the upper part: the first body's, the second's */
#define FR_MACHINE_TOP2 0x048E
/* an enemy's own words: where the hoppers turn back; the droppers' floor; how the swingers'
   speeds swing and where they come back; where the carrier comes again */
#define lim_right       var[0]
#define lim_left        var[1]
#define drop_floor      var[2]
#define swing_back      var[0]
#define swing_x         var[1]
#define swing_y         var[3]
#define again_at        var[1]

#define SND_HIT_MACHINE 7               /* the machine beaten */
#define SND_SHOT        SND_THROW       /* the guns fire */

/* the machine's explosion: eight pieces' places and (fixed) speeds */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW WilyPieces { uint16_t x[8], y[8]; int16_t vx[8], vy[8]; } WilyPieces;
GAME_VIEW_END
_Static_assert(sizeof(WilyPieces) == 0x40, "WilyPieces");
static inline WilyPieces *wily_pieces(void) { return (WilyPieces *)&C8(PIECES); }

static const OvlDrops wily_drops = { SEED, NEXT_DROP, ITEMS, ITEMS_DROPPED, SCREEN_STATE };
static const OvlDoors wily_doors = { DOOR_TILES, DOOR_EVENTS, A_NO_TRANSITION, EVENT_STEP_AT };

/* end the event running now (its routine at EVENT_END, which may change the answer), and say
   what ends the next */
static void wily_event_end(Mm1Transition *t, uint16_t next)
{
    ovl_run_end(EVENT_END, t);
    EVENT_END = next;
}

/* events that set things up answer 0: nothing more to do (xor ax, ax) */
static void wily_no_more(Mm1Transition *t)
{
    ovl_answer(t, 0);
    REGS(flags_zc(1, 0));
}

/* ---- random numbers, blocks, doors ---- */

static uint16_t wily_rand_next(void)
{
    return ovl_rand_next(SEED);
}

/* can a weapon break a block? There are none here */
static int wily_breaks(uint16_t arm, uint16_t at)
{
    (void)arm; (void)at;
    return 0;
}

/* the player touches a door tile: its event. With none, the pending tile (a beaten boss's way
   on, or Dynaman's bomb landed) */
static Mm1Touched wily_touched(uint8_t state, uint16_t door)
{
    if (door == 0) {
        door = PENDING;
        REGS(dx = door);
    }
    return ovl_touched(&wily_doors, state, door);
}

/* the screen transition when there is none (the scroll entry itself) */
static void wily_none(Mm1Transition *t, const OvlCamera *cam)
{
    ovl_none(t, cam);
}

/* the end of an event that needs no tidying up */
static void wily_end_nothing(Mm1Transition *t)
{
    (void)t;
}

/* ---- what the events set up ---- */

/* place item slot k: frame (its kind), at x, y */
static void wily_place_item(int k, uint16_t frame, uint16_t x, uint16_t y)
{
    Mm1Obj *it = ovl_obj(ITEMS) + k;
    it->flags |= OBJ_ACTIVE;
    it->frame = frame;
    it->x = x;
    it->y = y;
}

/* the three shots are ready to be fired (their frame and damage) */
static void wily_arm_shots(void)
{
    for (Mm1Obj *o = ovl_obj(SHOTS); o <= ovl_obj(SHOTS_LAST); o++) {
        o->frame = FR_SHOT;
        o->damage = 2;
    }
}

/* the sniper with energy at x, y, facing face; and its shots */
static void wily_arm_sniper(uint8_t energy, uint8_t face, uint16_t x, uint16_t y)
{
    Mm1Obj *o = ovl_obj(SNIPER);
    o->flags |= OBJ_ACTIVE;
    o->energy = energy;
    o->damage = 4;
    o->facing = face;
    o->x = x;
    o->y = y;
    wily_arm_shots();
}

/* the sniper at x, y, facing face, resting a while first */
static void wily_sniper_comes(uint8_t face, uint16_t x, uint16_t y)
{
    wily_arm_sniper(1, face, x, y);
    ovl_obj(SNIPER)->anim = 4;
}

/* the turret at x, y; and its shots */
static void wily_arm_turret(uint16_t x, uint16_t y)
{
    Mm1Obj *o = ovl_obj(TURRET);
    o->flags |= OBJ_ACTIVE;
    o->energy = 4;
    o->damage = 4;
    o->facing = 0;
    o->x = x;
    o->y = y;
    wily_arm_shots();
}

/* the shots go (the flags of the last one's) */
static void wily_end_shots(void)
{
    for (Mm1Obj *o = ovl_obj(SHOTS); o <= ovl_obj(SHOTS_LAST); o++) o->flags &= ~OBJ_ACTIVE;
    REGS(flags_zc(ovl_obj(SHOTS_LAST)->flags == 0, 0));
}

/* the first step of a gate's event: where its tiles go; the gate's sound (the answer as the
   touch gave it, or as the end left it; play_sound's flags) */
static void wily_gate_starts(uint16_t col, uint16_t row)
{
    GATE_ROW = row;
    GATE_COL = col;
    EVENT_STEP++;
    ovl_sound_keep_ax(SND_GATE);
}

/* how the camera is walked after a gate: across, down, until it is over */
typedef struct { int over; uint16_t across, down; } WilyWalk;

/* the answer of a walk: the game waits, the scroll across, down (the flags of the neg or inc
   that made it) */
static void wily_walk_answer(Mm1Transition *t, WilyWalk w)
{
    ovl_answer_walk(t, SCREEN_CHANGING, w.across, w.down);
    REGS(flags_zc(0, ((w.across | w.down) & 0x8000) != 0));
}

/* a tile boundary back: 1-8 pixels */
static uint16_t wily_back_to_boundary(uint16_t v)
{
    return (v & 7) ? v & 7 : 8;
}

/* to the next tile boundary on: 1-8 pixels */
static uint16_t wily_on_to_boundary(uint16_t v)
{
    return (uint16_t)(((v & 7) ^ 7) + 1);
}

/* after a boss's gate the camera is walked right to the next tile boundary while its x is short
   of right_of, then up while its y is past below */
static WilyWalk wily_walk_right_up(uint16_t cam_x, uint16_t cam_y, uint16_t right_of, uint16_t below)
{
    if (cam_x < right_of) return (WilyWalk){ 0, wily_on_to_boundary(cam_x), 0 };
    if (cam_y > below) return (WilyWalk){ 0, 0, (uint16_t)-wily_on_to_boundary(cam_y) };
    return (WilyWalk){ 1, 0, 0 };
}

/* the gate event's answer past the gate: the walk, or 1, over (the flags of cmp cam_y, below) */
static void wily_walk_or_over(Mm1Transition *t, WilyWalk w, uint16_t cam_y, uint16_t below)
{
    if (!w.over) {
        wily_walk_answer(t, w);
        return;
    }
    ovl_answer(t, 1);
    REGS(flags_cmp(cam_y, below));
    (void)cam_y; (void)below;
}

/* a beaten boss's exit gate (door tiles 1-3) */
typedef struct {
    uint16_t boss;
    uint16_t col, row;          /* where its tiles start */
    uint8_t tile;               /* its tiles opening: tile, tile + 1 */
    uint16_t bottom;            /* the camera is walked down to here */
    uint16_t map_a, map_b;      /* the map's tiles at the way back: shut after, open at the end */
    uint8_t shut, open;
    int bolts_off;              /* Voltman's: his shield's bolts go when it opens */
} WilyExit;

static const WilyExit wily_exit_sonic = { SONICMAN, 0xA9, 0x11, 5, 0xA0, 0x0D29, 0x0DF1, 6, 4, 0 };
static const WilyExit wily_exit_volt = { VOLTMAN, 0x14, 0x1F, 2, 0x180, 0x1784, 0x184C, 3, 1, 1 };
static const WilyExit wily_exit_dyna = { DYNAMAN, 0xB0, 0x2F, 0x0B, 0x280, 0x24A0, 0x2568, 0x0C, 0x0A, 0 };

/* the exit gate's first step: its tiles start, a sound */
static void wily_exit_begins(const WilyExit *e)
{
    GATE_ROW = e->row;
    GATE_COL = e->col;
    if (e->bolts_off)
        for (Mm1Obj *o = ovl_obj(SHIELD); o < ovl_obj(SHIELD) + 4; o++) o->flags &= ~OBJ_ACTIVE;
    EVENT_STEP++;
    ovl_sound_keep_ax(SND_GATE);
}

/* opened, the player is walked until he is A0h right of the camera's x, then down while its y
   is short of the exit's bottom. Then the map tiles of the way back become shut, and the pending
   tile is done */
static WilyWalk wily_exit_walk(const WilyExit *e, uint16_t cam_x, uint16_t cam_y)
{
    uint16_t d = (uint16_t)(ovl_player()->x - cam_x);
    if (d > 0xA0) return (WilyWalk){ 0, wily_on_to_boundary(d), 0 };
    if (d < 0xA0) return (WilyWalk){ 0, (uint16_t)-wily_back_to_boundary(d), 0 };
    if (cam_y < e->bottom) return (WilyWalk){ 0, 0, wily_on_to_boundary(cam_y) };
    MAP8(e->map_a) = e->shut;
    MAP8(e->map_b) = e->shut;
    PENDING = 0;
    return (WilyWalk){ 1, 0, 0 };
}

/* an exit gate's event. It opens (the gate's tiles), then the walk, then 0: over */
static void wily_exit_event(const WilyExit *e, Mm1Transition *t, const OvlCamera *cam)
{
    if (EVENT_STEP == 0) {
        wily_exit_begins(e);
        return;
    }
    if (EVENT_STEP < 4) {
        const Gate g = { EVENT_STEP_AT, GATE_COL_AT, GATE_ROW_AT, e->tile, (uint8_t)(e->tile + 1),
                         (uint8_t)(e->tile + 1), e->tile, (uint8_t)(e->tile - 1), 8 };
        ovl_gate_step(&g, t);
        return;
    }
    WilyWalk w = wily_exit_walk(e, cam->x, cam->y);
    if (!w.over) {
        wily_walk_answer(t, w);
        return;
    }
    ovl_answer(t, 0);
    REGS(bx = ovl_header()->map.off; flags_zc(1, 0));      /* (as the original leaves it) */
}

/* the end of a boss's part: he goes, the map tiles of his way back become open (al left at it) */
static void wily_exit_ends(const WilyExit *e, Mm1Transition *t)
{
    Mm1Obj *b = ovl_obj(e->boss);
    b->flags &= ~OBJ_ACTIVE;
    MAP8(e->map_a) = e->open;
    MAP8(e->map_b) = e->open;
    t->state = e->open;
    REGS(al = e->open; flags_zc(b->flags == 0, 0));
}

/* the gates' variables and tiles (opening even, odd, odd; closing even, odd), the player walked
   8 right or left */
static const Gate wily_gate_first = { EVENT_STEP_AT, GATE_COL_AT, GATE_ROW_AT, 8, 9, 9, 8, 7, 8 };
static const Gate wily_gate_sonic = { EVENT_STEP_AT, GATE_COL_AT, GATE_ROW_AT, 5, 6, 6, 5, 4, 8 };
static const Gate wily_gate_volt = { EVENT_STEP_AT, GATE_COL_AT, GATE_ROW_AT, 2, 3, 3, 2, 1, 0xFFF8 };
static const Gate wily_gate_dyna = { EVENT_STEP_AT, GATE_COL_AT, GATE_ROW_AT, 0x0B, 0x0C, 0x0C, 0x0B, 0x0A, 8 };
static const Gate wily_gate_wily = { EVENT_STEP_AT, GATE_COL_AT, GATE_ROW_AT, 0x0E, 0x0F, 0x0F, 0x0E, 0x0D, 0xFFF8 };

/* event: the gate at the start */
static void wily_first_gate_event(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    if (EVENT_STEP == 0) {
        wily_event_end(t, A_END_FIRST);
        RESTART = A_RESTART_START;
        wily_gate_starts(0x0E, 7);
        return;
    }
    ovl_gate_step(&wily_gate_first, t);
}

/* hopper o at x (if it is not about already) */
static void wily_hopper_wakes(Mm1Obj *o, uint16_t x)
{
    if (o->flags & OBJ_ACTIVE) return;
    o->flags |= OBJ_ACTIVE;
    o->anim = 5;
    o->energy = 1;
    o->damage = 4;
    o->facing = 0xFF;
    o->frame = FR_HOPPER;
    o->x = x;
    o->y = 0x7C;
    o->lim_left = 0xF0;
    o->lim_right = 0x840;
    o->state = 0;
    o->vy = 0;
}

/* events: the four hoppers, one each */
static void wily_hopper_a_wakes(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    wily_hopper_wakes(ovl_obj(HOPPERS), 0x220);
    wily_no_more(t);
}

static void wily_hopper_b_wakes(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    wily_hopper_wakes(ovl_obj(HOPPERS) + 1, 0x3C0);
    wily_no_more(t);
}

static void wily_hopper_c_wakes(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    wily_hopper_wakes(ovl_obj(HOPPERS) + 2, 0x560);
    wily_no_more(t);
}

static void wily_hopper_d_wakes(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    wily_hopper_wakes(ovl_obj(HOPPERS_LAST), 0x6E0);
    wily_no_more(t);
}

/* event: the sniper on the first ledge (if it is not about already) */
static void wily_sniper_first_comes(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    if (!(ovl_obj(SNIPER)->flags & OBJ_ACTIVE)) wily_sniper_comes(0xFF, 0x890, 0x7A);
    wily_no_more(t);
}

/* the end of the first part: the hoppers, the sniper and its shots go */
static void wily_first_ends(Mm1Transition *t)
{
    (void)t;
    for (Mm1Obj *o = ovl_obj(HOPPERS); o <= ovl_obj(HOPPERS_LAST); o++) o->flags &= ~OBJ_ACTIVE;
    ovl_obj(SNIPER)->flags &= ~OBJ_ACTIVE;
    wily_end_shots();
}

/* Sonicman's gate's first step: he comes in again (his waves not out), with two items */
static void wily_sonicman_comes(Mm1Transition *t)
{
    wily_event_end(t, A_END_SONIC);
    Mm1Obj *b = ovl_obj(SONICMAN), *w = ovl_obj(WAVES);
    b->flags |= OBJ_ACTIVE;
    b->energy = 0x20;
    b->damage = 6;
    b->frame = FR_SONICMAN_A;
    b->facing = 0xFF;
    b->x = 0xA80;
    b->y = 0x108;
    b->vy = -2;
    w->flags &= ~OBJ_ACTIVE;
    w->anim = 0x40;
    wily_place_item(4, IT_KIND3, 0xB60, 0x70);
    wily_place_item(5, IT_KIND5, 0xB80, 0x70);
    wily_gate_starts(0x96, 0x11);
}

/* event: Sonicman's gate. He comes in again; after the gate the camera is walked right, then
   up; then 1 */
static void wily_sonic_gate_event(Mm1Transition *t, const OvlCamera *cam)
{
    if (EVENT_STEP == 0) {
        wily_sonicman_comes(t);
        return;
    }
    if (ovl_gate_step(&wily_gate_sonic, t)) return;
    wily_walk_or_over(t, wily_walk_right_up(cam->x, cam->y, 0x960, 0x70), cam->y, 0x70);
}

/* door tile 1, Sonicman beaten: his exit gate; its end: he goes, his exit is open */
static void wily_sonic_exit_event(Mm1Transition *t, const OvlCamera *cam)
{
    wily_exit_event(&wily_exit_sonic, t, cam);
}

static void wily_sonic_ends(Mm1Transition *t)
{
    wily_exit_ends(&wily_exit_sonic, t);
}

/* event: three swingers */
static void wily_swingers_come(Mm1Transition *t, const OvlCamera *cam)
{
    static const struct { uint16_t x, y; int16_t vx, vy, sx, sy; } at[3] = {
        { 0x9C0, 0x1C0, 6, 6, -2, 2 },
        { 0x9AC, 0x1E0, 0, -8, 2, -2 },
        { 0x9B6, 0x1DE, 8, 2, 2, -2 },
    };
    (void)cam;
    wily_event_end(t, A_END_MIDDLE);
    for (int k = 0; k < 3; k++) {
        Mm1Obj *o = ovl_obj(SWINGERS) + k;
        o->flags |= OBJ_ACTIVE | OBJ_AGAIN;
        o->energy = 1;
        o->damage = 1;
        o->frame = FR_SWINGER;
        o->x = at[k].x;
        o->y = at[k].y;
        o->vx = at[k].vx;
        o->vy = at[k].vy;
        o->swing_x = (uint16_t)at[k].sx;
        o->swing_y = (uint16_t)at[k].sy;
        o->swing_back = 0xFE20;
    }
    wily_no_more(t);
}

/* event: the sniper on the way down */
static void wily_sniper_down_comes(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    wily_event_end(t, A_END_MIDDLE);
    wily_sniper_comes(0, 0x720, 0x1FA);
    wily_no_more(t);
}

/* dropper o at x (if it is not about already) */
static void wily_dropper_wakes(Mm1Obj *o, uint16_t x)
{
    if (o->flags & OBJ_ACTIVE) return;
    o->flags |= OBJ_ACTIVE;
    o->energy = 1;
    o->damage = 2;
    o->frame = FR_DROPPER;
    o->x = x;
    o->y = 0x198;
    o->vx = 4;
    o->drop_floor = 0x1F8;
}

/* events: the three droppers, one each */
static void wily_dropper_a_wakes(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    wily_dropper_wakes(ovl_obj(DROPPERS), 0x360);
    wily_no_more(t);
}

static void wily_dropper_b_wakes(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    wily_dropper_wakes(ovl_obj(DROPPERS) + 1, 0x460);
    wily_no_more(t);
}

static void wily_dropper_c_wakes(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    wily_dropper_wakes(ovl_obj(DROPPERS_LAST), 0x540);
    wily_no_more(t);
}

/* the end of the middle part: the swingers stop coming back, the droppers, the sniper and the
   shots go */
static void wily_middle_ends(Mm1Transition *t)
{
    (void)t;
    for (Mm1Obj *o = ovl_obj(SWINGERS); o <= ovl_obj(SWINGERS_LAST); o++) o->flags &= ~OBJ_AGAIN;
    for (Mm1Obj *o = ovl_obj(DROPPERS); o <= ovl_obj(DROPPERS_LAST); o++) o->flags &= ~OBJ_ACTIVE;
    ovl_obj(SNIPER)->flags &= ~OBJ_ACTIVE;
    wily_end_shots();
}

/* Voltman's gate's first step: the swingers go; he comes in again without his shield (with
   two items) */
static void wily_voltman_comes(Mm1Transition *t)
{
    wily_event_end(t, A_END_VOLT);
    for (Mm1Obj *o = ovl_obj(SWINGERS); o <= ovl_obj(SWINGERS_LAST); o++) o->flags &= ~(OBJ_ACTIVE | OBJ_AGAIN);
    Mm1Obj *b = ovl_obj(VOLTMAN);
    b->flags |= OBJ_ACTIVE;
    b->energy = 0x20;
    b->damage = 6;
    b->frame = FR_VOLTMAN;
    b->facing = 0;
    b->state = 0;
    b->count = 0;
    b->x = 0x180;
    b->y = 0x1EA;
    for (Mm1Obj *o = ovl_obj(SHIELD); o < ovl_obj(SHIELD) + 4; o++) o->flags &= ~OBJ_ACTIVE;
    wily_place_item(4, IT_KIND3, 0xE0, 0x1F0);
    wily_place_item(5, IT_KIND5, 0x100, 0x1F0);
    wily_gate_starts(0x27, 0x1F);
}

/* past Voltman's gate the camera is walked left to the next tile boundary while its x is past
   140h, then up while its y is past 150h */
static WilyWalk wily_walk_left_up(uint16_t cam_x, uint16_t cam_y)
{
    if (cam_x > 0x140) return (WilyWalk){ 0, (uint16_t)-wily_back_to_boundary(cam_x), 0 };
    if (cam_y > 0x150) return (WilyWalk){ 0, 0, (uint16_t)-wily_back_to_boundary(cam_y) };
    return (WilyWalk){ 1, 0, 0 };
}

/* event: Voltman's gate (the player goes through it leftwards). He comes in again; after the
   gate the camera is walked left, then up; then 1 */
static void wily_volt_gate_event(Mm1Transition *t, const OvlCamera *cam)
{
    if (EVENT_STEP == 0) {
        wily_voltman_comes(t);
        return;
    }
    if (ovl_gate_step(&wily_gate_volt, t)) return;
    wily_walk_or_over(t, wily_walk_left_up(cam->x, cam->y), cam->y, 0x150);
}

/* door tile 2, Voltman beaten: his exit gate; its end: he goes, his exit is open */
static void wily_volt_exit_event(Mm1Transition *t, const OvlCamera *cam)
{
    wily_exit_event(&wily_exit_volt, t, cam);
}

static void wily_volt_ends(Mm1Transition *t)
{
    wily_exit_ends(&wily_exit_volt, t);
}

/* event: the carrier with its bomb, flying left */
static void wily_carrier_comes(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    wily_event_end(t, A_END_CARRIER);
    Mm1Obj *c = ovl_obj(CARRIER), *b = ovl_obj(CARRIER_BOMB);
    c->flags |= OBJ_ACTIVE | OBJ_AGAIN;
    c->energy = 2;
    c->damage = 2;
    c->facing = 0xFF;
    c->frame = FR_CARRIER;
    c->x = 0x280;
    c->y = 0x260;
    c->vx = -8;
    c->again_at = 0x1E0;
    b->flags |= OBJ_ACTIVE;
    b->damage = 4;
    b->frame = FR_CARRIER_BOMB;
    b->x = 0x280;
    b->y = 0x26C;
    b->vx = -8;
    b->vy = 0;
    wily_no_more(t);
}

/* event: the sniper below the carrier (the event before ended, but its end routine kept) */
static void wily_sniper_low_comes(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    ovl_run_end(EVENT_END, t);
    wily_sniper_comes(0xFF, 0x540, 0x2DA);
    wily_no_more(t);
}

/* event: the sniper further on, and four vents, each first after its wait (the event before
   ended, its end routine kept) */
static void wily_vents_come(Mm1Transition *t, const OvlCamera *cam)
{
    static const struct { uint16_t x; uint8_t wait; } at[4] = { { 0x760, 1 }, { 0x7C0, 0x20 }, { 0x820, 0x10 }, { 0x880, 0x30 } };
    (void)cam;
    ovl_run_end(EVENT_END, t);
    wily_sniper_comes(0xFF, 0x6C0, 0x2DA);
    for (int k = 0; k < 4; k++) {
        Mm1Obj *o = ovl_obj(VENTS) + k;
        o->flags |= OBJ_AGAIN;
        o->x = at[k].x;
        o->y = 0x2F0;
        o->count = at[k].wait;
    }
    wily_no_more(t);
}

/* the end of that part: the carrier stops coming again, the vents, the sniper and the shots go */
static void wily_carrier_ends(Mm1Transition *t)
{
    (void)t;
    ovl_obj(CARRIER)->flags &= ~OBJ_AGAIN;
    for (Mm1Obj *o = ovl_obj(VENTS); o <= ovl_obj(VENTS_LAST); o++) o->flags &= ~(OBJ_ACTIVE | OBJ_AGAIN);
    ovl_obj(SNIPER)->flags &= ~OBJ_ACTIVE;
    wily_end_shots();
}

/* Dynaman's gate's first step: he comes in again (with two items) */
static void wily_dynaman_comes(Mm1Transition *t)
{
    wily_event_end(t, A_END_DYNA);
    Mm1Obj *b = ovl_obj(DYNAMAN), *bomb = ovl_obj(DYNA_BOMB);
    b->flags |= OBJ_ACTIVE;
    b->energy = 0x20;
    b->damage = 4;
    b->frame = FR_DYNAMAN;
    b->facing = 0xFF;
    b->x = 0xAE0;
    b->y = 0x2EC;
    bomb->damage = 4;
    bomb->frame = FR_DYNA_BOMB;
    wily_place_item(4, IT_KIND3, 0xB80, 0x300);
    wily_place_item(5, IT_KIND5, 0xBA4, 0x300);
    wily_gate_starts(0x9D, 0x2F);
}

/* event: Dynaman's gate. He comes in again; after the gate the camera is walked right, then
   up; then 1 */
static void wily_dyna_gate_event(Mm1Transition *t, const OvlCamera *cam)
{
    if (EVENT_STEP == 0) {
        wily_dynaman_comes(t);
        return;
    }
    if (ovl_gate_step(&wily_gate_dyna, t)) return;
    wily_walk_or_over(t, wily_walk_right_up(cam->x, cam->y, 0x9D0, 0x250), cam->y, 0x250);
}

/* door tile 3, Dynaman beaten: his exit gate; its end: he goes, his exit is open */
static void wily_dyna_exit_event(Mm1Transition *t, const OvlCamera *cam)
{
    wily_exit_event(&wily_exit_dyna, t, cam);
}

static void wily_dyna_ends(Mm1Transition *t)
{
    wily_exit_ends(&wily_exit_dyna, t);
}

/* door tile 4: Dynaman's bomb has landed. The answer: TOUCH_BLOWS_UP, the bomb (cx:dx, which
   the game blows up; flags as the touch's search left them: found) */
static void wily_bomb_lands(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    PENDING = 0;
    ovl_answer(t, TOUCH_BLOWS_UP);
    t->down = OVL_SEG;                              /* (Mm1Touched: seg, off) */
    t->row = DYNA_BOMB;
    REGS(cx = OVL_SEG; dx = DYNA_BOMB; flags_zc(1, 0));
}

/* event: the turret, and six items */
static void wily_turret_comes(Mm1Transition *t, const OvlCamera *cam)
{
    static const struct { uint16_t frame, x, y; } placed[6] = {
        { IT_KIND3, 0x3F0, 0x350 }, { IT_KIND5, 0x3E0, 0x380 }, { IT_KIND3, 0x430, 0x370 },
        { IT_KIND5, 0x490, 0x350 }, { IT_KIND3, 0x490, 0x380 }, { IT_KIND5, 0x4B0, 0x380 },
    };
    (void)cam;
    wily_event_end(t, A_END_GUNS);
    wily_arm_turret(0xA80, 0x3B0);
    for (int k = 0; k < 6; k++) wily_place_item(4 + k, placed[k].frame, placed[k].x, placed[k].y);
    wily_no_more(t);
}

/* event: the turret goes, the sniper comes (the first place) */
static void wily_guns_a_turn(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    ovl_obj(TURRET)->flags &= ~OBJ_ACTIVE;
    wily_arm_sniper(4, 0, 0x920, 0x3BA);
    wily_no_more(t);
}

/* event: the sniper goes, the turret comes again */
static void wily_guns_b_turn(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    ovl_obj(SNIPER)->flags &= ~OBJ_ACTIVE;
    wily_arm_turret(0x790, 0x3B0);
    wily_no_more(t);
}

/* event: the turret goes, the sniper comes (the second place) */
static void wily_guns_c_turn(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    ovl_obj(TURRET)->flags &= ~OBJ_ACTIVE;
    wily_arm_sniper(4, 0, 0x5B0, 0x3BA);
    wily_no_more(t);
}

/* the end of that part: the sniper, the turret and the shots go */
static void wily_guns_end(Mm1Transition *t)
{
    (void)t;
    ovl_obj(SNIPER)->flags &= ~OBJ_ACTIVE;
    ovl_obj(TURRET)->flags &= ~OBJ_ACTIVE;
    wily_end_shots();
}

/* event: the gate before Wily's room (the player goes through leftwards). Past it, 0 */
static void wily_last_gate_event(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    if (EVENT_STEP == 0) {
        wily_event_end(t, A_END_WILY);
        RESTART = A_RESTART_WILY;
        wily_gate_starts(0x4E, 0x3B);
        return;
    }
    if (!ovl_gate_step(&wily_gate_wily, t)) REGS(flags_zc(1, 0));
}

/* the gate into Wily's room's first step: his machine comes in (and its shots) */
static void wily_machine_comes(void)
{
    Mm1Obj *m = ovl_obj(MACHINE);
    m->flags |= OBJ_ACTIVE;
    m->energy = 0x20;
    m->damage = 8;
    m->facing = 0;
    m->frame = FR_MACHINE;
    m->x = 0x220;
    m->y = 0x3B4;
    m->var[1] = 0x140;                              /* (never read) */
    wily_arm_shots();
    WILY_PHASE = 0;
    wily_gate_starts(0x32, 0x3B);
}

/* event: the gate into Wily's room. His machine comes in (and its shots). Past it, 0 */
static void wily_machine_gate_event(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    if (EVENT_STEP == 0) {
        wily_machine_comes();
        return;
    }
    if (!ovl_gate_step(&wily_gate_wily, t)) REGS(flags_zc(1, 0));
}

/* the end of Wily's part: the machine and the shots go */
static void wily_wily_ends(Mm1Transition *t)
{
    (void)t;
    ovl_obj(MACHINE)->flags &= ~OBJ_ACTIVE;
    wily_end_shots();
}

/* ---- hits ---- */

static OvlHit wily_hit(Mm1Obj *o, uint8_t kind)
{
    return ovl_collide_obj(o, kind);
}

/* ---- the enemies ---- */

static void wily_hoppers_frame(void)
{
    ovl_hoppers(&wily_drops, HOPPERS, HOPPERS_LAST, HOPPER_MOVE, FR_HOPPER, FR_HOPPER_HOP);
}

static const OvlSonicman wily_sonicman_vars = { SONICMAN, WAVES, FR_SONICMAN_RISE, FR_SONICMAN_A, FR_SONICMAN_B,
                                                0xC8, 0x108, 0xD4, 0, PENDING_AT, 1 };

/* Sonicman again; beaten, door tile 1 (his exit) */
static void wily_sonicman_frame(void)
{
    ovl_sonicman(&wily_drops, &wily_sonicman_vars);
}

static void wily_swingers_frame(void)
{
    ovl_swingers(&wily_drops, SWINGERS, SWINGERS_LAST, FR_SWINGER);
}

static void wily_droppers_frame(void)
{
    ovl_droppers(&wily_drops, DROPPERS, DROPPERS_LAST, FR_DROPPER_WALK);
}

static const OvlVoltman wily_voltman_vars = { VOLTMAN, SHIELD, FR_VOLTMAN, FR_BOLT, PENDING_AT, 2 };

/* Voltman again; beaten, door tile 2 (his exit) */
static void wily_voltman_frame(void)
{
    ovl_voltman(&wily_drops, &wily_voltman_vars);
}

static const OvlCarrier wily_carrier_vars = { CARRIER, CARRIER_BOMB, FR_CARRIER, FR_CARRIER_BOMB };

static void wily_carrier_frame(void)
{
    ovl_carrier(&wily_drops, &wily_carrier_vars);
}

static const OvlVents wily_vents_vars = { VENTS, VENTS_LAST, VENT_SHOTS, FR_VENT, 0x40, FR_VENT_SHOT };

static void wily_vents_frame(void)
{
    ovl_vents(&wily_drops, &wily_vents_vars);
}

static const OvlDynaman wily_dynaman_vars = { DYNAMAN, DYNA_BOMB, FR_DYNAMAN, PENDING_AT, 4, 3 };

/* Dynaman again; his bomb landed is door tile 4; beaten, door tile 3 (his exit) */
static void wily_dynaman_frame(void)
{
    ovl_dynaman(&wily_drops, &wily_dynaman_vars);
}

/* shot o fired from x, y at speed vx, vy */
static void wily_fire(Mm1Obj *o, uint16_t x, uint16_t y, int16_t vx, int16_t vy)
{
    o->flags |= OBJ_ACTIVE;
    o->x = x;
    o->y = y;
    o->vx = vx;
    o->vy = vy;
}

/* a gun draws itself and, with no energy left, bursts. 1 if it is to do no more */
static int wily_gun_drawn(Mm1Obj *o)
{
    ovl_queue(o, o->frame, QUEUE_BACK | QUEUE_OPAQUE);
    if (ovl_frozen(&wily_drops)) return 1;
    if (o->energy == 0) {
        ovl_burst(&wily_drops, o);
        return 1;
    }
    return 0;
}

/* the sniper, crouched, faces the player; when he comes within 80h in front of it it stands
   (8 frames) and halfway fires three shots spreading out; then it rests 30h frames */
static void wily_sniper_aims(Mm1Obj *o)
{
    o->frame = FR_SNIPER;
    if (o->anim != 0) {                             /* resting */
        o->anim--;
        return;
    }
    uint16_t px = ovl_player()->x;
    int behind = o->x >= px;
    o->facing = behind ? 0xFF : 0;
    if (o->count == 0) {
        uint16_t from = (uint16_t)(o->x - (behind ? 0x80 : 0));
        if (from <= px && (uint16_t)(from + 0x80) >= px) o->count = 8;
        return;
    }
    o->frame = FR_SNIPER_UP;
    if (--o->count == 0) {
        o->anim = 0x30;
        return;
    }
    if (o->count != 4) return;
    ovl_sound(SND_SHOT);
    sh_sound_at(SND_SHOT, o->x);
    Mm1Obj *s = ovl_obj(SHOTS);
    wily_fire(&s[0], o->x, o->y, 6, -3);
    wily_fire(&s[1], o->x, o->y, 8, 0);
    wily_fire(&s[2], o->x, o->y, 6, 3);
    if (o->facing & 0x80)
        for (int k = 0; k < 3; k++) s[k].vx = (int16_t)-s[k].vx;
}

/* the sniper: crouched, it faces the player, and when he comes within 80h in front of it it
   stands (8 frames) and halfway fires three shots spreading out (a sound); then it rests 30h
   frames. Any hit destroys it */
static void wily_sniper_frame(void)
{
    OvlSaved s = ovl_enter();
    Mm1Obj *o = ovl_obj(SNIPER);
    REGS(si = SNIPER);                              /* (as the original has it) */
    if ((o->flags & OBJ_ACTIVE) && !wily_gun_drawn(o)) {
        wily_sniper_aims(o);
        if (wily_hit(o, HIT_SHOTS | HIT_THROUGH).hits) ovl_beaten(o);    /* any hit destroys it */
    }
    ovl_leave(s);
}

/* the turret faces the player; every 40h frames it opens and fires three shots, one after the
   other, straight at him (a sound each) */
static void wily_turret_aims(Mm1Obj *o)
{
    static const uint8_t when[3] = { 0x2E, 0x36, 0x3E };
    int16_t vx = 0x0C, muzzle = 0x10;
    if (o->x >= ovl_player()->x) {
        vx = (int16_t)-vx;
        muzzle = (int16_t)-muzzle;
    }
    o->facing = (uint8_t)((uint16_t)vx >> 8);
    uint16_t mx = (uint16_t)(o->x + muzzle);        /* the shots start at its muzzle */
    o->frame = FR_TURRET;
    uint8_t t = ++o->anim & 0x3F;
    if (t < 0x2A) return;
    o->frame = FR_TURRET_OPEN;
    for (int k = 0; k < 3; k++) {
        if (t != when[k]) continue;
        wily_fire(ovl_obj(SHOTS) + k, mx, o->y, vx, 0);
        ovl_sound(SND_SHOT);
        sh_sound_at(SND_SHOT, mx);
    }
}

/* the turret: faces the player; every 40h frames it opens and fires three shots, one after the
   other, straight at him (a sound each). Only open can it be hit: explosions and Sonic destroy
   it, the buster takes a unit a hit, Volt and Dyna do nothing */
static void wily_turret_frame(void)
{
    OvlSaved s = ovl_enter();
    Mm1Obj *o = ovl_obj(TURRET);
    REGS(si = TURRET);                              /* (as the original has it) */
    if ((o->flags & OBJ_ACTIVE) && !wily_gun_drawn(o)) {
        wily_turret_aims(o);
        OvlHit h = wily_hit(o, HIT_SHOTS | HIT_THROUGH);
        if (o->frame == FR_TURRET_OPEN && ovl_hit_sonic_kills_obj(o, h)) ovl_beaten(o);    /* only open */
    }
    ovl_leave(s);
}

/* the guns' shots: they fly straight, and are gone off screen */
static void wily_shots_frame(void)
{
    OvlSaved s = ovl_enter();
    for (Mm1Obj *o = ovl_obj(SHOTS); o <= ovl_obj(SHOTS_LAST); o++) {
        if (!(o->flags & OBJ_ACTIVE)) continue;
        if (ovl_queue(o, o->frame, QUEUE_BACK | QUEUE_OPAQUE).got != QS_QUEUED) {   /* off screen: gone */
            o->flags &= ~OBJ_ACTIVE;
            continue;
        }
        if (ovl_frozen(&wily_drops)) continue;
        o->x += o->vx;
        o->y += o->vy;
        wily_hit(o, 0);
    }
    ovl_loop_end(SHOTS, SHOTS_LAST);
    ovl_leave(s);
}

/* the machine bursting (30h frames from a beating): eight pieces fly out from it, drawn with the
   explosion's frames (in Voltman's first shield slot). After the second beating, when they are
   done, Wily is beaten */
static void wily_explosion_frame(void)
{
    OvlSaved s = ovl_enter();
    if (BURST_TIME == 0) {
        if (WILY_PHASE == 2) WILY_DONE++;
        goto done;
    }
    WilyPieces *p = wily_pieces();
    if (BURST_TIME == 0x30) {                       /* they start where the machine is */
        Mm1Obj *m = ovl_obj(MACHINE);
        for (int k = 0; k < 8; k++) {
            p->x[k] = m->x;
            p->y[k] = m->y;
        }
        BURST_FRAME = 2;
    }
    Mm1Obj *shown = ovl_obj(SHIELD);                /* each piece drawn through this object */
    uint16_t frame = BURST_FRAME == 2 ? FR_BURST - 2 * FRAME_SIZE : BURST_FRAME == 1 ? FR_BURST - FRAME_SIZE : FR_BURST;
    for (int k = 7; k >= 0; k--) {
        shown->x = p->x[k] += (uint16_t)p->vx[k];
        shown->y = p->y[k] += (uint16_t)p->vy[k];
        ovl_queue(shown, frame, QUEUE_OPAQUE);
    }
    REGS(si = 0xFFFE);                              /* (as the original leaves it) */
    BURST_TIME--;
    if (--BURST_FRAME < 0) BURST_FRAME = 2;
done:
    ovl_leave(s);
}

/* the machine walks 3 a frame, toward the player but not past 100h-340h, and every 40h frames
   fires three shots (down, straight, up) */
static void wily_machine_walks(Mm1Obj *m)
{
    uint16_t frame = m->frame;                      /* the next frame every 4 */
    if ((++m->anim & 3) == 0) {
        frame += FRAME_SIZE;
        if (frame > FR_MACHINE_LAST) frame = FR_MACHINE;
    }
    m->frame = frame;
    uint16_t px = ovl_player()->x;
    uint16_t at = (uint16_t)(m->x + 0x40);
    if (at < 0x100 || at < px) m->facing = 0;
    else if ((uint16_t)(at - 0x80) > 0x2C0 || (uint16_t)(at - 0x80) > px) m->facing = 0xFF;
    int16_t step = (m->facing & 0x80) ? -3 : 3;
    m->x += (uint16_t)step;
    uint16_t step8 = (uint16_t)(step * 8);
    uint32_t sum = (uint32_t)m->x + step8;
    uint16_t mx = (uint16_t)sum;                    /* the shots start 8 steps on, */
    int16_t vx = (int16_t)(step8 >> 1 | (sum >> 16) << 15);     /* at 4 steps a frame (rcr: the add's carry) */
    uint16_t my = (uint16_t)(m->y + 0x12);
    uint8_t t = ++m->count & 0x3F;
    Mm1Obj *s = ovl_obj(SHOTS);
    if (t == 0x2E) { wily_fire(&s[0], mx, my, vx, 2); ovl_sound(SND_SHOT); sh_sound_at(SND_SHOT, mx); }
    if (t == 0x36) { wily_fire(&s[1], mx, my, vx, 0); ovl_sound(SND_SHOT); sh_sound_at(SND_SHOT, mx); }
    if (t == 0x3F) { wily_fire(&s[2], mx, my, vx, -2); ovl_sound(SND_SHOT); sh_sound_at(SND_SHOT, mx); }
}

/* shots that hit the machine: explosions take four units; the buster one a hit; Sonic six (then
   two), Volt and Dyna two (then eight). 1 if it is beaten. (The original counts the weapon down
   in ah, and leaves cl, al and cx as it counts them) */
static int wily_machine_hurt(Mm1Obj *m, OvlHit h)
{
    uint8_t n = h.hits;
    if (n == 0) return 0;
    if (n & HIT_BLAST) {
        int8_t e = (int8_t)m->energy;
        m->energy -= 4;
        if (e <= 4) return 1;
        n &= ~HIT_BLAST;
        REGS(cl = n);                               /* (as the original leaves it) */
        if (n == 0) return 0;
    }
    uint8_t dmg = 1;                                /* the buster */
    uint8_t arm = (uint8_t)(h.arm - 1);
    if (!(arm & 0x80)) {
        dmg = WILY_PHASE == 0 ? 6 : 2;              /* Sonic */
        if (!(--arm & 0x80)) dmg = WILY_PHASE == 0 ? 2 : 8;
    }
    ovl_leaves_ah(arm);                             /* (as the original leaves them) */
    REGS(al = dmg);
    uint16_t left = n;                              /* a hit at a time, until beaten */
    for (;;) {
        int8_t e = (int8_t)m->energy;
        m->energy -= dmg;
        if (e <= (int8_t)dmg) break;
        if (--left == 0) break;
    }
    REGS(cx = left);
    return left != 0;
}

/* Wily's machine: its body and the upper part (its second, stronger, after the first beating),
   its energy bar. It walks 3 a frame, toward the player but not past 100h-340h, and every 40h
   frames fires three shots (down, straight, up). Explosions take four units; the buster one a
   hit; Sonic six (then two), Volt and Dyna two (then eight). Beaten: a sound, it bursts and comes
   back with full energy; the second time it is gone */
static void wily_machine_frame(void)
{
    OvlSaved s = ovl_enter();
    Mm1Obj *m = ovl_obj(MACHINE);
    REGS(si = MACHINE);                             /* (as the original has it) */
    if (!(m->flags & OBJ_ACTIVE)) goto done;
    ovl_queue(m, m->frame, QUEUE_BACK | QUEUE_OPAQUE);
    uint16_t top = WILY_PHASE == 0 ? FR_MACHINE_TOP : FR_MACHINE_TOP2;
    mm1_frame(OVL_SEG, top)->spr_y = mm1_frame(OVL_SEG, m->frame)->spr_y;  /* the upper part goes with the body */
    ovl_queue(m, top, QUEUE_BACK | QUEUE_OPAQUE);
    ovl_draw_bar(BAR_BOSS, m->energy, 0x0A);
    if (ovl_frozen(&wily_drops)) goto done;
    wily_machine_walks(m);
    if (wily_machine_hurt(m, wily_hit(m, HIT_SHOTS | HIT_THROUGH))) {     /* beaten: it bursts */
        ovl_sound(SND_HIT_MACHINE);
        sh_sound_at(SND_HIT_MACHINE, m->x);
        m->energy = 0x20;
        BURST_TIME = 0x30;
        if (++WILY_PHASE >= 2) m->flags &= ~OBJ_ACTIVE;
    }
done:
    ovl_leave(s);
}

static void wily_items_frame(void)
{
    ovl_update_items(ITEMS, ITEMS_DROPPED, ITEMS_LAST, SCREEN_STATE);
}

/* the enemies' frame, with the screen state and the camera's tile: over when Wily is beaten
   (the explosion's pieces have flown), x = 1 with ah as it is, y = bx as it is (OvlLeft), which
   the game keeps as the boss's place */
static OvlFrame wily_stage_frame(uint8_t screen, uint16_t col, uint16_t row)
{
    C8(SCREEN_STATE) = screen;
    CAM_TILE_X = col;
    CAM_TILE_Y = row;
    wily_rand_next();
    wily_hoppers_frame();
    wily_sonicman_frame();
    wily_swingers_frame();
    wily_droppers_frame();
    wily_voltman_frame();
    wily_carrier_frame();
    wily_vents_frame();
    wily_dynaman_frame();
    wily_sniper_frame();
    wily_turret_frame();
    wily_machine_frame();
    wily_shots_frame();
    wily_explosion_frame();
    wily_items_frame();
    return (OvlFrame){ WILY_DONE != 0, (uint16_t)(ovl_left.ax_high << 8 | WILY_DONE), ovl_left.bx_word };
}

/* ---- the stage's start, and after a death ---- */

/* after a death before Wily's room: the event running ends; the start is column 1, row 0 */
static OvlStart wily_again_at_start(void)
{
    Mm1Transition none;
    wily_event_end(&none, A_NOTHING);
    return (OvlStart){ 1, 0 };
}

/* after a death in Wily's room: the event running ends (its end kept); the start is column
   3Bh, row 34h (before its gate) */
static OvlStart wily_again_in_room(void)
{
    Mm1Transition none;
    ovl_run_end(EVENT_END, &none);
    return (OvlStart){ 0x3B, 0x34 };
}

/* the stage starts afresh: gravity for the items, the hoppers, the waves, Voltman, the carrier's
   bomb and pieces, the vents' shots, Dynaman and his bomb */
static void wily_setup(void)
{
    for (Mm1Obj *o = ovl_obj(ITEMS); o <= ovl_obj(ITEMS_LAST); o++) o->phys |= PHYS_GRAVITY;
    for (Mm1Obj *o = ovl_obj(HOPPERS); o <= ovl_obj(HOPPERS_LAST); o++) o->phys |= PHYS_GRAVITY;
    for (int k = 0; k < 3; k++) ovl_obj(WAVES)[k].phys |= PHYS_GRAVITY;
    ovl_obj(VOLTMAN)->phys |= PHYS_GRAVITY;
    for (int k = 0; k < 4; k++) ovl_obj(CARRIER_BOMB)[k].phys |= PHYS_GRAVITY;
    for (int k = 0; k < 6; k++) ovl_obj(VENT_SHOTS)[k].phys |= PHYS_GRAVITY;
    ovl_obj(DYNAMAN)->phys |= PHYS_GRAVITY;
    ovl_obj(DYNA_BOMB)->phys |= PHYS_GRAVITY;
    WILY_DONE = 0;
}

/* where the player starts: afresh, or after a death (RESTART) */
static OvlStart wily_start(int afresh)
{
    if (!afresh) return ovl_run_restart(RESTART);
    wily_setup();
    return wily_again_at_start();
}

#if GAME_LIFT
/* ---- the rig's wrappers ---- */

// @lift 2FB0:0B62 near overlay=WILEY plain=wily_rand_next
/* next random number in ax. dx kept */
void wily_rand(void)
{
    ovl_rand(SEED);
}

// @lift 2FB0:0B74 far overlay=WILEY plain=wily_breaks
/* can weapon ax break a block? There are none here: cf clear */
void wily_can_break(void)
{
    ovl_break_regs(wily_breaks);
}

// @lift 2FB0:0B76 far overlay=WILEY plain=wily_touched
/* the player touches door tile dx: its event (al, bx; cx:dx the thing that blows up) */
void wily_touch(void)
{
    ovl_touch_regs(wily_touched);
}

// @lift 2FB0:0BAD far overlay=WILEY plain=wily_none
void wily_no_transition(void)
{
    ovl_event_regs(wily_none);
}

// @lift 2FB0:0BB0 near overlay=WILEY plain=wily_end_nothing
void wily_nothing(void)
{
    ovl_end_regs(wily_end_nothing);
}

// @lift 2FB0:0BB1 far overlay=WILEY plain=wily_first_gate_event
void wily_first_gate(void)
{
    ovl_event_regs(wily_first_gate_event);
}

// @lift 2FB0:0C89 far overlay=WILEY plain=wily_hopper_a_wakes
void wily_hopper_a(void)
{
    ovl_event_regs(wily_hopper_a_wakes);
}

// @lift 2FB0:0CE3 far overlay=WILEY plain=wily_hopper_b_wakes
void wily_hopper_b(void)
{
    ovl_event_regs(wily_hopper_b_wakes);
}

// @lift 2FB0:0D3D far overlay=WILEY plain=wily_hopper_c_wakes
void wily_hopper_c(void)
{
    ovl_event_regs(wily_hopper_c_wakes);
}

// @lift 2FB0:0D97 far overlay=WILEY plain=wily_hopper_d_wakes
void wily_hopper_d(void)
{
    ovl_event_regs(wily_hopper_d_wakes);
}

// @lift 2FB0:0DF1 far overlay=WILEY plain=wily_sniper_first_comes
void wily_sniper_first(void)
{
    ovl_event_regs(wily_sniper_first_comes);
}

// @lift 2FB0:0E4F near overlay=WILEY plain=wily_first_ends
void wily_end_first(void)
{
    ovl_end_regs(wily_first_ends);
}

// @lift 2FB0:0E80 far overlay=WILEY plain=wily_sonic_gate_event
void wily_sonic_gate(void)
{
    ovl_event_regs(wily_sonic_gate_event);
}

// @lift 2FB0:0FFA far overlay=WILEY plain=wily_sonic_exit_event
void wily_sonic_exit(void)
{
    ovl_event_regs(wily_sonic_exit_event);
}

// @lift 2FB0:10C1 near overlay=WILEY plain=wily_sonic_ends
void wily_end_sonic(void)
{
    ovl_end_regs(wily_sonic_ends);
}

// @lift 2FB0:10DB far overlay=WILEY plain=wily_swingers_come
void wily_swingers_event(void)
{
    ovl_event_regs(wily_swingers_come);
}

// @lift 2FB0:11C8 far overlay=WILEY plain=wily_sniper_down_comes
void wily_sniper_down(void)
{
    ovl_event_regs(wily_sniper_down_comes);
}

// @lift 2FB0:122A far overlay=WILEY plain=wily_dropper_a_wakes
void wily_dropper_a(void)
{
    ovl_event_regs(wily_dropper_a_wakes);
}

// @lift 2FB0:126A far overlay=WILEY plain=wily_dropper_b_wakes
void wily_dropper_b(void)
{
    ovl_event_regs(wily_dropper_b_wakes);
}

// @lift 2FB0:12AA far overlay=WILEY plain=wily_dropper_c_wakes
void wily_dropper_c(void)
{
    ovl_event_regs(wily_dropper_c_wakes);
}

// @lift 2FB0:12EA near overlay=WILEY plain=wily_middle_ends
void wily_end_middle(void)
{
    ovl_end_regs(wily_middle_ends);
}

// @lift 2FB0:1327 far overlay=WILEY plain=wily_volt_gate_event
void wily_volt_gate(void)
{
    ovl_event_regs(wily_volt_gate_event);
}

// @lift 2FB0:14C8 far overlay=WILEY plain=wily_volt_exit_event
void wily_volt_exit(void)
{
    ovl_event_regs(wily_volt_exit_event);
}

// @lift 2FB0:15A7 near overlay=WILEY plain=wily_volt_ends
void wily_end_volt(void)
{
    ovl_end_regs(wily_volt_ends);
}

// @lift 2FB0:15C1 far overlay=WILEY plain=wily_carrier_comes
void wily_carrier_event(void)
{
    ovl_event_regs(wily_carrier_comes);
}

// @lift 2FB0:163A far overlay=WILEY plain=wily_sniper_low_comes
void wily_sniper_low(void)
{
    ovl_event_regs(wily_sniper_low_comes);
}

// @lift 2FB0:1695 far overlay=WILEY plain=wily_vents_come
void wily_vents_event(void)
{
    ovl_event_regs(wily_vents_come);
}

// @lift 2FB0:1758 near overlay=WILEY plain=wily_carrier_ends
void wily_end_carrier(void)
{
    ovl_end_regs(wily_carrier_ends);
}

// @lift 2FB0:178F far overlay=WILEY plain=wily_dyna_gate_event
void wily_dyna_gate(void)
{
    ovl_event_regs(wily_dyna_gate_event);
}

// @lift 2FB0:1904 far overlay=WILEY plain=wily_dyna_exit_event
void wily_dyna_exit(void)
{
    ovl_event_regs(wily_dyna_exit_event);
}

// @lift 2FB0:19CB near overlay=WILEY plain=wily_dyna_ends
void wily_end_dyna(void)
{
    ovl_end_regs(wily_dyna_ends);
}

// @lift 2FB0:19E5 far overlay=WILEY plain=wily_bomb_lands
/* door tile 4: al = 20h and cx:dx = the bomb, which the game blows up */
void wily_bomb_landed(void)
{
    ovl_event_regs(wily_bomb_lands);
}

// @lift 2FB0:19F5 far overlay=WILEY plain=wily_turret_comes
void wily_turret_event(void)
{
    ovl_event_regs(wily_turret_comes);
}

// @lift 2FB0:1AF3 far overlay=WILEY plain=wily_guns_a_turn
void wily_guns_a(void)
{
    ovl_event_regs(wily_guns_a_turn);
}

// @lift 2FB0:1B49 far overlay=WILEY plain=wily_guns_b_turn
void wily_guns_b(void)
{
    ovl_event_regs(wily_guns_b_turn);
}

// @lift 2FB0:1B9F far overlay=WILEY plain=wily_guns_c_turn
void wily_guns_c(void)
{
    ovl_event_regs(wily_guns_c_turn);
}

// @lift 2FB0:1BF5 near overlay=WILEY plain=wily_guns_end
void wily_end_guns(void)
{
    ovl_end_regs(wily_guns_end);
}

// @lift 2FB0:1C14 far overlay=WILEY plain=wily_last_gate_event
void wily_last_gate(void)
{
    ovl_event_regs(wily_last_gate_event);
}

// @lift 2FB0:1CEE far overlay=WILEY plain=wily_machine_gate_event
void wily_machine_gate(void)
{
    ovl_event_regs(wily_machine_gate_event);
}

// @lift 2FB0:1E19 near overlay=WILEY plain=wily_wily_ends
void wily_end_wily(void)
{
    ovl_end_regs(wily_wily_ends);
}

// @lift 2FB0:1E32 near overlay=WILEY
/* enemy si is gone: maybe it leaves an item (the C calls ovl_drop) */
void wily_drop_item(void)
{
    ovl_drop(&wily_drops, ovl_obj(si));
}

// @lift 2FB0:1E92 near overlay=WILEY plain=wily_hit
/* object si against the player and his shots (ah = what it is): cl, ah */
void wily_collide(void)
{
    wily_hit(ovl_obj(si), ah);
}

// @lift 2FB0:1EB8 near overlay=WILEY plain=wily_hoppers_frame
void wily_hoppers(void)
{
    wily_hoppers_frame();
}

// @lift 2FB0:1FB2 near overlay=WILEY plain=wily_sonicman_frame
void wily_sonicman(void)
{
    wily_sonicman_frame();
}

// @lift 2FB0:21F4 near overlay=WILEY plain=wily_swingers_frame
void wily_swingers(void)
{
    wily_swingers_frame();
}

// @lift 2FB0:22BF near overlay=WILEY plain=wily_droppers_frame
void wily_droppers(void)
{
    wily_droppers_frame();
}

// @lift 2FB0:235B near overlay=WILEY plain=wily_voltman_frame
void wily_voltman(void)
{
    wily_voltman_frame();
}

// @lift 2FB0:2671 near overlay=WILEY plain=wily_carrier_frame
void wily_carrier(void)
{
    wily_carrier_frame();
}

// @lift 2FB0:28C1 near overlay=WILEY plain=wily_vents_frame
void wily_vents(void)
{
    wily_vents_frame();
}

// @lift 2FB0:2A1A near overlay=WILEY plain=wily_dynaman_frame
void wily_dynaman(void)
{
    wily_dynaman_frame();
}

// @lift 2FB0:2B9E near overlay=WILEY plain=wily_sniper_frame
void wily_sniper(void)
{
    wily_sniper_frame();
}

// @lift 2FB0:2CB5 near overlay=WILEY plain=wily_turret_frame
void wily_turret(void)
{
    wily_turret_frame();
}

// @lift 2FB0:2DD0 near overlay=WILEY plain=wily_shots_frame
void wily_shots(void)
{
    wily_shots_frame();
}

// @lift 2FB0:2E1C near overlay=WILEY plain=wily_explosion_frame
void wily_explosion(void)
{
    wily_explosion_frame();
}

// @lift 2FB0:2EB7 near overlay=WILEY plain=wily_machine_frame
void wily_machine(void)
{
    wily_machine_frame();
}

// @lift 2FB0:3040 near overlay=WILEY plain=wily_items_frame
void wily_update_items(void)
{
    wily_items_frame();
}

// @lift 2FB0:30DC far overlay=WILEY plain=wily_stage_frame
/* the enemies' frame: al = the screen state, bx, cx = the camera's tile. Returns cf set when
   Wily is beaten (al = 1, ah and bx as they are: the boss's place) */
void wily_enemies(void)
{
    ovl_enemies_regs(wily_stage_frame);
    al = WILY_DONE;
    flags_zc(al == 0, al != 0);
}

// @lift 2FB0:3121 near overlay=WILEY plain=wily_again_at_start
void wily_restart_start(void)
{
    ovl_restart_regs(wily_again_at_start);
}

// @lift 2FB0:3134 near overlay=WILEY plain=wily_again_in_room
void wily_restart_wily(void)
{
    ovl_restart_regs(wily_again_in_room);
}

// @lift 2FB0:3140 far overlay=WILEY plain=wily_start
/* where the player starts (ax = column, bx = row). al != 0: the stage starts afresh */
void wily_start_position(void)
{
    ovl_start_regs(wily_start);
}
#endif /* GAME_LIFT */

/* ---- the routines the game and the overlay reach by their offset (overlay_common.c) ---- */
const OvlRoutine ovl_wily_routines[] = {
    { .off = 0x0B74, .can_break = wily_breaks },
    { .off = 0x0B76, .touch = wily_touched },
    { .off = 0x0BAD, .event = wily_none },
    { .off = 0x0BB0, .end = wily_end_nothing },
    { .off = 0x0BB1, .event = wily_first_gate_event },
    { .off = 0x0C89, .event = wily_hopper_a_wakes },
    { .off = 0x0CE3, .event = wily_hopper_b_wakes },
    { .off = 0x0D3D, .event = wily_hopper_c_wakes },
    { .off = 0x0D97, .event = wily_hopper_d_wakes },
    { .off = 0x0DF1, .event = wily_sniper_first_comes },
    { .off = 0x0E4F, .end = wily_first_ends },
    { .off = 0x0E80, .event = wily_sonic_gate_event },
    { .off = 0x0FFA, .event = wily_sonic_exit_event },
    { .off = 0x10C1, .end = wily_sonic_ends },
    { .off = 0x10DB, .event = wily_swingers_come },
    { .off = 0x11C8, .event = wily_sniper_down_comes },
    { .off = 0x122A, .event = wily_dropper_a_wakes },
    { .off = 0x126A, .event = wily_dropper_b_wakes },
    { .off = 0x12AA, .event = wily_dropper_c_wakes },
    { .off = 0x12EA, .end = wily_middle_ends },
    { .off = 0x1327, .event = wily_volt_gate_event },
    { .off = 0x14C8, .event = wily_volt_exit_event },
    { .off = 0x15A7, .end = wily_volt_ends },
    { .off = 0x15C1, .event = wily_carrier_comes },
    { .off = 0x163A, .event = wily_sniper_low_comes },
    { .off = 0x1695, .event = wily_vents_come },
    { .off = 0x1758, .end = wily_carrier_ends },
    { .off = 0x178F, .event = wily_dyna_gate_event },
    { .off = 0x1904, .event = wily_dyna_exit_event },
    { .off = 0x19CB, .end = wily_dyna_ends },
    { .off = 0x19E5, .event = wily_bomb_lands },
    { .off = 0x19F5, .event = wily_turret_comes },
    { .off = 0x1AF3, .event = wily_guns_a_turn },
    { .off = 0x1B49, .event = wily_guns_b_turn },
    { .off = 0x1B9F, .event = wily_guns_c_turn },
    { .off = 0x1BF5, .end = wily_guns_end },
    { .off = 0x1C14, .event = wily_last_gate_event },
    { .off = 0x1CEE, .event = wily_machine_gate_event },
    { .off = 0x1E19, .end = wily_wily_ends },
    { .off = 0x30DC, .enemies = wily_stage_frame },
    { .off = 0x3121, .restart = wily_again_at_start },
    { .off = 0x3134, .restart = wily_again_in_room },
    { .off = 0x3140, .start = wily_start },
    { .off = 0 },
};
