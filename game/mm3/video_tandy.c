/* video_tandy.c - Mega Man 3's Tandy driver: 320x200 in 16 colours (mode 9), two pixels a
 * byte. Pages are 336x208 buffers in main memory (168 bytes a row) copied to the screen's four
 * banks at B800, with a background copy of each page for masking. Sprites are a mask byte and a
 * pixel byte for each 2 pixels.
 *
 * The shipped game never uses it: the setup screen's Tandy choice runs the CGA driver (the
 * table at 5054 points to 7EFA). And it could not work: its init does not allocate the
 * blocks at 590A, 5916, 591A, 591E and 590C the game loads into, nor set the 5E1B, 5E21 and
 * 5E27 routines, and its sprite converter takes ds and es the other way round from how the
 * game calls it, and its row loader clears the cx the game's picture loader counts rows in.
 * So none of this is reached as the game is; tests/mm3_p1_tandy.txt and mm3_p1_cga_options.txt
 * reach the drawing routines by pointing the driver table of a running CGA game at them.
 *
 * Plain C: a function per operation (mm3_video_tandy at the end), each followed by the routine
 * for register code; the wrappers are exact (those the tests reach are checked). */
#include "video.h"

#define TANDY_ROW       0xA8            /* bytes a row of a page (336 pixels) */
#define TANDY_SCREEN_ROW 0xA0           /* and of the screen */
#define TANDY_TILE_ROWS (16 * TANDY_ROW)
#define TANDY_PAGE_SIZE 0x8880          /* 208 rows */
#define TANDY_TILE_BYTES 128            /* 8 bytes a row */
#define TANDY_TILE_MASKS 0x8000         /* in the tiles' block, the masks after the tiles */
#define TANDY_BANK      0x2000          /* the screen's rows go round four banks */
#define TANDY_VIEW_ROWS 13
#define TANDY_COLOURS   0x5068          /* the 16 palette entries */
#define tandy_tiles_seg buf_seg(BUF_592A)
#define tandy_page0     buf_seg(BUF_592C)
#define tandy_page1     buf_seg(BUF_592E)
#define tandy_back0     buf_seg(BUF_5930)
#define tandy_back1     buf_seg(BUF_5932)

static Mm3Screen *scr(void) { return mm3_screen(); }
static int tandy_masking(void) { return !(scr()->vflags & VF_NO_MASKING); }

/* rotates through the carry, as the 8086 does them, for the bit shuffling below */
static inline uint8_t rcl8(uint8_t v, int *cf) { int out = v >> 7; v = (uint8_t)(v << 1 | *cf); *cf = out; return v; }

/* ---- loading ---- */

/* column col of load_buf (4 planes of 40 bytes) as 4 bytes of two pixels (plane 3 high), by the
   original's rotates through the carry: c, a (al) and p (bl, bh, dl, dh: the planes) go in and
   come out as the rotates leave them */
static void tandy_row_column(int col, int *c, uint8_t *a, uint8_t p[4], uint8_t out[4])
{
    for (int pl = 0; pl < 4; pl++) p[pl] = load_buf(pl * 40 + col);
    for (int k = 0; k < 4; k++) {
        for (int px = 0; px < 2; px++)
            for (int pl = 3; pl >= 0; pl--) {
                p[pl] = rcl8(p[pl], c);
                *a = rcl8(*a, c);
            }
        out[k] = *a;
    }
}

/* a row of 320 pixels from load_buf (4 planes of 40 bytes) to the draw page at load_ptr, and
   load_ptr a row down */
static void tandy_row_put(void)
{
    uint16_t seg = scr()->cur.page, at = load_ptr;
    int c = 0;
    uint8_t a = 0, p[4], out[4];
    for (int col = 0; col < 40; col++) {
        tandy_row_column(col, &c, &a, p, out);
        for (int k = 0; k < 4; k++) SET8(seg, at++, out[k]);
    }
    load_ptr += TANDY_ROW;
}

#if GAME_LIFT
// @lift 6CA9 near plain=tandy_row_put
/* 5E09. di kept; cx = 0 where the game's picture loader counts rows in cx (one more reason the
   driver cannot work); al, bx, dx, cf as the rotates leave them. Not reached by the tests. */
void tandy_put_row(void)
{
    uint16_t ptr = load_ptr;
    int c = get_cf();
    uint8_t a = al, p[4], out[4];
    for (int col = 0; col < 40; col++) tandy_row_column(col, &c, &a, p, out);
    tandy_row_put();
    es = scr()->cur.page;
    si = LOAD_BUF + 40;
    al = a;
    bx = (uint16_t)(p[1] << 8 | p[0]);
    dx = (uint16_t)(p[3] << 8 | p[2]);
    cx = 0;
    flags_add16(ptr, TANDY_ROW);
}
#endif /* GAME_LIFT */

/* convert sprites in place, from the end back: n groups of a mask byte and 4 plane bytes become
   8 bytes, mask and pixels interleaved. The original reads load_ptr and load_count at vars:
   (es) and the sprites at data: (ds), the other way round from how the game calls it; load_ptr
   is set to their end, and the flag byte before them is shifted left by 2 */
