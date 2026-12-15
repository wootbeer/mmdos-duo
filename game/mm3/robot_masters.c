/* robot_masters.c - Mega Man 3: the eight boss handlers: the six Robot Masters (Bit Man, Shark
 * Man, Wave Man, Oil Man, Blade Man, Torch Man), then Wily's castle's last two, the Doc Bot
 * (DOCBOT.VFR) and Dr. Wily's machine (DOCWILLE.VFR). The castle fights the six again first.
 * The boss is in object slot 0, its shots in the slots after it. */
#include "enemy.h"

#define BOSS_FRAMES     0x1107
#define BOSS2_FRAMES    0x10D1          /* the Doc Bot's and Wily's */
#define BOSS_HEALTH     0x20
#define BOSS_BAR        0x0BF5          /* the energy bar's screen column */
#define BOSS_SHOTS      8               /* the boss's slot and its shots' */
#define BITMAN_DROPS    0x1185          /* Bit Man's drops (not after the boss's frames) */
/* damage tables */
#define BITMAN_DAMAGE   0x19E8
#define SHARKMAN_DAMAGE 0x19EF
#define WAVEMAN_DAMAGE  0x19F6
#define OILMAN_DAMAGE   0x19FD
#define BLADEMAN_DAMAGE 0x1A04
#define TORCHMAN_DAMAGE 0x1A0B
#define DOCBOT_DAMAGE   0x1A12
#define WILY_DAMAGE     0x1A19          /* the first round; the second: */
#define WILY2_DAMAGE    0x1A20
#define SOUND_BOSS_BEATEN 9             /* also Bit Man's drops falling, and Wily's second round */

/* ---- shared steps ---- */

/* the energy bar (register code: the video driver), in a style */
static void boss_bar(const Mm3Obj *o, uint8_t style)
{
    vid_draw_bar(BOSS_BAR, o->health, style);
}

/* the box from frame anim and draw it, unless it blinks after a hit; then its energy bar */
static void boss_draw(Mm3Obj *o, uint16_t anim, int hidden, uint8_t bar)
{
    if (!hidden) {
        obj_box(o, anim);
        obj_draw(o, anim, 0);
    }
    boss_bar(o, bar);
}

/* the set-up shared by most of them (ax = its y, from obj_place_home) */
static void boss_setup(Mm3Obj *o, uint16_t frames, uint8_t phys, uint8_t damage)
{
    o->flags |= OBJ_ACTIVE;
    o->phys = phys;
    o->damage = damage;
    o->health = BOSS_HEALTH;
    o->step = 0;
    o->count = 0;
    o->state = 0;
    o->timer = 0;
    o->vx = 0;
    o->vy = 0;
    o->anim = frames;
}

/* the boss is beaten: it and its shots vanish, the scripted moves stop, and the stage goes to
   the boss-beaten state (ax = 0, as the original leaves it) */
static int boss_defeated(void)
{
    for (int k = 0; k < BOSS_SHOTS; k++) stage_obj(k)->flags = 0;
    door_state = DOOR_BOSS_BEATEN;
    REGS(ax = 0);
    auto_scroll_x = 0; auto_scroll_y = 0;
    auto_move_dx = 0; auto_move_dy = 0;
    boss_bar_skip = 0;
    player_status = STATUS_DOOR;
    return ENDED(0, 1);
}

/* take the player's hits (damage table); beaten when its energy is gone */
static int boss_hits(Mm3Obj *o, uint16_t table)
{
    uint8_t hits = enemy_touched(o, TOUCH_SHOOTABLE);
    if (!hits) return ENDED_TEST(0);
    if (enemy_damage(o, table, hits)) return boss_defeated();
    return ENDED_BY_STEP;
}

/* a random 0-3, from the top bits of a new random number (left in ax) */
static uint16_t random4(void)
{
    uint16_t r = enemy_random() >> 14;
    REGS(ax = r);
    return r;
}

/* start a jump at random: up at 10-13, forward at 4-7 (ax = the x speed) */
static void boss_jump_start(Mm3Obj *o)
{
    o->state = STATE_ENEMY_AIR;
    o->vy = (int16_t)-(random4() + 10);
    o->vx = ahead(o, (int16_t)(random4() + 4));
    REGS(ax = (uint16_t)o->vx);
}

