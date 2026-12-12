/* menus.c - Mega Man (MM1): the setup screen (text mode, before the game), the stage select,
 * and the wait for Space that several screens share. They wait for keys, so they are checked
 * by running them (rig -c) and comparing the screens with the original's; what they call the
 * rig calls through its address, for the verifier to check (see menus.h).
 *
 * Plain C (docs/CONVERTING.md): mm1_setup_run and mm1_stage_choose do the work, with results;
 * the @lift functions (nocheck) leave them in the registers as the original does. */
#include "menus.h"
#include "input_timer.h"

#define SELECT_PIECES   0x0C6A          /* stage select: the pieces of the screen (Mm1Placed) */
#define SELECT_SCREEN   29              /*   the screen, then a piece per robot master not beaten */
#define SELECT_BOSS_BG  20              /*   the screen behind a boss chosen */
#define SELECT_CURSOR   0x0D2A          /* the cursor for each stage_cursor (its byte offset here) */
#define SELECT_MIDDLE   0x0BA4          /* the middle piece, under the cursor */
#define CURSOR_STEP     6               /* stage_cursor: 0 Sonicman, 6 Voltman, 0Ch Dynaman */
#define CURSOR_LAST     0x0C

/* ---- the routines they call: the rig through their address (checked), the client as plain C ---- */

/* the joystick to input_bits (joystick_poll): the buttons' byte read (al) */
static uint8_t poll_joystick(void)
{
#if GAME_LIFT
    call_asm(A_JOYSTICK_POLL);
    return al;
#else
    Mm1Joy j;
    CHARGED(joystick_poll, j = mm1_joystick_read());
    return j.buttons;
#endif
}

/* play sound n (play_sound) */
static void sound(uint16_t n)
{
#if GAME_LIFT
    ax = n;
    call_far(SEG_CODE0, A_PLAY_SOUND, 0);
#else
    CHARGED(play_sound, mm1_sound_start(n));
#endif
}

/* queue frame `frame` at x, y (queue_sprite, through the menu's object at 1060h, list B) */
void mm1_queue_sprite_at(uint16_t frame, uint16_t x, uint16_t y)
{
    Mm1Obj *o = mm1_cobj(MENU_SPRITE);
    o->x = x;
    o->y = y;
#if GAME_LIFT
    ds = SEG_CODE0; si = MENU_SPRITE;
    di = frame;
    al = 2;
    call_far(SEG_CODE0, A_QUEUE_SPRITE, 0);
#else
    CHARGED(queue_sprite, mm1_sprite_queue(SEG_CODE0, o, frame, 2));
#endif
}

static void queue_placed(uint16_t off)
{
    const Mm1Placed *p = mm1_placed(off);
    mm1_queue_sprite_at(p->frame, p->x, p->y);
}

/* draw the queued sprites (draw_queued_sprites) and show the page */
static void show_page(void)
{
    VIA(call_asm(A_DRAW_QUEUED_SPRITES), draw_queued_sprites, mm1_sprites_draw());
    mm1_vid_present();
}

int mm1_call_load_sprites(uint16_t name, uint16_t frames, uint16_t to, uint16_t room)
{
#if GAME_LIFT
    ds = SEG_CODE0; dx = name;
    es = SEG_CODE0; di = frames;
    ax = to; cx = room;
    return !mm1_call_cf(A_LOAD_SPRITES);
#else
    Mm1Loaded r;
    CHARGED(load_sprites, r = mm1_load_sprites(SEG_CODE0, name, SEG_CODE0, frames, to, room));
    return !r.error;
#endif
}

int mm1_call_load_picture(uint16_t name)
{
#if GAME_LIFT
    ds = SEG_CODE0; dx = name;
    return !mm1_call_cf(A_LOAD_PICTURE);
#else
    int error;
    CHARGED(load_picture, error = mm1_load_picture(SEG_CODE0, name));
    return !error;
#endif
}

/* load the stage stage_now says (load_stage): 1 on an error */
static int load_stage_call(void)
{
#if GAME_LIFT
    return mm1_call_cf(A_LOAD_STAGE);
#else
    int error;
    CHARGED(load_stage, error = mm1_load_stage());
    return error != 0;
#endif
}

