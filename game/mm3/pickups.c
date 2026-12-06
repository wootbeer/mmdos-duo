/* pickups.c - Mega Man 3: the shared object helpers (hit box, damage, item drops), the
 * energy items, breakable tiles and a few empty handlers. si = the object throughout. */
#include "actors.h"
#include "object.h"

// @lift 80F0 near
/* a shot hit the breakable tile at map index di (es = map). Counts its hits down; returns cf
   set when it breaks (and counts it in breakables_done if its tile type has bit 20h).
   Nothing calls it: dead code, run only by a test that makes it an object handler, and its
   hit and break paths are not reached by the tests. */
void breakable_hit(void)
{
    uint16_t n = breakables_n;
    if (n == 0) { set_cf(0); return; }                      /* zf as it came */
    bx = BREAKABLES;
    do {
        if (di == V16(bx)) {
            int8_t left = (int8_t)V8(bx + 2);
            V8(bx + 2) = left - 1;
            if (left > 1) { set_zf(0); set_cf(0); return; }
            bx = M8(es, di + 0x400);                        /* tile type */
            if (M8(es, bx) & 0x20) {
                breakables_done++;
                set_zf(breakables_done == 0);
            } else set_zf(1);
            set_cf(1);
            return;
        }
        bx = add16_f(bx, 3);                                /* zf from the add */
    } while (--n);
    set_cf(0);
}

// @lift 8121 near
/* split the map index the player's shot hit (hit_tile_pos) into row and column, once per new
   index. ax = the index, dx = the column when split. Called from the status bar code, which runs
   as the stage starts, when the index is still 0: the split is not reached by the tests */
void hit_tile_locate(void)
{
    ax = hit_tile_pos;
    if (ax == 0) { logic_f(0); return; }
    if (ax == hit_tile_last) { set_zf(1); set_cf(0); return; }
    set_zf(0); set_cf(ax < hit_tile_last);                  /* flags from the compare (div keeps them) */
    hit_tile_last = ax;
    uint16_t pos = ax;
    dx = pos % map_width;
    ax = pos / map_width;
    hit_tile_col = dx;
    hit_tile_row = ax;
}

// @lift 813F near
/* an empty handler that clears ax. Nothing calls it; mm3_p2_objects makes it an object handler to check it */
void handler_zero_ax(void)
{
    ax = 0;
    logic_f(0);
}

// @lift 8142 near
/* an empty handler. Nothing calls it; mm3_p2_objects makes it an object handler to check it */
void handler_nothing(void)
{
}

/* set the object's hit box from its position and animation frame (mirrored when it faces left) */
void obj_box_from_frame(Mm3Obj *o, uint16_t anim)
{
    const Mm3Frame *f = frame_at(anim);
    o->top = o->y + f->top;
    o->bottom = o->y + f->bottom;
    if (!(o->facing & 0x80)) {
        o->left = o->x + f->left;
        o->right = o->x + f->right;
    } else {
        o->left = o->x - f->right;
        o->right = o->x - f->left;
    }
}

// @lift 8143 near plain=obj_box_from_frame
/* si = the object, di = the frame. ax, bx kept */
void obj_set_box(void)
{
    Mm3Obj *o = obj_at(si);
    const Mm3Frame *f = frame_at(di);
    obj_box_from_frame(o, di);
    if (!(o->facing & 0x80)) add16_f(o->x, (uint16_t)f->right);    /* the flags of the last add or sub */
    else sub16_f(o->x, (uint16_t)f->left);
}

/* the item frames, and what the player gets for each (ah for the hit check) */
#define ITEM_KIND_1     0x0D19
#define ITEM_KIND_2     0x0D2B
#define ITEM_KIND_3     0x0D3D
#define ITEM_KIND_4     0x0D61
#define ITEM_KIND_5     0x0D85
#define ITEM_KIND_6     0x0DA9
#define ITEM_HANDLER    0x81E9

// @lift 8176 near
/* the object (an enemy just destroyed) may turn into an item: one time in two nothing,
   otherwise a random kind, rarer for the better ones. ax = the random number */
