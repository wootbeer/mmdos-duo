/* overlay_common.c - Mega Man (MM1): what the stage overlays share. Each overlay carries its own
 * copy of these routines (random numbers, item drops, the items, touching the player), the same
 * code with its own addresses; the C versions take the addresses. */
#include "overlay.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char ovl_name[9];

/* the loader has read an overlay: its name is the stage's file name up to the dot
   (stage_file_off to stage_file_dot, in the code segment). Its converted routines are used from now on */
void ovl_loaded(void)
{
    int n = 0;
    for (uint16_t p = stage_file_off; p < stage_file_dot && n < 8; p++) ovl_name[n++] = (char)V8(p);
    ovl_name[n] = 0;
    lift_overlay(ovl_name);
}

/* run the loaded overlay's routine at off: what call word [var] and jmp bx do with the routine
   pointers the overlays keep in variables and tables. Every such routine is in C */
void ovl_call(uint16_t off)
{
    static const Lifted *last;
    if (last && last->off == off && !strcmp(last->overlay, ovl_name)) { lift_call(last); return; }
    for (int i = 0; i < mm1_nlifted; i++) {
        const Lifted *l = &mm1_lifted[i];
        if (l->overlay && l->off == off && !strcmp(l->overlay, ovl_name)) {
            last = l;
            lift_call(l);
            return;
        }
    }
    fprintf(stderr, "overlay %s: no C routine at %04X\n", ovl_name, off);
    exit(3);
}

/* next random number in ax (the seed word at seed: seed * E51Dh + 3619h). dx kept */
void ovl_rand(uint16_t seed)
{
    uint16_t lo = (uint16_t)(C16(seed) * 0xE51Du);
    flags_add(lo, 0x3619);
    ax = (uint16_t)(lo + 0x3619);
    C16(seed) = ax;
}

/* enemy si (ds = cs) is gone: switch it off and maybe drop an item where it was, in the next of
   the drop slots first..last (the slot pointer at next_slot goes round) */
void ovl_drop_item(uint16_t seed, uint16_t next_slot, uint16_t first, uint16_t last)
{
    C8(si + O_FLAGS) &= 0x7F;
    ovl_rand(seed);
    if (ah >= 0x80) { flags_zc(ah == 0x80, 0); return; }    /* half the time, nothing */
    bx = C16(next_slot);
    al = 0xC0;                                              /* 40h: it blinks */
    if (ah >= 0x58) cx = IT_KIND6;
    else if (ah >= 0x30) cx = IT_KIND4;
    else if (ah >= 0x18) cx = IT_KIND5;
    else if (ah >= 4) cx = IT_KIND3;
    else { cx = IT_KIND1; al = 0x80; }
    C8(bx + O_FLAGS) = al;
    C16(bx + O_FRAME) = cx;
    C16(bx + O_X) = ax = C16(si + O_X);
    C16(bx + O_Y) = ax = C16(si + O_Y);
    C8(bx + O_ANIM) = 0x80;                                 /* how long it stays */
    C16(next_slot) += OBJ_SIZE;
    if (bx >= last) C16(next_slot) = first;
    flags_cmp(bx, last);
}

/* object si (ds) against the player and his shots: its hit box from its frame, ah = what it is
   (see collide_with_player), its damage from +7. Returns collide_with_player's cl, ah */
void ovl_collide(void)
{
    uint16_t sdi = di, ssi = si;
    bx = si;
    al = D8(bx + 7);
    cx = dx = D16(bx + O_X);
    si = di = D16(bx + O_Y);
    bx = D16(bx + O_FRAME);
    cx += D16(bx + F_LEFT);
    dx += D16(bx + F_RIGHT);
    si += D16(bx + F_TOP);
    di += D16(bx + F_BOTTOM);
    collide_with_player();
    si = ssi;
    di = sdi;
}

/* the items lying about, in the slots first..last (those up to drops_last were dropped by
   enemies and go away after a while; they blink): drawn, falling, taken by the player.
   Nothing moves during a screen transition (80h in the screen state at screen_var) */
void ovl_update_items(uint16_t first, uint16_t drops_last, uint16_t last, uint16_t screen_var)
{
    static const uint16_t kinds[5] = { IT_KIND1, IT_KIND2, IT_KIND3, IT_KIND4, IT_KIND5 };
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = first; si <= last; si += OBJ_SIZE) {
        if (!(C8(si + O_FLAGS) & 0x80)) continue;
        di = C16(si + O_FRAME);
        if ((C8(si + O_FLAGS) & 0x40) && (C8(si + O_ANIM) & 2)) di += 0x12;     /* blinking: the empty frame after it */
        al = 2;
        queue_sprite();
        if (C8(screen_var) & 0x80) continue;
        if (si <= drops_last && --C8(si + O_ANIM) == 0) {
            C8(si + O_FLAGS) &= 0x7F;
            continue;
        }
        bx = 0; cx = 0; ah = 3;
        move_object_y();
        C16(si + O_Y) += cx;
        ah = 1;
        for (int k = 0; k < 5 && C16(si + O_FRAME) != kinds[k]; k++) ah++;
        ovl_collide();
        if (cl) C8(si + O_FLAGS) &= 0x7F;                  /* taken */
    }
    flags_zc(0, 0);
    di = sdi;
    ds = sds;
}

