/* vdrv_cga.c - Mega Man's CGA video driver.
 *
 * Mode 4 (320x200, 4 colours). The game draws into two buffers it allocates (buf_seg(0) shown,
 * buf_seg(1) back), 84 bytes (336 pixels) a row, and copies the shown one to B800 each frame.
 * Each buffer has its tile masks 4440h bytes after the picture. Tiles are in the data segment
 * at 190h (64 bytes each) with their masks at 4190h. Only planes 0 and 1 of the pictures and
 * sprites are used. Sprites: a word of mask (2 bits a pixel) and a word of pixels per 8 pixels,
 * stored as mask high, pixels high, mask low, pixels low. */
#include "vdrv.h"

// @lift 2A46 near
/* a picture row (planes 0 and 1 of file_buf) to the shown buffer at load_ptr; next row */
void cga_load_row(void)
{
    uint16_t sdi = di;
    ds = game_dseg; si = file_buf;
    ax = DATA_SEG; es = ax;
    es = D16(page_show);
    di = load_ptr;
    bx = si + 0x28;                                 /* plane 1 */
    int c = 0;                                      /* cf of that add */
    for (cx = 0x28; cx; cx--) {
        dl = M8(ds, si); si++;
        dh = M8(ds, bx); bx++;
        for (int half = 0; half < 2; half++) {      /* 4 pixels a byte, plane 1 bit high */
            for (int k = 0; k < 4; k++) {
                dh = rcl8(dh, &c); al = rcl8(al, &c);
                dl = rcl8(dl, &c); al = rcl8(al, &c);
            }
            SET8(es, di, al); di++;
        }
    }
    flags_add16(load_ptr, 0x54);
    load_ptr += 0x54;
    di = sdi;
}

// @lift 2A92 near timed
/* a sprite just loaded at load_ptr (ds = its segment) to the CGA format, in place: 5 bytes
   per 8 pixels become 4 (inverted mask pairs, then planes 0 and 1 as pairs). load_ptr past it.
   (The time: the original's instructions, 90 a unit and 12) */
void cga_prep_sprite(void)
{
    uint16_t sdi = di, ssi = si;
    cx = load_units;
    spend(12 + 90 * (cx ? cx : 0x10000));
    si = load_ptr;
    DS8(si - 5) <<= 1;                              /* the header's cols: now bytes a row */
    di = si;
    do {
        al = DS8(si); si++;
        bx = ~mask_pairs(al);
        dx = DS16(si); si += 4;
        ax = 0;
        for (int k = 7; k >= 0; k--) ax = ax << 2 | (dh >> k & 1) << 1 | (dl >> k & 1);
        dx = 0;
        DS8(di) = bh; di++;
        DS8(di) = ah; di++;
        DS8(di) = bl; di++;
        DS8(di) = al; di++;
    } while (--cx);
    set_cf(0); set_zf(di == 0);
    load_ptr = di;
    di = sdi; si = ssi;
}

// @lift 2ADF near
/* a tile from file_buf (planes 0 and 1) to the data segment at 190h + di; di moves on 64 */
void cga_load_tile(void)
{
    ds = game_dseg; si = file_buf;
    ax = DATA_SEG; es = ax;
    int c = (uint32_t)di + 0x190 > 0xFFFF;
    di += 0x190;
    for (cx = 0x10; cx; cx--) {
        ax = M16(ds, si); si += 2;
        dx = ax << 8 | ax >> 8;                     /* plane 0, left byte high */
        ax = M16(ds, si); si += 2;
        ax = ax << 8 | ax >> 8;
        bx = ax;                                    /* plane 1 */
        for (int k = 0; k < 4; k++) {
            for (int p = 0; p < 4; p++) {
                bx = rcl16(bx, &c); al = rcl8(al, &c);
                dx = rcl16(dx, &c); al = rcl8(al, &c);
            }
            SET8(es, di, al); di++;
        }
        c = (uint32_t)si + 4 > 0xFFFF;
        si += 4;
    }
    flags_sub16(di, 0x190);
    di -= 0x190;
}

