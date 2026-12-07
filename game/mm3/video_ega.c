/* video_ega.c - Mega Man 3's EGA driver: 320x200 in 16 colours (mode 0Dh) with a 336x224
 * virtual screen, two pages in video memory and the tile graphics past them (A000:6E40).
 * Tiles are drawn with the EGA's latches (write mode 1); sprites and bars plane by plane.
 * With masking on, a copy of each page's background is kept in the block at 592A at the same
 * offsets, and sprites are only drawn where it lets them. Sprites are 5 bytes per 8 pixels
 * (mask, then the 4 planes), with a copy shifted 4 pixels.
 *
 * First what the three drivers share (the animated tiles, the scroll's bookkeeping, DOS memory,
 * the driver table: the last three, and mirroring sprites, are the same in Mega Man 1, so their
 * work is in game/shared/screen.c); then the EGA driver, a plain function per operation (mm3_video_ega at the
 * end), each followed by the routine for register code. All the routines but 6190 and 65FC are
 * reached through the game's table, so the wrappers are exact. */
#include "video.h"
#include <stdio.h>
#include <stdlib.h>
#include "../shared/screen.h"
#include "../shared/vtap.h"

/* ======== what the drivers share ======== */

/* the screen state as the shared code sees it (game/shared/shared.h: the same layout as MM1's) */
_Static_assert(sizeof(Mm3Screen) == sizeof(ShScreen) && offsetof(Mm3Screen, next) == offsetof(ShScreen, next)
               && offsetof(Mm3Screen, anim_clock) == offsetof(ShScreen, tick) && offsetof(Mm3Screen, width) == offsetof(ShScreen, width)
               && offsetof(Mm3View, page) == offsetof(ShView, page) && offsetof(Mm3View, fine_y) == offsetof(ShView, fine_y), "ShScreen");

const Mm3VideoDriver *mm3_video_driver(void)
{
    static const Mm3VideoDriver *const all[] = { &mm3_video_ega, &mm3_video_cga, &mm3_video_tandy };
    for (unsigned i = 0; i < sizeof all / sizeof all[0]; i++)
        if (drv_entry(DRV_SHOW_PAGE) == all[i]->entries[DRV_SHOW_PAGE]) return all[i];
    return NULL;
}

const Mm3VideoDriver *mm3_drv(int i)
{
    static const Mm3VideoDriver *const all[] = { &mm3_video_ega, &mm3_video_cga, &mm3_video_tandy };
    for (unsigned k = 0; k < sizeof all / sizeof all[0]; k++)
        if (drv_entry(i) == all[k]->entries[i]) return all[k];
    fprintf(stderr, "mm3: no driver has %04X for operation %d\n", drv_entry(i), i);
    exit(3);
}

#if !GAME_LIFT
/* the set-up of the card whose routine is at at (EGA, CGA, Tandy): 0 if the game ends (with too
   little memory the EGA's and the CGA's jump to the fatal-error screen; the Tandy's returns) */
static int mm3_card_init(uint16_t at)
{
    static const struct { uint16_t at; const Mm3VideoDriver *d; } inits[] = {
        { 0x6AD3, &mm3_video_ega }, { 0x7EFA, &mm3_video_cga }, { 0x749A, &mm3_video_tandy },
    };
    for (unsigned k = 0; k < sizeof inits / sizeof inits[0]; k++)
        if (inits[k].at == at) return inits[k].d->init() || inits[k].d == &mm3_video_tandy;
    fprintf(stderr, "mm3: no card's set-up at %04X\n", at);
    exit(3);
}

/* the card's set-up: the routine at at, from the game's table at VIDEO_INITS (the original's
   call [bx+5054h]), charged as it. 0 if the game ends (mm3_fatal) */
int mm3_video_init(uint16_t at)
{
    int ok;
    CHARGED_BY(lift_at(lift_code(), at), ok = mm3_card_init(at));
    return ok;
}

/* the driver's memory back to DOS: 0 if the game ends (DOS refused: the EGA's and the CGA's set
   exit_error and jump to the fatal-error screen; the Tandy's returns) */
static int mm3_card_free(void)
{
    const Mm3VideoDriver *d = mm3_drv(DRV_FREE_MEMORY);
    if (d->free_memory() || d == &mm3_video_tandy) return 1;
    exit_error = 1;
    return 0;
}

/* the same, through the game's table (5E2D), charged as the routine there */
int mm3_video_free(void)
{
    int ok;
    CHARGED_BY(lift_at(lift_code(), drv_entry(DRV_FREE_MEMORY)), ok = mm3_card_free());
    return ok;
}
#endif

/* the driver's routines into the game's table (0: an entry the driver leaves as it is) */
void video_install(const uint16_t *entries)
{
    static const uint16_t slots[DRV_ENTRIES] = {
#define SLOT(i) DRIVER_TABLE + 2 * (i)
        SLOT(0), SLOT(1), SLOT(2), SLOT(3), SLOT(4), SLOT(5), SLOT(6), SLOT(7), SLOT(8), SLOT(9),
        SLOT(10), SLOT(11), SLOT(12), SLOT(13), SLOT(14), SLOT(15), SLOT(16), SLOT(17), SLOT(18),
#undef SLOT
    };
    sh_driver_install(slots, DRV_ENTRIES, entries, 1);
}

int video_dos_free(uint16_t seg) { return sh_dos_free(seg); }
int video_dos_alloc(uint16_t paras, uint16_t *seg) { return sh_dos_alloc(paras, seg); }

void video_scroll_track(int16_t right, int16_t down, uint16_t col_bytes, uint16_t row_bytes, int timed)
{
    Mm3Screen *s = mm3_screen();
    sh_scroll_track((ShScreen *)s, right, down, col_bytes, row_bytes);
    if (timed) spend(sh_scroll_insns(s->edges));
}

/* Attribute 4: animates by anim_clock every 4^(attr & 3) frames, two frames (0, 1), or with 8
   four (0, 1, 2, 1). 8 alone: the frame is anim_phase[attr & 3]. (The time: the original's
   instructions on each path) */
VideoAnim video_anim_frame(uint8_t tile, uint8_t attr)
{
    VideoAnim a = { 0 };
    int n = 5 + 4;                              /* push .. jz, and the pops and ret */
    uint8_t frame;
    if (attr & ANIM_BY_CLOCK) {
        a.by_clock = 1;
        n += 4 + ((attr & 3) != 0);
        frame = mm3_screen()->anim_clock;
        for (int k = 0; k < (attr & 3) * 2; k++) {
            int out = frame & 1;
            frame >>= 1;
            if (out) {                          /* not this frame */
                a.ticks = frame;
                a.insns = n + 2;
                return a;
            }
            n += 3;
        }
        int four = (attr & ANIM_BY_PHASE) && (frame & 3) != 3;
        n += 2 + ((attr & ANIM_BY_PHASE) ? 3 : 0) + (four ? 0 : 2);
        frame &= four ? 3 : 1;
    } else if (attr & ANIM_BY_PHASE) {
        n += 2 + 3;
        frame = mm3_screen()->anim_phase[attr & 3];
    } else {
        a.insns = n + 2;
        return a;
    }
    a.draw = 1;
    a.tile = (uint8_t)(frame + tile);
    a.insns = n + 2;
    return a;
}

/* draws through the game's table, as the original: ah = the tile, di = where, cx = count (0 by
   the clock), si = the counter's number (by a counter); al, bl as they came */
