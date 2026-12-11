/* overlay_sonic.c - Mega Man (MM1): SONIC.BIN, Sonicman's stage. Door tiles start events that
 * bring enemies in (and take the last lot away, changing the map back), blocks that only some
 * weapons break, a stretch of tiles that come and go, two gates and the boss, who rises and
 * falls and throws three sonic waves.
 * Source: decomp/mm1/overlays/SONIC.ASM.
 *
 * Plain C (overlay.h, docs/CONVERTING.md): each routine is a static function with parameters
 * and results. The game reaches the entries (the start, can break, touch, the enemies' frame,
 * and the events and no transition as the screen transition), the overlay its events' ends
 * through EVENT_END and the restarts through RESTART: they are in the table at the end, by their
 * offset. The @lift functions are the rig's (#if GAME_LIFT). */
#include "overlay.h"

/* the Sonic stage's map: 200 tiles a row (76 rows); a tile by its column and row. The events
   write 13h to close a way (a wall), 9Ch and 9Eh to open it again (the background: 9Ch its top
   row, 9Eh the rows under it), 8 and 16h for the ladder (16h its top) */
#define SONIC_MAP_W         200
#define SONIC_AT(col, row)  ((row) * SONIC_MAP_W + (col))
#define SONIC_TILE(col, row) MAP8(SONIC_AT(col, row))

/* the overlay's objects */
#define ITEMS           0x02BA          /* items: 02BA-030E dropped, to 039A placed */
#define ITEMS_DROPPED   0x030E
#define ITEMS_LAST      0x039A
#define HOPPERS         0x0442          /* three that hop at the player */
#define HOPPERS_LAST    0x047A
#define WALKERS         0x0496          /* four that walk to and fro and stop */
#define WALKERS_LAST    0x04EA
#define SWOOPERS        0x0506          /* three that come in from the right, in waves */
#define SWOOPERS_LAST   0x053E
#define CHASERS         0x055A          /* three that chase the player inside a box */
#define CHASERS_LAST    0x0592
#define BIG_WALKER      0x05AE          /* a big one that walks to and fro */
#define BOSS            0x05CA          /* Sonicman */
#define WAVES           0x05E6          /* his three sonic waves */
/* tables */
#define DOOR_TILES      0x063A          /* map offsets of the door tiles, FFFFh at the end */
#define DOOR_EVENTS     0x0654          /* the routine for each */
#define SPAWNERS        0x066E          /* fifteen SonicSpawners, to 0732 */
#define SPAWNERS_LAST   0x0732
#define BLOCKS          0x0791          /* the blocks a weapon breaks (OvlBlock), to 07C7 */
#define BLOCKS_LAST     0x07C7
#define WAVE_FRAMES     0x07CD          /* the sonic waves' frames */
/* variables */
#define SEED            0x07D5
#define NEXT_DROP       0x07D7          /* the item slot the next drop goes in */
#define EVENT_END       C16(0x07D9)     /* routine that ends the event running now */
#define RESTART         C16(0x07DB)     /* routine that sets things up again after a death */
#define EVENT_STEP_AT   0x07DD
#define EVENT_STEP      C8(EVENT_STEP_AT)
#define SCREEN_STATE    0x07DE          /* as the game gave it to the enemies */
#define GATE_COL_AT     0x07DF          /* the gate's tile being drawn: map column, row */
#define GATE_ROW_AT     0x07E1
#define GATE_COL        C16(GATE_COL_AT)
#define GATE_ROW        C16(GATE_ROW_AT)
#define MOVE_AT         0x07E3          /* this frame's move of the enemy being done: across, */
#define MOVE_X          CS16(MOVE_AT)
#define MOVE_Y          CS16(MOVE_AT + 2)   /* and up or down */
#define FLASH_VARS      0x07E7          /* the tiles that come and go (OvlFlash), with the camera's tile */
#define CAM_TILE_X      C16(0x07EF)     /* the camera's tile, as the game gave it to the enemies */
#define CAM_TILE_Y      C16(0x07F1)
#define SELF_CALL       0x07F3          /* a far pointer to one of the overlay's own events */

/* routines the variables point at */
enum { A_NO_TRANSITION = 0x0865, A_NOTHING = 0x0868, A_END_FIRST = 0x09A3, A_END_SECOND = 0x0A93,
       A_END_THIRD = 0x0D37, A_FOURTH = 0x0DDD, A_END_FOURTH = 0x101E, A_FIFTH = 0x107C,
       A_END_FIFTH = 0x12AB, A_END_FLASH = 0x1346, A_GATE_NOTHING = 0x143A, A_END_BOSS = 0x1584,
       A_RESTART_START = 0x1FF4, A_RESTART_FOURTH = 0x2007, A_RESTART_FIFTH = 0x201F,
       A_RESTART_GATE = 0x2037 };

/* frames */
#define FR_SPAWNED_BIG  0x0140          /* what the second lot of spawners sends */
#define FR_SPAWNED      0x011C          /* what the others send */
#define FR_WALKER       0x019A          /* walking (and FR_WALKER_B), standing */
#define FR_WALKER_B     0x01AC
#define FR_WALKER_STAND 0x01BE
#define FR_HOPPER       0x01D0          /* standing, hopping */
#define FR_HOPPER_HOP   0x01E2
#define FR_SWOOPER      0x01F4          /* and FR_SWOOPER_B, flapping */
#define FR_SWOOPER_B    0x0206
#define FR_CHASER       0x0218          /* and FR_CHASER_B */
#define FR_CHASER_B     0x022A
#define FR_BIG_WALKER   0x023C          /* and three more as it walks */
#define FR_SONICMAN_A   0x0284          /* falling (two frames), rising */
#define FR_SONICMAN_B   0x0296
#define FR_SONICMAN_RISE 0x02A8
/* an enemy's own words: where the hoppers, walkers and chasers turn back (or stop), and the
   swoopers are gone (lim_left); the chasers' box top and bottom. The chasers start at (vx, vy),
   the swoopers come in at height vy */
#define lim_right       var[0]
#define lim_left        var[1]
#define lim_bottom      var[2]
#define lim_top         var[3]
/* the spawned things' own flags: new (a sound when first seen), blinking */
#define SPAWNED_NEW     0x10
#define SPAWNED_BLINKS  0x40
#define SND_SPAWNED     0x0A

/* a spawner (0Eh bytes): it sends its thing out of a map tile when the thing's wait is over */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW SonicSpawner {
    uint8_t  flags;             /* SPAWN_* */
    uint8_t  dy;                /* added to the tile's middle for the height it comes out at */
    uint16_t obj;               /* the thing it sends */
    uint16_t col, row;          /* the map tile it comes out of */
    int16_t  vx, vy;            /* its speed */
    uint8_t  wait;              /* the thing's wait (anim) before it is sent again */
    uint8_t  tile;              /* the tile: if the map has another there now, the spawner stops */
} SonicSpawner;
GAME_VIEW_END
_Static_assert(sizeof(SonicSpawner) == 0x0E, "SonicSpawner");
#define SPAWN_ON        0x80
#define SPAWN_BLINKS    0x40            /* its thing blinks, and is drawn the frame it is sent */
#define SPAWN_AIM_Y     0x08            /* up or down at the player (with SPAWN_AIM_X: the main way only) */
#define SPAWN_MOVES_Y   0x0C            /* it moves up or down at all */
#define SPAWN_AIM_X     0x02            /* across at the player */
#define SPAWN_MOVES_X   0x03            /* it moves across at all */
static inline SonicSpawner *sonic_spawner(uint16_t off) { return (SonicSpawner *)&C8(off); }
static inline OvlBlock *sonic_block(int k) { return (OvlBlock *)&C8(BLOCKS + k * sizeof(OvlBlock)); }
static inline OvlFlash *sonic_flash(void) { return (OvlFlash *)&C8(FLASH_VARS); }

