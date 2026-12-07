/* vdrv_cga.c - Mega Man's CGA video driver.
 *
 * Mode 4 (320x200, 4 colours). The game draws into two buffers it allocates (buf_seg(0) shown,
 * buf_seg(1) back), 84 bytes (336 pixels) a row, and copies the shown one to B800 each frame.
 * Each buffer has its tile masks 4440h bytes after the picture. Tiles are in the data segment
 * at 190h (64 bytes each) with their masks at 4190h. Only planes 0 and 1 of the pictures and
 * sprites are used. Sprites: a word of mask (2 bits a pixel) and a word of pixels per 8 pixels,
 * stored as mask high, pixels high, mask low, pixels low.
 *
 * Plain C: a function per operation (mm1_vdrv_cga at the end), then the routine for register
 * code. All the routines are reached through the game's table, so the wrappers are exact; this
 * driver leaves more of what came in (dx, ah) than the EGA one, and the wrappers keep it. */
#include "vdrv.h"
#include "../shared/vtap.h"

#define ROW             0x54            /* bytes a row */
#define TILE_ROWS       (16 * ROW)
#define PAGE_SIZE       0x4440          /* 208 rows; the tile masks follow */
#define TILE_BYTES      64
#define SCREEN_ROW      80              /* bytes of a row on the screen */
#define VIEW_COLS       21
#define VIEW_ROWS       13

static Mm1Screen *scr(void) { return mm1_screen(); }

/* 8 pixels of planes 0 and 1 as 2-bit pixels, the left ones high */
static uint16_t cga_pixels(uint8_t p0, uint8_t p1)
{
    uint16_t r = 0;
    for (int k = 7; k >= 0; k--) r = (uint16_t)(r << 2 | (p1 >> k & 1) << 1 | (p0 >> k & 1));
    return r;
}

/* ---- loading ---- */

/* a picture row (planes 0 and 1 of file_buf) to the shown buffer at load_ptr; next row */
static void cga_row_load(void)
{
    uint16_t buf = scr()->shown.mem, at = load_ptr;
    vtap_foreign(buf);
    for (int i = 0; i < 40; i++) {
        uint16_t px = cga_pixels(V8(file_buf + i), V8(file_buf + 40 + i));
        SET8(buf, at++, (uint8_t)(px >> 8));
        SET8(buf, at++, (uint8_t)px);
    }
    load_ptr += ROW;
}

#if GAME_LIFT
// @lift 2A46 near plain=cga_row_load
/* di kept; dx, al what the original's rotates through the carry leave */
void cga_load_row(void)
{
    uint16_t at = load_ptr;
    cga_row_load();
    int c = 0;
    uint8_t p0 = 0, p1 = 0, a = (uint8_t)DATA_SEG;
    for (int i = 0; i < 40; i++) {
        p0 = V8(file_buf + i); p1 = V8(file_buf + 40 + i);
        for (int k = 0; k < 8; k++) { p1 = rcl8(p1, &c); a = rcl8(a, &c); p0 = rcl8(p0, &c); a = rcl8(a, &c); }
    }
    dl = p0; dh = p1; al = a; ah = DATA_SEG >> 8;
    ds = game_dseg; si = file_buf + 40; bx = file_buf + 80;
    es = scr()->shown.mem; cx = 0;
    flags_add16(at, ROW);
}
#endif /* GAME_LIFT */

/* a sprite just loaded at seg:load_ptr to the CGA format, in place: 5 bytes per 8 pixels become
   4 (inverted mask pairs, then planes 0 and 1 as pairs, high bytes first). load_ptr past it.
   (The time: the original's instructions, 90 a unit and 12) */
static void cga_sprite_prep(uint16_t seg)
{
    uint16_t n = load_units;
    vtap_sprite_units(seg, load_ptr, load_cols_w, load_rows_w);
    spend(12 + 90 * (n ? n : 0x10000));
    uint16_t src = load_ptr, dst = src;
    SET8(seg, (uint16_t)(src - 5), (uint8_t)(M8(seg, (uint16_t)(src - 5)) << 1));   /* the header's cols: now bytes a row */
    do {
        uint16_t mask = (uint16_t)~mask_pairs(M8(seg, src));
        uint16_t px = cga_pixels(M8(seg, (uint16_t)(src + 1)), M8(seg, (uint16_t)(src + 2)));
        src += 5;
        SET8(seg, dst++, (uint8_t)(mask >> 8));
        SET8(seg, dst++, (uint8_t)(px >> 8));
        SET8(seg, dst++, (uint8_t)mask);
        SET8(seg, dst++, (uint8_t)px);
    } while (--n);
    load_ptr = dst;
}

