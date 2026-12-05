/* level_begin.c - Mega Man 3: putting the player and the camera at the (re)start point, and
   typing out a message with a talking face (B8A5-BA9A). */
#include "level_objects.h"

#define player_name     0x53AF          /* six characters, blanked for a new game */

// @lift B8A5 near
/* start the level (al != 0: from its start, else from the restart point): the camera
   10 x 7 tiles up-left of the point, the player at the point, standing, facing right,
   full energy; the player's shots cleared; then the palette and the map are drawn */
void level_begin(void)
{
    if (al) {
        for (int i = 0; i < 6; i++) V8(player_name + i) = ' ';
        restart_tx = start_tx;
        restart_ty = start_ty;
    }
    V16(0x53AD) = 0;
    V8(0x4E53) = 0;
    restart_camera();
    cam_tx = next_cam_tx = ax;
    cam_ty = next_cam_ty = bx;
    ax += V16(map_row_start + 2 * bx) + 0x400;
    bx <<= 1;
    cam_map = next_cam_map = ax;
    ax = cam_tx << 4;
    bx = cam_ty << 4;
    cam_x = next_cam_x = ax;
    cam_y = next_cam_y = bx;
    cx = 0;
    cam_xfine = next_cam_xfine = 0;
    cam_yfine = next_cam_yfine = 0;

    /* the player: frame 0B21h gives the box (left, right, top offsets, height) */
    ax += 0xA0;
    bx += 0x80;
    player_bottom = bx;
    bx -= V16(0x0B27);
    player_y = bx;
    bx += V16(0x0B25);
    player_top = bx;
    player_x = ax;
    cx = ax;
    ax += V16(0x0B21);
    player_left = ax;
    cx += V16(0x0B23);
    player_right = cx;
    OB16(PLAYER, O_FRAMES) = 0x0B21;
    OB8(PLAYER, O_KIND) = 0x0F;
    OB8(PLAYER, O_FLAGS) = 0xC1;
    OB16(PLAYER, O_VX) = 0;
    OB16(PLAYER, O_VY) = 0;
    OB16(PLAYER, O_STATE) = 0x10;
    OB8(PLAYER, O_FACING) = 0;
    OB8(PLAYER, O_HP) = 0x20;
    OB8(PLAYER, O_DAMAGE) = 4;
    for (int i = 0; i < 8; i++) OB8(object_list + i * OBJ_SIZE, O_FLAGS) = 0;
    call_asm(drv_palette);
    bx = 0;
    cx = 0;
    call_asm(drv_draw_map);
}

// @lift B9CA near
/* type out the text at bx (0 ends it, 0Dh starts a new line) at tile cx, dx, a character a
   few frames, with a beep and the face (frame ax) mouthing each letter. The letters are
   drawn by the object at 27D7h, the face by those at 1203h and 1231h. */
void text_type_out(void)
{
    uint16_t ssi = si, sdi = di;
    V16(0x1215) = 0x4C;                         /* the face's place */
    V16(0x121B) = 0x68;
    V16(0x123F) = ax;
    V16(0x1243) = 0xEA;
    V16(0x1249) = 0x94;
    V16(0x1271) = 0xEA;
    V16(0x1277) = 0x94;
    si = 0x27D7;
    cx <<= 3;
    ME16(O_X) = cx;
    dx <<= 3;
    ME16(O_Y) = dx;
    for (;;) {
        ax = V8(bx);
        bx++;
        if (al == 0) break;
        if (al == 0x0D) {
            ME16(O_X) = cx;
            ME16(O_Y) += 8;
            dx = 3;
        } else {
            ax <<= 1;
            dx = 1;
            di = V16(ax + 0x24A9);              /* the letter's frame */
            if (di) {
                uint16_t sbx = bx, scx = cx, ssi2 = si, sax = ax;
                ax = 5;
                call_asm(PLAY_SOUND);
                al = 2;
                spr_queue();
                spr_flush();
                bx = 0;
                cx = 0;
                call_asm(drv_draw_map);
                ax = sax;
                dx = 1;
                di = 0x11CD;                    /* mouth shut */
                if (ax >= 2 * 'A' && ax <= 2 * 'Z') {
                    ax -= 2 * 'A';
                    di = ax;
                    dx = V16(di + 0x12C1);      /* frames to show it */
                    di = V16(di + 0x128D);      /* the mouth for the letter */
                }
                uint16_t sdx = dx;
                si = 0x1203;
                al = 2;
                spr_queue();
                si = 0x1231;
                di = V16(0x123F);
                al = 2;
                spr_queue();
                dx = sdx;
                frame_end();
                dx = sdx;
                si = ssi2; cx = scx; bx = sbx;
            }
            ME16(O_X) += 8;
        }
        uint16_t scx = cx;
        cx = dx;
        call_asm(drv_present);
        cx = scx;
    }
    flags_logic(0);
    di = sdi; si = ssi;
}
