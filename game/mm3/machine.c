/* machine.c - Mega Man 3: the program's entry and its ways out to DOS (D5B3, D881-D8A0): the
 * machine's interface (GAME_MACHINE), register code in both builds.
 *
 * The machine enters mm3_main at the program's start (an entry: the client's table has it); it
 * sets ds and keeps the stack for the fatal-error exit, then runs the program (main_loop.c,
 * plain). The ways out free the driver's memory, give the timer and the keyboard back, set text
 * mode and end with int 21h function 4Ch, after which the host unwinds (longjmp); the main loop
 * calls them directly, the fatal-error screen jumps to them (the client: mm3_exit_at). */
#define GAME_MACHINE
#include "main_loop.h"

// @lift D5B3 near nocheck entry
/* the program (main_loop.c: mm3_run). A run taken up again from a safe point (game/resume.h)
   has its registers already */
void mm3_main(void)
{
    if (!game_resume.point) {
        ax = cpu.s[CS];
        ds = ax;
        saved_sp = sp;
    }
    mm3_run();
}

// @lift D881 near nocheck machine
/* leave the game: the video driver's memory back to DOS, then as exit_restore. Also the
   fatal-error screen's way out (jumped to) */
void game_quit(void)
{
#if GAME_LIFT
    call_asm(drv_entry(DRV_FREE_MEMORY));
#else
    if (!mm3_video_free()) mm3_fatal();     /* (EGA, CGA: DOS refused) */
#endif
    exit_restore();
}

// @lift D885 near nocheck machine
/* the timer (if the game took it) and the keyboard back, text mode, and exit to DOS */
void exit_restore(void)
{
    if (sound_on) VIA(call_asm(TIMER_RESTORE), timer_restore, timer_restore());
    exit_to_dos();
}

// @lift D88F near nocheck machine
/* the keyboard back, text mode, and exit to DOS (return code 0). Does not come back */
void exit_to_dos(void)
{
    VIA(call_asm(KB_RESTORE), kb_restore, kb_restore());
    ax = 0x0003;                            /* 80x25 text */
    dos_int(0x10);
    ax = 0x4C00;
    dos_int(0x21);
}

#if !GAME_LIFT
/* the way out the fatal-error screen jumps to (EXIT_*), as plain C: charged as the routine there */
void mm3_exit_at(uint16_t to)
{
    if (to == EXIT_DOS) CHARGED(exit_to_dos, exit_to_dos());
    else if (to == EXIT_RESTORE) CHARGED(exit_restore, exit_restore());
    else CHARGED(game_quit, game_quit());
}
#endif