static const OvlDrops sonic_drops = { SEED, NEXT_DROP, ITEMS, ITEMS_DROPPED, SCREEN_STATE };
static const OvlDoors sonic_doors = { DOOR_TILES, DOOR_EVENTS, A_NO_TRANSITION, EVENT_STEP_AT };

/* end the event running now (its routine at EVENT_END, which may change the answer), and say
   what ends the next */
static void sonic_event_end(Mm1Transition *t, uint16_t next)
{
    ovl_run_end(EVENT_END, t);
    EVENT_END = next;
}

/* ---- random numbers, blocks, doors ---- */

static uint16_t sonic_rand_next(void)
{
    return ovl_rand_next(SEED);
}

/* can a weapon break the block at a map offset? The blocks in the table take damage by weapon
   (Dyna's as Volt's) until their energy is gone: 1 then */
static int sonic_breaks(uint16_t arm, uint16_t at)
{
    return ovl_breaks(BLOCKS, BLOCKS_LAST, arm, at);
}

/* the player touches a door tile: its event */
static Mm1Touched sonic_touched(uint8_t state, uint16_t door)
{
    return ovl_touched(&sonic_doors, state, door);
}

/* the screen transition when there is none */
static void sonic_none(Mm1Transition *t, const OvlCamera *cam)
{
    ovl_none(t, cam);
}

/* the end of an event that needs no tidying up */
static void sonic_end_nothing(Mm1Transition *t)
{
    (void)t;
}

/* ---- what the events set up ---- */

/* a hopper: energy 1, standing at x, y, turning back at left and right */
static void sonic_arm_hopper(Mm1Obj *o, uint16_t x, uint16_t y, uint16_t left, uint16_t right)
{
    o->flags |= OBJ_ACTIVE;
    o->state = 0;
    o->vy = 0;
    o->energy = 1;
    o->damage = 4;
    o->frame = FR_HOPPER;
    o->x = x;
    o->y = y;
    o->lim_left = left;
    o->lim_right = right;
}

/* a walker: energy 2, at x, y, turning back at left and right */
static void sonic_arm_walker(Mm1Obj *o, uint16_t x, uint16_t y, uint16_t left, uint16_t right)
{
    o->flags |= OBJ_ACTIVE;
    o->energy = 2;
    o->damage = 6;
    o->frame = FR_WALKER;
    o->x = x;
    o->y = y;
    o->lim_left = left;
    o->lim_right = right;
}

/* a chaser: after delay frames it starts at x, y (and comes again at least wait frames after it
   is destroyed), kept inside the box */
static void sonic_arm_chaser(Mm1Obj *o, uint8_t delay, uint8_t wait, uint16_t x, uint16_t y,
                             uint16_t left, uint16_t right, uint16_t top, uint16_t bottom)
{
    o->flags |= OBJ_AGAIN;
    o->energy = 1;
    o->damage = 4;
    o->frame = FR_CHASER;
    o->anim = delay;
    o->count = wait;
    o->vx = (int16_t)x;
    o->vy = (int16_t)y;
    o->lim_left = left;
    o->lim_right = right;
    o->lim_top = top;
    o->lim_bottom = bottom;
}

/* a swooper: after delay frames it comes in at height y, flying at speed vx, gone left of 30h */
static void sonic_arm_swooper(Mm1Obj *o, uint8_t delay, int16_t vx, uint16_t y)
{
    o->flags |= OBJ_AGAIN;
    o->energy = 4;
    o->damage = 4;
    o->frame = FR_SWOOPER;
    o->facing = 0xFF;
    o->count = delay;
    o->vx = vx;
    o->vy = (int16_t)y;
    o->lim_left = 0x30;
}

/* switch the spawners first..last (k-th of the table) on: each one's thing waits its time,
   then shows frame, damage dmg. The original leaves the last one's thing in bx, which the event
   answers with: the touch's transition */
static void sonic_arm_spawners(Mm1Transition *t, int first, int last, uint16_t frame, uint8_t dmg)
{
    for (int k = first; k <= last; k++) {
        SonicSpawner *spw = sonic_spawner((uint16_t)(SPAWNERS + k * sizeof(SonicSpawner)));
        spw->flags |= SPAWN_ON;
        Mm1Obj *o = ovl_obj(spw->obj);
        o->anim = spw->wait;
        o->frame = frame;
        o->damage = dmg;
        t->right = spw->obj;                        /* (as the original leaves it: bx) */
        REGS(bx = spw->obj);
    }
}

static void sonic_spawners_off(int first, int last)
{
    for (int k = first; k <= last; k++) sonic_spawner((uint16_t)(SPAWNERS + k * sizeof(SonicSpawner)))->flags &= ~SPAWN_ON;
}

/* event at the start: two chasers and two hoppers. No transition */
static void sonic_first_lot(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    sonic_event_end(t, A_END_FIRST);
    RESTART = A_RESTART_START;
    sonic_arm_chaser(ovl_obj(CHASERS), 0x1E, 0x18, 0xB0, 0x168, 0xB0, 0x318, 0x168, 0x1D8);
    sonic_arm_chaser(ovl_obj(CHASERS) + 1, 0x32, 6, 0x250, 0x168, 0xB0, 0x318, 0x168, 0x1D8);
    sonic_arm_hopper(ovl_obj(HOPPERS), 0xAA, 0x1DC, 0xAA, 0x2B0);
    sonic_arm_hopper(ovl_obj(HOPPERS) + 1, 0x258, 0x1DC, 0xAA, 0x2B0);
    ovl_answer(t, 0);
    REGS(flags_zc(1, 0));
}

/* An event's end may leave ax as the answer of the event that ends it (the gates' first steps
   keep it): those that do say so, through ovl_answer */

/* the end of the first event: those enemies go, the way on opens (map tiles), the two blocks
   there get their energy back */
static void sonic_first_ends(Mm1Transition *t)
{
    Mm1Obj *c = ovl_obj(CHASERS), *h = ovl_obj(HOPPERS);
    c[0].flags &= ~(OBJ_ACTIVE | OBJ_AGAIN);
    c[1].flags &= ~(OBJ_ACTIVE | OBJ_AGAIN);
    h[0].flags &= ~OBJ_ACTIVE;
    h[1].flags &= ~OBJ_ACTIVE;
    REGS(flags_zc(h[1].flags == 0, 0));
    SONIC_TILE(43, 26) = SONIC_TILE(44, 26) = 0x9C;
    SONIC_TILE(43, 27) = SONIC_TILE(44, 27) = 0x9E;
    SONIC_TILE(43, 28) = SONIC_TILE(44, 28) = 0x9E;
    SONIC_TILE(43, 29) = SONIC_TILE(44, 29) = 0x9E;
    sonic_block(0)->energy = 8;
    sonic_block(1)->energy = 8;
    ovl_answer(t, 0x9E9C);                          /* (as the original leaves it: ax) */
}

