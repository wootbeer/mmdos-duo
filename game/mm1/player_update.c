/* player_update.c - Mega Man (MM1): the player's frame: screen transitions, the controls
 * (walking, jumping, ladders), moving him through the map, damage from tiles, scrolling,
 * drawing him and his energy bars, and doors and items. */
#include "stage_play.h"

/* the player's frames (in the code segment) */
enum {
    FR_STAND = 0x077D, FR_BLINK = 0x078F, FR_STAND_FIRE = 0x07B3, FR_CLIMB = 0x07C5, FR_CLIMB2 = 0x07D7,
    FR_LADDER_TOP = 0x07E9, FR_CLIMB_FIRE = 0x07FB, FR_JUMP = 0x0879, FR_HURT = 0x089D,
};
/* state word (O_STATE): 100h in the air, 200h on a ladder, 400h getting on or off a ladder at its top,
   low byte = the jump's rising phase (a bit shifted up each frame) */

#define P(o)    V8(PLAYER + (o))
#define PW(o)   V16(PLAYER + (o))

/* half a tile left or right to the ladder's middle */
static uint16_t to_ladder_middle(void)
{
    return -(uint16_t)((PW(O_X) & 0x0F) - 8);
}

/* the controls, from ah (gravity: below 0 in water), input al and state dx; ends by storing dx
   as the new state. Climbing ladders and swimming are not reached by the tests (no ladder or
   water is near enough to a stage's start) */
static void controls(void)
{
    uint16_t cxv;
    if (dh & 4) {                                   /* getting on or off a ladder at its top */
        PW(O_VY) = 0;
        if (--P(O_COUNT) == 0) {
            move_dy = 0x10;
            PW(O_FRAME) = FR_CLIMB;
            if (!(dh & 2)) {                        /* off it, standing on top */
                move_dy = 0xFFF3;
                PW(O_FRAME) = FR_STAND;
                P(O_ANIM) = 0;
            }
        }
        goto set_state;
    }
    if (al & INPUT_UP) {
        bx = PW(O_X);
        di = V16(PW(O_FRAME) + F_TOP) + PW(O_Y);
        uint16_t head = di;
        tile_under();
        di = head;
        if (!(E8(tile_flags + bx) & 1)) {           /* no ladder at the head */
            if (dh & 2) {                           /* climbed out at the top */
                dh = (dh & 0xFD) | 4;
                di = (di & 0xFFF0) + 0x10 - PW(O_Y);
                move_dy = di;
                P(O_COUNT) = 4;
                PW(O_FRAME) = FR_LADDER_TOP;
                goto set_state;
            }
            if ((int8_t)ah <= 0) {                  /* in water: swim up */
                cxv = 0xFFFC;
                cxv = (cxv & 0xFF00) | (uint8_t)(cxv + ah);
                cx = cxv;
                move_dy = cx;
                PW(O_FRAME) = FR_JUMP;
                goto walk;
            }
        } else {                                    /* climb up */
            dx = 0x200;
            cx = to_ladder_middle();
            move_dx = cx;
            PW(O_VY) = 0;
            if (!(al & INPUT_FIRE_HELD)) {
                move_dy = 0xFFFC;
                PW(O_FRAME) = FR_CLIMB;
                if (++P(O_COUNT) & 4) PW(O_FRAME) = FR_CLIMB2;
            }
            goto walk;
        }
    }
    if (al & INPUT_DOWN) {
        bx = PW(O_X);
        di = V16(PW(O_FRAME) + F_BOTTOM) + PW(O_Y);
        tile_under();
        if (E8(tile_flags + bx) & 1) {              /* a ladder under the feet */
            if (!(dh & 2)) {
                cx = to_ladder_middle();
                move_dx = cx;
                PW(O_VY) = 0;
                if (!(dx & 0x1FF)) {                /* standing on it: get on at the top */
                    dx = 0x600;
                    move_dy = 0x0D;
                    P(O_COUNT) = 4;
                    PW(O_FRAME) = FR_LADDER_TOP;
                    goto set_state;
                }
            }
            dx = 0x200;                             /* climb down */
            if (!(al & INPUT_FIRE_HELD)) {
                move_dy = 4;
                PW(O_FRAME) = FR_CLIMB;
                if (++P(O_COUNT) & 4) PW(O_FRAME) = FR_CLIMB2;
            }
            goto walk;
        }
        if (dh & 2) { dx = 0x100; goto airborne; }  /* off the bottom of a ladder */
        if ((int8_t)ah <= 0) {                      /* in water: swim down */
            cx = (uint16_t)(int16_t)(int8_t)ah + 4;
            move_dy = cx;
            PW(O_FRAME) = FR_JUMP;
            goto walk;
        }
    }
    /* jumping */
    if (dx & 0x180) goto airborne;
    if (dl & 0x7F) {                                /* still rising */
        dl <<= 1;
        move_dy = 0xFFF6;
        goto rising;
    }
    if (!(al & INPUT_JUMP)) goto walk;
    if ((dx & 0x200) || (al & INPUT_DOWN)) { dx = 0x100; goto airborne; }
    dx = 0;                                         /* take off: the rise is longer in water */
    cl = ah;
    dl = cl % 9 ? (uint8_t)(1 << (cl % 9 - 1)) : 0;
    move_dy = 0xFFF4;
rising:
    PW(O_VY) = 0;
    if (!(al & INPUT_JUMP_HELD)) {                  /* let go: the rise ends */
        dl = 0x80;
        move_dy = 0xFFFA;
    }
airborne:
    PW(O_FRAME) = FR_JUMP;
    input_bits &= ~INPUT_JUMP;
walk:
    if (al & (INPUT_LEFT | INPUT_RIGHT)) {
        cx = (al & INPUT_RIGHT) ? 2 : 0xFFFE;
        P(O_FACE) = ch;
        if (!(dh & 6)) {
            move_dx = cx;
            if (!(dx & 0x1FF)) {                    /* running on the ground */
                bl = P(O_ANIM) >> 1;
                bx &= 0xFE;
                cx = V16(0x0B23 + bx);
                PW(O_FRAME) = cx;
                if (++P(O_ANIM) >= 0x14) P(O_ANIM) = 4;
            }
        }
    } else {
        P(O_ANIM) = 0;
        if (!(dx & 0x7FF)) {                        /* standing; blinks now and then */
            PW(O_FRAME) = FR_STAND;
            al = anim_tick & 0x3F;
            if (al <= 2) PW(O_FRAME) = FR_BLINK;
        }
    }
set_state:
    PW(O_STATE) = dx;
}

