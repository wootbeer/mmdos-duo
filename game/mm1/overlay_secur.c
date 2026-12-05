/* overlay_secur.c - Mega Man (MM1): SECUR.BIN, the intro stage's overlay (the security area
 * before the stage select). One guard who jumps at the player, a hatch that opens at the start,
 * and the gate at the end that opens, lets the player through and closes: then the stage is over.
 * Source: decomp/mm1/overlays/SECUR.ASM. */
#include "overlay.h"

/* the overlay's variables and objects */
#define ITEMS           0x01AC          /* nine item slots: 01AC-0200 dropped, the rest placed */
#define ITEMS_DROPPED   0x0200
#define ITEMS_LAST      0x028C
#define HATCH           0x02A8          /* the hatch (only drawn) */
#define GUARD           0x02C4          /* the guard */
#define DOOR_TILES      0x02E0          /* map offsets of the door tiles, FFFFh at the end */
#define DOOR_EVENTS     0x02EE          /* the routine for each */
#define SEED            0x02FC
#define NEXT_DROP       0x02FE          /* the item slot the next drop goes in */
#define EVENT_END       0x0300          /* routine that ends the event running now */
#define RESTART         0x0302          /* routine that sets the stage up again after a death */
#define STAGE_DONE      C8(0x0304)
#define EVENT_STEP      C8(0x0305)
#define SCREEN_STATE    0x0306          /* as the game gave it to the enemies */
#define GATE_COL        C16(0x0307)     /* the gate's tile being drawn: map column, row */
#define GATE_ROW        C16(0x0309)
#define CAM_TILE_X      C16(0x030F)
#define CAM_TILE_Y      C16(0x0311)
#define SELF_CALL       0x0313          /* a far pointer to the overlay's own no_transition */

enum { A_NO_TRANSITION = 0x0359, A_NOTHING = 0x035C, A_CALM_GUARD = 0x03E4 };

#define G(o)            C8(GUARD + (o))
#define GW(o)           C16(GUARD + (o))

// @lift 2FB0:0317 near overlay=SECUR
/* next random number in ax. dx kept */
void secur_rand(void)
{
    ovl_rand(SEED);
}

// @lift 2FB0:0329 far overlay=SECUR
/* can weapon ax break the block at di? Never here: cf clear */
void secur_can_break(void)
{
    set_cf(0);
}

// @lift 2FB0:0359 far overlay=SECUR
/* the screen transition when there is none: al = 0, the transition is over */
void secur_no_transition(void)
{
    ax = 0;
    flags_zc(1, 0);
}

// @lift 2FB0:035C near overlay=SECUR
/* the end of an event that needs no tidying up */
void secur_nothing(void)
{
}

// @lift 2FB0:032B far overlay=SECUR
/* the player touches door tile dx (0: none): start that tile's event. Returns al = the screen
   state (80h: the event runs as the screen transition, bx = its routine) */
void secur_touch(void)
{
    ah = 0;
    bx = A_NO_TRANSITION;
    si = 0;
    if (dx == 0) { flags_zc(1, 0); return; }
    for (;; si += 2) {
        if (dx == C16(DOOR_TILES + si)) {
            EVENT_STEP = ah;
            bx = C16(DOOR_EVENTS + si);
            al = 0x80;
            break;
        }
        if (C16(DOOR_TILES + si) == 0xFFFF) break;
    }
    ovl_call(bx);
}

// @lift 2FB0:035D far overlay=SECUR
/* event: the hatch opens (a frame every four calls), the game waiting meanwhile */
void secur_open_hatch(void)
{
    if (C16(HATCH + O_FRAME) == 0x140) {            /* open */
        ax = 0;
        flags_zc(1, 0);
        return;
    }
    if (EVENT_STEP == 0) {
        ovl_call(C16(EVENT_END));
        C16(EVENT_END) = A_NOTHING;
        EVENT_STEP++;
        uint16_t sax = ax;
        ax = 8;
        play_sound();
        ax = sax;
        return;
    }
    al = 0x80;
    bx = 0;
    cx = 0;
    EVENT_STEP++;
    if (EVENT_STEP & 3) { flags_zc(0, 0); return; }
    flags_add(C16(HATCH + O_FRAME), 0x12);
    C16(HATCH + O_FRAME) += 0x12;
}

