/* video_tandy.c - Mega Man 3's Tandy driver: 320x200 in 16 colours (mode 9), two pixels a
 * byte. Pages are 336x208 buffers in main memory (168 bytes a row) copied to the screen's four
 * banks at B800, with a background copy of each page for masking.
 *
 * The shipped game never uses it: the setup screen's Tandy choice runs the CGA driver (the
 * table at 5054 points to 7EFA). And it could not work: its init does not allocate the
 * blocks at 590A, 5916, 591A, 591E and 590C the game loads into, nor set the 5E1B, 5E21 and
 * 5E27 routines, and its sprite converter takes ds and es the other way round from how the
 * game calls it, and its row loader clears the cx the game's picture loader counts rows in.
 * So none of this is reached as the game is; tests/mm3_p1_tandy.txt and mm3_p1_cga_options.txt
 * reach the drawing routines by pointing the driver table of a running CGA game at them. */
#include "video_p1.h"

void tandy_draw_tile(void);
void tandy_draw_tile_dx(void);
void tandy_blit_sprite(void);
void ega_anim_tile(void);

/* rotates through the carry, as the 8086 does them, for the bit shuffling below */
static inline uint8_t rcl8(uint8_t v, int *cf) { int out = v >> 7; v = v << 1 | *cf; *cf = out; return v; }
static inline uint8_t rcr8(uint8_t v, int *cf) { int out = v & 1; v = v >> 1 | *cf << 7; *cf = out; return v; }
static inline uint16_t rcr16(uint16_t v, int *cf) { int out = v & 1; v = v >> 1 | *cf << 15; *cf = out; return v; }

/* the retrace wait the Tandy and CGA routines use (3DA bit 3: start, then end) */
static void wait_retrace(void)
{
    uint16_t crtc = M16(0x40, 0x63);
    dx = (crtc & 0xFF00) | (uint8_t)(crtc + 6);
    do { al = inb(dx); spend(3); } while (!(al & 8));
    do { al = inb(dx); spend(3); } while (al & 8);
}

// @lift 6CA9 near
/* 5E09: put a row of 320 pixels on the draw page at load_ptr, from load_buf as 4 planes of
   40 bytes; load_ptr moves a row down. Leaves cx = 0 where the game's picture loader counts
   rows in cx (one more reason the driver cannot work). Not reached by the tests. */
void tandy_put_row(void)
{
    uint16_t sdi = di;
    int cf = get_cf();
    di = load_ptr;
    es = draw_page;
    si = load_buf;
    for (int col = 0; col < 40; col++, si++) {
        bl = V8(si); bh = V8(si + 0x28); dl = V8(si + 0x50); dh = V8(si + 0x78);
        for (int k = 0; k < 4; k++) {           /* two pixels a byte, plane 3 high */
            for (int px = 0; px < 2; px++) {
                dh = rcl8(dh, &cf); al = rcl8(al, &cf);
                dl = rcl8(dl, &cf); al = rcl8(al, &cf);
                bh = rcl8(bh, &cf); al = rcl8(al, &cf);
                bl = rcl8(bl, &cf); al = rcl8(al, &cf);
            }
            SET8(es, di++, al);
        }
    }
    cx = 0;
    flags_add16(load_ptr, 0xA8);
    load_ptr += 0xA8;
    di = sdi;
}

// @lift 6CED near
/* 5E0B: convert sprite graphics in place, from the end back: load_count groups of a mask byte
   and 4 plane bytes become 8 bytes, mask and pixels interleaved. Reads load_ptr and
   load_count through es and the graphics through ds (the game calls it the other way round).
   Not reached by the tests (as the game calls it, it would write over the game). */
