/* overlay_enemies.c - Mega Man (MM1): enemies the stage overlays share. Wily's stage (WILEY.BIN)
 * has copies of enemies from the others and the three bosses again, the same code with its own
 * addresses and frames; these take them.
 *
 * Plain C (overlay.h, docs/CONVERTING.md): objects are Mm1Objs, the game's routines are called
 * through the ovl_* helpers, and the bosses say when they are beaten (OvlFrame). What the
 * original leaves in the registers (which reaches the rig's checked entries) is left in REGS
 * lines, and in ah and bx (which reach the game: OvlLeft) by ovl_leaves_*, marked "(as the
 * original leaves it)". */
#include "overlay.h"

#define SND_BOMB        5               /* the carrier's bomb bursts */
#define WAVE_FRAME      0x0140          /* Sonicman's waves without a table: 140h-176h */
#define WAVE_FRAME_LAST 0x0176
#define BAR_SONICMAN    0x0D            /* the bosses' bar colours */
#define BAR_VOLTMAN     0x07
#define BAR_DYNAMAN     0x09

/* ---- what the bosses share ---- */

/* boss o faces the player. es is left at the player's segment (les), as the original */
static void face_player(Mm1Obj *o)
{
    o->facing = ovl_player()->x > o->x ? 0 : 0xFF;
    REGS(es = ovl_header()->player.seg);
}

/* a boss beaten in Wily's stage bursts; then door tile `tile` goes to pending (the way opens) */
static void rematch_burst(Mm1Obj *o, uint16_t pending, uint8_t tile)
{
    if ((int8_t)--o->timer < 0) {
        o->flags &= ~OBJ_ACTIVE;
        C16(pending) = tile;
    } else if (parity_even(o->timer)) o->frame -= FRAME_SIZE;
}

/* a boss beaten in his own stage: gone, and the enemies' frame is over, where he was (cf, ax,
   bx) */
static OvlFrame boss_gone(Mm1Obj *o)
{
    o->flags &= ~OBJ_ACTIVE;
    REGS(set_zf(o->flags == 0));
    ovl_leaves_ax(o->x);
    ovl_leaves_bx(o->y);
    REGS(set_cf(1));
    return (OvlFrame){ 1, o->x, o->y };
}

/* the enemies' frame goes on (cf clear) */
static OvlFrame boss_not_gone(void)
{
    REGS(set_cf(0));
    return (OvlFrame){ 0, 0, 0 };
}

/* an explosion piece takes units from boss o: 1 if he is beaten */
static int boss_blast(Mm1Obj *o, uint8_t units)
{
    int8_t e = (int8_t)o->energy;
    o->energy -= units;
    return e <= (int8_t)units;
}

/* the units a boss loses to a shot of the buster, of Sonic, of Volt and Dyna, and whether it
   hurts him at all */
typedef struct { uint8_t units[3], hurts[3]; } BossDamage;

/* boss o takes n shots of weapon arm: 1 if he is beaten. The original counts the weapon down
   in ah to choose the units (al), and the shots in cx: they are left so */
static int boss_shot(Mm1Obj *o, uint8_t n, uint8_t arm, const BossDamage *t)
{
    int k = arm == W_BUSTER ? 0 : arm == W_SONIC ? 1 : 2;
    ovl_leaves_ah(arm == W_BUSTER ? 0xFF : (uint8_t)(arm - 2));
    REGS(ch = 0; al = t->units[k]);
    if (!t->hurts[k]) return 0;
    int beaten = 0;
    uint8_t left = n;
    for (;;) {
        int8_t e = (int8_t)o->energy;
        o->energy -= t->units[k];
        if (e <= (int8_t)t->units[k]) { beaten = 1; break; }
        if (--left == 0) break;
    }
    REGS(cl = left);
    return beaten;
}