/* second event: three spawners and a walker. No transition (bx the last spawner's thing) */
static void sonic_second_lot(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    sonic_event_end(t, A_END_SECOND);
    sonic_arm_spawners(t, 0, 2, FR_SPAWNED_BIG, 4);
    sonic_arm_walker(ovl_obj(WALKERS), 0x3F8, 0x1DB, 0x3E8, 0x528);
    ovl_answer(t, 0);
    REGS(flags_zc(1, 0));
}

/* the end of the second event: they go, three tiles open, three blocks get their energy back */
static void sonic_second_ends(Mm1Transition *t)
{
    sonic_spawners_off(0, 2);
    Mm1Obj *w = ovl_obj(WALKERS);
    w->flags &= ~OBJ_ACTIVE;
    REGS(flags_zc(w->flags == 0, 0));
    SONIC_TILE(76, 21) = SONIC_TILE(66, 25) = SONIC_TILE(84, 25) = 1;
    sonic_block(7)->energy = 1;
    sonic_block(8)->energy = 1;
    sonic_block(9)->energy = 1;
    t->state = 1;                                   /* (as the original leaves it: al) */
    REGS(al = 1);
}

/* third event: five spawners and three walkers. No transition */
static void sonic_third_lot(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    sonic_event_end(t, A_END_THIRD);
    sonic_arm_spawners(t, 3, 7, FR_SPAWNED, 6);
    Mm1Obj *w = ovl_obj(WALKERS);
    sonic_arm_walker(w, 0x44C, 0x28B, 0x438, 0x488);
    sonic_arm_walker(w + 1, 0x578, 0x2DB, 0x548, 0x5F8);
    sonic_arm_walker(w + 2, 0x44C, 0x2EB, 0x438, 0x498);
    ovl_answer(t, 0);
    REGS(flags_zc(1, 0));
}

/* a hopper woken by a door tile on its own (unless it is about already), its wait at 5. No
   transition */
static void sonic_wake_hopper(Mm1Transition *t, Mm1Obj *o, uint16_t x, uint16_t y)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        o->flags |= OBJ_ACTIVE;
        o->anim = 5;
        o->energy = 1;
        o->damage = 4;
        o->frame = FR_HOPPER;
        o->x = x;
        o->y = y;
        o->lim_left = 0xD8;
        o->lim_right = 0x3D8;
        o->state = 0;
        o->vy = 0;
    }
    ovl_answer(t, 0);
    REGS(flags_zc(1, 0));
}

/* events: the first, second, third hopper */
static void sonic_hopper_a_wakes(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    sonic_wake_hopper(t, ovl_obj(HOPPERS), 0x298, 0x31B);
}

static void sonic_hopper_b_wakes(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    sonic_wake_hopper(t, ovl_obj(HOPPERS) + 1, 0x1B8, 0x31B);
}

static void sonic_hopper_c_wakes(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    sonic_wake_hopper(t, ovl_obj(HOPPERS) + 2, 0xD8, 0x31B);
}

/* the ladder down (map offsets, top to bottom) */
static const uint16_t sonic_ladder[5] = { SONIC_AT(114, 56), SONIC_AT(114, 57), SONIC_AT(114, 58), SONIC_AT(114, 59), SONIC_AT(114, 60) };

/* event: the ladder down is taken away behind the player (tile 13h). No transition */
static void sonic_ladder_closes(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    for (int k = 0; k < 5; k++) MAP8(sonic_ladder[k]) = 0x13;
    ovl_answer(t, 0);
    REGS(flags_zc(1, 0));
}

/* the end of the third event: its enemies and the hoppers go, the map and the ladder come back,
   five blocks get their energy back */
static void sonic_third_ends(Mm1Transition *t)
{
    sonic_spawners_off(3, 7);
    for (Mm1Obj *w = ovl_obj(WALKERS); w <= ovl_obj(WALKERS) + 2; w++) w->flags &= ~OBJ_ACTIVE;
    for (Mm1Obj *h = ovl_obj(HOPPERS); h <= ovl_obj(HOPPERS_LAST); h++) h->flags &= ~OBJ_ACTIVE;
    REGS(flags_zc(ovl_obj(HOPPERS_LAST)->flags == 0, 0));
    SONIC_TILE(92, 48) = 0x9C;
    SONIC_TILE(92, 49) = 0x9E;
    SONIC_TILE(104, 58) = SONIC_TILE(105, 58) = SONIC_TILE(106, 58) = 0x9C;
    SONIC_TILE(104, 59) = SONIC_TILE(105, 59) = SONIC_TILE(106, 59) = 0x9E;
    for (int k = 2; k <= 6; k++) sonic_block(k)->energy = 1;
    for (int k = 0; k < 4; k++) MAP8(sonic_ladder[k]) = 8;
    MAP8(sonic_ladder[4]) = 0x16;
    ovl_answer(t, 0x1608);                          /* (as the original leaves it: ax) */
}

/* fourth event: five spawners, four walkers, three swoopers; two tiles closed. No transition */
static void sonic_fourth_lot(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    sonic_event_end(t, A_END_FOURTH);
    RESTART = A_RESTART_FOURTH;
    sonic_arm_spawners(t, 8, 12, FR_SPAWNED, 6);
    Mm1Obj *w = ovl_obj(WALKERS);
    sonic_arm_walker(w, 0x190, 0x3FB, 0x178, 0x218);
    /* the second walker: the original sets the third's damage here, not its own */
    w[1].flags |= OBJ_ACTIVE;
    w[1].energy = 2;
    w[2].damage = 6;
    w[1].frame = FR_WALKER;
    w[1].x = 0x4B0;
    w[1].y = 0x3FB;
    w[1].lim_left = 0x488;
    w[1].lim_right = 0x508;
    sonic_arm_walker(w + 2, 0x7D0, 0x3FB, 0x7C8, 0x838);
    sonic_arm_walker(w + 3, 0x8FC, 0x3FB, 0x8D8, 0x958);
    Mm1Obj *s = ovl_obj(SWOOPERS);
    sonic_arm_swooper(s, 0x2A, -4, 0x418);
    sonic_arm_swooper(s + 1, 0x3A, -6, 0x43E);
    sonic_arm_swooper(s + 2, 0x22, -4, 0x464);
    SONIC_TILE(107, 58) = SONIC_TILE(107, 59) = 0x13;
    ovl_answer(t, 0);
    REGS(flags_zc(1, 0));
}

/* the end of the fourth event: its enemies go, the two tiles open */
static void sonic_fourth_ends(Mm1Transition *t)
{
    sonic_spawners_off(8, 12);
    for (Mm1Obj *w = ovl_obj(WALKERS); w <= ovl_obj(WALKERS_LAST); w++) w->flags &= ~OBJ_ACTIVE;
    for (Mm1Obj *s = ovl_obj(SWOOPERS); s <= ovl_obj(SWOOPERS_LAST); s++) s->flags &= ~OBJ_ACTIVE;
    REGS(flags_zc(ovl_obj(SWOOPERS_LAST)->flags == 0, 0));
    SONIC_TILE(107, 58) = 0x9C;
    SONIC_TILE(107, 59) = 0x9E;
    ovl_answer(t, 0x9E9C);                          /* (as the original leaves it: ax) */
}

