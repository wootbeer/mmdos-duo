/* level_begin.c - Mega Man 3: putting the player and the camera at the (re)start point, and
   typing out a message with a talking face (B8A5-BA9A).

   Plain C (docs/CONVERTING.md). The stage flow calls both routines through call_asm, so their
   wrappers are checked. Both end in register code (the video driver, the sprite queue): right
   before each such call the plain function sets the registers the original has there, so what
   that code leaves at the end is the original's. */
#include "level_files.h"

/* ---- the start of a level ---- */

#define WEAPONS             6
#define ENERGY_FULL         0x20
#define PLAYER_DAMAGE       4                   /* what touching him costs (as for an enemy) */
#define PLAYER_SCREEN_X     0xA0                /* where he stands from the camera's corner */
#define PLAYER_SCREEN_Y     0x80                /* (his feet) */

/* the whole view drawn at the camera on the first page, then the scroll by 0, 0 (the next page
   from it) (video driver, register code; the registers as the original has them at each call) */
static void level_draw(const Mm3Obj *p)
{
#if GAME_LIFT
    ax = p->left;
    bx = p->top;
    cx = p->right;
    flags_add16(p->x, (uint16_t)frame_at(ANIM_JUMP)->right);
    call_asm(drv_entry(DRV_DRAW_SCREEN));
    bx = 0;
    cx = 0;
    call_asm(drv_entry(DRV_SCROLL));
#else
    (void)p;
    DRV(DRV_DRAW_SCREEN, draw_screen());
    DRV(DRV_SCROLL, scroll(0, 0));
#endif
}

/* start the level, from its start or (from_start 0) from the restart point: the camera 10 x 7
   tiles up-left of the point, the player at the point, in the air, facing right, full energy;
   the boss's slot and its shots cleared; then the palette and the map are drawn. A new start
   also fills the weapons' energy */
void level_start(int from_start)
{
    if (from_start) {
        for (int w = 1; w <= WEAPONS; w++) weapon_energy(w) = ENERGY_FULL;
        restart_col = start_tx;
        restart_row = start_ty;
    }
    weapon = 0;
    block_debris_on = 0;
    Mm3Tile t = restart_view();
    cam_tx = next_cam_tx = t.col;
    cam_ty = next_cam_ty = t.row;
    cam_map = next_cam_map = (uint16_t)(t.col + V16((uint16_t)(MAP_ROW_STARTS + 2 * t.row)) + offsetof(Mm3Map, cell));
    uint16_t x = (uint16_t)(t.col << 4), y = (uint16_t)(t.row << 4);
    cam_x = next_cam_x = x;
    cam_y = next_cam_y = y;
    cam_xfine = next_cam_xfine = 0;
    cam_yfine = next_cam_yfine = 0;

    Mm3Obj *p = player_obj();
    const Mm3Frame *f = frame_at(ANIM_JUMP);
    p->bottom = (uint16_t)(y + PLAYER_SCREEN_Y);
    p->y = (uint16_t)(p->bottom - f->bottom);
    p->top = (uint16_t)(p->y + f->top);
    p->x = (uint16_t)(x + PLAYER_SCREEN_X);
    p->left = (uint16_t)(p->x + f->left);
    p->right = (uint16_t)(p->x + f->right);
    p->anim = ANIM_JUMP;
    p->phys = PHYS_CONVEYORS | PHYS_FRICTION | PHYS_GRAVITY | PHYS_PLATFORMS;
    p->flags = OBJ_ACTIVE | OBJ_PRESENT | OBJ_PLATFORM;
    p->vx = 0;
    p->vy = 0;
    p->state = STATE_JUMP;
    p->facing = 0;
    p->health = ENERGY_FULL;
    p->damage = PLAYER_DAMAGE;
    for (int i = 0; i < PLACED_FIRST; i++) stage_obj(i)->flags = 0;
    level_draw(p);
}

#if GAME_LIFT
// @lift B8A5 near plain=level_start
/* al != 0: from the level's start (the registers as the driver leaves them) */
void level_begin(void)
{
    level_start(al != 0);
}
#endif /* GAME_LIFT */

/* ---- typing out a message ---- */

#define TEXT_PEN            0x27D7              /* the object that draws the letters */
#define TEXT_MOUTH          0x1203              /* drawn with the mouth for each letter */
#define TEXT_FACE           0x1231              /* the face (its frame given) */
#define TEXT_FACE_2         0x125F              /* placed with the face, not drawn here */
#define letter_frame(c)     V16((uint16_t)(0x24A9 + 2 * (c)))   /* 0: nothing to draw (a space) */
#define mouth_frame(i)      V16(0x128D + 2 * (i))   /* for letter 'A' + i */
#define mouth_time(i)       V16(0x12C1 + 2 * (i))   /* frames to show it */
#define MOUTH_SHUT          0x11CD
#define TEXT_SPRITE_MODE    2
#define LINE_WAIT           3                   /* frames after a new line */

