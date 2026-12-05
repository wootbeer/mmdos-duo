/* overlay_dyna.c - Mega Man (MM1): DYNA.BIN, Dynaman's stage. Door tiles start events that bring
 * enemies in: a carrier that drops a bomb bursting into four, rocks that roll down a slope, vents
 * that grow and throw three shots, cranes running round a track and dropping things at the
 * player, drips from the ceiling, flames, pistons, jets and walkers; tiles that come and go, a
 * gate and the boss, who jumps about and throws a bomb that the game blows up where it lands.
 * Source: decomp/mm1/overlays/DYNA.ASM. */
#include "overlay.h"

/* objects (1Ch bytes) */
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
#define VENT_SHOTS_B    0x0698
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
#define DOOR_TILES      0x0A50
#define DOOR_EVENTS     0x0A68
#define FLAME_FRAMES    0x0B09
/* variables */
#define SEED            0x0B01
#define NEXT_DROP       0x0B03
#define EVENT_END       0x0B05          /* routine that ends the event running now */
#define RESTART         0x0B07          /* routine that sets things up again after a death */
#define BOMB_LANDED     C16(0x0B15)     /* 1: the boss's bomb has landed (door tile 1 next) */
#define EVENT_STEP      C8(0x0B17)
#define SCREEN_STATE    0x0B18
#define GATE_COL        C16(0x0B19)
#define GATE_ROW        C16(0x0B1B)
#define FLASH_VARS      0x0B21          /* tiles that come and go: see ovl_flash_tiles */
#define FLASH_SCRIPT    C16(0x0B21)
#define FLASH_AT        C16(0x0B23)
#define FLASH_TIME      C8(0x0B25)
#define FLASH_MASK      C8(0x0B26)
#define FLASH_HURTS     C8(0x0B27)
#define CAM_TILE_X      C16(0x0B29)
#define CAM_TILE_Y      C16(0x0B2B)
#define SELF_CALL       0x0B2D          /* a far pointer to one of the overlay's own events */

enum { A_NO_TRANSITION = 0x0B7C, A_NOTHING = 0x0B7F, A_FIRST = 0x0B80, A_END_FIRST = 0x0C1B,
       A_ROCKS = 0x0C22, A_NOTHING_ROCKS = 0x0D25, A_END_FLASH = 0x0D9A, A_END_VENTS = 0x0EC8,
       A_END_DRIPS = 0x10E8, A_END_CARRIER = 0x11AA, A_HAZARDS = 0x11B1, A_END_HAZARDS = 0x1386,
       A_END_WALKERS = 0x14D5, A_GATE_NOTHING = 0x15C9, A_END_BOSS = 0x16FD,
       A_RESTART_START = 0x2211, A_RESTART_ROCKS = 0x2229, A_RESTART_HAZARDS = 0x2241,
       A_RESTART_GATE = 0x2259 };

static const OvlDrops drops = { SEED, NEXT_DROP, ITEMS, ITEMS_DROPPED, SCREEN_STATE };

// @lift 2FB0:0B31 near overlay=DYNA
/* next random number in ax. dx kept */
void dyna_rand(void)
{
    ovl_rand(SEED);
}

// @lift 2FB0:0B43 far overlay=DYNA
/* can weapon ax break a block? There are none here */
void dyna_can_break(void)
{
    set_cf(0);
}

// @lift 2FB0:0B45 far overlay=DYNA
/* the player touches door tile dx: its event. With none, door tile 1 if the boss's bomb has
   landed */
void dyna_touch(void)
{
    if (dx == 0) dx = BOMB_LANDED;
    ovl_touch(DOOR_TILES, DOOR_EVENTS, A_NO_TRANSITION, 0x0B17);
}

// @lift 2FB0:0B7C far overlay=DYNA
/* the screen transition when there is none (the scroll entry itself) */
void dyna_no_transition(void)
{
    ovl_no_transition();
}

// @lift 2FB0:0B7F near overlay=DYNA
/* the end of an event that needs no tidying up */
void dyna_nothing(void)
{
}

/* ---- what the events set up ---- */

/* events return al = 0: nothing more to do */
static void event_done(void)
{
    ax = 0;
    flags_zc(1, 0);
}

/* place item slot k: frame (its kind), at x, y */
static void place_item(int k, uint16_t frame, uint16_t x, uint16_t y)
{
    uint16_t o = ITEMS + k * OBJ_SIZE;
    OB(o, O_FLAGS) |= 0x80;
    OW(o, O_FRAME) = frame;
    OW(o, O_X) = x;
    OW(o, O_Y) = y;
}

/* the carrier with its bomb at x, y, flying at speed vx, facing face; after it is gone it comes
   again dx (0Ch) across from the player */
static void arm_carrier(uint8_t face, uint16_t x, uint16_t y, uint16_t vx, uint16_t dx_)
{
    OB(CARRIER, O_FLAGS) |= 0xC0;
    OB(CARRIER, O_ENERGY) = 2;
    OB(CARRIER, O_DAMAGE) = 2;
    OB(CARRIER, O_FACE) = face;
    OW(CARRIER, O_FRAME) = 0x11C;
    OW(CARRIER, O_X) = x;
    OW(CARRIER, O_Y) = y;
    OW(CARRIER, O_VX) = vx;
    OW(CARRIER, 0x0C) = dx_;
    OB(BOMB, O_FLAGS) |= 0x80;
    OB(BOMB, O_DAMAGE) = 4;
    OW(BOMB, O_FRAME) = 0x140;
    OW(BOMB, O_X) = x;
    OW(BOMB, O_Y) = y + 0x0C;
    OW(BOMB, O_VX) = vx;
    OW(BOMB, O_VY) = 0;
}

