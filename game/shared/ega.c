/* ega.c - what MM1's EGA driver (vdrv_ega.c) and MM3's (video_ega.c) do the same way (ega.h). */
#include "ega.h"
#include "screen.h"
#include "vtap.h"

#define VSEG_EGA        0xA000
#define EGA_SEQ         0x3C4           /* sequencer */
#define SEQ_MAP_MASK    0x02            /*   the planes a write goes to */
#define EGA_GC          0x3CE           /* graphics controller */
#define GC_SET_RESET    0x00
#define GC_ENABLE_SR    0x01
#define GC_MODE         0x05            /*   write mode (1: the latches) */
#define GC_BIT_MASK     0x08            /*   the pixels a write changes (the rest from the latches) */
#define CRTC_VDE        0x12            /* CRTC: vertical display end */
#define CRTC_OFFSET     0x13            /*   words a row */
#define BIOS_SEG        0x40
#define BIOS_COLUMNS    0x4A
#define BIOS_PAGE_SIZE  0x4C
#define BIOS_CRTC       0x63
#define BIOS_ROWS       0x84
#define ROW             SH_EGA_ROW
#define TILE_ROWS       (16 * ROW)      /* a row of tiles */
#define VIEW_COLS       21

static void vid_reg(uint16_t port, uint8_t index, uint8_t value) { outw(port, (uint16_t)(value << 8 | index)); }
/* a latched write at at: the bit mask set before says which pixels change (the colour comes
   from set/reset or the latches) */
static void latched(uint16_t at) { (void)M8(VSEG_EGA, at); SET8(VSEG_EGA, at, GC_BIT_MASK); }
static void vid_copy(uint16_t sseg, uint16_t src, uint16_t dseg, uint16_t dst, uint16_t n)
{
    for (; n; n--) SET8(dseg, dst++, M8(sseg, src++));    /* rep movsb */
}

void sh_ega_mode(const ShEga *g, uint16_t palette, int n, uint8_t vde)
{
    sh_bios_mode(0x0D);
    sh_bios_palette(game_dseg, palette);
    set_if(0);
    SET8(BIOS_SEG, BIOS_COLUMNS, ROW);
    SET16(BIOS_SEG, BIOS_PAGE_SIZE, (uint16_t)(M8(BIOS_SEG, BIOS_ROWS) * ROW));
    uint16_t crtc = M16(BIOS_SEG, BIOS_CRTC);
    vid_reg(crtc, CRTC_OFFSET, ROW / 2);
    if (vde) vid_reg(crtc, CRTC_VDE, vde);
    set_if(1);
    for (int r = 0; r < n; r++) V16((uint16_t)(g->rows + 2 * r)) = (uint16_t)(r * ROW);
    for (int b = 0; b < 0x100; b++) {
        uint8_t m = 0;
        for (int k = 0; k < 8; k++) if (b & (1 << k)) m |= (uint8_t)(0x80 >> k);
        V8((uint16_t)(g->flip + b)) = m;
    }
}

uint16_t sh_ega_shifted(uint16_t seg, uint16_t src, uint16_t dst, uint16_t cols, uint16_t rows)
{
    SET8(seg, dst, 0);                              /* not mirrored */
    dst++;
    do {
        for (int part = 0; part < 5; part++) {      /* the mask and the 4 planes */
            uint8_t carry = 0;
            for (uint16_t c = 0; c < cols; c++) {
                uint8_t b = M8(seg, (uint16_t)(src + c * 5 + part));
                SET8(seg, (uint16_t)(dst + c * 5 + part), (uint8_t)(b >> 4 | carry));
                carry = (uint8_t)(b << 4);
            }
            SET8(seg, (uint16_t)(dst + cols * 5 + part), carry);    /* the extra column */
        }
        src += cols * 5;
        dst += cols * 5 + 5;
    } while (--rows);
    return dst;
}

/* ---- tiles ---- */

static void tap_tile(const ShEga *g, uint8_t tile, uint16_t at, int masked)
{
    int page = g->page_of(at);
    if (page >= 0) vtap_tile((uint16_t)page, (uint16_t)(at - page), tile, masked);
    else vtap_foreign(VT_ALL);
}

uint8_t sh_ega_tile(const ShEga *g, uint8_t tile, uint16_t seg, uint16_t at)
{
    uint16_t src = (uint16_t)(tile * SH_EGA_TILE + g->tiles);
    int masking = sh_ega_masking(g);
    uint16_t masks = masking ? g->mask_seg() : 0, at0 = at;
    uint8_t v = 0;
    spend(g->t_tile[masking]);
    for (int r = 0; r < 16; r++, src += 2, at += ROW) {
        if (masking) SET16(masks, at, M16(masks, src));
        for (int i = 0; i < 2; i++) {
            v = M8(seg, (uint16_t)(src + i));
            SET8(seg, (uint16_t)(at + i), v);
        }
    }
    if (VTAP_ON) tap_tile(g, tile, at0, masking);
    return v;
}

