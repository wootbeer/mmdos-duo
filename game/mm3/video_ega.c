/* video_ega.c - Mega Man 3's EGA driver: 320x200 in 16 colours (mode 0Dh) with a 336x224
 * virtual screen, two pages in video memory and the tile graphics past them (A000:6E40).
 * Tiles are drawn with the EGA's latches (write mode 1); sprites and bars plane by plane.
 * With masking on, a copy of each page's background is kept in tiles_seg at the same offsets,
 * and sprites are only drawn where it lets them. */
#include "video_p1.h"

void ega_draw_tile(void);
void ega_blit_sprite(void);
void ega_draw_sprite(void);

// @lift 6190 near timed
/* draw an animated tile if its frame is due. al = the tile's attributes, bl = tile, di = where.
   Attribute 4: animates by anim_clock every 4^(al&3) frames, 2 frames (0,1) or with 8 four (0,1,2,1);
   8 alone: the frame is anim_frames[al&3]. Draws tile bl + frame through the driver table.
   si, di, cx kept. (The time: the original's instructions on each path, n) */
void ega_anim_tile(void)
{
    uint16_t sdi = di, ssi = si, scx = cx;
    uint8_t attr = al, frame;
    int n = 5 + 4;                              /* push .. jz, and the pops and ret */
    if (attr & 4) {
        n += 4 + ((attr & 3) != 0);
        frame = anim_clock;
        for (int k = 0; k < (attr & 3) * 2; k++) {
            int out = frame & 1;
            frame >>= 1;
            if (out) {                          /* not this frame */
                ah = frame;
                set_cf(1); set_zf(frame == 0);
                n += 2;
                goto done;
            }
            n += 3;
        }
        n += 2 + ((attr & 8) ? 3 : 0) + ((attr & 8) && (frame & 3) != 3 ? 0 : 2);
        frame &= (attr & 8) && (frame & 3) != 3 ? 3 : 1;
        cx = 0;
    } else if (attr & 8) {
        n += 2 + 3;
        si = attr & 3;
        frame = V8(anim_frames + si);
    } else {
        n += 2;
        set_cf(0); set_zf(1);
        goto done;
    }
    ah = frame + bl;
    spend(n + 2);
    n = 0;
    call_asm(drv_draw_tile);
done:
    spend(n);
    di = sdi; si = ssi; cx = scx;
}

// @lift 61D5 near
/* 5E09: put a row of 320 pixels from load_buf (a pixel a byte, low 4 bits) on the draw page at
   load_ptr and move load_ptr a row down. Leaves the buffer's bytes with their nibbles swapped. */
void ega_put_row(void)
{
    uint16_t sdi = di, scx = cx;
    uint8_t p[4] = { 0 };
    es = 0xA000;
    di = draw_page + load_ptr;
    si = load_buf;
    outw(0x3CE, 0xFF08);                        /* all bits */
    for (int col = 0; col < 40; col++) {
        for (int k = 0; k < 8; k++, si++) {
            uint8_t v = V8(si);
            for (int pl = 0; pl < 4; pl++) p[pl] = p[pl] << 1 | (v >> pl & 1);
            V8(si) = v >> 4 | v << 4;
        }
        for (int pl = 0; pl < 4; pl++) {
            outw(0x3C4, (0x100 << pl) | 2);      /* map mask: one plane */
            SET8(es, di, p[pl]);
        }
        di++;
    }
    outw(0x3C4, 0x0F02);
    ax = 0x0F02; dx = 0x3C4;
    bx = p[1] << 8 | p[0];
    flags_add16(load_ptr, EGA_ROW);
    load_ptr += EGA_ROW;
    di = sdi; cx = scx;
}

// @lift 6236 near timed
/* 5E0B: convert sprite graphics loaded at es:load_ptr in place. Each group of a mask byte and
   8 pixels (a byte each) becomes the mask and 4 plane bytes; load_count groups. Then after a 0
   byte, each of load_frames frames (load_cols columns of 5 bytes) again shifted 4 pixels right,
   one column wider. load_ptr ends past it all. (The time: the original's instructions, 104 a
   group, 60 a column of a frame and some) */
