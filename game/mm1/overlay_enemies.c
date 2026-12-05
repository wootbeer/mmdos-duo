/* overlay_enemies.c - Mega Man (MM1): enemies the stage overlays share. Wily's stage (WILEY.BIN)
 * has copies of enemies from the others and the three bosses again, the same code with its own
 * addresses and frames; these take them. */
#include "overlay.h"

static void enter(uint16_t *sds, uint16_t *sdi)
{
    *sds = ds;
    *sdi = di;
    ax = OVL_SEG;
    ds = ax;
}

static void leave(uint16_t sds, uint16_t sdi)
{
    di = sdi;
    ds = sds;
}

/* es:bx = the player object */
static void player_in_es_bx(void)
{
    es = C16(OVL_PLAYER + 2);
    bx = C16(OVL_PLAYER);
}

static void draw_bar(uint8_t which)
{
    di = 0x0BF5;
    ch = OB(si, O_ENERGY);
    cl = which;
    call_far(C16(OVL_DRAW_BAR + 2), C16(OVL_DRAW_BAR), 0);
}

/* boss si faces the player */
static void face_player(void)
{
    player_in_es_bx();
    al = 0;
    bx = M16(es, bx);
    if (!(bx > OW(si, O_X))) al--;
    OB(si, O_FACE) = al;
}

int ovl_hit_sonic_kills(void)
{
    if (cl == 0) return 0;
    if (cl & 0x80) return 1;
    ch = 0;
    if (!(--ah & 0x80)) return (--ah & 0x80) != 0;
    for (;;) {
        if ((int8_t)OB(si, O_ENERGY)-- <= 1) return 1;
        if (--cx == 0) return 0;
    }
}

/* a rematch boss with no energy bursts; then door tile `tile` runs. 0 while he is about */
static void rematch_burst(uint16_t pending, uint8_t tile)
{
    if ((int8_t)--OB(si, O_TIMER) < 0) {
        OB(si, O_FLAGS) &= 0x7F;
        C16(pending) = tile;
    } else if (parity_even(OB(si, O_TIMER))) OW(si, O_FRAME) -= 0x12;
}

void ovl_swingers(const OvlDrops *d, uint16_t first, uint16_t last, uint16_t frame)
{
    uint16_t sds, sdi;
    enter(&sds, &sdi);
    for (si = first; si <= last; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 0x80;
        queue_sprite();
        if (C8(d->screen) & 0x80) continue;
        if (OB(si, O_ENERGY) == 0) {
            if (ovl_burst_drop(d) && (OB(si, O_FLAGS) & 0x40)) {
                OB(si, O_FLAGS) |= 0x80;
                OW(si, O_X) += ax = OW(si, 0x0A);
                OB(si, O_ENERGY) = 1;
            }
            continue;
        }
        OB(si, O_ANIM)++;
        OW(si, O_FRAME) = OB(si, O_ANIM) & 1 ? frame + 0x12 : frame;
        OW(si, O_VX) += ax = OW(si, 0x0C);
        ax = OW(si, O_VX);
        if ((int16_t)ax >= 10 || (int16_t)ax <= -10) OW(si, 0x0C) = -OW(si, 0x0C);
        OW(si, O_VY) += bx = OW(si, 0x10);
        bx = OW(si, O_VY);
        if ((int16_t)bx >= 10 || (int16_t)bx <= -10) OW(si, 0x10) = -OW(si, 0x10);
        es = C16(OVL_PLAYER + 2); di = C16(OVL_PLAYER);
        ax += 2;
        cx = M16(es, di);
        if (cx <= OW(si, O_X)) ax -= 4;
        OW(si, O_X) += ax;
        OW(si, O_Y) += bx;
        ah = 0x80;
        ovl_collide();
        if (cl) ovl_kill();
    }
    flags_zc(0, 0);
    leave(sds, sdi);
}

void ovl_droppers(const OvlDrops *d, uint16_t first, uint16_t last, uint16_t frame)
{
    uint16_t sds, sdi;
    enter(&sds, &sdi);
    for (si = first; si <= last; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 0x80;
        queue_sprite();
        if (C8(d->screen) & 0x80) continue;
        if (OB(si, O_ENERGY) == 0) { ovl_burst_drop(d); continue; }
        ax = OW(si, O_Y);
        if (ax < OW(si, 0x0E)) OW(si, O_Y) += 8;
        else {
            OB(si, O_ANIM)++;
            OW(si, O_FRAME) = ax = OB(si, O_ANIM) & 4 ? frame + 0x12 : frame;
            cx = 4;
            if (OB(si, O_FACE) & 0x80) cx = -cx;
            move_object_x();
            OW(si, O_X) += cx;
            if (dl) OB(si, O_FACE) = ~OB(si, O_FACE);
        }
        ah = 0x80;
        ovl_collide();
        if (cl) ovl_kill();
    }
    flags_zc(0, 0);
    leave(sds, sdi);
}

