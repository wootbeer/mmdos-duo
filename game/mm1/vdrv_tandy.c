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
 * except through tests/mm1_p1_tandy.txt, which patches the start-up call.
 *
 * Plain C: a function per operation (mm1_vdrv_tandy at the end), then the routine for register
 * code. All the routines are reached through the game's table, so the wrappers are exact; this
 * driver leaves more of what came in than the EGA one, and the wrappers keep it. */
#include "vdrv.h"

#define ROW             0xA8            /* bytes a row */
#define TILE_ROWS       (16 * ROW)
#define PAGE_SIZE       0x8880          /* 208 rows */
#define TILE_BYTES      128
#define TILE_MASKS      0x8000          /* the tiles' masks, after them in buf_seg(0) */
#define SCREEN_ROW      160             /* bytes of a row on the screen */
#define VIEW_COLS       21
#define VIEW_ROWS       13

static Mm1Screen *scr(void) { return mm1_screen(); }

/* 8 pixels of the 4 planes as 4-bit pixels (plane 3 the high bit), the left ones high */
static uint32_t tandy_pixels(uint8_t p0, uint8_t p1, uint8_t p2, uint8_t p3)
{
    uint32_t r = 0;
    for (int k = 7; k >= 0; k--)
        r = r << 4 | (uint32_t)((p3 >> k & 1) << 3 | (p2 >> k & 1) << 2 | (p1 >> k & 1) << 1 | (p0 >> k & 1));
    return r;
}

/* ---- loading ---- */

/* a picture row (4 planes of 40 bytes in file_buf) to the shown buffer at load_ptr; next row */
static void tandy_row_load(void)
{
    uint16_t buf = scr()->shown.mem, at = load_ptr;
    for (int i = 0; i < 40; i++) {
        uint32_t px = tandy_pixels(V8(file_buf + i), V8(file_buf + 40 + i), V8(file_buf + 80 + i), V8(file_buf + 120 + i));
        for (int k = 3; k >= 0; k--) SET8(buf, at++, (uint8_t)(px >> 8 * k));
    }
    load_ptr += ROW;
}

#if GAME_LIFT
// @lift 218E near plain=tandy_row_load
/* di kept; bx, dx, al what the original's rotates through the carry (from the incoming cf) leave */
void tandy_load_row(void)
{
    uint16_t at = load_ptr;
    int c = get_cf();
    tandy_row_load();
    uint8_t p0 = 0, p1 = 0, p2 = 0, p3 = 0, a = (uint8_t)DATA_SEG;
    for (int i = 0; i < 40; i++) {
        p0 = V8(file_buf + i); p1 = V8(file_buf + 40 + i); p2 = V8(file_buf + 80 + i); p3 = V8(file_buf + 120 + i);
        for (int k = 0; k < 8; k++) {
            p3 = rcl8(p3, &c); a = rcl8(a, &c);
            p2 = rcl8(p2, &c); a = rcl8(a, &c);
            p1 = rcl8(p1, &c); a = rcl8(a, &c);
            p0 = rcl8(p0, &c); a = rcl8(a, &c);
        }
    }
    bl = p0; bh = p1; dl = p2; dh = p3; al = a; ah = DATA_SEG >> 8;
    ds = game_dseg; si = file_buf + 40;
    es = scr()->shown.mem; cx = 0;
    flags_add16(at, ROW);
}
#endif /* GAME_LIFT */

/* a sprite just loaded at seg:load_ptr to the Tandy format, in place from the end: 5 bytes per
   8 pixels become 8 (inverted mask nibbles and pixel bytes alternating). load_ptr past it.
   (The time: the original's instructions, 143 a unit and 22) */
static void tandy_sprite_prep(uint16_t seg)
{
    spend(22 + 143 * (load_units ? load_units : 0x10000));
    uint16_t p = load_ptr;
    SET8(seg, (uint16_t)(p - 5), (uint8_t)(M8(seg, (uint16_t)(p - 5)) << 2));   /* the header's cols: now words a row */
    uint16_t n = load_units;
    uint16_t src = (uint16_t)(n * 5 + p - 5), dst = (uint16_t)(n * 8 + p - 8);
    load_ptr = (uint16_t)(n * 8 + p);
    do {
        uint8_t m = M8(seg, src);
        uint32_t px = tandy_pixels(M8(seg, (uint16_t)(src + 1)), M8(seg, (uint16_t)(src + 2)),
                                   M8(seg, (uint16_t)(src + 3)), M8(seg, (uint16_t)(src + 4)));
        for (int j = 3; j >= 0; j--)                /* the masks, right to left */
            SET8(seg, (uint16_t)(dst + 2 * j), (uint8_t)~mask_nibbles((uint8_t)(m >> (6 - 2 * j) & 3)));
        for (int j = 0; j < 4; j++)                 /* the pixels, left to right */
            SET8(seg, (uint16_t)(dst + 2 * j + 1), (uint8_t)(px >> (24 - 8 * j)));
        src -= 5;
        dst -= 8;
    } while (--n);
}