/* the player touches door tile dx (0: none): find it in the list at tiles (FFFFh at the end) and
   run its event from the list at events, with al = 80h, ah = 0 and the event's step (at
   step_var) back at 0. Else (and for none) the routine none, the transition that does nothing.
   Returns the event's al = the screen state (80h: the event goes on as the screen transition)
   and bx = the event's routine, which the game calls as the transition from then on */
void ovl_touch(uint16_t tiles, uint16_t events, uint16_t none, uint16_t step_var)
{
    ah = 0;
    bx = none;
    si = 0;
    if (dx == 0) { flags_zc(1, 0); return; }
    for (;; si += 2) {
        if (dx == C16(tiles + si)) {
            C8(step_var) = ah;
            bx = C16(events + si);
            al = 0x80;
            break;
        }
        if (C16(tiles + si) == 0xFFFF) break;
    }
    ovl_call(bx);
}

/* the screen transition when there is none: al = 0, it is over */
void ovl_no_transition(void)
{
    ax = 0;
    flags_zc(1, 0);
}

/* enemy si (ds = cs) has no energy left and bursts: its timer counts down, the frame going back
   one on every other count. Returns 1 when the timer has run out (the caller drops an item) */
int ovl_bursting(void)
{
    uint8_t t = --C8(si + O_TIMER);
    if (t & 0x80) return 1;
    if (parity_even(t)) {
        flags_cmp(C16(si + O_FRAME), 0x12);
        C16(si + O_FRAME) -= 0x12;
    } else flags_zc(t == 0, 0);
    return 0;
}

/* enemy si is beaten: it bursts (the burst frames, five counts) */
void ovl_kill(void)
{
    C8(si + O_ENERGY) = 0;
    C16(si + O_FRAME) = 0x10A;
    C8(si + O_TIMER) = 5;
}

/* draw tile ah at map column di, row bx if it is on screen (the video driver's draw_tile, far) */
void ovl_draw_tile(void)
{
    call_far(C16(OVL_DRAW_TILE + 2), C16(OVL_DRAW_TILE), 0);
}

uint16_t rol16(uint16_t v, int n)
{
    return (uint16_t)(v << n | v >> (16 - n));
}

/* can weapon ax break the block at map offset di? The blocks in the table first..last (6 bytes:
   map offset, energy, damage by weapon, Dyna's as Volt's) take damage until their energy is
   gone: cf set then */
void ovl_can_break(uint16_t first, uint16_t last)
{
    for (bx = first; bx <= last; bx += 6) {
        if (di != C16(bx)) continue;
        uint16_t w = ax == 3 ? 2 : ax;
        al = C8(bx + w + 3);
        if (al == 0) { flags_zc(1, 0); return; }
        int8_t left = (int8_t)C8(bx + 2), hit = (int8_t)al;
        C8(bx + 2) -= al;
        flags_zc(left == hit, left <= hit);
        return;
    }
    flags_zc(0, 0);
}

/* the sound of a gate (8), ax kept */
void ovl_sound_8(void)
{
    uint16_t sax = ax;
    ax = 8;
    play_sound();
    ax = sax;
}

/* a gate's tile this frame: tile t at its column and row, the step on */
static void gate_tile(const Gate *g, uint8_t t)
{
    ah = t;
    di = C16(g->col);
    dx = C16(g->row);
    al = 0x80;
    bx = 0;
    cx = 0;
    C8(g->step)++;
}

/* steps 1-15 of a gate event (the game waits, al = 80h): it opens (three tiles, the row going
   up after the first), the player is walked in (al = C0h, bx = the gate's walk) for eight
   frames, it closes. Returns 0 when the step is past them (ax = 0) */
int ovl_gate_steps(const Gate *g)
{
    uint8_t s = C8(g->step);
    if (s < 4) {
        gate_tile(g, !(s & 1) ? g->open_even : !(s & 2) ? g->open_odd : g->open_odd2);
        if (C8(g->step) != 2) flags_zc(0, C8(g->step) < 2);
        else { C16(g->row)--; flags_zc(C16(g->row) == 0, 0); }
        return 1;
    }
    if (s < 0x0C) {
        C8(g->step)++;
        ax = 0xC0;
        bx = g->walk;
        cx = 0;
        flags_zc(1, 0);
        return 1;
    }
    if (s == 0x0C) ovl_sound_8();
    ax = 0;
    if (C8(g->step) >= 0x10) { flags_zc(C8(g->step) == 0x10, 0); return 0; }
    gate_tile(g, C8(g->step) & 1 ? g->close_odd : g->close_even);
    if (C8(g->step) != 0x0E) flags_zc(0, C8(g->step) < 0x0E);
    else { C16(g->row)++; flags_zc(C16(g->row) == 0, 0); }
    return 1;
}

