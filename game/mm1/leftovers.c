/* leftovers.c - Mega Man (MM1): the registers the game's routines leave, from their plain
 * results: what queue_sprite, the scans, move_object_x and _y, play_sound and collide_with_player
 * leave. The rig's wrappers leave them (the verifier compares them), and so do the overlays'
 * helpers that call the game's routines (overlay.h): the *_regs, the rig's alone (GAME_LIFT).
 *
 * A few of these reach the game's memory through the overlays' own code, in both builds: what
 * the routines leave in ah and bx (the boss's place when the intro or Wily's stage ends,
 * overlay.h: OvlLeft), and queue_sprite's flags and ah (DYNA's rocks and jets collide with what
 * ah holds). So those are plain functions of the results (mm1_queue_ax ...), which the client
 * uses as they are and the *_regs set the registers from. */
#include "stage_play.h"

#define sound_list(n)   V16(0x0246 + 2 * (n))      /* sound n: its speaker divisors */

/* ---- the arithmetic flags (CF PF AF ZF SF OF) of a word cmp/sub or add, or a byte inc, as
   the x86 sets them ---- */
#define ARITH_FLAGS     (F_CF | F_PF | F_AF | F_ZF | F_SF | F_OF)

static uint16_t flag_if(uint16_t f, int on) { return on ? f : 0; }
static uint16_t flags_szp(uint16_t r, uint16_t sign)
{
    uint8_t p = (uint8_t)r;
    p ^= p >> 4; p ^= p >> 2; p ^= p >> 1;
    return (uint16_t)(flag_if(F_ZF, (r & (sign | (sign - 1))) == 0) | flag_if(F_SF, r & sign) | flag_if(F_PF, !(p & 1)));
}
static uint16_t flags_cmp_w(uint16_t a, uint16_t b)
{
    uint16_t r = a - b;
    return (uint16_t)(flag_if(F_CF, b > a) | flag_if(F_OF, (a ^ b) & (a ^ r) & 0x8000)
                      | flag_if(F_AF, (a ^ b ^ r) & 0x10) | flags_szp(r, 0x8000));
}
static uint16_t flags_add_w(uint16_t a, uint16_t b)
{
    uint16_t r = a + b;
    return (uint16_t)(flag_if(F_CF, r < a) | flag_if(F_OF, ~(a ^ b) & (a ^ r) & 0x8000)
                      | flag_if(F_AF, (a ^ b ^ r) & 0x10) | flags_szp(r, 0x8000));
}
static uint16_t flags_inc8(uint8_t a)               /* inc byte (cf kept) */
{
    uint8_t r = a + 1;
    return (uint16_t)(flag_if(F_OF, r == 0x80) | flag_if(F_AF, (r & 0x0F) == 0) | flags_szp(r, 0x80));
}

/* ---- queue_sprite: ax..dx are its working values where it stopped ---- */

uint16_t mm1_queue_ax(const Mm1Queued *r)
{
    switch (r->got) {
    case QS_FULL: return (uint16_t)(r->facing << 8 | r->mode);
    case QS_RIGHT: return (uint16_t)(r->sx + 0x14F);
    case QS_LEFT: return r->sx;
    case QS_BELOW: return (uint16_t)(r->sy + 0xCF);
    case QS_ABOVE: return r->sy;
    default: return r->over;
    }
}

uint16_t mm1_queue_bx(const Mm1Queued *r)
{
    switch (r->got) {
    case QS_BELOW: case QS_ABOVE: return r->tall;
    case QS_QUEUED: return (uint16_t)(r->line << 1);
    default: return r->width;
    }
}

/* the flags of its last compare (some callers keep them with pushf); cf set if it was queued */
uint16_t mm1_queue_flags(const Mm1Queued *r)
{
    switch (r->got) {
    case QS_FULL: return flags_cmp_w(r->slot, r->limit) & ~F_CF;
    case QS_RIGHT: return flags_cmp_w(r->left, (uint16_t)(r->sx + 0x14F)) & ~F_CF;
    case QS_LEFT: return flags_cmp_w((uint16_t)(r->left + r->width), r->sx) & ~F_CF;
    case QS_BELOW: return flags_cmp_w(r->top, (uint16_t)(r->sy + 0xCF)) & ~F_CF;
    case QS_ABOVE: return flags_cmp_w((uint16_t)(r->top + r->tall), r->sy) & ~F_CF;
    default:
        if (r->mode & QUEUE_ONE) return flags_inc8(r->top_was) | F_CF;
        return flags_add_w(r->slot, SPRQ_SIZE) | F_CF;
    }
}

