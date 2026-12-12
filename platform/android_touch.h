/* android_touch.h - the on-screen touch controls on Android (android_touch.c) */
#ifndef ANDROID_TOUCH_H
#define ANDROID_TOUCH_H

/* the controls they hold: the same order as main.c's PAD_* */
enum { ATOUCH_UP, ATOUCH_DOWN, ATOUCH_LEFT, ATOUCH_RIGHT, ATOUCH_JUMP, ATOUCH_FIRE, ATOUCH_START, ATOUCH_BACK, ATOUCH_WEAPON };

/* the Touch controls setting */
enum { ATOUCH_AUTO, ATOUCH_ALWAYS, ATOUCH_OFF, ATOUCH_MODES };

/* each frame: whether the controls are for now (a game runs, the settings are closed), and their
   settings (mode ATOUCH_*, size step 0 to 8, opacity 30 to 100) */
void atouch_frame(int active, int mode, int size_step, int opacity);
/* the controls held: out[i] 1 for each ATOUCH_* held, for n of them */
void atouch_held(int *out, int n);

#endif
