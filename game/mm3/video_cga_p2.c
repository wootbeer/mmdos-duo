/* video_cga_p2.c - the second half of Mega Man 3's CGA driver (7A6D-7E8D): sprites, showing the
 * page, animated tiles, drawing straight on the screen, and freeing the memory. The init at 7EFA
 * puts these in the driver table at 5E19-5E2D.
 *
 * Pages are 336x224 buffers in main memory (84 bytes a row) with their background copy at
 * +4980h; the screen at B800 is 320x200, 80 bytes a row, even rows at 0 and odd rows at 2000h. */
#include "video_cga_p2.h"

void cga_draw_tile(void);
void ega_anim_tile(void);

/* the CRT status port (3DAh) from the BIOS's CRTC address */
static uint16_t cga_status_port(void)
{
    uint16_t crtc = M16(0x40, 0x63);
    return (crtc & 0xFF00) | (uint8_t)(crtc + 6);
}

// @lift 7A6D near timed
/* draw the sprite set up in spr_* from ds:si (a mask byte and a pixel byte for each 4 pixels) at
   es:di. On a page with masking on, only where the background copy (+4980h) lets it; on the
   screen (draw_page = B800) the rows alternate between the banks. Returns cx = 0. (The time:
   the original's instructions, 13 or 9 a byte and some a row) */
void cga_put_sprite(void)
{
    int cols = spr_cols ? spr_cols : 256, nrows = spr_rows ? spr_rows : 256;
    bx = spr_stride;
    bl -= spr_cols;
    spr_src_skip = bx << 1;
    bx = sprite_row_bytes;
    bl -= spr_cols;
    spr_dst_skip = bx;
    bx = 0x4980;
    uint8_t rows = spr_rows;

    if (draw_page == CGA_SCREEN) {
        bx = sprite_y & 2 ? 0xE000 : 0x1FB0;    /* from an odd row back to the even bank, or on */
        spend(11 + 3 + (sprite_y & 2 ? 1 : 0) + nrows * (6 + 9 * cols) + 1);
        do {
            uint8_t c = spr_cols;
            do {
                al = (M8(ds, si) & M8(es, di)) | M8(ds, si + 1);
                SET8(es, di, al);
                si += 2;
                di++;
            } while (--c);
            si += spr_src_skip;
            di += spr_dst_skip + bx;
            bx ^= 0xFFB0;
        } while (--rows);
        set_cf(0); set_zf(0);
    } else {
        int masked = !(video_flags & (VF_NO_MASKING | VF_SPRITE_OPAQUE));
        spend(15 + nrows * (4 + (masked ? 13 : 9) * cols));
        do {
            uint8_t c = spr_cols;
            do {
                if (masked) {
                    uint8_t back = M8(es, bx + di);
                    al = (~back | M8(ds, si)) & M8(es, di);
                    ah = back & M8(ds, si + 1);
                    al |= ah;
                } else {
                    al = (M8(ds, si) & M8(es, di)) | M8(ds, si + 1);
                }
                SET8(es, di, al);
                si += 2;
                di++;
            } while (--c);
            si += spr_src_skip;
            flags_add16(di, spr_dst_skip);
            di += spr_dst_skip;
        } while (--rows);
    }
    cx = 0;
}

// @lift 7B2E near timed
/* 5E19: draw a sprite on the draw page; bx = descriptor (SPR_*), as ega_draw_sprite. Clips it
   at the left and right edges and mirrors its graphics in place when the mirror flag changes.
   (The time: the original's instructions on each path) */