// @lift 2B1E near
/* a tile's mask from file_buf to the data segment at 4190h + di, as bit pairs; di moves on 64 */
void cga_load_mask(void)
{
    ds = game_dseg; si = file_buf;
    ax = DATA_SEG; es = ax;
    di += 0x4190;
    for (cx = 0x20; cx; cx--) {
        al = M8(ds, si); si++;
        bl = 0;
        ax = mask_pairs(al);
        ax = ax << 8 | ax >> 8;
        SET8(es, di, al); SET8(es, di + 1, ah); di += 2;
    }
    flags_sub16(di, 0x4190);
    di -= 0x4190;
}

// @lift 2B4C near timed
/* draw tile ah at di in the buffer at es (ds = data segment), and unless masking is off its
   mask into the buffer's masks. di moves down 16 rows, cx kept (dx = cx). (The time: the
   original's instructions, 8 or 4 a row and 11) */
void mm1_cga_draw_tile(void)
{
    al = 0;
    ax >>= 2;
    si = ax + 0x190;
    dx = cx;
    int masked = !(DS8(vid_flags) & VF_NO_MASKING);
    spend(11 + 16 * (masked ? 8 : 4));
    for (cx = 0x10; cx; cx--) {
        if (masked) {
            ax = DS16(si + 0x4000); SET16(es, di + 0x4440, ax);
            ax = DS16(si + 0x4002); SET16(es, di + 0x4442, ax);
        }
        movsw1(); movsw1();
        flags_add16(di, 0x50);
        di += 0x50;
    }
    cx = dx;
}

// @lift 2B8A far
/* draw map tile ah at map column di, row bx into the back buffer */
void cga_map_tile(void)
{
    ds = DATA_SEG;
    di = (di - D16(scroll_tile_x)) * 4;
    bx = (bx - D16(scroll_tile_y)) << 5;
    di += row_ofs(bx);
    es = D16(page_back);
    mm1_cga_draw_tile();
}

// @lift 2BB2 near timed
/* scroll the view bx pixels right and cx down (see mm1_ega_scroll): copy the shown buffer one
   tile over into the back one (and its masks), and draw the new edge. (The time: the original's
   instructions, counted on each path; the copies are rep movsb) */
void mm1_cga_scroll(void)
{
    uint16_t sds = ds, ses = es, ssi = si, sdi = di;
    ds = DATA_SEG;
    D8(scroll_dirs) = 0;
    ax = 0;
    D16(copy_src) = ax;
    D16(copy_dst) = ax;
    D16(copy_len) = 0x4440;
    si = 4; di = 0x540;
    scroll_track();
    spend(51 + scroll_track_insns(D8(scroll_dirs)) + D16(copy_len));
    si = D16(copy_src); di = D16(copy_dst); cx = D16(copy_len);
    es = D16(page_back);
    ax = ds;
    bx = D16(page_show);
    ds = bx;
    rep_movsb();
    ds = ax;
    if (!(D8(vid_flags) & VF_NO_MASKING)) {
        spend(8 + D16(copy_len));
        si = D16(copy_src) + 0x4440;
        di = D16(copy_dst) + 0x4440;
        cx = D16(copy_len);
        ds = bx;
        rep_movsb();
        ds = ax;
    }
    bx = D16(map_pos); di = 0;
    if (D8(scroll_dirs) & 0x0C) {
        spend(3 + 21 * 5);
        if (!(D8(scroll_dirs) & 8)) { bx += D16(map_bottom); di += 0x3F00; spend(2); }
        for (cx = 0x15; cx; cx--) {
            ah = D8(bx);
            mm1_cga_draw_tile();
            bx++;
            di -= 0x53C;
        }
    }
    bx = D16(map_pos); di = 0;
    if (D8(scroll_dirs) & 3) {
        spend(3 + 13 * 4);
        if (!(D8(scroll_dirs) & 2)) { bx += 0x14; di += 0x50; spend(2); }
        for (cx = 0x0D; cx; cx--) {
            ah = D8(bx);
            mm1_cga_draw_tile();
            flags_add16(bx, D16(map_width));
            bx += D16(map_width);
        }
    } else {
        set_cf(0); set_zf(1);
    }
    di = sdi; si = ssi; es = ses; ds = sds;
}

