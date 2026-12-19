/* image.c - the games' memory: power on, the EXE loader, DOS memory blocks, snapshots. */
#include "osfile.h"
#include "image.h"
#include "machine.h"
#include "clock.h"
#include "dos.h"
#include "files.h"
#include "ports.h"
#include "display/display.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define M eng_m

EngMachine eng_m;
uint16_t eng_load_seg;

uint8_t *eng_image_mem(void) { return M.mem; }

/* ---------------- power on ---------------- */
void eng_image_init(const char *dir)
{
    eng_files_dir(dir);
    memset(&M, 0, sizeof M);
    cpu.memory = M.mem;
    eng_ports_init();
    eng_bios_init();
    eng_clock_reset();
    eng_display_init();
    cpu_reset();
}

/* ---------------- DOS memory ---------------- */
#define MEM_TOP 0xA000

static void mem_init(uint16_t start)
{
    M.nblocks = 1; M.blocks[0].seg = start; M.blocks[0].size = MEM_TOP - start; M.blocks[0].used = 0;
}
static void mem_merge(void)
{
    for (int i = 0; i + 1 < M.nblocks; i++)
        if (!M.blocks[i].used && !M.blocks[i + 1].used) {
            M.blocks[i].size += M.blocks[i + 1].size;
            memmove(&M.blocks[i + 1], &M.blocks[i + 2], (M.nblocks - i - 2) * sizeof(EngBlock));
            M.nblocks--; i--;
        }
}
int eng_mem_alloc(uint16_t paras, uint16_t *seg, uint16_t *largest)
{
    EngBlock *b = M.blocks;
    uint16_t big = 0;
    for (int i = 0; i < M.nblocks; i++) {
        if (b[i].used) continue;
        if (b[i].size > big) big = b[i].size;
        if (b[i].size >= paras) {
            if (b[i].size > paras) {
                memmove(&b[i + 2], &b[i + 1], (M.nblocks - i - 1) * sizeof(EngBlock));
                M.nblocks++;
                b[i + 1].seg = b[i].seg + paras;
                b[i + 1].size = b[i].size - paras;
                b[i + 1].used = 0;
                b[i].size = paras;
            }
            b[i].used = 1; *seg = b[i].seg; return 1;
        }
    }
    *largest = big; return 0;
}
int eng_mem_free(uint16_t seg)
{
    for (int i = 0; i < M.nblocks; i++)
        if (M.blocks[i].seg == seg && M.blocks[i].used) { M.blocks[i].used = 0; mem_merge(); return 1; }
    return 0;
}
int eng_mem_resize(uint16_t seg, uint16_t paras, uint16_t *largest)
{
    EngBlock *b = M.blocks;
    for (int i = 0; i < M.nblocks; i++) {
        if (b[i].seg != seg || !b[i].used) continue;
        if (paras <= b[i].size) {
            if (paras < b[i].size) {
                memmove(&b[i + 2], &b[i + 1], (M.nblocks - i - 1) * sizeof(EngBlock));
                M.nblocks++;
                b[i + 1].seg = seg + paras; b[i + 1].size = b[i].size - paras; b[i + 1].used = 0;
                b[i].size = paras; mem_merge();
            }
            return 1;
        }
        if (i + 1 < M.nblocks && !b[i + 1].used && b[i].size + b[i + 1].size >= paras) {
            uint16_t total = b[i].size + b[i + 1].size;
            b[i].size = paras;
            if (total > paras) { b[i + 1].seg = seg + paras; b[i + 1].size = total - paras; }
            else { memmove(&b[i + 1], &b[i + 2], (M.nblocks - i - 2) * sizeof(EngBlock)); M.nblocks--; }
            return 1;
        }
        *largest = b[i].size + (i + 1 < M.nblocks && !b[i + 1].used ? b[i + 1].size : 0);
        return 0;
    }
    *largest = 0; return 0;
}

/* ---------------- the EXE ---------------- */
int eng_image_load(const char *path)
{
    uint8_t *mem = M.mem;
    FILE *f = eng_fopen(path, "rb");
    if (!f) return 1;
    static uint8_t buf[0x100000];
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    if (n < 28 || buf[0] != 'M' || buf[1] != 'Z') return 2;
    uint16_t lastp = buf[2] | buf[3] << 8, pages = buf[4] | buf[5] << 8, nrel = buf[6] | buf[7] << 8;
    uint16_t hdrp = buf[8] | buf[9] << 8, minal = buf[10] | buf[11] << 8, maxal = buf[12] | buf[13] << 8;
    uint16_t ss = buf[14] | buf[15] << 8, sp = buf[16] | buf[17] << 8, ip = buf[20] | buf[21] << 8, cs = buf[22] | buf[23] << 8;
    uint16_t relo = buf[24] | buf[25] << 8;
    size_t size = (pages - 1) * 512 + (lastp ? lastp : 512) - hdrp * 16;
    if (!pages || hdrp * 16u > n || size > n - hdrp * 16u || relo + nrel * 4u > n) return 2;   /* truncated */
    uint16_t paras = (size + 15) / 16 + 0x10;
    uint16_t want = paras + (maxal > minal ? maxal : minal);
    mem_init(0x0800);
    uint16_t largest;
    if (!eng_mem_alloc(want, &M.psp_seg, &largest)) { if (!eng_mem_alloc(largest, &M.psp_seg, &largest)) return 3; }
    uint16_t load = M.psp_seg + 0x10;
    if (load * 16u + size > sizeof M.mem - 0x10000) return 3;
    eng_load_seg = load;
    memcpy(mem + load * 16, buf + hdrp * 16, size);
    for (int i = 0; i < nrel; i++) {
        uint16_t o = buf[relo + i * 4] | buf[relo + i * 4 + 1] << 8, s = buf[relo + i * 4 + 2] | buf[relo + i * 4 + 3] << 8;
        uint32_t a = (load + s) * 16 + o;
        uint16_t v = mem[a] | mem[a + 1] << 8; v += load;
        mem[a] = v; mem[a + 1] = v >> 8;
    }
    uint32_t p = M.psp_seg * 16;
    mem[p] = 0xCD; mem[p + 1] = 0x20;
    mem[p + 2] = (MEM_TOP) & 0xFF; mem[p + 3] = MEM_TOP >> 8;
    mem[p + 0x80] = 0; mem[p + 0x81] = 0x0D;
    cpu.s[CS] = cs + load; cpu.ip = ip; cpu.s[SS] = ss + load; cpu.r[SP] = sp;
    cpu.s[DS] = cpu.s[ES] = M.psp_seg;
    cpu.flags = 0xF202;
    return 0;
}

