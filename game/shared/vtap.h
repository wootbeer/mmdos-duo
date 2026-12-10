/* vtap.h - the scene tap: what the video drivers of both games draw, by its meaning, for the
 * engine's Enhanced renderer (engine/scene.c, docs/ENGINE.md "Phase 2").
 *
 * Each driver's plain functions (game/mm1/vdrv_*.c, game/mm3/video_*.c) and the shared sprite
 * queue report what they do through one hook, vtap_hook: tiles and masks as they are loaded,
 * sprite images decoded to indexed pixels as they are loaded (before the driver converts them in
 * place), tiles drawn into a page, a page copied into another a tile over, sprites and energy bars
 * drawn, a page shown with its fine scroll, the palette, and anything drawn that the scene cannot
 * describe (pictures, screens drawn straight on the screen). The hook only reads: it is NULL in
 * the rig, so the game, its time and the verifier are untouched, and the engine sets it.
 *
 * Pages are named by an id (EGA: the page's offset in A000; CGA, Tandy: its buffer's segment)
 * and places in them by their byte offset from the page's start; the geometry (VT_MODE) says how
 * bytes map to pixels and tiles. Not read by tools/c_calls.py: nothing here is a converted routine.
 */
#ifndef SHARED_VTAP_H
#define SHARED_VTAP_H
#include <stdint.h>
#include "../resume.h"

enum {
    VT_MODE,            /* a driver's init: geometry (cols, rows, lines, bpp, row_bytes ...), card */
    VT_PALETTE,         /* pix: 16 colours (EGA: attribute values 0-3Fh) */
    VT_TILE_PIX,        /* tile: 256 pixels (pix), one byte each, colour 0-15 */
    VT_TILE_MASK,       /* tile: its mask, pix = 16 rows of 16 bits (2 bytes a row, high bit left); 1: sprites show */
    VT_SPRITE_PIX,      /* key: w x h pixels (pix), colour 0-15 or VT_CLEAR, facing as loaded */
    VT_TILE,            /* page, at: tile drawn; flags VT_F_MASK: its mask too */
    VT_COPY,            /* from -> page, a tile over: dcol, drow (+1: the content moves left / up); VT_F_MASK: masks too */
    VT_SPRITE,          /* page: sprite key at page pixels x, y (rows from skip, rows), flags; mx, sx: map pixels */
    VT_BAR,             /* page: an energy bar, its bottom left at page pixels x, y: units filled of 32, colour */
    VT_FOREIGN,         /* page (or all pages: VT_ALL): drawn with what the scene cannot describe */
    VT_SHOW,            /* page shown (the display start): its pixels from x, y on; mx, my the camera; rows: the
                           lines shown so far (-1 all of them; CGA copies to the screen line by line: VT_ROWS) */
    VT_ROWS,            /* rows: the lines of the page shown last that are on the screen now */
    VT_PAN,             /* the pixel panning (x) set: the screen starts x pixels further into the page */
    VT_CULLED,          /* the sprite queue left a sprite out (off the view): key, mx, my its top left (map pixels) */
    VT_MAP,             /* page: the whole view drawn from the map (a redraw), as VT_TILEs follow */
    VT_SOURCE,          /* the next VT_SPRITE's source: key the object queued it (0: not known), mx, my its
                           position on the map (for the Enhanced picture's interpolation) */
    VT_HOLD,            /* flags 1: a screen drawn over a stage that waits (the weapon menu, pause, a
                           question): the stage under it stays as it is; 0: it is gone */
};
#define VT_CLEAR    0xFF            /* a sprite pixel that shows the background */
#define VT_ALL      0xFFFF          /* VT_FOREIGN: every page */
#define VT_SCREEN   0xFFFE          /* VT_FOREIGN: drawn straight on the screen */
#define VT_F_MASK   0x01            /* VT_TILE, VT_COPY: the page's masks too; VT_SPRITE: drawn behind the tiles' masks */
#define VT_F_MIRROR 0x02            /* VT_SPRITE, VT_CULLED: shown mirrored (facing left) */
#define VT_F_LINES  0x04            /* VT_SHOW: copied to the screen line by line (VT_ROWS), not shown in place */
enum { VT_CARD_EGA, VT_CARD_CGA, VT_CARD_TANDY };

