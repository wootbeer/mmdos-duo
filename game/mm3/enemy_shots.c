/* enemy_shots.c - Mega Man 3: what the robots fire (A7BB-ADA7).
 *
 * The spawners put a shot in the object slot at si + bx (the shooter's own followers in the
 * object list), with frames di + the shooter's frames, cx = vx and dx = vy (except where
 * said). They return cf set if the shot went out; cf clear when the slot was busy or the
 * player was not where the shooter looks.
 * The movers are the shots' object handlers (si = the shot). */
#include "level_objects.h"

/* the slot at si + bx is in use: cf clear (and zf clear, from the test) */
static int slot_busy(void)
{
    if (!(OB8(si + bx, O_FLAGS) & 0xC0)) return 0;
    set_zf(0); set_cf(0);
    return 1;
}

/* is the player on the side the shooter faces? (with the flags of the test) */
static int player_ahead(void)
{
    ax = player_x - ME16(O_X);
    ah ^= ME8(O_FACING);
    flags_logic(ah);
    return !(ah & 0x80);
}

/* within 18h pixels of the shooter's height? */
static int player_level_near(void)
{
    ax = ME16(O_TOP) - 0x18;
    flags_cmp(ax, player_y);
    if (ax >= player_y) return 0;
    ax = ME16(O_BOTTOM) + 0x18;
    flags_cmp(ax, player_y);
    return ax > player_y;
}

/* the new shot's box, as its own object (8143h works on si) */
static void child_set_box(void)
{
    si += bx;
    call_asm(OBJ_SET_BOX);
    set_cf(si < bx);
    si -= bx;
    set_zf(si == 0);
}

/* the common part: a shot of handler h, flags or'ed in, frames di + the shooter's,
   at the shooter's position, facing ch, speed cx/dx */
static void shot_common(uint16_t handler, uint8_t flags, uint8_t kind, uint8_t damage)
{
    uint16_t o = si + bx;
    OB16(o, O_HANDLER) = handler;
    OB8(o, O_FLAGS) |= flags;
    OB8(o, O_KIND) = kind;
    OB8(o, O_DAMAGE) = damage;
    di += ME16(O_FRAMES);
    OB16(o, O_FRAMES) = di;
    OB16(o, O_X) = ME16(O_X);
    ax = ME16(O_Y);
    OB16(o, O_Y) = ax;
}

// @lift A7EE near
/* a straight shot (handler AA85h) */
void shot_place(void)
{
    uint16_t o = si + bx;
    OB8(o, O_TIMER) = 0x14;
    OB8(o, O_FACING) = ch;
    OB16(o, O_VX) = cx;
    OB16(o, O_VY) = dx;
    shot_common(0xAA85, 0xC0, 0, 2);
    child_set_box();
    set_cf(1);
}

// @lift A7E8 near
/* shot_place if the slot is free */
void shot_place_if_free(void)
{
    if (!slot_busy()) shot_place();
}

// @lift A7BB near
/* fire a straight shot ahead if the player is in front and overlaps the shooter's height
   (cx is turned round for a shooter facing left) */
void shot_fire_ahead(void)
{
    if (slot_busy()) return;
    if (!player_ahead()) { set_cf(0); return; }
    ax = ME16(O_TOP);
    flags_cmp(ax, player_bottom);
    if (ax >= player_bottom) { set_cf(0); return; }
    ax = ME16(O_BOTTOM);
    flags_cmp(ax, player_top);
    if (ax <= player_top) { set_cf(0); return; }
    if (ME8(O_FACING) & 0x80) cx = -cx;
    shot_place();
}

// @lift A861 near
/* a straight shot of two frames (OF_FLASHING) */
void shot_place_flashing(void)
{
    uint16_t o = si + bx;
    OB8(o, O_TIMER) = 0x14;
    OB8(o, O_FACING) = ch;
    OB16(o, O_VX) = cx;
    OB16(o, O_VY) = dx;
    shot_common(0xAA85, 0xC8, 0, 2);
    child_set_box();
    set_cf(1);
}

// @lift A85B near
/* not reached by the tests */
/* shot_place_flashing if the slot is free */
void shot_place_flashing_if_free(void)
{
    if (!slot_busy()) shot_place_flashing();
}

// @lift A828 near
/* fire a flashing shot ahead if the player is in front and within 18h of the shooter's height */
void shot_fire_ahead_near(void)
{
    if (slot_busy()) return;
    if (!player_ahead() || !player_level_near()) { set_cf(0); return; }
    if (ME8(O_FACING) & 0x80) cx = -cx;
    shot_place_flashing();
}