void cga_draw_sprite(void)
{
    spend(31 + 6 + 5);
    uint16_t sds = ds, ssi = si, sbx = bx;
    uint16_t d = bx;
    es = ds;
    video_flags |= V8(d + SPR_VFLAGS);
    spr_flags = V8(d + SPR_FLAGS);
    spr_cols = V8(d + SPR_COLS);
    spr_rows = V8(d + SPR_ROWS);
    spr_stride = V16(d + SPR_STRIDE);
    spr_height = V16(d + SPR_HEIGHT);
    spr_shift_size = V16(d + SPR_SHIFT);
    cx = V16(d + SPR_X);
    di = V16(d + SPR_Y);
    dx = V16(d + SPR_FRAME);
    si = V16(d + SPR_DATA);
    ds = V16(d + SPR_DATA + 2);
    spr_flags ^= M8(ds, si - 1);                /* the way the graphics face now */
    uint16_t data = si;
    sprite_y = di;
    di = V16((uint16_t)(sprite_row_table + di));
    if (dx) spend(2 + 3 * dx);
    for (; dx; dx--) si += spr_stride * 2;      /* to the frame (frame 0 in all the tests' calls) */

    ax = view_x & 0xFFF0;
    cx = (uint16_t)((int16_t)(cx - ax) >> 2);   /* column in bytes */
    if (cx & 0x8000) {                          /* off the left edge */
        cx = -cx;
        uint8_t cols = spr_cols;
        spr_cols = cols - cl;
        spend(3);
        if (!((int8_t)cols > (int8_t)cl)) { spend(1); goto done; }  /* all of it: not reached by the tests */
        spend(3);
        si += cx << 1;
        cx = 0;
    }
    di += cx;
    ax = spr_cols + cx;
    spend(6 + 2);
    if ((int16_t)ax > (int16_t)sprite_row_bytes) {  /* off the right edge */
        spr_cols -= (uint8_t)(ax - sprite_row_bytes);
        spend(1);
    }
    ax -= sprite_row_bytes;

    if (spr_flags & 0x80) {                     /* mirror: reverse each row, pixels and masks */
        uint16_t ssi2 = si, sdi2 = di;
        SET8(ds, data - 1, ~M8(ds, data - 1));
        dx = (spr_stride - 1) * 2;              /* from a row's first pair to its last */
        bx = bit_reverse;                       /* here: the 4 pixels of a byte in reverse order */
        uint16_t row = data, n = spr_height;
        spend(11 + 2);
        do {
            spend(2 + 4);
            for (int half = 0; half < 2; half++) {  /* the mask bytes, then the pixel bytes */
                uint16_t a = row + half, b = row + dx + half;
                spend(2 + 5);
                do {
                    spend(11);
                    uint8_t va = M8(ds, a), vb = M8(ds, b);
                    al = M8(es, (uint16_t)(bx + vb));
                    ah = M8(es, (uint16_t)(bx + va));
                    SET8(ds, a, al);
                    SET8(ds, b, ah);
                    a += 2;
                    b -= 2;
                } while (a <= b);
            }
            row += dx + 2;
        } while (--n);
        cx = 0;
        si = ssi2; di = sdi2;
    }
    es = draw_page;
    spend(2);
    cga_put_sprite();
done:
    bx = sbx; si = ssi; ds = sds;
    video_flags &= ~VF_SPRITE_OPAQUE;
    flags_logic(video_flags);
}

// @lift 7C28 near
/* 5E1B: wait for cx vertical retraces; returns cx = 0 */
void cga_wait_retraces(void)
{
    uint16_t sdx = dx;
    dx = cga_status_port();
    spend(7);                                   /* the reads at the original's instruction counts */
    for (;;) {
        while (!((al = inb(dx)) & 8)) spend(3); /* the start */
        spend(3);
        while ((al = inb(dx)) & 8) spend(3);    /* the end */
        if (!--cx) break;
        spend(4);
    }
    dx = sdx;
    set_cf(0); set_zf(1);
}

// @lift 7C46 near timed
/* 5E1D: copy the draw page to the screen from view_row and the fine scroll, once the retrace
   is over (200 rows of 80 bytes into the two banks). Returns bx = draw_page. */
