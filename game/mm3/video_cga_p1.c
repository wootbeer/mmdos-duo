/* video_cga_p1.c - the first routines of Mega Man 3's CGA driver (75C5-7889; its init is at
 * 7EFA). 320x200 in 4 colours, four pixels a byte. Pages are 336x224 buffers in main memory
 * (84 bytes a row), each with its background copy 4980h bytes further in the same segment.
 * The setup screen's Tandy choice uses this driver too. */
#include "video_p1.h"

void cga_draw_tile(void);

// @lift 75C5 near
/* 5E09: put a row of 320 pixels from load_buf (a pixel a byte, low 2 bits) on the draw page at
   load_ptr, and move load_ptr a row down. The buffer's bytes are left rotated right by 2. */
void cga_put_row(void)
{
    uint16_t sdi = di, scx = cx;
    di = load_ptr;
    es = draw_page;
    si = load_buf;
    for (int k = 0; k < 80; k++, si += 4) {
        uint8_t out = 0;
        for (int px = 3; px >= 0; px--)          /* pixel 0 ends in the top bits */
            for (int b = 0; b < 2; b++) {
                uint8_t v = V8(si + px);
                V8(si + px) = v >> 1 | v << 7;
                out = out >> 1 | (v & 1) << 7;
            }
        al = out;
        SET8(es, di++, al);
    }
    flags_add16(load_ptr, 0x54);
    load_ptr += 0x54;
    di = sdi; cx = scx;
}

// @lift 7609 near timed
/* 5E0B: convert sprite graphics at es:load_ptr in place: load_count groups of a mask byte and
   8 pixels (a byte each) become 4 bytes, mask and pixels of the left 4 pixels, then the right.
   Also doubles the flags byte before them. (The time: the original's instructions, 105 a group) */
void cga_convert_sprites(void)
{
    uint16_t ssi = si, sdi = di, scx = cx;
    uint16_t n = load_count;
    spend(12 + 105 * (n ? n : 0x10000));
    uint16_t s = load_ptr, d = s;
    SET8(es, s - 5, M8(es, s - 5) << 1);
    do {
        uint8_t m = M8(es, s);
        uint16_t mask = 0, pix = 0;
        for (int k = 0; k < 8; k++)              /* each mask bit covers a pixel: 2 bits */
            mask = mask >> 2 | (m >> k & 1 ? 0xC000 : 0);
        mask = ~mask;
        s += 8;
        for (int k = 0; k < 8; k++, s--) {       /* the pixels from the last */
            dl = M8(es, s);
            pix = pix >> 2 | (dl & 3) << 14;
            dl >>= 2;
        }
        flags_add16(s, 9);
        s += 9;
        SET8(es, d++, mask >> 8);
        SET8(es, d++, pix >> 8);
        SET8(es, d++, mask);
        SET8(es, d++, pix);
        bx = mask; ax = pix;
    } while (--n);
    set_zf(d == 0);                              /* from the last inc di */
    load_ptr = d;
    si = ssi; di = sdi; cx = scx;
}

// @lift 765C near
/* 5E0D: store a 16x16 tile from load_buf (a pixel a byte) at cga_tiles_seg:di,
   4 bytes a row; di += 64 */
void cga_store_tile(void)
{
    uint16_t ssi = si, scx = cx;
    ax = cga_tiles_seg;
    es = ax;
    si = load_buf;
    for (int k = 0; k < 64; k++) {
        dx = V16(si); si += 2;
        bx = V16(si); si += 2;
        ax = bx;
        al = (dl & 3) << 6 | (dh & 3) << 4 | (bl & 3) << 2 | (bh & 3);
        dx = (dx >> 2 & 0x3F00) | (dl >> 2);
        bx = (bx >> 2 & 0x3F00) | (bl >> 2);
        SET8(es, di++, al);
    }
    set_cf(0); set_zf(di == 0);
    si = ssi; cx = scx;
}

// @lift 76A4 near timed
/* 5E0F: with masking on, store the tile's mask from load_buf, each bit as a pixel of 2 bits,
   at cga_tiles_seg:di+4000h; di += 64 */
void cga_store_tile_mask(void)
{
    spend(video_flags & VF_NO_MASKING ? 7 : 1293);  /* the original's instructions */
    if (video_flags & VF_NO_MASKING) {
        set_cf(0); set_zf(0);
        return;
    }
    uint16_t ssi = si, scx = cx;
    ax = cga_tiles_seg;
    es = ax;
    si = load_buf;
    di += 0x4000;
    for (int k = 0; k < 32; k++) {
        al = V8(si++);
        bl = al;
        ax = 0;
        for (int b = 0; b < 8; b++)             /* each mask bit covers a pixel: 2 bits */
            ax = ax >> 2 | (bl >> b & 1 ? 0xC000 : 0);
        bl = 0;
        ax = ax << 8 | ax >> 8;
        SET16(es, di, ax);
        di += 2;
    }
    flags_sub16(di, 0x4000);
    di -= 0x4000;
    si = ssi; cx = scx;
}

// @lift 76D8 near timed
/* 5E13: draw tile ah at es:di (a page, 84 bytes a row), and with masking on its mask in the
   page's background copy (+4980h). di moves 16 rows down; dx = cx. (The time: the original's
   instructions, 8 a row with the mask, 4 without, and 15) */
