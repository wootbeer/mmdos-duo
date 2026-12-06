/* files.h - Mega Man (MM1): the file loaders as plain C (asset_load.c: packed data, pictures,
 * sprite files; stage_files.c: a stage's files), for the screens and the main loop. DOS is
 * register code: the dos_* helpers set its inputs as the original does before each int 21h.
 * Names are ours. */
#ifndef MM1_FILES_H
#define MM1_FILES_H
#include "mm1.h"

/* DOS: open the file named at seg:name for reading (ax = its handle); 1 if it opened */
static inline int mm1_dos_open(uint16_t seg, uint16_t name)
{
    ds = seg; dx = name;
    ax = 0x3D00;
    dos_int(0x21);
    return !get_cf();
}
/* read n bytes of the file to seg:to; 1 if read */
static inline int mm1_dos_read(uint16_t handle, uint16_t seg, uint16_t to, uint16_t n)
{
    bx = handle; cx = n;
    ds = seg; dx = to;
    ax = 0x3F00;
    dos_int(0x21);
    return !get_cf();
}
static inline void mm1_dos_close(uint16_t handle)
{
    bx = handle;
    ax = 0x3E00;
    dos_int(0x21);
}

/* what loading a sprite file did */
typedef struct {
    uint8_t error;              /* 0, or the letter for load_error: O open, R read, V no room */
    uint16_t frames_end;        /* the frame after the last one filled in */
} Mm1Loaded;

/* asset_load.c */
int mm1_read_packed(uint16_t seg, uint16_t at, uint16_t n);     /* 1 if read */
int mm1_load_picture(uint16_t seg, uint16_t name);              /* 0, or the error letter */
Mm1Loaded mm1_load_sprites(uint16_t seg, uint16_t name, uint16_t fseg, uint16_t frames,
                           uint16_t to, uint16_t room);
/* stage_files.c */
int mm1_load_blocks(uint16_t seg, uint16_t name);               /* 0, or the error letter */
int mm1_load_stage_files(uint16_t name, uint16_t dot);
int mm1_load_stage(void);

/* the routines (register wrappers) */
void read_packed(void);
void load_picture(void);
void load_sprites(void);
void load_block_file(void);
void load_stage_files(void);
void load_stage(void);
#endif
