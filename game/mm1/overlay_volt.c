/* overlay_volt.c - Mega Man (MM1): VOLT.BIN, Voltman's stage. Door tiles start events that bring
 * enemies in (sparks running to and fro or falling from spouts, things that swing round the
 * player, droppers, walkers, hoppers, a runner that throws four bolts), stretches of tiles that
 * come and go (the first one hurts), a gate and the boss, who jumps about behind a shield of four
 * bolts that he throws when he lands.
 * Source: decomp/mm1/overlays/VOLT.ASM. */
#include "overlay.h"

/* objects (1Ch bytes) */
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
#define SHIELD_LAST     0x0810
#define SIDE_SHOTS      0x082C          /* and two shots to the sides when he lands */
#define SHOTS_LAST      0x0848
/* tables */
#define DOOR_TILES      0x0864
#define DOOR_EVENTS     0x0888
#define BLOCKS          0x0BEE          /* one breakable block: map offset, energy, damage by weapon */
/* variables */
#define SEED            0x0BF4
#define NEXT_DROP       0x0BF6
#define EVENT_END       0x0BF8          /* routine that ends the event running now */
#define RESTART         0x0BFA          /* routine that sets things up again after a death */
#define EVENT_STEP      C8(0x0BFC)
#define SCREEN_STATE    0x0BFD
#define GATE_COL        C16(0x0BFE)
#define GATE_ROW        C16(0x0C00)
#define MOVE_X          0x0C02          /* the hoppers' move this frame (and +2: up) */
#define FLASH_VARS      0x0C06          /* tiles that come and go: see ovl_flash_tiles */
#define FLASH_SCRIPT    C16(0x0C06)
#define FLASH_AT        C16(0x0C08)
#define FLASH_TIME      C8(0x0C0A)
#define FLASH_MASK      C8(0x0C0B)
#define FLASH_HURTS     C8(0x0C0C)
#define FLASH_DAMAGE    C8(0x0C0D)
#define CAM_TILE_X      C16(0x0C0E)
#define CAM_TILE_Y      C16(0x0C10)
#define SELF_CALL       0x0C12          /* a far pointer to one of the overlay's own events */

enum { A_NO_TRANSITION = 0x0C84, A_NOTHING = 0x0C87, A_FIRST = 0x0C88, A_END_FIRST = 0x0EBF,
       A_END_SWINGERS = 0x10A8, A_RUNNER = 0x10E6, A_END_RUNNER = 0x1196, A_END_DROPPERS = 0x12C8,
       A_END_SWINGERS_LOW = 0x1477, A_END_FLASH = 0x14E0, A_LOWER = 0x14E8, A_END_LOWER = 0x172B,
       A_GATE_NOTHING = 0x1837, A_END_BOSS = 0x19A9, A_RESTART_START = 0x25C5,
       A_RESTART_RUNNER = 0x25DD, A_RESTART_LOWER = 0x25FA, A_RESTART_GATE = 0x2612 };

static const OvlDrops drops = { SEED, NEXT_DROP, ITEMS, ITEMS_DROPPED, SCREEN_STATE };

// @lift 2FB0:0C16 near overlay=VOLT
/* next random number in ax. dx kept */
void volt_rand(void)
{
    ovl_rand(SEED);
}

// @lift 2FB0:0C28 far overlay=VOLT
/* can weapon ax break the block at map offset di? */
void volt_can_break(void)
{
    ovl_can_break(BLOCKS, BLOCKS);
}

// @lift 2FB0:0C56 far overlay=VOLT
/* the player touches door tile dx: its event */
void volt_touch(void)
{
    ovl_touch(DOOR_TILES, DOOR_EVENTS, A_NO_TRANSITION, 0x0BFC);
}

// @lift 2FB0:0C84 far overlay=VOLT
/* the screen transition when there is none (the scroll entry itself) */
void volt_no_transition(void)
{
    ovl_no_transition();
}

// @lift 2FB0:0C87 near overlay=VOLT
/* the end of an event that needs no tidying up */
void volt_nothing(void)
{
}

/* ---- what the events set up ---- */

/* events return al = 0: nothing more to do */
static void event_done(void)
{
    ax = 0;
    flags_zc(1, 0);
}

/* a spark running to and fro at x, y between xmin and xmax, 12 a frame */
static void arm_runner_spark(uint16_t o, uint16_t x, uint16_t y, uint16_t xmin, uint16_t xmax)
{
    OB(o, O_FLAGS) |= 0x80;
    OB(o, O_DAMAGE) = 2;
    OW(o, O_FRAME) = 0x11C;
    OW(o, O_X) = x;
    OW(o, O_Y) = y;
    OW(o, O_VX) = 0xFFF4;
    OW(o, 0x0C) = xmin;
    OW(o, 0x0A) = xmax;
}

/* a spark that falls from a spout at x, y (0Ch, 10h), thrown out at speed vx (0Ah) */
static void arm_spout_spark(uint16_t o, uint16_t x, uint16_t vx, uint16_t y)
{
    OB(o, O_FLAGS) |= 0xC0;
    OW(o, 0x0C) = x;
    OW(o, 0x0A) = vx;
    OW(o, 0x10) = y;
}

/* a swinger at x, y: its speeds vx, vy swing by ax, ay a frame; destroyed, it comes back dx
   (0Ah) across */
static void arm_swinger(uint16_t o, uint8_t face, uint16_t x, uint16_t y, uint16_t vx, uint16_t vy,
                        uint16_t ax_, uint16_t ay, uint16_t dx_)
{
    OB(o, O_FLAGS) |= 0xC0;
    OB(o, O_ENERGY) = 1;
    OB(o, O_DAMAGE) = 1;
    OB(o, O_FACE) = face;
    OW(o, O_FRAME) = 0x22A;
    OW(o, O_X) = x;
    OW(o, O_Y) = y;
    OW(o, O_VX) = vx;
    OW(o, O_VY) = vy;
    OW(o, 0x0C) = ax_;
    OW(o, 0x10) = ay;
    OW(o, 0x0A) = dx_;
}