int ovl_hit_sonic_kills_obj(Mm1Obj *o, OvlHit h)
{
    if (h.hits == 0) return 0;
    if (h.hits & HIT_BLAST) return 1;
    REGS(ch = 0);
    uint8_t arm = (uint8_t)(h.arm - 1);             /* (counted down in ah, as the original leaves it) */
    ovl_leaves_ah(arm);
    if (!(arm & 0x80)) {                            /* Sonic destroys it, Volt and Dyna nothing */
        ovl_leaves_ah(--arm);
        return (arm & 0x80) != 0;
    }
    int beaten = 0;
    uint8_t left = h.hits;
    for (;;) {                                      /* the buster: a unit a hit */
        if ((int8_t)o->energy-- <= 1) { beaten = 1; break; }
        if (--left == 0) break;
    }
    REGS(cl = left);
    return beaten;
}

/* ---- the swingers and the droppers ---- */

void ovl_swingers(const OvlDrops *d, uint16_t first, uint16_t last, uint16_t frame)
{
    OvlSaved s = ovl_enter();
    for (Mm1Obj *o = ovl_obj(first); o <= ovl_obj(last); o++) {
        if (!(o->flags & OBJ_ACTIVE)) continue;
        ovl_queue(o, o->frame, QUEUE_BACK);
        if (ovl_frozen(d)) continue;
        if (o->energy == 0) {
            if (ovl_burst(d, o) && (o->flags & OBJ_AGAIN)) {     /* it comes back */
                o->flags |= OBJ_ACTIVE;
                o->x += o->var[0];
                ovl_leaves_ax(o->var[0]);           /* (as the original leaves it) */
                o->energy = 1;
            }
            continue;
        }
        o->frame = ++o->anim & 1 ? frame + FRAME_SIZE : frame;
        o->vx += (int16_t)o->var[1];
        if (o->vx >= 10 || o->vx <= -10) o->var[1] = (uint16_t)-o->var[1];
        o->vy += (int16_t)o->var[3];
        if (o->vy >= 10 || o->vy <= -10) o->var[3] = (uint16_t)-o->var[3];
        o->x += (uint16_t)(o->vx + (ovl_player()->x <= o->x ? -2 : 2));
        o->y += (uint16_t)o->vy;
        if (ovl_collide_obj(o, HIT_SHOTS).hits) ovl_beaten(o);
    }
    ovl_loop_end(first, last);
    ovl_leave(s);
}

void ovl_droppers(const OvlDrops *d, uint16_t first, uint16_t last, uint16_t frame)
{
    OvlSaved s = ovl_enter();
    for (Mm1Obj *o = ovl_obj(first); o <= ovl_obj(last); o++) {
        if (!(o->flags & OBJ_ACTIVE)) continue;
        ovl_queue(o, o->frame, QUEUE_BACK);
        if (ovl_frozen(d)) continue;
        if (o->energy == 0) { ovl_burst(d, o); continue; }
        if (o->y < o->var[2]) o->y += 8;            /* falling to its floor */
        else {                                      /* walking */
            o->frame = ++o->anim & 4 ? frame + FRAME_SIZE : frame;
            Mm1Move m = ovl_move_x(o, (o->facing & 0x80) ? -4 : 4);
            o->x += m.move;
            if (m.hit) o->facing = ~o->facing;
        }
        if (ovl_collide_obj(o, HIT_SHOTS).hits) ovl_beaten(o);
    }
    ovl_loop_end(first, last);
    ovl_leave(s);
}

/* ---- the carrier ---- */

/* the bomb (b, three pieces after it) bursts where it landed: it and the pieces fly up and apart */
static void bomb_bursts(const OvlCarrier *c, Mm1Obj *b)
{
    static const int16_t vx[4] = { -8, -2, 2, 8 };
    for (int k = 0; k < 4; k++) {
        Mm1Obj *p = b + k;
        p->flags |= OBJ_ACTIVE;
        p->damage = 1;
        p->frame = (uint16_t)(c->frame_bomb + (k + 1) * FRAME_SIZE);
        p->x = b->x;
        p->y = b->y;
        p->vx = vx[k];
        p->vy = -0x0F;
    }
    ovl_leaves_bx(b->y);                            /* (as the original leaves it) */
    ovl_sound(SND_BOMB);
    sh_sound_at(SND_BOMB, b->x);
}

