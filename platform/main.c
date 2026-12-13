/* main.c - mmdos-duo: Mega Man (1990) and Mega Man 3 (1992) for DOS in one SDL2 program.
 *
 * The platform layer (platform/, SDL2): window, picture, sound device, input, settings, ini.
 * Pick a game, then it runs as it did on DOS, setup screen and all, on the engine
 * (engine/engine.h, no SDL: the machine, the game modules, sound and music), whose games' code
 * is all C (game/), on the engine's machine (clock, memory, video cards, ports, BIOS and DOS) with
 * no 8086 interpreter: the EXE is unpacked in C and no original instruction runs (eng_step stops
 * with the address if one would). The original game files are needed. They are looked
 * for in the folders given on the command line, then gamefiles/mm1 and gamefiles/mm3 next to
 * the program and in the current folder. On Android: in the app's own files (where the game
 * folder picker, MainActivity.java, copies them) and its external files folder.
 *
 * Keys: the games' own (arrows, Space fire, J jump, Enter, F1/F2 speed). Gamepad: d-pad or
 * left stick, A jump, B or X fire, Start Enter, Y Esc. Both also work the PC joystick, so
 * the games' Joystick ON setting plays the same.
 * Client keys: F11 or Alt+Enter full screen, F12 (or Back on a gamepad, MENU on the touch
 * controls) the settings (menu.c), which also lead back to the game list. The game waits while
 * they are open.
 *
 * The picture: render.c (OpenGL with screen filters, or plain SDL_Renderer); the sound:
 * sound.c. Options go in mmdos-duo.ini next to the program or in the current folder (see
 * config_load); the settings menu saves to it.
 *
 * For tests: --frames N quits after N frames, --shot file.bmp saves the last picture as shown
 * (screen filter, colour look, touch controls and settings menu included), --touch shows the
 * touch controls, --ini file uses that ini (and saves to it), --wav file.wav writes the sound,
 * --script file plays key presses as the rig does ("<frame> down|up|tap <key>", frames of the
 * game; the key "menu" opens the settings), --log-context file writes the screen the engine
 * sees (for custom music) and the track playing, at each change, by display frame, --state
 * file writes the state trace (as rig -S: display frame, game frame, digest at each game frame
 * end), --seq-check file runs the sound sequencer's self-check (one square voice against the
 * speaker, event for event) and writes its mismatches and counts.
 */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include <signal.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif
#include "../engine/osfile.h"
#include "font8x16.h"
#include "platform.h"
#include "../engine/upscale.h"
#include "../engine/packs.h"
#ifdef __ANDROID__
#include "android_touch.h"
#endif


/* ---------------- the games (engine/games.c) ---------------- */
typedef struct {
    const GameModule *m;
    char dir[1024];                     /* where its files were found, "" if not */
} Game;

static char data_dir[1024];             /* settings, saves, the log (data_find) */
static int data_portable;

static Game games[] = { { &mm1_module, "" }, { &mm3_module, "" } };
#define NGAMES (int)(sizeof games / sizeof games[0])

#define file_exists eng_file_exists
#define dir_exists eng_dir_exists

/* a folder holds a game if its EXE is there (any letter case the file system gives us) */
static int try_dir(Game *g, const char *dir)
{
    if (strlen(dir) >= sizeof g->dir || !eng_game_in(g->m, dir)) return 0;
    memcpy(g->dir, dir, strlen(dir) + 1);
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
        /* gamefiles/<id> next to the program, in the current folder, above it, in the data
           folder (when it is not next to the program); Android: <id> in the app's files.
           Folder names in any letter case (GameFiles/MM1 as well) */
        const char *roots[] = { base ? base : ".", ".", "..", data_dir, own, ext };
        for (int r = 0; r < 6 && !found; r++) {
            if (!roots[r][0]) continue;
            char gf[1100], d[1100];
            if (r >= 4) found = eng_path_find(roots[r], g->m->id, d, sizeof d) && try_dir(g, d);
            else found = eng_path_find(roots[r], "gamefiles", gf, sizeof gf)
                      && eng_path_find(gf, g->m->id, d, sizeof d) && try_dir(g, d);
        }
        if (found) SDL_Log("%s: %s", g->m->id, g->dir);
    }
    SDL_free(base);
}

#ifdef __ANDROID__
/* ---------------- Android: the game data ----------------
 * LauncherActivity.java (the app's start: descore's picker) copies the games from a folder the
 * player picks to the app's own files/mm1 and files/mm3, and starts one ("mm1" or "mm3" as our
 * argument). "Game data..." on the game list opens it again (folder_pick); when it comes back,
 * MainActivity.java tells us with nativeGameFolderStatus (the game list then looks for the games
 * again), and with nativeRequestGame if Play was pressed there. Both from the UI thread. */
#include <jni.h>
static SDL_SpinLock folder_lock;
static int folder_busy, folder_done;
static char folder_msg[80];
static char folder_game[8];             /* a game to start once the games are looked for again */

JNIEXPORT void JNICALL Java_io_github_mmdosduo_MainActivity_nativeRequestGame(JNIEnv *env, jclass cls, jstring id)
{
    (void)cls;
    const char *s = id ? (*env)->GetStringUTFChars(env, id, NULL) : NULL;
    SDL_AtomicLock(&folder_lock);
    snprintf(folder_game, sizeof folder_game, "%s", s ? s : "");
    folder_done = 1;
    SDL_AtomicUnlock(&folder_lock);
    if (s) (*env)->ReleaseStringUTFChars(env, id, s);
}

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

/* back from the launcher: look for the games again; 1 if it did. game: the one to start ("" none) */
static int folder_poll(int argc, char **argv, char *game, size_t n)
{
    SDL_AtomicLock(&folder_lock);
    int done = folder_done;
    folder_done = 0;
    snprintf(game, n, "%s", folder_game);
    folder_game[0] = 0;
    SDL_AtomicUnlock(&folder_lock);
    if (done) find_games(argc, argv);
    return done;
}
#endif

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

/* ---------------- test scripts: "<frame> down|up|tap <key>" ----------------
 * a key by name or as its scancode (0x43: F9); key "menu" opens (or closes) the settings at that
 * frame, whatever the action; "<frame> host save|load|restart|back" does what F5, F7, F3 and a
 * step of rewind do (once each: the frame can come again after it). "<frame> poke|pokew <offset>
 * <value>" (hex, the data segment) only with --pokes, as the rig does them */
typedef struct { long frame; uint8_t code; } ScriptEv;
#define SCRIPT_MENU 0xFF
enum { SCRIPT_SAVE = 0xF0, SCRIPT_LOAD, SCRIPT_RESTART, SCRIPT_BACK };
static ScriptEv script[1024];
static int nscript;
typedef struct { long frame; uint16_t off, val; int word; } ScriptPoke;
static ScriptPoke pokes[256];
static int npokes, pokes_on;
static int fast;                        /* --fast (tests): no waiting for the next frame's time */

static void load_script(const char *path)
{
    static const struct { const char *name; uint8_t sc; } names[] = {
        {"esc",1},{"enter",28},{"space",57},{"j",36},{"up",72},{"left",75},{"right",77},{"down",80},
        {"f1",59},{"f2",60},{"y",21},{"n",49},{"p",25},{NULL,0}
    };
    FILE *f = eng_fopen(path, "r");
    char line[256];
    if (!f) { perror(path); return; }
    while (fgets(line, sizeof line, f) && nscript < 1020) {
        long fr; char act[16], key[32];
        if (line[0] == '#' || sscanf(line, "%ld %15s %31s", &fr, act, key) != 3) continue;
        unsigned po, pv;
        if (!strncmp(act, "poke", 4) && sscanf(line, "%ld %15s %x %x", &fr, act, &po, &pv) == 4) {
            if (npokes < (int)(sizeof pokes / sizeof pokes[0]))
                pokes[npokes++] = (ScriptPoke){ fr, (uint16_t)po, (uint16_t)pv, !strcmp(act, "pokew") };
            continue;
        }
        int sc = 0;
        for (int i = 0; names[i].name; i++) if (!strcmp(names[i].name, key)) sc = names[i].sc;
        if (key[0] == '0' && key[1] == 'x') sc = (int)strtol(key + 2, NULL, 16) & 0x7F;  /* any scancode */
        if (!strcmp(key, "menu")) { script[nscript++] = (ScriptEv){ fr, SCRIPT_MENU }; continue; }
        if (!strcmp(act, "host")) {
            static const char *const host[] = { "save", "load", "restart", "back" };
            for (int i = 0; i < 4; i++) if (!strcmp(key, host[i])) script[nscript++] = (ScriptEv){ fr, (uint8_t)(SCRIPT_SAVE + i) };
            continue;
        }
        if (!sc) continue;
        if (!strcmp(act, "tap")) { script[nscript++] = (ScriptEv){ fr, (uint8_t)sc }; script[nscript++] = (ScriptEv){ fr + 8, (uint8_t)(sc | 0x80) }; }
        else script[nscript++] = (ScriptEv){ fr, (uint8_t)(!strcmp(act, "down") ? sc : sc | 0x80) };
    }
    fclose(f);
}

/* ---------------- gamepad: pressed buttons become key presses ---------------- */
/* the game's controls, each as the key the games know: Weapon is Tab, which the games do not use;
   the client's game code takes it as the next weapon (and the gamepad's right shoulder sends it) */
enum { PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_JUMP, PAD_FIRE, PAD_START, PAD_BACK, PAD_WEAPON, PAD_N };
static const uint8_t pad_key[PAD_N] = { 72, 80, 75, 77, 36, 57, 28, 1, 15 };
static int pad_held[PAD_N];
static int key_held[PAD_N];             /* the same controls held on the keyboard */
static uint8_t sc_down[128];            /* the scancodes the game has seen go down and not up */
static SDL_GameController *pad;
/* which buttons do what: up to 3 each (SDL_CONTROLLER_BUTTON_INVALID = none) */
static int pad_btn[PAD_N][3] = {
    { SDL_CONTROLLER_BUTTON_DPAD_UP, -1, -1 }, { SDL_CONTROLLER_BUTTON_DPAD_DOWN, -1, -1 },
    { SDL_CONTROLLER_BUTTON_DPAD_LEFT, -1, -1 }, { SDL_CONTROLLER_BUTTON_DPAD_RIGHT, -1, -1 },
    { SDL_CONTROLLER_BUTTON_A, -1, -1 }, { SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_X, -1 },
    { SDL_CONTROLLER_BUTTON_START, -1, -1 }, { SDL_CONTROLLER_BUTTON_Y, -1, -1 },
    { SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, -1, -1 },
};
static int pad_pressed(int b)
{
    for (int k = 0; k < 3; k++)
        if (pad_btn[b][k] >= 0 && SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)pad_btn[b][k])) return 1;
    return 0;
}

/* a button no control of the game uses ([pad]): free for the save states */
static int pad_free_button(int btn)
{
    for (int b = 0; b < PAD_N; b++)
        for (int k = 0; k < 3; k++) if (pad_btn[b][k] == btn) return 0;
    return 1;
}

/* the first keys of a run in the log, with their frames: what reached the game, for a report */
#define KEY_LOG_MAX 200
static int key_logged;
static void key_log(const char *from, uint8_t code)
{
    if (key_logged > KEY_LOG_MAX) return;
    if (key_logged++ == KEY_LOG_MAX) { SDL_Log("keys: more, not logged"); return; }
    SDL_Log("key %02X %s, frame %lu", code, from, (unsigned long)eng_clock_frame());
}

static void pad_set(int b, int down)
{
    if (pad_held[b] == down) return;
    key_log("pad", down ? pad_key[b] : pad_key[b] | 0x80);
    pad_held[b] = down;
    eng_key(down ? pad_key[b] : pad_key[b] | 0x80);
    sc_down[pad_key[b]] = (uint8_t)down;
}

/* the PC joystick follows the gamepad and the keyboard, so the games' Joystick ON setting
   works with either: button 1 fires, button 2 jumps */
static void joystick_update(void)
{
    int h[PAD_N];
    for (int b = 0; b < PAD_N; b++) h[b] = pad_held[b] || key_held[b];
    eng_joystick(h[PAD_RIGHT] - h[PAD_LEFT], h[PAD_DOWN] - h[PAD_UP], h[PAD_FIRE], h[PAD_JUMP]);
}

static void key_track(uint8_t code)
{
    for (int b = 0; b < PAD_N; b++) if ((code & 0x7F) == pad_key[b]) key_held[b] = !(code & 0x80);
}

static int touch_held[PAD_N];           /* the on-screen controls */

/* a key press or release for the game, from the keyboard or a script */
static int slow_key;

static void game_key(uint8_t code)
{
    if (code == 0x3B || code == 0x3C) slow_key = 30;    /* F1, F2: the slowdown, changed in the next frames */
    key_log("key", code);
    eng_key(code);
    key_track(code);
    sc_down[code & 0x7F] = !(code & 0x80);
}

/* the settings open: the game lets go of everything held */
static void release_all(void)
{
    for (int c = 1; c < 128; c++) if (sc_down[c]) eng_key((uint8_t)(c | 0x80));
    memset(sc_down, 0, sizeof sc_down);
    memset(pad_held, 0, sizeof pad_held);
    memset(key_held, 0, sizeof key_held);
    memset(touch_held, 0, sizeof touch_held);
    joystick_update();
}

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
#ifdef __ANDROID__
    atouch_held(touch_held, PAD_N);     /* the touch controls (android_touch.c) */
    if (smenu_is_open()) memset(touch_held, 0, sizeof touch_held);
#endif
    for (int b = 0; b < PAD_N; b++) pad_set(b, want[b] || touch_held[b]);
    joystick_update();
}

static void pad_open(void)
{
    if (pad) return;
    for (int i = 0; i < SDL_NumJoysticks(); i++)
        if (SDL_IsGameController(i) && (pad = SDL_GameControllerOpen(i)) != NULL) {
            SDL_Log("gamepad: %s", SDL_GameControllerName(pad) ? SDL_GameControllerName(pad) : "(no name)");
            return;
        }
}

