/* image.h - the games' memory (image.c): the 1 MB address space with the program at the same
 * segments as the reference, DOS memory blocks, the EXE loader, machine snapshots and the screen. */
#ifndef ENG_IMAGE_H
#define ENG_IMAGE_H
#include <stdint.h>

/* power on: an empty machine (memory, clock, video card, BIOS), the game's files in dir */
void eng_image_init(const char *dir);
/* the DOS EXE at path into memory as DOS loads it, CS:IP at its entry; 0 done */
int eng_image_load(const char *path);
/* unpack an EXEPACKed program in C as LINK's stub would, registers and time included, and stop
   at the program's entry. 1 done, 0 not packed, -1 corrupt (exepack.c) */
int eng_image_unpack(void);
extern uint16_t eng_load_seg;           /* where the program was loaded */

/* DOS's memory blocks (int 21h 48h-4Ah); in paragraphs. 1 done; else *largest is what there is */
int eng_mem_alloc(uint16_t paras, uint16_t *seg, uint16_t *largest);
int eng_mem_free(uint16_t seg);
int eng_mem_resize(uint16_t seg, uint16_t paras, uint16_t *largest);

uint8_t *eng_image_mem(void);           /* the 1 MB address space (LIN(seg, off) into it) */
void *eng_image_snap_new(void);         /* a snapshot of the whole machine */
void eng_image_snap_take(void *snap);
void eng_image_snap_put(const void *snap);
/* print up to max differences between the machine and a snapshot (flags in flag_mask only, the
   dead stack skipped); returns how many */
int eng_image_snap_diff(const void *ref, uint16_t flag_mask, int max);

int eng_image_text_mode(void);          /* 1: the screen is in a text mode */
const uint8_t *eng_image_text(void);    /* the 80x25 text cells (character, attribute) */
void eng_image_picture(uint8_t *rgb);   /* the graphics screen as 320x200 RGB */
#endif