/* the bomb and its pieces: 1 if the bomb burst (the rest are not moved this frame) */
static int carrier_bomb(const OvlDrops *d, const OvlCarrier *c)
{
    for (Mm1Obj *p = ovl_obj(c->bomb); p <= ovl_obj(c->bomb) + 3; p++) {
        if (!(p->flags & OBJ_ACTIVE)) continue;
        ovl_queue(p, p->frame, QUEUE_OPAQUE);
        if (ovl_frozen(d)) continue;
        p->x += (uint16_t)p->vx;
        if (p->vy == 0) {                           /* carried */
            Mm1Obj *pl = ovl_player();
            if ((pl->x & 0xFF80) == (p->x & 0xFF80)) {  /* over the player: it falls */
                p->vy++;
                p->vx = 0;
            }
            ovl_leaves_ax(pl->x & 0xFF80);          /* (as the original leaves them) */
            ovl_leaves_bx(p->x & 0xFF80);
            REGS(es = ovl_header()->player.seg; cx = 0);
            continue;
        }
        if (p->frame != c->frame_bomb) {            /* a piece: spinning */
            p->frame += FRAME_SIZE;
            if (p->frame > c->frame_bomb + 4 * FRAME_SIZE) p->frame = c->frame_bomb + FRAME_SIZE;
        }
        Mm1Move m = ovl_move_y(p, 0, 0, PULL_JUMP);
        p->y += m.move;
        if (m.hit == 0) {
            ovl_collide_obj(p, 0);
            continue;
        }
        if (p->frame != c->frame_bomb) {            /* a piece has landed: gone */
            p->flags &= ~OBJ_ACTIVE;
            continue;
        }
        bomb_bursts(c, ovl_obj(c->bomb));
        return 1;
    }
    return 0;
}

/* the carrier flies: gone A0h past the player (the screen's half; Widescreen "Wide": and the
   view's extension); the buster takes a unit a hit, Sonic and explosions destroy it, and let its
   bomb fall */
static void carrier_flies(const OvlDrops *d, const OvlCarrier *c, Mm1Obj *o)
{
    REGS(si = c->carrier);                      /* (as the original has it) */
    if (!(o->flags & OBJ_ACTIVE)) return;
    ovl_queue(o, o->frame, QUEUE_OPAQUE);
    if (ovl_frozen(d)) return;
    if (o->energy == 0) { ovl_burst(d, o); return; }
    o->frame = ++o->anim & 1 ? c->frame_carrier : c->frame_carrier + FRAME_SIZE;
    o->x += (uint16_t)o->vx;
    uint16_t x = ovl_player()->x, past = (uint16_t)(0xA0 + mm1_view_extra());
    int ahead;
    if (o->vx < 0) {                                /* flying left */
        x -= past;
        if (x & 0x8000) x = 0;
        ahead = x < o->x;
    } else {
        x += past;
        ahead = x > o->x;
    }
    if (!ahead) {                                   /* far enough past the player: gone */
        o->flags &= ~OBJ_ACTIVE;
        ovl_leaves_ax((uint16_t)o->vx);             /* (as the original leaves them) */
        ovl_leaves_bx(ovl_header()->player.off);
        REGS(cx = x; es = ovl_header()->player.seg);
        return;
    }
    if (!ovl_hit_sonic_kills_obj(o, ovl_collide_obj(o, HIT_SHOTS | HIT_THROUGH))) return;
    ovl_beaten(o);
    Mm1Obj *b = ovl_obj(c->bomb);
    if (b->vy == 0) {                               /* its bomb falls */
        b->vy++;
        b->vx = 0;
    }
}

void ovl_carrier(const OvlDrops *d, const OvlCarrier *c)
{
    OvlSaved s = ovl_enter();
    Mm1Obj *o = ovl_obj(c->carrier), *b = ovl_obj(c->bomb);
    carrier_bomb(d, c);
    carrier_flies(d, c, o);
    uint8_t all = o->flags;
    for (int k = 0; k < 4; k++) all |= b[k].flags;
    REGS(al = all);                             /* (as the original leaves it) */
    if (!(all & OBJ_ACTIVE) && (o->flags & OBJ_AGAIN)) {     /* all gone: it comes again */
        Mm1Obj *pl = ovl_player();
        o->flags |= OBJ_ACTIVE;
        b->flags |= OBJ_ACTIVE;
        b->damage = 4;
        b->frame = c->frame_bomb;
        o->energy = 2;
        uint16_t x = (uint16_t)(pl->x + o->var[1]);
        if (x & 0x8000) x = 0;
        o->x = x;
        b->x = x;
        o->y = (uint16_t)(pl->y - 0x38);
        b->y = (uint16_t)(o->y + 0x0C);
        b->vx = o->vx;
        b->vy = 0;
        ovl_leaves_ax((uint16_t)o->vx);             /* (as the original leaves them) */
        ovl_leaves_bx(ovl_header()->player.off);
        REGS(es = ovl_header()->player.seg);
    }
    ovl_leave(s);
}