void ega_convert_sprites(void)
{
    spend(19 + 104 * (load_count ? load_count : 0x10000)
          + (load_frames ? load_frames : 0x10000) * (57 + 60 * (load_cols ? load_cols : 0x10000)));
    uint16_t ssi = si, sdi = di, scx = cx;
    uint16_t src = load_ptr, dst = src, n;
    uint8_t p[4] = { 0 };                       /* dh, dl, bh, bl */
    n = load_count;
    do {
        SET8(es, dst++, M8(es, src++));         /* the mask */
        for (int k = 0; k < 8; k++) {
            uint8_t v = M8(es, src++);
            for (int pl = 0; pl < 4; pl++) p[pl] = p[pl] << 1 | (v >> pl & 1);
        }
        for (int pl = 0; pl < 4; pl++) SET8(es, dst++, p[pl]);
    } while (--n);

    src = load_ptr;
    SET8(es, dst++, 0);
    uint16_t frame_size = load_cols * 5;
    uint8_t left = 0, hi = 0;                   /* left: bits carried into the next column */
    uint16_t frames = load_frames;
    do {
        for (int pl = 0; pl < 5; pl++) {
            uint16_t cols = load_cols;
            left = 0;
            do {
                uint8_t v = M8(es, src);
                hi = v >> 4 | left;
                left = v << 4;
                SET8(es, dst, hi);
                dst += 5; src += 5;
            } while (--cols);
            SET8(es, dst, left);                /* the extra column */
            dst = dst - frame_size + 1;
            src = src - frame_size + 1;
        }
        dst += frame_size;
        src += frame_size;
        flags_sub16(src, 5);
        src -= 5;
    } while (--frames);
    load_ptr = dst;
    ax = hi << 8 | left;
    dx = frame_size;
    bx = p[2] << 8 | left;
    si = ssi; di = sdi; cx = scx;
}

// @lift 62D6 near
/* 5E0D: store a 16x16 tile from load_buf (a pixel a byte) in the EGA's memory at A6E4:di,
   32 bytes in each plane; di += 32. The buffer's bytes are left with their nibbles swapped. */
void ega_store_tile(void)
{
    uint16_t ssi = si, scx = cx;
    uint16_t w = ax;
    int carry = 0;
    es = 0xA6E4;
    si = load_buf;
    outw(0x3CE, 0xFF08);
    for (int pl = 0; pl < 4; pl++) {
        if (pl) {
            si -= 0x100;
            di -= 0x20;
        }
        outw(0x3C4, (0x100 << pl) | 2);
        for (int row = 0; row < 16; row++) {
            for (int k = 0; k < 16; k++, si++) {
                uint8_t v = V8(si);
                V8(si) = v >> 1 | v << 7;
                carry = w >> 15;
                w = w << 1 | (v & 1);
            }
            SET8(es, di++, w >> 8);
            SET8(es, di++, w);
        }
    }
    outw(0x3C4, 0x0F02);
    ax = 0x0F02; dx = 0x3C4;
    set_cf(carry); set_zf(0);                   /* zf from the last inc si */
    si = ssi; cx = scx;
}

// @lift 6372 near
/* 5E0F: with masking on, keep the tile's mask: 32 bytes from load_buf to tiles_seg:di+6E40. di += 32 */
void ega_store_tile_mask(void)
{
    if (video_flags & VF_NO_MASKING) {
        set_cf(0); set_zf(0);
        return;
    }
    ax = tiles_seg;
    es = ax;
    for (int k = 0; k < 32; k++) SET8(es, (uint16_t)(di + EGA_TILES + k), V8(load_buf + k));
    di += 32;
    flags_sub16(di + EGA_TILES, EGA_TILES);
}

// @lift 6393 near timed
/* 5E13: draw tile ah at A000:di with the latches (write mode 1 set, es = A000), and with masking
   on its mask into the background copy. di moves 16 rows down; dx = cx. (The time: the
   original's instructions, 10 or 8 a row and 16 or 12) */