/* ---------------- what is shown ---------------- */
int eng_image_text_mode(void) { int m = eng_display_mode(); return m <= 3 || m == 7; }
const uint8_t *eng_image_text(void) { return M.mem + 0xB8000; }
void eng_image_picture(uint8_t *rgb) { eng_display_render(rgb); }

/* ---------------- snapshots ---------------- */
void *eng_image_snap_new(void) { return malloc(sizeof(EngMachine)); }
void eng_image_snap_take(void *m)
{
    M.cpu = cpu; M.icount = eng_icount;
    eng_files_tell(M.fpos);
    memcpy(m, &M, sizeof M);
    ((EngMachine *)m)->cpu.memory = NULL;  /* an address: not part of the state (snap_put keeps cpu's) */
}
void eng_image_snap_put(const void *m)
{
    memcpy(&M, m, sizeof M);
    eng_icount = M.icount; memcpy(cpu.r, M.cpu.r, sizeof cpu.r); memcpy(cpu.s, M.cpu.s, sizeof cpu.s);
    cpu.ip = M.cpu.ip; cpu.flags = M.cpu.flags; cpu.halted = M.cpu.halted;
    eng_files_seek(M.fpos);
}

int eng_image_snap_diff(const void *ref, uint16_t flag_mask, int max)
{
    const EngMachine *b = ref;
    int n = 0;
    long fpos[ENG_FILES];
    M.cpu = cpu;
    static const char *rn[] = { "ax", "cx", "dx", "bx", "sp", "bp", "si", "di" }, *sn[] = { "es", "cs", "ss", "ds" };
#define REPORT(...) do { if (n++ < max) fprintf(stderr, "    " __VA_ARGS__); } while (0)
    for (int i = 0; i < 8; i++) if (cpu.r[i] != b->cpu.r[i]) REPORT("%s %04X, original %04X\n", rn[i], cpu.r[i], b->cpu.r[i]);
    for (int i = 0; i < 4; i++) if (cpu.s[i] != b->cpu.s[i]) REPORT("%s %04X, original %04X\n", sn[i], cpu.s[i], b->cpu.s[i]);
    if (cpu.ip != b->cpu.ip) REPORT("ip %04X, original %04X\n", cpu.ip, b->cpu.ip);
    if ((cpu.flags ^ b->cpu.flags) & flag_mask) REPORT("flags %04X, original %04X\n", cpu.flags & flag_mask, b->cpu.flags & flag_mask);
    uint32_t stk = LIN(b->cpu.s[SS], b->cpu.r[SP]);            /* below the stack pointer is dead */
    for (uint32_t a = 0; a < 0x100000; a++)
        if (M.mem[a] != b->mem[a] && !(a < stk && a + 0x1000 >= stk)) { REPORT("mem %05X %02X, original %02X\n", a, M.mem[a], b->mem[a]); }
    for (int p = 0; p < 4; p++)
        for (int a = 0; a < 0x10000; a++)
            if (M.plane[p][a] != b->plane[p][a]) REPORT("plane %d %04X %02X, original %02X\n", p, a, M.plane[p][a], b->plane[p][a]);
    if (memcmp(M.latch, b->latch, 4)) REPORT("EGA latches\n");
    if (memcmp(M.seq, b->seq, sizeof M.seq) || memcmp(M.gc, b->gc, sizeof M.gc) || memcmp(M.crtc, b->crtc, sizeof M.crtc) ||
        memcmp(M.attr, b->attr, sizeof M.attr) || M.seq_idx != b->seq_idx || M.gc_idx != b->gc_idx || M.crtc_idx != b->crtc_idx ||
        M.attr_idx != b->attr_idx || M.attr_ff != b->attr_ff) REPORT("EGA registers\n");
    if (memcmp(M.pit_div, b->pit_div, sizeof M.pit_div) || M.port61 != b->port61) REPORT("timer or speaker\n");
    if (M.pic_mask != b->pic_mask || M.pic_isr != b->pic_isr || M.pic_irr != b->pic_irr) REPORT("PIC\n");
    if (M.kq_n != b->kq_n || M.port60 != b->port60 || M.bk_n != b->bk_n) REPORT("keyboard\n");
    if (M.vmode != b->vmode) REPORT("video mode\n");
    if (M.nblocks != b->nblocks || memcmp(M.blocks, b->blocks, sizeof M.blocks)) REPORT("DOS memory\n");
    eng_files_tell(fpos);
    for (int i = 0; i < ENG_FILES; i++) if (fpos[i] >= 0 && fpos[i] != b->fpos[i]) REPORT("file %d position\n", i);
    if (M.exited != b->exited) REPORT("exit\n");
#undef REPORT
    return n;
}
