/* packs.h - replacement images for the Enhanced picture (README "Replacement packs").
 * An image's key is FNV-1a 64 over its width, height and colour numbers, as 16 hex digits. A pack
 * is a folder of PNGs named by key, any size, alpha below 128 clear. The dump writes each image
 * drawn, once, as dump/<hash>.png and lists it in dump/index.txt. */
#ifndef ENG_PACKS_H
#define ENG_PACKS_H
#include <stdint.h>

typedef struct { int w, h; uint8_t *rgba; } EngPackImage;

uint64_t eng_pack_hash(const uint8_t *pix, int w, int h);
/* set the pack folder (NULL: none), replace and dump; forgets what was loaded */
void eng_pack_folder(const char *dir, int replace, int dump);
int eng_pack_on(void);          /* a folder is set (to replace or to dump) */
int eng_pack_dumping(void);
/* the replacement for an image, loaded the first time it is asked for; NULL if none */
const EngPackImage *eng_pack_find(uint64_t hash);
/* dump the image (w x h colour numbers) in these colours, if not dumped yet */
void eng_pack_dump(uint64_t hash, const uint8_t *pix, int w, int h, const uint8_t lut[16][3], const char *kind);
#endif
