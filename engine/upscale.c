/* upscale.c - Scale2x / Scale3x on colour numbers (upscale.h). The rules are AdvMAME's (Andrea
 * Mazzoleni's Scale2x and Scale3x, described at scale2x.it): a pixel becomes 2x2 or 3x3, each
 * part taking a neighbour's colour where two neighbours that meet there have the same colour
 * and the others do not, so diagonal edges come out smooth and no new colour is made. Past the
 * image's edges the edge pixels repeat. */
#include "upscale.h"
#include <stdlib.h>
#include <string.h>

static void nearest(const uint8_t *src, int w, int h, int sw, int n, uint8_t *out)
{
    int ow = w * n;
    for (int y = 0; y < h; y++) {
        uint8_t *o = out + (size_t)y * n * ow;
        const uint8_t *s = src + (size_t)y * sw;
        for (int x = 0; x < w; x++) memset(o + x * n, s[x], (size_t)n);
        for (int k = 1; k < n; k++) memcpy(o + (size_t)k * ow, o, (size_t)ow);
    }
}

static void scale2x(const uint8_t *src, int w, int h, int sw, uint8_t *out)
{
    int ow = w * 2;
    for (int y = 0; y < h; y++) {
        const uint8_t *r0 = src + (size_t)(y > 0 ? y - 1 : y) * sw, *r1 = src + (size_t)y * sw,
                      *r2 = src + (size_t)(y < h - 1 ? y + 1 : y) * sw;
        uint8_t *o0 = out + (size_t)(2 * y) * ow, *o1 = o0 + ow;
        for (int x = 0; x < w; x++) {
            int xl = x > 0 ? x - 1 : x, xr = x < w - 1 ? x + 1 : x;
            uint8_t B = r0[x], D = r1[xl], E = r1[x], F = r1[xr], H = r2[x];
            if (B != H && D != F) {
                o0[2 * x]     = D == B ? D : E;
                o0[2 * x + 1] = B == F ? F : E;
                o1[2 * x]     = D == H ? D : E;
                o1[2 * x + 1] = H == F ? F : E;
            } else {
                o0[2 * x] = o0[2 * x + 1] = o1[2 * x] = o1[2 * x + 1] = E;
            }
        }
    }
}

static void scale3x(const uint8_t *src, int w, int h, int sw, uint8_t *out)
{
    int ow = w * 3;
    for (int y = 0; y < h; y++) {
        const uint8_t *r0 = src + (size_t)(y > 0 ? y - 1 : y) * sw, *r1 = src + (size_t)y * sw,
                      *r2 = src + (size_t)(y < h - 1 ? y + 1 : y) * sw;
        uint8_t *o0 = out + (size_t)(3 * y) * ow, *o1 = o0 + ow, *o2 = o1 + ow;
        for (int x = 0; x < w; x++) {
            int xl = x > 0 ? x - 1 : x, xr = x < w - 1 ? x + 1 : x;
            uint8_t A = r0[xl], B = r0[x], C = r0[xr], D = r1[xl], E = r1[x], F = r1[xr], G = r2[xl], H = r2[x], K = r2[xr];   /* K: the bottom right (I in the usual names) */
            uint8_t *p0 = o0 + 3 * x, *p1 = o1 + 3 * x, *p2 = o2 + 3 * x;
            if (B != H && D != F) {
                p0[0] = D == B ? D : E;
                p0[1] = (D == B && E != C) || (B == F && E != A) ? B : E;
                p0[2] = B == F ? F : E;
                p1[0] = (D == B && E != G) || (D == H && E != A) ? D : E;
                p1[1] = E;
                p1[2] = (B == F && E != K) || (H == F && E != C) ? F : E;
                p2[0] = D == H ? D : E;
                p2[1] = (D == H && E != K) || (H == F && E != G) ? H : E;
                p2[2] = H == F ? F : E;
            } else {
                p0[0] = p0[1] = p0[2] = p1[0] = p1[1] = p1[2] = p2[0] = p2[1] = p2[2] = E;
            }
        }
    }
}

void eng_upscale(const uint8_t *src, int w, int h, int sw, int n, int filter, uint8_t *out)
{
    if (w <= 0 || h <= 0) return;
    if (n < 1) n = 1;
    if (n > ENG_UPSCALE_MAX) n = ENG_UPSCALE_MAX;
    if (n == 1 || filter != ENG_UPSCALE_SCALENX) { nearest(src, w, h, sw, n, out); return; }
    if (n == 2) { scale2x(src, w, h, sw, out); return; }
    if (n == 3) { scale3x(src, w, h, sw, out); return; }
    uint8_t *mid = (uint8_t *)malloc((size_t)w * h * 4);    /* 4x: 2x of 2x */
    if (!mid) { nearest(src, w, h, sw, n, out); return; }
    scale2x(src, w, h, sw, mid);
    scale2x(mid, w * 2, h * 2, w * 2, out);
    free(mid);
}
