/* overlay_sonic.c - Mega Man (MM1): SONIC.BIN, Sonicman's stage. Door tiles start events that
 * bring enemies in (and take the last lot away, changing the map back), blocks that only some
 * weapons break, a stretch of tiles that come and go, two gates and the boss, who rises and
 * falls and throws three sonic waves.
 * Source: decomp/mm1/overlays/SONIC.ASM. */
#include "overlay.h"

/* objects (1Ch bytes) */
#define ITEMS           0x02BA          /* items: 02BA-030E dropped, to 039A placed */
#define ITEMS_DROPPED   0x030E
#define ITEMS_LAST      0x039A
#define SPAWNED         0x03B6          /* 03B6-0426: things the spawners send */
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
#define WAVES_LAST      0x061E
/* tables */
#define DOOR_TILES      0x063A
#define DOOR_EVENTS     0x0654
#define SPAWNERS        0x066E          /* 0Eh bytes each, to 0732 (see sonic_spawners) */
#define SPAWNERS_LAST   0x0732
#define BLOCKS          0x0791          /* breakable blocks: map offset, energy, damage by weapon */
#define BLOCKS_LAST     0x07C7
#define WAVE_FRAMES     0x07CD
/* variables */
#define SEED            0x07D5
#define NEXT_DROP       0x07D7
#define EVENT_END       0x07D9          /* routine that ends the event running now */
#define RESTART         0x07DB          /* routine that sets things up again after a death */
#define EVENT_STEP      C8(0x07DD)
#define SCREEN_STATE    0x07DE
#define GATE_COL        C16(0x07DF)
#define GATE_ROW        C16(0x07E1)
#define MOVE_X          C16(0x07E3)     /* this frame's move of the enemy being done */
#define MOVE_Y          C16(0x07E5)
#define FLASH_SCRIPT    C16(0x07E7)     /* tiles that come and go: the script's start, */
#define FLASH_AT        C16(0x07E9)     /* where it is (0: off), */
#define FLASH_TIME      C8(0x07EB)      /* the count, */
#define FLASH_MASK      C8(0x07EC)      /* what the count goes round at, */
#define FLASH_HURTS     C8(0x07ED)      /* 1: the tiles hurt, */
#define FLASH_DAMAGE    C8(0x07EE)      /* this much */
#define CAM_TILE_X      C16(0x07EF)
#define CAM_TILE_Y      C16(0x07F1)
#define SELF_CALL       0x07F3          /* a far pointer to one of the overlay's own events */

enum { A_NO_TRANSITION = 0x0865, A_NOTHING = 0x0868, A_END_FIRST = 0x09A3, A_END_SECOND = 0x0A93,
       A_END_THIRD = 0x0D37, A_FOURTH = 0x0DDD, A_END_FOURTH = 0x101E, A_FIFTH = 0x107C,
       A_END_FIFTH = 0x12AB, A_END_FLASH = 0x1346, A_GATE_NOTHING = 0x143A, A_END_BOSS = 0x1584,
       A_RESTART_START = 0x1FF4, A_RESTART_FOURTH = 0x2007, A_RESTART_FIFTH = 0x201F,
       A_RESTART_GATE = 0x2037 };

// @lift 2FB0:07F7 near overlay=SONIC
/* next random number in ax. dx kept */
void sonic_rand(void)
{
    ovl_rand(SEED);
}

// @lift 2FB0:0809 far overlay=SONIC
/* can weapon ax break the block at map offset di? The blocks in the table take damage by weapon
   (Dyna's as Volt's) until their energy is gone: cf set then */
void sonic_can_break(void)
{
    for (bx = BLOCKS; bx <= BLOCKS_LAST; bx += 6) {
        if (di != C16(bx)) continue;
        uint16_t w = ax == 3 ? 2 : ax;
        al = C8(bx + w + 3);
        if (al == 0) { flags_zc(1, 0); return; }
        int8_t left = (int8_t)C8(bx + 2), hit = (int8_t)al;
        C8(bx + 2) -= al;
        flags_zc(left == hit, left <= hit);
        return;
    }
    flags_zc(0, 0);
}

// @lift 2FB0:0837 far overlay=SONIC
/* the player touches door tile dx: its event */
void sonic_touch(void)
{
    ovl_touch(DOOR_TILES, DOOR_EVENTS, A_NO_TRANSITION, 0x07DD);
}

// @lift 2FB0:0865 far overlay=SONIC
/* the screen transition when there is none */
void sonic_no_transition(void)
{
    ovl_no_transition();
}

// @lift 2FB0:0868 near overlay=SONIC
/* the end of an event that needs no tidying up */
void sonic_nothing(void)
{
}

/* ---- what the events set up ---- */

/* a hopper: energy 1, at x, y, turning back at xmin and xmax */
static void arm_hopper(uint16_t o, uint16_t x, uint16_t y, uint16_t xmin, uint16_t xmax)
{
    OB(o, O_FLAGS) |= 0x80;
    OW(o, O_STATE) = 0;
    OW(o, O_VY) = 0;
    OB(o, O_ENERGY) = 1;
    OB(o, 7) = 4;
    OW(o, O_FRAME) = 0x1D0;
    OW(o, O_X) = x;
    OW(o, O_Y) = y;
    OW(o, 0x0C) = xmin;
    OW(o, 0x0A) = xmax;
}

/* a walker: energy 2, at x, y, turning back at xmin and xmax */
static void arm_walker(uint16_t o, uint16_t x, uint16_t y, uint16_t xmin, uint16_t xmax)
{
    OB(o, O_FLAGS) |= 0x80;
    OB(o, O_ENERGY) = 2;
    OB(o, 7) = 6;
    OW(o, O_FRAME) = 0x19A;
    OW(o, O_X) = x;
    OW(o, O_Y) = y;
    OW(o, 0x0C) = xmin;
    OW(o, 0x0A) = xmax;
}

/* a chaser, waiting delay frames before it starts at x, y, kept inside the box */
static void arm_chaser(uint16_t o, uint8_t delay, uint8_t wait, uint16_t x, uint16_t y,
                       uint16_t xmin, uint16_t xmax, uint16_t ymin, uint16_t ymax)
{
    OB(o, O_FLAGS) |= 0x40;
    OB(o, O_ENERGY) = 1;
    OB(o, 7) = 4;
    OW(o, O_FRAME) = 0x218;
    OB(o, O_ANIM) = delay;
    OB(o, O_COUNT) = wait;                          /* the shortest wait before it comes again */
    OW(o, O_VX) = x;
    OW(o, O_VY) = y;
    OW(o, 0x0C) = xmin;
    OW(o, 0x0A) = xmax;
    OW(o, 0x10) = ymin;
    OW(o, 0x0E) = ymax;
}

