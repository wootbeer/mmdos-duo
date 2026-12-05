/* vdrv_ega.c - Mega Man's EGA (and VGA) video driver.
 *
 * Mode 0Dh with 336-pixel (42-byte) rows. Two pages in video memory, at 190h and 23B0h, and
 * the one shown moves (page_show, page_back) as the screen scrolls. Tiles are kept in video
 * memory past the pages (A000:67F0, 32 bytes a plane each) and drawn with latched copies (write
 * mode 1); their masks are in the data segment at the same offset, and the data segment also
 * holds a copy of the page's masks at the page's offsets, so sprites can go behind tiles.
 * Sprites are 5 bytes per 8 pixels (mask, then the 4 planes), with a copy shifted 4 pixels. */
#include "vdrv.h"

// @lift 195D near
/* a picture row (4 planes of 40 bytes in file_buf) to the page at row load_ptr; next row */
void ega_load_row(void)
{
    uint16_t sdi = di;
    ds = game_dseg; si = file_buf;
    es = DATA_SEG;
    di = D16(page_show) + load_ptr;
    es = 0xA000;
    dx = 0x3CE; ax = 0xFF08; outw(dx, ax);          /* all bits */
    dx = 0x3C4; ax = 0x0102; outw(dx, ax);          /* plane 0 */
    for (int plane = 0; plane < 4; plane++) {
        cx = 0x28;
        rep_movsb();
        di -= 0x28;
        if (plane < 3) { ah <<= 1; outw(dx, ax); }
    }
    ax = 0x0F02; outw(dx, ax);
    flags_add16(load_ptr, 0x2A);
    load_ptr += 0x2A;
    di = sdi;
}

// @lift 19BC near timed
/* a sprite just loaded at load_ptr (ds = its segment): add the copy shifted 4 pixels right
   after it (a row one unit wider, and a byte for its mirrored flag before it); load_ptr past it.
   (The time: the original's instructions, 12 a byte and some a row) */
void ega_prep_sprite(void)
{
    uint16_t sdi = di, ssi = si;
    spend(21 + load_rows_w * (57 + 60 * load_cols_w));
    si = load_ptr;
    di = load_units * 5 + si;
    DS8(di) = 0;                                    /* not mirrored */
    di++;
    dx = load_cols_w * 5;                           /* bytes per row */
    cx = load_rows_w;
    do {
        uint16_t rows = cx;
        for (int part = 0; part < 5; part++) {      /* mask and the 4 planes */
            bl = 0;
            for (cx = load_cols_w; cx; cx--) {
                ax = DS8(si) << 4;                  /* ah = left nibble, al = right one moved left */
                ah |= bl;
                bl = al;
                DS8(di) = ah;
                di += 5; si += 5;
            }
            DS8(di) = al;
            di -= dx; si -= dx;
            di++; si++;
        }
        di += dx; si += dx;
        flags_sub16(si, 5);
        si -= 5;
        cx = rows;
    } while (--cx);
    load_ptr = di;
    di = sdi; si = ssi;
}

// @lift 1A2F near
/* a tile (16x16, rows of 4 planes x 2 bytes in file_buf) into video memory at A000:67F0 + di;
   di moves on 32 */
void ega_load_tile(void)
{
    uint16_t last = 0;
    ds = game_dseg; si = file_buf;
    es = 0xA67F;
    dx = 0x3CE; ax = 0xFF08; outw(dx, ax);
    dx = 0x3C4; ax = 0x0102; outw(dx, ax);
    for (int plane = 0; plane < 4; plane++) {
        for (cx = 0x10; cx; cx--) {
            SET8(es, di, M8(ds, si)); si++; di++;
            SET8(es, di, M8(ds, si)); si++; di++;
            last = si;
            si += 6;
        }
        if (plane < 3) {
            si -= 0x7E; di -= 0x20;
            ah = 2 << plane; outw(dx, ax);
        }
    }
    flags_add16(last, 6);
    ax = 0x0F02; outw(dx, ax);
}

// @lift 1A92 near
/* a tile's mask (32 bytes in file_buf) to the data segment at 67F0 + di; di moves on 32 */
void ega_load_mask(void)
{
    ds = game_dseg; si = file_buf;
    ax = DATA_SEG; es = ax;
    di += ega_tile_masks;
    cx = 0x10;
    rep_movsw();
    flags_sub16(di, ega_tile_masks);
    di -= ega_tile_masks;
}