#if GAME_LIFT
// @lift 21DD near timed plain=tandy_sprite_prep
/* ds = the sprite's segment; es, si, di kept; ah, al the first unit's first mask and last pixels */
void tandy_prep_sprite(void)
{
    uint16_t p = load_ptr;
    tandy_sprite_prep(ds);
    ah = M8(ds, p); al = M8(ds, (uint16_t)(p + 7));
    bx = 0; dx = 0; cx = 0;
    flags_sub16((uint16_t)(p + 9), 0x0B);
}
#endif /* GAME_LIFT */

/* a tile from file_buf (rows of 4 planes x 2 bytes) to buf_seg(0) at at, 8 bytes a row (4
   pixels a byte... 2 pixels a byte, the row's left byte at at, its right one 4 on). The
   original rotates the planes through the carry in file_buf, which is left rotated, with the
   bits of spill (its al) and of each pixel byte passing through: so does this */
static uint16_t tandy_tile_load_spill(uint16_t at, uint8_t spill)
{
    uint16_t buf = buf_seg(0), src = file_buf;
    int c = 0;                                      /* cf of "add di, 0" */
    uint8_t a = spill;
    for (int r = 0; r < 16; r++, at += 4) {
        for (int k = 0; k < 4; k++, at++) {
            for (int half = 0; half < 2; half++) {  /* left byte to at, right byte to at + 4 */
                for (int p = 0; p < 2; p++)
                    for (int plane = 3; plane >= 0; plane--) {
                        uint16_t b = (uint16_t)(src + 2 * plane + half);
                        V8(b) = rcl8(V8(b), &c);
                        a = rcl8(a, &c);
                    }
                SET8(buf, (uint16_t)(at + 4 * half), a);
            }
        }
        c = (uint32_t)src + 8 > 0xFFFF;
        src += 8;
    }
    return at;
}

/* the same as the driver table's operation (no spill) */
static uint16_t tandy_tile_load(uint16_t at)
{
    return tandy_tile_load_spill(at, 0);
}

#if GAME_LIFT
// @lift 2274 near plain=tandy_tile_load_spill
/* di = where; moves on 128. al = the last byte written, ah kept */
void tandy_load_tile(void)
{
    di = tandy_tile_load_spill(di, al);
    al = M8(buf_seg(0), (uint16_t)(di - 1));
    ds = game_dseg; si = file_buf + 16 * 8;
    es = buf_seg(0); cx = 0;
    set_cf(0); set_zf(di == 0);                     /* "sub di, 0" */
}
#endif /* GAME_LIFT */

/* a tile's mask from file_buf to buf_seg(0) at 8000h + at, as nibbles */
static uint16_t tandy_mask_load(uint16_t at)
{
    uint16_t buf = buf_seg(0);
    for (int i = 0; i < 32; i++, at += 4) {
        uint8_t m = V8(file_buf + i);
        uint16_t lo = mask_nibbles(m & 0x0F), hi = mask_nibbles(m >> 4), to = (uint16_t)(TILE_MASKS + at);
        SET8(buf, (uint16_t)(to + 2), (uint8_t)(lo >> 8)); SET8(buf, (uint16_t)(to + 3), (uint8_t)lo);
        SET8(buf, to, (uint8_t)(hi >> 8)); SET8(buf, (uint16_t)(to + 1), (uint8_t)hi);
    }
    return at;
}

#if GAME_LIFT
// @lift 22D7 near plain=tandy_mask_load
/* di = where; moves on 128 */
void tandy_load_mask(void)
{
    di = tandy_mask_load(di);
    ds = game_dseg; si = file_buf + 32;
    es = buf_seg(0); bl = 0;
    ax = swap16(mask_nibbles(V8(file_buf + 31) >> 4));
    cx = 0;
    flags_sub16((uint16_t)(di + TILE_MASKS), TILE_MASKS);
}
#endif /* GAME_LIFT */

/* ---- tiles ---- */

/* draw tile at at in the buffer pic, and unless masking is off its mask at at in the buffer
   mask. (The time: the original's instructions, 16 or 6 a row and 16 or 13) */
