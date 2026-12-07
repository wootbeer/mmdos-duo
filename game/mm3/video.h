/* video.h - Mega Man 3's video drivers (EGA, CGA, Tandy: video_*.c, cga_setup.c) and the sprite
 * lists that feed them (sprite_list.c).
 *
 * The game picks a driver from the setup screen (the table at 5054: CGA, EGA, Tandy). Its init
 * fills the table of near routine offsets at 5E09 (DRV_*, mm3.h) that the game calls through. Each
 * driver's routines are plain C (docs/CONVERTING.md, "Plain C"): a function per operation, with
 * parameters and results, gathered in an Mm3VideoDriver (mm3_video_ega, mm3_video_cga,
 * mm3_video_tandy); the @lift functions are the routines as register code reaches them through
 * that table, and leave every register as the original does.
 *
 * In EGA the pages are offsets in A000; in Tandy and CGA they are segments of buffers in main
 * memory that are copied to the screen. The drivers' state is the Mm3Screen at 593C.
 * Names are ours. */
#ifndef MM3_VIDEO_H
#define MM3_VIDEO_H
#include "mm3.h"
#include "../resume.h"

/* ---- the screen: 593C-597B ---- */
GAME_VIEW_BEGIN
/* the sprite being drawn (593D) */
typedef struct GAME_VIEW Mm3SpriteDraw {
    uint8_t  mirror;            /* 593D SPR_MIRROR: draw mirrored (the queue entry's facing, xor the data's) */
    uint8_t  cols;              /* 593E columns to draw: 8 pixels (EGA), 4 (CGA), 2 (Tandy) */
    uint8_t  rows;              /* 593F */
    uint16_t height;            /* 5940 rows in the image (all of it is mirrored) */
    uint16_t stride;            /* 5942 columns in each of its rows */
    uint16_t shift;             /* 5944 EGA: bytes from the image to its copy shifted by 4 pixels */
    uint16_t src_skip;          /* 5946 bytes from the end of a drawn row to the next */
    uint16_t dst_skip;          /* 5948 */
} Mm3SpriteDraw;

/* where a page shows the map (594A, 595C) */
typedef struct GAME_VIEW Mm3View {
    uint16_t map_at;            /* the map byte at the top left */
    uint16_t page;              /* EGA: offset in A000; CGA, Tandy: the buffer's segment */
    uint16_t back;              /* Tandy: the page's background copy */
    uint16_t x, col, fine_x;    /* pixels, tiles, pixels into the tile (0-15) */
    uint16_t y, row, fine_y;
} Mm3View;

typedef struct GAME_VIEW Mm3Screen {
    uint8_t  vflags;            /* 593C VF_* */
    Mm3SpriteDraw spr;          /* 593D */
    Mm3View  cur;               /* 594A the page this frame is drawn on, shown at its end */
    Mm3View  next;              /* 595C the next frame's page: the scroll moves it */
    uint16_t copy_from;         /* 596E the scroll's page copy */
    uint16_t copy_to;
    uint16_t copy_count;
    uint8_t  edges;             /* 5974 SCROLL_*: which edges need new tiles */
    uint8_t  anim_clock;        /* 5975 counts frames, for the animated tiles */
    uint8_t  anim_phase[4];     /* 5976 counters for tiles that animate by them (2..0) */
    uint16_t width;             /* 597A map bytes a row */
} Mm3Screen;
GAME_VIEW_END
_Static_assert(sizeof(Mm3SpriteDraw) == 0x0D, "Mm3SpriteDraw");
_Static_assert(sizeof(Mm3View) == 0x12, "Mm3View");
_Static_assert(sizeof(Mm3Screen) == 0x40, "Mm3Screen");
#define SCREEN          0x593C
static inline Mm3Screen *mm3_screen(void) { return (Mm3Screen *)VPTR(SCREEN); }