/* a swooper, coming in at height y after delay frames, at speed vx, gone left of xmin */
static void arm_swooper(uint16_t o, uint8_t delay, uint16_t vx, uint16_t y)
{
    OB(o, O_FLAGS) |= 0x40;
    OB(o, O_ENERGY) = 4;
    OB(o, 7) = 4;
    OW(o, O_FRAME) = 0x1F4;
    OB(o, O_FACE) = 0xFF;
    OB(o, O_COUNT) = delay;
    OW(o, O_VX) = vx;
    OW(o, O_VY) = y;
    OW(o, 0x0C) = 0x30;
}

/* switch spawner spw on: its thing waits its time, then shows frame, damage dmg (al, bx left) */
static void arm_spawner(uint16_t spw, uint16_t frame, uint8_t dmg)
{
    C8(spw) |= 0x80;
    al = C8(spw + 0x0C);
    bx = C16(spw + 2);
    OB(bx, O_ANIM) = al;
    OW(bx, O_FRAME) = frame;
    OB(bx, 7) = dmg;
}

/* ds:si = the stage map, for the events that change it (ds and si are restored by the caller) */
static void map_in_ds_si(void)
{
    ds = C16(OVL_MAP + 2);
    si = C16(OVL_MAP);
}

// @lift 2FB0:0869 far overlay=SONIC
/* event at the start: two chasers and two hoppers */
void sonic_first_event(void)
{
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_END_FIRST;
    C16(RESTART) = A_RESTART_START;
    arm_chaser(CHASERS, 0x1E, 0x18, 0xB0, 0x168, 0xB0, 0x318, 0x168, 0x1D8);
    arm_chaser(CHASERS + 0x1C, 0x32, 6, 0x250, 0x168, 0xB0, 0x318, 0x168, 0x1D8);
    arm_hopper(HOPPERS, 0xAA, 0x1DC, 0xAA, 0x2B0);
    arm_hopper(HOPPERS + 0x1C, 0x258, 0x1DC, 0xAA, 0x2B0);
    ax = 0;
    flags_zc(1, 0);
}

// @lift 2FB0:09A3 near overlay=SONIC
/* the end of the first event: those enemies go, the way on opens (map tiles), the blocks there
   get their energy back */
void sonic_end_first(void)
{
    uint16_t sds = ds, ssi = si;
    OB(CHASERS, O_FLAGS) &= 0x3F;
    OB(CHASERS + 0x1C, O_FLAGS) &= 0x3F;
    OB(HOPPERS, O_FLAGS) &= 0x7F;
    OB(HOPPERS + 0x1C, O_FLAGS) &= 0x7F;
    flags_zc(OB(HOPPERS + 0x1C, O_FLAGS) == 0, 0);
    map_in_ds_si();
    al = 0x9C;
    ah = 0x9E;
    MAP8(0x147B) = al; MAP8(0x147C) = al;
    MAP8(0x1543) = ah; MAP8(0x1544) = ah;
    MAP8(0x160B) = ah; MAP8(0x160C) = ah;
    MAP8(0x16D3) = ah; MAP8(0x16D4) = ah;
    C8(0x0793) = 8;                                 /* the two blocks' energy */
    C8(0x0799) = 8;
    si = ssi;
    ds = sds;
}

// @lift 2FB0:09F5 far overlay=SONIC
/* second event: three spawners and a walker */
void sonic_second_event(void)
{
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_END_SECOND;
    arm_spawner(SPAWNERS, 0x140, 4);
    arm_spawner(SPAWNERS + 0x0E, 0x140, 4);
    arm_spawner(SPAWNERS + 0x1C, 0x140, 4);
    arm_walker(WALKERS, 0x3F8, 0x1DB, 0x3E8, 0x528);
    ax = 0;
    flags_zc(1, 0);
}

// @lift 2FB0:0A93 near overlay=SONIC
/* the end of the second event */
void sonic_end_second(void)
{
    uint16_t sds = ds, ssi = si;
    C8(SPAWNERS) &= 0x7F;
    C8(SPAWNERS + 0x0E) &= 0x7F;
    C8(SPAWNERS + 0x1C) &= 0x7F;
    OB(WALKERS, O_FLAGS) &= 0x7F;
    flags_zc(OB(WALKERS, O_FLAGS) == 0, 0);
    map_in_ds_si();
    al = 1;
    MAP8(0x10B4) = al;
    MAP8(0x13CA) = al;
    MAP8(0x13DC) = al;
    C8(0x07BD) = 1;                                 /* those blocks' energy */
    C8(0x07C3) = 1;
    C8(0x07C9) = 1;
    si = ssi;
    ds = sds;
}

// @lift 2FB0:0AD5 far overlay=SONIC
/* third event: five spawners and three walkers */
void sonic_third_event(void)
{
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_END_THIRD;
    for (uint16_t spw = SPAWNERS + 3 * 0x0E; spw <= SPAWNERS + 7 * 0x0E; spw += 0x0E) arm_spawner(spw, 0x11C, 6);
    arm_walker(WALKERS, 0x44C, 0x28B, 0x438, 0x488);
    arm_walker(WALKERS + 0x1C, 0x578, 0x2DB, 0x548, 0x5F8);
    arm_walker(WALKERS + 0x38, 0x44C, 0x2EB, 0x438, 0x498);
    ax = 0;
    flags_zc(1, 0);
}

/* a hopper woken by a door tile on its own (if it is not about already), its timer at 5 */
static void wake_hopper(uint16_t o, uint16_t x, uint16_t y, uint16_t xmin, uint16_t xmax)
{
    if (!(OB(o, O_FLAGS) & 0x80)) {
        OB(o, O_FLAGS) |= 0x80;
        OB(o, O_ANIM) = 5;
        OB(o, O_ENERGY) = 1;
        OB(o, 7) = 4;
        OW(o, O_FRAME) = 0x1D0;
        OW(o, O_X) = x;
        OW(o, O_Y) = y;
        OW(o, 0x0C) = xmin;
        OW(o, 0x0A) = xmax;
        OW(o, O_STATE) = 0;
        OW(o, O_VY) = 0;
    }
    ax = 0;
    flags_zc(1, 0);
}

// @lift 2FB0:0C19 far overlay=SONIC
/* event: a hopper */
void sonic_hopper_a(void)
{
    wake_hopper(HOPPERS, 0x298, 0x31B, 0xD8, 0x3D8);
}

// @lift 2FB0:0C6D far overlay=SONIC
/* event: a hopper */
void sonic_hopper_b(void)
{
    wake_hopper(HOPPERS + 0x1C, 0x1B8, 0x31B, 0xD8, 0x3D8);
}

// @lift 2FB0:0CC1 far overlay=SONIC
/* event: a hopper */
void sonic_hopper_c(void)
{
    wake_hopper(HOPPERS + 0x38, 0xD8, 0x31B, 0xD8, 0x3D8);
}

