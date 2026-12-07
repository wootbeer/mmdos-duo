/* vdrv_ega.c - Mega Man's EGA (and VGA) video driver.
 *
 * Mode 0Dh with 336-pixel (42-byte) rows. Two pages in video memory, at 190h and 23B0h, and
 * the one shown moves (shown.mem, back.mem) as the screen scrolls. Tiles are kept in video
 * memory past the pages (A000:67F0, 32 bytes a plane each) and drawn with latched copies (write
 * mode 1); their masks are in the data segment at the same offset, and the data segment also
 * holds a copy of the page's masks at the page's offsets, so sprites can go behind tiles.
 * Sprites are 5 bytes per 8 pixels (mask, then the 4 planes), with a copy shifted 4 pixels.
 *
 * Plain C: a function per operation (mm1_vdrv_ega at the end), then the routine for register
 * code. All the routines are reached through the game's table, so the wrappers are exact. */
#include "vdrv.h"
#include "../shared/vtap.h"

#define ROW             0x2A            /* bytes a row */
#define TILE_ROWS       (16 * ROW)      /* a row of tiles */
#define PAGE_SIZE       0x2220          /* 208 rows */
#define PAGE_FIRST      0x0190
#define PAGE_SECOND     0x23B0
#define PAGE_THIRD      0x45D0          /* the pages move on by a page as the screen scrolls */
#define TILE_BYTES      32              /* a tile's bytes in a plane, and its mask's */
#define VIEW_COLS       21
#define VIEW_ROWS       13

static Mm1Screen *scr(void) { return mm1_screen(); }

/* ---- the scene tap (game/shared/vtap.h): only when its hook is set ---- */

/* the page an offset in video memory is in (one of the three), or 0 */
static uint16_t ega_page_of(uint16_t at)
{
    static const uint16_t pages[3] = { PAGE_FIRST, PAGE_SECOND, PAGE_THIRD };
    for (int i = 0; i < 3; i++) if (at >= pages[i] && at < pages[i] + PAGE_SIZE) return pages[i];
    return 0;
}

static void ega_tap_tile(uint8_t tile, uint16_t at, int masked)
{
    uint16_t page = ega_page_of(at);
    if (page) vtap_tile(page, (uint16_t)(at - page), tile, masked);
    else vtap_foreign(VT_ALL);
}

static void ega_tap_mode(void)
{
    VtEvent e = { 0 };
    uint8_t pal[17];
    e.op = VT_MODE; e.card = VT_CARD_EGA; e.cols = VIEW_COLS; e.rows_v = VIEW_ROWS; e.lines = 192;
    e.row_bytes = ROW; e.col_bytes = 2; e.tile_rows_bytes = TILE_ROWS; e.page_bytes = PAGE_SIZE;
    vtap(&e);
    for (int i = 0; i < 17; i++) pal[i] = V8(ega_palette + i);
    e.op = VT_PALETTE; e.pix = pal;
    vtap(&e);
}

/* the page shown from its start, with this display start (the panning follows: VT_PAN) */
static void ega_tap_show(uint16_t start)
{
    const Mm1Screen *s = scr();
    uint16_t page = ega_page_of(start);
    VtEvent e = { 0 };
    if (!page) { vtap_foreign(VT_ALL); return; }
    e.op = VT_SHOW; e.page = page;
    e.x = ((start - page) % ROW) * 8; e.y = (start - page) / ROW;
    e.mx = s->shown.x; e.my = s->shown.y; e.sx = s->shown.x & 0xFFF0; e.sy = s->shown.y & 0xFFF0;
    vtap(&e);
}

/* a latched write at at: the bit mask set before says which pixels change (the value written
   does not matter: set/reset or the latches give every plane) */
static void ega_latched(uint16_t at, uint8_t v) { (void)M8(VSEG_EGA, at); SET8(VSEG_EGA, at, v); }

/* ---- loading ---- */

/* a picture row (4 planes of 40 bytes in file_buf) to the page shown at row load_ptr */
static void ega_row_load(void)
{
    uint16_t at = (uint16_t)(scr()->shown.mem + load_ptr);
    if (VTAP_ON) vtap_foreign(ega_page_of(at) ? ega_page_of(at) : VT_ALL);
    vid_reg(EGA_GC, GC_BIT_MASK, 0xFF);
    for (int plane = 0; plane < 4; plane++) {
        vid_reg(EGA_SEQ, SEQ_MAP_MASK, (uint8_t)(1 << plane));
        for (int i = 0; i < 40; i++) SET8(VSEG_EGA, (uint16_t)(at + i), V8(file_buf + plane * 40 + i));
    }
    vid_reg(EGA_SEQ, SEQ_MAP_MASK, 0x0F);
    load_ptr += ROW;
}

#if GAME_LIFT
// @lift 195D near plain=ega_row_load
void ega_load_row(void)
{
    uint16_t at = load_ptr;
    ega_row_load();
    ds = game_dseg; si = file_buf + 4 * 40;
    es = VSEG_EGA; dx = EGA_SEQ; ax = 0x0F00 | SEQ_MAP_MASK; cx = 0;
    flags_add16(at, ROW);
}
#endif /* GAME_LIFT */

