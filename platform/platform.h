/* platform.h - what the parts of the mmdos-duo platform layer (SDL2) share: the settings, the
 * picture (render.c: OpenGL, or SDL_Renderer when OpenGL is not there), the overlay drawn over it
 * (touch controls, settings menu), the sound device (sound.c: it pulls the engine's samples,
 * engine/audio) and the settings menu (menu.c). The games run on the engine (engine/engine.h). */
#ifndef MMDOS_PLATFORM_H
#define MMDOS_PLATFORM_H
#include <SDL.h>
#include <stdint.h>
#include "../engine/engine.h"

/* ---------------- settings (mmdos-duo.ini, [video] and [sound]) ---------------- */
enum { DISPLAY_DEFAULT, DISPLAY_STRETCH, DISPLAY_INTEGER, DISPLAY_COUNT };
enum { FILTER_OFF, FILTER_LCD, FILTER_CRT, FILTER_CRT_CURVED, FILTER_SCANLINES, FILTER_XBR, FILTER_COUNT };
enum { LOOK_DEFAULT, LOOK_VIVID, LOOK_WARM, LOOK_COOL, LOOK_CINEMATIC, LOOK_MUTED, LOOK_COUNT };
enum { REVERB_OFF = ENG_REVERB_OFF, REVERB_LOW, REVERB_MEDIUM, REVERB_HIGH, REVERB_COUNT };
/* Widescreen: off, dimmed sides (view only), Wide (the play area as wide: changes play) */
enum { WIDE_OFF, WIDE_DIMMED, WIDE_PLAY, WIDE_COUNT };

typedef struct {
    int display;        /* DISPLAY_* */
    int square;         /* 1: square pixels (16:10) instead of 4:3 */
    int fullscreen;
    int filter;         /* FILTER_* (OpenGL only) */
    int look;           /* LOOK_* colour look */
    int brightness;     /* percent, 50 to 150 */
    int opengl;         /* 0: always the plain SDL_Renderer picture */
    int volume;         /* 0 to 100 */
    int speaker;        /* a small speaker's gentle low pass */
    int soft;           /* the square rounded toward a warmer wave */
    int stereo;         /* stereo width (chorus) */
    int reverb;         /* REVERB_* */
    int bass;           /* bass boost */
    int bandlimit;      /* 1: band-limited square (no aliasing); 0: the plain square of before */
    int kind_volume[ENG_KINDS];     /* percent, per kind of sound (engine/games.c) */
    int music;          /* custom music on ([music] maps the tracks) */
    int music_volume;   /* 0 to 100 */
    int music_duck;     /* percent the music goes down to under the effects (100: not at all) */
    int music_mute_jingles; /* the game's jingles silent while a track plays */
    int music_fade_ms;  /* fade between tracks */
    int enhanced;       /* the Enhanced sound path: the game's sounds on voices (engine/audio) */
    int channels;       /* voices, 1 to ENG_MAX_CHANNELS */
    int instruments;    /* each kind of sound its instrument (inst), with envelopes */
    int inst[ENG_KINDS];            /* ENG_INST_* */
    int chorus;         /* a detuned second oscillator on each voice */
    int positional;     /* sounds panned by where their source is on the screen */
    int renderer;       /* 1: the Enhanced picture, rebuilt from the scene (engine/scene.h), where it can be */
    int smooth;         /* Enhanced: the camera and sprites at 1-pixel steps */
    int wide;           /* Enhanced: widescreen (16:9), WIDE_*: off, the map drawn beyond the view at
                           the sides (dimmed), or the play area that wide (Wide: changes play) */
    int hud_edge;       /* widescreen: the energy bars at the picture's edge (0: their 4:3 place) */
    int side_dim;       /* the sides' brightness, percent */
    int card_colors;    /* Enhanced: 0 the card's own colours, 1 EGA's */
    int interp;         /* Enhanced: drawn at the monitor's refresh, between the game's frames */
    int upscale;        /* Enhanced: the picture's pixels a pixel, 1 (off) to 4: sharper layers */
    int up_sprites, up_tiles;       /* how each layer is scaled: ENG_UPSCALE_* (engine/upscale.h) */
    int packs;          /* Enhanced: replacement images from packs/<game>/ (engine/packs.h) */
    int pack_dump;      /* Enhanced: write the images on the screen to packs/<game>/dump/ */
    int rewind;         /* save states: keep the last seconds for rewind (Backspace) */
    int rewind_seconds; /* how many */
    int show_fps;       /* the frame rates in a corner */
    int slowdown;       /* the games' F1/F2 slowdown, kept: 0 the original's pace */
    int god;            /* God mode: the player takes no damage ([game] god) */
    int touch_mode;     /* Android: the touch controls, ATOUCH_* (android_touch.h): auto, always, off */
    int touch_size;     /* Android: their size, descore's step 0 to 8 (2: 100%) */
    int touch_opacity;  /* Android: their opacity, percent, 30 to 100 */
#define SLOWDOWN_STEPS 64               /* the games' own top (F2 stops there) */
} ClientSettings;

