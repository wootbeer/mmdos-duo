/* vdrv_tandy.c - Mega Man's Tandy video driver.
 *
 * Mode 9 (320x200, 16 colours, 2 pixels a byte, four 2000h banks at B800). Like the CGA
 * driver it draws into allocated buffers, 168 bytes (336 pixels) a row: buf_seg(1) and (2)
 * are the shown and back pictures, (3) and (4) their tile masks, and buf_seg(0) (64K) holds
 * the tiles (128 bytes each) with their masks 8000h after. Sprites: per 8 pixels, 4 bytes of
 * mask nibbles and 4 of pixels, interleaved (mask, pixels, mask, pixels...).
 *
 * The setup screen's TANDY choice never gets here: the setup code gives it the same video
 * flags as CGA, so the start-up code calls the CGA driver's init. Not reached by the tests
 * except through tests/mm1_p1_tandy.txt, which patches the start-up call. */
#include "vdrv.h"

// @lift 218E near
/* a picture row (4 planes of 40 bytes in file_buf) to the shown buffer at load_ptr; next row */
void tandy_load_row(void)
{
    uint16_t sdi = di;
    ds = game_dseg; si = file_buf;
    ax = DATA_SEG; es = ax;
    es = D16(page_show);
    di = load_ptr;
    int c = get_cf();
    for (cx = 0x28; cx; cx--) {
        bl = M8(ds, si); bh = M8(ds, si + 0x28);
        dl = M8(ds, si + 0x50); dh = M8(ds, si + 0x78);
        si++;
        for (int k = 0; k < 4; k++) {               /* 2 pixels a byte, plane 3 bit high */
            for (int p = 0; p < 2; p++) {
                dh = rcl8(dh, &c); al = rcl8(al, &c);
                dl = rcl8(dl, &c); al = rcl8(al, &c);
                bh = rcl8(bh, &c); al = rcl8(al, &c);
                bl = rcl8(bl, &c); al = rcl8(al, &c);
            }
            SET8(es, di, al); di++;
        }
    }
    flags_add16(load_ptr, 0xA8);
    load_ptr += 0xA8;
    di = sdi;
}

// @lift 21DD near timed
/* a sprite just loaded at load_ptr (ds = its segment) to the Tandy format, in place from
   the end: 5 bytes per 8 pixels become 8 (inverted mask nibbles and pixel bytes alternating).
   load_ptr past it. (The time: the original's instructions, 143 a unit and 22) */
void tandy_prep_sprite(void)
{
    uint16_t ses = es, ssi = si, sdi = di;
    spend(22 + 143 * (load_units ? load_units : 0x10000));
    si = load_ptr;
    DS8(si - 5) <<= 2;                              /* the header's cols: now words a row */
    cx = load_units;
    si = cx * 5 + load_ptr;
    di = cx * 8 + load_ptr;
    load_ptr = di;
    si -= 5; di -= 2;
    do {
        al = DS8(si); bx = DS16(si + 1); dx = DS16(si + 3);
        for (int k = 0; k < 4; k++) {               /* mask, right to left */
            ah = ~(uint8_t)mask_nibbles(al & 3);
            al >>= 2;
            DS8(di) = ah;
            di -= 2;
        }
        di += 3;
        for (int k = 0; k < 4; k++) {               /* pixels, left to right */
            for (int p = 0; p < 2; p++) {
                al = al << 1 | dh >> 7; dh <<= 1;
                al = al << 1 | dl >> 7; dl <<= 1;
                al = al << 1 | bh >> 7; bh <<= 1;
                al = al << 1 | bl >> 7; bl <<= 1;
            }
            DS8(di) = al;
            di += 2;
        }
        si -= 5;
        flags_sub16(di, 0x0B);
        di -= 0x0B;
    } while (--cx);
    di = sdi; si = ssi; es = ses;
}

// @lift 2274 near
/* a tile from file_buf (rows of 4 planes x 2 bytes) to buf_seg(0) at di, 8 bytes a row;
   di moves on 128. The rotates go through file_buf, which is left rotated. */