void video_anim_tile(uint8_t tile, uint8_t attr, uint16_t seg, uint16_t at, uint16_t count)
{
    VideoAnim a = video_anim_frame(tile, attr);
    spend(a.insns);
    if (!a.draw) return;
#if GAME_LIFT
    (void)seg;                          /* (in es) */
    al = attr; bl = tile; di = at;
    if (a.by_clock) cx = 0;
    else { cx = count; si = attr & 3; }
    ah = a.tile;
    call_asm(drv_entry(DRV_DRAW_TILE));
#else
    (void)count;
    DRV_ARG(DRV_DRAW_TILE, at, draw_tile(a.tile, seg, at));
#endif
}

#if GAME_LIFT
// @lift 6190 near timed plain=video_anim_tile
/* al = the tile's attributes, bl = the tile, di = where: draws it through the driver's table if
   its frame is due. si, di, cx kept. Not due: ah = the clock as far as it was tested, cf set
   (zf if 0); not animated: cf clear, zf set. */
void ega_anim_tile(void)
{
    uint16_t sdi = di, ssi = si, scx = cx;
    uint8_t attr = al;
    VideoAnim a = video_anim_frame(bl, attr);
    video_anim_tile(bl, attr, es, di, cx);
    if (!a.draw) {
        if (a.by_clock) { ah = a.ticks; set_cf(1); set_zf(a.ticks == 0); }
        else { set_cf(0); set_zf(1); }
    }
    di = sdi; si = ssi; cx = scx;
}
#endif /* GAME_LIFT */

void video_anim_view(uint16_t seg, uint16_t at, int rows, uint16_t step, uint16_t row_step, int call_insns)
{
    const Mm3Screen *s = mm3_screen();
    uint16_t map = s->cur.map_at;
    for (int r = 0; r < rows; r++, map += s->width, at += row_step) {
        uint16_t p = at;
        for (int c = 0; c < VIEW_COLS; c++, p += step) {
            uint8_t tile = map_byte(map + c), attr = tile_attr(tile);
            if (!(attr & (ANIM_BY_CLOCK | ANIM_BY_PHASE))) continue;
            spend(call_insns);
            REGS(ds = MAP_SEG; es = seg; bh = 0; si = (uint16_t)(map + c));   /* the loop's registers */
            video_anim_tile(tile, attr, seg, p, (uint16_t)(VIEW_COLS - c));
        }
    }
}

#if GAME_LIFT
void video_anim_regs(int rows)
{
    const Mm3Screen *s = mm3_screen();
    uint16_t map = s->cur.map_at;
    VideoAnim last = { 0 };
    int last_at = -1, end = rows * VIEW_COLS - 1;
    uint8_t attr = 0;
    for (int r = 0; r < rows; r++, map += s->width)
        for (int c = 0; c < VIEW_COLS; c++) {
            uint8_t tile = map_byte(map + c);
            attr = tile_attr(tile);
            if (attr & (ANIM_BY_CLOCK | ANIM_BY_PHASE)) {
                last = video_anim_frame(tile, attr);
                last_at = r * VIEW_COLS + c;
            }
        }
    if (last_at >= 0 && !last.draw && last.by_clock) ah = last.ticks;
    if (!(last_at == end && last.draw)) al = attr;  /* else what the draw left */
}
#endif /* GAME_LIFT */

/* mirror an image in place: each row's columns (unit bytes) in the other order, each byte
   through bit_reverse, and its flag of being mirrored toggled. Timed with the original's
   instructions: at the start, a row, a part of a column, a swap */
void video_mirror(uint16_t seg, uint16_t data, uint16_t cols, uint16_t rows, int unit,
                  int t_start, int t_row, int t_part, int t_swap)
{
    sh_mirror(seg, data, cols, rows, unit, BIT_REVERSE, t_start, t_row, t_part, t_swap);
}

Mm3Sprite *video_shown_entry(uint16_t frame, uint16_t x, uint16_t y)
{
    const Mm3FrameSprite *f = frame_sprite(frame);
    const Mm3SpriteImage *img = sprite_image(f->image_seg, f->image);
    Mm3Sprite *e = &mm3_sprites()->shown;
    e->facing = 0;
    e->vflags = VF_OPAQUE;
    e->cols = img->cols;
    e->stride = img->cols;
    e->rows = img->rows;
    e->height = img->rows;
    e->shift = img->shift;
    e->x = (uint16_t)(x + f->off_x);
    e->line = (uint16_t)((y + f->off_y) << 1);
    e->skip = 0;
    e->data = (uint16_t)(f->image + sizeof(Mm3SpriteImage));
    e->data_seg = f->image_seg;
    return e;
}

/* ======== the EGA driver ======== */

#define EGA_ROW         0x2A            /* bytes a row (336 pixels) */
#define EGA_TILE_ROWS   (16 * EGA_ROW)  /* a row of tiles */
#define EGA_PAGE_SIZE   0x24C0          /* 224 rows */
#define EGA_PAGE_LAST   0x4980          /* the pages move on by a page, back to 0 after this one */
#define EGA_TILES       0x6E40          /* the tiles, in video memory past the pages */
#define EGA_TILE_BYTES  32              /* a tile's bytes in a plane, and its mask's */
#define EGA_VIEW_ROWS   14
#define EGA_CLEAR_BYTES 0x20D0
#define ega_back_seg    buf_seg(BUF_592A)   /* the pages' background copies (the tiles' masks) */

static Mm3Screen *scr(void) { return mm3_screen(); }
static int ega_masking(void) { return !(scr()->vflags & VF_NO_MASKING); }
static uint16_t ega_tile_src(uint8_t tile) { return (uint16_t)(tile * EGA_TILE_BYTES + EGA_TILES); }

/* ---- the scene tap (game/shared/vtap.h): only when its hook is set ---- */

/* the page an offset in video memory is in (0, 24C0h, 4980h), or -1 */
static int ega_page_of(uint16_t at)
{
    return at < 3 * EGA_PAGE_SIZE ? at / EGA_PAGE_SIZE * EGA_PAGE_SIZE : -1;
}

static void ega_tap_tile(uint8_t tile, uint16_t at, int masked)
{
    int page = ega_page_of(at);
    if (page >= 0) vtap_tile((uint16_t)page, (uint16_t)(at - page), tile, masked);
    else vtap_foreign(VT_ALL);
}

static void ega_tap_foreign(uint16_t at)
{
    int page = ega_page_of(at);
    vtap_foreign(page >= 0 ? (uint16_t)page : VT_ALL);
}

static void ega_tap_mode(void)
{
    VtEvent e = { 0 };
    uint8_t pal[17];
    e.op = VT_MODE; e.card = VT_CARD_EGA; e.cols = VIEW_COLS; e.rows_v = EGA_VIEW_ROWS; e.lines = 200;
    e.row_bytes = EGA_ROW; e.col_bytes = 2; e.tile_rows_bytes = EGA_TILE_ROWS; e.page_bytes = EGA_PAGE_SIZE;
    vtap(&e);
    for (int i = 0; i < 17; i++) pal[i] = V8(EGA_PALETTE + i);
    e.op = VT_PALETTE; e.pix = pal;
    vtap(&e);
}

/* ---- loading ---- */

/* a row of 320 pixels from load_buf (a pixel a byte, low 4 bits) to the draw page at load_ptr,
   and load_ptr a row down. Leaves the buffer's bytes with their nibbles swapped. */