/* a sprite just loaded at seg:load_ptr (rows of units: mask and 4 planes, 5 bytes each): add
   the copy shifted 4 pixels right after it (a unit wider a row, and its byte for the mirrored
   flag before it); load_ptr past it. (The time: the original's instructions, 12 a byte and some
   a row) */
static void ega_sprite_prep(uint16_t seg)
{
    uint16_t rows = load_rows_w, cols = load_cols_w;
    vtap_sprite_units(seg, load_ptr, cols, rows);
    spend(21 + load_rows_w * (57 + 60 * load_cols_w));
    uint16_t src = load_ptr, dst = (uint16_t)(load_units * 5 + src);
    SET8(seg, dst, 0);                              /* not mirrored */
    dst++;
    uint16_t n = rows;
    do {
        for (int part = 0; part < 5; part++) {      /* mask and the 4 planes */
            uint8_t carry = 0;
            for (uint16_t c = 0; c < cols; c++) {
                uint8_t b = M8(seg, (uint16_t)(src + c * 5 + part));
                SET8(seg, (uint16_t)(dst + c * 5 + part), (uint8_t)(b >> 4 | carry));
                carry = (uint8_t)(b << 4);
            }
            SET8(seg, (uint16_t)(dst + cols * 5 + part), carry);
        }
        src += cols * 5;
        dst += cols * 5 + 5;
    } while (--n);
    load_ptr = dst;
}

#if GAME_LIFT
// @lift 19BC near timed plain=ega_sprite_prep
/* ds = the sprite's segment; si, di kept; ax, bl the last byte as shifted, dx the bytes a row */
void ega_prep_sprite(void)
{
    uint16_t p = load_ptr, rows = load_rows_w, cols = load_cols_w;
    ega_sprite_prep(ds);
    uint16_t last = (uint16_t)(p + (rows - 1) * cols * 5 + 4 + (cols - 1) * 5);
    uint8_t b = M8(ds, last), prev = cols > 1 ? (uint8_t)(M8(ds, (uint16_t)(last - 5)) << 4) : 0;
    al = (uint8_t)(b << 4); ah = (uint8_t)(b >> 4 | prev); bl = al;
    cx = 0; dx = (uint16_t)(cols * 5);
    flags_sub16((uint16_t)(p + rows * cols * 5 + 5), 5);
}
#endif /* GAME_LIFT */

/* a tile (16x16, rows of 4 planes x 2 bytes in file_buf) into video memory at A000:67F0 + at;
   returns where the next one goes */
static uint16_t ega_tile_load(uint16_t at)
{
    if (VTAP_ON) {
        uint8_t pix[256];
        for (int r = 0; r < 16; r++)
            for (int x = 0; x < 16; x++) {
                int v = 0;
                for (int plane = 0; plane < 4; plane++) v |= (V8(file_buf + r * 8 + plane * 2 + x / 8) >> (7 - x % 8) & 1) << plane;
                pix[r * 16 + x] = (uint8_t)v;
            }
        VtEvent e = { 0 };
        e.op = VT_TILE_PIX; e.tile = at / TILE_BYTES; e.pix = pix;
        vtap(&e);
    }
    vid_reg(EGA_GC, GC_BIT_MASK, 0xFF);
    for (int plane = 0; plane < 4; plane++) {
        vid_reg(EGA_SEQ, SEQ_MAP_MASK, (uint8_t)(1 << plane));
        for (int r = 0; r < 16; r++)
            for (int i = 0; i < 2; i++)
                SET8(VSEG_EGA_TILES, (uint16_t)(at + r * 2 + i), V8(file_buf + r * 8 + plane * 2 + i));
    }
    vid_reg(EGA_SEQ, SEQ_MAP_MASK, 0x0F);
    return (uint16_t)(at + TILE_BYTES);
}

#if GAME_LIFT
// @lift 1A2F near plain=ega_tile_load
/* di = where; moves on 32 */
void ega_load_tile(void)
{
    di = ega_tile_load(di);
    ds = game_dseg; si = file_buf + 0x86;
    es = VSEG_EGA_TILES; dx = EGA_SEQ; ax = 0x0F00 | SEQ_MAP_MASK; cx = 0;
    flags_add16(file_buf + 0x80, 6);
}
#endif /* GAME_LIFT */

/* a tile's mask (32 bytes in file_buf) to the data segment at 67F0 + at; the next one's at */
static uint16_t ega_mask_load(uint16_t at)
{
    if (VTAP_ON) {
        VtEvent e = { 0 };
        e.op = VT_TILE_MASK; e.tile = at / TILE_BYTES; e.pix = &V8(file_buf);
        vtap(&e);
    }
    for (int i = 0; i < TILE_BYTES; i++) D8((uint16_t)(ega_tile_masks + at + i)) = V8(file_buf + i);
    return (uint16_t)(at + TILE_BYTES);
}

#if GAME_LIFT
// @lift 1A92 near plain=ega_mask_load
/* di = where; moves on 32 */
void ega_load_mask(void)
{
    di = ega_mask_load(di);
    ds = game_dseg; si = file_buf + TILE_BYTES;
    ax = DATA_SEG; es = ax; cx = 0;
    flags_sub16((uint16_t)(di + ega_tile_masks), ega_tile_masks);
}
#endif /* GAME_LIFT */

