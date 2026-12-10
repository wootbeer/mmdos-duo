/* player_weapons.c - Mega Man 3: firing the Mega Buster and the six weapons, moving the
 * shots, shots breaking blocks, items, and enemies touching the player or being shot.
 *
 * Plain C, with @lift wrappers for register code (see player_move.c). Where what the original
 * leaves in the registers comes from the last turn of a loop (the shots), the wrapper runs the
 * loop itself, a plain call a turn, and sets the registers after each as the original does. */
#include "player.h"

/* ---- firing ---- */

/* the weapons: the energy a shot costs, three shots at once (and their y speeds), the shot's
   phys bits and animation */
typedef struct { uint8_t cost, three, phys; uint16_t anim; int16_t vy[3]; } Weapon;
static const Weapon weapons[7] = {
    { 0, 0, 0, ANIM_BUSTER, { 0 } },            /* the Mega Buster: any free slot, free */
    { 3, 0, 0, ANIM_SHOT1, { 0 } },
    { 3, 0, 0, ANIM_SHOT2, { 0 } },             /* swings back and forth */
    { 2, 1, PHYS_GRAVITY, ANIM_SHOT3, { -6, -3, 0 } },     /* three, falling */
    { 2, 0, 0, ANIM_SHOT4, { 0 } },
    { 4, 1, 0, ANIM_SHOT5, { 0, -2, -4 } },     /* three, spreading up */
    { 2, 0, 0, ANIM_SHOT6, { 0 } },
};
static int weapon_index(void) { return weapon < 6 ? weapon : 6; }

/* where a shot leaves the player (from his hot spot): 18h in front, at the gun's height for
   what he is doing; and its speed, 12 his way */
typedef struct { int16_t speed, x, y; } Gun;
static Gun gun_of(const Mm3Obj *p)
{
    Gun g = { 0xC, 0x18, -5 };
    if (p->state & STATE_AIR) g.y = -5;
    else if (p->state & STATE_ON_LADDER) g.y = -8;
    else if (p->state & STATE_SLIDE) g.y = 9;
    if (p->facing & 0x80) { g.speed = -g.speed; g.x = -g.x; }
    return g;
}

/* a single shot's speed for weapon w */
static int16_t shot_speed(int w, int16_t speed)
{
    return w == 1 ? speed >> 1 : w == 2 ? (speed >> 3) * 2 : speed;
}

static void shot_launch(Mm3Obj *s, const Weapon *wp, uint16_t x, uint16_t y, int16_t vx, int16_t vy)
{
    s->flags |= OBJ_ACTIVE;
    s->phys = wp->phys;
    s->facing = vx < 0 ? 0xFF : 0;
    s->anim = wp->anim;
    s->vx = vx;
    s->vy = vy;
    s->y = y;
    s->x = x;
}

/* the shot's box from its animation (the routine 8143, charged as when the original calls it) */
static void shot_box(Mm3Obj *s)
{
    CHARGED(obj_set_box, obj_box_from_frame(s, s->anim));
}

enum { SHOT_NO_ROOM = 0, SHOT_FIRED = 1, SHOT_NO_ENERGY = -1 };

/* fire the current weapon from the player into shot slot k (a free one). The weapons other
   than the Mega Buster need the first slot (the three-shot ones all three) and energy */
static int weapon_shoot(Mm3Obj *p, int k)
{
    int w = weapon_index();
    const Weapon *wp = &weapons[w];
    if (w != 0) {
        if (k != 0) return SHOT_NO_ROOM;
        if (wp->three && ((shot_obj(1)->flags & OBJ_ACTIVE) || (shot_obj(2)->flags & OBJ_ACTIVE))) return SHOT_NO_ROOM;
        if (weapon_energy(w) < wp->cost) return SHOT_NO_ENERGY;
        weapon_energy(w) -= wp->cost;
    }
    Gun g = gun_of(p);
    uint16_t x = p->x + g.x, y = p->y + g.y;
    if (wp->three) {                        /* each a quarter slower than the one before */
        int16_t slower = g.speed >> 2;
        for (int i = 0; i < 3; i++) shot_launch(shot_obj(i), wp, x, y, (int16_t)(g.speed - i * slower), wp->vy[i]);
        for (int i = 0; i < 3; i++) shot_obj(i)->step = 6;
        for (int i = 0; i < 3; i++) shot_box(shot_obj(i));
    } else {
        Mm3Obj *s = shot_obj(k);
        shot_launch(s, wp, x, y, shot_speed(w, g.speed), 0);
        if (w == 2) { s->swing = s->vx; s->step = 6; s->count = 2; }
        shot_box(s);
    }
    sound_start(SOUND_SHOT);
    sh_sound_at(SOUND_SHOT, p->x);
    return SHOT_FIRED;
}