/* ---- the screens ---- */

/* time passes as if the original's delay loop ran this many instructions (it is timed by the
   CPU); interrupts are taken meanwhile, in small steps so that none is skipped */
void mm1_cpu_delay(uint32_t instructions)
{
    while (instructions) {
        uint32_t n = instructions < 256 ? instructions : 256;
        spend((int)n);
        instructions -= n;
    }
}

/* wait for Space, or the first joystick button when the joystick is on. The joystick is read
   all the time (its reading is timed); the keyboard is left to its interrupt */
int mm1_wait_for_space(void)
{
    int buttons = -1;
    for (;;) {
        if (joystick_on) {
            buttons = poll_joystick();
            if (input_bits & INPUT_FIRE) return buttons;
#if !GAME_LIFT
            if (last_scancode == KEY_J_UP) return buttons;      /* the client: a gamepad's A too */
#endif
        } else {
            if (last_scancode == KEY_SPACE_UP) return buttons;
#if !GAME_LIFT
            if (last_scancode == KEY_J_UP) return buttons;      /* the client: a gamepad's A too */
#endif
            idle();
        }
    }
}

/* draw the setup screen (draw_setup_menu; bx as the original has it) */
static void setup_draw(void)
{
#if GAME_LIFT
    bx = (uint16_t)(2 * setup_cursor);
    call_asm(A_DRAW_SETUP_MENU);
#else
    CHARGED(draw_setup_menu, mm1_setup_menu_draw());
#endif
}

/* the setup screen (80-column text): up/down choose a line, left/right its choice, Enter on
   the last line starts the game. Returns the vid_flags chosen (and sets them, and sound_on,
   joystick_on), or -1 on Esc. N then D before starting makes the player invincible: N sets
   bit 1 of sound_on and D flips bits 0-1, so sound_on is 1 at the end */
#if !GAME_LIFT
static uint8_t let_pass[128];                       /* the client: keys acted on when pressed, their release to let pass */
#endif

int mm1_setup_run(void)
{
#if !GAME_LIFT
    memset(let_pass, 0, sizeof let_pass);
#endif
    sh_bios_mode(2);                                /* 80x25 text */
    exit_code = 'X';
    setup_cursor = 0;
    setup_draw();
    for (;;) {
        uint8_t line = setup_cursor;
        uint16_t choice = setup_choice_ptr(line);
        int redraw = 0;
#if !GAME_LIFT
        /* the client: the arrows (and A or B changing a choice) act when pressed, as a menu
           should, not when let go as the original does: their release is then let pass.
           Enter, and A or B on the last line, still act when let go (the next screen waits for
           that release) */
        {
            uint8_t sc = last_scancode;
            int last = line == SETUP_LINES - 1;
            if (sc == (KEY_UP_UP & 0x7F) || sc == (KEY_DOWN_UP & 0x7F) || sc == (KEY_LEFT_UP & 0x7F)
                || sc == (KEY_RIGHT_UP & 0x7F) || (!last && (sc == (KEY_J_UP & 0x7F) || sc == (KEY_SPACE_UP & 0x7F)))) {
                let_pass[sc] = 1;
                last_scancode = (uint8_t)(sc | 0x80);
            } else if ((sc & 0x80) && let_pass[sc & 0x7F]) {
                let_pass[sc & 0x7F] = 0;
                last_scancode = 0;
            }
        }
        /* the client: a gamepad's A or B (J or Space) steps the line's choice round, and on the
           last line starts the game, as Enter does */
        if (last_scancode == KEY_J_UP || last_scancode == KEY_SPACE_UP) {
            if (line == SETUP_LINES - 1) last_scancode = KEY_ENTER_UP;
            else {
                last_scancode = 0;
                V8(choice) = V8(choice) == V8(choice + 1) ? 0 : (uint8_t)(V8(choice) + 1);
                setup_draw();
                continue;
            }
        }
#endif
        switch (last_scancode) {
        case KEY_UP_UP:
            last_scancode = 0;
            if (line > 0) { setup_cursor--; redraw = 1; }
            break;
        case KEY_DOWN_UP:
            last_scancode = 0;
            if (line < SETUP_LINES - 1) { setup_cursor++; redraw = 1; }
            break;
        case KEY_LEFT_UP:
            last_scancode = 0;
            if (V8(choice) != 0) { V8(choice)--; redraw = 1; }
            break;
        case KEY_RIGHT_UP:
            last_scancode = 0;
            if (V8(choice) != V8(choice + 1)) { V8(choice)++; redraw = 1; }
            break;
        case KEY_N_UP:
            last_scancode = 0;
            sound_on |= 2;
            break;
        case KEY_D_UP:
            last_scancode = 0;
            sound_on ^= 3;
            break;
        case KEY_ESC:
            return -1;
        case KEY_ENTER_UP:
            if (line == SETUP_LINES - 1) goto chosen;
            last_scancode = 0;
            break;
        default:
            idle();
        }
        if (redraw) setup_draw();
    }

chosen: {
    uint8_t flags = 0;
    if (sound_on == 1) flags |= VF_INVINCIBLE;      /* the N, D cheat */
    if (setup_animation_off) flags |= VF_NO_ANIMATION;
    if (setup_masking_off) flags |= VF_MASKING_OFF;
    sound_on = setup_sound_off ? 0 : 1;
    joystick_on = setup_joystick_off ? 0 : 1;
    if (setup_card == CARD_VGA) flags |= VF_EGA_DRIVER | VF_ON_VGA;
    else if (setup_card == CARD_EGA) flags |= VF_EGA_DRIVER;
    vid_flags = flags;                              /* CGA and Tandy: the CGA driver */
    return flags;
    }
}