/* fifth event: two spawners, three chasers, two hoppers and two walkers. No transition */
static void sonic_fifth_lot(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    sonic_event_end(t, A_END_FIFTH);
    RESTART = A_RESTART_FIFTH;
    sonic_arm_spawners(t, 13, 14, FR_SPAWNED, 6);
    Mm1Obj *c = ovl_obj(CHASERS);
    sonic_arm_chaser(c, 0x14, 0x20, 0x828, 0x25A, 0x6D8, 0xAA8, 0x258, 0x338);
    sonic_arm_chaser(c + 1, 0x14, 0x20, 0x918, 0x25A, 0x6D8, 0xAA8, 0x258, 0x338);
    sonic_arm_chaser(c + 2, 0x14, 0x20, 0xA88, 0x25A, 0x6D8, 0xAA8, 0x258, 0x338);
    sonic_arm_hopper(ovl_obj(HOPPERS), 0x694, 0x1BC, 0x688, 0x708);
    sonic_arm_hopper(ovl_obj(HOPPERS) + 1, 0x79C, 0x1BC, 0x778, 0x7C8);
    sonic_arm_walker(ovl_obj(WALKERS), 0x8FC, 0x17B, 0x888, 0x988);
    sonic_arm_walker(ovl_obj(WALKERS) + 1, 0x7D0, 0x15B, 0x6D8, 0x868);
    ovl_answer(t, 0);
    REGS(flags_zc(1, 0));
}

/* the end of the fifth event: its enemies go */
static void sonic_fifth_ends(Mm1Transition *t)
{
    (void)t;
    sonic_spawners_off(13, 14);
    for (Mm1Obj *c = ovl_obj(CHASERS); c <= ovl_obj(CHASERS_LAST); c++) c->flags &= ~(OBJ_ACTIVE | OBJ_AGAIN);
    Mm1Obj *h = ovl_obj(HOPPERS), *w = ovl_obj(WALKERS);
    h[0].flags &= ~OBJ_ACTIVE;
    h[1].flags &= ~OBJ_ACTIVE;
    w[0].flags &= ~OBJ_ACTIVE;
    w[1].flags &= ~OBJ_ACTIVE;
    REGS(flags_zc(w[1].flags == 0, 0));
}

/* event: the big walker, and the tiles that come and go (the script at 0740h). No transition */
static void sonic_flash_lot(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    sonic_event_end(t, A_END_FLASH);
    Mm1Obj *o = ovl_obj(BIG_WALKER);
    o->flags |= OBJ_ACTIVE;
    o->energy = 8;
    o->damage = 6;
    o->frame = FR_BIG_WALKER;
    o->x = 0x898;
    o->y = 0xF8;
    o->lim_left = 0x808;
    o->lim_right = 0x928;
    OvlFlash *f = sonic_flash();
    f->start = 0x740;
    f->at = 0x740;
    f->wrap = 0x7F;
    f->count = 0;
    f->hurts = 0;
    ovl_answer(t, 0);
    REGS(flags_zc(1, 0));
}

/* the end of that: the big walker goes, the tiles stop */
static void sonic_flash_ends(Mm1Transition *t)
{
    (void)t;
    Mm1Obj *o = ovl_obj(BIG_WALKER);
    o->flags &= ~OBJ_ACTIVE;
    REGS(flags_zc(o->flags == 0, 0));
    sonic_flash()->at = 0;
}

/* ---- the gates ---- */

/* the two gates' variables and tiles (opening 6, 8, 7; closing 6, 5), the player walked 8 right */
static const Gate sonic_gate_vars = { EVENT_STEP_AT, GATE_COL_AT, GATE_ROW_AT, 6, 8, 7, 6, 5, 8 };

/* event: the gate before the boss's corridor (overlay.h: ovl_gate_step). Its first step (at
   the touch): the event before ends, the tiles stop, the gate is at column 96h, a sound; the
   answer as the touch gave it, or as the end left it */
static void sonic_gate_event(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    if (EVENT_STEP != 0) {
        ovl_gate_step(&sonic_gate_vars, t);
        return;
    }
    sonic_event_end(t, A_GATE_NOTHING);
    RESTART = A_RESTART_GATE;
    sonic_flash()->at = 0;
    GATE_ROW = 7;
    GATE_COL = 0x96;
    EVENT_STEP++;
    ovl_sound_keep_ax(SND_GATE);                    /* (play_sound's flags) */
}

/* the end of the gate's event: nothing */
static void sonic_gate_ends(Mm1Transition *t)
{
    (void)t;
}

/* event: the boss's gate. Its first step: the event before ends, Sonicman comes in (his waves
   not out), the gate is at column A9h, a sound. After the gate the player is walked right to the
   next tile boundary while the camera's x is short of A90h (80h: the game waits), then down to
   one if its y is above 50h; then it is over (1) */
static void sonic_boss_gate_event(Mm1Transition *t, const OvlCamera *cam)
{
    if (EVENT_STEP == 0) {
        sonic_event_end(t, A_END_BOSS);
        GATE_ROW = 7;
        GATE_COL = 0xA9;
        Mm1Obj *b = ovl_obj(BOSS), *w = ovl_obj(WAVES);
        b->flags |= OBJ_ACTIVE;
        b->energy = 0x20;
        b->damage = 6;
        b->frame = FR_SONICMAN_A;
        b->facing = 0xFF;
        b->x = 0xBB0;
        b->y = 0xE8;
        b->vy = -2;
        w->flags &= ~OBJ_ACTIVE;
        w->anim = 0x40;
        EVENT_STEP++;
        ovl_sound_keep_ax(SND_GATE);
        return;
    }
    if (ovl_gate_step(&sonic_gate_vars, t)) return;
    if (cam->x < 0xA90) {
        ovl_answer_walk(t, SCREEN_CHANGING, (uint16_t)(((cam->x & 7) ^ 7) + 1), 0);
        REGS(flags_zc(0, 0));
        return;
    }
    ovl_answer(t, 1);
    REGS(flags_zc(cam->y == 0x50, 0));
    if (cam->y >= 0x50) return;
    ovl_answer_walk(t, SCREEN_CHANGING, 0, (uint16_t)(((cam->y & 7) ^ 7) + 1));
    REGS(flags_zc(0, 0));
}

/* the end of the boss's event: he goes */
static void sonic_boss_ends(Mm1Transition *t)
{
    (void)t;
    Mm1Obj *b = ovl_obj(BOSS);
    b->flags &= ~OBJ_ACTIVE;
    REGS(flags_zc(b->flags == 0, 0));
}

/* ---- the enemies ---- */

/* the tiles that come and go: a script of 8-byte steps (count, tile, column, row, sound), FFh
   at the end. Every step whose count has come is done: the tile put in the map, drawn if on
   screen (and hurting the player if the tiles hurt), its sound played */
static void sonic_flash_frame(void)
{
    ovl_flash_tiles(FLASH_VARS);
}

static OvlHit sonic_hit(Mm1Obj *o, uint8_t kind)
{
    return ovl_collide_obj(o, kind);
}

/* spawner spw sends its thing o out of its tile, aimed as its flags say: 0 if the map has another
   tile there now (the spawner stops) */
