/* sprite_queue.c - Mega Man (MM1): the sprites queued for a frame, the end of a frame, the
 * player's start position and starting a sound. */
#include "stage_play.h"

// @lift 3486 near
/* draw every queued sprite (list A, the single slot, list B) and empty the queue */
void draw_queued_sprites(void)
{
    uint16_t sds = ds, ses = es, ssi = si, sdi = di;
    for (bx = SPRQ_A; bx < sprq_a_end; bx += 0x14) call_asm(VID_DRAW_SPRITE);
    sprq_a_end = SPRQ_A;
    if (sprq_one_used) { bx = SPRQ_ONE; call_asm(VID_DRAW_SPRITE); }
    sprq_one_used = 0;
    for (bx = SPRQ_B; bx < sprq_b_end; bx += 0x14) call_asm(VID_DRAW_SPRITE);
    set_cf(0); set_zf(bx == sprq_b_end);            /* from the loop's last compare */
    sprq_b_end = SPRQ_B;
    ds = sds; es = ses; si = ssi; di = sdi;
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

// @lift 34DB far
/* queue a sprite: si = object (x, y, facing at +15h; through ds), di = frame (offsets, size,
   data), al = 40h the single slot, 80h list A, else list B. The sprite is clipped to the
   screen. cf set if it was queued (visible and room for it). ax..dx changed */
void queue_sprite(void)
{
    uint16_t sds = ds, ses = es, ssi = si, sdi = di;
    es = SEG_DATA0;
    ah = D8(si + O_FACE);
    bx = D16(di + 0x0C);                            /* width in pixels */
    cx = D16(di + 0x08);                            /* x offset */
    if (ah & 0x80) cx = -(uint16_t)(cx + bx);       /* facing left: mirrored */
    cx += D16(si + O_X);
    dx = D16(di + 0x0A) + D16(si + O_Y);
    si = D16(di + 0x0E);                            /* the sprite's data */
    ds = D16(di + 0x10);

    uint16_t slot;
    if (al & 0x40) slot = SPRQ_ONE;
    else if (al & 0x80) {
        slot = sprq_a_end;
        qs_cmp(slot, 0x4D0);
        if (slot > 0x4D0) goto rejected;
    } else {
        slot = sprq_b_end;
        qs_cmp(slot, 0x750);
        if (slot > 0x750) goto rejected;
    }
    di = slot;
    V8(slot) = al;
    V8(slot + 1) = ah;

    /* on screen across? */
    ax = (scroll_x & 0xFFF0) + 0x14F;
    qs_cmp(cx, ax);
    if (cx > ax) goto rejected;
    cx += bx;
    ax -= 0x14F;
    qs_cmp(cx, ax);
    if (cx <= ax) goto rejected;
    cx -= bx;
    bl = D8(si + 1);                                /* height */
    ax = (scroll_y & 0xFFF0) + 0xCF;
    qs_cmp(dx, ax);
    if (dx > ax) goto rejected;
    dx += bx;
    ax -= 0xCF;
    qs_cmp(dx, ax);
    if (dx <= ax) goto rejected;
    dx -= bx;

    ax = D8(si);
    V8(slot + 2) = al; V16(slot + 4) = ax;          /* width in bytes */
    al = D8(si + 1);
    V8(slot + 3) = al; V16(slot + 6) = ax;          /* rows */
    V16(slot + 8) = D16(si + 2);
    si += 5;
    ax = scroll_y & 0xFFF0;
    dx -= ax;
    if (dx & 0x8000) {                              /* starts above the screen: skip rows */
        bx = 0;
        dx = -dx;
        V8(slot + 3) -= dl;
    } else {
        bx = dx;
        dx = 0;
    }
    ax = V8(slot + 3) + bx;
    bx <<= 1;
    ax -= 0xD0;
    if ((int16_t)(ax + 0xD0) > 0xD0) V8(slot + 3) -= al;   /* runs off the bottom: fewer rows */
    V16(slot + 0x0A) = cx;
    V16(slot + 0x0C) = bx;
    V16(slot + 0x0E) = dx;
    V16(slot + 0x10) = si;
    V16(slot + 0x12) = ds;
    if (V8(slot) & 0x40) {
        V8(slot) &= 0x3F;
        qs_inc8(sprq_one_used++);
    } else if (V8(slot) & 0x80) {
        V8(slot) &= 0x7F;
        qs_add(slot, 0x14);
        di = slot + 0x14;
        sprq_a_end = di;
    } else {
        qs_add(slot, 0x14);
        di = slot + 0x14;
        sprq_b_end = di;
    }
    set_cf(1);
    goto done;
rejected:
    set_cf(0);
done:
    ds = sds; es = ses; si = ssi; di = sdi;
}

// @lift 3601 near
/* end of a frame: draw the queued sprites, step the animation counters, show the frame (bx = the
   video routine's argument for next time) and make the next frame's camera the current one */
void finish_frame(void)
{
    uint16_t sds = ds, ssi = si, sdi = di;
    draw_queued_sprites();
    ax = SEG_DATA0;
    ds = ax;
    anim_tick++;
    /* four counters, each counting 2,1,0 and stepping the next one when it wraps */
    for (int i = 0; i < 4; i++) {
        if (!(--DATA8(0x882A + i) & 0x80)) break;
        DATA8(0x882A + i) = 2;
    }
    call_asm(VID_PRESENT);
    scroll_x = cam_x_next;
    DATA16(0x8808) = DATA16(0x881A);
    DATA16(0x8806) = cam_tile_x;
    scroll_y = cam_y_next;
    DATA16(0x880E) = DATA16(0x8820);
    DATA16(0x880C) = cam_tile_y;
    DATA16(0x87FE) = DATA16(0x8810);
    ax = DATA16(0x8812);
    DATA16(0x8800) = ax;
    DATA16(0x8812) = bx;
    ds = sds; si = ssi; di = sdi;
}

// @lift 3679 near
/* put the player at the stage's start (the overlay says where) and the camera on him.
   al != 0: weapons refilled. Leaves ds = data segment, es = code segment */
void place_player_at_start(void)
{
    ds = SEG_DATA0;
    es = SEG_STAGE_BUF;
    if (al) for (int w = 0; w < 3; w++) weapon_energy(w) = 0x20;
    weapon = 0;
    explode_timer = 0;
    cx = SEG_STAGE_BUF;
    call_far(M16(SEG_CODE0, STAGE_START + 2), V16(STAGE_START), 0);
    DATA16(0x8806) = ax; cam_tile_x = ax;
    DATA16(0x880C) = bx; cam_tile_y = bx;
    bx <<= 1;
    ax += DATA16(map_rows + bx) + stage_map;
    DATA16(0x87FE) = ax; DATA16(0x8810) = ax;
    ax = DATA16(0x8806) << 4;
    bx = DATA16(0x880C) << 4;
    scroll_x = ax; cam_x_next = ax;
    scroll_y = bx; cam_y_next = bx;
    cx = 0;
    DATA16(0x8808) = 0; DATA16(0x881A) = 0;
    DATA16(0x880E) = 0; DATA16(0x8820) = 0;
    ax += 0xA0;
    bx += 0x80;
    cx = SEG_CODE0;
    es = SEG_CODE0;
    bx -= V16(0x0783);
    V16(PLAYER + O_X) = ax;
    V16(PLAYER + O_Y) = bx;
    V8(PLAYER + O_FLAGS) &= 0xDF;
    V16(PLAYER + O_FRAME) = 0x077D;                 /* standing */
    V8(PLAYER + O_FACE) = 0;
    V16(PLAYER + O_VX) = 0;
    V16(PLAYER + O_VY) = 0;
    V16(PLAYER + O_STATE) = 0;
    call_asm(VID_SHOW_STAGE);
}

// @lift 3747 far
/* start sound ax (0-12) on the PC speaker, if sound is on. bx kept */
void play_sound(void)
{
    if (sound_on == 0) { set_cf(0); set_zf(1); return; }
    if (ax > 0x0C) { set_cf(0); set_zf(0); return; }
    ax = V16(0x0246 + 2 * ax);                      /* the sound's divisors */
    V16(0x0260) = ax;                               /* the timer interrupt plays them */
    al = inb(0x61) | 3;
    outb(0x61, al);                                 /* speaker on */
    set_if(1);
    set_cf(0); set_zf(0);
}
