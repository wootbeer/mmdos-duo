/* scene.c - the scene the games' drivers report (vtap.h), and the Enhanced picture rebuilt from
 * it (scene.h).
 *
 * Each page is a grid of tiles (the tile last drawn in each cell, and the tile whose mask the
 * page's mask copy holds there), with the sprites, bars and late tiles drawn on it since, in
 * order. A page copy a tile over (the scroll) moves the grid; cells the copy cannot describe
 * (the wrapped edge, a page that had sprites on it) become unknown until a tile is drawn there.
 * Anything drawn that the scene cannot describe makes the page's cells unknown. When a page is
 * shown its state is kept as the frame on the screen; the picture is rebuilt from that, and is
 * refused while any cell it needs is unknown or the shown page was drawn on after it was shown.
 *
 * At 1:1 the picture is the Original path's (the self-check, eng_scene_check); the view options
 * (EngSceneView) draw the same scene with the camera and sprites at whole pixels, the map past
 * the page at the sides (from the game's map, EngVideoOps), and the sprites the queue left out
 * there (VT_CULLED). */
#include "osfile.h"
#include "scene.h"
#include "upscale.h"
#include "packs.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SC_COLS     24
#define SC_ROWS     16
#define SC_OVS      320
#define SC_W        320
#define SC_H        200
#define SC_MAXWIDE  160

typedef struct { int16_t t, m; } Cell;          /* tile (-1: unknown), mask tile (-1: none) */
enum { OV_SPRITE, OV_BAR, OV_TILE, OV_CULLED };
typedef struct {
    uint8_t kind, flags;
    int16_t x, y, skip, rows;                   /* page pixels; OV_TILE: x, y the cell */
    int16_t mx, my, sx;                         /* map pixels (sprites) */
    uint32_t key;
    int16_t tile;
    uint8_t units, colour;
    uint32_t src;                               /* sprites: the object that queued it (0: not known) */
    int16_t objx, objy;                         /* its position on the map then */
} Ov;
typedef struct {
    int used;
    uint16_t id;
    Cell c[SC_ROWS][SC_COLS];
    uint8_t stain[SC_ROWS][SC_COLS];            /* a sprite or bar drawn over it since its tile */
    Ov ov[SC_OVS];
    int nov;
} Page;

/* the frame on the screen */
typedef struct {
    int valid;                                  /* a page was shown and nothing drew on it since */
    int copied;                                 /* copied to the screen (CGA): the page may change after */
    int lines_done;                             /* copied so far (lines above from this one, below from the one before) */
    Page pg;
    int ox, oy;                                 /* the page's pixel at the screen's top left (ox without the panning) */
    int camx, camy, sx, sy;                     /* map pixels: the camera, the page's top left */
} Shown;

typedef struct {
    uint32_t key; int16_t w, h; uint8_t *pix;
    uint64_t hash;                              /* for the packs (packs.h) */
    uint8_t *sc; int8_t sc_n, sc_f;             /* scaled (upscale.h): by sc_n with filter sc_f */
} Spr;
#define SC_SPRS     16384                       /* open addressing, a power of 2 */

static struct {
    const EngVideoOps *ops;
    int card, cols, rows, lines, row_bytes, col_bytes, tile_rows_bytes, page_bytes;
    uint8_t pal[17];
    uint8_t tile[256][256];
    uint8_t tile_ok[256];
    uint16_t mask[256][16];                     /* a bit a pixel, high bit left; 1: sprites show */
    uint8_t mask_ok[256];
    Page pages[6];
    Shown shown, prev;
    Spr spr[SC_SPRS];
    int nspr;
    int pan;                                    /* the pixel panning now */
    EngSceneStats st;
    /* the high-refresh interpolation: the sprite source the tap named last (VT_SOURCE) */
    int pend;
    uint32_t pend_src;
    int16_t pend_x, pend_y;
    unsigned show_seq, cut_seq;                 /* frames shown; redraws, mode changes, foreign drawing */
    /* the sharper layers: hashes and scaled tiles */
    uint64_t tile_hash[256];
    uint8_t *tile_sc[256];
    int8_t tile_sc_n[256], tile_sc_f[256];
} S;

/* the frame shown before the one shown now, as eng_scene_latch kept it */
typedef struct { int ok; Shown sh; int pan; unsigned cut; } Held;
static struct { Held from, now; unsigned seq; int any; } L;

static Page *page_find(uint16_t id, int make)
{
    for (int i = 0; i < 6; i++) if (S.pages[i].used && S.pages[i].id == id) return &S.pages[i];
    if (!make) return NULL;
    for (int i = 0; i < 6; i++)
        if (!S.pages[i].used) {
            Page *p = &S.pages[i];
            memset(p, 0, sizeof *p);
            p->used = 1; p->id = id;
            memset(p->c, 0xFF, sizeof p->c);
            return p;
        }
    return NULL;
}

static void page_unknown(Page *p)
{
    memset(p->c, 0xFF, sizeof p->c);
    memset(p->stain, 0, sizeof p->stain);
    p->nov = 0;
}

static Spr *spr_find(uint32_t key, int make)
{
    uint32_t h = (key * 2654435761u) >> 18;
    for (int n = 0; n < SC_SPRS; n++, h = (h + 1) & (SC_SPRS - 1)) {
        Spr *s = &S.spr[h];
        if (s->pix && s->key == key) return s;
        if (!s->pix) {
            if (!make || S.nspr >= SC_SPRS * 3 / 4) return NULL;
            s->key = key;
            S.nspr++;
            return s;
        }
    }
    return NULL;
}

static int hold;                        /* VT_HOLD: a screen over a stage that waits (not in S: save states keep their size) */

int eng_scene_holding(void) { return hold; }
int eng_scene_lines(void) { return S.lines > 0 && S.lines <= SC_H ? S.lines : SC_H; }

void eng_scene_reset(const EngVideoOps *ops)
{
    hold = 0;
    for (int i = 0; i < SC_SPRS; i++) { free(S.spr[i].pix); free(S.spr[i].sc); }
    for (int i = 0; i < 256; i++) free(S.tile_sc[i]);
    memset(&S, 0, sizeof S);
    memset(&L, 0, sizeof L);
    S.ops = ops;
    S.card = -1;
    S.st.first_mismatch = -1;
}

/* ---------------- save states ----------------
   The scene struct as it is, its pointers left out (the video ops are the game's, the scaled
   images are made again), then each sprite image: its slot and pixels; the latch */
uint8_t *eng_scene_save(size_t *n)
{
    size_t size = sizeof S + sizeof L + 4;
    for (int i = 0; i < SC_SPRS; i++) if (S.spr[i].pix) size += 4 + (size_t)S.spr[i].w * S.spr[i].h;
    uint8_t *out = (uint8_t *)malloc(size), *o = out;
    if (!out) return NULL;
    memcpy(o, &S, sizeof S);
    o += sizeof S;
    memcpy(o, &L, sizeof L);
    o += sizeof L;
    uint32_t nspr = 0;
    uint8_t *count = o;
    o += 4;
    for (int i = 0; i < SC_SPRS; i++) {
        const Spr *s = &S.spr[i];
        if (!s->pix) continue;
        uint32_t slot = (uint32_t)i;
        memcpy(o, &slot, 4);
        o += 4;
        memcpy(o, s->pix, (size_t)s->w * s->h);
        o += (size_t)s->w * s->h;
        nspr++;
    }
    memcpy(count, &nspr, 4);
    *n = (size_t)(o - out);
    return out;
}

