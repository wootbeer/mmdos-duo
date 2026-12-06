/* enemies.c - Mega Man 3: handlers of the ordinary stage enemies (turrets, walkers, falling
 * blocks, a lift). Each runs once a frame with si = its object: the first time it sets the
 * object up from where the stage placed it, after that it draws it, moves it, fires, and
 * takes the player's hits. di and cx come back as they went in. The list runs only objects
 * marked present, so the "not present" exits are never taken. */
#include "actors.h"

/* ---- shared steps ---- */

/* position from where the stage placed it (feet on home_y) and the hit box from frame di;
   ax = the y */
static void place_at_home(void)
{
    ax = obj_home_x(si);
    obj_x(si) = ax;
    ax = obj_home_y(si) - frame_bottom(di);
    obj_y(si) = ax;
    obj_set_box();
}

/* after a hit it blinks: true on the frames it is not drawn */
static int blink_hidden(void)
{
    if (obj_hurt(si) == 0) return 0;
    obj_hurt(si)--;
    return obj_hurt(si) & 1;
}

/* the stage is frozen (door, death, boss intro): flags as the test leaves them */
static int frozen(void)
{
    logic_f(game_state & 0xC0);
    return (game_state & 0xC0) != 0;
}

/* face the player; ax = own x */
static void face_player(void)
{
    obj_facing(si) = 0;
    ax = obj_x(si);
    sub16_f(ax, player_x);
    if (ax >= player_x) obj_facing(si) = 0xFF;
}

static void draw(uint8_t mode) { al = mode; call_asm(ASM_DRAW_OBJECT); }

static void shift_x(uint16_t d) { obj_left(si) += d; obj_x(si) += d; obj_right(si) = add16_f(obj_right(si), d); }
static void shift_y(uint16_t d) { obj_top(si) += d; obj_y(si) += d; obj_bottom(si) = add16_f(obj_bottom(si), d); }

/* it took cl hits: damage from the table for the current weapon; true (cf) when destroyed */
static int hit_by_player(uint16_t table)
{
    bx = table;
    obj_take_damage();
    return get_cf();
}

/* ---- turrets ---- */

#define SHOOTER_FRAMES        0x1E31
#define SPREAD_SHOOTER_FRAMES 0x1E67

/* a turret that opens to fire at the player when he is in front; the spread one fires
   three shots. Only hurt while open. di = its frames */
static void shooter(void)
{
    uint16_t save_di = di, save_cx = cx;
    if (!(obj_flags(si) & OBJ_ACTIVE)) {
        if (!(obj_flags(si) & OBJ_PRESENT)) { logic_f(0); goto out; }
        obj_flags(si) |= OBJ_ACTIVE;
        obj_touch_dmg(si) = 4;
        obj_hp(si) = 15;
        obj_hurt(si) = 0; obj_anim(si) = 0; obj_timer(si) = 0;
        obj_vx(si) = 0;
        obj_kind(si) = 0;
        obj_frame(si) = di;
        place_at_home();
        goto out;
    }
    if (!blink_hidden()) {
        di = obj_frame(si);
        if (obj_timer(si) && obj_anim(si)) {        /* open */
            obj_anim(si)--;
            di += FRAME_SIZE;
        }
        obj_set_box();
        draw(0);
    }
    if (frozen()) goto out;
    if (obj_timer(si)) obj_timer(si)--;
    else face_player();
    ah = 0x80;
    call_asm(ASM_CHECK_HITS);
    if (cl && obj_timer(si) && obj_anim(si))
        if (hit_by_player(obj_frame(si) == SHOOTER_FRAMES ? 0x1994 : 0x199B)) goto out;
    bx = 0x2E; cx = 10; dx = 0; di = 0x24;
    call_asm(ASM_SHOT_IF_FACING);
    if (!get_cf()) goto out;
    obj_anim(si) = 12;                              /* open for 12 frames */
    obj_timer(si) = 20;
    if (obj_frame(si) != SPREAD_SHOOTER_FRAMES) { sub16_f(obj_frame(si), SPREAD_SHOOTER_FRAMES); goto out; }
    int16_t speed = obj_facing(si) & 0x80 ? -8 : 8; /* two more shots, up and down */
    cx = speed; dx = -4; bx = 0x5C; di = 0x24;
    call_asm(ASM_SHOT);
    cx = speed; dx = 4; bx = 0x8A; di = 0x24;
    call_asm(ASM_SHOT);
out:
    cx = save_cx; di = save_di;
}

