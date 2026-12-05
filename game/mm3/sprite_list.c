/* sprite_list.c - Mega Man 3: the queues of sprites drawn each frame, and the end of a frame. */
#include "level_objects.h"

// @lift B6B7 near
/* draw the queued sprites through the video driver: the back queue, the top sprite, then
   the front queue, and empty them. bx = the end of the front queue at the end. */
void spr_flush(void)
{
    for (bx = SPR_BACK; bx < spr_back_end; bx += 0x14)
        call_asm(drv_draw_sprite);
    spr_back_end = SPR_BACK;
    if (spr_top_used) {
        bx = SPR_TOP;
        call_asm(drv_draw_sprite);
    }
    spr_top_used = 0;
    for (bx = SPR_FRONT; bx < spr_front_end; bx += 0x14)
        call_asm(drv_draw_sprite);
    set_cf(0);
    set_zf(bx == spr_front_end);
    spr_front_end = SPR_FRONT;
}

// @lift B6FB near
/* queue a sprite of the object at si, frame di (x offset +8, y offset +0Ah, width +0Ch,
   image far pointer +0Eh). al = 80h back queue, 40h the top sprite, else front queue; ah
   becomes the object's facing. Returns cf set if it was queued (on screen and room left).
   ax, bx, cx, dx, di are left as the original's work leaves them. */
void spr_queue(void)
{
    uint8_t mode = al, facing = ME8(O_FACING);
    uint16_t width = V16(di + 0x0C);
    uint16_t x = V16(di + 0x08);
    if (facing & 0x80) x = -(x + width);
    x += ME16(O_X);
    uint16_t y = V16(di + 0x0A) + ME16(O_Y);
    uint16_t img = V16(di + 0x0E), img_seg = V16(di + 0x10);
    uint16_t e;                                 /* the queue entry */

    ah = facing;
    bx = width;
    cx = x;
    dx = y;
    if (mode & 0x40) {
        e = SPR_TOP;
        spr_clip = spr_top_clip;
    } else {
        spr_clip = 0;
        e = (mode & 0x80) ? spr_back_end : spr_front_end;
        if (e > ((mode & 0x80) ? SPR_BACK_LAST : SPR_FRONT_LAST)) {     /* full */
            di = e;
            flags_sub(e, (mode & 0x80) ? SPR_BACK_LAST : SPR_FRONT_LAST, 1); set_cf(0);
            return;
        }
    }
    di = e;
    V8(e + 1) = facing;
    V8(e) = mode;

    /* on screen across? */
    uint16_t left = cam_x & 0xFFF0;
    if (x > (uint16_t)(left + 0x14F)) {
        ax = left + 0x14F;
        flags_sub(x, ax, 1); set_cf(0);
        return;
    }
    if ((uint16_t)(x + width) <= left) {
        ax = left; cx = x + width;
        flags_sub(cx, left, 1); set_cf(0);
        return;
    }
    ax = left;
    uint8_t h = M8(img_seg, img + 1), vis = h - spr_clip;   /* rows to draw */
    bl = vis;
    if (h <= spr_clip) {
        flags_sub(h, spr_clip, 0); set_cf(0);
        return;
    }
    /* and down? */
    uint16_t top = cam_y & 0xFFF0;
    if (y > (uint16_t)(top + 0xDF)) {
        ax = top + 0xDF;
        flags_sub(y, ax, 1); set_cf(0);
        return;
    }
    if ((uint16_t)(y + bx) <= top) {           /* bx: the visible rows (bh from the width) */
        ax = top; dx = y + bx;
        flags_sub(dx, top, 1); set_cf(0);
        return;
    }

    /* fill in the entry */
    uint8_t w = M8(img_seg, img);
    V8(e + 2) = w;
    V16(e + 4) = w;
    V16(e + 6) = h;
    uint8_t rows = h - spr_clip;
    uint16_t data = M16(img_seg, img + 2);
    V16(e + 8) = data;
    img += 5;
    int16_t sy = (int16_t)(y - top);
    uint16_t skip;                             /* rows above the screen */
    if (sy < 0) {
        bx = 0;
        skip = -sy;
        rows -= (uint8_t)skip;
    } else {
        bx = sy;
        skip = 0;
    }
    uint16_t over = rows + bx;                 /* rows past the bottom (224) */
    bx <<= 1;
    over -= 0xE0;
    if ((int16_t)over > 0) rows -= (uint8_t)over;
    V8(e + 3) = rows;
    ax = over;
    dx = skip;
    V16(e + 0x0A) = x;
    V16(e + 0x0C) = bx;
    V16(e + 0x0E) = skip;
    V16(e + 0x10) = img;
    V16(e + 0x12) = img_seg;
    if (V8(e) & 0x40) {
        V8(e) &= 0x3F;
        flags_add(spr_top_used, 1, 0);         /* inc: cf is set below anyway */
        spr_top_used++;
    } else {
        if (V8(e) & 0x80) {
            V8(e) &= 0x7F;
            spr_back_end = e + 0x14;
        } else {
            spr_front_end = e + 0x14;
        }
        flags_add(e, 0x14, 1);
        di = e + 0x14;
    }
    set_cf(1);
}

// @lift B839 near
/* end of a frame: draw the sprites, step the animation counters (each byte of anim_div
   counts 2..0 and carries into the next), scroll, and make the next camera the current one.
   bx (from the driver) becomes next_cam_map_old. */
void frame_end(void)
{
    spr_flush();
    anim_ticks++;
    for (int i = 0; i < 4; i++) {
        if ((int8_t)--V8(anim_div + i) >= 0) break;
        V8(anim_div + i) = 2;
    }
    call_asm(drv_scroll);
    cam_x = next_cam_x;
    cam_xfine = next_cam_xfine;
    cam_tx = next_cam_tx;
    cam_y = next_cam_y;
    cam_yfine = next_cam_yfine;
    cam_ty = next_cam_ty;
    cam_map = next_cam_map;
    cam_map_old = next_cam_map_old;
    next_cam_map_old = bx;
    ax = cam_map_old;
}
