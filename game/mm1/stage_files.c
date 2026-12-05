/* stage_files.c - Mega Man (MM1): loading a stage's files (.BIN overlay, .FRM graphics, .SCN map,
 * .BLK tiles) and hooking the overlay up to the engine. */
#include "overlay.h"

/* close the open file (DOS 3Eh) */
static void close_file(void)
{
    bx = file_handle;
    ax = 0x3E00;
    dos_int(0x21);
}

/* write a three-letter extension after the dot of the stage's file name */
static void set_extension(const char *ext)
{
    ds = M16(SEG_CODE0, 0x1327);            /* the far pointer's segment */
    dx = stage_file_off;
    bx = stage_file_dot;
    for (int i = 0; i < 3; i++) D8(bx + 1 + i) = ext[i];
}

// @lift 3274 near
/* load a .BLK file (ds:dx = its name): 256 tiles of 80h and 256 of 20h packed bytes, each handed
   to the video code, then 400h bytes of tile kinds. cf set on error (exit_code says which) */
void load_block_file(void)
{
    V16(0x1224) = ds;
    V16(0x1222) = dx;
    ax = 0x3D00;
    dos_int(0x21);
    if (get_cf()) {
        exit_code = 'O';
        bx = file_handle;
        return;
    }
    file_handle = ax;
    static const struct { uint16_t size, convert; } parts[2] = { { 0x80, 0x1380 }, { 0x20, 0x1382 } };
    for (int p = 0; p < 2; p++) {
        di = 0;
        for (uint16_t n = 0x100; n; n--) {
            cx = n;
            es = SEG_CODE0; si = file_header; ax = parts[p].size;
            call_asm(0x1898);                       /* read and unpack ax bytes to es:si */
            if (get_cf()) goto failed;
            call_asm(V16(parts[p].convert));        /* to the card's format, at di */
        }
        cx = 0;
    }
    es = SEG_DATA0; si = tile_kind; ax = 0x400;
    call_asm(0x1898);
    if (get_cf()) goto failed;
    close_file();
    set_cf(0);
    return;
failed:
    exit_code = 'R';
    close_file();
    set_cf(1);
}

// @lift 3303 near
/* load the stage whose file name is at cs:bx (cx = the dot in it): the .BIN overlay to 2FB0,
   the .FRM graphics, the .SCN map (and the row table for it) and the .BLK tiles. cf on error */
void load_stage_files(void)
{
    stage_file_off = bx;
    stage_file_dot = cx;
    ax = 0x3D00;
    set_extension("BIN");
    V16(0x1224) = ds; V16(0x1222) = dx;
    dos_int(0x21);
    if (get_cf()) { exit_code = 'O'; return; }
    file_handle = ax;
    bx = ax; cx = 0x4000; ds = SEG_STAGE_BUF; dx = 0; ax = 0x3F00;
    dos_int(0x21);
    if (get_cf()) { exit_code = 'R'; goto close_failed; }
    close_file();
    ovl_loaded();                                   /* its routines in C from now on */

    set_extension("FRM");
    es = SEG_STAGE_BUF; di = 0x32; ax = SEG_GFX_BUF; cx = 0xFF00;
    call_asm(0x3165);                               /* load a .FRM file */
    if (get_cf()) return;

    ax = 0x3D00;
    set_extension("SCN");
    V16(0x1224) = ds; V16(0x1222) = dx;
    bx = stage_file_dot;
    dos_int(0x21);
    if (get_cf()) { exit_code = 'O'; return; }
    file_handle = ax;
    bx = ax; cx = 0x0D; ds = SEG_CODE0; dx = file_header; ax = 0x3F00;
    dos_int(0x21);
    if (get_cf()) { exit_code = 'R'; goto close_failed; }
    es = SEG_DATA0; si = stage_map;
    cl = V8(file_header + 2);
    ax = V8(file_header) * cl;                      /* width * height bytes of map */
    call_asm(0x1898);
    if (get_cf()) { exit_code = 'R'; goto close_failed; }
    close_file();

    ds = SEG_DATA0;
    map_width = V16(file_header);
    DATA16(0x8830) = (uint16_t)((map_width - 0x14) << 4);     /* the camera's limits */
    map_height = V16(file_header + 2);
    DATA16(0x8834) = (uint16_t)((map_height - 0x0C) << 4);
    uint32_t screen = (uint32_t)map_width * 0x0C;
    ax = (uint16_t)screen; dx = (uint16_t)(screen >> 16);
    DATA16(0x8836) = ax;
    ax = 0;
    for (bx = 0; bx < 0x190; bx += 2) {             /* the row table */
        DATA16(map_rows + bx) = ax;
        ax += map_width;
    }
    cx = 0;

    set_extension("BLK");
    load_block_file();
    return;
close_failed:
    close_file();
    set_cf(1);
}

// @lift 4BD9 near
/* load the stage stage_now says (or the one picked on the stage select), hook its overlay up
   to the engine and put the player at its start. cf on error */
void load_stage(void)
{
    if (stage_now == 0x40) { bx = 0x12F5; cx = 0x12FA; }           /* SECUR. */
    else if (stage_now == 0x80) { bx = 0x131B; cx = 0x1320; }      /* WILEY. */
    else {
        ax = V16(0x0D3C);                                           /* stage select cursor */
        if (ax == 0) { bx = 0x12FF; cx = 0x1304; }                  /* SONIC. */
        else if (ax == 6) { bx = 0x1309; cx = 0x130D; }            /* VOLT. */
        else { bx = 0x1312; cx = 0x1316; }                          /* DYNA. */
    }
    load_stage_files();
    if (get_cf()) return;

    ds = SEG_STAGE_BUF;
    /* the overlay starts with its entry points... */
    for (int i = 0; i < 5; i++) V16(STAGE_START + 4 * i) = D16(2 * i);
    /* ...and gets the engine's in return */
    D16(0x0A) = PLAYER;       D16(0x0C) = SEG_CODE0;
    D16(0x0E) = stage_map;    D16(0x10) = SEG_DATA0;
    D16(0x12) = 0;            D16(0x14) = SEG_DATA0;
    D16(0x16) = 0x34DB;       D16(0x18) = SEG_CODE0;    /* queue_sprite */
    D16(0x1A) = V16(0x138C);  D16(0x1C) = V16(0x138E);  /* draw a bar */
    D16(0x1E) = V16(0x1384);  D16(0x20) = V16(0x1386);  /* draw a tile */
    D16(0x22) = 0x388A;       D16(0x24) = SEG_CODE0;    /* move_object_x */
    D16(0x26) = 0x39A1;       D16(0x28) = SEG_CODE0;    /* move_object_y */
    D16(0x2A) = 0x44B5;       D16(0x2C) = SEG_CODE0;    /* collide_with_player */
    D16(0x2E) = 0x3747;       D16(0x30) = SEG_CODE0;    /* play_sound */
    ax = 0;
    input_bits = 0; last_scancode = 0; screen_state = 0;
    auto_scroll = 0; door_tile = 0;
    al = 1;
    place_player_at_start();
    V8(PLAYER + O_ENERGY) = 0x20;
    set_cf(0);
}
