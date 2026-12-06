/* vdrv.h - Mega Man's three video drivers (EGA, Tandy, CGA: vdrv_*.c) and the picture and
 * sprite file loaders that feed them (asset_load.c).
 *
 * The game calls the driver through a table of routine offsets in the code segment (drv_*) that
 * the driver's init routine fills in. Each driver's routines are plain C (docs/CONVERTING.md,
 * "Plain C"): a function per operation, with parameters and results, gathered in an
 * Mm1VideoDriver (mm1_vdrv_ega, mm1_vdrv_cga, mm1_vdrv_tandy); the @lift functions are the
 * routines as register code reaches them through that table, and leave every register as the
 * original does. The driver's state is the Mm1Screen in the data segment (object.h); the code
 * segment has the table, the buffers' segments, the row offsets and the loader's state.
 * Names are ours. */
#ifndef MM1_VDRV_H
#define MM1_VDRV_H
#include "object.h"
#include "../shared/screen.h"

/* the data segment, at the load segment */
#define DATA_SEG        SEG_DATA0
#define D8(o)           (cpu.memory[LIN(DATA_SEG, (o))])
#define D16(o)          (*(u16a *)&cpu.memory[LIN(DATA_SEG, (o))])
/* through whatever ds is (asset_load.c) */
#define DS8(o)          (cpu.memory[LIN(ds, (o))])
#define DS16(o)         (*(u16a *)&cpu.memory[LIN(ds, (o))])

/* Mm1Screen.vflags */
#define VF_NO_MASKING   0x01            /* "Masking: OFF": sprites are drawn over everything */
#define VF_OPAQUE       0x02            /* this sprite is drawn without its mask */
#define VF_VGA          0x40            /* EGA driver on a VGA */
/* Mm1SpriteDraw.mirror, Mm1Sprite.facing, Mm1SpriteData.mirrored */
#define SPR_MIRROR      0x80

/* --- data segment --- */
#define ega_tile_masks  0x67F0          /* EGA: tile masks in the data segment (and tiles in video memory) */
#define cga_tiles       0x0190          /* CGA: the tiles, 64 bytes each, 2 bits a pixel */
#define cga_tile_masks  0x4190          /*      and their masks */
#define TILE_ANIM_ALT   0x10            /* Mm1Tiles.kind: animated, alternating (see vdrv_anim_tile) */
#define TILE_ANIM_CYCLE 0x20            /*                animated, 3 phases (or with ALT: 4 tiles) */

/* --- code segment --- */
#define file_name_off   V16(0x1222)
#define file_name_seg   V16(0x1224)
#define load_error      V8(0x1226)      /* letter for the error message: O(pen) R(ead) V(olume) */
#define file_handle     V16(0x1227)
#define file_buf        0x1229          /* code segment: one row or tile read from a file */
#define load_seg        V16(0x12E9)     /* sprite file: where the sprites go */
#define load_limit      V16(0x12EB)     /* and how much room there is */
#define load_ptr        V16(0x12ED)     /* next free byte (picture: next screen row) */
#define load_rows       V8(0x12EF)      /* the sprite being loaded */
#define load_cols       V8(0x12F1)
#define load_units      V16(0x12F3)     /* its cols * rows */
#define load_rows_w     V16(0x12EF)
#define load_cols_w     V16(0x12F1)

/* the driver: offsets of its routines (the far ones have their segment after) */
#define drv_load_row    0x137C          /* a picture row from file_buf to the screen */
#define drv_prep_sprite 0x137E          /* a sprite just loaded into the driver's format */
#define drv_load_tile   0x1380          /* a tile from file_buf */
#define drv_load_mask   0x1382          /* a tile's mask from file_buf */
#define drv_map_tile    0x1384          /* far: draw one map tile into the back page */
#define drv_draw_tile   0x1388          /* tile ah at di in the back page */
#define drv_scroll      0x138A
#define drv_bar         0x138C          /* far: an energy bar */
#define drv_sprite      0x1390
#define drv_show        0x1392          /* show the page */
#define drv_anim_tiles  0x1394
#define drv_screen_tile 0x1396          /* a tile straight to the screen */
#define drv_screen_bar  0x1398          /* an energy bar straight to the screen */
#define drv_redraw      0x139A          /* draw the whole map view */
#define drv_clear       0x139C
#define drv_present     0x139E          /* copy the page to the screen */
#define drv_free        0x13A0          /* free the driver's memory */
#define VDRV_ENTRIES    17              /* the table's entries, in the order above */
extern const uint16_t vdrv_slots[VDRV_ENTRIES];         /* drv_load_row ... drv_free */
#define buf_seg(i)      V16(0x13B6 + 2 * (i))  /* Tandy and CGA: the memory they allocated */
#define vid_row(r)      V16((uint16_t)(0x13C8 + 2 * (r)))   /* offset of screen row r (208 rows) in a page */
#define VID_FLIP        0x1568
#define vid_flip(b)     V8(VID_FLIP + (uint8_t)(b))         /* a byte's pixels mirrored */
#define ega_palette     0x115D
#define tandy_palette   0x114D

