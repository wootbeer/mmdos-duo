/* tile_collision.c - Mega Man (MM1): moving an object through the stage map. The map is one byte
 * per 16x16 tile; the tile tables in the data segment say what each tile is (object.h).
 *
 * Plain C (docs/CONVERTING.md): the work of each routine is a function with parameters and a
 * result, and the @lift function after it is the routine for register code. The stage overlays'
 * register code calls move_object_x and move_object_y (with the object in their own segment), so
 * those two wrappers are exact; the others only plain C calls, and they keep to their comment. */
#include "stage_play.h"

/* the friction of a kind of ground (attr bits 4-6); 80h + n: 1, on the frames where tick & n is 0 */
#define friction_of(attr) V16(0x0B13 + (((attr) & 0x70) >> 3))

/* the original's clamp to -8..8 */
static int16_t clamp8(int16_t v) { return v < -8 ? -8 : v > 8 ? 8 : v; }

/* the map index of the tile at pixel (x, y) */
uint16_t mm1_map_index(uint16_t x, uint16_t y)
{
    return (uint16_t)((x >> 4) + map_row_start(y >> 4));
}

// @lift 376C near plain=mm1_map_index
/* bx = x, di = y: bx = the tile there, di = its row * 2 */
void tile_under(void)
{
    uint16_t i = mm1_map_index(bx, di);
    di = (di & 0xFFF0) >> 3;
    bx = map_cell(i);
    set_cf(0); set_zf(1);                           /* xor bh, bh */
}

/* the object's x speed carries on from frame to frame. This frame's move (move_dx) adds to it,
   up to 8. Without one, or against it, it falls toward 0 by the friction of the ground under it
   (one more against a move; on some ground only on some frames), but not on a conveyor. o->vx
   gets the new speed, and move_dx too where it changes. Returns 1 if it pushed with a move;
   *slowed = 1 if friction slowed it */
static int mm1_obj_friction(Mm1Obj *o, uint8_t attr, uint8_t *slowed)
{
    int16_t want = (int16_t)move_dx, speed = o->vx;
    if (speed == 0) { o->vx = want; return 0; }
    int push = want != 0;
    if (push && (speed ^ want) >= 0) {             /* the same way: faster */
        o->vx = clamp8((int16_t)(want + speed));
        move_dx = (uint16_t)o->vx;
        return 1;
    }
    if (attr & ATTR_CONVEYOR) { o->vx = want; return push; }
    *slowed = 1;
    uint16_t slow = friction_of(attr);
    if (slow & 0x80) {                              /* only on some frames */
        slow = !(anim_tick & (slow & 0x7F));
        if (!slow) push = 0;
    }
    slow += push;
    if (speed >= 0) { speed = (int16_t)(speed - slow); if (speed < 0) speed = 0; }
    else { speed = (int16_t)(speed + slow); if (speed >= 0) speed = 0; }
    o->vx = speed;
    move_dx = (uint16_t)speed;
    return push;
}

// @lift 378A near plain=mm1_obj_friction
/* si = the object (ds), ah = the ground's attributes, move_dx = the wanted move: cx = the new
   speed, dl = 1 if it pushed with a move */
void mm1_apply_friction(void)
{
    Mm1Obj *o = mm1_obj(ds, si);
    uint8_t slowed = 0;
    dl = (uint8_t)mm1_obj_friction(o, ah, &slowed);
    cx = (uint16_t)o->vx;
}

/* a conveyor belt (ATTR_CONVEYOR, its push in bits 4-6) adds to move_dx, which stays within 8.
   Not reached by the tests */
static void mm1_obj_conveyor(uint8_t attr)
{
    if (!(attr & ATTR_CONVEYOR)) return;
    int16_t push = (int16_t)((attr & 0x70) - 0x40);
    if (push >= 0) push += 0x10;
    move_dx = (uint16_t)clamp8((int16_t)((push >> 3) + (int16_t)move_dx));
}

// @lift 3807 near plain=mm1_obj_conveyor
/* ah = the ground's attributes */
void apply_conveyor(void)
{
    mm1_obj_conveyor(ah);
}

/* n tiles from map index i, step apart: their flags, the worst damage, the last tile. A door
   (TILE_DOOR) goes to door_tile */
static Mm1Scan mm1_scan_tiles(uint16_t i, uint16_t n, uint16_t step)
{
    Mm1Tiles *t = mm1_tiles();
    Mm1Scan s = { 0, 0, 0, 0 };
    do {
        uint8_t tile = map_cell(i);
        uint8_t harm = t->damage[tile] & 0x7F;
        if (harm > s.damage) s.damage = harm;
        s.flags |= t->flags[tile];
        if (t->flags[tile] & TILE_DOOR) door_tile = i;
        s.last = tile;
        i += step;
    } while (--n);
    s.end = i;
    return s;
}