extern ClientSettings cfg_now;
extern const ClientSettings cfg_defaults;
extern const char *const cfg_filter_names[FILTER_COUNT];
extern const char *const cfg_look_names[LOOK_COUNT];
extern const char *const cfg_display_names[DISPLAY_COUNT];
extern const char *const cfg_reverb_names[REVERB_COUNT];
extern const char *const cfg_upscale_names[];   /* ENG_UPSCALE_COUNT of them */
extern const char *const cfg_touch_names[3];     /* the touch controls' modes */
extern const char *const cfg_touch_sizes[9];     /* their sizes */
void cfg_save(void);                    /* main.c: writes [video] and [sound] to the ini */

/* ---------------- the picture (render.c) ---------------- */
/* make the window and the renderer: OpenGL if it can (and cfg_now.opengl), else SDL_Renderer.
   Returns the window or NULL. */
SDL_Window *scr_open(const char *title, int w, int h, Uint32 flags);
int scr_is_gl(void);
void scr_output_size(int *w, int *h);   /* drawable pixels */
/* where the picture goes in a w x h output, as the Display setting says */
void scr_rect(int w, int h, int *x, int *y, int *vw, int *vh);
/* the sides a widescreen picture adds to 320 pixels, for the Aspect setting (16:9) */
int scr_wide_sides(void);
/* clear and draw the emulated screen (rgb: tw x th, 3 bytes a pixel; 640 x 400 text, else
   graphics: 200 lines, 320 pixels or more across) */
void scr_picture(const uint8_t *rgb, int tw, int th);
/* the same for a graphics picture of n pixels a pixel (the Enhanced picture scaled up): tw x th,
   seen as (tw / n) x (th / n) */
void scr_picture_scaled(const uint8_t *rgb, int tw, int th, int n);
/* the refresh rate of the window's display, Hz (0 if not known) */
int scr_refresh_hz(void);
/* finish the frame: the overlay, the screenshot (whole output as shown, filters and
   overlay included) if shot is not NULL, then show it */
void scr_present(const char *shot);
void scr_context_restore(void);         /* Android: make the GL objects again after a pause */
void scr_close(void);

/* overlay, in output pixels, drawn over the picture in the order given */
void olay_rect(float x, float y, float w, float h, Uint8 r, Uint8 g, Uint8 b, Uint8 a);
/* text in the 8x16 font, its pixels s by s, top left at (x, y) */
void olay_text(float x, float y, const char *t, float s, Uint8 r, Uint8 g, Uint8 b, Uint8 a);

/* ---------------- sound (sound.c) ---------------- */
void aud_open(void);
void aud_close(void);
void aud_flush(void);                   /* the engine's sound up to now, to the device (and WAV) */
int aud_wav_open(const char *path);     /* also write everything played to a WAV file */
void aud_wav_close(void);

/* ---------------- the settings menu (menu.c) ---------------- */
enum { SMENU_UP, SMENU_DOWN, SMENU_LEFT, SMENU_RIGHT, SMENU_OK, SMENU_CLOSE };
enum { SMENU_NONE, SMENU_TO_LIST, SMENU_QUIT, SMENU_FULLSCREEN, SMENU_STATE_SAVE, SMENU_STATE_LOAD, SMENU_RESTART, SMENU_REWIND };
extern int state_slot;                  /* main.c: the save state slot, 1 to 9 */
void smenu_open(int in_game);
int smenu_is_open(void);
void smenu_close(void);
void smenu_input(int what);
void smenu_tap(float x, float y);       /* output pixels */
void smenu_draw(int w, int h);
int smenu_take_request(void);           /* SMENU_TO_LIST, SMENU_QUIT or SMENU_FULLSCREEN, once */

/* the game's controls, for the menu's Controls page (main.c): 8 of them, Up to Esc */
enum { BIND_COUNT = 9 };
const char *bind_name(int c);
void bind_describe(int c, char *out, int n);    /* "Left,A / dpleft": keys, then gamepad buttons */
int bind_held(int c);                   /* held now on the keyboard or the gamepad */
const char *bind_pad_name(void);        /* the gamepad in use, or "none" */
void bind_start(int c);                 /* the next key or button pressed works control c (-1: stop) */
int bind_waiting(void);                 /* the control waiting, or -1 */
int bind_unsaved(void);                 /* changed since the ini was written */
void bind_clear_key(int c);             /* its extra key gone */
void bind_reset(void);                  /* as without [keys] and [pad] */

#endif
