/* sprite_queue.c - Mega Man (MM1): the sprite queue, the end of a frame, the player's start
 * position and starting a sound. The queue, frame end and sound are shared with Mega Man 3
 * (game/shared/sprites.c, screen.c, sound.c). */
#include "stage_play.h"
#include "../digest.h"
#include "../shared/vtap.h"

/* ---- the register code this file calls ---- */

/* the driver draws sprite queue entry off */
static void vid_draw_sprite(uint16_t off)
{
#if GAME_LIFT
    bx = off;
    call_asm(V16(drv_sprite));
#else
    DRV(drv_sprite, sprite(mm1_sprite_at(off)));
#endif
}

/* the driver shows the frame drawn: the page to draw the next one into (bx) */
static uint16_t vid_show(void)
{
#if GAME_LIFT
    ax = SEG_DATA0; ds = ax;                        /* as the original has them */
    call_asm(V16(drv_show));
    return bx;
#else
    uint16_t page;
    DRV_GET(drv_show, page, show());
    return page;
#endif
}

/* ---- the queue ---- */

_Static_assert(offsetof(Mm1Sprite, size) == offsetof(ShSprite, shift) && offsetof(Mm1Frame, data_seg) - offsetof(Mm1Frame, spr_x) == offsetof(ShFrameSprite, image_seg)
               && offsetof(Mm1SpriteData, size) == offsetof(ShSpriteImage, shift), "ShSprite");

/* MM1's queue: 32 entries a list, the player's slot as the top sprite, 208 rows, no clip */
static const ShSpriteQueue mm1_queue = {
    .back = SPRQ_A, .front = SPRQ_B, .back_last = SPRQ_A_LAST, .front_last = SPRQ_B_LAST,
    .ends = SPRQ + offsetof(Mm1SpriteQueue, back_end),
    .top = SPRQ_ONE, .top_used = SPRQ + offsetof(Mm1SpriteQueue, one_used),
    .view_rows = 0xD0,
    .screen = { PARA_DATA0, SCREEN_AT },
    .view_extra = mm1_view_extra,
};

/* draw every queued sprite (list A, the single slot, list B) and empty the queue. ds, es, si, di
   are kept, as the original pushes them */
void mm1_sprites_draw(void)
{
#if GAME_LIFT
    uint16_t sds = ds, ses = es, ssi = si, sdi = di;
#endif
    sh_sprites_flush(&mm1_queue, vid_draw_sprite);
    REGS(ds = sds; es = ses; si = ssi; di = sdi);
}

#if GAME_LIFT
// @lift 3486 near plain=mm1_sprites_draw
/* bx = the end of list B, as the original's loop leaves it (zf from its last compare) */
void draw_queued_sprites(void)
{
    uint16_t end = mm1_sprq()->front_end;
    mm1_sprites_draw();
    for (bx = SPRQ_B; bx < end; bx += SPRQ_SIZE) ;
    set_cf(0); set_zf(bx == end);
}
#endif /* GAME_LIFT */

/* queue object o's sprite (frame in segment seg) with mode: QUEUE_ONE the single slot,
   QUEUE_BACK list A, else list B. Queued only if on screen and there is room. */
Mm1Queued mm1_sprite_queue(uint16_t seg, const Mm1Obj *o, uint16_t frame, uint8_t mode)
{
    const ShFrameSprite *f = (const ShFrameSprite *)((const uint8_t *)mm1_frame(seg, frame) + offsetof(Mm1Frame, spr_x));
    vtap_source((uint32_t)((const uint8_t *)o - cpu.memory));    /* the scene tap: which object (read only) */
    return sh_sprite_queue(&mm1_queue, f, o->facing, o->x, o->y, mode);
}

#if GAME_LIFT
// @lift 34DB far plain=mm1_sprite_queue
/* si = the object (ds), di = its frame, al = the mode: cf set if it was queued. ax..dx changed */
void queue_sprite(void)
{
    Mm1Queued r = mm1_sprite_queue(ds, mm1_obj(ds, si), di, al);
    mm1_queue_regs(&r);
}
#endif /* GAME_LIFT */

/* ---- the frame ---- */

/* draw the queued sprites, step the animation counters, show the frame, advance the camera */
void mm1_frame_end(void)
{
    sh_frame_end(mm1_sh_screen(), mm1_sprites_draw, vid_show);
    if (mm1_frame_hook) mm1_frame_hook();           /* the state digest (game/digest.h) */
}

#if GAME_LIFT
// @lift 3601 near plain=mm1_frame_end
/* ax = the page shown now. ds, si, di kept */
void finish_frame(void)
{
    uint16_t sds = ds, ssi = si, sdi = di;
    mm1_frame_end();
    ax = mm1_screen()->shown.mem;
    ds = sds; si = ssi; di = sdi;
}
#endif /* GAME_LIFT */

/* ---- the start of a stage ---- */

/* the driver draws the stage at the camera; ax, bx = the player (as the original has them) */
static void vid_redraw(uint16_t x, uint16_t y)
{
#if GAME_LIFT
    ax = x; bx = y;
    cx = SEG_CODE0; es = cx;
    call_asm(V16(drv_redraw));
#else
    (void)x; (void)y;
    DRV(drv_redraw, redraw());
#endif
}

/* put the player and camera at the stage's start and draw the stage; refill fills the weapons */
void mm1_player_to_start(int refill)
{
    Mm1Screen *v = mm1_screen();
    if (refill) for (int w = 0; w < 3; w++) weapon_energy(w) = 0x20;
    weapon = 0;
    explode_timer = 0;
    uint16_t col, row;
    mm1_stage_start(refill, &col, &row);            /* the overlay's (overlay_common.c) */
    v->shown.col = v->back.col = col;
    v->shown.row = v->back.row = row;
    v->shown.map_at = v->back.map_at = (uint16_t)(col + map_row_start(row) + MAP_AT);
    v->shown.x = v->back.x = (uint16_t)(col << 4);
    v->shown.y = v->back.y = (uint16_t)(row << 4);
    v->shown.fine_x = v->back.fine_x = 0;
    v->shown.fine_y = v->back.fine_y = 0;
    Mm1Obj *p = mm1_player();
    p->x = (uint16_t)(v->shown.x + 0xA0);           /* in the middle, standing on the row below */
    p->y = (uint16_t)(v->shown.y + 0x80 - mm1_frame(SEG_CODE0, FR_STAND)->bottom);
    p->flags &= ~OBJ_HURT;
    p->frame = FR_STAND;
    p->facing = 0;
    p->vx = 0; p->vy = 0;
    p->state = 0;
    vid_redraw(p->x, p->y);
}

#if GAME_LIFT
// @lift 3679 near plain=mm1_player_to_start
/* al != 0: the weapons refilled. Leaves ds = data segment, es = code segment (and what the
   driver leaves) */
void place_player_at_start(void)
{
    mm1_player_to_start(al != 0);
}
#endif /* GAME_LIFT */

/* ---- sound ---- */

/* start sound effect n (up to SND_LAST) if sound is on; 1 if it started */
int mm1_sound_start(uint16_t n)
{
    return sh_sound_start(&mm1_sound, n);
}

#if GAME_LIFT
// @lift 3747 far plain=mm1_sound_start
/* ax = the sound. bx kept */
void play_sound(void)
{
    uint16_t n = ax;
    mm1_sound_start(n);
    mm1_sound_regs(n);
}
#endif /* GAME_LIFT */