void sh_ega_tile_put(const ShEga *g, uint8_t tile, uint16_t at)
{
    uint16_t src = (uint16_t)(tile * SH_EGA_TILE + g->tiles);
    vid_reg(EGA_GC, GC_MODE, 1);
    for (int r = 0; r < 16; r++, src += 2, at += ROW)
        for (int i = 0; i < 2; i++) SET8(VSEG_EGA, (uint16_t)(at + i), M8(VSEG_EGA, (uint16_t)(src + i)));
    vid_reg(EGA_GC, GC_MODE, 0);
}

void sh_ega_view(const ShEga *g, uint16_t at, uint16_t map, ShTileFn *tile)
{
    uint16_t width = sh_ega_screen(g)->width;
    vid_reg(EGA_GC, GC_MODE, 1);
    for (int r = 0; r < g->view_rows; r++, at += TILE_ROWS, map += width)
        for (int c = 0; c < VIEW_COLS; c++) tile(sh_byte(g->map, (uint16_t)(map + c)), VSEG_EGA, (uint16_t)(at + 2 * c));
    vid_reg(EGA_GC, GC_MODE, 0);
}

/* (the time: the original's instructions, counted on each path; the copies are rep movsb) */
void sh_ega_scroll(const ShEga *g, int16_t right, int16_t down, ShTileFn *tile)
{
    ShScreen *s = sh_ega_screen(g);
    int masking = sh_ega_masking(g);
    s->edges = 0;
    s->copy_from = s->cur.page;
    s->copy_to = s->next.page;
    s->copy_count = g->page_size;
    sh_scroll_track(s, right, down, 2, TILE_ROWS);
    if (g->scroll_split) spend(sh_scroll_insns(s->edges));
    spend(67 + (g->scroll_split ? 0 : sh_scroll_insns(s->edges)) + s->copy_count);
    vid_reg(EGA_GC, GC_MODE, 1);
    vid_copy(VSEG_EGA, s->copy_from, VSEG_EGA, s->copy_to, s->copy_count);
    if (VTAP_ON)
        vtap_copy(s->cur.page, s->next.page, (s->edges & SH_EDGE_RIGHT) ? 1 : (s->edges & SH_EDGE_LEFT) ? -1 : 0,
                  (s->edges & SH_EDGE_DOWN) ? 1 : (s->edges & SH_EDGE_UP) ? -1 : 0, masking);
    if (masking) {
        uint16_t masks = g->mask_seg();
        spend(1 + s->copy_count);
        vid_copy(masks, s->copy_from, masks, s->copy_to, s->copy_count);
    }
    uint16_t map = s->next.map_at, at = s->next.page;
    if (s->edges & (SH_EDGE_DOWN | SH_EDGE_UP)) {   /* a row: the bottom or the top */
        spend(3 + VIEW_COLS * 5);
        if (!(s->edges & SH_EDGE_UP)) { map += sh_screen_map(s)->below; at += (g->view_rows - 1) * TILE_ROWS; spend(2); }
        for (int c = 0; c < VIEW_COLS; c++) tile(sh_byte(g->map, (uint16_t)(map + c)), VSEG_EGA, (uint16_t)(at + 2 * c));
    }
    map = s->next.map_at; at = s->next.page;
    if (s->edges & (SH_EDGE_RIGHT | SH_EDGE_LEFT)) {    /* a column: the right or the left */
        spend(3 + g->view_rows * 4);
        if (!(s->edges & SH_EDGE_LEFT)) { map += VIEW_COLS - 1; at += 2 * (VIEW_COLS - 1); spend(2); }
        for (int r = 0; r < g->view_rows; r++, map += s->width)
            tile(sh_byte(g->map, map), VSEG_EGA, (uint16_t)(at + r * TILE_ROWS));
    }
    vid_reg(EGA_GC, GC_MODE, 0);
}

/* ---- energy bars ---- */

void sh_ega_bar_put(uint16_t at, uint8_t left, uint8_t right, uint8_t units, uint8_t colour)
{
    vid_reg(EGA_GC, GC_ENABLE_SR, 0x0F);
    vid_reg(EGA_GC, GC_SET_RESET, 0);               /* black */
    vid_reg(EGA_GC, GC_BIT_MASK, left);  latched(at);
    vid_reg(EGA_GC, GC_BIT_MASK, right); latched((uint16_t)(at + 1));
    at -= ROW;
    for (int k = 0; k < 32; k++, at -= 2 * ROW) {
        units--;
        vid_reg(EGA_GC, GC_SET_RESET, (units & 0x80) ? 0 : colour);
        vid_reg(EGA_GC, GC_BIT_MASK, left);  latched(at);
        vid_reg(EGA_GC, GC_BIT_MASK, right); latched((uint16_t)(at + 1));
        vid_reg(EGA_GC, GC_SET_RESET, 0);
        vid_reg(EGA_GC, GC_BIT_MASK, right); latched((uint16_t)(at + 1 - ROW));
        vid_reg(EGA_GC, GC_BIT_MASK, left);  latched((uint16_t)(at - ROW));
    }
    vid_reg(EGA_GC, GC_ENABLE_SR, 0);
}

