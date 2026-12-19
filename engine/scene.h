/* scene.h - the scene tap and the Enhanced renderer (scene.c, docs/ENGINE.md "The picture").
 * The video drivers report what they draw (game/shared/vtap.h). The scene keeps each page as a
 * tile grid with its sprites and bars and rebuilds the picture from it: at 1:1 exactly the
 * Original picture (the self-check), or with smooth scrolling, widescreen or another card's
 * colours. When it cannot rebuild a frame, eng_scene_picture returns 0. */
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
    double behind;      /* high-refresh interpolation: 0 the frame now, toward 1 the one before */
    int interp;         /* interpolation on: the camera is eased over the last three frames (also
                           at behind 0), so a camera that moves every other frame moves evenly */
    int hud_edge;       /* widescreen: the energy bars at the picture's edge (0: at their 4:3 place) */
} EngSceneView;

/* the game's map and camera limits, for the widescreen sides (GameModule.video, read only) */
typedef struct EngVideoOps {
    /* the tile at map column col, row row as drawn now; -1 outside the map */
    int (*map_tile)(int col, int row);
    /* the area the camera can show now, in map pixels [x0, x1) x [y0, y1); 0 if not known */
    int (*view_limits)(int *x0, int *y0, int *x1, int *y1);
    /* Widescreen "Wide": the view's extension in use now (game/shared/view.h) */
    int (*view_extra)(void);
} EngVideoOps;
extern const EngVideoOps mm1_video_ops, mm3_video_ops;   /* game/mm1/context.c, game/mm3/context.c */

void eng_scene_reset(const EngVideoOps *ops);
/* save states: the scene as malloc'd bytes (NULL: no memory), and back (0: not from this build) */
uint8_t *eng_scene_save(size_t *n);
int eng_scene_load(const uint8_t *p, size_t n);
void eng_scene_tap(const VtEvent *e);
/* at each display frame, before drawing: 1 if a new frame was shown since the last call (the one
   before it becomes the frame EngSceneView.behind draws toward); else 0 */
int eng_scene_latch(void);
/* 1 while the game shows a screen over a paused stage (VT_HOLD: weapon menu, pause), so the
   client can keep its last Enhanced picture around the original one */
int eng_scene_holding(void);
/* paste the game's 320x200 picture orig into a kept picture rgb (ow wide), moved by (off_x, off_y),
   putting the kept stage back under the energy bars. Anything else (a menu) stays. */
void eng_scene_hud_home(uint8_t *rgb, int ow, const uint8_t *orig, int off_x, int off_y);
/* where the game's own picture falls in the last scene picture, in output pixels */
void eng_scene_shift(int *x, int *y);
/* the lines of the play area the Enhanced picture draws (the rest of its 200 is black) */
int eng_scene_lines(void);
/* testing: the scaled path (scale 1) for every picture, the self-check included */
extern int eng_scene_force_hd;
/* 1 if the frame on the screen can be rebuilt */
int eng_scene_ready(void);
/* the frame on the screen, rebuilt: rgb is (320 + 2 * v->wide) * scale x 200 * scale RGB.
   0 if it cannot be rebuilt. Pack images (packs.h) replace the ones they are made for. */
int eng_scene_picture(uint8_t *rgb, const EngSceneView *v);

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