// @lift 2FB0:03AB far overlay=SECUR
/* event: the guard wakes up (unless he is already about) */
void secur_wake_guard(void)
{
    if (!(G(O_FLAGS) & 0x80)) {
        ovl_call(C16(EVENT_END));
        C16(EVENT_END) = A_CALM_GUARD;
        G(O_FLAGS) |= 0x40;
        G(7) = 4;                                   /* his damage */
        GW(0x10) = 0x92;                            /* the height he comes in at */
    }
    ax = 0;
    flags_zc(1, 0);
}

// @lift 2FB0:03D5 far overlay=SECUR
/* event: end the event before */
void secur_end_event(void)
{
    ovl_call(C16(EVENT_END));
    C16(EVENT_END) = A_NOTHING;
    ax = 0;
    flags_zc(1, 0);
}

// @lift 2FB0:03E4 near overlay=SECUR
/* the guard is not to come any more (if he is not about yet) */
void secur_calm_guard(void)
{
    G(O_FLAGS) &= 0xBF;
    flags_zc(G(O_FLAGS) == 0, 0);
}

/* the gate's tile at GATE_COL, GATE_ROW to draw this frame: tile ah */
static void gate_tile(uint8_t tile)
{
    ah = tile;
    di = GATE_COL;
    dx = GATE_ROW;
    al = 0x80;
    bx = 0;
    cx = 0;
    EVENT_STEP++;
}

// @lift 2FB0:03EB far overlay=SECUR
/* event: the gate at the end. It opens upwards a tile at a time, the player is walked through
   (cx = the camera's x on entry), it closes behind him, and the stage is over (ax = 1) */
void secur_gate(void)
{
    uint8_t step = EVENT_STEP;
    if (step == 0) {
        ovl_call(C16(EVENT_END));
        C16(EVENT_END) = A_NOTHING;
        GATE_ROW = 9;
        GATE_COL = 0xB8;
        EVENT_STEP++;
        uint16_t sax = ax;
        ax = 8;
        play_sound();
        ax = sax;
    } else if (step < 7) {                          /* opening: tiles 3 and 29h in turn, upwards */
        gate_tile(step & 1 ? 3 : 0x29);
        if (!(EVENT_STEP & 1)) flags_zc(1, 0);
        else if (EVENT_STEP == 7) flags_zc(1, 0);
        else { GATE_ROW--; flags_zc(GATE_ROW == 0, 1); }
    } else if (step < 0x0F) {                       /* the player walks in, to the next tile boundary */
        EVENT_STEP++;
        ax = 0xC0;
        bx = ((cx & 7) ^ 7) + 1;
        cx = 0;
        flags_zc(1, 0);
    } else {
        if (step == 0x0F) {
            uint16_t sax = ax;
            ax = 8;
            play_sound();
            ax = sax;
        }
        if (EVENT_STEP < 0x15) {                    /* closing: tiles 2 and 3, downwards */
            gate_tile(EVENT_STEP & 1 ? 3 : 2);
            if (!(EVENT_STEP & 1)) flags_zc(1, 0);
            else { GATE_ROW++; flags_zc(GATE_ROW == 0, 0); }
        } else {
            ax = 1;
            STAGE_DONE++;
            flags_zc(STAGE_DONE == 0, 0);
        }
    }
}

// @lift 2FB0:04D0 near overlay=SECUR
/* enemy si is gone: maybe it leaves an item */
void secur_drop_item(void)
{
    ovl_drop_item(SEED, NEXT_DROP, ITEMS, ITEMS_DROPPED);
}

// @lift 2FB0:0530 near overlay=SECUR
/* object si against the player and his shots (ah = what it is) */
void secur_collide(void)
{
    ovl_collide();
}

// @lift 2FB0:0556 near overlay=SECUR
/* draw the hatch */
void secur_draw_hatch(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    si = HATCH;
    di = C16(si + O_FRAME);
    al = 0x80;
    queue_sprite();
    di = sdi;
    ds = sds;
}

// @lift 2FB0:056C near overlay=SECUR
/* the guard: comes in from the right of the screen once woken, runs at the player and jumps
   when close, takes eight hits and bursts */