int eng_scene_load(const uint8_t *p, size_t n)
{
    if (n < sizeof S + sizeof L + 4) return 0;
    const EngVideoOps *ops = S.ops;
    eng_scene_reset(ops);                       /* frees what there is */
    memcpy(&S, p, sizeof S);
    memcpy(&L, p + sizeof S, sizeof L);
    S.ops = ops;
    for (int i = 0; i < SC_SPRS; i++) { S.spr[i].pix = NULL; S.spr[i].sc = NULL; S.spr[i].sc_n = 0; }
    for (int i = 0; i < 256; i++) { S.tile_sc[i] = NULL; S.tile_sc_n[i] = 0; }
    const uint8_t *q = p + sizeof S + sizeof L, *end = p + n;
    uint32_t nspr;
    memcpy(&nspr, q, 4);
    q += 4;
    for (uint32_t k = 0; k < nspr; k++) {
        uint32_t slot;
        if (end - q < 4) return 0;
        memcpy(&slot, q, 4);
        q += 4;
        if (slot >= SC_SPRS) return 0;
        Spr *s = &S.spr[slot];
        size_t len = (size_t)s->w * s->h;
        if ((size_t)(end - q) < len || !(s->pix = (uint8_t *)malloc(len ? len : 1))) return 0;
        memcpy(s->pix, q, len);
        q += len;
    }
    /* sprites without their image (none should be) are dropped */
    for (int i = 0; i < SC_SPRS; i++) if (!S.spr[i].pix && S.spr[i].key) memset(&S.spr[i], 0, sizeof S.spr[i]);
    return 1;
}

int eng_scene_card(void) { return S.card; }

/* a page offset to its cell; 0 if not at a tile's top left in the grid */
static int cell_of(uint32_t at, int *col, int *row)
{
    if (!S.tile_rows_bytes || !S.col_bytes) return 0;
    uint32_t r = at / (uint32_t)S.tile_rows_bytes, rem = at % (uint32_t)S.tile_rows_bytes;
    if (rem >= (uint32_t)S.row_bytes || rem % (uint32_t)S.col_bytes) return 0;
    *col = (int)(rem / (uint32_t)S.col_bytes);
    *row = (int)r;
    return *col < S.cols && *row < S.rows && *row < SC_ROWS && *col < SC_COLS;
}

static void ov_add(Page *p, const Ov *o)
{
    if (p->nov >= SC_OVS) { page_unknown(p); return; }
    p->ov[p->nov++] = *o;
}

/* the cells a rectangle of page pixels covers get stained */
static void stain(Page *p, int x0, int y0, int x1, int y1)
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > S.cols * 16) x1 = S.cols * 16;
    if (y1 > S.rows * 16) y1 = S.rows * 16;
    for (int r = y0 / 16; r * 16 < y1 && r < SC_ROWS; r++)
        for (int c = x0 / 16; c * 16 < x1 && c < SC_COLS; c++) p->stain[r][c] = 1;
}

/* no cell is stained: the overlays drawn so far are all under later tiles */
static void ov_settle(Page *p)
{
    int any_sprite = 0;
    for (int i = 0; i < p->nov; i++) if (p->ov[i].kind != OV_TILE && p->ov[i].kind != OV_CULLED) any_sprite = 1;
    if (!any_sprite) { p->nov = 0; return; }
    for (int r = 0; r < SC_ROWS; r++)
        for (int c = 0; c < SC_COLS; c++) if (p->stain[r][c]) return;
    p->nov = 0;
}

static void touched(uint16_t id)
{
    if (id == VT_SCREEN) S.shown.valid = S.prev.valid = 0;
    if (S.shown.valid && !S.shown.copied && (id == VT_ALL || S.shown.pg.id == id)) S.shown.valid = 0;
}

void eng_scene_tap(const VtEvent *e)
{
    Page *p;
    switch (e->op) {
    case VT_MODE:
        S.card = e->card; S.cols = e->cols; S.rows = e->rows_v; S.lines = e->lines;
        S.row_bytes = e->row_bytes; S.col_bytes = e->col_bytes; S.tile_rows_bytes = e->tile_rows_bytes;
        S.page_bytes = e->page_bytes;
        for (int i = 0; i < 6; i++) S.pages[i].used = 0;
        S.shown.valid = 0;
        S.pan = 0;
        S.cut_seq++;
        break;
    case VT_PAN:
        S.pan = e->x;
        break;
    case VT_PALETTE:
        memcpy(S.pal, e->pix, 17);
        break;
    case VT_TILE_PIX:
        if (e->tile < 0 || e->tile > 255) break;
        memcpy(S.tile[e->tile], e->pix, 256);
        S.tile_ok[e->tile] = 1;
        S.tile_hash[e->tile] = eng_pack_hash(e->pix, 16, 16);
        S.tile_sc_n[e->tile] = 0;
        break;
    case VT_TILE_MASK:
        if (e->tile < 0 || e->tile > 255) break;
        for (int r = 0; r < 16; r++) S.mask[e->tile][r] = (uint16_t)(e->pix[2 * r] << 8 | e->pix[2 * r + 1]);
        S.mask_ok[e->tile] = 1;
        break;
    case VT_SPRITE_PIX: {
        Spr *s = spr_find(e->key, 1);
        if (!s) break;
        free(s->pix);
        free(s->sc);
        s->sc = NULL; s->sc_n = 0;
        s->pix = (uint8_t *)malloc((size_t)(e->w * e->h > 0 ? e->w * e->h : 1));
        if (!s->pix) { s->w = s->h = 0; break; }
        memcpy(s->pix, e->pix, (size_t)(e->w * e->h));
        s->w = (int16_t)e->w; s->h = (int16_t)e->h;
        s->hash = eng_pack_hash(s->pix, s->w, s->h);
        break; }
    case VT_TILE: {
        int col, row;
        touched(e->page);
        if (!(p = page_find(e->page, 1))) break;
        if (!cell_of(e->at, &col, &row)) { page_unknown(p); break; }
        p->c[row][col].t = (int16_t)e->tile;
        if (e->flags & VT_F_MASK) p->c[row][col].m = (int16_t)e->tile;
        if (p->nov && p->stain[row][col]) {   /* over a sprite or bar: in the order drawn */
            Ov o = { 0 };
            o.kind = OV_TILE; o.x = (int16_t)col; o.y = (int16_t)row; o.tile = (int16_t)e->tile;
            p->stain[row][col] = 0;
            ov_add(p, &o);
            ov_settle(p);
        }
        break; }
    case VT_COPY: {
        touched(e->page);
        Page *f = page_find(e->from, 1), *t = page_find(e->page, 1);
        if (!f || !t) break;
        Cell c[SC_ROWS][SC_COLS];
        for (int r = 0; r < SC_ROWS; r++)
            for (int k = 0; k < SC_COLS; k++) {
                int sr = r + e->drow, sk = k + e->dcol;
                Cell v = { -1, -1 };
                if (sr >= 0 && sr < S.rows && sk >= 0 && sk < S.cols && !f->stain[sr][sk]) v = f->c[sr][sk];
                if (!(e->flags & VT_F_MASK)) v.m = -1;
                c[r][k] = v;
            }
        memcpy(t->c, c, sizeof c);
        memset(t->stain, 0, sizeof t->stain);
        t->nov = 0;
        break; }
    case VT_SPRITE: {
        touched(e->page);
        if (!(p = page_find(e->page, 1))) break;
        Ov o = { 0 };
        o.kind = OV_SPRITE; o.flags = (uint8_t)e->flags; o.x = (int16_t)e->x; o.y = (int16_t)e->y;
        o.skip = (int16_t)e->skip; o.rows = (int16_t)e->rows; o.key = e->key; o.mx = (int16_t)e->mx; o.sx = (int16_t)e->sx;
        if (S.pend) { o.src = S.pend_src; o.objx = S.pend_x; o.objy = S.pend_y; S.pend = 0; }
        Spr *s = spr_find(e->key, 0);
        stain(p, e->x, e->y, e->x + (s ? s->w : 16 * SC_COLS), e->y + e->rows);
        ov_add(p, &o);
        break; }
    case VT_CULLED: {
        if (!(p = page_find(e->page, 1))) break;
        Ov o = { 0 };
        o.kind = OV_CULLED; o.flags = (uint8_t)e->flags; o.key = e->key; o.mx = (int16_t)e->mx; o.my = (int16_t)e->my;
        o.src = e->at; o.objx = (int16_t)e->sx; o.objy = (int16_t)e->sy;
        ov_add(p, &o);
        break; }
    case VT_BAR: {
        touched(e->page);
        if (!(p = page_find(e->page, 1))) break;
        Ov o = { 0 };
        o.kind = OV_BAR; o.x = (int16_t)e->x; o.y = (int16_t)e->y; o.units = (uint8_t)e->units; o.colour = (uint8_t)e->colour;
        stain(p, e->x, e->y - 64, e->x + 8, e->y + 1);
        ov_add(p, &o);
        break; }
    case VT_ROWS:
        S.shown.lines_done = e->rows;
        break;
    case VT_SOURCE:
        S.pend = 1; S.pend_src = e->key; S.pend_x = (int16_t)e->mx; S.pend_y = (int16_t)e->my;
        break;
    case VT_MAP:
        S.cut_seq++;
        break;
    case VT_HOLD:
        hold = e->flags != 0;
        break;
    case VT_FOREIGN:
        S.cut_seq++;
        touched(e->page);
        for (int i = 0; i < 6; i++)
            if (S.pages[i].used && (e->page == VT_ALL || S.pages[i].id == e->page)) page_unknown(&S.pages[i]);
        if (e->page != VT_ALL && !page_find(e->page, 0) && (p = page_find(e->page, 1))) page_unknown(p);
        break;
    case VT_SHOW:
        S.show_seq++;
        S.pend = 0;
        if (e->flags & VT_F_LINES) {
            S.prev = S.shown;
            if (S.prev.lines_done < S.lines) S.prev.valid = 0;
        }
        if (!(p = page_find(e->page, 1))) { S.shown.valid = 0; break; }
        S.shown.pg = *p;
        S.shown.valid = 1;
        S.shown.copied = (e->flags & VT_F_LINES) != 0;
        S.shown.lines_done = S.shown.copied ? e->rows : SC_H;
        S.shown.ox = e->x; S.shown.oy = e->y;
        S.shown.camx = e->mx; S.shown.camy = e->my; S.shown.sx = e->sx; S.shown.sy = e->sy;
        break;
    default:
        break;
    }
}

