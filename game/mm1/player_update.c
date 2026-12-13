/* player_update.c - Mega Man (MM1): the player's frame: screen transitions, the controls
 * (walking, jumping, ladders, swimming), moving him through the map, damage from tiles,
 * scrolling, drawing him and his energy bars, and doors and items.
 *
 * Plain C (docs/CONVERTING.md): mm1_player_frame does the work; update_player (the main loop
 * calls it) is its exact wrapper. The video driver and the stage overlay are still register
 * code: the small vid_* and stage_* helpers call them with their inputs in the registers. */
#include "stage_play.h"

#define walk_frame(i)   V16(0x0B23 + 2 * (i))      /* five steps of his walk */

/* what the controls work on: the input (in water without jump and fire), the pull of the
   tile he is in (below 1: water), the state they change */
typedef struct { uint8_t input; int8_t pull; uint16_t state; } PlayerCtl;

/* ---- the video driver and the overlay ---- */

/* the driver scrolls the picture by (x, y) */
static void vid_scroll(uint16_t x, uint16_t y)
{
#if GAME_LIFT
    bx = x; cx = y;
    call_asm(V16(drv_scroll));
#else
    DRV(drv_scroll, scroll((int16_t)x, (int16_t)y));
#endif
}

/* the driver draws an energy bar: column, units, colour */
static void vid_draw_bar(uint16_t column, uint8_t units, uint8_t colour)
{
#if GAME_LIFT
    di = column; ch = units; cl = colour;
    call_far(V16(drv_bar + 2), V16(drv_bar), 0);
#else
    DRV_ARG(drv_bar, column, bar(column, units, colour));
#endif
}

#if GAME_LIFT
/* The registers the original has when it calls the driver and the overlay, beyond their
   inputs: a driver keeps some of them (the CGA and Tandy ones more than the EGA one), and
   they go on to the next register code and to update_player's return. These set them (the
   rig's: the verifier compares them). */

/* after the moves: ax = the input (al) and the pull (ah), dx = the worst damage met (dh) and
   the floor or ceiling bits (dl), di = his frame, or with the camera held the end of the
   floor scan */
static void moves_regs(const PlayerCtl *c, const Mm1Move *my, uint8_t damage, const Mm1Obj *p)
{
    al = c->input; ah = (uint8_t)c->pull;
    dl = my->hit; dh = damage;
    di = (screen_state & SCREEN_HELD) ? (my->dir ? my->scan.end : my->box) : p->frame;
}

/* after drawing him: what queue_sprite leaves (di = the frame), or di = FR_HURT when he is
   not drawn; then ax, bx = his new place */
static void drawn_regs(const Mm1Queued *q, uint16_t frame, const Mm1Obj *p)
{
    if (frame) { mm1_queue_regs(q); di = frame; }
    else di = FR_HURT;
    ax = p->x; bx = p->y;
}
#endif

/* a screen transition (the overlay's routine at STAGE_SCROLL) takes the camera from the
   player: it says how far to scroll, and the overlay's results go to the driver as they are
   (the scroll, and a row of tiles to draw). 1 if it goes on */
static int stage_screen_change(void)
{
    Mm1Transition t = mm1_stage_scroll();
    screen_state = t.state;
    if (!(t.state & SCREEN_CHANGING)) return 0;
    if (t.state & SCREEN_MOVES_PLAYER) { move_dx = t.right; move_dy = t.down; }
#if GAME_LIFT
    uint16_t sax = ax, sdx = dx;                    /* the overlay's registers go on as they are */
    call_asm(V16(drv_scroll));
    bx = sdx; ax = sax;
    if (ah) {                                       /* a new row of tiles to draw */
        uint16_t sds = ds, ses = es, ssi = si;
        cx = SEG_STAGE_BUF;
        es = cx;
        call_far(V16(drv_map_tile + 2), V16(drv_map_tile), 0);
        ds = sds; es = ses; si = ssi;
    }
#else
    DRV(drv_scroll, scroll((int16_t)t.right, (int16_t)t.down));
    if (t.tile) DRV(drv_map_tile, map_tile(t.tile, t.col, t.row));     /* a new row of tiles to draw */
#endif
    return 1;
}

