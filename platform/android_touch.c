/* android_touch.c - the on-screen touch controls on Android: their layout and the game's buttons, on
 * descore's touch module (android/app/jni/descore). TouchControlsView.java, a view over SDL's surface,
 * forwards touches here and draws the shapes descore reports (on the UI thread); main.c reads the
 * buttons held (atouch_held) and says each frame whether the controls are for now and what their
 * settings are (atouch_frame). The two threads meet in atomics only.
 *
 * Left: a d-pad (8 ways). Right: JUMP and FIRE, WEAPON above FIRE. Top right, one under another:
 * MENU (the settings: Java sends F12), ENTER and ESC. The top left is left free for the energy bars.
 * Touch controls (the Controls page): Auto hides them while a gamepad is in use (the Retroid
 * Pocket's own included) and a touch brings them back; Always keeps them; Off. Size: descore's 9
 * steps; opacity: 30 to 100%. */
#ifdef __ANDROID__
#include <jni.h>
#include <math.h>
#include <SDL.h>
#include "android_touch.h"
#include "../android/app/jni/descore/descore_touch.h"

enum { B_JUMP, B_FIRE, B_WEAPON, B_ESC, B_ENTER, B_MENU, B_COUNT };
/* the control each button holds (main.c's PAD_*, see android_touch.h) */
static const unsigned char b_pad[B_COUNT] = { ATOUCH_JUMP, ATOUCH_FIRE, ATOUCH_WEAPON, ATOUCH_BACK, ATOUCH_START, 0 };
static const char *const b_label[B_COUNT] = { "JUMP", "FIRE", "WEAPON", "ESC", "ENTER", "MENU" };

static SDL_atomic_t held;               /* bits: 1 << ATOUCH_* */
static SDL_atomic_t active;             /* in a game, the settings closed */
static SDL_atomic_t mode = { ATOUCH_AUTO }, size_step = { DESCORE_TOUCH_SCALE_DEFAULT_STEP }, opacity = { 30 };
static SDL_atomic_t changed;            /* a setting changed: Java lays them out again */

/* UI thread only */
static int initialized, menu_tapped, gamepad_in_use;
static int pad_dirs;                    /* the d-pad's bits, kept apart from the buttons' */
static int button_bits;

static void publish(void) { SDL_AtomicSet(&held, pad_dirs | button_bits); }

static void on_key(unsigned char key, int down)
{
    if (down) button_bits |= 1 << key;
    else button_bits &= ~(1 << key);
    publish();
}

static void on_tap(int button)
{
    if (button == B_MENU) menu_tapped = 1;
}

static void on_stick(int index, float x, float y)
{
    (void)index;
    unsigned d = descore_touch_dpad_dirs(x, y);
    pad_dirs = (d & DESCORE_DPAD_UP ? 1 << ATOUCH_UP : 0) | (d & DESCORE_DPAD_DOWN ? 1 << ATOUCH_DOWN : 0)
             | (d & DESCORE_DPAD_LEFT ? 1 << ATOUCH_LEFT : 0) | (d & DESCORE_DPAD_RIGHT ? 1 << ATOUCH_RIGHT : 0);
    publish();
}

static void button(int b, float x, float y, float w, float h)
{
    if (b == B_MENU) descore_touch_set_button(b, x, y, w, h, NULL, 0, false);
    else descore_touch_set_button(b, x, y, w, h, &b_pad[b], 1, false);
}

static void layout(int width, int height)
{
    float w = (float)width, h = (float)height;
    float scale = descore_touch_scale_value(descore_touch_scale_step());
    float c = fminf(fmaxf(h * 0.15f * scale, descore_touch_min_cell_px()), h * 0.24f);
    float m = h * 0.04f, gap = c * 0.15f;
    descore_touch_set_screen_size(width, height);

    float r = c * 1.35f;
    descore_touch_set_stick(0, m + r * 1.1f, h - m - r * 1.1f, r, on_stick);
    descore_touch_set_stick_style(0, DESCORE_TOUCH_STICK_DPAD);

    /* JUMP right and a little higher (where the thumb arcs), FIRE to its left, WEAPON above FIRE */
    float jx = w - m - c, jy = h - m - c * 1.35f;
    float fx = jx - gap - c, fy = h - m - c;
    button(B_JUMP, jx, jy, c, c);
    button(B_FIRE, fx, fy, c, c);
    button(B_WEAPON, fx, fy - gap - c * 0.6f, c, c * 0.6f);

    /* MENU, ENTER and ESC down the top right: on a 16:9 screen beside the 4:3 picture */
    float tw = c * 1.25f, th = c * 0.55f;
    button(B_MENU, w - m - tw, m, tw, th);
    button(B_ENTER, w - m - tw, m + th + gap, tw, th);
    button(B_ESC, w - m - tw, m + 2 * (th + gap), tw, th);
}

