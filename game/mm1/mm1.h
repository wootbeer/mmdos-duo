/* mm1.h - Mega Man (MM1): variables and routines. The variables sit at the start of the code
 * segment (0FFA, reached with cs:). Names are ours; addresses are the original's. */
#ifndef MM1_H
#define MM1_H
#define GAME_PLAIN              /* plain C: no registers in the client (game/x86.h) */
#include "../x86.h"
#include "../shared/sound.h"
#include "../shared/machine.h"

/* sound effects (game/shared/sound.c; defined in input_timer.c) */
extern const ShSound mm1_sound;

/* The video driver's table in the code segment, filled in by the driver's init (vdrv.h). Far
   entries have their segment after. The rig calls call_asm(V16(drv_*)); the client uses DRV. */
#define drv_load_row    0x137C          /* a picture row from file_buf to the screen */
#define drv_prep_sprite 0x137E          /* a sprite just loaded into the driver's format */
#define drv_load_tile   0x1380          /* a tile from file_buf */
#define drv_load_mask   0x1382          /* a tile's mask from file_buf */
#define drv_map_tile    0x1384          /* far: draw one map tile into the back page */
#define drv_draw_tile   0x1388          /* tile ah at di in the back page */
#define drv_scroll      0x138A          /* bx = x, cx = y: the back page from the shown one */
#define drv_bar         0x138C          /* far: di = column, ch = units, cl = colour: an energy bar */
#define drv_sprite      0x1390          /* bx = a sprite queue entry */
#define drv_show        0x1392          /* show the page; bx = the one to draw the next frame into */
#define drv_anim_tiles  0x1394          /* the animated tiles in view */
#define drv_screen_tile 0x1396          /* ah = tile, bx = line, cx = column: a tile straight to the screen */
#define drv_screen_bar  0x1398          /* bx = line, cx = column, dh = units, dl = colour: the same, a bar */
#define drv_redraw      0x139A          /* draw the whole map view */
#define drv_clear       0x139C          /* cx = how */
#define drv_present     0x139E          /* the first page to the screen as it is */
#define drv_free        0x13A0          /* free the driver's memory */
#define VDRV_ENTRIES    17              /* the table's entries, in the order above */
/* Call a driver operation, charged as the routine at the table's slot:
   DRV(drv_scroll, scroll(right, down)). DRV_ARG also passes the original's di (a column) to the
   engine; DRV_GET stores the result in var. */
struct Lifted;
struct Mm1VideoDriver;
const struct Lifted *mm1_drv_routine(uint16_t slot);   /* the routine at the table's slot (vdrv_common.c) */
const struct Mm1VideoDriver *mm1_video_driver(void);
#define DRV(slot, op) CHARGED_BY(mm1_drv_routine(slot), mm1_video_driver()->op)
#define DRV_ARG(slot, arg, op) CHARGED_BY_ARG(mm1_drv_routine(slot), arg, mm1_video_driver()->op)
#define DRV_GET(slot, var, op) CHARGED_BY(mm1_drv_routine(slot), var = mm1_video_driver()->op)
#endif
