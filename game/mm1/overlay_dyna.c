/* overlay_dyna.c - Mega Man (MM1): DYNA.BIN, Dynaman's stage. Door tiles start events that bring
 * enemies in: a carrier that drops a bomb bursting into four, rocks that roll down a slope, vents
 * that grow and throw three shots, cranes running round a track and dropping things at the
 * player, drips from the ceiling, flames, pistons, jets and walkers; tiles that come and go, a
 * gate and the boss, who jumps about and throws a bomb that the game blows up where it lands.
 * Source: decomp/mm1/overlays/DYNA.ASM.
 *
 * Plain C (overlay.h, docs/CONVERTING.md): each routine is a static function with parameters
 * and results. The game reaches the entries (the start, can break, touch, the enemies' frame,
 * and the events and no transition as the screen transition), the overlay its events' ends
 * through EVENT_END and the restarts through RESTART: they are in the table at the end, by their
 * offset. The @lift functions are the rig's (#if GAME_LIFT). */
#include "overlay.h"

/* the overlay's objects */
#define ITEMS           0x03A4          /* items: 03A4-03F8 dropped, to 0484 placed */
#define ITEMS_DROPPED   0x03F8
#define ITEMS_LAST      0x0484
#define CARRIER         0x04A0          /* flies across with a bomb */
#define BOMB            0x04BC          /* its bomb, then the four pieces it bursts into */
#define PIECES_LAST     0x0510
#define ROCKS           0x052C          /* four rocks rolling down */
#define ROCKS_LAST      0x0580
#define VENTS           0x059C          /* six vents that grow and throw */
#define VENTS_LAST      0x0628
#define VENT_SHOTS      0x0644          /* two lots of three shots */
#define VENT_SHOTS_LAST 0x06D0
#define CRANES          0x06EC          /* three cranes running round a track */
#define CRANES_LAST     0x0724
#define DRIPS           0x0740          /* twelve drips (the first three also the cranes' drops) */
#define DRIPS_LAST      0x0874
#define FLAMES          0x0890          /* three flames */
#define FLAMES_LAST     0x08C8
#define PISTONS         0x08E4          /* three pistons */
#define PISTONS_LAST    0x091C
#define JETS            0x0938          /* three jets */
#define JETS_LAST       0x0970
#define WALKERS         0x098C          /* five walkers */
#define WALKERS_LAST    0x09FC
#define BOSS_BOMB       0x0A18          /* Dynaman's bomb */
#define BOSS            0x0A34          /* Dynaman */
/* tables */
#define DOOR_TILES      0x0A50          /* map offsets of the door tiles, FFFFh at the end */
#define DOOR_EVENTS     0x0A68          /* the routine for each */
#define FLASH_SCRIPT    0x0A80          /* the script of the tiles that come and go */
#define FLAME_FRAMES    0x0B09          /* a flame's frames as it flares up and dies down: six */
/* variables */
#define SEED            0x0B01
#define NEXT_DROP       0x0B03          /* the item slot the next drop goes in */
#define EVENT_END       C16(0x0B05)     /* routine that ends the event running now */
#define RESTART         C16(0x0B07)     /* routine that sets things up again after a death */
#define BOMB_LANDED_AT  0x0B15          /* 1: the boss's bomb has landed (door tile 1 next) */
#define BOMB_LANDED     C16(BOMB_LANDED_AT)
#define EVENT_STEP_AT   0x0B17
#define EVENT_STEP      C8(EVENT_STEP_AT)
#define SCREEN_STATE    0x0B18          /* as the game gave it to the enemies */
#define GATE_COL_AT     0x0B19          /* the gate's tile being drawn: map column, row */
#define GATE_ROW_AT     0x0B1B
#define GATE_COL        C16(GATE_COL_AT)
#define GATE_ROW        C16(GATE_ROW_AT)
#define FLASH_VARS      0x0B21          /* tiles that come and go (OvlFlash), with the camera's tile */
#define SELF_CALL       0x0B2D          /* a far pointer to one of the overlay's own events */

/* routines the variables point at */
enum { A_NO_TRANSITION = 0x0B7C, A_NOTHING = 0x0B7F, A_FIRST = 0x0B80, A_END_FIRST = 0x0C1B,
       A_ROCKS = 0x0C22, A_NOTHING_ROCKS = 0x0D25, A_END_FLASH = 0x0D9A, A_END_VENTS = 0x0EC8,
       A_END_DRIPS = 0x10E8, A_END_CARRIER = 0x11AA, A_HAZARDS = 0x11B1, A_END_HAZARDS = 0x1386,
       A_END_WALKERS = 0x14D5, A_GATE_NOTHING = 0x15C9, A_END_BOSS = 0x16FD,
       A_RESTART_START = 0x2211, A_RESTART_ROCKS = 0x2229, A_RESTART_HAZARDS = 0x2241,
       A_RESTART_GATE = 0x2259 };

/* frames */
#define FR_CARRIER      0x011C
#define FR_BOMB         0x0140
#define FR_ROCK         0x019A
#define FR_VENT         0x01AC
#define FR_VENT_SHOT    0x01F4
#define FR_CRANE        0x0218          /* shut; open the next */
#define FR_CRANE_OPEN   0x022A
#define FR_DRIP         0x023C          /* growing, through two more */
#define FR_DRIP_FALL    0x0272          /* falling (also the cranes' drops) */
#define FR_FLAME        0x0284          /* low: waiting */
#define FR_PISTON       0x02CC          /* three, round */
#define FR_PISTON_LAST  0x02F0
#define FR_JET          0x0302          /* waiting; firing FR_JET_FIRE to FR_JET_LAST */
#define FR_JET_FIRE     0x0314
#define FR_JET_LAST     0x0338
#define FR_WALKER       0x034A          /* and the next */
#define FR_BOSS_BOMB    0x036E
#define FR_DYNAMAN      0x0380

/* the objects' own words */
#define carrier_again   var[1]          /* the carrier comes again this far across from the player */
#define rock_top_x      var[1]          /* a rock starts again from here */
#define rock_top_y      var[3]
#define rock_bottom     var[2]          /* when it is down past this */
#define drip_y          var[3]          /* a drip grows from the ceiling here */
#define drip_again      timer           /* and again this long after it splashed */
#define piston_top      var[3]
#define piston_bottom   var[2]
#define walk_right      var[0]          /* a walker turns back at these */
#define walk_left       var[1]

/* Mm1Obj.flags of a rock: it came back to the top and has not landed on screen yet */
#define ROCK_FRESH      0x10