/* Mm3Screen.vflags */
#define VF_NO_MASKING   0x01            /* setup: Masking off (CGA: also the smaller buffers) */
#define VF_OPAQUE       0x02            /* set by a sprite entry for one draw: no mask */
#define VF_NO_ANIMATION 0x04            /* setup: Animation off */
#define VF_EGA          0x08
#define VF_WAIT_RETRACE 0x20            /* Tandy: copy the page after a retrace */
/* Mm3Screen.edges */
#define SCROLL_RIGHT    1
#define SCROLL_LEFT     2
#define SCROLL_DOWN     4
#define SCROLL_UP       8
/* Mm3SpriteDraw.mirror, Mm3Sprite.facing */
#define SPR_MIRROR      0x80

#define map_bottom_ofs  V16(0x5982)     /* from the top row of the view in the map to the row below it */
#define ROW_OFFSET      0x5989          /* words: offset of each pixel row in a page */
#define row_offset(i)   V16((uint16_t)(ROW_OFFSET + (i)))   /* i: the row times 2 */
#define EGA_PALETTE     0x5078          /* for int 10h: the 16 colours and the border (EGA) */
#define BIT_REVERSE     0x5D09          /* 256 bytes: EGA a byte's bits reversed; CGA its 2-bit pixels */
#define bit_reverse(b)  V8(BIT_REVERSE + (uint8_t)(b))

/* ---- a sprite list entry (14h bytes), as spr_queue fills it in and the drivers draw it ---- */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW Mm3Sprite {
    uint8_t  vflags;            /* 00 or'd into Mm3Screen.vflags for this draw (VF_OPAQUE) */
    uint8_t  facing;            /* 01 SPR_MIRROR: facing left */
    uint8_t  cols, rows;        /* 02 columns, and the rows to draw */
    uint16_t stride;            /* 04 columns in a row of the image */
    uint16_t height;            /* 06 rows in the image */
    uint16_t shift;             /* 08 EGA: bytes to the copy shifted by 4 pixels */
    uint16_t x;                 /* 0A map pixels */
    uint16_t line;              /* 0C the screen row, times 2 */
    uint16_t skip;              /* 0E rows of the image above the screen */
    uint16_t data, data_seg;    /* 10 far pointer to the image's rows (its header before) */
} Mm3Sprite;
/* the image a frame points to: this header, then the rows */
typedef struct GAME_VIEW Mm3SpriteImage {
    uint8_t  cols, rows;
    uint16_t shift;
    uint8_t  mirrored;          /* SPR_MIRROR: the rows are stored mirrored now */
} Mm3SpriteImage;
/* the sprite part of an animation frame (Mm3Frame.sprite, object.h) */
typedef struct GAME_VIEW Mm3FrameSprite {
    int16_t  off_x, off_y;      /* from the object's hot spot (off_x mirrored with the object) */
    uint16_t width;
    uint16_t image, image_seg;  /* far pointer to the Mm3SpriteImage */
} Mm3FrameSprite;

/* the lists: 0276-0A24 */
#define SPR_LIST_LEN    48
typedef struct GAME_VIEW Mm3SpriteLists {
    Mm3Sprite back[SPR_LIST_LEN];   /* 0276 drawn first */
    Mm3Sprite front[SPR_LIST_LEN];  /* 0636 then these */
    uint16_t back_end, front_end;   /* 09F6 offsets past the last entry */
    Mm3Sprite top;                  /* 09FA the one sprite drawn between them */
    uint8_t  top_used;              /* 0A0E */
    Mm3Sprite shown;                /* 0A0F the entry the drivers build to draw straight on the screen */
    uint8_t  top_clip;              /* 0A23 rows cut off the top of the top sprite */
    uint8_t  clip;                  /* 0A24 the same, for the sprite being queued */
} Mm3SpriteLists;
GAME_VIEW_END
_Static_assert(sizeof(Mm3Sprite) == 0x14, "Mm3Sprite");
_Static_assert(sizeof(Mm3SpriteImage) == 5, "Mm3SpriteImage");
_Static_assert(sizeof(Mm3FrameSprite) == 0x0A, "Mm3FrameSprite");
_Static_assert(sizeof(Mm3SpriteLists) == 0x0A25 - 0x0276, "Mm3SpriteLists");
#define SPRITE_LISTS    0x0276
static inline Mm3SpriteLists *mm3_sprites(void) { return (Mm3SpriteLists *)VPTR(SPRITE_LISTS); }
static inline Mm3Sprite *sprite_at(uint16_t off) { return (Mm3Sprite *)VPTR(off); }
static inline uint16_t sprite_off(const Mm3Sprite *s) { return (uint16_t)((const uint8_t *)s - VPTR(0)); }
static inline Mm3FrameSprite *frame_sprite(uint16_t frame) { return (Mm3FrameSprite *)VPTR(frame + 8); }
static inline Mm3SpriteImage *sprite_image(uint16_t seg, uint16_t off) { return (Mm3SpriteImage *)&cpu.memory[LIN(seg, off)]; }

