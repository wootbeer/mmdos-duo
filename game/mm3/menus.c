/* menus.c - Mega Man 3: the screens that wait for keys: the setup screen, the stage select,
 * the weapon menu and the "Exit to DOS? Y/N" question (CF0C-D160, D47B).
 *
 * They wait in a loop on last_scancode (or, with the joystick on, on input_bits after a
 * joy_poll), which the keyboard interrupt changes; here each such loop calls idle(). The
 * verifier can't run them (no keys come while it runs the original), so they are nocheck.
 * Each is a plain function, which the main loop calls; its @lift wrapper gives the
 * original's results in registers. The routines they call go through call_asm and are
 * checked there (main_loop.h). */
#include <string.h>
#include "main_loop.h"
#include "../shared/vtap.h"

/* wait for Space to be let go (with the joystick on: for its fire button). Keys are left as
   they are */
void wait_for_fire(void)
{
    for (;;) {
        if (joystick_on) {
            VIA(call_asm(JOY_POLL), joy_poll, sys_joy_poll());     /* takes its time reading the stick */
            if (input_bits & INPUT_FIRE_PRESSED) return;
#if !GAME_LIFT
            if (last_scancode == RELEASED(SC_J)) return;    /* the client: a gamepad's A too */
#endif
        } else {
            if (last_scancode == RELEASED(SC_SPACE)) return;
#if !GAME_LIFT
            if (last_scancode == RELEASED(SC_J)) return;    /* the client: a gamepad's A too */
#endif
            idle();
        }
    }
}

/* ---- the setup screen ---- */

/* the setup screen (text mode): Up/Down pick a line, Left/Right a choice, Enter on "Start
   Game" ends it. Hidden keys (kept in sound_on meanwhile): F (wait for the retrace), N then D
   (invincible). Returns the graphics card, with sound_on, joystick_on and the option bits in
   cheats set from the choices; or SETUP_ESC */
#if !GAME_LIFT
static uint8_t let_pass[128];               /* the client: keys acted on when pressed, their release to let pass */
#endif