static void tandy_sprites_convert_at(uint16_t vars, uint16_t data)
{
    uint16_t start = M16(vars, 0x55C8), n = M16(vars, 0x55CE);
    SET8(data, (uint16_t)(start - 5), (uint8_t)(M8(data, (uint16_t)(start - 5)) << 2));
    uint16_t s = (uint16_t)(n * 5 + start - 5), d = (uint16_t)(n * 8 + start - 2);
    SET16(vars, 0x55C8, (uint16_t)(n * 8 + start));
    do {
        uint8_t mask = M8(data, s), p[4], v = 0;
        for (int pl = 0; pl < 4; pl++) p[pl] = M8(data, (uint16_t)(s + 1 + pl));
        for (int k = 0; k < 4; k++, d -= 2, mask >>= 2)     /* each mask bit covers a pixel: 4 bits */
            SET8(data, d, (uint8_t)~((mask & 1 ? 0x0F : 0) | (mask & 2 ? 0xF0 : 0)));
        d += 3;
        for (int k = 0; k < 4; k++, d += 2) {   /* two pixels a byte, plane 3 high */
            for (int px = 0; px < 2; px++)
                for (int pl = 3; pl >= 0; pl--) {
                    v = (uint8_t)(v << 1 | p[pl] >> 7);
                    p[pl] <<= 1;
                }
            SET8(data, d, v);
        }
        s -= 5;
        d -= 0x0B;
    } while (--n);
}

/* as the game calls it: es = the sprites' segment, ds = the game's (so it would write over the
   game) */
static void tandy_sprites_convert(uint16_t seg)
{
    tandy_sprites_convert_at(seg, game_dseg);
}

#if GAME_LIFT
// @lift 6CED near plain=tandy_sprites_convert_at
/* 5E0B: si, di kept; ah = the last mask byte, al the last pixel byte. Not reached by the tests
   (as the game calls it, it would write over the game). */
void tandy_convert_sprites(void)
{
    uint16_t start = M16(es, 0x55C8);
    tandy_sprites_convert_at(es, ds);
    ax = (uint16_t)(M8(ds, start) << 8 | M8(ds, (uint16_t)(start + 7)));
    bx = 0; dx = 0;                             /* all shifted out */
    cx = 0;
    flags_sub16((uint16_t)(start + 9), 0x0B);
}
#endif /* GAME_LIFT */

/* a 16x16 tile from load_buf (rows of 4 planes x 2 bytes) to the tiles' block at at, 8 bytes a
   row: the left 8 pixels at at..at+3, the right ones 4 on; returns where the next goes. The
   original rotates the planes through the carry in load_buf, which is left rotated, with the
   bits of spill (its al) passing through: so does this. (The carry starts each row clear.) */
static uint16_t tandy_tile_store_spill(uint16_t at, uint8_t spill)
{
    uint8_t a = spill;
    for (int row = 0; row < 16; row++, at += 4) {
        int c = 0;                              /* add di, 0 / add si, 8 */
        for (int k = 0; k < 4; k++, at++)
            for (int half = 0; half < 2; half++) {
                for (int px = 0; px < 2; px++)
                    for (int pl = 3; pl >= 0; pl--) {
                        uint16_t b = (uint16_t)(row * 8 + pl * 2 + half);
                        load_buf(b) = rcl8(load_buf(b), &c);
                        a = rcl8(a, &c);
                    }
                SET8(tandy_tiles_seg, (uint16_t)(at + half * 4), a);
            }
    }
    return at;
}

/* the same as the driver table's operation (nothing to spill) */
static uint16_t tandy_tile_store(uint16_t at)
{
    return tandy_tile_store_spill(at, 0);
}

#if GAME_LIFT
// @lift 6D82 near plain=tandy_tile_store_spill
/* 5E0D: di = where, moves on 128. al = the last byte, ah kept. Not reached by the tests. */
void tandy_store_tile(void)
{
    di = tandy_tile_store_spill(di, al);
    es = tandy_tiles_seg;
    si = LOAD_BUF + 16 * 8;
    al = M8(es, (uint16_t)(di - 1));
    cx = 0;
    set_cf(0); set_zf(di == 0);                 /* sub di, 0 */
}
#endif /* GAME_LIFT */

/* a mask byte's 8 bits, the low 4 or the high 4, as 4 pixels of 4 bits (bit 0 the lowest) in
   the order they are stored */
static uint16_t tandy_mask_word(uint8_t bits)
{
    uint16_t w = 0;
    for (int k = 0; k < 4; k++) w = (uint16_t)(w >> 4 | (bits >> k & 1 ? 0xF000 : 0));
    return (uint16_t)(w << 8 | w >> 8);
}

/* with masking on, the tile's mask from load_buf to the tiles' block at at + 8000h (8 bytes a
   row, as the tile); returns where the next goes */
static uint16_t tandy_tile_mask_store(uint16_t at)
{
    if (!tandy_masking()) return at;
    for (int k = 0; k < 32; k++, at += 4) {
        uint8_t m = load_buf(k);
        SET16(tandy_tiles_seg, (uint16_t)(at + TANDY_TILE_MASKS + 2), tandy_mask_word(m & 0x0F));
        SET16(tandy_tiles_seg, (uint16_t)(at + TANDY_TILE_MASKS), tandy_mask_word(m >> 4));
    }
    return at;
}

