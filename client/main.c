/* main.c - mmdos-duo: Mega Man (1990) and Mega Man 3 (1992) for DOS in one SDL2 program.
 *
 * Pick a game, then it runs as it did on DOS, setup screen and all. The games' code is all C
 * (game/), on the test rig's PC (rig/: memory, video, timer, keyboard, DOS files) but without its
 * 8086 interpreter: the EXE is unpacked in C and no original instruction runs (rig/nocpu.c stops
 * with the address if one would). The original game files are needed. They are looked
 * for in the folders given on the command line, then gamefiles/mm1 and gamefiles/mm3 next to
 * the program and in the current folder. On Android: in the app's own files (where the game
 * folder picker, MainActivity.java, copies them) and its external files folder.
 *
 * Keys: the games' own (arrows, Space fire, J jump, Enter, F1/F2 speed). Gamepad: d-pad or
 * left stick, A jump, B or X fire, Start Enter, Back Esc. Both also work the PC joystick, so
 * the games' Joystick ON setting plays the same.
 * Client keys: F11 or Alt+Enter full screen, F12 back to the game list.
 *
 * Options go in mmdos-duo.ini next to the program or in the current folder (see config_load).
 *
 * For tests: --frames N quits after N frames, --shot file.bmp saves the last picture, --touch
 * shows the touch controls,
 * --script file plays key presses as the rig does ("<frame> down|up|tap <key>", frames of the game).
 */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include <setjmp.h>
#include "../game/lift.h"
#include "../rig/pc.h"
#include "font8x16.h"


/* ---------------- the games ---------------- */
typedef struct {
    const char *id, *title, *exe;
    const Lifted *lifted; const int *nlifted;
    uint16_t code_para, data_para;
    char dir[1024];                     /* where its files were found, "" if not */
} Game;

static Game games[] = {
    { "mm1", "Mega Man (1990)", "MM.EXE", mm1_lifted, &mm1_nlifted, 0x0FFA, 0x0FFA, "" },
    { "mm3", "Mega Man 3: The Robots are Revolting (1992)", "MM3.EXE", mm3_lifted, &mm3_nlifted, 0x0000, 0x0000, "" },
};
#define NGAMES (int)(sizeof games / sizeof games[0])

static int file_exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f) fclose(f);
    return f != NULL;
}

/* a folder holds a game if its EXE is there (any letter case the file system gives us) */
static int try_dir(Game *g, const char *dir)
{
    char p[1100];
    snprintf(p, sizeof p, "%s/%s", dir, g->exe);
    if (!file_exists(p)) {
        char low[16]; size_t i;
        for (i = 0; g->exe[i] && i < sizeof low - 1; i++) low[i] = (char)tolower((unsigned char)g->exe[i]);
        low[i] = 0;
        snprintf(p, sizeof p, "%s/%s", dir, low);
        if (!file_exists(p)) return 0;
    }
    snprintf(g->dir, sizeof g->dir, "%s", dir);
    return 1;
}

static void find_games(int argc, char **argv)
{
    char *base = SDL_GetBasePath();
    char ext[1024] = "", own[1024] = "";
#ifdef __ANDROID__
    /* the app's own files (where the game folder picker copies to), then Android/data/<package>/files:
       reachable over USB or with a file manager */
    const char *in = SDL_AndroidGetInternalStoragePath();
    if (in) snprintf(own, sizeof own, "%s/", in);
    const char *e = SDL_AndroidGetExternalStoragePath();
    if (e) snprintf(ext, sizeof ext, "%s/", e);
#endif
    for (int k = 0; k < NGAMES; k++) {
        Game *g = &games[k];
        int found = 0;
        g->dir[0] = 0;
        for (int i = 1; i < argc && !found; i++) found = try_dir(g, argv[i]);
        const char *roots[] = { base ? base : "", "", "../", own, ext };
        for (int r = 0; r < 5 && !found; r++) {
            if (r >= 3 && !roots[r][0]) continue;
            char d[1100];
            snprintf(d, sizeof d, r >= 3 ? "%s%s" : "%sgamefiles/%s", roots[r], g->id);
            found = try_dir(g, d);
        }
    }
    SDL_free(base);
}

#ifdef __ANDROID__
/* ---------------- Android: picking the game folder ----------------
 * MainActivity.java shows the system's folder picker and copies the games it finds there to the
 * app's own files/mm1 and files/mm3; it tells us how that went with nativeGameFolderStatus, from
 * its own thread. The game list then looks for the games again. */
#include <jni.h>
static SDL_SpinLock folder_lock;
static int folder_busy, folder_done;
static char folder_msg[80];

JNIEXPORT void JNICALL Java_io_github_mmdosduo_MainActivity_nativeGameFolderStatus(JNIEnv *env, jclass cls, jint busy, jstring msg)
{
    (void)cls;
    const char *m = msg ? (*env)->GetStringUTFChars(env, msg, NULL) : NULL;
    SDL_AtomicLock(&folder_lock);
    snprintf(folder_msg, sizeof folder_msg, "%s", m ? m : "");
    folder_busy = busy != 0;
    if (!busy) folder_done = 1;
    SDL_AtomicUnlock(&folder_lock);
    if (m) (*env)->ReleaseStringUTFChars(env, msg, m);
}