uint16_t sh_ega_bar_at(const ShEga *g, uint16_t col)
{
    const ShView *c = &sh_ega_screen(g)->cur;
    return (uint16_t)(col + c->page + sh_ega_row(g, (uint16_t)(c->fine_y * 2)) + ((c->fine_x & 8) ? 1 : 0));
}

void sh_ega_bar(const ShEga *g, uint16_t col, uint8_t units, uint8_t colour)
{
    const ShView *c = &sh_ega_screen(g)->cur;
    uint16_t at = sh_ega_bar_at(g, col);
    int half = c->fine_x & 4;                       /* at a half byte */
    if (VTAP_ON) {
        VtEvent e = { 0 };
        uint16_t rel = (uint16_t)(at - c->page);
        e.op = VT_BAR; e.page = c->page; e.x = rel % ROW * 8 + (half ? 4 : 0); e.y = rel / ROW;
        e.units = units; e.colour = colour;
        vtap(&e);
    }
    sh_ega_bar_put(at, half ? 0x0F : 0xFF, half ? 0xF0 : 0x00, units, colour);
}

/* ---- sprites ---- */

void sh_ega_blit(const ShEga *g, uint16_t seg, uint16_t src, uint16_t at)
{
    ShScreen *s = sh_ega_screen(g);
    ShSpriteDraw *d = &s->spr;
    at += s->cur.page;
    d->src_skip = (uint16_t)(5 * ((d->stride & 0xFF00) | (uint8_t)(d->stride - d->cols)));
    d->dst_skip = (uint8_t)(ROW - d->cols);
    int masked = sh_ega_sprite_masked(g);
    uint16_t masks = masked ? g->mask_seg() : 0;
    int cols = d->cols ? d->cols : 256, rows = d->rows ? d->rows : 256;
    spend(g->t_blit[masked] + rows * (4 + g->t_blit_byte[masked] * cols));
    uint8_t n = d->rows;
    do {
        for (int c = 0; c < cols; c++, at++) {
            uint8_t m = M8(seg, src++);
            if (masked) m &= M8(masks, at);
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

/* (the time: the original's instructions on each path) */
ShDrawn sh_ega_sprite(const ShEga *g, const ShSprite *q, void (*blit)(uint16_t seg, uint16_t src, uint16_t at))
{
    ShScreen *s = sh_ega_screen(g);
    ShSpriteDraw *d = &s->spr;
    ShDrawn r = { 0 };
    spend(g->t_sprite);
    s->vflags |= q->mode;
    d->mirror = q->facing;
    d->cols = q->cols;
    d->rows = q->rows;
    d->stride = q->stride;
    d->height = q->height;
    d->shift = q->shift;
    uint16_t seg = q->data_seg, src = q->data, skip = q->skip;
    if (q->x & 4) {                                 /* half a byte in: the shifted copy */
        spend(4);
        d->stride++;
        d->cols++;
        src += d->shift + 1;
    }
    d->mirror ^= M8(seg, (uint16_t)(src - 1));      /* the way the image faces now */
    uint16_t data = src, at = sh_ega_row(g, q->line);
    if (skip) {
        spend(4 + 3 * skip);
        src += (uint16_t)(skip * d->stride * 5);
    }
    int16_t col = (int16_t)(q->x - (s->cur.x & 0xFFF0)) >> 3;   /* the screen's byte */
    if (col < 0) {                                  /* off the left edge: cut */
        uint16_t cut = (uint16_t)-col;
        uint8_t w = d->cols;
        d->cols = (uint8_t)(w - cut);
        spend(3);
        if (!((int8_t)w > (int8_t)cut)) {           /* all of it */
            spend(1);
            r.cut = cut; r.at = at; r.src = src;
            goto done;
        }
        spend(5);
        src += cut * 5;
        col = 0;
    }
    at += (uint16_t)col;
    spend(g->t_sprite_over);
    r.over = (uint16_t)(d->cols + col - ROW);
    if ((int16_t)r.over > 0) {                      /* off the right edge */
        d->cols -= (uint8_t)r.over;
        spend(1);
    }
    if (d->mirror & SH_SPR_MIRROR) {                /* the image's every row */
        r.mirrored = 1;
        sh_mirror(seg, data, d->stride, d->height, 5, g->flip, 13 + 2, 2 + 4, 2 + 5, 11);
    }
    r.drawn = 1;
    r.masked = (uint8_t)sh_ega_sprite_masked(g);
    r.src = src;
    r.at = at;
    blit(seg, src, at);
    if (VTAP_ON) {
        VtEvent e = { 0 };
        e.op = VT_SPRITE; e.page = s->cur.page; e.key = (uint32_t)seg << 16 | q->data;
        e.x = (int16_t)(q->x - (s->cur.x & 0xFFF0)) & ~3; e.y = q->line / 2; e.skip = q->skip; e.rows = d->rows;
        e.mx = q->x; e.sx = s->cur.x & 0xFFF0;
        e.flags = ((q->facing & SH_SPR_MIRROR) ? VT_F_MIRROR : 0) | (r.masked ? VT_F_MASK : 0);
        vtap(&e);
    }
done:
    s->vflags &= (uint8_t)~SH_VF_OPAQUE;
    return r;
}
