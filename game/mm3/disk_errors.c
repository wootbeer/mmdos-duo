/* disk_errors.c - Mega Man 3: reading a level file, "insert the disk" prompts, the DOS
   critical-error handler and the fatal-error screen (AFBF-B13A). The disk prompt and the
   fatal path are reached by tests/mm3_loop_fatal.txt.

   Plain C where the work allows (docs/CONVERTING.md): the prompt, printing and the file reader
   are plain functions. The DOS and BIOS calls stay register code (dos_int) in small helpers;
   the critical-error handler (reached through the int 24h vector) and the fatal-error screen
   (jumped to, it resets the stack and leaves for DOS) stay exact register routines. So this is
   a file of the machine's interface (GAME_MACHINE): registers in both builds.
   The prompts wait for a key the keyboard interrupt delivers; spend() lets the rig deliver
   due interrupts while C code waits. */
#define GAME_MACHINE
#include "level_files.h"
#include "main_loop.h"

/* the keyboard interrupt sets last_scancode behind our back */
static uint8_t scancode_now(void) { return *(volatile uint8_t *)&last_scancode; }

#define DISK_KEY_RETRY      0x93                /* R let go */
#define DISK_KEY_ABORT      0x9E                /* A let go */

/* wait for R (retry, 1) or A (abort, 0) to be let go */
static int wait_retry_or_abort(void)
{
    last_scancode = 0;
    for (;;) {
        uint8_t k = scancode_now();
        if (k == DISK_KEY_ABORT) return 0;
        if (k == DISK_KEY_RETRY) return 1;
        spend(10);
    }
}

/* ---- the disk prompt ---- */

#define DISK_MSG_COL        0xA0
#define DISK_MSG_ROW        0x30
#define DISK_MSG_1          0x2245              /* insert disk 1 */
#define DISK_MSG_2          0x2257              /* insert disk 2 */
#define SOUND_DISK          0x0B

/* the driver's message routine for the text at text, keeping the registers the prompt keeps
   (all but ax and the flags) */
static void disk_message(uint16_t text)
{
    uint16_t sds = ds, ses = es, ssi = si, sdi = di, sbx = bx, scx = cx, sdx = dx;
    ds = game_dseg;
    cx = DISK_MSG_COL;
    dx = DISK_MSG_ROW;
    di = text;
#if GAME_LIFT
    call_asm(drv_entry(DRV_DRAW_SPRITE_SHOWN));
#else
    DRV_ARG(DRV_DRAW_SPRITE_SHOWN, text, draw_sprite_shown(text, DISK_MSG_COL, DISK_MSG_ROW));
#endif
    dx = sdx; cx = scx; bx = sbx; di = sdi; si = ssi; es = ses; ds = sds;
}

/* show the disk prompt (which disk from disk_prompt_on) and beep */
void disk_prompt(void)
{
    disk_message(disk_prompt_on == 1 ? DISK_MSG_1 : DISK_MSG_2);
    CHARGED(sound_play, sound_start(SOUND_DISK));
}

#if GAME_LIFT
// @lift AFBF near plain=disk_prompt
/* keeps all but ax and flags (sound_play's) */
void disk_prompt_show(void)
{
    disk_prompt();
    sound_regs(SOUND_DISK);
    set_cf(0); set_zf(!sound_on);
}
#endif /* GAME_LIFT */

#define DOS_FAIL            3                   /* int 24h answers */
#define DOS_RETRY           1

// @lift AFED iret entry
/* not reached by the tests */
/* DOS critical-error handler (int 24h): for a disk error while the prompt is allowed, ask
   for the disk and retry or fail as the player says; else fail */
void disk_error_handler(void)
{
    uint16_t sax = ax;
    int retry = 0;
    if (!(ah & 0x80) && disk_prompt_on) {
        disk_prompt();
        retry = wait_retry_or_abort();
    }
    ax = sax;
    al = retry ? DOS_RETRY : DOS_FAIL;
}

#define DISK_ERROR_HANDLER  0xAFED

// @lift B020 near machine
/* install disk_error_handler as int 24h */
void disk_error_install(void)
{
    uint16_t sds = ds;
    ds = game_dseg;
    dx = DISK_ERROR_HANDLER;
    ax = 0x2524;                                /* DOS: set the vector of int 24h */
    dos_int(0x21);
    ds = sds;
}

/* ---- text through the BIOS ---- */

/* print the text at text (ends with 0), each character through the BIOS (teletype, page 0,
   colour 3); returns where its 0 is */
uint16_t bios_print(uint16_t text)
{
    for (uint8_t c; (c = V8(text)) != 0; text++) sh_bios_putc(c, 3);
    return text;
}

#if GAME_LIFT
// @lift B030 near plain=bios_print
/* not reached by the tests (the fatal-error screen calls bios_print) */
/* print the text at si: si ends on the 0, bx = 3, ax kept */
void text_print_cs(void)
{
    uint16_t sax = ax;
    si = bios_print(si);
    bx = 3;
    ax = sax;
    flags_logic(0);
}
#endif /* GAME_LIFT */

/* ---- the fatal-error screen ---- */