/* ---- the carrier ---- */

/* the bomb bursts where it landed: it and the next three pieces fly up and apart */
static void bomb_bursts(const OvlCarrier *c)
{
    static const uint16_t vx[4] = { 0xFFF8, 0xFFFE, 2, 8 };
    ax = OW(c->bomb, O_X);
    bx = OW(c->bomb, O_Y);
    for (int k = 0; k < 4; k++) {
        uint16_t o = c->bomb + k * OBJ_SIZE;
        OB(o, O_FLAGS) |= 0x80;
        OB(o, O_DAMAGE) = 1;
        OW(o, O_FRAME) = c->frame_bomb + (k + 1) * 0x12;
        if (k) {
            OW(o, O_X) = ax;
            OW(o, O_Y) = bx;
        }
        OW(o, O_VX) = vx[k];
        OW(o, O_VY) = 0xFFF1;
    }
    ax = 5;
    play_sound();
}

void ovl_carrier(const OvlDrops *d, const OvlCarrier *c)
{
    uint16_t sds, sdi;
    uint16_t pieces_last = c->bomb + 3 * OBJ_SIZE;
    enter(&sds, &sdi);
    for (si = c->bomb; si <= pieces_last; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 2;
        queue_sprite();
        if (C8(d->screen) & 0x80) continue;
        OW(si, O_X) += ax = OW(si, O_VX);
        cx = OW(si, O_VY);
        if (cx == 0) {                              /* carried */
            player_in_es_bx();
            ax = M16(es, bx) & 0xFF80;
            bx = OW(si, O_X) & 0xFF80;
            if (ax == bx) {                         /* over the player: it falls */
                OW(si, O_VY)++;
                OW(si, O_VX) = 0;
            }
            continue;
        }
        bx = OW(si, O_FRAME);
        if (bx != c->frame_bomb) {                  /* a piece: spinning */
            bx += 0x12;
            if (bx > c->frame_bomb + 0x48) bx = c->frame_bomb + 0x12;
        }
        OW(si, O_FRAME) = bx;
        bx = 0;
        cx = 0;
        ah = 2;
        move_object_y();
        OW(si, O_Y) += cx;
        if (dl == 0) {
            ah = 0;
            ovl_collide();
            continue;
        }
        if (OW(si, O_FRAME) != c->frame_bomb) {     /* a piece has landed: gone */
            OB(si, O_FLAGS) &= 0x7F;
            continue;
        }
        bomb_bursts(c);
        break;
    }

    si = c->carrier;
    if (!(OB(si, O_FLAGS) & 0x80)) goto again;
    di = OW(si, O_FRAME);
    al = 2;
    queue_sprite();
    if (C8(d->screen) & 0x80) goto again;
    if (OB(si, O_ENERGY) == 0) { ovl_burst_drop(d); goto again; }
    OB(si, O_ANIM)++;
    OW(si, O_FRAME) = ax = OB(si, O_ANIM) & 1 ? c->frame_carrier : c->frame_carrier + 0x12;
    ax = OW(si, O_VX);
    OW(si, O_X) += ax;
    player_in_es_bx();
    cx = M16(es, bx);
    int ahead;
    if (ax & 0x8000) {                              /* flying left */
        cx -= 0xA0;
        if (cx & 0x8000) cx = 0;
        ahead = cx < OW(si, O_X);
    } else {
        cx += 0xA0;
        ahead = cx > OW(si, O_X);
    }
    if (!ahead) {                                   /* far enough past the player: gone */
        OB(si, O_FLAGS) &= 0x7F;
        goto again;
    }
    ah = 0xC0;
    ovl_collide();
    if (!ovl_hit_sonic_kills()) goto again;
    ovl_kill();
    if (OW(c->bomb, O_VY) == 0) {                   /* its bomb falls */
        OW(c->bomb, O_VY)++;
        OW(c->bomb, O_VX) = 0;
    }
again:
    al = OB(c->carrier, O_FLAGS);
    for (uint16_t o = c->bomb; o <= pieces_last; o += OBJ_SIZE) al |= OB(o, O_FLAGS);
    if (!(al & 0x80) && (OB(c->carrier, O_FLAGS) & 0x40)) {
        player_in_es_bx();
        OB(c->carrier, O_FLAGS) |= 0x80;
        OB(c->bomb, O_FLAGS) |= 0x80;
        OB(c->bomb, O_DAMAGE) = 4;
        OW(c->bomb, O_FRAME) = c->frame_bomb;
        OB(c->carrier, O_ENERGY) = 2;
        ax = M16(es, bx) + OW(c->carrier, 0x0C);
        if (ax & 0x8000) ax = 0;
        OW(c->carrier, O_X) = ax;
        OW(c->bomb, O_X) = ax;
        ax = M16(es, bx + 2) - 0x38;
        OW(c->carrier, O_Y) = ax;
        ax += 0x0C;
        OW(c->bomb, O_Y) = ax;
        OW(c->bomb, O_VX) = ax = OW(c->carrier, O_VX);
        OW(c->bomb, O_VY) = 0;
    }
    leave(sds, sdi);
}