// @lift 1AAD near timed
/* draw tile ah at di in the page (es = A000, write mode 1, ds = data segment), and unless
   masking is off its mask into the data segment's copy. di moves down 16 rows, cx is kept (dx = cx).
   (The time: the original's instructions, 10 or 8 a row and 12) */
void mm1_ega_draw_tile(void)
{
    al = 0;
    ax >>= 3;
    si = ax + ega_tile_masks;
    dx = cx;
    int masked = !(DS8(vid_flags) & VF_NO_MASKING);
    spend(12 + 16 * (masked ? 10 : 8));
    for (cx = 0x10; cx; cx--) {
        if (masked) { ax = DS16(si); DS16(di) = ax; }
        al = M8(es, si); si++; SET8(es, di, al); di++;
        al = M8(es, si); si++; SET8(es, di, al); di++;
        flags_add16(di, 0x28);
        di += 0x28;
    }
    cx = dx;
}

// @lift 1AEF far
/* draw map tile ah at map column di, row bx into the back page */
void ega_map_tile(void)
{
    ds = DATA_SEG;
    si = 0xA000; es = si;
    di = (di - D16(scroll_tile_x)) * 2;
    bx = (bx - D16(scroll_tile_y)) << 5;
    di += row_ofs(bx);
    di += D16(page_back);
    ch = ah;
    dx = 0x3CE; ax = 0x0105; outw(dx, ax);          /* write mode 1 */
    ah = ch;
    mm1_ega_draw_tile();
    dx = 0x3CE; ax = 0x0005; outw(dx, ax);
}

// @lift 1B2C near timed
/* scroll the view bx pixels right and cx down. On crossing a tile, the page shown is copied
   one tile over into the back page (and the mask copy with it) and the new edge's tiles drawn.
   (The time: the original's instructions, counted on each path; the copies are rep movsb) */
void mm1_ega_scroll(void)
{
    uint16_t sds = ds, ses = es, ssi = si, sdi = di;
    ds = DATA_SEG;
    D8(scroll_dirs) = 0;
    D16(copy_src) = D16(page_show);
    D16(copy_dst) = D16(page_back);
    D16(copy_len) = 0x2220;
    si = 2; di = 0x2A0;                             /* a tile column, a tile row */
    scroll_track();
    spend(67 + scroll_track_insns(D8(scroll_dirs)) + D16(copy_len));
    dx = 0x3CE; ax = 0x0105; outw(dx, ax);
    si = D16(copy_src); di = D16(copy_dst); cx = D16(copy_len);
    uint16_t s0 = si, d0 = di, n0 = cx;
    ax = 0xA000; ds = ax; es = ax;
    rep_movsb();
    cx = n0; di = d0; si = s0;
    ax = DATA_SEG; ds = ax; es = ax;
    if (!(D8(vid_flags) & VF_NO_MASKING)) { spend(1 + cx); rep_movsb(); }
    es = 0xA000;
    bx = D16(map_pos); di = D16(page_back);
    if (D8(scroll_dirs) & 0x0C) {                   /* a row: top or bottom */
        spend(3 + 21 * 5);
        if (!(D8(scroll_dirs) & 8)) { bx += D16(map_bottom); di += 0x1F80; spend(2); }
        for (cx = 0x15; cx; cx--) {
            ah = D8(bx);
            mm1_ega_draw_tile();
            bx++;
            di -= 0x29E;
        }
    }
    bx = D16(map_pos); di = D16(page_back);
    if (D8(scroll_dirs) & 3) {                      /* a column: left or right */
        spend(3 + 13 * 4);
        if (!(D8(scroll_dirs) & 2)) { bx += 0x14; di += 0x28; spend(2); }
        for (cx = 0x0D; cx; cx--) {
            ah = D8(bx);
            mm1_ega_draw_tile();
            flags_add16(bx, D16(map_width));
            bx += D16(map_width);
        }
    } else {
        set_cf(0); set_zf(1);
    }
    dx = 0x3CE; ax = 0x0005; outw(dx, ax);
    di = sdi; si = ssi; es = ses; ds = sds;
}

// @lift 1C71 far
/* an energy bar at x byte di on the page shown: ch of its 32 units filled in colour cl,
   each unit a coloured line over a black one */
