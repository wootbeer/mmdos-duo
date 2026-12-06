/* robot_masters.c - Mega Man 3: the eight boss handlers. The boss is object slot 0 (si =
 * 0x2805), its shots the next slots. Each frame: draw it (blinking after a hit) and its energy
 * bar, then unless the stage is frozen, move, attack and take the player's hits. When its energy
 * runs out the boss and its shots vanish and the stage goes to the boss-beaten state. di and cx
 * come back as they went in. */
#include "actors.h"

#define BOSS_FRAMES     0x1107
#define BOSS_BAR        0x0BF5          /* energy bar position */

/* ---- shared steps ---- */

static void place_at_home(void)
{
    ax = obj_home_x(si);
    obj_x(si) = ax;
    ax = obj_home_y(si) - frame_bottom(di);
    obj_y(si) = ax;
    obj_set_box();
}

static int blink_hidden(void)
{
    if (obj_hurt(si) == 0) return 0;
    obj_hurt(si)--;
    return obj_hurt(si) & 1;
}

static int frozen(void)
{
    logic_f(game_state & 0xC0);
    return (game_state & 0xC0) != 0;
}

static void face_player(void)
{
    obj_facing(si) = 0;
    ax = obj_x(si);
    sub16_f(ax, player_x);
    if (ax >= player_x) obj_facing(si) = 0xFF;
}

static void draw_bar(uint8_t style)
{
    di = BOSS_BAR;
    ch = obj_hp(si);
    cl = style;
    call_asm(draw_bar_ptr);
}

static void shift_x(uint16_t d) { obj_left(si) += d; obj_x(si) += d; obj_right(si) = add16_f(obj_right(si), d); }
static void shift_y(uint16_t d) { obj_top(si) += d; obj_y(si) += d; obj_bottom(si) = add16_f(obj_bottom(si), d); }

/* facing-signed speed */
static uint16_t ahead(int16_t v) { return obj_facing(si) & 0x80 ? -v : v; }

/* the set-up shared by most of them */
static void boss_setup(uint8_t kind, uint8_t touch, uint8_t timer)
{
    obj_flags(si) |= OBJ_ACTIVE;
    obj_kind(si) = kind;
    obj_touch_dmg(si) = touch;
    obj_hp(si) = 0x20;
    obj_anim(si) = 0;
    obj_timer(si) = timer;
    obj_state(si) = 0;
    obj_hurt(si) = 0;
    obj_vx(si) = 0;
    obj_vy(si) = 0;
    obj_frame(si) = di;
}

/* the boss is beaten: it and its shots vanish, scrolling stops, the stage goes to the
   boss-beaten state */
static void boss_defeated(void)
{
    for (int k = 0; k < 8; k++) obj_flags(OBJ_LIST + k * OBJ_SIZE) = 0;
    door_state = 0x20;
    ax = 0;
    scroll_step_x = 0; scroll_step_y = 0;
    walk_step_x = 0; walk_step_y = 0;
    boss_bar_skip = 0;
    game_state = 0x81;
    set_cf(0); set_zf(1);
}

/* take the player's hits (damage table bx); beaten when its energy is gone */
static void take_hits(uint16_t table)
{
    ah = 0x80;
    call_asm(ASM_CHECK_HITS);
    if (!cl) { logic_f(0); return; }
    bx = table;
    obj_take_damage();
    if (get_cf()) boss_defeated();
}

/* a random 0-3 from the top bits of a new random number, in ax */
static uint16_t rand4(void)
{
    call_asm(0x5F0A);
    ax = ax >> 14;
    return ax;
}

/* start a jump: up at 10-13, forward at 4-7 */
static void jump_at_random(void)
{
    obj_state(si) = ST_AIR;
    ax = -(rand4() + 10);
    obj_vy(si) = ax;
    ax = ahead(rand4() + 4);
    obj_vx(si) = ax;
}