static void tandy_tile_draw(uint16_t pic, uint16_t mask, uint8_t tile, uint16_t at)
{
    uint16_t tiles = buf_seg(0), src = (uint16_t)(tile * TILE_BYTES);
    int masked = !(scr()->vflags & VF_NO_MASKING);
    spend(masked ? 16 + 16 * 16 : 13 + 16 * 6);
    for (int r = 0; r < 16; r++, src += 8, at += ROW) {
        if (masked) for (int k = 0; k < 8; k += 2) SET16(mask, (uint16_t)(at + k), M16(tiles, (uint16_t)(src + TILE_MASKS + k)));
        for (int i = 0; i < 8; i++) SET8(pic, (uint16_t)(at + i), M8(tiles, (uint16_t)(src + i)));
    }
}

#if GAME_LIFT
/* what drawing a tile leaves in ax: its mask's last word, or (no masking) the tile * 128 */
static uint16_t tandy_draw_ax(uint8_t tile)
{
    if (scr()->vflags & VF_NO_MASKING) return (uint16_t)(tile * TILE_BYTES);
    return M16(buf_seg(0), (uint16_t)(tile * TILE_BYTES + 15 * 8 + TILE_MASKS + 6));
}

/* the registers after drawing tile at at into the buffer pic (cx, dx kept) */
static void tandy_tile_regs(uint16_t pic, uint8_t tile, uint16_t at)
{
    ax = tandy_draw_ax(tile);
    es = pic;
    si = (uint16_t)(tile * TILE_BYTES + TILE_BYTES);
    di = (uint16_t)(at + TILE_ROWS);
    flags_add16((uint16_t)(at + 15 * ROW + 8), ROW - 8);
}

// @lift 2324 near timed plain=tandy_tile_draw
/* tile ah at di in the buffer at es, its mask in the buffer at dx (ds = data segment); di moves
   down 16 rows; cx, dx and es kept */
void mm1_tandy_draw_tile_dx(void)
{
    uint8_t tile = ah;
    uint16_t at = di, pic = es;
    tandy_tile_draw(pic, dx, tile, at);
    tandy_tile_regs(pic, tile, at);
}
#endif /* GAME_LIFT */

/* draw tile at at in the buffer pic, its mask into the shown mask buffer */
static void tandy_tile_draw_shown(uint16_t pic, uint8_t tile, uint16_t at)
{
    spend(1);
    tandy_tile_draw(pic, scr()->shown.mem_mask, tile, at);
}

#if GAME_LIFT
// @lift 2320 near timed plain=tandy_tile_draw_shown
/* tile ah at di in the buffer at es, its mask into the shown mask buffer (dx) */
void mm1_tandy_draw_tile(void)
{
    uint8_t tile = ah;
    uint16_t at = di, pic = es;
    tandy_tile_draw_shown(pic, tile, at);
    dx = scr()->shown.mem_mask;
    tandy_tile_regs(pic, tile, at);
}
#endif /* GAME_LIFT */

/* where map column col, row row is in the back buffers */
static uint16_t tandy_map_at(uint16_t col, uint16_t row)
{
    const Mm1Page *b = &scr()->back;
    return (uint16_t)(((col - b->col) << 3) + vid_row((uint16_t)((row - b->row) * 16)));
}

/* draw map tile tile at map column col, row row into the back buffers */
static void tandy_map_tile_draw(uint8_t tile, uint16_t col, uint16_t row)
{
    const Mm1Page *b = &scr()->back;
    tandy_tile_draw(b->mem, b->mem_mask, tile, tandy_map_at(col, row));
}

#if GAME_LIFT
// @lift 238B far plain=tandy_map_tile_draw
/* ah = the tile, di = map column, bx = row; cx kept */
void tandy_map_tile(void)
{
    uint8_t tile = ah;
    uint16_t col = di, row = bx, at = tandy_map_at(col, row);
    tandy_map_tile_draw(tile, col, row);
    const Mm1Page *b = &scr()->back;
    ds = DATA_SEG;
    bx = (uint16_t)((uint16_t)(row - b->row) << 5);
    dx = b->mem_mask;
    tandy_tile_regs(b->mem, tile, at);
}
#endif /* GAME_LIFT */

/* ---- scrolling ---- */

/* scroll the view right and down by so many pixels (see ega_scroll_by): copy the shown buffers
   one tile over into the back ones, and draw the new edge (its masks go to the shown mask
   buffer). (The time: the original's instructions, counted on each path; the copies are rep movsb) */