/* the gamepad hides them only in Auto */
static void apply_gamepad(void)
{
    if (initialized) descore_touch_set_gamepad_connected(gamepad_in_use && SDL_AtomicGet(&mode) == ATOUCH_AUTO);
}

/* ---------------- main.c's side (the SDL thread) ---------------- */
void atouch_frame(int now_active, int m, int step, int alpha)
{
    SDL_AtomicSet(&active, now_active);
    if (SDL_AtomicGet(&mode) != m || SDL_AtomicGet(&size_step) != step || SDL_AtomicGet(&opacity) != alpha) {
        SDL_AtomicSet(&mode, m);
        SDL_AtomicSet(&size_step, step);
        SDL_AtomicSet(&opacity, alpha);
        SDL_AtomicSet(&changed, 1);
    }
}

void atouch_held(int *out, int n)
{
    int bits = SDL_AtomicGet(&mode) == ATOUCH_OFF ? 0 : SDL_AtomicGet(&held);
    for (int i = 0; i < n && i < 32; i++) out[i] = (bits >> i) & 1;
}

/* ---------------- TouchControlsView.java's side (the UI thread) ---------------- */
#define JFN(name) Java_io_github_mmdosduo_TouchControlsView_##name

JNIEXPORT void JNICALL JFN(nativeLayout)(JNIEnv *env, jclass cls, jint width, jint height, jfloat density)
{
    (void)env; (void)cls;
    if (!initialized) {
        descore_touch_init(B_COUNT, on_key, on_tap);
        initialized = 1;
    }
    SDL_AtomicSet(&changed, 0);
    descore_touch_set_display_density(density);
    descore_touch_set_scale_step(SDL_AtomicGet(&size_step));
    descore_touch_set_opacity(SDL_AtomicGet(&opacity) / 100.0f);
    layout(width, height);
    apply_gamepad();
}

/* one pointer of a touch event. Bit 0: taken by the controls; bit 1: MENU was tapped */
JNIEXPORT jint JNICALL JFN(nativeTouch)(JNIEnv *env, jclass cls, jint action, jint pointer, jfloat x, jfloat y)
{
    (void)env; (void)cls;
    menu_tapped = 0;
    int taken = initialized && descore_touch_handle(action, pointer, x, y);
    return (taken ? 1 : 0) | (menu_tapped ? 2 : 0);
}

/* a gamepad was used (1), or the screen touched (0) */
JNIEXPORT void JNICALL JFN(nativeSetGamepadInUse)(JNIEnv *env, jclass cls, jboolean in_use)
{
    (void)env; (void)cls;
    gamepad_in_use = in_use != 0;
    apply_gamepad();
}

/* releases whatever the controls hold (they went out of use: the settings opened, say) */
JNIEXPORT void JNICALL JFN(nativeReleaseAll)(JNIEnv *env, jclass cls)
{
    (void)env; (void)cls;
    for (int p = 0; p < DESCORE_TOUCH_MAX_POINTERS; p++) descore_touch_handle(DESCORE_TOUCH_ACTION_UP, p, -1, -1);
    pad_dirs = button_bits = 0;
    publish();
}

/* shapes to draw, 7 floats each (kind, button, x, y, w, h, alpha); how many */
JNIEXPORT jint JNICALL JFN(nativeGetShapes)(JNIEnv *env, jclass cls, jfloatArray out)
{
    (void)cls;
    if (!initialized) return 0;
    DescoreTouchShape s[DESCORE_TOUCH_MAX_BUTTONS + 16];
    int cap = (*env)->GetArrayLength(env, out) / 7, max = (int)(sizeof s / sizeof s[0]);
    int n = descore_touch_get_shapes(s, cap < max ? cap : max);
    jfloat *v = (*env)->GetFloatArrayElements(env, out, NULL);
    for (int i = 0; i < n; i++) {
        jfloat *o = v + i * 7;
        o[0] = (jfloat)s[i].kind; o[1] = (jfloat)s[i].button;
        o[2] = s[i].x; o[3] = s[i].y; o[4] = s[i].w; o[5] = s[i].h; o[6] = s[i].alpha;
    }
    (*env)->ReleaseFloatArrayElements(env, out, v, 0);
    return n;
}

JNIEXPORT jstring JNICALL JFN(nativeButtonLabel)(JNIEnv *env, jclass cls, jint b)
{
    (void)cls;
    return (*env)->NewStringUTF(env, b >= 0 && b < B_COUNT ? b_label[b] : "");
}

/* bit 0: the controls are for now (a game runs, the settings are closed, not Off); bit 1: a setting
   changed, lay them out again */
JNIEXPORT jint JNICALL JFN(nativePoll)(JNIEnv *env, jclass cls)
{
    (void)env; (void)cls;
    int on = SDL_AtomicGet(&active) && SDL_AtomicGet(&mode) != ATOUCH_OFF;
    return (on ? 1 : 0) | (SDL_AtomicGet(&changed) ? 2 : 0);
}
#endif
