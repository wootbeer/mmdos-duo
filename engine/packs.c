/* packs.c - replacement images by hash, and the dump (packs.h). PNGs are read and written with
 * stb_image and stb_image_write (Sean Barrett, public domain or MIT; engine/vendor/, see
 * licenses/stb_image-LICENSE.txt), on files this code opens itself. */
#include "osfile.h"
#include "packs.h"
#include "../game/shared/vtap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STB_IMAGE_IMPLEMENTATION
#include "vendor/stb_image.h"
#define STBI_WRITE_NO_STDIO
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "vendor/stb_image_write.h"

#ifdef _WIN32
#include <direct.h>
#define PK_MKDIR(p) eng_mkdir(p)
#else
#include <sys/stat.h>
#define PK_MKDIR(p) eng_mkdir(p)
#endif

#define PK_SLOTS 8192                   /* open addressing, a power of 2 */
enum { PK_NONE = 1, PK_LOADED, PK_DUMPED = 4 };
typedef struct { uint64_t hash; uint8_t state; EngPackImage im; } PkEntry;

static char pk_dir[1024];
static int pk_set, pk_replace, pk_dump, pk_n;
static PkEntry pk[PK_SLOTS];

uint64_t eng_pack_hash(const uint8_t *pix, int w, int h)
{
    uint64_t v = 14695981039346656037ull;
    uint8_t hd[4] = { (uint8_t)w, (uint8_t)(w >> 8), (uint8_t)h, (uint8_t)(h >> 8) };
    for (int i = 0; i < 4; i++) { v ^= hd[i]; v *= 1099511628211ull; }
    for (long i = 0; i < (long)w * h; i++) { v ^= pix[i]; v *= 1099511628211ull; }
    return v;
}

void eng_pack_folder(const char *dir, int replace, int dump)
{
    for (int i = 0; i < PK_SLOTS; i++) free(pk[i].im.rgba);
    memset(pk, 0, sizeof pk);
    pk_n = 0;
    pk_set = dir && *dir;
    pk_dump = pk_set && dump;
    pk_replace = pk_set && replace;
    snprintf(pk_dir, sizeof pk_dir, "%s", pk_set ? dir : "");
}

int eng_pack_on(void) { return pk_set; }
int eng_pack_dumping(void) { return pk_dump; }

static PkEntry *pk_entry(uint64_t hash)
{
    uint32_t h = (uint32_t)(hash ^ hash >> 32) & (PK_SLOTS - 1);
    for (int n = 0; n < PK_SLOTS; n++, h = (h + 1) & (PK_SLOTS - 1)) {
        if (pk[h].state && pk[h].hash == hash) return &pk[h];
        if (!pk[h].state) {
            if (pk_n >= PK_SLOTS * 3 / 4) return NULL;
            pk[h].hash = hash;
            pk_n++;
            return &pk[h];
        }
    }
    return NULL;
}

static uint8_t *pk_read(const char *path, long *size)
{
    FILE *f = eng_fopen(path, "rb");
    if (!f) return NULL;
    uint8_t *b = NULL;
    if (fseek(f, 0, SEEK_END) == 0) {
        long n = ftell(f);
        if (n > 0 && n < (64L << 20) && fseek(f, 0, SEEK_SET) == 0 && (b = (uint8_t *)malloc((size_t)n)) != NULL) {
            if (fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
            else *size = n;
        }
    }
    fclose(f);
    return b;
}

const EngPackImage *eng_pack_find(uint64_t hash)
{
    if (!pk_replace) return NULL;
    PkEntry *e = pk_entry(hash);
    if (!e) return NULL;
    if (!(e->state & (PK_NONE | PK_LOADED))) {
        char path[1100];
        long n = 0;
        snprintf(path, sizeof path, "%s/%016llx.png", pk_dir, (unsigned long long)hash);
        uint8_t *file = pk_read(path, &n);
        int w = 0, h = 0, comp = 0;
        uint8_t *px = file ? stbi_load_from_memory(file, (int)n, &w, &h, &comp, 4) : NULL;
        free(file);
        if (px && w > 0 && h > 0 && w <= 4096 && h <= 4096) {     /* (a bigger one is not a tile's) */
            e->im.w = w; e->im.h = h;
            e->im.rgba = (uint8_t *)malloc((size_t)w * h * 4);
            if (e->im.rgba) memcpy(e->im.rgba, px, (size_t)w * h * 4);
        }
        if (px) stbi_image_free(px);
        e->state |= e->im.rgba ? PK_LOADED : PK_NONE;
    }
    return (e->state & PK_LOADED) ? &e->im : NULL;
}

static void pk_write(void *ctx, void *data, int size) { fwrite(data, 1, (size_t)size, (FILE *)ctx); }

void eng_pack_dump(uint64_t hash, const uint8_t *pix, int w, int h, const uint8_t lut[16][3], const char *kind)
{
    if (!pk_dump || w <= 0 || h <= 0) return;
    PkEntry *e = pk_entry(hash);
    if (!e || (e->state & PK_DUMPED)) return;
    e->state |= PK_DUMPED;
    char path[1100];
    snprintf(path, sizeof path, "%s/dump", pk_dir);
    for (char *c = path + 1; *c; c++)        /* the folder and those above it */
        if (*c == '/' || *c == '\\') { char k = *c; *c = 0; PK_MKDIR(path); *c = k; }
    PK_MKDIR(path);
    snprintf(path, sizeof path, "%s/dump/%016llx.png", pk_dir, (unsigned long long)hash);
    FILE *f = eng_fopen(path, "rb");
    if (f) { fclose(f); return; }       /* an earlier run wrote it */
    uint8_t *rgba = (uint8_t *)malloc((size_t)w * h * 4);
    if (!rgba) return;
    for (long i = 0; i < (long)w * h; i++) {
        uint8_t *o = rgba + 4 * i;
        if (pix[i] == VT_CLEAR) { o[0] = o[1] = o[2] = o[3] = 0; continue; }
        memcpy(o, lut[pix[i] & 15], 3);
        o[3] = 255;
    }
    if ((f = eng_fopen(path, "wb")) != NULL) {
        stbi_write_png_to_func(pk_write, f, w, h, 4, rgba, w * 4);
        fclose(f);
        snprintf(path, sizeof path, "%s/dump/index.txt", pk_dir);
        if ((f = eng_fopen(path, "a")) != NULL) {
            fprintf(f, "%016llx %s %dx%d\n", (unsigned long long)hash, kind, w, h);
            fclose(f);
        }
    }
    free(rgba);
}