int setup_choose(void)
{
#if !GAME_LIFT
    memset(let_pass, 0, sizeof let_pass);
#endif
    sh_bios_mode(0x02);                     /* 80x25 text */
    setup_line = 0;
    sound_on = 0;
    int redraw = 1;
    for (;;) {
        if (redraw) VIA(call_asm(SETUP_DRAW), setup_draw, setup_lines_draw());
        redraw = 1;
        uint16_t pair = V16(SETUP_CHOICES + 2 * setup_line);   /* (choice, last choice) */
#if !GAME_LIFT
        /* the client: the arrows (and A or B changing a choice) act when pressed, as a menu
           should, not when let go as the original does: their release is then let pass.
           Enter, and A or B on "Start Game", still act when let go (the next screen waits
           for that release) */
        {
            uint8_t sc = last_scancode;
            int start = setup_line == SETUP_LINES - 1;
            if (sc == SC_UP || sc == SC_DOWN || sc == SC_LEFT || sc == SC_RIGHT
                || (!start && (sc == SC_J || sc == SC_SPACE))) {
                let_pass[sc] = 1;
                last_scancode = RELEASED(sc);
            } else if ((sc & 0x80) && let_pass[sc & 0x7F]) {
                let_pass[sc & 0x7F] = 0;
                last_scancode = 0;
            }
        }
#endif
#if !GAME_LIFT
        /* the client: a gamepad's A (J) or B (Space) changes the line's choice, round to the
           first after the last, and on "Start Game" starts it, as Enter does */
        if (last_scancode == RELEASED(SC_J) || last_scancode == RELEASED(SC_SPACE)) {
            if (setup_line == SETUP_LINES - 1) last_scancode = RELEASED(SC_ENTER);
            else {
                last_scancode = 0;
                V8(pair) = V8(pair) == V8(pair + 1) ? 0 : (uint8_t)(V8(pair) + 1);
                continue;
            }
        }
#endif
        switch (last_scancode) {
        case RELEASED(SC_UP):
            last_scancode = 0;
            if (setup_line == 0) redraw = 0;
            else setup_line--;
            break;
        case RELEASED(SC_DOWN):
            last_scancode = 0;
            if (setup_line == SETUP_LINES - 1) redraw = 0;
            else setup_line++;
            break;
        case RELEASED(SC_LEFT):
            last_scancode = 0;
            if (V8(pair) == 0) redraw = 0;
            else V8(pair)--;
            break;
        case RELEASED(SC_RIGHT):
            last_scancode = 0;
            if (V8(pair) == V8(pair + 1)) redraw = 0;
            else V8(pair)++;
            break;
        case RELEASED(SC_N):
            last_scancode = 0;
            sound_on |= HIDDEN_N;
            break;
        case RELEASED(SC_D):
            last_scancode = 0;
            sound_on ^= HIDDEN_ND;
            break;
        case RELEASED(SC_F):
            last_scancode = 0;
            sound_on ^= HIDDEN_RETRACE;
            break;
        case SC_ESC:
            return SETUP_ESC;
        case RELEASED(SC_ENTER):
            if (setup_line == SETUP_LINES - 1) {
                uint8_t opts = 0, hidden = sound_on;
                if (hidden & HIDDEN_RETRACE) opts |= OPT_WAIT_RETRACE;
                if ((hidden & HIDDEN_ND) == HIDDEN_INVINCIBLE) opts |= OPT_INVINCIBLE;
                if (setup_animation) opts |= OPT_NO_ANIMATION;
                if (setup_masking) opts |= OPT_NO_MASKING;
                sound_on = setup_sound == 0;
                joystick_on = setup_joystick == 0;
                cheats = opts;
                return setup_card;
            }
            last_scancode = 0;
            redraw = 0;
            break;
        default:                            /* nothing to do: wait for a key */
            redraw = 0;
            idle();
            break;
        }
    }
}

#if GAME_LIFT
// @lift D47B near nocheck plain=setup_choose
/* cf set for Esc (bx = the line * 2); else cf clear, bx = the graphics card * 2, al = the
   option bits */
void setup_screen(void)
{
    int card = setup_choose();
    if (card == SETUP_ESC) {
        bx = (uint16_t)(setup_line * 2);
        set_cf(1);
        return;
    }
    al = cheats;
    bx = (uint16_t)(card * 2);
    set_cf(0);
}
#endif /* GAME_LIFT */

/* ---- the stage select ---- */

/* the select screen's sprites at x, y (the object SELECT_OBJ), with frame anim */
static void select_sprite(uint16_t x, uint16_t y, uint16_t anim, uint8_t mode)
{
    Mm3Obj *o = obj_at(SELECT_OBJ);
    o->x = x;
    o->y = y;
    obj_draw(o, anim, mode);
}

/* draw the stage select screen: the background pattern, the seven portraits (the one at
   stage_index lit), the faces of the robot masters not yet beaten and their names, the
   chosen one big in the middle; then show it */
static void select_draw(void)
{
#if GAME_LIFT
    call_asm(drv_entry(DRV_CLEAR_PAGE));
#else
    DRV(DRV_CLEAR_PAGE, clear_page());
#endif
    for (uint16_t x = 0x23; x < 0x140; x += 0x32)
        for (uint16_t y = 0x14; y < 0xC8; y += 0x20)
            select_sprite(x, y, ANIM_SELECT_BACK, DRAW_BACK);
    for (uint16_t s = 0; s <= WILY; s += 2) {
        int beaten = (bosses_beaten & stage_bit(s)) != 0;
        uint16_t x = V16(SELECT_X + s), y = V16(SELECT_Y + s);
        uint16_t anim = beaten ? ANIM_PORTRAIT_BEATEN : ANIM_PORTRAIT;
        if (s == stage_index) anim += FRAME_SIZE;
        select_sprite(x, y, anim, DRAW_FRONT);
        if (!beaten) {
            anim = V16(SELECT_FACE + s);
            if (s == WILY && bosses_beaten == ALL_MASTERS) anim = V16(SELECT_WILY_FACE);
            select_sprite(x, y, anim, DRAW_FRONT);
        }
        if (s != WILY) select_sprite(x, y + 0x20, V16(SELECT_NAME + s), DRAW_FRONT);
    }
    if (bosses_beaten != ALL_MASTERS) select_sprite(0xA0, 0x5C, V16(SELECT_BIG + stage_index), DRAW_FRONT);
    frame_end_call();
}