/* 1 while a copy is under way */
static int folder_copying(void)
{
    SDL_AtomicLock(&folder_lock);
    int busy = folder_busy;
    SDL_AtomicUnlock(&folder_lock);
    return busy;
}

static void folder_pick(void)
{
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject act = (jobject)SDL_AndroidGetActivity();
    if (!env || !act) return;
    if (folder_copying()) { (*env)->DeleteLocalRef(env, act); return; }
    jclass cls = (*env)->GetObjectClass(env, act);
    jmethodID m = (*env)->GetMethodID(env, cls, "pickGameFolder", "()V");
    if (m) (*env)->CallVoidMethod(env, act, m);
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    (*env)->DeleteLocalRef(env, cls);
    (*env)->DeleteLocalRef(env, act);
}

/* after a copy: look for the games again; 1 if it did */
static int folder_poll(int argc, char **argv)
{
    SDL_AtomicLock(&folder_lock);
    int done = folder_done;
    folder_done = 0;
    SDL_AtomicUnlock(&folder_lock);
    if (done) find_games(argc, argv);
    return done;
}
#endif

/* ---------------- sound: the PC speaker as a square wave ---------------- */
#define RATE 44100
typedef struct { double us; int on; uint16_t div; } SpkEv;
static SpkEv spk_ev[4096];
static int spk_n;
static int spk_on; static uint16_t spk_div;
static double spk_phase, spk_t0, spk_frac;
static SDL_AudioDeviceID audio;
static int volume = 3000;               /* of 32767 */

static long spk_total;
static void on_speaker(double us, int on, uint16_t div)
{
    spk_total++;
    if (spk_n < (int)(sizeof spk_ev / sizeof spk_ev[0])) spk_ev[spk_n++] = (SpkEv){ us, on, div };
}

/* make the samples for the machine time [spk_t0, t1) and queue them */
static void sound_flush(double t1)
{
    static int16_t buf[RATE / 10];
    double n_exact = (t1 - spk_t0) * RATE / 1e6 + spk_frac;
    int n = (int)n_exact;
    spk_frac = n_exact - n;
    if (n > (int)(sizeof buf / sizeof buf[0])) n = sizeof buf / sizeof buf[0];
    int e = 0;
    for (int i = 0; i < n; i++) {
        double t = spk_t0 + (double)i * 1e6 / RATE;
        while (e < spk_n && spk_ev[e].us <= t) { spk_on = spk_ev[e].on; spk_div = spk_ev[e].div; e++; }
        double f = spk_div ? 1193182.0 / spk_div : 1193182.0 / 65536;
        int16_t v = 0;
        if (spk_on && f < 20000) {
            spk_phase += f / RATE;
            spk_phase -= floor(spk_phase);
            v = spk_phase < 0.5 ? volume : -volume;
        }
        buf[i] = v;
    }
    while (e < spk_n) { spk_on = spk_ev[e].on; spk_div = spk_ev[e].div; e++; }
    spk_n = 0;
    spk_t0 = t1;
    if (!audio) return;
    if (SDL_GetQueuedAudioSize(audio) > RATE / 5 * 2) SDL_ClearQueuedAudio(audio);     /* keep the lag short */
    SDL_QueueAudio(audio, buf, n * 2);
}

/* ---------------- keyboard: SDL to PC scancodes (set 1) ---------------- */
static uint8_t pc_scancode(SDL_Scancode s)
{
    if (s >= SDL_SCANCODE_A && s <= SDL_SCANCODE_Z) {
        static const uint8_t az[26] = { 30,48,46,32,18,33,34,35,23,36,37,38,50,49,24,25,16,19,31,20,22,47,17,45,21,44 };
        return az[s - SDL_SCANCODE_A];
    }
    if (s >= SDL_SCANCODE_1 && s <= SDL_SCANCODE_0) return (uint8_t)(2 + (s - SDL_SCANCODE_1));
    if (s >= SDL_SCANCODE_F1 && s <= SDL_SCANCODE_F10) return (uint8_t)(59 + (s - SDL_SCANCODE_F1));
    switch (s) {
    case SDL_SCANCODE_ESCAPE: return 1;
    case SDL_SCANCODE_MINUS: return 12;
    case SDL_SCANCODE_EQUALS: return 13;
    case SDL_SCANCODE_BACKSPACE: return 14;
    case SDL_SCANCODE_TAB: return 15;
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: return 28;
    case SDL_SCANCODE_LCTRL: case SDL_SCANCODE_RCTRL: return 29;
    case SDL_SCANCODE_LSHIFT: return 42;
    case SDL_SCANCODE_RSHIFT: return 54;
    case SDL_SCANCODE_LALT: case SDL_SCANCODE_RALT: return 56;
    case SDL_SCANCODE_SPACE: return 57;
    case SDL_SCANCODE_UP: case SDL_SCANCODE_KP_8: return 72;
    case SDL_SCANCODE_LEFT: case SDL_SCANCODE_KP_4: return 75;
    case SDL_SCANCODE_RIGHT: case SDL_SCANCODE_KP_6: return 77;
    case SDL_SCANCODE_DOWN: case SDL_SCANCODE_KP_2: return 80;
    case SDL_SCANCODE_DELETE: return 83;
    default: return 0;
    }
}

