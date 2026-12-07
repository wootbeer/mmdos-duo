/* leftovers.c - Mega Man (MM1): the registers the game's routines leave, from their plain
 * results: what queue_sprite, the scans, move_object_x and _y and play_sound leave. The rig's
 * wrappers leave them (the verifier compares them), and the overlays, register code in both
 * builds (overlay.h), call the game's routines through helpers that leave them too: so this
 * file is register code in both builds (GAME_MACHINE). The same for collide_with_player, whose
 * registers reach the game's memory through the overlays (the boss's place at a stage's end). */
#define GAME_MACHINE
#include "stage_play.h"

#define sound_list(n)   V16(0x0246 + 2 * (n))      /* sound n: its speaker divisors */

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

/* the registers a scan leaves (down a column: cf from the last step's add) */
void mm1_scan_regs(Mm1Scan s, int column)
{
    dl = s.flags; dh = s.damage; bx = s.last; di = s.end; cx = 0;
    al = mm1_tiles()->flags[s.last];
    set_cf(column && s.end < map_width); set_zf(s.end == 0);
}

/* the registers move_object_x leaves for move m of an object with these phys bits: see below */
void mm1_move_x_regs(const Mm1Move *m, uint8_t phys)
{
    al = phys;
    if (!m->ladder) {
        ah = m->attr;
        if (m->slowed) al &= ~PHYS_CONVEYORS;       /* its friction code clears it */
    }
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

/* the registers move_object_y leaves for move m of an object with these phys bits (ah, the
   pull, kept unless it stopped): see below */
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
    bx = m->edge;
    if (m->stopped) {
        ax = (uint16_t)m->move;
        if (m->dir > 0) bx = (uint16_t)((m->edge + m->want) & 0xF);
    }
    dl = m->hit;
    set_cf(0); set_zf(dl == 0);
}

/* the registers play_sound leaves for sound n: ax = n, or if it started, ah = the high byte
   of its divisors' address and al = port 61h; zf = the sound is off */
void mm1_sound_regs(uint16_t n)
{
    ax = n;
    set_cf(0); set_zf(!sound_on);
    if (sound_on && n <= SND_LAST) ax = (uint16_t)((sound_list(n) & 0xFF00) | inb(0x61));
}

/* an object's box in the code segment (its frame's box at its place) */
static Mm1Box obj_box(const Mm1Obj *o)
{
    const Mm1Frame *f = mm1_obj_frame(SEG_CODE0, o);
    return (Mm1Box){ (uint16_t)(o->x + f->left), (uint16_t)(o->x + f->right),
                     (uint16_t)(o->y + f->top), (uint16_t)(o->y + f->bottom) };
}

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
