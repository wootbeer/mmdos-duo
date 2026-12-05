/* menus.c - Mega Man (MM1): the setup screen (text mode, before the game), the stage select,
 * and the wait for Space that several screens share. They wait for keys, so they are checked
 * by running them (rig -c) and comparing the screens with the original's; what they call is
 * checked by the verifier through call_asm (see menus.h). */
#include "menus.h"

#define MENU_SPRITE     0x1060          /* an object used just to draw a sprite at a place */
#define SELECT_PIECES   0x0C6A          /* stage select: per piece the frame, x and y (6 bytes) */
#define SELECT_CURSOR   0x0D2A          /* the cursor for each stage_cursor, the same way */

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

/* queue frame `frame` at x, y (through the menu's object at 1060h, list B) */
void mm1_queue_sprite_at(uint16_t frame, uint16_t x, uint16_t y)
{
    ds = SEG_CODE0;
    si = MENU_SPRITE;
    V16(si + O_X) = x;
    V16(si + O_Y) = y;
    di = frame;
    al = 2;
    call_far(SEG_CODE0, A_QUEUE_SPRITE, 0);
}

/* queue the stage select's pieces `first` to `last` (indexes into the table at 0C6Ah) */
static void queue_select_pieces(int first, int last)
{
    for (int i = first; i < last; i++)
        mm1_queue_sprite_at(V16(SELECT_PIECES + 6 * i), V16(SELECT_PIECES + 6 * i + 2), V16(SELECT_PIECES + 6 * i + 4));
}

/* draw the queued sprites and show the page */
static void show_page(void)
{
    call_asm(A_DRAW_QUEUED_SPRITES);
    call_asm(VID_FLIP);
}

/* wait for Space, or the first joystick button when the joystick is on. The joystick is read
   all the time (its reading is timed); the keyboard is left to its interrupt */
void mm1_wait_for_space(void)
{
    for (;;) {
        if (joystick_on) {
            call_asm(A_JOYSTICK_POLL);
            if (input_bits & INPUT_FIRE) return;
        } else {
            if (last_scancode == KEY_SPACE_UP) return;
            idle();
        }
    }
}

// @lift 4FBF near nocheck
/* the setup screen (80-column text): up/down choose a line, left/right its choice, Enter on
   the last line starts the game. Returns cf set on Esc, else cf clear and al = vid_flags as
   chosen (80h EGA driver, 40h VGA, 8 invincible, 4 animation off, 1 masking off), and
   sound_on / joystick_on set. N then D before starting makes the player invincible: N sets
   bit 1 of sound_on and D flips bits 0-1, so sound_on is 1 at the end */
void mm1_setup_screen(void)
{
    ds = SEG_DATA0;
    ax = 0x0002;
    dos_int(0x10);                                  /* 80x25 text */
    exit_code = 'X';
    bx = 0;
    setup_cursor = 0;
    call_asm(A_DRAW_SETUP_MENU);
    for (;;) {
        uint8_t line = setup_cursor;
        uint16_t choice = setup_choice_ptr(line);
        int redraw = 0;
        switch (last_scancode) {
        case KEY_UP_UP:
            last_scancode = 0;
            if (line > 0) { setup_cursor--; redraw = 1; }
            break;
        case KEY_DOWN_UP:
            last_scancode = 0;
            if (line < 5) { setup_cursor++; redraw = 1; }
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
            al = KEY_RIGHT_UP;                      /* from the original's last compare */
            set_cf(1);
            return;
        case KEY_ENTER_UP:
            if (line == 5) goto chosen;
            last_scancode = 0;
            break;
        default:
            idle();
        }
        if (redraw) {
            bx = 2 * setup_cursor;
            call_asm(A_DRAW_SETUP_MENU);
        }
    }

chosen: {
    uint8_t flags = 0;
    if (sound_on == 1) flags |= 8;                  /* the N, D cheat */
    if (setup_animation_off) flags |= 4;
    if (setup_masking_off) flags |= 1;
    sound_on = setup_sound_off ? 0 : 1;
    joystick_on = setup_joystick_off ? 0 : 1;
    if (setup_card == 2) flags |= 0xC0;             /* VGA: the EGA driver on a VGA */
    else if (setup_card == 1) flags |= 0x80;        /* EGA */
    vid_flags = flags;                              /* CGA and Tandy: the CGA driver */
    al = flags;
    set_cf(0);
    }
}