void ega_bar(void)
{
    uint16_t sds = ds, ses = es, ssi = si, sdi = di;
    ds = DATA_SEG; es = 0xA000;
    di += D16(page_show);
    bx = D16(scroll_row) * 2;
    di += row_ofs(bx);
    bx = 0x00FF;                                    /* bit masks of the two bytes */
    ax = D16(scroll_fine);
    if (al & 8) di++;
    if (al & 4) bx = 0xF00F;
    dx = 0x3CE;
    ax = 0x0F01; outw(dx, ax);                      /* set/reset on all planes */
    ax = 0; outw(dx, ax);                           /* black */
    ah = bl; al = 8; outw(dx, ax);
    ah = M8(es, di); SET8(es, di, al);
    di++;
    ah = bh; outw(dx, ax);
    ah = M8(es, di); SET8(es, di, al);
    di -= 0x2B;
    int cf = 0;
    for (si = 0x20; si; si--) {
        ax = 0;
        ch--;
        if (!(ch & 0x80)) ah = cl;
        outw(dx, ax);
        ah = bl; al = 8; outw(dx, ax);
        ah = M8(es, di); SET8(es, di, al);
        di++;
        ah = bh; outw(dx, ax);
        ah = M8(es, di); SET8(es, di, al);
        di -= 0x2A;
        ax = 0; outw(dx, ax);
        ah = bh; al = 8; outw(dx, ax);
        ah = M8(es, di); SET8(es, di, al);
        di--;
        ah = bl; outw(dx, ax);
        ah = M8(es, di); SET8(es, di, al);
        cf = di < 0x2A;
        di -= 0x2A;
    }
    ax = 1; outw(dx, ax);
    set_cf(cf); set_zf(1);
    di = sdi; si = ssi; es = ses; ds = sds;
}

// @lift 0000:8838 far timed
/* the blit of ega_sprite: spr_width columns by spr_rows rows from ds:si to the page at di,
   each column a mask byte and 4 planes. Masked (the usual), the mask is ANDed with the page's
   tile masks (cs = data segment here), so the sprite goes behind the tiles that have one.
   (The time: the original's instructions, 25 or 24 a byte, 4 a row and 25) */
void mm1_ega_blit_sprite(void)
{
    es = 0xA000;
    di += D16(page_show);
    bx = D16(spr_units);
    bl -= D8(spr_width);
    dx = bx;
    bx = bx * 4 + dx;
    D16(spr_src_skip) = bx;                         /* 5 bytes a unit */
    bx = 0x2A;
    bl -= D8(spr_width);
    D16(spr_dst_skip) = bx;
    dx = 0x3CE;
    cl = D8(spr_rows);
    int masked = !(D8(vid_flags) & (VF_NO_MASKING | VF_OPAQUE));
    spend(17 + (masked ? 8 : 7) + (cl ? cl : 256) * (4 + (masked ? 25 : 24) * (D8(spr_width) ? D8(spr_width) : 256)));
    do {
        ch = D8(spr_width);
        do {
            ah = DS8(si);
            if (masked) ah &= D8(di);
            al = 8; outw(dx, ax);                   /* bit mask: where the sprite shows */
            si++;
            al = M8(es, di);                        /* the latches keep the rest */
            dl = 0xC4;
            ax = 0x0102; outw(dx, ax);
            for (int plane = 0; plane < 4; plane++) {
                if (plane) { ah <<= 1; outw(dx, ax); }
                SET8(es, di, DS8(si));
                si++;
            }
            di++;
            dl = 0xCE;
        } while (--ch);
        si += D16(spr_src_skip);
        flags_add16(di, D16(spr_dst_skip));
        di += D16(spr_dst_skip);
    } while (--cx);
    dx = 0x3CE; ax = 0xFF08; outw(dx, ax);
    dx = 0x3C4; ax = 0x0F02; outw(dx, ax);
}

// @lift 1D0D near timed
/* draw the sprite of the descriptor at cs:bx (flags, sizes, x, screen row, frame, far pointer
   to the data): picks the copy shifted 4 pixels if needed, clips it to the screen's left and
   right, mirrors the data in place if it faces the wrong way, and blits it. bx kept.
   (The time: the original's instructions on each path) */