/* ---- tiles ---- */

/* draw tile at page offset at (write mode 1: latched copies from the tile in video memory), and
   unless masking is off its mask into the data segment's copy of the page's masks. Returns the
   last byte read. (The time: the original's instructions, 10 or 8 a row and 12) */
static uint8_t ega_tile_draw(uint8_t tile, uint16_t at)
{
    uint16_t src = (uint16_t)(tile * TILE_BYTES + ega_tile_masks);
    int masked = !(scr()->vflags & VF_NO_MASKING);
    uint8_t v = 0;
    uint16_t at0 = at;
    spend(12 + 16 * (masked ? 10 : 8));
    for (int r = 0; r < 16; r++, src += 2, at += ROW) {
        if (masked) D16(at) = D16(src);
        for (int i = 0; i < 2; i++) {
            v = M8(VSEG_EGA, (uint16_t)(src + i));
            SET8(VSEG_EGA, (uint16_t)(at + i), v);
        }
    }
    if (VTAP_ON) ega_tap_tile(tile, at0, masked);
    return v;
}

/* the same, as the driver's table has it (the page is in video memory) */
static void ega_tile_put(uint16_t seg, uint8_t tile, uint16_t at)
{
    (void)seg;
    ega_tile_draw(tile, at);
}

#if GAME_LIFT
/* what ega_tile_draw leaves: the registers after tile at at (cx kept, in dx too) */
static void ega_tile_regs(uint8_t tile, uint16_t at)
{
    uint16_t src = (uint16_t)(tile * TILE_BYTES + ega_tile_masks);
    if (scr()->vflags & VF_NO_MASKING) ah = tile >> 3;
    else ah = D8((uint16_t)(src + 31));
    si = (uint16_t)(src + TILE_BYTES);
    dx = cx;
    di = (uint16_t)(at + TILE_ROWS);
    flags_add16((uint16_t)(at + 15 * ROW + 2), ROW - 2);
}

// @lift 1AAD near timed plain=ega_tile_draw
/* tile ah at di in the page (es = A000, write mode 1, ds = data segment); di moves down 16 rows,
   cx is kept (dx = cx), al = the last byte read */
void mm1_ega_draw_tile(void)
{
    uint8_t tile = ah;
    uint16_t at = di;
    al = ega_tile_draw(tile, at);
    ega_tile_regs(tile, at);
}
#endif /* GAME_LIFT */

/* the page offset of map column col, row row in the back page */
static uint16_t ega_map_at(uint16_t col, uint16_t row)
{
    const Mm1Page *b = &scr()->back;
    return (uint16_t)((col - b->col) * 2 + vid_row((uint16_t)((row - b->row) * 16)) + b->mem);
}

/* draw map tile tile at map column col, row row into the back page */
static void ega_map_tile_draw(uint8_t tile, uint16_t col, uint16_t row)
{
    uint16_t at = ega_map_at(col, row);
    vid_reg(EGA_GC, GC_MODE, 1);
    ega_tile_draw(tile, at);
    vid_reg(EGA_GC, GC_MODE, 0);
}

#if GAME_LIFT
// @lift 1AEF far plain=ega_map_tile_draw
/* ah = the tile, di = map column, bx = row */
void ega_map_tile(void)
{
    uint8_t tile = ah;
    uint16_t col = di, row = bx, at = ega_map_at(col, row);
    ega_map_tile_draw(tile, col, row);
    bx = (uint16_t)((uint16_t)(row - scr()->back.row) << 5);
    ds = DATA_SEG; es = VSEG_EGA;
    ch = tile;
    ega_tile_regs(tile, at);
    dx = EGA_GC; ax = GC_MODE;
}
#endif /* GAME_LIFT */

/* ---- scrolling ---- */

/* scroll the view right and down by so many pixels. On crossing a tile, the page shown is
   copied one tile over into the back page (and the mask copy with it) and the new edge's tiles
   drawn. (The time: the original's instructions, counted on each path; the copies are rep movsb) */
static void ega_scroll_by(int16_t right, int16_t down)
{
    Mm1Screen *s = scr();
    s->edges = 0;
    s->copy_from = s->shown.mem;
    s->copy_to = s->back.mem;
    s->copy_count = PAGE_SIZE;
    vdrv_scroll_track(right, down, 2, 16 * ROW);
    spend(67 + scroll_track_insns(s->edges) + s->copy_count);
    vid_reg(EGA_GC, GC_MODE, 1);
    vid_copy(VSEG_EGA, s->copy_from, VSEG_EGA, s->copy_to, s->copy_count);
    if (VTAP_ON)
        vtap_copy(s->shown.mem, s->back.mem, (s->edges & 1) ? 1 : (s->edges & 2) ? -1 : 0,
                  (s->edges & 4) ? 1 : (s->edges & 8) ? -1 : 0, !(s->vflags & VF_NO_MASKING));
    if (!(s->vflags & VF_NO_MASKING)) {
        spend(1 + s->copy_count);
        vid_copy(DATA_SEG, s->copy_from, DATA_SEG, s->copy_to, s->copy_count);
    }
    uint16_t map = s->back.map_at, at = s->back.mem;
    if (s->edges & 0x0C) {                          /* a row: top or bottom */
        spend(3 + VIEW_COLS * 5);
        if (!(s->edges & 8)) { map += s->below; at += 12 * TILE_ROWS; spend(2); }
        for (int c = 0; c < VIEW_COLS; c++) ega_tile_draw(D8((uint16_t)(map + c)), (uint16_t)(at + 2 * c));
    }
    map = s->back.map_at; at = s->back.mem;
    if (s->edges & 3) {                             /* a column: left or right */
        spend(3 + VIEW_ROWS * 4);
        if (!(s->edges & 2)) { map += VIEW_COLS - 1; at += 2 * (VIEW_COLS - 1); spend(2); }
        for (int r = 0; r < VIEW_ROWS; r++, map += s->width) ega_tile_draw(D8(map), (uint16_t)(at + r * TILE_ROWS));
    }
    vid_reg(EGA_GC, GC_MODE, 0);
}

