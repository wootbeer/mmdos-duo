/* level_objects.h - Mega Man 3: names for the routines from 9D45 to B9CA: the object list and
 * the sprite queues. */
#ifndef LEVEL_OBJECTS_H
#define LEVEL_OBJECTS_H
#include "object.h"

/* the object fields register code still reads by offset (sprite_list.c) */
enum {
    O_X       = offsetof(Mm3Obj, x),
    O_Y       = offsetof(Mm3Obj, y),
    O_FACING  = offsetof(Mm3Obj, facing),
};
#define OB8(p, f)       V8((uint16_t)((p) + (f)))
#define OB16(p, f)      V16((uint16_t)((p) + (f)))

/* ---- game state -------------------------------------------------------------------- */

/* sprite queues: entries of 14h bytes, drawn in order by the video driver */
#define spr_back_end        V16(0x09F6)         /* end of the back queue (from 276h) */
#define spr_front_end       V16(0x09F8)         /* end of the front queue (from 636h) */
#define SPR_BACK            0x0276
#define SPR_BACK_LAST       0x0622
#define SPR_FRONT           0x0636
#define SPR_FRONT_LAST      0x09E2
#define SPR_TOP             0x09FA              /* the one sprite drawn over everything */
#define spr_top_used        V8(0x0A0E)

/* the camera, in pixels and tiles; "next" is what the next frame shows */
#define cam_x               V16(0x5950)
#define cam_xfine           V16(0x5954)
#define cam_tx              V16(0x5952)
#define cam_y               V16(0x5956)
#define cam_ty              V16(0x5958)
#define cam_yfine           V16(0x595A)
#define cam_map             V16(0x594A)
#define next_cam_x          V16(0x5962)
#define next_cam_tx         V16(0x5964)
#define next_cam_xfine      V16(0x5966)
#define next_cam_y          V16(0x5968)
#define next_cam_ty         V16(0x596A)
#define next_cam_yfine      V16(0x596C)
#define next_cam_map        V16(0x595C)

/* the map */
#define map_w               V16(0x597A)         /* in tiles */
#define map_px_w_limit      V16(0x597C)         /* (w - 20) * 16 */
#define map_h               V16(0x597E)
#define map_px_h_limit      V16(0x5980)
#define map_screen_cells    V16(0x5982)         /* w * 13 */
#define map_cells           V16(0x5984)
#define start_tx            V16(0x4E01)         /* where the level starts, in tiles (restart_col, */
#define start_ty            V16(0x4E03)         /* restart_row: where the player comes back) */

/* routines elsewhere, called through call_asm */
#define PLAY_SOUND      0xBA9B          /* ax = sound */

/* flags as the x86 sets them (flags_logic: object.h) */
#if GAME_REGS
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
#endif

/* the routines here (the rig's) */
#if GAME_LIFT
void spr_flush(void);
void spr_queue(void);
void frame_end(void);
void restart_camera(void);
#endif
/* their plain work (sprite_list.c) */
void sprite_flush(void);
void frame_finish(void);
#endif