/* the game's table of the driver's routines (DRIVER_TABLE, DRV_*, drv_entry): mm3.h */

/* ---- the loaders' state (level_files.c) ---- */
#define LOAD_BUF        0x53C4          /* a block of graphics as read from the file */
#define load_buf(i)     V8((uint16_t)(LOAD_BUF + (i)))
#define load_ptr        V16(0x55C8)     /* where the next converted block goes */
#define load_frames     V16(0x55CA)
#define load_cols       V16(0x55CC)
#define load_count      V16(0x55CE)
#define exit_error      V8(0x53C1)      /* the message to leave with; 1: a DOS memory call failed */
#define EXIT_WITH_ERROR 0xB044          /* where the game ends with a message */

/* ---- the memory blocks the drivers take from DOS (segments; some with their size in bytes) ---- */
#define BLOCK_590A      0x590A
#define BLOCK_590C      0x590C
#define BLOCK_590E      0x590E
#define BLOCK_5912      0x5912
#define BLOCK_5916      0x5916
#define BLOCK_591A      0x591A
#define BLOCK_591E      0x591E
#define block_seg(b)    V16(b)
#define block_size(b)   V16((b) + 2)
#define BUF_592A        0x592A          /* EGA: the background copy (for masking); Tandy: the tiles; CGA: page 0 */
#define BUF_592C        0x592C          /* Tandy: page 0; CGA: page 1 */
#define BUF_592E        0x592E          /* Tandy: page 1; CGA: the tiles */
#define BUF_5930        0x5930          /* Tandy: the pages' background copies */
#define BUF_5932        0x5932
#define buf_seg(b)      V16(b)

/* ---- the hardware ---- */
#define VSEG_EGA        0xA000          /* EGA video memory */
#define VSEG_EGA_TILES  0xA6E4          /* the EGA's tiles: A000:6E40 */
#define VSEG_CGA        0xB800          /* CGA and Tandy video memory (2000h banks of interleaved rows) */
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
#define CRTC_OFFSET     0x13            /*   words a row */
#define CRTC_STATUS     6               /* input status 1, from the CRTC's port (3DAh) */
#define STATUS_DISPLAY  0x01            /*   off: drawing the picture */
#define STATUS_VRETRACE 0x08
#define TANDY_ARRAY     0x3DA           /* Tandy video array: index */
#define TANDY_DATA      0x3DE           /*   and data */
#define TANDY_BORDER    0x02            /*   border colour */
#define TANDY_PALETTE   0x10            /*   the 16 palette registers */
#define BIOS_SEG        0x40
#define BIOS_COLUMNS    0x4A
#define BIOS_PAGE_SIZE  0x4C
#define BIOS_CRTC       0x63            /* the CRTC's port */
#define BIOS_ROWS       0x84

/* the segment of the map and the tile attributes (a relocated constant in the original) */
#define MAP_SEG         ((uint16_t)(game_dseg + 0x0D8A))
#define map_byte(i)     M8(MAP_SEG, (uint16_t)(i))
/* a tile's attributes (Mm3Map.breaks): bits 0-1 a rate or a counter's number, ANIM_* */
#define tile_attr(t)    map_byte(t)
#define ANIM_BY_CLOCK   0x04            /* by anim_clock (with ANIM_BY_PHASE: four frames) */
#define ANIM_BY_PHASE   0x08            /* by anim_phase[] */
#define VIEW_COLS       21              /* tiles across the view */