static int sonic_spawner_sends(const SonicSpawner *spw, Mm1Obj *o)
{
    uint16_t at = (uint16_t)(MAP_ROW(spw->row) + spw->col);
    REGS(es = ovl_header()->map.seg);               /* (as the original leaves them: the cell, */
    ovl_leaves_bx((uint16_t)(ovl_header()->map.off + at));
    ovl_leaves_ax((uint16_t)((ovl_header()->map.off & 0xFF00) | spw->tile));    /* and al the tile compared) */
    if (MAP8(at) != spw->tile) return 0;
    o->anim = spw->wait;
    o->x = (uint16_t)((spw->col << 4) + 8);
    int16_t vx = spw->vx;
    /* the player's place from o (set when it aims across; else the original's dx and cx, read
       only aiming up or down alone, which no spawner here does) */
    uint16_t across = 0, down = 0;
    REGS(across = dx; down = cx);
    if (spw->flags & SPAWN_AIM_X) {
        Mm1Obj *pl = ovl_player();
        REGS(es = ovl_header()->player.seg);        /* (as the original leaves them) */
        ovl_leaves_bx(ovl_header()->player.off);
        down = pl->y;
        across = (uint16_t)(pl->x - o->x);
        if (across & 0x8000) {
            vx = (int16_t)-vx;
            across = (uint16_t)-across;
        }
    }
    o->vx = vx;
    o->facing = (uint8_t)((uint16_t)vx >> 8);
    o->y = (uint16_t)((spw->row << 4) + 8 + spw->dy);
    o->vy = spw->vy;
    uint16_t last = (uint16_t)spw->vy;               /* the original's ax */
    if (spw->flags & SPAWN_AIM_Y) {
        down -= o->y;
        if (down & 0x8000) {
            o->vy = (int16_t)-o->vy;
            down = (uint16_t)-down;
        }
        if (spw->flags & SPAWN_AIM_X) {              /* only the main way */
            last = across >> 1;
            if (last >= down) o->vy = 0;
            else {
                last = down >> 1;
                if (last >= across) o->vx = 0;
            }
        }
    }
    ovl_leaves_ax(last);                            /* (as the original leaves them) */
    REGS(cx = down; dx = across);
    o->flags = OBJ_ACTIVE | SPAWNED_NEW;
    return 1;
}

/* the spawners (SonicSpawner). When its thing's wait runs out, a spawner sends it out again from
   its tile (and stops if the tile has been changed), aimed at the player as its flags say. Then
   the thing is drawn (a sound when it first shows; gone off screen), moved, hits the player */
static void sonic_spawners_frame(void)
{
#if GAME_LIFT
    uint16_t ssi = si;
#endif
    OvlSaved s = ovl_enter();
    for (uint16_t off = SPAWNERS; off <= SPAWNERS_LAST; off += sizeof(SonicSpawner)) {
        SonicSpawner *spw = sonic_spawner(off);
        if (!(spw->flags & SPAWN_ON)) continue;
        Mm1Obj *o = ovl_obj(spw->obj);
        if ((int8_t)--o->anim < 0) {                /* its wait is over: sent again */
            if (!sonic_spawner_sends(spw, o)) {
                spw->flags &= ~SPAWN_ON;
                continue;
            }
            if (!(spw->flags & SPAWN_BLINKS)) continue;
            o->flags |= SPAWNED_BLINKS;
        }
        if (!(o->flags & OBJ_ACTIVE)) continue;
        uint16_t frame = o->frame;
        if ((o->flags & SPAWNED_BLINKS) && (++o->count & 2)) frame += FRAME_SIZE;
        if (ovl_queue(o, frame, QUEUE_FRONT).got != QS_QUEUED) o->flags &= ~(OBJ_ACTIVE | SPAWNED_NEW);  /* off screen: gone */
        else if (o->flags & SPAWNED_NEW) {
            o->flags &= ~SPAWNED_NEW;
            ovl_sound(SND_SPAWNED);
            sh_sound_at(SND_SPAWNED, o->x);
        }
        if (spw->flags & SPAWN_MOVES_X) o->x += o->vx;
        if (spw->flags & SPAWN_MOVES_Y) o->y += o->vy;
        sonic_hit(o, HIT_THROUGH);
    }
    ovl_leave(s);
    REGS(si = ssi);
}

/* enemy o walks MOVE_X (turned round when it faces left), turning back at walls and at its
   limits */
static void sonic_walks(Mm1Obj *o)
{
    if (o->facing & 0x80) MOVE_X = (int16_t)-MOVE_X;
    Mm1Move m = ovl_move_x(o, MOVE_X);
    if (m.hit) o->facing = (uint8_t)~o->facing;
    o->x += m.move;
    if (o->x > o->lim_right) o->facing = 0xFF;
    else if (o->x <= o->lim_left) o->facing = 0;
}

/* the buster takes a unit a hit from enemy o (n hits): 1 if it is beaten. The original counts
   the hits down in cx, left so */
static int sonic_buster_takes(Mm1Obj *o, uint8_t n)
{
    REGS(ch = 0);
    for (;;) {
        if ((int8_t)o->energy-- <= 1) break;
        if (--n == 0) break;
    }
    REGS(cl = n);
    return n != 0;
}

/* shots that hit enemy o: the buster takes a unit a hit, Sonic does nothing, Volt, Dyna and
   explosions destroy it. 1 if it is beaten. The original counts the weapon down in ah (left so) */
static int sonic_buster_hurts(Mm1Obj *o, OvlHit h)
{
    if (h.hits == 0) return 0;
    if (h.hits & HIT_BLAST) return 1;
    uint8_t arm = (uint8_t)(h.arm - 1);
    ovl_leaves_ah(arm);                             /* (as the original leaves it) */
    if (!(arm & 0x80)) {                            /* Sonic nothing, Volt and Dyna destroy it */
        REGS(ch = 0);
        ovl_leaves_ah(--arm);
        return !(arm & 0x80);
    }
    return sonic_buster_takes(o, h.hits);
}

/* the hoppers: stand, then after a random wait hop toward the player; one hit destroys them */
static void sonic_hoppers_frame(void)
{
    ovl_hoppers(&sonic_drops, HOPPERS, HOPPERS_LAST, MOVE_AT, FR_HOPPER, FR_HOPPER_HOP);
}

/* the walkers: walk (4 a frame) for a while, stand for a random while, turning back at walls
   and their limits; the buster takes a unit a hit, Sonic does nothing, the others destroy them */
static void sonic_walkers_frame(void)
{
    OvlSaved s = ovl_enter();
    for (Mm1Obj *o = ovl_obj(WALKERS); o <= ovl_obj(WALKERS_LAST); o++) {
        if (!(o->flags & OBJ_ACTIVE)) continue;
        ovl_queue(o, o->frame, QUEUE_BACK);
        if (ovl_frozen(&sonic_drops)) continue;
        if (o->energy == 0) {
            ovl_burst(&sonic_drops, o);
            continue;
        }
        MOVE_X = 0;
        if (o->frame == FR_WALKER_STAND && --o->count != 0)     /* standing */
            o->anim = (uint8_t)((rol16(sonic_rand_next(), 5) & 0x1F) + 0x20);
        else if (--o->anim != 0) {                  /* walking */
            MOVE_X = 4;
            o->frame = o->anim & 2 ? FR_WALKER_B : FR_WALKER;
        } else {                                    /* it stops for a while */
            o->count = (uint8_t)((rol16(sonic_rand_next(), 3) & 7) + 8);
            o->frame = FR_WALKER_STAND;
        }
        sonic_walks(o);
        if (sonic_buster_hurts(o, sonic_hit(o, HIT_SHOTS))) ovl_beaten(o);
    }
    ovl_loop_end(WALKERS, WALKERS_LAST);
    ovl_leave(s);
}