// @lift 2FB0:0B80 far overlay=DYNA
/* the event at the start (run by the restart): the carrier, and an item */
void dyna_first_event(void)
{
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_END_FIRST;
    C16(RESTART) = A_RESTART_START;
    arm_carrier(0xFF, 0x1E0, 0xA0, 0xFFF8, 0x280);
    place_item(4, IT_KIND3, 0xA90, 0x1E0);
    event_done();
}

// @lift 2FB0:0C1B near overlay=DYNA
/* the end of an event with the carrier: it stops coming again */
void dyna_end_carrier(void)
{
    OB(CARRIER, O_FLAGS) &= 0xBF;
    flags_zc(OB(CARRIER, O_FLAGS) == 0, 0);
}

// @lift 2FB0:0C22 far overlay=DYNA
/* event: four rocks rolling down the slope, again and again from the top */
void dyna_rocks_event(void)
{
    static const uint16_t at[4][2] = { { 0xB80, 0xB0 }, { 0xB30, 0x109 }, { 0xAC0, 0x109 }, { 0xA50, 0x109 } };
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_NOTHING_ROCKS;
    for (int k = 0; k < 4; k++) {
        uint16_t o = ROCKS + k * OBJ_SIZE;
        OB(o, O_FLAGS) |= 0x80;
        OB(o, O_DAMAGE) = 4;
        OW(o, O_FRAME) = 0x19A;
        OW(o, O_X) = at[k][0];
        OW(o, O_Y) = at[k][1];
        OW(o, O_VY) = 0;
        OW(o, 0x0C) = 0xB80;                        /* back to the top here */
        OW(o, 0x10) = 0xB0;
        OW(o, 0x0E) = 0x230;                        /* past this height */
    }
    event_done();
}

// @lift 2FB0:0D25 near overlay=DYNA
/* the end of the rocks' event: nothing (they go on) */
void dyna_nothing_rocks(void)
{
}

// @lift 2FB0:0D26 far overlay=DYNA
/* event: tiles that come and go (the script at 0A80h), harmless, and two items (if they are
   not coming and going already) */
void dyna_flash_event(void)
{
    if (FLASH_AT == 0) {
        ovl_call(C16(EVENT_END));
        C16(EVENT_END) = A_END_FLASH;
        C16(RESTART) = A_RESTART_ROCKS;
        FLASH_SCRIPT = 0xA80;
        FLASH_AT = 0xA80;
        FLASH_MASK = 0x3F;
        FLASH_TIME = 0;
        FLASH_HURTS = 0;
        place_item(5, IT_KIND3, 0x130, 0x200);
        place_item(6, IT_KIND5, 0x470, 0x2B0);
    }
    event_done();
}