static const uint16_t ladder_tiles[5] = { 0x2C32, 0x2CFA, 0x2DC2, 0x2E8A, 0x2F52 };

// @lift 2FB0:0D15 far overlay=SONIC
/* event: the ladder down is taken away behind the player (tile 13h) */
void sonic_close_ladder(void)
{
    uint16_t sds = ds, ssi = si;
    map_in_ds_si();
    al = 0x13;
    for (int k = 0; k < 5; k++) MAP8(ladder_tiles[k]) = al;
    ax = 0;
    flags_zc(1, 0);
    si = ssi;
    ds = sds;
}

// @lift 2FB0:0D37 near overlay=SONIC
/* the end of the third event: its enemies go, the map and the ladder come back */
void sonic_end_third(void)
{
    uint16_t sds = ds, ssi = si;
    for (uint16_t spw = SPAWNERS + 3 * 0x0E; spw <= SPAWNERS + 7 * 0x0E; spw += 0x0E) C8(spw) &= 0x7F;
    for (uint16_t o = WALKERS; o <= WALKERS + 0x38; o += 0x1C) OB(o, O_FLAGS) &= 0x7F;
    for (uint16_t o = HOPPERS; o <= HOPPERS_LAST; o += 0x1C) OB(o, O_FLAGS) &= 0x7F;
    flags_zc(OB(HOPPERS_LAST, O_FLAGS) == 0, 0);
    map_in_ds_si();
    al = 0x9C;
    ah = 0x9E;
    MAP8(0x25DC) = al;
    MAP8(0x26A4) = ah;
    MAP8(0x2DB8) = al; MAP8(0x2DB9) = al; MAP8(0x2DBA) = al;
    MAP8(0x2E80) = ah; MAP8(0x2E81) = ah; MAP8(0x2E82) = ah;
    for (uint16_t b = 0x079F; b <= 0x07B7; b += 6) C8(b) = 1;     /* those blocks' energy */
    al = 8;
    ah = 0x16;
    for (int k = 0; k < 4; k++) MAP8(ladder_tiles[k]) = al;
    MAP8(ladder_tiles[4]) = ah;
    si = ssi;
    ds = sds;
}

// @lift 2FB0:0DDD far overlay=SONIC
/* fourth event: five spawners, four walkers, three swoopers; two tiles closed */
void sonic_fourth_event(void)
{
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_END_FOURTH;
    C16(RESTART) = A_RESTART_FOURTH;
    for (uint16_t spw = SPAWNERS + 8 * 0x0E; spw <= SPAWNERS + 12 * 0x0E; spw += 0x0E) arm_spawner(spw, 0x11C, 6);
    arm_walker(WALKERS, 0x190, 0x3FB, 0x178, 0x218);
    /* the second walker: the original sets the third's damage here, not its own */
    OB(WALKERS + 0x1C, O_FLAGS) |= 0x80;
    OB(WALKERS + 0x1C, O_ENERGY) = 2;
    OB(WALKERS + 0x38, 7) = 6;
    OW(WALKERS + 0x1C, O_FRAME) = 0x19A;
    OW(WALKERS + 0x1C, O_X) = 0x4B0;
    OW(WALKERS + 0x1C, O_Y) = 0x3FB;
    OW(WALKERS + 0x1C, 0x0C) = 0x488;
    OW(WALKERS + 0x1C, 0x0A) = 0x508;
    arm_walker(WALKERS + 0x38, 0x7D0, 0x3FB, 0x7C8, 0x838);
    arm_walker(WALKERS + 0x54, 0x8FC, 0x3FB, 0x8D8, 0x958);
    arm_swooper(SWOOPERS, 0x2A, 0xFFFC, 0x418);
    arm_swooper(SWOOPERS + 0x1C, 0x3A, 0xFFFA, 0x43E);
    arm_swooper(SWOOPERS + 0x38, 0x22, 0xFFFC, 0x464);
    uint16_t sds = ds, ssi = si;
    map_in_ds_si();
    al = 0x13;
    MAP8(0x2DBB) = al;
    MAP8(0x2E83) = al;
    si = ssi;
    ds = sds;
    ax = 0;
    flags_zc(1, 0);
}

// @lift 2FB0:101E near overlay=SONIC
/* the end of the fourth event */
void sonic_end_fourth(void)
{
    uint16_t sds = ds, ssi = si;
    for (uint16_t spw = SPAWNERS + 8 * 0x0E; spw <= SPAWNERS + 12 * 0x0E; spw += 0x0E) C8(spw) &= 0x7F;
    for (uint16_t o = WALKERS; o <= WALKERS_LAST; o += 0x1C) OB(o, O_FLAGS) &= 0x7F;
    for (uint16_t o = SWOOPERS; o <= SWOOPERS_LAST; o += 0x1C) OB(o, O_FLAGS) &= 0x7F;
    flags_zc(OB(SWOOPERS_LAST, O_FLAGS) == 0, 0);
    map_in_ds_si();
    al = 0x9C;
    ah = 0x9E;
    MAP8(0x2DBB) = al;
    MAP8(0x2E83) = ah;
    si = ssi;
    ds = sds;
}

// @lift 2FB0:107C far overlay=SONIC
/* fifth event: two spawners, three chasers, two hoppers and two walkers */
void sonic_fifth_event(void)
{
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_END_FIFTH;
    C16(RESTART) = A_RESTART_FIFTH;
    arm_spawner(SPAWNERS + 13 * 0x0E, 0x11C, 6);
    arm_spawner(SPAWNERS + 14 * 0x0E, 0x11C, 6);
    arm_chaser(CHASERS, 0x14, 0x20, 0x828, 0x25A, 0x6D8, 0xAA8, 0x258, 0x338);
    arm_chaser(CHASERS + 0x1C, 0x14, 0x20, 0x918, 0x25A, 0x6D8, 0xAA8, 0x258, 0x338);
    arm_chaser(CHASERS + 0x38, 0x14, 0x20, 0xA88, 0x25A, 0x6D8, 0xAA8, 0x258, 0x338);
    arm_hopper(HOPPERS, 0x694, 0x1BC, 0x688, 0x708);
    arm_hopper(HOPPERS + 0x1C, 0x79C, 0x1BC, 0x778, 0x7C8);
    arm_walker(WALKERS, 0x8FC, 0x17B, 0x888, 0x988);
    arm_walker(WALKERS + 0x1C, 0x7D0, 0x15B, 0x6D8, 0x868);
    ax = 0;
    flags_zc(1, 0);
}

