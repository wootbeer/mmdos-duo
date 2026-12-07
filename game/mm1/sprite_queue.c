/* sprite_queue.c - Mega Man (MM1): the sprites queued for a frame, the end of a frame, the
 * player's start position and starting a sound.
 *
 * Plain C (docs/CONVERTING.md): the work of each routine is a function with parameters and a
 * result; the @lift function after it is the routine for register code. All of these are
 * reached by register code (the overlays, the screens, the main loop), so the wrappers are exact.
 * The video driver and the overlay are still register code: the small vid_* and stage_* helpers
 * call them with their inputs in the registers. The queue, the frame end and starting a sound
 * are the same as Mega Man 3's: their work is in game/shared/ (sprites.c, screen.c, sound.c). */
#include "stage_play.h"
#include "../digest.h"
#include "../shared/vtap.h"

/* ---- the register code this file calls ---- */

/* the driver draws sprite queue entry off */
static void vid_draw_sprite(uint16_t off)
{
    bx = off;
    call_asm(V16(drv_sprite));
}

/* the driver shows the frame drawn: the page to draw the next one into (bx) */
static uint16_t vid_show(void)
{
    ax = SEG_DATA0; ds = ax;                        /* as the original has them */
    call_asm(V16(drv_show));
    return bx;
}

/* ---- the queue ---- */

_Static_assert(offsetof(Mm1Sprite, size) == offsetof(ShSprite, shift) && offsetof(Mm1Frame, data_seg) - offsetof(Mm1Frame, spr_x) == offsetof(ShFrameSprite, image_seg)
               && offsetof(Mm1SpriteData, size) == offsetof(ShSpriteImage, shift), "ShSprite");

/* MM1's queue (the shared code, game/shared/sprites.c): 32 entries in each list, the player's
   slot as the top sprite, a view of 208 rows, no clip */
static const ShSpriteQueue mm1_queue = {
    .back = SPRQ_A, .front = SPRQ_B, .back_last = SPRQ_A_LAST, .front_last = SPRQ_B_LAST,
    .ends = SPRQ + offsetof(Mm1SpriteQueue, back_end),
    .top = SPRQ_ONE, .top_used = SPRQ + offsetof(Mm1SpriteQueue, one_used),
    .view_rows = 0xD0,
    .screen = { PARA_DATA0, SCREEN_AT },
    .view_extra = mm1_view_extra,
};

/* draw every queued sprite (list A, the single slot, list B) and empty the queue. The driver
   is register code: ds, es, si, di are kept around it, as the original pushes them */
void mm1_sprites_draw(void)
{
    uint16_t sds = ds, ses = es, ssi = si, sdi = di;
    sh_sprites_flush(&mm1_queue, vid_draw_sprite);
    ds = sds; es = ses; si = ssi; di = sdi;
}

// @lift 3486 near plain=mm1_sprites_draw
/* bx = the end of list B, as the original's loop leaves it (zf from its last compare) */
void draw_queued_sprites(void)
{
    uint16_t end = mm1_sprq()->front_end;
    mm1_sprites_draw();
    for (bx = SPRQ_B; bx < end; bx += SPRQ_SIZE) ;
    set_cf(0); set_zf(bx == end);
}

/* queue object o's sprite (o in segment seg, frame its frame there) with mode: QUEUE_ONE the
   single slot, QUEUE_BACK list A, else list B. Clipped to the screen; queued if it is on it and
   there is room. The result says how far it got (got), and the values the wrapper leaves */
Mm1Queued mm1_sprite_queue(uint16_t seg, const Mm1Obj *o, uint16_t frame, uint8_t mode)
{
    const ShFrameSprite *f = (const ShFrameSprite *)((const uint8_t *)mm1_frame(seg, frame) + offsetof(Mm1Frame, spr_x));
    vtap_source((uint32_t)((const uint8_t *)o - cpu.memory));    /* the scene tap: which object (read only) */
    return sh_sprite_queue(&mm1_queue, f, o->facing, o->x, o->y, mode);
}

/* the arithmetic flags of a word cmp/sub or add, as the x86 sets them: some callers keep
   queue_sprite's flags with pushf, so they are all set as the original leaves them */
static void qs_flag(uint16_t f, int on) { if (on) cpu.flags |= f; else cpu.flags &= ~f; }
static void qs_szp(uint16_t r, uint16_t sign)
{
    uint8_t p = (uint8_t)r;
    p ^= p >> 4; p ^= p >> 2; p ^= p >> 1;
    qs_flag(F_ZF, (r & (sign | (sign - 1))) == 0);
    qs_flag(F_SF, r & sign);
    qs_flag(F_PF, !(p & 1));
}
static void qs_cmp(uint16_t a, uint16_t b)
{
    uint16_t r = a - b;
    qs_flag(F_CF, b > a);
    qs_flag(F_OF, (a ^ b) & (a ^ r) & 0x8000);
    qs_flag(F_AF, (a ^ b ^ r) & 0x10);
    qs_szp(r, 0x8000);
}
static void qs_add(uint16_t a, uint16_t b)
{
    uint16_t r = a + b;
    qs_flag(F_CF, r < a);
    qs_flag(F_OF, ~(a ^ b) & (a ^ r) & 0x8000);
    qs_flag(F_AF, (a ^ b ^ r) & 0x10);
    qs_szp(r, 0x8000);
}
static void qs_inc8(uint8_t a)                      /* inc byte: cf kept */
{
    uint8_t r = a + 1;
    qs_flag(F_OF, r == 0x80);
    qs_flag(F_AF, (r & 0x0F) == 0);
    qs_szp(r, 0x80);
}

