/* image.c - the games' memory over the emulated PC (image.h) */
#include "image.h"
#include "../rig/pc.h"
#include <stdlib.h>

uint8_t *eng_image_mem(void) { return pc_mem(); }
void *eng_image_snap_new(void) { return pc_snap_new(); }
void eng_image_snap_take(void *snap) { pc_snap_take(snap); }
void eng_image_snap_put(const void *snap) { pc_snap_put(snap); }
void eng_image_snap_free(void *snap) { free(snap); }

int eng_image_text_mode(void) { int m = pc_video_mode(); return m <= 3 || m == 7; }
const uint8_t *eng_image_text(void) { return pc_mem() + 0xB8000; }
void eng_image_picture(uint8_t *rgb) { pc_render(rgb); }