/* --- the hardware --- */
#define VSEG_EGA        0xA000          /* EGA video memory */
#define VSEG_EGA_TILES  0xA67F          /* the EGA's tiles: A000:67F0 */
#define VSEG_CGA        0xB800          /* CGA and Tandy video memory (2000h banks of interleaved rows) */
#define CGA_BANK        0x2000
#define EGA_SEQ         0x3C4           /* sequencer: index, data */
#define SEQ_MAP_MASK    0x02            /*   the planes a write goes to */
#define EGA_GC          0x3CE           /* graphics controller */
#define GC_SET_RESET    0x00            /*   the colour set/reset writes */
#define GC_ENABLE_SR    0x01            /*   the planes set/reset writes */
#define GC_MODE         0x05            /*   write mode (1: the latches) */
#define GC_BIT_MASK     0x08            /*   the pixels a write changes (the rest from the latches) */
#define EGA_ATTR        0x3C0           /* attribute controller */
#define ATTR_PANNING    0x33            /*   horizontal pixel panning (13h, with the palette on) */
#define CRTC_START_HI   0x0C            /* CRTC: display start */
#define CRTC_START_LO   0x0D
#define CRTC_VDE        0x12            /*   vertical display end */
#define CRTC_OFFSET     0x13            /*   words a row */
#define CRTC_STATUS     6               /* input status 1, from the CRTC's port (3DAh) */
#define STATUS_VRETRACE 0x08
#define TANDY_ARRAY     0x3DA           /* Tandy video array: index (here), data at +4 */
#define TANDY_MODE2     0x02            /*   mode control 2 */
#define TANDY_PALETTE   0x10            /*   the 16 palette registers */
#define BIOS_SEG        0x40
#define BIOS_COLUMNS    0x4A
#define BIOS_PAGE_SIZE  0x4C
#define BIOS_CRTC       0x63            /* the CRTC's port */
#define BIOS_ROWS       0x84

/* an indexed register (index, then value: one word out) */
static inline void vid_reg(uint16_t port, uint8_t index, uint8_t value) { outw(port, (uint16_t)(value << 8 | index)); }
/* wait for the vertical retrace on the status port (timed as the original's loop); the last status read */
static inline uint8_t vid_wait_retrace(uint16_t status)
{
    uint8_t s;
    do { spend(1); s = inb(status); spend(2); } while (!(s & STATUS_VRETRACE));
    return s;
}
/* a forward byte copy, as rep movsb (video memory too) */
static inline void vid_copy(uint16_t sseg, uint16_t src, uint16_t dseg, uint16_t dst, uint16_t n)
{
    for (; n; n--) SET8(dseg, dst++, M8(sseg, src++));
}
/* flags as an add or sub would leave them */
static inline void flags_add16(uint16_t a, uint16_t b) { set_cf((uint32_t)a + b > 0xFFFF); set_zf((uint16_t)(a + b) == 0); }
static inline void flags_sub16(uint16_t a, uint16_t b) { set_cf(a < b); set_zf(a == b); }
/* rcl by one through the carry c (0/1) */
static inline uint8_t rcl8(uint8_t v, int *c) { int o = v >> 7; v = (uint8_t)(v << 1 | *c); *c = o; return v; }
static inline uint16_t rcl16(uint16_t v, int *c) { int o = v >> 15; v = (uint16_t)(v << 1 | *c); *c = o; return v; }
/* a mask byte to one bit pair (CGA) or nibble (Tandy) per pixel, bit 0 to the lowest */
static inline uint16_t mask_pairs(uint8_t m) { uint16_t r = 0; for (int k = 0; k < 8; k++) if (m >> k & 1) r |= 3 << 2 * k; return r; }
static inline uint16_t mask_nibbles(uint8_t m) { uint16_t r = 0; for (int k = 0; k < 4; k++) if (m >> k & 1) r |= 0xF << 4 * k; return r; }
static inline uint16_t swap16(uint16_t v) { return (uint16_t)(v << 8 | v >> 8); }