/* an indexed register (index, then value: one word out) */
static inline void vid_reg(uint16_t port, uint8_t index, uint8_t value) { outw(port, (uint16_t)(value << 8 | index)); }
/* the CRT status port (3DAh) from the BIOS's CRTC address */
static inline uint16_t vid_status_port(void)
{
    uint16_t crtc = M16(BIOS_SEG, BIOS_CRTC);
    return (uint16_t)((crtc & 0xFF00) | (uint8_t)(crtc + CRTC_STATUS));
}
/* rep movsb between two segments (through the EGA if they are video memory) */
static inline void vid_copy(uint16_t sseg, uint16_t src, uint16_t dseg, uint16_t dst, uint16_t n)
{
    while (n--) SET8(dseg, dst++, M8(sseg, src++));
}
/* flags as an add or sub of 16 bits leaves them (CF and ZF), or a logic instruction */
#if GAME_REGS
#ifndef MM3_OBJECT_H                    /* object.h has the same two (sprite_list.c has both) */
static inline void flags_add16(uint16_t a, uint16_t b) { set_cf((uint32_t)a + b > 0xFFFF); set_zf((uint16_t)(a + b) == 0); }
static inline void flags_logic(unsigned r) { set_cf(0); set_zf(r == 0); }
#endif
static inline void flags_sub16(uint16_t a, uint16_t b) { set_cf(a < b); set_zf(a == b); }
static inline void cld(void) { cpu.flags &= ~F_DF; }
#endif

/* ---- what the drivers share ---- */

/* the scroll's bookkeeping (the same in the three drivers): the next view moves right and down by
   so many pixels; when a whole tile is crossed its map position moves and the page copy is set
   one tile over (col_bytes: a tile column in the page, row_bytes: a tile row), with edges saying
   which edge to draw. Spends the original's instructions for the crossings when timed. */
void video_scroll_track(int16_t right, int16_t down, uint16_t col_bytes, uint16_t row_bytes, int timed);
/* is an animated tile drawn this frame, and as which tile? (ega_anim_tile, 6190) */
typedef struct {
    uint8_t draw;               /* 1: draw tile */
    uint8_t tile;
    uint8_t by_clock;           /* animated by anim_clock (attribute 4); else by anim_phase */
    uint8_t ticks;              /* by the clock, not its frame: the clock, shifted as far as the test went */
    int insns;                  /* the original's instructions: before the draw if drawn, else all */
} VideoAnim;
VideoAnim video_anim_frame(uint8_t tile, uint8_t attr);
/* draw the animated tile at seg:at through the driver's table (6190): cx = count, the driver keeps it
   (the rig: es = seg) */
void video_anim_tile(uint8_t tile, uint8_t attr, uint16_t seg, uint16_t at, uint16_t count);
/* the animated tiles of the view: rows of 21 tiles from the map at cur.map_at, onto seg:at (step
   bytes a tile, row_step from a row's start to the next), each animated one costing call_insns
   more (the call). The draws go through the game's table (6190), with the loop's registers. */
void video_anim_view(uint16_t seg, uint16_t at, int rows, uint16_t step, uint16_t row_step, int call_insns);
/* ax as the view loops leave it, after video_anim_view: al the last tile's attributes (or what
   its draw left), ah the clock as tested if the last animated tile was not due (else what the
   last draw left, or what it was) */
void video_anim_regs(int rows);
/* bx and the flags as the scrolls leave them: past the column drawn (its last add), else the
   map position (rows: the tiles in a column) */
void video_scroll_regs(int rows);
/* mirror an image in place (seg:data, its flag byte before): each row's columns (unit bytes) in
   the other order, each byte through bit_reverse, the flag toggled. Timed with the original's
   instructions: at the start, a row, a part of a column, a swap */
