/* menus.c - Mega Man 3: the screens that wait for keys: the setup screen, the stage select,
 * the weapon menu and the "Exit to DOS? Y/N" question (CF0C-D160, D47B).
 *
 * They wait in a loop on last_scancode (or, with the joystick on, on input_bits after a
 * joy_poll), which the keyboard interrupt changes; here each such loop calls idle(). The
 * verifier can't run them (no keys come while it runs the original), so they are nocheck;
 * the routines they call go through call_asm and are checked. */
#include "main_loop.h"

/* wait for Space to be let go (with the joystick on: for its fire button). Keys are left as
   they are */
void wait_for_fire(void)
{
    for (;;) {
        if (joystick_on) {
            call_asm(JOY_POLL);             /* takes its time reading the stick */
            if (input_bits & 0x80) return;
        } else {
            if (last_scancode == RELEASED(SC_SPACE)) return;
            idle();
        }
    }
}

// @lift D47B near nocheck
/* the setup screen (text mode): Up/Down pick a line, Left/Right a choice, Enter on "Start
   Game" ends it. Hidden keys: F (wait for the retrace), N then D (invincible). Returns cf set
   for Esc (bx = line * 2); else cf clear, bx = graphics card * 2, and sound_on, joystick_on
   and the option bits in cheats set from the choices */
void setup_screen(void)
{
    ah = 0; al = 2;                         /* 80x25 text */
    dos_int(0x10);
    bx = 0;                                 /* the line, * 2 */
    setup_line = 0;
    sound_on = 0;                           /* the hidden keys, until the end */
    int redraw = 1;
    for (;;) {
        if (redraw) call_asm(SETUP_DRAW);
        redraw = 1;
        uint16_t choice = V16(SETUP_CHOICES + bx);  /* the line's (choice, last choice) pair */
        switch (last_scancode) {
        case RELEASED(SC_UP):
            last_scancode = 0;
            if (setup_line == 0) redraw = 0;
            else { setup_line--; bx -= 2; }
            break;
        case RELEASED(SC_DOWN):
            last_scancode = 0;
            if (setup_line == SETUP_LINES - 1) redraw = 0;
            else { setup_line++; bx += 2; }
            break;
        case RELEASED(SC_LEFT):
            last_scancode = 0;
            si = choice;
            if (V8(choice) == 0) redraw = 0;
            else V8(choice)--;
            break;
        case RELEASED(SC_RIGHT):
            last_scancode = 0;
            si = choice;
            if (V8(choice) == V8(choice + 1)) redraw = 0;
            else V8(choice)++;
            break;
        case RELEASED(SC_N):
            last_scancode = 0;
            sound_on |= 2;
            break;
        case RELEASED(SC_D):
            last_scancode = 0;
            sound_on ^= 3;
            break;
        case RELEASED(SC_F):
            last_scancode = 0;
            sound_on ^= 4;
            break;
        case SC_ESC:
            set_cf(1);
            return;
        case RELEASED(SC_ENTER):
            if (setup_line == SETUP_LINES - 1) goto start_game;
            last_scancode = 0;
            redraw = 0;
            break;
        default:                            /* nothing to do: wait for a key */
            redraw = 0;
            idle();
            break;
        }
    }

start_game:;
    uint8_t opts = 0, hidden = sound_on;
    if (hidden & 4) opts |= OPT_WAIT_RETRACE;
    if ((hidden & 3) == 1) opts |= OPT_INVINCIBLE;
    if (setup_animation) opts |= OPT_NO_ANIMATION;
    if (setup_masking) opts |= OPT_NO_MASKING;
    sound_on = setup_sound == 0;
    joystick_on = setup_joystick == 0;
    cheats = opts;
    al = opts; ah = hidden & 3;
    bx = setup_card * 2;
    set_cf(0);
}

/* the select screen's sprites at x, y (the object SELECT_OBJ), frame di, mode al */
static void select_sprite(uint16_t x, uint16_t y, uint16_t frame, uint8_t mode)
{
    si = SELECT_OBJ;
    OW(si, O_X) = x;
    OW(si, O_Y) = y;
    di = frame;
    al = mode;
    call_asm(DRAW_OBJECT);
}