// @lift 2FB0:0D9A near overlay=DYNA
/* the end of that: the rocks go, the tiles stop */
void dyna_end_flash(void)
{
    for (uint16_t o = ROCKS; o <= ROCKS_LAST; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0x7F;
    flags_zc(OB(ROCKS_LAST, O_FLAGS) == 0, 0);
    FLASH_AT = 0;
}

// @lift 2FB0:0DBA far overlay=DYNA
/* event (two doors): six vents, each first after its wait, and three cranes */
void dyna_vents_event(void)
{
    static const uint16_t vents[6][2] = {
        { 0x4E0, 0x1F }, { 0x540, 0x3D }, { 0x5A0, 0x4C }, { 0x600, 1 }, { 0x660, 0x10 }, { 0x6C0, 0x2E },
    };
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_END_VENTS;
    for (int k = 0; k < 6; k++) {
        uint16_t o = VENTS + k * OBJ_SIZE;
        OB(o, O_FLAGS) |= 0x40;
        OW(o, O_X) = vents[k][0];
        OW(o, O_Y) = 0x230;
        OB(o, O_COUNT) = (uint8_t)vents[k][1];
    }
    for (int k = 0; k < 3; k++) {
        uint16_t o = CRANES + k * OBJ_SIZE;
        OB(o, O_FLAGS) |= 0x80;
        OB(o, O_DAMAGE) = 4;
        OW(o, O_FRAME) = 0x218;
        OW(o, O_X) = 0x140 + k * 0x200;
        OW(o, O_Y) = 0x1A0;
    }
    event_done();
}

// @lift 2FB0:0EC8 near overlay=DYNA
/* the end of that: the vents, the cranes and their drops go */
void dyna_end_vents(void)
{
    for (uint16_t o = VENTS; o <= VENTS_LAST; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0x3F;
    for (uint16_t o = CRANES; o <= DRIPS + 2 * OBJ_SIZE; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0x7F;
    flags_zc(OB(DRIPS + 2 * OBJ_SIZE, O_FLAGS) == 0, 0);
}

// @lift 2FB0:0F11 far overlay=DYNA
/* event: twelve drips along the ceiling, each first after its wait, then again after its time */
void dyna_drips_event(void)
{
    static const uint8_t wait[12] = { 6, 2, 4, 1, 3, 5, 6, 2, 4, 1, 3, 5 };
    static const uint8_t again[12] = { 6, 5, 7, 6, 6, 5, 7, 6, 7, 5, 7, 6 };
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_END_DRIPS;
    for (int k = 0; k < 12; k++) {
        uint16_t o = DRIPS + k * OBJ_SIZE;
        OB(o, O_FLAGS) |= 0x40;
        OB(o, O_DAMAGE) = 4;
        OW(o, O_X) = 0x168 + k * 0x40;
        OW(o, 0x10) = 0x283;
        OB(o, O_COUNT) = wait[k];
        OB(o, O_TIMER) = again[k];
    }
    event_done();
}

// @lift 2FB0:10E8 near overlay=DYNA
/* the end of that */
void dyna_end_drips(void)
{
    for (uint16_t o = DRIPS; o <= DRIPS_LAST; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0x3F;
    flags_zc(OB(DRIPS_LAST, O_FLAGS) == 0, 0);
}

// @lift 2FB0:1131 far overlay=DYNA
/* event: the carrier again, flying right */
void dyna_carrier_event(void)
{
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_END_CARRIER;
    arm_carrier(0, 0x390, 0x3A0, 6, 0xFE20);
    event_done();
}

// @lift 2FB0:11AA near overlay=DYNA
/* the end of that: the carrier stops coming again */
void dyna_end_carrier_b(void)
{
    OB(CARRIER, O_FLAGS) &= 0xBF;
    flags_zc(OB(CARRIER, O_FLAGS) == 0, 0);
}

// @lift 2FB0:11B1 far overlay=DYNA
/* event: three flames, three pistons, three jets, and two items */
void dyna_hazards_event(void)
{
    static const uint16_t flames[3][2] = { { 0x148, 0x10 }, { 0x1E8, 4 }, { 0x288, 0x0A } };
    static const uint16_t pistons[3][2] = { { 0x328, 2 }, { 0x3C8, 0x0E }, { 0x468, 8 } };
    static const uint16_t jets[3][2] = { { 0x50E, 2 }, { 0x5AE, 0x0C }, { 0x64E, 6 } };
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_END_HAZARDS;
    C16(RESTART) = A_RESTART_HAZARDS;
    for (int k = 0; k < 3; k++) {
        uint16_t o = FLAMES + k * OBJ_SIZE;
        OB(o, O_FLAGS) |= 0x80;
        OB(o, O_DAMAGE) = 4;
        OW(o, O_FRAME) = 0x284;
        OW(o, O_X) = flames[k][0];
        OW(o, O_Y) = 0x4A3;
        OB(o, O_COUNT) = (uint8_t)flames[k][1];
    }
    for (int k = 0; k < 3; k++) {
        uint16_t o = PISTONS + k * OBJ_SIZE;
        OB(o, O_FLAGS) |= 0x80;
        OB(o, O_DAMAGE) = 4;
        OW(o, O_FRAME) = 0x2CC;
        OW(o, O_X) = pistons[k][0];
        OW(o, O_Y) = 0x484;
        OW(o, 0x10) = 0x484;                        /* its top */
        OW(o, 0x0E) = 0x4A8;                        /* its bottom */
        OB(o, O_COUNT) = (uint8_t)pistons[k][1];
    }
    for (int k = 0; k < 3; k++) {
        uint16_t o = JETS + k * OBJ_SIZE;
        OB(o, O_FLAGS) |= 0x80;
        OB(o, O_DAMAGE) = 4;
        OW(o, O_FRAME) = 0x302;
        OW(o, O_X) = jets[k][0];
        OW(o, O_Y) = 0x4B3;
        OB(o, O_COUNT) = (uint8_t)jets[k][1];
    }
    place_item(7, IT_KIND5, 0x700, 0x2B0);
    place_item(8, IT_KIND3, 0x8B0, 0x4C0);
    event_done();
}

// @lift 2FB0:1386 near overlay=DYNA
/* the end of that */
void dyna_end_hazards(void)
{
    for (uint16_t o = FLAMES; o <= JETS_LAST; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0x7F;
    flags_zc(OB(JETS_LAST, O_FLAGS) == 0, 0);
}

// @lift 2FB0:13BD far overlay=DYNA
/* event: five walkers */
void dyna_walkers_event(void)
{
    static const uint16_t at[5][2] = { { 0x880, 0x37A }, { 0x8A8, 0x3BA }, { 0x838, 0x3FA }, { 0x890, 0x43A }, { 0x858, 0x47A } };
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_END_WALKERS;
    for (int k = 0; k < 5; k++) {
        uint16_t o = WALKERS + k * OBJ_SIZE;
        OB(o, O_FLAGS) |= 0x80;
        OB(o, O_ENERGY) = 1;
        OB(o, O_DAMAGE) = 2;
        OW(o, O_FRAME) = 0x34A;
        OW(o, O_X) = at[k][0];
        OW(o, O_Y) = at[k][1];
        OW(o, 0x0C) = k & 1 ? 0x810 : 0x830;
        OW(o, 0x0A) = k & 1 ? 0x8B0 : 0x8D0;
    }
    event_done();
}

// @lift 2FB0:14D5 near overlay=DYNA
/* the end of that */
void dyna_end_walkers(void)
{
    for (uint16_t o = WALKERS; o <= WALKERS_LAST; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0x7F;
    flags_zc(OB(WALKERS_LAST, O_FLAGS) == 0, 0);
}

static const Gate gate = { 0x0B17, 0x0B19, 0x0B1B, 4, 2, 2, 4, 3 };

// @lift 2FB0:14F4 far overlay=DYNA
/* event: the gate before the boss's corridor */
void dyna_gate(void)
{
    if (EVENT_STEP == 0) {
        ovl_call(C16(EVENT_END));
        C16(EVENT_END) = A_GATE_NOTHING;
        C16(RESTART) = A_RESTART_GATE;
        GATE_ROW = 0x4B;
        GATE_COL = 0x98;
        EVENT_STEP++;
        ovl_sound_8();
        return;
    }
    ovl_gate_steps(&gate);
}

// @lift 2FB0:15C9 near overlay=DYNA
/* the end of the gate's event: nothing */
void dyna_gate_nothing(void)
{
}

// @lift 2FB0:15CA far overlay=DYNA
/* event: the boss's gate. Dynaman comes in; after the gate the player is walked to the next
   tile boundary (cx = the camera's x), or down if he is high (dx = its y); then al = 1 */
void dyna_boss_gate(void)
{
    if (EVENT_STEP == 0) {
        ovl_call(C16(EVENT_END));
        C16(EVENT_END) = A_END_BOSS;
        GATE_ROW = 0x4B;
        GATE_COL = 0xAB;
        OB(BOSS, O_FLAGS) |= 0x80;
        OB(BOSS, O_ENERGY) = 0x20;
        OB(BOSS, O_DAMAGE) = 4;
        OW(BOSS, O_FRAME) = 0x380;
        OB(BOSS, O_FACE) = 0xFF;
        OW(BOSS, O_X) = 0xBA0;
        OW(BOSS, O_Y) = 0x4AC;
        OB(BOSS_BOMB, O_DAMAGE) = 4;
        OW(BOSS_BOMB, O_FRAME) = 0x36E;
        EVENT_STEP++;
        ovl_sound_8();
        return;
    }
    if (ovl_gate_steps(&gate)) return;
    if (cx < 0xAB0) {
        ax = 0x80;
        bx = ((cx & 7) ^ 7) + 1;
        cx = 0;
        flags_zc(0, 0);
        return;
    }
    ax = 1;
    flags_cmp(dx, 0x410);
    if (dx <= 0x410) return;
    ax = 0x80;
    bx = 0;
    cx = 0xFFF8;
}

// @lift 2FB0:16FD near overlay=DYNA
/* the end of the boss's event: he and his bomb go */
void dyna_end_boss(void)
{
    OB(BOSS, O_FLAGS) &= 0x7F;
    OB(BOSS_BOMB, O_FLAGS) &= 0x7F;
    flags_zc(OB(BOSS_BOMB, O_FLAGS) == 0, 0);
}

// @lift 2FB0:170A far overlay=DYNA
/* "door tile" 1: the boss's bomb has landed. Returns al = 20h and cx:dx = the bomb, which the
   game blows up (flags as the touch's search left them: found) */
void dyna_bomb_landed(void)
{
    BOMB_LANDED = 0;
    cx = OVL_SEG;
    dx = BOSS_BOMB;
    ax = 0x20;
    flags_zc(1, 0);
}

// @lift 2FB0:171A near overlay=DYNA
/* the tiles that come and go */
void dyna_flash_tiles(void)
{
    ovl_flash_tiles(FLASH_VARS);
}

// @lift 2FB0:17E6 near overlay=DYNA
/* enemy si is gone: maybe it leaves an item */
void dyna_drop_item(void)
{
    ovl_drop_item(SEED, NEXT_DROP, ITEMS, ITEMS_DROPPED);
}

// @lift 2FB0:1846 near overlay=DYNA
/* object si against the player and his shots (ah = what it is) */
void dyna_collide(void)
{
    ovl_collide();
}

// @lift 2FB0:186C near overlay=DYNA
/* the walkers: walk 4 a frame, turning back at walls and their limits; one hit destroys them */
void dyna_walkers(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = WALKERS; si <= WALKERS_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 0;
        queue_sprite();
        if (C8(SCREEN_STATE) & 0x80) continue;
        if (OB(si, O_ENERGY) == 0) { ovl_burst_drop(&drops); continue; }
        OB(si, O_ANIM)++;
        OW(si, O_FRAME) = ax = OB(si, O_ANIM) & 2 ? 0x35C : 0x34A;
        cx = 4;
        if (OB(si, O_FACE) & 0x80) cx = -cx;
        move_object_x();
        if (dl) OB(si, O_FACE) = ~OB(si, O_FACE);
        OW(si, O_X) += cx;
        ax = OW(si, O_X);
        if (ax > OW(si, 0x0A)) OB(si, O_FACE) = 0xFF;
        else if (ax <= OW(si, 0x0C)) OB(si, O_FACE) = 0;
        ah = 0xC0;
        dyna_collide();
        if (cl) ovl_kill();
    }
    di = sdi;
    ds = sds;
}

/* the bomb bursts where it landed: it and the next three pieces fly up and apart */
static void bomb_bursts(void)
{
    static const uint16_t vx[4] = { 0xFFF8, 0xFFFE, 2, 8 };
    ax = OW(BOMB, O_X);
    bx = OW(BOMB, O_Y);
    for (int k = 0; k < 4; k++) {
        uint16_t o = BOMB + k * OBJ_SIZE;
        OB(o, O_FLAGS) |= 0x80;
        OB(o, O_DAMAGE) = 1;
        OW(o, O_FRAME) = 0x152 + k * 0x12;
        if (k) {
            OW(o, O_X) = ax;
            OW(o, O_Y) = bx;
        }
        OW(o, O_VX) = vx[k];
        OW(o, O_VY) = 0xFFF1;
    }
    ax = 5;
    play_sound();
}

// @lift 2FB0:1911 near overlay=DYNA
/* the carrier and its bomb. The bomb flies with the carrier until it is over the player (the
   same 80h-pixel stretch), then falls (spinning) and bursts where it lands into four pieces
   that fall away. The carrier flies at its speed and is gone A0h past the player; the buster
   takes a unit a hit, Sonic and explosions destroy it (and let its bomb fall). When all are
   gone it comes again, from 0Ch across from the player */
void dyna_carrier(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = BOMB; si <= PIECES_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 2;
        queue_sprite();
        if (C8(SCREEN_STATE) & 0x80) continue;
        OW(si, O_X) += ax = OW(si, O_VX);
        cx = OW(si, O_VY);
        if (cx == 0) {                              /* carried */
            es = C16(OVL_PLAYER + 2); bx = C16(OVL_PLAYER);
            ax = M16(es, bx) & 0xFF80;
            bx = OW(si, O_X) & 0xFF80;
            if (ax == bx) {
                OW(si, O_VY)++;
                OW(si, O_VX) = 0;
            }
            continue;
        }
        bx = OW(si, O_FRAME);
        if (bx != 0x140) {
            bx += 0x12;
            if (bx > 0x188) bx = 0x152;
        }
        OW(si, O_FRAME) = bx;
        bx = 0;
        cx = 0;
        ah = 2;
        move_object_y();
        OW(si, O_Y) += cx;
        if (dl == 0) {
            ah = 0;
            dyna_collide();
            continue;
        }
        if (OW(si, O_FRAME) != 0x140) {             /* a piece has landed: gone */
            OB(si, O_FLAGS) &= 0x7F;
            continue;
        }
        bomb_bursts();
        break;
    }

    si = CARRIER;
    if (!(OB(si, O_FLAGS) & 0x80)) goto again;
    di = OW(si, O_FRAME);
    al = 2;
    queue_sprite();
    if (C8(SCREEN_STATE) & 0x80) goto again;
    if (OB(si, O_ENERGY) == 0) { ovl_burst_drop(&drops); goto again; }
    OB(si, O_ANIM)++;
    OW(si, O_FRAME) = ax = OB(si, O_ANIM) & 1 ? 0x11C : 0x12E;
    ax = OW(si, O_VX);
    OW(si, O_X) += ax;
    es = C16(OVL_PLAYER + 2); bx = C16(OVL_PLAYER);
    cx = M16(es, bx);
    int ahead;
    if (ax & 0x8000) {                              /* flying left */
        cx -= 0xA0;
        if (cx & 0x8000) cx = 0;
        ahead = cx < OW(si, O_X);
    } else {
        cx += 0xA0;
        ahead = cx > OW(si, O_X);
    }
    if (!ahead) {                                   /* far enough past the player: gone */
        OB(si, O_FLAGS) &= 0x7F;
        goto again;
    }
    ah = 0xC0;
    dyna_collide();
    if (cl == 0) goto again;
    if (!(cl & 0x80)) {
        ch = 0;
        if (!(--ah & 0x80)) {
            if (!(--ah & 0x80)) goto again;         /* Volt, Dyna: nothing */
        } else {
            for (;;) {
                if ((int8_t)OB(si, O_ENERGY)-- <= 1) break;
                if (--cx == 0) goto again;
            }
        }
    }
    ovl_kill();
    if (OW(BOMB, O_VY) == 0) {                      /* its bomb falls */
        OW(BOMB, O_VY)++;
        OW(BOMB, O_VX) = 0;
    }
again:
    al = OB(CARRIER, O_FLAGS);
    for (uint16_t o = BOMB; o <= PIECES_LAST; o += OBJ_SIZE) al |= OB(o, O_FLAGS);
    if (!(al & 0x80) && (OB(CARRIER, O_FLAGS) & 0x40)) {
        es = C16(OVL_PLAYER + 2); bx = C16(OVL_PLAYER);
        OB(CARRIER, O_FLAGS) |= 0x80;
        OB(BOMB, O_FLAGS) |= 0x80;
        OB(BOMB, O_DAMAGE) = 4;
        OW(BOMB, O_FRAME) = 0x140;
        OB(CARRIER, O_ENERGY) = 2;
        ax = M16(es, bx) + OW(CARRIER, 0x0C);
        if (ax & 0x8000) ax = 0;
        OW(CARRIER, O_X) = ax;
        OW(BOMB, O_X) = ax;
        ax = M16(es, bx + 2) - 0x38;
        OW(CARRIER, O_Y) = ax;
        ax += 0x0C;
        OW(BOMB, O_Y) = ax;
        OW(BOMB, O_VX) = ax = OW(CARRIER, O_VX);
        OW(BOMB, O_VY) = 0;
    }
    di = sdi;
    ds = sds;
}

// @lift 2FB0:1B61 near overlay=DYNA
/* the flames: wait (their count), then flare up and die down again (the frames at 0B09h) */
void dyna_flames(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = FLAMES; si <= FLAMES_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 0x80;
        queue_sprite();
        if (C8(SCREEN_STATE) & 0x80) continue;
        if (OW(si, O_FRAME) == 0x284) {             /* low: waiting */
            if (--OB(si, O_COUNT) != 0) continue;
            OB(si, O_COUNT) = 0x14;
            OB(si, O_ANIM) = 0x0C;
        }
        OB(si, O_ANIM)--;
        bx = OB(si, O_ANIM) & 0xFE;
        OW(si, O_FRAME) = ax = C16(FLAME_FRAMES + bx);
        ah = 0xC0;
        dyna_collide();
    }
    di = sdi;
    ds = sds;
}

// @lift 2FB0:1BBE near overlay=DYNA
/* the cranes: run round their track (up at x 6E0h, right along y 1A0h, down elsewhere, and
   from y 180h back to x 110h), 8 a frame. Over the player (between x 130h and 460h) they open
   and drop a thing (the drip three slots on, if it is free) */
void dyna_cranes(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = CRANES; si <= CRANES_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 0x80;
        queue_sprite();
        if (C8(SCREEN_STATE) & 0x80) continue;
        if (OW(si, O_FRAME) != 0x218 && --OB(si, O_ANIM) == 0) OW(si, O_FRAME) = 0x218;
        ax = OW(si, O_X);
        bx = OW(si, O_Y);
        if (ax == 0x6E0) bx -= 8;
        else if (bx == 0x1A0) ax += 8;
        else bx += 8;
        OW(si, O_X) = ax;
        OW(si, O_Y) = bx;
        if (ax >= 0x130 && ax <= 0x460) {
            cx = ax;
            dx = bx;
            es = C16(OVL_PLAYER + 2); bx = C16(OVL_PLAYER);
            ax &= 0xFFF0;
            bx = (M16(es, bx) - 0x10) & 0xFFF0;
            if (ax == bx) {                         /* over the player */
                OB(si, O_ANIM) = 3;
                OW(si, O_FRAME) = 0x22A;
                di = si + 0x54;
                if (!(OB(di, O_FLAGS) & 0x80)) {
                    OB(di, O_FLAGS) |= 0x80;
                    OB(di, O_DAMAGE) = 2;
                    OW(di, O_FRAME) = 0x272;
                    OW(di, O_X) = cx + 0x0C;
                    OW(di, O_Y) = dx + 8;
                    OW(di, O_VY) = 0;
                }
            }
        }
        if (OW(si, O_Y) == 0x180) OW(si, O_X) = 0x110;
        ah = 0;
        dyna_collide();
    }
    di = sdi;
    ds = sds;
}

// @lift 2FB0:1C89 near overlay=DYNA
/* the pistons: at their top they wait (their count, then 0Ch), then go down 4 a frame to their
   bottom (0Eh) and back up */
void dyna_pistons(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = PISTONS; si <= PISTONS_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 0;
        queue_sprite();
        if (C8(SCREEN_STATE) & 0x80) continue;
        OW(si, O_FRAME) += 0x12;
        if (OW(si, O_FRAME) > 0x2F0) OW(si, O_FRAME) = 0x2CC;
        ax = OW(si, O_Y);
        if (ax == OW(si, 0x10)) {                   /* at the top */
            if (--OB(si, O_COUNT) != 0) goto hit;
            OB(si, O_COUNT) = 0x0C;
            OW(si, O_VY) = 4;
        }
        ax += OW(si, O_VY);
        OW(si, O_Y) = ax;
        if (ax >= OW(si, 0x0E)) OW(si, O_VY) = -OW(si, O_VY);
    hit:
        ah = 0xC0;
        dyna_collide();
    }
    di = sdi;
    ds = sds;
}

// @lift 2FB0:1CF5 near overlay=DYNA
/* the drips: grow on the ceiling (from their height, 10h), then fall and splash (a sound on
   screen), and after their time (12h) grow again. The cranes' drops only fall */
void dyna_drips(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = DRIPS; si <= DRIPS_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) {
            if ((OB(si, O_FLAGS) & 0x40) && --OB(si, O_COUNT) == 0) {
                OB(si, O_FLAGS) |= 0x80;
                OW(si, O_FRAME) = 0x23C;
                OB(si, O_ANIM) = 0;
                OW(si, O_Y) = ax = OW(si, 0x10);
                OW(si, O_VY) = 0;
            }
            continue;
        }
        di = OW(si, O_FRAME);
        al = 0;
        queue_sprite();
        if (C8(SCREEN_STATE) & 0x80) continue;
        uint16_t fl = cpu.flags | 0xF002;           /* pushf: bit 0 = on screen */
        if (OW(si, O_FRAME) == 0x272) {             /* falling */
            bx = 0;
            cx = 0;
            ah = 2;
            move_object_y();
            bx = fl;
            OW(si, O_Y) += cx;
            if (dl == 0) {
                ah = 0;
                dyna_collide();
                continue;
            }
            OB(si, O_FLAGS) &= 0x7F;                /* splash */
            OB(si, O_COUNT) = al = OB(si, O_TIMER);
            if (bl & 1) {
                ax = 0x0B;
                play_sound();
            }
            continue;
        }
        bx = fl;
        if (parity_even(++OB(si, O_ANIM))) OW(si, O_FRAME) += 0x12;   /* growing */
    }
    di = sdi;
    ds = sds;
}