static void tandy_scroll_by(int16_t right, int16_t down)
{
    Mm1Screen *s = scr();
    s->edges = 0;
    s->copy_from = 0;
    s->copy_to = 0;
    s->copy_count = PAGE_SIZE;
    vdrv_scroll_track(right, down, 8, TILE_ROWS);
    spend(50 + scroll_track_insns(s->edges) + s->copy_count);
    vid_copy(s->shown.mem, s->copy_from, s->back.mem, s->copy_to, s->copy_count);
    if (!(s->vflags & VF_NO_MASKING)) {
        spend(8 + s->copy_count);
        vid_copy(s->shown.mem_mask, s->copy_from, s->back.mem_mask, s->copy_to, s->copy_count);
    }
    uint16_t map = s->back.map_at, at = 0;
    if (s->edges & 0x0C) {                          /* a row: top or bottom */
        spend(3 + VIEW_COLS * 5);
        if (!(s->edges & 8)) { map += s->below; at += 12 * TILE_ROWS; spend(2); }
        for (int c = 0; c < VIEW_COLS; c++) tandy_tile_draw_shown(s->back.mem, D8((uint16_t)(map + c)), (uint16_t)(at + 8 * c));
    }
    map = s->back.map_at; at = 0;
    if (s->edges & 3) {                             /* a column: left or right */
        spend(3 + VIEW_ROWS * 4);
        if (!(s->edges & 2)) { map += VIEW_COLS - 1; at += 8 * (VIEW_COLS - 1); spend(2); }
        for (int r = 0; r < VIEW_ROWS; r++, map += s->width) tandy_tile_draw_shown(s->back.mem, D8(map), (uint16_t)(at + r * TILE_ROWS));
    }
}

#if GAME_LIFT
// @lift 23B9 near timed plain=tandy_scroll_by
/* bx = pixels right, cx = down; ds, es, si, di kept; bx as ega's; ax, dx what the last tile
   drawn left (else the data segment and the map's width) */