#if GAME_LIFT
// @lift 2A92 near timed plain=cga_sprite_prep
/* ds = the sprite's segment; si, di kept; bx, ax the last unit's mask and pixels */
void cga_prep_sprite(void)
{
    cga_sprite_prep(ds);
    uint16_t last = (uint16_t)(load_ptr - 4);
    bh = M8(ds, last); ah = M8(ds, (uint16_t)(last + 1));
    bl = M8(ds, (uint16_t)(last + 2)); al = M8(ds, (uint16_t)(last + 3));
    cx = 0; dx = 0;
    set_cf(0); set_zf(load_ptr == 0);
}
#endif /* GAME_LIFT */

/* a tile from file_buf (rows of planes 0 and 1, 2 bytes each) to the data segment at 190h + at */
static uint16_t cga_tile_load(uint16_t at)
{
    vtap_tile_planar(at / TILE_BYTES, &V8(file_buf));
    for (int r = 0; r < 16; r++) {
        uint16_t p0 = (uint16_t)(V8(file_buf + r * 8) << 8 | V8(file_buf + r * 8 + 1));
        uint16_t p1 = (uint16_t)(V8(file_buf + r * 8 + 2) << 8 | V8(file_buf + r * 8 + 3));
        uint16_t lo = cga_pixels((uint8_t)p0, (uint8_t)p1), hi = cga_pixels((uint8_t)(p0 >> 8), (uint8_t)(p1 >> 8));
        uint16_t to = (uint16_t)(cga_tiles + at + r * 4);
        D8(to) = (uint8_t)(hi >> 8); D8((uint16_t)(to + 1)) = (uint8_t)hi;
        D8((uint16_t)(to + 2)) = (uint8_t)(lo >> 8); D8((uint16_t)(to + 3)) = (uint8_t)lo;
    }
    return (uint16_t)(at + TILE_BYTES);
}

#if GAME_LIFT
// @lift 2ADF near plain=cga_tile_load
/* di = where; moves on 64. bx, dx, al: what the rotates through the carry leave */
void cga_load_tile(void)
{
    uint16_t at = di;
    di = cga_tile_load(at);
    int c = (uint32_t)at + cga_tiles > 0xFFFF;
    uint16_t p0 = 0, p1 = 0;
    uint8_t a = 0;
    for (int r = 0; r < 16; r++) {
        p0 = (uint16_t)(V8(file_buf + r * 8) << 8 | V8(file_buf + r * 8 + 1));
        p1 = (uint16_t)(V8(file_buf + r * 8 + 2) << 8 | V8(file_buf + r * 8 + 3));
        a = (uint8_t)p1;
        for (int k = 0; k < 16; k++) { p1 = rcl16(p1, &c); a = rcl8(a, &c); p0 = rcl16(p0, &c); a = rcl8(a, &c); }
        c = (uint32_t)(file_buf + r * 8 + 4) + 4 > 0xFFFF;
    }
    bx = p1; dx = p0; al = a; ah = V8(file_buf + 15 * 8 + 2);
    ds = game_dseg; si = file_buf + 16 * 8;
    es = DATA_SEG; cx = 0;
    flags_sub16((uint16_t)(di + cga_tiles), cga_tiles);
}
#endif /* GAME_LIFT */

/* a tile's mask from file_buf to the data segment at 4190h + at, as bit pairs */
static uint16_t cga_mask_load(uint16_t at)
{
    vtap_tile_mask(at / TILE_BYTES, &V8(file_buf));
    for (int i = 0; i < 32; i++) {
        uint16_t m = mask_pairs(V8(file_buf + i)), to = (uint16_t)(cga_tile_masks + at + 2 * i);
        D8(to) = (uint8_t)(m >> 8); D8((uint16_t)(to + 1)) = (uint8_t)m;
    }
    return (uint16_t)(at + TILE_BYTES);
}

#if GAME_LIFT
// @lift 2B1E near plain=cga_mask_load
/* di = where; moves on 64 */
void cga_load_mask(void)
{
    di = cga_mask_load(di);
    ds = game_dseg; si = file_buf + 32;
    es = DATA_SEG; bl = 0;
    ax = swap16(mask_pairs(V8(file_buf + 31)));
    cx = 0;
    flags_sub16((uint16_t)(di + cga_tile_masks), cga_tile_masks);
}
#endif /* GAME_LIFT */

/* ---- tiles ---- */

/* draw tile at at in the buffer buf, and unless masking is off its mask into the buffer's
   masks. (The time: the original's instructions, 8 or 4 a row and 11) */
static void cga_tile_draw(uint16_t buf, uint8_t tile, uint16_t at)
{
    uint16_t src = (uint16_t)(tile * TILE_BYTES + cga_tiles);
    int masked = !(scr()->vflags & VF_NO_MASKING);
    uint16_t at0 = at;
    spend(11 + 16 * (masked ? 8 : 4));
    for (int r = 0; r < 16; r++, src += 4, at += ROW) {
        if (masked) {
            SET16(buf, (uint16_t)(at + PAGE_SIZE), D16((uint16_t)(src + 0x4000)));
            SET16(buf, (uint16_t)(at + PAGE_SIZE + 2), D16((uint16_t)(src + 0x4002)));
        }
        for (int i = 0; i < 4; i++) SET8(buf, (uint16_t)(at + i), D8((uint16_t)(src + i)));
    }
    vtap_tile(buf, at0, tile, masked);
}