static void ega_row_put(void)
{
    uint16_t at = (uint16_t)(scr()->cur.page + load_ptr);
    uint8_t p[4] = { 0 };
    if (VTAP_ON) ega_tap_foreign(at);
    vid_reg(EGA_GC, GC_BIT_MASK, 0xFF);
    for (int col = 0; col < 40; col++, at++) {
        for (int k = 0; k < 8; k++) {
            uint8_t v = load_buf(col * 8 + k);
            for (int pl = 0; pl < 4; pl++) p[pl] = (uint8_t)(p[pl] << 1 | (v >> pl & 1));
            load_buf(col * 8 + k) = (uint8_t)(v >> 4 | v << 4);
        }
        for (int pl = 0; pl < 4; pl++) {
            vid_reg(EGA_SEQ, SEQ_MAP_MASK, (uint8_t)(1 << pl));
            SET8(VSEG_EGA, at, p[pl]);
        }
    }
    vid_reg(EGA_SEQ, SEQ_MAP_MASK, 0x0F);
    load_ptr += EGA_ROW;
}

#if GAME_LIFT
// @lift 61D5 near plain=ega_row_put
/* 5E09. di, cx kept; bx = the last column's planes 1 and 0 */
void ega_put_row(void)
{
    uint16_t ptr = load_ptr;
    ega_row_put();
    uint8_t p0 = 0, p1 = 0;
    for (int k = 312; k < 320; k++) {
        uint8_t v = load_buf(k);
        v = (uint8_t)(v >> 4 | v << 4);          /* as it was read */
        p0 = (uint8_t)(p0 << 1 | (v & 1));
        p1 = (uint8_t)(p1 << 1 | (v >> 1 & 1));
    }
    es = VSEG_EGA; si = LOAD_BUF + 320;
    ax = 0x0F00 | SEQ_MAP_MASK; dx = EGA_SEQ;
    bx = (uint16_t)(p1 << 8 | p0);
    flags_add16(ptr, EGA_ROW);
}
#endif /* GAME_LIFT */

/* the sprites loaded at seg:load_ptr: each group of a mask byte and 8 pixels (a byte each)
   becomes the mask and 4 plane bytes (load_count groups); then after a 0 byte (not mirrored),
   the load_frames rows (load_cols columns of 5 bytes) again shifted 4 pixels right, a column
   wider. load_ptr ends past it all. (The time: the original's instructions, 104 a group, 60 a
   column of a row and some) */
static void ega_sprites_convert(uint16_t seg)
{
    spend(19 + 104 * (load_count ? load_count : 0x10000)
          + (load_frames ? load_frames : 0x10000) * (57 + 60 * (load_cols ? load_cols : 0x10000)));
    vtap_sprite_groups(seg, load_ptr, load_cols, load_frames);
    uint16_t src = load_ptr, dst = src, n = load_count;
    uint8_t p[4] = { 0 };
    do {
        SET8(seg, dst++, M8(seg, src++));       /* the mask */
        for (int k = 0; k < 8; k++) {
            uint8_t v = M8(seg, src++);
            for (int pl = 0; pl < 4; pl++) p[pl] = (uint8_t)(p[pl] << 1 | (v >> pl & 1));
        }
        for (int pl = 0; pl < 4; pl++) SET8(seg, dst++, p[pl]);
    } while (--n);

    src = load_ptr;
    SET8(seg, dst++, 0);
    uint16_t row_bytes = (uint16_t)(load_cols * 5), rows = load_frames;
    do {
        for (int part = 0; part < 5; part++) {  /* the mask and the 4 planes */
            uint16_t cols = load_cols;
            uint8_t left = 0;                   /* bits carried into the next column */
            do {
                uint8_t v = M8(seg, src);
                SET8(seg, dst, (uint8_t)(v >> 4 | left));
                left = (uint8_t)(v << 4);
                dst += 5; src += 5;
            } while (--cols);
            SET8(seg, dst, left);               /* the extra column */
            dst = (uint16_t)(dst - row_bytes + 1);
            src = (uint16_t)(src - row_bytes + 1);
        }
        dst += row_bytes;
        src = (uint16_t)(src + row_bytes - 5);
    } while (--rows);
    load_ptr = dst;
}

#if GAME_LIFT
// @lift 6236 near timed plain=ega_sprites_convert
/* 5E0B: es = the sprites' segment. si, di, cx kept; ax = the last byte as shifted (high) and
   what it carried (low), bx = the last group's plane 2 and that carry, dx = a row's bytes */
void ega_convert_sprites(void)
{
    uint16_t start = load_ptr, count = load_count, rows = load_frames, cols = load_cols;
    ega_sprites_convert(es);
    uint16_t row_bytes = (uint16_t)(cols * 5);
    uint16_t last = (uint16_t)(start + (uint16_t)(rows - 1) * row_bytes + 4 + (uint16_t)(cols - 1) * 5);
    uint8_t v = M8(es, last), prev = cols != 1 ? (uint8_t)(M8(es, (uint16_t)(last - 5)) << 4) : 0;
    uint8_t left = (uint8_t)(v << 4);
    ax = (uint16_t)((uint8_t)(v >> 4 | prev) << 8 | left);
    dx = row_bytes;
    bx = (uint16_t)(M8(es, (uint16_t)(start + count * 5 - 2)) << 8 | left);
    flags_sub16((uint16_t)(start + rows * row_bytes + 5), 5);
}
#endif /* GAME_LIFT */

/* a 16x16 tile from load_buf (a pixel a byte) into video memory at A6E4:at, 32 bytes in each
   plane; returns where the next goes. Leaves the buffer's bytes with their nibbles swapped. */
static uint16_t ega_tile_store(uint16_t at)
{
    uint16_t w = 0;
    if (VTAP_ON) {
        uint8_t pix[256];
        for (int k = 0; k < 256; k++) pix[k] = load_buf(k) & 15;
        VtEvent e = { 0 };
        e.op = VT_TILE_PIX; e.tile = at / EGA_TILE_BYTES; e.pix = pix;
        vtap(&e);
    }
    vid_reg(EGA_GC, GC_BIT_MASK, 0xFF);
    for (int pl = 0; pl < 4; pl++) {
        vid_reg(EGA_SEQ, SEQ_MAP_MASK, (uint8_t)(1 << pl));
        for (int row = 0; row < 16; row++) {
            for (int k = 0; k < 16; k++) {
                uint8_t v = load_buf(row * 16 + k);
                load_buf(row * 16 + k) = (uint8_t)(v >> 1 | v << 7);
                w = (uint16_t)(w << 1 | (v & 1));
            }
            SET8(VSEG_EGA_TILES, (uint16_t)(at + row * 2), (uint8_t)(w >> 8));
            SET8(VSEG_EGA_TILES, (uint16_t)(at + row * 2 + 1), (uint8_t)w);
        }
    }
    vid_reg(EGA_SEQ, SEQ_MAP_MASK, 0x0F);
    return (uint16_t)(at + EGA_TILE_BYTES);
}

#if GAME_LIFT
// @lift 62D6 near plain=ega_tile_store
/* 5E0D: di = where, moves on 32. si, cx kept; cf = the bit last shifted out of the word that
   collects a row: plane 3's, of the last pixel of row 14 */