#if GAME_LIFT
// @lift 6DDF near plain=tandy_tile_mask_store
/* 5E0F: di = where, moves on 128 (with masking). Not reached by the tests. */
void tandy_store_tile_mask(void)
{
    di = tandy_tile_mask_store(di);
    if (!tandy_masking()) { set_cf(0); set_zf(0); return; }
    es = tandy_tiles_seg;
    si = LOAD_BUF + 32;
    ax = M16(es, (uint16_t)(di + TANDY_TILE_MASKS - 4));
    bl = 0;
    cx = 0;
    flags_sub16((uint16_t)(di + TANDY_TILE_MASKS), TANDY_TILE_MASKS);
}
#endif /* GAME_LIFT */

/* ---- tiles ---- */

/* tile at seg:at (a page, 168 bytes a row), and with masking on its mask at back:at */
static void tandy_tile_put_back(uint8_t tile, uint16_t seg, uint16_t at, uint16_t back)
{
    uint16_t src = (uint16_t)(tile * TANDY_TILE_BYTES);
    int masking = tandy_masking();
    for (int row = 0; row < 16; row++, src += 8, at += TANDY_ROW) {
        if (masking)
            for (int k = 0; k < 8; k += 2)
                SET16(back, (uint16_t)(at + k), M16(tandy_tiles_seg, (uint16_t)(src + TANDY_TILE_MASKS + k)));
        for (int k = 0; k < 8; k++) SET8(seg, (uint16_t)(at + k), M8(tandy_tiles_seg, (uint16_t)(src + k)));
    }
}

#if GAME_LIFT
/* what the tile draw leaves in ax: the last mask word, without masking the tile's offset */
static uint16_t tandy_tile_ax(uint8_t tile)
{
    uint16_t src = (uint16_t)(tile * TANDY_TILE_BYTES);
    return tandy_masking() ? M16(tandy_tiles_seg, (uint16_t)(src + 15 * 8 + TANDY_TILE_MASKS + 6)) : src;
}

/* what the tile draw leaves, for tile at at: ax, si past the tile, di 16 rows down */
static void tandy_tile_regs(uint8_t tile, uint16_t at)
{
    ax = tandy_tile_ax(tile);
    si = (uint16_t)(tile * TANDY_TILE_BYTES + TANDY_TILE_BYTES);
    di = (uint16_t)(at + TANDY_TILE_ROWS);
    flags_add16((uint16_t)(at + 15 * TANDY_ROW + 8), TANDY_ROW - 8);
}

// @lift 6E2F near plain=tandy_tile_put_back
/* tile ah at es:di (a page), the mask at dx:di. ds, cx, dx kept */
void tandy_draw_tile_dx(void)
{
    uint8_t tile = ah;
    uint16_t at = di;
    tandy_tile_put_back(tile, es, at, dx);
    tandy_tile_regs(tile, at);
}
#endif /* GAME_LIFT */

/* tile at seg:at with its mask in the next page's background */
static void tandy_tile_put(uint8_t tile, uint16_t seg, uint16_t at)
{
    tandy_tile_put_back(tile, seg, at, scr()->next.back);
}

#if GAME_LIFT
// @lift 6E2A near plain=tandy_tile_put
/* 5E13: tile ah at es:di (a page); dx = the next page's background. cx kept */
void tandy_draw_tile(void)
{
    uint8_t tile = ah;
    uint16_t at = di;
    tandy_tile_put(tile, es, at);
    dx = scr()->next.back;
    tandy_tile_regs(tile, at);
}
#endif /* GAME_LIFT */

/* the next page's offset of map column col, row row */
static uint16_t tandy_map_at(uint16_t col, uint16_t row)
{
    const Mm3View *n = &scr()->next;
    return (uint16_t)((col - n->col) * 8 + row_offset((uint16_t)((row - n->row) << 5)));
}

/* map tile tile at map column col, row row on the next page */
static void tandy_map_tile_put(uint8_t tile, uint16_t col, uint16_t row)
{
    tandy_tile_put(tile, scr()->next.page, tandy_map_at(col, row));
}

#if GAME_LIFT
// @lift 6E91 near plain=tandy_map_tile_put
/* 5E11: ah = the tile, di = map column, bx = row; es kept. Not reached by the tests. */
void tandy_draw_map_tile(void)
{
    uint8_t tile = ah;
    uint16_t col = di, row = bx, at = tandy_map_at(col, row);
    tandy_map_tile_put(tile, col, row);
    bx = (uint16_t)((row - scr()->next.row) << 5);
    dx = scr()->next.back;
    tandy_tile_regs(tile, at);
}
#endif /* GAME_LIFT */

/* ---- scrolling ---- */

/* scroll the next view by right pixels across and down, as ega_scroll_by does, on the Tandy
   pages and their background copies */