/* queue the object at obj as a sprite with frame frame (spr_queue, register code: ah kept) */
static void text_sprite(uint16_t obj, uint16_t frame)
{
#if GAME_LIFT
    si = obj;
    di = frame;
    al = TEXT_SPRITE_MODE;
    spr_queue();
#else
    sprite_queue(obj, frame, TEXT_SPRITE_MODE);
#endif
}

/* a letter c with a frame (the text goes on at at; left: the line's start): beep, draw it and
   scroll by 0, 0, then the face mouthing it, and end the frame. Returns the frames to show it. */
static uint16_t text_letter(uint16_t at, uint16_t left, uint8_t c, uint16_t frame)
{
    CHARGED(sound_play, sound_start(SOUND_ITEM));
    REGS(sound_regs(SOUND_ITEM); set_cf(0); set_zf(!sound_on));    /* the registers sound_play leaves */
    REGS(bx = at; cx = left; dx = 1);
    text_sprite(TEXT_PEN, frame);
    VIA_REGS(spr_flush, sprite_flush)();
#if GAME_LIFT
    bx = 0;
    cx = 0;
    call_asm(drv_entry(DRV_SCROLL));
#else
    DRV(DRV_SCROLL, scroll(0, 0));
#endif
    uint16_t wait = 1, mouth = MOUTH_SHUT;
    REGS(ax = (uint16_t)(c << 1));
    if (c >= 'A' && c <= 'Z') {
        REGS(ax = (uint16_t)((c - 'A') << 1));
        wait = mouth_time(c - 'A');
        mouth = mouth_frame(c - 'A');
    }
    REGS(dx = wait);
    text_sprite(TEXT_MOUTH, mouth);
    text_sprite(TEXT_FACE, obj_at(TEXT_FACE)->anim);
    REGS(dx = wait);
    VIA_REGS(frame_end, frame_finish)();
    return wait;
}

/* type out the text at text (0 ends it, '\r' starts a new line) at tile col, row, a character a
   few frames, with a beep and the face (frame face) mouthing each letter */
void text_type(uint16_t text, uint16_t col, uint16_t row, uint16_t face)
{
    Mm3Obj *pen = obj_at(TEXT_PEN), *mouth = obj_at(TEXT_MOUTH);
    Mm3Obj *head = obj_at(TEXT_FACE), *head2 = obj_at(TEXT_FACE_2);
    mouth->x = 0x4C;
    mouth->y = 0x68;
    head->anim = face;
    head->x = 0xEA;
    head->y = 0x94;
    head2->x = 0xEA;
    head2->y = 0x94;
    uint16_t left = (uint16_t)(col << 3);
    pen->x = left;
    pen->y = (uint16_t)(row << 3);
    for (uint16_t at = text;;) {
        uint8_t c = V8(at++);
        if (c == 0) break;
        uint16_t wait;
        if (c == '\r') {
            pen->x = left;
            pen->y += 8;
            wait = LINE_WAIT;
            REGS(ax = c);                       /* (as the original has it at the driver call) */
        } else {
            wait = 1;
            uint16_t frame = letter_frame(c);
            if (frame) wait = text_letter(at, left, c, frame);
            else REGS(ax = (uint16_t)(c << 1); di = 0);     /* (as the original has them) */
            pen->x += 8;
        }
#if GAME_LIFT
        bx = at;                                /* the driver waits the frames (cx) */
        cx = wait;
        dx = wait;
        si = TEXT_PEN;
        call_asm(drv_entry(DRV_WAIT_RETRACES));
#else
        DRV(DRV_WAIT_RETRACES, wait_retraces(wait));
#endif
    }
}

#if GAME_LIFT
// @lift B9CA near plain=text_type
/* bx = the text, cx, dx = the tile, ax = the face's frame: bx past the 0, ax = 0, cx = the
   column in pixels, si and di kept */
void text_type_out(void)
{
    uint16_t ssi = si, sdi = di, text = bx, left = (uint16_t)(cx << 3), top = (uint16_t)(dx << 3);
    text_type(bx, cx, dx, ax);
    if (V8(text) == 0) dx = top;
    uint16_t end = text;
    while (V8(end)) end++;
    bx = (uint16_t)(end + 1);
    ax = 0;
    cx = left;
    di = sdi;
    si = ssi;
    flags_logic(0);
}
#endif /* GAME_LIFT */