void tandy_load_tile(void)
{
    ds = game_dseg; si = file_buf;
    es = buf_seg(0);
    int c = 0;                                      /* cf of "add di, 0" */
    for (cx = 0x10; cx; cx--) {
        for (int k = 0; k < 4; k++) {
            for (int half = 0; half < 2; half++) {  /* left byte to di, right byte to di + 4 */
                for (int p = 0; p < 2; p++) {
                    DS8(si + 6 + half) = rcl8(DS8(si + 6 + half), &c); al = rcl8(al, &c);
                    DS8(si + 4 + half) = rcl8(DS8(si + 4 + half), &c); al = rcl8(al, &c);
                    DS8(si + 2 + half) = rcl8(DS8(si + 2 + half), &c); al = rcl8(al, &c);
                    DS8(si + half) = rcl8(DS8(si + half), &c); al = rcl8(al, &c);
                }
                SET8(es, di + 4 * half, al);
            }
            di++;
        }
        di += 4;
        c = (uint32_t)si + 8 > 0xFFFF;
        si += 8;
    }
    set_cf(0); set_zf(di == 0);                     /* "sub di, 0" */
}

// @lift 22D7 near
/* a tile's mask from file_buf to buf_seg(0) at 8000h + di, as nibbles; di moves on 128 */
void tandy_load_mask(void)
{
    ds = game_dseg; si = file_buf;
    es = buf_seg(0);
    di += 0x8000;
    for (cx = 0x20; cx; cx--) {
        al = M8(ds, si); si++;
        bl = al;
        ax = mask_nibbles(bl & 0x0F);
        ax = ax << 8 | ax >> 8;
        SET16(es, di + 2, ax);
        ax = mask_nibbles(bl >> 4);
        ax = ax << 8 | ax >> 8;
        bl = 0;
        SET16(es, di, ax);
        di += 4;
    }
    flags_sub16(di, 0x8000);
    di -= 0x8000;
}

// @lift 2324 near timed
/* draw tile ah at di in the buffer at es, and unless masking is off its mask at di in the
   buffer at dx. ds = data segment. di moves down 16 rows; cx and es kept. (The time: the
   original's instructions, 16 or 6 a row and 16 or 13) */
void mm1_tandy_draw_tile_dx(void)
{
    uint16_t scx = cx, sds = ds;
    spend(DS8(vid_flags) & VF_NO_MASKING ? 13 + 16 * 6 : 16 + 16 * 16);
    al = 0;
    ax >>= 1;
    si = ax;
    cx = 0x10;
    if (DS8(vid_flags) & VF_NO_MASKING) {
        ds = buf_seg(0);
        for (; cx; cx--) {
            movsw1(); movsw1(); movsw1(); movsw1();
            flags_add16(di, 0xA0);
            di += 0xA0;
        }
    } else {
        ds = buf_seg(0);
        uint16_t pic = es;
        for (; cx; cx--) {
            es = dx;
            for (int k = 0; k < 8; k += 2) { ax = M16(ds, si + 0x8000 + k); SET16(es, di + k, ax); }
            es = pic;
            movsw1(); movsw1(); movsw1(); movsw1();
            flags_add16(di, 0xA0);
            di += 0xA0;
        }
    }
    ds = sds; cx = scx;
}

// @lift 2320 near timed
/* draw tile ah at di in the buffer at es, its mask into the shown mask buffer */
void mm1_tandy_draw_tile(void)
{
    spend(1);
    dx = DS16(page_show_mask);
    mm1_tandy_draw_tile_dx();
}

// @lift 238B far
/* draw map tile ah at map column di, row bx into the back buffers */
void tandy_map_tile(void)
{
    si = DATA_SEG; ds = si;
    di = (di - D16(scroll_tile_x)) << 3;
    bx = (bx - D16(scroll_tile_y)) << 5;
    di += row_ofs(bx);
    es = D16(page_back);
    dx = D16(page_back_mask);
    mm1_tandy_draw_tile_dx();
}

// @lift 23B9 near timed
/* scroll the view bx pixels right and cx down (see mm1_ega_scroll): copy the shown buffers one
   tile over into the back ones, and draw the new edge (its masks go to the shown mask buffer).
   (The time: the original's instructions, counted on each path; the copies are rep movsb) */