/* fly with the jump's speed, gravity pulls */
static void jump_move(void)
{
    cx = obj_vx(si);
    probe_x_lo = -10; probe_x_hi = 10;
    call_asm(ASM_MOVE_X);                   /* ah as it is */
    shift_x(cx);
    bx = 0; cx = 0; ah = 1;
    probe_y_lo = -12; probe_y_hi = 12;
    call_asm(ASM_MOVE_Y);
    shift_y(cx);
}

/* the next slot (its shot) is still busy */
static int shot_busy(void) { return V8(si + OBJ_SIZE + 0x0D) & 0xC0; }

/* far enough off the middle of the screen to wind up an attack: true when x - camera
   is outside lo..hi */
static int outside_view(int16_t lo, int16_t hi)
{
    ax = obj_x(si) - camera_x;
    return (int16_t)ax < lo || (int16_t)ax > hi;
}

// @lift 8638 near
/* object type 27: walks to and fro; on reaching a wall it turns, drops a row of five shots
   from above and waits; a forward shot as the wait ends. Can't be hurt while waiting */
void boss_rain_run(void)
{
    uint16_t save_di = di, save_cx = cx;
    di = BOSS_FRAMES;
    if (!(obj_flags(si) & OBJ_ACTIVE)) {
        if (!(obj_flags(si) & OBJ_PRESENT)) { logic_f(0); goto out; }
        obj_flags(si) |= OBJ_ACTIVE;
        obj_kind(si) |= 8;
        obj_touch_dmg(si) = 6;
        obj_hp(si) = 0x20;
        obj_anim(si) = 0;
        obj_timer(si) = 0x3C;
        obj_hurt(si) = 0;
        obj_vx(si) = 0; obj_vy(si) = 0;
        obj_frame(si) = di;
        place_at_home();
        goto out;
    }
    if (!blink_hidden()) {
        di = obj_frame(si);
        if (obj_timer(si)) {                        /* waiting: two frames */
            if (obj_timer(si) & 2) di += FRAME_SIZE;
        } else {                                    /* walking: three */
            di += 3 * FRAME_SIZE;
            obj_anim(si)++;
            if (!(obj_anim(si) & 2)) {
                di -= FRAME_SIZE;
                if (obj_anim(si) & 4) di += 2 * FRAME_SIZE;
            }
        }
        obj_set_box();
        al = 0; call_asm(ASM_DRAW_OBJECT);
    }
    draw_bar(3);
    if (frozen()) goto out;
    if (obj_timer(si)) {
        if (--obj_timer(si) == 0) {
            cx = ahead(12); dx = 0; bx = 0x2E; di = 0x5A;
            call_asm(ASM_SHOT2_IF_FREE);
        }
    } else {
        cx = ahead(6);
        ah = 2;
        probe_x_lo = -10; probe_x_hi = 10;
        call_asm(ASM_MOVE_X);
        shift_x(cx);
        int wall = dl != 0;
        if (!wall && (obj_flags(si) & OBJ_TOUCHED)) { obj_flags(si) &= ~OBJ_TOUCHED; wall = 1; }
        if (wall) {
            obj_facing(si) = ~obj_facing(si);
            obj_timer(si) = 0x28;
            ax = ahead(0x30);
            dx = obj_y(si) - 0x80;
            cx = obj_x(si) + ax;
            bx = 0x5C; di = 0x1185;
            call_asm(ASM_DROP_SHOT);
            for (int k = 0; k < 4; k++) {
                cx += ax; bx += OBJ_SIZE;
                call_asm(ASM_DROP_SHOT);
            }
            ax = 9; call_asm(ASM_PLAY_SOUND);
            goto out;
        }
    }
    ah = 0x80;
    call_asm(ASM_CHECK_HITS);
    if (!cl) { logic_f(0); goto out; }
    if (obj_timer(si)) { set_zf(0); set_cf(0); goto out; }
    bx = 0x19E8;
    obj_take_damage();
    if (get_cf()) boss_defeated();
out:
    cx = save_cx; di = save_di;
}