/* the cranes' track: up at x CRANE_UP_X, right along CRANE_TOP_Y, else down; from CRANE_BACK_Y
   back to x CRANE_BACK_X. They drop between CRANE_DROP_LEFT and CRANE_DROP_RIGHT */
#define CRANE_UP_X      0x06E0
#define CRANE_TOP_Y     0x01A0
#define CRANE_BACK_Y    0x0180
#define CRANE_BACK_X    0x0110
#define CRANE_DROP_LEFT 0x0130
#define CRANE_DROP_RIGHT 0x0460
#define CRANE_DROP      3               /* a crane's drop: the drip three slots on */

/* the gates: where their tiles start (going up), the boss's corridor */
#define GATE_AT_ROW     0x4B
#define GATE_AT_COL     0x98
#define BOSS_GATE_COL   0xAB
#define BOSS_ROOM_X     0x0AB0          /* past the boss's gate the player is walked up to here */
#define BOSS_ROOM_Y     0x0410          /* and then down while above this */

/* sounds */
#define SND_ROCK        3               /* a rock lands on screen */
#define SND_SPLASH      0x0B            /* a drip splashes on screen */
#define SND_JET         0x0C            /* a jet fires */

static const OvlDrops drops = { SEED, NEXT_DROP, ITEMS, ITEMS_DROPPED, SCREEN_STATE };
static const OvlDoors doors = { DOOR_TILES, DOOR_EVENTS, A_NO_TRANSITION, EVENT_STEP_AT };
static const Gate gate = { EVENT_STEP_AT, GATE_COL_AT, GATE_ROW_AT, 4, 2, 2, 4, 3, 8 };
static OvlFlash *dyna_flash_vars(void) { return (OvlFlash *)&C8(FLASH_VARS); }

/* end the event running now (its routine at EVENT_END, which may change the answer), and say
   what ends the next */
static void dyna_event_end(Mm1Transition *t, uint16_t next)
{
    ovl_run_end(EVENT_END, t);
    EVENT_END = next;
}

/* ---- random numbers, entries ---- */

static uint16_t dyna_rand_next(void)
{
    return ovl_rand_next(SEED);
}

/* can a weapon break a block? There are none here */
static int dyna_breaks(uint16_t arm, uint16_t at)
{
    (void)arm; (void)at;
    return 0;
}

/* the player touches a door tile: its event. With none, door tile 1 if the boss's bomb has
   landed */
static Mm1Touched dyna_touched(uint8_t state, uint16_t door)
{
    if (door == 0) {
        door = BOMB_LANDED;
        REGS(dx = door);
    }
    return ovl_touched(&doors, state, door);
}

/* the screen transition when there is none (the scroll entry itself) */
static void dyna_none(Mm1Transition *t, const OvlCamera *cam)
{
    ovl_none(t, cam);
}

/* the end of an event that needs no tidying up */
static void dyna_end_nothing(Mm1Transition *t)
{
    (void)t;
}

/* ---- what the events set up ---- */

/* the events end with xor ax, ax: nothing more to do */
static void dyna_no_more(Mm1Transition *t)
{
    ovl_answer(t, 0);
    REGS(flags_zc(1, 0));
}

/* item slot k is placed: frame (its kind), at x, y */
static void dyna_place_item(int k, uint16_t frame, uint16_t x, uint16_t y)
{
    Mm1Obj *it = ovl_obj(ITEMS) + k;
    it->flags |= OBJ_ACTIVE;
    it->frame = frame;
    it->x = x;
    it->y = y;
}

/* the carrier with its bomb at x, y, flying at speed vx, facing face; after it is gone it comes
   again `again` across from the player */
static void dyna_carrier_comes(uint8_t face, uint16_t x, uint16_t y, int16_t vx, int16_t again)
{
    Mm1Obj *c = ovl_obj(CARRIER), *b = ovl_obj(BOMB);
    c->flags |= OBJ_ACTIVE | OBJ_AGAIN;
    c->energy = 2;
    c->damage = 2;
    c->facing = face;
    c->frame = FR_CARRIER;
    c->x = x;
    c->y = y;
    c->vx = vx;
    c->carrier_again = (uint16_t)again;
    b->flags |= OBJ_ACTIVE;
    b->damage = 4;
    b->frame = FR_BOMB;
    b->x = x;
    b->y = (uint16_t)(y + 0x0C);
    b->vx = vx;
    b->vy = 0;
}

/* event at the start (run by the restart too): the carrier, and an item. No transition */
static void dyna_first(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    dyna_event_end(t, A_END_FIRST);
    RESTART = A_RESTART_START;
    dyna_carrier_comes(0xFF, 0x1E0, 0xA0, -8, 0x280);
    dyna_place_item(4, IT_KIND3, 0xA90, 0x1E0);
    dyna_no_more(t);
}

/* the carrier stops coming again */
static void dyna_carrier_stops(void)
{
    Mm1Obj *c = ovl_obj(CARRIER);
    c->flags &= ~OBJ_AGAIN;
    REGS(flags_zc(c->flags == 0, 0));
}

/* the end of the first event, and of the carrier's later one: the carrier stops coming again */
static void dyna_first_ends(Mm1Transition *t)
{
    (void)t;
    dyna_carrier_stops();
}

static void dyna_carrier_ends(Mm1Transition *t)
{
    (void)t;
    dyna_carrier_stops();
}

/* event: four rocks rolling down the slope, again and again from the top (run by the restart
   too). No transition */
static void dyna_rocks_come(Mm1Transition *t, const OvlCamera *cam)
{
    static const uint16_t at[4][2] = { { 0xB80, 0xB0 }, { 0xB30, 0x109 }, { 0xAC0, 0x109 }, { 0xA50, 0x109 } };
    (void)cam;
    dyna_event_end(t, A_NOTHING_ROCKS);
    Mm1Obj *r = ovl_obj(ROCKS);
    for (int k = 0; k < 4; k++) {
        r[k].flags |= OBJ_ACTIVE;
        r[k].damage = 4;
        r[k].frame = FR_ROCK;
        r[k].x = at[k][0];
        r[k].y = at[k][1];
        r[k].vy = 0;
        r[k].rock_top_x = 0xB80;
        r[k].rock_top_y = 0xB0;
        r[k].rock_bottom = 0x230;
    }
    dyna_no_more(t);
}

/* event: tiles that come and go, harmless, and two items (if they are not coming and going
   already). No transition */
