/* level_objects.h - names for the routines from 9D45 to B9CA: the enemies and their shots,
 * platforms, the object list, the sprite queues, loading a level from disk and the start of a level.
 * Names are ours. The address is where the original keeps it. */
#ifndef LEVEL_OBJECTS_H
#define LEVEL_OBJECTS_H
#include "object.h"

/* ---- objects -------------------------------------------------------------------------
   Mm3Obj (object.h). The routines not made plain yet reach the fields of the object at si or
   di with OB8/OB16 and these offsets into it */
enum {
    O_HANDLER = offsetof(Mm3Obj, handler),
    O_HOME_X  = offsetof(Mm3Obj, home_x),
    O_HOME_Y  = offsetof(Mm3Obj, home_y),
    O_TILE_ID = offsetof(Mm3Obj, home_tile),
    O_TILE_AT = offsetof(Mm3Obj, home_cell),
    O_HP      = offsetof(Mm3Obj, health),
    O_DAMAGE  = offsetof(Mm3Obj, damage),
    O_KIND    = offsetof(Mm3Obj, phys),
    O_FLAGS   = offsetof(Mm3Obj, flags),
    O_FRAMES  = offsetof(Mm3Obj, anim),
    O_LEFT    = offsetof(Mm3Obj, left),
    O_X       = offsetof(Mm3Obj, x),
    O_RIGHT   = offsetof(Mm3Obj, right),
    O_TOP     = offsetof(Mm3Obj, top),
    O_Y       = offsetof(Mm3Obj, y),
    O_BOTTOM  = offsetof(Mm3Obj, bottom),
    O_XMAX    = offsetof(Mm3Obj, area_right),
    O_XMIN    = offsetof(Mm3Obj, area_left),
    O_YMAX    = offsetof(Mm3Obj, area_bottom),
    O_YMIN    = offsetof(Mm3Obj, area_top),
    O_HURT    = offsetof(Mm3Obj, timer),
    O_ANIM    = offsetof(Mm3Obj, step),
    O_TIMER   = offsetof(Mm3Obj, count),
    O_FACING  = offsetof(Mm3Obj, facing),
    O_STATE   = offsetof(Mm3Obj, state),
    O_VX      = offsetof(Mm3Obj, vx),
    O_VY      = offsetof(Mm3Obj, vy),
};
#define OB8(p, f)       V8((uint16_t)((p) + (f)))
#define OB16(p, f)      V16((uint16_t)((p) + (f)))
#define ME8(f)          OB8(si, f)              /* the current object, at si */
#define ME16(f)         OB16(si, f)

/* ---- game state -------------------------------------------------------------------- */
#define objects_frozen      V8(0x53A2)          /* C0h bits: nothing moves (pause, player hit) */
#define move_x_lo           V16(0x5396)         /* box edges tested by the x mover (call 0xBBDD) */
#define move_x_hi           V16(0x5398)
#define move_y_lo           V16(0x539C)         /* and by the y mover (call 0xBCF6) */
#define move_y_hi           V16(0x539E)

/* sprite queues: entries of 14h bytes, drawn in order by the video driver */
#define spr_back_end        V16(0x09F6)         /* end of the back queue (from 276h) */
#define spr_front_end       V16(0x09F8)         /* end of the front queue (from 636h) */
#define SPR_BACK            0x0276
#define SPR_BACK_LAST       0x0622
#define SPR_FRONT           0x0636
#define SPR_FRONT_LAST      0x09E2
#define SPR_TOP             0x09FA              /* the one sprite drawn over everything */
#define spr_top_used        V8(0x0A0E)
#define spr_top_clip        V8(0x0A23)          /* rows cut off the top of the top sprite */
#define spr_clip            V8(0x0A24)