/* ---------------- options: mmdos-duo.ini ----------------
 *
 *   [keys]            extra keys for the game's controls, by SDL key name
 *   jump = Z          (J still works too; up, down, left, right, jump, fire, enter, esc)
 *   fire = X
 *   [pad]             gamepad buttons, by SDL name (a b x y back start leftshoulder ...), up to 3
 *   jump = a
 *   fire = b, x
 *   [video]           (the settings menu writes these)
 *   display = default default (4:3 or square pixels, as aspect says), stretch or integer
 *   aspect = 4:3      4:3 as on a monitor of the time, or 1:1 for square pixels
 *   integer = 0       1 = scale by whole numbers only (the same as display = integer)
 *   fullscreen = 0
 *   filter = off      off, lcd, crt, crt-curved, scanlines, xbr (needs OpenGL)
 *   color = default   default, vivid, warm, cool, cinematic, muted
 *   brightness = 100  50 to 150
 *   opengl = 1        0 = the plain SDL_Renderer picture (no screen filters)
 *   renderer = original   enhanced = the picture rebuilt from the game's tiles and sprites
 *                     (engine/scene.c; screens it cannot rebuild stay Original). With it:
 *   smooth = 0        1 = the camera and the sprites at 1-pixel steps
 *   widescreen = 0    1 = 16:9, the map drawn beyond the original view at the sides (dimmed);
 *                     2 = Wide: the play area as wide (enemies wake, shots go and things
 *                     count as on the screen at the wider edges): changes play. Boss rooms
 *                     keep the original range (dimmed sides there)
 *   side_dim = 50     the sides' brightness, percent (0 to 100)
 *   hud = default     edge = the energy bars at the widescreen's edge
 *   card_colors = own own = the colours of the card the game runs on, ega = EGA's
 *   interpolate = 0   1 = drawn at the monitor's refresh (vsync), the camera and the sprites
 *                     between the game's last two frames (needs a display over 60 Hz)
 *   refresh = 0       the display's refresh for that, Hz (0: as SDL reports it)
 *   upscale = 1       2, 3 or 4: the picture made that many times bigger, each layer scaled
 *                     on its own (sharper sprites and tiles):
 *   upscale_sprites = scalenx   scalenx (Scale2x / Scale3x) or nearest
 *   upscale_tiles = scalenx
 *   packs = 0         1 = replacement images by hash from packs/<game>/ (README, "Replacement
 *                     packs"; packs_folder = another folder than packs/)
 *   pack_dump = 0     1 = write each image on the screen to packs/<game>/dump/<hash>.png
 *   [sound]
 *   volume = 10       0 to 100
 *   speaker = 0       1 = a small speaker's gentle low pass
 *   soft = 0          1 = the square rounded toward a warmer wave
 *   stereo = 0        1 = stereo width (chorus)
 *   reverb = off      off, low, medium, high
 *   bass = 0          1 = bass boost
 *   bandlimit = 1     0 = the plain square, edges on whole samples (as before)
 *   vol_shots = 100   the volume of each kind of sound, 0 to 100: shots, hits, blasts, items,
 *                     menus, other (engine/games.c)
 *   music = 0         1 = custom music: the tracks [music] maps
 *   music_volume = 70
 *   music_duck = 100  the music's level while an effect sounds, percent (100: no ducking)
 *   music_mute_jingles = 0   1 = the game's jingles (death, boss beaten) silent under a track
 *   music_fade = 1000 the fade between tracks, ms
 *   enhanced = 0      1 = the Enhanced sound path: the game's sounds played on voices
 *   channels = 1      voices, 1 to 8: a new sound takes a free one instead of cutting the last
 *   instruments = 0   1 = each kind of sound its instrument, with envelopes:
 *   inst_shots = pulse25   square, pulse25, pulse12, triangle, soft (also inst_hits, ...;
 *                     defaults: shots pulse25, hits square, blasts square, items triangle,
 *                     menus pulse12, other soft)
 *   chorus = 0        1 = a detuned second oscillator on each voice
 *   positional = 0    1 = sounds panned by where their source is on the screen
 *   [music]           tracks for the screens (README, "Custom music"; engine/context.c)
 *   folder = music    where the tracks are (default: music/ next to the program, in the
 *                     current folder or in gamefiles/)
 *   mm3.stage.sewer = sewer.ogg@12.5
 */
static uint8_t key_map[SDL_NUM_SCANCODES];      /* SDL key -> game scancode, 0 = the usual */
static int pad_back_free = 1;           /* Back opens the settings unless [pad] gives it a control */

#define CFG_DEFAULTS { \
    .display = DISPLAY_DEFAULT, .square = 0, .fullscreen = 0, .filter = FILTER_OFF, .look = LOOK_DEFAULT, \
    .brightness = 100, .opengl = 1, \
    .volume = 10, .speaker = 0, .soft = 0, .stereo = 0, .reverb = REVERB_OFF, .bass = 0, .bandlimit = 1, \
    .kind_volume = { 100, 100, 100, 100, 100, 100 }, \
    .music = 0, .music_volume = 70, .music_duck = 100, .music_mute_jingles = 0, .music_fade_ms = 1000, \
    .enhanced = 0, .channels = 1, .instruments = 0, \
    .inst = { ENG_INST_PULSE25, ENG_INST_SQUARE, ENG_INST_SQUARE, ENG_INST_TRIANGLE, ENG_INST_PULSE12, ENG_INST_SOFT }, \
    .chorus = 0, .positional = 0, \
    .renderer = 0, .smooth = 0, .wide = WIDE_OFF, .hud_edge = 0, .side_dim = 50, .card_colors = 0, \
    .interp = 0, .upscale = 1, .up_sprites = ENG_UPSCALE_SCALENX, .up_tiles = ENG_UPSCALE_SCALENX, \
    .packs = 0, .pack_dump = 0, \
    .rewind = 0, .rewind_seconds = 30, .show_fps = 0, .slowdown = 0, .god = 0, \
    .touch_mode = 0, .touch_size = 2, .touch_opacity = 30, \
}
const ClientSettings cfg_defaults = CFG_DEFAULTS;
ClientSettings cfg_now = CFG_DEFAULTS;
static ClientSettings cfg_ini, cfg_cli;  /* as the ini left them, and the command line */
const char *const cfg_filter_names[FILTER_COUNT] = { "Off", "LCD", "CRT", "CRT curved", "Scanlines", "Smooth (xBR)" };
const char *const cfg_look_names[LOOK_COUNT] = { "Default", "Vivid", "Warm", "Cool", "Cinematic", "Muted" };
const char *const cfg_display_names[DISPLAY_COUNT] = { "Default", "Stretch", "Integer" };
const char *const cfg_reverb_names[REVERB_COUNT] = { "Off", "Low", "Medium", "High" };
/* their names in the ini */
static const char *const cfg_filter_keys[FILTER_COUNT] = { "off", "lcd", "crt", "crt-curved", "scanlines", "xbr" };
static const char *const cfg_look_keys[LOOK_COUNT] = { "default", "vivid", "warm", "cool", "cinematic", "muted" };
static const char *const cfg_display_keys[DISPLAY_COUNT] = { "default", "stretch", "integer" };
static const char *const cfg_reverb_keys[REVERB_COUNT] = { "off", "low", "medium", "high" };
static const char *const cfg_upscale_keys[ENG_UPSCALE_COUNT] = { "nearest", "scalenx" };
const char *const cfg_upscale_names[ENG_UPSCALE_COUNT] = { "Nearest", "Scale2x/3x" };
/* the touch controls (Android, android_touch.h): Auto hides them while a gamepad is in use */
const char *const cfg_touch_names[3] = { "Auto (gamepad hides)", "Always", "Off" };
static const char *const cfg_touch_keys[3] = { "auto", "always", "off" };
/* descore's size steps (descore_touch.c) */
const char *const cfg_touch_sizes[9] = { "90%", "95%", "100%", "110%", "120%", "135%", "150%", "165%", "180%" };
static int refresh_hz;                  /* [video] refresh: the display's, 0 as SDL says */
static char packs_dir[1024];            /* [video] packs_folder, "" if not given */
static char cfg_path[1100];             /* the ini read, and written by the settings menu */
static char music_dir[1024];            /* [music] folder, "" if not given */
static char music_lines[256][2][300];   /* [music] key = value */
static int n_music_lines;

static char *trim(char *t)
{
    while (*t == ' ' || *t == '\t') t++;
    char *e = t + strlen(t);
    while (e > t && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) *--e = 0;
    return t;
}

/* a comment after a value (" ; ..." or " # ...") cut off */
static char *uncomment(char *v)
{
    for (char *c = v; *c; c++)
        if ((*c == ';' || *c == '#') && c > v && (c[-1] == ' ' || c[-1] == '\t')) { *c = 0; return trim(v); }
    return v;
}


/* ---------------- bindings: the settings menu's Controls page (menu.c) ---------------- */
static const int pad_btn_default[PAD_N][3] = {
    { SDL_CONTROLLER_BUTTON_DPAD_UP, -1, -1 }, { SDL_CONTROLLER_BUTTON_DPAD_DOWN, -1, -1 },
    { SDL_CONTROLLER_BUTTON_DPAD_LEFT, -1, -1 }, { SDL_CONTROLLER_BUTTON_DPAD_RIGHT, -1, -1 },
    { SDL_CONTROLLER_BUTTON_A, -1, -1 }, { SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_X, -1 },
    { SDL_CONTROLLER_BUTTON_START, -1, -1 }, { SDL_CONTROLLER_BUTTON_Y, -1, -1 },
    { SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, -1, -1 },
};
static const char *const control_keys[PAD_N] = { "up", "down", "left", "right", "jump", "fire", "enter", "esc", "weapon" };
static int bind_wait = -1;              /* the control waiting for a key or button, -1 none */
static int bind_dirty;                  /* [keys] and [pad] to be written by cfg_save */

static void bind_back_check(void)
{
    pad_back_free = 1;
    for (int c = 0; c < PAD_N; c++)
        for (int n = 0; n < 3; n++) if (pad_btn[c][n] == SDL_CONTROLLER_BUTTON_BACK) pad_back_free = 0;
}

const char *bind_name(int c)
{
    static const char *const n[PAD_N] = { "Up", "Down", "Left", "Right", "Jump", "Fire", "Enter", "Esc", "Weapon" };
    return c >= 0 && c < PAD_N ? n[c] : "";
}

/* what works a control now: its keys (the extra ones first), then its buttons */
void bind_describe(int c, char *out, int n)
{
    int len = 0, keys = 0, btns = 0;
    out[0] = 0;
    if (c < 0 || c >= PAD_N) return;
    for (int pass = 0; pass < 2; pass++)
        for (int s = 1; s < SDL_NUM_SCANCODES && keys < 2; s++) {
            if ((pass == 0) != (key_map[s] != 0)) continue;
            if ((key_map[s] ? key_map[s] : pc_scancode((SDL_Scancode)s)) != pad_key[c]) continue;
            if (!key_map[s] && (s == SDL_SCANCODE_KP_ENTER || (s >= SDL_SCANCODE_KP_1 && s <= SDL_SCANCODE_KP_8))) continue;
            len += snprintf(out + len, n - len, "%s%s", keys++ ? "," : "", SDL_GetScancodeName((SDL_Scancode)s));
            if (len >= n) return;
        }
    len += snprintf(out + len, n - len, "%s", keys ? " / " : "- / ");
    for (int k = 0; k < 3 && len < n; k++)
        if (pad_btn[c][k] >= 0) {
            const char *b = SDL_GameControllerGetStringForButton((SDL_GameControllerButton)pad_btn[c][k]);
            len += snprintf(out + len, n - len, "%s%s", btns++ ? "," : "", b ? b : "?");
        }
    if (!btns && len < n) snprintf(out + len, n - len, "-");
}

/* held right now on the keyboard or the gamepad (the Controls page shows it, to try them) */
int bind_held(int c)
{
    if (c < 0 || c >= PAD_N) return 0;
    const Uint8 *now = SDL_GetKeyboardState(NULL);
    for (int s = 1; s < SDL_NUM_SCANCODES; s++)
        if (now[s] && (key_map[s] ? key_map[s] : pc_scancode((SDL_Scancode)s)) == pad_key[c]) return 1;
    if (!pad) return 0;
    if (pad_pressed(c)) return 1;
    int x = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
    int y = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
    return (c == PAD_UP && y < -12000) || (c == PAD_DOWN && y > 12000) ||
           (c == PAD_LEFT && x < -12000) || (c == PAD_RIGHT && x > 12000);
}

/* the gamepad in use (the first SDL knows as one), or "none" */
const char *bind_pad_name(void)
{
    const char *n = pad ? SDL_GameControllerName(pad) : NULL;
    return pad ? (n ? n : "(no name)") : "none";
}

void bind_start(int c) { bind_wait = c >= 0 && c < PAD_N ? c : -1; }
int bind_waiting(void) { return bind_wait; }
int bind_unsaved(void) { return bind_dirty; }

/* the key pressed works the control waiting: its one extra key (the game's own key stays) */
static void bind_key(SDL_Scancode s)
{
    int c = bind_wait;
    bind_wait = -1;
    if (c < 0 || s <= 0 || s >= SDL_NUM_SCANCODES) return;
    for (int k = 0; k < SDL_NUM_SCANCODES; k++) if (key_map[k] == pad_key[c]) key_map[k] = 0;
    key_map[s] = pc_scancode(s) == pad_key[c] ? 0 : pad_key[c];
    bind_dirty = 1;
}

/* the button pressed works the control waiting, and no other control */
static void bind_button(int b)
{
    int c = bind_wait;
    bind_wait = -1;
    if (c < 0 || b < 0) return;
    for (int o = 0; o < PAD_N; o++)
        for (int k = 0; k < 3; k++) if (pad_btn[o][k] == b) pad_btn[o][k] = -1;
    pad_btn[c][0] = b; pad_btn[c][1] = pad_btn[c][2] = -1;
    bind_back_check();
    bind_dirty = 1;
}

/* the control's extra key gone (the game's own key stays) */
void bind_clear_key(int c)
{
    if (c < 0 || c >= PAD_N) return;
    for (int k = 0; k < SDL_NUM_SCANCODES; k++) if (key_map[k] == pad_key[c]) { key_map[k] = 0; bind_dirty = 1; }
}