static void dyna_flash_starts(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    OvlFlash *f = dyna_flash_vars();
    if (f->at == 0) {
        dyna_event_end(t, A_END_FLASH);
        RESTART = A_RESTART_ROCKS;
        f->start = FLASH_SCRIPT;
        f->at = FLASH_SCRIPT;
        f->wrap = 0x3F;
        f->count = 0;
        f->hurts = 0;
        dyna_place_item(5, IT_KIND3, 0x130, 0x200);
        dyna_place_item(6, IT_KIND5, 0x470, 0x2B0);
    }
    dyna_no_more(t);
}

/* the end of the rocks' event: nothing (they go on) */
static void dyna_rocks_go_on(Mm1Transition *t)
{
    (void)t;
}

/* the end of that: the rocks go, the tiles stop */
static void dyna_flash_ends(Mm1Transition *t)
{
    (void)t;
    for (Mm1Obj *o = ovl_obj(ROCKS); o <= ovl_obj(ROCKS_LAST); o++) o->flags &= ~OBJ_ACTIVE;
    REGS(flags_zc(ovl_obj(ROCKS_LAST)->flags == 0, 0));
    dyna_flash_vars()->at = 0;
}

/* event (two doors): six vents, each first after its wait, and three cranes. No transition */
static void dyna_vents_come(Mm1Transition *t, const OvlCamera *cam)
{
    static const uint16_t vents[6][2] = {
        { 0x4E0, 0x1F }, { 0x540, 0x3D }, { 0x5A0, 0x4C }, { 0x600, 1 }, { 0x660, 0x10 }, { 0x6C0, 0x2E },
    };
    (void)cam;
    dyna_event_end(t, A_END_VENTS);
    Mm1Obj *v = ovl_obj(VENTS), *c = ovl_obj(CRANES);
    for (int k = 0; k < 6; k++) {
        v[k].flags |= OBJ_AGAIN;
        v[k].x = vents[k][0];
        v[k].y = 0x230;
        v[k].count = (uint8_t)vents[k][1];
    }
    for (int k = 0; k < 3; k++) {
        c[k].flags |= OBJ_ACTIVE;
        c[k].damage = 4;
        c[k].frame = FR_CRANE;
        c[k].x = (uint16_t)(0x140 + k * 0x200);
        c[k].y = CRANE_TOP_Y;
    }
    dyna_no_more(t);
}

/* the end of that: the vents, the cranes and their drops go */
static void dyna_vents_end(Mm1Transition *t)
{
    (void)t;
    for (Mm1Obj *o = ovl_obj(VENTS); o <= ovl_obj(VENTS_LAST); o++) o->flags &= ~(OBJ_ACTIVE | OBJ_AGAIN);
    Mm1Obj *last = ovl_obj(DRIPS) + CRANE_DROP - 1;
    for (Mm1Obj *o = ovl_obj(CRANES); o <= last; o++) o->flags &= ~OBJ_ACTIVE;
    REGS(flags_zc(last->flags == 0, 0));
}

/* event: twelve drips along the ceiling, each first after its wait, then again after its time.
   No transition */
static void dyna_drips_come(Mm1Transition *t, const OvlCamera *cam)
{
    static const uint8_t wait[12] = { 6, 2, 4, 1, 3, 5, 6, 2, 4, 1, 3, 5 };
    static const uint8_t again[12] = { 6, 5, 7, 6, 6, 5, 7, 6, 7, 5, 7, 6 };
    (void)cam;
    dyna_event_end(t, A_END_DRIPS);
    Mm1Obj *d = ovl_obj(DRIPS);
    for (int k = 0; k < 12; k++) {
        d[k].flags |= OBJ_AGAIN;
        d[k].damage = 4;
        d[k].x = (uint16_t)(0x168 + k * 0x40);
        d[k].drip_y = 0x283;
        d[k].count = wait[k];
        d[k].drip_again = again[k];
    }
    dyna_no_more(t);
}

/* the end of that */
static void dyna_drips_end(Mm1Transition *t)
{
    (void)t;
    for (Mm1Obj *o = ovl_obj(DRIPS); o <= ovl_obj(DRIPS_LAST); o++) o->flags &= ~(OBJ_ACTIVE | OBJ_AGAIN);
    REGS(flags_zc(ovl_obj(DRIPS_LAST)->flags == 0, 0));
}

/* event: the carrier again, flying right. No transition */
static void dyna_carrier_returns(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    dyna_event_end(t, A_END_CARRIER);
    dyna_carrier_comes(0, 0x390, 0x3A0, 6, -0x1E0);
    dyna_no_more(t);
}

/* event: three flames, three pistons, three jets, and two items (run by the restart too). No
   transition */
static void dyna_hazards_come(Mm1Transition *t, const OvlCamera *cam)
{
    static const uint16_t flames[3][2] = { { 0x148, 0x10 }, { 0x1E8, 4 }, { 0x288, 0x0A } };
    static const uint16_t pistons[3][2] = { { 0x328, 2 }, { 0x3C8, 0x0E }, { 0x468, 8 } };
    static const uint16_t jets[3][2] = { { 0x50E, 2 }, { 0x5AE, 0x0C }, { 0x64E, 6 } };
    (void)cam;
    dyna_event_end(t, A_END_HAZARDS);
    RESTART = A_RESTART_HAZARDS;
    Mm1Obj *f = ovl_obj(FLAMES), *p = ovl_obj(PISTONS), *j = ovl_obj(JETS);
    for (int k = 0; k < 3; k++) {
        f[k].flags |= OBJ_ACTIVE;
        f[k].damage = 4;
        f[k].frame = FR_FLAME;
        f[k].x = flames[k][0];
        f[k].y = 0x4A3;
        f[k].count = (uint8_t)flames[k][1];
    }
    for (int k = 0; k < 3; k++) {
        p[k].flags |= OBJ_ACTIVE;
        p[k].damage = 4;
        p[k].frame = FR_PISTON;
        p[k].x = pistons[k][0];
        p[k].y = 0x484;
        p[k].piston_top = 0x484;
        p[k].piston_bottom = 0x4A8;
        p[k].count = (uint8_t)pistons[k][1];
    }
    for (int k = 0; k < 3; k++) {
        j[k].flags |= OBJ_ACTIVE;
        j[k].damage = 4;
        j[k].frame = FR_JET;
        j[k].x = jets[k][0];
        j[k].y = 0x4B3;
        j[k].count = (uint8_t)jets[k][1];
    }
    dyna_place_item(7, IT_KIND5, 0x700, 0x2B0);
    dyna_place_item(8, IT_KIND3, 0x8B0, 0x4C0);
    dyna_no_more(t);
}