/* ---------------- test scripts: "<frame> down|up|tap <key>" ---------------- */
typedef struct { long frame; uint8_t code; } ScriptEv;
static ScriptEv script[1024];
static int nscript;

static void load_script(const char *path)
{
    static const struct { const char *name; uint8_t sc; } names[] = {
        {"esc",1},{"enter",28},{"space",57},{"j",36},{"up",72},{"left",75},{"right",77},{"down",80},
        {"f1",59},{"f2",60},{"y",21},{"n",49},{"p",25},{NULL,0}
    };
    FILE *f = fopen(path, "r");
    char line[256];
    if (!f) { perror(path); return; }
    while (fgets(line, sizeof line, f) && nscript < 1020) {
        long fr; char act[16], key[32];
        if (line[0] == '#' || sscanf(line, "%ld %15s %31s", &fr, act, key) != 3) continue;
        int sc = 0;
        for (int i = 0; names[i].name; i++) if (!strcmp(names[i].name, key)) sc = names[i].sc;
        if (!sc) continue;
        if (!strcmp(act, "tap")) { script[nscript++] = (ScriptEv){ fr, (uint8_t)sc }; script[nscript++] = (ScriptEv){ fr + 8, (uint8_t)(sc | 0x80) }; }
        else script[nscript++] = (ScriptEv){ fr, (uint8_t)(!strcmp(act, "down") ? sc : sc | 0x80) };
    }
    fclose(f);
}

/* ---------------- gamepad: pressed buttons become key presses ---------------- */
enum { PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_JUMP, PAD_FIRE, PAD_START, PAD_BACK, PAD_N };
static const uint8_t pad_key[PAD_N] = { 72, 80, 75, 77, 36, 57, 28, 1 };
static int pad_held[PAD_N];
static int key_held[PAD_N];             /* the same controls held on the keyboard */
static SDL_GameController *pad;
/* which buttons do what: up to 3 each (SDL_CONTROLLER_BUTTON_INVALID = none) */
static int pad_btn[PAD_N][3] = {
    { SDL_CONTROLLER_BUTTON_DPAD_UP, -1, -1 }, { SDL_CONTROLLER_BUTTON_DPAD_DOWN, -1, -1 },
    { SDL_CONTROLLER_BUTTON_DPAD_LEFT, -1, -1 }, { SDL_CONTROLLER_BUTTON_DPAD_RIGHT, -1, -1 },
    { SDL_CONTROLLER_BUTTON_A, -1, -1 }, { SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_X, -1 },
    { SDL_CONTROLLER_BUTTON_START, -1, -1 }, { SDL_CONTROLLER_BUTTON_BACK, -1, -1 },
};
static int pad_pressed(int b)
{
    for (int k = 0; k < 3; k++)
        if (pad_btn[b][k] >= 0 && SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)pad_btn[b][k])) return 1;
    return 0;
}

static void pad_set(int b, int down)
{
    if (pad_held[b] == down) return;
    pad_held[b] = down;
    key_event(down ? pad_key[b] : pad_key[b] | 0x80);
}

/* the PC joystick follows the gamepad and the keyboard, so the games' Joystick ON setting
   works with either: button 1 fires, button 2 jumps */
static void joystick_update(void)
{
    int h[PAD_N];
    for (int b = 0; b < PAD_N; b++) h[b] = pad_held[b] || key_held[b];
    pc_joystick(h[PAD_RIGHT] - h[PAD_LEFT], h[PAD_DOWN] - h[PAD_UP], h[PAD_FIRE], h[PAD_JUMP]);
}

static void key_track(uint8_t code)
{
    for (int b = 0; b < PAD_N; b++) if ((code & 0x7F) == pad_key[b]) key_held[b] = !(code & 0x80);
}

static int touch_held[PAD_N];           /* the on-screen controls */

static void pad_poll(void)
{
    int want[PAD_N] = { 0 };
    if (pad) {
        const int dead = 12000;
        int x = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
        int y = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
        for (int b = 0; b < PAD_N; b++) want[b] = pad_pressed(b);
        want[PAD_UP] |= y < -dead;
        want[PAD_DOWN] |= y > dead;
        want[PAD_LEFT] |= x < -dead;
        want[PAD_RIGHT] |= x > dead;
    }
    for (int b = 0; b < PAD_N; b++) pad_set(b, want[b] || touch_held[b]);
    joystick_update();
}

static void pad_open(void)
{
    if (pad) return;
    for (int i = 0; i < SDL_NumJoysticks(); i++)
        if (SDL_IsGameController(i) && (pad = SDL_GameControllerOpen(i)) != NULL) return;
}

/* ---------------- options: mmdos-duo.ini ----------------
 *
 *   [keys]            extra keys for the game's controls, by SDL key name
 *   jump = Z          (J still works too; up, down, left, right, jump, fire, enter, esc)
 *   fire = X
 *   [pad]             gamepad buttons, by SDL name (a b x y back start leftshoulder ...), up to 3
 *   jump = a
 *   fire = b, x
 *   [video]
 *   aspect = 4:3      4:3 as on a monitor of the time, or 1:1 for square pixels
 *   integer = 0       1 = scale by whole numbers only (sharper, with borders)
 *   [sound]
 *   volume = 10       0 to 100
 */