/* the runner at x, y, going round from xmax (0Ah) to xmin (0Ch); its bolts' damage */
static void arm_runner(uint16_t x, uint16_t y, uint16_t xmin, uint16_t xmax)
{
    OB(RUNNER, O_FLAGS) |= 0xC0;
    OB(RUNNER, O_ENERGY) = 2;
    OB(RUNNER, O_DAMAGE) = 8;
    OW(RUNNER, O_FRAME) = 0x1AC;
    OW(RUNNER, O_X) = x;
    OW(RUNNER, O_Y) = y;
    OW(RUNNER, 0x0C) = xmin;
    OW(RUNNER, 0x0A) = xmax;
    for (uint16_t o = BOLTS; o <= BOLTS_LAST; o += OBJ_SIZE) {
        OB(o, O_DAMAGE) = 4;
        OW(o, O_FRAME) = 0x140;
    }
}

/* a dropper at x, y facing face, landing at height floor */
static void arm_dropper(uint16_t o, uint8_t face, uint16_t x, uint16_t y, uint16_t vx, uint16_t floor)
{
    OB(o, O_FLAGS) |= 0x80;
    OB(o, O_FACE) = face;
    OB(o, O_ENERGY) = 1;
    OB(o, O_DAMAGE) = 2;
    OW(o, O_FRAME) = 0x1F4;
    OW(o, O_X) = x;
    OW(o, O_Y) = y;
    OW(o, O_VX) = vx;
    OW(o, 0x0E) = floor;
}

/* a walker at x, y walking at speed v */
static void arm_walker(uint16_t o, uint16_t x, uint16_t y, uint16_t v)
{
    OB(o, O_FLAGS) |= 0x80;
    OB(o, O_ENERGY) = 8;
    OB(o, O_DAMAGE) = 6;
    OW(o, O_FRAME) = 0x24E;
    OW(o, O_X) = x;
    OW(o, O_Y) = y;
    OW(o, O_VY) = v;
}

/* a hopper at x, y, turning back at xmin and xmax */
static void arm_hopper(uint16_t o, uint16_t x, uint16_t y, uint16_t xmin, uint16_t xmax)
{
    OB(o, O_FLAGS) |= 0x80;
    OW(o, O_STATE) = 0;
    OW(o, O_VY) = 0;
    OB(o, O_ENERGY) = 1;
    OB(o, O_DAMAGE) = 4;
    OW(o, O_FRAME) = 0x296;
    OW(o, O_X) = x;
    OW(o, O_Y) = y;
    OW(o, 0x0C) = xmin;
    OW(o, 0x0A) = xmax;
}

/* tiles that come and go by the script at script, the count going round at mask */
static void start_flash(uint16_t script, uint8_t mask)
{
    FLASH_SCRIPT = script;
    FLASH_AT = script;
    FLASH_MASK = mask;
    FLASH_TIME = 0;
}

// @lift 2FB0:0C88 far overlay=VOLT
/* the event at the start (run by the restart): the flier and nine running sparks */
void volt_first_event(void)
{
    static const uint16_t sparks[9][4] = {
        { 0x0AC, 0x090, 0x1D8, 0x0A0 }, { 0x21C, 0x090, 0x39C, 0x1E0 }, { 0x638, 0x090, 0x71C, 0x560 },
        { 0x2D0, 0x0C0, 0x39C, 0x1E0 }, { 0x4A8, 0x0C0, 0x55C, 0x3A0 }, { 0x7C8, 0x0C0, 0x8A0, 0x720 },
        { 0x1A8, 0x0F0, 0x1D8, 0x0A0 }, { 0x400, 0x0F0, 0x55C, 0x3A0 }, { 0x578, 0x0F0, 0x71C, 0x560 },
    };
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_END_FIRST;
    C16(RESTART) = A_RESTART_START;
    OB(FLIER, O_FLAGS) |= 0xC0;
    OB(FLIER, O_ENERGY) = 4;
    OB(FLIER, O_DAMAGE) = 4;
    OB(FLIER, O_FACE) = 0xFF;
    OW(FLIER, O_FRAME) = 0x176;
    OW(FLIER, O_X) = 0x1E0;
    OW(FLIER, O_Y) = 0xA0;
    OW(FLIER, O_VY) = 0;
    OW(FLIER, O_VX) = 1;
    for (int k = 0; k < 9; k++)
        arm_runner_spark(SPARKS + k * OBJ_SIZE, sparks[k][0], sparks[k][1], sparks[k][3], sparks[k][2]);
    event_done();
}