/* ---- the controls ---- */


/* the move across to the middle of the ladder's column */
static uint16_t to_ladder_middle(const Mm1Obj *p)
{
    return (uint16_t)(8 - (p->x & 0x0F));
}

/* climbing a step up or down a ladder (fire held: not moving) */
static void climb(Mm1Obj *p, uint8_t input, int16_t step)
{
    if (input & INPUT_FIRE_HELD) return;
    move_dy = (uint16_t)step;
    p->frame = FR_CLIMB;
    if (++p->count & 4) p->frame = FR_CLIMB2;
}

/* the controls: ladders (getting on and off at the top over 4 frames, climbing), swimming,
   jumping (higher with jump held; the rise is longer in water... by the pull), walking,
   standing. Ladders and swimming are not reached by the tests (no ladder or water is near
   enough to a stage's start) */
static void player_controls(Mm1Obj *p, PlayerCtl *c)
{
    uint8_t in = c->input, *rise = (uint8_t *)&c->state;   /* the state's low byte */
    Mm1Frame *f = mm1_obj_frame(SEG_CODE0, p);
    if (c->state & STATE_LADDER_TOP) {              /* getting on or off a ladder at its top */
        p->vy = 0;
        if (--p->count == 0) {
            move_dy = 0x10;
            p->frame = FR_CLIMB;
            if (!(c->state & STATE_LADDER)) {       /* off it, standing on top */
                move_dy = (uint16_t)-13;
                p->frame = FR_STAND;
                p->anim = 0;
            }
        }
        return;
    }
    if (in & INPUT_UP) {
        uint16_t head = (uint16_t)(f->top + p->y);
        if (mm1_tiles()->flags[mm1_tile_at(p->x, head)] & TILE_LADDER) {   /* climb up */
            c->state = STATE_LADDER;
            move_dx = to_ladder_middle(p);
            p->vy = 0;
            climb(p, in, -4);
            goto walk;
        }
        if (c->state & STATE_LADDER) {              /* climbed out at the top */
            c->state = (c->state & ~STATE_LADDER) | STATE_LADDER_TOP;
            move_dy = (uint16_t)((head & 0xFFF0) + 0x10 - p->y);
            p->count = 4;
            p->frame = FR_LADDER_TOP;
            return;
        }
        if (c->pull <= 0) {                         /* in water: swim up (the original adds in a byte) */
            move_dy = (uint16_t)(0xFF00 | (uint8_t)(0xFC + c->pull));
            p->frame = FR_JUMP;
            goto walk;
        }
    }
    if (in & INPUT_DOWN) {
        if (mm1_tiles()->flags[mm1_tile_at(p->x, (uint16_t)(f->bottom + p->y))] & TILE_LADDER) {
            if (!(c->state & STATE_LADDER)) {
                move_dx = to_ladder_middle(p);
                p->vy = 0;
                if (!(c->state & (STATE_JUMP | STATE_FALL | STATE_RISE))) {    /* standing on it: get on at the top */
                    c->state = STATE_ON_LADDER;
                    move_dy = 0x0D;
                    p->count = 4;
                    p->frame = FR_LADDER_TOP;
                    return;
                }
            }
            c->state = STATE_LADDER;                /* climb down */
            climb(p, in, 4);
            goto walk;
        }
        if (c->state & STATE_LADDER) { c->state = STATE_JUMP; goto airborne; }   /* off the bottom */
        if (c->pull <= 0) {                         /* in water: swim down */
            move_dy = (uint16_t)(c->pull + 4);
            p->frame = FR_JUMP;
            goto walk;
        }
    }
    /* jumping */
    if (c->state & STATE_AIR) goto airborne;
    if (*rise & STATE_RISE) {                       /* still rising */
        *rise <<= 1;
        move_dy = (uint16_t)-10;
        goto rising;
    }
    if (!(in & INPUT_JUMP)) goto walk;
    if ((c->state & STATE_LADDER) || (in & INPUT_DOWN)) { c->state = STATE_JUMP; goto airborne; }
    {                                               /* take off: the rise is longer the stronger the pull */
        uint8_t n = (uint8_t)c->pull % 9;
        c->state = n ? (uint16_t)(1 << (n - 1)) : 0;
    }
    move_dy = (uint16_t)-12;
rising:
    p->vy = 0;
    if (!(in & INPUT_JUMP_HELD)) {                  /* let go: the rise ends */
        *rise = STATE_FALL;
        move_dy = (uint16_t)-6;
    }
airborne:
    p->frame = FR_JUMP;
    input_bits &= ~INPUT_JUMP;
walk:
    if (in & (INPUT_LEFT | INPUT_RIGHT)) {
        int right = (in & INPUT_RIGHT) != 0;
        p->facing = right ? 0 : 0xFF;
        if (!(c->state & STATE_ON_LADDER)) {
            move_dx = right ? 2 : (uint16_t)-2;
            if (!(c->state & (STATE_JUMP | STATE_FALL | STATE_RISE))) {    /* running on the ground */
                p->frame = walk_frame(p->anim >> 2);
                if (++p->anim >= 0x14) p->anim = 4;
            }
        }
    } else {
        p->anim = 0;
        if (!(c->state & STATE_MOVES)) {            /* standing; blinks now and then */
            p->frame = FR_STAND;
            if ((anim_tick & 0x3F) <= 2) p->frame = FR_BLINK;
        }
    }
}

