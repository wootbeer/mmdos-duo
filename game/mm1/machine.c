/* machine.c - Mega Man (MM1): the program's entry (5254) and exit to DOS. Register code in both
 * builds (GAME_MACHINE). The host unwinds with longjmp after the final int 21h/4Ch. */
#define GAME_MACHINE
#include "menus.h"
#include "input_timer.h"

// @lift 5254 near nocheck entry
/* the program: the game's keyboard handler, the setup screen, the video driver, the joystick
   and the timer, the game, then all of it undone and back to DOS (exit code 0). A letter at
   the top left of the text screen says why it stopped, if not by the player: A no video
   driver, M the driver's memory, or a load error (O, R, V) with two characters after it */
void mm1_main(void)
{
    if (!game_resume.point) {                       /* a resumed run already has its registers */
        VIA(call_asm(A_KEYBOARD_INSTALL), keyboard_install, mm1_keyboard_install());
        ax = SEG_DATA0; ds = ax;
    }
    mm1_run();
    sh_bios_mode(3);                                /* 80x25 text */
    if (exit_code != EXIT_PLAYER) {
        SET8(0xB800, 0, exit_code);
        SET8(0xB800, 2, (uint8_t)(load_detail >> 8));
        SET8(0xB800, 4, (uint8_t)load_detail);
    }
    VIA(call_asm(A_KEYBOARD_RESTORE), keyboard_restore, mm1_keyboard_restore());
    ax = 0x4C00;
    dos_int(0x21);                                  /* does not return */
}