/* ---- the vents ---- */

/* vent o throws three shots, into the first lot of slots that is free: up, and up to either
   side; a sound if the vent is on screen */
static void vent_throws(const OvlVents *v, Mm1Obj *o, int on_screen)
{
    static const struct { int16_t at_x, at_y, vx, vy; } shot[3] = { { 0, -0x0E, 0, -0x0F }, { -8, -0x0A, -2, -0x0E }, { 8, -0x0A, 2, -0x0E } };
    Mm1Obj *s = ovl_obj(v->shots);
    if ((s[0].flags | s[1].flags | s[2].flags) & OBJ_ACTIVE) {
        s += 3;
        if ((s[0].flags | s[1].flags | s[2].flags) & OBJ_ACTIVE) return;
    }
    for (int k = 0; k < 3; k++) {
        s[k].x = (uint16_t)(o->x + shot[k].at_x);
        s[k].y = (uint16_t)(o->y + shot[k].at_y);
        s[k].vx = shot[k].vx;
        s[k].vy = shot[k].vy;
        s[k].frame = v->frame_shot;
        s[k].damage = 2;
        s[k].flags |= OBJ_ACTIVE;
    }
    if (on_screen) {
        ovl_sound(SND_THROW);
        sh_sound_at(SND_THROW, o->x);
    }
}

void ovl_vents(const OvlDrops *d, const OvlVents *v)
{
    OvlSaved s = ovl_enter();
    for (Mm1Obj *o = ovl_obj(v->first); o <= ovl_obj(v->last); o++) {
        if (!(o->flags & OBJ_ACTIVE)) {             /* gone: it comes again when its wait is over */
            if (!(o->flags & OBJ_AGAIN) || --o->count != 0) continue;
            o->flags |= OBJ_ACTIVE;
            o->frame = v->frame;
        }
        Mm1Queued q = ovl_queue(o, o->frame, QUEUE_FRONT);
        if (ovl_frozen(d)) continue;
        REGS(cx = cpu.flags | 0xF002);          /* (pushf, pop cx: the flags stay in cx) */
        uint16_t frame = o->frame + FRAME_SIZE;     /* growing */
        ovl_leaves_ax(frame);                       /* (as the original leaves it) */
        if (frame > v->frame + 3 * FRAME_SIZE) {    /* it has thrown: gone for a while */
            o->flags &= ~OBJ_ACTIVE;
            o->count = v->again;
            continue;
        }
        o->frame = frame;
        if (frame == v->frame + 3 * FRAME_SIZE) vent_throws(v, o, q.got == QS_QUEUED);
    }
    for (Mm1Obj *o = ovl_obj(v->shots); o <= ovl_obj(v->shots) + 5; o++) {
        if (!(o->flags & OBJ_ACTIVE)) continue;
        if (ovl_queue(o, o->frame, QUEUE_BACK | QUEUE_OPAQUE).got != QS_QUEUED) { o->flags &= ~OBJ_ACTIVE; continue; }
        if (ovl_frozen(d)) continue;
        o->frame = parity_even(++o->anim) ? v->frame_shot + FRAME_SIZE : v->frame_shot;
        o->x += (uint16_t)o->vx;
        Mm1Move m = ovl_move_y(o, 0, 0, PULL_SLOW);
        o->y += m.move;
        if (m.hit) { o->flags &= ~OBJ_ACTIVE; continue; }   /* landed */
        ovl_collide_obj(o, 0);
    }
    ovl_loop_end(v->shots, v->shots + 5 * OBJ_SIZE);
    ovl_leave(s);
}

/* ---- Sonicman ---- */