#if GAME_LIFT
/* what drawing a tile leaves in ax: its mask's last word, or (no masking) the tile * 64 */
static uint16_t cga_draw_ax(uint8_t tile)
{
    uint16_t src = (uint16_t)(tile * TILE_BYTES + cga_tiles);
    if (scr()->vflags & VF_NO_MASKING) return (uint16_t)(tile * TILE_BYTES);
    return D16((uint16_t)(src + 60 + 0x4002));
}

/* the registers after drawing tile at at (cx kept, in dx too) */
static void cga_tile_regs(uint8_t tile, uint16_t at)
{
    ax = cga_draw_ax(tile);
    si = (uint16_t)(tile * TILE_BYTES + cga_tiles + TILE_BYTES);
    dx = cx;
    di = (uint16_t)(at + TILE_ROWS);
    flags_add16((uint16_t)(at + 15 * ROW + 4), ROW - 4);
}

// @lift 2B4C near timed plain=cga_tile_draw
/* tile ah at di in the buffer at es (ds = data segment); di moves down 16 rows, cx kept (dx = cx) */
void mm1_cga_draw_tile(void)
{
    uint8_t tile = ah;
    uint16_t at = di;
    cga_tile_draw(es, tile, at);
    cga_tile_regs(tile, at);
}
#endif /* GAME_LIFT */

/* where map column col, row row is in the back buffer */
static uint16_t cga_map_at(uint16_t col, uint16_t row)
{
    const Mm1Page *b = &scr()->back;
    return (uint16_t)((col - b->col) * 4 + vid_row((uint16_t)((row - b->row) * 16)));
}

/* draw map tile tile at map column col, row row into the back buffer */
static void cga_map_tile_draw(uint8_t tile, uint16_t col, uint16_t row)
{
    cga_tile_draw(scr()->back.mem, tile, cga_map_at(col, row));
}

#if GAME_LIFT
// @lift 2B8A far plain=cga_map_tile_draw
/* ah = the tile, di = map column, bx = row; cx kept (in dx too) */
void cga_map_tile(void)
{
    uint8_t tile = ah;
    uint16_t col = di, row = bx, at = cga_map_at(col, row);
    cga_map_tile_draw(tile, col, row);
    ds = DATA_SEG; es = scr()->back.mem;
    bx = (uint16_t)((uint16_t)(row - scr()->back.row) << 5);
    cga_tile_regs(tile, at);
}
#endif /* GAME_LIFT */

/* ---- scrolling ---- */

/* scroll the view right and down by so many pixels (see ega_scroll_by): copy the shown buffer
   one tile over into the back one (and its masks), and draw the new edge. (The time: the
   original's instructions, counted on each path; the copies are rep movsb) */
static void cga_scroll_by(int16_t right, int16_t down)
{
    Mm1Screen *s = scr();
    s->edges = 0;
    s->copy_from = 0;
    s->copy_to = 0;
    s->copy_count = PAGE_SIZE;
    vdrv_scroll_track(right, down, 4, TILE_ROWS);
    spend(51 + scroll_track_insns(s->edges) + s->copy_count);
    vid_copy(s->shown.mem, s->copy_from, s->back.mem, s->copy_to, s->copy_count);
    vtap_copy(s->shown.mem, s->back.mem, (s->edges & 1) ? 1 : (s->edges & 2) ? -1 : 0,
              (s->edges & 4) ? 1 : (s->edges & 8) ? -1 : 0, !(s->vflags & VF_NO_MASKING));
    if (!(s->vflags & VF_NO_MASKING)) {
        spend(8 + s->copy_count);
        vid_copy(s->shown.mem, (uint16_t)(s->copy_from + PAGE_SIZE), s->back.mem, (uint16_t)(s->copy_to + PAGE_SIZE), s->copy_count);
    }
    uint16_t map = s->back.map_at, at = 0;
    if (s->edges & 0x0C) {                          /* a row: top or bottom */
        spend(3 + VIEW_COLS * 5);
        if (!(s->edges & 8)) { map += s->below; at += 12 * TILE_ROWS; spend(2); }
        for (int c = 0; c < VIEW_COLS; c++) cga_tile_draw(s->back.mem, D8((uint16_t)(map + c)), (uint16_t)(at + 4 * c));
    }
    map = s->back.map_at; at = 0;
    if (s->edges & 3) {                             /* a column: left or right */
        spend(3 + VIEW_ROWS * 4);
        if (!(s->edges & 2)) { map += VIEW_COLS - 1; at += 4 * (VIEW_COLS - 1); spend(2); }
        for (int r = 0; r < VIEW_ROWS; r++, map += s->width) cga_tile_draw(s->back.mem, D8(map), (uint16_t)(at + r * TILE_ROWS));
    }
}