void mm1_tandy_scroll(void)
{
    tandy_scroll_by((int16_t)bx, (int16_t)cx);
    const Mm1Screen *s = scr();
    uint16_t map = s->back.map_at;
    int drew = 1;
    if (s->edges & 3) map += (uint16_t)((s->edges & 2 ? 0 : VIEW_COLS - 1) + (VIEW_ROWS - 1) * s->width);
    else if (s->edges & 0x0C) map += (uint16_t)((s->edges & 8 ? 0 : s->below) + VIEW_COLS - 1);
    else drew = 0;
    ax = drew ? tandy_draw_ax(D8(map)) : DATA_SEG;
    dx = drew ? s->shown.mem_mask : s->width;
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
static uint16_t tandy_bar_at(uint16_t x)
{
    const Mm1Screen *s = scr();
    return (uint16_t)((x << 2) + vid_row(s->shown.fine_y) + ((s->shown.fine_x >> 1) & 6));
}

/* an energy bar at x in the shown buffer: filled of 32 units (the colour is not used) */
static void tandy_bar_draw(uint16_t x, uint8_t filled, uint8_t colour)
{
    (void)colour;
    uint16_t buf = scr()->shown.mem, at = tandy_bar_at(x);
    for (int k = 0; k < 4; k++) SET8(buf, (uint16_t)(at + k), 0);
    at -= ROW;
    for (int u = 0; u < 32; u++, at -= 2 * ROW) {
        filled--;
        uint8_t v = (filled & 0x80) ? 0 : 0xFF;
        for (int k = 0; k < 4; k++) SET8(buf, (uint16_t)(at + k), v);
        for (int k = 0; k < 4; k++) SET8(buf, (uint16_t)(at - ROW + k), 0);
    }
}

#if GAME_LIFT
// @lift 24F6 far plain=tandy_bar_draw
/* di = x, ch = units filled; ds, es, si, di, dx kept */
void tandy_bar(void)
{
    uint16_t at = tandy_bar_at(di);
    tandy_bar_draw(di, ch, cl);
    ax = (scr()->shown.fine_x >> 1) & 6;
    ch -= 32; cl = 0;
    bx = (ch & 0x80) ? 0 : 0x00FF;
    set_cf((uint16_t)(at - ROW - 31 * 2 * ROW) < 2 * ROW); set_zf(1);
}
#endif /* GAME_LIFT */

/* ---- sprites ---- */

/* blit the sprite being drawn (spr: cols bytes by rows) from seg:src (mask byte, pixel byte)
   to the buffer pic at at. Masked, the tile masks in the buffer mask keep it behind tiles.
   Unmasked, the pixel byte is written as it is.
   (The time: the original's instructions, 15 or 10 a byte, 4 a row and 12) */
static void tandy_sprite_blit(uint16_t seg, uint16_t src, uint16_t pic, uint16_t mask, uint16_t at)
{
    Mm1Screen *s = scr();
    Mm1SpriteDraw *d = &s->spr;
    d->src_skip = (uint16_t)(((d->units & 0xFF00) | (uint8_t)(d->units - d->cols)) << 1);
    d->dst_skip = (uint8_t)(ROW - d->cols);
    int masked = !(s->vflags & (VF_NO_MASKING | VF_OPAQUE));
    int cols = d->cols ? d->cols : 256, rows = d->rows ? d->rows : 256;
    spend(12 + rows * (4 + (masked ? 15 : 10) * cols));
    uint16_t n = d->rows;
    do {
        for (int c = 0; c < cols; c++, src += 2, at++) {
            uint8_t v = M8(seg, (uint16_t)(src + 1));
            if (masked) {
                uint8_t tm = M8(mask, at);
                v = (uint8_t)(((uint8_t)(~tm | M8(seg, src)) & M8(pic, at)) | (tm & v));
            }
            SET8(pic, at, v);
        }
        src += d->src_skip;
        at += d->dst_skip;
    } while (--n);
}

#if GAME_LIFT
/* what the blit leaves, from where it started */
static void tandy_blit_regs(uint16_t seg, uint16_t src, uint16_t pic, uint16_t mask, uint16_t at, int masked)
{
    const Mm1Screen *s = scr();
    const Mm1SpriteDraw *d = &s->spr;
    uint16_t rows = d->rows ? d->rows : 0x100, cols = d->cols ? d->cols : 0x100;
    si = (uint16_t)(src + rows * (cols * 2 + d->src_skip));
    di = (uint16_t)(at + rows * (cols + d->dst_skip));
    uint16_t last = (uint16_t)(di - d->dst_skip - 1), lsrc = (uint16_t)(si - d->src_skip - 2);
    al = M8(pic, last);
    ah = !masked ? 0 : M8(mask, last) & M8(seg, (uint16_t)(lsrc + 1));
    es = pic; cx = 0;
    flags_add16((uint16_t)(di - d->dst_skip), d->dst_skip);
}

// @lift 0000:88F6 far timed plain=tandy_sprite_blit
/* ds:si = the data, di = where, bx = the picture buffer, dx = the mask buffer, cl = rows (ch = 0) */
void mm1_tandy_blit_sprite(void)
{
    uint16_t src = si, at = di;
    tandy_sprite_blit(ds, src, bx, dx, at);
    tandy_blit_regs(ds, src, bx, dx, at, !(scr()->vflags & (VF_NO_MASKING | VF_OPAQUE)));
}
#endif /* GAME_LIFT */

/* the data of all its frames mirrored in place at seg:base: each row's words reversed and the
   nibbles (pixels) of their bytes swapped, and its mirrored flag before it toggled */
static void tandy_mirror(uint16_t seg, uint16_t base, uint16_t units, uint16_t rows)
{
    SET8(seg, (uint16_t)(base - 1), (uint8_t)~M8(seg, (uint16_t)(base - 1)));
    uint16_t len = (uint16_t)(units * 2), lo = base;
    spend(10 + 2);
    do {
        uint16_t a = lo, b = (uint16_t)(lo + len - 2);
        spend(2 + 5);
        do {
            spend(24);
            uint16_t x = M16(seg, a), y = M16(seg, b);
            x = (uint16_t)((x & 0x0F0F) << 4 | (x & 0xF0F0) >> 4);
            y = (uint16_t)((y & 0x0F0F) << 4 | (y & 0xF0F0) >> 4);
            SET16(seg, a, y);
            SET16(seg, b, x);
            a += 2; b -= 2;
        } while (a <= b);
        lo += len;
    } while (--rows);
}

/* draw sprite queue entry q (see ega_sprite_draw) into the shown buffer.
   (The time: the original's instructions on each path) */
static VdrvSprite tandy_sprite_draw(const Mm1Sprite *q)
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
    int16_t col = (int16_t)(((int16_t)(q->x - (s->shown.x & 0xFFF0)) >> 1) & 0xFFFE);   /* screen byte, even */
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
    spend(6 + 2 + 3);
    if ((int16_t)over > 0) { d->cols -= (uint8_t)over; spend(1); }
    if (d->mirror & SPR_MIRROR) {                   /* mirror: reverse the words, swap the nibbles */
        r.mirrored = 1;
        tandy_mirror(seg, base, d->units, d->all_rows);
    }
    r.drawn = 1; r.src = src; r.at = at; r.over = over;
    r.masked = !(s->vflags & (VF_NO_MASKING | VF_OPAQUE));
    tandy_sprite_blit(seg, src, s->shown.mem, s->shown.mem_mask, at);
done:
    s->vflags &= ~VF_OPAQUE;
    return r;
}

#if GAME_LIFT
// @lift 256B near timed plain=tandy_sprite_draw
/* bx = the queue entry (code segment), kept. Leaves ds = di = data segment, zf if no flags
   are left */