void cga_show_page(void)
{
    uint16_t sds = ds;
    si = fine_scroll >> 2 & 3;
    di = view_row * 2;
    si += V16(row_offset + di);
    bx = draw_page;
    cx = CGA_SCREEN;
    dx = cga_status_port();
    spend(15);                                  /* the reads at the original's instruction counts */
    while ((al = inb(dx)) & 8) spend(3);
    spend(2 + 4);
    ds = bx;
    es = cx;
    di = 0;
    for (cx = 100; cx; cx--) {                  /* an even row, then an odd one */
        dx = cx;
        spend(2);                               /* the time row by row after each copy (rep movsw), */
        copy_bytes(ds, si, es, di, 80);         /* so a frame that ends during it shows what the original's would */
        spend(41 + 3);
        si += 80 + 4;
        di += 80 + 0x1FB0;
        copy_bytes(ds, si, es, di, 80);
        spend(41 + 4);
        si += 80 + 4;
        di += 80;
        flags_sub16(di, 0x2000);
        di -= 0x2000;
    }
    spend(3);
    ds = sds;
    bx = draw_page;
}

// @lift 7CA2 near timed
/* 5E1F: draw the animated tiles of the screen on the draw page (unless Animation is off).
   (The time: the original's instructions, 7 a tile, 8 a row and 12) */
void cga_animate_tiles(void)
{
    if (video_flags & VF_NO_ANIMATION) {
        spend(3);
        set_cf(0); set_zf(0);
        return;
    }
    spend(12 + 14 * (8 + 21 * 7));
    uint16_t sds = ds;
    es = draw_page;
    ax = MAP_SEG;
    ds = ax;
    di = 0;
    si = map_screen;
    bh = 0;
    for (int row = 0; row < 14; row++) {
        uint16_t start = si;
        for (cx = 21; cx; cx--) {
            bl = M8(ds, si);
            al = M8(ds, bx);                    /* the tile's attributes */
            if (al & 0x0C) { spend(1); ega_anim_tile(); }
            di += 4;
            si++;
        }
        si = start;
        di += 0x540 - 21 * 4;                   /* 16 rows down, back to the left */
        flags_add16(si, map_stride);
        si += map_stride;
    }
    ds = sds;
}

// @lift 7CE6 near
/* 5E23: draw tile ah straight on the screen at row bx/2 (even), column cx (16 pixels) */
void cga_draw_tile_shown(void)
{
    uint16_t sds = ds, sbx = bx, scx = cx, ssi = si;
    bx >>= 1;
    si = bx << 1;
    di = V16(row_offset + bx) - si + (cx << 2); /* rows of 54h less 2 a row: 50h a row pair */
    ds = cga_tiles_seg;
    es = CGA_SCREEN;
    al = 0;
    ax >>= 2;                                   /* tile ah: 64 bytes */
    si = ax;
    for (int k = 0; k < 8; k++) {
        copy_bytes(ds, si, es, di, 4);          /* even row */
        si += 4;
        di += 4 + 0x1FFC;
        copy_bytes(ds, si, es, di, 4);          /* odd row */
        si += 4;
        di += 4;
        flags_sub16(di, 0x1FB4);
        di -= 0x1FB4;
    }
    ds = sds; bx = sbx; cx = scx; si = ssi;
}

// @lift 7D29 near
/* 5E25: draw an energy bar straight on the screen at row bx/2, column cx, dh units */
void cga_draw_bar_shown(void)
{
    uint16_t sbx = bx;
    di = V16(screen_row_offset + bx) + (cx << 2) + 3;
    SET8(CGA_SCREEN, di, 0);
    SET8(CGA_SCREEN, di + 1, 0);
    di += 0x1FB0;                               /* the odd row above */
    for (int k = 0; k < 32; k++) {              /* from the bottom: a lit row, a dark row */
        bx = 0;
        if ((int8_t)--dh >= 0) bl = 0xFF;
        SET8(CGA_SCREEN, di, bl);
        SET8(CGA_SCREEN, di + 1, bl);
        SET8(CGA_SCREEN, di - 0x2000, bh);
        SET8(CGA_SCREEN, di - 0x1FFF, bh);
        flags_sub16(di, 0x50);
        di -= 0x50;
    }
    bx = sbx;
}