/* --- what the drivers share (vdrv_common.c) --- */

/* an animated tile this frame (vdrv_anim_tile): draw it as tile, or not (skip: not its frame) */
typedef struct {
    uint8_t draw;               /* 1: draw tile */
    uint8_t tile;
    uint8_t ticks;              /* not its frame: the frame counter, shifted as far as the test went */
    uint8_t alt;                /* an alternating tile (TILE_ANIM_ALT): the draw has count = kind >> 2 */
} VdrvAnim;
VdrvAnim vdrv_anim_tile(uint8_t tile, uint8_t kind);
void vdrv_anim_view(uint16_t seg, uint16_t at, uint16_t step, uint16_t row_skip);
void vdrv_anim_regs(uint16_t ax0, uint16_t dx0, uint16_t (*draw_ax)(uint8_t tile), int dx_count, uint16_t dx_fixed);
/* the shared helpers (game/shared/screen.c), as MM1's drivers call them: the data of all of a
   sprite's frames mirrored in place at seg:base (through vid_flip), timed with the original's
   loop's costs; the scroll's bookkeeping on the back page (the caller spends the original's
   instructions, scroll_track_insns among them) */
static inline void vdrv_mirror(uint16_t seg, uint16_t base, uint16_t units, uint16_t rows, int unit,
                               int t_init, int t_row, int t_part, int t_swap)
{
    sh_mirror(seg, base, units, rows, unit, VID_FLIP, t_init, t_row, t_part, t_swap);
}
static inline void vdrv_scroll_track(int16_t right, int16_t down, uint16_t col_bytes, uint16_t row_bytes)
{
    sh_scroll_track(mm1_sh_screen(), right, down, col_bytes, row_bytes);
}
static inline int scroll_track_insns(uint8_t dirs) { return sh_scroll_insns(dirs); }
void vdrv_install(const uint16_t *entries);
/* what drawing a sprite did, for the wrappers */
typedef struct {
    uint8_t drawn;              /* 0: cut off at the left edge */
    uint8_t mirrored;           /* the data was mirrored first */
    uint8_t masked;             /* drawn behind the tiles (not VF_NO_MASKING or VF_OPAQUE) */
    uint16_t src, at;           /* drawn: the data and the page offset the blit started from */
    uint16_t cut;               /* not drawn: the bytes off the left edge */
    uint16_t over;              /* drawn: its right end past the screen's (cols + column - row bytes) */
} VdrvSprite;
/* DOS memory: 0 if refused, 0 if there is not that much */
static inline int vdrv_dos_free(uint16_t seg) { return !sh_dos_free(seg); }
static inline int vdrv_dos_alloc(uint16_t paras, uint16_t *seg) { return sh_dos_alloc(paras, seg); }

/* --- a driver --- */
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
} Mm1VideoDriver;
extern const Mm1VideoDriver mm1_vdrv_ega, mm1_vdrv_cga, mm1_vdrv_tandy;
/* the driver the game's table has now (NULL before an init) */
const Mm1VideoDriver *mm1_video_driver(void);

/* asset_load.c */
void read_packed(void);
void load_picture(void);
void load_sprites(void);
/* vdrv_common.c */
void draw_anim_tile(void);
/* vdrv_ega.c */
void mm1_ega_blit_sprite(void);
void mm1_ega_draw_tile(void);
void mm1_ega_init(void);
/* vdrv_tandy.c */
void mm1_tandy_blit_sprite(void);
void mm1_tandy_draw_tile(void);
void mm1_tandy_draw_tile_dx(void);
void mm1_tandy_init(void);
/* vdrv_cga.c */
void cga_blit_sprite(void);
void mm1_cga_draw_tile(void);
void cga_init(void);
#endif