/* ---- the vents ---- */

/* a vent shot at ax, bx (di) */
static void vent_shot(const OvlVents *v, uint16_t vx, uint16_t vy)
{
    OW(di, O_X) = ax;
    OW(di, O_Y) = bx;
    OW(di, O_VX) = vx;
    OW(di, O_VY) = vy;
    OW(di, O_FRAME) = v->frame_shot;
    OB(di, O_DAMAGE) = 2;
    OB(di, O_FLAGS) |= 0x80;
}

/* vent si throws three shots (into the first lot of slots that is free): up, and up to either
   side; a sound if it is on screen (cl bit 0) */
static void vent_throws(const OvlVents *v)
{
    di = v->shots;
    al = OB(di, O_FLAGS) | OB(di + 0x1C, O_FLAGS) | OB(di + 0x38, O_FLAGS);
    if (al & 0x80) {
        di = v->shots + 3 * OBJ_SIZE;
        al = OB(di, O_FLAGS) | OB(di + 0x1C, O_FLAGS) | OB(di + 0x38, O_FLAGS);
        if (al & 0x80) return;
    }
    ax = OW(si, O_X);
    bx = OW(si, O_Y) - 0x0E;
    vent_shot(v, 0, 0xFFF1);
    ax -= 8;
    bx += 4;
    di += OBJ_SIZE;
    vent_shot(v, 0xFFFE, 0xFFF2);
    ax += 0x10;
    di += OBJ_SIZE;
    vent_shot(v, 2, 0xFFF2);
    if (cl & 1) {
        ax = 0x0A;
        play_sound();
    }
}

void ovl_vents(const OvlDrops *d, const OvlVents *v)
{
    uint16_t sds, sdi;
    enter(&sds, &sdi);
    for (si = v->first; si <= v->last; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) {
            if (!(OB(si, O_FLAGS) & 0x40) || --OB(si, O_COUNT) != 0) continue;
            OB(si, O_FLAGS) |= 0x80;
            OW(si, O_FRAME) = v->frame;
        }
        di = OW(si, O_FRAME);
        al = 0;
        queue_sprite();
        if (C8(d->screen) & 0x80) continue;
        cx = cpu.flags | 0xF002;                    /* pushf, pop cx: bit 0 = on screen */
        ax = OW(si, O_FRAME) + 0x12;
        if (ax > v->frame + 0x36) {                 /* it has thrown: gone for a while */
            OB(si, O_FLAGS) &= 0x7F;
            OB(si, O_COUNT) = v->again;
            continue;
        }
        OW(si, O_FRAME) = ax;
        if (ax == v->frame + 0x36) vent_throws(v);
    }
    for (si = v->shots; si <= v->shots + 5 * OBJ_SIZE; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 0x82;
        queue_sprite();
        if (!get_cf()) { OB(si, O_FLAGS) &= 0x7F; continue; }
        if (C8(d->screen) & 0x80) continue;
        OW(si, O_FRAME) = bx = parity_even(++OB(si, O_ANIM)) ? v->frame_shot + 0x12 : v->frame_shot;
        OW(si, O_X) += ax = OW(si, O_VX);
        bx = 0;
        cx = 0;
        ah = 1;
        move_object_y();
        OW(si, O_Y) += cx;
        if (dl) { OB(si, O_FLAGS) &= 0x7F; continue; }
        ah = 0;
        ovl_collide();
    }
    leave(sds, sdi);
}