void video_mirror(uint16_t seg, uint16_t data, uint16_t cols, uint16_t rows, int unit,
                  int t_start, int t_row, int t_part, int t_swap);
/* DOS: free the block at seg (ah = 49h; the registers as DOS leaves them); 1 if refused */
int video_dos_free(uint16_t seg);
/* DOS: allocate paras paragraphs (ah = 48h, bx); 0 if there is not that much */
int video_dos_alloc(uint16_t paras, uint16_t *seg);
/* put a driver's routines in the game's table */
void video_install(const uint16_t *entries);

/* what drawing a sprite did, for the wrappers */
typedef struct {
    uint8_t drawn;              /* 0: all of it off the left edge */
    uint8_t mirrored;           /* the image was mirrored first */
    uint8_t masked;             /* drawn where the background lets it (not VF_NO_MASKING or VF_OPAQUE) */
    uint16_t src;               /* the rows the blit started from */
    uint16_t at;                /* drawn: where the blit started (EGA: with the page); not drawn:
                                   the row's offset in the page */
    uint16_t cut;               /* not drawn: the columns off the left edge */
    uint16_t over;              /* drawn: its right end past the row (cols + column - row bytes) */
} VideoSprite;

/* fill in the lists' entry for drawing straight on the screen (Mm3SpriteLists.shown): the
   sprite of a frame at its offsets from (x, y), opaque */
Mm3Sprite *video_shown_entry(uint16_t frame, uint16_t x, uint16_t y);

/* ---- a driver ---- */
typedef struct Mm3VideoDriver {
    const char *name;
    const uint16_t *entries;    /* its routines' offsets, for the game's table (DRV_* order) */
    int (*init)(void);          /* the video mode, tables, buffers; 0: no memory */
    int (*free_memory)(void);   /* 0: DOS refused */
    void (*put_row)(void);      /* a picture row from load_buf to load_ptr on the draw page; load_ptr to the next */
    void (*convert_sprites)(uint16_t seg);          /* the sprites just loaded at seg:load_ptr (es) */
    uint16_t (*store_tile)(uint16_t at);            /* a tile from load_buf; returns where the next goes */
    uint16_t (*store_tile_mask)(uint16_t at);       /* its mask, the same */
    void (*draw_map_tile)(uint8_t tile, uint16_t col, uint16_t row);    /* on the next page */
    void (*draw_tile)(uint8_t tile, uint16_t seg, uint16_t at);     /* on a page (EGA: seg = A000) */
    void (*scroll)(int16_t right, int16_t down);    /* the next page from the drawn one */
    void (*draw_bar)(uint16_t col, uint8_t units, uint8_t colour);      /* an energy bar on the draw page */
    VideoSprite (*draw_sprite)(const Mm3Sprite *s);
    uint8_t (*wait_retraces)(uint16_t n);           /* returns the last status read (Tandy: none) */
    uint16_t (*show_page)(void);    /* show the draw page; returns the next frame's */
    void (*animate_tiles)(void);    /* the animated tiles in view */
    void (*clear_page)(void);       /* (Tandy: none) */
    void (*draw_tile_shown)(uint8_t tile, uint16_t line, uint16_t col);  /* straight on the screen */
    void (*draw_bar_shown)(uint16_t line, uint16_t col, uint8_t units, uint8_t colour);
    VideoSprite (*draw_sprite_shown)(uint16_t frame, uint16_t x, uint16_t y);  /* a frame's sprite (Tandy: none) */
    void (*draw_screen)(void);      /* the whole view, on the first page */
    void (*spare)(void);            /* 5E2B: the game never calls it */
} Mm3VideoDriver;
extern const Mm3VideoDriver mm3_video_ega, mm3_video_cga, mm3_video_tandy;
/* the driver the game's table has now (NULL before an init) */
const Mm3VideoDriver *mm3_video_driver(void);
/* the driver whose routine the game's table has for operation i (a test can mix them: the Tandy
   ones); the client stops if none has it */