#define fatal_sp            V16(0x5F05)         /* the stack at the start */
#define FATAL_MSG_QUIT      0x5E2F
#define FATAL_MSG_MEMORY    0x5E4D
#define FATAL_MSG_MEMORY2   0x5E6D
#define FATAL_MSG_FILE      0x5E8D              /* then the file's name */
#define FATAL_MSG_NOT_FOUND 0x5E9D
#define FATAL_MSG_READ      0x5EAE
#define FATAL_MSG_SHORT     0x5EC0
#define FATAL_MSG_FULL      0x5ECF
#define FATAL_NEWLINE       0x5F02
#define FATAL_MSG_KEY       0x5EE6              /* press a key */

/* print the text at off as text_print_cs does (ax kept, si on the 0, bx = 3) */
static void fatal_print(uint16_t off)
{
    uint16_t sax = ax;
    si = bios_print(off);
    bx = 3;
    ax = sax;
}

/* the fatal-error screen's work: back to text mode, say what went wrong (file_error:
   FILE_ERR_*, the file file_name), wait for a key, the stack back to the start. Returns where
   the game leaves from (EXIT_*), with the flags of the original's test */
static uint16_t fatal_screen(void)
{
    sh_bios_mode(3);                            /* text mode */
    al = file_error;
    if (al == FILE_ERR_QUIT) {
        fatal_print(FATAL_MSG_QUIT);
    } else if (al == FILE_ERR_MEMORY) {
        fatal_print(FATAL_MSG_MEMORY);
        fatal_print(FATAL_MSG_MEMORY2);
    } else {
        fatal_print(FATAL_MSG_FILE);
        fatal_print(file_name);
        fatal_print(FATAL_NEWLINE);
        fatal_print(al == FILE_ERR_NOT_FOUND ? FATAL_MSG_NOT_FOUND :
                    al == FILE_ERR_READ ? FATAL_MSG_READ :
                    al == FILE_ERR_SHORT ? FATAL_MSG_SHORT : FATAL_MSG_FULL);
    }
    fatal_print(FATAL_NEWLINE);
    fatal_print(FATAL_MSG_KEY);
    last_scancode = 0;
    while (scancode_now() == 0) spend(10);
    sp = fatal_sp;
    flags_cmp(al, al == FILE_ERR_QUIT ? FILE_ERR_QUIT : FILE_ERR_MEMORY);
    return al == FILE_ERR_QUIT ? EXIT_DOS : al == FILE_ERR_MEMORY ? EXIT_RESTORE : EXIT_RELEASE;
}

#if GAME_LIFT
// @lift B044 near plain=fatal_screen
/* the fatal-error screen, jumped to (never called): see fatal_screen; then it jumps to the way
   out. The client goes there by mm3_fatal */
void fatal_file_error(void)
{
    jmp_far(game_dseg, fatal_screen());
}
#endif /* GAME_LIFT */

#if !GAME_LIFT
/* the jump to the fatal-error screen (EXIT_WITH_ERROR, FILE_FATAL), as plain C: the screen,
   charged as fatal_file_error, then the way out it chose (machine.c). Does not come back */
void mm3_fatal(void)
{
    uint16_t to;
    CHARGED(fatal_file_error, to = fatal_screen());
    mm3_exit_at(to);
}
#endif

/* stop with file_error = why at the fatal-error screen. It never comes back: it leaves for DOS */
void level_file_fatal(uint8_t why)
{
    file_error = why;
#if GAME_LIFT
    call_asm(FILE_FATAL);
#else
    mm3_fatal();
#endif
}

/* ---- reading a level file ---- */

#define DOS_ERR_NOT_FOUND   2
#define DOS_ERR_NO_PATH     3

/* open file name for reading (DOS): 1 if it opened (ax = the handle), else ax = the error */
static int dos_open(uint16_t name)
{
    dx = name;
    ax = 0x3D00;
    dos_int(0x21);
    return !get_cf();
}

/* read up to n bytes of the file to seg:0 (DOS): 1 if it read (ax = the bytes read). ds is
   left at seg, as the original leaves it */
static int dos_read(uint16_t handle, uint16_t seg, uint16_t n)
{
    bx = handle;
    cx = n;
    ds = seg;
    dx = 0;
    ax = 0x3F00;
    dos_int(0x21);
    return !get_cf();
}

static void dos_close(uint16_t handle)
{
    bx = handle;
    ax = 0x3E00;
    dos_int(0x21);
}

/* open the level file file_name (asking for the disk while it is not there), read all of it
   (up to FILE_MAX bytes) into file_buf_seg and close it. If it can't, the fatal-error screen */
void level_file_load(void)
{
    while (!dos_open(file_name)) {
        if (ax < DOS_ERR_NOT_FOUND || ax > DOS_ERR_NO_PATH) { level_file_fatal(FILE_ERR_NOT_FOUND); return; }
        disk_prompt();
        if (!wait_retry_or_abort()) { level_file_fatal(FILE_ERR_NOT_FOUND); return; }
    }
    file_handle = ax;
    uint16_t sds = ds;
    file_pos = 0;
    if (!dos_read(file_handle, file_buf_seg, FILE_MAX)) { level_file_fatal(FILE_ERR_READ); return; }
    file_left = ax;
    ds = sds;
    dos_close(file_handle);
}

#if GAME_LIFT
// @lift B0CB near plain=level_file_load
/* the registers as the DOS calls leave them */
void level_file_read(void)
{
    level_file_load();
}
#endif /* GAME_LIFT */