/* ---- the bosses ---- */

void ovl_sonicman(const OvlDrops *d, const OvlSonicman *b)
{
    uint16_t sds, sdi;
    uint16_t waves_last = b->waves + 2 * OBJ_SIZE;
    enter(&sds, &sdi);
    si = b->boss;
    if (!(OB(si, O_FLAGS) & 0x80)) { set_zf(1); goto done; }
    face_player();
    di = OW(si, O_FRAME);
    al = 2;
    queue_sprite();
    draw_bar(0x0D);
    if (C8(d->screen) & 0x80) goto waves;
    if (b->pending && OB(si, O_ENERGY) == 0) {
        rematch_burst(b->pending, b->tile);
        goto waves;
    }
    OW(si, O_FRAME) = b->frame_rise;
    OB(si, O_ANIM)++;
    if (OB(si, O_ANIM) >= 8) OW(si, O_FRAME) = OB(si, O_ANIM) & 2 ? b->frame_b : b->frame_a;
    ax = OW(si, O_VY);
    OW(si, O_Y) += ax;
    if (ah & 0x80) {                                /* rising */
        if (OW(si, O_Y) <= b->top) {
            OW(si, O_VY) = -OW(si, O_VY);
            player_in_es_bx();
            ax = M16(es, bx) - OW(si, O_X);
            if (ax & 0x8000) ax += 0x1F;
            int16_t v = (int16_t)ax >> 5;
            if (v < -4) v = -4;
            if (v > 4) v = 4;
            OW(si, O_VX) = ax = (uint16_t)v;
        }
    } else {
        OW(si, O_X) += ax = OW(si, O_VX);
        if (OW(si, O_Y) >= b->bottom) OW(si, O_VY) = -OW(si, O_VY);
    }
    ah = 0xC0;
    ovl_collide();
    if (cl) {
        if (cl & 0x80) {
            int8_t e = (int8_t)OB(si, O_ENERGY);
            OB(si, O_ENERGY) -= 0x10;
            if (e <= 0x10) goto beaten;
            cl &= 0x7F;
        }
        if (cl) {
            ch = 0;
            al = 1;
            if (!(--ah & 0x80)) {
                al = 2;
                if (--ah & 0x80) goto waves;
            }
            for (;;) {
                int8_t e = (int8_t)OB(si, O_ENERGY);
                OB(si, O_ENERGY) -= al;
                if (e <= (int8_t)al) goto beaten;
                if (--cx == 0) break;
            }
        }
    }
waves:
    if (!(OB(b->waves, O_FLAGS) & 0x80)) {
        if (OW(b->boss, O_Y) != b->throw_y) { set_zf(0); goto done; }
        ax = 0x0A;                                  /* throw them */
        play_sound();
        OB(b->boss, O_ANIM) = 0;
        OB(b->waves, O_COUNT) = 0x14;
        ax = OW(si, O_X);
        bx = OW(si, O_Y) + 8;
        OB(b->waves, O_FLAGS) |= 0x80;
        static const uint16_t vx[3] = { 4, 8, 0x10 };
        for (int k = 0; k < 3; k++) {
            uint16_t w = b->waves + k * OBJ_SIZE;
            if (k == 1) { ax += 0x20; bx -= 0x10; }
            if (k == 2) bx += 6;
            if (!b->wave_frames) OW(w, O_FRAME) = 0x140;
            OB(w, O_DAMAGE) = 4;
            OW(w, O_STATE) = 0x100;
            OW(w, O_X) = ax;
            OW(w, O_Y) = bx;
            OW(w, O_VX) = vx[k];
            OW(w, O_VY) = 0;
        }
        if (OB(b->boss, O_FACE) & 0x80) {
            for (int k = 0; k < 3; k++) OW(b->waves + k * OBJ_SIZE, O_VX) = -OW(b->waves + k * OBJ_SIZE, O_VX);
            OW(b->waves + 0x1C, O_X) -= 0x40;
            OW(b->waves + 0x38, O_X) -= 0x40;
        }
    }
    for (si = b->waves; si <= waves_last; si += OBJ_SIZE) {
        if (b->wave_frames) {
            OB(si, O_ANIM)++;
            bl = OB(si, O_ANIM);
            bx &= 6;
            di = C16(b->wave_frames + bx);
            OW(si, O_FRAME) = di;
        } else di = OW(si, O_FRAME);
        al = 2;
        queue_sprite();
        if (C8(d->screen) & 0x80) continue;
        if (!b->wave_frames && !parity_even(++OB(si, O_ANIM))) {
            OW(si, O_FRAME) += 0x12;
            if (OW(si, O_FRAME) > 0x176) OW(si, O_FRAME) = 0x140;
        }
        cx = 0;
        if (OW(si, O_STATE)) cx = OW(si, O_VX);
        move_object_x();
        OW(si, O_X) += cx;
        bx = 0;
        cx = OW(si, O_VY);
        ah = 1;
        move_object_y();
        OW(si, O_Y) += cx;
        ah = 0x40;
        ovl_collide();
    }
    if (OW(b->waves, O_STATE) != 0) set_zf(0);
    else if ((int8_t)--OB(b->waves, O_COUNT) >= 0) set_zf(OB(b->waves, O_COUNT) == 0);
    else {
        OB(b->waves, O_FLAGS) &= 0x7F;
        set_zf(OB(b->waves, O_FLAGS) == 0);
    }
done:
    set_cf(0);
    leave(sds, sdi);
    return;
beaten:
    if (b->pending) {
        ovl_kill();
        goto waves;
    }
    OB(si, O_FLAGS) &= 0x7F;
    set_zf(OB(si, O_FLAGS) == 0);
    ax = OW(si, O_X);
    bx = OW(si, O_Y);
    set_cf(1);
    leave(sds, sdi);
}