// @lift 8339 near
/* object type 6: a turret firing three shots */
void spread_shooter_run(void) { uint16_t d = di; di = SPREAD_SHOOTER_FRAMES; shooter(); di = d; }

// @lift 8340 near
/* object type 5: a turret firing one shot */
void shooter_run(void) { uint16_t d = di; di = SHOOTER_FRAMES; shooter(); di = d; }

// @lift 844C near
/* object type 7: a launcher (can't be hurt) that sends a homing shot whenever its slot is free */
void homing_launcher_run(void)
{
    uint16_t save_di = di, save_cx = cx;
    di = 0x1E9D;
    if (!(obj_flags(si) & OBJ_ACTIVE)) {
        if (!(obj_flags(si) & OBJ_PRESENT)) { logic_f(0); goto out; }
        obj_flags(si) |= OBJ_ACTIVE;
        obj_touch_dmg(si) = 0;
        obj_hurt(si) = 0; obj_anim(si) = 0;
        obj_kind(si) = 0;
        obj_frame(si) = di;
        place_at_home();
        goto out;
    }
    di = obj_frame(si);
    if (obj_anim(si) & 2) {                         /* flash after a launch */
        obj_anim(si)--;
        di += FRAME_SIZE;
    }
    draw(0);
    if (frozen()) goto out;
    bx = 0x2E; cx = 8; dx = 8; di = 0x24;
    call_asm(ASM_HOMING_IF_FREE);
out:
    cx = save_cx; di = save_di;
}

// @lift 84B7 near
/* object type 17: a turret that turns its three frames and fires in one of eight directions,
   towards the player */
void aiming_turret_run(void)
{
    uint16_t save_di = di, save_cx = cx;
    di = 0x2101;
    if (!(obj_flags(si) & OBJ_ACTIVE)) {
        if (!(obj_flags(si) & OBJ_PRESENT)) { logic_f(0); goto out; }
        obj_flags(si) |= OBJ_ACTIVE;
        obj_touch_dmg(si) = 0;
        obj_hurt(si) = 0; obj_anim(si) = 2;
        obj_kind(si) = 0;
        obj_frame(si) = di;
        place_at_home();
        goto out;
    }
    /* frames 2, 1, 0 in turn as anim counts 2, 1, 0 */
    di = FRAME_SIZE;
    if (--obj_anim(si) != 0) {
        di += FRAME_SIZE;
        if (obj_anim(si) != 1) { obj_anim(si) = 2; di = 0; }
    }
    di += obj_frame(si);
    draw(0);
    if (frozen()) goto out;
    {
        int8_t step_x = 8, step_y = 8;
        uint16_t dist_x = player_x - obj_x(si), dist_y = player_y - obj_y(si);
        if (dist_x & 0x8000) { step_x = -8; dist_x = -dist_x; }
        if (dist_y & 0x8000) { step_y = -8; dist_y = -dist_y; }
        if ((dist_x >> 1) >= dist_y) step_y = 0;            /* mostly level */
        else if ((dist_y >> 1) >= dist_x) step_x = 0;       /* mostly up or down */
        cx = (int16_t)step_x;
        ax = dx = (int16_t)step_y;
    }
    bx = 0x2E; di = 0x36;
    call_asm(ASM_SHOT_IF_FREE);
out:
    cx = save_cx; di = save_di;
}

/* ---- throwers of bouncing shots ---- */

#define THROWER_FRAMES        0x1F2D
#define TURNING_THROWER_FRAMES 0x1F75