/* the registers a scan leaves (down a column: cf from the last step's add) */
static void scan_regs(Mm1Scan s, int column)
{
    dl = s.flags; dh = s.damage; bx = s.last; di = s.end; cx = 0;
    al = mm1_tiles()->flags[s.last];
    set_cf(column && s.end < map_width); set_zf(s.end == 0);
}

/* the tiles down the column at x, from the row of top to that of bottom - 1 */
Mm1Scan mm1_scan_down(uint16_t x, uint16_t top, uint16_t bottom)
{
    uint16_t rows = (uint16_t)(bottom - 1 - (top & 0xFFF0)) >> 4;
    return mm1_scan_tiles((uint16_t)((x >> 4) + map_row_start(top >> 4)), rows + 1, map_width);
}

// @lift 383A near plain=mm1_scan_down
/* di = x, bx = top, cx = bottom: dl = the tiles' flags, dh = the worst damage, bx = the last
   tile, al = its flags, di = the map index after it */
void scan_tiles_down_column(void)
{
    scan_regs(mm1_scan_down(di, bx, cx), 1);
}

/* the tiles along the row of y, from the column of left to that of right */
Mm1Scan mm1_scan_across(uint16_t y, uint16_t left, uint16_t right)
{
    uint16_t cols = (uint16_t)(right - (left & 0xFFF0)) >> 4;
    return mm1_scan_tiles((uint16_t)((left >> 4) + map_row_start(y >> 4)), cols + 1, 1);
}

// @lift 3953 near plain=mm1_scan_across
/* bx = y, di = left, cx = right: as scan_tiles_down_column */
void scan_tiles_along_row(void)
{
    scan_regs(mm1_scan_across(bx, di, cx), 0);
}

/* move the object (in segment seg: its frame is there too) sideways by step: friction and
   conveyors first, as its phys bits say, not on a ladder. Then stop at a wall, at the tile's edge */
Mm1Move mm1_obj_move_x(uint16_t seg, Mm1Obj *o, int16_t step)
{
    Mm1Move r = { 0 };
    move_dx = (uint16_t)step;
    r.ladder = (o->state & STATE_ON_LADDER) != 0;
    if (!r.ladder) {                                /* the ground counts */
        r.attr = mm1_tiles()->attr[mm1_tile_at(o->x, (uint16_t)(o->y + mm1_obj_frame(seg, o)->bottom))];
        if (o->phys & PHYS_FRICTION) mm1_obj_friction(o, r.attr, &r.slowed);
        if (o->phys & PHYS_CONVEYORS) mm1_obj_conveyor(r.attr);
    }
    Mm1Frame *f = mm1_obj_frame(seg, o);
    r.frame = o->frame;
    r.box = (uint16_t)(o->y + f->top);
    int16_t move = r.want = (int16_t)move_dx;
    if (move != 0) {
        r.dir = move > 0 ? 1 : -1;
        r.edge = (uint16_t)(o->x + (r.dir > 0 ? f->right : f->left));
        r.scan = mm1_scan_down((uint16_t)(r.edge + move), (uint16_t)(o->y + f->top), (uint16_t)(o->y + f->bottom));
        r.hit = r.scan.flags & (r.dir > 0 ? TILE_WALL_RIGHT : TILE_WALL_LEFT);
        if (r.hit) {                                /* a wall: up to it */
            r.stopped = 1;
            o->vx = 0;
            move_dx = r.dir > 0 ? (uint16_t)((r.edge & 0xF) ^ 0xF) : (uint16_t)-(r.edge & 0xF);
        }
    }
    r.move = (int16_t)move_dx;
    return r;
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
    scan_regs(m->scan, 1);
    cx = (uint16_t)m->move;
    dl = m->hit;
    if (!m->stopped) { di = m->edge; set_cf(0); set_zf(1); }
    else { di = (uint16_t)m->move; set_cf(m->dir < 0 && m->move != 0); set_zf(m->move == 0); }
}

// @lift 388A far plain=mm1_obj_move_x
/* si = the object (ds), cx = the move: cx = the move made, dl = the wall bit that stopped it,
   dh = the damage of the tiles touched. As the original: al = the last tile's flags (or the
   phys bits), ah = the attributes of the ground under it, bx = the last tile (or the box's top),
   di = the wall's distance (or the edge, or the frame) */
void move_object_x(void)
{
    Mm1Obj *o = mm1_obj(ds, si);
    Mm1Move r = mm1_obj_move_x(ds, o, (int16_t)cx);
    mm1_move_x_regs(&r, o->phys);
}

/* gravity: the object's y speed grows by pull and this frame's move_dy, at most 15 either
   way; move_dy gets it too */