void bind_reset(void)
{
    memset(key_map, 0, sizeof key_map);
    memcpy(pad_btn, pad_btn_default, sizeof pad_btn);
    bind_back_check();
    bind_wait = -1;
    bind_dirty = 1;
}

/* the bindings as [keys] (pads = 0) or [pad] lines */
static void bind_write(FILE *o, int pads)
{
    for (int c = 0; c < PAD_N; c++) {
        if (!pads) {
            for (int s = 1; s < SDL_NUM_SCANCODES; s++)
                if (key_map[s] == pad_key[c]) fprintf(o, "%s = %s\n", control_keys[c], SDL_GetScancodeName((SDL_Scancode)s));
            continue;
        }
        char v[64] = "";
        for (int k = 0; k < 3; k++) {
            const char *b = pad_btn[c][k] >= 0 ? SDL_GameControllerGetStringForButton((SDL_GameControllerButton)pad_btn[c][k]) : NULL;
            if (b) snprintf(v + strlen(v), sizeof v - strlen(v), "%s%s", v[0] ? ", " : "", b);
        }
        fprintf(o, "%s = %s\n", control_keys[c], v[0] ? v : "none");
    }
}

static int control_index(const char *name)
{
    for (int i = 0; i < PAD_N; i++) if (!SDL_strcasecmp(control_keys[i], name)) return i;
    return -1;
}

/* a name from the list (any case) or its number; def if neither */
static int cfg_pick(const char *v, const char *const *keys, int n, int def)
{
    for (int i = 0; i < n; i++) if (!SDL_strcasecmp(v, keys[i])) return i;
    if (*v >= '0' && *v <= '9') { int i = atoi(v); return i < n ? i : def; }
    return def;
}

static int cfg_clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ---------------- the data folder: settings, saves, the log ----------------
 * Portable (the default): next to the program, when portable.txt or mmdos-duo.ini is there
 * (the builds put portable.txt there), else in the current folder when one of them is there.
 * Without either: the user's own folder for programs' data (Windows %APPDATA%\mmdos-duo,
 * Linux ~/.local/share/mmdos-duo), for a program kept where it cannot write (an AppImage,
 * Program Files). --ini FILE: that file, and its folder for the rest. Android: the app's files. */

/* the folder without a separator at its end ("." for none) */
static void dir_clean(char *d, size_t n, const char *from)
{
    snprintf(d, n, "%s", from && from[0] ? from : ".");
    size_t len = strlen(d);
    while (len > 1 && (d[len - 1] == '/' || d[len - 1] == '\\') && !(len == 3 && d[1] == ':')) d[--len] = 0;
}

static int dir_marked(const char *d)
{
    char p[1100];
    snprintf(p, sizeof p, "%s/portable.txt", d);
    if (file_exists(p)) return 1;
    snprintf(p, sizeof p, "%s/mmdos-duo.ini", d);
    return file_exists(p);
}

static void data_find(const char *given)
{
    if (given) {
        snprintf(cfg_path, sizeof cfg_path, "%s", given);
        char d[1024];
        eng_path_dir(given, d, sizeof d);
        dir_clean(data_dir, sizeof data_dir, d);
        data_portable = 1;
        return;
    }
#ifdef __ANDROID__
    dir_clean(data_dir, sizeof data_dir, SDL_AndroidGetInternalStoragePath());
#else
    char *base = SDL_GetBasePath();
    char b[1024];
    dir_clean(b, sizeof b, base);
    SDL_free(base);
    data_portable = 1;
    if (dir_marked(b)) snprintf(data_dir, sizeof data_dir, "%s", b);
    else if (dir_marked(".")) snprintf(data_dir, sizeof data_dir, ".");
    else {
        char *pref = SDL_GetPrefPath("", "mmdos-duo");
        data_portable = pref == NULL;
        dir_clean(data_dir, sizeof data_dir, pref ? pref : b);
        SDL_free(pref);
    }
#endif
    snprintf(cfg_path, sizeof cfg_path, "%s/mmdos-duo.ini", data_dir);
}

/* a path from the ini or the command line: as it is if absolute, else in the data folder */
static void data_path(const char *p, char *out, size_t n)
{
    if (eng_path_absolute(p)) snprintf(out, n, "%s", p);
    else snprintf(out, n, "%s/%s", data_dir, p);
}

/* a folder of ours (music, packs) in any letter case: in the data folder, next to the program,
   in the current folder, in gamefiles/ in those, or above the current folder. Not there: in the
   data folder (Android: the app's files) */
static void folder_find(const char *name, char *out, size_t n)
{
#ifdef __ANDROID__
    snprintf(out, n, "%s/%s", data_dir, name);
#else
    char *base = SDL_GetBasePath();
    char b[1024];
    dir_clean(b, sizeof b, base);
    SDL_free(base);
    const char *roots[] = { data_dir, b, "." };
    for (int r = 0; r < 3; r++)
        if (eng_path_find(roots[r], name, out, n) && eng_dir_exists(out)) return;
    for (int r = 0; r < 3; r++) {
        char gf[1100];
        if (eng_path_find(roots[r], "gamefiles", gf, sizeof gf) && eng_path_find(gf, name, out, n) && eng_dir_exists(out)) return;
    }
    if (eng_path_find("..", name, out, n) && eng_dir_exists(out)) return;
    snprintf(out, n, "%s/%s", data_dir, name);
#endif
}

/* the log: mmdos-duo.log in the data folder (--log FILE elsewhere, --log none for none), each
   line written straight away so a crash keeps it; SDL_Log's own output (the console, Android's
   logcat) as well */
static FILE *log_file;
static char log_path[1100];
static SDL_LogOutputFunction log_prev;
static void *log_prev_data;

static void log_out(void *ud, int cat, SDL_LogPriority pri, const char *msg)
{
    (void)ud;
    if (log_file) {
        fprintf(log_file, "[%8.3f] %s\n", SDL_GetTicks() / 1000.0, msg);
        fflush(log_file);
    }
    if (log_prev) log_prev(log_prev_data, cat, pri, msg);
}

static void on_crash(int sig)
{
    if (log_file) { fprintf(log_file, "crashed (signal %d)\n", sig); fflush(log_file); }
    signal(sig, SIG_DFL);
    raise(sig);
}

static void log_open(const char *given)
{
    if (given && !strcmp(given, "none")) return;
    if (given) snprintf(log_path, sizeof log_path, "%s", given);
    else {
#ifdef __ANDROID__
        /* Android/data/<package>/files: reachable over USB or with a file manager */
        const char *e = SDL_AndroidGetExternalStoragePath();
        snprintf(log_path, sizeof log_path, "%s/mmdos-duo.log", e ? e : data_dir);
#else
        snprintf(log_path, sizeof log_path, "%s/mmdos-duo.log", data_dir);
#endif
    }
    log_file = eng_fopen(log_path, "w");
    if (!log_file) log_path[0] = 0;
    SDL_LogGetOutputFunction(&log_prev, &log_prev_data);
    SDL_LogSetOutputFunction(log_out, NULL);
    signal(SIGSEGV, on_crash);
    signal(SIGFPE, on_crash);
    signal(SIGILL, on_crash);
    signal(SIGABRT, on_crash);
}

static long max_frames_cli;             /* --frames given: tests, no message boxes */

/* an error the player must see: in the log, and in a box (a Windows program has no console) */
static void fatal(const char *what, const char *detail)
{
    char m[1400];
    snprintf(m, sizeof m, "%s: %s", what, detail ? detail : "");
    SDL_Log("%s", m);
    if (max_frames_cli) return;
    if (log_path[0]) snprintf(m + strlen(m), sizeof m - strlen(m), "\n\nMore in %s", log_path);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "mmdos-duo", m, NULL);
}

/* one setting, from the ini or the command line */
static int cfg_display_set;             /* [video] display given: the old integer = 1 is not used */

static void cfg_apply(const char *sect, const char *k, char *v)
{
    if (!SDL_strcasecmp(sect, "keys")) {
        int c = control_index(k);
        SDL_Scancode sc = SDL_GetScancodeFromName(v);
        if (c >= 0 && sc != SDL_SCANCODE_UNKNOWN) key_map[sc] = pad_key[c];
    } else if (!SDL_strcasecmp(sect, "pad")) {
        int c = control_index(k), n = 0;
        if (c < 0) return;
        if (!SDL_strcasecmp(v, "none")) { pad_btn[c][0] = pad_btn[c][1] = pad_btn[c][2] = -1; return; }
        for (char *tok = strtok(v, ", "); tok && n < 3; tok = strtok(NULL, ", ")) {
            SDL_GameControllerButton b = SDL_GameControllerGetButtonFromString(tok);
            if (b != SDL_CONTROLLER_BUTTON_INVALID) pad_btn[c][n++] = b;
        }
        if (n) while (n < 3) pad_btn[c][n++] = -1;
    } else if (!SDL_strcasecmp(sect, "video")) {
        ClientSettings *s = &cfg_now;
        if (!SDL_strcasecmp(k, "aspect")) s->square = !strcmp(v, "1:1");
        if (!SDL_strcasecmp(k, "integer") && !cfg_display_set && atoi(v)) s->display = DISPLAY_INTEGER;
        if (!SDL_strcasecmp(k, "display")) { s->display = cfg_pick(v, cfg_display_keys, DISPLAY_COUNT, 0); cfg_display_set = 1; }
        if (!SDL_strcasecmp(k, "fullscreen")) s->fullscreen = atoi(v) != 0;
        if (!SDL_strcasecmp(k, "filter")) s->filter = cfg_pick(v, cfg_filter_keys, FILTER_COUNT, 0);
        if (!SDL_strcasecmp(k, "color")) s->look = cfg_pick(v, cfg_look_keys, LOOK_COUNT, 0);
        if (!SDL_strcasecmp(k, "brightness")) s->brightness = cfg_clamp(atoi(v), 50, 150);
        if (!SDL_strcasecmp(k, "opengl")) s->opengl = atoi(v) != 0;
        if (!SDL_strcasecmp(k, "renderer")) s->renderer = !SDL_strcasecmp(v, "enhanced");
        if (!SDL_strcasecmp(k, "smooth")) s->smooth = atoi(v) != 0;
        if (!SDL_strcasecmp(k, "show_fps")) s->show_fps = atoi(v) != 0;
        if (!SDL_strcasecmp(k, "widescreen"))
            s->wide = !SDL_strcasecmp(v, "wide") ? WIDE_PLAY : !SDL_strcasecmp(v, "dimmed") ? WIDE_DIMMED : cfg_clamp(atoi(v), 0, WIDE_COUNT - 1);
        if (!SDL_strcasecmp(k, "hud")) s->hud_edge = !SDL_strcasecmp(v, "edge");
        if (!SDL_strcasecmp(k, "side_dim")) s->side_dim = cfg_clamp(atoi(v), 0, 100);
        if (!SDL_strcasecmp(k, "card_colors")) s->card_colors = !SDL_strcasecmp(v, "ega");
        if (!SDL_strcasecmp(k, "interpolate")) s->interp = atoi(v) != 0;
        if (!SDL_strcasecmp(k, "refresh")) refresh_hz = cfg_clamp(atoi(v), 0, 1000);
        if (!SDL_strcasecmp(k, "upscale")) s->upscale = cfg_clamp(atoi(v), 1, ENG_UPSCALE_MAX);
        if (!SDL_strcasecmp(k, "upscale_sprites")) s->up_sprites = cfg_pick(v, cfg_upscale_keys, ENG_UPSCALE_COUNT, s->up_sprites);
        if (!SDL_strcasecmp(k, "upscale_tiles")) s->up_tiles = cfg_pick(v, cfg_upscale_keys, ENG_UPSCALE_COUNT, s->up_tiles);
        if (!SDL_strcasecmp(k, "packs")) s->packs = atoi(v) != 0;
        if (!SDL_strcasecmp(k, "pack_dump")) s->pack_dump = atoi(v) != 0;
        if (!SDL_strcasecmp(k, "packs_folder")) snprintf(packs_dir, sizeof packs_dir, "%s", v);
    } else if (!SDL_strcasecmp(sect, "sound")) {
        ClientSettings *s = &cfg_now;
        if (!SDL_strcasecmp(k, "volume")) s->volume = cfg_clamp(atoi(v), 0, 100);
        if (!SDL_strcasecmp(k, "speaker")) s->speaker = atoi(v) != 0;
        if (!SDL_strcasecmp(k, "soft")) s->soft = atoi(v) != 0;
        if (!SDL_strcasecmp(k, "stereo")) s->stereo = atoi(v) != 0;
        if (!SDL_strcasecmp(k, "reverb")) s->reverb = cfg_pick(v, cfg_reverb_keys, REVERB_COUNT, 0);
        if (!SDL_strcasecmp(k, "bass")) s->bass = atoi(v) != 0;
        if (!SDL_strcasecmp(k, "bandlimit")) s->bandlimit = atoi(v) != 0;
        for (int i = 0; i < ENG_KINDS; i++) {
            char name[32];
            snprintf(name, sizeof name, "vol_%s", eng_kind_keys[i]);
            if (!SDL_strcasecmp(k, name)) s->kind_volume[i] = cfg_clamp(atoi(v), 0, 100);
        }
        if (!SDL_strcasecmp(k, "music")) s->music = atoi(v) != 0;
        if (!SDL_strcasecmp(k, "music_volume")) s->music_volume = cfg_clamp(atoi(v), 0, 100);
        if (!SDL_strcasecmp(k, "music_duck")) s->music_duck = cfg_clamp(atoi(v), 0, 100);
        if (!SDL_strcasecmp(k, "music_mute_jingles")) s->music_mute_jingles = atoi(v) != 0;
        if (!SDL_strcasecmp(k, "music_fade")) s->music_fade_ms = cfg_clamp(atoi(v), 0, 10000);
        if (!SDL_strcasecmp(k, "enhanced")) s->enhanced = atoi(v) != 0;
        if (!SDL_strcasecmp(k, "channels")) s->channels = cfg_clamp(atoi(v), 1, ENG_MAX_CHANNELS);
        if (!SDL_strcasecmp(k, "instruments")) s->instruments = atoi(v) != 0;
        for (int i = 0; i < ENG_KINDS; i++) {
            char name[32];
            snprintf(name, sizeof name, "inst_%s", eng_kind_keys[i]);
            if (!SDL_strcasecmp(k, name)) s->inst[i] = cfg_pick(v, eng_inst_keys, ENG_INST_COUNT, s->inst[i]);
        }
        if (!SDL_strcasecmp(k, "chorus")) s->chorus = atoi(v) != 0;
        if (!SDL_strcasecmp(k, "positional")) s->positional = atoi(v) != 0;
    } else if (!SDL_strcasecmp(sect, "states")) {
        ClientSettings *s = &cfg_now;
        if (!SDL_strcasecmp(k, "rewind")) s->rewind = atoi(v) != 0;
        if (!SDL_strcasecmp(k, "rewind_seconds")) s->rewind_seconds = cfg_clamp(atoi(v), 5, 120);
    } else if (!SDL_strcasecmp(sect, "game")) {
        if (!SDL_strcasecmp(k, "slowdown")) cfg_now.slowdown = cfg_clamp(atoi(v), 0, SLOWDOWN_STEPS);
        if (!SDL_strcasecmp(k, "god")) cfg_now.god = atoi(v) != 0;
    } else if (!SDL_strcasecmp(sect, "touch")) {
        if (!SDL_strcasecmp(k, "controls")) cfg_now.touch_mode = cfg_pick(v, cfg_touch_keys, 3, 0);
        if (!SDL_strcasecmp(k, "size")) cfg_now.touch_size = cfg_clamp(atoi(v), 0, 8);
        if (!SDL_strcasecmp(k, "opacity")) cfg_now.touch_opacity = cfg_clamp(atoi(v), 30, 100);
    } else if (!SDL_strcasecmp(sect, "music")) {
        if (!SDL_strcasecmp(k, "folder")) snprintf(music_dir, sizeof music_dir, "%s", v);
        else if (n_music_lines < 256) {     /* mapped after music.ini (music_find) */
            snprintf(music_lines[n_music_lines][0], 64, "%s", k);
            snprintf(music_lines[n_music_lines][1], 300, "%s", v);
            n_music_lines++;
        }
    }
}