/* the four that jump about at random and, between jumps, sometimes wind up and fire:
   wind_up = the wait before, fire_at = the timer value that fires, attack = how */
enum { FIRE_LEVEL, FIRE_ONE, FIRE_THREE };
static void boss_jumper(uint8_t wind_up, uint8_t fire_at, int attack, uint16_t table)
{
    uint16_t save_di = di, save_cx = cx;
    di = BOSS_FRAMES;
    if (!(obj_flags(si) & OBJ_ACTIVE)) {
        if (!(obj_flags(si) & OBJ_PRESENT)) { logic_f(0); goto out; }
        boss_setup(0x0D, 2, 0);
        place_at_home();
        goto out;
    }
    if (!blink_hidden()) {
        di = obj_frame(si) + FRAME_SIZE;            /* in the air */
        if (!(obj_state(si) & ST_AIR)) {
            di -= FRAME_SIZE;                       /* standing */
            if (obj_timer(si)) {
                di += 2 * FRAME_SIZE;               /* winding up */
                if (obj_timer(si) < 10) di += FRAME_SIZE;   /* firing */
            }
        }
        obj_set_box();
        al = 0; call_asm(ASM_DRAW_OBJECT);
    }
    draw_bar(3);
    if (frozen()) goto out;
    if (!(obj_state(si) & ST_AIR)) {
        face_player();
        if (obj_timer(si)) {
            obj_timer(si)--;
            if (obj_timer(si) > fire_at) { set_cf(0); set_zf(0); goto out; }
            if (obj_timer(si) != fire_at) goto hits;
            switch (attack) {
            case FIRE_LEVEL:                        /* along the ground if the player is level */
                di = 0x48; bx = 0x2E; cl = 0xC8;
                call_asm(ASM_SHOT3_IF_LEVEL);
                break;
            case FIRE_ONE:
                cx = ahead(12); dx = 0; bx = 0x2E; di = 0x48;
                call_asm(ASM_SHOT2_IF_FREE);
                break;
            case FIRE_THREE: {                      /* a fan: level, then two slower ones */
                cx = ahead(10); dx = 0; bx = 0x2E; di = 0x48;
                call_asm(ASM_SHOT2_IF_FREE);
                ax = (int16_t)cx >> 2;
                cx -= ax;
                uint16_t slower = ax;
                dx = -1; bx += OBJ_SIZE; di = 0x48;
                call_asm(ASM_SHOT2);
                ax = slower;
                cx -= ax;
                dx = -2; bx += OBJ_SIZE; di = 0x48;
                call_asm(ASM_SHOT2);
                break;
            }
            }
            goto hits;
        }
        if (!shot_busy()) {
            call_asm(0x5F0A);
            al &= 7;
            if (al < 5) {
                obj_timer(si) = wind_up;
                if (!outside_view(0x1E, 0x122)) obj_timer(si) = 0;
            }
        }
        obj_vx(si) = 0;
        if ((++obj_anim(si) & 3) == 0) jump_at_random();
    }
    jump_move();
hits:
    take_hits(table);
out:
    cx = save_cx; di = save_di;
}

// @lift 87EA near
/* object type 28: jumps about; fires along the ground when the player is level with it */
void boss_jumper_a_run(void) { boss_jumper(0x0E, 10, FIRE_LEVEL, 0x19EF); }

// @lift 8BE6 near
/* object type 30: jumps about; fires one shot ahead */
void boss_jumper_b_run(void) { boss_jumper(0x0E, 10, FIRE_ONE, 0x19FD); }

// @lift 8DCC near
/* object type 31: jumps about; fires a fan of three shots */
void boss_jumper_c_run(void) { boss_jumper(0x14, 0x10, FIRE_THREE, 0x1A04); }

// @lift 8FD7 near
/* object type 32: as type 30 with another damage table */
void boss_jumper_d_run(void) { boss_jumper(0x0E, 10, FIRE_ONE, 0x1A0B); }