/* ---- drawing ---- */

static void ega_rgb(uint8_t c, uint8_t *o)
{
    o[0] = (uint8_t)(((c >> 2) & 1) * 0xAA + ((c >> 5) & 1) * 0x55);
    o[1] = (uint8_t)(((c >> 1) & 1) * 0xAA + ((c >> 4) & 1) * 0x55);
    o[2] = (uint8_t)(((c >> 0) & 1) * 0xAA + ((c >> 3) & 1) * 0x55);
}

/* the colours of a card: EGA the palette the driver set, CGA palette 1 (bright: black, cyan,
   magenta, white; a colour number's low two bits, as the drivers convert them), Tandy the 16
   colours of the CGA */
static void palette(int card, uint8_t lut[16][3])
{
    static const uint8_t cga[4][3] = { {0,0,0}, {0x55,0xFF,0xFF}, {0xFF,0x55,0xFF}, {0xFF,0xFF,0xFF} };
    static const uint8_t def[16] = { 0, 1, 2, 3, 4, 5, 20, 7, 56, 57, 58, 59, 60, 61, 62, 63 };
    for (int i = 0; i < 16; i++) {
        if (card == VT_CARD_CGA) memcpy(lut[i], cga[i & 3], 3);
        else if (card == VT_CARD_TANDY) ega_rgb(def[i], lut[i]);
        else ega_rgb(S.pal[i] & 0x3F, lut[i]);
    }
}

/* the screen in colour numbers (0-15), and which pixels are outside the original view */
static uint8_t scr_idx[SC_H][SC_W + 2 * SC_MAXWIDE];
static uint8_t scr_mask[SC_H][SC_W + 2 * SC_MAXWIDE];   /* the mask under each pixel: 1 sprites show */
static uint8_t scr_side[SC_H][SC_W + 2 * SC_MAXWIDE];   /* 1: dimmed, 2: masked (outside the camera's limits) */

static int ready_one(const Shown *sh)
{
    if (!sh->valid) return 0;
    int sox = sh->ox + S.pan, x0 = sox / 16, x1 = (sox + SC_W - 1) / 16, y0 = sh->oy / 16, y1 = (sh->oy + S.lines - 1) / 16;
    if (x1 >= S.cols || y1 >= S.rows) return 0;
    for (int r = y0; r <= y1; r++)
        for (int c = x0; c <= x1; c++) {
            int t = sh->pg.c[r][c].t;
            if (t < 0 || !S.tile_ok[t]) return 0;
        }
    for (int i = 0; i < sh->pg.nov; i++) {
        const Ov *o = &sh->pg.ov[i];
        if ((o->kind == OV_SPRITE) && !spr_find(o->key, 0)) return 0;
    }
    return 1;
}

int eng_scene_ready(void)
{
    if (S.card < 0 || !ready_one(&S.shown)) return 0;
    return S.shown.lines_done >= S.lines || ready_one(&S.prev);
}

static void put_tile(int tile, int sx0, int sy0, int w, int x0, int x1)
{
    for (int y = 0; y < 16; y++) {
        int sy = sy0 + y;
        if (sy < 0 || sy >= S.lines) continue;
        for (int x = 0; x < 16; x++) {
            int sx = sx0 + x;
            if (sx < x0 || sx >= x1) continue;
            scr_idx[sy][sx + w] = S.tile_ok[tile] ? S.tile[tile][y * 16 + x] : 0;
        }
    }
}

static void put_mask(int mtile, int sx0, int sy0, int w, int x0, int x1)
{
    for (int y = 0; y < 16; y++) {
        int sy = sy0 + y;
        if (sy < 0 || sy >= S.lines) continue;
        uint16_t m = mtile >= 0 && S.mask_ok[mtile] ? S.mask[mtile][y] : 0xFFFF;
        for (int x = 0; x < 16; x++) {
            int sx = sx0 + x;
            if (sx < x0 || sx >= x1) continue;
            scr_mask[sy][sx + w] = (uint8_t)(m >> (15 - x) & 1);
        }
    }
}