static void config_load(void)
{
    FILE *f = eng_fopen(cfg_path, "r");
    if (!f) return;
    char line[1100], sect[32] = "";
    while (fgets(line, sizeof line, f)) {
        char *t = trim(line);
        if (*t == '#' || *t == ';' || !*t) continue;
        if (*t == '[') { snprintf(sect, sizeof sect, "%s", t + 1); char *e = strchr(sect, ']'); if (e) *e = 0; continue; }
        char *eq = strchr(t, '=');
        if (!eq) continue;
        *eq = 0;
        cfg_apply(sect, trim(t), uncomment(trim(eq + 1)));
    }
    fclose(f);
    bind_back_check();
}

/* the settings menu's keys, as they go in the ini */
typedef struct { const char *sect, *key; char val[24]; int done; } CfgKey;

static int cfg_keys(const ClientSettings *s, CfgKey *k)
{
    int n = 0;
#define CFG_PUT(sec, name, ...) do { k[n].sect = sec; k[n].key = name; k[n].done = 0; snprintf(k[n].val, sizeof k[n].val, __VA_ARGS__); n++; } while (0)
    CFG_PUT("video", "display", "%s", cfg_display_keys[cfg_clamp(s->display, 0, DISPLAY_COUNT - 1)]);
    CFG_PUT("video", "aspect", "%s", s->square ? "1:1" : "4:3");
    CFG_PUT("video", "integer", "%d", s->display == DISPLAY_INTEGER);
    CFG_PUT("video", "fullscreen", "%d", s->fullscreen);
    CFG_PUT("video", "filter", "%s", cfg_filter_keys[cfg_clamp(s->filter, 0, FILTER_COUNT - 1)]);
    CFG_PUT("video", "color", "%s", cfg_look_keys[cfg_clamp(s->look, 0, LOOK_COUNT - 1)]);
    CFG_PUT("video", "brightness", "%d", s->brightness);
    CFG_PUT("video", "renderer", "%s", s->renderer ? "enhanced" : "original");
    CFG_PUT("video", "smooth", "%d", s->smooth);
    CFG_PUT("video", "widescreen", "%d", s->wide);
    CFG_PUT("video", "hud", "%s", s->hud_edge ? "edge" : "default");
    CFG_PUT("video", "side_dim", "%d", s->side_dim);
    CFG_PUT("video", "card_colors", "%s", s->card_colors ? "ega" : "own");
    CFG_PUT("video", "interpolate", "%d", s->interp);
    CFG_PUT("video", "upscale", "%d", s->upscale);
    CFG_PUT("video", "upscale_sprites", "%s", cfg_upscale_keys[cfg_clamp(s->up_sprites, 0, ENG_UPSCALE_COUNT - 1)]);
    CFG_PUT("video", "upscale_tiles", "%s", cfg_upscale_keys[cfg_clamp(s->up_tiles, 0, ENG_UPSCALE_COUNT - 1)]);
    CFG_PUT("video", "packs", "%d", s->packs);
    CFG_PUT("video", "pack_dump", "%d", s->pack_dump);
    CFG_PUT("sound", "volume", "%d", s->volume);
    CFG_PUT("sound", "speaker", "%d", s->speaker);
    CFG_PUT("sound", "soft", "%d", s->soft);
    CFG_PUT("sound", "stereo", "%d", s->stereo);
    CFG_PUT("sound", "reverb", "%s", cfg_reverb_keys[cfg_clamp(s->reverb, 0, REVERB_COUNT - 1)]);
    CFG_PUT("sound", "bass", "%d", s->bass);
    for (int i = 0; i < ENG_KINDS; i++) {
        static char names[ENG_KINDS][24];
        snprintf(names[i], sizeof names[i], "vol_%s", eng_kind_keys[i]);
        CFG_PUT("sound", names[i], "%d", s->kind_volume[i]);
    }
    CFG_PUT("sound", "music", "%d", s->music);
    CFG_PUT("sound", "music_volume", "%d", s->music_volume);
    CFG_PUT("sound", "music_duck", "%d", s->music_duck);
    CFG_PUT("sound", "music_mute_jingles", "%d", s->music_mute_jingles);
    CFG_PUT("sound", "music_fade", "%d", s->music_fade_ms);
    CFG_PUT("sound", "enhanced", "%d", s->enhanced);
    CFG_PUT("sound", "channels", "%d", s->channels);
    CFG_PUT("sound", "instruments", "%d", s->instruments);
    for (int i = 0; i < ENG_KINDS; i++) {
        static char names[ENG_KINDS][24];
        snprintf(names[i], sizeof names[i], "inst_%s", eng_kind_keys[i]);
        CFG_PUT("sound", names[i], "%s", eng_inst_keys[cfg_clamp(s->inst[i], 0, ENG_INST_COUNT - 1)]);
    }
    CFG_PUT("sound", "chorus", "%d", s->chorus);
    CFG_PUT("sound", "positional", "%d", s->positional);
    CFG_PUT("states", "rewind", "%d", s->rewind);
    CFG_PUT("states", "rewind_seconds", "%d", s->rewind_seconds);
    CFG_PUT("game", "slowdown", "%d", s->slowdown);
    CFG_PUT("game", "god", "%d", s->god);
    CFG_PUT("video", "show_fps", "%d", s->show_fps);
#ifdef __ANDROID__                      /* the touch controls (android_touch.c) */
    CFG_PUT("touch", "controls", "%s", cfg_touch_keys[cfg_clamp(s->touch_mode, 0, 2)]);
    CFG_PUT("touch", "size", "%d", s->touch_size);
    CFG_PUT("touch", "opacity", "%d", s->touch_opacity);
#endif
#undef CFG_PUT
    return n;
}

/* write the settings into the ini: lines for keys already there are changed, missing ones
   go after the last setting of their section (or a new section at the end); everything else
   (comments, [keys], [pad], other settings) stays as it was */
void cfg_save(void)
{
    CfgKey keys[64], ini_keys[64], cli_keys[64];
    int nk = cfg_keys(&cfg_now, keys);
    /* a setting the command line changed is not written while it is as the command line left
       it: the ini keeps its own */
    cfg_keys(&cfg_ini, ini_keys);
    cfg_keys(&cfg_cli, cli_keys);
    for (int k = 0; k < nk; k++)
        if (strcmp(cli_keys[k].val, ini_keys[k].val) && !strcmp(keys[k].val, cli_keys[k].val))
            memcpy(keys[k].val, ini_keys[k].val, sizeof keys[k].val);
    static char lines[512][1100];
    int nl = 0;
    FILE *f = eng_fopen(cfg_path, "r");
    if (f) {
        while (nl < 512 && fgets(lines[nl], sizeof lines[nl], f)) {
            size_t len = strlen(lines[nl]);
            if (len && lines[nl][len - 1] != '\n' && len < sizeof lines[nl] - 1) strcat(lines[nl], "\n");
            nl++;
        }
        fclose(f);
    }
    /* each line's section, and the last setting (or the header) of each section */
    static char line_sect[512][32];
    int ins_after[512];
    char sect[32] = "";
    for (int i = 0; i < nl; i++) {
        char buf[1100];
        memcpy(buf, lines[i], sizeof buf);
        char *t = trim(buf);
        ins_after[i] = 0;
        if (*t == '[') {
            snprintf(sect, sizeof sect, "%s", t + 1);
            char *e = strchr(sect, ']');
            if (e) *e = 0;
        }
        snprintf(line_sect[i], sizeof line_sect[i], "%s", sect);
        if (*t == '[' || (*t != '#' && *t != ';' && strchr(t, '='))) {
            for (int j = i - 1; j >= 0 && !strcmp(line_sect[j], sect); j--) ins_after[j] = 0;
            ins_after[i] = 1;
        }
    }
    FILE *o = eng_fopen(cfg_path, "w");
    if (!o) { SDL_Log("cannot write %s", cfg_path); return; }
    int bind_done = 0;
    for (int i = 0; i < nl; i++) {
        char buf[1100];
        memcpy(buf, lines[i], sizeof buf);
        char *t = trim(buf);
        char *eq = *t != '#' && *t != ';' && *t != '[' ? strchr(t, '=') : NULL;
        int replaced = 0;
        int bsect = !SDL_strcasecmp(line_sect[i], "keys") ? 1 : !SDL_strcasecmp(line_sect[i], "pad") ? 2 : 0;
        if (bind_dirty && bsect) {      /* the bindings are written whole, after the header */
            if (eq) continue;
            fputs(lines[i], o);
            if (*t == '[' && !(bind_done & bsect)) { bind_write(o, bsect == 2); bind_done |= bsect; }
            continue;
        }
        if (eq) {
            *eq = 0;
            char *key = trim(t);
            for (int k = 0; k < nk; k++)
                if (!SDL_strcasecmp(keys[k].sect, line_sect[i]) && !SDL_strcasecmp(keys[k].key, key)) {
                    if (!keys[k].done) fprintf(o, "%s = %s\n", keys[k].key, keys[k].val);
                    keys[k].done = 1;
                    replaced = 1;
                }
        }
        if (!replaced) fputs(lines[i], o);
        if (ins_after[i])               /* the section's missing keys after its last setting */
            for (int k = 0; k < nk; k++)
                if (!keys[k].done && !SDL_strcasecmp(keys[k].sect, line_sect[i])) { fprintf(o, "%s = %s\n", keys[k].key, keys[k].val); keys[k].done = 1; }
    }
    if (bind_dirty) {
        if (!(bind_done & 1)) { fprintf(o, "\n[keys]\n"); bind_write(o, 0); }
        if (!(bind_done & 2)) { fprintf(o, "\n[pad]\n"); bind_write(o, 1); }
        bind_dirty = 0;
    }
    /* sections that were not there */
    for (int k = 0; k < nk; k++) {
        if (keys[k].done) continue;
        fprintf(o, "\n[%s]\n", keys[k].sect);
        for (int j = k; j < nk; j++)
            if (!keys[j].done && !strcmp(keys[j].sect, keys[k].sect)) { fprintf(o, "%s = %s\n", keys[j].key, keys[j].val); keys[j].done = 1; }
    }
    fclose(o);
}

/* ---------------- settings on the command line ----------------
 * Every ini setting: --key value, --key=value, or --section.key value when a key is in more than
 * one section (--keys.jump=Z, --pad.fire=b). A setting that is on or off can go without a value
 * (--fullscreen) or with no- (--no-fullscreen); - and _ are the same (--music-volume 60). They
 * hold for this run only: the settings menu does not write them into the ini. */
static const struct { const char *sect, *key, *what; } cli_extra[] = {
    { "video", "opengl", "0 for no OpenGL (no screen filters)" },
    { "video", "refresh", "the display's refresh rate, 0 as the system says" },
    { "video", "packs_folder", "the texture packs folder" },
    { "music", "folder", "the custom music folder (also --music_folder)" },
};
/* the test tools' own options and how many values they take */
static const struct { const char *name; int args; } cli_tools[] = {
    { "frames", 1 }, { "shot", 1 }, { "script", 1 }, { "ini", 1 }, { "wav", 1 }, { "log-context", 1 },
    { "selfcheck-dump", 1 }, { "state", 1 }, { "seq-check", 1 }, { "subframes", 1 }, { "shot-sub", 1 },
    { "load", 1 }, { "save-at", 2 }, { "timing", 1 }, { "log", 1 },
    { "touch", 0 }, { "pokes", 0 }, { "fast", 0 }, { "selfcheck", 0 }, { "selfcheck-hd", 0 },
    { "help", 0 }, { "h", 0 },
};

static int cli_is_game(const char *a)
{
    for (int k = 0; k < NGAMES; k++) if (!SDL_strcasecmp(a, games[k].m->id)) return 1;
    return 0;
}

/* the section a key is in (the first that has it); NULL if none */
static const char *cli_section(const char *key)
{
    static CfgKey k[64];
    int n = cfg_keys(&cfg_now, k);
    for (int i = 0; i < n; i++) if (!SDL_strcasecmp(k[i].key, key)) return k[i].sect;
    for (size_t i = 0; i < sizeof cli_extra / sizeof cli_extra[0]; i++)
        if (!SDL_strcasecmp(cli_extra[i].key, key)) return cli_extra[i].sect;
    return NULL;
}

