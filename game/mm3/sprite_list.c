/* sprite_list.c - Mega Man 3: the lists of sprites drawn each frame (Mm3SpriteLists at 0276,
 * video.h), and the end of a frame.
 *
 * Plain C: sprite_queue, sprite_flush and frame_finish, each followed by the routine for
 * register code (exact: spr_queue's callers keep all its arithmetic flags). Their work is the
 * same as Mega Man 1's (with MM3's list sizes and clip): game/shared/sprites.c, screen.c. The
 * sprites are drawn through the driver table (5E19) and the page shown through 5E1D, as the
 * original. */
#include "level_objects.h"
#include "video.h"
#include "../shared/sprites.h"
#include "../shared/screen.h"
#include "../digest.h"
#include "../shared/vtap.h"

#if GAME_LIFT
static Mm3SpriteLists *lists(void) { return mm3_sprites(); }
#endif /* GAME_LIFT */
_Static_assert(offsetof(Mm3Sprite, shift) == offsetof(ShSprite, shift) && offsetof(Mm3FrameSprite, image_seg) == offsetof(ShFrameSprite, image_seg)
               && offsetof(Mm3SpriteImage, shift) == offsetof(ShSpriteImage, shift), "ShSprite");

/* draw one list entry through the driver's table, as the original (bx = the entry) */
static void sprite_draw_entry(uint16_t entry)
{
#if GAME_LIFT
    bx = entry;
    call_asm(drv_entry(DRV_DRAW_SPRITE));
#else
    DRV(DRV_DRAW_SPRITE, draw_sprite(sprite_at(entry)));
#endif
}

/* MM3's lists (the shared queue, game/shared/sprites.c): 48 entries in each, the top sprite with
   its clip, a view of 224 rows */
static const ShSpriteQueue mm3_queue = {
    .back = SPR_BACK, .front = SPR_FRONT, .back_last = SPR_BACK_LAST, .front_last = SPR_FRONT_LAST,
    .ends = SPRITE_LISTS + offsetof(Mm3SpriteLists, back_end),
    .top = SPR_TOP, .top_used = SPRITE_LISTS + offsetof(Mm3SpriteLists, top_used),
    .top_clip = SPRITE_LISTS + offsetof(Mm3SpriteLists, top_clip),
    .clip = SPRITE_LISTS + offsetof(Mm3SpriteLists, clip),
    .view_rows = 0xE0,
    .screen = { 0, SCREEN },
    .view_extra = mm3_view_extra,
};

/* draw the listed sprites: the back list, the top sprite, then the front list, and empty them */
void sprite_flush(void)
{
    sh_sprites_flush(&mm3_queue, sprite_draw_entry);
}

#if GAME_LIFT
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
#endif /* GAME_LIFT */

/* queue modes (spr_queue's al) */
#define SPRQ_BACK       0x80            /* the back list */
#define SPRQ_TOP        0x40            /* the top sprite */

#if GAME_LIFT
static uint16_t sprite_list_last(uint8_t mode)
{
    return mode & SPRQ_BACK ? SPR_BACK_LAST : SPR_FRONT_LAST;
}
#endif /* GAME_LIFT */

/* queue the sprite of frame frame (its Mm3FrameSprite) of the object at o: on the back list, as
   the top sprite or on the front list (mode: SPRQ_*), if it is on screen and there is room */
ShQueued sprite_queue(uint16_t o, uint16_t frame, uint8_t mode)
{
    vtap_source(0x10000u | o);          /* the scene tap: which object (read only) */
    return sh_sprite_queue(&mm3_queue, (const ShFrameSprite *)frame_sprite(frame), OB8(o, O_FACING), OB16(o, O_X), OB16(o, O_Y), mode);
}

#if GAME_LIFT
void spr_queue_leave(ShQueued q, uint8_t mode);

// @lift B6FB near plain=sprite_queue
/* si = the object, di = the frame (its sprite part 8 on), al = SPRQ_* mode; ah becomes the
   object's facing. cf set if it was queued. ax, bx, cx, dx, di and all the arithmetic flags as
   the original's work leaves them (its callers keep them) */
void spr_queue(void)
{
    uint8_t mode = al;
    spr_queue_leave(sprite_queue(si, di, mode), mode);
}

/* the registers and flags spr_queue leaves after queueing q (si = the object) */
void spr_queue_leave(ShQueued q, uint8_t mode)
{
    uint8_t clip = lists()->clip;
    ah = OB8(si, O_FACING);
    bx = q.width;
    cx = q.left;
    dx = q.top;
    di = q.slot;
    switch (q.got) {
    case SQ_FULL:
        flags_sub(q.slot, sprite_list_last(mode), 1); set_cf(0);
        return;
    case SQ_RIGHT:
        ax = (uint16_t)(q.sx + 0x14F);
        flags_sub(q.left, ax, 1); set_cf(0);
        return;
    case SQ_LEFT:
        ax = q.sx; cx = (uint16_t)(q.left + q.width);
        flags_sub(cx, q.sx, 1); set_cf(0);
        return;
    }
    ax = q.sx;
    bl = (uint8_t)(q.height - clip);
    switch (q.got) {
    case SQ_CLIPPED:
        flags_sub(q.height, clip, 0); set_cf(0);
        return;
    case SQ_BELOW:
        ax = (uint16_t)(q.sy + 0xDF);
        flags_sub(q.top, ax, 1); set_cf(0);
        return;
    case SQ_ABOVE:
        ax = q.sy; dx = (uint16_t)(q.top + bx);
        flags_sub(dx, q.sy, 1); set_cf(0);
        return;
    }
    ax = q.over;
    dx = q.skip;
    bx = (uint16_t)(q.line << 1);
    if (mode & SPRQ_TOP) {
        flags_add(q.top_was, 1, 0);            /* inc: cf is set below anyway */
    } else {
        flags_add(q.slot, sizeof(Mm3Sprite), 1);
        di = (uint16_t)(q.slot + sizeof(Mm3Sprite));
    }
    set_cf(1);
}
#endif /* GAME_LIFT */

/* the driver shows the draw page (5E1D): the page to draw on next, in bx */
static uint16_t frame_show_page(void)
{
#if GAME_LIFT
    call_asm(drv_entry(DRV_SHOW_PAGE));
    return bx;
#else
    uint16_t page;
    DRV_GET(DRV_SHOW_PAGE, 0, page, show_page());
    return page;
#endif
}

/* the end of a frame: draw the listed sprites, step the animation counters (a frame count, and
   four counters of 2..0 each carrying into the next), show the draw page through the driver
   (5E1D, which returns in bx the page to draw on next) and make the next view the current one */
void frame_finish(void)
{
    sh_frame_end((ShScreen *)mm3_screen(), sprite_flush, frame_show_page);
    if (mm3_frame_hook) mm3_frame_hook();           /* the state digest (game/digest.h) */
}

#if GAME_LIFT
// @lift B839 near plain=frame_finish
/* ax = the new draw page */
void frame_end(void)
{
    frame_finish();
    ax = mm3_screen()->cur.page;
}
#endif /* GAME_LIFT */