void ega_store_tile(void)
{
    di = ega_tile_store(di);
    es = VSEG_EGA_TILES;
    ax = 0x0F00 | SEQ_MAP_MASK; dx = EGA_SEQ;
    set_cf(load_buf(14 * 16 + 15) >> 7 & 1);    /* bit 3, its nibbles now swapped */
    set_zf(0);                                  /* from the last inc si */
}
#endif /* GAME_LIFT */

/* with masking on, the tile's mask: 32 bytes from load_buf to the background block at
   at + 6E40; returns where the next goes */
static uint16_t ega_tile_mask_store(uint16_t at)
{
    if (!ega_masking()) return at;
    if (VTAP_ON) {
        VtEvent e = { 0 };
        e.op = VT_TILE_MASK; e.tile = at / EGA_TILE_BYTES; e.pix = &load_buf(0);
        vtap(&e);
    }
    for (int k = 0; k < EGA_TILE_BYTES; k++) SET8(ega_back_seg, (uint16_t)(at + EGA_TILES + k), load_buf(k));
    return (uint16_t)(at + EGA_TILE_BYTES);
}

#if GAME_LIFT
// @lift 6372 near plain=ega_tile_mask_store
/* 5E0F: di = where, moves on 32 (with masking) */
void ega_store_tile_mask(void)
{
    di = ega_tile_mask_store(di);
    if (!ega_masking()) { set_cf(0); set_zf(0); return; }
    ax = ega_back_seg; es = ax;
    flags_sub16((uint16_t)(di + EGA_TILES), EGA_TILES);
}
#endif /* GAME_LIFT */

/* ---- tiles ---- */

/* tile at seg:at, seg = A000 (write mode 1 set: latched copies from the tile in video memory),
   and with masking on its mask into the background copy. (The time: the original's
   instructions, 10 or 8 a row and 16 or 12) */
static void ega_tile_draw(uint8_t tile, uint16_t seg, uint16_t at)
{
    uint16_t src = ega_tile_src(tile);
    int masking = ega_masking();
    uint16_t at0 = at;
    spend(masking ? 16 + 16 * 10 : 12 + 16 * 8);
    for (int row = 0; row < 16; row++, src += 2, at += EGA_ROW) {
        if (masking) SET16(ega_back_seg, at, M16(ega_back_seg, src));
        for (int i = 0; i < 2; i++) SET8(seg, (uint16_t)(at + i), M8(seg, (uint16_t)(src + i)));
    }
    if (VTAP_ON) ega_tap_tile(tile, at0, masking);
}

#if GAME_LIFT
/* what ega_tile_draw leaves, for tile at seg:at: al the last byte (read again: the latches
   come out the same), ah the last mask's high byte (without masking what the shift left),
   si past the tile, di 16 rows down, dx = cx */
static void ega_tile_regs(uint8_t tile, uint16_t seg, uint16_t at)
{
    uint16_t src = ega_tile_src(tile);
    al = M8(seg, (uint16_t)(src + EGA_TILE_BYTES - 1));
    ah = ega_masking() ? M8(ega_back_seg, (uint16_t)(src + EGA_TILE_BYTES - 1)) : (uint8_t)(tile >> 3);
    si = (uint16_t)(src + EGA_TILE_BYTES);
    di = (uint16_t)(at + EGA_TILE_ROWS);
    dx = cx;
    flags_add16((uint16_t)(at + 15 * EGA_ROW + 2), EGA_ROW - 2);
}

// @lift 6393 near timed plain=ega_tile_draw
/* 5E13: tile ah at es:di (es = A000, write mode 1). cx kept */
void ega_draw_tile(void)
{
    uint8_t tile = ah;
    uint16_t at = di;
    ega_tile_draw(tile, es, at);
    ega_tile_regs(tile, es, at);
}
#endif /* GAME_LIFT */

/* the next page's offset of map column col, row row */
static uint16_t ega_map_at(uint16_t col, uint16_t row)
{
    const Mm3View *n = &scr()->next;
    return (uint16_t)((col - n->col) * 2 + row_offset((uint16_t)((row - n->row) << 5)) + n->page);
}

/* map tile tile at map column col, row row on the next page (when a shot breaks a block) */
static void ega_map_tile_draw(uint8_t tile, uint16_t col, uint16_t row)
{
    vid_reg(EGA_GC, GC_MODE, 1);
    ega_tile_draw(tile, VSEG_EGA, ega_map_at(col, row));
    vid_reg(EGA_GC, GC_MODE, 0);
}

#if GAME_LIFT
// @lift 63DE near plain=ega_map_tile_draw
/* 5E11: ah = the tile, di = map column, bx = row; es kept. Not reached by the tests. */
void ega_draw_map_tile(void)
{
    uint8_t tile = ah;
    uint16_t col = di, row = bx, at = ega_map_at(col, row);
    ega_map_tile_draw(tile, col, row);
    bx = (uint16_t)((row - scr()->next.row) << 5);
    ch = tile;
    ega_tile_regs(tile, VSEG_EGA, at);
    ax = GC_MODE; dx = EGA_GC;
}
#endif /* GAME_LIFT */

/* ---- scrolling ---- */

/* scroll the next view by right pixels across and down (less than a tile). When a tile
   boundary is crossed, copy the draw page to the next one a tile over (and the background
   copy with it) and draw the new row or column of tiles there. (The time: the original's
   instructions, counted on each path; the copies are rep movsb) */
static void ega_scroll_by(int16_t right, int16_t down)
{
    Mm3Screen *s = scr();
    s->edges = 0;
    s->copy_from = s->cur.page;
    s->copy_to = s->next.page;
    s->copy_count = EGA_PAGE_SIZE;
    video_scroll_track(right, down, 2, EGA_TILE_ROWS, 1);
    spend(67 + s->copy_count);
    vid_reg(EGA_GC, GC_MODE, 1);
    vid_copy(VSEG_EGA, s->copy_from, VSEG_EGA, s->copy_to, s->copy_count);
    if (VTAP_ON)
        vtap_copy(s->cur.page, s->next.page, (s->edges & SCROLL_RIGHT) ? 1 : (s->edges & SCROLL_LEFT) ? -1 : 0,
                  (s->edges & SCROLL_DOWN) ? 1 : (s->edges & SCROLL_UP) ? -1 : 0, ega_masking());
    if (ega_masking()) {
        spend(1 + s->copy_count);
        vid_copy(ega_back_seg, s->copy_from, ega_back_seg, s->copy_to, s->copy_count);
    }
    uint16_t map = s->next.map_at, at = s->next.page;
    if (s->edges & (SCROLL_DOWN | SCROLL_UP)) {     /* a row: the bottom or the top */
        spend(3 + VIEW_COLS * 5);
        if (!(s->edges & SCROLL_UP)) { map += map_bottom_ofs; at += (EGA_VIEW_ROWS - 1) * EGA_TILE_ROWS; spend(2); }
        for (int c = 0; c < VIEW_COLS; c++) ega_tile_draw(map_byte(map + c), VSEG_EGA, (uint16_t)(at + 2 * c));
    }
    map = s->next.map_at; at = s->next.page;
    if (s->edges & (SCROLL_RIGHT | SCROLL_LEFT)) {  /* a column: the right or the left */
        spend(3 + EGA_VIEW_ROWS * 4);
        if (!(s->edges & SCROLL_LEFT)) { map += VIEW_COLS - 1; at += 2 * (VIEW_COLS - 1); spend(2); }
        for (int r = 0; r < EGA_VIEW_ROWS; r++, map += s->width)
            ega_tile_draw(map_byte(map), VSEG_EGA, (uint16_t)(at + r * EGA_TILE_ROWS));
    }
    vid_reg(EGA_GC, GC_MODE, 0);
}