void tandy_sprite(void)
{
    uint16_t sbx = bx;
    const Mm1Sprite *q = mm1_sprite_at(bx);
    uint16_t seg = q->data_seg;
    VdrvSprite r = tandy_sprite_draw(q);
    const Mm1Screen *s = scr();
    if (r.drawn) {
        dx = s->shown.mem_mask;
        tandy_blit_regs(seg, r.src, s->shown.mem, dx, r.at, r.masked);
    } else {
        es = DATA_SEG; si = r.src; cx = r.cut; dx = 0;
        ax = s->shown.x & 0xFFF0;
    }
    di = DATA_SEG; ds = di;
    bx = sbx;
    set_cf(0); set_zf(s->vflags == 0);
}
#endif /* GAME_LIFT */

/* ---- the screen ---- */

/* the 192 rows of buffer buf from src to the screen (4 banks), 160 of its 168 bytes a row */
static void tandy_copy_screen(uint16_t buf, uint16_t src)
{
    for (uint16_t at = 0; at < 48 * SCREEN_ROW; at += SCREEN_ROW)
        for (int bank = 0; bank < 4; bank++, src += ROW)
            vid_copy(buf, src, VSEG_CGA, (uint16_t)(at + bank * CGA_BANK), SCREEN_ROW);
}

#if GAME_LIFT
/* the registers after copying 192 rows from src to the screen */
static void tandy_copy_regs(uint16_t src)
{
    si = (uint16_t)(src + 48 * 4 * ROW);
    es = VSEG_CGA;
    di = 48 * SCREEN_ROW;
    cx = 0; dx = 1;
    flags_sub16(48 * SCREEN_ROW + 3 * CGA_BANK, 3 * CGA_BANK);
}
#endif /* GAME_LIFT */

/* the scroll's offset into the shown buffer */
static uint16_t tandy_view_at(void)
{
    const Mm1Screen *s = scr();
    return (uint16_t)(((s->shown.fine_x >> 1) & 6) + vid_row(s->shown.fine_y));
}

/* show the frame: the shown buffer from the scroll's offset to B800, then swap the mask
   buffers. Returns the shown buffer. */
static uint16_t tandy_page_show(void)
{
    Mm1Screen *s = scr();
    tandy_copy_screen(s->shown.mem, tandy_view_at());
    uint16_t m = s->shown.mem_mask;
    s->shown.mem_mask = s->back.mem_mask;
    s->back.mem_mask = m;
    return s->shown.mem;
}

#if GAME_LIFT
// @lift 2688 near plain=tandy_page_show
/* returns ds = data segment, bx = the shown buffer, ax = the shown mask buffer */
void tandy_show(void)
{
    uint16_t src = tandy_view_at();
    bx = tandy_page_show();
    tandy_copy_regs(src);
    ax = DATA_SEG; ds = ax;
    ax = scr()->shown.mem_mask;
}
#endif /* GAME_LIFT */

/* draw the animated tiles in view into the shown buffer */
static void tandy_anim_draw(void)
{
    vdrv_anim_view(scr()->shown.mem, 0, 8, TILE_ROWS - 8 * VIEW_COLS);
}

#if GAME_LIFT
// @lift 26F8 near plain=tandy_anim_draw
/* ds, si, di kept; bl = the last tile in view; ax, dx what the last animated tiles left */
void tandy_anim_tiles(void)
{
    uint16_t sds = ds, sdi = di, ssi = si, sdx = dx;
    const Mm1Screen *s = scr();
    uint16_t last = (uint16_t)(s->shown.map_at + (VIEW_ROWS - 1) * s->width);
    tandy_anim_draw();
    vdrv_anim_regs(DATA_SEG, sdx, tandy_draw_ax, 0, s->shown.mem_mask);
    es = s->shown.mem;
    bx = D8((uint16_t)(last + VIEW_COLS - 1));
    cx = 0;
    flags_add16(last, s->width);
    si = ssi; di = sdi; ds = sds;
}
#endif /* GAME_LIFT */

/* where screen row line / 2 (a multiple of 4: one row in each bank), tile column col is on the screen */
static uint16_t tandy_screen_at(uint16_t line, uint16_t col)
{
    uint16_t quarter = line >> 2;
    return (uint16_t)(V16((uint16_t)(0x13C8 + quarter)) - (quarter << 2) + (col << 3));
}

/* tile straight onto the screen at screen row line / 2 (rows a multiple of 4), tile column col */
static void tandy_screen_tile_put(uint8_t tile, uint16_t line, uint16_t col)
{
    uint16_t at = tandy_screen_at(line, col), tiles = buf_seg(0), src = (uint16_t)(tile * TILE_BYTES);
    for (int r = 0; r < 4; r++, at += SCREEN_ROW)
        for (int bank = 0; bank < 4; bank++, src += 8)
            vid_copy(tiles, src, VSEG_CGA, (uint16_t)(at + bank * CGA_BANK), 8);
}