// @lift 2FB0:12AB near overlay=SONIC
/* the end of the fifth event */
void sonic_end_fifth(void)
{
    C8(SPAWNERS + 13 * 0x0E) &= 0x7F;
    C8(SPAWNERS + 14 * 0x0E) &= 0x7F;
    for (uint16_t o = CHASERS; o <= CHASERS_LAST; o += 0x1C) OB(o, O_FLAGS) &= 0x3F;
    OB(HOPPERS, O_FLAGS) &= 0x7F;
    OB(HOPPERS + 0x1C, O_FLAGS) &= 0x7F;
    OB(WALKERS, O_FLAGS) &= 0x7F;
    OB(WALKERS + 0x1C, O_FLAGS) &= 0x7F;
    flags_zc(OB(WALKERS + 0x1C, O_FLAGS) == 0, 0);
}

// @lift 2FB0:12E2 far overlay=SONIC
/* event: the big walker, and the tiles that come and go (the script at 0740h) */
void sonic_flash_event(void)
{
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_END_FLASH;
    OB(BIG_WALKER, O_FLAGS) |= 0x80;
    OB(BIG_WALKER, O_ENERGY) = 8;
    OB(BIG_WALKER, 7) = 6;
    OW(BIG_WALKER, O_FRAME) = 0x23C;
    OW(BIG_WALKER, O_X) = 0x898;
    OW(BIG_WALKER, O_Y) = 0xF8;
    OW(BIG_WALKER, 0x0C) = 0x808;
    OW(BIG_WALKER, 0x0A) = 0x928;
    FLASH_SCRIPT = 0x740;
    FLASH_AT = 0x740;
    FLASH_MASK = 0x7F;
    FLASH_TIME = 0;
    FLASH_HURTS = 0;
    ax = 0;
    flags_zc(1, 0);
}

// @lift 2FB0:1346 near overlay=SONIC
/* the end of that: the big walker goes, the tiles stop */
void sonic_end_flash(void)
{
    OB(BIG_WALKER, O_FLAGS) &= 0x7F;
    flags_zc(OB(BIG_WALKER, O_FLAGS) == 0, 0);
    FLASH_AT = 0;
}

/* a gate's tile this frame: tile t at GATE_COL, GATE_ROW, the event's step on */
static void gate_tile(uint8_t t)
{
    ah = t;
    di = GATE_COL;
    dx = GATE_ROW;
    al = 0x80;
    bx = 0;
    cx = 0;
    EVENT_STEP++;
}

static void sound_8(void)
{
    uint16_t sax = ax;
    ax = 8;
    play_sound();
    ax = sax;
}

/* steps 1-15 of a gate: it opens (three tiles upwards), the player is walked 8 pixels a frame
   for eight frames, it closes. Returns 0 when the step is past them */
static int gate_steps(void)
{
    uint8_t s = EVENT_STEP;
    if (s < 4) {
        gate_tile(!(s & 1) ? 6 : !(s & 2) ? 8 : 7);
        if (EVENT_STEP != 2) flags_zc(0, EVENT_STEP < 2);
        else { GATE_ROW--; flags_zc(GATE_ROW == 0, 0); }
        return 1;
    }
    if (s < 0x0C) {
        EVENT_STEP++;
        ax = 0xC0;
        bx = 8;
        cx = 0;
        flags_zc(1, 0);
        return 1;
    }
    if (s == 0x0C) sound_8();
    ax = 0;
    if (EVENT_STEP >= 0x10) { flags_zc(EVENT_STEP == 0x10, 0); return 0; }
    gate_tile(EVENT_STEP & 1 ? 5 : 6);
    if (EVENT_STEP != 0x0E) flags_zc(0, EVENT_STEP < 0x0E);
    else { GATE_ROW++; flags_zc(GATE_ROW == 0, 0); }
    return 1;
}

// @lift 2FB0:1354 far overlay=SONIC
/* event: the gate before the boss's corridor */
void sonic_gate(void)
{
    if (EVENT_STEP == 0) {
        ovl_call(C16(EVENT_END));
        C16(EVENT_END) = A_GATE_NOTHING;
        C16(RESTART) = A_RESTART_GATE;
        FLASH_AT = 0;
        GATE_ROW = 7;
        GATE_COL = 0x96;
        EVENT_STEP++;
        sound_8();
        return;
    }
    gate_steps();
}

// @lift 2FB0:143A near overlay=SONIC
/* the end of the gate's event: nothing */
void sonic_gate_nothing(void)
{
}

// @lift 2FB0:143B far overlay=SONIC
/* event: the boss's gate. Sonicman comes in; after the gate the player is walked to the next
   tile boundary (cx = the camera's x), or down if he is high (dx = its y); then al = 1 */
void sonic_boss_gate(void)
{
    if (EVENT_STEP == 0) {
        ovl_call(C16(EVENT_END));
        C16(EVENT_END) = A_END_BOSS;
        GATE_ROW = 7;
        GATE_COL = 0xA9;
        OB(BOSS, O_FLAGS) |= 0x80;
        OB(BOSS, O_ENERGY) = 0x20;
        OB(BOSS, 7) = 6;
        OW(BOSS, O_FRAME) = 0x284;
        OB(BOSS, O_FACE) = 0xFF;
        OW(BOSS, O_X) = 0xBB0;
        OW(BOSS, O_Y) = 0xE8;
        OW(BOSS, O_VY) = 0xFFFE;
        OB(WAVES, O_FLAGS) &= 0x7F;
        OB(WAVES, O_ANIM) = 0x40;
        EVENT_STEP++;
        sound_8();
        return;
    }
    if (gate_steps()) return;
    if (cx < 0xA90) {
        ax = 0x80;
        bx = ((cx & 7) ^ 7) + 1;
        cx = 0;
        flags_zc(0, 0);
        return;
    }
    ax = 1;
    flags_zc(dx == 0x50, 0);
    if (dx >= 0x50) return;
    ax = 0x80;
    cx = ((dx & 7) ^ 7) + 1;
    bx = 0;
    flags_zc(0, 0);
}

// @lift 2FB0:1584 near overlay=SONIC
/* the end of the boss's event: he goes */
void sonic_end_boss(void)
{
    OB(BOSS, O_FLAGS) &= 0x7F;
    flags_zc(OB(BOSS, O_FLAGS) == 0, 0);
}

// @lift 2FB0:158B near overlay=SONIC
/* the tiles that come and go: a script of 8-byte steps (count, tile, column, row, sound), FFh
   at the end. Every step whose count has come is done: the tile put in the map, drawn if on
   screen (and hurting the player if FLASH_HURTS), its sound played */