static void tandy_scroll_view(int16_t right, int16_t down)
{
    Mm3Screen *s = scr();
    s->edges = 0;
    s->copy_from = 0;
    s->copy_to = 0;
    s->copy_count = TANDY_PAGE_SIZE;
    video_scroll_track(right, down, 8, TANDY_TILE_ROWS, 0);
    vid_copy(s->cur.page, s->copy_from, s->next.page, s->copy_to, s->copy_count);
    if (tandy_masking()) vid_copy(s->cur.back, s->copy_from, s->next.back, s->copy_to, s->copy_count);
    uint16_t map = s->next.map_at, at = 0;
    if (s->edges & (SCROLL_DOWN | SCROLL_UP)) {     /* a row: the bottom or the top */
        if (!(s->edges & SCROLL_UP)) { map += map_bottom_ofs; at += (TANDY_VIEW_ROWS - 1) * TANDY_TILE_ROWS; }
        for (int c = 0; c < VIEW_COLS; c++) tandy_tile_put(map_byte(map + c), s->next.page, (uint16_t)(at + 8 * c));
    }
    map = s->next.map_at; at = 0;
    if (s->edges & (SCROLL_RIGHT | SCROLL_LEFT)) {  /* a column: the right or the left */
        if (!(s->edges & SCROLL_LEFT)) { map += VIEW_COLS - 1; at += 8 * (VIEW_COLS - 1); }
        for (int r = 0; r < TANDY_VIEW_ROWS; r++, map += s->width)
            tandy_tile_put(map_byte(map), s->next.page, (uint16_t)(at + r * TANDY_TILE_ROWS));
    }
}

#if GAME_LIFT
// @lift 6EB7 near plain=tandy_scroll_view
/* 5E15: bx = pixels across, cx = down. ds, es, si, di kept; cx = 0; ax, dx as the last tile
   drawn leaves them (else ax = the map's segment, dx = its width) */
void tandy_scroll(void)
{
    tandy_scroll_view((int16_t)bx, (int16_t)cx);
    const Mm3Screen *s = scr();
    uint16_t map = s->next.map_at;
    if (s->edges & (SCROLL_RIGHT | SCROLL_LEFT)) {
        ax = tandy_tile_ax(map_byte(map + (s->edges & SCROLL_LEFT ? 0 : VIEW_COLS - 1) + (TANDY_VIEW_ROWS - 1) * s->width));
        dx = s->next.back;
    } else if (s->edges & (SCROLL_DOWN | SCROLL_UP)) {
        ax = tandy_tile_ax(map_byte(map + (s->edges & SCROLL_UP ? 0 : map_bottom_ofs) + VIEW_COLS - 1));
        dx = s->next.back;
    } else {
        ax = MAP_SEG;
        dx = s->width;
    }
    cx = 0;
    video_scroll_regs(TANDY_VIEW_ROWS);
}
#endif /* GAME_LIFT */

/* ---- energy bars ---- */

/* where a bar at column col (4 bytes) starts on the draw page */
static uint16_t tandy_bar_at(uint16_t col)
{
    const Mm3View *c = &scr()->cur;
    return (uint16_t)(col * 4 + row_offset(c->fine_y * 2) + (c->fine_x >> 1 & 6));
}

/* an energy bar on the draw page at column col, units of 32, in white (colour: not used):
   from the bottom, a lit row and a dark row a unit */
static void tandy_bar_put(uint16_t col, uint8_t units, uint8_t colour)
{
    (void)colour;
    uint16_t seg = scr()->cur.page, at = tandy_bar_at(col);
    for (int k = 0; k < 4; k++) SET8(seg, (uint16_t)(at + k), 0);
    at -= TANDY_ROW;
    for (int k = 0; k < 32; k++, at -= 2 * TANDY_ROW) {
        units--;
        uint8_t v = (units & 0x80) ? 0 : 0xFF;
        for (int b = 0; b < 4; b++) {
            SET8(seg, (uint16_t)(at + b), v);
            SET8(seg, (uint16_t)(at - TANDY_ROW + b), 0);
        }
    }
}

#if GAME_LIFT
// @lift 6FFC near plain=tandy_bar_put
/* 5E17: di = column, ch = units. es, di kept; cl = 0, bx = the last unit's (FFh lit) */
void tandy_draw_bar(void)
{
    uint16_t at = tandy_bar_at(di);
    uint8_t units = ch;
    tandy_bar_put(di, units, cl);
    ax = scr()->cur.fine_x >> 1 & 6;
    bx = (uint8_t)(units - 32) & 0x80 ? 0 : 0xFF;
    ch = (uint8_t)(units - 32);
    cl = 0;
    set_cf((uint16_t)(at - TANDY_ROW - 31 * 2 * TANDY_ROW) < 2 * TANDY_ROW);   /* the last move up */
    set_zf(1);
}
#endif /* GAME_LIFT */

/* ---- sprites ---- */

static int tandy_sprite_masked(void) { return !(scr()->vflags & (VF_NO_MASKING | VF_OPAQUE)); }

/* blit the sprite set up in spr from seg:src to page:at; with masking on, only where the
   background at back:at lets it */