#if GAME_LIFT
// @lift 1B2C near timed plain=ega_scroll_by
/* bx = pixels right, cx = down; ds, es, si, di kept; bx = the map position after the column
   drawn (zf, cf from its last step), or at the map position */
void mm1_ega_scroll(void)
{
    ega_scroll_by((int16_t)bx, (int16_t)cx);
    Mm1Screen *s = scr();
    bx = s->back.map_at;
    if (s->edges & 3) {
        if (!(s->edges & 2)) bx += VIEW_COLS - 1;
        bx += (VIEW_ROWS - 1) * s->width;
        flags_add16(bx, s->width);
        bx += s->width;
    } else {
        set_cf(0); set_zf(1);
    }
    /* the draws leave cx = 0, as does the mask copy; else the page copy's count */
    cx = (s->edges & 0x0F) || !(s->vflags & VF_NO_MASKING) ? 0 : s->copy_count;
    dx = EGA_GC; ax = GC_MODE;
}
#endif /* GAME_LIFT */

/* ---- energy bars ---- */

/* an energy bar at x byte x on the page shown: filled of its 32 units in colour, each unit a
   coloured line over a black one. The bit masks of its two bytes: left, right */
static void ega_bar_draw(uint16_t x, uint8_t filled, uint8_t colour)
{
    const Mm1Screen *s = scr();
    uint16_t at = (uint16_t)(x + s->shown.mem + vid_row(s->shown.fine_y));
    uint8_t left = 0xFF, right = 0x00;
    if (s->shown.fine_x & 8) at++;
    if (s->shown.fine_x & 4) { left = 0x0F; right = 0xF0; }
    if (VTAP_ON) {
        VtEvent e = { 0 };
        uint16_t rel = (uint16_t)(at - s->shown.mem);
        e.op = VT_BAR; e.page = s->shown.mem; e.x = rel % ROW * 8 + (left == 0x0F ? 4 : 0); e.y = rel / ROW;
        e.units = filled; e.colour = colour;
        vtap(&e);
    }
    vid_reg(EGA_GC, GC_ENABLE_SR, 0x0F);
    vid_reg(EGA_GC, GC_SET_RESET, 0);               /* black */
    vid_reg(EGA_GC, GC_BIT_MASK, left); ega_latched(at, GC_BIT_MASK);
    vid_reg(EGA_GC, GC_BIT_MASK, right); ega_latched((uint16_t)(at + 1), GC_BIT_MASK);
    at -= ROW;
    for (int k = 0; k < 32; k++, at -= 2 * ROW) {
        filled--;
        vid_reg(EGA_GC, GC_SET_RESET, (filled & 0x80) ? 0 : colour);
        vid_reg(EGA_GC, GC_BIT_MASK, left); ega_latched(at, GC_BIT_MASK);
        vid_reg(EGA_GC, GC_BIT_MASK, right); ega_latched((uint16_t)(at + 1), GC_BIT_MASK);
        vid_reg(EGA_GC, GC_SET_RESET, 0);
        vid_reg(EGA_GC, GC_BIT_MASK, right); ega_latched((uint16_t)(at + 1 - ROW), GC_BIT_MASK);
        vid_reg(EGA_GC, GC_BIT_MASK, left); ega_latched((uint16_t)(at - ROW), GC_BIT_MASK);
    }
    vid_reg(EGA_GC, GC_ENABLE_SR, 0);
}

#if GAME_LIFT
// @lift 1C71 far plain=ega_bar_draw
/* di = x byte, ch = units filled, cl = colour; ds, es, si, di kept; bx = the bit masks */
void ega_bar(void)
{
    const Mm1Screen *s = scr();
    uint16_t at = (uint16_t)(di + s->shown.mem + vid_row(s->shown.fine_y) + ((s->shown.fine_x & 8) ? 1 : 0));
    bx = (s->shown.fine_x & 4) ? 0xF00F : 0x00FF;
    ega_bar_draw(di, ch, cl);
    ch -= 32;
    ax = GC_ENABLE_SR; dx = EGA_GC;
    set_cf((uint16_t)(at - ROW - 31 * 2 * ROW - ROW) < ROW); set_zf(1);
}
#endif /* GAME_LIFT */