#if GAME_LIFT
// @lift 2BB2 near timed plain=cga_scroll_by
/* bx = pixels right, cx = down; ds, es, si, di kept; bx as ega's; ax, dx what the last tile
   drawn left (else the data segment and the map's width) */
void mm1_cga_scroll(void)
{
    cga_scroll_by((int16_t)bx, (int16_t)cx);
    const Mm1Screen *s = scr();
    uint16_t map = s->back.map_at;
    int drew = 1;
    if (s->edges & 3) map += (uint16_t)((s->edges & 2 ? 0 : VIEW_COLS - 1) + (VIEW_ROWS - 1) * s->width);
    else if (s->edges & 0x0C) map += (uint16_t)((s->edges & 8 ? 0 : s->below) + VIEW_COLS - 1);
    else drew = 0;
    ax = drew ? cga_draw_ax(D8(map)) : DATA_SEG;
    dx = drew ? 1 : s->width;
    bx = s->back.map_at;
    if (s->edges & 3) {
        bx = map;
        flags_add16(bx, s->width);
        bx += s->width;
    } else {
        set_cf(0); set_zf(1);
    }
    cx = 0;
}
#endif /* GAME_LIFT */

/* ---- energy bars ---- */

/* where an energy bar at x (8 pixels a unit) starts in the shown buffer */
static uint16_t cga_bar_at(uint16_t x)
{
    const Mm1Screen *s = scr();
    return (uint16_t)((x << 1) + vid_row(s->shown.fine_y) + ((s->shown.fine_x >> 2) & 3));
}

/* an energy bar at x in the shown buffer: filled of 32 units (colour 3: the colour is not used) */
static void cga_bar_draw(uint16_t x, uint8_t filled, uint8_t colour)
{
    (void)colour;
    uint16_t buf = scr()->shown.mem, at = cga_bar_at(x);
    if (VTAP_ON) {
        VtEvent e = { 0 };
        e.op = VT_BAR; e.page = buf; e.x = at % ROW * 4; e.y = at / ROW; e.units = filled; e.colour = 3;
        vtap(&e);
    }
    SET8(buf, at, 0);
    SET8(buf, (uint16_t)(at + 1), 0);
    at -= ROW;
    for (int k = 0; k < 32; k++, at -= 2 * ROW) {
        filled--;
        uint8_t v = (filled & 0x80) ? 0 : 0xFF;
        SET8(buf, at, v); SET8(buf, (uint16_t)(at - ROW), 0);
        SET8(buf, (uint16_t)(at + 1), v); SET8(buf, (uint16_t)(at + 1 - ROW), 0);
    }
}

#if GAME_LIFT
// @lift 2CEE far plain=cga_bar_draw
/* di = x, ch = units filled; ds, es, si, di, dx kept */
void cga_bar(void)
{
    uint16_t at = cga_bar_at(di);
    cga_bar_draw(di, ch, cl);
    ax = (scr()->shown.fine_x >> 2) & 3;
    ch -= 32; cl = 0;
    bx = (ch & 0x80) ? 0 : 0x00FF;
    set_cf((uint16_t)(at - ROW - 31 * 2 * ROW + 1) < 2 * ROW + 1); set_zf(1);
}
#endif /* GAME_LIFT */

/* ---- sprites ---- */

/* blit the sprite being drawn (spr: cols bytes by rows) from seg:src (mask byte, pixel byte) to
   buffer buf at at. Masked, the buffer's tile masks keep the sprite behind tiles.
   (The time: the original's instructions, 13 or 9 a byte, 4 a row and 13 or 12) */
static void cga_sprite_blit(uint16_t seg, uint16_t src, uint16_t buf, uint16_t at)
{
    Mm1Screen *s = scr();
    Mm1SpriteDraw *d = &s->spr;
    d->src_skip = (uint16_t)(((d->units & 0xFF00) | (uint8_t)(d->units - d->cols)) << 1);
    d->dst_skip = (uint8_t)(ROW - d->cols);
    int masked = !(s->vflags & (VF_NO_MASKING | VF_OPAQUE));
    int cols = d->cols ? d->cols : 256, rows = d->rows ? d->rows : 256;
    spend((masked ? 13 : 12) + rows * (4 + (masked ? 13 : 9) * cols));
    uint16_t n = d->rows;
    do {
        for (int c = 0; c < cols; c++, src += 2, at++) {
            uint8_t v;
            if (masked) {
                uint8_t tm = M8(buf, (uint16_t)(PAGE_SIZE + at));
                v = (uint8_t)(((uint8_t)~tm | M8(seg, src)) & M8(buf, at));
                v |= tm & M8(seg, (uint16_t)(src + 1));
            } else {
                v = (uint8_t)((M8(seg, src) & M8(buf, at)) | M8(seg, (uint16_t)(src + 1)));
            }
            SET8(buf, at, v);
        }
        src += d->src_skip;
        at += d->dst_skip;
    } while (--n);
}