/* swooper o is gone for a random while */
static void sonic_swooper_rests(Mm1Obj *o)
{
    o->flags &= ~OBJ_ACTIVE;
    uint16_t r = rol16(sonic_rand_next(), 5);
    o->count = (uint8_t)((r & 0x1C) + 0x30);
    ovl_leaves_ax((uint16_t)((r & 0xFF00) | o->count));    /* (as the original leaves it) */
}

/* the swoopers: after their wait they come in at the right edge of the screen and fly left at
   their speed until past their end or the screen's left edge, then wait a random while again;
   the buster takes a unit a hit, Sonic does nothing, the others destroy them */
static void sonic_swoopers_frame(void)
{
    OvlSaved s = ovl_enter();
    for (Mm1Obj *o = ovl_obj(SWOOPERS); o <= ovl_obj(SWOOPERS_LAST); o++) {
        if (!(o->flags & OBJ_AGAIN)) continue;
        if (!(o->flags & OBJ_ACTIVE)) {             /* waiting: then in at the right edge */
            if ((int8_t)--o->count >= 0) continue;
            o->flags |= OBJ_ACTIVE;
            o->frame = FR_SWOOPER;
            o->energy = 4;
            o->x = (uint16_t)((CAM_TILE_X + 0x14) << 4);
            o->y = (uint16_t)o->vy;
            ovl_leaves_ax(o->y);                    /* (as the original leaves it) */
            continue;
        }
        ovl_queue(o, o->frame, QUEUE_FRONT);
        if (ovl_frozen(&sonic_drops)) continue;
        if (o->energy == 0) {
            if (ovl_burst(&sonic_drops, o)) sonic_swooper_rests(o);
            continue;
        }
        o->frame = ++o->anim & 4 ? FR_SWOOPER_B : FR_SWOOPER;
        o->x += o->vx;
        if (o->lim_left > o->x || (uint16_t)(CAM_TILE_X << 4) >= o->x) {    /* past its end, or the screen's */
            sonic_swooper_rests(o);
            continue;
        }
        if (sonic_buster_hurts(o, sonic_hit(o, HIT_SHOTS))) ovl_beaten(o);
    }
    ovl_loop_end(SWOOPERS, SWOOPERS_LAST);
    ovl_leave(s);
}

/* a chaser's step toward the player, d away: 4, or -4, or 0 when it is less than 4 behind */
static int16_t sonic_chase_step(uint16_t d)
{
    if (!(d & 0x8000)) return 4;
    return ((uint16_t)(d + 4) & 0x8000) ? -4 : 0;
}

/* chaser o closes in on the player, inside its box */
static void sonic_chaser_closes_in(Mm1Obj *o)
{
    Mm1Obj *pl = ovl_player();
    MOVE_X = sonic_chase_step((uint16_t)(pl->x - 2 - o->x));
    MOVE_Y = sonic_chase_step((uint16_t)(pl->y - 0x14 - o->y));
    o->x += MOVE_X;
    o->facing = (uint8_t)((uint16_t)MOVE_X >> 8);
    o->y += MOVE_Y;
    if (o->lim_left > o->x) o->x = o->lim_left;
    else if (o->lim_right <= o->x) o->x = o->lim_right;
    if (o->lim_top > o->y) o->y = o->lim_top;
    else if (o->lim_bottom <= o->y) o->y = o->lim_bottom;
}

/* the chasers: after their wait they appear at their start and close in on the player (4 a
   frame, every other frame) inside their box; one hit destroys them, and they come back after
   a random wait */
static void sonic_chasers_frame(void)
{
    OvlSaved s = ovl_enter();
    for (Mm1Obj *o = ovl_obj(CHASERS); o <= ovl_obj(CHASERS_LAST); o++) {
        if (!(o->flags & OBJ_ACTIVE)) {             /* after its wait: at its start */
            if ((o->flags & OBJ_AGAIN) && (int8_t)--o->anim < 0) {
                o->flags |= OBJ_ACTIVE;
                o->energy = 1;
                o->x = (uint16_t)o->vx;
                o->y = (uint16_t)o->vy;
                ovl_leaves_ax(o->y);                /* (as the original leaves it) */
            }
            continue;
        }
        ovl_queue(o, o->frame, QUEUE_BACK | QUEUE_OPAQUE);
        if (ovl_frozen(&sonic_drops)) continue;
        if (o->energy == 0) {
            if (ovl_burst(&sonic_drops, o)) {       /* again after a while */
                uint16_t r = rol16(sonic_rand_next(), 4);
                o->anim = (uint8_t)((r & 0x0F) + o->count);
                ovl_leaves_ax((uint16_t)((r & 0xFF00) | o->anim));    /* (as the original leaves it) */
                o->frame = FR_CHASER;
            }
            continue;
        }
        o->frame = ++o->anim & 2 ? FR_CHASER_B : FR_CHASER;
        if (o->anim & 1) sonic_chaser_closes_in(o);    /* every other frame */
        if (sonic_hit(o, HIT_SHOTS).hits) ovl_beaten(o);
    }
    ovl_loop_end(CHASERS, CHASERS_LAST);
    ovl_leave(s);
}

/* shots that hit the big walker o: explosions take two units, the buster a unit a hit, the
   other weapons nothing. 1 if it is beaten. The original counts the weapon down in ah (left so) */
static int sonic_big_walker_hurt(Mm1Obj *o, OvlHit h)
{
    uint8_t n = h.hits;
    if (n == 0) return 0;
    if (n & HIT_BLAST) {
        int8_t e = (int8_t)o->energy;
        o->energy -= 2;
        if (e <= 2) return 1;
        n &= ~HIT_BLAST;
        REGS(cl = n);                               /* (as the original leaves it) */
        if (n == 0) return 0;
    }
    uint8_t arm = (uint8_t)(h.arm - 1);
    ovl_leaves_ah(arm);                             /* (as the original leaves it) */
    if (!(arm & 0x80)) {
        REGS(ch = 0);
        return 0;
    }
    return sonic_buster_takes(o, n);
}

/* the big walker: walks to and fro between its limits (and walls); explosions take two units,
   only the buster hurts it otherwise. Destroyed, it comes back at its start */
static void sonic_big_walker_frame(void)
{
    OvlSaved s = ovl_enter();
    Mm1Obj *o = ovl_obj(BIG_WALKER);
    if (!(o->flags & OBJ_ACTIVE)) goto done;
    ovl_queue(o, o->frame, QUEUE_BACK);
    if (ovl_frozen(&sonic_drops)) goto done;
    if (o->energy == 0) {
        if (ovl_burst(&sonic_drops, o)) {           /* it comes back at its start */
            o->flags |= OBJ_ACTIVE;
            o->energy = 8;
            o->frame = FR_BIG_WALKER;
            o->x = 0x9C8;
            o->y = 0xF8;
        }
        goto done;
    }
    MOVE_X = 4;
    ++o->anim;
    o->frame = (uint16_t)(FR_BIG_WALKER + (o->anim & 4 ? FRAME_SIZE : 0) + (o->anim & 8 ? 2 * FRAME_SIZE : 0));
    sonic_walks(o);
    if (sonic_big_walker_hurt(o, sonic_hit(o, HIT_SHOTS | HIT_THROUGH))) ovl_beaten(o);
done:
    ovl_loop_end(BIG_WALKER, BIG_WALKER);
    ovl_leave(s);
}

static const OvlSonicman sonic_sonicman = { BOSS, WAVES, FR_SONICMAN_RISE, FR_SONICMAN_A, FR_SONICMAN_B,
                                            0xA8, 0xE8, 0xB4, WAVE_FRAMES, 0, 0 };