// @lift 2CEE far
/* an energy bar at x di in the shown buffer: ch of 32 units filled (colour 3) */
void cga_bar(void)
{
    uint16_t sds = ds, ses = es, ssi = si, sdi = di;
    ds = DATA_SEG;
    es = D16(page_show);
    di <<= 1;
    bx = D16(scroll_row) * 2;
    di += row_ofs(bx);
    ax = (D16(scroll_fine) >> 2) & 3;
    di += ax;
    cl = 0;
    SET8(es, di, cl); di++;
    SET8(es, di, cl);
    di -= 0x55;
    int cf = 0;
    for (cl = 0x20; cl; cl--) {
        bx = 0;
        ch--;
        if (!(ch & 0x80)) bl = 0xFF;
        SET8(es, di, bl); SET8(es, di - 0x54, bh);
        di++;
        SET8(es, di, bl); SET8(es, di - 0x54, bh);
        cf = di < 0xA9;
        di -= 0xA9;
    }
    set_cf(cf); set_zf(1);
    di = sdi; si = ssi; es = ses; ds = sds;
}

// @lift 0000:8976 far timed
/* the blit of cga_sprite: spr_width bytes by spr_rows rows from ds:si (mask byte, pixel
   byte) to the buffer es at di. Masked, the buffer's tile masks keep the sprite behind tiles.
   (The time: the original's instructions, 13 or 9 a byte, 4 a row and 13 or 12) */
void cga_blit_sprite(void)
{
    bx = D16(spr_units);
    bl -= D8(spr_width);
    bx <<= 1;
    D16(spr_src_skip) = bx;
    bx = 0x54;
    bl -= D8(spr_width);
    D16(spr_dst_skip) = bx;
    bx = 0x4440;                                    /* the masks */
    cl = D8(spr_rows);
    int masked = !(D8(vid_flags) & (VF_NO_MASKING | VF_OPAQUE));
    spend((masked ? 13 : 12) + (cl ? cl : 256) * (4 + (masked ? 13 : 9) * (D8(spr_width) ? D8(spr_width) : 256)));
    do {
        ch = D8(spr_width);
        do {
            if (masked) {
                al = M8(es, bx + di);
                ah = al;
                al = ~al;
                al |= DS8(si); si++;
                al &= M8(es, di);
                ah &= DS8(si);
                al |= ah;
            } else {
                al = DS8(si); si++;
                al &= M8(es, di);
                al |= DS8(si);
            }
            SET8(es, di, al);
            si++; di++;
        } while (--ch);
        si += D16(spr_src_skip);
        flags_add16(di, D16(spr_dst_skip));
        di += D16(spr_dst_skip);
    } while (--cx);
}

// @lift 2D46 near timed
/* draw the sprite of the descriptor at cs:bx (see ega_sprite) into the shown buffer. bx kept.
   (The time: the original's instructions on each path) */
void cga_sprite(void)
{
    uint16_t sbx = bx, d = bx;
    spend(27 + 6 + 5);
    es = DATA_SEG;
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
    cx = (int16_t)(cx - ax) >> 2;                   /* screen byte */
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
    ax = D8(spr_width) + cx - 0x54;
    spend(6 + 2 + 2);
    if ((int16_t)ax > 0) { D8(spr_width) -= al; spend(1); }
    if (D8(spr_flags) & 0x80) {                     /* mirror: reverse the bytes and their pixels */
        uint16_t s0 = si, d0 = di;
        DS8(bx - 1) = ~DS8(bx - 1);
        si = bx;
        di = (D16(spr_units) - 1) * 2;
        dx = di;
        di += si;
        bx = flip_table;
        cx = D16(spr_all_rows);
        spend(11 + 2);
        do {
            spend(2 + 4);
            for (int part = 0; part < 2; part++) {  /* masks, then pixels */
                uint16_t ps = si, pd = di;
                spend(2 + 5);
                do {
                    spend(11);
                    al = DS8(si); ah = DS8(di);
                    al = V8(bx + al);
                    uint8_t t = al; al = ah; ah = t;
                    al = V8(bx + al);
                    DS8(si) = al; DS8(di) = ah;
                    si += 2; di -= 2;
                } while (si <= di);
                di = pd + 1; si = ps + 1;
            }
            di += dx; si += dx;
        } while (--cx);
        di = d0; si = s0;
    }
    es = M16(es, page_show);
    cga_blit_sprite();
done:
    di = DATA_SEG; ds = di;
    D8(vid_flags) &= ~VF_OPAQUE;
    set_cf(0); set_zf(D8(vid_flags) == 0);
    bx = sbx;
}

