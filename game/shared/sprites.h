/* sprites.h - the sprite queue both games fill each frame and draw at its end (sprites.c): a
 * back list, one top sprite and a front list of ShSprite entries. Per-game differences (list
 * places and sizes: MM1 32 at 0264, MM3 48 at 0276; view height; MM3's top clip) are in
 * ShSpriteQueue. */
#ifndef SHARED_SPRITES_H
#define SHARED_SPRITES_H
#include "shared.h"

/* the queue modes (the mode byte's high bits; the rest go to the entry as the driver's flags) */
#define SH_QUEUE_BACK   0x80            /* the back list */
#define SH_QUEUE_TOP    0x40            /* the top sprite (MM1: the player's slot) */

typedef struct {
    uint16_t back, front;       /* the lists (data segment offsets) */
    uint16_t back_last, front_last;     /* their last entries */
    uint16_t ends;              /* two words: the offsets past the last entry of back, of front */
    uint16_t top, top_used;     /* the top sprite's entry and its count (byte) */
    uint16_t top_clip, clip;    /* bytes: rows cut off the top sprite, and of the one queued; 0: no clip */
    uint16_t view_rows;         /* the view's height in rows */
    ShAddr screen;              /* the screen state (the view's position: cur.x, cur.y) */
    int (*view_extra)(void);    /* Widescreen "Wide" (view.h): the view's extension each side, 0 the original */
} ShSpriteQueue;

/* how queueing went: where it stopped, and the original's working values there (the wrappers
   leave them in the registers) */
enum { SQ_FULL, SQ_RIGHT, SQ_LEFT, SQ_CLIPPED, SQ_BELOW, SQ_ABOVE, SQ_QUEUED };
typedef struct {
    uint8_t  got;               /* SQ_*: SQ_QUEUED if it was queued */
    uint8_t  mode, facing;
    uint16_t slot, limit;       /* the entry (not filled in if its list is full), its list's last */
    uint16_t left, top, width;  /* the sprite on the map */
    uint16_t tall;              /* the rows to draw, with the width's high byte (as the original adds them) */
    uint16_t sx, sy;            /* the view's top left, to the tile */
    uint8_t  height;            /* the image's rows */
    uint16_t line, skip;        /* queued: the screen row it starts at, rows cut off above the screen */
    uint8_t  rows;              /* the rows left after those */
    uint16_t over;              /* rows past the bottom (as a signed count) */
    uint8_t  top_was;           /* the top sprite: its count before */
    uint8_t  wide;              /* Wide: on the screen in the wider view only (SQ_QUEUED, no entry) */
} ShQueued;

/* queues frame f's sprite for an object at (x, y), facing 80h = left, as the top sprite or on the
   back or front list (mode), if it is in view and there is room.
   Wide (view_extra > 0): a sprite only in the wider view counts as queued (.wide) but takes no
   entry; the Enhanced picture draws it from the tap (VT_CULLED). The lists keep their sizes. */
ShQueued sh_sprite_queue(const ShSpriteQueue *q, const ShFrameSprite *f, uint8_t facing, uint16_t x, uint16_t y, uint8_t mode);
/* draws every queued sprite (back list, top sprite, front list) and empties the queue */
void sh_sprites_flush(const ShSpriteQueue *q, void (*draw)(uint16_t entry));
#endif