void ega_draw_tile(void)
{
    uint16_t src = (uint16_t)(ah << 5) + EGA_TILES;
    uint16_t mask = 0;
    dx = cx;
    int masking = !(video_flags & VF_NO_MASKING);
    spend(masking ? 16 + 16 * 10 : 12 + 16 * 8);
    for (int row = 0; row < 16; row++) {
        if (masking) {
            mask = M16(tiles_seg, src);
            SET16(tiles_seg, di, mask);
        }
        al = M8(es, src++); SET8(es, di++, al);
        al = M8(es, src++); SET8(es, di++, al);
        flags_add16(di, 0x28);
        di += 0x28;
    }
    if (masking) ah = mask >> 8;
    else ah = (uint16_t)(ah << 5) >> 8;
    si = src;
}

// @lift 63DE near
/* 5E11: draw tile ah at map column di, row bx on the shown page (when a shot breaks a block).
   Not reached by the tests. */
void ega_draw_map_tile(void)
{
    uint16_t ses = es;
    es = si = 0xA000;
    di = (di - scroll_tile_x) * 2;
    bx = (bx - scroll_tile_y) << 5;
    di += V16(row_offset + bx) + show_page;
    ch = ah;
    dx = 0x3CE;
    outw(0x3CE, 0x0105);                        /* write mode 1 */
    ax = ch << 8 | 0x05;
    ega_draw_tile();
    outw(0x3CE, 0x0005);
    ax = 5; dx = 0x3CE;
    es = ses;
}

// @lift 6417 near timed
/* 5E15: scroll by bx pixels across and cx down (less than a tile). When a tile boundary is
   crossed, copy the draw page to the shown page moved a tile and draw the new row or column
   of tiles there. (The time: the original's instructions, counted on each path; the copies
   are rep movsb) */
void ega_scroll(void)
{
    uint16_t sds = ds, ses = es, ssi = si, sdi = di;
    scroll_dirs = 0;
    scroll_copy_src = draw_page;
    scroll_copy_dst = show_page;
    scroll_copy_len = EGA_PAGE_SIZE;

    scroll_x += bx;
    scroll_x_frac += bx;
    uint16_t moved = scroll_x_frac & 0xFFF0;
    scroll_x_frac &= 0xF;
    if (moved) {
        if (!(moved & 0x8000)) {
            scroll_copy_src += 2; scroll_tile_x++; scroll_map++; scroll_dirs |= SCROLL_RIGHT;
            spend(7);
        } else {
            scroll_copy_dst += 2; scroll_tile_x--; scroll_map--; scroll_dirs |= SCROLL_LEFT;
            spend(6);
        }
        scroll_copy_len -= 2;
    }
    scroll_y += cx;
    scroll_y_frac += cx;
    moved = scroll_y_frac & 0xFFF0;
    scroll_y_frac &= 0xF;
    if (moved) {
        if (!(moved & 0x8000)) {
            scroll_copy_src += 0x2A0; scroll_tile_y++; scroll_map += map_stride; scroll_dirs |= SCROLL_DOWN;
            spend(7);
        } else {
            scroll_copy_dst += 0x2A0; scroll_tile_y--; scroll_map -= map_stride; scroll_dirs |= SCROLL_UP;
            spend(6);
        }
        scroll_copy_len -= 0x2A0;
    }

    cld();
    spend(67 + scroll_copy_len);
    outw(0x3CE, 0x0105);
    copy_bytes(0xA000, scroll_copy_src, 0xA000, scroll_copy_dst, scroll_copy_len);
    cx = scroll_copy_len;
    if (!(video_flags & VF_NO_MASKING)) {
        spend(1 + scroll_copy_len);
        copy_bytes(tiles_seg, scroll_copy_src, tiles_seg, scroll_copy_dst, scroll_copy_len);
        cx = 0;
    }

    ds = MAP_SEG;
    es = 0xA000;
    if (scroll_dirs & (SCROLL_DOWN | SCROLL_UP)) {
        bx = scroll_map;
        di = show_page;
        spend(3 + 21 * 5);
        if (!(scroll_dirs & SCROLL_UP)) { bx += map_bottom_ofs; di += 0x2220; spend(2); }
        for (uint16_t n = 21; n; n--) {
            cx = n;
            ah = M8(ds, bx);
            ega_draw_tile();
            bx++;
            di -= 0x29E;
        }
        cx = 0;
    }
    bx = scroll_map;
    di = show_page;
    if (scroll_dirs & (SCROLL_RIGHT | SCROLL_LEFT)) {
        spend(3 + 14 * 4);
        if (!(scroll_dirs & SCROLL_LEFT)) { bx += 0x14; di += 0x28; spend(2); }
        for (uint16_t n = 14; n; n--) {
            cx = n;
            ah = M8(ds, bx);
            ega_draw_tile();
            flags_add16(bx, map_stride);
            bx += map_stride;
        }
        cx = 0;
    } else {
        set_cf(0); set_zf(1);
    }
    outw(0x3CE, 0x0005);
    ax = 5; dx = 0x3CE;
    ds = sds; es = ses; si = ssi; di = sdi;
}