#if GAME_LIFT
/* what the blit leaves, from where it started (es = buf); ah as it was, unless masked */
static void cga_blit_regs(uint16_t seg, uint16_t src, uint16_t buf, uint16_t at, int masked)
{
    const Mm1Screen *s = scr();
    const Mm1SpriteDraw *d = &s->spr;
    uint16_t rows = d->rows ? d->rows : 0x100, cols = d->cols ? d->cols : 0x100;
    si = (uint16_t)(src + rows * (cols * 2 + d->src_skip));
    di = (uint16_t)(at + rows * (cols + d->dst_skip));
    uint16_t last = (uint16_t)(di - d->dst_skip - 1), lsrc = (uint16_t)(si - d->src_skip - 2);
    al = M8(buf, last);
    if (masked) ah = M8(buf, (uint16_t)(PAGE_SIZE + last)) & M8(seg, (uint16_t)(lsrc + 1));
    bx = PAGE_SIZE; cx = 0;
    flags_add16((uint16_t)(di - d->dst_skip), d->dst_skip);
}

// @lift 0000:8976 far timed plain=cga_sprite_blit
/* ds:si = the data, es:di = where, cl = rows (ch = 0) */
void cga_blit_sprite(void)
{
    uint16_t src = si, at = di;
    cga_sprite_blit(ds, src, es, at);
    cga_blit_regs(ds, src, es, at, !(scr()->vflags & (VF_NO_MASKING | VF_OPAQUE)));
}
#endif /* GAME_LIFT */

/* draw sprite queue entry q (see ega_sprite_draw) into the shown buffer.
   (The time: the original's instructions on each path) */
static VdrvSprite cga_sprite_draw(const Mm1Sprite *q)
{
    Mm1Screen *s = scr();
    Mm1SpriteDraw *d = &s->spr;
    VdrvSprite r = { 0 };
    spend(27 + 6 + 5);
    s->vflags |= q->mode;
    d->mirror = q->facing;
    d->cols = q->units;
    d->rows = q->rows;
    d->units = q->all_units;
    d->all_rows = q->all_rows;
    d->size = q->size;
    uint16_t seg = q->data_seg, src = q->data, skip = q->skip;
    d->mirror ^= M8(seg, (uint16_t)(src - 1));
    uint16_t base = src, at = V16((uint16_t)(0x13C8 + q->line));
    if (skip) {
        spend(2 + 3 * skip);
        src += (uint16_t)(skip * d->units * 2);
    }
    int16_t col = (int16_t)(q->x - (s->shown.x & 0xFFF0)) >> 2;  /* screen byte */
    if (col < 0) {
        uint16_t cut = (uint16_t)-col;
        int8_t width = (int8_t)d->cols;
        d->cols -= (uint8_t)cut;
        spend(3);
        if (!(width > (int8_t)(uint8_t)cut)) { spend(1); r.cut = cut; r.src = src; goto done; }
        spend(3);
        src += cut * 2;
        col = 0;
    }
    at += (uint16_t)col;
    uint16_t over = (uint16_t)(d->cols + col - ROW);
    spend(6 + 2 + 2);
    if ((int16_t)over > 0) { d->cols -= (uint8_t)over; spend(1); }
    if (d->mirror & SPR_MIRROR) {                   /* mirror: reverse the bytes and their pixels */
        r.mirrored = 1;
        vdrv_mirror(seg, base, d->units, d->all_rows, 2, 11 + 2, 2 + 4, 2 + 5, 11);
    }
    r.drawn = 1; r.src = src; r.at = at; r.over = over;
    r.masked = !(s->vflags & (VF_NO_MASKING | VF_OPAQUE));
    cga_sprite_blit(seg, src, s->shown.mem, at);
    if (VTAP_ON) {
        VtEvent e = { 0 };
        e.op = VT_SPRITE; e.page = s->shown.mem; e.key = (uint32_t)seg << 16 | q->data;
        e.x = (int16_t)(q->x - (s->shown.x & 0xFFF0)) & ~3; e.y = q->line / 2; e.skip = q->skip; e.rows = d->rows;
        e.mx = q->x; e.sx = s->shown.x & 0xFFF0;
        e.flags = ((q->facing & SPR_MIRROR) ? VT_F_MIRROR : 0) | (r.masked ? VT_F_MASK : 0);
        vtap(&e);
    }
done:
    s->vflags &= ~VF_OPAQUE;
    return r;
}

