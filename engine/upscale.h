/* upscale.h - indexed images made bigger for the Enhanced picture's sharper layers
 * (engine/scene.c, docs/ENGINE.md "Phase 2: video").
 *
 * The scene scales each layer on its own, on colour numbers (0-15, VT_CLEAR for a sprite's
 * clear pixels, which counts as a colour of its own), so a filter never blends across a layer's
 * edge and the picture keeps the card's colours: the background (the tiles of the view as one
 * image), each sprite image, each late tile. */
#ifndef ENG_UPSCALE_H
#define ENG_UPSCALE_H
#include <stdint.h>

enum {
    ENG_UPSCALE_NEAREST,        /* each pixel a block */
    ENG_UPSCALE_SCALENX,        /* Scale2x / Scale3x (AdvMAME); 4x is Scale2x twice */
    ENG_UPSCALE_COUNT
};
#define ENG_UPSCALE_MAX 4

/* src: w x h colour numbers, a row every sw bytes; out: (w * n) x (h * n), a row every w * n
   bytes. n 1 to 4 */
void eng_upscale(const uint8_t *src, int w, int h, int sw, int n, int filter, uint8_t *out);
#endif