/* the camera, in pixels and tiles; "next" is what the next frame shows */
#define cam_x               V16(0x5950)
#define cam_xfine           V16(0x5954)
#define cam_tx              V16(0x5952)
#define cam_y               V16(0x5956)
#define cam_ty              V16(0x5958)
#define cam_yfine           V16(0x595A)
#define cam_map             V16(0x594A)
#define cam_map_old         V16(0x594C)
#define next_cam_x          V16(0x5962)
#define next_cam_tx         V16(0x5964)
#define next_cam_xfine      V16(0x5966)
#define next_cam_y          V16(0x5968)
#define next_cam_ty         V16(0x596A)
#define next_cam_yfine      V16(0x596C)
#define next_cam_map        V16(0x595C)
#define next_cam_map_old    V16(0x595E)
#define anim_ticks          V8(0x5975)          /* counts frames */
#define anim_div            0x5976              /* four bytes: cascade of divide-by-3 counters */

/* the map */
#define map_w               V16(0x597A)         /* in tiles */
#define map_px_w_limit      V16(0x597C)         /* (w - 20) * 16 */
#define map_h               V16(0x597E)
#define map_px_h_limit      V16(0x5980)
#define map_screen_cells    V16(0x5982)         /* w * 13 */
#define map_cells           V16(0x5984)
#define start_tx            V16(0x4E01)         /* where the level starts, in tiles (restart_col, */
#define start_ty            V16(0x4E03)         /* restart_row: where the player comes back) */

/* driver calls (video and sound, picked at the start) */
#define drv_picture_row     V16(0x5E09)
#define drv_sprite_image    V16(0x5E0B)
#define drv_tile_image      V16(0x5E0D)
#define drv_tile_mask       V16(0x5E0F)
#define drv_draw_map        V16(0x5E15)
#define drv_present         V16(0x5E1B)
#define drv_draw_sprite     V16(0x5E19)
#define drv_scroll          V16(0x5E1D)
#define drv_message         V16(0x5E27)
#define drv_palette         V16(0x5E29)

/* the level files */
#define file_name           V16(0x53BD)         /* points at the name, "...?xx" */
#define file_ext            V16(0x53BF)         /* points at the '.' of the extension */
#define file_error          V8(0x53C1)          /* why the game stops: 0 ... 5 */
#define file_handle         V16(0x53C2)
#define file_pos            V16(0x5906)
#define file_left           V16(0x5908)
#define file_buf_seg        V16(0x590A)
#define lzw_out_seg         V16(0x590C)
#define disk_prompt_on      V8(0x53BC)
#define line_buf            0x53C4              /* a decoded line / tile, also a word for loading objects */

/* LZW (12-bit codes, packed from the top) */
#define lzw_bits            V16(0xB1E3)         /* bits waiting in the buffer */
#define lzw_buf_lo          V16(0xB1E5)
#define lzw_buf_hi          V16(0xB1E7)
#define lzw_next_code       V16(0xB1E9)
#define lzw_code            V16(0xB1EB)
#define lzw_prev            V16(0xB1ED)
#define lzw_first           V16(0xB1EF)
#define lzw_stack_n         V16(0xB1F1)         /* FFFF: nothing read yet */
#define lzw_suffix          0x139D              /* byte per code */
#define lzw_prefix          0x273A              /* word per code */

/* the player's box */
#define player_left     (player_obj()->left)
#define player_x        (player_obj()->x)
#define player_right    (player_obj()->right)
#define player_top      (player_obj()->top)
#define player_y        (player_obj()->y)
#define player_bottom   (player_obj()->bottom)

/* routines elsewhere, called through call_asm */
#define OBJ_SET_BOX     0x8143          /* si = object: box from its frame and position */
#define OBJ_DIE         0x81C5          /* si = object, bx = what it leaves; cf set if it is gone */
#define MOVE_X          0xBBDD          /* si = object, cx = dx, ah = mode: cx = allowed, dl = hit */
#define MOVE_Y          0xBCF6          /* si = object, cx = dy, bx = dx, ah = mode: same */
#define MAP_CELL        0xBABD          /* bx = x, di = y: es:bx = the cell's tile kind */
#define OBJ_HITS        0xCB61          /* si = object, ah = mode: cl set if a shot hit it */
#define HURT_PLAYER     0xC284          /* dh = damage */
#define PLAY_SOUND      0xBA9B          /* ax = sound */
#define RAND_NEXT       0x5F0A
/* the file reader, ours, but called through call_asm: on a read error it goes to the
   fatal-error screen (FILE_FATAL) and never comes back, which C callers cannot follow */
