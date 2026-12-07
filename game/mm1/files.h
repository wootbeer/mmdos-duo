/* files.h - Mega Man (MM1): the file loaders as plain C (asset_load.c: packed data, pictures,
 * sprite files; stage_files.c: a stage's files), for the screens and the main loop. DOS is
 * the machine's: the dos_* helpers call it as the original does (game/shared/machine.c).
 * Names are ours. */
#ifndef MM1_FILES_H
#define MM1_FILES_H
#include "mm1.h"

/* DOS (game/shared/machine.c): open the file named at seg:name for reading (its handle to
   *handle); 1 if it opened. Read n bytes of the file to seg:to; 1 if read. Close it */
static inline int mm1_dos_open(uint16_t seg, uint16_t name, uint16_t *handle) { return sh_dos_open(seg, name, handle); }
static inline int mm1_dos_read(uint16_t handle, uint16_t seg, uint16_t to, uint16_t n) { return sh_dos_read(handle, seg, to, n); }
static inline void mm1_dos_close(uint16_t handle) { sh_dos_close(handle); }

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