void tandy_convert_sprites(void)
{
    uint16_t ssi = si, sdi = di;
    uint16_t start = M16(es, 0x55C8);
    uint8_t f = M8(ds, start - 5);
    SET8(ds, start - 5, f << 2);
    set_cf(f >> 6 & 1); set_zf((uint8_t)(f << 2) == 0);
    uint16_t n = M16(es, 0x55CE);
    cx = n;
    uint16_t s = n * 5 + start, d = n * 8 + start;
    SET16(es, 0x55C8, d);
    s -= 5; d -= 2;
    uint8_t p[4];                               /* bl, bh, dl, dh: planes 0..3 */
    do {
        uint8_t mask = M8(ds, s);
        for (int pl = 0; pl < 4; pl++) p[pl] = M8(ds, s + 1 + pl);
        for (int k = 0; k < 4; k++) {           /* each mask bit covers a pixel: 4 bits */
            ah = ~((mask & 1 ? 0x0F : 0) | (mask & 2 ? 0xF0 : 0));
            mask >>= 2;
            SET8(ds, d, ah);
            d -= 2;
        }
        d += 3;
        for (int k = 0; k < 4; k++) {           /* two pixels a byte, plane 3 high */
            for (int px = 0; px < 2; px++)
                for (int pl = 3; pl >= 0; pl--) {
                    al = al << 1 | p[pl] >> 7;
                    p[pl] <<= 1;
                }
            SET8(ds, d, al);
            d += 2;
        }
        s -= 5;
        flags_sub16(d, 0x0B);
        d -= 0x0B;
    } while (--n);
    bx = 0; dx = 0;                             /* all shifted out */
    cx = 0;
    si = ssi; di = sdi;
}

// @lift 6D82 near
/* 5E0D: store a 16x16 tile from load_buf (planes interleaved by rows) as 8 bytes a row at
   tiles_seg:di, the left 8 pixels at di..di+3 and the right at di+4..di+7. The buffer's bytes
   are rotated through the carry on the way. Not reached by the tests. */
void tandy_store_tile(void)
{
    int cf = 0;
    es = tiles_seg;
    si = load_buf;
    for (int row = 0; row < 16; row++) {
        for (int k = 0; k < 4; k++) {
            for (int half = 0; half < 2; half++) {
                for (int px = 0; px < 2; px++)
                    for (int pl = 3; pl >= 0; pl--) {
                        uint16_t a = si + pl * 2 + half;
                        V8(a) = rcl8(V8(a), &cf);
                        al = rcl8(al, &cf);
                    }
                SET8(es, di + half * 4, al);
            }
            di++;
        }
        di += 4;
        si += 8;
    }
    cx = 0;
    set_cf(0); set_zf(di == 0);
}

// @lift 6DDF near
/* 5E0F: with masking on, store the tile's mask from load_buf, each bit as a pixel of 4 bits,
   at tiles_seg:di+8000h (8 bytes a row, as the tile). Not reached by the tests. */
void tandy_store_tile_mask(void)
{
    if (video_flags & VF_NO_MASKING) {
        set_cf(0); set_zf(0);
        return;
    }
    int cf = 0;
    es = tiles_seg;
    si = load_buf;
    di += 0x8000;
    for (cx = 0x20; cx; cx--) {
        al = V8(si++);
        bl = al;
        for (int half = 0; half < 2; half++) {
            for (int k = 0; k < 4; k++) {
                cf = bl & 1; bl >>= 1;
                ax = rcr16(ax, &cf);
                for (int s = 0; s < 3; s++) { cf = ax & 1; ax = (uint16_t)((int16_t)ax >> 1); }
            }
            ax = ax << 8 | ax >> 8;
            if (half == 0) SET16(es, di + 2, ax);
            else { SET16(es, di, ax); di += 2; }
        }
        di += 2;
    }
    flags_sub16(di, 0x8000);
    di -= 0x8000;
}

// @lift 6E2A near
/* 5E13: draw tile ah at es:di (a page) with the background segment show_back */
void tandy_draw_tile(void)
{
    dx = show_back;
    tandy_draw_tile_dx();
}

// @lift 6E2F near
/* draw tile ah at es:di (a page, 168 bytes a row), and with masking on its mask at dx:di.
   di moves 16 rows down. */
void tandy_draw_tile_dx(void)
{
    uint16_t sds = ds, scx = cx;
    ds = tiles_seg;
    ax = (uint16_t)(ah << 8) >> 1;
    si = ax;
    int masking = !(video_flags & VF_NO_MASKING);
    for (int row = 0; row < 16; row++) {
        if (masking)
            for (int k = 0; k < 8; k += 2) {
                ax = M16(ds, (uint16_t)(si + 0x8000 + k));
                SET16(dx, di + k, ax);
            }
        for (int k = 0; k < 8; k++) SET8(es, di++, M8(ds, si++));
        flags_add16(di, 0xA0);
        di += 0xA0;
    }
    ds = sds; cx = scx;
}