/* throws a bouncing shot whenever the slot is free; the turning one faces the player. di = frames */
static void thrower(void)
{
    uint16_t save_di = di, save_cx = cx;
    if (!(obj_flags(si) & OBJ_ACTIVE)) {
        if (!(obj_flags(si) & OBJ_PRESENT)) { logic_f(0); goto out; }
        obj_flags(si) |= OBJ_ACTIVE;
        obj_frame(si) = di;
        obj_touch_dmg(si) = 2;
        obj_hp(si) = 1;
        obj_kind(si) = 0;
        obj_timer(si) = 0; obj_hurt(si) = 0;
        place_at_home();
        goto out;
    }
    if (!blink_hidden()) {
        di = obj_frame(si) + 2 * FRAME_SIZE;        /* throwing */
        if (obj_timer(si) == 0) {                   /* or idle, two frames */
            di -= FRAME_SIZE;
            if (++obj_anim(si) & 4) di -= FRAME_SIZE;
        }
        draw(0);
    }
    if (frozen()) goto out;
    if (obj_timer(si)) obj_timer(si)--;
    else if (obj_frame(si) == TURNING_THROWER_FRAMES) {
        ax = player_x - obj_x(si);
        obj_facing(si) = ah;
    }
    ah = 0x80;
    call_asm(ASM_CHECK_HITS);
    if (cl && hit_by_player(0x19B0)) goto out;
    if (obj_frame(si) == THROWER_FRAMES) { cx = 10; dx = -4; }
    else { cx = 3; dx = -10; }
    bx = 0x2E; di = 0x36;
    call_asm(ASM_BOUNCER_IF_FREE);
    if (get_cf()) obj_timer(si) = 10;
out:
    cx = save_cx; di = save_di;
}

// @lift 8565 near
/* object type 10: throws bouncing shots straight ahead */
void thrower_run(void) { uint16_t d = di; di = THROWER_FRAMES; thrower(); di = d; }

// @lift 856C near
/* object type 11: throws bouncing shots high, facing the player */
void turning_thrower_run(void) { uint16_t d = di; di = TURNING_THROWER_FRAMES; thrower(); di = d; }

// @lift 951F near
/* object type 24: a platform going up and down between the top and bottom of its area */
void vertical_lift_run(void)
{
    uint16_t save_di = di, save_cx = cx;
    di = 0x1F1B;
    if (!(obj_flags(si) & OBJ_ACTIVE)) {
        if (!(obj_flags(si) & OBJ_PRESENT)) { logic_f(0); goto out; }
        obj_flags(si) |= OBJ_ACTIVE | OBJ_SOLID;
        obj_vy(si) = -2;
        obj_touch_dmg(si) = 4;
        obj_frame(si) = di;
        ax = obj_home_x(si);
        obj_x(si) = ax;
        ax = obj_home_y(si) - frame_bottom(di);
        obj_y(si) = ax;
        if (ax <= obj_area_top(si)) obj_vy(si) = -obj_vy(si);
        obj_set_box();
        goto out;
    }
    di = obj_frame(si);
    draw(0x80);
    if (frozen()) goto out;
    ax = obj_vy(si);
    shift_y(ax);
    ax = obj_bottom(si);
    if (ax > obj_area_top(si) && ax < obj_area_bottom(si)) { set_cf(1); set_zf(0); goto out; }
    obj_vy(si) = -obj_vy(si);                       /* turn at either end */
    set_cf(obj_vy(si) != 0); set_zf(obj_vy(si) == 0);
out:
    cx = save_cx; di = save_di;
}

/* ---- blocks that fall when the player is near ---- */

/* a block placed on a map tile goes away if the tile changed (it was broken); false then */
static int tile_still_there(void)
{
    if (!(obj_flags(si) & OBJ_TOUCHED)) return 1;
    bx = obj_map_pos(si);
    al = M8(es, bx + 0x400);
    if (al == obj_tile(si)) return 1;
    obj_flags(si) &= 0x3F;
    logic_f(obj_flags(si));
    return 0;
}

// @lift 97E9 near
/* table 799h, type 0: a block that shakes for a few frames, then falls until it lands on
   solid ground (thudding if on screen) and crumbles away */
