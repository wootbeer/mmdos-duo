/* setup_text.c - Mega Man (MM1): the setup screen's text (in 80-column text mode, through the
 * BIOS) and a password screen nothing calls. */
#include "stage_play.h"

#define text_col        V8(0x11F3)
#define text_row        V8(0x11F2)
#define text_left       V8(0x11F4)
#define text_attr       V8(0x11F5)      /* 07h normal, 70h highlighted */
#define menu_cursor     V8(0x11F6)      /* the line the cursor is on */
#define MENU_TABLE      0x110D          /* per line: choice, last choice, then the texts */

// @lift 4F18 near
/* print the text that cs:bx points to (column, row, length, characters) in text_attr;
   bx steps to the next pointer, si to after the text */
void print_menu_item(void)
{
    si = V16(bx);
    bx += 2;
    uint16_t sbx = bx, scx = cx, sdx = dx;
    text_col = V8(si++);
    text_row = V8(si++);
    text_left = V8(si++);
    do {
        bh = 0; dh = text_row; dl = text_col;
        ah = 2;
        dos_int(0x10);                              /* cursor */
        bh = 0; bl = text_attr; cx = 1;
        al = V8(si);
        ah = 9;
        dos_int(0x10);                              /* the character */
        si++;
        text_col++;
    } while (--text_left);
    set_zf(1);
    dx = sdx; cx = scx; bx = sbx;
}

// @lift 4F6B near
/* draw the six lines of the setup screen: each line's title (highlighted on the cursor's line)
   and its choices (the one chosen highlighted) */
void draw_setup_menu(void)
{
    uint16_t sbx = bx;
    bx = MENU_TABLE;
    for (ch = 0; ch <= 5; ch++) {
        dl = V8(bx++);                              /* the choice */
        dh = V8(bx++);                              /* the last choice (0: no choices) */
        text_attr = 7;
        set_cf(ch < menu_cursor); set_zf(ch == menu_cursor);
        if (ch == menu_cursor) text_attr = 0x70;
        print_menu_item();
        if (dh == 0) continue;
        cl = 0;
        do {
            text_attr = 7;
            set_cf(cl < dl); set_zf(cl == dl);
            if (cl == dl) text_attr = 0x70;
            print_menu_item();
            cl++;
        } while (cl <= dh);
    }
    bh = 0; dx = 0;
    ah = 2;
    set_cf(0); set_zf(1);
    dos_int(0x10);                                  /* the cursor home */
    bx = sbx;
}

// @lift 5110 near
/* a password screen (PASS.FRM): the time picks one of 12 words, the player types it (A-Z, Space,
   -, Backspace, Enter). Two wrong tries end the game. cf set then.
   never called: no code reaches it, so not reached by the tests either */
void password_screen(void)
{
    dx = SEG_CODE0; ds = dx; dx = 0x1355;           /* PASS.FRM */
    di = SEG_CODE0; es = di; di = 0x0D7E;
    ax = SEG_GFX_BUF; cx = 0xFF00;
    call_asm(0x3165);
    if (get_cf()) return;
    call_asm(0x172C);                               /* the BIOS keyboard handler back */
    ax = SEG_CODE0; ds = ax;
    ah = 0x2C;
    dos_int(0x21);                                  /* the time */
    al = dh;
    dl = 0x0C;
    ah = al % dl; al = al / dl;                     /* seconds mod 12 */
    V8(0x1202) = ah;
    for (di = 0x0A; !(di & 0x8000); di--) V8(0x11F7 + di) = 0;   /* the typed letters */
    cx = 0;
    call_asm(VID_CLEAR);
    si = 0x1060;
    V16(si + O_X) = 0xA0;
    V16(si + O_Y) = 0x3C;
    di = 0x0D7E;
    al = 2;
    queue_sprite();
    V16(si + O_Y) = 0x64;
    al = V8(0x1202);
    ax = al * 0x12;
    di = 0x0D90 + ax;                               /* the word's picture */
    al = 2;
    queue_sprite();
    draw_queued_sprites();
    call_asm(VID_FLIP);
    V16(si + O_X) = 0x74;
    V16(si + O_Y) = 0x8C;
    for (;;) {
        ah = 0;
        dos_int(0x16);                              /* a key */
        bx = 8;
        if (al == ' ') al = 0;
        else if (al == '-') al = 1;
        else if (al >= 'A' && al <= 'Z') al = al - 'A' + 2;
        else if (al >= 'a' && al <= 'z') al = al - 'a' + 2;
        else if (al == 8) {                         /* Backspace: back one, a blank there */
            bx = 0; al = 0;
            if (V16(si + O_X) == 0x74) continue;
            V16(si + O_X) -= 8;
        } else if (al == 0x0D) {
            al = V8(0x1202);
            ax = al * 0x0B;
            bx = ax;
            for (di = 0x0A; !(di & 0x8000); di--) {
                al = V8(0x11F7 + di);
                if (al != V8(bx + di + 0x116E)) break;
            }
            if (di & 0x8000) {                      /* right */
                ax = SND_ITEM;
                play_sound();
                call_asm(0x1708);                   /* the game's keyboard handler again */
                set_cf(0);
                return;
            }
            if (--V8(0x1203) == 0) {                /* out of tries */
                call_asm(0x1708);
                exit_code = 'P';
                set_cf(1);
                return;
            }
            ax = SND_WRONG;
            play_sound();
            continue;
        } else continue;
        if (V16(si + O_X) == 0xCC) continue;        /* the line is full */
        uint16_t letter = ax, step = bx;
        ah = 0x12;
        ax = al * ah;
        di = 0x0E68 + ax;
        al = 2;
        queue_sprite();
        draw_queued_sprites();
        call_asm(VID_FLIP);
        bx = step; ax = letter;
        di = (uint16_t)(V16(si + O_X) - 0x74) >> 3;
        V8(0x11F7 + di) = al;
        V16(si + O_X) += bx;
    }
}
