/* display.h - the video cards the games draw on (engine/display/display.c): device models of the
 * EGA (mode 0Dh: four planes, latches, sequencer, graphics controller, CRTC, attribute
 * controller), CGA (modes 4 and 5, interleaved banks at B800), the Tandy's mode 9 and the text
 * mode, with the video BIOS (int 10h). This is the Original picture, exact by construction; the
 * Enhanced one is rebuilt from the scene (engine/scene.h). */
#ifndef ENG_DISPLAY_H
#define ENG_DISPLAY_H
#include <stdint.h>

void eng_display_init(void);            /* power on: text mode 3 */
void eng_display_bios(void);            /* int 10h, with the registers as the caller set them */
/* video memory, A0000-BFFFF: the EGA's planes through its latches and logic in mode 0Dh */
uint8_t eng_display_read(uint32_t a);
void eng_display_write(uint32_t a, uint8_t v);
/* the cards' registers: 3C0h-3CFh, 3D4h/3D5h, and the status port 3DAh (with the clock's retrace) */
uint8_t eng_display_in(uint16_t port);
void eng_display_out(uint16_t port, uint8_t v);

int eng_display_mode(void);             /* the BIOS video mode */
void eng_display_render(uint8_t *rgb);  /* the graphics screen as 320x200 RGB */
void eng_display_text(char *out);       /* the text screen as lines ([ ] around inverse video) */
void eng_display_attrs(void);           /* the text screen's attributes, printed (rig -ta) */
void eng_display_debug(void);           /* the card's registers, to stderr (the rig's last line) */
#endif