/* can the stage at stage_index be chosen: not beaten yet, and Wily only after all six */
static int select_open(void)
{
    if (bosses_beaten & stage_bit(stage_index)) return 0;
    return stage_index != WILY || bosses_beaten == ALL_MASTERS;
}

/* the camera and the view, back to the top left of the map */
static const uint16_t select_view_vars[8] = { 0x5962, 0x5966, 0x5968, 0x596C, 0x5950, 0x5954, 0x5956, 0x595A };

/* what moves the choice: -1 left, 1 right, 0 nothing (with the joystick on: polls it) */
#if !GAME_LIFT
static int stick_was;                   /* the client: the stick's last side (-1, 0, 1) */
#endif

static int select_move(void)
{
    if (joystick_on) {
        VIA(call_asm(JOY_POLL), joy_poll, sys_joy_poll());
#if GAME_LIFT
        if (!(input_bits & INPUT_SIDEWAYS)) return 0;
        return input_bits & INPUT_RIGHT ? 1 : -1;
#else
        /* the client: a step a push (the original steps again at each redraw while it is held,
           which whirls round the stages) */
        int dir = !(input_bits & INPUT_SIDEWAYS) ? 0 : input_bits & INPUT_RIGHT ? 1 : -1;
        int move = dir != stick_was ? dir : 0;
        stick_was = dir;
        return move;
#endif
    }
    if (last_scancode == RELEASED(SC_RIGHT)) { last_scancode = 0; return 1; }
    if (last_scancode == RELEASED(SC_LEFT)) { last_scancode = 0; return -1; }
    return 0;
}

/* the stage select: Left/Right (or the stick) move round the seven stages, Enter (or fire)
   chooses one not yet beaten, which is then started (stage_start: the original runs on into
   it). The screen is drawn again at every move and every game tick. Returns 1 for F10 (quit,
   quit_code set) */
int stage_choose(void)
{
    if (game_resume_at(MM3_AT_SELECT)) goto wait;   /* a run taken up again (game/resume.h) */
    stage_index = WILY;                     /* the middle */
#if !GAME_LIFT
    stick_was = 1;                          /* a stick still held from before is not a push */
#endif
    keys_clear();
    for (int k = 0; k < 8; k++) V16(select_view_vars[k]) = 0;
    for (;;) {
        select_draw();
        game_ticks = 0;
        for (;;) {                          /* until a move, a choice or a game tick */
        wait:
            game_safe_point(MM3_AT_SELECT);
            int move = select_move();
            if (move) {
                stage_index += 2 * move;
                if ((int16_t)stage_index > WILY) stage_index = 0;
                if ((int16_t)stage_index < 0) stage_index = WILY;
                sound_asm(SOUND_SELECT_MOVE);
                break;
            }
            if (last_scancode == RELEASED(SC_F10)) {
                quit_code = QUIT_NORMAL;
                return 1;
            }
            int chosen = joystick_on ? (input_bits & INPUT_FIRE_PRESSED) != 0 : last_scancode == RELEASED(SC_ENTER);
#if !GAME_LIFT
            if (last_scancode == RELEASED(SC_ENTER) || last_scancode == RELEASED(SC_J)) chosen = 1;  /* Enter, a gamepad's A */
#endif
            if (chosen) {
                last_scancode = 0;
                if (select_open()) {
                    sound_asm(SOUND_SELECT);
#if GAME_LIFT
                    call_asm(STAGE_START);
                    return get_cf();        /* (stage_start's cf, which the original returns: clear) */
#else
                    CHARGED(stage_start, stage_begin());
                    return 0;               /* (stage_start's cf, which the original returns: clear) */
#endif
                }
            }
            if (game_ticks != 0) break;
            if (!joystick_on) idle();       /* (joy_poll lets time pass itself) */
        }
    }
}