#if GAME_LIFT
// @lift 4FBF near nocheck plain=mm1_setup_run
/* cf set on Esc (al from the original's last compare), else cf clear and al = vid_flags */
void mm1_setup_screen(void)
{
    ds = SEG_DATA0;
    int flags = mm1_setup_run();
    if (flags < 0) { al = KEY_RIGHT_UP; set_cf(1); return; }
    al = (uint8_t)flags;
    set_cf(0);
}
#endif /* GAME_LIFT */

/* the stage select's pieces first to last-1 */
static void queue_select_pieces(int first, int last)
{
    for (int i = first; i < last; i++) queue_placed((uint16_t)(SELECT_PIECES + i * sizeof(Mm1Placed)));
}

/* the stage select: before the intro stage is beaten it is the intro stage, after the three
   robot masters it is Wily's; else the screen with the three, left/right (or the joystick)
   move the cursor, Enter (or the button) picks a boss not yet beaten, and his picture is
   shown for a moment. Then the stage is loaded (load_stage). 1 on F10 or a load error.
   With the joystick the original's choice is where the stick is (let go: the middle again); the
   client moves the cursor a step each time the stick is pushed, and it stays (the stick is the
   keyboard's and the gamepad's here), takes Enter as well as the button, and the button only
   once let go since the screen came (the press that left the title is often still down: the
   original then picked the middle boss at once). The rig keeps the original */