const Mm3VideoDriver *mm3_drv(int i);
/* a call of the driver's operation i through the game's table, as plain C (the client): op is the
   operation's call, charged as the routine at drv_entry(i):  DRV(DRV_SCROLL, scroll(x, y));
   DRV_ARG passes the engine's view of the game what the original has in di (a frame, a column).
   The rig calls drv_entry(i) through the machine (call_asm), where the verifier checks it */
#define DRV(i, op) CHARGED_BY(lift_at(lift_code(), drv_entry(i)), mm3_drv(i)->op)
#define DRV_ARG(i, arg, op) CHARGED_BY_ARG(lift_at(lift_code(), drv_entry(i)), arg, mm3_drv(i)->op)
/* the same, keeping what the operation returns in var */
#define DRV_GET(i, arg, var, op) CHARGED_BY_ARG(lift_at(lift_code(), drv_entry(i)), arg, var = mm3_drv(i)->op)

/* an energy bar through the driver (5E15): column (BAR_*), units, colour */
static inline void vid_draw_bar(uint16_t column, uint8_t units, uint8_t colour)
{
#if GAME_LIFT
    di = column; ch = units; cl = colour;
    call_asm(drv_entry(DRV_DRAW_BAR));
#else
    DRV_ARG(DRV_DRAW_BAR, column, draw_bar(column, units, colour));
#endif
}

/* ---- the CGA driver (video_cga_p1.c, video_cga_p2.c, cga_setup.c) ---- */
#define CGA_ROW         0x54            /* bytes a row of a page (336 pixels) */
#define CGA_SCREEN_ROW  0x50            /* and of the screen */
#define CGA_TILE_ROWS   (16 * CGA_ROW)  /* a row of tiles */
#define CGA_PAGE_SIZE   0x4980          /* 224 rows; the page's background copy follows */
#define CGA_TILE_BYTES  64              /* 4 bytes a row */
#define CGA_TILE_MASKS  0x4000          /* in the tiles' block, the masks after the tiles */
#define CGA_BANK        0x2000          /* the screen's odd rows */
#define CGA_VIEW_ROWS   14
#define cga_page0       buf_seg(BUF_592A)
#define cga_page1       buf_seg(BUF_592C)
#define cga_tiles_seg   buf_seg(BUF_592E)   /* the tiles, 2 bits a pixel, and their masks */
/* where cga_draw_sprite draws: a page (rows of 54h bytes, ROW_OFFSET) or, for the sprite
   drawn straight on the screen, the screen itself (rows of 50h bytes in two banks,
   SCREEN_ROW_OFFSET) */
#define sprite_row_bytes  V16(0x78D7)   /* bytes in a row */
#define sprite_line       V16(0x78D9)   /* the sprite's row, times 2; bit 1: starts in the odd bank */
#define sprite_row_table  V16(0x78DB)   /* ROW_OFFSET or SCREEN_ROW_OFFSET */
#define SCREEN_ROW_OFFSET 0x78DD        /* 200 words: offset of each pixel row at B800 */
#define screen_row_offset(i) V16((uint16_t)(SCREEN_ROW_OFFSET + (i)))  /* i: the row times 2 */
extern const uint16_t mm3_cga_entries[DRV_ENTRIES];
/* the plain functions of video_cga_p1.c, for mm3_video_cga (video_cga_p2.c) */
void cga_row_put(void);
void cga_sprites_convert(uint16_t seg);
uint16_t cga_tile_store(uint16_t at);
uint16_t cga_tile_mask_store(uint16_t at);
void cga_map_tile_put(uint8_t tile, uint16_t col, uint16_t row);
void cga_tile_put(uint8_t tile, uint16_t seg, uint16_t at);
void cga_scroll_view(int16_t right, int16_t down);
void cga_bar_put(uint16_t col, uint8_t units, uint8_t colour);
uint16_t cga_tile_ax(uint8_t tile);
int cga_mode_setup(void);               /* cga_setup.c */

/* the routines other files call */
void ega_anim_tile(void);
void cga_setup(void);
extern const GameVar mm3_cga_vars[];     /* video_cga_p2.c: its statics (save states) */
#endif