/* ---- sprites ---- */

/* blit the sprite being drawn (spr: cols by rows) from seg:src to page offset at in the page
   shown, each column a mask byte and 4 planes. Masked (the usual), the mask is ANDed with the
   page's tile masks, so the sprite goes behind the tiles that have one. (The time: the
   original's instructions, 25 or 24 a byte, 4 a row and 25) */
static void ega_sprite_blit(uint16_t seg, uint16_t src, uint16_t at)
{
    Mm1Screen *s = scr();
    Mm1SpriteDraw *d = &s->spr;
    at += s->shown.mem;
    d->src_skip = (uint16_t)(5 * ((d->units & 0xFF00) | (uint8_t)(d->units - d->cols)));
    d->dst_skip = (uint8_t)(ROW - d->cols);
    int masked = !(s->vflags & (VF_NO_MASKING | VF_OPAQUE));
    int cols = d->cols ? d->cols : 256, rows = d->rows ? d->rows : 256;
    spend(17 + (masked ? 8 : 7) + rows * (4 + (masked ? 25 : 24) * cols));
    uint16_t n = d->rows;
    do {
        for (int c = 0; c < cols; c++, at++) {
            uint8_t m = M8(seg, src++);
            if (masked) m &= D8(at);
            vid_reg(EGA_GC, GC_BIT_MASK, m);        /* where the sprite shows */
            (void)M8(VSEG_EGA, at);                 /* the latches keep the rest */
            for (int plane = 0; plane < 4; plane++) {
                vid_reg(EGA_SEQ, SEQ_MAP_MASK, (uint8_t)(1 << plane));
                SET8(VSEG_EGA, at, M8(seg, src++));
            }
        }
        src += d->src_skip;
        at += d->dst_skip;
    } while (--n);
    vid_reg(EGA_GC, GC_BIT_MASK, 0xFF);
    vid_reg(EGA_SEQ, SEQ_MAP_MASK, 0x0F);
}

#if GAME_LIFT
/* what the blit leaves, from where it started */
static void ega_blit_regs(uint16_t src, uint16_t at)
{
    const Mm1Screen *s = scr();
    const Mm1SpriteDraw *d = &s->spr;
    uint16_t rows = d->rows ? d->rows : 0x100, cols = d->cols ? d->cols : 0x100;
    at += s->shown.mem;
    si = (uint16_t)(src + rows * (cols * 5 + d->src_skip));
    di = (uint16_t)(at + rows * (cols + d->dst_skip));
    flags_add16((uint16_t)(di - d->dst_skip), d->dst_skip);
    es = VSEG_EGA; bx = d->dst_skip; cx = 0;
    dx = EGA_SEQ; ax = 0x0F00 | SEQ_MAP_MASK;
}

// @lift 0000:8838 far timed plain=ega_sprite_blit
/* ds:si = the data, di = the page offset (without the page) */
void mm1_ega_blit_sprite(void)
{
    uint16_t src = si, at = di;
    ega_sprite_blit(ds, src, at);
    ega_blit_regs(src, at);
}
#endif /* GAME_LIFT */

/* draw sprite queue entry q: picks the copy shifted 4 pixels if needed, clips it to the screen's
   left and right, mirrors the data in place if it faces the wrong way, and blits it.
   (The time: the original's instructions on each path) */
static VdrvSprite ega_sprite_draw(const Mm1Sprite *q)
{
    Mm1Screen *s = scr();
    Mm1SpriteDraw *d = &s->spr;
    VdrvSprite r = { 0 };
    spend(23 + 6 + 7 + 5);
    s->vflags |= q->mode;
    d->mirror = q->facing;
    d->cols = q->units;
    d->rows = q->rows;
    d->units = q->all_units;
    d->all_rows = q->all_rows;
    d->size = q->size;
    uint16_t seg = q->data_seg, src = q->data, skip = q->skip;
    if (q->x & 4) {                                 /* the copy shifted 4 pixels */
        spend(4);
        d->units++;
        d->cols++;
        src += d->size + 1;
    }
    d->mirror ^= M8(seg, (uint16_t)(src - 1));      /* is the data mirrored now? */
    uint16_t base = src, at = V16((uint16_t)(0x13C8 + q->line));
    if (skip) {
        spend(4 + 3 * skip);
        src += (uint16_t)(skip * d->units * 5);
    }
    int16_t col = (int16_t)(q->x - (s->shown.x & 0xFFF0)) >> 3;  /* screen byte */
    if (col < 0) {                                  /* off the left edge: cut */
        uint16_t cut = (uint16_t)-col;
        int8_t width = (int8_t)d->cols;
        d->cols -= (uint8_t)cut;
        spend(3);
        if (!(width > (int8_t)(uint8_t)cut)) { spend(1); r.cut = cut; r.src = src; goto done; }
        spend(5);
        src += cut * 5;
        col = 0;
    }
    at += (uint16_t)col;
    uint16_t over = (uint16_t)(d->cols + col - ROW);
    spend(6 + 2 + 1);
    if ((int16_t)over > 0) { d->cols -= (uint8_t)over; spend(1); }  /* off the right edge */
    if (d->mirror & SPR_MIRROR) {                   /* mirror the data (all frames) */
        r.mirrored = 1;
        vdrv_mirror(seg, base, d->units, d->all_rows, 5, 13 + 2, 2 + 4, 2 + 5, 11);
    }
    r.drawn = 1; r.src = src; r.at = at; r.over = over;
    ega_sprite_blit(seg, src, at);
    if (VTAP_ON) {
        VtEvent e = { 0 };
        e.op = VT_SPRITE; e.page = s->shown.mem; e.key = (uint32_t)seg << 16 | q->data;
        e.x = (int16_t)(q->x - (s->shown.x & 0xFFF0)) & ~3; e.y = q->line / 2; e.skip = q->skip; e.rows = d->rows;
        e.mx = q->x; e.sx = s->shown.x & 0xFFF0;
        e.flags = ((q->facing & SPR_MIRROR) ? VT_F_MIRROR : 0) | (!(s->vflags & (VF_NO_MASKING | VF_OPAQUE)) ? VT_F_MASK : 0);
        vtap(&e);
    }
done:
    s->vflags &= ~VF_OPAQUE;
    return r;
}