static void tandy_sprite_put(uint16_t seg, uint16_t src, uint16_t page, uint16_t at, uint16_t back)
{
    Mm3SpriteDraw *d = &scr()->spr;
    d->src_skip = (uint16_t)(((d->stride & 0xFF00) | (uint8_t)(d->stride - d->cols)) << 1);
    d->dst_skip = (uint8_t)(TANDY_ROW - d->cols);
    int masked = tandy_sprite_masked(), cols = d->cols ? d->cols : 256;
    uint8_t rows = d->rows;
    do {
        for (int c = 0; c < cols; c++, src += 2, at++) {
            uint8_t v;
            if (masked) {
                uint8_t b = M8(back, at);
                v = (uint8_t)(((uint8_t)~b | M8(seg, src)) & M8(page, at));
                v |= b & M8(seg, (uint16_t)(src + 1));
            } else {
                v = (uint8_t)((M8(seg, src) & M8(page, at)) | M8(seg, (uint16_t)(src + 1)));
            }
            SET8(page, at, v);
        }
        src += d->src_skip;
        at += d->dst_skip;
    } while (--rows);
}

#if GAME_LIFT
/* what the blit leaves, from where it started: al the last byte written, ah with the mask its
   background and pixels (else 0), si, di, cx, the flags */
static void tandy_blit_regs(uint16_t seg, uint16_t src, uint16_t page, uint16_t at, uint16_t back, int masked)
{
    const Mm3SpriteDraw *d = &scr()->spr;
    uint16_t rows = d->rows ? d->rows : 0x100, cols = d->cols ? d->cols : 0x100;
    uint16_t last_src = (uint16_t)(src + (rows - 1) * (2 * cols + d->src_skip) + 2 * (cols - 1));
    uint16_t last_at = (uint16_t)(at + (rows - 1) * (cols + d->dst_skip) + cols - 1);
    al = M8(page, last_at);
    ah = masked ? M8(back, last_at) & M8(seg, (uint16_t)(last_src + 1)) : 0;
    si = (uint16_t)(src + rows * (2 * cols + d->src_skip));
    di = (uint16_t)(at + rows * (cols + d->dst_skip));
    flags_add16((uint16_t)(di - d->dst_skip), d->dst_skip);
    if (masked) es = page;
    cx = 0;
}

// @lift 7067 near plain=tandy_sprite_put
/* ds:si = the rows, to es:di (bx:di with masking), the background at dx:di */
void tandy_blit_sprite(void)
{
    uint16_t src = si, at = di;
    int masked = tandy_sprite_masked();
    uint16_t page = masked ? bx : es;
    tandy_sprite_put(ds, src, page, at, dx);
    tandy_blit_regs(ds, src, page, at, dx, masked);
}
#endif /* GAME_LIFT */

/* draw a sprite list entry on the draw page: cut at the left and right edges, its image
   mirrored in place when it faces the other way (each row's bytes in the other order, and the
   two pixels in each) */
static VideoSprite tandy_entry_draw(const Mm3Sprite *q)
{
    Mm3Screen *s = scr();
    Mm3SpriteDraw *d = &s->spr;
    VideoSprite r = { 0 };
    s->vflags |= q->vflags;
    d->mirror = q->facing;
    d->cols = q->cols;
    d->rows = q->rows;
    d->stride = q->stride;
    d->height = q->height;
    d->shift = q->shift;
    uint16_t seg = q->data_seg, src = q->data;
    d->mirror ^= M8(seg, (uint16_t)(src - 1));  /* the way the image faces now */
    uint16_t data = src, at = row_offset(q->line);
    src += (uint16_t)(q->skip * d->stride * 2); /* the rows above the screen */
    uint16_t col = (uint16_t)((int16_t)(q->x - (s->cur.x & 0xFFF0)) >> 1) & 0xFFFE;
    if (col & 0x8000) {                         /* off the left edge */
        uint16_t cut = (uint16_t)-col;
        uint8_t w = d->cols;
        d->cols = (uint8_t)(w - cut);
        if (!((int8_t)w > (int8_t)cut)) {
            r.cut = cut; r.at = at; r.src = src;
            goto done;
        }
        src += cut * 2;
        col = 0;
    }
    at += col;
    r.over = (uint16_t)(d->cols + col - TANDY_ROW);
    if ((int16_t)r.over > 0) d->cols -= (uint8_t)r.over;    /* off the right edge */
    if (d->mirror & SPR_MIRROR) {
        uint16_t span = (uint16_t)(d->stride * 2), row = data, n = d->height;
        r.mirrored = 1;
        SET8(seg, (uint16_t)(data - 1), (uint8_t)~M8(seg, (uint16_t)(data - 1)));
        do {
            uint16_t a = row, b = (uint16_t)(row + span - 2);
            do {
                uint16_t va = M16(seg, a), vb = M16(seg, b);
                SET16(seg, a, (uint16_t)((vb & 0x0F0F) << 4 | (vb & 0xF0F0) >> 4));
                SET16(seg, b, (uint16_t)((va & 0x0F0F) << 4 | (va & 0xF0F0) >> 4));
                a += 2; b -= 2;
            } while (a <= b);
            row += span;
        } while (--n);
    }
    r.drawn = 1;
    r.masked = (uint8_t)tandy_sprite_masked();
    r.src = src;
    r.at = at;
    tandy_sprite_put(seg, src, s->cur.page, at, s->cur.back);
done:
    s->vflags &= ~VF_OPAQUE;
    return r;
}

