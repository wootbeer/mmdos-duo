/* scene.h - the scene tap and the Enhanced renderer (engine/scene.c, docs/ENGINE.md "Phase 2").
 *
 * The games' video drivers report what they draw by its meaning (game/shared/vtap.h): tiles and
 * sprites as they are loaded (decoded to indexed pixels before the drivers convert them), tiles
 * drawn into pages, page copies, sprites and bars, the page shown and its fine scroll. The scene
 * keeps each page as a grid of tiles with the sprites and bars drawn on it, and rebuilds the
 * picture from that, the camera and the map: at 1:1 (320 pixels across, the original's 4-pixel
 * steps, the card's palette) it gives exactly the Original path's picture (the self-check), and
 * from the same scene the view options: smooth 1-pixel scrolling and sprites, widescreen with
 * the map drawn beyond the original view (dimmed), the colours of another card.
 *
 * What it cannot rebuild (pictures, text, menus drawn straight on the screen, a page the scene
 * lost track of) makes eng_scene_picture return 0: the caller shows the Original picture. */
#ifndef ENG_SCENE_H
#define ENG_SCENE_H
#include <stddef.h>
#include <stdint.h>
#include "../game/shared/vtap.h"

typedef struct EngSceneView {
    int smooth;         /* 1: the camera and the sprites at 1-pixel steps (else as the card does) */
    int wide;           /* pixels drawn beyond the original view on each side (0: 320 across) */
    int dim;            /* the sides' brightness, percent (100: as the middle) */
    int look;           /* -1: the card's own colours; VT_CARD_EGA ...: that card's */
    int scale;          /* output pixels a pixel, 1 to 4 (0 counts as 1): the sharper layers */
    int filter_sprites, filter_tiles;   /* how each layer is scaled: ENG_UPSCALE_* (upscale.h) */
    double behind;      /* the high-refresh interpolation: 0 the frame now, toward 1 the one before
                           (the camera and the sprites between the two; eng_scene_latch) */
    int hud_edge;       /* widescreen: the energy bars at the picture's edge (0: at their 4:3 place) */
} EngSceneView;

/* the game's map and camera limits, for the widescreen sides (GameModule.video, read only) */
typedef struct EngVideoOps {
    /* the tile at map column col, row row as it is drawn now (animated tiles at their frame),
       or -1 outside the map */
    int (*map_tile)(int col, int row);
    /* the area the camera can show now, in map pixels [x0, x1) x [y0, y1); 0 if not known */
    int (*view_limits)(int *x0, int *y0, int *x1, int *y1);
    /* Widescreen "Wide": the view's extension the game's tests take now (0: the original range,
       also where Wide falls back), game/shared/view.h */
    int (*view_extra)(void);
} EngVideoOps;
extern const EngVideoOps mm1_video_ops, mm3_video_ops;   /* game/mm1/context.c, game/mm3/context.c */

void eng_scene_reset(const EngVideoOps *ops);
/* save states: the scene as bytes (malloc'd, *n long; NULL: no memory), and back (0: not a
   scene of this build). The scaled images are made again as they are needed */
uint8_t *eng_scene_save(size_t *n);
int eng_scene_load(const uint8_t *p, size_t n);
void eng_scene_tap(const VtEvent *e);
/* at each display frame, before drawing: if a new frame was shown since the last call, the one
   before it becomes the frame EngSceneView.behind draws toward, and 1 is returned; else 0, and
   the two stay (a game frame that takes several retraces is drawn between them throughout) */
int eng_scene_latch(void);
/* 1 while the game shows a screen over a stage that waits (VT_HOLD: the weapon menu, pause, a
   question): the stage under it does not change, so the client can keep its last Enhanced
   picture around the original one */
int eng_scene_holding(void);
/* a picture kept with the game's own picture pasted in its middle (rgb, ow pixels wide; orig the
   game's 320x200 picture), moved by (off_x, off_y) output pixels to meet the stage kept: where
   the paste has the game's bars, the stage again, and the bars where they were (with HUD Edge
   at the edge only). A place where something else is drawn (a menu) stays */
void eng_scene_hud_home(uint8_t *rgb, int ow, const uint8_t *orig, int off_x, int off_y);
/* where the game's own picture of the frame falls in the last scene picture, in its output pixels
   (smooth scrolling, a picture between two frames: the scene's camera is not the game's) */
void eng_scene_shift(int *x, int *y);
/* the lines of the play area the Enhanced picture draws (the rest of its 200 is black) */
int eng_scene_lines(void);
/* testing: the scaled path (scale 1) for every picture, the self-check included */
extern int eng_scene_force_hd;
/* 1 if the frame on the screen can be rebuilt */
int eng_scene_ready(void);
/* the frame on the screen, rebuilt: rgb is (320 + 2 * v->wide) * scale x 200 * scale, 3 bytes a
   pixel. 0 (nothing drawn) if it cannot be rebuilt. With a pack folder set (packs.h) its images
   replace the tiles and sprites they are made for */
int eng_scene_picture(uint8_t *rgb, const EngSceneView *v);
int eng_scene_card(void);               /* VT_CARD_* of the driver running, -1 before one */

/* the self-check: the frame rebuilt at 1:1 against the Original path's picture (320x200 RGB) */
typedef struct EngSceneStats {
    long frames;        /* display frames checked (graphics) */
    long enhanced;      /* rebuilt and equal */
    long fallback;      /* not rebuildable: the Original picture shown */
    long mismatched;    /* rebuilt but different */
    long first_mismatch;            /* its display frame, -1 if none */
} EngSceneStats;
/* compare; on a mismatch with dump set, writes dump-orig.ppm, dump-scene.ppm (the first one) */
int eng_scene_check(const uint8_t *orig_rgb, long frame, const char *dump);
const EngSceneStats *eng_scene_stats(void);
#endif