// @lift 2E4D near timed
/* show the frame: the shown buffer from the scroll's offset to B800 (192 rows, the two banks).
   Returns ds = data segment, bx = the shown buffer. (The time: the original's instructions,
   charged row by row after each copy, so a frame that ends during the copy shows what the
   original's would) */
void cga_show(void)
{
    spend(12);
    si = (DS16(scroll_fine) >> 2) & 3;
    di = DS16(scroll_row) * 2;
    si += row_ofs(di);
    ds = DS16(page_show);
    ax = 0xB800; es = ax;
    di = 0;
    for (cx = 0x60; cx; cx--) {
        dx = cx;
        spend(2);
        cx = 0x28; rep_movsw();
        spend(41 + 3);                              /* rep movsw, add, add, mov */
        si += 4; di += 0x1FB0;
        cx = 0x28; rep_movsw();
        spend(41 + 4);                              /* rep movsw, add, sub, mov, loop */
        si += 4;
        flags_sub16(di, 0x2000);
        di -= 0x2000;
        cx = dx;
    }
    spend(4);
    ax = DATA_SEG; ds = ax;
    bx = D16(page_show);
}

// @lift 2E99 near
/* draw the animated tiles in view into the shown buffer */
void cga_anim_tiles(void)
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
            di += 4; si++;
        }
        si = rs;
        di += 0x4EC;
        flags_add16(si, D16(map_width));
        si += D16(map_width);
    }
    si = ssi; di = sdi; ds = sds;
}

// @lift 2ED8 near
/* tile ah straight onto the screen at screen row bx (row_ofs index, even rows), column cx.
   di is left after it. */
void cga_screen_tile(void)
{
    uint16_t sds = ds, ses = es, sbx = bx, scx = cx, ssi = si;
    ds = DATA_SEG;
    bx >>= 1;
    si = bx << 1;
    di = row_ofs(bx) - si;                          /* half the rows: one bank */
    cx <<= 2;
    di += cx;
    cx = 0xB800; es = cx;
    al = 0;
    ax >>= 2;
    si = ax + 0x190;
    for (cx = 8; cx; cx--) {
        movsw1(); movsw1();
        di += 0x1FFC;
        movsw1(); movsw1();
        flags_sub16(di, 0x1FB4);
        di -= 0x1FB4;
    }
    si = ssi; cx = scx; bx = sbx; es = ses; ds = sds;
}

// @lift 2F1D near
/* an energy bar straight onto the screen at row bx, column cx: dh of 32 units filled.
   di is left after it. */
void cga_screen_bar(void)
{
    uint16_t sds = ds, ses = es, sbx = bx, scx = cx, ssi = si;
    ds = DATA_SEG;
    bx >>= 1;
    si = bx << 1;
    di = row_ofs(bx) - si;
    cx <<= 2;
    di += cx;
    di++;
    cx = 0xB800; es = cx;
    cl = 0;
    SET8(es, di, cl); SET8(es, di + 1, cl);
    di += 0x1FB0;
    for (cx = 0x20; cx; cx--) {
        bx = 0;
        dh--;
        if (!(dh & 0x80)) bl = 0xFF;
        SET8(es, di, bl); SET8(es, di + 1, bl);
        SET8(es, di - 0x2000, bh); SET8(es, di - 0x1FFF, bh);
        flags_sub16(di, 0x50);
        di -= 0x50;
    }
    si = ssi; cx = scx; bx = sbx; es = ses; ds = sds;
}