#if GAME_LIFT
/* the registers and flags queue_sprite leaves, from how it went */
void mm1_queue_regs(const Mm1Queued *r)
{
    ax = mm1_queue_ax(r);
    bx = mm1_queue_bx(r); cx = r->left; dx = r->top;
    switch (r->got) {
    case QS_LEFT: cx = (uint16_t)(r->left + r->width); break;
    case QS_ABOVE: dx = (uint16_t)(r->top + r->tall); break;
    case QS_QUEUED: dx = r->skip; break;
    default: break;
    }
    cpu.flags = (uint16_t)((cpu.flags & ~ARITH_FLAGS) | mm1_queue_flags(r));
}

#endif /* GAME_LIFT */

/* ---- the scans, move_object_x and _y ---- */

#if GAME_LIFT
/* the registers a scan leaves (down a column: cf from the last step's add) */
void mm1_scan_regs(Mm1Scan s, int column)
{
    dl = s.flags; dh = s.damage; bx = s.last; di = s.end; cx = 0;
    al = mm1_tiles()->flags[s.last];
    set_cf(column && s.end < map_width); set_zf(s.end == 0);
}

#endif /* GAME_LIFT */

/* what move_object_x leaves in ah (given what was there before: kept on a ladder) and bx */
uint8_t mm1_move_x_ah(const Mm1Move *m, uint8_t was)
{
    return m->ladder ? was : m->attr;
}

uint16_t mm1_move_x_bx(const Mm1Move *m)
{
    return m->dir ? m->scan.last : m->box;
}

#if GAME_LIFT
/* the registers move_object_x leaves for move m of an object with these phys bits */
void mm1_move_x_regs(const Mm1Move *m, uint8_t phys)
{
    al = phys;
    ah = mm1_move_x_ah(m, ah);
    if (!m->ladder && m->slowed) al &= ~PHYS_CONVEYORS;     /* its friction code clears it */
    if (!m->dir) {
        dx = 0; di = m->frame; bx = m->box; cx = 0;
        set_cf(0); set_zf(1);
        return;
    }
    mm1_scan_regs(m->scan, 1);
    cx = (uint16_t)m->move;
    dl = m->hit;
    if (!m->stopped) { di = m->edge; set_cf(0); set_zf(1); }
    else { di = (uint16_t)m->move; set_cf(m->dir < 0 && m->move != 0); set_zf(m->move == 0); }
}

#endif /* GAME_LIFT */

/* what move_object_y leaves in ah (the pull, kept unless it stopped) and bx */
uint8_t mm1_move_y_ah(const Mm1Move *m, uint8_t was)
{
    return m->dir && m->stopped ? (uint8_t)((uint16_t)m->move >> 8) : was;
}

uint16_t mm1_move_y_bx(const Mm1Move *m)
{
    if (!m->dir) return m->frame;
    if (m->stopped && m->dir > 0) return (uint16_t)((m->edge + m->want) & 0xF);
    return m->edge;
}

#if GAME_LIFT
/* the registers move_object_y leaves for move m of an object with these phys bits (ah, the
   pull, kept unless it stopped) */
void mm1_move_y_regs(const Mm1Move *m, uint8_t phys)
{
    al = phys;
    if (!m->dir) {
        dx = 0; bx = m->frame; cx = 0; di = m->box;
        set_cf(0); set_zf(1);
        return;
    }
    mm1_scan_regs(m->scan, 0);
    cx = (uint16_t)m->move;
    bx = mm1_move_y_bx(m);
    if (m->stopped) ax = (uint16_t)m->move;
    dl = m->hit;
    set_cf(0); set_zf(dl == 0);
}

#endif /* GAME_LIFT */

/* ---- play_sound ---- */

/* what play_sound leaves in ah for sound n: n's high byte, or if it started (sounds on) the
   high byte of its divisors' address */