/* ---- the frame ---- */

/* the frame to draw him with: blinking while hurt (the hurt frame while knocked back), the
   firing frames while fire is held. 0: not drawn this frame */
static uint16_t player_draw_frame(const Mm1Obj *p)
{
    if (p->flags & OBJ_HURT) {
        if (!(p->timer & 1)) return 0;
        if (!(p->timer & 0x10)) return FR_HURT;
    }
    uint16_t frame = p->frame;
    if (input_bits & INPUT_FIRE_HELD) {
        if (frame <= FR_STAND_LAST) frame = FR_STAND_FIRE;
        else if (frame <= FR_LADDER_TOP) frame = FR_CLIMB_FIRE;
        else frame += FRAME_SIZE;
    }
    return frame;
}

/* the controls and the moves: knocked back while hurt; then through the map, landing, the
   damage of the tiles touched, and the scroll (keeping him in the middle 40h lines when the
   stage scrolls up and down: standing on a passage down, that starts a scroll down) */
static void player_move(Mm1Obj *p)
{
    PlayerCtl c = { input_bits, (int8_t)((mm1_tiles()->attr[mm1_tile_at(p->x, p->y)] & ATTR_PULL) - 7), p->state };
    if (c.pull < 0) {                               /* in water: no jumping, no firing */
        c.state &= 0xFE00;
        c.input &= 0x0F;
    }
    int knocked = 0;
    if (p->flags & OBJ_HURT) {
        p->timer++;
        if (p->timer & 0x20) p->flags &= ~OBJ_HURT;    /* over */
        else if (!(p->timer & 0x10)) {              /* knocked back */
            knocked = 1;
            move_dx = (p->facing & 0x80) ? 2 : (uint16_t)-2;
            p->frame = FR_HURT;
            p->vx = 0;
        }
    }
    if (!knocked) {
        player_controls(p, &c);
        p->state = c.state;
    }
    if (c.pull <= 0) p->frame = FR_JUMP;
    Mm1Move mx = mm1_obj_move_x(SEG_CODE0, p, (int16_t)move_dx);
    uint16_t was = p->state;
    Mm1Move my = mm1_obj_move_y(SEG_CODE0, p, (int16_t)move_dx, (int16_t)move_dy, c.pull);
    if (!(p->flags & OBJ_HURT) && (was & STATE_AIR) && !(p->state & STATE_AIR)) {
        mm1_sound_start(SND_LAND);
        sh_sound_at(SND_LAND, p->x);
    }
    uint8_t damage = my.scan.damage < mx.scan.damage ? mx.scan.damage : my.scan.damage;
    god_pit_frame(my.scan.damage >= 0x20 && my.dir > 0 && !my.stopped);    /* a pit? (shared.h) */
    if (damage && (damage >= 0x20 || !(p->flags & OBJ_HURT)) && !(vid_flags & VF_INVINCIBLE) && !god_spared()) {
        mm1_sound_start(SND_HURT);
        sh_sound_at(SND_HURT, p->x);
        p->flags |= OBJ_HURT;
        p->state = STATE_JUMP;
        p->timer = 0;
        p->energy -= damage;
        if (p->energy & 0x80) p->energy = 0;
    }
    uint16_t sx = 0, sy = 0;
    if (!(screen_state & SCREEN_HELD)) {
        sy = (uint16_t)(move_dy + p->y + mm1_obj_frame(SEG_CODE0, p)->bottom - cam_y_next - 0x40);
        if (!(sy & 0x8000)) {
            sy -= 0x40;
            if (sy & 0x8000) {
                if (c.pull > 0 && !(p->state & STATE_MOVES)) auto_scroll = sy;
                sy = 0;
            }
        }
        sx = move_dx;
    }
    REGS(moves_regs(&c, &my, damage, p));
    vid_scroll(sx, sy);
}