void sonic_flash_tiles(void)
{
    si = FLASH_AT;
    if (si == 0) { flags_zc(1, 0); return; }
    for (;;) {
        al = FLASH_TIME;
        if (al != C8(si)) break;
        ah = C8(si + 1);
        di = (uint16_t)(C16(si + 4) << 1);
        ds = C16(OVL_DATA + 2);
        bx = C16(OVL_DATA);
        di = M16(ds, bx + di) + C16(si + 2);
        ds = C16(OVL_MAP + 2);
        bx = C16(OVL_MAP);
        SET8(ds, bx + di, ah);
        di = C16(si + 2);
        cx = di - CAM_TILE_X;
        if (!(cx & 0x8000) && cx <= 0x14) {
            bx = C16(si + 4);
            cx = bx - CAM_TILE_Y;
            if (!(cx & 0x8000) && cx <= 0x0C) {
                uint16_t step = si;
                ovl_draw_tile();
                bx = step;
                if (FLASH_HURTS & 1) {
                    al = FLASH_DAMAGE;
                    ah = 0;
                    cx = 0;
                    es = cx;
                    cx = (uint16_t)(C16(bx + 2) << 4);
                    dx = cx + 0x0F;
                    si = (uint16_t)(C16(bx + 4) << 4);
                    di = si + 0x0F;
                    collide_with_player();
                }
                si = step;
                ax = C16(si + 6);
                if (ax) play_sound();
            }
        }
        si += 8;
        if (C8(si) == 0xFF) si = FLASH_SCRIPT;
    }
    FLASH_AT = si;
    FLASH_TIME++;
    al = FLASH_MASK;
    FLASH_TIME &= al;
    flags_zc(FLASH_TIME == 0, 0);
}

// @lift 2FB0:1657 near overlay=SONIC
/* enemy si is gone: maybe it leaves an item */
void sonic_drop_item(void)
{
    ovl_drop_item(SEED, NEXT_DROP, ITEMS, ITEMS_DROPPED);
}

// @lift 2FB0:16B7 near overlay=SONIC
/* object si against the player and his shots (ah = what it is) */
void sonic_collide(void)
{
    ovl_collide();
}

// @lift 2FB0:16DD near overlay=SONIC
/* the spawners (0Eh bytes: flags, y offset, the object, map column and row, vx, vy, the wait,
   the map tile it comes out of). When its object's wait runs out, a spawner sends it out again
   from its tile (and stops if the tile has been changed): flags 2 aim it across at the player,
   8 up or down at him (2 and 8: the main direction only), 3 and 0Ch whether it moves across
   and up or down at all, 40h it blinks. Then the object is drawn, moved, hits the player */
void sonic_spawners(void)
{
    uint16_t sds = ds, sdi = di, ssi = si;
    ax = OVL_SEG;
    ds = ax;
    for (di = SPAWNERS; di <= SPAWNERS_LAST; di += 0x0E) {
        if (!(C8(di) & 0x80)) continue;
        si = C16(di + 2);
        if ((int8_t)--OB(si, O_ANIM) < 0) {
            bx = (uint16_t)(C16(di + 6) << 1);
            es = C16(OVL_DATA + 2); ax = C16(OVL_DATA);
            bx = M16(es, bx + ax) + C16(di + 4);
            es = C16(OVL_MAP + 2); ax = C16(OVL_MAP);
            bx += ax;
            al = C8(di + 0x0D);
            if (al != M8(es, bx)) { C8(di) &= 0x7F; continue; }
            al = C8(di + 0x0C);
            OB(si, O_ANIM) = al;
            OW(si, O_X) = ax = (uint16_t)((C16(di + 4) << 4) + 8);
            ax = C16(di + 8);
            if (C8(di) & 2) {
                es = C16(OVL_PLAYER + 2); bx = C16(OVL_PLAYER);
                cx = M16(es, bx + 2);
                dx = M16(es, bx) - OW(si, O_X);
                if (dx & 0x8000) { ax = -ax; dx = -dx; }
            }
            OW(si, O_VX) = ax;
            OB(si, O_FACE) = ah;
            ax = (uint16_t)((C16(di + 6) << 4) + 8 + C8(di + 1));
            OW(si, O_Y) = ax;
            OW(si, O_VY) = ax = C16(di + 0x0A);
            if (C8(di) & 8) {
                cx -= OW(si, O_Y);
                if (cx & 0x8000) { OW(si, O_VY) = -OW(si, O_VY); cx = -cx; }
                if (C8(di) & 2) {
                    ax = dx >> 1;
                    if (ax >= cx) OW(si, O_VY) = 0;
                    else {
                        ax = cx >> 1;
                        if (ax >= dx) OW(si, O_VX) = 0;
                    }
                }
            }
            OB(si, O_FLAGS) = 0x90;                 /* 10h: new, it sounds when first seen */
            if (C8(di) & 0x40) OB(si, O_FLAGS) |= 0x40;
            else continue;
        }
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        uint16_t spw = di;
        di = OW(si, O_FRAME);
        if (OB(si, O_FLAGS) & 0x40) {
            OB(si, O_COUNT)++;
            if (OB(si, O_COUNT) & 2) di += 0x12;
        }
        al = 0;
        queue_sprite();
        if (!get_cf()) OB(si, O_FLAGS) &= 0x6F;    /* off screen: gone */
        else if (OB(si, O_FLAGS) & 0x10) {
            OB(si, O_FLAGS) &= 0xEF;
            ax = 0x0A;
            play_sound();
        }
        di = spw;
        if (C8(di) & 3) OW(si, O_X) += ax = OW(si, O_VX);
        if (C8(di) & 0x0C) OW(si, O_Y) += ax = OW(si, O_VY);
        ah = 0x40;
        sonic_collide();
    }
    flags_zc(0, 0);
    si = ssi;
    di = sdi;
    ds = sds;
}

/* the move of enemy si this frame: MOVE_X across (turned round when it faces left) */
static void move_across(void)
{
    if (OB(si, O_FACE) & 0x80) MOVE_X = -MOVE_X;
    cx = MOVE_X;
    move_object_x();
}

/* enemy si faces left past x max (0Ah), right at x min (0Ch) */
static void keep_between(void)
{
    ax = OW(si, O_X);
    if (ax > OW(si, 0x0A)) OB(si, O_FACE) = 0xFF;
    else if (ax <= OW(si, 0x0C)) OB(si, O_FACE) = 0;
}

/* shots hit enemy si (cl hits, 80h an explosion piece; ah the weapon): the buster takes a unit
   per hit, Sonic does nothing, Volt and Dyna and explosions destroy it */
static void hurt_by_buster(void)
{
    if (cl == 0) return;
    if (!(cl & 0x80)) {
        ch = 0;
        ah--;
        if (!(ah & 0x80)) {
            ah--;
            if (ah & 0x80) return;
        } else {
            for (;;) {
                if ((int8_t)OB(si, O_ENERGY)-- <= 1) break;
                if (--cx == 0) return;
            }
        }
    }
    ovl_kill();
}

/* the burst of an enemy with no energy: 1 when it is over and an item may drop */
static int bursting(void)
{
    if (!ovl_bursting()) return 0;
    sonic_drop_item();
    return 1;
}

// @lift 2FB0:1818 near overlay=SONIC
/* the hoppers: stand, then after a random wait hop (8 a frame) toward the player, turning back
   at their limits and at walls; one hit destroys them */