/* he throws his three waves, from his place, along the way he faces */
static void sonicman_throws(const OvlSonicman *b, Mm1Obj *o)
{
    static const int16_t vx[3] = { 4, 8, 0x10 };
    ovl_sound(SND_THROW);
    sh_sound_at(SND_THROW, o->x);
    o->anim = 0;
    Mm1Obj *w = ovl_obj(b->waves);
    w->count = 0x14;
    w->flags |= OBJ_ACTIVE;
    uint16_t x = o->x, y = (uint16_t)(o->y + 8);
    for (int k = 0; k < 3; k++) {
        if (k == 1) { x += 0x20; y -= 0x10; }
        if (k == 2) y += 6;
        if (!b->wave_frames) w[k].frame = WAVE_FRAME;
        w[k].damage = 4;
        w[k].state = STATE_JUMP;
        w[k].x = x;
        w[k].y = y;
        w[k].vx = vx[k];
        w[k].vy = 0;
    }
    if (o->facing & 0x80) {
        for (int k = 0; k < 3; k++) w[k].vx = -w[k].vx;
        w[1].x -= 0x40;
        w[2].x -= 0x40;
    }
}

/* Sonicman himself: 1 if he is beaten in his own stage */
static int sonicman_moves(const OvlDrops *d, const OvlSonicman *b, Mm1Obj *o)
{
    static const BossDamage damage = { { 1, 2, 2 }, { 1, 0, 1 } };
    face_player(o);
    ovl_queue(o, o->frame, QUEUE_OPAQUE);
    ovl_draw_bar(BAR_BOSS, o->energy, BAR_SONICMAN);
    if (ovl_frozen(d)) return 0;
    if (b->pending && o->energy == 0) {
        rematch_burst(o, b->pending, b->tile);
        return 0;
    }
    o->frame = b->frame_rise;
    if (++o->anim >= 8) o->frame = o->anim & 2 ? b->frame_b : b->frame_a;
    o->y += (uint16_t)o->vy;
    if (o->vy < 0) {                                /* rising: at the top he turns, aiming at the player */
        if (o->y <= b->top) {
            o->vy = -o->vy;
            int16_t aim = (int16_t)(ovl_player()->x - o->x);
            if (aim < 0) aim += 0x1F;
            aim >>= 5;
            o->vx = aim < -4 ? -4 : aim > 4 ? 4 : aim;
        }
    } else {
        o->x += (uint16_t)o->vx;
        if (o->y >= b->bottom) o->vy = -o->vy;
    }
    OvlHit h = ovl_collide_obj(o, HIT_SHOTS | HIT_THROUGH);
    if (h.hits & HIT_BLAST) {
        if (boss_blast(o, 0x10)) goto beaten;
        h.hits &= ~HIT_BLAST;
        REGS(cl = h.hits);                      /* (as the original leaves it) */
    }
    if (h.hits && boss_shot(o, h.hits, h.arm, &damage)) goto beaten;
    return 0;
beaten:
    if (b->pending) {
        ovl_beaten(o);
        return 0;
    }
    return 1;
}

OvlFrame ovl_sonicman(const OvlDrops *d, const OvlSonicman *b)
{
    OvlSaved s = ovl_enter();
    Mm1Obj *o = ovl_obj(b->boss), *w = ovl_obj(b->waves);
    REGS(si = b->boss);                         /* (as the original has it) */
    if (!(o->flags & OBJ_ACTIVE)) { REGS(set_zf(1)); goto done; }
    if (sonicman_moves(d, b, o)) {
        OvlFrame f = boss_gone(o);
        ovl_leave(s);
        return f;
    }
    if (!(w->flags & OBJ_ACTIVE)) {
        if (o->y != b->throw_y) { REGS(set_zf(0)); goto done; }
        sonicman_throws(b, o);
    }
    for (int k = 0; k < 3; k++) {
        uint16_t frame = w[k].frame;
        if (b->wave_frames) w[k].frame = frame = C16(b->wave_frames + (++w[k].anim & 6));
        ovl_queue(&w[k], frame, QUEUE_OPAQUE);
        if (ovl_frozen(d)) continue;
        if (!b->wave_frames && !parity_even(++w[k].anim)) {
            w[k].frame += FRAME_SIZE;
            if (w[k].frame > WAVE_FRAME_LAST) w[k].frame = WAVE_FRAME;
        }
        w[k].x += ovl_move_x(&w[k], w[k].state ? w[k].vx : 0).move;
        w[k].y += ovl_move_y(&w[k], 0, w[k].vy, PULL_SLOW).move;
        ovl_collide_obj(&w[k], HIT_THROUGH);
    }
    ovl_loop_end(b->waves, b->waves + 2 * OBJ_SIZE);
    if (w->state != 0) REGS(set_zf(0));         /* out: they go when their count is out */
    else if ((int8_t)--w->count >= 0) REGS(set_zf(w->count == 0));
    else {
        w->flags &= ~OBJ_ACTIVE;
        REGS(set_zf(w->flags == 0));
    }
done:;
    OvlFrame f = boss_not_gone();
    ovl_leave(s);
    return f;
}