void falling_block_run(void)
{
    uint16_t save_di = di, save_cx = cx;
    if (!(obj_flags(si) & OBJ_ACTIVE)) {
        if (!(obj_flags(si) & OBJ_PRESENT)) { logic_f(0); goto out; }
        if (!tile_still_there()) goto out;
        obj_flags(si) |= OBJ_ACTIVE;
        obj_anim(si) = 0;
        obj_vx(si) = 0; obj_vy(si) = 0;
        obj_kind(si) = 7;
        obj_touch_dmg(si) = 0;
        di = 0x1B61;
        obj_frame(si) = di;
        ax = obj_home_x(si);
        obj_x(si) = ax;
        ax = obj_home_y(si) - 8;
        obj_y(si) = ax;
        obj_set_box();
        goto out;
    }
    di = obj_frame(si);
    draw(0);
    dx = cpu.flags | 0xF002;                        /* dl bit 0: it is on screen */
    if (frozen()) goto out;
    al = obj_anim(si);
    if (al != 4) {                                  /* shaking (0-3), crumbling (5 on) */
        obj_anim(si)++;
        if (!(al & 1)) { logic_f(0); goto out; }
        obj_frame(si) += FRAME_SIZE;
        di = obj_frame(si);
        obj_set_box();
        if (al < 0x0B) { set_cf(1); set_zf(0); goto out; }
        obj_flags(si) &= 0x7F;                      /* last frame shown: gone */
        logic_f(obj_flags(si));
        goto out;
    }
    uint16_t on_screen = dx;
    cx = 0; ah = 0xFF;
    probe_x_lo = -4; probe_x_hi = 4;
    call_asm(ASM_MOVE_X);
    shift_x(cx);
    bx = cx; cx = 0; ah = 0xFF;
    probe_y_lo = -15; probe_y_hi = 15;
    call_asm(ASM_MOVE_Y);
    uint8_t landed = dl;
    dx = on_screen;
    int stop = landed != 0;
    if (!stop) {                                    /* or the tile at its feet is a stopper */
        bx = obj_x(si); di = obj_y(si);
        call_asm(ASM_MAP_AT);
        ah = M8(es, bx + 0x300) & 0x0F;
        stop = ah != 0x0F;
    }
    if (stop) {
        obj_anim(si)++;
        if (dl & 1) { ax = 0x0B; call_asm(ASM_PLAY_SOUND); }
    }
    shift_y(cx);
out:
    cx = save_cx; di = save_di;
}

/* a block that drops when the player comes near, bounces once and crumbles. di = frames */
static void bouncing_block(void)
{
    uint16_t save_di = di, save_cx = cx;
    if (!(obj_flags(si) & OBJ_ACTIVE)) {
        if (!(obj_flags(si) & OBJ_PRESENT)) { logic_f(0); goto out; }
        if (!tile_still_there()) goto out;
        obj_flags(si) |= OBJ_ACTIVE;
        obj_anim(si) = 0;
        obj_timer(si) = 1;                          /* the first landing bounces */
        obj_vy(si) = 0;
        obj_kind(si) = 4;
        obj_touch_dmg(si) = 1;
        obj_frame(si) = di;
        ax = obj_home_y(si) - 8;
        obj_y(si) = ax;
        ax = obj_home_x(si);
        obj_x(si) = ax;
        obj_set_box();
        goto out;
    }
    di = obj_frame(si);
    draw(0);
    dx = cpu.flags | 0xF002;                        /* dl bit 0: it is on screen */
    if (frozen()) goto out;
    al = obj_anim(si);
    if (al != 4) {
        obj_anim(si)++;
        if (!(al & 1)) { logic_f(0); goto out; }
        obj_frame(si) += FRAME_SIZE;
        di = obj_frame(si);
        obj_set_box();
        if (al < 4) { set_cf(1); set_zf(0); goto out; }
        if (al >= 0x0B) {
            obj_flags(si) &= 0x7F;
            logic_f(obj_flags(si));
            goto out;
        }
    } else {
        uint16_t on_screen = dx;
        bx = 0; cx = 0; ah = 1;
        probe_y_lo = -15; probe_y_hi = 15;
        call_asm(ASM_MOVE_Y);
        uint8_t landed = dl;
        dx = on_screen;
        if (!landed) obj_timer(si) = 0;
        else {
            obj_vy(si) = bx;
            if (!(obj_timer(si) & 1)) {
                bx = cx;
                obj_vy(si) = 0;
                obj_anim(si)++;
                if (dl & 1) { ax = 0x0B; call_asm(ASM_PLAY_SOUND); }
            }
        }
        shift_y(bx);
    }
    ah = 0;
    call_asm(ASM_CHECK_HITS);                       /* hurts the player on touch */
out:
    cx = save_cx; di = save_di;
}