// @lift 7D72 near
/* 5E27: draw the sprite of object di straight on the screen at its position plus (cx, dx),
   opaque: builds a descriptor at shown_sprite from the graphics header and draws it with
   cga_draw_sprite on B800 */
void cga_draw_sprite_shown(void)
{
    uint16_t sds = ds, ses = es, sbx = bx, ssi = si;
    cx += V16(di + 8);
    dx += V16(di + 0xA);
    si = V16(di + 0xE);
    es = V16(di + 0x10);
    V8(shown_sprite + SPR_FLAGS) = 0;
    V8(shown_sprite + SPR_VFLAGS) = VF_SPRITE_OPAQUE;
    ah = 0;
    al = M8(es, si++);                          /* header: columns, rows, shift size, flags */
    V8(shown_sprite + SPR_COLS) = al;
    V16(shown_sprite + SPR_STRIDE) = ax;
    al = M8(es, si++);
    V8(shown_sprite + SPR_ROWS) = al;
    V16(shown_sprite + SPR_HEIGHT) = ax;
    ax = M16(es, si);
    V16(shown_sprite + SPR_SHIFT) = ax;
    si += 3;
    V16(shown_sprite + SPR_X) = cx;
    dx <<= 1;
    V16(shown_sprite + SPR_Y) = dx;
    V16(shown_sprite + SPR_FRAME) = 0;
    V16(shown_sprite + SPR_DATA) = si;
    V16(shown_sprite + SPR_DATA + 2) = es;

    uint16_t sview = view_x, spage = draw_page;
    bx = CGA_SCREEN;
    draw_page = bx;
    view_x = 0;
    sprite_row_bytes = 0x50;
    sprite_row_table = screen_row_offset;
    bx = shown_sprite;
    cga_draw_sprite();
    sprite_row_table = row_offset;
    sprite_row_bytes = 0x54;
    draw_page = spage;
    view_x = sview;
    ds = sds; es = ses; bx = sbx; si = ssi;
}

// @lift 7E03 near
/* 5E21: fill the draw page (and its background copy) with colour 1 */
void cga_clear_page(void)
{
    es = draw_page;
    cld();
    ax = 0x5555;
    for (di = 0, cx = 0x20D0; cx; cx--, di += 2) SET16(es, di, ax);
}

// @lift 7E13 near
/* 5E29: back to the first pages, and draw all the tiles of the screen on the draw page */
void cga_draw_screen(void)
{
    uint16_t sds = ds;
    draw_page = cga_page0;
    show_page = cga_page1;
    es = draw_page;
    ax = MAP_SEG;
    ds = ax;
    uint16_t line = 0, map = map_screen;
    for (uint16_t rows = 14; rows; rows--) {
        di = line;
        bx = map;
        for (cx = 21; cx; cx--) {
            ah = M8(ds, bx);
            cga_draw_tile();                    /* di moves 16 rows down */
            bx++;
            di -= 0x540 - 4;                    /* back up, one tile right */
        }
        di = line += 0x540;
        flags_add16(map, map_stride);
        bx = map += map_stride;
    }
    cx = 0;
    ds = sds;
}

// @lift 7E56 near
/* 5E2B: does nothing. The bytes after its ret (7E57-7E8C, never jumped to) are a disabled
   routine that copied 192 rows of the draw page to the screen. */
void cga_copy_page_disabled(void)
{
}

// @lift 7E8D near
/* 5E2D: give the driver's memory back to DOS; if DOS fails, end the game with an error */
void cga_free_memory(void)
{
    static const uint16_t blocks[] = {
        0x590A, 0x590E, 0x5912, 0x5916, 0x591A, 0x591E, 0x592A, 0x592C, 0x592E, 0x590C,
    };
    for (int i = 0; i < 10; i++) {
        ah = 0x49;
        es = V16(blocks[i]);
        dos_int(0x21);
        if (get_cf()) {                         /* not reached by the tests */
            exit_error = 1;
            jmp_far(game_dseg, EXIT_WITH_ERROR);
            return;
        }
    }
}