// @lift 4CE3 near nocheck
/* the stage select: before the intro stage is beaten it is the intro stage, after the three
   robot masters it is Wily's; else the screen with the three, left/right (or the joystick)
   move the cursor, Enter (or the button) picks a boss not yet beaten, and his picture is
   shown for a moment. Then the stage is loaded (load_stage). cf set on F10 or a load error */
void mm1_stage_select(void)
{
    if (!(bosses_beaten & 0x40)) {
        stage_now = 0x40;                           /* the intro stage */
        call_asm(A_LOAD_STAGE);
        return;
    }
    if ((bosses_beaten & 7) == 7) {
        stage_now = 0x80;                           /* Wily's */
        call_asm(A_LOAD_STAGE);
        return;
    }
    ds = SEG_CODE0; dx = 0x1367;                    /* SELECT.FRM */
    es = SEG_CODE0; di = 0x0B80;
    ax = SEG_GFX_BUF; cx = 0xFF00;
    call_asm(A_LOAD_SPRITES);
    if (get_cf()) return;
    cx = 1;
    call_asm(VID_CLEAR);
    queue_select_pieces(0, 29);                     /* the screen */
    for (int b = 0; b < 3; b++)                     /* the robot masters not beaten yet */
        if (!(bosses_beaten & (1 << b))) queue_select_pieces(29 + b, 30 + b);
    show_page();
    stage_cursor = 6;                               /* Voltman, in the middle */
    stage_now = 2;
    last_scancode = 0;
    input_bits = 0;

    for (;;) {
        int moved = 0;
        if (joystick_on) {                          /* the stick's position is the choice */
            call_asm(A_JOYSTICK_POLL);
            uint8_t want = 2;
            stage_cursor = 6;
            if (input_bits & (INPUT_LEFT | INPUT_RIGHT)) {
                want = 1;
                stage_cursor = 0;
                if (input_bits & INPUT_RIGHT) { want = 4; stage_cursor = 0x0C; }
            }
            if (want != stage_now) { stage_now = want; moved = 1; }
        } else if (last_scancode == KEY_RIGHT_UP) {
            last_scancode = 0;
            if (stage_cursor != 0x0C) { stage_cursor += 6; stage_now <<= 1; moved = 1; }
        } else if (last_scancode == KEY_LEFT_UP) {
            last_scancode = 0;
            if (stage_cursor != 0) { stage_cursor -= 6; stage_now >>= 1; moved = 1; }
        }
        if (moved) {
            ax = SND_CURSOR;
            call_far(SEG_CODE0, A_PLAY_SOUND, 0);
            mm1_queue_sprite_at(0x0BA4, 0x84, 0x80);    /* the middle again */
            uint16_t c = SELECT_CURSOR + stage_cursor;
            mm1_queue_sprite_at(V16(c), V16(c + 2), V16(c + 4));
            show_page();
        }
        if (last_scancode == KEY_F10_UP) { set_cf(1); return; }
        int chosen = joystick_on ? (input_bits & INPUT_FIRE) != 0 : last_scancode == KEY_ENTER_UP;
        if (!chosen) {
            if (!joystick_on && !moved) idle();
            continue;
        }
        ax = SND_CHOSEN;
        call_far(SEG_CODE0, A_PLAY_SOUND, 0);
        last_scancode = 0;
        input_bits = 0;
        if (!(stage_now & bosses_beaten)) break;    /* not one beaten already */
    }

    /* the boss chosen, big, for a moment */
    cx = 1;
    call_asm(VID_CLEAR);
    queue_select_pieces(0, 20);
    uint16_t picture = stage_cursor == 0 ? 0x0BEC : stage_cursor == 6 ? 0x0C22 : 0x0C58;
    mm1_queue_sprite_at(picture, 0x74, 0x80);
    mm1_queue_sprite_at(picture - 0x12, 0x74 + 0x18, 0x80 - 0x30);
    show_page();
    mm1_cpu_delay(12 * (0x10000 + 4));              /* 12 x 65536 loops */
    call_asm(A_LOAD_STAGE);
}