#if GAME_LIFT
// @lift 70E3 near plain=tandy_entry_draw
/* 5E19: bx = the entry. ds, si, bx kept; zf if no flags are left */
void tandy_draw_sprite(void)
{
    uint16_t sds = ds, ssi = si, sbx = bx;
    const Mm3Sprite *q = sprite_at(bx);
    VideoSprite r = tandy_entry_draw(q);
    const Mm3Screen *s = scr();
    if (r.drawn) {
        es = s->cur.page;
        dx = s->cur.back;
        tandy_blit_regs(q->data_seg, r.src, s->cur.page, r.at, s->cur.back, r.masked);
    } else {
        es = sds;
        cx = r.cut; di = r.at; dx = 0;
        ax = s->cur.x & 0xFFF0;
    }
    bx = sbx; si = ssi;
    flags_logic(s->vflags);
}
#endif /* GAME_LIFT */

/* ---- the screen ---- */

/* the rows of 168 bytes at seg:src to the screen's four banks, 192 rows of 160 bytes */
static void tandy_rows_copy(uint16_t seg, uint16_t src)
{
    uint16_t dst = 0;
    for (int k = 0; k < 0x30; k++, dst += TANDY_SCREEN_ROW)
        for (int bank = 0; bank < 4; bank++, src += TANDY_ROW)
            vid_copy(seg, src, VSEG_CGA, (uint16_t)(dst + bank * TANDY_BANK), TANDY_SCREEN_ROW);
}

#if GAME_LIFT
/* what the copy leaves */
static void tandy_copy_regs(void)
{
    es = VSEG_CGA;
    di = 0x30 * TANDY_SCREEN_ROW;
    cx = 0; dx = 1;
    flags_sub16(0x30 * TANDY_SCREEN_ROW + 3 * TANDY_BANK, 3 * TANDY_BANK);
}
#endif /* GAME_LIFT */

/* where the shown part of the draw page starts */
static uint16_t tandy_show_from(void)
{
    const Mm3View *c = &scr()->cur;
    return (uint16_t)((c->fine_x >> 1 & 6) + row_offset(c->fine_y * 2));
}

/* copy the draw page to the screen from the fine scroll (after a retrace if VF_WAIT_RETRACE),
   and swap the pages' background copies. Returns the draw page. */
static uint16_t tandy_page_show(void)
{
    Mm3Screen *s = scr();
    uint16_t src = tandy_show_from();
    if (s->vflags & VF_WAIT_RETRACE) {
        uint16_t status = vid_status_port();
        uint8_t v;
        do { v = inb(status); spend(3); } while (!(v & STATUS_VRETRACE));
        do { v = inb(status); spend(3); } while (v & STATUS_VRETRACE);
    }
    tandy_rows_copy(s->cur.page, src);
    uint16_t back = s->cur.back;
    s->cur.back = s->next.back;
    s->next.back = back;
    return s->cur.page;
}

#if GAME_LIFT
// @lift 71EC near plain=tandy_page_show
/* 5E1D: bx = the draw page, ax = its new background. ds kept */
void tandy_show_page(void)
{
    uint16_t src = tandy_show_from();
    bx = tandy_page_show();
    ax = scr()->cur.back;
    si = (uint16_t)(src + 0xC0 * TANDY_ROW);
    tandy_copy_regs();
}
#endif /* GAME_LIFT */

/* the animated tiles of the view on the draw page (unless Animation is off) */
static void tandy_tiles_animate(void)
{
    if (scr()->vflags & VF_NO_ANIMATION) return;
    video_anim_view(scr()->cur.page, 0, TANDY_VIEW_ROWS, 8, TANDY_TILE_ROWS, 0);
}

#if GAME_LIFT
// @lift 7278 near plain=tandy_tiles_animate
/* 5E1F: ds kept; bx = the last tile of the view; ax, dx as the tiles left them (ah from the
   map's segment, dx as it was, when none was drawn) */
void tandy_animate_tiles(void)
{
    uint16_t sds = ds;
    const Mm3Screen *s = scr();
    if (s->vflags & VF_NO_ANIMATION) { set_cf(0); set_zf(0); return; }
    ax = MAP_SEG;
    tandy_tiles_animate();
    video_anim_regs(TANDY_VIEW_ROWS);
    uint16_t last = (uint16_t)(s->cur.map_at + (TANDY_VIEW_ROWS - 1) * s->width);
    es = s->cur.page;
    di = TANDY_VIEW_ROWS * TANDY_TILE_ROWS;
    si = (uint16_t)(last + s->width);
    bx = map_byte(last + VIEW_COLS - 1);
    cx = 0;
    flags_add16(last, s->width);
    ds = sds;
}
#endif /* GAME_LIFT */

/* where row line / 4, tile column col is on the screen */
static uint16_t tandy_shown_at(uint16_t line, uint16_t col)
{
    uint16_t quarter = line >> 2;
    return (uint16_t)(row_offset(quarter) - (quarter << 2) + (col << 3));
}