// @lift A89B near
/* not reached by the tests */
/* a falling flashing shot (vy 10) at cx, dx with frames di (not relative); no result in cf */
void shot_drop_at(void)
{
    uint16_t o = si + bx;
    OB16(o, O_HANDLER) = 0xAA85;
    OB8(o, O_FLAGS) |= 0xC8;
    OB8(o, O_KIND) = 0;
    OB8(o, O_FACING) = 0;
    OB8(o, O_DAMAGE) = 4;
    OB8(o, O_TIMER) = 0x14;
    OB16(o, O_FRAMES) = di;
    OB16(o, O_X) = cx;
    OB16(o, O_Y) = dx;
    OB16(o, O_VX) = 0;
    OB16(o, O_VY) = 10;
    child_set_box();
}

// @lift A8CE near
/* launch a hovering mine (handler AB0Dh, flags cl, lives 50 frames) if the player is in
   front and within 18h of the shooter's height */
void shot_hover_launch(void)
{
    if (slot_busy()) return;
    if (!player_ahead() || !player_level_near()) { set_cf(0); return; }
    uint16_t o = si + bx;
    OB16(o, O_HANDLER) = 0xAB0D;
    OB8(o, O_FLAGS) = cl;
    OB8(o, O_KIND) = 2;
    OB16(o, O_VX) = 0;
    OB8(o, O_DAMAGE) = 2;
    OB8(o, O_HURT) = 0x32;
    OB8(o, O_TIMER) = 0x14;
    OB8(o, O_FACING) = 0;
    di += ME16(O_FRAMES);
    OB16(o, O_FRAMES) = di;
    OB16(o, O_X) = ME16(O_X);
    ax = ME16(O_Y);
    OB16(o, O_Y) = ax;
    child_set_box();
    set_cf(1);
}

// @lift A934 near
/* fire a homing shot (handler AB95h, 60 frames, remembers where it started) if the player
   is inside the shooter's area */
void shot_spread(void)
{
    if (slot_busy()) return;
    ax = ME16(O_XMIN);
    flags_cmp(ax, player_x);
    if (ax > player_x) { set_cf(0); return; }
    ax = ME16(O_XMAX);
    flags_cmp(ax, player_x);
    if (ax < player_x) { set_cf(0); return; }
    ax = ME16(O_YMIN);
    flags_cmp(ax, player_y);
    if (ax > player_y) { set_cf(0); return; }
    ax = ME16(O_YMAX);
    flags_cmp(ax, player_y);
    if (ax < player_y) { set_cf(0); return; }
    uint16_t o = si + bx;
    OB8(o, O_HURT) = 0x3C;
    OB8(o, O_TIMER) = 0x14;
    OB16(o, O_XMIN) = ME16(O_X);
    OB16(o, O_YMIN) = ME16(O_Y);
    OB8(o, O_FACING) = ch;
    OB16(o, O_VX) = cx;
    OB16(o, O_VY) = dx;
    shot_common(0xAB95, 0xC0, 6, 2);
    child_set_box();
    set_cf(1);
}

// @lift A9A2 near
/* fire a bouncing shot (handler AC35h) towards the player: cx, dx are made to point at it */
void shot_aimed(void)
{
    if (slot_busy()) return;
    uint16_t o = si + bx;
    OB8(o, O_ANIM) = 0x1E;
    OB8(o, O_TIMER) = 3;
    if (ME16(O_X) >= player_x) cx = -cx;
    OB16(o, O_VX) = cx;
    if (ME16(O_Y) >= player_y) dx = -dx;
    OB16(o, O_VY) = dx;
    shot_common(0xAC35, 0xC0, 0, 2);
    child_set_box();
    set_cf(1);
}

// @lift A9F9 near
/* fire a falling shot (handler ACC7h) ahead */
void shot_bouncer(void)
{
    if (ME8(O_FACING) & 0x80) cx = -cx;
    uint16_t o = si + bx;
    OB8(o, O_ANIM) = 0x1E;
    OB8(o, O_TIMER) = 3;
    OB16(o, O_STATE) = 0;
    OB8(o, O_FACING) = ch;
    OB16(o, O_VX) = cx;
    OB16(o, O_VY) = dx;
    shot_common(0xACC7, 0xC0, 4, 2);
    child_set_box();
    set_cf(1);
}

// @lift A9F3 near
/* shot_bouncer if the slot is free */
void shot_bouncer_if_free(void)
{
    if (!slot_busy()) shot_bouncer();
}