void ega_sprite(void)
{
    uint16_t sbx = bx, d = bx;
    spend(23 + 6 + 7 + 5);
    es = DATA_SEG;
    D8(vid_flags) |= V8(d);
    D8(spr_flags) = V8(d + 1);
    D8(spr_width) = V8(d + 2);
    D8(spr_rows) = V8(d + 3);
    D16(spr_units) = V16(d + 4);
    D16(spr_all_rows) = V16(d + 6);
    ax = V16(d + 8);
    D16(spr_size) = ax;
    cx = V16(d + 0x0A);                             /* x */
    di = V16(d + 0x0C);                             /* screen row (row_ofs index) */
    dx = V16(d + 0x0E);                             /* frame */
    si = V16(d + 0x10); ds = V16(d + 0x12);
    if (cl & 4) {                                   /* the copy shifted 4 pixels */
        spend(4);
        D16(spr_units)++;
        D8(spr_width)++;
        si += D16(spr_size) + 1;
    }
    al = DS8(si - 1);                               /* is the data mirrored now? */
    D8(spr_flags) ^= al;
    bx = si;
    di = row_ofs(di);
    if (dx) {
        spend(4 + 3 * dx);
        ax = D16(spr_units) * 5;
        do si += ax; while (--dx);
    }
    ax = D16(scroll_x) & 0xFFF0;
    cx = (int16_t)(cx - ax) >> 3;                   /* screen byte */
    if (cx & 0x8000) {                              /* off the left edge: cut */
        cx = -cx;
        int8_t width = (int8_t)D8(spr_width);
        D8(spr_width) -= cl;
        spend(3);
        if (!(width > (int8_t)cl)) { spend(1); goto done; }
        spend(5);
        si += cx * 5;
        cx = 0;
    }
    di += cx;
    ax = D8(spr_width) + cx - 0x2A;
    spend(6 + 2 + 1);
    if ((int16_t)ax > 0) { D8(spr_width) -= al; spend(1); }  /* off the right edge */
    if (D8(spr_flags) & 0x80) {                     /* mirror the data (all frames) */
        uint16_t s0 = si, d0 = di;
        DS8(bx - 1) = ~DS8(bx - 1);
        si = bx;
        di = D16(spr_units) * 5 - 5;
        dx = di;
        di += si;
        bx = flip_table;
        cx = D16(spr_all_rows);
        spend(13 + 2);
        do {
            spend(2 + 4);
            for (int part = 0; part < 5; part++) {
                uint16_t ps = si, pd = di;
                spend(2 + 5);
                do {
                    spend(11);
                    al = DS8(si); ah = DS8(di);
                    al = V8(bx + al);
                    uint8_t t = al; al = ah; ah = t;
                    al = V8(bx + al);
                    DS8(si) = al; DS8(di) = ah;
                    si += 5; di -= 5;
                } while (si <= di);
                di = pd + 1; si = ps + 1;
            }
            di += dx; si += dx;
        } while (--cx);
        di = d0; si = s0;
    }
    mm1_ega_blit_sprite();
done:
    di = DATA_SEG; ds = di;
    D8(vid_flags) &= ~VF_OPAQUE;
    set_cf(0); set_zf(D8(vid_flags) == 0);
    bx = sbx;
}

// @lift 1E3A near
/* show the page: display start and pixel panning from the scroll, set in the retrace.
   Returns bx = the other page (where the next frame is drawn). */
void ega_show(void)
{
    es = 0x40;
    bx = DS16(page_show);
    cx = DS16(scroll_fine);
    if (cl & 8) bx++;
    si = DS16(scroll_row) * 2;
    bx += row_ofs(si);
    cl &= 4;
    dx = M16(0x40, 0x63);                           /* the CRTC */
    dl += 6;
    set_if(0);
    dl -= 6;
    ah = bh; al = 0x0C; outw(dx, ax);
    ah = bl; al++; outw(dx, ax);
    set_if(1);
    dl += 6;
    wait_retrace();
    set_if(0);
    dx = 0x3C0;
    al = 0x33; outb(dx, al);                        /* horizontal panning */
    al = cl; outb(dx, al);
    set_if(1);
    bx = DS16(page_back) + 0x2220;
    flags_sub16(bx, 0x45D0);
    if (bx > 0x45D0) bx = 0x190;
}