#if GAME_LIFT
// @lift 2D46 near timed plain=cga_sprite_draw
/* bx = the queue entry (code segment), kept. Leaves ds = di = data segment, zf if no flags
   are left; unmasked, ah is what came before the blit (the mirroring's last byte, or the
   right edge test's) */
void cga_sprite(void)
{
    uint16_t sbx = bx;
    const Mm1Sprite *q = mm1_sprite_at(bx);
    uint16_t seg = q->data_seg;
    VdrvSprite r = cga_sprite_draw(q);
    const Mm1SpriteDraw *d = &scr()->spr;
    if (r.drawn) {
        dx = 0;
        ah = (uint8_t)(r.over >> 8);
        if (r.mirrored) {                           /* the last byte the mirroring wrote */
            uint16_t len = (uint16_t)(d->units * 2 - 2);
            uint16_t rows = d->all_rows, base = q->data;
            uint16_t lo = (uint16_t)(base + (uint16_t)(rows - 1) * (uint16_t)(len + 2));
            ah = M8(seg, (uint16_t)(lo + len + 1 - 2 * (len / 4)));
            dx = len;
        }
        es = scr()->shown.mem;
        cga_blit_regs(seg, r.src, es, r.at, r.masked);
    } else {
        es = DATA_SEG; si = r.src; cx = r.cut; dx = 0;
        ax = scr()->shown.x & 0xFFF0;
    }
    di = DATA_SEG; ds = di;
    bx = sbx;
    set_cf(0); set_zf(scr()->vflags == 0);
}
#endif /* GAME_LIFT */

/* ---- the screen ---- */

/* the shown buffer from offset src to the screen (192 rows, the two banks), timed or not */
static void cga_copy_screen(uint16_t buf, uint16_t src, int timed)
{
    uint16_t at = 0;
    if (VTAP_ON) vtap_show(buf, src % ROW * 4, src / ROW, 0, scr()->shown.x, scr()->shown.y);
    for (int r = 0; r < 96; r++, src += 2 * (SCREEN_ROW + 4), at += SCREEN_ROW) {
        if (timed) spend(2);
        vid_copy(buf, src, VSEG_CGA, at, SCREEN_ROW);
        vtap_rows(2 * r + 1);
        if (timed) spend(41 + 3);                   /* rep movsw, add, add, mov */
        vid_copy(buf, (uint16_t)(src + SCREEN_ROW + 4), VSEG_CGA, (uint16_t)(at + CGA_BANK), SCREEN_ROW);
        vtap_rows(2 * r + 2);
        if (timed) spend(41 + 4);                   /* rep movsw, add, sub, mov, loop */
    }
}

/* the scroll's offset into the shown buffer */
static uint16_t cga_view_at(void)
{
    const Mm1Screen *s = scr();
    return (uint16_t)(((s->shown.fine_x >> 2) & 3) + vid_row(s->shown.fine_y));
}

/* show the frame: the shown buffer from the scroll's offset to B800. Returns the shown buffer.
   (The time: the original's instructions, charged row by row after each copy, so a frame that
   ends during the copy shows what the original's would) */
static uint16_t cga_page_show(void)
{
    spend(12);
    cga_copy_screen(scr()->shown.mem, cga_view_at(), 1);
    spend(4);
    return scr()->shown.mem;
}

#if GAME_LIFT
/* the registers after copying 192 rows from src to the screen */
static void cga_copy_regs(uint16_t src)
{
    si = (uint16_t)(src + 96 * 2 * (SCREEN_ROW + 4));
    es = VSEG_CGA;
    di = 96 * SCREEN_ROW;
    cx = 0; dx = 1;
    flags_sub16(96 * SCREEN_ROW + CGA_BANK, CGA_BANK);
}

// @lift 2E4D near timed plain=cga_page_show
/* returns ds = data segment, bx = the shown buffer */
void cga_show(void)
{
    uint16_t src = cga_view_at();
    bx = cga_page_show();
    cga_copy_regs(src);
    ax = DATA_SEG; ds = ax;
}
#endif /* GAME_LIFT */

/* draw the animated tiles in view into the shown buffer */
static void cga_anim_draw(void)
{
    vdrv_anim_view(scr()->shown.mem, 0, 4, TILE_ROWS - 4 * VIEW_COLS);
}

#if GAME_LIFT
// @lift 2E99 near plain=cga_anim_draw
/* ds, si, di kept; bl = the last tile in view; ax, dx what the last animated tiles left */
void cga_anim_tiles(void)
{
    uint16_t sds = ds, sdi = di, ssi = si, sdx = dx;
    const Mm1Screen *s = scr();
    uint16_t last = (uint16_t)(s->shown.map_at + (VIEW_ROWS - 1) * s->width);
    cga_anim_draw();
    vdrv_anim_regs(DATA_SEG, sdx, cga_draw_ax, 1, 0);
    es = s->shown.mem;
    bx = D8((uint16_t)(last + VIEW_COLS - 1));
    cx = 0;
    flags_add16(last, s->width);
    si = ssi; di = sdi; ds = sds;
}
#endif /* GAME_LIFT */