/* the end of that */
static void dyna_hazards_end(Mm1Transition *t)
{
    (void)t;
    for (Mm1Obj *o = ovl_obj(FLAMES); o <= ovl_obj(JETS_LAST); o++) o->flags &= ~OBJ_ACTIVE;
    REGS(flags_zc(ovl_obj(JETS_LAST)->flags == 0, 0));
}

/* event: five walkers. No transition */
static void dyna_walkers_come(Mm1Transition *t, const OvlCamera *cam)
{
    static const uint16_t at[5][2] = { { 0x880, 0x37A }, { 0x8A8, 0x3BA }, { 0x838, 0x3FA }, { 0x890, 0x43A }, { 0x858, 0x47A } };
    (void)cam;
    dyna_event_end(t, A_END_WALKERS);
    Mm1Obj *w = ovl_obj(WALKERS);
    for (int k = 0; k < 5; k++) {
        w[k].flags |= OBJ_ACTIVE;
        w[k].energy = 1;
        w[k].damage = 2;
        w[k].frame = FR_WALKER;
        w[k].x = at[k][0];
        w[k].y = at[k][1];
        w[k].walk_left = k & 1 ? 0x810 : 0x830;
        w[k].walk_right = k & 1 ? 0x8B0 : 0x8D0;
    }
    dyna_no_more(t);
}

/* the end of that */
static void dyna_walkers_end(Mm1Transition *t)
{
    (void)t;
    for (Mm1Obj *o = ovl_obj(WALKERS); o <= ovl_obj(WALKERS_LAST); o++) o->flags &= ~OBJ_ACTIVE;
    REGS(flags_zc(ovl_obj(WALKERS_LAST)->flags == 0, 0));
}

/* ---- the gates ---- */

/* the first step of a gate's event (after the event before has ended): the gate's tiles start
   at column col, and its sound (the answer as the touch gave it, or as the end left it;
   play_sound's flags) */
static void dyna_gate_opens(uint16_t col)
{
    GATE_ROW = GATE_AT_ROW;
    GATE_COL = col;
    EVENT_STEP++;
    ovl_sound_keep_ax(SND_GATE);
}

/* event: the gate before the boss's corridor (overlay.h: ovl_gate_step) */
static void dyna_gate_event(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    if (EVENT_STEP != 0) {
        ovl_gate_step(&gate, t);
        return;
    }
    dyna_event_end(t, A_GATE_NOTHING);
    RESTART = A_RESTART_GATE;
    dyna_gate_opens(GATE_AT_COL);
}

/* the end of the gate's event: nothing */
static void dyna_gate_ends(Mm1Transition *t)
{
    (void)t;
}

/* Dynaman comes in, and his bomb is made ready */
static void dyna_boss_comes(void)
{
    Mm1Obj *b = ovl_obj(BOSS), *bomb = ovl_obj(BOSS_BOMB);
    b->flags |= OBJ_ACTIVE;
    b->energy = 0x20;
    b->damage = 4;
    b->frame = FR_DYNAMAN;
    b->facing = 0xFF;
    b->x = 0xBA0;
    b->y = 0x4AC;
    bomb->damage = 4;
    bomb->frame = FR_BOSS_BOMB;
}

/* event: the boss's gate. Dynaman comes in, the gate opens and shuts behind the player
   (overlay.h: ovl_gate_step); then past it the player is walked (the game waits): right to the
   next tile boundary from the camera's x until it is at BOSS_ROOM_X, then down 8 a frame while
   its y is below BOSS_ROOM_Y; then it is over (1) */
