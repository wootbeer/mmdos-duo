/* exepack.c - LINK /EXEPACK unpacking in C, so no original instruction has to run at load.
 *
 * eng_image_load leaves the machine as DOS does: CS:IP at the EXEPACK stub that LINK put after the packed
 * image (decomp/mm1/EXEPACK.ASM, decomp/mm3/EXEPACK.ASM). eng_image_unpack does what that stub does, step
 * for step on the machine's memory and registers: copy the stub (and its relocation table) above
 * where the unpacked image ends, unpack downwards in place, add the load segment at each relocation,
 * set up DS, ES, SS:SP and the other registers as the stub leaves them, and go to the program's
 * entry point. Its time is the stub's: the instructions the stub would run are counted and charged,
 * so the game's screens come at the same frames. Both kinds of stub are handled: the older LINK's
 * (16 byte header, MM3.EXE) and the newer one's (18 byte header with a skip length, MM.EXE, whose
 * segment arithmetic wraps at 1 MB). `rig -c` uses it too, and RIG_UNPACK_CHECK=1 makes the rig
 * compare it with the stub run on the interpreter.
 */
#include "cpu.h"
#include "clock.h"
#include "image.h"
#include <stdio.h>

static uint8_t B(uint16_t s, uint16_t o) { return rb(LIN(s, o)); }
static uint16_t W(uint16_t s, uint16_t o) { return rw(LIN(s, o)); }
static void SB(uint16_t s, uint16_t o, uint8_t v) { wb(LIN(s, o), v); }
static void SW(uint16_t s, uint16_t o, uint16_t v) { ww(LIN(s, o), v); }

static int parity(uint8_t v) { v ^= v >> 4; v ^= v >> 2; v ^= v >> 1; return !(v & 1); }