/* one energy bar for the routines below: two bytes a row (bit masks left, right), 64 rows up
   from es:di, a pair of rows (filled with color while *level lasts, then black) and a black
   row. Returns the borrow of the last move up. */
static int ega_bar(uint8_t left, uint8_t right, uint8_t *level, uint8_t color)
{
    int borrow = 0;
    outw(0x3CE, 0x0F01);                        /* set/reset on all planes */
    outw(0x3CE, 0x0000);                        /* black */
    outw(0x3CE, left << 8 | 8);  M8(es, di); SET8(es, di, 8); di++;
    outw(0x3CE, right << 8 | 8); M8(es, di); SET8(es, di, 8); di -= 0x2B;
    for (int k = 0; k < 32; k++) {
        uint8_t c = 0;
        if ((int8_t)--*level >= 0) c = color;
        outw(0x3CE, c << 8);
        outw(0x3CE, left << 8 | 8);  M8(es, di); SET8(es, di, 8); di++;
        outw(0x3CE, right << 8 | 8); M8(es, di); SET8(es, di, 8); di -= 0x2A;
        outw(0x3CE, 0x0000);
        outw(0x3CE, right << 8 | 8); M8(es, di); SET8(es, di, 8); di--;
        outw(0x3CE, left << 8 | 8);  M8(es, di); SET8(es, di, 8);
        borrow = di < 0x2A;
        di -= 0x2A;
    }
    outw(0x3CE, 0x0001);
    ax = 1; dx = 0x3CE;
    return borrow;
}

// @lift 6568 near
/* 5E17: draw an energy bar on the draw page at column di (bytes), with ch units in colour cl */
void ega_draw_bar(void)
{
    uint16_t ses = es, ssi = si, sdi = di;
    es = 0xA000;
    di += draw_page + V16(row_offset + view_row * 2);
    uint8_t left = 0xFF, right = 0x00;
    if (fine_scroll & 8) di++;
    if (fine_scroll & 4) { left = 0x0F; right = 0xF0; }
    int borrow = ega_bar(left, right, &ch, cl);
    bx = right << 8 | left;
    set_cf(borrow); set_zf(1);                  /* zf from the last dec si */
    es = ses; si = ssi; di = sdi;
}

// @lift 65FC near timed
/* draw the sprite set up in spr_* from ds:si (columns of a mask and 4 planes) at di on the
   draw page, es = A000. With masking on only where the background copy lets it. (The time:
   the original's instructions, 27 or 24 a byte, 4 a row and 27 or 22) */