void mm1_tandy_scroll(void)
{
    uint16_t sds = ds, ses = es, ssi = si, sdi = di;
    ax = DATA_SEG; ds = ax;
    D8(scroll_dirs) = 0;
    ax = 0;
    D16(copy_src) = ax;
    D16(copy_dst) = ax;
    D16(copy_len) = 0x8880;
    si = 8; di = 0xA80;
    scroll_track();
    spend(50 + scroll_track_insns(D8(scroll_dirs)) + D16(copy_len));
    si = D16(copy_src); di = D16(copy_dst); cx = D16(copy_len);
    es = D16(page_back);
    ax = ds;
    ds = D16(page_show);
    rep_movsb();
    ds = ax;
    if (!(D8(vid_flags) & VF_NO_MASKING)) {
        spend(8 + D16(copy_len));
        si = D16(copy_src); di = D16(copy_dst); cx = D16(copy_len);
        es = D16(page_back_mask);
        ds = D16(page_show_mask);
        rep_movsb();
        ds = ax;
        es = D16(page_back);
    }
    bx = D16(map_pos); di = 0;
    if (D8(scroll_dirs) & 0x0C) {
        spend(3 + 21 * 5);
        if (!(D8(scroll_dirs) & 8)) { bx += D16(map_bottom); di += 0x7E00; spend(2); }
        for (cx = 0x15; cx; cx--) {
            ah = D8(bx);
            mm1_tandy_draw_tile();
            bx++;
            di -= 0xA78;
        }
    }
    bx = D16(map_pos); di = 0;
    if (D8(scroll_dirs) & 3) {
        spend(3 + 13 * 4);
        if (!(D8(scroll_dirs) & 2)) { bx += 0x14; di += 0xA0; spend(2); }
        for (cx = 0x0D; cx; cx--) {
            ah = D8(bx);
            mm1_tandy_draw_tile();
            flags_add16(bx, D16(map_width));
            bx += D16(map_width);
        }
    } else {
        set_cf(0); set_zf(1);
    }
    di = sdi; si = ssi; es = ses; ds = sds;
}

// @lift 24F6 far
/* an energy bar at x di in the shown buffer: ch of 32 units filled */
void tandy_bar(void)
{
    uint16_t sds = ds, ses = es, ssi = si, sdi = di;
    ax = DATA_SEG; ds = ax;
    es = D16(page_show);
    di <<= 2;
    bx = D16(scroll_row) * 2;
    di += row_ofs(bx);
    ax = (D16(scroll_fine) >> 1) & 6;
    di += ax;
    cl = 0;
    for (int k = 0; k < 4; k++) SET8(es, di + k, cl);
    di -= 0xA8;
    int cf = 0;
    for (cl = 0x20; cl; cl--) {
        bx = 0;
        ch--;
        if (!(ch & 0x80)) bl = 0xFF;
        for (int k = 0; k < 4; k++) SET8(es, di + k, bl);
        for (int k = 0; k < 4; k++) SET8(es, di - 0xA8 + k, bh);
        cf = di < 0x150;
        di -= 0x150;
    }
    set_cf(cf); set_zf(1);
    di = sdi; si = ssi; es = ses; ds = sds;
}

// @lift 0000:88F6 far timed
/* the blit of tandy_sprite: spr_width bytes by spr_rows rows from ds:si (mask byte, pixel
   byte) to the buffer bx at di. Masked, the tile masks in the buffer dx keep it behind tiles.
   Unmasked, the pixel byte is written as it is (the mask is worked out and then dropped).
   (The time: the original's instructions, 15 or 10 a byte, 4 a row and 12) */
void mm1_tandy_blit_sprite(void)
{
    ax = D16(spr_units);
    al -= D8(spr_width);
    ax <<= 1;
    D16(spr_src_skip) = ax;
    ax = 0xA8;
    al -= D8(spr_width);
    D16(spr_dst_skip) = ax;
    cl = D8(spr_rows);
    int masked = !(D8(vid_flags) & (VF_NO_MASKING | VF_OPAQUE));
    spend(12 + (cl ? cl : 256) * (4 + (masked ? 15 : 10) * (D8(spr_width) ? D8(spr_width) : 256)));
    if (masked) {
        do {
            ch = D8(spr_width);
            do {
                es = dx;
                al = M8(es, di);
                ah = al;
                al = ~al;
                al |= DS8(si); si++;
                es = bx;
                al &= M8(es, di);
                ah &= DS8(si);
                al |= ah;
                SET8(es, di, al);
                si++; di++;
            } while (--ch);
            si += D16(spr_src_skip);
            flags_add16(di, D16(spr_dst_skip));
            di += D16(spr_dst_skip);
        } while (--cx);
    } else {
        es = bx;
        do {
            ch = D8(spr_width);
            do {
                si++;
                al = DS8(si);
                SET8(es, di, al);
                si++; di++;
            } while (--ch);
            si += D16(spr_src_skip);
            flags_add16(di, D16(spr_dst_skip));
            di += D16(spr_dst_skip);
        } while (--cx);
    }
}