static uint8_t key_map[SDL_NUM_SCANCODES];      /* SDL key -> game scancode, 0 = the usual */
static int aspect_square, integer_scale;

static char *trim(char *t)
{
    while (*t == ' ' || *t == '\t') t++;
    char *e = t + strlen(t);
    while (e > t && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) *--e = 0;
    return t;
}

static int control_index(const char *name)
{
    static const char *n[PAD_N] = { "up", "down", "left", "right", "jump", "fire", "enter", "esc" };
    for (int i = 0; i < PAD_N; i++) if (!SDL_strcasecmp(n[i], name)) return i;
    return -1;
}

static void config_load(void)
{
    char *base = SDL_GetBasePath(), path[1100];
    snprintf(path, sizeof path, "%smmdos-duo.ini", base ? base : "");
    SDL_free(base);
    FILE *f = fopen(path, "r");
    if (!f) f = fopen("mmdos-duo.ini", "r");
    if (!f) return;
    char line[256], sect[32] = "";
    while (fgets(line, sizeof line, f)) {
        char *t = trim(line);
        if (*t == '#' || *t == ';' || !*t) continue;
        if (*t == '[') { snprintf(sect, sizeof sect, "%s", t + 1); char *e = strchr(sect, ']'); if (e) *e = 0; continue; }
        char *eq = strchr(t, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = trim(t), *v = trim(eq + 1);
        if (!SDL_strcasecmp(sect, "keys")) {
            int c = control_index(k);
            SDL_Scancode sc = SDL_GetScancodeFromName(v);
            if (c >= 0 && sc != SDL_SCANCODE_UNKNOWN) key_map[sc] = pad_key[c];
        } else if (!SDL_strcasecmp(sect, "pad")) {
            int c = control_index(k), n = 0;
            if (c < 0) continue;
            for (char *tok = strtok(v, ", "); tok && n < 3; tok = strtok(NULL, ", ")) {
                SDL_GameControllerButton b = SDL_GameControllerGetButtonFromString(tok);
                if (b != SDL_CONTROLLER_BUTTON_INVALID) pad_btn[c][n++] = b;
            }
            if (n) while (n < 3) pad_btn[c][n++] = -1;
        } else if (!SDL_strcasecmp(sect, "video")) {
            if (!SDL_strcasecmp(k, "aspect")) aspect_square = !strcmp(v, "1:1");
            if (!SDL_strcasecmp(k, "integer")) integer_scale = atoi(v) != 0;
        } else if (!SDL_strcasecmp(sect, "sound")) {
            if (!SDL_strcasecmp(k, "volume")) { int p = atoi(v); volume = (p < 0 ? 0 : p > 100 ? 100 : p) * 300; }
        }
    }
    fclose(f);
}

static SDL_Window *win;
static SDL_Renderer *ren;

/* ---------------- touch: on-screen d-pad and buttons ----------------
 * Shown once the screen is touched (always on Android). Left: a d-pad (8 ways). Right: jump and
 * fire. Top middle: Esc and Enter. Places are in window pixels, sized from the window height. */
static int touch_on;
typedef struct { SDL_FingerID id; float x, y; } Finger;
static Finger fingers[10];
static int nfingers;

typedef struct { float x, y, r; } Spot;
static void touch_layout(int w, int h, Spot *dpad, Spot *jump, Spot *fire, Spot *esc, Spot *enter)
{
    float u = h * 0.11f;
    *dpad = (Spot){ u * 2.0f, h - u * 2.0f, u * 1.7f };
    *jump = (Spot){ w - u * 1.4f, h - u * 2.6f, u * 0.8f };
    *fire = (Spot){ w - u * 3.2f, h - u * 1.4f, u * 0.8f };
    *esc = (Spot){ w * 0.5f - u * 1.2f, u * 0.6f, u * 0.45f };
    *enter = (Spot){ w * 0.5f + u * 1.2f, u * 0.6f, u * 0.45f };
}

static int in_spot(Spot s, float x, float y, float slack)
{
    float dx = x - s.x, dy = y - s.y, r = s.r * slack;
    return dx * dx + dy * dy <= r * r;
}

/* which controls the fingers on the screen hold */
static void touch_update(void)
{
    int w, h;
    SDL_GetWindowSize(win, &w, &h);
    Spot dp, ju, fi, es, en;
    touch_layout(w, h, &dp, &ju, &fi, &es, &en);
    memset(touch_held, 0, sizeof touch_held);
    for (int i = 0; i < nfingers; i++) {
        float x = fingers[i].x * w, y = fingers[i].y * h;
        if (in_spot(dp, x, y, 1.4f)) {
            float dx = x - dp.x, dy = y - dp.y, dead = dp.r * 0.25f;
            if (dx < -dead && fabsf(dx) > fabsf(dy) * 0.4f) touch_held[PAD_LEFT] = 1;
            if (dx > dead && fabsf(dx) > fabsf(dy) * 0.4f) touch_held[PAD_RIGHT] = 1;
            if (dy < -dead && fabsf(dy) > fabsf(dx) * 0.4f) touch_held[PAD_UP] = 1;
            if (dy > dead && fabsf(dy) > fabsf(dx) * 0.4f) touch_held[PAD_DOWN] = 1;
        }
        if (in_spot(ju, x, y, 1.3f)) touch_held[PAD_JUMP] = 1;
        if (in_spot(fi, x, y, 1.3f)) touch_held[PAD_FIRE] = 1;
        if (in_spot(es, x, y, 1.5f)) touch_held[PAD_BACK] = 1;
        if (in_spot(en, x, y, 1.5f)) touch_held[PAD_START] = 1;
    }
}

static void touch_event(const SDL_TouchFingerEvent *e, int down, int up)
{
    touch_on = 1;
    int i;
    for (i = 0; i < nfingers && fingers[i].id != e->fingerId; i++) {}
    if (up) { if (i < nfingers) fingers[i] = fingers[--nfingers]; }
    else if (i < nfingers) { fingers[i].x = e->x; fingers[i].y = e->y; }
    else if (down && nfingers < 10) fingers[nfingers++] = (Finger){ e->fingerId, e->x, e->y };
    touch_update();
}

static void fill_circle(Spot s, Uint8 a)
{
    SDL_SetRenderDrawColor(ren, 255, 255, 255, a);
    for (int dy = -(int)s.r; dy <= (int)s.r; dy++) {
        float half = sqrtf(s.r * s.r - (float)(dy * dy));
        SDL_RenderDrawLineF(ren, s.x - half, s.y + dy, s.x + half, s.y + dy);
    }
}

/* a label in the 8x16 font, centred on (x, y), its pixels s by s, with a dark outline so it reads
   over the game's picture */
static void touch_label(float x, float y, const char *t, int s, Uint8 a)
{
    static const float off[5][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 }, { 0, 0 } };
    int n = (int)strlen(t);
    float x0 = floorf(x - n * 4 * s), y0 = floorf(y - 8 * s), o = (float)(s > 1 ? s / 2 : 1);
    for (int pass = 0; pass < 5; pass++) {
        if (pass == 4) SDL_SetRenderDrawColor(ren, 255, 255, 255, a);
        else SDL_SetRenderDrawColor(ren, 0, 0, 0, (Uint8)(a / 2));
        for (int i = 0; i < n; i++) {
            unsigned char ch = (unsigned char)t[i];
            if (ch < 32 || ch > 126) continue;
            for (int r = 0; r < 16; r++) {
                uint8_t bits = font8x16[ch - 32][r];
                for (int c = 0; c < 8; c++) {
                    if (!(bits & (0x80 >> c))) continue;
                    int c1 = c;                 /* a run of set bits as one rectangle */
                    while (c1 + 1 < 8 && (bits & (0x80 >> (c1 + 1)))) c1++;
                    SDL_FRect q = { x0 + (i * 8 + c) * s + off[pass][0] * o, y0 + r * s + off[pass][1] * o,
                                    (float)((c1 - c + 1) * s), (float)s };
                    SDL_RenderFillRectF(ren, &q);
                    c = c1;
                }
            }
        }
    }
}