#if GAME_LIFT
// @lift C485 near plain=weapon_shoot
/* si = the player, di = the free shot slot */
void weapon_fire(void)
{
    weapon_shoot(obj_at(si), (di - SHOT0) / OBJ_SIZE);
}
#endif /* GAME_LIFT */

/* the first free shot slot, SHOTS if none */
static int free_shot(void)
{
    int k = 0;
    while (k < SHOTS && (shot_obj(k)->flags & OBJ_ACTIVE)) k++;
    return k;
}

/* fire pressed: fire into the first free shot slot (not while pushed back by a hit).
   SHOT_FIRED, or why not */
int fire_pressed(void)
{
    if (!(input_bits & INPUT_FIRE_PRESSED)) return SHOT_NO_ROOM;
    input_bits &= ~INPUT_FIRE_PRESSED;
    Mm3Obj *p = player_obj();
    if ((p->flags & OBJ_HURT) && !(p->timer & 0x10)) return SHOT_NO_ROOM;
    int k = free_shot();
    return k < SHOTS ? weapon_shoot(p, k) : SHOT_NO_ROOM;
}

#if GAME_LIFT
// @lift C816 near plain=fire_pressed
/* as the original leaves the registers: es = si = the map segment if fire was not pressed
   (or the player is pushed back); else si = the player, di = the slot (DEBRIS: none free), bx =
   the speed, dx, cx = the shot's place (from the player, if it did not fire); after a shot si,
   di = the last shot boxed and its frame, ax as sound_play leaves it */
void fire_button(void)
{
    Mm3Obj *p = player_obj();
    int pressed = input_bits & INPUT_FIRE_PRESSED;
    int pushed = (p->flags & OBJ_HURT) && !(p->timer & 0x10);
    int k = free_shot(), w = weapon_index();
    Gun g = gun_of(p);
    es = map_seg();
    int r = fire_pressed();
    if (!pressed || pushed) { si = es; set_cf(0); set_zf(1); return; }
    si = PLAYER;
    if (k == SHOTS) { di = DEBRIS; set_cf(0); set_zf(0); return; }
    di = obj_off(shot_obj(k));
    ax = weapon < 6 ? 0xFFFF : weapon - 6;  /* what its count down to the weapon leaves */
    if (r != SHOT_FIRED) {
        bx = (uint16_t)g.speed; dx = (uint16_t)g.x; cx = (uint16_t)g.y;
        set_cf(r == SHOT_NO_ENERGY); set_zf(0);
        return;
    }
    dx = p->x + g.x; cx = p->y + g.y;
    if (weapons[w].three) { bx = (uint16_t)(g.speed - 2 * (g.speed >> 2)); k = 2; }
    else bx = (uint16_t)shot_speed(w, g.speed);
    si = obj_off(shot_obj(k)); di = shot_obj(k)->anim;
    sound_regs(SOUND_SHOT);
    set_cf(0); set_zf(!sound_on);
}
#endif /* GAME_LIFT */

/* ---- the shots ---- */