// @lift 98E5 near
/* table 799h, type 1: a dropping block */
void bouncing_block_a_run(void) { uint16_t d = di; di = 0x1BCD; bouncing_block(); di = d; }

// @lift 98EC near
/* table 799h, type 2: a dropping block */
void bouncing_block_b_run(void) { uint16_t d = di; di = 0x1C39; bouncing_block(); di = d; }

// @lift 98F3 near
/* table 799h, type 3: a dropping block */
void bouncing_block_c_run(void) { uint16_t d = di; di = 0x1CA5; bouncing_block(); di = d; }

/* ---- walkers ---- */

#define SHOOTING_WALKER_FRAMES 0x2095
#define WALKER_B_FRAMES        0x1DFB
#define WALKER_A_FRAMES        0x1D11

/* map attributes of the tile at map index i (es = map) */
static uint8_t tile_attr(uint16_t i)
{
    bl = M8(es, i + 0x400);
    return M8(es, bx + 0x100);
}

/* walks along, turns at walls and edges it can't climb, hops up single steps. The shooting one
   also fires along the ground. di = frames, al = touch damage, bl = hit points */
static void walker(void)
{
    uint16_t save_di = di, save_cx = cx;
    if (!(obj_flags(si) & OBJ_ACTIVE)) {
        if (!(obj_flags(si) & OBJ_PRESENT)) goto fire;
        obj_flags(si) |= OBJ_ACTIVE;
        obj_touch_dmg(si) = al;
        obj_hp(si) = bl;
        obj_kind(si) = 4;
        obj_anim(si) = 0; obj_timer(si) = 0; obj_hurt(si) = 0;
        obj_state(si) = 0; obj_vx(si) = 0; obj_vy(si) = 0;
        obj_frame(si) = di;
        place_at_home();
        goto out;
    }
    if (!blink_hidden()) {
        di = obj_frame(si) + 3 * FRAME_SIZE;        /* firing */
        if (obj_timer(si) == 0) {
            di -= FRAME_SIZE;                       /* in the air */
            if (!(obj_state(si) & ST_AIR)) {        /* walking: three frames */
                obj_anim(si)++;
                di -= FRAME_SIZE;
                if (!(obj_anim(si) & 2)) {
                    di -= FRAME_SIZE;
                    if (obj_anim(si) & 4) di += 2 * FRAME_SIZE;
                }
            }
        }
        draw(0);
    }
    if (frozen()) goto fire;
    if (obj_timer(si)) { obj_timer(si)--; goto hits; }
    if (obj_state(si) & ST_AIR) goto move;
    {
        /* look at the ground ahead: the tile in front of its feet and three further */
        ax = obj_facing(si) & 0x80 ? -1 : 1;
        bx = obj_x(si); di = obj_bottom(si);
        call_asm(ASM_MAP_AT);
        di += ax;
        if (tile_attr(di) & 4) goto step_up;        /* a wall right in front */
        di += 3 * ax;
        if (tile_attr(di) & 4) {                    /* a wall further on: jump if it is a step */
            di -= map_width;
            if (!(tile_attr(di) & 0x30)) goto jump;
            goto turn;
        }
        di -= 3 * ax;
        di += map_width;
        if (tile_attr(di) & 4) goto move;           /* ground under the next step */
        goto turn;                                  /* an edge */
step_up:
        di -= map_width;
        if (tile_attr(di) & 0x30) goto move;
        di += ax;
        if (!(tile_attr(di) & 0x30)) goto move;
        di -= map_width;
        if (tile_attr(di) & 0x30) goto move;
        di += ax;
        if (tile_attr(di) & 0x30) goto move;
jump:
        obj_state(si) |= ST_AIR;
        obj_vy(si) = -15;
        goto hits;
turn:
        obj_facing(si) = ~obj_facing(si);
        goto hits;
    }
move:
    cx = obj_facing(si) & 0x80 ? -4 : 4;
    ah = 2;
    probe_x_lo = -6; probe_x_hi = 6;
    call_asm(ASM_MOVE_X);
    shift_x(cx);
    if (dl) obj_facing(si) = ~obj_facing(si);
    bx = cx; cx = 0; ah = 2;
    probe_y_lo = -15; probe_y_hi = 15;
    call_asm(ASM_MOVE_Y);
    shift_y(cx);
    if (dl) obj_state(si) = 0;                      /* landed */
hits:
    ah = 0x80;
    call_asm(ASM_CHECK_HITS);
    if (cl) {
        face_player();
        uint16_t table = obj_frame(si) == SHOOTING_WALKER_FRAMES ? 0x19D3
                       : obj_frame(si) == WALKER_B_FRAMES ? 0x198D : 0x197F;
        if (hit_by_player(table)) goto out;
    }
fire:
    if (obj_frame(si) != SHOOTING_WALKER_FRAMES) { sub16_f(obj_frame(si), SHOOTING_WALKER_FRAMES); goto out; }
    if (obj_state(si) & ST_AIR) { logic_f(1); goto out; }
    bx = 0x2E; cx = 8; dx = 0; di = 0x48;
    call_asm(ASM_SHOT_IF_LEVEL);
    if (get_cf()) obj_timer(si) = 10;
out:
    cx = save_cx; di = save_di;
}