#if GAME_LIFT
// @lift 2737 near plain=tandy_screen_tile_put
/* ah = the tile, bx = screen row (row_ofs index), cx = tile column; di is left after it */
void tandy_screen_tile(void)
{
    uint16_t at = tandy_screen_at(bx, cx);
    uint8_t tile = ah;
    tandy_screen_tile_put(tile, bx, cx);
    ax = (uint16_t)(tile * TILE_BYTES);
    di = (uint16_t)(at + 4 * SCREEN_ROW);
    flags_sub16((uint16_t)(at + 3 * SCREEN_ROW + 3 * CGA_BANK + 8), 3 * CGA_BANK - SCREEN_ROW + 8);
}
#endif /* GAME_LIFT */

/* a screen offset one bank up: the bank before, wrapping to the row above */
static uint16_t tandy_bank_up(uint16_t at, uint16_t by)
{
    at -= by;
    if (at & 0x8000) { at -= SCREEN_ROW; at &= 0x7FFF; }
    return at;
}

/* where an energy bar at screen row line / 2 (even), column col starts on the screen */
static uint16_t tandy_screen_bar_at(uint16_t line, uint16_t col)
{
    uint16_t quarter = line >> 2, off = (uint16_t)(quarter << 2);
    uint16_t at = V16((uint16_t)(0x13C8 + (quarter & 0xFFFE)));
    if (off & 4) { off &= 0xFFF8; at += 2 * CGA_BANK; }
    return (uint16_t)(at - off + (col << 3) + 2);
}

/* an energy bar straight onto the screen at screen row line / 2 (even), column col: filled of
   32 units */
static void tandy_screen_bar_put(uint16_t line, uint16_t col, uint8_t filled, uint8_t colour)
{
    (void)colour;
    uint16_t at = tandy_screen_bar_at(line, col);
    for (int k = 0; k < 4; k++) SET8(VSEG_CGA, (uint16_t)(at + k), 0);
    at = tandy_bank_up(at, CGA_BANK);
    for (int u = 0; u < 32; u++) {
        filled--;
        uint8_t v = (filled & 0x80) ? 0 : 0xFF;
        for (int k = 0; k < 4; k++) SET8(VSEG_CGA, (uint16_t)(at + k), v);
        for (int k = 0; k < 4; k++) SET8(VSEG_CGA, (uint16_t)(at - CGA_BANK + k), 0);
        at = tandy_bank_up(at, 2 * CGA_BANK);
    }
}

#if GAME_LIFT
// @lift 2799 near plain=tandy_screen_bar_put
/* bx = screen row, cx = column, dh = units filled; di is left after it (dh less 32) */
void tandy_screen_bar(void)
{
    uint16_t at = tandy_bank_up(tandy_screen_bar_at(bx, cx), CGA_BANK);
    tandy_screen_bar_put(bx, cx, dh, dl);
    dh -= 32;
    for (int u = 0; u < 32; u++) {
        flags_sub16(at, 2 * CGA_BANK);
        at -= 2 * CGA_BANK;
        if (at & 0x8000) { at -= SCREEN_ROW; at &= 0x7FFF; set_cf(0); set_zf(at == 0); }
    }
    di = at;
}
#endif /* GAME_LIFT */

/* back to the first buffers, and draw the whole view into the shown one */
static void tandy_view_redraw(void)
{
    Mm1Screen *s = scr();
    s->shown.mem = buf_seg(1);
    s->shown.mem_mask = buf_seg(3);
    s->back.mem = buf_seg(2);
    s->back.mem_mask = buf_seg(4);
    uint16_t at = 0, map = s->shown.map_at;
    for (int r = 0; r < VIEW_ROWS; r++, at += TILE_ROWS, map += s->width)
        for (int c = 0; c < VIEW_COLS; c++) tandy_tile_draw_shown(s->shown.mem, D8((uint16_t)(map + c)), (uint16_t)(at + 8 * c));
}

#if GAME_LIFT
// @lift 2836 near plain=tandy_view_redraw
void tandy_redraw(void)
{
    const Mm1Screen *s = scr();
    tandy_view_redraw();
    uint16_t last = (uint16_t)(s->shown.map_at + (VIEW_ROWS - 1) * s->width);
    uint8_t tile = D8((uint16_t)(last + VIEW_COLS - 1));
    dx = s->shown.mem_mask;
    tandy_tile_regs(s->shown.mem, tile, (uint16_t)((VIEW_ROWS - 1) * TILE_ROWS + 8 * (VIEW_COLS - 1)));
    di = VIEW_ROWS * TILE_ROWS;
    bx = (uint16_t)(last + s->width);
    cx = 0;
    flags_add16(last, s->width);
}
#endif /* GAME_LIFT */