/* a block breaks: five pieces fly out from (x, y) for 1Ch frames - not reached by the tests */
static void debris_burst(uint16_t x, uint16_t y)
{
    static const uint8_t kind[DEBRIS_PIECES] = { 0x0B, 0x0D, 0x0F, 0x11, 0x13 };
    static const int16_t vx[DEBRIS_PIECES] = { 5, -15, 12, -12, 10 };
    static const int16_t vy[DEBRIS_PIECES] = { -5, -7, 4, 14, -3 };
    /* pieces 0, 2 left of the block, 1, 3 right; 0, 3 above, 1, 2 below; 4 on it */
    static const int8_t off_x[DEBRIS_PIECES] = { -5, 5, -5, 5, 0 }, off_y[DEBRIS_PIECES] = { -5, 5, 5, -5, 0 };
    block_debris_on = 0x1C;
    for (int k = 0; k < DEBRIS_PIECES; k++) {
        Mm3Obj *d = debris_obj(k);
        d->flags = OBJ_ACTIVE;
        d->phys = kind[k];
        d->damage = 1;
        d->piece_vx = vx[k];
        d->piece_vy = vy[k];
        d->x = x + off_x[k];
        d->y = y + off_y[k];
    }
    Mm3Obj *big = debris_obj(4);            /* the last piece is big: 27h across around the block */
    big->left = x - 0x14; big->right = x + 0x13;
    big->top = y - 0x14; big->bottom = y + 0x13;
    sound_start(SOUND_BLOCK_BREAKS);
    sh_sound_at(SOUND_BLOCK_BREAKS, x);
}

#if GAME_LIFT
// @lift C850 near plain=debris_burst
/* si = the shot */
void block_debris(void)
{
    debris_burst(obj_at(si)->x, obj_at(si)->y);
}
#endif /* GAME_LIFT */

/* redraw the map tile at (col, row) (the video driver; ds and es kept for the register code) */
static void vid_draw_map_tile(uint16_t col, uint16_t row, uint8_t tile)
{
#if GAME_LIFT
    uint16_t sds = ds, ses = es;
    ah = tile; di = col; bx = row;
    call_asm(drv_entry(DRV_DRAW_MAP_TILE));
    es = ses; ds = sds;
#else
    DRV_ARG(DRV_DRAW_MAP_TILE, col, draw_map_tile(tile, col, row));
#endif
}

/* the shot where it is: a column of breakable blocks there breaks if this weapon breaks it
   (the whole column, each block to its next tile, redrawn) and stops the shot; so does any
   other wall */
static void shot_against_map(Mm3Obj *s)
{
    Mm3Map *m = mm3_map();
    uint16_t col = s->x >> 4, row = s->y >> 4;
    uint16_t i = col + map_row_start(row);
    uint8_t t = m->cell[i];
    if (!(m->breaks[t] & TILE_BREAKABLE)) {
        if (m->solid[t] & (TILE_WALL_LEFT | TILE_WALL_RIGHT)) s->flags &= ~OBJ_ACTIVE;
        return;
    }
    if (block_debris_on) { s->flags &= ~OBJ_ACTIVE; return; }
    do { i -= map_stride; row--; } while (m->breaks[m->cell[i]] & TILE_BREAKABLE);
    i += map_stride; row++;                 /* the top of the column */
#if GAME_LIFT
    es = map_seg(); di = i; ax = weapon;
    call_asm(ASM_BREAKS_BLOCK);
    int broke = get_cf();
#else
    int broke;
    CHARGED(breakable_hit, broke = breakable_hits(i));
#endif
    if (!broke) {
        sound_start(SOUND_CLINK);
        sh_sound_at(SOUND_CLINK, s->x);
        s->flags &= ~OBJ_ACTIVE;
        return;
    }
    debris_burst(s->x, s->y);
    for (;; i += map_stride, row++) {
        uint8_t b = m->breaks[m->cell[i]];
        if (!(b & TILE_BREAKABLE)) break;
        m->cell[i] += 1 + ((b & 0xC) ? 1 + ((b & 8) ? 1 : 0) : 0);
        vid_draw_map_tile(col, row, m->cell[i]);
    }
    s->flags &= ~OBJ_ACTIVE;
}

#if GAME_LIFT
// @lift C921 near plain=shot_against_map
/* si = the shot (di, bx = its x, y): zf = it is gone */
void shot_hits_map(void)
{
    Mm3Obj *s = obj_at(si);
    shot_against_map(s);
    set_cf(0); set_zf(!(s->flags & OBJ_ACTIVE));
}
#endif /* GAME_LIFT */

/* the shot's animation: three frames 12h apart, stepping down from 5 */
static uint16_t three_frames(Mm3Obj *s)
{
    if ((int8_t)--s->step < 0) s->step = 5;
    return s->anim + (s->step >= 2 ? FRAME_SIZE : 0) + (s->step >= 4 ? FRAME_SIZE : 0);
}

