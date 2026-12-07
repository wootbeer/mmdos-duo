/* machine.h - the state of the machine the games run on, inside the engine: everything a snapshot
 * holds (engine/image.c), in one struct so a snapshot is one copy. Each part is kept by its module:
 * the memory and DOS's blocks by engine/image.c, the timer, interrupt controller and keyboard
 * queue by engine/clock.c, the video card by engine/display, BIOS and DOS by engine/dos.c. Not a
 * public header: the platform and the games use the modules' own. */
#ifndef ENG_MACHINE_H
#define ENG_MACHINE_H
#include <stdint.h>
#include "cpu.h"

typedef struct { uint16_t seg, size; int used; } EngBlock;    /* a DOS memory block */

typedef struct EngMachine {
    uint8_t mem[0x110000];          /* the 1 MB address space (+64K so nothing wraps) */
    int exited;                     /* the program went back to DOS: 1 + its exit code */
    /* the clock: interrupt controller, timer, speaker gate, keyboard port */
    uint8_t pic_mask, pic_isr, pic_irr;
    uint16_t pit_div[3], pit_latch[3];
    int pit_lohi[3], pit_mode[3], pit_wstate[3], pit_rstate[3];
    double pit0_next;
    uint8_t port61;
    uint8_t kq[64]; int kq_n;       /* keys waiting to be delivered */
    uint8_t port60;
    /* the BIOS's keyboard buffer */
    uint16_t bios_keys[32]; int bk_n;
    int shift_state;
    /* the video card */
    uint8_t plane[4][0x10000];
    uint8_t latch[4];
    uint8_t seq_idx, seq[8], gc_idx, gc[16], crtc_idx, crtc[32], attr_idx, attr[32];
    int attr_ff;
    int vmode;
    uint64_t frame_no;              /* display frames so far */
    /* the joystick */
    uint8_t joy_buttons;
    uint64_t joy_fired;
    int joy_x, joy_y;
    /* DOS */
    EngBlock blocks[64]; int nblocks;
    int cursor_x, cursor_y;
    uint16_t psp_seg;
    double next_frame_us;
    Cpu cpu;                        /* the registers, when a snapshot is taken */
    uint64_t icount;                /* the clock's time, when a snapshot is taken */
    long fpos[32];                  /* the open files' positions, when a snapshot is taken */
} EngMachine;

extern EngMachine eng_m;
#endif