void ega_blit_sprite(void)
{
    di += draw_page;
    uint16_t stride = (spr_stride & 0xFF00) | (uint8_t)(spr_stride - spr_cols);
    spr_src_skip = stride * 5;
    spr_dst_skip = (uint8_t)(EGA_ROW - spr_cols);
    bx = spr_dst_skip;
    uint8_t rows = spr_rows;
    int masked = !(video_flags & (VF_NO_MASKING | VF_SPRITE_OPAQUE));
    spend((masked ? 27 : 22) + (rows ? rows : 256) * (4 + (masked ? 27 : 24) * (spr_cols ? spr_cols : 256)));
    if (masked) {
        bx = tiles_seg;
        es = 0xA000;
    }
    do {
        uint8_t c = spr_cols;
        do {
            uint8_t m = M8(ds, si++);
            if (masked) m &= M8(tiles_seg, di);
            outw(0x3CE, m << 8 | 8);           /* bit mask */
            M8(es, di);                         /* latch the background */
            for (int pl = 0; pl < 4; pl++) {
                outw(0x3C4, (0x100 << pl) | 2);
                SET8(es, di, M8(ds, si++));
            }
            di++;
        } while (--c);
        si += spr_src_skip;
        flags_add16(di, spr_dst_skip);
        di += spr_dst_skip;
    } while (--rows);
    cx = 0;
    outw(0x3CE, 0xFF08);
    outw(0x3C4, 0x0F02);
    ax = 0x0F02; dx = 0x3C4;
}

// @lift 66C3 near timed
/* 5E19: draw a sprite on the draw page. bx = its descriptor: flags for video_flags, flags,
   columns, rows, stride, height, shift size, x, row offset index, frame, far pointer to the
   graphics (whose byte before says whether they are stored mirrored). Clips at the left and
   right edges, mirrors the graphics in place when needed. (The time: the original's
   instructions on each path) */
void ega_draw_sprite(void)
{
    spend(25 + 6 + 7 + 5);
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
    if (x & 4) {                                /* half a byte in: use the shifted copy */
        spend(4);
        spr_stride++;
        spr_cols++;
        src += spr_shift_size + 1;
    }
    spr_flags ^= M8(ds, src - 1);
    uint16_t data = src;
    uint16_t dst = V16(row_offset + y);
    if (frame) {
        spend(4 + 3 * frame);
        uint16_t size = spr_stride * 5;
        do src += size; while (--frame);
    }
    dx = 0;
    ax = view_x & 0xFFF0;
    uint16_t col = (uint16_t)((int16_t)(x - ax) >> 3);
    if (col & 0x8000) {                         /* off the left edge */
        col = -col;
        uint8_t w = spr_cols;
        spr_cols = w - (uint8_t)col;
        spend(3);
        if (!((int8_t)w > (int8_t)col)) {       /* all of it */
            spend(1);
            cx = col; di = dst; si = src;
            goto done;
        }
        spend(5);
        src += col * 5;
        col = 0;
    }
    dst += col;
    spend(6 + 2 + 3);
    if ((int16_t)(spr_cols + col) > EGA_ROW) {  /* off the right edge */
        spr_cols -= (uint8_t)(spr_cols + col - EGA_ROW);
        spend(1);
    }
    if (spr_flags & 0x80) {                     /* mirror the graphics */
        SET8(ds, data - 1, ~M8(ds, data - 1));
        uint16_t span = spr_stride * 5 - 5, row = data, n = spr_height;
        spend(13 + 2);
        do {
            spend(2 + 4);
            for (int pl = 0; pl < 5; pl++) {
                uint16_t a = row + pl, b = row + pl + span;
                spend(2 + 5);
                do {
                    spend(11);
                    uint8_t va = M8(ds, a), vb = M8(ds, b);
                    SET8(ds, a, V8(bit_reverse + vb));
                    SET8(ds, b, V8(bit_reverse + va));
                    a += 5; b -= 5;
                } while (a <= b);
            }
            row += span + 5;
        } while (--n);
    }
    es = 0xA000;
    si = src; di = dst;
    ega_blit_sprite();
done:
    bx = sbx; si = ssi; ds = sds;
    video_flags &= ~VF_SPRITE_OPAQUE;
    flags_logic(video_flags);
}

