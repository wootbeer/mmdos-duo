/* level_files.h - Mega Man 3: the level files (level_files.c), the start of a level
 * (level_begin.c) and the disk prompts and the fatal-error screen (disk_errors.c), in plain C.
 * Names are ours; the address is where the original keeps the variable. */
#ifndef MM3_LEVEL_FILES_H
#define MM3_LEVEL_FILES_H
#include "level_objects.h"
#include "player.h"

/* ---- the level files ---- */
#define file_name           V16(0x53BD)         /* points at the name, "...?xx" */
#define file_ext            V16(0x53BF)         /* points at the '.' of the extension */
#define file_error          V8(0x53C1)          /* why the game stops: FILE_ERR_* */
#define file_handle         V16(0x53C2)
#define file_pos            V16(0x5906)         /* the next byte in the file buffer */
#define file_left           V16(0x5908)         /* bytes of the file after it */
#define file_buf_seg        V16(0x590A)         /* the file, read whole */
#define lzw_out_seg         V16(0x590C)         /* LZW's string stack and code table (Mm3LzwTable) */
#define disk_prompt_on      V8(0x53BC)          /* 0 no prompt; else the disk to ask for (1 or 2) */
#define line_buf            0x53C4              /* a decoded line or tile; a word while loading objects */
#define FILE_MAX            0xC000              /* the most of a file read */

/* why the game stops (file_error), as the fatal-error screen says it */
enum { FILE_ERR_QUIT, FILE_ERR_MEMORY, FILE_ERR_NOT_FOUND, FILE_ERR_READ, FILE_ERR_SHORT, FILE_ERR_FULL };
#define FILE_FATAL          0xB044              /* the error screen for file_error, then out to DOS */

/* ---- LZW: 12-bit codes, packed from the top of a 32-bit buffer ---- */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW Mm3Lzw {
    uint16_t bits;              /* B1E3 bits waiting in buf */
    uint32_t buf;               /* B1E5 the bits, from the top */
    uint16_t next_code;         /* B1E9 the code the table gets next */
    uint16_t code;              /* B1EB the code being unpacked */
    uint16_t prev;              /* B1ED the code before it */
    uint16_t first;             /* B1EF the first byte of the last string */
    uint16_t stack_n;           /* B1F1 bytes of it still on the stack; LZW_NOTHING_YET before the first */
} Mm3Lzw;
GAME_VIEW_END
_Static_assert(sizeof(Mm3Lzw) == 16, "Mm3Lzw is 16 bytes");
#define LZW_STATE           0xB1E3
#define LZW_NOTHING_YET     0xFFFF
#define LZW_FIRST_CODE      0x100               /* the codes below are bytes */
#define LZW_LAST_CODE       0xFFE               /* the table is full after it */
#define LZW_END             0xFFF               /* the code that ends the data */
static inline Mm3Lzw *mm3_lzw(void) { return (Mm3Lzw *)VPTR(LZW_STATE); }

/* in lzw_out_seg: the bytes of a string, last first, then a byte and a word per code */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW Mm3LzwTable {
    uint8_t stack[0x139D];
    uint8_t suffix[0x139D];     /* the last byte of the code's string */
    uint16_t prefix[0x1000];    /* the code of the rest */
} Mm3LzwTable;
GAME_VIEW_END
_Static_assert(offsetof(Mm3LzwTable, prefix) == 0x273A, "Mm3LzwTable");
static inline Mm3LzwTable *lzw_table_in(uint16_t seg) { return (Mm3LzwTable *)&cpu.memory[LIN(seg, 0)]; }

/* the flags the original's last step leaves after an LZW byte (for the wrappers) */
typedef struct { uint8_t cf, zf; } Mm3LzwFlags;
extern Mm3LzwFlags lzw_flags;