/* Voltman throws: his four bolts fly off in the four diagonals, and two shots go to the sides */
static void voltman_throws(const OvlVoltman *b)
{
    static const struct { uint16_t vx, vy; } bolt[4] = { { 8, 0xFFFA }, { 0xFFF8, 0xFFFA }, { 8, 6 }, { 0xFFF8, 6 } };
    uint16_t side = b->shield + 4 * OBJ_SIZE, side2 = b->shield + 5 * OBJ_SIZE;
    OB(si, O_ANIM) = 3;
    OW(si, O_FRAME) = b->frame_stand + 0x24;
    for (int k = 0; k < 4; k++) {
        uint16_t o = b->shield + k * OBJ_SIZE;
        OW(o, O_FRAME) = b->frame_bolt + (k < 2 ? 0 : 0x12);
        OW(o, O_VX) = bolt[k].vx;
        OW(o, O_VY) = bolt[k].vy;
    }
    ax = OW(si, O_X);
    bx = OW(si, O_Y);
    OB(side, O_FLAGS) |= 0x80;
    OW(side, O_FRAME) = 0x10A;
    ax -= 0x18;
    OW(side, O_X) = ax;
    OW(side, O_Y) = bx;
    OW(side, O_VX) = 0xFFF4;
    OB(side2, O_FLAGS) |= 0x80;
    OW(side2, O_FRAME) = 0x10A;
    ax += 0x30;
    OW(side2, O_X) = ax;
    OW(side2, O_Y) = bx;
    OW(side2, O_VX) = 0x0C;
    ax = 0x0A;
    play_sound();
}

/* the shield of four bolts round Voltman, standing still */
static void voltman_shield(const OvlVoltman *b)
{
    ax = OW(si, O_X);
    bx = OW(si, O_Y);
    for (int k = 0; k < 4; k++) {
        uint16_t o = b->shield + k * OBJ_SIZE;
        OB(o, O_FLAGS) |= 0x80;
        OB(o, O_FACE) = k & 1 ? 0xFF : 0;
        OW(o, O_FRAME) = b->frame_bolt + (k < 2 ? 0 : 0x12);
        OW(o, O_X) = ax;
        OW(o, O_VX) = 0;
        OW(o, O_Y) = bx;
        OW(o, O_VY) = 0;
    }
}