/* draw the stage select screen: the background pattern, the seven portraits (the one at
   stage_index lit), the faces of the robot masters not yet beaten and their names, the
   chosen one big in the middle; then show it */
static void stage_select_draw(void)
{
    call_vector(VID_CLEAR);
    for (uint16_t x = 0x23; x < 0x140; x += 0x32)
        for (uint16_t y = 0x14; y < 0xC8; y += 0x20)
            select_sprite(x, y, 0x176B, 0x82);
    for (uint16_t s = 0; s <= WILY; s += 2) {
        uint8_t bit = 1 << (s >> 1);
        uint16_t frame = bosses_beaten & bit ? 0x16B7 : 0x1693;
        if (s == stage_index) frame += 0x12;
        select_sprite(V16(SELECT_X + s), V16(SELECT_Y + s), frame, 2);
        if (!(bosses_beaten & bit)) {
            frame = V16(SELECT_FACE + s);
            if (s == WILY && bosses_beaten == ALL_MASTERS) frame = V16(SELECT_WILY_FACE);
            select_sprite(V16(SELECT_X + s), V16(SELECT_Y + s), frame, 2);
        }
        if (s != WILY) select_sprite(V16(SELECT_X + s), V16(SELECT_Y + s) + 0x20, V16(SELECT_NAME + s), 2);
    }
    if (bosses_beaten != ALL_MASTERS) select_sprite(0xA0, 0x5C, V16(SELECT_BIG + stage_index), 2);
    call_asm(FRAME_END);
}

/* can the stage at stage_index be chosen: not beaten yet, and Wily only after all six */
static int stage_open(void)
{
    if (bosses_beaten & (1 << (stage_index >> 1))) return 0;
    return stage_index != WILY || bosses_beaten == ALL_MASTERS;
}

/* the camera and the view, back to the top left of the map */
static const uint16_t view_vars[8] = { 0x5962, 0x5966, 0x5968, 0x596C, 0x5950, 0x5954, 0x5956, 0x595A };

// @lift D160 near nocheck
/* the stage select: Left/Right (or the stick) move, Enter (or fire) chooses a stage not yet
   beaten, which is then started (runs on into stage_start, D314). The screen is drawn again
   at every move and every game tick. F10: quit, cf set (quit_code 58h) */
void stage_select(void)
{
    stage_index = WILY;                     /* the middle */
    last_scancode = 0;
    input_bits = 0;
    ax = 0;
    for (int k = 0; k < 8; k++) V16(view_vars[k]) = 0;
    for (;;) {
        stage_select_draw();
        game_ticks = 0;
        for (;;) {                          /* until a move, a choice or a game tick */
            int move = 0;
            if (joystick_on) {
                call_asm(JOY_POLL);
                if (input_bits & (INPUT_LEFT | INPUT_RIGHT)) move = input_bits & INPUT_RIGHT ? 1 : -1;
            } else if (last_scancode == RELEASED(SC_RIGHT)) {
                last_scancode = 0;
                move = 1;
            } else if (last_scancode == RELEASED(SC_LEFT)) {
                last_scancode = 0;
                move = -1;
            }
            if (move) {                     /* round the seven stages */
                stage_index += 2 * move;
                if ((int16_t)stage_index > WILY) stage_index = 0;
                if ((int16_t)stage_index < 0) stage_index = WILY;
                ax = 0x0A;
                call_asm(PLAY_SOUND);
                break;
            }
            if (last_scancode == RELEASED(SC_F10)) {
                quit_code = QUIT_NORMAL;
                set_cf(1);
                return;
            }
            if (joystick_on ? (input_bits & 0x80) : last_scancode == RELEASED(SC_ENTER)) {
                last_scancode = 0;
                if (stage_open()) {
                    ax = 0x0B;
                    call_asm(PLAY_SOUND);
                    call_asm(STAGE_START);  /* its cf is ours */
                    return;
                }
            }
            if (game_ticks != 0) break;
            if (!joystick_on) idle();       /* (joy_poll lets time pass itself) */
        }
    }
}