/* fly with the jump's speed, gravity pulls */
static void boss_jump_move(Mm3Obj *o)
{
    move_reach_x(-10, 10);
    Mm3Move m = enemy_move_x(o, o->vx);
    obj_step_x(o, m.move);
    move_reach_y(-12, 12);
    m = enemy_move_y(o, 0, 0, 1);
    obj_step_y(o, m.move);
}

/* its shot's slot (the next) is still busy */
static int shot_busy(const Mm3Obj *o) { return (obj_after(o, SLOT(1))->flags & SHOT_FLAGS) != 0; }

/* far enough off the middle of the view to wind up an attack: x - the view outside lo..hi
   (ax = x - the view) */
static int outside_view(const Mm3Obj *o, int16_t lo, int16_t hi)
{
    uint16_t a = o->x - view_x;
    REGS(ax = a);
    return (int16_t)a < lo || (int16_t)a > hi;
}

/* a new random number: 1 five times in eight (al = its low three bits, as the original) */
static int random_five_in_eight(void)
{
    uint8_t r = enemy_random() & 7;
    REGS(al = r);
    return r < 5;
}

/* ---- the bosses ---- */

/* Bit Man: walks to and fro; on reaching a wall it turns, drops a row of five shots from above and
   waits (count); a flashing shot ahead as the wait ends. Can't be hurt while waiting */
static int bitman_frame(Mm3Obj *o)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        o->flags |= OBJ_ACTIVE;
        o->phys |= PHYS_PLATFORMS;
        o->damage = 6;
        o->health = BOSS_HEALTH;
        o->step = 0;
        o->count = 0x3C;
        o->timer = 0;
        o->vx = 0; o->vy = 0;
        o->anim = BOSS_FRAMES;
        obj_place_home(o, BOSS_FRAMES);
        return ENDED_BY_STEP;
    }
    int hidden = enemy_blinks(o);
    uint16_t anim = o->anim;
    if (!hidden) {
        if (o->count) {                             /* waiting: two frames */
            if (o->count & 2) anim += FRAME_SIZE;
        } else {                                    /* walking: three */
            anim += 3 * FRAME_SIZE;
            o->step++;
            if (!(o->step & 2)) {
                anim -= FRAME_SIZE;
                if (o->step & 4) anim += 2 * FRAME_SIZE;
            }
        }
    }
    boss_draw(o, anim, hidden, 3);
    if (enemies_held()) return ENDED_HELD;
    if (o->count) {
        if (--o->count == 0) shot_put_flashing_if_free_charged(o, SLOT(1), ahead(o, 12), 0, SHOT_ANIM(5));
    } else {
        move_reach_x(-10, 10);
        Mm3Move m = enemy_move_x(o, ahead(o, 6));
        obj_step_x(o, m.move);
        int wall = m.hit != 0;
        if (!wall && (o->flags & OBJ_TOUCHED)) { o->flags &= ~OBJ_TOUCHED; wall = 1; }
        if (wall) {
            o->facing = ~o->facing;
            o->count = 0x28;
            int16_t apart = ahead(o, 0x30);
            REGS(ax = (uint16_t)apart);             /* (as the original has it) */
            uint16_t x = o->x, y = o->y - 0x80;
            for (int k = 0; k < 5; k++) {
                x += apart;
                shot_drop_charged(o, SLOT(k + 2), x, y, BITMAN_DROPS);
            }
            enemy_sound(SOUND_BOSS_BEATEN);
            sh_sound_at(SOUND_BOSS_BEATEN, o->x);
            return ENDED_BY_STEP;
        }
    }
    uint8_t hits = enemy_touched(o, TOUCH_SHOOTABLE);
    if (!hits) return ENDED_TEST(0);
    if (o->count) return ENDED(0, 0);
    if (enemy_damage(o, BITMAN_DAMAGE, hits)) return boss_defeated();
    return ENDED_BY_STEP;
}

#if GAME_LIFT
// @lift 8638 near plain=bitman_frame
/* object type 27: Bit Man. si = the object; cx, di kept */
void boss_bitman_run(void) { ENEMY_RUN(bitman_frame(obj_at(si))); }
#endif /* GAME_LIFT */

/* Shark Man, Oil Man, Blade Man and Torch Man: the four that jump about at random and, between
   jumps, sometimes wind up and fire: wind_up = the wait before, fire_at = the count that fires,
   attack = how */