void sonic_hoppers(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = HOPPERS; si <= HOPPERS_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 0;
        queue_sprite();
        if (C8(SCREEN_STATE) & 0x80) continue;
        if (OB(si, O_ENERGY) == 0) { bursting(); continue; }
        MOVE_X = 0;
        MOVE_Y = 0;
        if (!(OW(si, O_STATE) & 0x80)) {           /* standing */
            OW(si, O_FRAME) = 0x1D0;
            if (--OB(si, O_ANIM) != 0) goto move;
            sonic_rand();
            ax = rol16(ax, 3);
            al = (al & 7) + 8;
            OB(si, O_ANIM) = al;
            OW(si, O_FRAME) = 0x1E2;
            OW(si, O_STATE) = 0x80;
            MOVE_Y = 0xFFF3;
            cl = 0;
            es = C16(OVL_PLAYER + 2); bx = C16(OVL_PLAYER);
            ax = OW(si, O_X);
            if (ax >= M16(es, bx)) cl--;
            if (ax > OW(si, 0x0A)) cl = 0xFF;
            else if (ax <= OW(si, 0x0C)) cl = 0;
            OB(si, O_FACE) = cl;
        }
        MOVE_X = 8;
        if (OB(si, O_FACE) & 0x80) MOVE_X = -MOVE_X;
    move:
        cx = MOVE_X;
        move_object_x();
        uint16_t met = dx;
        OW(si, O_X) += cx;
        bx = 0;
        cx = MOVE_Y;
        ah = 2;
        move_object_y();
        OW(si, O_Y) += cx;
        ax = met;
        if (dl == 0 && al != 0) OB(si, O_FACE) = ~OB(si, O_FACE);   /* a wall, in the air */
        ah = 0x80;
        sonic_collide();
        if (cl) ovl_kill();
    }
    flags_zc(0, 0);
    di = sdi;
    ds = sds;
}

// @lift 2FB0:1912 near overlay=SONIC
/* the walkers: walk (4 a frame) for a while, stand for a random while, turning back at walls
   and their limits; the buster takes a unit a hit, Sonic does nothing, the others destroy them */
void sonic_walkers(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = WALKERS; si <= WALKERS_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 0x80;
        queue_sprite();
        if (C8(SCREEN_STATE) & 0x80) continue;
        if (OB(si, O_ENERGY) == 0) { bursting(); continue; }
        MOVE_X = 0;
        if (OW(si, O_FRAME) == 0x1BE && --OB(si, O_COUNT) != 0) {     /* standing */
            sonic_rand();
            ax = rol16(ax, 5);
            al = (al & 0x1F) + 0x20;
            OB(si, O_ANIM) = al;
        } else if (--OB(si, O_ANIM) != 0) {        /* walking */
            MOVE_X = 4;
            OW(si, O_FRAME) = OB(si, O_ANIM) & 2 ? 0x1AC : 0x19A;
        } else {                                    /* stop */
            sonic_rand();
            ax = rol16(ax, 3);
            al = (al & 7) + 8;
            OB(si, O_COUNT) = al;
            OW(si, O_FRAME) = 0x1BE;
        }
        move_across();
        if (dl) OB(si, O_FACE) = ~OB(si, O_FACE);
        OW(si, O_X) += cx;
        keep_between();
        ah = 0x80;
        sonic_collide();
        hurt_by_buster();
    }
    flags_zc(0, 0);
    di = sdi;
    ds = sds;
}

// @lift 2FB0:1A19 near overlay=SONIC
/* the swoopers: after their wait they come in at the right edge of the screen and fly left at
   their speed until past x min (0Ch) or the screen's left edge, then wait a random while again */
void sonic_swoopers(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = SWOOPERS; si <= SWOOPERS_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x40)) continue;
        if (!(OB(si, O_FLAGS) & 0x80)) {           /* waiting */
            if ((int8_t)--OB(si, O_COUNT) >= 0) continue;
            OB(si, O_FLAGS) |= 0x80;
            OW(si, O_FRAME) = 0x1F4;
            OB(si, O_ENERGY) = 4;
            OW(si, O_X) = ax = (uint16_t)((CAM_TILE_X + 0x14) << 4);
            OW(si, O_Y) = ax = OW(si, O_VY);
            continue;
        }
        di = OW(si, O_FRAME);
        al = 0;
        queue_sprite();
        if (C8(SCREEN_STATE) & 0x80) continue;
        if (OB(si, O_ENERGY) == 0) {
            if (!bursting()) continue;
            goto rest;
        }
        OW(si, O_FRAME) = 0x1F4;
        OB(si, O_ANIM)++;
        if (OB(si, O_ANIM) & 4) OW(si, O_FRAME) = 0x206;
        OW(si, O_X) += ax = OW(si, O_VX);
        ax = OW(si, 0x0C);
        if (ax > OW(si, O_X)) goto rest;
        ax = (uint16_t)(CAM_TILE_X << 4);
        if (ax < OW(si, O_X)) {
            ah = 0x80;
            sonic_collide();
            hurt_by_buster();
            continue;
        }
    rest:
        OB(si, O_FLAGS) &= 0x7F;
        sonic_rand();
        ax = rol16(ax, 5);
        al = (al & 0x1C) + 0x30;
        OB(si, O_COUNT) = al;
    }
    flags_zc(0, 0);
    di = sdi;
    ds = sds;
}

// @lift 2FB0:1B0F near overlay=SONIC
/* the chasers: after their wait they appear at their start and close in on the player (4 a
   frame, every other frame) inside their box; one hit destroys them, and they come back after
   a random wait */
