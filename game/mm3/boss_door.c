/* boss_door.c - Mega Man 3: the doors into and out of the boss room. si = the door object; di
 * and cx come back as they went in. The doors are solid objects drawn behind the rest. */
#include "actors.h"

#define DOOR_FRAMES     0x21D9
#define PLAYER_WALKING  0x0B21          /* the player's frame while the door walks him through */

/* first run: set the door up where the stage placed it */
static void door_setup(void)
{
    obj_flags(si) |= OBJ_ACTIVE | OBJ_SOLID;
    obj_anim(si) = 0;
    obj_frame(si) = di;
    ax = obj_home_x(si);
    obj_x(si) = ax;
    ax = obj_home_y(si) - frame_bottom(di);
    obj_y(si) = ax;
    obj_set_box();
}

/* one step of the door sliding open: every 8 frames the next frame; while it opens the
   player stands in his walking frame */
static void door_opening(void)
{
    obj_anim(si)++;
    if (obj_anim(si) & 7) { logic_f(1); return; }
    obj_frame(si) += FRAME_SIZE;
    if (obj_anim(si) >= 0x10) { set_cf(0); set_zf(obj_anim(si) == 0x10); return; }
    uint16_t door = si;
    si = PLAYER;
    obj_state(si) = 0x10;
    di = PLAYER_WALKING;
    call_asm(ASM_SET_FRAME);
    si = door;
}

/* one step of the door closing behind the player; true when it is shut */
static int door_closing(void)
{
    al = ++obj_anim(si);
    door_anim = al;
    if (obj_anim(si) & 7) { logic_f(1); return 0; }
    obj_frame(si) -= FRAME_SIZE;
    if (obj_anim(si) < 0x20) { set_cf(1); set_zf(0); return 0; }
    return 1;
}

/* scroll step towards a whole-tile view: d = the distance in tiles, fine = the pixel offset */
static uint16_t align_step(uint16_t d, uint16_t fine)
{
    if (d == 0) return 0;
    if (d & 0x8000) {
        uint16_t s = -fine;
        return s ? s : 0xFFF0;
    }
    return 0x10 - fine;
}

// @lift 958C near
/* object type 23: the door to the boss room. When the player touches it: opens, walks him in
   while the view scrolls to the room (the room's corner is the door's area), closes, and puts
   the stage's boss in slot 0 (on the last stage the view does not scroll) */
void boss_door_run(void)
{
    uint16_t save_di = di, save_cx = cx;
    di = DOOR_FRAMES;
    if (!(obj_flags(si) & OBJ_ACTIVE)) {
        if (!(obj_flags(si) & OBJ_PRESENT)) { logic_f(0); goto out; }
        door_setup();
        goto out;
    }
    di = obj_frame(si);
    al = 0x80;
    call_asm(ASM_DRAW_OBJECT);
    if (obj_flags(si) & OBJ_GONE) { logic_f(1); goto out; }
    if (game_state & 0x40) {                        /* player died: reset */
        obj_flags(si) &= ~OBJ_TOUCHED;
        logic_f(obj_flags(si));
        obj_anim(si) = 0;
        goto out;
    }
    if (door_state & 0x20) {                        /* boss beaten: the door stays shut */
        if (!(obj_flags(si) & OBJ_TOUCHED)) { logic_f(0); goto out; }
        obj_flags(si) |= OBJ_GONE;
        logic_f(1);
        goto out;
    }
    if (game_state & 3) {                           /* going through */
        if (!(obj_flags(si) & OBJ_TOUCHED)) { logic_f(0); goto out; }
        if (obj_anim(si) >= 0x20) { set_cf(0); set_zf(obj_anim(si) == 0x20); goto out; }
        if (obj_anim(si) < 0x10) { door_opening(); goto out; }
        dx = 0;
        cx = obj_facing(si) & 0x80 ? -2 : 2;
        walk_step_x = cx; walk_step_y = dx;
        scroll_step_x = cx; scroll_step_y = dx;
        if (stage_index != 0x0C) {
            cx = align_step(obj_area_left(si) - scroll_x, scroll_fine_x);
            dx = align_step(obj_area_top(si) - scroll_y, scroll_fine_y);
            scroll_step_x = cx; scroll_step_y = dx;
            cx |= dx;
            if (cx) { logic_f(1); goto out; }       /* still scrolling */
        }
        if (door_closing()) {
            game_state &= 0x7F;
            logic_f(game_state);
        }
        goto out;
    }
    if (!(obj_flags(si) & OBJ_TOUCHED)) { logic_f(0); goto out; }
    /* touched: the boss comes in and the stage freezes for the door */
    obj_flags(OBJ_LIST) = OBJ_PRESENT;
    bx = stage_index;
    ax = V16(bx + boss_handlers);
    obj_handler(OBJ_LIST) = ax;
    al = ~obj_facing(si);
    obj_facing(OBJ_LIST) = al;
    ax = obj_area_right(si);
    obj_home_x(OBJ_LIST) = ax;
    ax = obj_area_bottom(si);
    obj_home_y(OBJ_LIST) = ax;
    ax = 0;
    scroll_step_x = 0; scroll_step_y = 0;
    walk_step_x = 0; walk_step_y = 0;
    game_state = 0x81;
    if (stage_index != 0x0C) { sub16_f(stage_index, 0x0C); goto out; }
    game_state = 0x82;
    set_cf(0); set_zf(1);
out:
    cx = save_cx; di = save_di;
}

// @lift 970E near
/* object type 25: the door out of the boss room. When the boss is beaten and the player touches
   it: opens, walks him out, closes (the stage tests never get there; mm3_p2_exit_door puts one
   by the player) */
void exit_door_run(void)
{
    uint16_t save_di = di, save_cx = cx;
    di = DOOR_FRAMES;
    if (!(obj_flags(si) & OBJ_ACTIVE)) {
        if (!(obj_flags(si) & OBJ_PRESENT)) { logic_f(0); goto out; }
        door_setup();
        goto out;
    }
    di = obj_frame(si);
    al = 0x80;
    call_asm(ASM_DRAW_OBJECT);
    if (!(door_state & 0x80)) {
        obj_flags(si) &= ~OBJ_TOUCHED;
        logic_f(obj_flags(si));
        goto out;
    }
    if (obj_anim(si) >= 0x20) { set_cf(0); set_zf(obj_anim(si) == 0x20); goto out; }
    if (obj_anim(si) == 0) {
        if (!(obj_flags(si) & OBJ_TOUCHED)) { logic_f(0); goto out; }
        ax = 0;
        scroll_step_x = 0; scroll_step_y = 0;
        walk_step_x = 0; walk_step_y = 0;
        game_state = 0x81;
        obj_anim(si) = 1;
        set_cf(0); set_zf(1);
        goto out;
    }
    if (obj_anim(si) < 0x10) { door_opening(); goto out; }
    cx = obj_facing(si) & 0x80 ? -4 : 4;
    walk_step_x = cx; scroll_step_x = cx;
    walk_step_y = 0; scroll_step_y = 0;
    obj_anim(si)++;
    if (obj_anim(si) & 7) { logic_f(1); goto out; }
    obj_frame(si) -= FRAME_SIZE;
    if (obj_anim(si) < 0x20) { set_cf(1); set_zf(0); goto out; }
    game_state &= 0x7E;
    logic_f(game_state);
    door_state = 0;
out:
    cx = save_cx; di = save_di;
}
