/* sprites.c - the sprite queue: what MM1 (sprite_queue.c) and MM3 (sprite_list.c) do the same
 * way, with their differences in a ShSpriteQueue (sprites.h). */
#include "sprites.h"
#include "vtap.h"
#include "view.h"

static ShSprite *entry_at(uint16_t off) { return (ShSprite *)VPTR(off); }

/* the scene tap (vtap.h): a sprite left out at the side, for the Enhanced picture's wide view */
static void sh_tap_culled(const ShScreen *s, const ShFrameSprite *f, uint8_t facing, uint16_t left, uint16_t top,
                          uint32_t src, uint16_t x, uint16_t y, uint8_t flags)
{
    if (!vtap_hook) return;
    VtEvent e = { 0 };
    e.at = src; e.sx = (int16_t)x; e.sy = (int16_t)y;
    e.op = VT_CULLED; e.page = s->cur.page; e.key = (uint32_t)f->image_seg << 16 | (uint16_t)(f->image + sizeof(ShSpriteImage));
    e.mx = (int16_t)left; e.my = (int16_t)top; e.flags = (uint8_t)(((facing & 0x80) ? VT_F_MIRROR : 0) | flags);
    vtap_hook(&e);
}

/* Widescreen "Wide": a map x as a signed place (a sprite just left of the map's 0 wraps to FFxxh) */
static long sh_map_x(uint16_t x) { return x >= 0xF000 ? (long)x - 0x10000 : (long)x; }

ShQueued sh_sprite_queue(const ShSpriteQueue *q, const ShFrameSprite *f, uint8_t facing, uint16_t x, uint16_t y, uint8_t mode)
{
    ShQueued r = { 0 };
    uint32_t src = vtap_take_source();          /* the scene tap's: which object this is */
    u16a *ends = (u16a *)VPTR(q->ends);
    const ShScreen *s = sh_screen(q->screen);
    const ShSpriteImage *im = (const ShSpriteImage *)&cpu.memory[LIN(f->image_seg, f->image)];
    uint8_t clip = 0;
    r.mode = mode; r.facing = facing;
    r.width = f->width;
    uint16_t sx = (uint16_t)f->off_x;
    if (facing & 0x80) sx = (uint16_t)-(sx + r.width);     /* facing left: mirrored */
    r.left = (uint16_t)(sx + x);
    r.top = (uint16_t)(f->off_y + y);
    if (mode & SH_QUEUE_TOP) {
        r.slot = q->top;
        if (q->clip) clip = V8(q->clip) = V8(q->top_clip);
    } else {
        if (q->clip) V8(q->clip) = 0;
        r.slot = ends[(mode & SH_QUEUE_BACK) ? 0 : 1];
        r.limit = (mode & SH_QUEUE_BACK) ? q->back_last : q->front_last;
        if (r.slot > r.limit) { r.got = SQ_FULL; return r; }
    }
    ShSprite *e = entry_at(r.slot);
    e->mode = mode; e->facing = facing;
    r.sx = s->cur.x & 0xFFF0; r.sy = s->cur.y & 0xFFF0;
    r.height = im->rows;
    /* the original adds the rows to draw with the width's high byte (bh) above them */
    r.tall = (uint16_t)((r.width & 0xFF00) | (uint8_t)(r.height - clip));
    int ext = q->view_extra ? q->view_extra() : 0;
    if (!ext) {                                     /* the original's view */
        r.got = SQ_RIGHT;   if (r.left > (uint16_t)(r.sx + SH_VIEW_RIGHT)) { sh_tap_culled(s, f, facing, r.left, r.top, src, x, y, 0); return r; }  /* out of view */
        r.got = SQ_LEFT;    if ((uint16_t)(r.left + r.width) <= r.sx) { sh_tap_culled(s, f, facing, r.left, r.top, src, x, y, 0); return r; }
    } else {                                        /* Wide: ext more each side */
        long l = sh_map_x(r.left);
        r.got = SQ_RIGHT;   if (l > (long)r.sx + SH_VIEW_RIGHT + ext) { sh_tap_culled(s, f, facing, r.left, r.top, src, x, y, 0); return r; }
        r.got = SQ_LEFT;    if (l + r.width <= (long)r.sx - ext) { sh_tap_culled(s, f, facing, r.left, r.top, src, x, y, 0); return r; }
        r.wide = r.left > (uint16_t)(r.sx + SH_VIEW_RIGHT) || (uint16_t)(r.left + r.width) <= r.sx;
    }
    r.got = SQ_CLIPPED; if (q->clip && r.height <= clip) return r;
    r.got = SQ_BELOW;   if (r.top > (uint16_t)(r.sy + q->view_rows - 1)) return r;
    r.got = SQ_ABOVE;   if ((uint16_t)(r.top + r.tall) <= r.sy) return r;
    r.got = SQ_QUEUED;
    if (r.wide) {                                   /* Wide: on the screen, outside the original's */
        r.top_was = V8(q->top_used);
        sh_tap_culled(s, f, facing, r.left, r.top, src, x, y, ((s->vflags | mode) & 3) ? 0 : VT_F_MASK);
        return r;
    }
    e->cols = im->cols; e->stride = im->cols;
    e->height = r.height;
    e->shift = im->shift;
    uint8_t rows = (uint8_t)(r.height - clip);
    uint16_t line = (uint16_t)(r.top - r.sy);
    if (line & 0x8000) {                            /* starts above the view: rows cut off */
        r.skip = (uint16_t)-line;
        rows -= (uint8_t)r.skip;
        line = 0;
    }
    r.line = line;
    r.rows = rows;
    r.over = (uint16_t)(rows + line - q->view_rows);
    if ((int16_t)r.over > 0) rows -= (uint8_t)r.over;  /* runs off the bottom */
    e->rows = rows;
    e->x = r.left;
    e->line = (uint16_t)(line << 1);
    e->skip = r.skip;
    e->data = (uint16_t)(f->image + sizeof(ShSpriteImage));
    e->data_seg = f->image_seg;
    vtap_queued(r.slot, src, x, y);
    r.top_was = V8(q->top_used);
    if (e->mode & SH_QUEUE_TOP) {
        e->mode &= 0x3F;
        V8(q->top_used)++;
    } else if (e->mode & SH_QUEUE_BACK) {
        e->mode &= 0x7F;
        ends[0] = (uint16_t)(r.slot + sizeof(ShSprite));
    } else ends[1] = (uint16_t)(r.slot + sizeof(ShSprite));
    return r;
}

void sh_sprites_flush(const ShSpriteQueue *q, void (*draw)(uint16_t entry))
{
    u16a *ends = (u16a *)VPTR(q->ends);
    for (uint16_t e = q->back; e < ends[0]; e += sizeof(ShSprite)) { vtap_drawing(e); draw(e); }
    ends[0] = q->back;
    if (V8(q->top_used)) { vtap_drawing(q->top); draw(q->top); }
    V8(q->top_used) = 0;
    for (uint16_t e = q->front; e < ends[1]; e += sizeof(ShSprite)) { vtap_drawing(e); draw(e); }
    ends[1] = q->front;
}