// @lift 2FB0:0EBF near overlay=VOLT
/* the end of the first event: the flier stops coming back, the sparks go */
void volt_end_first(void)
{
    OB(FLIER, O_FLAGS) &= 0xBF;
    for (uint16_t o = SPARKS; o <= SPARKS_LAST; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0x7F;
    flags_zc(OB(SPARKS_LAST, O_FLAGS) == 0, 0);
}

// @lift 2FB0:0EFC far overlay=VOLT
/* event (two doors): three swingers, and six sparks falling from spouts (if the swingers are not
   about already) */
void volt_swingers_event(void)
{
    static const uint16_t spouts[6][3] = {
        { 0x9D2, 0xFFFE, 0xC8 }, { 0x9E2, 2, 0xC8 }, { 0xA32, 4, 0xC8 },
        { 0xB6E, 2, 0xC2 }, { 0xBF0, 0xFFFE, 0xC8 }, { 0xC42, 2, 0xD8 },
    };
    if (!(OB(SWINGERS, O_FLAGS) & 0x40)) {
        ovl_call(C16(EVENT_END));
        C16(EVENT_END) = A_END_SWINGERS;
        arm_swinger(SWINGERS, 0xFF, 0xB80, 0x100, 6, 6, 0xFFFE, 2, 0x280);
        arm_swinger(SWINGERS + 0x1C, 0xFF, 0xB6C, 0x120, 0, 0xFFF8, 2, 0xFFFE, 0x280);
        arm_swinger(SWINGERS + 0x38, 0xFF, 0xB76, 0x11E, 8, 2, 2, 0xFFFE, 0x280);
        for (int k = 0; k < 6; k++) arm_spout_spark(SPARKS + k * OBJ_SIZE, spouts[k][0], spouts[k][1], spouts[k][2]);
    }
    event_done();
}

// @lift 2FB0:10A8 near overlay=VOLT
/* the end of that event (and of the tiles that come and go) */
void volt_end_swingers(void)
{
    for (uint16_t o = SWINGERS; o <= SWINGERS_LAST; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0x3F;
    for (uint16_t o = SPARKS; o <= SPARKS + 5 * OBJ_SIZE; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0x3F;
    flags_zc(OB(SPARKS + 5 * OBJ_SIZE, O_FLAGS) == 0, 0);
    FLASH_AT = 0;
}

// @lift 2FB0:10E6 far overlay=VOLT
/* event (two doors): the runner, and tiles that come and go and hurt (the script at 08ACh), if
   the runner is not about already */
void volt_runner_event(void)
{
    if (!(OB(RUNNER, O_FLAGS) & 0x40)) {
        ovl_call(C16(EVENT_END));
        C16(EVENT_END) = A_END_RUNNER;
        C16(RESTART) = A_RESTART_RUNNER;
        arm_runner(0xBB8, 0x1A0, 0x8A8, 0xE68);
        start_flash(0x8AC, 0x1F);
        FLASH_HURTS = 1;
        FLASH_DAMAGE = 1;
    }
    event_done();
}

// @lift 2FB0:1196 near overlay=VOLT
/* the end of that: the runner goes, the tiles stop */
void volt_end_runner(void)
{
    OB(RUNNER, O_FLAGS) &= 0x3F;
    flags_zc(OB(RUNNER, O_FLAGS) == 0, 0);
    FLASH_AT = 0;
}

/* a dropper's door: it comes if it is not about already. Returns al = 0 */
static void dropper_door(uint16_t o, uint8_t face, uint16_t x, uint16_t y, uint16_t vx, uint16_t floor)
{
    if (!(OB(o, O_FLAGS) & 0x80)) arm_dropper(o, face, x, y, vx, floor);
    event_done();
}

// @lift 2FB0:11A4 far overlay=VOLT
/* event: the first of four droppers (the first that ends the event before) */
void volt_dropper_a(void)
{
    if (!(OB(DROPPERS, O_FLAGS) & 0x80)) {
        ovl_call(C16(EVENT_END));
        C16(EVENT_END) = A_END_DROPPERS;
    }
    dropper_door(DROPPERS, 0xFF, 0x990, 0x228, 0xFFFC, 0x288);
}

// @lift 2FB0:11F6 far overlay=VOLT
/* event: a dropper */
void volt_dropper_b(void)
{
    dropper_door(DROPPERS + 0x1C, 0xFF, 0xA60, 0x228, 0xFFFC, 0x288);
}

// @lift 2FB0:123C far overlay=VOLT
/* event: a dropper */
void volt_dropper_c(void)
{
    dropper_door(DROPPERS + 0x38, 0xFF, 0xBF0, 0x228, 0xFFFC, 0x288);
}

// @lift 2FB0:1282 far overlay=VOLT
/* event: a dropper */
void volt_dropper_d(void)
{
    dropper_door(DROPPERS + 0x54, 0xFF, 0xCC1, 0x228, 0xFFFC, 0x288);
}

// @lift 2FB0:12C8 near overlay=VOLT
/* the end of the droppers' event */
void volt_end_droppers(void)
{
    for (uint16_t o = DROPPERS; o <= DROPPERS_LAST; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0x7F;
    flags_zc(OB(DROPPERS_LAST, O_FLAGS) == 0, 0);
}

// @lift 2FB0:12E1 far overlay=VOLT
/* event (two doors): three swingers further down (if they are not about already) */
void volt_swingers_low_event(void)
{
    if (!(OB(SWINGERS, O_FLAGS) & 0x40)) {
        ovl_call(C16(EVENT_END));
        C16(EVENT_END) = A_END_SWINGERS_LOW;
        arm_swinger(SWINGERS, 0, 0xCAC, 0x30C, 6, 6, 0xFFFE, 2, 0xFE20);
        arm_swinger(SWINGERS + 0x1C, 0, 0xC98, 0x30C, 0, 0xFFF8, 2, 0xFFFE, 0xFE20);
        arm_swinger(SWINGERS + 0x38, 0, 0xCA2, 0x30C, 8, 2, 2, 0xFFFE, 0xFE20);
    }
    event_done();
}

// @lift 2FB0:13EB far overlay=VOLT
/* event: a dropper facing right */
void volt_dropper_e(void)
{
    dropper_door(DROPPERS, 0, 0xC10, 0x2C8, 4, 0x338);
}

// @lift 2FB0:1431 far overlay=VOLT
/* event: a dropper facing right */
void volt_dropper_f(void)
{
    dropper_door(DROPPERS + 0x1C, 0, 0x9B0, 0x2C8, 4, 0x338);
}

// @lift 2FB0:1477 near overlay=VOLT
/* the end of the lower swingers' event: they and two droppers go, two map tiles change, the
   block gets its energy back */
void volt_end_swingers_low(void)
{
    uint16_t sds = ds, ssi = si;
    for (uint16_t o = SWINGERS; o <= SWINGERS_LAST; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0x3F;
    OB(DROPPERS, O_FLAGS) &= 0x7F;
    OB(DROPPERS + 0x1C, O_FLAGS) &= 0x7F;
    flags_zc(OB(DROPPERS + 0x1C, O_FLAGS) == 0, 0);
    ds = C16(OVL_MAP + 2);
    si = C16(OVL_MAP);
    al = 0xD0;
    ah = 0xD2;
    MAP8(0x36EA) = al;
    MAP8(0x37DA) = ah;
    C8(BLOCKS + 2) = 1;
    si = ssi;
    ds = sds;
}

// @lift 2FB0:14B1 far overlay=VOLT
/* event (two doors): tiles that come and go (the script at 0B2Dh), harmless */
void volt_flash_event(void)
{
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_END_FLASH;
    start_flash(0xB2D, 0x3F);
    FLASH_HURTS = 0;
    event_done();
}

// @lift 2FB0:14E0 near overlay=VOLT
/* the end of that: the tiles stop */
void volt_end_flash(void)
{
    FLASH_AT = 0;
}

// @lift 2FB0:14E8 far overlay=VOLT
/* event: the lower part, the runner again, four walkers, four hoppers */
void volt_lower_event(void)
{
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_END_LOWER;
    C16(RESTART) = A_RESTART_LOWER;
    arm_runner(0x200, 0x3B0, 0x80, 0x830);
    arm_walker(WALKERS, 0x8A8, 0x4B0, 0x0C);
    arm_walker(WALKERS + 0x1C, 0x590, 0x480, 8);
    arm_walker(WALKERS + 0x38, 0x3A0, 0x480, 8);
    arm_walker(WALKERS + 0x54, 0x120, 0x470, 8);
    arm_hopper(HOPPERS, 0xA00, 0x4C0, 0x8E0, 0xB40);
    arm_hopper(HOPPERS + 0x1C, 0x700, 0x480, 0x680, 0x760);
    arm_hopper(HOPPERS + 0x38, 0x480, 0x440, 0x430, 0x4D0);
    arm_hopper(HOPPERS + 0x54, 0x2C0, 0x430, 0x1F0, 0x2C0);
    event_done();
}

// @lift 2FB0:172B near overlay=VOLT
/* the end of that */
void volt_end_lower(void)
{
    OB(RUNNER, O_FLAGS) &= 0x3F;
    for (uint16_t o = WALKERS; o <= WALKERS_LAST; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0x7F;
    for (uint16_t o = HOPPERS; o <= HOPPERS_LAST; o += OBJ_SIZE) OB(o, O_FLAGS) &= 0x7F;
    flags_zc(OB(HOPPERS_LAST, O_FLAGS) == 0, 0);
}

static const Gate gate = { 0x0BFC, 0x0BFE, 0x0C00, 0x11, 6, 6, 0x11, 0x10 };

// @lift 2FB0:1762 far overlay=VOLT
/* event: the gate before the boss's corridor */
void volt_gate(void)
{
    if (EVENT_STEP == 0) {
        ovl_call(C16(EVENT_END));
        C16(EVENT_END) = A_GATE_NOTHING;
        C16(RESTART) = A_RESTART_GATE;
        GATE_ROW = 0x33;
        GATE_COL = 0x3A;
        EVENT_STEP++;
        ovl_sound_8();
        return;
    }
    ovl_gate_steps(&gate);
}

// @lift 2FB0:1837 near overlay=VOLT
/* the end of the gate's event: nothing */
void volt_gate_nothing(void)
{
}

// @lift 2FB0:1838 far overlay=VOLT
/* event: the boss's gate. Voltman comes in; after the gate the player is walked to the next
   tile boundary (cx = the camera's x), or down if he is high (dx = its y); then al = 1 */
void volt_boss_gate(void)
{
    if (EVENT_STEP == 0) {
        ovl_call(C16(EVENT_END));
        C16(EVENT_END) = A_END_BOSS;
        GATE_ROW = 0x33;
        GATE_COL = 0x4F;
        OB(BOSS, O_FLAGS) |= 0x80;
        OB(BOSS, O_ENERGY) = 0x20;
        OB(BOSS, O_DAMAGE) = 6;
        OW(BOSS, O_FRAME) = 0x2BA;
        OB(BOSS, O_FACE) = 0xFF;
        OW(BOSS, O_X) = 0x5F0;
        OW(BOSS, O_Y) = 0x32A;
        for (uint16_t o = SHIELD; o <= SHOTS_LAST; o += OBJ_SIZE) {
            OB(o, O_DAMAGE) = o < SIDE_SHOTS ? 2 : 8;
            OB(o, O_FLAGS) &= 0x7F;
        }
        EVENT_STEP++;
        ovl_sound_8();
        return;
    }
    if (ovl_gate_steps(&gate)) return;
    if (cx < 0x4F0) {
        ax = 0x80;
        bx = ((cx & 7) ^ 7) + 1;
        cx = 0;
        flags_zc(0, 0);
        return;
    }
    ax = 1;
    flags_cmp(dx, 0x290);
    if (dx <= 0x290) return;
    ax = 0x80;
    bx = 0;
    cx = 0xFFF8;
}

// @lift 2FB0:19A9 near overlay=VOLT
/* the end of the boss's event: he goes */
void volt_end_boss(void)
{
    OB(BOSS, O_FLAGS) &= 0x7F;
    flags_zc(OB(BOSS, O_FLAGS) == 0, 0);
}

// @lift 2FB0:19B0 near overlay=VOLT
/* the tiles that come and go */
void volt_flash_tiles(void)
{
    ovl_flash_tiles(FLASH_VARS);
}

// @lift 2FB0:1A7C near overlay=VOLT
/* enemy si is gone: maybe it leaves an item */
void volt_drop_item(void)
{
    ovl_drop_item(SEED, NEXT_DROP, ITEMS, ITEMS_DROPPED);
}

// @lift 2FB0:1ADC near overlay=VOLT
/* object si against the player and his shots (ah = what it is) */
void volt_collide(void)
{
    ovl_collide();
}

/* shots hit enemy si (cl hits, 80h an explosion piece; ah the weapon), after the collision: the
   buster takes a unit a hit, Sonic destroys it, Volt and Dyna do nothing. 1 if it is beaten */
static int hit_by(void)
{
    if (cl == 0) return 0;
    if (cl & 0x80) return 1;
    ch = 0;
    if (!(--ah & 0x80)) return (--ah & 0x80) != 0;
    for (;;) {
        if ((int8_t)OB(si, O_ENERGY)-- <= 1) return 1;
        if (--cx == 0) return 0;
    }
}

/* as hit_by, but an explosion takes only two units */
static int hit_by_tough(void)
{
    if (cl == 0) return 0;
    if (cl & 0x80) {
        int8_t e = (int8_t)OB(si, O_ENERGY);
        OB(si, O_ENERGY) -= 2;
        if (e <= 2) return 1;
        cl &= 0x7F;
    }
    return hit_by();
}

/* the flier is placed 140h right of the player at his height (es:bx = the player), if it is to
   keep coming */
static void flier_again(void)
{
    if (!(OB(si, O_FLAGS) & 0x40)) return;
    OB(si, O_FLAGS) |= 0x80;
    OB(si, O_ENERGY) = 4;
    OW(si, O_X) = ax = M16(es, bx) + 0x140;
    OW(si, O_Y) = ax = M16(es, bx + 2);
}

// @lift 2FB0:1B02 near overlay=VOLT
/* the flier: flies left 4 a frame, its height swinging (speed up to 7 either way, every other
   frame), and comes again at the right when it is A0h behind the player or destroyed. The
   buster takes a unit a hit, Sonic and explosions destroy it */
void volt_flier(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = FLIER; si <= FLIER; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 0x80;
        queue_sprite();
        if (C8(SCREEN_STATE) & 0x80) continue;
        if (OB(si, O_ENERGY) == 0) {
            if (!ovl_burst_drop(&drops)) continue;
            es = C16(OVL_PLAYER + 2); bx = C16(OVL_PLAYER);
            flier_again();
            continue;
        }
        OB(si, O_ANIM)++;
        ax = 0x19A;
        if (OB(si, O_ANIM) & 3) ax = OB(si, O_ANIM) & 2 ? 0x176 : 0x188;
        OW(si, O_FRAME) = ax;
        OW(si, O_X) -= 4;
        if (!(OB(si, O_ANIM) & 1)) {
            ax = OW(si, O_VY);
            OW(si, O_Y) += ax;
            bx = OW(si, O_VX);
            ax += bx;
            OW(si, O_VY) = ax;
            bx = 7;
            if ((int16_t)ax >= 7 || (bx = -7, (int16_t)ax <= -7)) {
                OW(si, O_VY) = bx;
                OW(si, O_VX) = -OW(si, O_VX);
            }
        }
        es = C16(OVL_PLAYER + 2); bx = C16(OVL_PLAYER);
        ax = M16(es, bx) - 0xA0;
        if (ax >= OW(si, O_X)) { flier_again(); continue; }
        ah = 0x80;
        volt_collide();
        if (hit_by()) ovl_kill();
    }
    flags_zc(0, 0);
    di = sdi;
    ds = sds;
}

// @lift 2FB0:1BF3 near overlay=VOLT
/* the walkers: walk at their speed (1Ah), turning back at walls, humming every 16 frames on
   screen. Explosions take two units, the buster one a hit, Sonic destroys them */
void volt_walkers(void)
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
        bx = cpu.flags | 0xF002;                    /* pushf, pop bx: bit 0 = on screen */
        if (OB(si, O_ENERGY) == 0) { ovl_burst_drop(&drops); continue; }
        OB(si, O_ANIM)++;
        if (!(OB(si, O_ANIM) & 0x0F) && (bl & 1)) {
            ax = 0x0C;
            play_sound();
        }
        ax = 0x24E;
        if (OB(si, O_ANIM) & 4) ax += 0x12;
        if (OB(si, O_ANIM) & 8) ax += 0x24;
        OW(si, O_FRAME) = ax;
        cx = OW(si, O_VY);
        move_object_x();
        if (dl) {
            OB(si, O_FACE) = ~OB(si, O_FACE);
            OW(si, O_VY) = -OW(si, O_VY);
        }
        OW(si, O_X) += cx;
        ah = 0xC0;
        volt_collide();
        if (hit_by_tough()) ovl_kill();
    }
    flags_zc(0, 0);
    di = sdi;
    ds = sds;
}

// @lift 2FB0:1CC0 near overlay=VOLT
/* the runner and its bolts. The bolts fly out (after their wait, 14h) and are gone off screen.
   The runner runs right 12 a frame from x min (0Ch) to x max (0Ah), round and round; when the
   player is just ahead of it and no bolts are out it stops, and throws four bolts one after
   another (their speed across from how far above the player it is). Explosions take two units, the buster one a hit, Sonic destroys
   it; destroyed, it comes back at x min */
void volt_runner(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = BOLTS; si <= BOLTS_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 2;
        queue_sprite();
        if (!get_cf()) { OB(si, O_FLAGS) &= 0x7F; continue; }
        if (C8(SCREEN_STATE) & 0x80) continue;
        ax = 0x164;
        if (--OB(si, O_ANIM) != 1) {
            ax = 0x152;
            if (OB(si, O_ANIM) != 0) {
                ax = 0x140;
                OB(si, O_ANIM) = 2;
            }
        }
        OW(si, O_FRAME) = ax;
        if ((int8_t)--OB(si, O_COUNT) >= 0) continue;
        if (OB(si, O_COUNT) == 0xFF) {              /* it starts: a sound */
            ax = 0x0A;
            play_sound();
        }
        OW(si, O_X) += ax = OW(si, O_VX);
        OW(si, O_Y) += ax = OW(si, O_VY);
        ah = 0;
        volt_collide();
    }

    si = RUNNER;
    if (!(OB(si, O_FLAGS) & 0x80)) {
        if (OB(si, O_FLAGS) & 0x40) goto run;      /* destroyed: it runs on unseen */
        goto done;
    }
    di = OW(si, O_FRAME);
    al = 2;
    queue_sprite();
    if (C8(SCREEN_STATE) & 0x80) goto done;
    if (OB(si, O_ENERGY) == 0) {
        if ((int8_t)--OB(si, O_TIMER) < 0) {
            volt_drop_item();
            OB(si, O_ENERGY) = 2;
        } else if (parity_even(OB(si, O_TIMER))) OW(si, O_FRAME) -= 0x12;
        goto done;
    }
    if (OB(si, O_COUNT) == 0) goto run;
    bx = 0x1AC;                                     /* stopped: throwing */
    if (!parity_even(--OB(si, O_COUNT))) bx += 0x12;
    if (OB(si, O_COUNT) == 0x0D) {
        cx = OW(si, O_X) - 8;
        dx = OW(si, O_Y) + 4;
        static const uint8_t waits[4] = { 1, 3, 5, 7 };
        for (int k = 0; k < 4; k++) {
            uint16_t b = BOLTS + k * OBJ_SIZE;
            OB(b, O_FLAGS) |= 0x80;
            OB(b, O_COUNT) = waits[k];
            OB(b, O_ANIM) = 2;
            OW(b, O_X) = cx;
            OW(b, O_Y) = dx;
        }
        es = C16(OVL_PLAYER + 2); di = C16(OVL_PLAYER);
        dx = (uint16_t)((int16_t)(dx - M16(es, di + 2)) >> 4);
        static const uint16_t vy[4] = { 0x0A, 0x0C, 0x0A, 6 };
        for (int k = 0; k < 4; k++) {
            dx += 4;
            OW(BOLTS + k * OBJ_SIZE, O_VX) = dx;
            OW(BOLTS + k * OBJ_SIZE, O_VY) = vy[k];
        }
    }
    bx += 0x24;
    ax = 0;
    goto place;
run:
    ax = 0x0C;
    OB(si, O_ANIM)++;
    bx = OB(si, O_ANIM) & 1 ? 0x1BE : 0x1AC;
place:
    OW(si, O_FRAME) = bx;
    ax += OW(si, O_X);
    if (ax >= OW(si, 0x0A)) {                       /* round to the start */
        ax = OW(si, 0x0C);
        if (OB(si, O_FLAGS) & 0x40) OB(si, O_FLAGS) |= 0x80;
    }
    OW(si, O_X) = ax;
    es = C16(OVL_PLAYER + 2); di = C16(OVL_PLAYER);
    if (ax <= M16(es, di)) {
        ax += 0x46;
        if (ax >= M16(es, di)) {                    /* the player is just ahead: stop and throw */
            al = OB(BOLTS, O_FLAGS) | OB(BOLTS + 0x1C, O_FLAGS) | OB(BOLTS + 0x38, O_FLAGS) | OB(BOLTS + 0x54, O_FLAGS);
            if (!(al & 0x80)) OB(si, O_COUNT) = 0x0E;
        }
    }
    if (!(OB(si, O_FLAGS) & 0x80)) goto done;
    ah = 0x80;
    volt_collide();
    if (hit_by()) {
        ovl_kill();
        for (uint16_t b = BOLTS; b <= BOLTS_LAST; b += OBJ_SIZE) OB(b, O_FLAGS) &= 0x7F;
    }
done:
    di = sdi;
    ds = sds;
}

// @lift 2FB0:1EEA near overlay=VOLT
/* the hoppers */
void volt_hoppers(void)
{
    ovl_hoppers(&drops, HOPPERS, HOPPERS_LAST, MOVE_X, 0x296, 0x2A8);
}

// @lift 2FB0:1FE4 near overlay=VOLT
/* the swingers: their speeds swing (by 0Ch and 10h a frame, turning at 10 either way), and they
   drift 2 a frame toward the player; one hit destroys them, and they come back 0Ah across */
void volt_swingers(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = SWINGERS; si <= SWINGERS_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 0x80;
        queue_sprite();
        if (C8(SCREEN_STATE) & 0x80) continue;
        if (OB(si, O_ENERGY) == 0) {
            if (ovl_burst_drop(&drops) && (OB(si, O_FLAGS) & 0x40)) {
                OB(si, O_FLAGS) |= 0x80;
                OW(si, O_X) += ax = OW(si, 0x0A);
                OB(si, O_ENERGY) = 1;
            }
            continue;
        }
        OB(si, O_ANIM)++;
        OW(si, O_FRAME) = OB(si, O_ANIM) & 1 ? 0x23C : 0x22A;
        OW(si, O_VX) += ax = OW(si, 0x0C);
        ax = OW(si, O_VX);
        if ((int16_t)ax >= 10 || (int16_t)ax <= -10) OW(si, 0x0C) = -OW(si, 0x0C);
        OW(si, O_VY) += bx = OW(si, 0x10);
        bx = OW(si, O_VY);
        if ((int16_t)bx >= 10 || (int16_t)bx <= -10) OW(si, 0x10) = -OW(si, 0x10);
        es = C16(OVL_PLAYER + 2); di = C16(OVL_PLAYER);
        ax += 2;
        cx = M16(es, di);
        if (cx <= OW(si, O_X)) ax -= 4;
        OW(si, O_X) += ax;
        OW(si, O_Y) += bx;
        ah = 0x80;
        volt_collide();
        if (cl) ovl_kill();
    }
    flags_zc(0, 0);
    di = sdi;
    ds = sds;
}

// @lift 2FB0:20AF near overlay=VOLT
/* the sparks. Running ones (40h clear) go to and fro at their speed between x min (0Ch) and
   x max (0Ah); falling ones fall and, landed, start again from their spout (0Ch, 10h) thrown at
   speed 0Ah. A sound when they turn or start on screen. They can't be hurt */
void volt_sparks(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = SPARKS; si <= SPARKS_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 0;
        queue_sprite();
        uint16_t fl = cpu.flags | 0xF002;           /* pushf: bit 0 = on screen */
        if (C8(SCREEN_STATE) & 0x80) continue;
        OB(si, O_ANIM)++;
        OW(si, O_FRAME) = ax = OB(si, O_ANIM) & 1 ? 0x12E : 0x11C;
        if (!(OB(si, O_FLAGS) & 0x40)) {           /* running */
            bx = fl;
            OW(si, O_X) += ax = OW(si, O_VX);
            ax = OW(si, O_X);
            if (ax > OW(si, 0x0A) || ax <= OW(si, 0x0C)) {
                OW(si, O_VX) = -OW(si, O_VX);
                if (bl & 1) {
                    ax = 6;
                    play_sound();
                }
            }
            ah = 0;
            volt_collide();
            continue;
        }
        OW(si, O_X) += ax = OW(si, O_VX);          /* falling */
        bx = 0;
        cx = 0;
        ah = 2;
        move_object_y();
        OW(si, O_Y) += cx;
        bx = fl;
        if (dl == 0) {
            ah = 0;
            volt_collide();
            continue;
        }
        OW(si, O_X) = ax = OW(si, 0x0C);
        OW(si, O_Y) = ax = OW(si, 0x10);
        OW(si, O_VX) = ax = OW(si, 0x0A);
        OW(si, O_VY) = 0xFFFA;
        if (bl & 1) {
            ax = 6;
            play_sound();
        }
    }
    flags_zc(0, 0);
    di = sdi;
    ds = sds;
}