void sonic_chasers(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = CHASERS; si <= CHASERS_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) {
            if ((OB(si, O_FLAGS) & 0x40) && (int8_t)--OB(si, O_ANIM) < 0) {
                OB(si, O_FLAGS) |= 0x80;
                OB(si, O_ENERGY) = 1;
                OW(si, O_X) = ax = OW(si, O_VX);
                OW(si, O_Y) = ax = OW(si, O_VY);
            }
            continue;
        }
        di = OW(si, O_FRAME);
        al = 0x82;
        queue_sprite();
        if (C8(SCREEN_STATE) & 0x80) continue;
        if (OB(si, O_ENERGY) == 0) {
            if (bursting()) {                       /* again after a while */
                sonic_rand();
                ax = rol16(ax, 4);
                al = (al & 0x0F) + OB(si, O_COUNT);
                OB(si, O_ANIM) = al;
                OW(si, O_FRAME) = 0x218;
            }
            continue;
        }
        OW(si, O_FRAME) = 0x218;
        OB(si, O_ANIM)++;
        if (OB(si, O_ANIM) & 2) OW(si, O_FRAME) = 0x22A;
        if (OB(si, O_ANIM) & 1) {
            es = C16(OVL_PLAYER + 2); bx = C16(OVL_PLAYER);
            cx = M16(es, bx + 2) - 0x14;
            dx = M16(es, bx) - 2;
            MOVE_X = 4;
            dx -= OW(si, O_X);
            if (dx & 0x8000) {
                MOVE_X = -MOVE_X;
                dx += 4;
                if (!(dx & 0x8000)) MOVE_X = 0;
            }
            MOVE_Y = 4;
            cx -= OW(si, O_Y);
            if (cx & 0x8000) {
                MOVE_Y = -MOVE_Y;
                cx += 4;
                if (!(cx & 0x8000)) MOVE_Y = 0;
            }
            ax = MOVE_X;
            OW(si, O_X) += ax;
            OB(si, O_FACE) = ah;
            ax = MOVE_Y;
            OW(si, O_Y) += ax;
            ax = OW(si, 0x0C);
            if (!(ax > OW(si, O_X))) {
                ax = OW(si, 0x0A);
                if (ax <= OW(si, O_X)) OW(si, O_X) = ax;
            } else OW(si, O_X) = ax;
            ax = OW(si, 0x10);
            if (!(ax > OW(si, O_Y))) {
                ax = OW(si, 0x0E);
                if (ax <= OW(si, O_Y)) OW(si, O_Y) = ax;
            } else OW(si, O_Y) = ax;
        }
        ah = 0x80;
        sonic_collide();
        if (cl) ovl_kill();
    }
    flags_zc(0, 0);
    di = sdi;
    ds = sds;
}

// @lift 2FB0:1C38 near overlay=SONIC
/* the big walker: walks to and fro between its limits (and walls); explosions take two units,
   only the buster hurts it otherwise. Destroyed, it comes back at its start */
void sonic_big_walker(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = BIG_WALKER; si <= BIG_WALKER; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 0x80;
        queue_sprite();
        if (C8(SCREEN_STATE) & 0x80) continue;
        if (OB(si, O_ENERGY) == 0) {
            if (bursting()) {
                OB(si, O_FLAGS) |= 0x80;
                OB(si, O_ENERGY) = 8;
                OW(si, O_FRAME) = 0x23C;
                OW(si, O_X) = 0x9C8;
                OW(si, O_Y) = 0xF8;
            }
            continue;
        }
        MOVE_X = 4;
        ax = 0x23C;
        OB(si, O_ANIM)++;
        if (OB(si, O_ANIM) & 4) ax += 0x12;
        if (OB(si, O_ANIM) & 8) ax += 0x24;
        OW(si, O_FRAME) = ax;
        move_across();
        if (dl) OB(si, O_FACE) = ~OB(si, O_FACE);
        OW(si, O_X) += cx;
        keep_between();
        ah = 0xC0;
        sonic_collide();
        if (cl == 0) continue;
        if (cl & 0x80) {
            if ((int8_t)OB(si, O_ENERGY) <= 2) { OB(si, O_ENERGY) -= 2; ovl_kill(); continue; }
            OB(si, O_ENERGY) -= 2;
            cl &= 0x7F;
        }
        if (cl == 0) continue;
        ch = 0;
        if (!(--ah & 0x80)) continue;
        for (;;) {
            if ((int8_t)OB(si, O_ENERGY)-- <= 1) { ovl_kill(); break; }
            if (--cx == 0) break;
        }
    }
    flags_zc(0, 0);
    di = sdi;
    ds = sds;
}

// @lift 2FB0:1D23 near overlay=SONIC
/* Sonicman: faces the player, rises and falls (turning at heights A8h and E8h), aiming his move
   across at the player at the top; his energy bar; at height B4h, when his waves are not out,
   he throws three. Explosions take 10h, the buster a unit a hit, Sonic nothing, Volt and Dyna two.
   Beaten: cf set, ax, bx = where he was */
void sonic_boss(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    si = BOSS;
    if (!(OB(si, O_FLAGS) & 0x80)) { set_zf(1); goto done; }
    es = C16(OVL_PLAYER + 2); bx = C16(OVL_PLAYER);
    al = 0;
    bx = M16(es, bx);
    if (!(bx > OW(si, O_X))) al--;
    OB(si, O_FACE) = al;
    di = OW(si, O_FRAME);
    al = 2;
    queue_sprite();
    di = 0x0BF5;
    ch = OB(si, O_ENERGY);
    cl = 0x0D;
    call_far(C16(OVL_DRAW_BAR + 2), C16(OVL_DRAW_BAR), 0);
    if (!(C8(SCREEN_STATE) & 0x80)) {
        OW(si, O_FRAME) = 0x2A8;
        OB(si, O_ANIM)++;
        if (OB(si, O_ANIM) >= 8) OW(si, O_FRAME) = OB(si, O_ANIM) & 2 ? 0x296 : 0x284;
        ax = OW(si, O_VY);
        OW(si, O_Y) += ax;
        if (ah & 0x80) {                            /* rising */
            if (OW(si, O_Y) <= 0xA8) {
                OW(si, O_VY) = -OW(si, O_VY);
                es = C16(OVL_PLAYER + 2); bx = C16(OVL_PLAYER);
                ax = M16(es, bx) - OW(si, O_X);
                if (ax & 0x8000) ax += 0x1F;
                int16_t v = (int16_t)ax >> 5;
                if (v < -4) v = -4;
                if (v > 4) v = 4;
                OW(si, O_VX) = ax = (uint16_t)v;
            }
        } else {
            OW(si, O_X) += ax = OW(si, O_VX);
            if (OW(si, O_Y) >= 0xE8) OW(si, O_VY) = -OW(si, O_VY);
        }
        ah = 0xC0;
        sonic_collide();
        if (cl) {
            if (cl & 0x80) {
                int8_t e = (int8_t)OB(si, O_ENERGY);
                OB(si, O_ENERGY) -= 0x10;
                if (e <= 0x10) goto beaten;
                cl &= 0x7F;
            }
            if (cl) {
                ch = 0;
                al = 1;
                if (!(--ah & 0x80)) {
                    al = 2;
                    if (--ah & 0x80) goto waves;
                }
                for (;;) {
                    int8_t e = (int8_t)OB(si, O_ENERGY);
                    OB(si, O_ENERGY) -= al;
                    if (e <= (int8_t)al) goto beaten;
                    if (--cx == 0) break;
                }
            }
        }
    }
waves:
    if (!(OB(WAVES, O_FLAGS) & 0x80)) {
        if (OW(BOSS, O_Y) != 0xB4) { set_zf(0); goto done; }
        ax = 0x0A;                                  /* throw them */
        play_sound();
        OB(BOSS, O_ANIM) = 0;
        OB(WAVES, O_COUNT) = 0x14;
        ax = OW(si, O_X);
        bx = OW(si, O_Y) + 8;
        OB(WAVES, O_FLAGS) |= 0x80;
        OB(WAVES, 7) = 4;
        OW(WAVES, O_STATE) = 0x100;
        OW(WAVES, O_X) = ax;
        OW(WAVES, O_Y) = bx;
        OW(WAVES, O_VX) = 4;
        OW(WAVES, O_VY) = 0;
        ax += 0x20;
        bx -= 0x10;
        OB(WAVES + 0x1C, 7) = 4;
        OW(WAVES + 0x1C, O_STATE) = 0x100;
        OW(WAVES + 0x1C, O_X) = ax;
        OW(WAVES + 0x1C, O_Y) = bx;
        OW(WAVES + 0x1C, O_VX) = 8;
        OW(WAVES + 0x1C, O_VY) = 0;
        bx += 6;
        OB(WAVES + 0x38, 7) = 4;
        OW(WAVES + 0x38, O_STATE) = 0x100;
        OW(WAVES + 0x38, O_X) = ax;
        OW(WAVES + 0x38, O_Y) = bx;
        OW(WAVES + 0x38, O_VX) = 0x10;
        OW(WAVES + 0x38, O_VY) = 0;
        if (OB(BOSS, O_FACE) & 0x80) {
            OW(WAVES, O_VX) = -OW(WAVES, O_VX);
            OW(WAVES + 0x1C, O_VX) = -OW(WAVES + 0x1C, O_VX);
            OW(WAVES + 0x38, O_VX) = -OW(WAVES + 0x38, O_VX);
            OW(WAVES + 0x1C, O_X) -= 0x40;
            OW(WAVES + 0x38, O_X) -= 0x40;
        }
    }
    for (si = WAVES; si <= WAVES_LAST; si += OBJ_SIZE) {
        OB(si, O_ANIM)++;
        bl = OB(si, O_ANIM);
        bx &= 6;
        di = C16(WAVE_FRAMES + bx);
        OW(si, O_FRAME) = di;
        al = 2;
        queue_sprite();
        if (C8(SCREEN_STATE) & 0x80) continue;
        cx = 0;
        if (OW(si, O_STATE)) cx = OW(si, O_VX);
        move_object_x();
        OW(si, O_X) += cx;
        bx = 0;
        cx = OW(si, O_VY);
        ah = 1;
        move_object_y();
        OW(si, O_Y) += cx;
        ah = 0x40;
        sonic_collide();
    }
    if (OW(WAVES, O_STATE) != 0) set_zf(0);
    else if ((int8_t)--OB(WAVES, O_COUNT) >= 0) set_zf(OB(WAVES, O_COUNT) == 0);
    else {
        OB(WAVES, O_FLAGS) &= 0x7F;
        set_zf(OB(WAVES, O_FLAGS) == 0);
    }
done:
    set_cf(0);
    di = sdi;
    ds = sds;
    return;
beaten:
    OB(si, O_FLAGS) &= 0x7F;
    set_zf(OB(si, O_FLAGS) == 0);
    ax = OW(si, O_X);
    bx = OW(si, O_Y);
    set_cf(1);
    di = sdi;
    ds = sds;
}