#if GAME_LIFT
// @lift 1D0D near timed plain=ega_sprite_draw
/* bx = the queue entry (code segment), kept. Leaves ds = di = data segment, zf if no
   flags are left */
void ega_sprite(void)
{
    uint16_t sbx = bx;
    VdrvSprite r = ega_sprite_draw(mm1_sprite_at(bx));
    if (r.drawn) ega_blit_regs(r.src, r.at);
    else {
        es = DATA_SEG; si = r.src; cx = r.cut; dx = 0;
        ax = scr()->shown.x & 0xFFF0;
    }
    di = DATA_SEG; ds = di;
    bx = sbx;
    set_cf(0); set_zf(scr()->vflags == 0);
}
#endif /* GAME_LIFT */

/* ---- the screen ---- */

/* the page drawn after back (the pages move on by a page, back to the first after the third) */
static uint16_t ega_next_page(uint16_t back)
{
    uint16_t p = (uint16_t)(back + PAGE_SIZE);
    return p > PAGE_THIRD ? PAGE_FIRST : p;
}

/* the display start and panning, set in the retrace */
static void ega_display(uint16_t start, uint8_t pan)
{
    uint16_t crtc = M16(BIOS_SEG, BIOS_CRTC);
    set_if(0);
    vid_reg(crtc, CRTC_START_HI, (uint8_t)(start >> 8));
    vid_reg(crtc, CRTC_START_LO, (uint8_t)start);
    if (VTAP_ON) ega_tap_show(start);
    set_if(1);
    vid_wait_retrace((uint16_t)(crtc + CRTC_STATUS));
    set_if(0);
    outb(EGA_ATTR, ATTR_PANNING);
    outb(EGA_ATTR, pan);
    if (VTAP_ON) { VtEvent e = { 0 }; e.op = VT_PAN; e.x = pan; vtap(&e); }
    set_if(1);
}

/* show the page: display start and pixel panning from the camera. Returns the other page
   (where the next frame is drawn). */
static uint16_t ega_page_show(void)
{
    const Mm1Screen *s = scr();
    uint16_t start = (uint16_t)(s->shown.mem + ((s->shown.fine_x & 8) ? 1 : 0) + vid_row(s->shown.fine_y));
    ega_display(start, s->shown.fine_x & 4);
    return ega_next_page(s->back.mem);
}

#if GAME_LIFT
// @lift 1E3A near plain=ega_page_show
/* returns bx = the other page */
void ega_show(void)
{
    const Mm1Screen *s = scr();
    uint16_t start = (uint16_t)(s->shown.mem + ((s->shown.fine_x & 8) ? 1 : 0) + vid_row(s->shown.fine_y));
    bx = ega_page_show();
    es = BIOS_SEG;
    cx = (s->shown.fine_x & 0xFF00) | (s->shown.fine_x & 4);
    si = (uint16_t)(s->shown.fine_y * 2);
    dx = EGA_ATTR;
    ax = (uint16_t)((start & 0xFF) << 8 | cl);
    flags_sub16((uint16_t)(s->back.mem + PAGE_SIZE), PAGE_THIRD);
}
#endif /* GAME_LIFT */

/* draw the animated tiles in view */
static void ega_anim_draw(void)
{
    vid_reg(EGA_GC, GC_MODE, 1);
    vdrv_anim_view(VSEG_EGA, scr()->shown.mem, 2, TILE_ROWS - 2 * VIEW_COLS);
    vid_reg(EGA_GC, GC_MODE, 0);
}

#if GAME_LIFT
// @lift 1E97 near plain=ega_anim_draw
/* ds, si, di kept; bl = the last tile in view */
void ega_anim_tiles(void)
{
    uint16_t sds = ds, sdi = di, ssi = si;
    const Mm1Screen *s = scr();
    uint16_t last = (uint16_t)(s->shown.map_at + (VIEW_ROWS - 1) * s->width);
    ega_anim_draw();
    es = VSEG_EGA;
    bx = D8((uint16_t)(last + VIEW_COLS - 1));
    cx = 0; dx = EGA_GC; ax = GC_MODE;
    flags_add16(last, s->width);
    si = ssi; di = sdi; ds = sds;
}
#endif /* GAME_LIFT */