#if GAME_LIFT
void video_scroll_regs(int rows)
{
    const Mm3Screen *s = mm3_screen();
    bx = s->next.map_at;
    if (s->edges & (SCROLL_RIGHT | SCROLL_LEFT)) {
        if (!(s->edges & SCROLL_LEFT)) bx += VIEW_COLS - 1;
        bx += (uint16_t)((rows - 1) * s->width);
        flags_add16(bx, s->width);
        bx += s->width;
    } else {
        set_cf(0); set_zf(1);
    }
}

// @lift 6417 near timed plain=ega_scroll_by
/* 5E15: bx = pixels across, cx = down. ds, es, si, di kept; cx = 0 if it drew or copied the
   background, else the bytes copied */
void ega_scroll(void)
{
    ega_scroll_by((int16_t)bx, (int16_t)cx);
    const Mm3Screen *s = scr();
    cx = (s->edges & 0x0F) || ega_masking() ? 0 : s->copy_count;
    video_scroll_regs(EGA_VIEW_ROWS);
    ax = GC_MODE; dx = EGA_GC;
}
#endif /* GAME_LIFT */

/* ---- energy bars ---- */

/* a latched write at at: the bit mask set before says which pixels change (the colour comes
   from set/reset) */
static void ega_latched(uint16_t at) { (void)M8(VSEG_EGA, at); SET8(VSEG_EGA, at, GC_BIT_MASK); }

/* an energy bar from at up: its two bytes' pixels (left, right), 32 units, each a pair of rows
   (in colour while units last, else black) and a black row */
static void ega_bar_put(uint16_t at, uint8_t left, uint8_t right, uint8_t units, uint8_t colour)
{
    vid_reg(EGA_GC, GC_ENABLE_SR, 0x0F);
    vid_reg(EGA_GC, GC_SET_RESET, 0);
    vid_reg(EGA_GC, GC_BIT_MASK, left);  ega_latched(at);
    vid_reg(EGA_GC, GC_BIT_MASK, right); ega_latched((uint16_t)(at + 1));
    at -= EGA_ROW;
    for (int k = 0; k < 32; k++, at -= 2 * EGA_ROW) {
        units--;
        vid_reg(EGA_GC, GC_SET_RESET, (units & 0x80) ? 0 : colour);
        vid_reg(EGA_GC, GC_BIT_MASK, left);  ega_latched(at);
        vid_reg(EGA_GC, GC_BIT_MASK, right); ega_latched((uint16_t)(at + 1));
        vid_reg(EGA_GC, GC_SET_RESET, 0);
        vid_reg(EGA_GC, GC_BIT_MASK, right); ega_latched((uint16_t)(at + 1 - EGA_ROW));
        vid_reg(EGA_GC, GC_BIT_MASK, left);  ega_latched((uint16_t)(at - EGA_ROW));
    }
    vid_reg(EGA_GC, GC_ENABLE_SR, 0);
}
#if GAME_LIFT
/* the borrow of the bar's last move up, from at */
static int ega_bar_borrow(uint16_t at)
{
    return (uint16_t)(at - EGA_ROW - 31 * 2 * EGA_ROW - EGA_ROW) < EGA_ROW;
}
#endif /* GAME_LIFT */

/* where a bar at column col starts on the draw page */
static uint16_t ega_bar_at(uint16_t col)
{
    const Mm3View *c = &scr()->cur;
    return (uint16_t)(col + c->page + row_offset(c->fine_y * 2) + ((c->fine_x & 8) ? 1 : 0));
}

/* an energy bar on the draw page at column col (bytes; at a half byte with the fine scroll at
   4), units of 32 in colour */
static void ega_bar_draw(uint16_t col, uint8_t units, uint8_t colour)
{
    int half = scr()->cur.fine_x & 4;
    if (VTAP_ON) {
        VtEvent e = { 0 };
        uint16_t rel = (uint16_t)(ega_bar_at(col) - scr()->cur.page);
        e.op = VT_BAR; e.page = scr()->cur.page; e.x = rel % EGA_ROW * 8 + (half ? 4 : 0); e.y = rel / EGA_ROW;
        e.units = units; e.colour = colour;
        vtap(&e);
    }
    ega_bar_put(ega_bar_at(col), half ? 0x0F : 0xFF, half ? 0xF0 : 0x00, units, colour);
}

#if GAME_LIFT
// @lift 6568 near plain=ega_bar_draw
/* 5E17: di = column, ch = units, cl = colour. es, si, di kept; bx = the two bytes' pixels */
void ega_draw_bar(void)
{
    uint16_t at = ega_bar_at(di);
    bx = (scr()->cur.fine_x & 4) ? 0xF00F : 0x00FF;
    ega_bar_draw(di, ch, cl);
    ch -= 32;
    ax = GC_ENABLE_SR; dx = EGA_GC;
    set_cf(ega_bar_borrow(at)); set_zf(1);      /* zf from the last dec si */
}
#endif /* GAME_LIFT */

/* ---- sprites ---- */

static int ega_sprite_masked(void) { return !(scr()->vflags & (VF_NO_MASKING | VF_OPAQUE)); }

/* blit the sprite set up in spr from seg:src (columns of a mask and 4 planes) to at on the
   draw page; with masking on only where the background copy lets it. (The time: the original's
   instructions, 27 or 24 a byte, 4 a row and 27 or 22) */
static void ega_sprite_blit(uint16_t seg, uint16_t src, uint16_t at)
{
    Mm3Screen *s = scr();
    Mm3SpriteDraw *d = &s->spr;
    at += s->cur.page;
    d->src_skip = (uint16_t)(5 * ((d->stride & 0xFF00) | (uint8_t)(d->stride - d->cols)));
    d->dst_skip = (uint8_t)(EGA_ROW - d->cols);
    int masked = ega_sprite_masked();
    int cols = d->cols ? d->cols : 256;
    uint8_t rows = d->rows;
    spend((masked ? 27 : 22) + (rows ? rows : 256) * (4 + (masked ? 27 : 24) * cols));
    do {
        for (int c = 0; c < cols; c++, at++) {
            uint8_t m = M8(seg, src++);
            if (masked) m &= M8(ega_back_seg, at);
            vid_reg(EGA_GC, GC_BIT_MASK, m);    /* where the sprite shows */
            (void)M8(VSEG_EGA, at);             /* the latches keep the rest */
            for (int pl = 0; pl < 4; pl++) {
                vid_reg(EGA_SEQ, SEQ_MAP_MASK, (uint8_t)(1 << pl));
                SET8(VSEG_EGA, at, M8(seg, src++));
            }
        }
        src += d->src_skip;
        at += d->dst_skip;
    } while (--rows);
    vid_reg(EGA_GC, GC_BIT_MASK, 0xFF);
    vid_reg(EGA_SEQ, SEQ_MAP_MASK, 0x0F);
}