/* the biggest whole pixel size at which n letters fit in width w (at least 1) */
static int touch_label_scale(float w, int n)
{
    int s = (int)(w / (n * 8));
    return s < 1 ? 1 : s;
}

/* a filled triangle pointing dir (0 left, 1 right, 2 up, 3 down), centred on s, s.r its half size */
static void touch_arrow(Spot s, int dir, Uint8 grey, Uint8 a)
{
    SDL_SetRenderDrawColor(ren, grey, grey, grey, a);
    float r = s.r;
    for (float d = -r * 0.5f; d <= r * 0.5f; d += 1.0f) {
        /* d runs from the base to the tip; the half width shrinks to 0 at the tip */
        float half = r * 0.65f * (r * 0.5f - d) / r;
        float t0 = d, t1 = -half, t2 = half;
        float x0, y0, x1, y1;
        switch (dir) {
        case 0: x0 = x1 = s.x - t0; y0 = s.y + t1; y1 = s.y + t2; break;
        case 1: x0 = x1 = s.x + t0; y0 = s.y + t1; y1 = s.y + t2; break;
        case 2: y0 = y1 = s.y - t0; x0 = s.x + t1; x1 = s.x + t2; break;
        default: y0 = y1 = s.y + t0; x0 = s.x + t1; x1 = s.x + t2; break;
        }
        SDL_RenderDrawLineF(ren, x0, y0, x1, y1);
    }
}