/* a sprite image at screen pixel (sx0, sy0), its rows from skip, clipped to [x0, x1) */
static void put_sprite(const Spr *s, int flags, int sx0, int sy0, int skip, int rows, int w, int x0, int x1)
{
    for (int r = 0; r < rows; r++) {
        int iy = skip + r, sy = sy0 + r;
        if (iy < 0 || iy >= s->h || sy < 0 || sy >= S.lines) continue;
        const uint8_t *row = s->pix + iy * s->w;
        for (int i = 0; i < s->w; i++) {
            int sx = sx0 + i;
            if (sx < x0 || sx >= x1) continue;
            uint8_t v = row[(flags & VT_F_MIRROR) ? s->w - 1 - i : i];
            if (v == VT_CLEAR) continue;
            if ((flags & VT_F_MASK) && !scr_mask[sy][sx + w]) continue;
            scr_idx[sy][sx + w] = v;
        }
    }
}

static void put_bar(int sx0, int sy0, int units, int colour, int w, int x0, int x1)
{
    for (int k = -1; k < 64; k++) {
        int sy = sy0 - 1 - k, c = 0;
        if (k >= 0 && !(k & 1)) c = ((uint8_t)(units - (k / 2 + 1)) & 0x80) ? 0 : colour;
        if (sy < 0 || sy >= S.lines) continue;
        for (int x = 0; x < 8; x++) if (sx0 + x >= x0 && sx0 + x < x1) scr_idx[sy][sx0 + x + w] = (uint8_t)c;
    }
}

/* HUD Edge: an energy bar at screen x moved out to the widescreen's edge on its side (the bars
   are in the left half in both games); else where the game draws it */
static int hud_x(const EngSceneView *v, int x)
{
    if (!v->hud_edge || v->wide <= 0) return x;
    return x < SC_W / 2 ? x - v->wide : x + v->wide;
}

/* HUD Edge: the bars moved out to the edge go on last, over the sides' dimming and masking
   (they are the HUD, not the stage), and the stage at their own place is kept: a picture kept
   for a screen over a waiting stage (main.c) has the game's own picture pasted in its middle,
   bars and all, and eng_scene_hud_home puts that stage back over them, so they stay at the edge */
typedef struct { int x, y, units, colour, home, edge; } EdgeBar;  /* x in the picture, y the bar's foot; home: x where the game has it; edge: moved there (else drawn as ever, only kept note of) */
static EdgeBar edge_bars[8];
static int n_edge_bars;
static int under_ow;                    /* the width of the picture they were drawn on */
/* and the stage where the game has them (they are not drawn there), for the same pictures */
static struct { int x, y, w, h, gx, gy, bx, by, edge; } home_r[8];   /* the rectangle kept; bx, by: the bar's own */
#define HOME_MX 16                      /* kept around the bar, game pixels: the game's picture may */
#define HOME_MY 4                       /* be put a little off (eng_scene_hud_home's off_x, off_y) */
static int n_home, home_n, home_wide;
static uint8_t *home_px;
static size_t home_cap;

/* where the game's own picture falls in the last scene picture, in its output pixels: the scene's
   camera (smooth scrolling, a picture between two frames) is not always the game's */
static int shift_x, shift_y;
void eng_scene_shift(int *x, int *y) { *x = shift_x; *y = shift_y; }

static int edge_bar(const EngSceneView *v, int sx, int sy, int units, int colour)
{
    /* every bar is noted (a screen over the stage puts the game's own back there: main.c);
       with HUD Edge the ones moved out are drawn last, here */
    if (n_edge_bars == 8) return 0;
    int edge = v->hud_edge && v->wide > 0;
    int home = !edge ? sx : sx < -v->wide + SC_W / 2 ? sx + v->wide : sx - v->wide;   /* hud_x undone */
    edge_bars[n_edge_bars++] = (EdgeBar){ sx + v->wide, sy, units, colour, home + v->wide, edge };
    return edge;
}

static void bars_late(uint8_t *rgb, int ow, int ln, int n, const uint8_t lut[16][3])
{
    under_ow = ow;
    n_home = 0;
    home_n = n;
    home_wide = (ow / n - SC_W) / 2;
    size_t need = (size_t)n_edge_bars * (8 + 2 * HOME_MX) * n * (65 + 2 * HOME_MY) * n * 3, hat = 0;
    if (need > home_cap) {
        uint8_t *p = (uint8_t *)realloc(home_px, need);
        if (!p) { n_edge_bars = 0; return; }
        home_px = p; home_cap = need;
    }
    for (int i = 0; i < n_edge_bars; i++) {
        const EdgeBar *b = &edge_bars[i];
        {   /* the stage at the bar's own place */
            int hx0 = b->home * n, hy0 = b->y * n;
            int xa = hx0 - HOME_MX * n, xb = hx0 + (8 + HOME_MX) * n;
            int ya = hy0 - (64 + HOME_MY) * n, yb = hy0 + (1 + HOME_MY) * n;
            if (xa < 0) xa = 0;
            if (xb > ow) xb = ow;
            if (ya < 0) ya = 0;
            if (yb > ln) yb = ln;
            if (xa < xb && ya < yb) {
                home_r[n_home].x = xa; home_r[n_home].y = ya; home_r[n_home].w = xb - xa; home_r[n_home].h = yb - ya;
                home_r[n_home].gx = b->home - home_wide; home_r[n_home].gy = b->y;
                home_r[n_home].bx = hx0; home_r[n_home].by = hy0 - 64 * n; home_r[n_home].edge = b->edge;
                n_home++;
                for (int y = ya; y < yb; y++, hat += (size_t)(xb - xa) * 3)
                    memcpy(home_px + hat, rgb + ((size_t)y * ow + xa) * 3, (size_t)(xb - xa) * 3);
            }
        }
        if (!b->edge) continue;
        int bx0 = b->x * n, by0 = b->y * n;
        int xa = bx0 < 0 ? 0 : bx0, xb = bx0 + 8 * n > ow ? ow : bx0 + 8 * n;
        int ya = by0 - 64 * n < 0 ? 0 : by0 - 64 * n, yb = by0 + n > ln ? ln : by0 + n;
        if (xa >= xb || ya >= yb) continue;
        for (int k = -1; k < 64; k++) {
            int c = 0;
            if (k >= 0 && !(k & 1)) c = ((uint8_t)(b->units - (k / 2 + 1)) & 0x80) ? 0 : b->colour;
            for (int yy = 0; yy < n; yy++) {
                int y = by0 - (1 + k) * n + yy;
                if (y < ya || y >= yb) continue;
                for (int x = xa; x < xb; x++) memcpy(rgb + ((size_t)y * ow + x) * 3, lut[c & 15], 3);
            }
        }
    }
    n_edge_bars = 0;
}

/* a bar of the game's at (gx, foot gy) in its own picture: odd rows and the one under it one
   colour, the even rows 8 pixels of that or one other */
static int bar_there(const uint8_t *orig, int gx, int gy)
{
    if (gx < 0 || gx + 8 > SC_W || gy - 64 < 0 || gy >= SC_H) return 0;
    const uint8_t *bg = orig + ((size_t)gy * SC_W + gx) * 3, *fg = NULL;
    for (int k = -1; k < 64; k++) {
        const uint8_t *row = orig + ((size_t)(gy - 1 - k) * SC_W + gx) * 3;
        for (int x = 0; x < 8; x++) {
            const uint8_t *q = row + 3 * x;
            if (!memcmp(q, row, 3) && (!memcmp(q, bg, 3) || (k >= 0 && !(k & 1) && (!fg || !memcmp(q, fg, 3))))) {
                if (memcmp(q, bg, 3)) fg = q;
                continue;
            }
            return 0;
        }
    }
    return 1;
}