static void dyna_boss_gate_event(Mm1Transition *t, const OvlCamera *cam)
{
    if (EVENT_STEP == 0) {
        dyna_event_end(t, A_END_BOSS);
        dyna_boss_comes();
        dyna_gate_opens(BOSS_GATE_COL);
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

/* the end of the boss's event: he and his bomb go */
static void dyna_boss_ends(Mm1Transition *t)
{
    (void)t;
    Mm1Obj *bomb = ovl_obj(BOSS_BOMB);
    ovl_obj(BOSS)->flags &= ~OBJ_ACTIVE;
    bomb->flags &= ~OBJ_ACTIVE;
    REGS(flags_zc(bomb->flags == 0, 0));
}

/* "door tile" 1: the boss's bomb has landed. The answer: TOUCH_BLOWS_UP, the bomb (cx:dx,
   which the game blows up; flags as the touch's search left them: found) */
static void dyna_bomb_lands(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    BOMB_LANDED = 0;
    ovl_answer(t, TOUCH_BLOWS_UP);
    t->down = OVL_SEG;                              /* (Mm1Touched: seg, off) */
    t->row = BOSS_BOMB;
    REGS(cx = OVL_SEG; dx = BOSS_BOMB; flags_zc(1, 0));
}

/* ---- the tiles that come and go, drops, hits ---- */

/* the tiles that come and go */
static void dyna_tiles_flash(void)
{
    ovl_flash_tiles(FLASH_VARS);
}

static OvlHit dyna_hit(Mm1Obj *o, uint8_t kind)
{
    return ovl_collide_obj(o, kind);
}

/* ---- the walkers ---- */

/* the walkers: walk 4 a frame, turning back at walls and at walk_right, walk_left; one hit
   destroys them */
static void dyna_walkers_frame(void)
{
    OvlSaved s = ovl_enter();
    for (Mm1Obj *o = ovl_obj(WALKERS); o <= ovl_obj(WALKERS_LAST); o++) {
        if (!(o->flags & OBJ_ACTIVE)) continue;
        ovl_queue(o, o->frame, QUEUE_FRONT);
        if (ovl_frozen(&drops)) continue;
        if (o->energy == 0) { ovl_burst(&drops, o); continue; }
        o->frame = ++o->anim & 2 ? FR_WALKER + FRAME_SIZE : FR_WALKER;
        Mm1Move m = ovl_move_x(o, o->facing & 0x80 ? -4 : 4);
        if (m.hit) o->facing = ~o->facing;
        o->x += m.move;
        if (o->x > o->walk_right) o->facing = 0xFF;
        else if (o->x <= o->walk_left) o->facing = 0;
        if (dyna_hit(o, HIT_SHOTS | HIT_THROUGH).hits) ovl_beaten(o);
    }
    ovl_loop_end(WALKERS, WALKERS_LAST);
    ovl_leave(s);
}

/* ---- the enemies the overlays share ---- */

static const OvlCarrier carrier = { CARRIER, BOMB, FR_CARRIER, FR_BOMB };

/* the carrier and its bomb (overlay.h: ovl_carrier); it comes again carrier_again across from
   the player */
static void dyna_carrier_frame(void)
{
    ovl_carrier(&drops, &carrier);
}

/* ---- flames, cranes, pistons, drips ---- */

/* the flames: wait (their count), then flare up and die down again (the frames at
   FLAME_FRAMES, from the last back) */
static void dyna_flames_frame(void)
{
    OvlSaved s = ovl_enter();
    for (Mm1Obj *o = ovl_obj(FLAMES); o <= ovl_obj(FLAMES_LAST); o++) {
        if (!(o->flags & OBJ_ACTIVE)) continue;
        ovl_queue(o, o->frame, QUEUE_BACK);
        if (ovl_frozen(&drops)) continue;
        if (o->frame == FR_FLAME) {                 /* low: waiting */
            if (--o->count != 0) continue;
            o->count = 0x14;
            o->anim = 0x0C;
        }
        o->frame = C16(FLAME_FRAMES + (--o->anim & 0xFE));
        dyna_hit(o, HIT_SHOTS | HIT_THROUGH);
    }
    ovl_loop_end(FLAMES, FLAMES_LAST);
    ovl_leave(s);
}

/* a crane over the player opens and drops a thing: its drop, if that is free, falls from
   under it at x, y */
static void dyna_crane_drops(Mm1Obj *c, uint16_t x, uint16_t y)
{
    c->anim = 3;
    c->frame = FR_CRANE_OPEN;
    Mm1Obj *d = c + CRANE_DROP;
    if (d->flags & OBJ_ACTIVE) return;
    d->flags |= OBJ_ACTIVE;
    d->damage = 2;
    d->frame = FR_DRIP_FALL;
    d->x = (uint16_t)(x + 0x0C);
    d->y = (uint16_t)(y + 8);
    d->vy = 0;
}

/* the cranes: run round their track 8 a frame (up at CRANE_UP_X, right along CRANE_TOP_Y, down
   elsewhere, and from CRANE_BACK_Y back to CRANE_BACK_X). Over the player (between
   CRANE_DROP_LEFT and CRANE_DROP_RIGHT) they open and drop a thing, and shut again after 3
   frames. They can't be hurt */
static void dyna_cranes_frame(void)
{
    OvlSaved s = ovl_enter();
    for (Mm1Obj *o = ovl_obj(CRANES); o <= ovl_obj(CRANES_LAST); o++) {
        if (!(o->flags & OBJ_ACTIVE)) continue;
        ovl_queue(o, o->frame, QUEUE_BACK);
        if (ovl_frozen(&drops)) continue;
        if (o->frame != FR_CRANE && --o->anim == 0) o->frame = FR_CRANE;
        uint16_t x = o->x, y = o->y;
        if (x == CRANE_UP_X) y -= 8;
        else if (y == CRANE_TOP_Y) x += 8;
        else y += 8;
        o->x = x;
        o->y = y;
        if (x >= CRANE_DROP_LEFT && x <= CRANE_DROP_RIGHT
            && (x & 0xFFF0) == ((uint16_t)(ovl_player()->x - 0x10) & 0xFFF0)) dyna_crane_drops(o, x, y);
        if (o->y == CRANE_BACK_Y) o->x = CRANE_BACK_X;
        dyna_hit(o, 0);
    }
    ovl_loop_end(CRANES, CRANES_LAST);
    ovl_leave(s);
}

/* the pistons: at their top they wait (their count, then 0Ch), then go down 4 a frame to their
   bottom and back up; their frames go round */
static void dyna_pistons_frame(void)
{
    OvlSaved s = ovl_enter();
    for (Mm1Obj *o = ovl_obj(PISTONS); o <= ovl_obj(PISTONS_LAST); o++) {
        if (!(o->flags & OBJ_ACTIVE)) continue;
        ovl_queue(o, o->frame, QUEUE_FRONT);
        if (ovl_frozen(&drops)) continue;
        o->frame += FRAME_SIZE;
        if (o->frame > FR_PISTON_LAST) o->frame = FR_PISTON;
        int moves = 1;
        if (o->y == o->piston_top) {                /* at the top: waiting */
            if (--o->count != 0) moves = 0;
            else {
                o->count = 0x0C;
                o->vy = 4;
            }
        }
        if (moves) {
            o->y += (uint16_t)o->vy;
            if (o->y >= o->piston_bottom) o->vy = (int16_t)-o->vy;
        }
        dyna_hit(o, HIT_SHOTS | HIT_THROUGH);
    }
    ovl_loop_end(PISTONS, PISTONS_LAST);
    ovl_leave(s);
}

/* a drip starts growing from the ceiling again */
static void dyna_drip_grows(Mm1Obj *o)
{
    o->flags |= OBJ_ACTIVE;
    o->frame = FR_DRIP;
    o->anim = 0;
    o->y = o->drip_y;
    ovl_leaves_ax(o->y);                            /* (as the original leaves it) */
    o->vy = 0;
}

/* the drips: grow on the ceiling (from drip_y) every other frame, then fall and splash (a
   sound on screen), and after their time (drip_again) grow again. The cranes' drops only fall */
static void dyna_drips_frame(void)
{
    OvlSaved s = ovl_enter();
    for (Mm1Obj *o = ovl_obj(DRIPS); o <= ovl_obj(DRIPS_LAST); o++) {
        if (!(o->flags & OBJ_ACTIVE)) {
            if ((o->flags & OBJ_AGAIN) && --o->count == 0) dyna_drip_grows(o);
            continue;
        }
        Mm1Queued q = ovl_queue(o, o->frame, QUEUE_FRONT);
        if (ovl_frozen(&drops)) continue;
        if (o->frame != FR_DRIP_FALL) {             /* growing */
            ovl_leaves_bx(ovl_queue_pushf(&q));     /* (pushf after the queue, pop bx: the flags stay in bx) */
            if (parity_even(++o->anim)) o->frame += FRAME_SIZE;
            continue;
        }
        Mm1Move m = ovl_move_y(o, 0, 0, PULL_JUMP);
        ovl_leaves_bx(ovl_queue_pushf(&q));         /* (pop bx: the flags) */
        o->y += m.move;
        if (m.hit == 0) {                           /* no floor met (move_object_y's dl) */
            dyna_hit(o, 0);
            continue;
        }
        o->flags &= ~OBJ_ACTIVE;                    /* splashed */
        o->count = o->drip_again;
        REGS(al = o->count);                        /* (as the original leaves it) */
        if (q.got == QS_QUEUED) {
            ovl_sound(SND_SPLASH);
            sh_sound_at(SND_SPLASH, o->x);
        }
    }
    ovl_loop_end(DRIPS, DRIPS_LAST);
    ovl_leave(s);
}

static const OvlVents vents = { VENTS, VENTS_LAST, VENT_SHOTS, FR_VENT, 0x60, FR_VENT_SHOT };

/* the vents and their shots (overlay.h: ovl_vents) */
static void dyna_vents_frame(void)
{
    ovl_vents(&drops, &vents);
}

/* ---- rocks and jets ----
   Their "what it is" for collide_with_player is whatever ah was, with C0h flipped: the
   original's xor ah, C0h where a mov was meant. So it is what the code before left in ah
   (overlay.h: OvlLeft), which decides how they hit (and the game keeps it: touch_kind) */

/* the rocks: fall and roll (the game's moves), back to the top (rock_top_x, rock_top_y) when
   they are down past rock_bottom, with a sound when they first land on screen. ah: the pushed
   flags' high byte, or the sound's */
static void dyna_rocks_frame(void)
{
    OvlSaved s = ovl_enter();
    for (Mm1Obj *o = ovl_obj(ROCKS); o <= ovl_obj(ROCKS_LAST); o++) {
        if (!(o->flags & OBJ_ACTIVE)) continue;
        Mm1Queued q = ovl_queue(o, o->frame, QUEUE_FRONT);
        if (ovl_frozen(&drops)) continue;
        o->x += ovl_move_x(o, 0).move;
        Mm1Move m = ovl_move_y(o, 0, 0, PULL_JUMP);
        ovl_leaves_ax(ovl_queue_pushf(&q));         /* (pushf after the queue, pop ax: the flags) */
        if (q.got == QS_QUEUED && m.move == 0 && (o->flags & ROCK_FRESH)) {   /* landed on screen */
            o->flags &= ~ROCK_FRESH;
            ovl_sound(SND_ROCK);
            sh_sound_at(SND_ROCK, o->x);
        }
        uint16_t y = (uint16_t)(o->y + m.move);
        if (y >= o->rock_bottom) {                  /* down past the bottom: to the top */
            o->flags |= ROCK_FRESH;
            o->vy = 0;
            o->x = o->rock_top_x;
            y = o->rock_top_y;
        }
        o->y = y;
        dyna_hit(o, ovl_left.ax_high ^ 0xC0);
    }
    ovl_loop_end(ROCKS, ROCKS_LAST);
    ovl_leave(s);
}

/* the jets: wait (their count), then fire (a sound) through their frames, a frame every other
   frame, and wait 10h again. ah: queue_sprite's, the sound's, or the frame's high byte */
static void dyna_jets_frame(void)
{
    OvlSaved s = ovl_enter();
    for (Mm1Obj *o = ovl_obj(JETS); o <= ovl_obj(JETS_LAST); o++) {
        if (!(o->flags & OBJ_ACTIVE)) continue;
        ovl_queue(o, o->frame, QUEUE_FRONT);
        if (ovl_frozen(&drops)) continue;
        if (o->frame == FR_JET) {                   /* waiting */
            if (--o->count != 0) continue;
            o->frame = FR_JET_FIRE;
            ovl_sound(SND_JET);
            sh_sound_at(SND_JET, o->x);
        }
        if (parity_even(++o->anim)) {
            uint16_t f = (uint16_t)(o->frame + FRAME_SIZE);
            if (f > FR_JET_LAST) {
                o->count = 0x10;
                f = FR_JET;
            }
            o->frame = f;
            ovl_leaves_ax(f);                       /* (as the original leaves it) */
        }
        dyna_hit(o, ovl_left.ax_high ^ 0xC0);
    }
    ovl_loop_end(JETS, JETS_LAST);
    ovl_leave(s);
}

/* ---- the boss, the items ---- */

static const OvlDynaman dynaman = { BOSS, BOSS_BOMB, FR_DYNAMAN, BOMB_LANDED_AT, 1, 0 };

/* Dynaman (overlay.h: ovl_dynaman); his bomb landed, door tile 1 has the game blow it up.
   Beaten: the frame is over, where he was */
static OvlFrame dyna_boss_frame(void)
{
    return ovl_dynaman(&drops, &dynaman);
}

/* the items */
static void dyna_items_frame(void)
{
    ovl_update_items(ITEMS, ITEMS_DROPPED, ITEMS_LAST, SCREEN_STATE);
}

/* the enemies' frame, with the screen state and the camera's tile. The boss's, last, says
   whether it is over */
static OvlFrame dyna_stage_frame(uint8_t screen, uint16_t col, uint16_t row)
{
    C8(SCREEN_STATE) = screen;
    dyna_flash_vars()->cam_col = col;
    dyna_flash_vars()->cam_row = row;
    dyna_rand_next();
    dyna_tiles_flash();
    dyna_walkers_frame();
    dyna_carrier_frame();
    dyna_flames_frame();
    dyna_cranes_frame();
    dyna_pistons_frame();
    dyna_drips_frame();
    dyna_vents_frame();
    dyna_rocks_frame();
    dyna_jets_frame();
    dyna_items_frame();
    return dyna_boss_frame();
}

/* ---- restarts and the start ---- */

/* set the far pointer the original calls one of its own events through */
static void dyna_self_call(uint16_t event)
{
    C16(SELF_CALL + 2) = OVL_SEG;
    C16(SELF_CALL) = event;
}

/* after a death at the start: the first event again (its flags: xor ax, ax), the start */
static OvlStart dyna_again_at_start(void)
{
    dyna_self_call(A_FIRST);
    Mm1Transition again;
    dyna_first(&again, NULL);
    return (OvlStart){ 1, 7 };
}

/* after a death past the tiles that come and go: the rocks again */
static OvlStart dyna_again_at_rocks(void)
{
    dyna_self_call(A_ROCKS);
    Mm1Transition again;
    dyna_rocks_come(&again, NULL);
    return (OvlStart){ 0xAD, 0x13 };
}

/* after a death in the lower part: its hazards again */
static OvlStart dyna_again_hazards(void)
{
    dyna_self_call(A_HAZARDS);
    Mm1Transition again;
    dyna_hazards_come(&again, NULL);
    return (OvlStart){ 1, 0x44 };
}

/* after a death past the gate: the event running ends (its flags); the start is column 98h,
   row 44h */
static OvlStart dyna_again_at_gate(void)
{
    Mm1Transition none;
    dyna_event_end(&none, A_GATE_NOTHING);
    return (OvlStart){ 0x98, 0x44 };
}

/* the stage starts afresh: gravity for the items, the bombs and pieces, the rocks (and
   conveyors), the vents' shots, the drips and the boss; no tiles coming and going; the first
   event */
static void dyna_setup(void)
{
    for (Mm1Obj *o = ovl_obj(ITEMS); o <= ovl_obj(ITEMS_LAST); o++) o->phys |= PHYS_GRAVITY;
    for (Mm1Obj *o = ovl_obj(BOMB); o <= ovl_obj(PIECES_LAST); o++) o->phys |= PHYS_GRAVITY;
    for (Mm1Obj *o = ovl_obj(ROCKS); o <= ovl_obj(ROCKS_LAST); o++) o->phys |= PHYS_GRAVITY | PHYS_CONVEYORS;
    for (Mm1Obj *o = ovl_obj(VENT_SHOTS); o <= ovl_obj(VENT_SHOTS_LAST); o++) o->phys |= PHYS_GRAVITY;
    for (Mm1Obj *o = ovl_obj(DRIPS); o <= ovl_obj(DRIPS_LAST); o++) o->phys |= PHYS_GRAVITY;
    ovl_obj(BOSS_BOMB)->phys |= PHYS_GRAVITY;
    ovl_obj(BOSS)->phys |= PHYS_GRAVITY;
    dyna_flash_vars()->at = 0;
    dyna_again_at_start();
}

/* where the player starts: afresh (the first event's flags), or after a death (RESTART, after
   or al, al) */
static OvlStart dyna_start(int afresh)
{
    if (!afresh) {
        REGS(flags_zc(1, 0));
        return ovl_run_restart(RESTART);
    }
    dyna_setup();
    REGS(flags_zc(1, 0));
    return (OvlStart){ 1, 7 };
}

#if GAME_LIFT
/* ---- the rig's wrappers ---- */

// @lift 2FB0:0B31 near overlay=DYNA plain=dyna_rand_next
/* next random number in ax. dx kept */
void dyna_rand(void)
{
    ovl_rand(SEED);
}

// @lift 2FB0:0B43 far overlay=DYNA plain=dyna_breaks
/* can weapon ax break a block? There are none here: cf clear */
void dyna_can_break(void)
{
    ovl_break_regs(dyna_breaks);
}

// @lift 2FB0:0B45 far overlay=DYNA plain=dyna_touched
/* the player touches door tile dx: its event (al, bx; cx:dx the thing that blows up) */
void dyna_touch(void)
{
    ovl_touch_regs(dyna_touched);
}

// @lift 2FB0:0B7C far overlay=DYNA plain=dyna_none
void dyna_no_transition(void)
{
    ovl_event_regs(dyna_none);
}

// @lift 2FB0:0B7F near overlay=DYNA plain=dyna_end_nothing
void dyna_nothing(void)
{
    ovl_end_regs(dyna_end_nothing);
}

// @lift 2FB0:0B80 far overlay=DYNA plain=dyna_first
void dyna_first_event(void)
{
    ovl_event_regs(dyna_first);
}

// @lift 2FB0:0C1B near overlay=DYNA plain=dyna_first_ends
void dyna_end_carrier(void)
{
    ovl_end_regs(dyna_first_ends);
}

// @lift 2FB0:0C22 far overlay=DYNA plain=dyna_rocks_come
void dyna_rocks_event(void)
{
    ovl_event_regs(dyna_rocks_come);
}

// @lift 2FB0:0D25 near overlay=DYNA plain=dyna_rocks_go_on
void dyna_nothing_rocks(void)
{
    ovl_end_regs(dyna_rocks_go_on);
}

// @lift 2FB0:0D26 far overlay=DYNA plain=dyna_flash_starts
void dyna_flash_event(void)
{
    ovl_event_regs(dyna_flash_starts);
}

// @lift 2FB0:0D9A near overlay=DYNA plain=dyna_flash_ends
void dyna_end_flash(void)
{
    ovl_end_regs(dyna_flash_ends);
}

// @lift 2FB0:0DBA far overlay=DYNA plain=dyna_vents_come
void dyna_vents_event(void)
{
    ovl_event_regs(dyna_vents_come);
}

// @lift 2FB0:0EC8 near overlay=DYNA plain=dyna_vents_end
void dyna_end_vents(void)
{
    ovl_end_regs(dyna_vents_end);
}

// @lift 2FB0:0F11 far overlay=DYNA plain=dyna_drips_come
void dyna_drips_event(void)
{
    ovl_event_regs(dyna_drips_come);
}

// @lift 2FB0:10E8 near overlay=DYNA plain=dyna_drips_end
void dyna_end_drips(void)
{
    ovl_end_regs(dyna_drips_end);
}

// @lift 2FB0:1131 far overlay=DYNA plain=dyna_carrier_returns
void dyna_carrier_event(void)
{
    ovl_event_regs(dyna_carrier_returns);
}

// @lift 2FB0:11AA near overlay=DYNA plain=dyna_carrier_ends
void dyna_end_carrier_b(void)
{
    ovl_end_regs(dyna_carrier_ends);
}

// @lift 2FB0:11B1 far overlay=DYNA plain=dyna_hazards_come
void dyna_hazards_event(void)
{
    ovl_event_regs(dyna_hazards_come);
}

// @lift 2FB0:1386 near overlay=DYNA plain=dyna_hazards_end
void dyna_end_hazards(void)
{
    ovl_end_regs(dyna_hazards_end);
}

// @lift 2FB0:13BD far overlay=DYNA plain=dyna_walkers_come
void dyna_walkers_event(void)
{
    ovl_event_regs(dyna_walkers_come);
}

// @lift 2FB0:14D5 near overlay=DYNA plain=dyna_walkers_end
void dyna_end_walkers(void)
{
    ovl_end_regs(dyna_walkers_end);
}

// @lift 2FB0:14F4 far overlay=DYNA plain=dyna_gate_event
void dyna_gate(void)
{
    ovl_event_regs(dyna_gate_event);
}

// @lift 2FB0:15C9 near overlay=DYNA plain=dyna_gate_ends
void dyna_gate_nothing(void)
{
    ovl_end_regs(dyna_gate_ends);
}

// @lift 2FB0:15CA far overlay=DYNA plain=dyna_boss_gate_event
void dyna_boss_gate(void)
{
    ovl_event_regs(dyna_boss_gate_event);
}

// @lift 2FB0:16FD near overlay=DYNA plain=dyna_boss_ends
void dyna_end_boss(void)
{
    ovl_end_regs(dyna_boss_ends);
}

// @lift 2FB0:170A far overlay=DYNA plain=dyna_bomb_lands
/* "door tile" 1: al = 20h and cx:dx = the bomb, which the game blows up */
void dyna_bomb_landed(void)
{
    ovl_event_regs(dyna_bomb_lands);
}

// @lift 2FB0:171A near overlay=DYNA plain=dyna_tiles_flash
void dyna_flash_tiles(void)
{
    dyna_tiles_flash();
}

// @lift 2FB0:17E6 near overlay=DYNA
/* enemy si is gone: maybe it leaves an item (the C calls ovl_drop) */
void dyna_drop_item(void)
{
    ovl_drop(&drops, ovl_obj(si));
}

// @lift 2FB0:1846 near overlay=DYNA plain=dyna_hit
/* object si against the player and his shots (ah = what it is): cl, ah */
void dyna_collide(void)
{
    dyna_hit(ovl_obj(si), ah);
}

// @lift 2FB0:186C near overlay=DYNA plain=dyna_walkers_frame
void dyna_walkers(void)
{
    dyna_walkers_frame();
}

// @lift 2FB0:1911 near overlay=DYNA plain=dyna_carrier_frame
void dyna_carrier(void)
{
    dyna_carrier_frame();
}

// @lift 2FB0:1B61 near overlay=DYNA plain=dyna_flames_frame
void dyna_flames(void)
{
    dyna_flames_frame();
}

// @lift 2FB0:1BBE near overlay=DYNA plain=dyna_cranes_frame
void dyna_cranes(void)
{
    dyna_cranes_frame();
}

// @lift 2FB0:1C89 near overlay=DYNA plain=dyna_pistons_frame
void dyna_pistons(void)
{
    dyna_pistons_frame();
}

// @lift 2FB0:1CF5 near overlay=DYNA plain=dyna_drips_frame
void dyna_drips(void)
{
    dyna_drips_frame();
}

// @lift 2FB0:1D91 near overlay=DYNA plain=dyna_vents_frame
void dyna_vents(void)
{
    dyna_vents_frame();
}

// @lift 2FB0:1EEA near overlay=DYNA plain=dyna_rocks_frame
void dyna_rocks(void)
{
    dyna_rocks_frame();
}

// @lift 2FB0:1F6F near overlay=DYNA plain=dyna_jets_frame
void dyna_jets(void)
{
    dyna_jets_frame();
}

// @lift 2FB0:1FDB near overlay=DYNA plain=dyna_boss_frame
/* beaten: cf set, ax, bx = where he was */
void dyna_boss(void)
{
    dyna_boss_frame();
}

// @lift 2FB0:213F near overlay=DYNA plain=dyna_items_frame
void dyna_update_items(void)
{
    dyna_items_frame();
}

// @lift 2FB0:21DB far overlay=DYNA plain=dyna_stage_frame
/* the enemies' frame: al = the screen state, bx, cx = the camera's tile. Returns cf set when
   the boss is beaten, ax, bx = where */
void dyna_enemies(void)
{
    ovl_enemies_regs(dyna_stage_frame);
}

// @lift 2FB0:2211 near overlay=DYNA plain=dyna_again_at_start
void dyna_restart_start(void)
{
    ovl_restart_regs(dyna_again_at_start);
}

// @lift 2FB0:2229 near overlay=DYNA plain=dyna_again_at_rocks
void dyna_restart_rocks(void)
{
    ovl_restart_regs(dyna_again_at_rocks);
}

// @lift 2FB0:2241 near overlay=DYNA plain=dyna_again_hazards
void dyna_restart_hazards(void)
{
    ovl_restart_regs(dyna_again_hazards);
}

// @lift 2FB0:2259 near overlay=DYNA plain=dyna_again_at_gate
void dyna_restart_gate(void)
{
    ovl_restart_regs(dyna_again_at_gate);
}

// @lift 2FB0:226C far overlay=DYNA plain=dyna_start
/* where the player starts (ax = column, bx = row). al != 0: the stage starts afresh */
void dyna_start_position(void)
{
    ovl_start_regs(dyna_start);
}
#endif /* GAME_LIFT */

/* ---- the routines the game and the overlay reach by their offset (overlay_common.c) ---- */
const OvlRoutine ovl_dyna_routines[] = {
    { .off = 0x0B43, .can_break = dyna_breaks },
    { .off = 0x0B45, .touch = dyna_touched },
    { .off = 0x0B7C, .event = dyna_none },
    { .off = 0x0B7F, .end = dyna_end_nothing },
    { .off = 0x0B80, .event = dyna_first },
    { .off = 0x0C1B, .end = dyna_first_ends },
    { .off = 0x0C22, .event = dyna_rocks_come },
    { .off = 0x0D25, .end = dyna_rocks_go_on },
    { .off = 0x0D26, .event = dyna_flash_starts },
    { .off = 0x0D9A, .end = dyna_flash_ends },
    { .off = 0x0DBA, .event = dyna_vents_come },
    { .off = 0x0EC8, .end = dyna_vents_end },
    { .off = 0x0F11, .event = dyna_drips_come },
    { .off = 0x10E8, .end = dyna_drips_end },
    { .off = 0x1131, .event = dyna_carrier_returns },
    { .off = 0x11AA, .end = dyna_carrier_ends },
    { .off = 0x11B1, .event = dyna_hazards_come },
    { .off = 0x1386, .end = dyna_hazards_end },
    { .off = 0x13BD, .event = dyna_walkers_come },
    { .off = 0x14D5, .end = dyna_walkers_end },
    { .off = 0x14F4, .event = dyna_gate_event },
    { .off = 0x15C9, .end = dyna_gate_ends },
    { .off = 0x15CA, .event = dyna_boss_gate_event },
    { .off = 0x16FD, .end = dyna_boss_ends },
    { .off = 0x170A, .event = dyna_bomb_lands },
    { .off = 0x21DB, .enemies = dyna_stage_frame },
    { .off = 0x2211, .restart = dyna_again_at_start },
    { .off = 0x2229, .restart = dyna_again_at_rocks },
    { .off = 0x2241, .restart = dyna_again_hazards },
    { .off = 0x2259, .restart = dyna_again_at_gate },
    { .off = 0x226C, .start = dyna_start },
    { .off = 0 },
};