/* where screen row line / 4 (rows two at a time: one bank), tile column col is on the screen */
static uint16_t cga_screen_at(uint16_t line, uint16_t col)
{
    uint16_t half = line >> 1;
    return (uint16_t)(V16((uint16_t)(0x13C8 + half)) - (half << 1) + (col << 2));
}

/* tile straight onto the screen at screen row line / 2 (an even row), tile column col */
static void cga_screen_tile_put(uint8_t tile, uint16_t line, uint16_t col)
{
    uint16_t at = cga_screen_at(line, col), src = (uint16_t)(tile * TILE_BYTES + cga_tiles);
    vtap_foreign(VT_SCREEN);
    for (int r = 0; r < 8; r++, src += 8, at += SCREEN_ROW) {     /* two rows: one in each bank */
        for (int i = 0; i < 4; i++) SET8(VSEG_CGA, (uint16_t)(at + i), D8((uint16_t)(src + i)));
        for (int i = 0; i < 4; i++) SET8(VSEG_CGA, (uint16_t)(at + CGA_BANK + i), D8((uint16_t)(src + 4 + i)));
    }
}

#if GAME_LIFT
// @lift 2ED8 near plain=cga_screen_tile_put
/* ah = the tile, bx = screen row (row_ofs index), cx = tile column; di is left after it */
void cga_screen_tile(void)
{
    uint16_t at = cga_screen_at(bx, cx);
    uint8_t tile = ah;
    cga_screen_tile_put(tile, bx, cx);
    ax = (uint16_t)(tile * TILE_BYTES);
    di = (uint16_t)(at + 8 * SCREEN_ROW);
    flags_sub16((uint16_t)(at + 7 * SCREEN_ROW + CGA_BANK + 4), CGA_BANK - SCREEN_ROW + 4);
}
#endif /* GAME_LIFT */

/* an energy bar straight onto the screen at screen row line / 2, column col: filled of 32 units */
static void cga_screen_bar_put(uint16_t line, uint16_t col, uint8_t filled, uint8_t colour)
{
    (void)colour;
    uint16_t at = (uint16_t)(cga_screen_at(line, col) + 1);
    vtap_foreign(VT_SCREEN);
    SET8(VSEG_CGA, at, 0);
    SET8(VSEG_CGA, (uint16_t)(at + 1), 0);
    at += CGA_BANK - SCREEN_ROW;
    for (int k = 0; k < 32; k++, at -= SCREEN_ROW) {
        filled--;
        uint8_t v = (filled & 0x80) ? 0 : 0xFF;
        SET8(VSEG_CGA, at, v); SET8(VSEG_CGA, (uint16_t)(at + 1), v);
        SET8(VSEG_CGA, (uint16_t)(at - CGA_BANK), 0); SET8(VSEG_CGA, (uint16_t)(at - CGA_BANK + 1), 0);
    }
}

#if GAME_LIFT
// @lift 2F1D near plain=cga_screen_bar_put
/* bx = screen row, cx = column, dh = units filled; di is left after it (dh less 32) */
void cga_screen_bar(void)
{
    uint16_t at = (uint16_t)(cga_screen_at(bx, cx) + 1);
    cga_screen_bar_put(bx, cx, dh, dl);
    dh -= 32;
    di = (uint16_t)(at + CGA_BANK - SCREEN_ROW - 32 * SCREEN_ROW);
    flags_sub16((uint16_t)(di + SCREEN_ROW), SCREEN_ROW);
}
#endif /* GAME_LIFT */

/* back to the first buffers, and draw the whole view into the shown one */
static void cga_view_redraw(void)
{
    Mm1Screen *s = scr();
    s->shown.mem = buf_seg(0);
    s->back.mem = buf_seg(1);
    uint16_t at = 0, map = s->shown.map_at;
    for (int r = 0; r < VIEW_ROWS; r++, at += TILE_ROWS, map += s->width)
        for (int c = 0; c < VIEW_COLS; c++) cga_tile_draw(s->shown.mem, D8((uint16_t)(map + c)), (uint16_t)(at + 4 * c));
}

#if GAME_LIFT
// @lift 2F74 near plain=cga_view_redraw
void cga_redraw(void)
{
    const Mm1Screen *s = scr();
    cga_view_redraw();
    uint16_t last = (uint16_t)(s->shown.map_at + (VIEW_ROWS - 1) * s->width);
    uint8_t tile = D8((uint16_t)(last + VIEW_COLS - 1));
    ax = cga_draw_ax(tile); dx = 1;
    es = s->shown.mem;
    di = VIEW_ROWS * TILE_ROWS;
    bx = (uint16_t)(last + s->width);
    si = (uint16_t)(tile * TILE_BYTES + cga_tiles + TILE_BYTES);
    cx = 0;
    flags_add16(last, s->width);
}
#endif /* GAME_LIFT */