void ovl_voltman(const OvlDrops *d, const OvlVoltman *b)
{
    uint16_t sds, sdi;
    uint16_t shield = b->shield;
    enter(&sds, &sdi);
    si = b->boss;
    if (!(OB(si, O_FLAGS) & 0x80)) goto shots;
    face_player();
    di = OW(si, O_FRAME);
    al = 2;
    queue_sprite();
    draw_bar(7);
    if (C8(d->screen) & 0x80) goto shots;
    if (b->pending && OB(si, O_ENERGY) == 0) {
        rematch_burst(b->pending, b->tile);
        goto shots;
    }
    if (!(OW(si, O_STATE) & 0x80)) {               /* on the ground */
        OW(si, O_VX) = 0;
        al = OB(shield, O_FLAGS) | OB(shield + 0x1C, O_FLAGS) | OB(shield + 0x38, O_FLAGS) | OB(shield + 0x54, O_FLAGS);
        if (!(al & 0x80)) {                         /* no shield: up */
            OW(si, O_FRAME) = b->frame_stand + 0x12;
            OW(si, O_STATE) = 0x80;
            OW(si, O_VY) = 0xFFF0;
        } else if (OW(shield, O_VX) == 0) {         /* behind his shield */
            if ((int8_t)--OB(si, O_ANIM) >= 0) {    /* a jump */
                OW(si, O_FRAME) = b->frame_stand + 0x12;
                OW(si, O_STATE) = 0x80;
                ovl_rand(d->seed);
                ax = (rol16(ax, 2) & 2) + 4;
                if (OB(si, O_FACE) & 0x80) ax = -ax;
                OW(si, O_VX) = ax;
                ovl_rand(d->seed);
                ax = -((rol16(ax, 2) & 2) + 0x0E);
                OW(si, O_VY) = ax;
            } else {
                OW(si, O_FRAME) = b->frame_stand;
                if (OB(si, O_ANIM) <= 0xF5) voltman_throws(b);
            }
        }
    } else {                                        /* in the air, or landed */
        if (OB(si, O_COUNT) != 0) {
            OW(si, O_FRAME) = b->frame_stand + 0x12;
            if (--OB(si, O_COUNT) != 0) {
                OW(si, O_FRAME) = b->frame_stand;
                if (OB(si, O_COUNT) == 5) voltman_shield(b);
                goto hit;
            }
        }
    }
    cx = OW(si, O_VX);
    move_object_x();
    OW(si, O_X) += cx;
    bx = 0;
    cx = 0;
    ah = OW(si, O_VX) ? 2 : 1;
    move_object_y();
    OW(si, O_Y) += cx;
    if (dl & 8) OB(si, O_COUNT) = 0x0A;            /* landed */
hit:
    ah = 0x80;
    ovl_collide();
    if ((OB(shield, O_FLAGS) & 0x80) && OW(shield, O_VX) == 0) goto shots;
    if (cl == 0) goto shots;
    if (cl & 0x80) {
        int8_t e = (int8_t)OB(si, O_ENERGY);
        OB(si, O_ENERGY) -= 2;
        if (e <= 2) goto beaten;
        cl &= 0x7F;
    }
    if (cl == 0) goto shots;
    ch = 0;
    al = 1;
    if (!(--ah & 0x80)) {
        al = 6;
        if (!(--ah & 0x80)) goto shots;
    }
    for (;;) {
        int8_t e = (int8_t)OB(si, O_ENERGY);
        OB(si, O_ENERGY) -= al;
        if (e <= (int8_t)al) goto beaten;
        if (--cx == 0) break;
    }
shots:
    for (si = shield; si <= shield + 5 * OBJ_SIZE; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 2;
        queue_sprite();
        if (!get_cf()) { OB(si, O_FLAGS) &= 0x7F; continue; }
        if (C8(d->screen) & 0x80) continue;
        OW(si, O_X) += ax = OW(si, O_VX);
        OW(si, O_Y) += bx = OW(si, O_VY);
        ax |= bx;
        if (ax == 0 && si <= shield + 3 * OBJ_SIZE) {    /* the shield: with him, turning */
            OW(si, O_X) = ax = OW(b->boss, O_X);
            OW(si, O_Y) = bx = OW(b->boss, O_Y);
            ax = OW(si, O_FRAME) + 0x24;
            if (ax > b->frame_bolt + 0x5A) {
                ax -= 0x6C;
                uint16_t sax = ax;
                ax = 0x0C;
                play_sound();
                ax = sax;
            }
            OW(si, O_FRAME) = ax;
        }
        ah = 0;
        ovl_collide();
    }
    flags_zc(0, 0);
    leave(sds, sdi);
    return;
beaten:
    if (b->pending) {
        ovl_kill();
        goto shots;
    }
    OB(si, O_FLAGS) &= 0x7F;
    set_zf(OB(si, O_FLAGS) == 0);
    ax = OW(si, O_X);
    bx = OW(si, O_Y);
    set_cf(1);
    leave(sds, sdi);
}