/* ---- sprites: images in their own segment, from sprite_image_at on ---- */
#define sprite_image_seg    V16(0x55C4)
#define sprite_image_end    V16(0x55C6)         /* no image starts at or after it */
#define sprite_image_at     V16(0x55C8)         /* where the next image goes (the driver moves it on) */
#define sprite_height       V8(0x55CA)
#define sprite_width_bytes  V8(0x55CC)
#define sprite_area         V16(0x55CE)         /* width bytes * height */
/* an image's head, before its data */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW Mm3ImageHead {
    uint8_t width, height;      /* bytes, rows */
    uint16_t size;              /* four planes and a mask: 5 * width * height */
    uint8_t zero;
} Mm3ImageHead;
GAME_VIEW_END
_Static_assert(sizeof(Mm3ImageHead) == 5, "Mm3ImageHead is 5 bytes");
#define IMAGE_PACKED_PER_BYTE 9                 /* bytes in the file per byte of width and row */
/* an animation frame (Mm3Frame) as the sprite loader fills it */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW Mm3FrameLoad {
    uint16_t box[4];            /* left, right, top, bottom (from the file) */
    uint16_t off_x, off_y;      /* where the image goes from the hot spot (from the file) */
    uint16_t width;             /* in pixels */
    uint16_t image_off, image_seg;
} Mm3FrameLoad;
GAME_VIEW_END
_Static_assert(sizeof(Mm3FrameLoad) == FRAME_SIZE, "Mm3FrameLoad is a frame");

/* ---- what the map makes ---- */
#define MAP_OBJECTS_MAX     0x96
#define BREAKABLES_MAX      0x32
#define KIND_MAKES_OBJECT   0x40                /* in Mm3Map.breaks: its cells are objects */
#define KIND_HAS_CELL       0x10                /* their objects remember their cell; a breakable */
#define map_handler(n)      V16((uint16_t)(0x195A + 2 * (n)))   /* handler of map object type n */
#define placed_handler(n)   V16((uint16_t)(0x1A27 + 2 * (n)))   /* handler of placed object type n */
#define placed_slots(n)     V16((uint16_t)(0x1A73 + 2 * (n)))   /* slots it takes (with its shots) */
#define PLACED_FIRST        8                   /* the boss and its shots come first */
/* a scan of the map for tile kinds with a flag: what the wrappers need of it */
typedef struct {
    uint16_t kinds;             /* kinds that had the flag (each read its value from the file) */
    uint16_t value;             /* the last one's: its hits (breakables), its handler (objects) */
    uint8_t last_placed;        /* objects: the last kind placed one */
    uint8_t placed;             /* objects: any was placed */
    uint16_t home_x, home_y;    /* objects: the last one placed */
} Mm3KindScan;
typedef struct { Mm3KindScan breakables, objects; } Mm3TileScan;     /* tiles_load's two scans */
/* the level's placed objects: the last one read and its type (for the wrappers) */
typedef struct { Mm3Obj *last; uint16_t type; } Mm3Placed;

/* plain functions: level_files.c */
uint8_t file_next_byte(void);
uint16_t file_next_word(void);
void file_copy_to(uint16_t seg, uint16_t off, uint16_t n);
void lzw_reset(void);
uint16_t lzw_string(Mm3LzwTable *t, uint16_t code, uint16_t *top);
uint16_t lzw_code_next(void);
uint16_t lzw_byte(void);
uint16_t lzw_word(void);
uint16_t lzw_unpack_to(uint16_t seg, uint16_t off, uint16_t n);
void picture_from_file(void);
uint16_t sprites_from_file(uint16_t frames);
Mm3KindScan objects_from_kinds(void);
Mm3KindScan breakables_from_map(void);
Mm3TileScan tiles_from_file(void);
void obj_zero(Mm3Obj *o);
Mm3Placed placed_from_file(void);
Mm3Placed map_from_file(void);
/* disk_errors.c */
void disk_prompt(void);
uint16_t bios_print(uint16_t text);
void level_file_load(void);
void level_file_fatal(uint8_t why);
/* level_begin.c */
void level_start(int from_start);
void text_type(uint16_t text, uint16_t col, uint16_t row, uint16_t face);

/* the routines (register wrappers) */
void disk_prompt_show(void);
void disk_error_handler(void);
void disk_error_install(void);
void text_print_cs(void);
void fatal_file_error(void);
void level_file_read(void);
void file_byte(void);
void file_word(void);
void file_copy(void);
void rle_unpack(void);
void lzw_unwind(void);
void lzw_read_code(void);
void lzw_next_byte(void);
void lzw_next_word(void);
void lzw_unpack(void);
void picture_load(void);
void sprites_load(void);
void objects_from_map(void);
void tile_anims_from_map(void);
void tiles_load(void);
void obj_clear(void);
void objects_load(void);
void map_load(void);
void level_begin(void);
void text_type_out(void);
#endif