// @lift 3A85 near
/* the player's frame (si = the player, ds = code segment, es = data segment after) */
void update_player(void)
{
    uint16_t sds = ds, sdi = di;
    ds = SEG_CODE0;
    es = SEG_DATA0;
    door_tile = 0;
    si = PLAYER;
    di = PW(O_FRAME);
    move_dx = 0;
    move_dy = 0;

    if (screen_state & 0x80) {                      /* a screen transition */
        if (boss_state & 0x80) {
            bx = 0; cx = 0;
            call_asm(VID_SCROLL);
            goto after_move;
        }
        ax = cam_tile_x; bx = cam_tile_y; cx = cam_x_next; dx = cam_y_next;
        call_far(M16(SEG_CODE0, STAGE_SCROLL + 2), V16(STAGE_SCROLL), 0);
        screen_state = al;
        if (al & 0x80) {
            uint16_t sax = ax, sdx = dx;
            if (al & 0x40) { move_dx = bx; move_dy = cx; }
            call_asm(VID_SCROLL);
            bx = sdx; ax = sax;
            if (ah) {                               /* a new row of tiles to draw */
                uint16_t s2ds = ds, s2es = es, s2si = si;
                cx = SEG_STAGE_BUF;
                es = cx;
                call_far(V16(0x1386), VID_DRAW_TILE, 0);
                ds = s2ds; es = s2es; si = s2si;
            }
            goto after_move;
        }
    }

    if (auto_scroll) {                              /* scrolling down to the player */
        ax = auto_scroll;
        cx = 0xFFF0;
        if (ax & 0x0F) { cx = ax | 0xFFF0; ax &= 0xFFF0; }
        ax += 0x10;
        auto_scroll = ax;
        bx = 0;
        call_asm(VID_SCROLL);
        goto after_move;
    }

    al = input_bits;
    dx = PW(O_STATE);
    bx = PW(O_X);
    di = PW(O_Y);
    tile_under();
    ah = (E8(tile_attr + bx) & 0x0F) - 7;           /* gravity: below 0 in water */
    if (ah & 0x80) {                                /* in water: no jumping, no firing */
        dx &= 0xFE00;
        al &= 0x0F;
    }
    if (P(O_FLAGS) & 0x20) {                        /* hurt */
        P(O_TIMER)++;
        if (P(O_TIMER) & 0x20) P(O_FLAGS) &= 0xDF;  /* over */
        else if (!(P(O_TIMER) & 0x10)) {            /* knocked back */
            move_dx = 2;
            PW(O_FRAME) = FR_HURT;
            PW(O_VX) = 0;
            if (!(P(O_FACE) & 0x80)) move_dx = 0xFFFE;
            goto moved;
        }
    }
    controls();
moved:
    if ((int8_t)ah <= 0) PW(O_FRAME) = FR_JUMP;
    {
        uint16_t input = ax;
        cx = move_dx;
        move_object_x();
        move_dx = cx;
        ax = input;
        uint16_t hit_x = dx;
        uint16_t was = PW(O_STATE);
        bx = move_dx; cx = move_dy;
        move_object_y();
        move_dy = cx;
        ax = was;
        if (!(P(O_FLAGS) & 0x20) && (ax & 0x180) && !(PW(O_STATE) & 0x180)) {
            ax = SND_LAND;                          /* landed */
            play_sound();
        }
        ax = hit_x;
        si = PLAYER;
        if (dh < ah) dh = ah;                       /* the worst damage met */
        if (dh && (dh >= 0x20 || !(P(O_FLAGS) & 0x20)) && !(vid_flags & 8)) {
            ax = SND_HURT;
            play_sound();
            P(O_FLAGS) |= 0x20;
            PW(O_STATE) = 0x100;
            P(O_TIMER) = 0;
            P(O_ENERGY) -= dh;
            if (P(O_ENERGY) & 0x80) P(O_ENERGY) = 0;
        }
        ax = input;
    }
    /* scrolling: keep him in the middle 40h lines, when the stage scrolls up and down */
    bx = 0; cx = 0;
    if (!(screen_state & 1)) {
        di = PW(O_FRAME);
        cx = move_dy + PW(O_Y) + V16(di + F_BOTTOM) - cam_y_next - 0x40;
        if (!(cx & 0x8000)) {
            cx -= 0x40;
            if (cx & 0x8000) {
                if ((int8_t)ah > 0 && !(PW(O_STATE) & 0x7FF)) auto_scroll = cx;
                cx = 0;
            }
        }
        bx = move_dx;
    }
    call_asm(VID_SCROLL);

after_move:
    if ((PW(O_STATE) & 0x400) && PW(O_FRAME) != FR_LADDER_TOP) {
        PW(O_VY) = 0;
        PW(O_STATE) &= 0xFBFF;
    }
    /* draw him: blinking while hurt, the firing frames while fire is held */
    di = FR_HURT;
    int draw = 1;
    if (P(O_FLAGS) & 0x20) {
        if (!(P(O_TIMER) & 1)) draw = 0;
        else if (P(O_TIMER) & 0x10) di = 0xFFFF;
    } else di = 0xFFFF;
    if (draw) {
        if (di == 0xFFFF) {
            di = PW(O_FRAME);
            if (input_bits & INPUT_FIRE_HELD) {
                ax = di;
                if (ax <= 0x07A1) di = FR_STAND_FIRE;
                else if (ax <= FR_LADDER_TOP) di = FR_CLIMB_FIRE;
                else di = ax + 0x12;
            }
        }
        al = 0x40;
        queue_sprite();
    }
    ax = PW(O_X);
    bx = PW(O_Y);
    prev_x = ax;
    prev_y = bx;
    ax += move_dx;
    bx += move_dy;
    PW(O_X) = ax;
    PW(O_Y) = bx;
    di = 0x0BD2;                                    /* his energy bar */
    ch = P(O_ENERGY);
    cl = 3;
    call_far(V16(0x138E), VID_DRAW_BAR, 0);
    di = weapon - 1;
    if (!(di & 0x8000)) {                           /* the weapon's */
        ch = V8(di + 0x1217);
        cl = V8(di + 0x121A);
        di = 0x0BD4;
        call_far(V16(0x138E), VID_DRAW_BAR, 0);
    }
    al = screen_state;
    if (al & 0x80) { set_cf(0); set_zf(0); }
    else {
        dx = door_tile;
        call_far(M16(SEG_CODE0, STAGE_TOUCH + 2), V16(STAGE_TOUCH), 0);
        if (al & 0x20) {                            /* a thing at dx in segment cx blows up */
            set_cf(0); set_zf(0);
            ds = cx;
            si = dx;
            start_explosion();
        } else {
            set_cf(0); set_zf(1);
            screen_state = al;
            V16(STAGE_SCROLL) = bx;                 /* the transition to run */
        }
    }
    di = sdi;
    ds = sds;
}