#if GAME_LIFT
/* what the blit leaves, from where it started (at: with the page) */
static void ega_blit_regs(uint16_t src, uint16_t at, int masked)
{
    const Mm3SpriteDraw *d = &scr()->spr;
    uint16_t rows = d->rows ? d->rows : 0x100, cols = d->cols ? d->cols : 0x100;
    si = (uint16_t)(src + rows * (cols * 5 + d->src_skip));
    di = (uint16_t)(at + rows * (cols + d->dst_skip));
    flags_add16((uint16_t)(di - d->dst_skip), d->dst_skip);
    if (masked) { bx = ega_back_seg; es = VSEG_EGA; }
    else bx = d->dst_skip;
    cx = 0;
    ax = 0x0F00 | SEQ_MAP_MASK; dx = EGA_SEQ;
}

// @lift 65FC near timed plain=ega_sprite_blit
/* ds:si = the rows, di = where on the draw page (without the page), es = A000. Only the
   sprite draw calls it, as C. */
void ega_blit_sprite(void)
{
    uint16_t src = si, at = (uint16_t)(di + scr()->cur.page);
    int masked = ega_sprite_masked();
    ega_sprite_blit(ds, src, di);
    ega_blit_regs(src, at, masked);
}
#endif /* GAME_LIFT */

/* draw a sprite list entry on the draw page: the copy shifted 4 pixels when it starts half a
   byte in, cut at the left and right edges, its image mirrored in place when it faces the
   other way. (The time: the original's instructions on each path) */
static VideoSprite ega_sprite_draw(const Mm3Sprite *q)
{
    Mm3Screen *s = scr();
    Mm3SpriteDraw *d = &s->spr;
    VideoSprite r = { 0 };
    spend(25 + 6 + 7 + 5);
    s->vflags |= q->vflags;
    d->mirror = q->facing;
    d->cols = q->cols;
    d->rows = q->rows;
    d->stride = q->stride;
    d->height = q->height;
    d->shift = q->shift;
    uint16_t seg = q->data_seg, src = q->data, skip = q->skip;
    if (q->x & 4) {                             /* half a byte in: the shifted copy */
        spend(4);
        d->stride++;
        d->cols++;
        src += d->shift + 1;
    }
    d->mirror ^= M8(seg, (uint16_t)(src - 1));  /* the way the image faces now */
    uint16_t data = src, at = row_offset(q->line);
    if (skip) {
        spend(4 + 3 * skip);
        src += (uint16_t)(skip * d->stride * 5);
    }
    int16_t col = (int16_t)(q->x - (s->cur.x & 0xFFF0)) >> 3;
    if (col < 0) {                              /* off the left edge */
        uint16_t cut = (uint16_t)-col;
        uint8_t w = d->cols;
        d->cols = (uint8_t)(w - cut);
        spend(3);
        if (!((int8_t)w > (int8_t)cut)) {       /* all of it */
            spend(1);
            r.cut = cut; r.at = at; r.src = src;
            goto done;
        }
        spend(5);
        src += cut * 5;
        col = 0;
    }
    at += (uint16_t)col;
    spend(6 + 2 + 3);
    r.over = (uint16_t)(d->cols + col - EGA_ROW);
    if ((int16_t)r.over > 0) {                  /* off the right edge */
        d->cols -= (uint8_t)r.over;
        spend(1);
    }
    if (d->mirror & SPR_MIRROR) {
        r.mirrored = 1;
        video_mirror(seg, data, d->stride, d->height, 5, 13 + 2, 2 + 4, 2 + 5, 11);
    }
    r.drawn = 1;
    r.masked = (uint8_t)ega_sprite_masked();
    r.src = src;
    r.at = (uint16_t)(at + s->cur.page);
    ega_sprite_blit(seg, src, at);
    if (VTAP_ON) {
        VtEvent e = { 0 };
        e.op = VT_SPRITE; e.page = s->cur.page; e.key = (uint32_t)seg << 16 | q->data;
        e.x = (int16_t)(q->x - (s->cur.x & 0xFFF0)) & ~3; e.y = q->line / 2; e.skip = q->skip; e.rows = d->rows;
        e.mx = q->x; e.sx = s->cur.x & 0xFFF0;
        e.flags = ((q->facing & SPR_MIRROR) ? VT_F_MIRROR : 0) | (r.masked ? VT_F_MASK : 0);
        vtap(&e);
    }
done:
    s->vflags &= ~VF_OPAQUE;
    return r;
}

#if GAME_LIFT
/* what drawing a sprite leaves (es0: es at the start), but for bx, si and ds, which it keeps */
static void ega_sprite_regs(const VideoSprite *r, uint16_t es0)
{
    if (r->drawn) {
        es = VSEG_EGA;
        ega_blit_regs(r->src, r->at, r->masked);
    } else {
        es = es0;
        cx = r->cut; di = r->at; dx = 0;
        ax = scr()->cur.x & 0xFFF0;
    }
}

// @lift 66C3 near timed plain=ega_sprite_draw
/* 5E19: bx = the entry. ds, si, bx kept; zf if no flags are left */
void ega_draw_sprite(void)
{
    uint16_t sds = ds, ssi = si, sbx = bx;
    VideoSprite r = ega_sprite_draw(sprite_at(bx));
    ega_sprite_regs(&r, sds);
    bx = sbx; si = ssi;
    flags_logic(scr()->vflags);
}
#endif /* GAME_LIFT */

/* ---- the screen ---- */

/* wait for n vertical retraces (the start, then the end); the last status read */
static uint8_t ega_retraces_wait(uint16_t n)
{
    uint16_t status = vid_status_port();
    uint8_t v;
    spend(6);
    do {
        do { v = inb(status); spend(3); } while (!(v & STATUS_VRETRACE));
        do { v = inb(status); spend(3); } while (v & STATUS_VRETRACE);
        spend(1);
    } while (--n);
    return v;
}

#if GAME_LIFT
// @lift 67DE near plain=ega_retraces_wait
/* 5E1B: cx = how many; cx = 0, al = the last status */
void ega_wait_retraces(void)
{
    al = ega_retraces_wait(cx);
    cx = 0;
    set_cf(0); set_zf(1);
}
#endif /* GAME_LIFT */

/* the page after the next one (the pages move on by a page, back to 0 after the last) */
static uint16_t ega_other_page(void)
{
    uint16_t p = (uint16_t)(scr()->next.page + EGA_PAGE_SIZE);
    return p > EGA_PAGE_LAST ? 0 : p;
}

/* where the display starts for the draw page */
static uint16_t ega_show_start(void)
{
    const Mm3View *c = &scr()->cur;
    return (uint16_t)(c->page + ((c->fine_x & 8) ? 1 : 0) + row_offset(c->fine_y * 2));
}

/* show the draw page with the fine scroll: the start address during the display, the pixel
   panning in the retrace. Returns the page after the next one. */
static uint16_t ega_page_show(void)
{
    uint16_t start = ega_show_start(), status = vid_status_port();
    uint16_t crtc = (uint16_t)((status & 0xFF00) | (uint8_t)(status - CRTC_STATUS));
    uint8_t v;
    spend(10);
    do { v = inb(status); spend(3); } while (v & STATUS_DISPLAY);
    set_if(0);
    vid_reg(crtc, CRTC_START_HI, (uint8_t)(start >> 8));
    vid_reg(crtc, CRTC_START_LO, (uint8_t)start);
    if (VTAP_ON) {
        const Mm3View *c = &scr()->cur;
        VtEvent e = { 0 };
        e.op = VT_SHOW; e.page = c->page;
        e.x = ((start - c->page) % EGA_ROW) * 8; e.y = (start - c->page) / EGA_ROW;
        e.mx = c->x; e.my = c->y; e.sx = c->x & 0xFFF0; e.sy = c->y & 0xFFF0;
        vtap(&e);
    }
    set_if(1);
    do { v = inb(status); spend(3); } while (!(v & STATUS_VRETRACE));
    set_if(0);
    outb(EGA_ATTR, ATTR_PANNING);
    outb(EGA_ATTR, (uint8_t)(scr()->cur.fine_x & 4));
    if (VTAP_ON) { VtEvent e = { 0 }; e.op = VT_PAN; e.x = scr()->cur.fine_x & 4; vtap(&e); }
    set_if(1);
    return ega_other_page();
}