/* two frames, the second while the step has this bit */
static uint16_t two_frames(Mm3Obj *s, uint8_t bit)
{
    return s->anim + ((++s->step & bit) ? FRAME_SIZE : 0);
}

/* the frame to draw a shot with, by the weapon; weapon 2's swings (its speed turns at 10h
   either way, and it goes after two stops), weapon 3's fall */
static uint16_t shot_animate(Mm3Obj *s)
{
    uint16_t anim;
    switch (weapon) {
    case 0: return s->anim;
    case 1: return two_frames(s, 1);
    case 2:
        anim = three_frames(s);
        s->vx += s->swing;
        if (s->vx == 0 && --s->count == 0) { s->flags &= ~OBJ_ACTIVE; return anim; }
        if (s->vx == 0x10 || s->vx == -0x10) s->swing = -s->swing;
        return anim;
    case 3:
        anim = three_frames(s);
        s->vy++;
        return anim;
    case 4: return two_frames(s, 2);
    case 5: return three_frames(s);
    default: return two_frames(s, 2);
    }
}

/* how a shot's frame went */
enum { SHOT_IDLE, SHOT_OFF_SCREEN, SHOT_STOPPED, SHOT_MOVED };

/* one shot's frame: animate, draw, the map, move. A shot off the screen or stopped goes */
static int shot_frame(Mm3Obj *s)
{
    if (!(s->flags & OBJ_ACTIVE)) return SHOT_IDLE;
    uint16_t anim = shot_animate(s);
    if (!obj_draw(s, anim, 0)) { s->flags &= ~OBJ_ACTIVE; return SHOT_OFF_SCREEN; }
    shot_against_map(s);
    if (!(s->flags & OBJ_ACTIVE)) return SHOT_STOPPED;
    s->left += s->vx; s->x += s->vx; s->right += s->vx;
    s->top += s->vy; s->y += s->vy; s->bottom += s->vy;
    return SHOT_MOVED;
}

/* the shots' frame */
void shots_frame(void)
{
    for (int k = 0; k < SHOTS; k++) shot_frame(shot_obj(k));
}

#if GAME_LIFT
// @lift C9D4 near plain=shots_frame
/* the registers as the original leaves them, from the last shot that ran: what the sprite
   code left; then, if it got to the map, es = the map, cx, dx = its column and row, di = the
   map index, bx = the tile there; ax = its y speed if it moved */
void shots_update(void)
{
    for (int k = 0; k < SHOTS; k++) {
        Mm3Obj *s = shot_obj(k);
        int r = shot_frame(s);
        if (r < SHOT_STOPPED) continue;
        uint16_t x = s->x, y = s->y;
        if (r == SHOT_MOVED) { x -= s->vx; y -= s->vy; ax = (uint16_t)s->vy; }
        es = map_seg();
        cx = x >> 4; dx = y >> 4;
        di = (x >> 4) + map_row_start(y >> 4);      /* (worked out in place, as the original) */
        bx = mm3_map()->cell[di];
    }
    si = DEBRIS;
    set_cf(0); set_zf(0);
}
#endif /* GAME_LIFT */

/* ---- touching ---- */

/* the player picks up item n (its type byte): a life or an energy tank (8 at most), health or
   the weapon's energy, +10 or +2 (20h at most) - not reached by the tests */
static void item_take(uint8_t n)
{
    Mm3Obj *p = player_obj();
    switch (n) {
    case ITEM_LIFE: if (lives < 8) lives++; break;
    case ITEM_TANK: if (energy_tanks < 8) energy_tanks++; break;
    case ITEM_HEALTH_BIG:
    case ITEM_HEALTH:
        p->health += n == ITEM_HEALTH_BIG ? 0xA : 2;
        if (p->health > 0x20) p->health = 0x20;
        break;
    default:
        if (weapon == 0) break;
        weapon_energy(weapon) += n == ITEM_ENERGY_BIG ? 0xA : 2;
        if (weapon_energy(weapon) > 0x20) weapon_energy(weapon) = 0x20;
        break;
    }
    sound_start(SOUND_ITEM);
    sh_sound_at(SOUND_ITEM, player_obj()->x);
}