void eng_scene_hud_home(uint8_t *rgb, int ow, const uint8_t *orig, int off_x, int off_y)
{
    if (ow != under_ow) return;
    size_t at = 0;
    int n = home_n;
    for (int i = 0; i < n_home; i++) {
        const uint8_t *kept = home_px + at;
        at += (size_t)home_r[i].w * home_r[i].h * 3;
        if (!bar_there(orig, home_r[i].gx, home_r[i].gy)) continue;
        /* the game's bar, where its picture was put: the stage kept there over it */
        int xa = home_r[i].bx + off_x, xb = xa + 8 * n, ya = home_r[i].by + off_y, yb = ya + 65 * n;
        if (xa < home_r[i].x) xa = home_r[i].x;
        if (xb > home_r[i].x + home_r[i].w) xb = home_r[i].x + home_r[i].w;
        if (ya < home_r[i].y) ya = home_r[i].y;
        if (yb > home_r[i].y + home_r[i].h) yb = home_r[i].y + home_r[i].h;
        for (int y = ya; y < yb; y++)
            memcpy(rgb + ((size_t)y * ow + xa) * 3,
                   kept + ((size_t)(y - home_r[i].y) * home_r[i].w + (xa - home_r[i].x)) * 3, (size_t)(xb - xa) * 3);
        if (home_r[i].edge) continue;
        /* not moved to the edge: the game's bar where it was, as it is now */
        for (int y = home_r[i].by; y < home_r[i].by + 65 * n; y++) {
            if (y < 0 || y >= (int)(SC_H * n)) continue;
            const uint8_t *in = orig + ((size_t)(home_r[i].gy - 64 + (y - home_r[i].by) / n) * SC_W + home_r[i].gx) * 3;
            for (int x = 0; x < 8 * n; x++) {
                int ox = home_r[i].bx + x;
                if (ox >= 0 && ox < ow) memcpy(rgb + ((size_t)y * ow + ox) * 3, in + 3 * (x / n), 3);
            }
        }
    }
}


/* the scene into scr_idx: the page's pixel (ox, oy) at the screen's top left, and wide pixels
   each side */
static void draw(const Shown *sh, const EngSceneView *v)
{
    n_edge_bars = 0;
    const Page *p = &sh->pg;
    int wide = v->wide, smooth = v->smooth;
    int ox = smooth ? sh->camx - sh->sx : sh->ox + S.pan, oy = sh->oy;
    int x0 = -wide, x1 = SC_W + wide;           /* screen pixels drawn */
    shift_x = sh->ox + S.pan - ox; shift_y = 0;
    int pw = S.cols * 16, ph = S.rows * 16;
    memset(scr_idx, 0, sizeof scr_idx);
    memset(scr_side, 0, sizeof scr_side);
    /* the tiles: the page's grid, the map beyond it */
    int lx0 = 0, ly0 = 0, lx1 = 0, ly1 = 0, lim = wide && S.ops && S.ops->view_limits && S.ops->view_limits(&lx0, &ly0, &lx1, &ly1);
    for (int r = (oy - 16 * 4) >> 4; r * 16 - oy < S.lines; r++)
        for (int c = (ox + x0 - 16) >> 4; c * 16 - ox < x1; c++) {
            int sx0 = c * 16 - ox, sy0 = r * 16 - oy, t = -1, m = -1;
            if (sx0 + 16 <= x0 || sy0 + 16 <= 0) continue;
            if (c >= 0 && c < S.cols && r >= 0 && r < S.rows && p->c[r][c].t >= 0) { t = p->c[r][c].t; m = p->c[r][c].m; }
            else if (S.ops && S.ops->map_tile) {
                t = S.ops->map_tile((sh->sx >> 4) + c, (sh->sy >> 4) + r);
                if (t >= 0) m = t;
            }
            if (t >= 0) { put_tile(t, sx0, sy0, wide, x0, x1); put_mask(m, sx0, sy0, wide, x0, x1); }
            else put_mask(-1, sx0, sy0, wide, x0, x1);
        }
    /* the sprites, bars and late tiles, in the order they were drawn */
    for (int i = 0; i < p->nov; i++) {
        const Ov *o = &p->ov[i];
        int cx0 = x0, cx1 = x1;
        if (!wide && !smooth) { cx0 = -ox; cx1 = pw - ox; }    /* the page's edges */
        if (o->kind == OV_TILE) {
            put_tile(o->tile, o->x * 16 - ox, o->y * 16 - oy, wide, x0, x1);
            put_mask(p->c[o->y][o->x].m, o->x * 16 - ox, o->y * 16 - oy, wide, x0, x1);
        } else if (o->kind == OV_SPRITE) {
            const Spr *s = spr_find(o->key, 0);
            if (!s) continue;
            int px = smooth ? o->mx - o->sx : o->x;
            put_sprite(s, o->flags, px - ox, o->y - oy, o->skip, o->rows, wide, cx0, cx1);
        } else if (o->kind == OV_BAR) {
            int bx = hud_x(v, o->x - (sh->ox + S.pan));
            if (!edge_bar(v, bx, o->y - oy, o->units, o->colour)) put_bar(bx, o->y - oy, o->units, o->colour, wide, x0, x1);
        } else if (o->kind == OV_CULLED && wide) {
            const Spr *s = spr_find(o->key, 0);
            if (!s) continue;
            int sx = o->mx - (sh->sx + ox), sy = o->my - (sh->sy + oy);
            put_sprite(s, o->flags, sx, sy, 0, s->h, wide, x0, x1);
        }
    }
    (void)ph;
    /* the sides: dimmed; outside the camera's limits: masked */
    for (int y = 0; y < S.lines; y++)
        for (int x = x0; x < x1; x++) {
            int side = x < 0 || x >= SC_W;
            if (side && lim) {
                int mxp = sh->sx + ox + x, myp = sh->sy + oy + y;
                if (mxp < lx0 || mxp >= lx1 || myp < ly0 || myp >= ly1) { scr_side[y][x + wide] = 2; continue; }
            }
            if (side) scr_side[y][x + wide] = 1;
        }
}


/* ---- the sharper layers, the packs, the high-refresh interpolation ----
 *
 * The same scene drawn at n output pixels a pixel (EngSceneView.scale), straight to RGB: the
 * view's tiles as one image (with a margin) scaled with the tiles' filter, each sprite image and
 * each late tile scaled on its own with its layer's filter (upscale.h), replacement images from
 * a pack in place of any of them (packs.h), and the camera and sprites between the frame shown
 * before and this one (EngSceneView.behind, eng_scene_latch). At n = 1 with nothing between
 * frames it gives exactly what draw() does (eng_scene_force_hd makes the self-check use it). */

int eng_scene_force_hd;

int eng_scene_latch(void)
{
    if (L.any && L.seq == S.show_seq) return 0;     /* nothing new: still between the same two */
    L.from = L.now;
    L.now.ok = eng_scene_ready() && S.shown.lines_done >= S.lines;
    L.now.sh = S.shown;
    L.now.pan = S.pan;
    L.now.cut = S.cut_seq;
    L.seq = S.show_seq;
    L.any = 1;
    return 1;
}

/* where the camera is, on the map: the page's map pixel at the screen's top left */
static void cam_of(const Shown *sh, int pan, int smooth, int *x, int *y)
{
    *x = sh->sx + (smooth ? sh->camx - sh->sx : sh->ox + pan);
    *y = sh->sy + sh->oy;
}

#define HD_SNAP_CAMERA  32              /* a camera move bigger than this between two frames: no interpolation */
#define HD_SNAP_SPRITE  24              /* an object's move bigger than this: it is drawn where it is now */