/* a sprite drawn straight on the screen at x, y */
static void put_sprite(uint16_t x, uint16_t y, uint16_t frame)
{
    cx = x;
    dx = y;
    di = frame;
    call_vector(VID_PUT_SPRITE);
}

/* the weapon key for each weapon: P (Mega Buster), then the robot masters' */
static const uint8_t weapon_keys[7] = { SC_P, SC_B, SC_S, SC_W, SC_O, SC_L, SC_T };

// @lift CF0C near nocheck
/* the weapon menu (Esc in a stage): draw it over the screen with the lives, energy tanks
   and the bars of the weapons won, then wait for a weapon key, E (an energy tank fills the
   health), F10 (leave the stage: the player dies) or Esc. F4 calibrates the joystick (while
   it is held). The player's shots are stopped */
void mm3_weapon_menu(void)
{
    ax = 6;
    call_asm(PLAY_SOUND);
    bx = 0x40;                              /* six rows of ten cells, tiles 9..12h across */
    si = 0;
    for (;;) {
        for (cx = 9; cx != 0x13 && si < 0x3C; cx++, si++) {
            ah = V8(MENU_CELLS + si);
            call_vector(VID_PUT_CELL);
        }
        if (si >= 0x3C) break;
        bx += 0x20;
    }
    for (int k = 0; k < 7; k++)             /* the weapon letters P B S W O L T */
        put_sprite(0xA0 + 0x10 * k, 0x30, 0x0DCD + 0x12 * k);
    put_sprite(0x110, 0x48, 0x0D19);        /* lives */
    bx = lives * 2;
    put_sprite(0x120, 0x48, V16(DIGIT_FRAMES + bx));
    put_sprite(0x110, 0x68, 0x0D2B);        /* energy tanks */
    bx = energy_tanks * 2;
    put_sprite(0x120, 0x68, V16(DIGIT_FRAMES + bx));
    bx = 0xF4;                              /* the bars, from tile column 9 */
    cx = 9;
    dh = player_health;
    dl = 3;
    call_vector(VID_DRAW_BAR2);
    for (int w = 0; w < 6; w++) {
        cx++;
        if (bosses_beaten & (1 << w)) {
            dh = weapon_energy(w);
            dl = weapon_color(w);
            call_vector(VID_DRAW_BAR2);
        }
    }

    last_scancode = 0;
    for (;;) {
        if (joystick_on && last_scancode == RELEASED(SC_F4)) call_asm(JOY_CALIBRATE);
        if (last_scancode == RELEASED(SC_F10)) {
            player_health = 0;
            player_status = 0x41;
            break;
        }
        if (last_scancode == SC_ESC) break;
        if (last_scancode == RELEASED(SC_E) && player_health != FULL_HEALTH && energy_tanks != 0) {
            last_scancode = 0;
            energy_tanks--;
            player_health = FULL_HEALTH;
            break;
        }
        int chosen = -1;
        for (int w = 0; w < 7 && chosen < 0; w++)
            if (last_scancode == RELEASED(weapon_keys[w]) && (w == 0 || bosses_beaten & (1 << (w - 1))))
                chosen = w;
        if (chosen >= 0) {
            ax = chosen;
            weapon = chosen;
            break;
        }
        idle();
    }
    al = 0x7F;
    for (uint16_t shot = SHOT0; shot <= SHOT_LAST; shot += OBJ_SIZE) OB(shot, O_FLAGS) &= 0x7F;
    flags_logic(OB(SHOT_LAST, O_FLAGS));
    last_scancode = 0;
}

// @lift D132 near nocheck
/* F10 in a stage: show "Exit to DOS? (Y/N)" and wait for Y (cf set) or N (cf clear) */
void quit_prompt(void)
{
    put_message(MSG_QUIT);
    last_scancode = 0;
    while (last_scancode != RELEASED(SC_Y) && last_scancode != RELEASED(SC_N)) idle();
    int yes = last_scancode == RELEASED(SC_Y);
    last_scancode = 0;
    set_cf(yes);
}