/* tile straight on the screen at row line / 4, tile column col: four rows a bank round */
static void tandy_tile_put_shown(uint8_t tile, uint16_t line, uint16_t col)
{
    uint16_t at = tandy_shown_at(line, col), src = (uint16_t)(tile * TANDY_TILE_BYTES);
    for (int k = 0; k < 4; k++, at += TANDY_SCREEN_ROW)
        for (int bank = 0; bank < 4; bank++, src += 8)
            vid_copy(tandy_tiles_seg, src, VSEG_CGA, (uint16_t)(at + bank * TANDY_BANK), 8);
}

#if GAME_LIFT
// @lift 72BC near plain=tandy_tile_put_shown
/* 5E23: ah = the tile, bx = row (row_offset index), cx = column. ds, bx, cx, si kept */
void tandy_draw_tile_shown(void)
{
    uint16_t at = tandy_shown_at(bx, cx);
    tandy_tile_put_shown(ah, bx, cx);
    es = VSEG_CGA;
    ax = (uint16_t)(ah * TANDY_TILE_BYTES);
    di = (uint16_t)(at + 4 * TANDY_SCREEN_ROW);
    flags_sub16((uint16_t)(at + 3 * TANDY_SCREEN_ROW + 3 * TANDY_BANK + 8), 3 * TANDY_BANK + 8 - TANDY_SCREEN_ROW);
}
#endif /* GAME_LIFT */

/* the row above at on the screen, two banks back (round the four banks, a screen row up) */
static uint16_t tandy_banks_up(uint16_t at, uint16_t by)
{
    at -= by;
    if (at & 0x8000) at = (uint16_t)((at - TANDY_SCREEN_ROW) & 0x7FFF);
    return at;
}

/* where a bar shown at row line / 4, column col starts (the right half of its 8 bytes) */
static uint16_t tandy_bar_shown_at(uint16_t line, uint16_t col)
{
    uint16_t quarter = line >> 2, back = (uint16_t)(quarter << 2), at = row_offset(quarter & 0xFFFE);
    if (back & 4) {                             /* an odd row: the next bank */
        back &= 0xFFF8;
        at += 2 * TANDY_BANK;
    }
    return (uint16_t)(at - back + (col << 3) + 2);
}

/* an energy bar straight on the screen at row line / 4, column col: units of 32, from the
   bottom a lit row and a dark row (in white) */
static void tandy_bar_put_shown(uint16_t line, uint16_t col, uint8_t units, uint8_t colour)
{
    (void)colour;
    uint16_t at = tandy_bar_shown_at(line, col);
    for (int k = 0; k < 4; k++) SET8(VSEG_CGA, (uint16_t)(at + k), 0);
    at = tandy_banks_up(at, TANDY_BANK);        /* the row above */
    for (int k = 0; k < 32; k++) {
        units--;
        uint8_t v = (units & 0x80) ? 0 : 0xFF;
        for (int b = 0; b < 4; b++) SET8(VSEG_CGA, (uint16_t)(at + b), v);
        for (int b = 0; b < 4; b++) SET8(VSEG_CGA, (uint16_t)(at - TANDY_BANK + b), 0);
        at = tandy_banks_up(at, 2 * TANDY_BANK);
    }
}

#if GAME_LIFT
// @lift 7315 near plain=tandy_bar_put_shown
/* 5E25: bx = row, cx = column, dh = units (counted down by 32). es, bx, cx, si kept */
void tandy_draw_bar_shown(void)
{
    uint16_t at = tandy_banks_up(tandy_bar_shown_at(bx, cx), TANDY_BANK), before = at;
    tandy_bar_put_shown(bx, cx, dh, dl);
    for (int k = 0; k < 32; k++) before = at, at = tandy_banks_up(at, 2 * TANDY_BANK);
    dh -= 32;
    di = at;
    flags_sub16(before, 2 * TANDY_BANK);        /* the last move up */
    if ((uint16_t)(before - 2 * TANDY_BANK) & 0x8000) flags_logic(at);
}
#endif /* GAME_LIFT */

/* back to the first pages, and all the tiles of the view on the draw page */
static void tandy_screen_draw(void)
{
    Mm3Screen *s = scr();
    s->cur.page = tandy_page0;
    s->cur.back = tandy_back0;
    s->next.page = tandy_page1;
    s->next.back = tandy_back1;
    uint16_t at = 0, map = s->cur.map_at;
    for (int r = 0; r < TANDY_VIEW_ROWS; r++, at += TANDY_TILE_ROWS, map += s->width)
        for (int c = 0; c < VIEW_COLS; c++)
            tandy_tile_put_back(map_byte(map + c), s->cur.page, (uint16_t)(at + 8 * c), s->cur.back);
}

#if GAME_LIFT
// @lift 73AA near plain=tandy_screen_draw
/* 5E29: ds kept */
void tandy_draw_screen(void)
{
    const Mm3Screen *s = scr();
    tandy_screen_draw();
    uint16_t last = (uint16_t)(s->cur.map_at + (TANDY_VIEW_ROWS - 1) * s->width);
    uint8_t tile = map_byte(last + VIEW_COLS - 1);
    es = s->cur.page;
    dx = s->cur.back;
    ax = tandy_tile_ax(tile);
    si = (uint16_t)(tile * TANDY_TILE_BYTES + TANDY_TILE_BYTES);
    di = TANDY_VIEW_ROWS * TANDY_TILE_ROWS;
    bx = (uint16_t)(last + s->width);
    cx = 0;
    flags_add16(last, s->width);
}
#endif /* GAME_LIFT */

