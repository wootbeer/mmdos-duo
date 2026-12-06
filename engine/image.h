/* image.h - the games' memory (engine/image.c). Phase 1: a thin interface over the emulated PC's
 * 1 MB (rig/pc.c): the address space, snapshots of the whole machine, and what is shown (the
 * 320x200 picture of the graphics modes, the 80x25 text cells). Phase 3 turns it into the games'
 * segments as plain arrays (docs/ENGINE.md, "Game data, in stages"). */
#ifndef ENG_IMAGE_H
#define ENG_IMAGE_H
#include <stdint.h>

uint8_t *eng_image_mem(void);           /* the 1 MB address space (LIN(seg, off) into it) */
void *eng_image_snap_new(void);         /* a snapshot of the whole machine */
void eng_image_snap_take(void *snap);
void eng_image_snap_put(const void *snap);
void eng_image_snap_free(void *snap);

int eng_image_text_mode(void);          /* 1: the screen is in a text mode */
const uint8_t *eng_image_text(void);    /* the 80x25 text cells (character, attribute) */
void eng_image_picture(uint8_t *rgb);   /* the graphics screen as 320x200 RGB */
#endif