#if GAME_LIFT
// @lift D160 near nocheck plain=stage_choose
/* cf set: F10 */
void stage_select(void)
{
    set_cf(stage_choose());
}
#endif /* GAME_LIFT */

/* ---- the weapon menu ---- */

/* the weapon key for each weapon: P (Mega Buster), then the robot masters' */
static const uint8_t menu_weapon_keys[7] = { SC_P, SC_B, SC_S, SC_W, SC_O, SC_L, SC_T };

/* an energy bar straight on the screen, at tile column col of the menu's bar row */
static void menu_bar(uint16_t col, uint8_t units, uint8_t colour)
{
#if GAME_LIFT
    bx = 0xF4; cx = col; dh = units; dl = colour;
    call_asm(drv_entry(DRV_DRAW_BAR_SHOWN));
#else
    DRV(DRV_DRAW_BAR_SHOWN, draw_bar_shown(0xF4, col, units, colour));
#endif
}

/* draw the menu over the screen: its tiles, the weapon letters, the lives and energy
   tanks, the health bar and the bars of the weapons won */
static void menu_draw(void)
{
    for (int r = 0; r < MENU_ROWS; r++)
        for (int c = 0; c < MENU_COLS; c++) {
#if GAME_LIFT
            ah = V8(MENU_CELLS + r * MENU_COLS + c);
            cx = (uint16_t)(9 + c);
            bx = (uint16_t)(0x40 + 0x20 * r);
            call_asm(drv_entry(DRV_DRAW_TILE_SHOWN));
#else
            DRV(DRV_DRAW_TILE_SHOWN, draw_tile_shown(V8(MENU_CELLS + r * MENU_COLS + c), (uint16_t)(0x40 + 0x20 * r), (uint16_t)(9 + c)));
#endif
        }
    for (int k = 0; k < 7; k++)             /* P B S W O L T */
        screen_sprite((uint16_t)(0xA0 + 0x10 * k), 0x30, (uint16_t)(ANIM_LETTERS + FRAME_SIZE * k));
    screen_sprite(0x110, 0x48, ANIM_LIVES);
    screen_sprite(0x120, 0x48, V16(DIGIT_FRAMES + 2 * lives));
    screen_sprite(0x110, 0x68, ANIM_TANKS);
    screen_sprite(0x120, 0x68, V16(DIGIT_FRAMES + 2 * energy_tanks));
    menu_bar(9, player_obj()->health, BAR_COLOR_HEALTH);
    for (int w = 1; w <= 6; w++)
        if (bosses_beaten & stage_bit((uint16_t)(2 * (w - 1))))
            menu_bar((uint16_t)(9 + w), weapon_energy(w), weapon_color(w));
}

/* the weapon menu (Esc in a stage): draw it, then wait for a weapon key, E (an energy tank
   fills the health), F10 (leave the stage: the player dies) or Esc. F4 calibrates the
   joystick (while it is held). The player's shots are stopped */
#if !GAME_LIFT
/* the client: the weapon got after (dir 1) or before (-1) this one, round (the buster, then
   the weapons of the bosses beaten), its shots gone as the weapon menu leaves them */
