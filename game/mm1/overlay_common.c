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
    if (last && last->off == off && !strcmp(last->overlay, ovl_name)) { last->fn(); return; }
    for (int i = 0; i < mm1_nlifted; i++) {
        const Lifted *l = &mm1_lifted[i];
        if (l->overlay && l->off == off && !strcmp(l->overlay, ovl_name)) {
            last = l;
            l->fn();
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
