/* boss_door.c - Mega Man 3: the doors into and out of the boss room: solid objects drawn behind
 * the rest. When the player touches one it opens, the player walks through (a scripted move,
 * STATUS_AUTO) and it closes behind him.
 *
 * Plain C (see enemy.h): a plain function per door, and its routine for the object loop. */
#include "enemy.h"

#define DOOR_FRAMES     0x21D9          /* four frames, from shut to open */
#define DOOR_OPEN       0x10            /* step: open (counting up 8 a frame of the door) */
#define DOOR_SHUT       0x20            /* step: shut again, done */
#define door_anim       V8(0x5F07)      /* the closing door's step, for the video drivers */
#define stage_index     V16(0x1A71)     /* the stage * 2 */
#define boss_handler(i) V16(0x1A61 + (i))   /* the boss's handler, by stage_index */
#define LAST_STAGE      0x0C            /* stage_index of the last stage: the view does not move */
#define STATUS_WALK     0x03            /* player_status: walking through a door */
#define STATUS_NO_SCROLL 0x02           /* through the last stage's door */
/* the view the next frame shows: in pixels and the pixels into its tile */
#define view_next_x     V16(0x5962)
#define view_next_fine_x V16(0x5966)
#define view_next_y     V16(0x5968)
#define view_next_fine_y V16(0x596C)

/* first run: set the door up where the stage placed it */
static void door_setup(Mm3Obj *o)
{
    o->flags |= OBJ_ACTIVE | OBJ_SOLID;
    o->step = 0;
    o->anim = DOOR_FRAMES;
    obj_place_home(o, DOOR_FRAMES);
}

/* the scripted moves stop (ax = 0, as the original leaves it) */
static void auto_stop(void)
{
    REGS(ax = 0);
    auto_scroll_x = 0; auto_scroll_y = 0;
    auto_move_dx = 0; auto_move_dy = 0;
}

/* one step of the door sliding open: every 8 frames the next frame; while it opens the player
   stands in his walking (jumping) frame */
static int door_opening(Mm3Obj *o)
{
    o->step++;
    if (o->step & 7) return ENDED(0, 0);
    o->anim += FRAME_SIZE;
    if (o->step >= DOOR_OPEN) return ENDED(0, o->step == DOOR_OPEN);
    Mm3Obj *p = player_obj();
    p->state = STATE_JUMP;
    int change = p->anim != ANIM_JUMP;
    uint16_t y = p->y;
    CHARGED(set_anim, obj_set_anim(p, ANIM_JUMP));          /* the flags it leaves: */
    return change ? ENDED((uint32_t)y + (uint16_t)frame_at(ANIM_JUMP)->top > 0xFFFF,
                          (uint16_t)(y + frame_at(ANIM_JUMP)->top) == 0)
                  : ENDED(0, 1);
}

/* one step of the door closing behind the player: 1 when it is shut (al = its step) */
static int door_closing(Mm3Obj *o, int *ended)
{
    REGS(al = o->step + 1);
    ++o->step;
    door_anim = o->step;
    *ended = ENDED(0, 0);
    if (o->step & 7) return 0;
    o->anim -= FRAME_SIZE;
    *ended = ENDED(1, 0);
    return o->step >= DOOR_SHUT;
}

/* a scroll step towards a whole-tile view: d = the distance in tiles, fine = the pixels into
   the tile */
static uint16_t align_step(uint16_t d, uint16_t fine)
{
    if (d == 0) return 0;
    if (d & 0x8000) {
        uint16_t s = -fine;
        return s ? s : 0xFFF0;
    }
    return 0x10 - fine;
}

/* the door to the boss room. When the player touches it: opens, walks him in while the view
   scrolls to the room (the room's corner is the door's area), closes, and puts the stage's boss
   in slot 0 (on the last stage the view does not scroll) */