/* a vent shot at ax, bx (di) */
static void vent_shot(uint16_t vx, uint16_t vy)
{
    OW(di, O_X) = ax;
    OW(di, O_Y) = bx;
    OW(di, O_VX) = vx;
    OW(di, O_VY) = vy;
    OW(di, O_FRAME) = 0x1F4;
    OB(di, O_DAMAGE) = 2;
    OB(di, O_FLAGS) |= 0x80;
}

/* vent si throws three shots (into the first lot of slots that is free): up, and up to either
   side; a sound if it is on screen (cl bit 0) */
static void vent_throws(void)
{
    di = VENT_SHOTS;
    al = OB(di, O_FLAGS) | OB(di + 0x1C, O_FLAGS) | OB(di + 0x38, O_FLAGS);
    if (al & 0x80) {
        di = VENT_SHOTS_B;
        al = OB(di, O_FLAGS) | OB(di + 0x1C, O_FLAGS) | OB(di + 0x38, O_FLAGS);
        if (al & 0x80) return;
    }
    ax = OW(si, O_X);
    bx = OW(si, O_Y) - 0x0E;
    vent_shot(0, 0xFFF1);
    ax -= 8;
    bx += 4;
    di += OBJ_SIZE;
    vent_shot(0xFFFE, 0xFFF2);
    ax += 0x10;
    di += OBJ_SIZE;
    vent_shot(2, 0xFFF2);
    if (cl & 1) {
        ax = 0x0A;
        play_sound();
    }
}