int eng_image_unpack(void)
{
    uint16_t cs0 = cpu.s[CS], hl = cpu.ip;
    if ((hl != 16 && hl != 18) || W(cs0, hl - 2) != ('R' | 'B' << 8)) return 0;    /* not packed */
    int newer = hl == 18;
    uint64_t n = 0;                                   /* the stub's instructions */
    uint16_t ax = cpu.r[AX], bx, cx, dx = 0, si, di, ds, es = cpu.s[ES], bp = cpu.r[BP];

    /* move the stub up, above the end of the unpacked image */
    if (!newer) bp = ax;
    ax = es + 0x10;
    ds = cs0;
    SW(ds, 4, ax);                                    /* where the image starts */
    ax += W(ds, 0xC);                                 /* + its length in paragraphs */
    es = ax;
    cx = W(ds, 6);                                    /* the stub's size */
    di = si = cx - 1;
    for (; cx; cx--, si--, di--) SB(es, di, B(ds, si));     /* std; rep movsb */
    n += (newer ? 13 : 14) + W(ds, 6);
    if (newer) { dx = W(ds, 0xE); n++; }              /* the skip length */
    cpu.r[SP] -= 2; SW(cpu.s[SS], cpu.r[SP], ax);     /* push ax; push 34h/38h; retf */
    cpu.r[SP] -= 2; SW(cpu.s[SS], cpu.r[SP], newer ? 0x38 : 0x34);
    cpu.r[SP] += 4;
    n += 4;
    uint16_t stub = es;                               /* CS from here on */

    /* the packed data ends below the stub's old place: skip the 0FFh padding */
    bx = es;
    ax = ds - (newer ? dx : 1);
    ds = es = ax;
    di = 0xF; cx = 0x10;
    n += 9;
    for (;;) {                                        /* repe scasb, backwards */
        if (!cx) break;
        uint8_t m = B(es, di);
        di--; cx--; n++;
        if (m != 0xFF) break;
    }
    di++; si = di;
    ax = bx - (newer ? dx : 1);
    es = ax;
    di = 0xF;
    n += 6;

    /* the commands, from the end backwards: fill (B0) or copy (B2) cx bytes, B1/B3 the last */
    for (;;) {
        /* bring ds:si and es:di down as far as the offsets allow */
        ax = (uint16_t)~si >> 4;
        n += 4;
        if (newer) {
            n++;
            if (ax) { ds -= ax; si |= 0xFFF0; n += 4; }
        } else {
            uint16_t d = ds - ax; n += 3;
            if (ds < ax) { ax = ds; d = 0; n += 2; }
            si += ax << 4; ds = d; n += 3;
        }
        ax = (uint16_t)~di >> 4;
        n += 3;
        if (newer) {
            n++;
            if (ax) { es -= ax; di |= 0xFFF0; n += 4; }
        } else {
            uint16_t d = es - ax; n += 3;
            if (es < ax) { ax = es; d = 0; n += 2; }
            di += ax << 4; es = d; n += 3;
        }
        uint8_t cmd = B(ds, si); si--;                /* lodsb; dec si; lodsw; inc si */
        si--;
        cx = W(ds, si); si -= 2;
        si++;
        n += 10;
        if ((cmd & 0xFE) == 0xB0) {
            uint8_t v = B(ds, si); si--;
            n += 3 + cx;
            for (; cx; cx--, di--) SB(es, di, v);
        } else if ((cmd & 0xFE) == 0xB2) {
            n += 3 + cx;
            for (; cx; cx--, si--, di--) SB(es, di, B(ds, si));
        } else {
            fprintf(stderr, "Packed file is corrupt\n");
            return -1;
        }
        n += 3;
        if (cmd & 1) break;
    }

    /* relocations: 16 frames of 64K, a count and that many offsets each */
    si = newer ? 0x12D : 0x132;
    ds = stub;
    bx = W(ds, 4);
    dx = 0;
    n += 6;
    for (;;) {
        cx = W(ds, si); si += 2;
        n += 3;
        if (cx) {
            es = dx + bx;
            n += 3;
            for (; cx; cx--) {
                di = W(ds, si); si += 2;
                n += 4;
                if (di == 0xFFFF) {                   /* a word across the frame's end */
                    es++; di -= 0x10;
                    SW(es, di, W(es, di) + bx);
                    es--;
                    n += 8;
                } else { SW(es, di, W(es, di) + bx); n++; }
                n++;                                  /* loop */
            }
        }
        n += 2;
        if (dx == 0xF000) break;
        dx += 0x1000;
        n += 2;
    }

    /* to the program */
    ax = bx;
    di = W(ds, 8);
    si = W(ds, 0xA) + ax;
    SW(ds, 2, W(ds, 2) + ax);
    uint16_t r = ax - 0x10;
    cpu.flags = (cpu.flags & ~(F_CF | F_PF | F_AF | F_ZF | F_SF | F_OF | F_DF)) | F_IF |
                (ax < 0x10 ? F_CF : 0) | (parity((uint8_t)r) ? F_PF : 0) | ((ax ^ 0x10 ^ r) & 0x10 ? F_AF : 0) |
                (!r ? F_ZF : 0) | (r & 0x8000 ? F_SF : 0) | ((ax ^ 0x10) & (ax ^ r) & 0x8000 ? F_OF : 0);
    ax = r;
    ds = es = ax;
    bx = 0;
    cpu.s[SS] = si; cpu.r[SP] = di;
    n += 13;                                          /* 14, but mov ss takes the next one with it, as on the rig's 8086 */
    if (!newer) { ax = bp; n++; }
    cpu.ip = W(stub, 0); cpu.s[CS] = W(stub, 2);
    cpu.r[AX] = ax; cpu.r[BX] = bx; cpu.r[CX] = cx; cpu.r[DX] = dx;
    cpu.r[SI] = si; cpu.r[DI] = di; cpu.r[BP] = bp;
    cpu.s[DS] = ds; cpu.s[ES] = es;
    eng_icount += n;
    return 1;
}