// @lift 67DE near
/* 5E1B: wait for cx vertical retraces */
void ega_wait_retraces(void)
{
    uint16_t crtc = M16(0x40, 0x63);
    uint16_t port = (crtc & 0xFF00) | (uint8_t)(crtc + 6);
    spend(6);
    do {
        do { al = inb(port); spend(3); } while (!(al & 8));
        do { al = inb(port); spend(3); } while (al & 8);
        spend(1);
    } while (--cx);
    set_cf(0); set_zf(1);
}

// @lift 67FC near
/* 5E1D: show the draw page from view_row with the fine scroll (start address during the
   display, pel panning in the retrace). Returns bx = the page after the shown one. */
void ega_show_page(void)
{
    es = 0x40;
    bx = draw_page;
    cx = fine_scroll;
    if (cl & 8) bx++;
    si = view_row * 2;
    bx += V16(row_offset + si);
    cl &= 4;
    uint16_t crtc = M16(0x40, 0x63);
    uint16_t status = (crtc & 0xFF00) | (uint8_t)(crtc + 6);
    spend(10);
    do { al = inb(status); spend(3); } while (al & 1);
    dx = (status & 0xFF00) | (uint8_t)(status - 6);
    set_if(0);
    outw(dx, bh << 8 | 0x0C);
    outw(dx, bl << 8 | 0x0D);
    set_if(1);
    dx = status;
    do { al = inb(dx); spend(3); } while (!(al & 8));
    set_if(0);
    outb(0x3C0, 0x33);                          /* pel panning */
    outb(0x3C0, cl);
    set_if(1);
    ax = bl << 8 | cl;
    dx = 0x3C0;
    bx = show_page + EGA_PAGE_SIZE;
    flags_sub16(bx, 0x4980);
    if (bx > 0x4980) bx = 0;
}

// @lift 685D near timed
/* 5E1F: draw the animated tiles of the screen on the draw page (unless Animation is off).
   (The time: the original's instructions, 7 a tile, 8 a row and 19) */
void ega_animate_tiles(void)
{
    if (video_flags & VF_NO_ANIMATION) {
        spend(3);
        set_cf(0); set_zf(0);
        return;
    }
    spend(19 + 14 * (8 + 21 * 7));
    uint16_t sds = ds;
    ds = MAP_SEG;
    es = 0xA000;
    dx = 0x3CE;
    outw(0x3CE, 0x0105);
    ax = 0x0105;
    di = draw_page;
    si = map_screen;
    bh = 0;
    for (int row = 0; row < 14; row++) {
        uint16_t start = si;
        for (uint16_t n = 21; n; n--) {
            bl = M8(ds, si);
            al = M8(ds, bx);                    /* the tile's attributes */
            if (al & 0x0C) {
                cx = n;
                spend(1);
                ega_anim_tile();
            }
            di += 2;
            si++;
        }
        si = start;
        di += 0x276;
        flags_add16(si, map_stride);
        si += map_stride;
    }
    cx = 0;
    outw(0x3CE, 0x0005);
    ax = 5; dx = 0x3CE;
    ds = sds;
}

// @lift 68B3 near
/* 5E23: draw tile ah on the shown page at row offset index bx, column cx */
void ega_draw_tile_shown(void)
{
    uint16_t scx = cx, ssi = si;
    di = show_page + EGA_PAGE_SIZE;
    if (di > 0x4980) di = 0;
    di += V16(row_offset + bx) + cx * 2;
    es = 0xA000;
    uint16_t src = (uint16_t)(ah << 5) + EGA_TILES;
    outw(0x3CE, 0x0105);
    for (int row = 0; row < 16; row++) {
        al = M8(es, src++); SET8(es, di++, al);
        al = M8(es, src++); SET8(es, di++, al);
        flags_add16(di, 0x28);
        di += 0x28;
    }
    outw(0x3CE, 0x0005);
    ax = 5; dx = 0x3CE;
    cx = scx; si = ssi;
}