// @lift 2FB0:1D91 near overlay=DYNA
/* the vents: after their wait (14h) they grow, and full grown throw three shots and go for a
   while (60h). Then the shots: they fly and fall, and are gone where they land or off screen */
void dyna_vents(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = VENTS; si <= VENTS_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) {
            if (!(OB(si, O_FLAGS) & 0x40) || --OB(si, O_COUNT) != 0) continue;
            OB(si, O_FLAGS) |= 0x80;
            OW(si, O_FRAME) = 0x1AC;
        }
        di = OW(si, O_FRAME);
        al = 0;
        queue_sprite();
        if (C8(SCREEN_STATE) & 0x80) continue;
        cx = cpu.flags | 0xF002;                    /* pushf, pop cx: bit 0 = on screen */
        ax = OW(si, O_FRAME) + 0x12;
        if (ax > 0x1E2) {                           /* it has thrown: gone for a while */
            OB(si, O_FLAGS) &= 0x7F;
            OB(si, O_COUNT) = 0x60;
            continue;
        }
        OW(si, O_FRAME) = ax;
        if (ax == 0x1E2) vent_throws();
    }
    for (si = VENT_SHOTS; si <= VENT_SHOTS_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 0x82;
        queue_sprite();
        if (!get_cf()) { OB(si, O_FLAGS) &= 0x7F; continue; }
        if (C8(SCREEN_STATE) & 0x80) continue;
        OW(si, O_FRAME) = bx = parity_even(++OB(si, O_ANIM)) ? 0x206 : 0x1F4;
        OW(si, O_X) += ax = OW(si, O_VX);
        bx = 0;
        cx = 0;
        ah = 1;
        move_object_y();
        OW(si, O_Y) += cx;
        if (dl) { OB(si, O_FLAGS) &= 0x7F; continue; }
        ah = 0;
        dyna_collide();
    }
    di = sdi;
    ds = sds;
}

