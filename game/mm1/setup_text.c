/* setup_text.c - Mega Man (MM1): the setup screen's text (in 80-column text mode, through the
 * BIOS) and a password screen nothing calls.
 *
 * Plain C (docs/CONVERTING.md): the plain functions do the work; the @lift functions are the
 * routines for register code (the setup screen calls draw_setup_menu by its address). The
 * BIOS is register code: the bios_* helpers set its inputs as the original does. */
#include "menus.h"
#include "input_timer.h"

#define text_col        V8(0x11F3)
#define text_row        V8(0x11F2)
#define text_left       V8(0x11F4)
#define text_attr       V8(0x11F5)      /* ATTR_NORMAL or ATTR_LIT */
#define MENU_TABLE      0x110D          /* per line: choice, last choice, then the texts' pointers */
#define ATTR_NORMAL     0x07
#define ATTR_LIT        0x70            /* the line the cursor is on, the choice made */

/* a text: column, row, length, then the characters */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW { uint8_t col, row, len; } Mm1Text;
GAME_VIEW_END

/* ---- the BIOS ---- */

static void bios_cursor(uint8_t row, uint8_t col)
{
    bh = 0; dh = row; dl = col;
    ah = 2;
    dos_int(0x10);
}

/* character c in attribute attr, once, at the cursor */
static void bios_char(uint8_t c, uint8_t attr)
{
    bh = 0; bl = attr; cx = 1;
    al = c;
    ah = 9;
    dos_int(0x10);
}

/* ---- the setup screen ---- */

/* print the text at `text` (Mm1Text) in attribute attr, a character at a time; returns the
   offset after it. text_col, text_row and text_left follow along */
static uint16_t menu_text_print(uint16_t text, uint8_t attr)
{
    const Mm1Text *t = (const Mm1Text *)VPTR(text);
    text_col = t->col;
    text_row = t->row;
    text_left = t->len;
    uint16_t at = (uint16_t)(text + 3);
    do {
        bios_cursor(text_row, text_col);
        bios_char(V8(at), attr);
        at++;
        text_col++;
    } while (--text_left);
    return at;
}

/* print the text that the pointer at `ptr` points to in text_attr; returns the offset after it */
uint16_t mm1_menu_print(uint16_t ptr)
{
    return menu_text_print(V16(ptr), text_attr);
}

// @lift 4F18 near plain=mm1_menu_print
/* bx = the pointer: bx steps to the next one, si to after the text; cx, dx kept */
void print_menu_item(void)
{
    uint16_t next = (uint16_t)(bx + 2), scx = cx, sdx = dx;
    si = mm1_menu_print(bx);
    bx = next; cx = scx; dx = sdx;
    set_zf(1);
}

/* draw the six lines of the setup screen: each line's title (lit on the cursor's line) and
   its choices (the one chosen lit), then the cursor home. Returns the offset after the last
   text printed */
static uint16_t setup_menu_draw(void)
{
    uint16_t at = MENU_TABLE, end = 0;
    for (int line = 0; line < SETUP_LINES; line++) {
        uint8_t choice = V8(at), last = V8(at + 1);
        at += 2;
        text_attr = line == setup_cursor ? ATTR_LIT : ATTR_NORMAL;
        end = mm1_menu_print(at);
        at += 2;
        if (last == 0) continue;                    /* no choices */
        for (int c = 0; c <= last; c++) {
            text_attr = c == choice ? ATTR_LIT : ATTR_NORMAL;
            end = mm1_menu_print(at);
            at += 2;
        }
    }
    bios_cursor(0, 0);
    return end;
}

void mm1_setup_menu_draw(void)
{
    setup_menu_draw();
}

// @lift 4F6B near plain=mm1_setup_menu_draw
/* bx kept; si after the last text, cx the loops' ends (ch the lines, cl the last line's
   choices), dx = 0; cf clear, zf set */
void draw_setup_menu(void)
{
    uint16_t sbx = bx;
    uint8_t loop = cl;
    si = setup_menu_draw();
    for (int line = 0, at = MENU_TABLE; line < SETUP_LINES; line++) {
        uint8_t last = V8(at + 1);
        if (last) loop = (uint8_t)(last + 1);
        at += 2 + 2 * (1 + (last ? last + 1 : 0));
    }
    cl = loop; ch = SETUP_LINES;
    dx = 0;
    bx = sbx;
    set_cf(0); set_zf(1);
}