enum { FIRE_LEVEL, FIRE_ONE, FIRE_THREE };
static int jumper_frame(Mm3Obj *o, uint8_t wind_up, uint8_t fire_at, int attack, uint16_t table)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        boss_setup(o, BOSS_FRAMES, PHYS_PLATFORMS | PHYS_GRAVITY | PHYS_CONVEYORS, 2);
        obj_place_home(o, BOSS_FRAMES);
        return ENDED_BY_STEP;
    }
    int hidden = enemy_blinks(o);
    uint16_t anim = o->anim + FRAME_SIZE;           /* in the air */
    if (!(o->state & STATE_ENEMY_AIR)) {
        anim -= FRAME_SIZE;                         /* standing */
        if (o->count) {
            anim += 2 * FRAME_SIZE;                 /* winding up */
            if (o->count < 10) anim += FRAME_SIZE;  /* firing */
        }
    }
    boss_draw(o, anim, hidden, 3);
    if (enemies_held()) return ENDED_HELD;
    if (!(o->state & STATE_ENEMY_AIR)) {
        obj_face_player(o);
        if (o->count) {
            o->count--;
            if (o->count > fire_at) return ENDED(0, 0);
            if (o->count == fire_at) {
                switch (attack) {
                case FIRE_LEVEL:                    /* a flashing mine, if the player is level */
                    mine_launch_charged(o, SLOT(1), SHOT_FLAGS | OBJ_FLASHING, SHOT_ANIM(4));
                    break;
                case FIRE_ONE:
                    shot_put_flashing_if_free_charged(o, SLOT(1), ahead(o, 12), 0, SHOT_ANIM(4));
                    break;
                case FIRE_THREE: {                  /* a fan: level, then two slower ones */
                    int16_t speed = ahead(o, 10);
                    shot_put_flashing_if_free_charged(o, SLOT(1), speed, 0, SHOT_ANIM(4));
                    int16_t slower = speed >> 2;
                    speed -= slower;
                    REGS(ax = (uint16_t)slower);
                    shot_put_flashing_charged(o, SLOT(2), speed, -1, SHOT_ANIM(4));
                    speed -= slower;
                    REGS(ax = (uint16_t)slower);
                    shot_put_flashing_charged(o, SLOT(3), speed, -2, SHOT_ANIM(4));
                    break;
                }
                }
            }
            return boss_hits(o, table);
        }
        if (!shot_busy(o) && random_five_in_eight()) {
            o->count = wind_up;
            if (!outside_view(o, 0x1E, 0x122)) o->count = 0;
        }
        o->vx = 0;
        if ((++o->step & 3) == 0) boss_jump_start(o);
    }
    boss_jump_move(o);
    return boss_hits(o, table);
}

#if GAME_LIFT
// @lift 87EA near plain=boss_sharkman_run_frame
/* object type 28: Shark Man. Jumps about; drops a mine when the player is level with it */
void boss_sharkman_run(void) { ENEMY_RUN(jumper_frame(obj_at(si), 0x0E, 10, FIRE_LEVEL, SHARKMAN_DAMAGE)); }

// @lift 8BE6 near plain=boss_oilman_run_frame
/* object type 30: Oil Man. Jumps about; fires one shot ahead */
void boss_oilman_run(void) { ENEMY_RUN(jumper_frame(obj_at(si), 0x0E, 10, FIRE_ONE, OILMAN_DAMAGE)); }

// @lift 8DCC near plain=boss_blademan_run_frame
/* object type 31: Blade Man. Jumps about; fires a fan of three shots */
void boss_blademan_run(void) { ENEMY_RUN(jumper_frame(obj_at(si), 0x14, 0x10, FIRE_THREE, BLADEMAN_DAMAGE)); }

// @lift 8FD7 near plain=boss_torchman_run_frame
/* object type 32: Torch Man. As Oil Man, with another damage table */
void boss_torchman_run(void) { ENEMY_RUN(jumper_frame(obj_at(si), 0x0E, 10, FIRE_ONE, TORCHMAN_DAMAGE)); }
#endif /* GAME_LIFT */

/* Wave Man: jumps about; at the top of a jump it may stop in the air and throw a spray of seven
   falling shots */