// @lift 2FB0:1EEA near overlay=DYNA
/* the rocks: fall and roll (the game's moves), back to the top (0Ch, 10h) past their height
   (0Eh), with a sound when they land on screen. Their "what it is" for the collision is the
   pushed flags' high byte (or the sound's ah) with C0h flipped, not C0h: the original's xor
   where a mov was meant */
void dyna_rocks(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = ROCKS; si <= ROCKS_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 0;
        queue_sprite();
        if (C8(SCREEN_STATE) & 0x80) continue;
        uint16_t fl = cpu.flags | 0xF002;           /* pushf */
        cx = 0;
        move_object_x();
        OW(si, O_X) += cx;
        bx = 0;
        cx = 0;
        ah = 2;
        move_object_y();
        ax = fl;
        if ((al & 1) && cx == 0 && (OB(si, O_FLAGS) & 0x10)) {     /* landed, on screen */
            OB(si, O_FLAGS) &= 0xEF;
            ax = 3;
            play_sound();
        }
        cx += OW(si, O_Y);
        if (cx >= OW(si, 0x0E)) {                   /* past the bottom: to the top */
            OB(si, O_FLAGS) |= 0x10;
            OW(si, O_VY) = 0;
            OW(si, O_X) = cx = OW(si, 0x0C);
            cx = OW(si, 0x10);
        }
        OW(si, O_Y) = cx;
        ah ^= 0xC0;
        dyna_collide();
    }
    di = sdi;
    ds = sds;
}