/* ---- Voltman ---- */

/* he throws: his four bolts fly off in the four diagonals, and two shots go to the sides */
static void voltman_throws(const OvlVoltman *b, Mm1Obj *o)
{
    static const int16_t bolt[4][2] = { { 8, -6 }, { -8, -6 }, { 8, 6 }, { -8, 6 } };
    Mm1Obj *sh = ovl_obj(b->shield);
    o->anim = 3;
    o->frame = b->frame_stand + 2 * FRAME_SIZE;
    for (int k = 0; k < 4; k++) {
        sh[k].frame = b->frame_bolt + (k < 2 ? 0 : FRAME_SIZE);
        sh[k].vx = bolt[k][0];
        sh[k].vy = bolt[k][1];
    }
    for (int k = 4; k < 6; k++) {
        sh[k].flags |= OBJ_ACTIVE;
        sh[k].frame = FR_BURST;
        sh[k].x = (uint16_t)(o->x + (k == 4 ? -0x18 : 0x18));
        sh[k].y = o->y;
        sh[k].vx = k == 4 ? -0x0C : 0x0C;
    }
    ovl_sound(SND_THROW);
    sh_sound_at(SND_THROW, o->x);
}

/* the shield of four bolts round him, standing still */
static void voltman_shield(const OvlVoltman *b, Mm1Obj *o)
{
    Mm1Obj *sh = ovl_obj(b->shield);
    for (int k = 0; k < 4; k++) {
        sh[k].flags |= OBJ_ACTIVE;
        sh[k].facing = k & 1 ? 0xFF : 0;
        sh[k].frame = b->frame_bolt + (k < 2 ? 0 : FRAME_SIZE);
        sh[k].x = o->x;
        sh[k].vx = 0;
        sh[k].y = o->y;
        sh[k].vy = 0;
    }
}