// @lift 256B near timed
/* draw the sprite of the descriptor at cs:bx (see ega_sprite) into the shown buffer. bx kept.
   (The time: the original's instructions on each path) */
void tandy_sprite(void)
{
    uint16_t sbx = bx, d = bx;
    spend(27 + 6 + 5);
    ax = DATA_SEG; es = ax;
    D8(vid_flags) |= V8(d);
    D8(spr_flags) = V8(d + 1);
    D8(spr_width) = V8(d + 2);
    D8(spr_rows) = V8(d + 3);
    D16(spr_units) = V16(d + 4);
    D16(spr_all_rows) = V16(d + 6);
    ax = V16(d + 8);
    D16(spr_size) = ax;
    cx = V16(d + 0x0A);
    di = V16(d + 0x0C);
    dx = V16(d + 0x0E);
    si = V16(d + 0x10); ds = V16(d + 0x12);
    al = DS8(si - 1);
    D8(spr_flags) ^= al;
    bx = si;
    di = row_ofs(di);
    if (dx) {
        spend(2 + 3 * dx);
        ax = D16(spr_units) * 2;
        do si += ax; while (--dx);
    }
    ax = D16(scroll_x) & 0xFFF0;
    cx = ((int16_t)(cx - ax) >> 1) & 0xFFFE;        /* screen byte, even */
    if (cx & 0x8000) {
        cx = -cx;
        int8_t width = (int8_t)D8(spr_width);
        D8(spr_width) -= cl;
        spend(3);
        if (!(width > (int8_t)cl)) { spend(1); goto done; }
        spend(3);
        si += cx * 2;
        cx = 0;
    }
    di += cx;
    ax = D8(spr_width) + cx - 0xA8;
    spend(6 + 2 + 3);
    if ((int16_t)ax > 0) { D8(spr_width) -= al; spend(1); }
    if (D8(spr_flags) & 0x80) {                     /* mirror: reverse the words, swap the nibbles */
        uint16_t s0 = si, d0 = di;
        DS8(bx - 1) = ~DS8(bx - 1);
        si = bx;
        di = D16(spr_units) * 2;
        dx = di;
        di += si - 2;
        cx = D16(spr_all_rows);
        spend(10 + 2);
        do {
            uint16_t ps = si, pd = di;
            spend(2 + 5);
            do {
                spend(24);
                ax = DS16(si); bx = DS16(di);
                al = al >> 4 | al << 4; ah = ah >> 4 | ah << 4;
                bl = bl >> 4 | bl << 4; bh = bh >> 4 | bh << 4;
                DS16(si) = bx; DS16(di) = ax;
                si += 2; di -= 2;
            } while (si <= di);
            di = pd + dx; si = ps + dx;
        } while (--cx);
        di = d0; si = s0;
    }
    bx = M16(es, page_show);
    dx = M16(es, page_show_mask);
    mm1_tandy_blit_sprite();
done:
    di = DATA_SEG; ds = di;
    D8(vid_flags) &= ~VF_OPAQUE;
    set_cf(0); set_zf(D8(vid_flags) == 0);
    bx = sbx;
}

/* the 192 rows of a buffer from ds:si to the screen (4 banks), 160 of its 168 bytes a row */
static void tandy_copy_screen(void)
{
    for (cx = 0x30; cx; cx--) {
        dx = cx;
        for (int bank = 0; bank < 4; bank++) {
            cx = 0x50; rep_movsw();
            si += 8;
            if (bank < 3) di += 0x1F60;
        }
        flags_sub16(di, 0x6000);
        di -= 0x6000;
        cx = dx;
    }
}

