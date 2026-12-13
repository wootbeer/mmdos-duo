/* android_touch.h - the on-screen touch controls on Android (android_touch.c) */
#ifndef ANDROID_TOUCH_H
#define ANDROID_TOUCH_H

/* the controls they hold, in the order of main.c's PAD_* */
enum { ATOUCH_UP, ATOUCH_DOWN, ATOUCH_LEFT, ATOUCH_RIGHT, ATOUCH_JUMP, ATOUCH_FIRE, ATOUCH_START, ATOUCH_BACK, ATOUCH_WEAPON };

/* the Touch controls setting */
enum { ATOUCH_AUTO, ATOUCH_ALWAYS, ATOUCH_OFF };

/* each frame: whether the controls are active, and their settings (mode ATOUCH_*, size step 0 to 8,
   opacity 30 to 100) */
void atouch_frame(int active, int mode, int size_step, int opacity);
/* out[i] = 1 for each ATOUCH_* held, i < n */
void atouch_held(int *out, int n);

#endif