/* the start of the back page as the screen routines see it (the page after the one drawn) */
static uint16_t ega_other_page(void)
{
    return ega_next_page(scr()->back.mem);
}

/* where screen row line / 2, tile column col is on that page */
static uint16_t ega_screen_at(uint16_t line, uint16_t col)
{
    return (uint16_t)(ega_other_page() + V16((uint16_t)(0x13C8 + line)) + col * 2);
}

/* tile straight onto the screen page: screen row line / 2, tile column col */
static void ega_screen_tile_put(uint8_t tile, uint16_t line, uint16_t col)
{
    uint16_t at = ega_screen_at(line, col), src = (uint16_t)(tile * TILE_BYTES + ega_tile_masks);
    if (VTAP_ON) vtap_foreign(ega_other_page());
    vid_reg(EGA_GC, GC_MODE, 1);
    for (int r = 0; r < 16; r++, src += 2, at += ROW)
        for (int i = 0; i < 2; i++) SET8(VSEG_EGA, (uint16_t)(at + i), M8(VSEG_EGA, (uint16_t)(src + i)));
    vid_reg(EGA_GC, GC_MODE, 0);
}

#if GAME_LIFT
// @lift 1EE7 near plain=ega_screen_tile_put
/* ah = the tile, bx = screen row (row_ofs index), cx = tile column; di is left after it */
void ega_screen_tile(void)
{
    uint16_t at = ega_screen_at(bx, cx);
    ega_screen_tile_put(ah, bx, cx);
    di = (uint16_t)(at + TILE_ROWS);
    flags_add16((uint16_t)(at + 15 * ROW + 1), ROW - 1);
    ax = GC_MODE; dx = EGA_GC;
}
#endif /* GAME_LIFT */

/* an energy bar straight onto the screen page at screen row line / 2, column col: filled of
   32 units in colour */
static void ega_screen_bar_put(uint16_t line, uint16_t col, uint8_t filled, uint8_t colour)
{
    uint16_t at = ega_screen_at(line, col);
    if (VTAP_ON) vtap_foreign(ega_other_page());
    vid_reg(EGA_GC, GC_ENABLE_SR, 0x0F);
    vid_reg(EGA_GC, GC_SET_RESET, 0);
    vid_reg(EGA_GC, GC_BIT_MASK, 0x0F); ega_latched(at, GC_BIT_MASK);
    vid_reg(EGA_GC, GC_BIT_MASK, 0xF0); ega_latched((uint16_t)(at + 1), GC_BIT_MASK);
    at -= ROW;
    for (int k = 0; k < 32; k++, at -= 2 * ROW) {
        filled--;
        vid_reg(EGA_GC, GC_SET_RESET, (filled & 0x80) ? 0 : colour);
        vid_reg(EGA_GC, GC_BIT_MASK, 0x0F); ega_latched(at, GC_BIT_MASK);
        vid_reg(EGA_GC, GC_BIT_MASK, 0xF0); ega_latched((uint16_t)(at + 1), GC_BIT_MASK);
        vid_reg(EGA_GC, GC_SET_RESET, 0);
        vid_reg(EGA_GC, GC_BIT_MASK, 0xF0); ega_latched((uint16_t)(at + 1 - ROW), GC_BIT_MASK);
        vid_reg(EGA_GC, GC_BIT_MASK, 0x0F); ega_latched((uint16_t)(at - ROW), GC_BIT_MASK);
    }
    vid_reg(EGA_GC, GC_ENABLE_SR, 0);
}

#if GAME_LIFT
// @lift 1F3F near plain=ega_screen_bar_put
/* bx = screen row, cx = column, dh = units filled, dl = colour; di is left after it */
void ega_screen_bar(void)
{
    uint16_t at = ega_screen_at(bx, cx);
    ega_screen_bar_put(bx, cx, dh, dl);
    di = (uint16_t)(at - ROW - 32 * 2 * ROW);
    flags_sub16((uint16_t)(di + ROW), ROW);
    ax = GC_ENABLE_SR; dx = EGA_GC;
}
#endif /* GAME_LIFT */

/* back to the first pages, and draw the whole view into the one shown */
static void ega_view_redraw(void)
{
    Mm1Screen *s = scr();
    s->shown.mem = PAGE_SECOND;
    s->back.mem = PAGE_THIRD;
    vid_reg(EGA_GC, GC_MODE, 1);
    uint16_t at = s->shown.mem, map = s->shown.map_at;
    for (int r = 0; r < VIEW_ROWS; r++, at += 16 * ROW, map += s->width)
        for (int c = 0; c < VIEW_COLS; c++) ega_tile_draw(D8((uint16_t)(map + c)), (uint16_t)(at + 2 * c));
    vid_reg(EGA_GC, GC_MODE, 0);
}