// @lift 2688 near
/* show the frame: the shown buffer from the scroll's offset to B800, then swap the mask
   buffers. Returns ds = data segment, bx = the shown buffer. */
void tandy_show(void)
{
    si = (DS16(scroll_fine) >> 1) & 6;
    di = DS16(scroll_row) * 2;
    si += row_ofs(di);
    ds = DS16(page_show);
    ax = 0xB800; es = ax;
    di = 0;
    tandy_copy_screen();
    ax = DATA_SEG; ds = ax;
    bx = D16(page_show_mask);
    ax = D16(page_back_mask);
    D16(page_show_mask) = ax;
    D16(page_back_mask) = bx;
    bx = D16(page_show);
}

// @lift 26F8 near
/* draw the animated tiles in view into the shown buffer */
void tandy_anim_tiles(void)
{
    uint16_t sds = ds, sdi = di, ssi = si;
    ax = DATA_SEG; ds = ax;
    es = D16(page_show);
    di = 0;
    si = D16(map_view);
    bh = 0;
    for (int row = 0; row < 0x0D; row++) {
        uint16_t rs = si;
        for (cx = 0x15; cx; cx--) {
            bl = D8(si);
            al = D8((uint16_t)(bx + tile_attr));
            if (al & 0x30) draw_anim_tile();
            di += 8; si++;
        }
        si = rs;
        di += 0x9D8;
        flags_add16(si, D16(map_width));
        si += D16(map_width);
    }
    si = ssi; di = sdi; ds = sds;
}

// @lift 2737 near
/* tile ah straight onto the screen at screen row bx (row_ofs index, rows a multiple of 4),
   column cx. di is left after it. */
void tandy_screen_tile(void)
{
    uint16_t sds = ds, ses = es, sbx = bx, scx = cx, ssi = si;
    di = DATA_SEG; ds = di;
    bx >>= 2;
    si = bx << 2;
    di = row_ofs(bx) - si;                          /* row / 4 * 160 */
    cx <<= 3;
    di += cx;
    cx = 0xB800; es = cx;
    al = 0;
    ax >>= 1;
    si = ax;
    ds = buf_seg(0);
    for (cx = 4; cx; cx--) {
        for (int bank = 0; bank < 4; bank++) {
            movsw1(); movsw1(); movsw1(); movsw1();
            if (bank < 3) di += 0x1FF8;
        }
        flags_sub16(di, 0x5F68);
        di -= 0x5F68;
    }
    si = ssi; cx = scx; bx = sbx; es = ses; ds = sds;
}

// @lift 2799 near
/* an energy bar straight onto the screen at row bx (even), column cx: dh of 32 units
   filled. di is left after it. */
void tandy_screen_bar(void)
{
    uint16_t sds = ds, ses = es, sbx = bx, scx = cx, ssi = si;
    di = DATA_SEG; ds = di;
    bx >>= 2;
    si = bx << 2;
    bx &= 0xFFFE;
    di = row_ofs(bx);
    if (si & 4) { si &= 0xFFF8; di += 0x4000; }
    di -= si;
    cx <<= 3;
    di += cx;
    di += 2;
    cx = 0xB800; es = cx;
    cl = 0;
    for (int k = 0; k < 4; k++) SET8(es, di + k, cl);
    di -= 0x2000;                                   /* the bank above, wrapping to the row above */
    if (di & 0x8000) { di -= 0xA0; di &= 0x7FFF; }
    for (cx = 0x20; cx; cx--) {
        bx = 0;
        dh--;
        if (!(dh & 0x80)) bl = 0xFF;
        for (int k = 0; k < 4; k++) SET8(es, di + k, bl);
        for (int k = 0; k < 4; k++) SET8(es, di - 0x2000 + k, bh);
        flags_sub16(di, 0x4000);
        di -= 0x4000;
        if (di & 0x8000) {
            di -= 0xA0;
            di &= 0x7FFF;
            set_cf(0); set_zf(di == 0);
        }
    }
    si = ssi; cx = scx; bx = sbx; es = ses; ds = sds;
}