// @lift 2FB0:2168 near overlay=VOLT
/* the droppers: fall 8 a frame down to their floor (0Eh), then walk 4 a frame, turning at
   walls; one hit destroys them */
void volt_droppers(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = DROPPERS; si <= DROPPERS_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 0x80;
        queue_sprite();
        if (C8(SCREEN_STATE) & 0x80) continue;
        if (OB(si, O_ENERGY) == 0) { ovl_burst_drop(&drops); continue; }
        ax = OW(si, O_Y);
        if (ax < OW(si, 0x0E)) OW(si, O_Y) += 8;
        else {
            OB(si, O_ANIM)++;
            OW(si, O_FRAME) = ax = OB(si, O_ANIM) & 4 ? 0x218 : 0x206;
            cx = 4;
            if (OB(si, O_FACE) & 0x80) cx = -cx;
            move_object_x();
            OW(si, O_X) += cx;
            if (dl) OB(si, O_FACE) = ~OB(si, O_FACE);
        }
        ah = 0x80;
        volt_collide();
        if (cl) ovl_kill();
    }
    flags_zc(0, 0);
    di = sdi;
    ds = sds;
}

/* Voltman throws: his four bolts fly off in the four diagonals, and two shots go to the sides */
static void boss_throw(void)
{
    static const struct { uint16_t frame, vx, vy; } shield[4] = {
        { 0x2F0, 8, 0xFFFA }, { 0x2F0, 0xFFF8, 0xFFFA }, { 0x302, 8, 6 }, { 0x302, 0xFFF8, 6 },
    };
    OB(si, O_ANIM) = 3;
    OW(si, O_FRAME) = 0x2DE;
    for (int k = 0; k < 4; k++) {
        uint16_t b = SHIELD + k * OBJ_SIZE;
        OW(b, O_FRAME) = shield[k].frame;
        OW(b, O_VX) = shield[k].vx;
        OW(b, O_VY) = shield[k].vy;
    }
    ax = OW(si, O_X);
    bx = OW(si, O_Y);
    OB(SIDE_SHOTS, O_FLAGS) |= 0x80;
    OW(SIDE_SHOTS, O_FRAME) = 0x10A;
    ax -= 0x18;
    OW(SIDE_SHOTS, O_X) = ax;
    OW(SIDE_SHOTS, O_Y) = bx;
    OW(SIDE_SHOTS, O_VX) = 0xFFF4;
    OB(SHOTS_LAST, O_FLAGS) |= 0x80;
    OW(SHOTS_LAST, O_FRAME) = 0x10A;
    ax += 0x30;
    OW(SHOTS_LAST, O_X) = ax;
    OW(SHOTS_LAST, O_Y) = bx;
    OW(SHOTS_LAST, O_VX) = 0x0C;
    ax = 0x0A;
    play_sound();
}