static void touch_draw(void)
{
    if (!touch_on) return;
    int w, h;
    SDL_GetRendererOutputSize(ren, &w, &h);
    int ww, wh;
    SDL_GetWindowSize(win, &ww, &wh);
    Spot dp, ju, fi, es, en;
    touch_layout(w, h, &dp, &ju, &fi, &es, &en);
    (void)ww; (void)wh;
    int lw, lh;
    SDL_RenderGetLogicalSize(ren, &lw, &lh);
    SDL_RenderSetLogicalSize(ren, 0, 0);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    fill_circle(dp, 40);
    Spot arm[4] = { { dp.x - dp.r * 0.6f, dp.y, dp.r * 0.3f }, { dp.x + dp.r * 0.6f, dp.y, dp.r * 0.3f },
                    { dp.x, dp.y - dp.r * 0.6f, dp.r * 0.3f }, { dp.x, dp.y + dp.r * 0.6f, dp.r * 0.3f } };
    int armb[4] = { PAD_LEFT, PAD_RIGHT, PAD_UP, PAD_DOWN };
    for (int k = 0; k < 4; k++) {
        fill_circle(arm[k], touch_held[armb[k]] ? 140 : 60);
        Spot sh = { arm[k].x + 2, arm[k].y + 2, arm[k].r };      /* a shadow, then the arrow */
        touch_arrow(sh, k, 0, 70);
        touch_arrow(arm[k], k, 255, touch_held[armb[k]] ? 230 : 150);
    }
    fill_circle(ju, touch_held[PAD_JUMP] ? 150 : 70);
    fill_circle(fi, touch_held[PAD_FIRE] ? 150 : 70);
    fill_circle(es, touch_held[PAD_BACK] ? 150 : 50);
    fill_circle(en, touch_held[PAD_START] ? 150 : 50);
    /* the labels: one size for the two big buttons, one for the two small ones */
    int sb = touch_label_scale(ju.r * 1.3f, 4), ss = touch_label_scale(es.r * 1.5f, 5);
    touch_label(ju.x, ju.y, "JUMP", sb, touch_held[PAD_JUMP] ? 250 : 200);
    touch_label(fi.x, fi.y, "FIRE", sb, touch_held[PAD_FIRE] ? 250 : 200);
    touch_label(es.x, es.y, "ESC", ss, touch_held[PAD_BACK] ? 250 : 190);
    touch_label(en.x, en.y, "ENTER", ss, touch_held[PAD_START] ? 250 : 190);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
    SDL_RenderSetLogicalSize(ren, lw, lh);
}

/* ---------------- picture ---------------- */
static const uint8_t cga16[16][3] = {
    {0,0,0},{0,0,0xAA},{0,0xAA,0},{0,0xAA,0xAA},{0xAA,0,0},{0xAA,0,0xAA},{0xAA,0x55,0},{0xAA,0xAA,0xAA},
    {0x55,0x55,0x55},{0x55,0x55,0xFF},{0x55,0xFF,0x55},{0x55,0xFF,0xFF},{0xFF,0x55,0x55},{0xFF,0x55,0xFF},{0xFF,0xFF,0x55},{0xFF,0xFF,0xFF}
};
static uint8_t text_rgb[640 * 400 * 3], gfx_rgb[320 * 200 * 3];

/* 80x25 text cells (character, attribute) to 640x400 pixels */
static void draw_text(const uint8_t *cells)
{
    for (int r = 0; r < 25; r++)
        for (int c = 0; c < 80; c++) {
            uint8_t ch = cells[(r * 80 + c) * 2], a = cells[(r * 80 + c) * 2 + 1];
            const uint8_t *fg = cga16[a & 15], *bg = cga16[(a >> 4) & 7];
            for (int y = 0; y < 16; y++) {
                uint8_t bits = ch >= 32 && ch < 127 ? font8x16[ch - 32][y] : 0;
                uint8_t *o = text_rgb + ((r * 16 + y) * 640 + c * 8) * 3;
                for (int x = 0; x < 8; x++, o += 3) memcpy(o, bits & (0x80 >> x) ? fg : bg, 3);
            }
        }
}

#ifdef __ANDROID__
#define MENU_N (NGAMES + 1)             /* the games, then "Pick the game folder" */
#else
#define MENU_N NGAMES
#endif
static uint8_t menu_cells[80 * 25 * 2];
static void menu_put(int r, int c, const char *s, uint8_t a)
{
    for (; *s && c < 80; s++, c++) { menu_cells[(r * 80 + c) * 2] = (uint8_t)*s; menu_cells[(r * 80 + c) * 2 + 1] = a; }
}

static void draw_menu(int sel)
{
    for (int i = 0; i < 80 * 25; i++) { menu_cells[i * 2] = ' '; menu_cells[i * 2 + 1] = 0x07; }
    menu_put(3, 33, "mmdos-duo", 0x0F);
    menu_put(5, 20, "Mega Man for DOS, both games, one program", 0x07);
    for (int k = 0; k < NGAMES; k++) {
        char line[128];
        snprintf(line, sizeof line, " %-46s ", games[k].title);
        menu_put(9 + k * 2, 15, line, k == sel ? 0x70 : 0x07);
        menu_put(9 + k * 2, 64, games[k].dir[0] ? "" : "(not found)", 0x08);
    }
#ifdef __ANDROID__
    {
        char line[128], msg[80];
        snprintf(line, sizeof line, " %-46s ", "Pick the game folder...");
        menu_put(9 + NGAMES * 2, 15, line, sel == NGAMES ? 0x70 : 0x07);
        SDL_AtomicLock(&folder_lock);
        snprintf(msg, sizeof msg, "%s", folder_msg);
        SDL_AtomicUnlock(&folder_lock);
        int len = (int)strlen(msg);
        menu_put(10 + NGAMES * 2, len <= 65 ? 15 : (80 - len) / 2, msg, 0x0E);
    }
#endif
    menu_put(16, 15, "Enter or Start: play      Esc or Back: quit", 0x07);
    menu_put(18, 15, "In a game: F12 back here, F11 or Alt+Enter full screen", 0x07);
    menu_put(20, 15, "Gamepad: A jump, B/X fire, Start = Enter, Back = Esc", 0x07);
#ifdef __ANDROID__
    menu_put(22, 4, "Tap a game to play. The original game files are needed: pick the folder", 0x08);
    menu_put(23, 4, "that holds MM.EXE or MM3.EXE and their files (or a folder with both", 0x08);
    menu_put(24, 4, "game folders in it). The app keeps a copy of the files.", 0x08);
#else
    menu_put(23, 6, "The original game files are needed: put them in gamefiles/mm1 and", 0x08);
    menu_put(24, 6, "gamefiles/mm3 next to the program, or give their folders when starting it.", 0x08);
#endif
    draw_text(menu_cells);
}