#if GAME_LIFT
// @lift CAF3 near plain=item_take
/* al = the item */
void item_pickup(void)
{
    item_take(al);
}
#endif /* GAME_LIFT */

/* do the boxes of a and b overlap? */
static int boxes_meet(const Mm3Obj *a, const Mm3Obj *b)
{
    return !(a->left > b->right || a->right < b->left || a->top > b->bottom || a->bottom < b->top);
}

/* the enemy e (its type: 3Fh an item number, 80h it can be shot) against the player and the
   shots: the player picks up an item or is hurt (weapon 2's shot shields him), and shots that
   hit it go. Returns the shots that hit, 1 for an item picked up */
uint8_t touch_player(Mm3Obj *e, uint8_t type)
{
    Mm3Obj *p = player_obj();
    touch_type = type;
    if (((type & 0x3F) || (!(cheats & CHEAT_INVINCIBLE) && !GOD_MODE && !(p->flags & OBJ_HURT))) && boxes_meet(p, e)) {
        if (type & 0x3F) { item_take(type); return 1; }
        if (!(weapon == 2 && (shot_obj(0)->flags & OBJ_ACTIVE))) {
            sound_start(SOUND_HURT);
            sh_sound_at(SOUND_HURT, p->x);
            p->state = STATE_JUMP;
            p->timer = 0;
            p->flags |= OBJ_HURT;
            if ((int8_t)p->health <= (int8_t)e->damage) { p->health = 0; player_status = STATUS_DEAD; }
            else p->health -= e->damage;
        }
    }
    if (!(type & 0x80)) return 0;
    shots_hit = 0;
    for (int k = 0; k < SHOTS; k++) {
        Mm3Obj *s = shot_obj(k);
        if (!(s->flags & OBJ_ACTIVE) || !boxes_meet(s, e)) continue;
        s->flags &= ~OBJ_ACTIVE;
        sound_start(SOUND_SHOT_HIT);
        sh_sound_at(SOUND_SHOT_HIT, e->x);
        shots_hit++;
    }
    return shots_hit;
}

#if GAME_LIFT
/* the registers the original's box test leaves: ax..dx = the box of o */
static void box_regs(const Mm3Obj *o)
{
    ax = o->left; bx = o->right; cx = o->top; dx = o->bottom;
}

/* touch_player, leaving the registers as the routine (enemy_touch) does: cl = the shots that
   hit, ah = the weapon. As the original: di = PLAYER or DEBRIS, ax..dx = the box it tested last
   (ax as sound_play leaves it after a hit; al = the damage after hurting the player) */
uint8_t touch_player_regs(Mm3Obj *e, uint8_t type)
{
    Mm3Obj *p = player_obj();
    int tests_player = (type & 0x3F) || (!(cheats & CHEAT_INVINCIBLE) && !GOD_MODE && !(p->flags & OBJ_HURT));
    int meets = tests_player && boxes_meet(p, e);
    int shield = weapon == 2 && (shot_obj(0)->flags & OBJ_ACTIVE);
    int active[SHOTS];
    for (int k = 0; k < SHOTS; k++) active[k] = shot_obj(k)->flags & OBJ_ACTIVE;
    uint8_t hits = touch_player(e, type);
    di = PLAYER;
    if (tests_player) box_regs(p);
    if (meets && (type & 0x3F)) { sound_regs(SOUND_ITEM); cl = 1; return hits; }  /* as item_pickup leaves them */
    if (meets && !shield) { sound_regs(SOUND_HURT); al = e->damage; }
    cl = 0;
    set_cf(0); set_zf(!(type & 0x80));
    if (!(type & 0x80)) return hits;
    for (int k = 0; k < SHOTS; k++) {
        if (!active[k]) continue;
        Mm3Obj *s = shot_obj(k);
        box_regs(s);
        if (!(s->flags & OBJ_ACTIVE)) sound_regs(SOUND_SHOT_HIT);     /* it hit */
    }
    di = DEBRIS;
    cl = hits;
    ah = (uint8_t)weapon;
    set_cf(0); set_zf(1);
    return hits;
}

// @lift CB61 near plain=touch_player
/* si = the enemy, ah = its type: see touch_player_regs */
void enemy_touch(void)
{
    touch_player_regs(obj_at(si), ah);
}
#endif /* GAME_LIFT */