// @lift 2836 near
/* back to the first buffers, and draw the whole view into the shown one */
void tandy_redraw(void)
{
    ax = buf_seg(1); DS16(page_show) = ax;
    ax = buf_seg(3); DS16(page_show_mask) = ax;
    ax = buf_seg(2); DS16(page_back) = ax;
    ax = buf_seg(4); DS16(page_back_mask) = ax;
    es = DS16(page_show);
    di = 0;
    bx = DS16(map_view);
    for (int row = 0; row < 0x0D; row++) {
        uint16_t rd = di, rb = bx;
        for (cx = 0x15; cx; cx--) {
            ah = DS8(bx);
            mm1_tandy_draw_tile();
            bx++;
            di -= 0xA78;
        }
        bx = rb; di = rd;
        di += 0xA80;
        flags_add16(bx, DS16(map_width));
        bx += DS16(map_width);
    }
}

// @lift 2880 near
/* clear the shown buffer to colour 9 and make it buf_seg(1) */
void tandy_clear(void)
{
    uint16_t sds = ds;
    ax = DATA_SEG; ds = ax;
    ax = 0;
    D16(scroll_x) = ax;
    D16(scroll_y) = ax;
    es = buf_seg(1);
    D16(page_show) = es;
    ax = 0x9999;
    di = 0;
    cx = 0x4440;
    rep_stosw();
    set_cf(0); set_zf(1);
    ds = sds;
}

// @lift 28A4 near
/* copy the shown buffer to the screen as it is (no scroll offset) */
void tandy_present(void)
{
    uint16_t sds = ds, ssi = si, sdi = di;
    ds = buf_seg(1);
    ax = 0xB800; es = ax;
    si = 0; di = 0;
    tandy_copy_screen();
    di = sdi; si = ssi; ds = sds;
}

// @lift 28F3 near
/* free the five buffers (cf on error) */
void tandy_free(void)
{
    for (int i = 0; i < 5; i++) {
        ah = 0x49; es = buf_seg(i); dos_int(0x21);
        if (get_cf()) return;
    }
}

// @lift 2929 near
/* set up Tandy: mode 9, the palette, five buffers, the row offsets and the driver table.
   cf on error (no memory). */
void mm1_tandy_init(void)
{
    ax = DATA_SEG; ds = ax;
    ax = 0x0009; dos_int(0x10);
    dx = 0x3DA;
    al = 2; outb(dx, al);                           /* video array: mode control 2 */
    al = 0; dl += 4; outb(dx, al);
    cx = 0x10;
    for (bx = 0; cx; cx--, bx++) {                  /* palette registers 10h-1Fh */
        dl -= 4;
        al = bl + 0x10; outb(dx, al);
        al = V8(tandy_palette + bx);
        dl += 4; outb(dx, al);
    }
    static const uint16_t paras[5] = { 0x1000, 0x888, 0x888, 0x888, 0x888 };
    for (int i = 0; i < 5; i++) {
        ah = 0x48; bx = paras[i]; dos_int(0x21);
        if (get_cf()) return;
        buf_seg(i) = ax;
    }
    ax = 0;
    for (bx = 0; bx < 0xD0 * 2; bx += 2) { row_ofs(bx) = ax; ax += 0xA8; }
    cx = 0;
    ax = buf_seg(1); D16(page_show) = ax;
    ax = buf_seg(3); D16(page_show_mask) = ax;
    ax = buf_seg(2); D16(page_back) = ax;
    ax = buf_seg(4); D16(page_back_mask) = ax;
    static const uint16_t table[][2] = {
        { drv_load_row, 0x218E }, { drv_prep_sprite, 0x21DD }, { drv_load_tile, 0x2274 },
        { drv_load_mask, 0x22D7 }, { drv_map_tile, 0x238B }, { drv_draw_tile, 0x2320 },
        { drv_scroll, 0x23B9 }, { drv_bar, 0x24F6 }, { drv_sprite, 0x256B },
        { drv_show, 0x2688 }, { drv_anim_tiles, 0x26F8 }, { drv_screen_tile, 0x2737 },
        { drv_screen_bar, 0x2799 }, { drv_redraw, 0x2836 }, { drv_clear, 0x2880 },
        { drv_present, 0x28A4 }, { drv_free, 0x28F3 },
    };
    for (unsigned i = 0; i < sizeof table / sizeof table[0]; i++) V16(table[i][0]) = table[i][1];
    ax = 0x28F3;
    set_cf(0); set_zf(0);                           /* zf from the last add (8880h) */
}