#if GAME_LIFT
// @lift 1FC8 near plain=ega_view_redraw
void ega_redraw(void)
{
    const Mm1Screen *s = scr();
    ega_view_redraw();
    uint16_t last = (uint16_t)(s->shown.map_at + (VIEW_ROWS - 1) * s->width);
    es = VSEG_EGA;
    di = (uint16_t)(PAGE_SECOND + VIEW_ROWS * 16 * ROW);
    bx = (uint16_t)(last + s->width);
    si = (uint16_t)(D8((uint16_t)(last + VIEW_COLS - 1)) * TILE_BYTES + ega_tile_masks + TILE_BYTES);
    cx = 0; ax = GC_MODE; dx = EGA_GC;
    flags_add16(last, s->width);
}
#endif /* GAME_LIFT */

/* clear the screen to colour 9 and show the first page from its start */
static void ega_screen_clear(void)
{
    Mm1Screen *s = scr();
    s->shown.x = 0;
    s->shown.y = 0;
    s->shown.mem = PAGE_FIRST;
    if (VTAP_ON) vtap_foreign(PAGE_FIRST);
    ega_display(PAGE_FIRST, 0);
    vid_reg(EGA_GC, GC_ENABLE_SR, 0x0F);
    vid_reg(EGA_GC, GC_SET_RESET, 9);
    for (uint16_t at = PAGE_FIRST; at < PAGE_FIRST + PAGE_SIZE; at++) SET8(VSEG_EGA, at, 0);
    vid_reg(EGA_GC, GC_ENABLE_SR, 0);
}

#if GAME_LIFT
// @lift 2012 near plain=ega_screen_clear
void ega_clear(void)
{
    ega_screen_clear();
    es = VSEG_EGA; di = PAGE_FIRST + PAGE_SIZE; cx = 0;
    bx = PAGE_FIRST; ax = GC_ENABLE_SR; dx = EGA_GC;
    set_cf(0); set_zf(1);
}
#endif /* GAME_LIFT */

/* nothing to copy to the screen: the page is the screen */
static void ega_page_present(void)
{
}

#if GAME_LIFT
// @lift 2078 near plain=ega_page_present
void ega_present(void)
{
    ega_page_present();
}
#endif /* GAME_LIFT */

/* nothing to free */
static int ega_buffers_free(void)
{
    return 1;
}

#if GAME_LIFT
// @lift 2079 near plain=ega_buffers_free
/* cf clear */
void ega_free(void)
{
    set_cf(!ega_buffers_free());
}
#endif /* GAME_LIFT */

/* the mirror table: each byte's 8 pixels in the other order */
static void ega_flip_table(void)
{
    for (int b = 0; b < 0x100; b++) {
        uint8_t m = 0;
        for (int k = 0; k < 8; k++) if (b & (1 << k)) m |= 0x80 >> k;
        vid_flip(b) = m;
    }
}

static const uint16_t ega_entries[VDRV_ENTRIES] = {
    0x195D, 0x19BC, 0x1A2F, 0x1A92, 0x1AEF, 0x1AAD, 0x1B2C, 0x1C71, 0x1D0D,
    0x1E3A, 0x1E97, 0x1EE7, 0x1F3F, 0x1FC8, 0x2012, 0x2078, 0x2079,
};

/* set up EGA: mode 0Dh, the palette, 42-byte rows, the vertical display end (BFh, 7Fh on a
   VGA), the row offsets, the mirror table and the driver's table */
static int ega_mode_init(void)
{
    Mm1Screen *s = scr();
    sh_bios_mode(0x0D);
    sh_bios_palette(game_dseg, ega_palette);
    set_if(0);
    SET8(BIOS_SEG, BIOS_COLUMNS, ROW);
    SET16(BIOS_SEG, BIOS_PAGE_SIZE, (uint16_t)(M8(BIOS_SEG, BIOS_ROWS) * ROW));
    uint16_t crtc = M16(BIOS_SEG, BIOS_CRTC);
    vid_reg(crtc, CRTC_OFFSET, ROW / 2);
    vid_reg(crtc, CRTC_VDE, (s->vflags & VF_VGA) ? 0x7F : 0xBF);
    set_if(1);
    for (int r = 0; r < 0xD0; r++) vid_row(r) = (uint16_t)(r * ROW);
    ega_flip_table();
    s->shown.mem = PAGE_SECOND;
    s->back.mem = PAGE_THIRD;
    vdrv_install(ega_entries);
    if (VTAP_ON) ega_tap_mode();
    return 1;
}

#if GAME_LIFT
// @lift 207B near plain=ega_mode_init
/* cf clear */
void mm1_ega_init(void)
{
    ds = DATA_SEG;
    ega_mode_init();
    es = BIOS_SEG;
    dx = M16(BIOS_SEG, BIOS_CRTC);
    ax = 0x2079; bx = 0x100; cx = 0;
    set_cf(0); set_zf(1);                           /* zf from the last inc ah */
}
#endif /* GAME_LIFT */

const Mm1VideoDriver mm1_vdrv_ega = {
    "EGA", ega_entries, ega_mode_init, ega_buffers_free, ega_row_load, ega_sprite_prep,
    ega_tile_load, ega_mask_load, ega_map_tile_draw, ega_scroll_by, ega_bar_draw, ega_sprite_draw,
    ega_page_show, ega_anim_draw, ega_screen_tile_put, ega_screen_bar_put, ega_view_redraw,
    ega_screen_clear, ega_page_present, ega_tile_put,
};