/* Voltman himself: 1 if he is beaten in his own stage */
static int voltman_moves(const OvlDrops *d, const OvlVoltman *b, Mm1Obj *o)
{
    static const BossDamage damage = { { 1, 6, 6 }, { 1, 1, 0 } };
    Mm1Obj *sh = ovl_obj(b->shield);
    face_player(o);
    ovl_queue(o, o->frame, QUEUE_OPAQUE);
    ovl_draw_bar(BAR_BOSS, o->energy, BAR_VOLTMAN);
    if (ovl_frozen(d)) return 0;
    if (b->pending && o->energy == 0) {
        rematch_burst(o, b->pending, b->tile);
        return 0;
    }
    if (!(o->state & OVL_IN_AIR)) {                 /* on the ground */
        o->vx = 0;
        if (!((sh[0].flags | sh[1].flags | sh[2].flags | sh[3].flags) & OBJ_ACTIVE)) {   /* no shield: up */
            o->frame = b->frame_stand + FRAME_SIZE;
            o->state = OVL_IN_AIR;
            o->vy = -0x10;
        } else if (sh->vx == 0) {                   /* behind his shield */
            if ((int8_t)--o->anim >= 0) {           /* a jump */
                o->frame = b->frame_stand + FRAME_SIZE;
                o->state = OVL_IN_AIR;
                int16_t vx = (int16_t)((rol16(ovl_rand_next(d->seed), 2) & 2) + 4);
                o->vx = (o->facing & 0x80) ? -vx : vx;
                o->vy = (int16_t)-((rol16(ovl_rand_next(d->seed), 2) & 2) + 0x0E);
            } else {
                o->frame = b->frame_stand;
                if (o->anim <= 0xF5) voltman_throws(b, o);
            }
        }
    } else if (o->count != 0) {                     /* landed: a new shield after a while */
        o->frame = b->frame_stand + FRAME_SIZE;
        if (--o->count != 0) {
            o->frame = b->frame_stand;
            if (o->count == 5) voltman_shield(b, o);
            goto hit;
        }
    }
    o->x += ovl_move_x(o, o->vx).move;
    {
        Mm1Move m = ovl_move_y(o, 0, 0, o->vx ? PULL_JUMP : PULL_SLOW);
        o->y += m.move;
        if (m.hit & TILE_CEILING) o->count = 0x0A;
    }
hit:;
    OvlHit h = ovl_collide_obj(o, HIT_SHOTS);
    if ((sh->flags & OBJ_ACTIVE) && sh->vx == 0) return 0;  /* the shield keeps hits off */
    if (h.hits & HIT_BLAST) {
        if (boss_blast(o, 2)) goto beaten;
        h.hits &= ~HIT_BLAST;
        REGS(cl = h.hits);                      /* (as the original leaves it) */
    }
    if (h.hits && boss_shot(o, h.hits, h.arm, &damage)) goto beaten;
    return 0;
beaten:
    if (b->pending) {
        ovl_beaten(o);
        return 0;
    }
    return 1;
}

/* his bolts and shots: they fly (gone off screen); the shield's bolts stay with him, turning */
static void voltman_shots(const OvlDrops *d, const OvlVoltman *b)
{
    Mm1Obj *o = ovl_obj(b->boss), *sh = ovl_obj(b->shield);
    for (int k = 0; k < 6; k++) {
        Mm1Obj *p = &sh[k];
        if (!(p->flags & OBJ_ACTIVE)) continue;
        if (ovl_queue(p, p->frame, QUEUE_OPAQUE).got != QS_QUEUED) { p->flags &= ~OBJ_ACTIVE; continue; }
        if (ovl_frozen(d)) continue;
        p->x += (uint16_t)p->vx;
        p->y += (uint16_t)p->vy;
        if ((p->vx | p->vy) == 0 && k < 4) {        /* the shield: with him, turning */
            p->x = o->x;
            p->y = o->y;
            uint16_t frame = p->frame + 2 * FRAME_SIZE;
            if (frame > b->frame_bolt + 5 * FRAME_SIZE) {
                frame -= 6 * FRAME_SIZE;
                ovl_sound_keep_ax(SND_TURN);
            }
            p->frame = frame;
        }
        ovl_collide_obj(p, 0);
    }
}

OvlFrame ovl_voltman(const OvlDrops *d, const OvlVoltman *b)
{
    OvlSaved s = ovl_enter();
    Mm1Obj *o = ovl_obj(b->boss);
    REGS(si = b->boss);                         /* (as the original has it) */
    if ((o->flags & OBJ_ACTIVE) && voltman_moves(d, b, o)) {
        OvlFrame f = boss_gone(o);
        ovl_leave(s);
        return f;
    }
    voltman_shots(d, b);
    ovl_loop_end(b->shield, b->shield + 5 * OBJ_SIZE);     /* (cf clear: its compare's) */
    ovl_leave(s);
    return (OvlFrame){ 0, 0, 0 };
}

/* ---- Dynaman ---- */