#if GAME_LIFT
// @lift 67FC near plain=ega_page_show
/* 5E1D: bx = the page after the next one */
void ega_show_page(void)
{
    const Mm3View *c = &scr()->cur;
    uint16_t start = ega_show_start();
    bx = ega_page_show();
    es = BIOS_SEG;
    cx = (uint16_t)((c->fine_x & 0xFF00) | (c->fine_x & 4));
    si = (uint16_t)(c->fine_y * 2);
    ax = (uint16_t)((start & 0xFF) << 8 | cl);
    dx = EGA_ATTR;
    flags_sub16((uint16_t)(scr()->next.page + EGA_PAGE_SIZE), EGA_PAGE_LAST);
}
#endif /* GAME_LIFT */

/* the animated tiles of the view on the draw page (unless Animation is off). (The time: the
   original's instructions, 7 a tile, 8 a row and 19) */
static void ega_tiles_animate(void)
{
    if (scr()->vflags & VF_NO_ANIMATION) { spend(3); return; }
    spend(19 + EGA_VIEW_ROWS * (8 + VIEW_COLS * 7));
    vid_reg(EGA_GC, GC_MODE, 1);
    video_anim_view(VSEG_EGA, scr()->cur.page, EGA_VIEW_ROWS, 2, EGA_TILE_ROWS, 1);
    vid_reg(EGA_GC, GC_MODE, 0);
}

#if GAME_LIFT
// @lift 685D near timed plain=ega_tiles_animate
/* 5E1F: ds kept; bx = the last tile of the view */
void ega_animate_tiles(void)
{
    uint16_t sds = ds;
    const Mm3Screen *s = scr();
    ega_tiles_animate();
    if (s->vflags & VF_NO_ANIMATION) { set_cf(0); set_zf(0); return; }
    uint16_t last = (uint16_t)(s->cur.map_at + (EGA_VIEW_ROWS - 1) * s->width);
    es = VSEG_EGA;
    di = (uint16_t)(s->cur.page + EGA_VIEW_ROWS * EGA_TILE_ROWS);
    si = (uint16_t)(last + s->width);
    bx = map_byte(last + VIEW_COLS - 1);
    cx = 0; ax = GC_MODE; dx = EGA_GC;
    flags_add16(last, s->width);
    ds = sds;
}
#endif /* GAME_LIFT */

/* where row line / 2, tile column col is on the page after the next one (the one on the screen) */
static uint16_t ega_shown_at(uint16_t line, uint16_t col)
{
    return (uint16_t)(ega_other_page() + row_offset(line) + col * 2);
}

/* tile straight onto the screen's page: pixel row line / 2, tile column col */
static void ega_tile_put_shown(uint8_t tile, uint16_t line, uint16_t col)
{
    uint16_t at = ega_shown_at(line, col), src = ega_tile_src(tile);
    if (VTAP_ON) ega_tap_foreign(at);
    vid_reg(EGA_GC, GC_MODE, 1);
    for (int row = 0; row < 16; row++, src += 2, at += EGA_ROW)
        for (int i = 0; i < 2; i++) SET8(VSEG_EGA, (uint16_t)(at + i), M8(VSEG_EGA, (uint16_t)(src + i)));
    vid_reg(EGA_GC, GC_MODE, 0);
}

#if GAME_LIFT
// @lift 68B3 near plain=ega_tile_put_shown
/* 5E23: ah = the tile, bx = row (row_offset index), cx = column. cx, si kept */
void ega_draw_tile_shown(void)
{
    uint16_t at = ega_shown_at(bx, cx);
    ega_tile_put_shown(ah, bx, cx);
    es = VSEG_EGA;
    di = (uint16_t)(at + EGA_TILE_ROWS);
    ax = GC_MODE; dx = EGA_GC;
    flags_add16((uint16_t)(at + 15 * EGA_ROW + 2), EGA_ROW - 2);
}
#endif /* GAME_LIFT */

/* an energy bar straight on the screen's page: row line / 2, column col (the right half of the
   byte pair), units of 32 in colour */
static void ega_bar_put_shown(uint16_t line, uint16_t col, uint8_t units, uint8_t colour)
{
    if (VTAP_ON) ega_tap_foreign(ega_shown_at(line, col));
    ega_bar_put((uint16_t)(ega_shown_at(line, col) + 1), 0x0F, 0xF0, units, colour);
}

#if GAME_LIFT
// @lift 6904 near plain=ega_bar_put_shown
/* 5E25: bx = row, cx = column, dh = units, dl = colour. es, bx, cx, si kept */
void ega_draw_bar_shown(void)
{
    uint16_t at = (uint16_t)(ega_shown_at(bx, cx) + 1);
    ega_bar_put_shown(bx, cx, dh, dl);
    di = (uint16_t)(at - EGA_ROW - 32 * 2 * EGA_ROW);
    ax = GC_ENABLE_SR; dx = EGA_GC;
    set_cf(ega_bar_borrow(at)); set_zf(di == 0);
}
#endif /* GAME_LIFT */

/* draw the sprite of a frame at (x, y) plus its offsets on the screen's page, opaque */
static VideoSprite ega_picture_show(uint16_t frame, uint16_t x, uint16_t y)
{
    Mm3Screen *s = scr();
    Mm3Sprite *e = video_shown_entry(frame, x, y);
    uint16_t sx = s->cur.x, spage = s->cur.page;
    s->cur.page = ega_other_page();
    s->cur.x = 0;
    VideoSprite r = ega_sprite_draw(e);
    s->cur.page = spage;
    s->cur.x = sx;
    return r;
}

#if GAME_LIFT
// @lift 6992 near plain=ega_picture_show
/* 5E27: di = a frame, cx, dx = the position. ds, es, bx, si kept */
void ega_draw_picture_shown(void)
{
    uint16_t sds = ds, ses = es, sbx = bx, ssi = si;
    VideoSprite r = ega_picture_show(di, cx, dx);
    ega_sprite_regs(&r, ses);
    if (!r.drawn) ax = 0;                       /* the camera at 0 while it drew */
    ds = sds; es = ses; bx = sbx; si = ssi;
    flags_logic(scr()->vflags);
}
#endif /* GAME_LIFT */

/* fill the draw page with colour 9 */
static void ega_page_clear(void)
{
    uint16_t at = scr()->cur.page;
    if (VTAP_ON) ega_tap_foreign(at);
    vid_reg(EGA_GC, GC_ENABLE_SR, 0x0F);
    vid_reg(EGA_GC, GC_SET_RESET, 9);
    for (int k = 0; k < EGA_CLEAR_BYTES; k++) SET8(VSEG_EGA, at++, 0);
    vid_reg(EGA_GC, GC_ENABLE_SR, 0);
}