// @lift 6E91 near
/* 5E11: draw tile ah at map column di, row bx on the shown page. Not reached by the tests. */
void tandy_draw_map_tile(void)
{
    uint16_t ses = es;
    di = (di - scroll_tile_x) * 8;
    bx = (bx - scroll_tile_y) << 5;
    di += V16(row_offset + bx);
    es = show_page;
    tandy_draw_tile();
    es = ses;
}

// @lift 6EB7 near
/* 5E15: scroll by bx pixels across and cx down, as ega_scroll does, on the Tandy pages */
void tandy_scroll(void)
{
    uint16_t sds = ds, ses = es, ssi = si, sdi = di;
    scroll_dirs = 0;
    scroll_copy_src = 0;
    scroll_copy_dst = 0;
    scroll_copy_len = 0x8880;

    scroll_x += bx;
    scroll_x_frac += bx;
    uint16_t moved = scroll_x_frac & 0xFFF0;
    scroll_x_frac &= 0xF;
    if (moved) {
        if (!(moved & 0x8000)) {
            scroll_copy_src += 8; scroll_tile_x++; scroll_map++; scroll_dirs |= SCROLL_RIGHT;
        } else {
            scroll_copy_dst += 8; scroll_tile_x--; scroll_map--; scroll_dirs |= SCROLL_LEFT;
        }
        scroll_copy_len -= 8;
    }
    dx = map_stride;
    scroll_y += cx;
    scroll_y_frac += cx;
    moved = scroll_y_frac & 0xFFF0;
    scroll_y_frac &= 0xF;
    if (moved) {
        if (!(moved & 0x8000)) {
            scroll_copy_src += 0xA80; scroll_tile_y++; scroll_map += dx; scroll_dirs |= SCROLL_DOWN;
        } else {
            scroll_copy_dst += 0xA80; scroll_tile_y--; scroll_map -= dx; scroll_dirs |= SCROLL_UP;
        }
        scroll_copy_len -= 0xA80;
    }

    cld();
    es = show_page;
    copy_bytes(draw_page, scroll_copy_src, show_page, scroll_copy_dst, scroll_copy_len);
    if (!(video_flags & VF_NO_MASKING))
        copy_bytes(draw_back, scroll_copy_src, show_back, scroll_copy_dst, scroll_copy_len);
    cx = 0;

    ax = ds = MAP_SEG;
    if (scroll_dirs & (SCROLL_DOWN | SCROLL_UP)) {
        bx = scroll_map;
        di = 0;
        if (!(scroll_dirs & SCROLL_UP)) { bx += map_bottom_ofs; di += 0x7E00; }
        for (cx = 21; cx; cx--) {
            ah = M8(ds, bx);
            tandy_draw_tile();
            bx++;
            di -= 0xA78;
        }
    }
    bx = scroll_map;
    di = 0;
    if (scroll_dirs & (SCROLL_RIGHT | SCROLL_LEFT)) {
        if (!(scroll_dirs & SCROLL_LEFT)) { bx += 0x14; di += 0xA0; }
        for (cx = 13; cx; cx--) {
            ah = M8(ds, bx);
            tandy_draw_tile();
            flags_add16(bx, map_stride);
            bx += map_stride;
        }
    } else {
        set_cf(0); set_zf(1);
    }
    ds = sds; es = ses; si = ssi; di = sdi;
}

// @lift 6FFC near
/* 5E17: draw an energy bar on the draw page at column di (4 bytes), ch units, in white */
void tandy_draw_bar(void)
{
    uint16_t ses = es, sdi = di;
    es = draw_page;
    di = di * 4 + V16(row_offset + view_row * 2);
    ax = fine_scroll >> 1 & 6;
    di += ax;
    for (int k = 0; k < 4; k++) SET8(es, di + k, 0);
    di -= 0xA8;
    int borrow = 0;
    for (int k = 0; k < 32; k++) {
        bx = 0;
        if ((int8_t)--ch >= 0) bl = 0xFF;
        for (int b = 0; b < 4; b++) {
            SET8(es, di + b, bl);
            SET8(es, di - 0xA8 + b, bh);
        }
        borrow = di < 0x150;
        di -= 0x150;
    }
    cl = 0;
    set_cf(borrow); set_zf(1);
    es = ses; di = sdi;
}