/* Dynaman himself: 1 if he is beaten in his own stage */
static int dynaman_moves(const OvlDrops *d, const OvlDynaman *b, Mm1Obj *o)
{
    static const BossDamage damage = { { 2, 1, 6 }, { 1, 1, 1 } };
    face_player(o);
    ovl_queue(o, o->frame, QUEUE_OPAQUE);
    ovl_draw_bar(BAR_BOSS, o->energy, BAR_DYNAMAN);
    if (ovl_frozen(d)) return 0;
    if (b->beaten_tile && o->energy == 0) {
        rematch_burst(o, b->pending, b->beaten_tile);
        return 0;
    }
    if (!(o->state & OVL_IN_AIR)) {                 /* on the ground: a jump every other frame */
        o->frame = b->frame_stand;
        o->vx = 0;
        if (parity_even(++o->anim)) {
            o->frame = b->frame_stand + FRAME_SIZE;
            o->state = OVL_IN_AIR;
            o->vy = (int16_t)-(((rol16(ovl_rand_next(d->seed), 2) & 3) << 1) + 7);
            int16_t vx = (int16_t)((rol16(ovl_rand_next(d->seed), 2) & 3) + 4);
            o->vx = (o->facing & 0x80) ? -vx : vx;
        }
    }
    o->x += ovl_move_x(o, o->vx).move;
    o->y += ovl_move_y(o, 0, 0, PULL_SLOW).move;
    OvlHit h = ovl_collide_obj(o, HIT_SHOTS | HIT_THROUGH);
    if (h.hits == 0 || (h.hits & HIT_BLAST)) return 0;     /* explosions do nothing */
    if (!boss_shot(o, h.hits, h.arm, &damage)) return 0;
    if (b->beaten_tile) {
        ovl_beaten(o);
        return 0;
    }
    return 1;
}

/* his bomb: when he is low enough and it is not about, it starts where he is; it falls, and
   where it lands the game blows the door tile up; Volt and Dyna destroy it. The flags as the
   original leaves them */
static void dynaman_bomb(const OvlDrops *d, const OvlDynaman *b)
{
    Mm1Obj *o = ovl_obj(b->boss), *bomb = ovl_obj(b->bomb);
    if (!(o->flags & OBJ_ACTIVE)) { REGS(flags_zc(1, 0)); return; }
    REGS(si = b->bomb);                         /* (as the original has it) */
    if (!(bomb->flags & OBJ_ACTIVE)) {
        if (bomb->anim != 0) {                      /* its wait */
            bomb->anim--;
            REGS(flags_zc(bomb->anim == 0, 0));
            return;
        }
        if (o->y > 0x480) { REGS(flags_zc(0, 0)); return; }
        bomb->flags |= OBJ_ACTIVE;
        bomb->x = o->x;
        bomb->y = o->y;
        bomb->vy = 0;
        ovl_leaves_ax(o->x);                        /* (as the original leaves them) */
        ovl_leaves_bx(o->y);
        REGS(flags_zc(0, 0));
        return;
    }
    ovl_queue(bomb, bomb->frame, QUEUE_BACK | QUEUE_OPAQUE);
    if (ovl_frozen(d)) { REGS(flags_zc(0, 0)); return; }
    Mm1Move m = ovl_move_y(bomb, 0, 0, PULL_JUMP);
    bomb->y += m.move;
    if (m.hit & TILE_FLOOR) C16(b->pending) = b->landed_tile;  /* landed: the game blows it up */
    else {
        OvlHit h = ovl_collide_obj(bomb, HIT_SHOTS | HIT_THROUGH);
        if (h.hits == 0) { REGS(flags_zc(1, 0)); return; }
        if (h.hits & HIT_BLAST) { REGS(flags_zc(0, 0)); return; }
        uint8_t arm = (uint8_t)(h.arm - 2);
        ovl_leaves_ah(arm);                         /* (as the original leaves it) */
        if (arm & 0x80) { REGS(flags_zc(0, 0)); return; }  /* the buster, Sonic: nothing */
    }
    bomb->flags &= ~OBJ_ACTIVE;
    bomb->anim = 0x24;                              /* it comes again after a while */
    REGS(flags_zc(bomb->flags == 0, 0));
}

OvlFrame ovl_dynaman(const OvlDrops *d, const OvlDynaman *b)
{
    OvlSaved s = ovl_enter();
    Mm1Obj *o = ovl_obj(b->boss);
    REGS(si = b->boss);                         /* (as the original has it) */
    if ((o->flags & OBJ_ACTIVE) && dynaman_moves(d, b, o)) {
        OvlFrame f = boss_gone(o);
        ovl_leave(s);
        return f;
    }
    dynaman_bomb(d, b);
    OvlFrame f = boss_not_gone();
    ovl_leave(s);
    return f;
}