// @lift 1E97 near
/* draw the animated tiles in view */
void ega_anim_tiles(void)
{
    uint16_t sds = ds, sdi = di, ssi = si;
    ds = DATA_SEG; es = 0xA000;
    dx = 0x3CE; ax = 0x0105; outw(dx, ax);
    di = D16(page_show);
    si = D16(map_view);
    bh = 0;
    for (int row = 0; row < 0x0D; row++) {
        uint16_t rs = si;
        for (cx = 0x15; cx; cx--) {
            bl = D8(si);
            al = D8((uint16_t)(bx + tile_attr));
            if (al & 0x30) draw_anim_tile();
            di += 2; si++;
        }
        si = rs;
        di += 0x276;
        flags_add16(si, D16(map_width));
        si += D16(map_width);
    }
    dx = 0x3CE; ax = 0x0005; outw(dx, ax);
    si = ssi; di = sdi; ds = sds;
}

/* the start of the back page as the screen routines see it (the page after the one drawn) */
static uint16_t ega_other_page(void)
{
    uint16_t p = D16(page_back) + 0x2220;
    return p > 0x45D0 ? 0x190 : p;
}

// @lift 1EE7 near
/* tile ah straight onto the screen page: screen row bx (row_ofs index), tile column cx.
   di is left after it. */
void ega_screen_tile(void)
{
    uint16_t sds = ds, ses = es, scx = cx, ssi = si;
    ds = DATA_SEG;
    di = ega_other_page();
    di += row_ofs(bx);
    cx <<= 1;
    di += cx;
    cx = 0xA000; ds = cx;
    al = 0;
    ax >>= 3;
    si = ax + ega_tile_masks;
    dx = 0x3CE; ax = 0x0105; outw(dx, ax);
    for (cx = 0x10; cx; cx--) {
        al = M8(ds, si); si++; SET8(ds, di, al); di++;
        al = M8(ds, si); si++; SET8(ds, di, al);
        flags_add16(di, 0x29);
        di += 0x29;
    }
    dx = 0x3CE; ax = 0x0005; outw(dx, ax);
    si = ssi; cx = scx; es = ses; ds = sds;
}

// @lift 1F3F near
/* an energy bar straight onto the screen page at row bx, column cx: dh of 32 units filled
   in colour dl. di is left after it. */
void ega_screen_bar(void)
{
    uint16_t sds = ds, ses = es, sbx = bx, scx = cx, ssi = si;
    ds = DATA_SEG;
    di = ega_other_page();
    di += row_ofs(bx);
    cx <<= 1;
    di += cx;
    cx = 0xA000; ds = cx;
    bx = dx;
    dx = 0x3CE;
    ax = 0x0F01; outw(dx, ax);
    ax = 0; outw(dx, ax);
    ax = 0x0F08; outw(dx, ax);
    ah = M8(ds, di); SET8(ds, di, al);
    di++;
    ah = 0xF0; outw(dx, ax);
    ah = M8(ds, di); SET8(ds, di, al);
    di -= 0x2B;
    for (cx = 0x20; cx; cx--) {
        ax = 0;
        bh--;
        if (!(bh & 0x80)) ah = bl;
        outw(dx, ax);
        ax = 0x0F08; outw(dx, ax);
        ah = M8(ds, di); SET8(ds, di, al);
        di++;
        ah = 0xF0; outw(dx, ax);
        ah = M8(ds, di); SET8(ds, di, al);
        di -= 0x2A;
        ax = 0; outw(dx, ax);
        ax = 0xF008; outw(dx, ax);
        ah = M8(ds, di); SET8(ds, di, al);
        di--;
        ah = 0x0F; outw(dx, ax);
        ah = M8(ds, di); SET8(ds, di, al);
        flags_sub16(di, 0x2A);
        di -= 0x2A;
    }
    ax = 1; outw(dx, ax);
    si = ssi; cx = scx; bx = sbx; es = ses; ds = sds;
}

// @lift 1FC8 near
/* back to the first pages, and draw the whole view into the one shown */
void ega_redraw(void)
{
    DS16(page_show) = 0x23B0;
    DS16(page_back) = 0x45D0;
    es = 0xA000;
    dx = 0x3CE; ax = 0x0105; outw(dx, ax);
    di = DS16(page_show);
    bx = DS16(map_view);
    for (int row = 0; row < 0x0D; row++) {
        uint16_t rd = di, rb = bx;
        for (cx = 0x15; cx; cx--) {
            ah = DS8(bx);
            mm1_ega_draw_tile();
            bx++;
            di -= 0x29E;
        }
        bx = rb; di = rd;
        di += 0x2A0;
        flags_add16(bx, DS16(map_width));
        bx += DS16(map_width);
    }
    dx = 0x3CE; ax = 0x0005; outw(dx, ax);
}

