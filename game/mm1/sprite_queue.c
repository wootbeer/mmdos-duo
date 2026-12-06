/* sprite_queue.c - Mega Man (MM1): the sprites queued for a frame, the end of a frame, the
 * player's start position and starting a sound.
 *
 * Plain C (docs/CONVERTING.md): the work of each routine is a function with parameters and a
 * result; the @lift function after it is the routine for register code. All of these are
 * reached by register code (the overlays, the screens, the main loop), so the wrappers are exact.
 * The video driver and the overlay are still register code: the small vid_* and stage_* helpers
 * call them with their inputs in the registers. */
#include "stage_play.h"
#include "../digest.h"

/* ---- the register code this file calls ---- */

/* the driver draws sprite queue entry off */
static void vid_draw_sprite(uint16_t off)
{
    bx = off;
    call_asm(VID_DRAW_SPRITE);
}

/* the driver shows the frame drawn: the page to draw the next one into (bx) */
static uint16_t vid_present(void)
{
    ax = SEG_DATA0; ds = ax;                        /* as the original has them */
    call_asm(VID_PRESENT);
    return bx;
}

/* ---- the queue ---- */

/* draw every queued sprite (list A, the single slot, list B) and empty the queue. The driver
   is register code: ds, es, si, di are kept around it, as the original pushes them */
void mm1_sprites_draw(void)
{
    uint16_t sds = ds, ses = es, ssi = si, sdi = di;
    Mm1SpriteQueue *q = mm1_sprq();
    for (uint16_t off = SPRQ_A; off < q->back_end; off += SPRQ_SIZE) vid_draw_sprite(off);
    q->back_end = SPRQ_A;
    if (q->one_used) vid_draw_sprite(SPRQ_ONE);
    q->one_used = 0;
    for (uint16_t off = SPRQ_B; off < q->front_end; off += SPRQ_SIZE) vid_draw_sprite(off);
    q->front_end = SPRQ_B;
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
    Mm1Queued r = { 0 };
    Mm1SpriteQueue *q = mm1_sprq();
    const Mm1Frame *f = mm1_frame(seg, frame);
    const Mm1SpriteData *d = (const Mm1SpriteData *)&cpu.memory[LIN(f->data_seg, f->data)];
    r.mode = mode; r.facing = o->facing;
    r.width = f->width;
    uint16_t x = (uint16_t)f->spr_x;
    if (o->facing & 0x80) x = (uint16_t)-(x + r.width);    /* facing left: mirrored */
    r.left = (uint16_t)(x + o->x);
    r.top = (uint16_t)(f->spr_y + o->y);
    if (mode & QUEUE_ONE) r.slot = SPRQ_ONE;
    else {
        r.slot = (mode & QUEUE_BACK) ? q->back_end : q->front_end;
        r.limit = (mode & QUEUE_BACK) ? SPRQ_A_LAST : SPRQ_B_LAST;
        if (r.slot > r.limit) return r;             /* the list is full */
    }
    Mm1Sprite *s = mm1_sprite_at(r.slot);
    s->mode = mode; s->facing = o->facing;
    r.sx = scroll_x & 0xFFF0; r.sy = scroll_y & 0xFFF0;
    /* the original adds the rows with the width's high byte (bh) above them */
    r.tall = (uint16_t)((r.width & 0xFF00) | d->rows);
    r.got = QS_RIGHT;  if (r.left > r.sx + 0x14F) return r;          /* off the screen */
    r.got = QS_LEFT;   if ((uint16_t)(r.left + r.width) <= r.sx) return r;
    r.got = QS_BELOW;  if (r.top > r.sy + 0xCF) return r;
    r.got = QS_ABOVE;  if ((uint16_t)(r.top + r.tall) <= r.sy) return r;
    r.got = QS_QUEUED;
    s->units = d->units; s->all_units = d->units;
    s->rows = d->rows; s->all_rows = d->rows;
    s->size = d->size;
    uint16_t line = (uint16_t)(r.top - r.sy);
    if (line & 0x8000) {                            /* starts above the screen: rows cut off */
        r.skip = (uint16_t)-line;
        s->rows -= (uint8_t)r.skip;
        line = 0;
    }
    r.line = line;
    r.rows = s->rows;
    if ((int16_t)(s->rows + line) > 0xD0) s->rows -= (uint8_t)(s->rows + line - 0xD0);   /* runs off the bottom */
    s->x = r.left;
    s->line = (uint16_t)(line << 1);
    s->skip = r.skip;
    s->data = (uint16_t)(f->data + sizeof(Mm1SpriteData));
    s->data_seg = f->data_seg;
    if (s->mode & QUEUE_ONE) {
        s->mode &= 0x3F;
        r.one_was = q->one_used++;
    } else if (s->mode & QUEUE_BACK) {
        s->mode &= 0x7F;
        q->back_end = (uint16_t)(r.slot + SPRQ_SIZE);
    } else q->front_end = (uint16_t)(r.slot + SPRQ_SIZE);
    return r;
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
        ax = (uint16_t)(r->rows + r->line - 0xD0);
        bx = (uint16_t)(r->line << 1);
        dx = r->skip;
        if (r->mode & QUEUE_ONE) qs_inc8(r->one_was);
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
    Mm1Screen *v = mm1_screen();
    mm1_sprites_draw();
    v->tick++;
    /* four counters, each counting 2,1,0 and stepping the next one when it wraps */
    for (int i = 0; i < 4; i++) {
        if (!(--v->phase[i] & 0x80)) break;
        v->phase[i] = 2;
    }
    uint16_t page = vid_present();
    v->shown.x = v->back.x; v->shown.fine_x = v->back.fine_x; v->shown.col = v->back.col;
    v->shown.y = v->back.y; v->shown.fine_y = v->back.fine_y; v->shown.row = v->back.row;
    v->shown.map_at = v->back.map_at;
    v->shown.mem = v->back.mem;                     /* the page drawn is shown */
    v->back.mem = page;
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
static void vid_show_stage(uint16_t x, uint16_t y)
{
    ax = x; bx = y;
    cx = SEG_CODE0; es = cx;
    call_asm(VID_SHOW_STAGE);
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
    vid_show_stage(p->x, p->y);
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
    if (!sound_on || n > SND_LAST) return 0;
    sound_ptr = sound_list(n);                      /* the timer interrupt plays them */
    outb(0x61, inb(0x61) | 3);                      /* speaker on, driven by the timer */
    set_if(1);
    return 1;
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
