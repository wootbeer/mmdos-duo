/* upscale.h - scaling of indexed images for the Enhanced picture's sharper layers. Each layer is
 * scaled on its own, on colour numbers (VT_CLEAR is a colour too), so a filter never blends
 * across a layer's edge and the picture keeps the card's colours. */
#ifndef ENG_UPSCALE_H
#define ENG_UPSCALE_H
#include <stdint.h>

enum {
    ENG_UPSCALE_NEAREST,        /* each pixel a block */
    ENG_UPSCALE_SCALENX,        /* Scale2x / Scale3x (AdvMAME); 4x is Scale2x twice */
    ENG_UPSCALE_COUNT
};
#define ENG_UPSCALE_MAX 4

/* src: w x h, a row every sw bytes; out: (w * n) x (h * n), packed. n is 1 to 4 */
void eng_upscale(const uint8_t *src, int w, int h, int sw, int n, int filter, uint8_t *out);
#endif