void secur_update_guard(void)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    si = GUARD;
    if (!(G(O_FLAGS) & 0x80)) {
        if (!(G(O_FLAGS) & 0x40)) { flags_zc(1, 0); goto done; }
        G(O_FLAGS) |= 0x80;
        GW(O_FRAME) = 0x152;
        G(O_ENERGY) = 8;
        GW(O_STATE) = 0;
        GW(O_VY) = 0;
        ax = (uint16_t)((CAM_TILE_X + 0x1C) << 4);
        GW(O_X) = ax;
        GW(O_Y) = ax = GW(0x10);
    }
    di = GW(O_FRAME);
    al = 0;
    queue_sprite();
    if (C8(SCREEN_STATE) & 0x80) { flags_zc(0, 0); goto done; }

    if (G(O_ENERGY) == 0) {                         /* bursting: frames back and forth, then gone */
        uint8_t t = --G(O_TIMER);
        if (t & 0x80) secur_drop_item();
        else if (parity_even(t)) {
            flags_cmp(GW(O_FRAME), 0x12);
            GW(O_FRAME) -= 0x12;
        } else flags_zc(t == 0, 0);
        goto done;
    }

    if (!(GW(O_STATE) & 0x80)) {                    /* running */
        uint8_t t = --G(O_ANIM);
        if (parity_even(t)) {
            GW(O_FRAME) += 0x12;
            if (GW(O_FRAME) > 0x188) GW(O_FRAME) = 0x152;
        }
        es = C16(OVL_PLAYER + 2);
        di = C16(OVL_PLAYER);
        ax = M16(es, di);                           /* the player's x */
        bx = ax + 0x20;
        int turn = 1;
        if (bx >= GW(O_X)) {
            bx -= 0x40;
            if (bx < GW(O_X)) turn = 0;             /* close: keep facing as he is */
        }
        if (turn) {
            bl = ax > GW(O_X) ? 0 : 0xFF;
            G(O_FACE) = bl;
        }
        cx = 4;
        ax += 0x78;
        if (ax < GW(O_X)) goto move;                /* far: run */
        bx = 0x0E;
        ax -= 0xE8;
        if (ax <= GW(O_X)) {
            ax += 0xAC;
            if (ax > GW(O_X)) goto move;
            bx = 8;
        }
        GW(O_STATE) = 0x80;                         /* jump, bx across */
        GW(O_VX) = bx;
        GW(O_VY) = 0xFFF1;
        GW(O_FRAME) = 0x19A;
    }
    cx = GW(O_VX);
move:
    if (G(O_FACE) & 0x80) cx = -cx;
    move_object_x();
    GW(O_X) += cx;
    bx = 0;
    cx = 0;
    ah = 2;
    move_object_y();
    GW(O_Y) += cx;
    ah = 0x80;
    secur_collide();
    if (cl == 0) { flags_zc(1, 0); goto done; }
    if (--G(O_ENERGY) == 0) {
        GW(O_FRAME) = 0x10A;
        G(O_TIMER) = 5;
    }
    flags_zc(G(O_ENERGY) == 0, 0);
done:
    di = sdi;
    ds = sds;
}

// @lift 2FB0:0685 near overlay=SECUR
/* the items (never called in this stage) */
void secur_update_items(void)
{
    ovl_update_items(ITEMS, ITEMS_DROPPED, ITEMS_LAST, SCREEN_STATE);
}

// @lift 2FB0:0721 far overlay=SECUR
/* the enemies' frame: al = the screen state, bx, cx = the camera's tile. Returns cf set when the
   stage is over (ax = 1) */
void secur_enemies(void)
{
    C8(SCREEN_STATE) = al;
    CAM_TILE_X = bx;
    CAM_TILE_Y = cx;
    secur_rand();
    secur_draw_hatch();
    secur_update_guard();
    al = STAGE_DONE;
    flags_zc(al == 0, al != 0);
}

// @lift 2FB0:0742 near overlay=SECUR
/* set the stage up after a death: no transition running; the start is at column 1, row 2 */
void secur_restart(void)
{
    C16(SELF_CALL + 2) = OVL_SEG;
    C16(SELF_CALL) = A_NO_TRANSITION;
    secur_no_transition();
    ax = 1;
    bx = 2;
}

// @lift 2FB0:075A far overlay=SECUR
/* where the player starts (ax = column, bx = row). al != 0: the stage starts afresh, the
   objects are set up and the hatch closed */
void secur_start_position(void)
{
    if (al == 0) {
        ovl_call(C16(RESTART));
        return;
    }
    for (uint16_t o = ITEMS; o <= ITEMS_LAST; o += OBJ_SIZE) C8(o + O_PHYS) |= 4;
    G(O_PHYS) |= 4;
    STAGE_DONE = 0;
    C16(HATCH + O_X) = 0xC4;
    C16(HATCH + O_Y) = 0x94;
    C16(HATCH + O_FRAME) = 0x11C;
    secur_restart();
}