// @lift 6904 near
/* 5E25: draw an energy bar on the shown page at row offset index bx, column cx (right half of
   the byte pair), with dh units in colour dl */
void ega_draw_bar_shown(void)
{
    uint16_t ses = es, sbx = bx, scx = cx, ssi = si;
    di = show_page + EGA_PAGE_SIZE;
    if (di > 0x4980) di = 0;
    di += V16(row_offset + bx) + cx * 2 + 1;
    es = 0xA000;
    uint8_t level = dh;
    int borrow = ega_bar(0x0F, 0xF0, &level, dl);
    set_cf(borrow); set_zf(di == 0);
    es = ses; bx = sbx; cx = scx; si = ssi;
}

// @lift 6992 near
/* 5E27: draw a picture on the shown page. di = object: x (+8) and row (+0Ah) added to cx and dx,
   far pointer (+0Eh) to columns, rows, shift size, flags byte and the graphics. */
void ega_draw_picture_shown(void)
{
    uint16_t sds = ds, ses = es, sbx = bx, ssi = si;
    cx += V16(di + 8);
    dx += V16(di + 0xA);
    uint16_t p = V16(di + 0xE);
    es = V16(di + 0x10);
    /* a sprite descriptor at 0A0Fh */
    V8(0xA10) = 0;
    V8(0xA0F) = VF_SPRITE_OPAQUE;
    ax = M8(es, p++);
    V8(0xA11) = al;                             /* columns */
    V16(0xA13) = ax;                            /* stride */
    ax = M8(es, p++);
    V8(0xA12) = al;                             /* rows */
    V16(0xA15) = ax;                            /* height */
    ax = M16(es, p);
    V16(0xA17) = ax;                            /* shift size */
    p += 3;
    V16(0xA19) = cx;
    dx <<= 1;
    V16(0xA1B) = dx;
    V16(0xA1D) = 0;
    V16(0xA1F) = p;
    V16(0xA21) = es;
    uint16_t svx = view_x, spage = draw_page;
    bx = show_page + EGA_PAGE_SIZE;
    if (bx > 0x4980) bx = 0;
    draw_page = bx;
    view_x = 0;
    bx = 0xA0F;
    si = p;
    ega_draw_sprite();
    draw_page = spage;
    view_x = svx;
    ds = sds; es = ses; bx = sbx; si = ssi;
}

// @lift 6A19 near
/* 5E21: fill the draw page with colour 9 */
void ega_clear_page(void)
{
    es = 0xA000;
    di = draw_page;
    dx = 0x3CE;
    outw(0x3CE, 0x0F01);
    outw(0x3CE, 0x0900);
    ax = 0x0900;
    cld();
    for (cx = 0x20D0; cx; cx--) SET8(es, di++, al);
    outw(0x3CE, 0x0001);
    ax = 1;
}

// @lift 6A3B near
/* 5E29: draw all the tiles of the screen on the draw page */
void ega_draw_screen(void)
{
    uint16_t sds = ds;
    ds = MAP_SEG;
    es = 0xA000;
    dx = 0x3CE;
    outw(0x3CE, 0x0105);
    ax = 0x0105;
    uint16_t line = draw_page, map = map_screen;
    for (uint16_t rows = 14; rows; rows--) {
        di = line;
        bx = map;
        for (uint16_t n = 21; n; n--) {
            cx = n;
            ah = M8(ds, bx);
            ega_draw_tile();
            bx++;
            di -= 0x29E;
        }
        di = line += 0x2A0;
        flags_add16(map, map_stride);
        bx = map += map_stride;
    }
    cx = 0;
    outw(0x3CE, 0x0005);
    ax = 5; dx = 0x3CE;
    ds = sds;
}

// @lift 6A83 near
/* 5E2B: nothing to do on EGA. Not reached by the tests: the game never calls 5E2B. */
void ega_nothing(void)
{
}