void drop_item(void)
{
    call_asm(0x5F0A);                       /* random number in ax */
    if (ah >= 0x80) {
        obj_flags(si) &= 0x3F;              /* just gone */
        logic_f(obj_flags(si));
        return;
    }
    uint8_t fl = 0xE0;
    if (ah >= 0x58) di = ITEM_KIND_6;
    else if (ah >= 0x30) di = ITEM_KIND_4;
    else if (ah >= 0x18) di = ITEM_KIND_5;
    else if (ah >= 0x04) di = ITEM_KIND_3;
    else { di = ITEM_KIND_1; fl = 0xC0; }
    al = fl;
    obj_flags(si) = fl;
    obj_kind(si) = 4;
    obj_facing(si) = 0;
    obj_frame(si) = di;
    obj_anim(si) = 0x80;                    /* frames until it vanishes */
    obj_handler(si) = ITEM_HANDLER;
    obj_set_box();
}

// @lift 81C5 near
/* the object took cl hits: each takes the current weapon's damage from the table at bx.
   Returns cf set when it is destroyed (an enemy may leave an item; the boss in slot 0 not).
   al = the damage, bx = its table entry */
void obj_take_damage(void)
{
    obj_hurt(si) = 10;
    ch = 0;
    bx += weapon;
    al = V8(bx);
    do {
        int left = (int8_t)obj_hp(si) - (int8_t)al;
        obj_hp(si) -= al;
        if (left <= 0) {
            obj_hp(si) = 0;
            if (si == OBJ_LIST) set_zf(1);
            else drop_item();
            set_cf(1);
            return;
        }
    } while (--cx);
    set_zf(0);
    set_cf(0);
}

// @lift 81E9 near
/* an energy item: blinks out when its time runs down (unless it was placed in the stage),
   falls, and is collected when the player touches it */
void item_run(void)
{
    uint16_t save_di = di, save_cx = cx;
    if (!(obj_flags(si) & OF_ACTIVE)) { logic_f(0); goto out; }
    di = obj_frame(si);
    if ((obj_flags(si) & OF_GONE) && (obj_anim(si) & 2)) di += FRAME_SIZE;
    al = 2;
    call_asm(ASM_DRAW_OBJECT);
    if (game_state & 0xC0) { logic_f(1); goto out; }
    obj_anim(si)--;
    if (!(obj_flags(si) & OF_TOUCHED) && obj_anim(si) == 0) {
        obj_flags(si) &= 0x3F;
        logic_f(obj_flags(si));
        goto out;
    }
    bx = 0; cx = 0; ah = 3;                 /* fall */
    probe_y_lo = -6; probe_y_hi = 6;
    call_asm(ASM_MOVE_Y);
    obj_top(si) += cx; obj_y(si) += cx; obj_bottom(si) += cx;
    switch (obj_frame(si)) {
    case ITEM_KIND_1: ah = 1; break;
    case ITEM_KIND_2: ah = 2; break;
    case ITEM_KIND_3: ah = 3; break;
    case ITEM_KIND_4: ah = 4; break;
    case ITEM_KIND_5: ah = 5; break;
    default: ah = 6; break;
    }
    call_asm(ASM_CHECK_HITS);               /* the player picks it up */
    if (cl) {
        obj_flags(si) &= 0x3F;
        logic_f(obj_flags(si));
    } else logic_f(0);
out:
    cx = save_cx; di = save_di;
}

/* an item placed in the stage: stays until collected */
static void item_place(uint16_t frame, uint8_t flags)
{
    uint16_t save_di = di, save_cx = cx;
    di = frame;
    obj_handler(si) = ITEM_HANDLER;
    obj_flags(si) = flags;
    obj_kind(si) = 4;
    obj_facing(si) = 0;
    obj_frame(si) = di;
    ax = obj_home_x(si);
    obj_x(si) = ax;
    ax = obj_home_y(si) - frame_bottom(di);
    obj_y(si) = ax;
    obj_set_box();
    cx = save_cx; di = save_di;
}

// @lift 8284 near
/* item kind 2, placed in the stage */
void item_kind2_place(void) { item_place(ITEM_KIND_2, 0xD0); }

// @lift 82B1 near
/* item kind 1, placed in the stage */
void item_kind1_place(void) { item_place(ITEM_KIND_1, 0xD0); }

// @lift 82DE near
/* item kind 3, placed in the stage */
void item_kind3_place(void) { item_place(ITEM_KIND_3, 0xF0); }

// @lift 830B near
/* item kind 5, placed in the stage */
void item_kind5_place(void) { item_place(ITEM_KIND_5, 0xF0); }

// @lift 8338 near
/* object type 3: does nothing */
void handler_none(void)
{
}