/* ---- the password screen ---- */

#define pass_word       V8(0x1202)      /* which of the 12 words */
#define pass_tries      V8(0x1203)
#define pass_typed(i)   V8(0x11F7 + (i))        /* 11 letters typed */
#define pass_answer(w, i) V8(0x116E + 0x0B * (w) + (i))
#define PASS_LETTERS    11
#define PASS_FRAMES     0x0D7E          /* PASS.FRM: the screen, the 12 words, then the letters */
#define PASS_WORDS      0x0D90
#define PASS_LETTER(n)  (0x0E68 + FRAME_SIZE * (n))   /* 0 blank, 1 -, 2.. A-Z */
#define PASS_LEFT       0x74            /* where the letters typed go */
#define PASS_RIGHT      0xCC
#define PASS_LINE       0x8C

/* a key from the BIOS (its ASCII) */
static uint8_t bios_key(void)
{
    ah = 0;
    dos_int(0x16);
    return al;
}

/* the time's seconds (DOS) */
static uint8_t dos_seconds(void)
{
    ah = 0x2C;
    dos_int(0x21);
    return dh;
}

/* queue frame at the password screen's object and draw it */
static void pass_show(Mm1Obj *o, uint16_t frame, int draw)
{
    mm1_sprite_queue(SEG_CODE0, o, frame, 2);
    if (draw) { mm1_sprites_draw(); mm1_vid_present(); }
}

/* the password screen (PASS.FRM): the time picks one of 12 words, the player types it (A-Z,
   Space, -, Backspace, Enter). Two wrong tries end the game. 1 if typed right, 0 if not (or
   the file could not be loaded) */
int mm1_password_run(void)
{
    Mm1Loaded frm;
    CHARGED(load_sprites, frm = mm1_load_sprites(SEG_CODE0, FILE_PASS_FRM, SEG_CODE0, PASS_FRAMES, SEG_GFX_BUF, GFX_ROOM));
    if (frm.error) return 0;
    CHARGED(keyboard_restore, mm1_keyboard_restore());     /* the BIOS's keyboard handler back */
    pass_word = dos_seconds() % 12;
    for (int i = 0; i < PASS_LETTERS; i++) pass_typed(i) = 0;
    mm1_vid_clear(0);
    Mm1Obj *o = mm1_cobj(MENU_SPRITE);
    o->x = 0xA0; o->y = 0x3C;
    pass_show(o, PASS_FRAMES, 0);
    o->y = 0x64;
    pass_show(o, (uint16_t)(PASS_WORDS + FRAME_SIZE * pass_word), 1);   /* the word's picture */
    o->x = PASS_LEFT; o->y = PASS_LINE;
    for (;;) {
        uint8_t k = bios_key(), letter;
        int step = 8;
        if (k == ' ') letter = 0;
        else if (k == '-') letter = 1;
        else if (k >= 'A' && k <= 'Z') letter = (uint8_t)(k - 'A' + 2);
        else if (k >= 'a' && k <= 'z') letter = (uint8_t)(k - 'a' + 2);
        else if (k == 8) {                          /* Backspace: back one, a blank there */
            if (o->x == PASS_LEFT) continue;
            o->x -= 8;
            step = 0; letter = 0;
        } else if (k == 0x0D) {
            int i = PASS_LETTERS - 1;
            while (i >= 0 && pass_typed(i) == pass_answer(pass_word, i)) i--;
            if (i < 0) {                            /* right */
                mm1_sound_start(SND_ITEM);
                CHARGED(keyboard_install, mm1_keyboard_install());
                return 1;
            }
            if (--pass_tries == 0) {                /* out of tries */
                CHARGED(keyboard_install, mm1_keyboard_install());
                exit_code = 'P';
                return 0;
            }
            mm1_sound_start(SND_WRONG);
            continue;
        } else continue;
        if (o->x == PASS_RIGHT) continue;           /* the line is full */
        pass_show(o, PASS_LETTER(letter), 1);
        pass_typed((o->x - PASS_LEFT) >> 3) = letter;
        o->x += step;
    }
}

// @lift 5110 near plain=mm1_password_run
/* cf set if the word was not typed right. Never called: no code reaches it, so not reached by
   the tests either */
void password_screen(void)
{
    set_cf(!mm1_password_run());
}