// @lift 2012 near
/* clear the screen to colour 9 and show the first page from its start */
void ega_clear(void)
{
    uint16_t sds = ds;
    ds = DATA_SEG; es = 0x40;
    ax = 0;
    D16(scroll_x) = ax;
    D16(scroll_y) = ax;
    bx = 0x190;
    D16(page_show) = bx;
    dx = M16(0x40, 0x63);
    dl += 6;
    set_if(0);
    dl -= 6;
    ah = bh; al = 0x0C; outw(dx, ax);
    ah = bl; al++; outw(dx, ax);
    set_if(1);
    dl += 6;
    wait_retrace();
    set_if(0);
    dx = 0x3C0;
    al = 0x33; outb(dx, al);
    al = 0; outb(dx, al);
    set_if(1);
    dx = 0x3CE;
    ax = 0x0F01; outw(dx, ax);
    ax = 0x0900; outw(dx, ax);                      /* set/reset colour 9 */
    es = 0xA000; di = 0x190;
    cx = 0x2220;
    rep_stosb();
    dx = 0x3CE; ax = 1; outw(dx, ax);
    set_cf(0); set_zf(1);
    ds = sds;
}

// @lift 2078 near
/* nothing to copy to the screen: the page is the screen */
void ega_present(void)
{
}

// @lift 2079 near
/* nothing to free */
void ega_free(void)
{
    set_cf(0);
}

// @lift 207B near
/* set up EGA: mode 0Dh, the palette, 42-byte rows, the vertical display end (BFh, 7Fh on a
   VGA), the row offsets, the mirror table and the driver table. cf clear. */
void mm1_ega_init(void)
{
    ds = DATA_SEG;
    ax = 0x000D; dos_int(0x10);
    ax = 0x1002; es = game_dseg; dx = ega_palette; dos_int(0x10);
    es = 0x40;
    set_if(0);
    bl = 0x2A;
    SET8(0x40, 0x4A, bl);                           /* BIOS: columns */
    al = M8(0x40, 0x84);
    ax = al * bl;
    SET16(0x40, 0x4C, ax);                          /* BIOS: page size */
    dx = M16(0x40, 0x63);
    ah = bl >> 1; al = 0x13; outw(dx, ax);          /* CRTC offset: 21 words a row */
    ax = 0xBF12;
    if (D8(vid_flags) & VF_VGA) ah = 0x7F;
    outw(dx, ax);                                   /* vertical display end */
    set_if(1);
    ax = 0;
    for (bx = 0; bx < 0xD0 * 2; bx += 2) { row_ofs(bx) = ax; ax += 0x2A; }
    cx = 0;
    ah = 0;
    for (bx = 0; bx < 0x100; bx++) {
        al = 0;
        for (int b = 0; b < 8; b++) if (ah & (1 << b)) al |= 0x80 >> b;
        V8(flip_table + bx) = al;
        ah++;
    }
    D16(page_show) = 0x23B0;
    D16(page_back) = 0x45D0;
    static const uint16_t table[][2] = {
        { drv_load_row, 0x195D }, { drv_prep_sprite, 0x19BC }, { drv_load_tile, 0x1A2F },
        { drv_load_mask, 0x1A92 }, { drv_map_tile, 0x1AEF }, { drv_draw_tile, 0x1AAD },
        { drv_scroll, 0x1B2C }, { drv_bar, 0x1C71 }, { drv_sprite, 0x1D0D },
        { drv_show, 0x1E3A }, { drv_anim_tiles, 0x1E97 }, { drv_screen_tile, 0x1EE7 },
        { drv_screen_bar, 0x1F3F }, { drv_redraw, 0x1FC8 }, { drv_clear, 0x2012 },
        { drv_present, 0x2078 }, { drv_free, 0x2079 },
    };
    for (unsigned i = 0; i < sizeof table / sizeof table[0]; i++) V16(table[i][0]) = table[i][1];
    ax = 0x2079;
    set_cf(0); set_zf(1);                           /* zf from the last inc ah */
}