/* ---------------- running a game ---------------- */
static Game *cur;

static int start_game(Game *g)
{
    char exe[1100];
    snprintf(exe, sizeof exe, "%s/%s", g->dir, g->exe);
    if (!file_exists(exe)) {
        char low[16]; size_t i;
        for (i = 0; g->exe[i] && i < sizeof low - 1; i++) low[i] = (char)tolower((unsigned char)g->exe[i]);
        low[i] = 0;
        snprintf(exe, sizeof exe, "%s/%s", g->dir, low);
    }
    pc_init(g->dir);
    if (pc_load(exe) || pc_unpack() < 0) { fprintf(stderr, "cannot load %s\n", exe); return 0; }
    lift_init(g->lifted, *g->nlifted, g->code_para, g->data_para, 1, 0, 0);
    pc_speaker = on_speaker;
    spk_n = 0; spk_on = 0; spk_t0 = pc_time_us(); spk_frac = 0;
    memset(pad_held, 0, sizeof pad_held);
    memset(key_held, 0, sizeof key_held);
    cur = g;
    return 1;
}

/* Enter, Start or a tap on an entry of the game list */
static void menu_activate(int k)
{
#ifdef __ANDROID__
    if (k == NGAMES) { folder_pick(); return; }
    if (folder_copying()) return;       /* not while its files are being copied */
#endif
    if (k < NGAMES && games[k].dir[0]) start_game(&games[k]);
}

/* ---------------- the frame loop ----------------
 * While a game runs, the machine calls game_frame() at the end of every frame, wherever the
 * game is (deep in converted C that never returns to us, too). It shows the frame, plays its
 * sound, takes input and keeps 60 frames a second; leaving the game unwinds with longjmp. */
static SDL_Texture *tex_text, *tex_gfx;
static int sel, quit, fullscreen;
static long max_frames, frame;
static const char *shot;
static jmp_buf leave;                   /* back to main's loop from inside a game */
static Uint64 freq, next;

static void handle_events(void)
{
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
        case SDL_QUIT: quit = 1; break;
        case SDL_FINGERDOWN: case SDL_FINGERMOTION: case SDL_FINGERUP:
            touch_event(&ev.tfinger, ev.type == SDL_FINGERDOWN, ev.type == SDL_FINGERUP);
            if (!cur && ev.type == SDL_FINGERDOWN) {
                /* the game list: tap a game to play it */
                int w, h, lw, lh; float lx, ly;
                SDL_GetWindowSize(win, &w, &h);
                SDL_RenderGetLogicalSize(ren, &lw, &lh);
                SDL_RenderWindowToLogical(ren, (int)(ev.tfinger.x * w), (int)(ev.tfinger.y * h), &lx, &ly);
                int row = (int)(ly * 400 / (lh ? lh : 480) / 16);
                for (int k = 0; k < MENU_N; k++)
                    if (row == 9 + k * 2) { sel = k; menu_activate(k); }
            }
            break;
        case SDL_CONTROLLERDEVICEADDED: pad_open(); break;
        case SDL_CONTROLLERDEVICEREMOVED:
            if (pad && !SDL_GameControllerGetAttached(pad)) { SDL_GameControllerClose(pad); pad = NULL; pad_open(); }
            break;
        case SDL_CONTROLLERBUTTONDOWN:
            if (!cur) {
                int b = ev.cbutton.button;
                if (b == SDL_CONTROLLER_BUTTON_DPAD_UP) sel = (sel + MENU_N - 1) % MENU_N;
                if (b == SDL_CONTROLLER_BUTTON_DPAD_DOWN) sel = (sel + 1) % MENU_N;
                if (b == SDL_CONTROLLER_BUTTON_START || b == SDL_CONTROLLER_BUTTON_A) menu_activate(sel);
                if (b == SDL_CONTROLLER_BUTTON_BACK) quit = 1;
            }
            break;
        case SDL_KEYDOWN: case SDL_KEYUP: {
            SDL_Scancode s = ev.key.keysym.scancode;
            int down = ev.type == SDL_KEYDOWN;
            if (down && (s == SDL_SCANCODE_F11 || (s == SDL_SCANCODE_RETURN && (ev.key.keysym.mod & KMOD_ALT)))) {
                fullscreen = !fullscreen;
                SDL_SetWindowFullscreen(win, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                break;
            }
            if (down && s == SDL_SCANCODE_F12) { cur = NULL; break; }
            if (!cur) {
                if (!down) break;
                if (s == SDL_SCANCODE_UP) sel = (sel + MENU_N - 1) % MENU_N;
                if (s == SDL_SCANCODE_DOWN) sel = (sel + 1) % MENU_N;
                if (s == SDL_SCANCODE_RETURN) menu_activate(sel);
                if (s == SDL_SCANCODE_ESCAPE) quit = 1;
                break;
            }
            if (ev.key.repeat) break;
            uint8_t sc = key_map[s] ? key_map[s] : pc_scancode(s);
            if (sc) { key_event(down ? sc : sc | 0x80); key_track(down ? sc : sc | 0x80); }
            break; }
        }
    }
}