void weapon_next(int dir)
{
    uint16_t w = weapon;
    for (int n = 0; n < 7; n++) {
        w = (uint16_t)((w + 7 + dir) % 7);
        if (w == 0 || bosses_beaten & stage_bit((uint16_t)(2 * (w - 1)))) break;
    }
    if (w == weapon) return;
    weapon = w;
    for (int i = 0; i < SHOTS; i++) shot_obj(i)->flags &= (uint8_t)~OBJ_ACTIVE;
}
#endif

void weapon_menu_run(void)
{
#if !GAME_LIFT
    static uint8_t down_here[128];          /* keys pressed since it opened */
    memset(down_here, 0, sizeof down_here);
#endif
    if (game_resume_at(MM3_AT_WEAPONS)) goto wait;  /* a run taken up again (game/resume.h) */
    sound_asm(SOUND_WEAPON_MENU);
    menu_draw();
    last_scancode = 0;
    for (;;) {
    wait:
        game_safe_point(MM3_AT_WEAPONS);
        if (joystick_on && last_scancode == RELEASED(SC_F4)) VIA(call_asm(JOY_CALIBRATE), joy_calibrate, sys_joy_calibrate());
        if (last_scancode == RELEASED(SC_F10)) {
            player_obj()->health = 0;
            player_status = STATUS_GIVE_UP;
            break;
        }
        if (last_scancode == SC_ESC) break;
#if !GAME_LIFT
        /* the client: Left/Right (a gamepad's D-pad) choose the weapon got before or after this
           one, Space (B or X) uses an energy tank as E does; each only when pressed here (not a
           key held from play let go) */
        if (last_scancode && !(last_scancode & 0x80)) down_here[last_scancode] = 1;
        int here = last_scancode & 0x80 && down_here[last_scancode & 0x7F];
        if (here && last_scancode == RELEASED(SC_SPACE)) last_scancode = RELEASED(SC_E);
        if (here && (last_scancode == RELEASED(SC_LEFT) || last_scancode == RELEASED(SC_RIGHT) || last_scancode == RELEASED(SC_TAB))) {
            weapon_next(last_scancode == RELEASED(SC_LEFT) ? -1 : 1);
            break;
        }
#endif
        if (last_scancode == RELEASED(SC_E) && player_obj()->health != FULL_HEALTH && energy_tanks != 0) {
            last_scancode = 0;
            energy_tanks--;
            player_obj()->health = FULL_HEALTH;
            break;
        }
        int chosen = -1;
        for (int w = 0; w < 7 && chosen < 0; w++)
            if (last_scancode == RELEASED(menu_weapon_keys[w]) && (w == 0 || bosses_beaten & stage_bit((uint16_t)(2 * (w - 1)))))
                chosen = w;
        if (chosen >= 0) {
            weapon = (uint16_t)chosen;
            break;
        }
        idle();
    }
    for (int i = 0; i < SHOTS; i++) shot_obj(i)->flags &= (uint8_t)~OBJ_ACTIVE;
    last_scancode = 0;
}

#if GAME_LIFT
// @lift CF0C near nocheck plain=weapon_menu_run
void mm3_weapon_menu(void)
{
    weapon_menu_run();
}
#endif /* GAME_LIFT */

/* ---- the quit question ---- */

/* F10 in a stage: show "Exit to DOS? (Y/N)" and wait for Y (1) or N (0) */
int quit_asked(void)
{
    vtap_hold(1);                           /* (the Enhanced picture: the stage stays under it) */
    put_message(MSG_QUIT);
    last_scancode = 0;
    while (last_scancode != RELEASED(SC_Y) && last_scancode != RELEASED(SC_N)) idle();
    vtap_hold(0);
    int yes = last_scancode == RELEASED(SC_Y);
    last_scancode = 0;
    return yes;
}

#if GAME_LIFT
// @lift D132 near nocheck plain=quit_asked
/* cf set: Y */
void quit_prompt(void)
{
    set_cf(quit_asked());
}
#endif /* GAME_LIFT */