static void cli_help(void)
{
    CfgKey k[64];
    int n = cfg_keys(&cfg_now, k);
    char line[200];
    printf("mmdos-duo [mm1|mm3] [game folder] [--setting value ...]\n\n"
           "  mm1, mm3         start that game straight away\n"
           "  --ini FILE       the settings file (its folder holds the saves and the log)\n"
           "  --log FILE       the log file (--log none: no log file)\n\n"
           "Settings (as in mmdos-duo.ini; for this run only), with their values now:\n");
    for (int i = 0; i < n; i++) {
        snprintf(line, sizeof line, "  --%-20s %s   [%s]", k[i].key, k[i].val, k[i].sect);
        printf("%s\n", line);
    }
    for (size_t i = 0; i < sizeof cli_extra / sizeof cli_extra[0]; i++)
        printf("  --%s.%-14s %s\n", cli_extra[i].sect, cli_extra[i].key, cli_extra[i].what);
    printf("  --keys.<control> KEY, --pad.<control> BUTTONS   controls: up down left right jump fire\n"
           "                   enter esc weapon (as in [keys] and [pad])\n");
}

/* 1 to go on, 0 to stop (--help) */
static int cli_settings(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (a[0] != '-' || a[1] != '-' || !a[2]) {
            if (a[0] == '-' && a[1] == 'h' && !a[2]) { cli_help(); return 0; }
            continue;                   /* a game or a folder */
        }
        char name[64], val[1100];
        const char *eq = strchr(a + 2, '=');
        size_t len = eq ? (size_t)(eq - (a + 2)) : strlen(a + 2);
        if (len >= sizeof name) { SDL_Log("unknown option %s", a); continue; }
        memcpy(name, a + 2, len);
        name[len] = 0;
        int tool = -1;
        for (size_t t = 0; t < sizeof cli_tools / sizeof cli_tools[0]; t++)
            if (!strcmp(name, cli_tools[t].name)) tool = (int)t;
        if (tool >= 0) {
            if (!strcmp(name, "help") || !strcmp(name, "h")) { cli_help(); return 0; }
            if (!eq) i += cli_tools[tool].args;
            continue;
        }
        for (char *c = name; *c; c++) if (*c == '-') *c = '_';
        int off = 0;
        if (!strncmp(name, "no_", 3)) off = 1;
        char sect[32] = "", *key = name + (off ? 3 : 0), *dot = strchr(key, '.');
        if (dot) {
            *dot = 0;
            snprintf(sect, sizeof sect, "%s", key);
            key = dot + 1;
        } else if (!SDL_strcasecmp(key, "music_folder")) { strcpy(sect, "music"); key = "folder"; }
        else {
            const char *s = cli_section(key);
            if (s) snprintf(sect, sizeof sect, "%s", s);
        }
        int known_sect = !SDL_strcasecmp(sect, "keys") || !SDL_strcasecmp(sect, "pad")
                      || (sect[0] && cli_section(key) && !SDL_strcasecmp(sect, cli_section(key)))
                      || (!SDL_strcasecmp(sect, "music") && !SDL_strcasecmp(key, "folder"));
        if (!sect[0] || !known_sect) {
            SDL_Log("unknown option %s (mmdos-duo --help lists them)", a);
            continue;
        }
        if (off) snprintf(val, sizeof val, "0");
        else if (eq) snprintf(val, sizeof val, "%s", eq + 1);
        else if (i + 1 < argc && strncmp(argv[i + 1], "--", 2) && !cli_is_game(argv[i + 1]))
            snprintf(val, sizeof val, "%s", argv[++i]);
        else snprintf(val, sizeof val, "1");
        if (!SDL_strcasecmp(val, "on") || !SDL_strcasecmp(val, "yes") || !SDL_strcasecmp(val, "true")) strcpy(val, "1");
        if (!SDL_strcasecmp(val, "no") || !SDL_strcasecmp(val, "false")) strcpy(val, "0");
        SDL_Log("command line: [%s] %s = %s", sect, key, val);
        cfg_apply(sect, key, val);
    }
    bind_back_check();
    return 1;
}

/* where the custom music is: [music] folder (relative to the ini's folder if not absolute), else
   music/ next to the program, in the current folder, or in gamefiles/ there (Android: the app's
   own files/music, where the folder picker copies a music folder it finds) */
static void music_load_map(const char *dir)
{
    eng_music_folder(dir);
    eng_music_clear_map();
    /* music.ini in the folder: key = value lines (as in [music]); the ini's own [music] wins */
    char p[1300];
    snprintf(p, sizeof p, "%s/music.ini", dir);
    FILE *f = eng_fopen(p, "r");
    if (f) {
        char line[512];
        while (fgets(line, sizeof line, f)) {
            char *t = trim(line), *eq = strchr(t, '=');
            if (*t == '#' || *t == ';' || *t == '[' || !eq) continue;
            *eq = 0;
            eng_music_map(trim(t), uncomment(trim(eq + 1)));
        }
        fclose(f);
    }
    for (int i = 0; i < n_music_lines; i++) eng_music_map(music_lines[i][0], music_lines[i][1]);
}

static void music_find(void)
{
    char d[1200];
    if (music_dir[0]) data_path(music_dir, d, sizeof d);
    else folder_find("music", d, sizeof d);
    SDL_Log("music folder: %s%s", d, eng_dir_exists(d) ? "" : " (not there)");
    music_load_map(d);
}

static SDL_Window *win;

/* ---------------- touch: on-screen d-pad and buttons ----------------
 * Shown once the screen is touched (always on Android). Left: a d-pad (8 ways). Right: jump and
 * fire. Top middle: Esc and Enter; top right: MENU (the settings). Places are in output pixels,
 * sized from the output height; fingers come in 0..1 of the window, which maps to the same. */
static int touch_on;
typedef struct { SDL_FingerID id; float x, y; } Finger;
static Finger fingers[10];
static int nfingers;