// @lift AA44 near
/* not reached by the tests */
/* lob a shot (handler AD36h, 60 frames, vy -15) from cx pixels across the shooter's home,
   8 above it; dx = vx and dh its facing. No result in cf. */
void shot_lob(void)
{
    uint16_t o = si + bx;
    OB16(o, O_HANDLER) = 0xAD36;
    OB8(o, O_FLAGS) |= 0xC0;
    OB8(o, O_KIND) = 4;
    OB8(o, O_DAMAGE) = 4;
    OB8(o, O_TIMER) = 0x3C;
    OB16(o, O_STATE) = 0;
    di += ME16(O_FRAMES);
    OB16(o, O_FRAMES) = di;
    cx += ME16(O_HOME_X);
    OB16(o, O_X) = cx;
    ax = ME16(O_HOME_Y) - 8;
    OB16(o, O_Y) = ax;
    OB8(o, O_FACING) = dh;
    OB16(o, O_VX) = dx;
    OB16(o, O_VY) = 0xFFF1;
    child_set_box();
}

/* ---- the shots' handlers ---- */

/* a shot slot not in flight: count `field` down while OF_PRESENT, then free the slot */
static void shot_idle(int field)
{
    if (!(ME8(O_FLAGS) & OF_PRESENT)) { flags_logic(0); return; }
    if (--ME8(field)) { set_zf(0); set_cf(0); return; }
    ME8(O_FLAGS) &= 0x3F;
    flags_logic(ME8(O_FLAGS));
}

/* the shot is gone (off screen, hit a wall, time up) */
static void shot_gone(void)
{
    ME8(O_FLAGS) &= 0x7F;
    flags_logic(ME8(O_FLAGS));
}

// @lift AA85 near
/* straight shot: flies at vx, vy until it leaves the screen or hits something */
void shot_straight_move(void)
{
    uint16_t sdi = di, scx = cx;
    if (!(ME8(O_FLAGS) & OF_ACTIVE)) {
        shot_idle(O_TIMER);
        goto out;
    }
    di = ME16(O_FRAMES);
    if (ME8(O_FLAGS) & OF_FLASHING) {
        if (++ME8(O_ANIM) & 2) di += FRAME;
    }
    al = 0;
    spr_queue();
    if (!get_cf()) goto gone;
    cx = ME16(O_VX);
    ah = 2;
    move_x_lo = -12;
    move_x_hi = 12;
    call_asm(MOVE_X);
    obj_shift_x();
    if (dl) goto gone;
    bx = cx;
    cx = ME16(O_VY);
    ah ^= 2;
    move_y_lo = -15;
    move_y_hi = 15;
    call_asm(MOVE_Y);
    obj_shift_y();
    if (dl) goto gone;
    ah = 0;
    call_asm(OBJ_HITS);
    goto out;
gone:
    shot_gone();
out:
    cx = scx; di = sdi;
}

// @lift AB0D near
/* hovering mine: four frames (three when flashing), drifts across after the player for
   O_HURT frames */
void shot_hover_move(void)
{
    uint16_t sdi = di, scx = cx;
    if (!(ME8(O_FLAGS) & OF_ACTIVE)) {
        shot_idle(O_TIMER);
        goto out;
    }
    di = ME16(O_FRAMES);
    uint8_t f = ++ME8(O_ANIM) & 3;
    di += f * FRAME;
    if (f == 3 && (ME8(O_FLAGS) & OF_FLASHING)) di -= 2 * FRAME;
    al = 0x80;
    spr_queue();
    if (!get_cf()) goto gone;
    if (--ME8(O_HURT) == 0) goto gone;
    cx = 1;
    ME8(O_FACING) = 0;
    ax = player_x;
    if (ax < ME16(O_X)) {
        cx = -1;
        ME8(O_FACING) = 0xFF;
    }
    ah = 2;
    move_x_lo = -6;
    move_x_hi = 6;
    call_asm(MOVE_X);
    obj_shift_x();
    ah = 0;
    call_asm(OBJ_HITS);
    goto out;
gone:
    shot_gone();
out:
    cx = scx; di = sdi;
}

// @lift AB95 near
/* not reached by the tests */
/* homing shot: one pixel a frame towards the player, and for its last 30 frames back to
   where it started */