/* free a DOS block (es = segment); returns nonzero if DOS failed */
static int dos_free(uint16_t seg)
{
    ah = 0x49;
    es = seg;
    dos_int(0x21);
    return get_cf();
}

// @lift 6A84 near
/* 5E2D: give the driver's memory back to DOS. (Not the block at 591A, which ega_init also
   took.) If DOS fails, end the game with an error. */
void ega_free_memory(void)
{
    static const uint16_t blocks[] = { 0x590A, 0x590E, 0x5912, 0x5916, 0x591E, 0x592A, 0x590C };
    for (int i = 0; i < 7; i++)
        if (dos_free(V16(blocks[i]))) {
            exit_error = 1;
            jmp_far(game_dseg, EXIT_WITH_ERROR);
            return;
        }
}

// @lift 6AD3 near
/* set up the EGA: mode 0Dh, the palette, 336-pixel rows, the row and bit-reverse tables, the
   driver table, and the memory blocks. If DOS has too little memory, end with an error. */
void ega_init(void)
{
    static const uint16_t routines[] = {
        0x61D5, 0x6236, 0x62D6, 0x6372, 0x63DE, 0x6393, 0x6417, 0x6568, 0x66C3,
        0x67DE, 0x67FC, 0x685D, 0x6A19, 0x68B3, 0x6904, 0x6992, 0x6A3B, 0x6A83, 0x6A84,
    };
    /* blocks: segment variable, paragraphs, size variable (or 0) and its value */
    static const struct { uint16_t var, paras, size_var, size; } blocks[] = {
        { 0x590A, 0xC00, 0, 0 }, { 0x590E, 0xFD0, 0x5910, 0xFD00 }, { 0x5912, 0xA80, 0x5914, 0xA800 },
        { 0x5916, 0xA70, 0x5918, 0xA700 }, { 0x591A, 0xB00, 0x591C, 0xB000 }, { 0x591E, 0xF00, 0x5920, 0xF000 },
        { 0x592A, 0x8E4, 0, 0 }, { 0x590C, 0x4E8, 0, 0 },
    };
    ax = 0x000D;
    dos_int(0x10);
    ax = 0x1002;                                /* palette */
    es = dx = game_dseg;
    dx = 0x5078;
    dos_int(0x10);

    es = 0x40;
    set_if(0);
    bl = EGA_ROW;
    SET8(0x40, 0x4A, bl);                       /* BIOS: columns */
    ax = M8(0x40, 0x84) * bl;
    SET16(0x40, 0x4C, ax);                      /* BIOS: page size */
    dx = M16(0x40, 0x63);
    ax = (EGA_ROW / 2) << 8 | 0x13;             /* CRTC offset: 21 words a row */
    outw(dx, ax);
    set_if(1);

    for (int r = 0; r < 0xE0; r++) V16(row_offset + r * 2) = r * EGA_ROW;
    for (int i = 0; i < 256; i++) {
        uint8_t rev = 0;
        for (int b = 0; b < 8; b++) rev |= (i >> b & 1) << (7 - b);
        V8(bit_reverse + i) = rev;
    }
    cx = 0; bx = 0x100;
    draw_page = EGA_PAGE_SIZE;
    show_page = 0x4980;
    for (int i = 0; i < 19; i++) V16(driver_table + i * 2) = routines[i];

    int got;
    for (got = 0; got < 8; got++) {
        ah = 0x48;
        bx = blocks[got].paras;
        dos_int(0x21);
        if (get_cf()) break;
        V16(blocks[got].var) = ax;
        if (blocks[got].size_var) V16(blocks[got].size_var) = blocks[got].size;
    }
    if (got == 8) return;
    /* not reached by the tests: free what was taken, newest first, and end */
    exit_error = 0;
    if (got > 0) {
        for (int i = got - 1; i >= 0; i--) {
            /* the original frees 591A here though ega_free_memory does not */
            if (dos_free(V16(blocks[i].var))) { exit_error = 1; break; }
        }
    }
    jmp_far(game_dseg, EXIT_WITH_ERROR);
}
