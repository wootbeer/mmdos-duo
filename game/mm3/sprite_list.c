/* sprite_list.c - Mega Man 3: the lists of sprites drawn each frame (Mm3SpriteLists at 0276,
 * video.h), and the end of a frame.
 *
 * Plain C: sprite_queue, sprite_flush and frame_finish, each followed by the routine for
 * register code (exact: spr_queue's callers keep all its arithmetic flags). The sprites are
 * drawn through the driver table (5E19) and the page shown through 5E1D, as the original. */
#include "level_objects.h"
#include "video.h"
#include "../digest.h"

static Mm3SpriteLists *lists(void) { return mm3_sprites(); }

/* draw one list entry through the driver's table, as the original (bx = the entry) */
static void sprite_draw_entry(uint16_t entry)
{
    bx = entry;
    call_asm(drv_entry(DRV_DRAW_SPRITE));
}

/* draw the listed sprites: the back list, the top sprite, then the front list, and empty them */
static void sprite_flush(void)
{
    Mm3SpriteLists *l = lists();
    for (uint16_t e = SPR_BACK; e < l->back_end; e += sizeof(Mm3Sprite)) sprite_draw_entry(e);
    l->back_end = SPR_BACK;
    if (l->top_used) sprite_draw_entry(SPR_TOP);
    l->top_used = 0;
    for (uint16_t e = SPR_FRONT; e < l->front_end; e += sizeof(Mm3Sprite)) sprite_draw_entry(e);
    l->front_end = SPR_FRONT;
}

// @lift B6B7 near plain=sprite_flush
/* bx = where the front list's loop stopped */
void spr_flush(void)
{
    uint16_t end = lists()->front_end, e = SPR_FRONT;
    while (e < end) e += sizeof(Mm3Sprite);
    sprite_flush();
    bx = e;
    set_cf(0);
    set_zf(e == end);
}

/* queue modes (spr_queue's al) */
#define SPRQ_BACK       0x80            /* the back list */
#define SPRQ_TOP        0x40            /* the top sprite */

/* how a queueing went: where it stopped, and what the original's registers hold there */
enum { SPRQ_FULL, SPRQ_RIGHT, SPRQ_LEFT, SPRQ_CLIPPED, SPRQ_BELOW, SPRQ_ABOVE, SPRQ_QUEUED };
typedef struct {
    int      stop;              /* SPRQ_*: SPRQ_QUEUED if it was queued */
    uint16_t entry;             /* the list entry (not filled in if the list is full) */
    uint16_t x, y, width;       /* map pixels: the sprite's left and top */
    uint16_t left, top;         /* the view's, to the tile */
    uint8_t  height;            /* rows of the image */
    uint16_t line;              /* the screen row times 2 */
    uint16_t skip, over;        /* rows above the screen; rows past the bottom (as a signed count) */
    uint8_t  top_used;          /* the top sprite's count before */
} Mm3Queued;

static uint16_t sprite_list_last(uint8_t mode)
{
    return mode & SPRQ_BACK ? SPR_BACK_LAST : SPR_FRONT_LAST;
}

/* queue the sprite of frame frame (its Mm3FrameSprite) of the object at o: on the back list, as
   the top sprite or on the front list (mode: SPRQ_*), if it is on screen and there is room */
static Mm3Queued sprite_queue(uint16_t o, uint16_t frame, uint8_t mode)
{
    Mm3SpriteLists *l = lists();
    const Mm3Screen *s = mm3_screen();
    const Mm3FrameSprite *f = frame_sprite(frame);
    Mm3Queued q = { 0 };
    uint8_t facing = OB8(o, O_FACING);
    q.width = f->width;
    q.x = (uint16_t)f->off_x;
    if (facing & SPR_MIRROR) q.x = (uint16_t)-(q.x + q.width);
    q.x += OB16(o, O_X);
    q.y = (uint16_t)(f->off_y + OB16(o, O_Y));
    uint16_t img = f->image, img_seg = f->image_seg;

    if (mode & SPRQ_TOP) {
        q.entry = SPR_TOP;
        l->clip = l->top_clip;
    } else {
        l->clip = 0;
        q.entry = mode & SPRQ_BACK ? l->back_end : l->front_end;
        if (q.entry > sprite_list_last(mode)) { q.stop = SPRQ_FULL; return q; }
    }
    Mm3Sprite *e = sprite_at(q.entry);
    e->facing = facing;
    e->vflags = mode;

    q.left = s->cur.x & 0xFFF0;                 /* on screen across? */
    if (q.x > (uint16_t)(q.left + 0x14F)) { q.stop = SPRQ_RIGHT; return q; }
    if ((uint16_t)(q.x + q.width) <= q.left) { q.stop = SPRQ_LEFT; return q; }
    const Mm3SpriteImage *im = sprite_image(img_seg, img);
    q.height = im->rows;
    if (q.height <= l->clip) { q.stop = SPRQ_CLIPPED; return q; }
    q.top = s->cur.y & 0xFFF0;                  /* and down? */
    if (q.y > (uint16_t)(q.top + 0xDF)) { q.stop = SPRQ_BELOW; return q; }
    /* the original adds the width's high byte with the rows to draw as the low */
    uint16_t tall = (uint16_t)((q.width & 0xFF00) | (uint8_t)(q.height - l->clip));
    if ((uint16_t)(q.y + tall) <= q.top) { q.stop = SPRQ_ABOVE; return q; }

    e->cols = im->cols;
    e->stride = im->cols;
    e->height = q.height;
    e->shift = im->shift;
    uint8_t rows = (uint8_t)(q.height - l->clip);
    int16_t sy = (int16_t)(q.y - q.top);
    uint16_t row = 0;
    if (sy < 0) {                               /* rows above the screen */
        q.skip = (uint16_t)-sy;
        rows -= (uint8_t)q.skip;
    } else {
        row = (uint16_t)sy;
    }
    q.over = (uint16_t)(rows + row - 0xE0);     /* rows past the bottom (224) */
    if ((int16_t)q.over > 0) rows -= (uint8_t)q.over;
    q.line = (uint16_t)(row << 1);
    e->rows = rows;
    e->x = q.x;
    e->line = q.line;
    e->skip = q.skip;
    e->data = (uint16_t)(img + sizeof(Mm3SpriteImage));
    e->data_seg = img_seg;
    q.top_used = l->top_used;
    if (e->vflags & SPRQ_TOP) {
        e->vflags &= 0x3F;
        l->top_used++;
    } else if (e->vflags & SPRQ_BACK) {
        e->vflags &= 0x7F;
        l->back_end = (uint16_t)(q.entry + sizeof(Mm3Sprite));
    } else {
        l->front_end = (uint16_t)(q.entry + sizeof(Mm3Sprite));
    }
    q.stop = SPRQ_QUEUED;
    return q;
}

