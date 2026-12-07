/* image.h - the games' memory (engine/image.c): the 1 MB address space with the program loaded
 * where DOS would load it (the same segments as the reference), DOS's memory blocks, the EXE
 * loader and its EXEPACK unpacking (engine/exepack.c), snapshots of the whole machine, and what
 * is shown (the 320x200 picture of the graphics modes, the 80x25 text cells). */
#ifndef ENG_IMAGE_H
#define ENG_IMAGE_H
#include <stdint.h>

/* power on: an empty machine (memory, clock, video card, BIOS), the game's files in dir */
void eng_image_init(const char *dir);
/* the DOS EXE at path into memory as DOS loads it, CS:IP at its entry; 0 done */
int eng_image_load(const char *path);
/* an EXEPACKed program (CS:IP at LINK's stub): unpack it in C as the stub would, registers, time
   and all, and stand at the program's entry. 1 done, 0 not packed, -1 corrupt (exepack.c) */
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
void eng_image_snap_free(void *snap);
/* the machine now against a snapshot: prints up to max differences (registers, flags in
   flag_mask, memory but the dead stack, video card, timer, keyboard, DOS), returns how many */
int eng_image_snap_diff(const void *ref, uint16_t flag_mask, int max);

int eng_image_text_mode(void);          /* 1: the screen is in a text mode */
const uint8_t *eng_image_text(void);    /* the 80x25 text cells (character, attribute) */
void eng_image_picture(uint8_t *rgb);   /* the graphics screen as 320x200 RGB */
#endif