// @lift 89C4 near
/* object type 29: jumps about; at the top of a jump it may stop in the air and throw a spray of
   seven bouncing shots */
void boss_sprayer_run(void)
{
    uint16_t save_di = di, save_cx = cx;
    di = BOSS_FRAMES;
    if (!(obj_flags(si) & OBJ_ACTIVE)) {
        if (!(obj_flags(si) & OBJ_PRESENT)) { logic_f(0); goto out; }
        boss_setup(0x0D, 2, 0);
        place_at_home();
        goto out;
    }
    if (!blink_hidden()) {
        di = obj_frame(si) + 2 * FRAME_SIZE;        /* winding up */
        if (obj_timer(si) < 10) {
            di += FRAME_SIZE;                       /* throwing */
            if (obj_timer(si) == 0) {
                di -= 2 * FRAME_SIZE;               /* in the air */
                if (!(obj_state(si) & ST_AIR)) di -= FRAME_SIZE;    /* standing */
            }
        }
        obj_set_box();
        al = 0; call_asm(ASM_DRAW_OBJECT);
    }
    draw_bar(3);
    if (frozen()) goto out;
    if (obj_timer(si)) {
        obj_timer(si)--;
        if (obj_timer(si) > 10) { set_cf(0); set_zf(0); goto out; }
        if (obj_timer(si) == 10) {
            static const int16_t spray[7] = { 8, 5, 2, 1, -1, -2, -4 };
            cx = spray[0]; dx = -6; bx = 0x2E; di = 0x48;
            call_asm(ASM_BOUNCER);
            for (int k = 1; k < 7; k++) {
                cx = spray[k]; bx += OBJ_SIZE; di = 0x48;
                call_asm(ASM_BOUNCER);
            }
        }
        goto hits;
    }
    if (obj_state(si) & ST_AIR) {
        if (obj_vy(si) == 0 && !shot_busy()) {      /* at the top of the jump */
            call_asm(0x5F0A);
            al &= 7;
            if (al < 5 && !outside_view(0x28, 0x118)) {
                obj_timer(si) = 0x0E;
                goto hits;
            }
        }
    } else {
        face_player();
        obj_vx(si) = 0;
        if ((++obj_anim(si) & 3) == 0) jump_at_random();
    }
    jump_move();
hits:
    take_hits(0x19F6);
out:
    cx = save_cx; di = save_di;
}

// @lift 91BD near
/* object type 33: runs at the player, turning when it gets past him or hits a wall, and now and
   then fires three shots */
void boss_runner_run(void)
{
    uint16_t save_di = di, save_cx = cx;
    di = 0x10D1;
    if (!(obj_flags(si) & OBJ_ACTIVE)) {
        if (!(obj_flags(si) & OBJ_PRESENT)) { logic_f(0); goto out; }
        boss_setup(8, 8, 0);
        ax = obj_home_x(si);
        obj_x(si) = ax;
        ax = obj_home_y(si) - 0x1F;
        obj_y(si) = ax;
        obj_set_box();
        goto out;
    }
    if (!blink_hidden()) {
        di = obj_frame(si);                         /* four running frames */
        al = ++obj_anim(si) & 0x0C;
        if (al) {
            di += FRAME_SIZE;
            if (al != 4) {
                di += FRAME_SIZE;
                if (al != 8) di += FRAME_SIZE;
            }
        }
        obj_set_box();
        al = 0; call_asm(ASM_DRAW_OBJECT);
    }
    draw_bar(3);
    if (frozen()) goto out;
    ax = player_x - obj_x(si);
    if (obj_hurt(si) || (int16_t)ax > 0x48 || (int16_t)ax < -0x48) {
        cl = ah & 0x80 ? 0xFF : 0;                  /* turn to the player unless close */
        obj_facing(si) = cl;
    }
    if (!(obj_anim(si) & 3)) {
        if (obj_timer(si) == 0 && !shot_busy()) obj_timer(si) = 12;
        cx = ahead(6);
        probe_x_lo = -10; probe_x_hi = 10;
        call_asm(ASM_MOVE_X);                       /* ah as it is */
        shift_x(cx);
        if (dl) obj_facing(si) = ~obj_facing(si);
    }
    if (obj_timer(si) && --obj_timer(si) == 8) {
        ax = 10; call_asm(ASM_PLAY_SOUND);
        cx = ahead(12); dx = 0; bx = 0x2E; di = 0x48;
        call_asm(ASM_SHOT_IF_FREE);
        ax = (int16_t)cx >> 2;
        cx -= ax;
        dx = 2; bx += OBJ_SIZE; di = 0x48;
        call_asm(ASM_SHOT);
        dx = -2; bx += OBJ_SIZE; di = 0x48;
        call_asm(ASM_SHOT);
    }
    take_hits(0x1A12);
out:
    cx = save_cx; di = save_di;
}