typedef struct { float x, y, r; } Spot;
static void touch_layout(int w, int h, Spot *dpad, Spot *jump, Spot *fire, Spot *esc, Spot *enter, Spot *menu)
{
    float u = h * 0.11f;
    *dpad = (Spot){ u * 2.0f, h - u * 2.0f, u * 1.7f };
    *jump = (Spot){ w - u * 1.4f, h - u * 2.6f, u * 0.8f };
    *fire = (Spot){ w - u * 3.2f, h - u * 1.4f, u * 0.8f };
    *esc = (Spot){ w * 0.5f - u * 1.2f, u * 0.6f, u * 0.45f };
    *enter = (Spot){ w * 0.5f + u * 1.2f, u * 0.6f, u * 0.45f };
    *menu = (Spot){ w - u * 0.9f, u * 0.6f, u * 0.45f };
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
    scr_output_size(&w, &h);
    Spot dp, ju, fi, es, en, me;
    touch_layout(w, h, &dp, &ju, &fi, &es, &en, &me);
    memset(touch_held, 0, sizeof touch_held);
    if (smenu_is_open()) return;        /* the fingers are on the settings */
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

/* 1 if a new finger came down on MENU */
static int touch_on_menu(float fx, float fy)
{
    int w, h;
    scr_output_size(&w, &h);
    Spot dp, ju, fi, es, en, me;
    touch_layout(w, h, &dp, &ju, &fi, &es, &en, &me);
    return in_spot(me, fx * w, fy * h, 1.5f);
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
    for (int dy = -(int)s.r; dy <= (int)s.r; dy++) {
        float half = sqrtf(s.r * s.r - (float)(dy * dy));
        olay_rect(s.x - half, s.y + dy, 2 * half, 1, 255, 255, 255, a);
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
        Uint8 c = pass == 4 ? 255 : 0, al = pass == 4 ? a : (Uint8)(a / 2);
        olay_text(x0 + off[pass][0] * o, y0 + off[pass][1] * o, t, (float)s, c, c, c, al);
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
    float r = s.r;
    for (float d = -r * 0.5f; d <= r * 0.5f; d += 1.0f) {
        /* d runs from the base to the tip; the half width shrinks to 0 at the tip; one pixel
           wide lines across */
        float half = r * 0.65f * (r * 0.5f - d) / r;
        switch (dir) {
        case 0: olay_rect(s.x - d, s.y - half, 1, 2 * half, grey, grey, grey, a); break;
        case 1: olay_rect(s.x + d, s.y - half, 1, 2 * half, grey, grey, grey, a); break;
        case 2: olay_rect(s.x - half, s.y - d, 2 * half, 1, grey, grey, grey, a); break;
        default: olay_rect(s.x - half, s.y + d, 2 * half, 1, grey, grey, grey, a); break;
        }
    }
}

/* in a game: the controls; on the game list (touch screens): MENU alone */
static void touch_draw(int in_game)
{
    if (!touch_on) return;
    int w, h;
    scr_output_size(&w, &h);
    Spot dp, ju, fi, es, en, me;
    touch_layout(w, h, &dp, &ju, &fi, &es, &en, &me);
    int ss = touch_label_scale(es.r * 1.5f, 5);
    fill_circle(me, smenu_is_open() ? 150 : 50);
    touch_label(me.x, me.y, "MENU", ss, 190);
    if (!in_game || smenu_is_open()) return;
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
    /* the labels: one size for the two big buttons, one for the small ones */
    int sb = touch_label_scale(ju.r * 1.3f, 4);
    touch_label(ju.x, ju.y, "JUMP", sb, touch_held[PAD_JUMP] ? 250 : 200);
    touch_label(fi.x, fi.y, "FIRE", sb, touch_held[PAD_FIRE] ? 250 : 200);
    touch_label(es.x, es.y, "ESC", ss, touch_held[PAD_BACK] ? 250 : 190);
    touch_label(en.x, en.y, "ENTER", ss, touch_held[PAD_START] ? 250 : 190);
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
#define MENU_N (NGAMES + 1)             /* the games, then "Game data..." (the launcher) */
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
        snprintf(line, sizeof line, " %-46s ", games[k].m->title);
        menu_put(9 + k * 2, 15, line, k == sel ? 0x70 : 0x07);
        menu_put(9 + k * 2, 64, games[k].dir[0] ? "" : "(not found)", 0x08);
    }
#ifdef __ANDROID__
    {
        char line[128], msg[80];
        snprintf(line, sizeof line, " %-46s ", "Game data...");
        menu_put(9 + NGAMES * 2, 15, line, sel == NGAMES ? 0x70 : 0x07);
        SDL_AtomicLock(&folder_lock);
        snprintf(msg, sizeof msg, "%s", folder_msg);
        SDL_AtomicUnlock(&folder_lock);
        int len = (int)strlen(msg);
        menu_put(10 + NGAMES * 2, len <= 65 ? 15 : (80 - len) / 2, msg, 0x0E);
    }
#endif
    menu_put(16, 15, "Enter or Start: play      Esc: quit", 0x07);
    menu_put(18, 15, "F12 or Back: settings (in a game too, and back here)", 0x07);
    menu_put(19, 15, "F11 or Alt+Enter: full screen", 0x07);
    menu_put(20, 15, "Gamepad: A jump, B/X fire, Start = Enter (pause), Y = Esc,", 0x07);
    menu_put(21, 15, "         right shoulder: next weapon", 0x07);
#ifdef __ANDROID__
    menu_put(23, 4, "Tap a game to play. Game data...: pick the folder with your game files", 0x08);
    menu_put(24, 4, "again (a folder with MM.EXE or MM3.EXE in it, or both, any levels down).", 0x08);
#else
    menu_put(23, 6, "The original game files are needed: put them in gamefiles/mm1 and", 0x08);
    menu_put(24, 6, "gamefiles/mm3 next to the program, or give their folders when starting it.", 0x08);
#endif
    draw_text(menu_cells);
}

/* ---------------- running a game ---------------- */
static Game *cur;

/* Widescreen "Wide" (changes play): the play area as wide as the picture's sides, with the
   Enhanced picture (the game takes it at its next safe point; engine.h) */
static void view_extra_sync(void)
{
    eng_set_view_extra(cfg_now.renderer && cfg_now.wide == WIDE_PLAY ? scr_wide_sides() : 0);
}

/* the games' slowdown (F1/F2: a delay each frame) kept as a setting: put in the game when it
   starts (and again when the game resets it, or a state brings another), and F1/F2 in the game
   change the setting */
static int slow_seen = -1;              /* the value last put in or taken, -1: not yet */
                                        /* slow_key (above): frames left for F1 or F2 to change it */
static int slow_unsaved;                /* changed by F1/F2: the ini written when the game stops */

static void slowdown_sync(void)
{
    uint16_t loc = cur ? cur->m->slowdown_loc : 0;
    if (!loc) return;
    int v = eng_peek16(loc);
    if (slow_key && slow_seen >= 0 && v != slow_seen) {
        cfg_now.slowdown = cfg_clamp(v, 0, SLOWDOWN_STEPS);
        slow_unsaved = 1;
    } else if (v != cfg_now.slowdown && (!slow_key || v != slow_seen)) eng_poke(loc, (uint16_t)cfg_now.slowdown, 1);
    slow_seen = cfg_now.slowdown;
    if (slow_key) slow_key--;
}

static int start_game(Game *g)
{
    slow_seen = -1;
    view_extra_sync();
    if (!eng_start(g->m, g->dir)) return 0;
    memset(pad_held, 0, sizeof pad_held);
    memset(key_held, 0, sizeof key_held);
    memset(sc_down, 0, sizeof sc_down);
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

/* ---------------- save states (engine/state.h) ----------------
 * F5 saves the game to the slot, F7 loads it, F6 / F8 pick the slot (1 to 9), F3 starts the
 * stage again (as it was at its start), Backspace held goes back in time (rewind). Gamepad:
 * right stick click saves, left stick click loads, the left shoulder held rewinds. Slots are
 * files in saves/ next to the ini: <game>-<slot>.state. */
int state_slot = 1;
static char msg[80];                    /* shown over the game for a moment */
static Uint64 msg_until;
static int rewinding;
static long save_at = -1;               /* --save-at F file: the state at frame F into file (tests) */
static const char *save_at_file, *load_file;

static void say(const char *fmt, const char *arg)
{
    snprintf(msg, sizeof msg, fmt, arg);
    msg_until = SDL_GetPerformanceCounter() + SDL_GetPerformanceFrequency() * 2;
}

static void slot_path(char *out, size_t n)
{
    char dir[1200];
    snprintf(dir, sizeof dir, "%s/saves", data_dir);
    eng_mkdir(dir);
    snprintf(out, n, "%s/%s-%d.state", dir, cur ? cur->m->id : "game", state_slot);
}

/* after a load: the keys the game holds that are not held now are let go (the platform's own
   record of them is the game's). follow = 0 (tests): the game's record is taken as it is */
static void keys_after_load(int follow)
{
    const Uint8 *now = SDL_GetKeyboardState(NULL);
    for (int c = 1; c < 128; c++) {
        sc_down[c] = (uint8_t)eng_key_held((uint8_t)c);
        if (!follow || !sc_down[c]) continue;
        int held = 0;
        for (int s = 0; s < SDL_NUM_SCANCODES && !held; s++)
            if (now[s] && (key_map[s] ? key_map[s] : pc_scancode((SDL_Scancode)s)) == c) held = 1;
        if (!held) game_key((uint8_t)(c | 0x80));
    }
    memset(pad_held, 0, sizeof pad_held);
    for (int b = 0; b < PAD_N; b++) key_held[b] = sc_down[pad_key[b]];
}

static void state_save(void)
{
    char path[1300], err[160];
    slot_path(path, sizeof path);
    if (eng_state_save(path, err, sizeof err)) { char t[16]; snprintf(t, sizeof t, "%d", state_slot); say("State %s saved", t); }
    else say("Not saved: %.60s", err);
}

static void state_load(void)
{
    char path[1300], err[160];
    slot_path(path, sizeof path);
    view_extra_sync();
    if (eng_state_load(path, err, sizeof err)) {
        char t[16];
        snprintf(t, sizeof t, "%d", state_slot);
        /* a state of the other Widescreen mode plays on in the mode set now (engine/state.h) */
        if ((eng_state_view_extra() > 0) != (eng_view_extra_want() > 0))
            say(eng_state_view_extra() > 0 ? "State %s loaded (taken with Wide: plays on as set now)" : "State %s loaded (taken without Wide: plays on as set now)", t);
        else say("State %s loaded", t);
        keys_after_load(1);
    } else say("Not loaded: %.60s", err);
}

static void state_restart(void)
{
    if (eng_state_restart()) { say("%s", "Stage started again"); keys_after_load(1); }
    else say("%s", "No stage to start again yet");
}

static void slot_move(int d)
{
    state_slot = (state_slot + d + 8) % 9 + 1;
    char t[16];
    snprintf(t, sizeof t, "%d", state_slot);
    say("Slot %s", t);
}

/* rewind as the settings say: a state every 6 display frames (about 12 a second), the last
   seconds of them (the ring keeps at least one: off is a ring of one, never gone back to) */
static void rewind_setup(void)
{
    int on = cfg_now.rewind;
    eng_rewind_setup(6, on ? cfg_now.rewind_seconds * 12 : 1);
}

/* --timing FILE: each second of real time, the pictures shown, the game frames and the
   emulated PC's clock (engine/clock.c), to compare a machine's pace with another's */
static FILE *timing_out;

/* when the program cannot keep up (fewer than 55 pictures a second): a line in the log, at most
   one every 10 seconds, saying where the time went, for reports */
static Uint64 slow_emu, slow_draw, slow_sleep, slow_over, slow_long;     /* counter ticks, the last second */
static void slow_check(Uint64 frame_ticks)
{
    static Uint64 t0, last_log;
    static unsigned long shown, games0;
    Uint64 now = SDL_GetPerformanceCounter(), hz = SDL_GetPerformanceFrequency();
    if (frame_ticks > slow_long) slow_long = frame_ticks;
    shown++;
    if (!t0) { t0 = now; shown = 0; games0 = eng_game_frames; slow_emu = slow_draw = slow_sleep = slow_over = slow_long = 0; return; }
    if (now - t0 < hz) return;
    double secs = (double)(now - t0) / hz;
    /* (the log stays small: a line a minute at most, SLOW_LINES of them a run) */
    enum { SLOW_LINES = 10 };
    static int lines;
    if (cur && !fast && !max_frames_cli && shown < 55 * secs && lines <= SLOW_LINES && (!last_log || now - last_log > 60 * hz)) {
        if (lines++ == SLOW_LINES) {
            SDL_Log("slow: more seconds like these, not logged");
            last_log = now;
            goto next;
        }
        char c[160];
        eng_clock_report(c, sizeof c);
        SDL_Log("slow: %lu pictures and %lu game frames in %.2f s (%s); game %.0f ms, drawing %.0f ms, "
                "waiting %.0f ms (%.0f ms more than asked), longest frame %.1f ms; refresh %d, vsync %d, %s",
                shown, eng_game_frames - games0, secs, eng_image_text_mode() ? "text screen" : "graphics",
                slow_emu * 1000.0 / hz, slow_draw * 1000.0 / hz, slow_sleep * 1000.0 / hz, slow_over * 1000.0 / hz,
                slow_long * 1000.0 / hz, scr_refresh_hz(), scr_is_gl() ? SDL_GL_GetSwapInterval() : -1, c);
        last_log = now;
    }
next:
    t0 = now; shown = 0; games0 = eng_game_frames;
    slow_emu = slow_draw = slow_sleep = slow_over = slow_long = 0;
}

static void timing_line(void)
{
    static Uint64 t0;
    static unsigned long shown, games0;
    if (!timing_out || !cur) return;
    Uint64 now = SDL_GetPerformanceCounter(), hz = SDL_GetPerformanceFrequency();
    shown++;
    if (!t0) { t0 = now; shown = 0; games0 = eng_game_frames; return; }
    if (now - t0 < hz) return;
    char c[160];
    eng_clock_report(c, sizeof c);
    fprintf(timing_out, "%.3f s: shown %lu game %lu  %s  refresh %d vsync %d\n", (double)(now - t0) / hz, shown,
            eng_game_frames - games0, c, scr_refresh_hz(), scr_is_gl() ? SDL_GL_GetSwapInterval() : -1);
    fflush(timing_out);
    t0 = now; shown = 0; games0 = eng_game_frames;
}

/* the frame rates, top right: pictures shown and game frames a second (each over the last
   second), the display's refresh and whether the swap waits for it */
static void fps_draw(void)
{
    static Uint64 t0;
    static unsigned long shown, games0;
    static char txt[96];
    Uint64 now = SDL_GetPerformanceCounter();
    shown++;
    if (!t0 || now < t0) { t0 = now; shown = 0; games0 = eng_game_frames; }
    Uint64 hz = SDL_GetPerformanceFrequency();
    if (now - t0 >= hz) {
        double s = (double)(now - t0) / (double)hz;
        snprintf(txt, sizeof txt, "%.1f fps  game %.1f/s  %d Hz%s", shown / s, (eng_game_frames - games0) / s,
                 scr_refresh_hz(), scr_is_gl() ? (SDL_GL_GetSwapInterval() ? " vsync" : " no vsync") : "");
        t0 = now; shown = 0; games0 = eng_game_frames;
    }
    if (!txt[0]) return;
    int w, h;
    scr_output_size(&w, &h);
    int sc = h / 240 > 1 ? h / 240 : 1;
    float x = w - (float)(strlen(txt) * 8 + 8) * sc, y = 8.0f * sc;
    olay_rect(x - 2 * sc, y - 2 * sc, (float)(strlen(txt) * 8 + 4) * sc, 20.0f * sc, 0, 0, 0, 140);
    olay_text(x, y, txt, (float)sc, 255, 255, 160, 230);
}

/* the message, over the game */
static void msg_draw(void)
{
    if (!msg[0] || SDL_GetPerformanceCounter() > msg_until) return;
    int w, h;
    scr_output_size(&w, &h);
    int s = h / 240 > 1 ? h / 240 : 1;
    float x = 8.0f * s, y = 8.0f * s;
    olay_rect(x - 2 * s, y - 2 * s, (float)(strlen(msg) * 8 + 4) * s, 20.0f * s, 0, 0, 0, 140);
    olay_text(x, y, msg, (float)s, 255, 255, 255, 230);
}

/* ---------------- the frame loop ----------------
 * While a game runs, the engine runs it a display frame at a time (eng_frame: the game keeps
 * its own loops, on its own stack, and comes back to us at the end of every frame, wherever it
 * is); game_frame() then shows the frame, plays its sound, takes input and keeps 60 frames a
 * second. While the settings are open, game_frame() keeps showing the same frame: the game
 * waits. */
static int sel, quit;
static long max_frames, frame;
static const char *shot;
static int subframes, shot_sub;         /* --subframes n: n - 1 interpolated pictures a frame, not timed; --shot-sub k: the shot is the k-th */
static int selfcheck;                   /* --selfcheck: the Enhanced picture at 1:1 against the Original, every frame */
static const char *selfcheck_dump;      /* --selfcheck-dump prefix: the first mismatch as two PPMs */
static Uint64 freq, next;
static int stick_x, stick_y;            /* the left stick in the settings: -1, 0, 1 */

static void set_fullscreen(int on)
{
    cfg_now.fullscreen = on;
    SDL_SetWindowFullscreen(win, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
}

/* F12, Back or MENU: open the settings (letting go of whatever the game holds), or close them */
static void toggle_settings(void)
{
    if (smenu_is_open()) { smenu_close(); return; }
    if (cur) release_all();
    smenu_open(cur != NULL);
}

static void take_requests(void)
{
    switch (smenu_take_request()) {
    case SMENU_TO_LIST: cur = NULL; break;
    case SMENU_QUIT: quit = 1; break;
    case SMENU_FULLSCREEN: set_fullscreen(cfg_now.fullscreen); break;
    case SMENU_STATE_SAVE: if (cur) state_save(); break;
    case SMENU_STATE_LOAD: if (cur) state_load(); break;
    case SMENU_RESTART: if (cur) state_restart(); break;
    case SMENU_REWIND: if (cur) rewind_setup(); break;
    default: break;
    }
}

/* a tap or click at output pixel (x, y) on the game list */
static void list_tap(float x, float y)
{
    int w, h, px, py, vw, vh;
    scr_output_size(&w, &h);
    scr_rect(w, h, &px, &py, &vw, &vh);
    if (vh <= 0) return;
    int row = (int)((y - py) * 25 / vh);
    for (int k = 0; k < MENU_N; k++)
        if (row == 9 + k * 2) { sel = k; menu_activate(k); }
}

static void handle_events(void)
{
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
        case SDL_QUIT: quit = 1; break;
        case SDL_RENDER_DEVICE_RESET: scr_context_restore(); break;     /* Android: the GL context was made again */
        case SDL_FINGERDOWN: case SDL_FINGERMOTION: case SDL_FINGERUP: {
            int down = ev.type == SDL_FINGERDOWN;
            int was_open = smenu_is_open();
#ifndef __ANDROID__                     /* Android: the touch controls are TouchControlsView's */
            if (down && touch_on && touch_on_menu(ev.tfinger.x, ev.tfinger.y)) { toggle_settings(); touch_event(&ev.tfinger, down, 0); break; }
            touch_event(&ev.tfinger, down, ev.type == SDL_FINGERUP);
#endif
            if (!down) break;
            int w, h;
            scr_output_size(&w, &h);
            if (was_open) smenu_tap(ev.tfinger.x * w, ev.tfinger.y * h);
            else if (!cur) list_tap(ev.tfinger.x * w, ev.tfinger.y * h);   /* the game list: tap a game to play it */
            break; }
        case SDL_MOUSEBUTTONDOWN:
            if (ev.button.which != SDL_TOUCH_MOUSEID && ev.button.button == SDL_BUTTON_LEFT && smenu_is_open()) {
                int ww, wh, w, h;
                SDL_GetWindowSize(win, &ww, &wh);
                scr_output_size(&w, &h);
                smenu_tap(ev.button.x * (float)w / (ww ? ww : 1), ev.button.y * (float)h / (wh ? wh : 1));
            }
            break;
        case SDL_CONTROLLERDEVICEADDED: pad_open(); break;
        case SDL_CONTROLLERDEVICEREMOVED:
            if (pad && !SDL_GameControllerGetAttached(pad)) { SDL_GameControllerClose(pad); pad = NULL; pad_open(); }
            break;
        case SDL_CONTROLLERBUTTONUP:
            if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER && pad_free_button(ev.cbutton.button)) rewinding = 0;
            break;
        case SDL_CONTROLLERAXISMOTION:
            if (smenu_is_open() && (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX || ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY)) {
                int v = ev.caxis.value, *st = ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX ? &stick_x : &stick_y;
                int now = v < -20000 ? -1 : v > 20000 ? 1 : (v > -12000 && v < 12000) ? 0 : *st;
                if (now != *st && now) {
                    if (st == &stick_x) smenu_input(now < 0 ? SMENU_LEFT : SMENU_RIGHT);
                    else smenu_input(now < 0 ? SMENU_UP : SMENU_DOWN);
                }
                *st = now;
            }
            break;
        case SDL_CONTROLLERBUTTONDOWN: {
            int b = ev.cbutton.button;
            if (bind_wait >= 0) { bind_button(b); break; }     /* the Controls page waits for one */
            if (smenu_is_open()) {
                if (b == SDL_CONTROLLER_BUTTON_DPAD_UP) smenu_input(SMENU_UP);
                if (b == SDL_CONTROLLER_BUTTON_DPAD_DOWN) smenu_input(SMENU_DOWN);
                if (b == SDL_CONTROLLER_BUTTON_DPAD_LEFT) smenu_input(SMENU_LEFT);
                if (b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) smenu_input(SMENU_RIGHT);
                if (b == SDL_CONTROLLER_BUTTON_A) smenu_input(SMENU_OK);
                if (b == SDL_CONTROLLER_BUTTON_B || b == SDL_CONTROLLER_BUTTON_START || b == SDL_CONTROLLER_BUTTON_BACK) smenu_input(SMENU_CLOSE);
                break;
            }
            if (b == SDL_CONTROLLER_BUTTON_BACK && pad_back_free) { toggle_settings(); break; }
            if (cur && pad_free_button(b)) {
                if (b == SDL_CONTROLLER_BUTTON_RIGHTSTICK) { state_save(); break; }
                if (b == SDL_CONTROLLER_BUTTON_LEFTSTICK) { state_load(); break; }
                if (b == SDL_CONTROLLER_BUTTON_LEFTSHOULDER) { rewinding = cfg_now.rewind; break; }
            }
            if (!cur) {
                if (b == SDL_CONTROLLER_BUTTON_DPAD_UP) sel = (sel + MENU_N - 1) % MENU_N;
                if (b == SDL_CONTROLLER_BUTTON_DPAD_DOWN) sel = (sel + 1) % MENU_N;
                if (b == SDL_CONTROLLER_BUTTON_START || b == SDL_CONTROLLER_BUTTON_A) menu_activate(sel);
            }
            break; }
        case SDL_KEYDOWN: case SDL_KEYUP: {
            SDL_Scancode s = ev.key.keysym.scancode;
            int down = ev.type == SDL_KEYDOWN;
            if (bind_wait >= 0) {       /* the Controls page waits for a key: Esc, F12 or Back cancel */
                if (!down || ev.key.repeat) break;
                if (s == SDL_SCANCODE_ESCAPE || s == SDL_SCANCODE_F12 || s == SDL_SCANCODE_AC_BACK) bind_wait = -1;
                else bind_key(s);
                break;
            }
            if (down && (s == SDL_SCANCODE_F11 || (s == SDL_SCANCODE_RETURN && (ev.key.keysym.mod & KMOD_ALT)))) {
                if (!ev.key.repeat) set_fullscreen(!cfg_now.fullscreen);
                break;
            }
            if (down && s == SDL_SCANCODE_F12) { if (!ev.key.repeat) toggle_settings(); break; }
            /* Android's Back (SDL delivers it as AC_BACK and keeps it from the system): in the
               settings a step back (a page, then closed), on the game list quit, in a game the
               settings, as MENU does */
            if (s == SDL_SCANCODE_AC_BACK) {
                if (!down || ev.key.repeat) break;
                if (smenu_is_open()) smenu_input(SMENU_CLOSE);
                else if (!cur) quit = 1;
                else toggle_settings();
                break;
            }
            if (smenu_is_open()) {
                if (!down) break;
                if (s == SDL_SCANCODE_UP) smenu_input(SMENU_UP);
                if (s == SDL_SCANCODE_DOWN) smenu_input(SMENU_DOWN);
                if (s == SDL_SCANCODE_LEFT) smenu_input(SMENU_LEFT);
                if (s == SDL_SCANCODE_RIGHT) smenu_input(SMENU_RIGHT);
                if (s == SDL_SCANCODE_RETURN || s == SDL_SCANCODE_KP_ENTER || s == SDL_SCANCODE_SPACE) smenu_input(SMENU_OK);
                if (s == SDL_SCANCODE_ESCAPE || s == SDL_SCANCODE_BACKSPACE) smenu_input(SMENU_CLOSE);
                break;
            }
            if (!cur) {
                if (!down) break;
                if (s == SDL_SCANCODE_UP) sel = (sel + MENU_N - 1) % MENU_N;
                if (s == SDL_SCANCODE_DOWN) sel = (sel + 1) % MENU_N;
                if (s == SDL_SCANCODE_RETURN) menu_activate(sel);
                if (s == SDL_SCANCODE_ESCAPE) quit = 1;
                break;
            }
            if (s == SDL_SCANCODE_BACKSPACE && !key_map[s]) { rewinding = down && cfg_now.rewind; break; }
            if (down && !ev.key.repeat && !key_map[s]) {
                if (s == SDL_SCANCODE_F5) { state_save(); break; }
                if (s == SDL_SCANCODE_F7) { state_load(); break; }
                if (s == SDL_SCANCODE_F6) { slot_move(-1); break; }
                if (s == SDL_SCANCODE_F8) { slot_move(1); break; }
                if (s == SDL_SCANCODE_F3) { state_restart(); break; }
            }
            if (!key_map[s] && (s == SDL_SCANCODE_F3 || (s >= SDL_SCANCODE_F5 && s <= SDL_SCANCODE_F8))) break;
            if (ev.key.repeat) break;
            uint8_t sc = key_map[s] ? key_map[s] : pc_scancode(s);
            /* a release only for a key the game saw go down (not the Enter that closed the settings) */
            if (sc && (down || sc_down[sc])) game_key(down ? sc : sc | 0x80);
            break; }
        }
        take_requests();
    }
}