#define FILE_READ       0xB0CB          /* open file_name, read it into file_buf_seg, close it */
#define FILE_BYTE       0xB13B          /* al = next byte (ah = 0) */
#define FILE_WORD       0xB168          /* ax = next word */
#define FILE_COPY       0xB194          /* ax bytes to es:di */
#define FILE_FATAL      0xB044          /* the error screen for file_error, then out to DOS */

/* flags as the x86 sets them (flags_logic: object.h) */
static inline void flags_cmp(uint16_t a, uint16_t b) { set_cf(a < b); set_zf(a == b); }
/* all the arithmetic flags, for the one routine whose callers save them with pushf (spr_queue).
   w = 1 for a word, 0 for a byte; inc and dec keep cf. */
static inline void flag_bit(uint16_t f, int on) { if (on) cpu.flags |= f; else cpu.flags &= ~f; }
static inline void flags_szp(uint32_t r, int w)
{
    uint8_t p = (uint8_t)r;
    p ^= p >> 4; p ^= p >> 2; p ^= p >> 1;
    flag_bit(F_ZF, (r & (w ? 0xFFFF : 0xFF)) == 0);
    flag_bit(F_SF, r & (w ? 0x8000 : 0x80));
    flag_bit(F_PF, !(p & 1));
}
static inline void flags_sub(uint32_t a, uint32_t b, int w)          /* sub, cmp, dec */
{
    uint32_t m = w ? 0xFFFF : 0xFF, r = (a - b) & m;
    flag_bit(F_CF, b > a);
    flag_bit(F_OF, (a ^ b) & (a ^ r) & (w ? 0x8000 : 0x80));
    flag_bit(F_AF, (a ^ b ^ r) & 0x10);
    flags_szp(r, w);
}
static inline void flags_add(uint32_t a, uint32_t b, int w)          /* add, inc */
{
    uint32_t m = w ? 0xFFFF : 0xFF, r = a + b;
    flag_bit(F_CF, r > m);
    flag_bit(F_OF, ~(a ^ b) & (a ^ r) & (w ? 0x8000 : 0x80));
    flag_bit(F_AF, (a ^ b ^ r) & 0x10);
    flags_szp(r & m, w);
}

/* word add to memory, with the flags of the add */
static inline void add16(uint16_t off, uint16_t v)
{
    uint32_t r = (uint32_t)V16(off) + v;
    V16(off) = (uint16_t)r;
    set_cf(r > 0xFFFF); set_zf((uint16_t)r == 0);
}
/* move the object at si by cx across / by cx down (its box with it) */
static inline void obj_shift_x(void) { add16(si + O_LEFT, cx); add16(si + O_X, cx); add16(si + O_RIGHT, cx); }
static inline void obj_shift_y(void) { add16(si + O_TOP, cx); add16(si + O_Y, cx); add16(si + O_BOTTOM, cx); }

/* the routines here */
void spr_flush(void);
void spr_queue(void);
void frame_end(void);
void restart_camera(void);
void disk_prompt_show(void);
void text_print_cs(void);
void lzw_reset(void);
void lzw_next_byte(void);
void lzw_next_word(void);
void lzw_unpack(void);
void lzw_read_code(void);
void lzw_unwind(void);
void obj_clear(void);
void objects_load(void);
void objects_from_map(void);
void tile_anims_from_map(void);
void shot_fire_ahead(void);
void shot_fire_ahead_near(void);
void shot_place(void);
void shot_place_flashing(void);
void shot_hover_launch(void);
void shot_spread(void);
void shot_aimed(void);
void shot_bouncer(void);
#endif