/* tiles that come and go, by a script of 8-byte steps (count, tile, column, row, sound), FFh at
   the end. vars: the script's start; +2 where it is (0: off); +4 the count; +5 what the count
   goes round at; +6 1: the tiles hurt; +7 how much; +8, +10 the camera's tile. Every step whose
   count has come is done: the tile put in the map, drawn if on screen (and hurting the player),
   its sound played. ds is left at the data segment */
void ovl_flash_tiles(uint16_t vars)
{
    si = C16(vars + 2);
    if (si == 0) { flags_zc(1, 0); return; }
    for (;;) {
        al = C8(vars + 4);
        if (al != C8(si)) break;
        ah = C8(si + 1);
        di = (uint16_t)(C16(si + 4) << 1);
        ds = C16(OVL_DATA + 2);
        bx = C16(OVL_DATA);
        di = M16(ds, bx + di) + C16(si + 2);
        ds = C16(OVL_MAP + 2);
        bx = C16(OVL_MAP);
        SET8(ds, bx + di, ah);
        di = C16(si + 2);
        cx = di - C16(vars + 8);
        if (!(cx & 0x8000) && cx <= 0x14) {
            bx = C16(si + 4);
            cx = bx - C16(vars + 10);
            if (!(cx & 0x8000) && cx <= 0x0C) {
                uint16_t step = si;
                ovl_draw_tile();
                bx = step;
                if (C8(vars + 6) & 1) {
                    al = C8(vars + 7);
                    ah = 0;
                    cx = 0;
                    es = cx;
                    cx = (uint16_t)(C16(bx + 2) << 4);
                    dx = cx + 0x0F;
                    si = (uint16_t)(C16(bx + 4) << 4);
                    di = si + 0x0F;
                    collide_with_player();
                }
                si = step;
                ax = C16(si + 6);
                if (ax) play_sound();
            }
        }
        si += 8;
        if (C8(si) == 0xFF) si = C16(vars);
    }
    C16(vars + 2) = si;
    C8(vars + 4)++;
    al = C8(vars + 5);
    C8(vars + 4) &= al;
    flags_zc(C8(vars + 4) == 0, 0);
}

/* the burst of enemy si with no energy: 1 when it is over (and an item may have dropped) */
int ovl_burst_drop(const OvlDrops *d)
{
    if (!ovl_bursting()) return 0;
    ovl_drop_item(d->seed, d->next_drop, d->items, d->items_dropped);
    return 1;
}

/* the hoppers first..last: stand (frame stand), then after a random wait hop (frame hop, 8 a
   frame across, 0Dh up) toward the player, turning back at their limits (x max 0Ah, x min 0Ch)
   and at walls; one hit destroys them. move_x, +2: this frame's move across and up */
void ovl_hoppers(const OvlDrops *d, uint16_t first, uint16_t last, uint16_t move_x, uint16_t stand, uint16_t hop)
{
    uint16_t sds = ds, sdi = di;
    ax = OVL_SEG;
    ds = ax;
    for (si = first; si <= last; si += OBJ_SIZE) {
        if (!(OB(si, O_FLAGS) & 0x80)) continue;
        di = OW(si, O_FRAME);
        al = 0;
        queue_sprite();
        if (C8(d->screen) & 0x80) continue;
        if (OB(si, O_ENERGY) == 0) { ovl_burst_drop(d); continue; }
        C16(move_x) = 0;
        C16(move_x + 2) = 0;
        if (!(OW(si, O_STATE) & 0x80)) {           /* standing */
            OW(si, O_FRAME) = stand;
            if (--OB(si, O_ANIM) != 0) goto move;
            ovl_rand(d->seed);
            ax = rol16(ax, 3);
            al = (al & 7) + 8;
            OB(si, O_ANIM) = al;
            OW(si, O_FRAME) = hop;
            OW(si, O_STATE) = 0x80;
            C16(move_x + 2) = 0xFFF3;
            cl = 0;
            es = C16(OVL_PLAYER + 2); bx = C16(OVL_PLAYER);
            ax = OW(si, O_X);
            if (ax >= M16(es, bx)) cl--;
            if (ax > OW(si, 0x0A)) cl = 0xFF;
            else if (ax <= OW(si, 0x0C)) cl = 0;
            OB(si, O_FACE) = cl;
        }
        C16(move_x) = 8;
        if (OB(si, O_FACE) & 0x80) C16(move_x) = -C16(move_x);
    move:
        cx = C16(move_x);
        move_object_x();
        uint16_t met = dx;
        OW(si, O_X) += cx;
        bx = 0;
        cx = C16(move_x + 2);
        ah = 2;
        move_object_y();
        OW(si, O_Y) += cx;
        ax = met;
        if (dl == 0 && al != 0) OB(si, O_FACE) = ~OB(si, O_FACE);   /* a wall, in the air */
        ah = 0x80;
        ovl_collide();
        if (cl) ovl_kill();
    }
    flags_zc(0, 0);
    di = sdi;
    ds = sds;
}