uint8_t mm1_sound_ah(uint16_t n)
{
    return (uint8_t)((sound_on && n <= SND_LAST ? sound_list(n) : n) >> 8);
}

#if GAME_LIFT
/* the registers play_sound leaves for sound n: ax = n, or if it started, ah = the high byte
   of its divisors' address and al = port 61h; zf = the sound is off */
void mm1_sound_regs(uint16_t n)
{
    ax = n;
    set_cf(0); set_zf(!sound_on);
    if (sound_on && n <= SND_LAST) ax = (uint16_t)((sound_list(n) & 0xFF00) | inb(0x61));
}

#endif /* GAME_LIFT */

/* ---- collide_with_player ---- */

/* an object's box in the code segment (its frame's box at its place) */
static Mm1Box obj_box(const Mm1Obj *o)
{
    const Mm1Frame *f = mm1_obj_frame(SEG_CODE0, o);
    return (Mm1Box){ (uint16_t)(o->x + f->left), (uint16_t)(o->x + f->right),
                     (uint16_t)(o->y + f->top), (uint16_t)(o->y + f->bottom) };
}

/* what collide_with_player leaves in ah for what touch t did: the kind; the high byte of the
   player's box's left if his part got that far, or the sound's; with shots, the weapon */
uint8_t mm1_collide_ah(const Mm1Touch *t)
{
    uint8_t a = t->kind;
    if (t->player != TOUCH_NONE) {
        a = (uint8_t)(obj_box(mm1_player()).left >> 8);
        if (t->player == TOUCH_TAKEN) return mm1_sound_ah(SND_ITEM);
        if (t->player == TOUCH_HURT) a = mm1_sound_ah(SND_HURT);
    }
    return t->kind & 0x80 ? (uint8_t)weapon : a;
}

/* and in bx: the code segment, or the right of the last box it looked at (the player's, the
   last shot's that touched) */
uint16_t mm1_collide_bx(const Mm1Touch *t)
{
    uint16_t b = SEG_CODE0;
    if (t->player != TOUCH_NONE) b = obj_box(mm1_player()).right;
    if (t->player == TOUCH_TAKEN || !(t->kind & 0x80)) return b;
    if (t->last_shot >= 0) b = obj_box(mm1_shot(t->last_shot)).right;
    return b;
}

#if GAME_LIFT
/* the registers the original's box code leaves */
static void box_regs(Mm1Box b, const Mm1Obj *o)
{
    ax = b.left; bx = b.right; cx = b.top; dx = b.bottom; di = o->frame;
}

/* the registers collide_with_player leaves for what touch t did: its arguments, es = data
   segment, bx = code segment, si = the player; the player's box (and the sound) if his part got
   that far; with shots, si past the last piece, the box of the last shot that touched (and its
   sound), ah = the weapon. cl = the result. ds is the caller's */
void mm1_collide_regs(const Mm1Touch *t)
{
    al = t->damage; ah = t->kind;
    cx = t->box.left; dx = t->box.right; si = t->box.top; di = t->box.bottom;
    es = SEG_DATA0; bx = SEG_CODE0;
    si = PLAYER;
    if (t->player != TOUCH_NONE) {
        box_regs(obj_box(mm1_player()), mm1_player());
        if (t->player == TOUCH_TAKEN) mm1_sound_regs(SND_ITEM);
        if (t->player == TOUCH_HURT) { mm1_sound_regs(SND_HURT); al = t->damage; }
    }
    if (t->player == TOUCH_TAKEN) { cl = 1; return; }
    cl = 0;
    if (!(t->kind & 0x80)) { set_cf(0); set_zf(1); return; }   /* shots cannot hit it */
    si = (uint16_t)(SHOT0 + (SHOT_COUNT + BLAST_PIECES - 1) * OBJ_SIZE);
    if (t->last_shot >= 0) {
        const Mm1Obj *s = mm1_shot(t->last_shot);
        box_regs(obj_box(s), s);
        if (t->last_hit) mm1_sound_regs(SND_HIT_ENEMY);
    }
    set_cf(0); set_zf(0);
    cl = t->result;
    ah = (uint8_t)weapon;
}
#endif /* GAME_LIFT */