/* the player's frame: a screen transition, or a scroll down to him, or the controls and the
   moves; then draw him and his energy bars, and (no transition running) the overlay's doors
   and items. The result says how it ended (PLAYER_*) */
int mm1_player_frame(void)
{
    Mm1Obj *p = mm1_player();
    door_tile = 0;
    move_dx = 0;
    move_dy = 0;
    if ((screen_state & SCREEN_CHANGING) && (boss_state & BOSS_BEATEN)) vid_scroll(0, 0);
    else if ((screen_state & SCREEN_CHANGING) && stage_screen_change()) ;
    else if (auto_scroll) {                         /* scrolling down to the player, 16 lines a frame */
        uint16_t left = auto_scroll, dy = 0xFFF0;
        if (left & 0x0F) { dy = left | 0xFFF0; left &= 0xFFF0; }
        auto_scroll = (uint16_t)(left + 0x10);
        REGS(ax = auto_scroll);                     /* (as the original has it, see moves_regs) */
        vid_scroll(0, dy);
    } else player_move(p);

    if ((p->state & STATE_LADDER_TOP) && p->frame != FR_LADDER_TOP) {
        p->vy = 0;
        p->state &= ~STATE_LADDER_TOP;
    }
    uint16_t frame = player_draw_frame(p);
    Mm1Queued q = { 0 };
    if (frame) q = mm1_sprite_queue(SEG_CODE0, p, frame, QUEUE_ONE);
    prev_x = p->x; prev_y = p->y;
    p->x += move_dx; p->y += move_dy;
    REGS(drawn_regs(&q, frame, p));
    (void)q;
    vid_draw_bar(BAR_ENERGY, p->energy, 3);
    if (weapon != 0) vid_draw_bar(BAR_WEAPON, weapon_energy(weapon - 1), weapon_colour(weapon - 1));
    else REGS(di = 0xFFFF);                         /* (as the original has it: weapon - 1) */
    if (screen_state & SCREEN_CHANGING) return PLAYER_CHANGING;
    Mm1Touched t = mm1_stage_touch(screen_state, door_tile);
    if (t.state & TOUCH_BLOWS_UP) {                 /* the thing at seg:off blows up */
        mm1_explosion_start(M16(t.seg, t.off), M16(t.seg, t.off + 2));
        return PLAYER_BLEW_UP;
    }
    screen_state = t.state;
    stage_scroll_fn = t.transition;                 /* the transition to run */
    return PLAYER_TOUCHED;
}

#if GAME_LIFT
// @lift 3A85 near plain=mm1_player_frame
/* the player's frame. ds, di kept; es = data segment; al = screen_state while a transition
   runs (zf clear); else what the overlay leaves (zf set), or after a blast si = the thing and
   ax as play_sound leaves it */
void update_player(void)
{
    uint16_t sds = ds, sdi = di;
    ds = SEG_CODE0; es = SEG_DATA0;                 /* the register code it calls has these */
    si = PLAYER; di = mm1_player()->frame;
    switch (mm1_player_frame()) {
    case PLAYER_CHANGING: al = screen_state; set_cf(0); set_zf(0); break;
    case PLAYER_BLEW_UP: si = dx; mm1_sound_regs(SND_EXPLODE); break;
    default: set_cf(0); set_zf(1); break;
    }
    di = sdi; ds = sds;
}
#endif /* GAME_LIFT */
