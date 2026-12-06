/* packs.h - replacement images for the Enhanced picture, keyed by a hash of the decoded image
 * (engine/scene.c, docs/ENGINE.md "Phase 2: video", README "Replacement packs").
 *
 * Every tile and sprite image the drivers load is decoded to colour numbers (vtap.h); its hash
 * is FNV-1a (64 bits) over its width, height and colour numbers (VT_CLEAR included), written as
 * 16 hex digits. A pack is a folder of PNGs named by those hashes (packs/mm1/0123456789abcdef.png):
 * any size (drawn scaled to the image's place), alpha below 128 clear. The dump writes each image
 * drawn on the screen, once, as dump/<hash>.png in the folder (at 1:1, in the colours it has
 * there), and lists it in dump/index.txt. Nothing here touches the game. */
#ifndef ENG_PACKS_H
#define ENG_PACKS_H
#include <stdint.h>

typedef struct { int w, h; uint8_t *rgba; } EngPackImage;

uint64_t eng_pack_hash(const uint8_t *pix, int w, int h);
/* where the pack is (NULL: none), whether its images replace the game's and whether to dump;
   forgets what was loaded */
void eng_pack_folder(const char *dir, int replace, int dump);
int eng_pack_on(void);          /* a folder is set (to replace or to dump) */
int eng_pack_dumping(void);
/* the replacement for an image, loaded the first time it is asked for; NULL if none */
const EngPackImage *eng_pack_find(uint64_t hash);
/* the dump: write the image (w x h colour numbers, VT_CLEAR clear) in these colours, if not yet */
void eng_pack_dump(uint64_t hash, const uint8_t *pix, int w, int h, const uint8_t lut[16][3], const char *kind);
#endif