// @lift 7067 near
/* draw the sprite set up in spr_* from ds:si (a mask byte and a pixel byte for each 2 pixels)
   at es:di = bx:di, the draw page; with masking on, only where the background at dx:di lets it */
void tandy_blit_sprite(void)
{
    ax = spr_stride;
    al -= spr_cols;
    ax <<= 1;
    spr_src_skip = ax;
    spr_dst_skip = (uint8_t)(0xA8 - spr_cols);
    ax = spr_dst_skip;
    uint8_t rows = spr_rows;
    int masked = !(video_flags & (VF_NO_MASKING | VF_SPRITE_OPAQUE));
    do {
        uint8_t c = spr_cols;
        do {
            if (masked) {
                uint8_t back = M8(dx, di);
                es = bx;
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
    cx = 0;
}

// @lift 70E3 near
/* 5E19: draw a sprite on the draw page; bx = descriptor, as ega_draw_sprite */
void tandy_draw_sprite(void)
{
    uint16_t sds = ds, ssi = si, sbx = bx;
    uint16_t d = bx;
    es = ds;
    video_flags |= V8(d);
    spr_flags = V8(d + 1);
    spr_cols = V8(d + 2);
    spr_rows = V8(d + 3);
    spr_stride = V16(d + 4);
    spr_height = V16(d + 6);
    spr_shift_size = V16(d + 8);
    uint16_t x = V16(d + 0xA), y = V16(d + 0xC), frame = V16(d + 0xE);
    uint16_t src = V16(d + 0x10);
    ds = V16(d + 0x12);
    spr_flags ^= M8(ds, src - 1);
    uint16_t data = src;
    uint16_t dst = V16(row_offset + y);
    if (frame) {
        uint16_t size = spr_stride * 2;
        do src += size; while (--frame);
    }
    dx = 0;
    ax = view_x & 0xFFF0;
    uint16_t col = (uint16_t)((int16_t)(x - ax) >> 1) & 0xFFFE;
    if (col & 0x8000) {                         /* off the left edge */
        col = -col;
        uint8_t w = spr_cols;
        spr_cols = w - (uint8_t)col;
        if (!((int8_t)w > (int8_t)col)) {
            cx = col; di = dst; si = src;
            goto done;
        }
        src += col * 2;
        col = 0;
    }
    dst += col;
    if ((int16_t)(spr_cols + col) > 0xA8)       /* off the right edge */
        spr_cols -= (uint8_t)(spr_cols + col - 0xA8);
    if (spr_flags & 0x80) {                     /* mirror: reverse the columns and swap the pixels in each byte */
        SET8(ds, data - 1, ~M8(ds, data - 1));
        uint16_t span = spr_stride * 2, row = data, n = spr_height;
        do {
            uint16_t a = row, b = row + span - 2;
            do {
                uint16_t va = M16(ds, a), vb = M16(ds, b);
                va = (va & 0x0F0F) << 4 | (va & 0xF0F0) >> 4;
                vb = (vb & 0x0F0F) << 4 | (vb & 0xF0F0) >> 4;
                SET16(ds, a, vb);
                SET16(ds, b, va);
                ax = va; bx = vb;
                a += 2; b -= 2;
            } while (a <= b);
            row += span;
        } while (--n);
    }
    bx = draw_page;
    dx = draw_back;
    es = bx;
    si = src; di = dst;
    tandy_blit_sprite();
done:
    bx = sbx; si = ssi; ds = sds;
    video_flags &= ~VF_SPRITE_OPAQUE;
    flags_logic(video_flags);
}

/* copy 192 rows of 160 bytes from ds:si (rows of 168) to the screen's four banks at es:0 */
static void tandy_copy_rows(void)
{
    di = 0;
    for (cx = 0x30; cx; cx--) {
        dx = cx;
        for (int bank = 0; bank < 4; bank++) {
            for (int k = 0; k < 160; k++) SET8(es, di++, M8(ds, si++));
            si += 8;
            if (bank < 3) di += 0x1F60;
            else { flags_sub16(di, 0x6000); di -= 0x6000; }
        }
    }
}

// @lift 71EC near
/* 5E1D: copy the draw page to the screen from view_row and the fine scroll (after a retrace
   if VF_WAIT_RETRACE), and swap the background copies. Returns bx = draw_page. */
void tandy_show_page(void)
{
    uint16_t sds = ds;
    si = fine_scroll >> 1 & 6;
    di = view_row * 2;
    si += V16(row_offset + di);
    bx = draw_page;
    cx = 0xB800;
    if (video_flags & VF_WAIT_RETRACE) wait_retrace();
    ds = bx;
    es = cx;
    tandy_copy_rows();
    ds = sds;
    bx = draw_back;
    ax = show_back;
    draw_back = ax;
    show_back = bx;
    bx = draw_page;
}

// @lift 7278 near
/* 5E1F: draw the animated tiles of the screen on the draw page (unless Animation is off) */
void tandy_animate_tiles(void)
{
    if (video_flags & VF_NO_ANIMATION) {
        set_cf(0); set_zf(0);
        return;
    }
    uint16_t sds = ds;
    es = draw_page;
    ax = ds = MAP_SEG;
    di = 0;
    si = map_screen;
    bh = 0;
    for (int row = 0; row < 13; row++) {
        uint16_t start = si;
        for (cx = 21; cx; cx--) {
            bl = M8(ds, si);
            al = M8(ds, bx);
            if (al & 0x0C) ega_anim_tile();
            di += 8;
            si++;
        }
        si = start;
        di += 0x9D8;
        flags_add16(si, map_stride);
        si += map_stride;
    }
    ds = sds;
}

// @lift 72BC near
/* 5E23: draw tile ah straight on the screen at row offset index bx, column cx */
void tandy_draw_tile_shown(void)
{
    uint16_t sds = ds, sbx = bx, scx = cx, ssi = si;
    bx >>= 2;
    di = V16(row_offset + bx) - (bx << 2);
    di += cx << 3;
    es = 0xB800;
    ax = (uint16_t)(ah << 8) >> 1;
    si = ax;
    ds = tiles_seg;
    for (int k = 0; k < 4; k++)
        for (int bank = 0; bank < 4; bank++) {
            for (int b = 0; b < 8; b++) SET8(es, di++, M8(ds, si++));
            if (bank < 3) di += 0x1FF8;
            else { flags_sub16(di, 0x5F68); di -= 0x5F68; }
        }
    ds = sds; bx = sbx; cx = scx; si = ssi;
}

// @lift 7315 near
/* 5E25: draw an energy bar straight on the screen at row offset index bx, column cx, dh units */
void tandy_draw_bar_shown(void)
{
    uint16_t ses = es, sbx = bx, scx = cx, ssi = si;
    bx >>= 2;
    si = bx << 2;
    bx &= 0xFFFE;
    di = V16(row_offset + bx);
    if (si & 4) {                               /* an odd row: the next bank */
        si &= 0xFFF8;
        di += 0x4000;
    }
    di = di - si + (cx << 3) + 2;
    es = 0xB800;
    for (int k = 0; k < 4; k++) SET8(es, di + k, 0);
    di -= 0x2000;                               /* the row above */
    if (di & 0x8000) { di -= 0xA0; di &= 0x7FFF; }
    for (int k = 0; k < 32; k++) {
        bx = 0;
        if ((int8_t)--dh >= 0) bl = 0xFF;
        for (int b = 0; b < 4; b++) {
            SET8(es, di + b, bl);
            SET8(es, di - 0x2000 + b, bh);
        }
        flags_sub16(di, 0x4000);
        di -= 0x4000;
        if (di & 0x8000) {
            di -= 0xA0;
            di &= 0x7FFF;
            flags_logic(di);
        }
    }
    es = ses; bx = sbx; cx = scx; si = ssi;
}

// @lift 73AA near
/* 5E29: back to the first pages, and draw all the tiles of the screen on the draw page */
void tandy_draw_screen(void)
{
    uint16_t sds = ds;
    draw_page = tandy_page0;
    draw_back = tandy_back0;
    show_page = tandy_page1;
    show_back = tandy_back1;
    dx = draw_back;
    es = draw_page;
    ax = ds = MAP_SEG;
    uint16_t line = 0, map = map_screen;
    for (uint16_t rows = 13; rows; rows--) {
        di = line;
        bx = map;
        for (cx = 21; cx; cx--) {
            ah = M8(ds, bx);
            tandy_draw_tile_dx();
            bx++;
            di -= 0xA78;
        }
        di = line += 0xA80;
        flags_add16(map, map_stride);
        bx = map += map_stride;
    }
    ds = sds;
}

// @lift 73FD near
/* 5E2B: copy the first page to the screen. Not reached by the tests: the game never calls 5E2B. */
void tandy_copy_page0(void)
{
    uint16_t sds = ds, ssi = si, sdi = di;
    ax = 0xB800;
    es = ax;
    ds = tandy_page0;
    si = 0;
    tandy_copy_rows();
    ds = sds; si = ssi; di = sdi;
}

// @lift 744B near
/* 5E2D: give the driver's memory back to DOS; returns cf set if DOS failed */
void tandy_free_memory(void)
{
    static const uint16_t blocks[] = { 0x590E, 0x5912, 0x592A, 0x592C, 0x592E, 0x5930, 0x5932 };
    for (int i = 0; i < 7; i++) {
        if (i == 5 && (video_flags & VF_NO_MASKING)) {  /* no background copies */
            set_zf(0);
            break;
        }
        ah = 0x49;
        es = V16(blocks[i]);
        dos_int(0x21);
        if (get_cf()) return;
    }
    set_cf(0);
}

// @lift 749A near
/* set up the Tandy: mode 9, the palette, the row table, the driver table and the pages.
   Returns cf set if DOS has too little memory. Not reached by the tests (the game crashes
   soon after it, see the top of this file). */
void tandy_init(void)
{
    static const uint16_t routines[][2] = {
        { 0x5E09, 0x6CA9 }, { 0x5E0B, 0x6CED }, { 0x5E0D, 0x6D82 }, { 0x5E0F, 0x6DDF },
        { 0x5E11, 0x6E91 }, { 0x5E13, 0x6E2A }, { 0x5E15, 0x6EB7 }, { 0x5E17, 0x6FFC },
        { 0x5E19, 0x70E3 }, { 0x5E1D, 0x71EC }, { 0x5E1F, 0x7278 }, { 0x5E23, 0x72BC },
        { 0x5E25, 0x7315 }, { 0x5E29, 0x73AA }, { 0x5E2B, 0x73FD }, { 0x5E2D, 0x744B },
    };
    ax = 0x0009;
    dos_int(0x10);
    outb(0x3DA, 2);                             /* video gate array: border colour */
    outb(0x3DE, 0);
    for (bx = 0; bx < 16; bx++) {               /* palette */
        outb(0x3DA, bl + 0x10);
        al = V8(0x5068 + bx);
        outb(0x3DE, al);
    }
    dx = 0x3DE;
    for (int r = 0; r < 0xD0; r++) V16(row_offset + r * 2) = r * 0xA8;
    cx = 0;
    for (int i = 0; i < 16; i++) V16(routines[i][0]) = routines[i][1];

    ah = 0x48; bx = 0x6C0; dos_int(0x21);
    if (get_cf()) return;
    block_590e_seg = ax; block_590e_size = 0x6C00;
    ah = 0x48; bx = 0xB40; dos_int(0x21);
    if (get_cf()) return;
    block_5912_seg = ax; block_5912_size = 0xB400;
    bx = video_flags & VF_NO_MASKING ? 0x800 : 0x1000;
    ah = 0x48; dos_int(0x21);
    if (get_cf()) return;
    tiles_seg = ax;
    ah = 0x48; bx = 0x888; dos_int(0x21);
    if (get_cf()) return;
    tandy_page0 = draw_page = tandy_back0 = draw_back = ax;
    ah = 0x48; bx = 0x888; dos_int(0x21);
    if (get_cf()) return;
    tandy_page1 = show_page = tandy_back1 = show_back = ax;
    if (video_flags & VF_NO_MASKING) {
        set_cf(0); set_zf(0);
        return;
    }
    ah = 0x48; bx = 0x888; dos_int(0x21);
    if (get_cf()) return;
    tandy_back0 = draw_back = ax;
    ah = 0x48; bx = 0x888; dos_int(0x21);
    if (get_cf()) return;
    tandy_back1 = show_back = ax;
    set_cf(0);
}