// @lift 2FB0:1F6F near overlay=DYNA
/* the jets: wait (their count), then fire (a sound) through their frames and wait 10h again.
   As with the rocks, "what it is" is ah with C0h flipped */
void dyna_jets(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = JETS; si <= JETS_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 0;
        queue_sprite();
        if (C8(SCREEN_STATE) & 0x80) continue;
        if (OW(si, O_FRAME) == 0x302) {
            if (--OB(si, O_COUNT) != 0) continue;
            OW(si, O_FRAME) = 0x314;
            ax = 0x0C;
            play_sound();
        }
        if (parity_even(++OB(si, O_ANIM))) {
            ax = OW(si, O_FRAME) + 0x12;
            if (ax > 0x338) {
                OB(si, O_COUNT) = 0x10;
                ax = 0x302;
            }
            OW(si, O_FRAME) = ax;
        }
        ah ^= 0xC0;
        dyna_collide();
    }
    di = sdi;
    ds = sds;
}

// @lift 2FB0:1FDB near overlay=DYNA
/* Dynaman: faces the player; his energy bar; on the ground he jumps at random every other frame
   (up 7-13, across 4-7 toward the player). Explosions do nothing, the buster takes two units a
   hit, Sonic one, Volt and Dyna six. Then his bomb: when he is low enough (y up to 480h) and it
   is not about it starts where he is and falls; landed, it is blown up by the game (door tile 1)
   and comes again after 24h frames. Volt and Dyna destroy it. Beaten: cf set, ax, bx = where
   he was */
