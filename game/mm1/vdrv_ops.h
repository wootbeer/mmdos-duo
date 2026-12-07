/* vdrv_ops.h - Mega Man (MM1): a video driver's operations as plain C (vdrv.h has the rest of
 * the drivers), for the game's calls through the table (DRV, mm1.h) */
#ifndef MM1_VDRV_OPS_H
#define MM1_VDRV_OPS_H
#include "object.h"

/* what drawing a sprite did, for the wrappers */
typedef struct {
    uint8_t drawn;              /* 0: cut off at the left edge */
    uint8_t mirrored;           /* the data was mirrored first */
    uint8_t masked;             /* drawn behind the tiles (not VF_NO_MASKING or VF_OPAQUE) */
    uint16_t src, at;           /* drawn: the data and the page offset the blit started from */
    uint16_t cut;               /* not drawn: the bytes off the left edge */
    uint16_t over;              /* drawn: its right end past the screen's (cols + column - row bytes) */
} VdrvSprite;
typedef struct Mm1VideoDriver {
    const char *name;
    const uint16_t *entries;    /* its routines' offsets, for the game's table (vdrv_slots order) */
    int (*init)(void);          /* the video mode, buffers, tables; 0: no memory */
    int (*free)(void);          /* 0: DOS refused */
    void (*load_row)(void);     /* a picture row from file_buf to row load_ptr; load_ptr to the next */
    void (*prep_sprite)(uint16_t seg);  /* the sprite just loaded at seg:load_ptr to the driver's format */
    uint16_t (*load_tile)(uint16_t at); /* a tile from file_buf; returns where the next one goes */
    uint16_t (*load_mask)(uint16_t at); /* its mask, the same */
    void (*map_tile)(uint8_t tile, uint16_t col, uint16_t row);     /* into the back page */
    void (*scroll)(int16_t right, int16_t down);                    /* the back page from the shown one */
    void (*bar)(uint16_t x, uint8_t filled, uint8_t colour);        /* an energy bar on the page shown */
    VdrvSprite (*sprite)(const Mm1Sprite *s);                       /* a sprite queue entry */
    uint16_t (*show)(void);     /* show the frame; returns the page (EGA) or buffer the next one is drawn in */
    void (*anim_tiles)(void);   /* the animated tiles in view */
    void (*screen_tile)(uint8_t tile, uint16_t line, uint16_t col); /* straight onto the screen */
    void (*screen_bar)(uint16_t line, uint16_t col, uint8_t filled, uint8_t colour);
    void (*redraw)(void);       /* the whole view, into the first page */
    void (*clear)(void);
    void (*present)(void);      /* the first page to the screen as it is */
    void (*draw_tile)(uint16_t seg, uint8_t tile, uint16_t at);     /* tile at seg:at in a page (the animated ones) */
} Mm1VideoDriver;
extern const Mm1VideoDriver mm1_vdrv_ega, mm1_vdrv_cga, mm1_vdrv_tandy;
enum { MM1_EGA, MM1_CGA, MM1_TANDY };
int mm1_video_init(int which);          /* the driver's init (vdrv_common.c): 1 if it is set up */
#endif