#if GAME_LIFT
// @lift 6A19 near plain=ega_page_clear
/* 5E21 */
void ega_clear_page(void)
{
    cld();
    ega_page_clear();
    es = VSEG_EGA;
    di = (uint16_t)(scr()->cur.page + EGA_CLEAR_BYTES);
    cx = 0; ax = GC_ENABLE_SR; dx = EGA_GC;
}
#endif /* GAME_LIFT */

/* all the tiles of the view on the draw page */
static void ega_screen_draw(void)
{
    const Mm3Screen *s = scr();
    uint16_t at = s->cur.page, map = s->cur.map_at;
    vid_reg(EGA_GC, GC_MODE, 1);
    for (int r = 0; r < EGA_VIEW_ROWS; r++, at += EGA_TILE_ROWS, map += s->width)
        for (int c = 0; c < VIEW_COLS; c++) ega_tile_draw(map_byte(map + c), VSEG_EGA, (uint16_t)(at + 2 * c));
    vid_reg(EGA_GC, GC_MODE, 0);
}

#if GAME_LIFT
// @lift 6A3B near plain=ega_screen_draw
/* 5E29: ds kept */
void ega_draw_screen(void)
{
    const Mm3Screen *s = scr();
    ega_screen_draw();
    uint16_t last = (uint16_t)(s->cur.map_at + (EGA_VIEW_ROWS - 1) * s->width);
    es = VSEG_EGA;
    di = (uint16_t)(s->cur.page + EGA_VIEW_ROWS * EGA_TILE_ROWS);
    bx = (uint16_t)(last + s->width);
    si = (uint16_t)(ega_tile_src(map_byte(last + VIEW_COLS - 1)) + EGA_TILE_BYTES);
    cx = 0; ax = GC_MODE; dx = EGA_GC;
    flags_add16(last, s->width);
}
#endif /* GAME_LIFT */

/* nothing to do on EGA */
static void ega_spare_entry(void)
{
}

#if GAME_LIFT
// @lift 6A83 near plain=ega_spare_entry
/* 5E2B. Not reached by the tests: the game never calls 5E2B. */
void ega_nothing(void)
{
    ega_spare_entry();
}
#endif /* GAME_LIFT */

/* the blocks the EGA driver frees, in order (not 591A, which ega_init also takes) */
static const uint16_t ega_freed[] = { BLOCK_590A, BLOCK_590E, BLOCK_5912, BLOCK_5916, BLOCK_591E, BUF_592A, BLOCK_590C };

/* give the driver's memory back to DOS; 0 if it refused */
static int ega_memory_free(void)
{
    for (unsigned i = 0; i < sizeof ega_freed / sizeof ega_freed[0]; i++)
        if (video_dos_free(V16(ega_freed[i]))) return 0;
    return 1;
}

#if GAME_LIFT
// @lift 6A84 near plain=ega_memory_free
/* 5E2D: if DOS refuses, the game ends with an error */
void ega_free_memory(void)
{
    if (!ega_memory_free()) {
        exit_error = 1;
        jmp_far(game_dseg, EXIT_WITH_ERROR);
    }
}
#endif /* GAME_LIFT */

static const uint16_t ega_entries[DRV_ENTRIES] = {
    0x61D5, 0x6236, 0x62D6, 0x6372, 0x63DE, 0x6393, 0x6417, 0x6568, 0x66C3,
    0x67DE, 0x67FC, 0x685D, 0x6A19, 0x68B3, 0x6904, 0x6992, 0x6A3B, 0x6A83, 0x6A84,
};

/* the blocks: where the segment goes, paragraphs, where the size in bytes goes (or 0) */
static const struct { uint16_t at, paras, size_at, size; } ega_blocks[] = {
    { BLOCK_590A, 0xC00, 0, 0 }, { BLOCK_590E, 0xFD0, BLOCK_590E + 2, 0xFD00 },
    { BLOCK_5912, 0xA80, BLOCK_5912 + 2, 0xA800 }, { BLOCK_5916, 0xA70, BLOCK_5916 + 2, 0xA700 },
    { BLOCK_591A, 0xB00, BLOCK_591A + 2, 0xB000 }, { BLOCK_591E, 0xF00, BLOCK_591E + 2, 0xF000 },
    { BUF_592A, 0x8E4, 0, 0 }, { BLOCK_590C, 0x4E8, 0, 0 },
};
#define EGA_BLOCKS      (int)(sizeof ega_blocks / sizeof ega_blocks[0])

/* mode 0Dh, the palette, 336-pixel rows, the row and bit-reverse tables, the pages, the driver
   table, and the memory blocks. Too little memory: frees what it got (exit_error 1 if DOS
   refuses that, else 0) and returns 0. */
static int ega_mode_init(void)
{
    Mm3Screen *s = scr();
    sh_bios_mode(0x0D);
    sh_bios_palette(game_dseg, EGA_PALETTE);

    set_if(0);
    SET8(BIOS_SEG, BIOS_COLUMNS, EGA_ROW);
    SET16(BIOS_SEG, BIOS_PAGE_SIZE, (uint16_t)(M8(BIOS_SEG, BIOS_ROWS) * EGA_ROW));
    vid_reg(M16(BIOS_SEG, BIOS_CRTC), CRTC_OFFSET, EGA_ROW / 2);
    set_if(1);

    for (int r = 0; r < 0xE0; r++) row_offset(r * 2) = (uint16_t)(r * EGA_ROW);
    for (int i = 0; i < 256; i++) {
        uint8_t rev = 0;
        for (int b = 0; b < 8; b++) rev |= (uint8_t)((i >> b & 1) << (7 - b));
        bit_reverse(i) = rev;
    }
    s->cur.page = EGA_PAGE_SIZE;
    s->next.page = EGA_PAGE_LAST;
    video_install(ega_entries);
    if (VTAP_ON) ega_tap_mode();

    int got;
    for (got = 0; got < EGA_BLOCKS; got++) {
        uint16_t seg;
        if (!video_dos_alloc(ega_blocks[got].paras, &seg)) break;
        V16(ega_blocks[got].at) = seg;
        if (ega_blocks[got].size_at) V16(ega_blocks[got].size_at) = ega_blocks[got].size;
    }
    if (got == EGA_BLOCKS) return 1;
    /* not reached by the tests: free what was taken, newest first (591A too, though
       ega_free_memory does not) */
    exit_error = 0;
    while (got-- > 0)
        if (video_dos_free(V16(ega_blocks[got].at))) { exit_error = 1; break; }
    return 0;
}

#if GAME_LIFT
// @lift 6AD3 near plain=ega_mode_init
/* set up the EGA. If DOS has too little memory, the game ends with an error. */
void ega_init(void)
{
    if (!ega_mode_init()) {
        jmp_far(game_dseg, EXIT_WITH_ERROR);
        return;
    }
    es = BIOS_SEG;
    dx = M16(BIOS_SEG, BIOS_CRTC);
    cx = 0;
}
#endif /* GAME_LIFT */

const Mm3VideoDriver mm3_video_ega = {
    "EGA", ega_entries, ega_mode_init, ega_memory_free, ega_row_put, ega_sprites_convert,
    ega_tile_store, ega_tile_mask_store, ega_map_tile_draw, ega_tile_draw, ega_scroll_by,
    ega_bar_draw, ega_sprite_draw, ega_retraces_wait, ega_page_show, ega_tiles_animate,
    ega_page_clear, ega_tile_put_shown, ega_bar_put_shown, ega_picture_show, ega_screen_draw,
    ega_spare_entry,
};