// @lift 2F74 near
/* back to the first buffers, and draw the whole view into the shown one */
void cga_redraw(void)
{
    ax = buf_seg(0); DS16(page_show) = ax;
    ax = buf_seg(1); DS16(page_back) = ax;
    es = DS16(page_show);
    di = 0;
    bx = DS16(map_view);
    for (int row = 0; row < 0x0D; row++) {
        uint16_t rd = di, rb = bx;
        for (cx = 0x15; cx; cx--) {
            ah = DS8(bx);
            mm1_cga_draw_tile();
            bx++;
            di -= 0x53C;
        }
        bx = rb; di = rd;
        di += 0x540;
        flags_add16(bx, DS16(map_width));
        bx += DS16(map_width);
    }
}

// @lift 2FB0 near
/* clear the shown buffer to colour 1 and make it buf_seg(0) */
void cga_clear(void)
{
    uint16_t sds = ds;
    ds = DATA_SEG;
    ax = 0;
    D16(scroll_x) = ax;
    D16(scroll_y) = ax;
    es = buf_seg(0);
    D16(page_show) = es;
    ax = 0x5555;
    di = 0;
    cx = 0x2220;
    rep_stosw();
    set_cf(0); set_zf(1);
    ds = sds;
}

// @lift 2FD4 near
/* copy the shown buffer to the screen as it is (no scroll offset) */
void cga_present(void)
{
    uint16_t sds = ds, ssi = si, sdi = di;
    ds = buf_seg(0);
    ax = 0xB800; es = ax;
    si = 0; di = 0;
    for (cx = 0x60; cx; cx--) {
        dx = cx;
        cx = 0x28; rep_movsw();
        si += 4; di += 0x1FB0;
        cx = 0x28; rep_movsw();
        si += 4;
        flags_sub16(di, 0x2000);
        di -= 0x2000;
        cx = dx;
    }
    di = sdi; si = ssi; ds = sds;
}

// @lift 300B near
/* free the two buffers (cf on error) */
void cga_free(void)
{
    ah = 0x49; es = buf_seg(0); dos_int(0x21);
    if (get_cf()) return;
    ah = 0x49; es = buf_seg(1); dos_int(0x21);
}

// @lift 3020 near
/* set up CGA: mode 4, two buffers, the row offsets, the mirror table (pixel pairs) and the
   driver table. cf on error (no memory). */
void cga_init(void)
{
    ds = DATA_SEG;
    ax = 0x0004; dos_int(0x10);
    ah = 0x48; bx = 0x888; dos_int(0x21);
    if (get_cf()) return;
    buf_seg(0) = ax;
    ah = 0x48; bx = 0x888; dos_int(0x21);
    if (get_cf()) return;
    buf_seg(1) = ax;
    ax = 0;
    for (bx = 0; bx < 0xD0 * 2; bx += 2) { row_ofs(bx) = ax; ax += 0x54; }
    cx = 0;
    dl = 0;
    for (bx = 0; bx < 0x100; bx++) {
        uint8_t v = dl;
        ah = (uint8_t)(v >> 2 | v << 6) & 0xCC;
        al = (uint8_t)(v << 2 | v >> 6) & 0x33;
        al |= ah;
        V8(flip_table + bx) = al;
        dl++;
    }
    ax = buf_seg(0); D16(page_show) = ax;
    ax = buf_seg(1); D16(page_back) = ax;
    static const uint16_t table[][2] = {
        { drv_load_row, 0x2A46 }, { drv_prep_sprite, 0x2A92 }, { drv_load_tile, 0x2ADF },
        { drv_load_mask, 0x2B1E }, { drv_map_tile, 0x2B8A }, { drv_draw_tile, 0x2B4C },
        { drv_scroll, 0x2BB2 }, { drv_bar, 0x2CEE }, { drv_sprite, 0x2D46 },
        { drv_show, 0x2E4D }, { drv_anim_tiles, 0x2E99 }, { drv_screen_tile, 0x2ED8 },
        { drv_screen_bar, 0x2F1D }, { drv_redraw, 0x2F74 }, { drv_clear, 0x2FB0 },
        { drv_present, 0x2FD4 }, { drv_free, 0x300B },
    };
    for (unsigned i = 0; i < sizeof table / sizeof table[0]; i++) V16(table[i][0]) = table[i][1];
    ax = 0x300B;
    set_cf(0); set_zf(1);                           /* zf from the last inc dl */
}