// @lift 2FB0:1F2B near overlay=SONIC
/* the items */
void sonic_update_items(void)
{
    ovl_update_items(ITEMS, ITEMS_DROPPED, ITEMS_LAST, SCREEN_STATE);
}

// @lift 2FB0:1FC7 far overlay=SONIC
/* the enemies' frame: al = the screen state, bx, cx = the camera's tile. Returns cf set when
   the boss is beaten, ax, bx = where */
void sonic_enemies(void)
{
    C8(SCREEN_STATE) = al;
    CAM_TILE_X = bx;
    CAM_TILE_Y = cx;
    sonic_rand();
    sonic_spawners();
    sonic_flash_tiles();
    sonic_hoppers();
    sonic_walkers();
    sonic_swoopers();
    sonic_chasers();
    sonic_big_walker();
    sonic_update_items();
    sonic_boss();
}

// @lift 2FB0:1FF4 near overlay=SONIC
/* after a death at the start: the start is column 2, row 6 */
void sonic_restart_start(void)
{
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_NOTHING;
    ax = 2;
    bx = 6;
}

// @lift 2FB0:2007 near overlay=SONIC
/* after a death past the fourth event: it runs again, the start is column 3, row 3Eh */
void sonic_restart_fourth(void)
{
    C16(SELF_CALL + 2) = OVL_SEG;
    C16(SELF_CALL) = A_FOURTH;
    sonic_fourth_event();
    ax = 3;
    bx = 0x3E;
}

// @lift 2FB0:201F near overlay=SONIC
/* after a death past the fifth event: it runs again, the start is column 9Fh, row 2Ch */
void sonic_restart_fifth(void)
{
    C16(SELF_CALL + 2) = OVL_SEG;
    C16(SELF_CALL) = A_FIFTH;
    sonic_fifth_event();
    ax = 0x9F;
    bx = 0x2C;
}

// @lift 2FB0:2037 near overlay=SONIC
/* after a death past the first gate: the start is column 96h, row 0 */
void sonic_restart_gate(void)
{
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_GATE_NOTHING;
    ax = 0x96;
    bx = 0;
}

// @lift 2FB0:204A far overlay=SONIC
/* where the player starts (ax = column, bx = row). al != 0: the stage starts afresh, with its
   items placed */
void sonic_start_position(void)
{
    static const uint16_t phys[] = { HOPPERS, HOPPERS + 0x1C, HOPPERS + 0x38, WAVES, WAVES + 0x1C, WAVES + 0x38 };
    static const struct { uint16_t o, frame, x, y; } items[] = {
        { ITEMS + 4 * 0x1C, IT_KIND2, 0x5F0, 0x258 }, { ITEMS + 5 * 0x1C, IT_KIND1, 0x5E8, 0x2D8 },
        { ITEMS + 6 * 0x1C, IT_KIND3, 0x448, 0x288 }, { ITEMS + 7 * 0x1C, IT_KIND1, 0x6C8, 0x3B8 },
        { ITEMS + 8 * 0x1C, IT_KIND3, 0x6E8, 0x3B8 },
    };
    if (al == 0) {
        ovl_call(C16(RESTART));
        return;
    }
    ovl_call(C16(EVENT_END));
    for (uint16_t o = ITEMS; o <= ITEMS_LAST; o += OBJ_SIZE) OB(o, O_PHYS) |= 4;
    for (int k = 0; k < 6; k++) OB(phys[k], O_PHYS) |= 4;
    FLASH_AT = 0;
    C16(EVENT_END) = A_NOTHING;
    C16(RESTART) = A_RESTART_START;
    for (int k = 0; k < 5; k++) {
        OB(items[k].o, O_FLAGS) |= 0x80;
        OW(items[k].o, O_FRAME) = items[k].frame;
        OW(items[k].o, O_X) = items[k].x;
        OW(items[k].o, O_Y) = items[k].y;
    }
    ax = 2;
    bx = 6;
    flags_zc(0, 0);
}
