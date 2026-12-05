/* vdrv.h - Mega Man's three video drivers (EGA, Tandy, CGA: vdrv_*.c) and the picture and
 * sprite file loaders that feed them (asset_load.c).
 *
 * The game calls the driver through a table of routine offsets in the code segment that the
 * driver's init routine fills in. Most of the driver state is in the data segment (load para
 * 0000, D8/D16 here); the code segment (V8/V16) has the table, the buffers' segments, the row
 * offsets and the loader's state. Names are ours. */
#ifndef MM1_VDRV_H
#define MM1_VDRV_H
#include "mm1.h"

/* the data segment, at the load segment */
#define DATA_SEG        ((uint16_t)(game_dseg - 0x0FFA))
#define D8(o)           (cpu.memory[LIN(DATA_SEG, (o))])
#define D16(o)          (*(u16a *)&cpu.memory[LIN(DATA_SEG, (o))])
/* through whatever ds is (routines that do not set it themselves) */
#define DS8(o)          (cpu.memory[LIN(ds, (o))])
#define DS16(o)         (*(u16a *)&cpu.memory[LIN(ds, (o))])

/* --- data segment --- */
#define vid_flags       0x87F0          /* VF_* (setup screen choices, and the sprite being drawn) */
#define VF_NO_MASKING   0x01            /* "Masking: OFF": sprites are drawn over everything */
#define VF_OPAQUE       0x02            /* this sprite is drawn without its mask */
#define VF_VGA          0x40            /* EGA driver on a VGA */
/* the sprite being drawn, from its descriptor */
#define spr_flags       0x87F1          /* 80h: mirror it (relative to how its data is stored now) */
#define spr_width       0x87F2          /* columns to draw (bytes on the screen), clipped */
#define spr_rows        0x87F3
#define spr_all_rows    0x87F4          /* rows of all its frames (for mirroring) */
#define spr_units       0x87F6          /* units per row in the data (8 pixels each) */
#define spr_size        0x87F8          /* bytes of data, to the copy shifted 4 pixels */
#define spr_src_skip    0x87FA          /* bytes from a row's end to the next, data and screen */
#define spr_dst_skip    0x87FC
#define map_view        0x87FE          /* the map byte at the screen's top left */
#define page_show       0x8800          /* EGA: video offset of the page shown; Tandy/CGA: its buffer's segment */
#define page_show_mask  0x8802          /* Tandy: segment of its tile mask buffer */
#define scroll_x        0x8804          /* the camera, in pixels */
#define scroll_fine     0x8808          /* the camera's pixel offset into the tiles */
#define scroll_y        0x880A
#define scroll_row      0x880E          /* first screen row of the page shown */
#define map_pos         0x8810          /* map byte at the top left of the drawn area */
#define page_back       0x8812          /* the page drawn into (offset or segment as page_show) */
#define page_back_mask  0x8814
#define scroll_x_total  0x8816
#define scroll_tile_x   0x8818
#define scroll_x_frac   0x881A          /* pixels into the tile (0-15) */
#define scroll_y_total  0x881C
#define scroll_tile_y   0x881E
#define scroll_y_frac   0x8820
#define copy_src        0x8822          /* scroll: the page copy */
#define copy_dst        0x8824
#define copy_len        0x8826
#define scroll_dirs     0x8828          /* 1 right, 2 left, 4 down, 8 up: the edges to draw */
#define anim_tick       0x8829          /* frame counter for animated tiles */
#define anim_phase      0x882A          /* 3-phase animation counters, 4 of them */
#define map_width       0x882E          /* map bytes per row */
#define map_bottom      0x8836          /* map offset of the row below the screen */
#define tile_attr       0x89F4          /* per tile: 10h/20h animated, see draw_anim_tile */
#define ega_tile_masks  0x67F0          /* EGA: tile masks in the data segment (and tiles in video memory) */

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
#define buf_seg(i)      V16(0x13B6 + 2 * (i))  /* Tandy and CGA: the memory they allocated */
#define row_ofs(i)      V16(0x13C8 + (i))      /* byte offset (word index * 2) -> offset of that screen row */
#define flip_table      0x1568          /* 256 bytes: a byte's pixels mirrored */
#define ega_palette     0x115D
#define tandy_palette   0x114D

/* flags as an add or sub would leave them */
static inline void flags_add16(uint16_t a, uint16_t b) { set_cf((uint32_t)a + b > 0xFFFF); set_zf((uint16_t)(a + b) == 0); }
static inline void flags_sub16(uint16_t a, uint16_t b) { set_cf(a < b); set_zf(a == b); }

/* rep movsb / rep movsw / rep stosb / rep stosw, a byte at a time (video memory too) */
static inline void rep_movsb(void) { for (; cx; cx--) { SET8(es, di, M8(ds, si)); si++; di++; } }
static inline void rep_movsw(void) { for (; cx; cx--) { SET8(es, di, M8(ds, si)); SET8(es, di + 1, M8(ds, si + 1)); si += 2; di += 2; } }
static inline void rep_stosb(void) { for (; cx; cx--) { SET8(es, di, al); di++; } }
static inline void rep_stosw(void) { for (; cx; cx--) { SET8(es, di, al); SET8(es, di + 1, ah); di += 2; } }
static inline void movsw1(void) { SET8(es, di, M8(ds, si)); SET8(es, di + 1, M8(ds, si + 1)); si += 2; di += 2; }
/* rcl by one through the carry c (0/1) */
static inline uint8_t rcl8(uint8_t v, int *c) { int o = v >> 7; v = (uint8_t)(v << 1 | *c); *c = o; return v; }
static inline uint16_t rcl16(uint16_t v, int *c) { int o = v >> 15; v = (uint16_t)(v << 1 | *c); *c = o; return v; }
/* a mask byte to one bit pair (CGA) or nibble (Tandy) per pixel, bit 0 to the lowest */
static inline uint16_t mask_pairs(uint8_t m) { uint16_t r = 0; for (int k = 0; k < 8; k++) if (m >> k & 1) r |= 3 << 2 * k; return r; }
static inline uint16_t mask_nibbles(uint8_t m) { uint16_t r = 0; for (int k = 0; k < 4; k++) if (m >> k & 1) r |= 0xF << 4 * k; return r; }
/* wait for the vertical retrace on port dx (al = the status read); the loop is timed */
static inline void wait_retrace(void) { do { spend(1); al = inb(dx); spend(2); } while (!(al & 8)); }

/* asset_load.c */
void read_packed(void);
void load_picture(void);
void load_sprites(void);
/* vdrv_common.c */
void draw_anim_tile(void);
void scroll_track(void);
int scroll_track_insns(uint8_t dirs);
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