/* Sonicman: faces the player, rises and falls (turning at heights A8h and E8h), aiming his move
   across at the player at the top; his energy bar; at height B4h, when his waves are not out,
   he throws three. Explosions take 10h, the buster a unit a hit, Sonic nothing, Volt and Dyna two.
   Beaten: the frame is over, where he was */
static OvlFrame sonic_boss_frame(void)
{
    return ovl_sonicman(&sonic_drops, &sonic_sonicman);
}

/* the items */
static void sonic_items_frame(void)
{
    ovl_update_items(ITEMS, ITEMS_DROPPED, ITEMS_LAST, SCREEN_STATE);
}

/* the enemies' frame, with the screen state and the camera's tile. The boss's, last, says
   whether it is over */
static OvlFrame sonic_enemies_frame(uint8_t screen, uint16_t col, uint16_t row)
{
    C8(SCREEN_STATE) = screen;
    CAM_TILE_X = col;
    CAM_TILE_Y = row;
    sonic_rand_next();
    sonic_spawners_frame();
    sonic_flash_frame();
    sonic_hoppers_frame();
    sonic_walkers_frame();
    sonic_swoopers_frame();
    sonic_chasers_frame();
    sonic_big_walker_frame();
    sonic_items_frame();
    return sonic_boss_frame();
}

/* ---- the stage's start, and after a death ---- */

/* after a death at the start: the event running ends; the start is column 2, row 6 */
static OvlStart sonic_restart_at_start(void)
{
    Mm1Transition none;
    sonic_event_end(&none, A_NOTHING);
    return (OvlStart){ 2, 6 };
}

/* after a death past the fourth event: it runs again (through a far pointer to it), the start
   is column 3, row 3Eh */
static OvlStart sonic_restart_at_fourth(void)
{
    C16(SELF_CALL + 2) = OVL_SEG;
    C16(SELF_CALL) = A_FOURTH;
    Mm1Transition again;
    sonic_fourth_lot(&again, NULL);
    return (OvlStart){ 3, 0x3E };
}

/* after a death past the fifth event: it runs again, the start is column 9Fh, row 2Ch */
static OvlStart sonic_restart_at_fifth(void)
{
    C16(SELF_CALL + 2) = OVL_SEG;
    C16(SELF_CALL) = A_FIFTH;
    Mm1Transition again;
    sonic_fifth_lot(&again, NULL);
    return (OvlStart){ 0x9F, 0x2C };
}

/* after a death past the first gate: the start is column 96h, row 0 */
static OvlStart sonic_restart_at_gate(void)
{
    Mm1Transition none;
    sonic_event_end(&none, A_GATE_NOTHING);
    return (OvlStart){ 0x96, 0 };
}

/* the stage starts afresh: gravity for the items, the hoppers and the waves, no tiles coming
   and going, and the items placed */
static void sonic_setup(void)
{
    static const struct { uint8_t slot; uint16_t frame, x, y; } placed[] = {
        { 4, IT_KIND2, 0x5F0, 0x258 }, { 5, IT_KIND1, 0x5E8, 0x2D8 }, { 6, IT_KIND3, 0x448, 0x288 },
        { 7, IT_KIND1, 0x6C8, 0x3B8 }, { 8, IT_KIND3, 0x6E8, 0x3B8 },
    };
    Mm1Transition none;
    ovl_run_end(EVENT_END, &none);
    for (Mm1Obj *it = ovl_obj(ITEMS); it <= ovl_obj(ITEMS_LAST); it++) it->phys |= PHYS_GRAVITY;
    for (int k = 0; k < 3; k++) {
        ovl_obj(HOPPERS)[k].phys |= PHYS_GRAVITY;
        ovl_obj(WAVES)[k].phys |= PHYS_GRAVITY;
    }
    sonic_flash()->at = 0;
    EVENT_END = A_NOTHING;
    RESTART = A_RESTART_START;
    for (int k = 0; k < 5; k++) {
        Mm1Obj *it = ovl_obj(ITEMS) + placed[k].slot;
        it->flags |= OBJ_ACTIVE;
        it->frame = placed[k].frame;
        it->x = placed[k].x;
        it->y = placed[k].y;
    }
}

/* where the player starts: afresh, or after a death (RESTART) */
static OvlStart sonic_start(int afresh)
{
    if (!afresh) return ovl_run_restart(RESTART);
    sonic_setup();
    REGS(flags_zc(0, 0));
    return (OvlStart){ 2, 6 };
}

#if GAME_LIFT
/* ---- the rig's wrappers ---- */

// @lift 2FB0:07F7 near overlay=SONIC plain=sonic_rand_next
/* next random number in ax. dx kept */
void sonic_rand(void)
{
    ovl_rand(SEED);
}

// @lift 2FB0:0809 far overlay=SONIC plain=sonic_breaks
/* can weapon ax break the block at map offset di: cf */
void sonic_can_break(void)
{
    ovl_break_regs(sonic_breaks);
}

// @lift 2FB0:0837 far overlay=SONIC plain=sonic_touched
/* the player touches door tile dx: its event (al, bx) */
void sonic_touch(void)
{
    ovl_touch_regs(sonic_touched);
}

// @lift 2FB0:0865 far overlay=SONIC plain=sonic_none
void sonic_no_transition(void)
{
    ovl_event_regs(sonic_none);
}

// @lift 2FB0:0868 near overlay=SONIC plain=sonic_end_nothing
void sonic_nothing(void)
{
    ovl_end_regs(sonic_end_nothing);
}

// @lift 2FB0:0869 far overlay=SONIC plain=sonic_first_lot
void sonic_first_event(void)
{
    ovl_event_regs(sonic_first_lot);
}

// @lift 2FB0:09A3 near overlay=SONIC plain=sonic_first_ends
void sonic_end_first(void)
{
    ovl_end_regs(sonic_first_ends);
}

// @lift 2FB0:09F5 far overlay=SONIC plain=sonic_second_lot
void sonic_second_event(void)
{
    ovl_event_regs(sonic_second_lot);
}

// @lift 2FB0:0A93 near overlay=SONIC plain=sonic_second_ends
void sonic_end_second(void)
{
    ovl_end_regs(sonic_second_ends);
}

// @lift 2FB0:0AD5 far overlay=SONIC plain=sonic_third_lot
void sonic_third_event(void)
{
    ovl_event_regs(sonic_third_lot);
}

// @lift 2FB0:0C19 far overlay=SONIC plain=sonic_hopper_a_wakes
void sonic_hopper_a(void)
{
    ovl_event_regs(sonic_hopper_a_wakes);
}

// @lift 2FB0:0C6D far overlay=SONIC plain=sonic_hopper_b_wakes
void sonic_hopper_b(void)
{
    ovl_event_regs(sonic_hopper_b_wakes);
}

// @lift 2FB0:0CC1 far overlay=SONIC plain=sonic_hopper_c_wakes
void sonic_hopper_c(void)
{
    ovl_event_regs(sonic_hopper_c_wakes);
}

// @lift 2FB0:0D15 far overlay=SONIC plain=sonic_ladder_closes
void sonic_close_ladder(void)
{
    ovl_event_regs(sonic_ladder_closes);
}

// @lift 2FB0:0D37 near overlay=SONIC plain=sonic_third_ends
void sonic_end_third(void)
{
    ovl_end_regs(sonic_third_ends);
}