/* the move of the object behind overlay i of page b since page a (the frame before), in map
   pixels; 0 if it was not there, is something else now, or jumped */
static int ov_moved(const Page *b, int i, const Page *a, int *dx, int *dy)
{
    const Ov *o = &b->ov[i];
    if (!o->src) return 0;
    int k = 0;                          /* an object can queue more than one sprite: the k-th of them */
    for (int j = 0; j < i; j++)
        if ((b->ov[j].kind == OV_SPRITE || b->ov[j].kind == OV_CULLED) && b->ov[j].src == o->src) k++;
    for (int j = 0; j < a->nov; j++) {
        const Ov *q = &a->ov[j];
        if ((q->kind != OV_SPRITE && q->kind != OV_CULLED) || q->src != o->src || k--) continue;
        if ((q->key >> 16) != (o->key >> 16)) return 0;
        int ddx = (int16_t)(q->objx - o->objx), ddy = (int16_t)(q->objy - o->objy);
        if (abs(ddx) > HD_SNAP_SPRITE || abs(ddy) > HD_SNAP_SPRITE) return 0;
        *dx = ddx; *dy = ddy;
        return 1;
    }
    return 0;
}

static void *hd_grow(uint8_t **p, size_t *cap, size_t n)
{
    if (n > *cap) {
        uint8_t *q = (uint8_t *)realloc(*p, n);
        if (!q) return NULL;
        *p = q; *cap = n;
    }
    return *p;
}

static const uint8_t *spr_scaled(Spr *s, int n, int f)
{
    if (n == 1) return s->pix;
    if (s->sc && s->sc_n == n && s->sc_f == f) return s->sc;
    free(s->sc);
    s->sc = (uint8_t *)malloc((size_t)s->w * s->h * n * n);
    if (!s->sc) return NULL;
    eng_upscale(s->pix, s->w, s->h, s->w, n, f, s->sc);
    s->sc_n = (int8_t)n; s->sc_f = (int8_t)f;
    return s->sc;
}

static const uint8_t *tile_scaled(int t, int n, int f)
{
    if (n == 1) return S.tile[t];
    if (S.tile_sc[t] && S.tile_sc_n[t] == n && S.tile_sc_f[t] == f) return S.tile_sc[t];
    if (!S.tile_sc[t] && !(S.tile_sc[t] = (uint8_t *)malloc(256 * ENG_UPSCALE_MAX * ENG_UPSCALE_MAX))) return NULL;
    eng_upscale(S.tile[t], 16, 16, 16, n, f, S.tile_sc[t]);
    S.tile_sc_n[t] = (int8_t)n; S.tile_sc_f[t] = (int8_t)f;
    return S.tile_sc[t];
}

/* the output the drawing goes to */
typedef struct {
    uint8_t *rgb, *mask;
    int ow, ln, n;                      /* width, the lines drawn (the game's lines times n), n */
    uint8_t lut[16][3];
} Hd;

/* a w x h image (scaled by n already: wn x hn) at output (x0, y0), its rows from skip on (output
   rows); colour numbers or a pack's RGBA; clipped to [cx0, cx1) and the lines drawn. mask: only
   where the mask lets sprites show; set_mask: the mask under it becomes m */
static void hd_image(Hd *o, const uint8_t *idx, const EngPackImage *rep, int wn, int hn, int mirror, int x0, int y0,
                     int skip, int rows, int cx0, int cx1, int masked, const uint8_t *set_mask)
{
    if (cx0 < 0) cx0 = 0;
    if (cx1 > o->ow) cx1 = o->ow;
    for (int r = 0; r < rows; r++) {
        int iy = skip + r, y = y0 + r;
        if (iy < 0 || iy >= hn || y < 0 || y >= o->ln) continue;
        uint8_t *dst = o->rgb + ((size_t)y * o->ow) * 3, *mk = o->mask + (size_t)y * o->ow;
        int xa = x0 > cx0 ? x0 : cx0, xb = x0 + wn < cx1 ? x0 + wn : cx1;
        for (int x = xa; x < xb; x++) {
            int ix = mirror ? wn - 1 - (x - x0) : x - x0;
            if (masked && !mk[x]) continue;
            if (rep) {
                const uint8_t *px = rep->rgba + 4 * ((size_t)(iy * rep->h / hn) * rep->w + (size_t)(ix * rep->w / wn));
                if (px[3] < 128) continue;
                memcpy(dst + 3 * x, px, 3);
            } else {
                uint8_t v = idx[(size_t)iy * wn + ix];
                if (v == VT_CLEAR) continue;
                memcpy(dst + 3 * x, o->lut[v & 15], 3);
            }
            if (set_mask) mk[x] = set_mask[(size_t)iy * wn + ix];
        }
    }
}

/* a tile's mask scaled by n (nearest): 1 sprites show */
static const uint8_t *mask_scaled(int m, int n)
{
    static uint8_t out[256 * ENG_UPSCALE_MAX * ENG_UPSCALE_MAX];
    int w = 16 * n;
    for (int y = 0; y < w; y++)
        for (int x = 0; x < w; x++) {
            uint16_t row = m >= 0 && S.mask_ok[m] ? S.mask[m][y / n] : 0xFFFF;
            out[y * w + x] = (uint8_t)(row >> (15 - x / n) & 1);
        }
    return out;
}

static uint8_t *hd_bg, *hd_bgm, *hd_bgn, *hd_bgmn, *hd_mask;
static size_t hd_bg_cap, hd_bgm_cap, hd_bgn_cap, hd_bgmn_cap, hd_mask_cap;