void cga_draw_tile(void)
{
    uint16_t sds = ds;
    si = cga_tiles_seg;
    ds = si;
    ax = (uint16_t)(ah << 8) >> 2;
    si = ax;
    dx = cx;
    int masking = !(video_flags & VF_NO_MASKING);
    spend(15 + 16 * (masking ? 8 : 4));
    for (int row = 0; row < 16; row++) {
        if (masking) {
            ax = M16(ds, si + 0x4000); SET16(es, di + 0x4980, ax);
            ax = M16(ds, si + 0x4002); SET16(es, di + 0x4982, ax);
        }
        for (int k = 0; k < 4; k++) SET8(es, di++, M8(ds, si++));
        flags_add16(di, 0x50);
        di += 0x50;
    }
    ds = sds;
}

// @lift 7721 near
/* 5E11: draw tile ah at map column di, row bx on the shown page */
void cga_draw_map_tile(void)
{
    uint16_t ses = es;
    di = (di - scroll_tile_x) * 4;
    bx = (bx - scroll_tile_y) << 5;
    di += V16(row_offset + bx);
    es = show_page;
    cga_draw_tile();
    es = ses;
}

// @lift 7745 near timed
/* 5E15: scroll by bx pixels across and cx down, as ega_scroll does, on the CGA pages. (The
   time: the original's instructions, counted on each path; the copies are rep movsb) */
void cga_scroll(void)
{
    uint16_t sds = ds, ses = es, ssi = si, sdi = di;
    scroll_dirs = 0;
    scroll_copy_src = 0;
    scroll_copy_dst = 0;
    scroll_copy_len = 0x4980;

    scroll_x += bx;
    scroll_x_frac += bx;
    uint16_t moved = scroll_x_frac & 0xFFF0;
    scroll_x_frac &= 0xF;
    if (moved) {
        if (!(moved & 0x8000)) {
            scroll_copy_src += 4; scroll_tile_x++; scroll_map++; scroll_dirs |= SCROLL_RIGHT;
            spend(7);
        } else {
            scroll_copy_dst += 4; scroll_tile_x--; scroll_map--; scroll_dirs |= SCROLL_LEFT;
            spend(6);
        }
        scroll_copy_len -= 4;
    }
    dx = map_stride;
    scroll_y += cx;
    scroll_y_frac += cx;
    moved = scroll_y_frac & 0xFFF0;
    scroll_y_frac &= 0xF;
    if (moved) {
        if (!(moved & 0x8000)) {
            scroll_copy_src += 0x540; scroll_tile_y++; scroll_map += dx; scroll_dirs |= SCROLL_DOWN;
            spend(7);
        } else {
            scroll_copy_dst += 0x540; scroll_tile_y--; scroll_map -= dx; scroll_dirs |= SCROLL_UP;
            spend(6);
        }
        scroll_copy_len -= 0x540;
    }

    cld();
    es = show_page;
    ax = ds;
    spend(51 + scroll_copy_len);
    copy_bytes(draw_page, scroll_copy_src, show_page, scroll_copy_dst, scroll_copy_len);
    if (!(video_flags & VF_NO_MASKING)) {        /* the background copies */
        spend(8 + scroll_copy_len);
        copy_bytes(draw_page, scroll_copy_src + 0x4980, show_page, scroll_copy_dst + 0x4980, scroll_copy_len);
    }
    cx = 0;

    ds = MAP_SEG;
    if (scroll_dirs & (SCROLL_DOWN | SCROLL_UP)) {
        bx = scroll_map;
        di = 0;
        spend(3 + 21 * 5);
        if (!(scroll_dirs & SCROLL_UP)) { bx += map_bottom_ofs; di += 0x4440; spend(2); }
        for (cx = 21; cx; cx--) {
            ah = M8(ds, bx);
            cga_draw_tile();
            bx++;
            di -= 0x53C;
        }
    }
    bx = scroll_map;
    di = 0;
    if (scroll_dirs & (SCROLL_RIGHT | SCROLL_LEFT)) {
        spend(3 + 14 * 4);
        if (!(scroll_dirs & SCROLL_LEFT)) { bx += 0x14; di += 0x50; spend(2); }
        for (cx = 14; cx; cx--) {
            ah = M8(ds, bx);
            cga_draw_tile();
            flags_add16(bx, map_stride);
            bx += map_stride;
        }
    } else {
        set_cf(0); set_zf(1);
    }
    ds = sds; es = ses; si = ssi; di = sdi;
}

// @lift 7889 near
/* 5E17: draw an energy bar on the draw page at column di (2 bytes), ch units, in colour 3 */
void cga_draw_bar(void)
{
    uint16_t ses = es, sdi = di;
    es = draw_page;
    di = di * 2 + V16(row_offset + view_row * 2);
    ax = fine_scroll >> 2 & 3;
    di += ax;
    SET8(es, di, 0);
    SET8(es, di + 1, 0);
    di -= 0x54;
    int borrow = 0;
    for (int k = 0; k < 32; k++) {
        bx = 0;
        if ((int8_t)--ch >= 0) bl = 0xFF;
        for (int b = 0; b < 2; b++) {
            SET8(es, di + b, bl);
            SET8(es, di + b - 0x54, bh);
        }
        di++;
        borrow = di < 0xA9;
        di -= 0xA9;
    }
    cl = 0;
    set_cf(borrow); set_zf(1);
    es = ses; di = sdi;
}