/* draw the game list or the game's screen, then wait for the next 60th of a second */
/* the pack folder for the game running (engine/packs.h): [video] packs_folder, else packs/
   found as music/ is; "" when neither packs nor the dump is on */
static void packs_sync(void)
{
    static char now[1300];
    static int now_rep, now_dump;
    char want[1300] = "";
    int rep = cfg_now.packs, dump = cfg_now.pack_dump;
    if (cur && (rep || dump)) {
        char d[1200];
        if (packs_dir[0]) data_path(packs_dir, d, sizeof d);
        else folder_find("packs", d, sizeof d);
        snprintf(want, sizeof want, "%s/%s", d, cur->m->id);
    }
    if (!strcmp(want, now) && rep == now_rep && dump == now_dump) return;
    memcpy(now, want, sizeof now);
    now_rep = rep; now_dump = dump;
    eng_pack_folder(want[0] ? want : NULL, rep, dump);
}

/* the Enhanced picture (engine/scene.h) into wide_rgb, as the settings say; 0 if the scene
   cannot rebuild this frame (the Original picture is shown). behind: the interpolation, 0 the
   frame now, toward 1 the frame before */
static uint8_t *wide_rgb;
static int wide_now, scale_now, wide_ok;     /* wide_ok: wide_rgb holds an Enhanced picture */
static long hold_last = -1;                  /* the last frame a screen held the stage */
static int hold_placed, hold_dx, hold_dy;     /* where the game's picture goes on the kept one (game pixels) */
static uint8_t *hold_keep;                     /* the kept Enhanced picture as it was when the hold began */

static uint8_t hold_from[320 * 200 * 3];       /* the game's own picture of the frame the kept one shows */
static int hold_sx, hold_sy;                   /* and where it falls in the kept one (output pixels) */

/* the move of the game's picture (gfx_rgb) from the one the kept picture shows (hold_from):
   within a little, what the most of its pixels agree on; none unless clearly better */
static void hold_place(int lines)
{
    enum { RX = 16, RY = 4 };
    int best = -1, bdx = 0, bdy = 0, at0 = 0;
    for (int dy = -RY; dy <= RY; dy++)
        for (int dx = -RX; dx <= RX; dx++) {
            int same = 0;
            for (int y = 0; y < lines; y += 2) {
                int fy = y + dy;
                if (fy < 0 || fy >= lines) continue;
                const uint8_t *in = gfx_rgb + (size_t)y * 320 * 3, *from = hold_from + (size_t)fy * 320 * 3;
                for (int x = 0; x < 320; x += 2) {
                    int fx = x + dx;
                    if (fx >= 0 && fx < 320) same += !memcmp(in + 3 * x, from + 3 * fx, 3);
                }
            }
            if (!dx && !dy) at0 = same;
            if (same > best) { best = same; bdx = dx; bdy = dy; }
        }
    /* a clear win over staying put (a twentieth more of the picture), or stay put */
    if (best - at0 < 320 / 2 * lines / 2 / 20) bdx = bdy = 0;
    hold_dx = bdx; hold_dy = bdy;
}
static int enhanced_picture(double behind)
{
    EngSceneView v;
    memset(&v, 0, sizeof v);
    v.smooth = cfg_now.smooth;
    v.wide = cfg_now.wide ? scr_wide_sides() : 0;
    /* Wide: the sides are play area, not dimmed (but where it falls back: a boss room) */
    v.dim = cfg_now.wide == WIDE_PLAY && eng_view_extra_now() > 0 ? 100 : cfg_now.side_dim;
    v.hud_edge = cfg_now.hud_edge;
    v.look = cfg_now.card_colors ? VT_CARD_EGA : -1;
    v.scale = cfg_clamp(cfg_now.upscale, 1, ENG_UPSCALE_MAX);
    v.filter_sprites = cfg_now.up_sprites;
    v.filter_tiles = cfg_now.up_tiles;
    v.behind = behind;
    packs_sync();
    if (!wide_rgb && !(wide_rgb = (uint8_t *)malloc((size_t)(320 + 2 * 160) * 200 * 3 * ENG_UPSCALE_MAX * ENG_UPSCALE_MAX))) return 0;
    if (!eng_scene_picture(wide_rgb, &v)) {
        /* a screen over a stage that waits (the weapon menu, pause, a question; the game says so:
           eng_scene_holding): the stage does not change under it, so the last Enhanced picture
           stays around the original one (in the middle, menu and all), and widescreen stays */
        if (eng_scene_holding()) hold_last = (long)eng_clock_frame();
        /* (the frame the screen goes too, before the stage is drawn again: still kept) */
        if (!wide_ok || hold_last < 0 || (long)eng_clock_frame() - hold_last > 2 || v.wide != wide_now || v.scale != scale_now) return 0;
        int n = scale_now, ow = (320 + 2 * wide_now) * n, lines = eng_scene_lines() * n;
        /* the game may have moved the stage once more before its screen came (the picture kept
           is a step behind): its picture goes where its stage meets the kept one */
        size_t sz = (size_t)ow * lines * 3;
        if (!hold_keep && !(hold_keep = (uint8_t *)malloc((size_t)(320 + 2 * 160) * 200 * 3 * ENG_UPSCALE_MAX * ENG_UPSCALE_MAX))) return 0;
        if (!hold_placed) { hold_place(lines / n); hold_placed = 1; memcpy(hold_keep, wide_rgb, sz); }
        else memcpy(wide_rgb, hold_keep, sz);
        /* only what the game's picture has that its picture of the kept frame has not (the menu,
           a message, what moved) goes on: elsewhere the kept picture is the same stage, with its
           upscaling and packs. What differs is closed over gaps of HOLD_GAP pixels (a menu's
           colour that the stage has too) so that what goes on goes whole */
        enum { HOLD_GAP = 3 };
        static uint8_t differ[200][320], grown[200][320];
        int gl = lines / n;
        for (int gy = 0; gy < gl; gy++) {
            int fy = gy + hold_dy;
            const uint8_t *in = gfx_rgb + (size_t)gy * 320 * 3;
            for (int gx = 0; gx < 320; gx++) {
                int fx = gx + hold_dx;
                differ[gy][gx] = fy < 0 || fy >= gl || fx < 0 || fx >= 320 ||
                                 memcmp(in + 3 * gx, hold_from + ((size_t)fy * 320 + fx) * 3, 3) != 0;
            }
        }
        /* closing: grown (dilated), then kept only where all around is grown (eroded) */
        for (int pass = 0; pass < 2; pass++) {
            uint8_t (*src)[320] = pass ? grown : differ, (*dst)[320] = pass ? differ : grown;
            static uint8_t row[200][320];
            for (int y = 0; y < gl; y++)            /* across, then down */
                for (int x = 0; x < 320; x++) {
                    int v = pass;
                    for (int k = -HOLD_GAP; k <= HOLD_GAP; k++) {
                        int xx = x + k, b = xx < 0 || xx >= 320 ? pass : src[y][xx];
                        v = pass ? v & b : v | b;
                    }
                    row[y][x] = (uint8_t)v;
                }
            for (int y = 0; y < gl; y++)
                for (int x = 0; x < 320; x++) {
                    int v = pass;
                    for (int k = -HOLD_GAP; k <= HOLD_GAP; k++) {
                        int yy = y + k, b = yy < 0 || yy >= gl ? pass : row[yy][x];
                        v = pass ? v & b : v | b;
                    }
                    dst[y][x] = (uint8_t)v;
                }
        }
        /* upscaled, a pixel's block takes from its neighbours' (smoothed edges): one more pixel
           around what differs, or the kept picture's edges of what moved stay */
        if (n > 1) {
            memcpy(grown, differ, sizeof grown);
            for (int y = 0; y < gl; y++)
                for (int x = 0; x < 320; x++)
                    if (!grown[y][x])
                        for (int k = -1; k <= 1 && !differ[y][x]; k++)
                            for (int j = -1; j <= 1; j++) {
                                int yy = y + k, xx = x + j;
                                if (yy >= 0 && yy < gl && xx >= 0 && xx < 320 && grown[yy][xx]) { differ[y][x] = 1; break; }
                            }
        }
        /* the game's pixel (gx, gy) is the kept frame's (gx + hold_dx, ...), which the kept
           picture has at its own place moved by (hold_sx, hold_sy) */
        int dx = hold_dx * n + hold_sx, dy = hold_dy * n + hold_sy;
        for (int gy = 0; gy < gl; gy++)
            for (int gx = 0; gx < 320; gx++) {
                if (!differ[gy][gx]) continue;
                const uint8_t *c = gfx_rgb + ((size_t)gy * 320 + gx) * 3;
                for (int yy = 0; yy < n; yy++) {
                    int oy = gy * n + yy + dy;
                    if (oy < 0 || oy >= lines) continue;
                    for (int xx = 0; xx < n; xx++) {
                        int ox = (gx + wide_now) * n + xx + dx;
                        if (ox >= 0 && ox < ow) memcpy(wide_rgb + ((size_t)oy * ow + ox) * 3, c, 3);
                    }
                }
            }
        eng_scene_hud_home(wide_rgb, ow, gfx_rgb, dx, dy);     /* HUD Edge: the bars stay at the edge */
        return 1;
    }
    hold_placed = 0;
    memcpy(hold_from, gfx_rgb, sizeof hold_from);      /* (the game's picture of this one) */
    eng_scene_shift(&hold_sx, &hold_sy);
    hold_last = eng_scene_holding() ? (long)eng_clock_frame() : -1;
    wide_now = v.wide;
    scale_now = v.scale;
    wide_ok = 1;
    return 1;
}