/* the first page to the screen */
static void tandy_page0_copy(void)
{
    tandy_rows_copy(tandy_page0, 0);
}

#if GAME_LIFT
// @lift 73FD near plain=tandy_page0_copy
/* 5E2B: ds, si, di kept. Not reached by the tests: the game never calls 5E2B. */
void tandy_copy_page0(void)
{
    uint16_t sdi = di;
    tandy_page0_copy();
    tandy_copy_regs();
    ax = VSEG_CGA;
    di = sdi;
}
#endif /* GAME_LIFT */

/* the blocks the Tandy driver frees, in order (the background copies only with masking) */
static const uint16_t tandy_freed[] = { BLOCK_590E, BLOCK_5912, BUF_592A, BUF_592C, BUF_592E, BUF_5930, BUF_5932 };
#define TANDY_FREED_BACKS 5

/* give the driver's memory back to DOS; 0 if it refused */
static int tandy_memory_free(void)
{
    for (int i = 0; i < (int)(sizeof tandy_freed / sizeof tandy_freed[0]); i++) {
        if (i == TANDY_FREED_BACKS && !tandy_masking()) break;
        if (video_dos_free(V16(tandy_freed[i]))) return 0;
    }
    return 1;
}

#if GAME_LIFT
// @lift 744B near plain=tandy_memory_free
/* 5E2D: cf set if DOS refused */
void tandy_free_memory(void)
{
    if (!tandy_memory_free()) return;
    if (!tandy_masking()) set_zf(0);
    set_cf(0);
}
#endif /* GAME_LIFT */

static const uint16_t tandy_entries[DRV_ENTRIES] = {     /* 0: not set */
    0x6CA9, 0x6CED, 0x6D82, 0x6DDF, 0x6E91, 0x6E2A, 0x6EB7, 0x6FFC, 0x70E3,
    0, 0x71EC, 0x7278, 0, 0x72BC, 0x7315, 0, 0x73AA, 0x73FD, 0x744B,
};

/* mode 9, the palette, the row table, the driver table and the pages (with masking, their
   background copies too). 0 if DOS has too little memory. */
static int tandy_mode_init(void)
{
    Mm3Screen *s = scr();
    uint16_t seg;
    sh_bios_mode(0x09);
    outb(TANDY_ARRAY, TANDY_BORDER);
    outb(TANDY_DATA, 0);
    for (int i = 0; i < 16; i++) {
        outb(TANDY_ARRAY, (uint8_t)(TANDY_PALETTE + i));
        outb(TANDY_DATA, V8(TANDY_COLOURS + i));
    }
    for (int r = 0; r < 0xD0; r++) row_offset(r * 2) = (uint16_t)(r * TANDY_ROW);
    video_install(tandy_entries);

    if (!video_dos_alloc(0x6C0, &seg)) return 0;
    block_seg(BLOCK_590E) = seg; block_size(BLOCK_590E) = 0x6C00;
    if (!video_dos_alloc(0xB40, &seg)) return 0;
    block_seg(BLOCK_5912) = seg; block_size(BLOCK_5912) = 0xB400;
    if (!video_dos_alloc(tandy_masking() ? 0x1000 : 0x800, &seg)) return 0;
    tandy_tiles_seg = seg;
    if (!video_dos_alloc(0x888, &seg)) return 0;
    tandy_page0 = s->cur.page = tandy_back0 = s->cur.back = seg;
    if (!video_dos_alloc(0x888, &seg)) return 0;
    tandy_page1 = s->next.page = tandy_back1 = s->next.back = seg;
    if (!tandy_masking()) return 1;
    if (!video_dos_alloc(0x888, &seg)) return 0;
    tandy_back0 = s->cur.back = seg;
    if (!video_dos_alloc(0x888, &seg)) return 0;
    tandy_back1 = s->next.back = seg;
    return 1;
}

#if GAME_LIFT
// @lift 749A near plain=tandy_mode_init
/* set up the Tandy. Returns cf set if DOS has too little memory. Not reached by the tests (the
   game crashes soon after it, see the top of this file). */
void tandy_init(void)
{
    int ok = tandy_mode_init();
    dx = TANDY_DATA;
    cx = 0;
    if (!ok) return;
    if (!tandy_masking()) set_zf(0);
    set_cf(0);
}
#endif /* GAME_LIFT */

const Mm3VideoDriver mm3_video_tandy = {
    "Tandy", tandy_entries, tandy_mode_init, tandy_memory_free, tandy_row_put, tandy_sprites_convert,
    tandy_tile_store, tandy_tile_mask_store, tandy_map_tile_put, tandy_tile_put, tandy_scroll_view,
    tandy_bar_put, tandy_entry_draw, NULL, tandy_page_show, tandy_tiles_animate,
    NULL, tandy_tile_put_shown, tandy_bar_put_shown, NULL, tandy_screen_draw,
    tandy_page0_copy,
};