static void mm1_obj_gravity(Mm1Obj *o, int8_t pull)
{
    int16_t v = (int16_t)(o->vy + pull + (int16_t)move_dy);
    o->vy = v < -15 ? -15 : v > 15 ? 15 : v;
    move_dy = (uint16_t)o->vy;
}

// @lift 3929 near plain=mm1_obj_gravity
/* si = the object (ds), ah = the pull: bx = the new y speed, dx = ax */
void apply_gravity(void)
{
    Mm1Obj *o = mm1_obj(ds, si);
    int16_t v = (int16_t)(o->vy + (int8_t)ah + (int16_t)move_dy);
    mm1_obj_gravity(o, (int8_t)ah);
    if (v < -15) v = -15;
    set_cf((uint16_t)v < 15); set_zf(v == 15);      /* the clamp's last compare */
    dx = ax; bx = (uint16_t)o->vy;
}

/* move the object (in segment seg) up or down by step, across being its move across (for the
   box): gravity first (by pull), as its phys bits say, not on a ladder. Then land on a floor
   (in a jump only on a ladder top; on a ladder only on a floor that is no ladder) or bump the
   head on a ceiling, and its state says so */
Mm1Move mm1_obj_move_y(uint16_t seg, Mm1Obj *o, int16_t across, int16_t step, int8_t pull)
{
    Mm1Move r = { 0 };
    move_dx = (uint16_t)across;
    move_dy = (uint16_t)step;
    if ((o->phys & PHYS_GRAVITY) && !(o->state & STATE_ON_LADDER)) mm1_obj_gravity(o, pull);
    Mm1Frame *f = mm1_obj_frame(seg, o);
    uint16_t x = (uint16_t)(move_dx + o->x);
    uint16_t left = (uint16_t)(x + f->left), right = (uint16_t)(x + f->right);
    r.frame = o->frame;
    r.box = left;
    int16_t move = r.want = (int16_t)move_dy;
    if (move > 0) {                                 /* down: the row the feet go to */
        r.dir = 1;
        r.edge = (uint16_t)(o->y + f->bottom);
        r.scan = mm1_scan_across((uint16_t)(r.edge + move), left, right);
        uint16_t state = o->state;
        int land;
        if (!(r.scan.flags & TILE_FLOOR)) {         /* no floor: falling */
            if (!(state & STATE_ON_LADDER)) state = (state & 0xF800) | STATE_FALL;
            land = 0;
        } else if (state & STATE_ON_LADDER) {      /* on a ladder: only a floor that is no ladder */
            land = !(r.scan.flags & TILE_LADDER);
            if (land) state &= 0xF800;
        } else if (state & STATE_JUMP) land = (r.scan.flags & TILE_LADDER_TOP) != 0;
        else land = 1;
        if (land) {                                 /* down to the floor's top */
            r.stopped = 1;
            o->vy = 0;
            state &= 0xFE00;
            move_dy = (uint16_t)(move - ((r.edge + move) & 0xF));
        }
        r.hit = r.scan.flags & (TILE_FLOOR | TILE_LADDER_TOP);
        o->state = state;
    } else if (move < 0) {                          /* up: the row the head goes to */
        r.dir = -1;
        r.edge = (uint16_t)(o->y + f->top);
        r.scan = mm1_scan_across((uint16_t)(r.edge + move), left, right);
        r.hit = r.scan.flags & TILE_CEILING;
        if (r.hit && !((o->state & STATE_ON_LADDER) && (r.scan.flags & TILE_LADDER))) {
            r.stopped = 1;                          /* a ceiling: stop under it */
            o->vy = 0;
            o->state = (o->state & 0xFE00) | STATE_FALL;
            move_dy = (uint16_t)-(r.edge & 0xF);
        }
    }
    r.move = (int16_t)move_dy;
    return r;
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
    scan_regs(m->scan, 0);
    cx = (uint16_t)m->move;
    bx = m->edge;
    if (m->stopped) {
        ax = (uint16_t)m->move;
        if (m->dir > 0) bx = (uint16_t)((m->edge + m->want) & 0xF);
    }
    dl = m->hit;
    set_cf(0); set_zf(dl == 0);
}

// @lift 39A1 far plain=mm1_obj_move_y
/* si = the object (ds), bx = its move across, cx = the move, ah = the pull: cx = the move made,
   dl = the floor bits (4, 2) or the ceiling bit (8) of the tiles met, dh = their damage. As the
   original: al = the last tile's flags (or the phys bits), ax = the move if it stopped, bx = the
   edge (landed: how far into the tile it would have gone), di = the map index after the scan
   (or the box's left) */
void move_object_y(void)
{
    Mm1Obj *o = mm1_obj(ds, si);
    Mm1Move r = mm1_obj_move_y(ds, o, (int16_t)bx, (int16_t)cx, (int8_t)ah);
    mm1_move_y_regs(&r, o->phys);
}