void ovl_dynaman(const OvlDrops *d, const OvlDynaman *b)
{
    uint16_t sds, sdi;
    enter(&sds, &sdi);
    si = b->boss;
    if (!(OB(si, O_FLAGS) & 0x80)) goto bomb;
    face_player();
    di = OW(si, O_FRAME);
    al = 2;
    queue_sprite();
    draw_bar(9);
    if (C8(d->screen) & 0x80) goto bomb;
    if (b->beaten_tile && OB(si, O_ENERGY) == 0) {
        rematch_burst(b->pending, b->beaten_tile);
        goto bomb;
    }
    if (!(OW(si, O_STATE) & 0x80)) {               /* on the ground */
        OW(si, O_FRAME) = b->frame_stand;
        OW(si, O_VX) = 0;
        if (parity_even(++OB(si, O_ANIM))) {        /* a jump */
            OW(si, O_FRAME) = b->frame_stand + 0x12;
            OW(si, O_STATE) = 0x80;
            ovl_rand(d->seed);
            ax = -(((rol16(ax, 2) & 3) << 1) + 7);
            OW(si, O_VY) = ax;
            ovl_rand(d->seed);
            ax = (rol16(ax, 2) & 3) + 4;
            if (OB(si, O_FACE) & 0x80) ax = -ax;
            OW(si, O_VX) = ax;
        }
    }
    cx = OW(si, O_VX);
    move_object_x();
    OW(si, O_X) += cx;
    bx = 0;
    cx = 0;
    ah = 1;
    move_object_y();
    OW(si, O_Y) += cx;
    ah = 0xC0;
    ovl_collide();
    if (cl == 0 || (cl & 0x80)) goto bomb;
    ch = 0;
    al = 2;
    if (!(--ah & 0x80)) {
        al = 1;
        if (!(--ah & 0x80)) al = 6;
    }
    for (;;) {
        int8_t e = (int8_t)OB(si, O_ENERGY);
        OB(si, O_ENERGY) -= al;
        if (e <= (int8_t)al) goto beaten;
        if (--cx == 0) break;
    }
bomb:
    if (!(OB(b->boss, O_FLAGS) & 0x80)) { flags_zc(1, 0); goto done; }
    si = b->bomb;
    if (!(OB(si, O_FLAGS) & 0x80)) {
        if (OB(si, O_ANIM) != 0) { OB(si, O_ANIM)--; flags_zc(OB(si, O_ANIM) == 0, 0); goto done; }
        if (OW(b->boss, O_Y) > 0x480) { flags_zc(0, 0); goto done; }
        OB(si, O_FLAGS) |= 0x80;
        OW(si, O_X) = ax = OW(b->boss, O_X);
        OW(si, O_Y) = bx = OW(b->boss, O_Y);
        OW(si, O_VY) = 0;
        flags_zc(0, 0);
        goto done;
    }
    di = OW(si, O_FRAME);
    al = 0x82;
    queue_sprite();
    if (C8(d->screen) & 0x80) { flags_zc(0, 0); goto done; }
    bx = 0;
    cx = 0;
    ah = 2;
    move_object_y();
    OW(si, O_Y) += cx;
    if (dl & 4) C16(b->pending) = b->landed_tile;   /* landed: the game blows it up */
    else {
        ah = 0xC0;
        ovl_collide();
        if (cl == 0) { flags_zc(1, 0); goto done; }
        if (cl & 0x80) { flags_zc(0, 0); goto done; }
        ah -= 2;
        if (ah & 0x80) { flags_zc(0, 0); goto done; }   /* the buster, Sonic: nothing */
    }
    OB(si, O_FLAGS) &= 0x7F;
    OB(si, O_ANIM) = 0x24;
    flags_zc(OB(si, O_FLAGS) == 0, 0);
done:
    set_cf(0);
    leave(sds, sdi);
    return;
beaten:
    if (b->beaten_tile) {
        ovl_kill();
        goto bomb;
    }
    OB(si, O_FLAGS) &= 0x7F;
    set_zf(OB(si, O_FLAGS) == 0);
    ax = OW(si, O_X);
    bx = OW(si, O_Y);
    set_cf(1);
    leave(sds, sdi);
}