// @lift 9364 near
/* object type 34: hovers, bobbing, and drops shots from four points in turn; when beaten the
   first time it comes back for a second round with full energy */
void boss_twin_run(void)
{
    uint16_t save_di = di, save_cx = cx;
    di = 0x10D1;
    if (!(obj_flags(si) & OBJ_ACTIVE)) {
        if (!(obj_flags(si) & OBJ_PRESENT)) { logic_f(0); goto out; }
        boss_setup(8, 8, 0);
        place_at_home();
        /* the four drop points start staggered */
        obj_timer(OBJ_LIST + 1 * OBJ_SIZE) = 0x3C;
        obj_timer(OBJ_LIST + 2 * OBJ_SIZE) = 0x0F;
        obj_timer(OBJ_LIST + 3 * OBJ_SIZE) = 0x1E;
        obj_timer(OBJ_LIST + 4 * OBJ_SIZE) = 0x2D;
        goto out;
    }
    if (!blink_hidden()) {
        di = obj_frame(si) + 2 * FRAME_SIZE;        /* second round */
        if (obj_timer(si) == 0) {
            di -= FRAME_SIZE;
            if (obj_hp(si) >= 0x10) di -= FRAME_SIZE;
        }
        obj_set_box();
        al = 0; call_asm(ASM_DRAW_OBJECT);
    }
    draw_bar(obj_timer(si) == 0 ? 1 : 3);
    if (frozen()) goto out;
    obj_facing(si) = 0;
    ax = player_x - obj_x(si);
    if (ax & 0x8000) obj_facing(si) = 0xFF;
    cx = ++obj_anim(si) & 0x20 ? -1 : 1;            /* bob */
    shift_y(cx);
    for (int k = 1; k <= 4; k++) obj_timer(OBJ_LIST + k * OBJ_SIZE)--;
    {
        static const int16_t drop_x[4] = { -0x70, 0x78, -0x40, 0x48 };
        uint16_t r = rand4();
        int k;
        for (k = 0; k < 4; k++) {
            cx = drop_x[k];
            dx = k & 1 ? 0xFFFA - r : 6 + r;
            bx = (k + 1) * OBJ_SIZE;
            if (V8(bx + si + 0x26) == 0) break;     /* this point's turn */
        }
        if (k < 4) {
            ax = 10; call_asm(ASM_PLAY_SOUND);
            di = 0x48;
            call_asm(ASM_FALLER);
        }
    }
    ah = 0x80;
    call_asm(ASM_CHECK_HITS);
    if (!cl) { logic_f(0); goto out; }
    bx = obj_timer(si) == 0 ? 0x1A19 : 0x1A20;
    obj_take_damage();
    if (!get_cf()) goto out;
    ax = 9; call_asm(ASM_PLAY_SOUND);
    obj_hp(si) = 0x20;
    obj_timer(si)++;
    if (obj_timer(si) < 2) { set_cf(1); set_zf(0); goto out; }
    boss_defeated();
out:
    cx = save_cx; di = save_di;
}