static int boss_door_frame(Mm3Obj *o)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        door_setup(o);
        return ENDED_BY_STEP;
    }
    obj_draw(o, o->anim, 0x80);
    if (o->flags & OBJ_GONE) return ENDED(0, 0);
    if (player_status & STATUS_DYING) {             /* the player died: reset */
        o->flags &= ~OBJ_TOUCHED;
        o->step = 0;
        return ENDED_TEST(o->flags);
    }
    if (door_state & DOOR_BOSS_BEATEN) {            /* the boss is beaten: the door stays shut */
        if (!(o->flags & OBJ_TOUCHED)) return ENDED_TEST(0);
        o->flags |= OBJ_GONE;
        return ENDED(0, 0);
    }
    if (player_status & STATUS_WALK) {              /* going through */
        if (!(o->flags & OBJ_TOUCHED)) return ENDED_TEST(0);
        if (o->step >= DOOR_SHUT) return ENDED(0, o->step == DOOR_SHUT);
        if (o->step < DOOR_OPEN) return door_opening(o);
        int16_t step_x = ahead(o, 2), step_y = 0;
        auto_move_dx = step_x; auto_move_dy = step_y;
        auto_scroll_x = step_x; auto_scroll_y = step_y;
        if (stage_index != LAST_STAGE) {
            step_x = (int16_t)align_step(o->area_left - view_next_x, view_next_fine_x);
            step_y = (int16_t)align_step(o->area_top - view_next_y, view_next_fine_y);
            auto_scroll_x = step_x; auto_scroll_y = step_y;
        }
        REGS(dx = (uint16_t)step_y);                /* (as the original leaves it) */
        if (stage_index != LAST_STAGE && (step_x | step_y)) return ENDED(0, 0);   /* still scrolling */
        int ended;
        if (!door_closing(o, &ended)) return ended;
        player_status &= ~STATUS_AUTO;
        return ENDED_TEST(player_status);
    }
    if (!(o->flags & OBJ_TOUCHED)) return ENDED_TEST(0);
    /* touched: the boss comes in, and the stage freezes for the door */
    Mm3Obj *boss = boss_obj();
    boss->flags = OBJ_PRESENT;
    boss->handler = boss_handler(stage_index);
    boss->facing = ~o->facing;
    boss->home_x = o->area_right;
    boss->home_y = o->area_bottom;
    auto_stop();
    REGS(bx = stage_index);                         /* (as the original leaves it) */
    player_status = STATUS_DOOR;
    if (stage_index != LAST_STAGE) return ENDED_CMP(stage_index, LAST_STAGE);
    player_status = STATUS_AUTO | STATUS_NO_SCROLL;
    return ENDED(0, 1);
}

#if GAME_LIFT
// @lift 958C near plain=boss_door_frame
/* object type 23: the boss door. si = the object; cx, di kept */
void boss_door_run(void) { ENEMY_RUN(boss_door_frame(obj_at(si))); }
#endif /* GAME_LIFT */

/* the door out of the boss room. When the boss is beaten and the player touches it: opens,
   walks him out, closes (the stage tests never get there; mm3_p2_exit_door puts one by the
   player) */
static int exit_door_frame(Mm3Obj *o)
{
    if (!(o->flags & OBJ_ACTIVE)) {
        if (!(o->flags & OBJ_PRESENT)) return ENDED_TEST(0);
        door_setup(o);
        return ENDED_BY_STEP;
    }
    obj_draw(o, o->anim, 0x80);
    if (!(door_state & DOOR_WAY_OUT)) {
        o->flags &= ~OBJ_TOUCHED;
        return ENDED_TEST(o->flags);
    }
    if (o->step >= DOOR_SHUT) return ENDED(0, o->step == DOOR_SHUT);
    if (o->step == 0) {
        if (!(o->flags & OBJ_TOUCHED)) return ENDED_TEST(0);
        auto_stop();
        player_status = STATUS_DOOR;
        o->step = 1;
        return ENDED(0, 1);
    }
    if (o->step < DOOR_OPEN) return door_opening(o);
    int16_t step_x = ahead(o, 4);
    auto_move_dx = step_x; auto_scroll_x = step_x;
    auto_move_dy = 0; auto_scroll_y = 0;
    o->step++;
    if (o->step & 7) return ENDED(0, 0);
    o->anim -= FRAME_SIZE;
    if (o->step < DOOR_SHUT) return ENDED(1, 0);
    player_status &= ~(STATUS_AUTO | STATUS_CAMERA_HELD);
    int ended = ENDED_TEST(player_status);
    door_state = 0;
    return ended;
}

#if GAME_LIFT
// @lift 970E near plain=exit_door_frame
/* object type 25: the exit door */
void exit_door_run(void) { ENEMY_RUN(exit_door_frame(obj_at(si))); }
#endif /* GAME_LIFT */

#if !GAME_LIFT
/* the client's handlers, by the routine's address (platform_contact.c runs them) */
const Mm3Handler mm3_doors_handlers[] = {
    { 0x958C, boss_door_frame },
    { 0x970E, exit_door_frame },
    { 0, 0 },
};
#endif
