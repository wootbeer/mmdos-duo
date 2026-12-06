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
#include "scene.h"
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

typedef struct { uint32_t key; int16_t w, h; uint8_t *pix; } Spr;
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
} S;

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

void eng_scene_reset(const EngVideoOps *ops)
{
    for (int i = 0; i < SC_SPRS; i++) free(S.spr[i].pix);
    memset(&S, 0, sizeof S);
    S.ops = ops;
    S.card = -1;
    S.st.first_mismatch = -1;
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
        s->pix = (uint8_t *)malloc((size_t)(e->w * e->h > 0 ? e->w * e->h : 1));
        if (!s->pix) { s->w = s->h = 0; break; }
        memcpy(s->pix, e->pix, (size_t)(e->w * e->h));
        s->w = (int16_t)e->w; s->h = (int16_t)e->h;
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
        Spr *s = spr_find(e->key, 0);
        stain(p, e->x, e->y, e->x + (s ? s->w : 16 * SC_COLS), e->y + e->rows);
        ov_add(p, &o);
        break; }
    case VT_CULLED: {
        if (!(p = page_find(e->page, 1))) break;
        Ov o = { 0 };
        o.kind = OV_CULLED; o.flags = (uint8_t)e->flags; o.key = e->key; o.mx = (int16_t)e->mx; o.my = (int16_t)e->my;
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
    case VT_FOREIGN:
        touched(e->page);
        for (int i = 0; i < 6; i++)
            if (S.pages[i].used && (e->page == VT_ALL || S.pages[i].id == e->page)) page_unknown(&S.pages[i]);
        if (e->page != VT_ALL && !page_find(e->page, 0) && (p = page_find(e->page, 1))) page_unknown(p);
        break;
    case VT_SHOW:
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

/* the scene into scr_idx: the page's pixel (ox, oy) at the screen's top left, and wide pixels
   each side */
static void draw(const Shown *sh, const EngSceneView *v)
{
    const Page *p = &sh->pg;
    int wide = v->wide, smooth = v->smooth;
    int ox = smooth ? sh->camx - sh->sx : sh->ox + S.pan, oy = sh->oy;
    int x0 = -wide, x1 = SC_W + wide;           /* screen pixels drawn */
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
            put_bar(o->x - (sh->ox + S.pan), o->y - oy, o->units, o->colour, wide, x0, x1);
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

int eng_scene_picture(uint8_t *rgb, const EngSceneView *v)
{
    EngSceneView one = { 0, 0, 100, -1 };
    if (!v) v = &one;
    if (!eng_scene_ready()) return 0;
    EngSceneView vv = *v;
    if (vv.wide < 0) vv.wide = 0;
    if (vv.wide > SC_MAXWIDE) vv.wide = SC_MAXWIDE;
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
    return 1;
}

/* ---- the self-check ---- */

static void ppm(const char *path, const uint8_t *rgb)
{
    FILE *f = fopen(path, "wb");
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