/* the scene into rgb ((320 + 2 wide) n x 200 n); from: the frame before, behind: how far toward it */
static int hd_draw(const Shown *sh, int pan, const EngSceneView *v, const Held *from, double behind, uint8_t *rgb)
{
    const Page *p = &sh->pg;
    int n = v->scale < 1 ? 1 : v->scale > ENG_UPSCALE_MAX ? ENG_UPSCALE_MAX : v->scale;
    int wide = v->wide, smooth = v->smooth, x0 = -wide, w = SC_W + 2 * wide;
    int fs = v->filter_sprites, ft = v->filter_tiles, packs = eng_pack_on(), dump = eng_pack_dumping();
    Hd o;
    o.rgb = rgb; o.ow = w * n; o.ln = S.lines * n; o.n = n;
    palette(v->look < 0 ? S.card : v->look, o.lut);
    /* the camera: the page's pixel at the screen's top left, maybe between two frames */
    double cx = smooth ? sh->camx - sh->sx : sh->ox + pan, cy = sh->oy;
    int interp = 0;
    if (from && behind > 0) {
        int ax, ay, bx, by;
        cam_of(&from->sh, from->pan, smooth, &ax, &ay);
        cam_of(sh, pan, smooth, &bx, &by);
        if (abs(ax - bx) <= HD_SNAP_CAMERA && abs(ay - by) <= HD_SNAP_CAMERA) {
            interp = 1;
            cx += behind * (ax - bx);
            cy += behind * (ay - by);
        }
    }
    shift_x = (int)floor((sh->ox + pan - cx) * n + 0.5);
    shift_y = (int)floor((sh->oy - cy) * n + 0.5);
    int bx = (int)floor(cx), by = (int)floor(cy);
    int fx = (int)floor((cx - bx) * n + 0.5), fy = (int)floor((cy - by) * n + 0.5);
    if (fx >= n) { bx++; fx -= n; }
    if (fy >= n) { by++; fy -= n; }
    /* the tiles as one image: page pixels (bx + x0 - M, by - M) on, a margin M around the view */
    enum { M = 2 };
    int bw = w + 2 * M, bh = S.lines + 2 * M;
    if (!hd_grow(&hd_bg, &hd_bg_cap, (size_t)bw * bh) || !hd_grow(&hd_bgm, &hd_bgm_cap, (size_t)bw * bh) ||
        !hd_grow(&hd_bgn, &hd_bgn_cap, (size_t)bw * bh * n * n) || !hd_grow(&hd_bgmn, &hd_bgmn_cap, (size_t)bw * bh * n * n) ||
        !hd_grow(&hd_mask, &hd_mask_cap, (size_t)o.ow * o.ln))
        return 0;
    o.mask = hd_mask;
    int px0 = bx + x0 - M, py0 = by - M;
    int c0 = px0 >> 4, c1 = (px0 + bw - 1) >> 4, r0 = py0 >> 4, r1 = (py0 + bh - 1) >> 4;
    static struct { int c, r, t; } reps[64 * 32];
    int nreps = 0;
    for (int r = r0; r <= r1; r++)
        for (int c = c0; c <= c1; c++) {
            int t = -1, m = -1;
            if (c >= 0 && c < S.cols && r >= 0 && r < S.rows && p->c[r][c].t >= 0) { t = p->c[r][c].t; m = p->c[r][c].m; }
            else if (S.ops && S.ops->map_tile) {
                t = S.ops->map_tile((sh->sx >> 4) + c, (sh->sy >> 4) + r);
                if (t >= 0) m = t;
            }
            if (t > 255) t = -1;
            for (int y = 0; y < 16; y++) {
                int j = r * 16 + y - py0;
                if (j < 0 || j >= bh) continue;
                uint16_t mrow = t >= 0 && m >= 0 && S.mask_ok[m] ? S.mask[m][y] : 0xFFFF;
                for (int x = 0; x < 16; x++) {
                    int i = c * 16 + x - px0;
                    if (i < 0 || i >= bw) continue;
                    hd_bg[j * bw + i] = t >= 0 && S.tile_ok[t] ? S.tile[t][y * 16 + x] : 0;
                    hd_bgm[j * bw + i] = (uint8_t)(mrow >> (15 - x) & 1);
                }
            }
            if (t >= 0 && S.tile_ok[t]) {
                if (dump) eng_pack_dump(S.tile_hash[t], S.tile[t], 16, 16, o.lut, "tile");
                if (packs && nreps < (int)(sizeof reps / sizeof reps[0]) && eng_pack_find(S.tile_hash[t])) {
                    reps[nreps].c = c; reps[nreps].r = r; reps[nreps].t = t; nreps++;
                }
            }
        }
    eng_upscale(hd_bg, bw, bh, bw, n, ft, hd_bgn);
    eng_upscale(hd_bgm, bw, bh, bw, n, ENG_UPSCALE_NEAREST, hd_bgmn);
    int bwn = bw * n;
    for (int y = 0; y < o.ln; y++) {
        const uint8_t *src = hd_bgn + (size_t)(y + fy + M * n) * bwn + fx + M * n;
        const uint8_t *srcm = hd_bgmn + (size_t)(y + fy + M * n) * bwn + fx + M * n;
        uint8_t *d = rgb + (size_t)y * o.ow * 3;
        for (int x = 0; x < o.ow; x++) memcpy(d + 3 * x, o.lut[src[x] & 15], 3);
        memcpy(hd_mask + (size_t)y * o.ow, srcm, (size_t)o.ow);
    }
    /* a cell's output pixel: (c * 16 - bx - x0) n - fx */
#define HD_X(px) (((px) - bx - x0) * n - fx)
#define HD_Y(py) (((py) - by) * n - fy)
    for (int k = 0; k < nreps; k++)
        hd_image(&o, NULL, eng_pack_find(S.tile_hash[reps[k].t]), 16 * n, 16 * n, 0, HD_X(reps[k].c * 16), HD_Y(reps[k].r * 16),
                 0, 16 * n, 0, o.ow, 0, NULL);
    /* the sprites, bars and late tiles, in the order they were drawn */
    const Page *pa = interp ? &from->sh.pg : NULL;
    for (int i = 0; i < p->nov; i++) {
        const Ov *ov = &p->ov[i];
        int cx0 = 0, cx1 = o.ow;
        if (!wide && !smooth) { cx0 = HD_X(0); cx1 = HD_X(S.cols * 16); }     /* the page's edges */
        int dx = 0, dy = 0, rx = 0, ry = 0;
        if (pa && (ov->kind == OV_SPRITE || ov->kind == OV_CULLED) && ov_moved(p, i, pa, &dx, &dy)) {
            rx = (int)floor(behind * dx * n + 0.5);
            ry = (int)floor(behind * dy * n + 0.5);
        }
        if (ov->kind == OV_TILE) {
            int t = ov->tile & 255;
            const EngPackImage *rep = packs ? eng_pack_find(S.tile_hash[t]) : NULL;
            const uint8_t *im = S.tile_ok[t] ? tile_scaled(t, n, ft) : NULL;
            if (!im && !rep) continue;
            if (dump && S.tile_ok[t]) eng_pack_dump(S.tile_hash[t], S.tile[t], 16, 16, o.lut, "tile");
            const uint8_t *m = mask_scaled(p->c[ov->y][ov->x].m, n);
            /* the late tile and the mask of its cell (put_tile, put_mask) */
            hd_image(&o, im, rep, 16 * n, 16 * n, 0, HD_X(ov->x * 16), HD_Y(ov->y * 16), 0, 16 * n, 0, o.ow, 0, m);
        } else if (ov->kind == OV_SPRITE || (ov->kind == OV_CULLED && wide)) {
            Spr *sp = spr_find(ov->key, 0);
            if (!sp || !sp->pix) continue;
            const EngPackImage *rep = packs ? eng_pack_find(sp->hash) : NULL;
            const uint8_t *im = rep ? NULL : spr_scaled(sp, n, fs);
            if (!im && !rep) continue;
            if (dump) eng_pack_dump(sp->hash, sp->pix, sp->w, sp->h, o.lut, "sprite");
            if (ov->kind == OV_SPRITE) {
                int px = smooth ? ov->mx - ov->sx : ov->x;
                hd_image(&o, im, rep, sp->w * n, sp->h * n, ov->flags & VT_F_MIRROR, HD_X(px) + rx, HD_Y(ov->y) + ry,
                         ov->skip * n, ov->rows * n, cx0, cx1, ov->flags & VT_F_MASK, NULL);
            } else {
                hd_image(&o, im, rep, sp->w * n, sp->h * n, ov->flags & VT_F_MIRROR, HD_X(ov->mx - sh->sx) + rx,
                         HD_Y(ov->my - sh->sy) + ry, 0, sp->h * n, 0, o.ow, ov->flags & VT_F_MASK, NULL);
            }
        } else if (ov->kind == OV_BAR) {
            if (edge_bar(v, hud_x(v, ov->x - (sh->ox + pan)), ov->y - sh->oy, ov->units, ov->colour)) continue;
            int bx0 = (hud_x(v, ov->x - (sh->ox + pan)) - x0) * n, by0 = (ov->y - sh->oy) * n;
            for (int k = -1; k < 64; k++) {
                int c = 0;
                if (k >= 0 && !(k & 1)) c = ((uint8_t)(ov->units - (k / 2 + 1)) & 0x80) ? 0 : ov->colour;
                for (int yy = 0; yy < n; yy++) {
                    int y = by0 - (1 + k) * n + yy;
                    if (y < 0 || y >= o.ln) continue;
                    for (int x = bx0; x < bx0 + 8 * n; x++)
                        if (x >= 0 && x < o.ow) memcpy(rgb + ((size_t)y * o.ow + x) * 3, o.lut[c & 15], 3);
                }
            }
        }
    }
#undef HD_X
#undef HD_Y
    /* the sides: dimmed; outside the camera's limits: masked; below the game's lines: black */
    int lx0 = 0, ly0 = 0, lx1 = 0, ly1 = 0, lim = wide && S.ops && S.ops->view_limits && S.ops->view_limits(&lx0, &ly0, &lx1, &ly1);
    int d = v->dim < 0 ? 0 : v->dim;
    for (int y = 0; y < SC_H * n; y++) {
        uint8_t *row = rgb + (size_t)y * o.ow * 3;
        if (y >= o.ln) { memset(row, 0, (size_t)o.ow * 3); continue; }
        if (!wide) continue;
        int myp = sh->sy + by + (y + fy) / n, yout = lim && (myp < ly0 || myp >= ly1);
        for (int x = 0; x < o.ow; x++) {
            if (x >= wide * n && x < (wide + SC_W) * n) { x = (wide + SC_W) * n - 1; continue; }
            int mxp = sh->sx + bx + x0 + (x + fx) / n;
            uint8_t *q = row + 3 * x;
            if (lim && (yout || mxp < lx0 || mxp >= lx1)) { q[0] = q[1] = q[2] = 0; continue; }
            if (d < 100) { q[0] = (uint8_t)(q[0] * d / 100); q[1] = (uint8_t)(q[1] * d / 100); q[2] = (uint8_t)(q[2] * d / 100); }
        }
    }
    bars_late(rgb, o.ow, o.ln, n, (const uint8_t (*)[3])o.lut);
    return 1;
}