/* the high-refresh interpolation: pictures between the game frame before and this one, each at
   the display's next refresh (vsync). A game frame can take several retraces (F2's slowdown:
   2 from 8, 3 from 20): the pictures go from the frame before to this one over all of them,
   each drawn where its time falls, not at a fixed step, so motion is even at any refresh rate.
   --subframes n (tests) draws n - 1 of them a retrace, at fixed steps, without waiting */
static unsigned long interp_at, interp_gap = 1;     /* the retrace of the last new frame; retraces since the one before */

static void interp_latch(void)
{
    unsigned long r = (unsigned long)eng_clock_frame();
    if (!eng_scene_latch()) return;
    unsigned long g = r - interp_at;
    interp_gap = g < 1 ? 1 : g > 4 ? 4 : g;          /* a longer wait (a pause) is not a pace */
    interp_at = r;
}

/* how far back toward the frame before: f is how far into this retrace (0 its start, 1 its end) */
static double interp_behind(double f)
{
    double into = (double)((unsigned long)eng_clock_frame() - interp_at) + (f < 0 ? 0 : f > 1 ? 1 : f);
    return into >= interp_gap ? 0 : 1.0 - into / interp_gap;
}

static void interpolate(void)
{
    int hz = refresh_hz ? refresh_hz : scr_refresh_hz();
    Uint64 slot = freq / 60, per = freq / (Uint64)(hz > 0 ? hz : 60), end = next + slot;
    for (int i = 1; i < (subframes ? subframes : 9); i++) {
        Uint64 now = SDL_GetPerformanceCounter();
        /* room for this picture and the retrace's own before the retrace's time is up */
        if (!subframes && now + 2 * per > end + per / 4) return;
        double f = subframes ? (double)i / subframes : (double)(now + per - (end - slot)) / (double)slot;
        if (!enhanced_picture(interp_behind(f))) return;
        scr_picture_scaled(wide_rgb, (320 + 2 * wide_now) * scale_now, 200 * scale_now, scale_now);
        touch_draw(cur != NULL);
        int w, h;
        scr_output_size(&w, &h);
        smenu_draw(w, h);
        int last = max_frames && frame + 1 >= max_frames;
        scr_present(last && shot && shot_sub == i ? shot : NULL);
        if (subframes) continue;
        /* without vsync the swap does not wait: wait here for the next picture's time */
        Uint64 due = now + per;
        now = SDL_GetPerformanceCounter();
        if (now < due) SDL_Delay((Uint32)((due - now) * 1000 / freq));
    }
}

static void present(void)
{
    static Uint64 prev_end;
    Uint64 draw0 = SDL_GetPerformanceCounter();
    int text = !cur || eng_image_text_mode();
    if (!cur) draw_menu(sel);
    else if (text) draw_text(eng_image_text());
    else {
        eng_image_picture(gfx_rgb);
        if (selfcheck) eng_scene_check(gfx_rgb, (long)eng_clock_frame(), selfcheck_dump);
    }
    int interp = !text && cfg_now.renderer && cfg_now.interp && !smenu_is_open();
    if (!text && cfg_now.renderer) {
        interp_latch();
        if (interp) interpolate();
    }
    if (text) scr_picture(text_rgb, 640, 400);
    else if (cfg_now.renderer && enhanced_picture(interp ? interp_behind(1) : 0)) scr_picture_scaled(wide_rgb, (320 + 2 * wide_now) * scale_now, 200 * scale_now, scale_now);
    else scr_picture(gfx_rgb, 320, 200);
#ifdef __ANDROID__
    atouch_frame(cur != NULL && !smenu_is_open(), cfg_now.touch_mode, cfg_now.touch_size, cfg_now.touch_opacity);
#else
    touch_draw(cur != NULL);
#endif
    if (cur) msg_draw();
    if (cfg_now.show_fps) fps_draw();
    timing_line();
    int w, h;
    scr_output_size(&w, &h);
    smenu_draw(w, h);
    /* the last frame of a test run: the whole output as shown, filters and overlays and all */
    scr_present(max_frames && frame + 1 >= max_frames && shot && !shot_sub ? shot : NULL);
    if (max_frames && ++frame >= max_frames) quit = 1;
    /* 60 frames a second whatever the display does */
    next += freq / 60;
    Uint64 now = SDL_GetPerformanceCounter();
    slow_draw += now - draw0;
    if (now < next && !fast) {
        Uint32 ms = (Uint32)((next - now) * 1000 / freq);
        SDL_Delay(ms);
        Uint64 after = SDL_GetPerformanceCounter(), asked = (Uint64)ms * freq / 1000;
        slow_sleep += after - now;
        if (after - now > asked) slow_over += after - now - asked;
        now = after;
    } else if (now - next > freq / 4) next = now;
    slow_check(prev_end ? now - prev_end : 0);
    prev_end = now;
}

/* a frame of the game has ended */
static void game_frame(void)
{
    aud_flush();
    handle_events();
    while (smenu_is_open() && cur && !quit) {   /* the settings are open: the game waits */
        present();
        handle_events();
    }
    if (!cur || quit) return;
    long now = (long)eng_clock_frame();
    for (int i = 0; i < nscript; i++)
        if (script[i].frame == now) {
            if (script[i].code == SCRIPT_MENU) toggle_settings();
            else if (script[i].code >= SCRIPT_SAVE && script[i].code <= SCRIPT_BACK) {
                int c = script[i].code;
                script[i].frame = -1;
                if (c == SCRIPT_SAVE) state_save();
                if (c == SCRIPT_LOAD) state_load();
                if (c == SCRIPT_RESTART) state_restart();
                if (c == SCRIPT_BACK) { eng_rewind_back(); keys_after_load(1); }
                if ((long)eng_clock_frame() != now) break;     /* another time now */
            } else game_key(script[i].code);
        }
    slowdown_sync();
    game_god_mode = cfg_now.god;           /* God mode (the settings): no damage */
    if (pokes_on && (long)eng_clock_frame() == now)
        for (int i = 0; i < npokes; i++) if (pokes[i].frame == now) eng_poke(pokes[i].off, pokes[i].val, pokes[i].word);
    pad_poll();
    /* the input is in: on to the end of the retrace, where the EGA shows the frame (its panning
       is set in the retrace, after the start address: taken at the retrace's start, the picture
       jumped a few pixels when the scrolling started or stopped), then show it */
    if (!eng_picture()) return;
    present();
}

/* what the log should say about the system, for reports */
static void log_system(void)
{
    SDL_version v;
    SDL_GetVersion(&v);
    SDL_Log("mmdos-duo on %s, SDL %d.%d.%d, video %s, audio %s", SDL_GetPlatform(), v.major, v.minor, v.patch,
            SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "none",
            SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "none");
    char *base = SDL_GetBasePath();
    SDL_Log("program folder: %s", base ? base : "(unknown)");
    SDL_free(base);
    SDL_Log("data folder: %s (%s)", data_dir, data_portable ? "portable" : "the user's own");
    SDL_Log("settings: %s%s", cfg_path, file_exists(cfg_path) ? "" : " (not there yet)");
}

int main(int argc, char **argv)
{
    const char *ini = NULL, *wav = NULL, *log_ctx = NULL, *state = NULL, *seq_check = NULL, *log_given = NULL;
    for (int i = 1; i + 1 < argc; i++) {
        if (!strcmp(argv[i], "--frames")) max_frames = max_frames_cli = atol(argv[i + 1]);
        if (!strcmp(argv[i], "--shot")) shot = argv[i + 1];
        if (!strcmp(argv[i], "--script")) load_script(argv[i + 1]);
        if (!strcmp(argv[i], "--ini")) ini = argv[i + 1];
        if (!strcmp(argv[i], "--log")) log_given = argv[i + 1];
        if (!strcmp(argv[i], "--wav")) wav = argv[i + 1];
        if (!strcmp(argv[i], "--log-context")) log_ctx = argv[i + 1];
        if (!strcmp(argv[i], "--selfcheck-dump")) { selfcheck = 1; selfcheck_dump = argv[i + 1]; }
        if (!strcmp(argv[i], "--state")) state = argv[i + 1];
        if (!strcmp(argv[i], "--seq-check")) seq_check = argv[i + 1];
        if (!strcmp(argv[i], "--subframes")) subframes = atoi(argv[i + 1]);
        if (!strcmp(argv[i], "--shot-sub")) shot_sub = atoi(argv[i + 1]);
        if (!strcmp(argv[i], "--load")) load_file = argv[i + 1];
        if (!strcmp(argv[i], "--save-at") && i + 2 < argc) { save_at = atol(argv[i + 1]); save_at_file = argv[i + 2]; }
        if (!strcmp(argv[i], "--timing")) timing_out = eng_fopen(argv[i + 1], "w");
    }
    data_find(ini);
    log_open(log_given);
    /* the picture is a must; sound and gamepads are not (a system without them still plays) */
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { fatal("Cannot start the video", SDL_GetError()); return 1; }
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) SDL_Log("no sound: %s", SDL_GetError());
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0) SDL_Log("no gamepads: %s", SDL_GetError());
    log_system();
    find_games(argc, argv);
    config_load();
    cfg_ini = cfg_now;
    if (!cli_settings(argc, argv)) { SDL_Quit(); return 0; }
    cfg_cli = cfg_now;
    music_find();
    if (log_ctx) eng_log_context(log_ctx);
    if (state) eng_state_log(state);
    if (seq_check) eng_seq_check_open(seq_check);
    Uint32 flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
#ifndef __ANDROID__
    if (cfg_now.fullscreen) flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
#endif
    win = scr_open("mmdos-duo", 960, 720, flags);
    if (!win && (flags & SDL_WINDOW_FULLSCREEN_DESKTOP)) {     /* some systems: not full screen straight away */
        SDL_Log("full screen window failed (%s): windowed", SDL_GetError());
        win = scr_open("mmdos-duo", 960, 720, flags & ~SDL_WINDOW_FULLSCREEN_DESKTOP);
    }
    if (!win) { fatal("Cannot open the window", SDL_GetError()); return 1; }
    aud_open();
    if (wav) aud_wav_open(wav);
    pad_open();

    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--touch")) touch_on = 1;
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--pokes")) pokes_on = 1;
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--fast")) fast = 1;
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--selfcheck")) selfcheck = 1;
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--selfcheck-hd")) { selfcheck = 1; eng_scene_force_hd = 1; }
    for (int k = 0; k < NGAMES; k++) if (games[k].dir[0]) { sel = k; break; }
#ifdef __ANDROID__
    /* no games yet (the first start): ask for their folder straight away */
    int any = 0;
    for (int k = 0; k < NGAMES; k++) any |= games[k].dir[0] != 0;
    if (!any) { sel = NGAMES; folder_pick(); }
#endif
    /* a game named on the command line (mm1 or mm3) starts right away */
    for (int i = 1; i < argc; i++) for (int k = 0; k < NGAMES; k++)
        if (!strcmp(argv[i], games[k].m->id) && games[k].dir[0]) { sel = k; start_game(&games[k]); }

    freq = SDL_GetPerformanceFrequency();
    next = SDL_GetPerformanceCounter();
    while (!quit) {
        if (cur) {
            rewind_setup();
            view_extra_sync();
            if (load_file) {                /* --load: from that state on (the input before it is in it) */
                char err[160];
                if (!eng_state_load(load_file, err, sizeof err)) { fatal(load_file, err); return 1; }
                frame = (long)eng_clock_frame();
                keys_after_load(0);
                load_file = NULL;
            } else
                for (int i = 0; i < nscript; i++)
                    if (script[i].frame == 0) {
                        if (script[i].code == SCRIPT_MENU) toggle_settings();
                        else if (script[i].code < SCRIPT_SAVE) game_key(script[i].code);
                    }
            int back = 0;
            while (!quit && cur) {
                if (rewinding) {            /* back in time: a state every other frame, shown */
                    if (!(back++ & 1) && !eng_rewind_back()) rewinding = 0;
                    present();
                    handle_events();
                    continue;
                }
                if (back) { keys_after_load(1); back = 0; }
                view_extra_sync();
                Uint64 emu0 = SDL_GetPerformanceCounter();
                int ran = eng_frame();
                slow_emu += SDL_GetPerformanceCounter() - emu0;
                if (!ran) break;
                game_frame();
                if (save_at >= 0 && (long)eng_clock_frame() == save_at) {
                    char err[160];
                    if (!eng_state_save(save_at_file, err, sizeof err)) fprintf(stderr, "%s: %s\n", save_at_file, err);
                }
            }
            eng_stop();
            if (slow_unsaved && !max_frames) cfg_save();    /* F1/F2 changed the slowdown */
            slow_unsaved = 0;
            cur = NULL;                 /* back to the list from the settings, quit, or the game went back to DOS */
            continue;
        }
#ifdef __ANDROID__
        char want[8];
        if (folder_poll(argc, argv, want, sizeof want)) {
            music_find();               /* a music folder may have come with the games */
            for (int k = 0; k < NGAMES; k++) if (games[k].dir[0]) { sel = k; break; }
            for (int k = 0; k < NGAMES; k++)    /* Play in the launcher */
                if (!strcmp(want, games[k].m->id) && games[k].dir[0]) { sel = k; start_game(&games[k]); }
            if (cur) continue;
        }
#endif
        present();
        handle_events();
    }
    smenu_close();                      /* saves changed settings */
    if (max_frames) printf("frames %ld, speaker changes %ld\n", frame, eng_audio_changes);
    if (selfcheck) {
        const EngSceneStats *st = eng_scene_stats();
        printf("selfcheck: frames %ld enhanced %ld fallback %ld mismatched %ld first-mismatch %ld\n",
               st->frames, st->enhanced, st->fallback, st->mismatched, st->first_mismatch);
    }
    if (pad) SDL_GameControllerClose(pad);
    aud_close();
    eng_log_close();
    eng_state_close();
    if (seq_check) eng_seq_check_close(NULL);
    scr_close();
    SDL_Log("closed");
    if (log_file) fclose(log_file);
    log_file = NULL;
    SDL_Quit();
    return 0;
}