static int waveman_frame(Mm3Obj *o)
{
    static const int16_t spray[7] = { 8, 5, 2, 1, -1, -2, -4 };
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        boss_setup(o, BOSS_FRAMES, PHYS_PLATFORMS | PHYS_GRAVITY | PHYS_CONVEYORS, 2);
        obj_place_home(o, BOSS_FRAMES);
        return ENDED_BY_STEP;
    }
    int hidden = enemy_blinks(o);
    uint16_t anim = o->anim + 2 * FRAME_SIZE;       /* winding up */
    if (o->count < 10) {
        anim += FRAME_SIZE;                         /* throwing */
        if (o->count == 0) {
            anim -= 2 * FRAME_SIZE;                 /* in the air */
            if (!(o->state & STATE_ENEMY_AIR)) anim -= FRAME_SIZE;      /* standing */
        }
    }
    boss_draw(o, anim, hidden, 3);
    if (enemies_held()) return ENDED_HELD;
    if (o->count) {
        o->count--;
        if (o->count > 10) return ENDED(0, 0);
        if (o->count == 10)
            for (int k = 0; k < 7; k++) bouncer_launch_charged(o, SLOT(k + 1), spray[k], -6, SHOT_ANIM(4));
        return boss_hits(o, WAVEMAN_DAMAGE);
    }
    if (o->state & STATE_ENEMY_AIR) {
        if (o->vy == 0 && !shot_busy(o)                 /* at the top of the jump */
            && random_five_in_eight() && !outside_view(o, 0x28, 0x118)) {
            o->count = 0x0E;
            return boss_hits(o, WAVEMAN_DAMAGE);
        }
    } else {
        obj_face_player(o);
        o->vx = 0;
        if ((++o->step & 3) == 0) boss_jump_start(o);
    }
    boss_jump_move(o);
    return boss_hits(o, WAVEMAN_DAMAGE);
}

#if GAME_LIFT
// @lift 89C4 near plain=waveman_frame
/* object type 29: Wave Man */
void boss_waveman_run(void) { ENEMY_RUN(waveman_frame(obj_at(si))); }
#endif /* GAME_LIFT */

/* the Doc Bot: runs at the player, turning when it gets past him or hits a wall, and now and then
   fires three shots */
static int docbot_frame(Mm3Obj *o)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        boss_setup(o, BOSS2_FRAMES, PHYS_PLATFORMS, 8);
        o->x = o->home_x;
        o->y = o->home_y - 0x1F;
        REGS(ax = o->y);
        obj_box(o, BOSS2_FRAMES);
        return ENDED_BY_STEP;
    }
    int hidden = enemy_blinks(o);
    uint16_t anim = o->anim;
    if (!hidden) anim += ((++o->step & 0x0C) >> 2) * FRAME_SIZE;    /* four running frames */
    boss_draw(o, anim, hidden, 3);
    if (enemies_held()) return ENDED_HELD;
    int16_t to_player = (int16_t)(player_obj()->x - o->x);
    REGS(ax = (uint16_t)to_player);                 /* (as the original leaves it) */
    if (o->timer || to_player > 0x48 || to_player < -0x48)
        o->facing = to_player < 0 ? 0xFF : 0;       /* turn to the player unless close */
    if (!(o->step & 3)) {
        if (o->count == 0 && !shot_busy(o)) o->count = 12;
        move_reach_x(-10, 10);
        Mm3Move m = enemy_move_x(o, ahead(o, 6));
        obj_step_x(o, m.move);
        if (m.hit) o->facing = ~o->facing;
    }
    if (o->count && --o->count == 8) {
        enemy_sound(SOUND_BOSS_SHOT);
        sh_sound_at(SOUND_BOSS_SHOT, o->x);
        int16_t speed = ahead(o, 12);
        shot_put_if_free_charged(o, SLOT(1), speed, 0, SHOT_ANIM(4));
        int16_t slower = speed >> 2;
        speed -= slower;
        REGS(ax = (uint16_t)slower);
        shot_put_charged(o, SLOT(2), speed, 2, SHOT_ANIM(4));
        shot_put_charged(o, SLOT(3), speed, -2, SHOT_ANIM(4));
    }
    return boss_hits(o, DOCBOT_DAMAGE);
}

#if GAME_LIFT
// @lift 91BD near plain=docbot_frame
/* object type 33: the Doc Bot */
void boss_docbot_run(void) { ENEMY_RUN(docbot_frame(obj_at(si))); }
#endif /* GAME_LIFT */

/* Dr. Wily's machine: hovers, bobbing, and drops shots from four points in turn (each point's
   count, in slots 1-4); beaten the first time, it comes back for a second round (count) with full
   energy */