// @lift B6FB near plain=sprite_queue
/* si = the object, di = the frame (its sprite part 8 on), al = SPRQ_* mode; ah becomes the
   object's facing. cf set if it was queued. ax, bx, cx, dx, di and all the arithmetic flags as
   the original's work leaves them (its callers keep them) */
void spr_queue(void)
{
    uint8_t mode = al;
    Mm3Queued q = sprite_queue(si, di, mode);
    uint8_t clip = lists()->clip;
    ah = OB8(si, O_FACING);
    bx = q.width;
    cx = q.x;
    dx = q.y;
    di = q.entry;
    switch (q.stop) {
    case SPRQ_FULL:
        flags_sub(q.entry, sprite_list_last(mode), 1); set_cf(0);
        return;
    case SPRQ_RIGHT:
        ax = (uint16_t)(q.left + 0x14F);
        flags_sub(q.x, ax, 1); set_cf(0);
        return;
    case SPRQ_LEFT:
        ax = q.left; cx = (uint16_t)(q.x + q.width);
        flags_sub(cx, q.left, 1); set_cf(0);
        return;
    }
    ax = q.left;
    bl = (uint8_t)(q.height - clip);
    switch (q.stop) {
    case SPRQ_CLIPPED:
        flags_sub(q.height, clip, 0); set_cf(0);
        return;
    case SPRQ_BELOW:
        ax = (uint16_t)(q.top + 0xDF);
        flags_sub(q.y, ax, 1); set_cf(0);
        return;
    case SPRQ_ABOVE:
        ax = q.top; dx = (uint16_t)(q.y + bx);
        flags_sub(dx, q.top, 1); set_cf(0);
        return;
    }
    ax = q.over;
    dx = q.skip;
    bx = q.line;
    if (mode & SPRQ_TOP) {
        flags_add(q.top_used, 1, 0);            /* inc: cf is set below anyway */
    } else {
        flags_add(q.entry, sizeof(Mm3Sprite), 1);
        di = (uint16_t)(q.entry + sizeof(Mm3Sprite));
    }
    set_cf(1);
}

/* the end of a frame: draw the listed sprites, step the animation counters (a frame count, and
   four counters of 2..0 each carrying into the next), show the draw page through the driver
   (5E1D, which returns in bx the page to draw on next) and make the next view the current one */
static void frame_finish(void)
{
    Mm3Screen *s = mm3_screen();
    sprite_flush();
    s->anim_clock++;
    for (int i = 0; i < 4; i++) {
        if ((int8_t)--s->anim_phase[i] >= 0) break;
        s->anim_phase[i] = 2;
    }
    call_asm(drv_entry(DRV_SHOW_PAGE));
    uint16_t page = bx;
    Mm3View *c = &s->cur;
    const Mm3View *n = &s->next;
    c->x = n->x; c->fine_x = n->fine_x; c->col = n->col;
    c->y = n->y; c->fine_y = n->fine_y; c->row = n->row;
    c->map_at = n->map_at;
    c->page = n->page;
    s->next.page = page;
    if (mm3_frame_hook) mm3_frame_hook();           /* the state digest (game/digest.h) */
}

// @lift B839 near plain=frame_finish
/* ax = the new draw page */
void frame_end(void)
{
    frame_finish();
    ax = mm3_screen()->cur.page;
}