/* clear the shown buffer to colour 9 and make it buf_seg(1) */
static void tandy_screen_clear(void)
{
    Mm1Screen *s = scr();
    s->shown.x = 0;
    s->shown.y = 0;
    s->shown.mem = buf_seg(1);
    for (uint16_t at = 0; at < PAGE_SIZE; at++) SET8(s->shown.mem, at, 0x99);
}

#if GAME_LIFT
// @lift 2880 near plain=tandy_screen_clear
void tandy_clear(void)
{
    tandy_screen_clear();
    es = buf_seg(1); ax = 0x9999; di = PAGE_SIZE; cx = 0;
    set_cf(0); set_zf(1);
}
#endif /* GAME_LIFT */

/* copy the first buffer to the screen as it is (no scroll offset) */
static void tandy_page_present(void)
{
    tandy_copy_screen(buf_seg(1), 0);
}

#if GAME_LIFT
// @lift 28A4 near plain=tandy_page_present
/* ds, si, di kept */
void tandy_present(void)
{
    uint16_t ssi = si, sdi = di;
    tandy_page_present();
    tandy_copy_regs(0);
    ax = VSEG_CGA;
    si = ssi; di = sdi;
}
#endif /* GAME_LIFT */

/* free the five buffers */
static int tandy_buffers_free(void)
{
    for (int i = 0; i < 5; i++) if (!vdrv_dos_free(buf_seg(i))) return 0;
    return 1;
}

#if GAME_LIFT
// @lift 28F3 near plain=tandy_buffers_free
/* cf on error; the registers as DOS leaves them */
void tandy_free(void)
{
    tandy_buffers_free();
}
#endif /* GAME_LIFT */

static const uint16_t tandy_entries[VDRV_ENTRIES] = {
    0x218E, 0x21DD, 0x2274, 0x22D7, 0x238B, 0x2320, 0x23B9, 0x24F6, 0x256B,
    0x2688, 0x26F8, 0x2737, 0x2799, 0x2836, 0x2880, 0x28A4, 0x28F3,
};

/* set up Tandy: mode 9, the palette, five buffers, the row offsets and the driver's table.
   0 if there is no memory */
static int tandy_mode_init(void)
{
    static const uint16_t paras[5] = { 0x1000, 0x888, 0x888, 0x888, 0x888 };
    Mm1Screen *s = scr();
    sh_bios_mode(0x09);
    outb(TANDY_ARRAY, TANDY_MODE2);
    outb(TANDY_ARRAY + 4, 0);
    for (int i = 0; i < 16; i++) {
        outb(TANDY_ARRAY, (uint8_t)(TANDY_PALETTE + i));
        outb(TANDY_ARRAY + 4, V8(tandy_palette + i));
    }
    for (int i = 0; i < 5; i++) {
        uint16_t seg;
        if (!vdrv_dos_alloc(paras[i], &seg)) return 0;
        buf_seg(i) = seg;
    }
    for (int r = 0; r < 0xD0; r++) vid_row(r) = (uint16_t)(r * ROW);
    s->shown.mem = buf_seg(1);
    s->shown.mem_mask = buf_seg(3);
    s->back.mem = buf_seg(2);
    s->back.mem_mask = buf_seg(4);
    vdrv_install(tandy_entries);
    return 1;
}

#if GAME_LIFT
// @lift 2929 near plain=tandy_mode_init
/* cf on error (no memory) */
void mm1_tandy_init(void)
{
    ds = DATA_SEG;
    dx = TANDY_ARRAY + 4; cx = 0;                   /* as the palette's loop leaves them for DOS */
    if (!tandy_mode_init()) return;
    ax = 0x28F3; bx = 0xD0 * 2; cx = 0;
    set_cf(0); set_zf(0);                           /* zf from the last add (8880h) */
}
#endif /* GAME_LIFT */

const Mm1VideoDriver mm1_vdrv_tandy = {
    "Tandy", tandy_entries, tandy_mode_init, tandy_buffers_free, tandy_row_load, tandy_sprite_prep,
    tandy_tile_load, tandy_mask_load, tandy_map_tile_draw, tandy_scroll_by, tandy_bar_draw, tandy_sprite_draw,
    tandy_page_show, tandy_anim_draw, tandy_screen_tile_put, tandy_screen_bar_put, tandy_view_redraw,
    tandy_screen_clear, tandy_page_present, tandy_tile_draw_shown,
};