// @lift 99DA near
/* object type 16: a walker that fires along the ground when the player is level with it */
void shooting_walker_run(void) { uint16_t d = di; di = SHOOTING_WALKER_FRAMES; al = 8; bl = 10; walker(); di = d; }

// @lift 99E5 near
/* object type 4: a walker */
void walker_b_run(void) { uint16_t d = di; di = WALKER_B_FRAMES; al = 6; bl = 3; walker(); di = d; }

// @lift 99F0 near
/* object type 1: a walker (the code at 9B11 is the inside of this one, not a routine) */
void walker_a_run(void) { uint16_t d = di; di = WALKER_A_FRAMES; al = 6; bl = 5; walker(); di = d; }

// @lift 9C12 near
/* object type 0: sits still until the player enters its area, then leaps at him; leaps
   again while falling if he is above it */
void ambusher_run(void)
{
    uint16_t save_di = di, save_cx = cx;
    di = 0x1B2B;
    if (!(obj_flags(si) & OBJ_ACTIVE)) {
        if (!(obj_flags(si) & OBJ_PRESENT)) { logic_f(0); goto out; }
        obj_flags(si) |= OBJ_ACTIVE;
        obj_frame(si) = di;
        obj_touch_dmg(si) = 2;
        obj_hp(si) = 10;
        obj_anim(si) = 0;
        obj_vx(si) = 0; obj_vy(si) = 0;
        obj_kind(si) = 6;
        obj_state(si) = 0;
        obj_timer(si) = 0; obj_hurt(si) = 0;
        place_at_home();
        goto out;
    }
    if (!blink_hidden()) {
        di = obj_frame(si);
        if (obj_state(si) & ST_AIR) {               /* rising, then falling */
            di += FRAME_SIZE;
            if ((int16_t)obj_vy(si) <= 0) di += FRAME_SIZE;
        }
        draw(0x80);
    }
    if (frozen()) goto out;
    cx = 0; dx = 0;
    ax = player_x;
    if (ax > obj_area_left(si) && ax < obj_area_right(si)) {
        bx = player_y;
        if (bx > obj_area_top(si) && bx < obj_area_bottom(si)
            && (!(obj_state(si) & ST_AIR) || (bx < obj_top(si) && (int16_t)obj_vy(si) >= 3))) {
            obj_state(si) = ST_AIR;                 /* leap */
            dx = -9;
            cx = 4;
            obj_facing(si) = 0;
            if (ax < obj_x(si)) { cx = -4; obj_facing(si) = 0xFF; }
        }
    }
    {
        uint16_t leap = dx;
        ah = 1;
        probe_x_lo = -4; probe_x_hi = 4;
        call_asm(ASM_MOVE_X);
        shift_x(cx);
        bx = cx; cx = leap; ah = 1;
        probe_y_lo = -9; probe_y_hi = 3;
        call_asm(ASM_MOVE_Y);
        shift_y(cx);
    }
    ah = 0x80;
    call_asm(ASM_CHECK_HITS);
    if (!cl) { logic_f(0); goto out; }
    if (!(obj_state(si) & ST_AIR)) { logic_f(0); goto out; }      /* only hurt in the air */
    face_player();
    hit_by_player(0x1978);
out:
    cx = save_cx; di = save_di;
}
