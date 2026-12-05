/* disk_errors.c - Mega Man 3: reading a level file, "insert the disk" prompts, the DOS
   critical-error handler and the fatal-error screen (AFBF-B13A). Only the file reading is
   reached by the tests (no disk errors).
   The prompts wait for a key the keyboard interrupt delivers; in the test rig nothing
   interrupts C code, so these waits would not end there. */
#include "level_objects.h"

/* the keyboard interrupt sets last_scancode behind our back */
static uint8_t scancode_now(void) { return *(volatile uint8_t *)&last_scancode; }

/* wait for R (retry, 1) or A (abort, 0) to be let go */
static int wait_retry_or_abort(void)
{
    last_scancode = 0;
    for (;;) {
        uint8_t k = scancode_now();
        if (k == 0x9E) return 0;
        if (k == 0x93) return 1;
        spend(10);
    }
}

// @lift AFBF near
/* not reached by the tests */
/* show the disk prompt (which disk from disk_prompt_on) and beep; keeps all but ax and flags */
void disk_prompt_show(void)
{
    uint16_t sds = ds, ses = es, ssi = si, sdi = di, sbx = bx, scx = cx, sdx = dx;
    ds = game_dseg;
    cx = 0xA0;
    dx = 0x30;
    di = disk_prompt_on == 1 ? 0x2245 : 0x2257;
    call_asm(drv_message);
    ax = 0x0B;
    call_asm(PLAY_SOUND);
    dx = sdx; cx = scx; bx = sbx; di = sdi; si = ssi; es = ses; ds = sds;
}

// @lift AFED iret
/* not reached by the tests */
/* DOS critical-error handler (int 24h): for a disk error while the prompt is allowed, ask
   for the disk and retry (al = 1) or fail (al = 3) as the player says; else fail */
void disk_error_handler(void)
{
    uint16_t sax = ax;
    int retry = 0;
    if (!(ah & 0x80) && disk_prompt_on) {
        disk_prompt_show();
        retry = wait_retry_or_abort();
    }
    ax = sax;
    al = retry ? 1 : 3;
}

// @lift B020 near
/* install disk_error_handler as int 24h */
void disk_error_install(void)
{
    uint16_t sds = ds;
    ds = game_dseg;
    dx = 0xAFED;
    ax = 0x2524;
    dos_int(0x21);
    ds = sds;
}

// @lift B030 near
/* not reached by the tests */
/* print the text at si (ends with 0) through the BIOS; si ends on the 0, bx = 3 */
void text_print_cs(void)
{
    uint16_t sax = ax;
    ah = 0x0E;
    bx = 3;
    while ((al = V8(si)) != 0) {
        dos_int(0x10);
        si++;
    }
    flags_logic(0);
    ax = sax;
}

/* print the text at off */
static void print(uint16_t off)
{
    si = off;
    text_print_cs();
}

// @lift B044 near
/* not reached by the tests */
/* the fatal-error screen, jumped to (never called): back to text mode, say what went wrong
   (file_error: 0, 1, or 2-5 for the file file_name), wait for a key and leave for DOS */
void fatal_file_error(void)
{
    ah = 0;
    al = 3;
    dos_int(0x10);
    al = file_error;
    if (al == 0) {
        print(0x5E2F);
    } else if (al == 1) {
        print(0x5E4D);
        print(0x5E6D);
    } else {
        print(0x5E8D);
        print(file_name);
        print(0x5F02);
        print(al == 2 ? 0x5E9D :                /* not found */
              al == 3 ? 0x5EAE :                /* can't read */
              al == 4 ? 0x5EC0 : 0x5ECF);       /* too short / too big */
    }
    print(0x5F02);
    print(0x5EE6);                              /* press a key */
    last_scancode = 0;
    while (scancode_now() == 0) spend(10);
    sp = V16(0x5F05);
    flags_cmp(al, al == 0 ? 0 : 1);
    jmp_far(game_dseg, al == 0 ? 0xD88F : al == 1 ? 0xD885 : 0xD881);
}

// @lift B0CB near
/* open the level file file_name (asking for the disk while it is not there), read all of it
   (up to C000h bytes) into file_buf_seg and close it. Called through call_asm (FILE_READ). */
void level_file_read(void)
{
    for (;;) {
        dx = file_name;
        ax = 0x3D00;
        dos_int(0x21);
        if (!get_cf()) break;
        if (ax < 2 || ax > 3) goto not_found;
        disk_prompt_show();
        if (!wait_retry_or_abort()) goto not_found;
    }
    file_handle = ax;
    bx = ax;
    cx = 0xC000;
    uint16_t sds = ds;
    ds = file_buf_seg;
    dx = 0;
    file_pos = 0;
    ax = 0x3F00;
    dos_int(0x21);
    if (get_cf()) {
        file_error = 3;
        jmp_far(game_dseg, FILE_FATAL);
        return;
    }
    file_left = ax;
    ds = sds;
    bx = file_handle;
    ax = 0x3E00;
    dos_int(0x21);
    return;
not_found:
    file_error = 2;
    jmp_far(game_dseg, FILE_FATAL);
}