/* clear the shown buffer to colour 1 and make it buf_seg(0) */
static void cga_screen_clear(void)
{
    Mm1Screen *s = scr();
    s->shown.x = 0;
    s->shown.y = 0;
    s->shown.mem = buf_seg(0);
    vtap_foreign(s->shown.mem);
    for (uint16_t at = 0; at < PAGE_SIZE; at++) SET8(s->shown.mem, at, 0x55);
}

#if GAME_LIFT
// @lift 2FB0 near plain=cga_screen_clear
void cga_clear(void)
{
    cga_screen_clear();
    es = buf_seg(0); ax = 0x5555; di = PAGE_SIZE; cx = 0;
    set_cf(0); set_zf(1);
}
#endif /* GAME_LIFT */

/* copy the first buffer to the screen as it is (no scroll offset) */
static void cga_page_present(void)
{
    cga_copy_screen(buf_seg(0), 0, 0);
}

#if GAME_LIFT
// @lift 2FD4 near plain=cga_page_present
/* ds, si, di kept */
void cga_present(void)
{
    uint16_t ssi = si, sdi = di;
    cga_page_present();
    cga_copy_regs(0);
    ax = VSEG_CGA;
    si = ssi; di = sdi;
}
#endif /* GAME_LIFT */

/* free the two buffers */
static int cga_buffers_free(void)
{
    for (int i = 0; i < 2; i++) if (!vdrv_dos_free(buf_seg(i))) return 0;
    return 1;
}

#if GAME_LIFT
// @lift 300B near plain=cga_buffers_free
/* cf on error; the registers as DOS leaves them */
void cga_free(void)
{
    cga_buffers_free();
}
#endif /* GAME_LIFT */

/* the mirror table: each byte's 4 pixels (bit pairs) in the other order */
static void cga_flip_table(void)
{
    for (int b = 0; b < 0x100; b++) {
        uint8_t v = (uint8_t)b;
        vid_flip(b) = (uint8_t)(((uint8_t)(v >> 2 | v << 6) & 0xCC) | ((uint8_t)(v << 2 | v >> 6) & 0x33));
    }
}

static const uint16_t cga_entries[VDRV_ENTRIES] = {
    0x2A46, 0x2A92, 0x2ADF, 0x2B1E, 0x2B8A, 0x2B4C, 0x2BB2, 0x2CEE, 0x2D46,
    0x2E4D, 0x2E99, 0x2ED8, 0x2F1D, 0x2F74, 0x2FB0, 0x2FD4, 0x300B,
};

/* set up CGA: mode 4, two buffers, the row offsets, the mirror table (pixel pairs) and the
   driver's table. 0 if there is no memory */
static int cga_mode_init(void)
{
    Mm1Screen *s = scr();
    sh_bios_mode(0x04);
    for (int i = 0; i < 2; i++) {
        uint16_t seg;
        if (!vdrv_dos_alloc(0x888, &seg)) return 0;
        buf_seg(i) = seg;
    }
    for (int r = 0; r < 0xD0; r++) vid_row(r) = (uint16_t)(r * ROW);
    cga_flip_table();
    s->shown.mem = buf_seg(0);
    s->back.mem = buf_seg(1);
    vdrv_install(cga_entries);
    if (VTAP_ON) {
        VtEvent e = { 0 };
        e.op = VT_MODE; e.card = VT_CARD_CGA; e.cols = VIEW_COLS; e.rows_v = VIEW_ROWS; e.lines = 192;
        e.row_bytes = ROW; e.col_bytes = 4; e.tile_rows_bytes = TILE_ROWS; e.page_bytes = PAGE_SIZE;
        vtap(&e);
        e.op = VT_PALETTE; e.pix = &V8(ega_palette);    /* EGA's colours, for the Colors option */
        vtap(&e);
    }
    return 1;
}

#if GAME_LIFT
// @lift 3020 near plain=cga_mode_init
/* cf on error (no memory) */
void cga_init(void)
{
    ds = DATA_SEG;
    if (!cga_mode_init()) return;
    ax = 0x300B; bx = 0x100; cx = 0; dl = 0;
    set_cf(0); set_zf(1);                           /* zf from the last inc dl */
}
#endif /* GAME_LIFT */

const Mm1VideoDriver mm1_vdrv_cga = {
    "CGA", cga_entries, cga_mode_init, cga_buffers_free, cga_row_load, cga_sprite_prep,
    cga_tile_load, cga_mask_load, cga_map_tile_draw, cga_scroll_by, cga_bar_draw, cga_sprite_draw,
    cga_page_show, cga_anim_draw, cga_screen_tile_put, cga_screen_bar_put, cga_view_redraw,
    cga_screen_clear, cga_page_present, cga_tile_draw,
};
