/* overlay_wily.c - Mega Man (MM1): WILEY.BIN, Dr. Wily's stage. It brings back enemies from the
 * other stages (hoppers, swingers, droppers, the carrier, vents) with a sniper and a turret of its
 * own, and the three bosses again behind gates: each, beaten, bursts and opens the way on (an
 * exit gate the player is walked through). Last comes Wily's machine, which walks to and fro
 * firing three shots; it takes two beatings (a stronger second body), then bursts into pieces and
 * the stage is over. Source: decomp/mm1/overlays/WILEY.ASM. */
#include "overlay.h"

/* objects (1Ch bytes) */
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
#define DOOR_TILES      0x0A88
#define DOOR_EVENTS     0x0AC4
/* variables */
#define SEED            0x0B00
#define NEXT_DROP       0x0B02
#define EVENT_END       0x0B04          /* routine that ends the event running now */
#define RESTART         0x0B06          /* routine that sets things up again after a death */
#define WILY_DONE       C8(0x0B08)      /* set when the machine's pieces have flown: the end */
#define WILY_PHASE      C8(0x0B09)      /* how often the machine has been beaten (0-2) */
#define BURST_TIME      C16(0x0B0A)     /* the machine bursting: counts down from 30h */
#define BURST_FRAME     C16(0x0B0C)     /* the pieces' frame, 2 to 0 round */
#define PIECE_X         0x0B0E          /* eight pieces: x, y, and (fixed) their speeds */
#define PIECE_Y         0x0B1E
#define PIECE_VX        0x0B2E
#define PIECE_VY        0x0B3E
#define PENDING         C16(0x0B4E)     /* door tile that runs next with none touched (1-4) */
#define EVENT_STEP      C8(0x0B50)
#define SCREEN_STATE    0x0B51
#define GATE_COL        C16(0x0B52)
#define GATE_ROW        C16(0x0B54)
#define HOPPER_MOVE     0x0B56          /* a hopper's move this frame: across, up */
#define CAM_TILE_X      C16(0x0B5A)
#define CAM_TILE_Y      C16(0x0B5C)

enum { A_NO_TRANSITION = 0x0BAD, A_NOTHING = 0x0BB0, A_END_FIRST = 0x0E4F, A_END_SONIC = 0x10C1,
       A_END_MIDDLE = 0x12EA, A_END_VOLT = 0x15A7, A_END_CARRIER = 0x1758, A_END_DYNA = 0x19CB,
       A_END_GUNS = 0x1BF5, A_END_WILY = 0x1E19, A_RESTART_START = 0x3121, A_RESTART_WILY = 0x3134 };

static const OvlDrops drops = { SEED, NEXT_DROP, ITEMS, ITEMS_DROPPED, SCREEN_STATE };

// @lift 2FB0:0B62 near overlay=WILEY
/* next random number in ax. dx kept */
void wily_rand(void)
{
    ovl_rand(SEED);
}

// @lift 2FB0:0B74 far overlay=WILEY
/* can weapon ax break a block? There are none here */
void wily_can_break(void)
{
    set_cf(0);
}

// @lift 2FB0:0B76 far overlay=WILEY
/* the player touches door tile dx: its event. With none, the pending tile (a beaten boss's way
   on, or Dynaman's bomb landed) */
void wily_touch(void)
{
    if (dx == 0) dx = PENDING;
    ovl_touch(DOOR_TILES, DOOR_EVENTS, A_NO_TRANSITION, 0x0B50);
}

// @lift 2FB0:0BAD far overlay=WILEY
/* the screen transition when there is none (the scroll entry itself) */
void wily_no_transition(void)
{
    ovl_no_transition();
}

// @lift 2FB0:0BB0 near overlay=WILEY
/* the end of an event that needs no tidying up */
void wily_nothing(void)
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

/* the three shots are ready to be fired (their frame and damage) */
static void arm_shots(void)
{
    for (uint16_t o = SHOTS; o <= SHOTS_LAST; o += OBJ_SIZE) {
        OW(o, O_FRAME) = 0x3DA;
        OB(o, O_DAMAGE) = 2;
    }
}

/* the sniper with energy at x, y, facing face; and its shots */
static void arm_sniper(uint8_t energy, uint8_t face, uint16_t x, uint16_t y)
{
    OB(SNIPER, O_FLAGS) |= 0x80;
    OB(SNIPER, O_ENERGY) = energy;
    OB(SNIPER, O_DAMAGE) = 4;
    OB(SNIPER, O_FACE) = face;
    OW(SNIPER, O_X) = x;
    OW(SNIPER, O_Y) = y;
    arm_shots();
}

/* the turret at x, y; and its shots */
static void arm_turret(uint16_t x, uint16_t y)
{
    OB(TURRET, O_FLAGS) |= 0x80;
    OB(TURRET, O_ENERGY) = 4;
    OB(TURRET, O_DAMAGE) = 4;
    OB(TURRET, O_FACE) = 0;
    OW(TURRET, O_X) = x;
    OW(TURRET, O_Y) = y;
    arm_shots();
}