/* the shield of four bolts round Voltman, standing still */
static void boss_shield(void)
{
    ax = OW(si, O_X);
    bx = OW(si, O_Y);
    for (int k = 0; k < 4; k++) {
        uint16_t b = SHIELD + k * OBJ_SIZE;
        OB(b, O_FLAGS) |= 0x80;
        OB(b, O_FACE) = k & 1 ? 0xFF : 0;
        OW(b, O_FRAME) = k < 2 ? 0x2F0 : 0x302;
        OW(b, O_X) = ax;
        OW(b, O_VX) = 0;
        OW(b, O_Y) = bx;
        OW(b, O_VY) = 0;
    }
}

// @lift 2FB0:2204 near overlay=VOLT
/* Voltman: faces the player; his energy bar. With no shield he jumps up; on the ground behind
   his shield he waits, then jumps about at random, or (his wait run out) throws the shield and
   two shots; landed, he makes a new shield after a while. The shield keeps all hits off; else
   explosions take two units, the buster one a hit, Sonic six. Then his bolts and shots move;
   the shield's bolts stay with him (turning, a sound each round). Beaten: cf set, ax, bx = where
   he was */
void volt_boss(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    si = BOSS;
    if (!(OB(si, O_FLAGS) & 0x80)) goto shots;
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
    cl = 7;
    call_far(C16(OVL_DRAW_BAR + 2), C16(OVL_DRAW_BAR), 0);
    if (C8(SCREEN_STATE) & 0x80) goto shots;
    if (!(OW(si, O_STATE) & 0x80)) {               /* on the ground */
        OW(si, O_VX) = 0;
        al = OB(SHIELD, O_FLAGS) | OB(SHIELD + 0x1C, O_FLAGS) | OB(SHIELD + 0x38, O_FLAGS) | OB(SHIELD + 0x54, O_FLAGS);
        if (!(al & 0x80)) {                         /* no shield: up */
            OW(si, O_FRAME) = 0x2CC;
            OW(si, O_STATE) = 0x80;
            OW(si, O_VY) = 0xFFF0;
        } else if (OW(SHIELD, O_VX) == 0) {         /* behind his shield */
            if ((int8_t)--OB(si, O_ANIM) >= 0) {    /* a jump */
                OW(si, O_FRAME) = 0x2CC;
                OW(si, O_STATE) = 0x80;
                volt_rand();
                ax = (rol16(ax, 2) & 2) + 4;
                if (OB(si, O_FACE) & 0x80) ax = -ax;
                OW(si, O_VX) = ax;
                volt_rand();
                ax = -((rol16(ax, 2) & 2) + 0x0E);
                OW(si, O_VY) = ax;
            } else {
                OW(si, O_FRAME) = 0x2BA;
                if (OB(si, O_ANIM) <= 0xF5) boss_throw();
            }
        }
    } else {                                        /* in the air, or landed */
        if (OB(si, O_COUNT) != 0) {
            OW(si, O_FRAME) = 0x2CC;
            if (--OB(si, O_COUNT) != 0) {
                OW(si, O_FRAME) = 0x2BA;
                if (OB(si, O_COUNT) == 5) boss_shield();
                goto hit;
            }
        }
    }
    cx = OW(si, O_VX);
    move_object_x();
    OW(si, O_X) += cx;
    bx = 0;
    cx = 0;
    ah = OW(si, O_VX) ? 2 : 1;
    move_object_y();
    OW(si, O_Y) += cx;
    if (dl & 8) OB(si, O_COUNT) = 0x0A;            /* landed */
hit:
    ah = 0x80;
    volt_collide();
    if ((OB(SHIELD, O_FLAGS) & 0x80) && OW(SHIELD, O_VX) == 0) goto shots;
    if (cl == 0) goto shots;
    if (cl & 0x80) {
        int8_t e = (int8_t)OB(si, O_ENERGY);
        OB(si, O_ENERGY) -= 2;
        if (e <= 2) goto beaten;
        cl &= 0x7F;
    }
    if (cl == 0) goto shots;
    ch = 0;
    al = 1;
    if (!(--ah & 0x80)) {
        al = 6;
        if (!(--ah & 0x80)) goto shots;
    }
    for (;;) {
        int8_t e = (int8_t)OB(si, O_ENERGY);
        OB(si, O_ENERGY) -= al;
        if (e <= (int8_t)al) goto beaten;
        if (--cx == 0) break;
    }
shots:
    for (si = SHIELD; si <= SHOTS_LAST; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 2;
        queue_sprite();
        if (!get_cf()) { OB(si, O_FLAGS) &= 0x7F; continue; }
        if (C8(SCREEN_STATE) & 0x80) continue;
        OW(si, O_X) += ax = OW(si, O_VX);
        OW(si, O_Y) += bx = OW(si, O_VY);
        ax |= bx;
        if (ax == 0 && si <= SHIELD_LAST) { /* the shield: with him, turning */
            OW(si, O_X) = ax = OW(BOSS, O_X);
            OW(si, O_Y) = bx = OW(BOSS, O_Y);
            ax = OW(si, O_FRAME) + 0x24;
            if (ax > 0x34A) {
                ax -= 0x6C;
                uint16_t sax = ax;
                ax = 0x0C;
                play_sound();
                ax = sax;
            }
            OW(si, O_FRAME) = ax;
        }
        ah = 0;
        volt_collide();
    }
    flags_zc(0, 0);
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

// @lift 2FB0:24F9 near overlay=VOLT
/* the items */
void volt_update_items(void)
{
    ovl_update_items(ITEMS, ITEMS_DROPPED, ITEMS_LAST, SCREEN_STATE);
}

// @lift 2FB0:2595 far overlay=VOLT
/* the enemies' frame: al = the screen state, bx, cx = the camera's tile. Returns cf set when
   the boss is beaten, ax, bx = where */
void volt_enemies(void)
{
    C8(SCREEN_STATE) = al;
    CAM_TILE_X = bx;
    CAM_TILE_Y = cx;
    volt_rand();
    volt_flash_tiles();
    volt_flier();
    volt_walkers();
    volt_runner();
    volt_hoppers();
    volt_swingers();
    volt_sparks();
    volt_droppers();
    volt_update_items();
    volt_boss();
}

/* run one of the overlay's own far events, through the far pointer it keeps for that */
static void call_self(uint16_t event, void (*fn)(void))
{
    C16(SELF_CALL + 2) = OVL_SEG;
    C16(SELF_CALL) = event;
    fn();
}

// @lift 2FB0:25C5 near overlay=VOLT
/* after a death before the runner: the first event again, the start is column 2, row 4 */
void volt_restart_start(void)
{
    call_self(A_FIRST, volt_first_event);
    ax = 2;
    bx = 4;
}

// @lift 2FB0:25DD near overlay=VOLT
/* after a death past the runner's door: it runs again, the start is column D8h, row 19h */
void volt_restart_runner(void)
{
    ovl_call(C16(EVENT_END));
    call_self(A_RUNNER, volt_runner_event);
    ax = 0xD8;
    bx = 0x19;
}

// @lift 2FB0:25FA near overlay=VOLT
/* after a death in the lower part: it starts again, the start is column D7h, row 3Bh */
void volt_restart_lower(void)
{
    call_self(A_LOWER, volt_lower_event);
    ax = 0xD7;
    bx = 0x3B;
}

// @lift 2FB0:2612 near overlay=VOLT
/* after a death past the gate: the start is column 3Bh, row 2Ch */
void volt_restart_gate(void)
{
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_GATE_NOTHING;
    ax = 0x3B;
    bx = 0x2C;
}

// @lift 2FB0:2625 far overlay=VOLT
/* where the player starts (ax = column, bx = row). al != 0: the stage starts afresh, with its
   items placed */
void volt_start_position(void)
{
    static const struct { uint16_t o, frame, x, y; } items[] = {
        { ITEMS + 4 * 0x1C, IT_KIND5, 0x7A0, 0x3F0 }, { ITEMS + 5 * 0x1C, IT_KIND1, 0x790, 0x3F0 },
        { ITEMS + 6 * 0x1C, IT_KIND3, 0x580, 0x3D0 }, { ITEMS + 7 * 0x1C, IT_KIND2, 0x890, 0x3B0 },
        { ITEMS + 8 * 0x1C, IT_KIND3, 0xB70, 0x260 },
    };
    if (al == 0) {
        ovl_call(C16(RESTART));
        return;
    }
    for (uint16_t o = ITEMS; o < ITEMS_LAST; o += OBJ_SIZE) OB(o, O_PHYS) |= 4;
    for (uint16_t o = SPARKS; o <= SPARKS_LAST; o += OBJ_SIZE) OB(o, O_PHYS) |= 4;
    for (uint16_t o = HOPPERS; o <= HOPPERS_LAST; o += OBJ_SIZE) OB(o, O_PHYS) |= 4;
    OB(BOSS, O_PHYS) |= 4;
    FLASH_AT = 0;
    volt_restart_start();
    for (int k = 0; k < 5; k++) {
        OB(items[k].o, O_FLAGS) |= 0x80;
        OW(items[k].o, O_FRAME) = items[k].frame;
        OW(items[k].o, O_X) = items[k].x;
        OW(items[k].o, O_Y) = items[k].y;
    }
    ax = 2;
    bx = 4;
    flags_zc(0, 0);
}