void shot_homing_move(void)
{
    uint16_t sdi = di, scx = cx;
    if (!(ME8(O_FLAGS) & OF_ACTIVE)) {
        shot_idle(O_TIMER);
        goto out;
    }
    di = ME16(O_FRAMES);
    al = 0x80;
    spr_queue();
    if (!get_cf()) goto gone;
    if (--ME8(O_HURT) == 0) goto gone;
    int going_back = ME8(O_HURT) < 0x1E;
    cx = 1;
    ME8(O_FACING) = 0;
    ax = going_back ? ME16(O_XMIN) : player_x;
    if (ax < ME16(O_X)) {
        cx = -1;
        ME8(O_FACING) = 0xFF;
    }
    ah = 0;
    move_x_lo = -4;
    move_x_hi = 4;
    call_asm(MOVE_X);
    obj_shift_x();
    bx = cx;
    cx = 1;
    ax = going_back ? ME16(O_YMIN) : player_y;
    if (ax < ME16(O_Y)) cx = -1;
    ah = 0;
    move_y_lo = -4;
    move_y_hi = 4;
    call_asm(MOVE_Y);
    obj_shift_y();
    ah = 0;
    call_asm(OBJ_HITS);
    goto out;
gone:
    shot_gone();
out:
    cx = scx; di = sdi;
}

// @lift AC35 near
/* ricochet: bounces off walls, floors and ceilings O_TIMER times */
void shot_ricochet_move(void)
{
    uint16_t sdi = di, scx = cx, v;
    if (!(ME8(O_FLAGS) & OF_ACTIVE)) {
        shot_idle(O_ANIM);
        goto out;
    }
    di = ME16(O_FRAMES);
    ax = ME16(O_VX) ^ ME16(O_VY);
    ME8(O_FACING) = ah;
    al = 0;
    spr_queue();
    if (!get_cf()) goto gone;

    cx = v = ME16(O_VX);
    move_x_lo = -12;
    move_x_hi = 12;
    call_asm(MOVE_X);
    obj_shift_x();
    cx = v;
    if (dl) {
        if (--ME8(O_TIMER) == 0) goto gone;
        cx = -cx;
    }
    ME16(O_VX) = cx;

    bx = 0;
    cx = v = ME16(O_VY);
    move_y_lo = -12;
    move_y_hi = 12;
    call_asm(MOVE_Y);
    obj_shift_y();
    cx = v;
    if (dl) {
        if (--ME8(O_TIMER) == 0) goto gone;
        cx = -cx;
    }
    ME16(O_VY) = cx;
    ah = 0;
    call_asm(OBJ_HITS);
    goto out;
gone:
    shot_gone();
out:
    cx = scx; di = sdi;
}

// @lift ACC7 near
/* falling shot: flies across at vx and falls; gone when it lands */
void shot_falling_move(void)
{
    uint16_t sdi = di, scx = cx;
    if (!(ME8(O_FLAGS) & OF_ACTIVE)) {
        shot_idle(O_ANIM);
        goto out;
    }
    di = ME16(O_FRAMES);
    al = 0;
    spr_queue();
    if (!get_cf()) goto gone;
    cx = ME16(O_VX);
    move_x_lo = -8;
    move_x_hi = 8;
    call_asm(MOVE_X);
    obj_shift_x();
    bx = cx;
    cx = 0;
    ah = 1;
    move_y_lo = -15;
    move_y_hi = 8;
    call_asm(MOVE_Y);
    obj_shift_y();
    if (dl & 4) goto gone;
    ah = 0;
    call_asm(OBJ_HITS);
    goto out;
gone:
    shot_gone();
out:
    cx = scx; di = sdi;
}

// @lift AD36 near
/* not reached by the tests */
/* lobbed shot: flies through walls across, falls, its frame from its vertical speed;
   gone (slot freed) when it lands */
void shot_lob_move(void)
{
    uint16_t sdi = di, scx = cx;
    if (!(ME8(O_FLAGS) & OF_ACTIVE)) {
        flags_logic(0);
        goto out;
    }
    di = ME16(O_FRAMES);
    int16_t vy = ME16(O_VY);
    if (vy > -8 && vy < 8) {
        di += FRAME;
        if (vy > -4) {
            di += FRAME;
            if (vy > 4) di += FRAME;
        }
    }
    al = 0;
    spr_queue();
    if (!get_cf()) goto gone;
    cx = ME16(O_VX);
    obj_shift_x();
    bx = cx;
    cx = 0;
    ah = 1;
    move_y_lo = -15;
    move_y_hi = 15;
    call_asm(MOVE_Y);
    obj_shift_y();
    if (dl & 4) goto gone;
    ah = 0;
    call_asm(OBJ_HITS);
    goto out;
gone:
    ME8(O_FLAGS) &= 0x3F;
    flags_logic(ME8(O_FLAGS));
out:
    cx = scx; di = sdi;
}