static int wily_frame(Mm3Obj *o)
{
    static const int16_t drop_x[4] = { -0x70, 0x78, -0x40, 0x48 };
    static const uint8_t drop_start[4] = { 0x3C, 0x0F, 0x1E, 0x2D };
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        boss_setup(o, BOSS2_FRAMES, PHYS_PLATFORMS, 8);
        obj_place_home(o, BOSS2_FRAMES);
        for (int k = 0; k < 4; k++) obj_after(o, SLOT(k + 1))->count = drop_start[k];   /* staggered */
        return ENDED_BY_STEP;
    }
    int hidden = enemy_blinks(o);
    uint16_t anim = o->anim + 2 * FRAME_SIZE;       /* second round */
    if (o->count == 0) {
        anim -= FRAME_SIZE;
        if (o->health >= 0x10) anim -= FRAME_SIZE;
    }
    boss_draw(o, anim, hidden, o->count == 0 ? 1 : 3);
    if (enemies_held()) return ENDED_HELD;
    uint16_t to = player_obj()->x - o->x;
    REGS(ax = to);                                  /* (as the original leaves it) */
    o->facing = to & 0x8000 ? 0xFF : 0;
    obj_step_y(o, ++o->step & 0x20 ? -1 : 1);       /* bob */
    for (int k = 1; k <= 4; k++) obj_after(o, SLOT(k))->count--;
    uint16_t r = random4();
    int k;
    uint16_t vx = 0;
    for (k = 0; k < 4; k++) {                       /* the point whose turn it is */
        vx = k & 1 ? 0xFFFA - r : 6 + r;
        REGS(bx = SLOT(k + 1); cx = (uint16_t)drop_x[k]; dx = vx);  /* (as the original leaves them) */
        if (obj_after(o, SLOT(k + 1))->count == 0) break;
    }
    if (k < 4) {
        enemy_sound(SOUND_BOSS_SHOT);
        sh_sound_at(SOUND_BOSS_SHOT, o->x);
        lob_launch_charged(o, SLOT(k + 1), drop_x[k], (int16_t)vx, (uint8_t)(vx >> 8), SHOT_ANIM(4));
    }
    uint8_t hits = enemy_touched(o, TOUCH_SHOOTABLE);
    if (!hits) return ENDED_TEST(0);
    if (!enemy_damage(o, o->count == 0 ? WILY_DAMAGE : WILY2_DAMAGE, hits)) return ENDED_BY_STEP;
    enemy_sound(SOUND_BOSS_BEATEN);
    sh_sound_at(SOUND_BOSS_BEATEN, o->x);
    o->health = BOSS_HEALTH;
    o->count++;
    if (o->count < 2) return ENDED(1, 0);
    return boss_defeated();
}

#if GAME_LIFT
// @lift 9364 near plain=wily_frame
/* object type 34: Dr. Wily's machine */
void boss_wily_run(void) { ENEMY_RUN(wily_frame(obj_at(si))); }
#endif /* GAME_LIFT */

#if !GAME_LIFT
/* the client's handlers, by the routine's address (platform_contact.c runs them) */
static int boss_sharkman_run_frame(Mm3Obj *o) { return jumper_frame(o, 0x0E, 10, FIRE_LEVEL, SHARKMAN_DAMAGE); }
static int boss_oilman_run_frame(Mm3Obj *o) { return jumper_frame(o, 0x0E, 10, FIRE_ONE, OILMAN_DAMAGE); }
static int boss_blademan_run_frame(Mm3Obj *o) { return jumper_frame(o, 0x14, 0x10, FIRE_THREE, BLADEMAN_DAMAGE); }
static int boss_torchman_run_frame(Mm3Obj *o) { return jumper_frame(o, 0x0E, 10, FIRE_ONE, TORCHMAN_DAMAGE); }
const Mm3Handler mm3_masters_handlers[] = {
    { 0x8638, bitman_frame },
    { 0x87EA, boss_sharkman_run_frame },
    { 0x8BE6, boss_oilman_run_frame },
    { 0x8DCC, boss_blademan_run_frame },
    { 0x8FD7, boss_torchman_run_frame },
    { 0x89C4, waveman_frame },
    { 0x91BD, docbot_frame },
    { 0x9364, wily_frame },
    { 0, 0 },
};
#endif