/* draw the game list or the game's screen, then wait for the next 60th of a second */
static void present(void)
{
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    int text = !cur || pc_video_mode() <= 3 || pc_video_mode() == 7;
    if (!cur) draw_menu(sel);
    else if (text) draw_text(pc_mem() + 0xB8000);
    else pc_render(gfx_rgb);
    if (text) { SDL_UpdateTexture(tex_text, NULL, text_rgb, 640 * 3); SDL_RenderCopy(ren, tex_text, NULL, NULL); }
    else { SDL_UpdateTexture(tex_gfx, NULL, gfx_rgb, 320 * 3); SDL_RenderCopy(ren, tex_gfx, NULL, NULL); }
    if (cur) touch_draw();
    if (max_frames && frame + 1 >= max_frames && shot) {
        /* the whole window as shown, overlays and all */
        int w, h;
        SDL_GetRendererOutputSize(ren, &w, &h);
        SDL_Surface *sf = SDL_CreateRGBSurfaceWithFormat(0, w, h, 24, SDL_PIXELFORMAT_RGB24);
        if (sf && SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_RGB24, sf->pixels, sf->pitch) == 0) SDL_SaveBMP(sf, shot);
        if (sf) SDL_FreeSurface(sf);
    }
    SDL_RenderPresent(ren);
    if (max_frames && ++frame >= max_frames) quit = 1;
    /* 60 frames a second whatever the display does */
    next += freq / 60;
    Uint64 now = SDL_GetPerformanceCounter();
    if (now < next) SDL_Delay((Uint32)((next - now) * 1000 / freq));
    else if (now - next > freq / 4) next = now;
}

/* a frame of the game has ended */
static void game_frame(void)
{
    sound_flush(pc_time_us());
    present();
    handle_events();
    if (!cur || quit) longjmp(leave, 1);
    for (int i = 0; i < nscript; i++) if (script[i].frame == (long)pc_frame()) { key_event(script[i].code); key_track(script[i].code); }
    pad_poll();
}

int main(int argc, char **argv)
{
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    find_games(argc, argv);
    config_load();
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    win = SDL_CreateWindow("mmdos-duo", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                           960, 720, SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
    if (!ren && win) ren = SDL_CreateRenderer(win, -1, 0);
    if (!ren) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    /* 4:3, as the games were seen on a monitor of the time, or square pixels */
    SDL_RenderSetLogicalSize(ren, 640, aspect_square ? 400 : 480);
    SDL_RenderSetIntegerScale(ren, integer_scale ? SDL_TRUE : SDL_FALSE);
    tex_text = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, 640, 400);
    tex_gfx = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, 320, 200);

    SDL_AudioSpec want = { 0 }, have;
    want.freq = RATE; want.format = AUDIO_S16SYS; want.channels = 1; want.samples = 1024;
    audio = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (audio) SDL_PauseAudioDevice(audio, 0);
    pad_open();
#ifdef __ANDROID__
    touch_on = 1;
#endif

    for (int i = 1; i + 1 < argc; i++) {
        if (!strcmp(argv[i], "--frames")) max_frames = atol(argv[i + 1]);
        if (!strcmp(argv[i], "--shot")) shot = argv[i + 1];
        if (!strcmp(argv[i], "--script")) load_script(argv[i + 1]);
    }
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--touch")) touch_on = 1;
    for (int k = 0; k < NGAMES; k++) if (games[k].dir[0]) { sel = k; break; }
#ifdef __ANDROID__
    /* no games yet (the first start): ask for their folder straight away */
    int any = 0;
    for (int k = 0; k < NGAMES; k++) any |= games[k].dir[0] != 0;
    if (!any) { sel = NGAMES; folder_pick(); }
#endif
    /* a game named on the command line (mm1 or mm3) starts right away */
    for (int i = 1; i < argc; i++) for (int k = 0; k < NGAMES; k++)
        if (!strcmp(argv[i], games[k].id) && games[k].dir[0]) { sel = k; start_game(&games[k]); }

    freq = SDL_GetPerformanceFrequency();
    next = SDL_GetPerformanceCounter();
    pc_on_frame = game_frame;
    lift_on_exit(&leave);
    while (!quit) {
        if (cur) {
            if (!setjmp(leave)) {
                for (int i = 0; i < nscript; i++) if (script[i].frame == 0) { key_event(script[i].code); key_track(script[i].code); }
                while (pc_run_frame()) {}
            }
            cur = NULL;                 /* F12, quit, or the game went back to DOS */
            continue;
        }
#ifdef __ANDROID__
        if (folder_poll(argc, argv))
            for (int k = 0; k < NGAMES; k++) if (games[k].dir[0]) { sel = k; break; }
#endif
        present();
        handle_events();
    }
    if (max_frames) printf("frames %ld, speaker changes %ld\n", frame, spk_total);
    if (pad) SDL_GameControllerClose(pad);
    if (audio) SDL_CloseAudioDevice(audio);
    SDL_Quit();
    return 0;
}
