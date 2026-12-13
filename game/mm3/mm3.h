/* mm3.h - Mega Man 3's variables, at their addresses in MM3.EXE's one segment, and its routines.
 * Names are ours. The address is where the original keeps it. */
#ifndef MM3_H
#define MM3_H
#define GAME_PLAIN              /* plain C: no registers in the client (game/x86.h) */
#include "../x86.h"
#include "../shared/sound.h"
#include "../shared/machine.h"

#define MAP_PARA        0x0D8A          /* the map's segment: paragraph, relative to the load segment */

/* input */
#define last_scancode   V8(0x538F)      /* last byte from the keyboard port, make or break */
#define input_bits      V8(0x538E)      /* see INPUT_* */
#define slowdown        V16(0x5390)     /* F1 lowers, F2 raises (0-64) */
#define old_int9_off    V16(0x5934)
#define old_int9_seg    V16(0x5936)
#define joystick_on     V8(0x505B)      /* setup screen choice */
#define SOUND_ON        0x505A
#define sound_on        V8(SOUND_ON)
#define joy_x_sum       V16(0x505C)     /* four joystick reads added up */
#define joy_y_sum       V16(0x505E)
#define joy_left_below  V16(0x5060)     /* calibration: x at or below is left */
#define joy_right_from  V16(0x5062)
#define joy_up_below    V16(0x5064)
#define joy_down_from   V16(0x5066)

/* input_bits: each button sets a pair, the low bit while held and the high bit as
   "pressed" for the game to clear when it has acted on it */
#define INPUT_RIGHT     0x01
#define INPUT_LEFT      0x02
#define INPUT_DOWN      0x04
#define INPUT_UP        0x08
#define INPUT_JUMP      0x50            /* J, joystick button 2 */
#define INPUT_FIRE      0xA0            /* Space, joystick button 1 */

/* timer and sound */
#define SOUND_PTR       0x0270
#define sound_ptr       V16(SOUND_PTR)  /* next PC speaker divisor in the current sound */
#define TICK_DIV        0x0272
#define tick_div        V16(TICK_DIV)   /* counts 4 timer ticks down to one game tick */
#define GAME_TICKS      0x0274
#define game_ticks      V16(GAME_TICKS) /* game ticks (18.2 a second) */
#define SOUND_LISTS     0x0256          /* words: sound n's speaker divisors */
/* the sound effects (the shared code, game/shared/sound.c; defined in system.c) */
extern const ShSound mm3_sound;
#define old_int8_off    V16(0x5938)
#define old_int8_seg    V16(0x593A)

/* the video driver's routines: a table of near offsets at 5E09 that the driver's init fills in
   (video.h), called as call_asm(drv_entry(DRV_*)). Registers as the game calls them */
#define DRIVER_TABLE    0x5E09
enum {
    DRV_PUT_ROW,            /* 5E09: a picture row from the load buffer to the draw page */
    DRV_CONVERT_SPRITES,    /* 5E0B: the sprites just loaded, to the driver's format */
    DRV_STORE_TILE,         /* 5E0D: a tile from the load buffer */
    DRV_STORE_TILE_MASK,    /* 5E0F: its mask */
    DRV_DRAW_MAP_TILE,      /* 5E11: ah = tile, di = column, bx = row: on the next page */
    DRV_DRAW_TILE,          /* 5E13: a tile on a page */
    DRV_SCROLL,             /* 5E15: bx = x, cx = y: the next page from the drawn one */
    DRV_DRAW_BAR,           /* 5E17: di = column, ch = units, cl = colour: on the draw page */
    DRV_DRAW_SPRITE,        /* 5E19: a sprite list entry */
    DRV_WAIT_RETRACES,      /* 5E1B: wait cx retraces */
    DRV_SHOW_PAGE,          /* 5E1D: show the draw page; bx = the next frame's */
    DRV_ANIMATE_TILES,      /* 5E1F: the animated tiles in view */
    DRV_CLEAR_PAGE,         /* 5E21: fill the draw page */
    DRV_DRAW_TILE_SHOWN,    /* 5E23: ah = tile, cx = column, bx = row: straight on the screen */
    DRV_DRAW_BAR_SHOWN,     /* 5E25: bx = row, cx = column, dh = units, dl = colour: the same */
    DRV_DRAW_SPRITE_SHOWN,  /* 5E27: cx = x, dx = y, di = frame: the same */
    DRV_DRAW_SCREEN,        /* 5E29: the whole view, on the first page */
    DRV_SPARE,              /* 5E2B: the game never calls it */
    DRV_FREE_MEMORY,        /* 5E2D: give the driver's memory back to DOS */
    DRV_ENTRIES                         /* 19 */
};
#define drv_entry(i)    V16(DRIVER_TABLE + 2 * (i))

#define rand_seed       V16(0x5987)
#define RAND_NEXT       0x5F0A          /* register code: ax = the next random number */
uint16_t sys_rand_step(void);           /* system.c: the next random number (rand_next) */

void rand_next(void);
void kb_isr(void);
void kb_install(void);
void kb_restore(void);
void joy_read(void);
void joy_poll(void);
void joy_calibrate(void);
void timer_isr(void);
void timer_install(void);
void timer_restore(void);
/* Widescreen "Wide": the view's extension each side for the tests of its edges, 0 the original
   range (wide.c, game/shared/view.h) */
int mm3_view_extra(void);
#endif