static int hd_picture(uint8_t *rgb, const EngSceneView *v)
{
    int n = v->scale < 1 ? 1 : v->scale > ENG_UPSCALE_MAX ? ENG_UPSCALE_MAX : v->scale;
    if (S.shown.lines_done < S.lines) {     /* the lines not copied yet: the frame before */
        static uint8_t *keep;
        static size_t keep_cap;
        size_t sz = (size_t)(SC_W + 2 * v->wide) * n * SC_H * n * 3, row = (size_t)(SC_W + 2 * v->wide) * n * 3;
        int dl = S.shown.lines_done < 0 ? 0 : S.shown.lines_done;
        if (!hd_grow(&keep, &keep_cap, sz) || !hd_draw(&S.prev, S.pan, v, NULL, 0, keep)) return 0;
        if (!hd_draw(&S.shown, S.pan, v, NULL, 0, rgb)) return 0;
        memcpy(rgb + (size_t)dl * n * row, keep + (size_t)dl * n * row, sz - (size_t)dl * n * row);
        return 1;
    }
    const Held *from = NULL;
    if (v->behind > 0 && L.any && L.seq == S.show_seq && L.from.ok && L.now.ok && L.from.cut == L.now.cut &&
        L.now.cut == S.cut_seq)
        from = &L.from;
    return hd_draw(&S.shown, S.pan, v, from, from ? v->behind : 0, rgb);
}

int eng_scene_picture(uint8_t *rgb, const EngSceneView *v)
{
    EngSceneView one = { 0, 0, 100, -1, 1, 0, 0, 0 };
    if (!v) v = &one;
    if (!eng_scene_ready()) return 0;
    EngSceneView vv = *v;
    if (vv.wide < 0) vv.wide = 0;
    if (vv.wide > SC_MAXWIDE) vv.wide = SC_MAXWIDE;
    if (vv.scale > 1 || vv.behind > 0 || eng_pack_on() || eng_scene_force_hd) return hd_picture(rgb, &vv);
    int w = SC_W + 2 * vv.wide;
    if (S.shown.lines_done < S.lines) {     /* the lines not copied yet: the frame before */
        static uint8_t keep[SC_H][SC_W + 2 * SC_MAXWIDE], keep_side[SC_H][SC_W + 2 * SC_MAXWIDE];
        int d = S.shown.lines_done < 0 ? 0 : S.shown.lines_done;
        draw(&S.prev, &vv);
        memcpy(keep, scr_idx, sizeof keep);
        memcpy(keep_side, scr_side, sizeof keep_side);
        draw(&S.shown, &vv);
        memcpy(scr_idx[d], keep[d], sizeof keep[0] * (size_t)(SC_H - d));
        memcpy(scr_side[d], keep_side[d], sizeof keep_side[0] * (size_t)(SC_H - d));
    } else draw(&S.shown, &vv);
    uint8_t lut[16][3];
    palette(vv.look < 0 ? S.card : vv.look, lut);
    for (int y = 0; y < SC_H; y++)
        for (int x = 0; x < w; x++) {
            uint8_t *o = rgb + (y * w + x) * 3;
            if (y >= S.lines || scr_side[y][x] == 2) { o[0] = o[1] = o[2] = 0; continue; }
            memcpy(o, lut[scr_idx[y][x] & 15], 3);
            if (scr_side[y][x] == 1 && vv.dim < 100) {
                int d = vv.dim < 0 ? 0 : vv.dim;
                o[0] = (uint8_t)(o[0] * d / 100); o[1] = (uint8_t)(o[1] * d / 100); o[2] = (uint8_t)(o[2] * d / 100);
            }
        }
    bars_late(rgb, w, S.lines, 1, (const uint8_t (*)[3])lut);
    return 1;
}

/* ---- the self-check ---- */

static void ppm(const char *path, const uint8_t *rgb)
{
    FILE *f = eng_fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", SC_W, SC_H);
    fwrite(rgb, 1, SC_W * SC_H * 3, f);
    fclose(f);
}

int eng_scene_check(const uint8_t *orig, long frame, const char *dump)
{
    static uint8_t mine[SC_W * SC_H * 3];
    S.st.frames++;
    if (!eng_scene_picture(mine, NULL)) { S.st.fallback++; return 0; }
    /* the lines the game shows (MM1: 192; the device model shows the memory after the page
       below them, which the original's CRTC setting hides) */
    size_t n = (size_t)SC_W * 3 * (size_t)S.lines;
    if (!memcmp(mine, orig, n)) { S.st.enhanced++; return 1; }
    S.st.mismatched++;
    if (S.st.first_mismatch < 0) {
        S.st.first_mismatch = frame;
        if (dump) {
            char p[1100];
            snprintf(p, sizeof p, "%s-orig.ppm", dump); ppm(p, orig);
            snprintf(p, sizeof p, "%s-scene.ppm", dump); ppm(p, mine);
            int k = 0;
            for (int i = 0; i < SC_W * S.lines && k < 8; i++)
                if (memcmp(mine + 3 * i, orig + 3 * i, 3)) {
                    fprintf(stderr, "selfcheck: frame %ld pixel (%d, %d) scene %02X%02X%02X original %02X%02X%02X\n", frame,
                            i % SC_W, i / SC_W, mine[3 * i], mine[3 * i + 1], mine[3 * i + 2], orig[3 * i], orig[3 * i + 1], orig[3 * i + 2]);
                    k++;
                }
        }
    }
    return -1;
}

const EngSceneStats *eng_scene_stats(void) { return &S.st; }