/* the registers and flags queue_sprite leaves, from how it went: ax..dx are its working
   values where it stopped; cf set if it was queued */
void mm1_queue_regs(const Mm1Queued *r)
{
    bx = r->width; cx = r->left; dx = r->top;
    switch (r->got) {
    case QS_FULL:
        al = r->mode; ah = r->facing;
        qs_cmp(r->slot, r->limit);
        break;
    case QS_RIGHT:
        ax = (uint16_t)(r->sx + 0x14F);
        qs_cmp(cx, ax);
        break;
    case QS_LEFT:
        ax = r->sx; cx = (uint16_t)(r->left + r->width);
        qs_cmp(cx, ax);
        break;
    case QS_BELOW:
        ax = (uint16_t)(r->sy + 0xCF); bx = r->tall;
        qs_cmp(dx, ax);
        break;
    case QS_ABOVE:
        ax = r->sy; bx = r->tall; dx = (uint16_t)(r->top + r->tall);
        qs_cmp(dx, ax);
        break;
    default:
        ax = r->over;
        bx = (uint16_t)(r->line << 1);
        dx = r->skip;
        if (r->mode & QUEUE_ONE) qs_inc8(r->top_was);
        else qs_add(r->slot, SPRQ_SIZE);
        set_cf(1);
        return;
    }
    set_cf(0);
}

// @lift 34DB far plain=mm1_sprite_queue
/* si = the object (ds), di = its frame, al = the mode: cf set if it was queued. ax..dx changed */
void queue_sprite(void)
{
    Mm1Queued r = mm1_sprite_queue(ds, mm1_obj(ds, si), di, al);
    mm1_queue_regs(&r);
}

/* ---- the frame ---- */

/* end of a frame: draw the queued sprites, step the animation counters, show the frame and
   make the next frame's camera the current one */
void mm1_frame_end(void)
{
    sh_frame_end(mm1_sh_screen(), mm1_sprites_draw, vid_show);
    if (mm1_frame_hook) mm1_frame_hook();           /* the state digest (game/digest.h) */
}

// @lift 3601 near plain=mm1_frame_end
/* ax = the page shown now. ds, si, di kept */
void finish_frame(void)
{
    uint16_t sds = ds, ssi = si, sdi = di;
    mm1_frame_end();
    ax = mm1_screen()->shown.mem;
    ds = sds; si = ssi; di = sdi;
}

/* ---- the start of a stage ---- */

/* the overlay's start position: the column and row (ax, bx) */
static void stage_start(uint16_t *col, uint16_t *row)
{
    ds = SEG_DATA0;
    es = SEG_STAGE_BUF;
    cx = SEG_STAGE_BUF;
    call_far(M16(SEG_CODE0, STAGE_START + 2), V16(STAGE_START), 0);
    *col = ax; *row = bx;
}

/* the driver draws the stage at the camera; ax, bx = the player (as the original has them) */
static void vid_redraw(uint16_t x, uint16_t y)
{
    ax = x; bx = y;
    cx = SEG_CODE0; es = cx;
    call_asm(V16(drv_redraw));
}

/* put the player at the stage's start (the overlay says where) and the camera on him, and draw
   the stage. refill: the weapons' energy full */
void mm1_player_to_start(int refill)
{
    Mm1Screen *v = mm1_screen();
    if (refill) for (int w = 0; w < 3; w++) weapon_energy(w) = 0x20;
    weapon = 0;
    explode_timer = 0;
    uint16_t col, row;
    stage_start(&col, &row);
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

// @lift 3679 near plain=mm1_player_to_start
/* al != 0: the weapons refilled. Leaves ds = data segment, es = code segment (and what the
   driver leaves) */
void place_player_at_start(void)
{
    mm1_player_to_start(al != 0);
}

/* ---- sound ---- */

#define sound_list(n)   V16(0x0246 + 2 * (n))      /* sound n: its speaker divisors */

/* start sound effect n on the PC speaker, if the sound is on and there is such a sound
   (up to SND_LAST). 1 if it started */
int mm1_sound_start(uint16_t n)
{
    return sh_sound_start(&mm1_sound, n);
}

/* the registers play_sound leaves for sound n: ax = n, or if it started, ah = the high byte
   of its divisors' address and al = port 61h; zf = the sound is off */
void mm1_sound_regs(uint16_t n)
{
    ax = n;
    set_cf(0); set_zf(!sound_on);
    if (sound_on && n <= SND_LAST) ax = (uint16_t)((sound_list(n) & 0xFF00) | inb(0x61));
}

// @lift 3747 far plain=mm1_sound_start
/* ax = the sound. bx kept */
void play_sound(void)
{
    uint16_t n = ax;
    mm1_sound_start(n);
    mm1_sound_regs(n);
}