int mm1_stage_choose(void)
{
#if !GAME_LIFT
    static int stick_was;                           /* the stick's last direction: -1, 0, 1 */
    static int fire_let_go;                         /* the button let go since the screen came */
#endif
    if (game_resume_at(MM1_AT_SELECT)) goto wait;   /* a run taken up again (game/resume.h) */
#if !GAME_LIFT
    stick_was = 0;
    fire_let_go = 0;
#endif
    if (!(bosses_beaten & STAGE_INTRO)) {
        stage_now = STAGE_INTRO;
        return load_stage_call();
    }
    if ((bosses_beaten & STAGE_MASTERS) == STAGE_MASTERS) {
        stage_now = STAGE_WILY;
        return load_stage_call();
    }
    if (!mm1_call_load_sprites(FILE_SELECT_FRM, SELECT_FRAMES, SEG_GFX_BUF, GFX_ROOM)) return 1;
    mm1_vid_clear(1);
    queue_select_pieces(0, SELECT_SCREEN);
    for (int b = 0; b < 3; b++)                     /* the robot masters not beaten yet */
        if (!(bosses_beaten & (1 << b))) queue_select_pieces(SELECT_SCREEN + b, SELECT_SCREEN + b + 1);
    show_page();
    stage_cursor = CURSOR_STEP;                     /* Voltman, in the middle */
    stage_now = STAGE_VOLT;
    last_scancode = 0;
    input_bits = 0;

    for (;;) {
    wait:
        game_safe_point(MM1_AT_SELECT);
        int moved = 0;
        if (joystick_on) {                          /* the stick's position is the choice */
            poll_joystick();
#if !GAME_LIFT
            int dir = input_bits & INPUT_LEFT ? -1 : input_bits & INPUT_RIGHT ? 1 : 0;
            if (dir > 0 && stick_was <= 0 && stage_cursor != CURSOR_LAST) { stage_cursor += CURSOR_STEP; stage_now <<= 1; moved = 1; }
            if (dir < 0 && stick_was >= 0 && stage_cursor != 0) { stage_cursor -= CURSOR_STEP; stage_now >>= 1; moved = 1; }
            stick_was = dir;
#else
            uint8_t want = STAGE_VOLT;
            stage_cursor = CURSOR_STEP;
            if (input_bits & (INPUT_LEFT | INPUT_RIGHT)) {
                want = STAGE_SONIC;
                stage_cursor = 0;
                if (input_bits & INPUT_RIGHT) { want = STAGE_DYNA; stage_cursor = CURSOR_LAST; }
            }
            if (want != stage_now) { stage_now = want; moved = 1; }
#endif
        } else if (last_scancode == KEY_RIGHT_UP) {
            last_scancode = 0;
            if (stage_cursor != CURSOR_LAST) { stage_cursor += CURSOR_STEP; stage_now <<= 1; moved = 1; }
        } else if (last_scancode == KEY_LEFT_UP) {
            last_scancode = 0;
            if (stage_cursor != 0) { stage_cursor -= CURSOR_STEP; stage_now >>= 1; moved = 1; }
        }
        if (moved) {
            sound(SND_CURSOR);
            mm1_queue_sprite_at(SELECT_MIDDLE, 0x84, 0x80);     /* the middle again */
            queue_placed((uint16_t)(SELECT_CURSOR + stage_cursor));
            show_page();
        }
        if (last_scancode == KEY_F10_UP) return 1;
        int chosen = joystick_on ? (input_bits & INPUT_FIRE) != 0 : last_scancode == KEY_ENTER_UP;
#if !GAME_LIFT
        if (joystick_on) {
            if (!chosen) fire_let_go = 1;
            else if (!fire_let_go) chosen = 0;
        }
        if (last_scancode == KEY_ENTER_UP || last_scancode == KEY_J_UP) chosen = 1;   /* Enter, a gamepad's A */
#endif
        if (!chosen) {
            if (!joystick_on && !moved) idle();
            continue;
        }
        sound(SND_CHOSEN);
        last_scancode = 0;
        input_bits = 0;
        if (!(stage_now & bosses_beaten)) break;    /* not one beaten already */
    }

    /* the boss chosen, big, for a moment */
    mm1_vid_clear(1);
    queue_select_pieces(0, SELECT_BOSS_BG);
    uint16_t picture = stage_cursor == 0 ? BOSS_PICTURE_SONIC
                     : stage_cursor == CURSOR_STEP ? BOSS_PICTURE_VOLT : BOSS_PICTURE_DYNA;
    mm1_queue_sprite_at(picture, 0x74, 0x80);
    mm1_queue_sprite_at((uint16_t)(picture - FRAME_SIZE), 0x74 + 0x18, 0x80 - 0x30);   /* his name */
    show_page();
    mm1_cpu_delay(12 * (0x10000 + 4));              /* 12 x 65536 loops */
    return load_stage_call();
}

#if GAME_LIFT
// @lift 4CE3 near nocheck plain=mm1_stage_choose
/* cf set on F10 or a load error */
void mm1_stage_select(void)
{
    set_cf(mm1_stage_choose());
}
#endif /* GAME_LIFT */