// @lift 2FB0:0DDD far overlay=SONIC plain=sonic_fourth_lot
void sonic_fourth_event(void)
{
    ovl_event_regs(sonic_fourth_lot);
}

// @lift 2FB0:101E near overlay=SONIC plain=sonic_fourth_ends
void sonic_end_fourth(void)
{
    ovl_end_regs(sonic_fourth_ends);
}

// @lift 2FB0:107C far overlay=SONIC plain=sonic_fifth_lot
void sonic_fifth_event(void)
{
    ovl_event_regs(sonic_fifth_lot);
}

// @lift 2FB0:12AB near overlay=SONIC plain=sonic_fifth_ends
void sonic_end_fifth(void)
{
    ovl_end_regs(sonic_fifth_ends);
}

// @lift 2FB0:12E2 far overlay=SONIC plain=sonic_flash_lot
void sonic_flash_event(void)
{
    ovl_event_regs(sonic_flash_lot);
}

// @lift 2FB0:1346 near overlay=SONIC plain=sonic_flash_ends
void sonic_end_flash(void)
{
    ovl_end_regs(sonic_flash_ends);
}

// @lift 2FB0:1354 far overlay=SONIC plain=sonic_gate_event
void sonic_gate(void)
{
    ovl_event_regs(sonic_gate_event);
}

// @lift 2FB0:143A near overlay=SONIC plain=sonic_gate_ends
void sonic_gate_nothing(void)
{
    ovl_end_regs(sonic_gate_ends);
}

// @lift 2FB0:143B far overlay=SONIC plain=sonic_boss_gate_event
void sonic_boss_gate(void)
{
    ovl_event_regs(sonic_boss_gate_event);
}

// @lift 2FB0:1584 near overlay=SONIC plain=sonic_boss_ends
void sonic_end_boss(void)
{
    ovl_end_regs(sonic_boss_ends);
}

// @lift 2FB0:158B near overlay=SONIC plain=sonic_flash_frame
void sonic_flash_tiles(void)
{
    sonic_flash_frame();
}

// @lift 2FB0:1657 near overlay=SONIC
/* enemy si is gone: maybe it leaves an item (the C calls ovl_drop) */
void sonic_drop_item(void)
{
    ovl_drop(&sonic_drops, ovl_obj(si));
}

// @lift 2FB0:16B7 near overlay=SONIC plain=sonic_hit
/* object si against the player and his shots (ah = what it is): cl, ah */
void sonic_collide(void)
{
    sonic_hit(ovl_obj(si), ah);
}

// @lift 2FB0:16DD near overlay=SONIC plain=sonic_spawners_frame
void sonic_spawners(void)
{
    sonic_spawners_frame();
}

// @lift 2FB0:1818 near overlay=SONIC plain=sonic_hoppers_frame
void sonic_hoppers(void)
{
    sonic_hoppers_frame();
}

// @lift 2FB0:1912 near overlay=SONIC plain=sonic_walkers_frame
void sonic_walkers(void)
{
    sonic_walkers_frame();
}

// @lift 2FB0:1A19 near overlay=SONIC plain=sonic_swoopers_frame
void sonic_swoopers(void)
{
    sonic_swoopers_frame();
}

// @lift 2FB0:1B0F near overlay=SONIC plain=sonic_chasers_frame
void sonic_chasers(void)
{
    sonic_chasers_frame();
}

// @lift 2FB0:1C38 near overlay=SONIC plain=sonic_big_walker_frame
void sonic_big_walker(void)
{
    sonic_big_walker_frame();
}

// @lift 2FB0:1D23 near overlay=SONIC plain=sonic_boss_frame
/* beaten: cf set, ax, bx = where he was */
void sonic_boss(void)
{
    sonic_boss_frame();
}

// @lift 2FB0:1F2B near overlay=SONIC plain=sonic_items_frame
void sonic_update_items(void)
{
    sonic_items_frame();
}

// @lift 2FB0:1FC7 far overlay=SONIC plain=sonic_enemies_frame
/* the enemies' frame: al = the screen state, bx, cx = the camera's tile. Returns cf set when
   the boss is beaten, ax, bx = where */
void sonic_enemies(void)
{
    ovl_enemies_regs(sonic_enemies_frame);
}

// @lift 2FB0:1FF4 near overlay=SONIC plain=sonic_restart_at_start
void sonic_restart_start(void)
{
    ovl_restart_regs(sonic_restart_at_start);
}

// @lift 2FB0:2007 near overlay=SONIC plain=sonic_restart_at_fourth
void sonic_restart_fourth(void)
{
    ovl_restart_regs(sonic_restart_at_fourth);
}

// @lift 2FB0:201F near overlay=SONIC plain=sonic_restart_at_fifth
void sonic_restart_fifth(void)
{
    ovl_restart_regs(sonic_restart_at_fifth);
}

// @lift 2FB0:2037 near overlay=SONIC plain=sonic_restart_at_gate
void sonic_restart_gate(void)
{
    ovl_restart_regs(sonic_restart_at_gate);
}

// @lift 2FB0:204A far overlay=SONIC plain=sonic_start
/* where the player starts (ax = column, bx = row). al != 0: the stage starts afresh */
void sonic_start_position(void)
{
    ovl_start_regs(sonic_start);
}
#endif /* GAME_LIFT */

/* ---- the routines the game and the overlay reach by their offset (overlay_common.c) ---- */
const OvlRoutine ovl_sonic_routines[] = {
    { .off = 0x0809, .can_break = sonic_breaks },
    { .off = 0x0837, .touch = sonic_touched },
    { .off = 0x0865, .event = sonic_none },
    { .off = 0x0868, .end = sonic_end_nothing },
    { .off = 0x0869, .event = sonic_first_lot },
    { .off = 0x09A3, .end = sonic_first_ends },
    { .off = 0x09F5, .event = sonic_second_lot },
    { .off = 0x0A93, .end = sonic_second_ends },
    { .off = 0x0AD5, .event = sonic_third_lot },
    { .off = 0x0C19, .event = sonic_hopper_a_wakes },
    { .off = 0x0C6D, .event = sonic_hopper_b_wakes },
    { .off = 0x0CC1, .event = sonic_hopper_c_wakes },
    { .off = 0x0D15, .event = sonic_ladder_closes },
    { .off = 0x0D37, .end = sonic_third_ends },
    { .off = 0x0DDD, .event = sonic_fourth_lot },
    { .off = 0x101E, .end = sonic_fourth_ends },
    { .off = 0x107C, .event = sonic_fifth_lot },
    { .off = 0x12AB, .end = sonic_fifth_ends },
    { .off = 0x12E2, .event = sonic_flash_lot },
    { .off = 0x1346, .end = sonic_flash_ends },
    { .off = 0x1354, .event = sonic_gate_event },
    { .off = 0x143A, .end = sonic_gate_ends },
    { .off = 0x143B, .event = sonic_boss_gate_event },
    { .off = 0x1584, .end = sonic_boss_ends },
    { .off = 0x1FC7, .enemies = sonic_enemies_frame },
    { .off = 0x1FF4, .restart = sonic_restart_at_start },
    { .off = 0x2007, .restart = sonic_restart_at_fourth },
    { .off = 0x201F, .restart = sonic_restart_at_fifth },
    { .off = 0x2037, .restart = sonic_restart_at_gate },
    { .off = 0x204A, .start = sonic_start },
    { .off = 0 },
};