typedef struct VtEvent {
    int op;
    uint16_t page, from;            /* page ids */
    uint32_t at;                    /* byte offset in the page */
    int tile;
    int x, y, skip, rows;           /* pixels in the page; VT_SPRITE: rows of the image from skip */
    int w, h;                       /* VT_SPRITE_PIX */
    int dcol, drow;                 /* VT_COPY */
    int mx, my, sx, sy;             /* map pixels: the sprite's x (VT_SPRITE), the camera and the page's top left (VT_SHOW);
                                       VT_CULLED: sx, sy the source object's position, at its id */
    int units, colour;              /* VT_BAR */
    int flags;
    uint32_t key;                   /* a sprite image: its segment << 16 | the offset of its rows */
    const uint8_t *pix;
    /* VT_MODE */
    int card, cols, rows_v, lines, row_bytes, col_bytes, tile_rows_bytes, page_bytes;
} VtEvent;

extern void (*vtap_hook)(const VtEvent *e);

/* a sprite image as the loaders leave it, decoded and reported (VT_SPRITE_PIX, key seg:off):
   rows of cols units of 5 bytes, a mask and the 4 planes (MM1); rows of cols groups of 9 bytes,
   a mask and 8 pixels a byte each (MM3) */
void vtap_sprite_units(uint16_t seg, uint16_t off, int cols, int rows);
void vtap_sprite_groups(uint16_t seg, uint16_t off, int cols, int rows);
/* a 16x16 tile in rows of the 4 planes, 2 bytes each (VT_TILE_PIX); a tile's mask (VT_TILE_MASK) */
void vtap_tile_planar(int tile, const uint8_t *buf);
void vtap_tile_mask(int tile, const uint8_t *mask);
/* the source of the sprites queued (VT_SOURCE): the wrappers name the object whose sprite is
   queued next (vtap_source, an id: its address), the queue takes it (vtap_take_source) and keeps
   it with the entry (vtap_queued), the flush reports it before the entry is drawn (vtap_drawing).
   Only C variables of the tap: nothing of the game's memory or time */
void vtap_source(uint32_t obj);
uint32_t vtap_take_source(void);
void vtap_queued(uint16_t slot, uint32_t obj, uint16_t x, uint16_t y);
void vtap_drawing(uint16_t slot);
/* the sources kept between the queue and the drawing, for save states (with the scene) */
extern const GameVar vtap_vars[];
/* a page shown from its pixel x, y (rows: VT_SHOW), the camera at mx, my; the lines shown so far */
void vtap_show(uint16_t page, int x, int y, int rows, int mx, int my);
void vtap_rows(int rows);

#define VTAP_ON (vtap_hook != 0)
static inline void vtap(const VtEvent *e) { if (vtap_hook) vtap_hook(e); }
static inline void vtap_tile(uint16_t page, uint32_t at, int tile, int masked)
{
    if (vtap_hook) { VtEvent e = { 0 }; e.op = VT_TILE; e.page = page; e.at = at; e.tile = tile; e.flags = masked ? VT_F_MASK : 0; vtap_hook(&e); }
}
static inline void vtap_foreign(uint16_t page)
{
    if (vtap_hook) { VtEvent e = { 0 }; e.op = VT_FOREIGN; e.page = page; vtap_hook(&e); }
}
static inline void vtap_hold(int on)
{
    if (vtap_hook) { VtEvent e = { 0 }; e.op = VT_HOLD; e.flags = on; vtap_hook(&e); }
}
static inline void vtap_copy(uint16_t from, uint16_t to, int dcol, int drow, int masked)
{
    if (vtap_hook) { VtEvent e = { 0 }; e.op = VT_COPY; e.from = from; e.page = to; e.dcol = dcol; e.drow = drow; e.flags = masked ? VT_F_MASK : 0; vtap_hook(&e); }
}
#endif