/* the shots go */
static void end_shots(void)
{
    for (uint16_t o = SHOTS; o <= SHOTS_LAST; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0x7F;
    flags_zc(OB(SHOTS_LAST, O_FLAGS) == 0, 0);
}

/* the first step of a gate's event: where its tiles go; the gate's sound */
static void gate_starts(uint16_t col, uint16_t row)
{
    GATE_ROW = row;
    GATE_COL = col;
    EVENT_STEP++;
    ovl_sound_8();
}

/* after a boss's gate the player is walked right to the next tile boundary while the camera's
   x (cx) is short of right_of, then up while its y (dx) is past below; then al = 1 */
static void walk_right_then_up(uint16_t right_of, uint16_t below)
{
    if (cx < right_of) {
        ax = 0x80;
        bx = ((cx & 7) ^ 7) + 1;
        cx = 0;
        flags_zc(0, 0);
        return;
    }
    ax = 1;
    flags_cmp(dx, below);
    if (dx <= below) return;
    ax = 0x80;
    cx = -(((dx & 7) ^ 7) + 1);
    bx = 0;
    flags_zc(0, 1);
}

/* a tile boundary back: 1-8 pixels */
static uint16_t back_to_boundary(uint16_t v)
{
    return (v & 7) ? v & 7 : 8;
}

/* a beaten boss's exit gate (door tiles 1-3): it opens (tile, tile + 1) at col, row and the
   player is walked until he is A0h right of the camera's x (cx), then down while its y (dx) is
   short of bottom. Then the map tiles at the two offsets become shut, and the pending tile is done */
static void exit_gate(uint16_t col, uint16_t row, uint8_t tile, uint16_t bottom,
                      uint16_t map_a, uint16_t map_b, uint8_t shut, void (*first)(void))
{
    const Gate g = { 0x0B50, 0x0B52, 0x0B54, tile, tile + 1, tile + 1, tile, tile - 1, 8 };
    uint16_t ses = es;
    if (EVENT_STEP == 0) {
        GATE_ROW = row;
        GATE_COL = col;
        if (first) first();
        EVENT_STEP++;
        ovl_sound_8();
    } else if (EVENT_STEP < 4) {
        ovl_gate_steps(&g);
    } else {
        es = C16(OVL_PLAYER + 2);
        bx = C16(OVL_PLAYER);
        ax = M16(es, bx) - cx;
        if (ax > 0xA0) {
            bx = ((ax & 7) ^ 7) + 1;
            cx = 0;
            ax = 0x80;
            flags_zc(0, 0);
        } else if (ax < 0xA0) {
            bx = -back_to_boundary(ax);
            cx = 0;
            ax = 0x80;
            flags_zc(0, 1);
        } else if (dx < bottom) {
            ax = 0x80;
            cx = ((dx & 7) ^ 7) + 1;
            bx = 0;
            flags_zc(0, 0);
        } else {
            es = C16(OVL_MAP + 2);
            bx = C16(OVL_MAP);
            al = shut;
            MAP8(map_a) = al;
            MAP8(map_b) = al;
            ax = 0;
            PENDING = 0;
            flags_zc(1, 0);
        }
    }
    es = ses;
}

/* the end of an exit gate's event: boss (flag 80h off) and the map tiles at the two offsets
   become open (al left at it) */
static void exit_gate_ends(uint16_t boss, uint16_t map_a, uint16_t map_b, uint8_t open)
{
    OB(boss, O_FLAGS) &= 0x7F;
    int z = OB(boss, O_FLAGS) == 0;
    al = open;
    MAP8(map_a) = al;
    MAP8(map_b) = al;
    flags_zc(z, 0);
}

static const Gate gate_first = { 0x0B50, 0x0B52, 0x0B54, 8, 9, 9, 8, 7, 8 };

// @lift 2FB0:0BB1 far overlay=WILEY
/* event: the gate at the start */
void wily_first_gate(void)
{
    if (EVENT_STEP == 0) {
        ovl_call(C16(EVENT_END));
        C16(EVENT_END) = A_END_FIRST;
        C16(RESTART) = A_RESTART_START;
        gate_starts(0x0E, 7);
        return;
    }
    ovl_gate_steps(&gate_first);
}

/* hopper o at x (if it is not about already) */
static void arm_hopper(uint16_t o, uint16_t x)
{
    if (!(OB(o, O_FLAGS) & 0x80)) {
        OB(o, O_FLAGS) |= 0x80;
        OB(o, O_ANIM) = 5;
        OB(o, O_ENERGY) = 1;
        OB(o, O_DAMAGE) = 4;
        OB(o, O_FACE) = 0xFF;
        OW(o, O_FRAME) = 0x11C;
        OW(o, O_X) = x;
        OW(o, O_Y) = 0x7C;
        OW(o, 0x0C) = 0xF0;                         /* how far left it goes */
        OW(o, 0x0A) = 0x840;                        /* how far right */
        OW(o, O_STATE) = 0;
        OW(o, O_VY) = 0;
    }
    event_done();
}

// @lift 2FB0:0C89 far overlay=WILEY
/* event: the first hopper */
void wily_hopper_a(void)
{
    arm_hopper(HOPPERS, 0x220);
}

// @lift 2FB0:0CE3 far overlay=WILEY
/* event: the second hopper */
void wily_hopper_b(void)
{
    arm_hopper(HOPPERS + OBJ_SIZE, 0x3C0);
}

// @lift 2FB0:0D3D far overlay=WILEY
/* event: the third hopper */
void wily_hopper_c(void)
{
    arm_hopper(HOPPERS + 2 * OBJ_SIZE, 0x560);
}

// @lift 2FB0:0D97 far overlay=WILEY
/* event: the fourth hopper */
void wily_hopper_d(void)
{
    arm_hopper(HOPPERS_LAST, 0x6E0);
}

// @lift 2FB0:0DF1 far overlay=WILEY
/* event: the sniper on the first ledge (if it is not about already) */
void wily_sniper_first(void)
{
    if (!(OB(SNIPER, O_FLAGS) & 0x80)) {
        arm_sniper(1, 0xFF, 0x890, 0x7A);
        OB(SNIPER, O_ANIM) = 4;
    }
    event_done();
}

// @lift 2FB0:0E4F near overlay=WILEY
/* the end of the first part: the hoppers, the sniper and its shots go */
void wily_end_first(void)
{
    for (uint16_t o = HOPPERS; o <= HOPPERS_LAST; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0x7F;
    OB(SNIPER, O_FLAGS) &= 0x7F;
    end_shots();
}

static const Gate gate_sonic = { 0x0B50, 0x0B52, 0x0B54, 5, 6, 6, 5, 4, 8 };

// @lift 2FB0:0E80 far overlay=WILEY
/* event: Sonicman's gate. He comes in again (with two items); after the gate the player is
   walked right, then up */
void wily_sonic_gate(void)
{
    if (EVENT_STEP == 0) {
        ovl_call(C16(EVENT_END));
        C16(EVENT_END) = A_END_SONIC;
        OB(SONICMAN, O_FLAGS) |= 0x80;
        OB(SONICMAN, O_ENERGY) = 0x20;
        OB(SONICMAN, O_DAMAGE) = 6;
        OW(SONICMAN, O_FRAME) = 0x188;
        OB(SONICMAN, O_FACE) = 0xFF;
        OW(SONICMAN, O_X) = 0xA80;
        OW(SONICMAN, O_Y) = 0x108;
        OW(SONICMAN, O_VY) = 0xFFFE;
        OB(WAVES, O_FLAGS) &= 0x7F;
        OB(WAVES, O_ANIM) = 0x40;
        place_item(4, IT_KIND3, 0xB60, 0x70);
        place_item(5, IT_KIND5, 0xB80, 0x70);
        gate_starts(0x96, 0x11);
        return;
    }
    if (ovl_gate_steps(&gate_sonic)) return;
    walk_right_then_up(0x960, 0x70);
}

// @lift 2FB0:0FFA far overlay=WILEY
/* door tile 1, Sonicman beaten: his exit gate */
void wily_sonic_exit(void)
{
    exit_gate(0xA9, 0x11, 5, 0xA0, 0xD29, 0xDF1, 6, 0);
}

// @lift 2FB0:10C1 near overlay=WILEY
/* the end of Sonicman's part: he goes, his exit is open */
void wily_end_sonic(void)
{
    exit_gate_ends(SONICMAN, 0xD29, 0xDF1, 4);
}

// @lift 2FB0:10DB far overlay=WILEY
/* event: three swingers */
void wily_swingers_event(void)
{
    static const uint16_t at[3][6] = {   /* x, y, vx, vy, +0Ch, +10h */
        { 0x9C0, 0x1C0, 6, 6, 0xFFFE, 2 },
        { 0x9AC, 0x1E0, 0, 0xFFF8, 2, 0xFFFE },
        { 0x9B6, 0x1DE, 8, 2, 2, 0xFFFE },
    };
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_END_MIDDLE;
    for (int k = 0; k < 3; k++) {
        uint16_t o = SWINGERS + k * OBJ_SIZE;
        OB(o, O_FLAGS) |= 0xC0;
        OB(o, O_ENERGY) = 1;
        OB(o, O_DAMAGE) = 1;
        OW(o, O_FRAME) = 0x1BE;
        OW(o, O_X) = at[k][0];
        OW(o, O_Y) = at[k][1];
        OW(o, O_VX) = at[k][2];
        OW(o, O_VY) = at[k][3];
        OW(o, 0x0C) = at[k][4];
        OW(o, 0x10) = at[k][5];
        OW(o, 0x0A) = 0xFE20;
    }
    event_done();
}

// @lift 2FB0:11C8 far overlay=WILEY
/* event: the sniper on the way down */
void wily_sniper_down(void)
{
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_END_MIDDLE;
    arm_sniper(1, 0, 0x720, 0x1FA);
    OB(SNIPER, O_ANIM) = 4;
    event_done();
}

/* dropper o at x (if it is not about already) */
static void arm_dropper(uint16_t o, uint16_t x)
{
    if (!(OB(o, O_FLAGS) & 0x80)) {
        OB(o, O_FLAGS) |= 0x80;
        OB(o, O_ENERGY) = 1;
        OB(o, O_DAMAGE) = 2;
        OW(o, O_FRAME) = 0x1E2;
        OW(o, O_X) = x;
        OW(o, O_Y) = 0x198;
        OW(o, O_VX) = 4;
        OW(o, 0x0E) = 0x1F8;                        /* its floor */
    }
    event_done();
}

// @lift 2FB0:122A far overlay=WILEY
/* event: the first dropper */
void wily_dropper_a(void)
{
    arm_dropper(DROPPERS, 0x360);
}

// @lift 2FB0:126A far overlay=WILEY
/* event: the second dropper */
void wily_dropper_b(void)
{
    arm_dropper(DROPPERS + OBJ_SIZE, 0x460);
}

// @lift 2FB0:12AA far overlay=WILEY
/* event: the third dropper */
void wily_dropper_c(void)
{
    arm_dropper(DROPPERS_LAST, 0x540);
}

// @lift 2FB0:12EA near overlay=WILEY
/* the end of the middle part: the swingers stop coming back, the droppers, the sniper and the
   shots go */
void wily_end_middle(void)
{
    for (uint16_t o = SWINGERS; o <= SWINGERS_LAST; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0xBF;
    for (uint16_t o = DROPPERS; o <= DROPPERS_LAST; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0x7F;
    OB(SNIPER, O_FLAGS) &= 0x7F;
    end_shots();
}

static const Gate gate_volt = { 0x0B50, 0x0B52, 0x0B54, 2, 3, 3, 2, 1, 0xFFF8 };

// @lift 2FB0:1327 far overlay=WILEY
/* event: Voltman's gate (the player goes through it leftwards). The swingers go; Voltman comes
   in again without his shield (with two items); after the gate the player is walked left to the
   next tile boundary while the camera's x is past 140h, then up while its y is past 150h */
void wily_volt_gate(void)
{
    if (EVENT_STEP == 0) {
        ovl_call(C16(EVENT_END));
        C16(EVENT_END) = A_END_VOLT;
        for (uint16_t o = SWINGERS; o <= SWINGERS_LAST; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0x3F;
        OB(VOLTMAN, O_FLAGS) |= 0x80;
        OB(VOLTMAN, O_ENERGY) = 0x20;
        OB(VOLTMAN, O_DAMAGE) = 6;
        OW(VOLTMAN, O_FRAME) = 0x218;
        OB(VOLTMAN, O_FACE) = 0;
        OW(VOLTMAN, O_STATE) = 0;
        OB(VOLTMAN, O_COUNT) = 0;
        OW(VOLTMAN, O_X) = 0x180;
        OW(VOLTMAN, O_Y) = 0x1EA;
        for (uint16_t o = SHIELD; o < SHIELD + 4 * OBJ_SIZE; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0x7F;
        place_item(4, IT_KIND3, 0xE0, 0x1F0);
        place_item(5, IT_KIND5, 0x100, 0x1F0);
        gate_starts(0x27, 0x1F);
        return;
    }
    if (ovl_gate_steps(&gate_volt)) return;
    if (cx > 0x140) {
        ax = 0x80;
        bx = -back_to_boundary(cx);
        cx = 0;
        flags_zc(0, 1);
        return;
    }
    ax = 1;
    flags_cmp(dx, 0x150);
    if (dx <= 0x150) return;
    ax = 0x80;
    cx = -back_to_boundary(dx);
    bx = 0;
    flags_zc(0, 1);
}

/* Voltman's exit gate opening: his shield's bolts go */
static void volt_exit_first(void)
{
    for (uint16_t o = SHIELD; o < SHIELD + 4 * OBJ_SIZE; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0x7F;
}

// @lift 2FB0:14C8 far overlay=WILEY
/* door tile 2, Voltman beaten: his exit gate */
void wily_volt_exit(void)
{
    exit_gate(0x14, 0x1F, 2, 0x180, 0x1784, 0x184C, 3, volt_exit_first);
}

// @lift 2FB0:15A7 near overlay=WILEY
/* the end of Voltman's part: he goes, his exit is open */
void wily_end_volt(void)
{
    exit_gate_ends(VOLTMAN, 0x1784, 0x184C, 1);
}

// @lift 2FB0:15C1 far overlay=WILEY
/* event: the carrier with its bomb, flying left */
void wily_carrier_event(void)
{
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_END_CARRIER;
    OB(CARRIER, O_FLAGS) |= 0xC0;
    OB(CARRIER, O_ENERGY) = 2;
    OB(CARRIER, O_DAMAGE) = 2;
    OB(CARRIER, O_FACE) = 0xFF;
    OW(CARRIER, O_FRAME) = 0x2BA;
    OW(CARRIER, O_X) = 0x280;
    OW(CARRIER, O_Y) = 0x260;
    OW(CARRIER, O_VX) = 0xFFF8;
    OW(CARRIER, 0x0C) = 0x1E0;                      /* it comes again this far across */
    OB(CARRIER_BOMB, O_FLAGS) |= 0x80;
    OB(CARRIER_BOMB, O_DAMAGE) = 4;
    OW(CARRIER_BOMB, O_FRAME) = 0x2DE;
    OW(CARRIER_BOMB, O_X) = 0x280;
    OW(CARRIER_BOMB, O_Y) = 0x26C;
    OW(CARRIER_BOMB, O_VX) = 0xFFF8;
    OW(CARRIER_BOMB, O_VY) = 0;
    event_done();
}

// @lift 2FB0:163A far overlay=WILEY
/* event: the sniper below the carrier */
void wily_sniper_low(void)
{
    ovl_call(C16(EVENT_END));
    arm_sniper(1, 0xFF, 0x540, 0x2DA);
    OB(SNIPER, O_ANIM) = 4;
    event_done();
}

// @lift 2FB0:1695 far overlay=WILEY
/* event: the sniper further on, and four vents, each first after its wait */
void wily_vents_event(void)
{
    static const uint16_t vents[4][2] = { { 0x760, 1 }, { 0x7C0, 0x20 }, { 0x820, 0x10 }, { 0x880, 0x30 } };
    ovl_call(C16(EVENT_END));
    arm_sniper(1, 0xFF, 0x6C0, 0x2DA);
    OB(SNIPER, O_ANIM) = 4;
    for (int k = 0; k < 4; k++) {
        uint16_t o = VENTS + k * OBJ_SIZE;
        OB(o, O_FLAGS) |= 0x40;
        OW(o, O_X) = vents[k][0];
        OW(o, O_Y) = 0x2F0;
        OB(o, O_COUNT) = (uint8_t)vents[k][1];
    }
    event_done();
}

// @lift 2FB0:1758 near overlay=WILEY
/* the end of that part: the carrier stops coming again, the vents, the sniper and the shots go */
void wily_end_carrier(void)
{
    OB(CARRIER, O_FLAGS) &= 0xBF;
    for (uint16_t o = VENTS; o <= VENTS_LAST; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0x3F;
    OB(SNIPER, O_FLAGS) &= 0x7F;
    end_shots();
}

static const Gate gate_dyna = { 0x0B50, 0x0B52, 0x0B54, 0x0B, 0x0C, 0x0C, 0x0B, 0x0A, 8 };

// @lift 2FB0:178F far overlay=WILEY
/* event: Dynaman's gate. He comes in again (with two items); after the gate the player is
   walked right, then up */
void wily_dyna_gate(void)
{
    if (EVENT_STEP == 0) {
        ovl_call(C16(EVENT_END));
        C16(EVENT_END) = A_END_DYNA;
        OB(DYNAMAN, O_FLAGS) |= 0x80;
        OB(DYNAMAN, O_ENERGY) = 0x20;
        OB(DYNAMAN, O_DAMAGE) = 4;
        OW(DYNAMAN, O_FRAME) = 0x3B6;
        OB(DYNAMAN, O_FACE) = 0xFF;
        OW(DYNAMAN, O_X) = 0xAE0;
        OW(DYNAMAN, O_Y) = 0x2EC;
        OB(DYNA_BOMB, O_DAMAGE) = 4;
        OW(DYNA_BOMB, O_FRAME) = 0x3A4;
        place_item(4, IT_KIND3, 0xB80, 0x300);
        place_item(5, IT_KIND5, 0xBA4, 0x300);
        gate_starts(0x9D, 0x2F);
        return;
    }
    if (ovl_gate_steps(&gate_dyna)) return;
    walk_right_then_up(0x9D0, 0x250);
}

// @lift 2FB0:1904 far overlay=WILEY
/* door tile 3, Dynaman beaten: his exit gate */
void wily_dyna_exit(void)
{
    exit_gate(0xB0, 0x2F, 0x0B, 0x280, 0x24A0, 0x2568, 0x0C, 0);
}

// @lift 2FB0:19CB near overlay=WILEY
/* the end of Dynaman's part: he goes, his exit is open */
void wily_end_dyna(void)
{
    exit_gate_ends(DYNAMAN, 0x24A0, 0x2568, 0x0A);
}

// @lift 2FB0:19E5 far overlay=WILEY
/* door tile 4: Dynaman's bomb has landed. Returns al = 20h and cx:dx = the bomb, which the game
   blows up (flags as the touch's search left them: found) */
void wily_bomb_landed(void)
{
    PENDING = 0;
    cx = OVL_SEG;
    dx = DYNA_BOMB;
    ax = 0x20;
    flags_zc(1, 0);
}

// @lift 2FB0:19F5 far overlay=WILEY
/* event: the turret, and six items */
void wily_turret_event(void)
{
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_END_GUNS;
    arm_turret(0xA80, 0x3B0);
    place_item(4, IT_KIND3, 0x3F0, 0x350);
    place_item(5, IT_KIND5, 0x3E0, 0x380);
    place_item(6, IT_KIND3, 0x430, 0x370);
    place_item(7, IT_KIND5, 0x490, 0x350);
    place_item(8, IT_KIND3, 0x490, 0x380);
    place_item(9, IT_KIND5, 0x4B0, 0x380);
    event_done();
}

// @lift 2FB0:1AF3 far overlay=WILEY
/* event: the turret goes, the sniper comes (the first place) */
void wily_guns_a(void)
{
    OB(TURRET, O_FLAGS) &= 0x7F;
    arm_sniper(4, 0, 0x920, 0x3BA);
    event_done();
}

// @lift 2FB0:1B49 far overlay=WILEY
/* event: the sniper goes, the turret comes again */
void wily_guns_b(void)
{
    OB(SNIPER, O_FLAGS) &= 0x7F;
    arm_turret(0x790, 0x3B0);
    event_done();
}

// @lift 2FB0:1B9F far overlay=WILEY
/* event: the turret goes, the sniper comes (the second place) */
void wily_guns_c(void)
{
    OB(TURRET, O_FLAGS) &= 0x7F;
    arm_sniper(4, 0, 0x5B0, 0x3BA);
    event_done();
}

// @lift 2FB0:1BF5 near overlay=WILEY
/* the end of that part: the sniper, the turret and the shots go */
void wily_end_guns(void)
{
    OB(SNIPER, O_FLAGS) &= 0x7F;
    OB(TURRET, O_FLAGS) &= 0x7F;
    end_shots();
}

static const Gate gate_wily = { 0x0B50, 0x0B52, 0x0B54, 0x0E, 0x0F, 0x0F, 0x0E, 0x0D, 0xFFF8 };

// @lift 2FB0:1C14 far overlay=WILEY
/* event: the gate before Wily's room (the player goes through leftwards) */
void wily_last_gate(void)
{
    if (EVENT_STEP == 0) {
        ovl_call(C16(EVENT_END));
        C16(EVENT_END) = A_END_WILY;
        C16(RESTART) = A_RESTART_WILY;
        gate_starts(0x4E, 0x3B);
        return;
    }
    if (!ovl_gate_steps(&gate_wily)) flags_zc(1, 0);
}

// @lift 2FB0:1CEE far overlay=WILEY
/* event: the gate into Wily's room. His machine comes in (and its shots) */
void wily_machine_gate(void)
{
    if (EVENT_STEP == 0) {
        OB(MACHINE, O_FLAGS) |= 0x80;
        OB(MACHINE, O_ENERGY) = 0x20;
        OB(MACHINE, O_DAMAGE) = 8;
        OB(MACHINE, O_FACE) = 0;
        OW(MACHINE, O_FRAME) = 0x434;
        OW(MACHINE, O_X) = 0x220;
        OW(MACHINE, O_Y) = 0x3B4;
        OW(MACHINE, 0x0C) = 0x140;
        arm_shots();
        WILY_PHASE = 0;
        gate_starts(0x32, 0x3B);
        return;
    }
    if (!ovl_gate_steps(&gate_wily)) flags_zc(1, 0);
}

// @lift 2FB0:1E19 near overlay=WILEY
/* the end of Wily's part: the machine and the shots go */
void wily_end_wily(void)
{
    OB(MACHINE, O_FLAGS) &= 0x7F;
    end_shots();
}

// @lift 2FB0:1E32 near overlay=WILEY
/* enemy si is gone: maybe it leaves an item */
void wily_drop_item(void)
{
    ovl_drop_item(SEED, NEXT_DROP, ITEMS, ITEMS_DROPPED);
}

// @lift 2FB0:1E92 near overlay=WILEY
/* object si against the player and his shots (ah = what it is) */
void wily_collide(void)
{
    ovl_collide();
}

/* ---- the enemies ---- */

// @lift 2FB0:1EB8 near overlay=WILEY
/* the hoppers */
void wily_hoppers(void)
{
    ovl_hoppers(&drops, HOPPERS, HOPPERS_LAST, HOPPER_MOVE, 0x11C, 0x12E);
}

static const OvlSonicman sonicman = { SONICMAN, WAVES, 0x1AC, 0x188, 0x19A, 0xC8, 0x108, 0xD4, 0, 0x0B4E, 1 };

// @lift 2FB0:1FB2 near overlay=WILEY
/* Sonicman again; beaten, door tile 1 (his exit) */
void wily_sonicman(void)
{
    ovl_sonicman(&drops, &sonicman);
}

// @lift 2FB0:21F4 near overlay=WILEY
/* the swingers */
void wily_swingers(void)
{
    ovl_swingers(&drops, SWINGERS, SWINGERS_LAST, 0x1BE);
}

// @lift 2FB0:22BF near overlay=WILEY
/* the droppers */
void wily_droppers(void)
{
    ovl_droppers(&drops, DROPPERS, DROPPERS_LAST, 0x1F4);
}

static const OvlVoltman voltman = { VOLTMAN, SHIELD, 0x218, 0x24E, 0x0B4E, 2 };

// @lift 2FB0:235B near overlay=WILEY
/* Voltman again; beaten, door tile 2 (his exit) */
void wily_voltman(void)
{
    ovl_voltman(&drops, &voltman);
}

static const OvlCarrier carrier = { CARRIER, CARRIER_BOMB, 0x2BA, 0x2DE };

// @lift 2FB0:2671 near overlay=WILEY
/* the carrier and its bomb */
void wily_carrier(void)
{
    ovl_carrier(&drops, &carrier);
}

static const OvlVents vents = { VENTS, VENTS_LAST, VENT_SHOTS, 0x338, 0x40, 0x380 };

// @lift 2FB0:28C1 near overlay=WILEY
/* the vents and their shots */
void wily_vents(void)
{
    ovl_vents(&drops, &vents);
}

static const OvlDynaman dynaman = { DYNAMAN, DYNA_BOMB, 0x3B6, 0x0B4E, 4, 3 };

// @lift 2FB0:2A1A near overlay=WILEY
/* Dynaman again; his bomb landed is door tile 4; beaten, door tile 3 (his exit) */
void wily_dynaman(void)
{
    ovl_dynaman(&drops, &dynaman);
}

static void enter(uint16_t *sds, uint16_t *sdi)
{
    *sds = ds;
    *sdi = di;
    ax = OVL_SEG;
    ds = ax;
}

static void leave(uint16_t sds, uint16_t sdi)
{
    di = sdi;
    ds = sds;
}

/* shot o fired from x, y at speed vx, vy */
static void fire(uint16_t o, uint16_t x, uint16_t y, uint16_t vx, uint16_t vy)
{
    OB(o, O_FLAGS) |= 0x80;
    OW(o, O_X) = x;
    OW(o, O_Y) = y;
    OW(o, O_VX) = vx;
    OW(o, O_VY) = vy;
}

/* a gun (si) draws itself and, with no energy left, bursts. 1 if it is to do no more */
static int gun_drawn(void)
{
    di = OW(si, O_FRAME);
    al = 0x82;
    queue_sprite();
    if (C8(SCREEN_STATE) & 0x80) return 1;
    if (OB(si, O_ENERGY) == 0) {
        ovl_burst_drop(&drops);
        return 1;
    }
    return 0;
}

// @lift 2FB0:2B9E near overlay=WILEY
/* the sniper: crouched, it faces the player, and when he comes within 80h in front of it it
   stands (8 frames) and halfway fires three shots spreading out (a sound); then it rests 30h
   frames. Any hit destroys it */
void wily_sniper(void)
{
    uint16_t sds, sdi;
    enter(&sds, &sdi);
    si = SNIPER;
    if (!(OB(si, O_FLAGS) & 0x80) || gun_drawn()) { leave(sds, sdi); return; }
    OW(si, O_FRAME) = 0x410;
    if (OB(si, O_ANIM) != 0) {
        OB(si, O_ANIM)--;                           /* resting */
    } else {
        cx = 0;
        es = C16(OVL_PLAYER + 2);
        bx = C16(OVL_PLAYER);
        ax = OW(si, O_X);
        if (ax >= M16(es, bx)) cx -= 0x80;
        OB(si, O_FACE) = ch;
        if (OB(si, O_COUNT) == 0) {
            ax += cx;                               /* the player in the 80h in front? */
            if (ax <= M16(es, bx)) {
                ax += 0x80;
                if (ax >= M16(es, bx)) OB(si, O_COUNT) = 8;
            }
        } else {
            OW(si, O_FRAME) = 0x422;
            if (--OB(si, O_COUNT) == 0) {
                OB(si, O_ANIM) = 0x30;
            } else if (OB(si, O_COUNT) == 4) {
                ax = 0x0A;
                play_sound();
                ax = OW(si, O_X);
                bx = OW(si, O_Y);
                fire(SHOTS, ax, bx, 6, 0xFFFD);
                fire(SHOTS + OBJ_SIZE, ax, bx, 8, 0);
                fire(SHOTS_LAST, ax, bx, 6, 3);
                if (OB(si, O_FACE) & 0x80)
                    for (uint16_t o = SHOTS; o <= SHOTS_LAST; o += OBJ_SIZE) OW(o, O_VX) = -OW(o, O_VX);
            }
        }
    }
    ah = 0xC0;
    wily_collide();
    if (cl) ovl_kill();
    leave(sds, sdi);
}

// @lift 2FB0:2CB5 near overlay=WILEY
/* the turret: faces the player; every 40h frames it opens and fires three shots, one after the
   other, straight at him (a sound each). Only open can it be hit: explosions and Sonic destroy
   it, the buster takes a unit a hit, Volt and Dyna do nothing */
void wily_turret(void)
{
    uint16_t sds, sdi;
    enter(&sds, &sdi);
    si = TURRET;
    if (!(OB(si, O_FLAGS) & 0x80) || gun_drawn()) { leave(sds, sdi); return; }
    cx = 0x0C;
    dx = 0x10;
    es = C16(OVL_PLAYER + 2);
    bx = C16(OVL_PLAYER);
    ax = OW(si, O_X);
    if (ax >= M16(es, bx)) {
        cx = -cx;
        dx = -dx;
    }
    OB(si, O_FACE) = ch;
    dx += OW(si, O_X);                              /* the shots start at its muzzle */
    OW(si, O_FRAME) = 0x3EC;
    bl = ++OB(si, O_ANIM) & 0x3F;
    if (bl >= 0x2A) {
        OW(si, O_FRAME) = 0x3FE;                    /* open */
        static const uint8_t when[3] = { 0x2E, 0x36, 0x3E };
        for (int k = 0; k < 3; k++) {
            if (bl != when[k]) continue;
            ax = OW(si, O_Y);
            fire(SHOTS + k * OBJ_SIZE, dx, ax, cx, 0);
            ax = 0x0A;
            play_sound();
        }
    }
    ah = 0xC0;
    wily_collide();
    if (OW(si, O_FRAME) == 0x3FE && ovl_hit_sonic_kills()) ovl_kill();
    leave(sds, sdi);
}

// @lift 2FB0:2DD0 near overlay=WILEY
/* the guns' shots: they fly straight, and are gone off screen */
void wily_shots(void)
{
    uint16_t sds, sdi;
    enter(&sds, &sdi);
    for (si = SHOTS; si <= SHOTS_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 0x82;
        queue_sprite();
        if (!get_cf()) { OB(si, O_FLAGS) &= 0x7F; continue; }
        if (C8(SCREEN_STATE) & 0x80) continue;
        ax = OW(si, O_VX);
        OW(si, O_X) += ax;
        ax = OW(si, O_VY);
        OW(si, O_Y) += ax;
        ah = 0;
        wily_collide();
    }
    leave(sds, sdi);
}

// @lift 2FB0:2E1C near overlay=WILEY
/* the machine bursting (30h frames from a beating): eight pieces fly out from it, drawn with the
   explosion's frames (in Voltman's first shield slot). After the second beating, when they are
   done, Wily is beaten */
void wily_explosion(void)
{
    uint16_t sds, sdi;
    enter(&sds, &sdi);
    if (BURST_TIME == 0) {
        if (WILY_PHASE == 2) WILY_DONE++;
        leave(sds, sdi);
        return;
    }
    if (BURST_TIME == 0x30) {
        ax = OW(MACHINE, O_X);
        bx = OW(MACHINE, O_Y);
        for (si = 0x0E; !(si & 0x8000); si -= 2) {
            C16(PIECE_X + si) = ax;
            C16(PIECE_Y + si) = bx;
        }
        BURST_FRAME = 2;
    }
    for (si = 0x0E; !(si & 0x8000); si -= 2) {
        ax = C16(PIECE_VX + si) + C16(PIECE_X + si);
        OW(SHIELD, O_X) = ax;
        C16(PIECE_X + si) = ax;
        ax = C16(PIECE_VY + si) + C16(PIECE_Y + si);
        OW(SHIELD, O_Y) = ax;
        C16(PIECE_Y + si) = ax;
        di = BURST_FRAME == 2 ? 0xE6 : BURST_FRAME == 1 ? 0xF8 : 0x10A;
        uint16_t piece = si;
        si = SHIELD;
        al = 2;
        queue_sprite();
        si = piece;
    }
    BURST_TIME--;
    if ((int16_t)--BURST_FRAME < 0) BURST_FRAME = 2;
    leave(sds, sdi);
}

/* the machine's shot o, from dx, ax at speed cx, vy; a sound */
static void machine_fires(uint16_t o, uint16_t vy)
{
    fire(o, dx, ax, cx, vy);
    ax = 0x0A;
    play_sound();
}

// @lift 2FB0:2EB7 near overlay=WILEY
/* Wily's machine: its body and the upper part (its second, stronger, after the first beating),
   its energy bar. It walks 3 a frame, toward the player but not past 100h-340h, and every 40h
   frames fires three shots (down, straight, up). Explosions take four units; the buster one a
   hit; Sonic six (then two), Volt and Dyna two (then eight). Beaten: a sound, it bursts and comes
   back with full energy; the second time it is gone */
void wily_machine(void)
{
    uint16_t sds, sdi;
    enter(&sds, &sdi);
    si = MACHINE;
    if (!(OB(si, O_FLAGS) & 0x80)) { leave(sds, sdi); return; }
    di = OW(si, O_FRAME);
    al = 0x82;
    queue_sprite();
    di = OW(si, O_FRAME);
    ax = C16(di + 0x0A);                            /* the upper part goes with the body's frame */
    di = WILY_PHASE == 0 ? 0x47C : 0x48E;
    C16(di + 0x0A) = ax;
    al = 0x82;
    queue_sprite();
    di = 0x0BF5;
    ch = OB(si, O_ENERGY);
    cl = 0x0A;
    call_far(C16(OVL_DRAW_BAR + 2), C16(OVL_DRAW_BAR), 0);
    if (C8(SCREEN_STATE) & 0x80) { leave(sds, sdi); return; }

    ax = OW(si, O_FRAME);                           /* walking: the next frame every 4 */
    if ((++OB(si, O_ANIM) & 3) == 0) {
        ax += 0x12;
        if (ax > 0x46A) ax = 0x434;
    }
    OW(si, O_FRAME) = ax;
    cl = 0;
    es = C16(OVL_PLAYER + 2);
    bx = C16(OVL_PLAYER);
    ax = OW(si, O_X) + 0x40;
    if (ax < 0x100 || ax < M16(es, bx)) OB(si, O_FACE) = cl;
    else {
        cl = ~cl;
        ax -= 0x80;
        if (ax > 0x2C0 || ax > M16(es, bx)) OB(si, O_FACE) = cl;
    }
    cx = 3;
    if (OB(si, O_FACE) & 0x80) cx = -cx;
    OW(si, O_X) += cx;
    cx <<= 3;
    uint32_t muzzle = (uint32_t)OW(si, O_X) + cx;   /* dx = x + 8 * step; cx = 4 * step */
    dx = (uint16_t)muzzle;
    cx = (uint16_t)(cx >> 1 | (muzzle >> 16) << 15);
    ax = OW(si, O_Y) + 0x12;
    bl = ++OB(si, O_COUNT) & 0x3F;
    if (bl == 0x2E) machine_fires(SHOTS, 2);
    if (bl == 0x36) machine_fires(SHOTS + OBJ_SIZE, 0);
    if (bl == 0x3F) machine_fires(SHOTS_LAST, 0xFFFE);

    ah = 0xC0;
    wily_collide();
    if (cl == 0) { leave(sds, sdi); return; }
    if (cl & 0x80) {                                /* an explosion */
        int8_t left = (int8_t)OB(si, O_ENERGY);
        OB(si, O_ENERGY) -= 4;
        if (left <= 4) goto beaten;
        cl &= 0x7F;
        if (cl == 0) { leave(sds, sdi); return; }
    }
    ch = 0;
    al = 1;                                         /* the buster */
    if (!(--ah & 0x80)) {
        al = WILY_PHASE == 0 ? 6 : 2;               /* Sonic */
        if (!(--ah & 0x80)) al = WILY_PHASE == 0 ? 2 : 8;
    }
    for (;;) {                                      /* cl hits */
        int8_t left = (int8_t)OB(si, O_ENERGY);
        OB(si, O_ENERGY) -= al;
        if (left <= (int8_t)al) goto beaten;
        if (--cx == 0) { leave(sds, sdi); return; }
    }
beaten:
    ax = 7;
    play_sound();
    OB(si, O_ENERGY) = 0x20;
    BURST_TIME = 0x30;
    if (++WILY_PHASE >= 2) OB(si, O_FLAGS) &= 0x7F;
    leave(sds, sdi);
}

// @lift 2FB0:3040 near overlay=WILEY
/* the items */
void wily_update_items(void)
{
    ovl_update_items(ITEMS, ITEMS_DROPPED, ITEMS_LAST, SCREEN_STATE);
}

// @lift 2FB0:30DC far overlay=WILEY
/* the enemies' frame: al = the screen state, bx, cx = the camera's tile. Returns cf set when
   Wily is beaten */
void wily_enemies(void)
{
    C8(SCREEN_STATE) = al;
    CAM_TILE_X = bx;
    CAM_TILE_Y = cx;
    wily_rand();
    wily_hoppers();
    wily_sonicman();
    wily_swingers();
    wily_droppers();
    wily_voltman();
    wily_carrier();
    wily_vents();
    wily_dynaman();
    wily_sniper();
    wily_turret();
    wily_machine();
    wily_shots();
    wily_explosion();
    wily_update_items();
    al = WILY_DONE;
    flags_zc(al == 0, al != 0);
}

// @lift 2FB0:3121 near overlay=WILEY
/* after a death before Wily's room: the start is column 1, row 0 */
void wily_restart_start(void)
{
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_NOTHING;
    ax = 1;
    bx = 0;
}

// @lift 2FB0:3134 near overlay=WILEY
/* after a death in Wily's room: the start is column 3Bh, row 34h (before its gate) */
void wily_restart_wily(void)
{
    ovl_call(C16(EVENT_END));
    ax = 0x3B;
    bx = 0x34;
}

// @lift 2FB0:3140 far overlay=WILEY
/* where the player starts (ax = column, bx = row). al != 0: the stage starts afresh */
void wily_start_position(void)
{
    if (al == 0) {
        ovl_call(C16(RESTART));
        return;
    }
    for (uint16_t o = ITEMS; o <= ITEMS_LAST; o += OBJ_SIZE) OB(o, O_PHYS) |= 4;
    for (uint16_t o = HOPPERS; o <= HOPPERS_LAST; o += OBJ_SIZE) OB(o, O_PHYS) |= 4;
    for (uint16_t o = WAVES; o < WAVES + 3 * OBJ_SIZE; o += OBJ_SIZE) OB(o, O_PHYS) |= 4;
    OB(VOLTMAN, O_PHYS) |= 4;
    for (uint16_t o = CARRIER_BOMB; o < CARRIER_BOMB + 4 * OBJ_SIZE; o += OBJ_SIZE) OB(o, O_PHYS) |= 4;
    for (uint16_t o = VENT_SHOTS; o < VENT_SHOTS + 6 * OBJ_SIZE; o += OBJ_SIZE) OB(o, O_PHYS) |= 4;
    OB(DYNAMAN, O_PHYS) |= 4;
    OB(DYNA_BOMB, O_PHYS) |= 4;
    WILY_DONE = 0;
    wily_restart_start();
}