void dyna_boss(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    si = BOSS;
    if (!(OB(si, O_FLAGS) & 0x80)) goto bomb;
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
    cl = 9;
    call_far(C16(OVL_DRAW_BAR + 2), C16(OVL_DRAW_BAR), 0);
    if (C8(SCREEN_STATE) & 0x80) goto bomb;
    if (!(OW(si, O_STATE) & 0x80)) {               /* on the ground */
        OW(si, O_FRAME) = 0x380;
        OW(si, O_VX) = 0;
        if (parity_even(++OB(si, O_ANIM))) {        /* a jump */
            OW(si, O_FRAME) = 0x392;
            OW(si, O_STATE) = 0x80;
            dyna_rand();
            ax = -(((rol16(ax, 2) & 3) << 1) + 7);
            OW(si, O_VY) = ax;
            dyna_rand();
            ax = (rol16(ax, 2) & 3) + 4;
            if (OB(si, O_FACE) & 0x80) ax = -ax;
            OW(si, O_VX) = ax;
        }
    }
    cx = OW(si, O_VX);
    move_object_x();
    OW(si, O_X) += cx;
    bx = 0;
    cx = 0;
    ah = 1;
    move_object_y();
    OW(si, O_Y) += cx;
    ah = 0xC0;
    dyna_collide();
    if (cl == 0 || (cl & 0x80)) goto bomb;
    ch = 0;
    al = 2;
    if (!(--ah & 0x80)) {
        al = 1;
        if (!(--ah & 0x80)) al = 6;
    }
    for (;;) {
        int8_t e = (int8_t)OB(si, O_ENERGY);
        OB(si, O_ENERGY) -= al;
        if (e <= (int8_t)al) goto beaten;
        if (--cx == 0) break;
    }
bomb:
    if (!(OB(BOSS, O_FLAGS) & 0x80)) { flags_zc(1, 0); goto done; }
    si = BOSS_BOMB;
    if (!(OB(si, O_FLAGS) & 0x80)) {
        if (OB(si, O_ANIM) != 0) { OB(si, O_ANIM)--; flags_zc(OB(si, O_ANIM) == 0, 0); goto done; }
        if (OW(BOSS, O_Y) > 0x480) { flags_zc(0, 0); goto done; }
        OB(si, O_FLAGS) |= 0x80;
        OW(si, O_X) = ax = OW(BOSS, O_X);
        OW(si, O_Y) = bx = OW(BOSS, O_Y);
        OW(si, O_VY) = 0;
        flags_zc(0, 0);
        goto done;
    }
    di = OW(si, O_FRAME);
    al = 0x82;
    queue_sprite();
    if (C8(SCREEN_STATE) & 0x80) { flags_zc(0, 0); goto done; }
    bx = 0;
    cx = 0;
    ah = 2;
    move_object_y();
    OW(si, O_Y) += cx;
    if (dl & 4) BOMB_LANDED = 1;                    /* landed: the game blows it up */
    else {
        ah = 0xC0;
        dyna_collide();
        if (cl == 0) { flags_zc(1, 0); goto done; }
        if (cl & 0x80) { flags_zc(0, 0); goto done; }
        ah -= 2;
        if (ah & 0x80) { flags_zc(0, 0); goto done; }   /* the buster, Sonic: nothing */
    }
    OB(si, O_FLAGS) &= 0x7F;
    OB(si, O_ANIM) = 0x24;
    flags_zc(OB(si, O_FLAGS) == 0, 0);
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

// @lift 2FB0:213F near overlay=DYNA
/* the items */
void dyna_update_items(void)
{
    ovl_update_items(ITEMS, ITEMS_DROPPED, ITEMS_LAST, SCREEN_STATE);
}

// @lift 2FB0:21DB far overlay=DYNA
/* the enemies' frame: al = the screen state, bx, cx = the camera's tile. Returns cf set when
   the boss is beaten, ax, bx = where */
void dyna_enemies(void)
{
    C8(SCREEN_STATE) = al;
    CAM_TILE_X = bx;
    CAM_TILE_Y = cx;
    dyna_rand();
    dyna_flash_tiles();
    dyna_walkers();
    dyna_carrier();
    dyna_flames();
    dyna_cranes();
    dyna_pistons();
    dyna_drips();
    dyna_vents();
    dyna_rocks();
    dyna_jets();
    dyna_update_items();
    dyna_boss();
}

/* run one of the overlay's own far events, through the far pointer it keeps for that */
static void call_self(uint16_t event, void (*fn)(void))
{
    C16(SELF_CALL + 2) = OVL_SEG;
    C16(SELF_CALL) = event;
    fn();
}

// @lift 2FB0:2211 near overlay=DYNA
/* after a death at the start: the first event again, the start is column 1, row 7 */
void dyna_restart_start(void)
{
    call_self(A_FIRST, dyna_first_event);
    ax = 1;
    bx = 7;
}

// @lift 2FB0:2229 near overlay=DYNA
/* after a death past the tiles that come and go: the rocks again, the start is column ADh,
   row 13h */
void dyna_restart_rocks(void)
{
    call_self(A_ROCKS, dyna_rocks_event);
    ax = 0xAD;
    bx = 0x13;
}

// @lift 2FB0:2241 near overlay=DYNA
/* after a death in the lower part: its hazards again, the start is column 1, row 44h */
void dyna_restart_hazards(void)
{
    call_self(A_HAZARDS, dyna_hazards_event);
    ax = 1;
    bx = 0x44;
}

// @lift 2FB0:2259 near overlay=DYNA
/* after a death past the gate: the start is column 98h, row 44h */
void dyna_restart_gate(void)
{
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_GATE_NOTHING;
    ax = 0x98;
    bx = 0x44;
}

// @lift 2FB0:226C far overlay=DYNA
/* where the player starts (ax = column, bx = row). al != 0: the stage starts afresh */
void dyna_start_position(void)
{
    if (al == 0) {
        ovl_call(C16(RESTART));
        return;
    }
    for (uint16_t o = ITEMS; o <= ITEMS_LAST; o += OBJ_SIZE) OB(o, O_PHYS) |= 4;
    for (uint16_t o = BOMB; o <= PIECES_LAST; o += OBJ_SIZE) OB(o, O_PHYS) |= 4;
    for (uint16_t o = ROCKS; o <= ROCKS_LAST; o += OBJ_SIZE) OB(o, O_PHYS) |= 5;
    for (uint16_t o = VENT_SHOTS; o <= VENT_SHOTS_LAST; o += OBJ_SIZE) OB(o, O_PHYS) |= 4;
    for (uint16_t o = DRIPS; o <= DRIPS_LAST; o += OBJ_SIZE) OB(o, O_PHYS) |= 4;
    OB(BOSS_BOMB, O_PHYS) |= 4;
    OB(BOSS, O_PHYS) |= 4;
    FLASH_AT = 0;
    dyna_restart_start();
}
