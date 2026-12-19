/* menu.c - the settings menu (F12, Back on a gamepad, or MENU on the touch controls), drawn in
 * the overlay while the game waits. Changes are saved to mmdos-duo.ini when it closes. A tap on
 * the left half of a value steps it back, on the right half forward. */
#include "platform.h"
#include "../engine/upscale.h"
#include <stdio.h>
#include <string.h>

enum { PAGE_MAIN, PAGE_VOLUMES, PAGE_MUSIC, PAGE_VOICES, PAGE_VIDEO, PAGE_STATES, PAGE_CONTROLS, PAGE_ABOUT, PAGE_GAME, PAGE_DISPLAY, PAGE_SOUND, PAGE_COUNT };
/* DO_PAGE_* in the same order as PAGE_* */
enum { DO_NONE, DO_RESUME, DO_RESET, DO_LIST, DO_QUIT, DO_STATE_SAVE, DO_STATE_LOAD, DO_RESTART, DO_BIND, DO_BIND_RESET, DO_OPEN_URL,
       DO_PAGE_MAIN, DO_PAGE_VOLUMES, DO_PAGE_MUSIC, DO_PAGE_VOICES, DO_PAGE_VIDEO, DO_PAGE_STATES, DO_PAGE_CONTROLS, DO_PAGE_ABOUT,
       DO_PAGE_GAME, DO_PAGE_DISPLAY, DO_PAGE_SOUND };
static const char *const smenu_titles[PAGE_COUNT] = {
    "Settings", "Settings: sound volumes", "Settings: custom music", "Settings: enhanced sound",
    "Settings: enhanced video", "Save states", "Settings: controls", "About", "Settings: game",
    "Settings: display", "Settings: sound",
};

#define ABOUT_URL "https://github.com/wootbeer"

typedef struct {
    const char *label;
    int *value;                         /* a setting, NULL for actions */
    const char *const *names;           /* its choices, or NULL for numbers */
    int count, first, step;             /* numbers: count values from first by step */
    int action;
    const char *suffix;
    int control;                        /* DO_BIND: which control (main.c, bind_*) */
    int text;                           /* a line of text, not pickable: 1 normal, 2 bright */
} SmenuItem;

static int smenu_shown, smenu_in_game, smenu_sel, smenu_changed, smenu_request, smenu_page;
static SmenuItem smenu_items[48];
static int smenu_n;
static const char *const smenu_onoff[] = { "Off", "On" };
static const char *const smenu_aspect[] = { "4:3", "Square pixels" };
static const char *const smenu_jingles[] = { "Play", "Mute under music" };
static const char *const smenu_path[] = { "Original", "Enhanced" };
/* the Wide label changes with the renderer and where Wide falls back (boss rooms) */
static const char *smenu_wide[WIDE_COUNT] = { "Off", "Dimmed sides", "Wide (changes play)" };
static const char *const smenu_hud[] = { "Default", "Edge" };
static const char *const smenu_colors[] = { "The card's", "EGA" };
static float smenu_x, smenu_y, smenu_w, smenu_row, smenu_val_x;     /* where it was last drawn */
static int smenu_top, smenu_vis;        /* a page taller than the screen: its first row shown, rows shown */

static SmenuItem *smenu_add(const char *label)
{
    if (smenu_n == (int)(sizeof smenu_items / sizeof smenu_items[0])) smenu_n--;
    SmenuItem *it = &smenu_items[smenu_n++];
    memset(it, 0, sizeof *it);
    it->label = label;
    return it;
}

static void smenu_choice(const char *label, int *v, const char *const *names, int count)
{
    SmenuItem *it = smenu_add(label);
    it->value = v; it->names = names; it->count = count;
}

static void smenu_number(const char *label, int *v, int first, int step, int count, const char *suffix)
{
    SmenuItem *it = smenu_add(label);
    it->value = v; it->first = first; it->step = step; it->count = count; it->suffix = suffix;
}

static void smenu_action(const char *label, int what)
{
    smenu_add(label)->action = what;
}

static void smenu_text(const char *line, int bright)
{
    smenu_add(line)->text = 1 + bright;
}

/* the first pickable row from i on, going dir */
static int smenu_pickable(int i, int dir)
{
    for (int k = 0; k < smenu_n; k++, i = (i + dir + smenu_n) % smenu_n)
        if (!smenu_items[i].text) return i;
    return 0;
}

static void smenu_build_more(void);

static void smenu_build(void)
{
    smenu_n = 0;
    if (smenu_page == PAGE_VOLUMES) {
        /* per kind of sound (engine/games.c); 100% is the game's own level */
        for (int i = 0; i < ENG_KINDS; i++) smenu_number(eng_kind_names[i], &cfg_now.kind_volume[i], 0, 10, 11, "%");
        smenu_action("Back", DO_PAGE_MAIN);
        return;
    }
    if (smenu_page == PAGE_VOICES) {
        smenu_choice("Sound path", &cfg_now.enhanced, smenu_path, 2);
        smenu_number("Channels", &cfg_now.channels, 1, 1, ENG_MAX_CHANNELS, "");
        smenu_choice("Instruments", &cfg_now.instruments, smenu_onoff, 2);
        for (int i = 0; i < ENG_KINDS; i++) smenu_choice(eng_kind_names[i], &cfg_now.inst[i], eng_inst_names, ENG_INST_COUNT);
        smenu_choice("Chorus", &cfg_now.chorus, smenu_onoff, 2);
        smenu_choice("Positional stereo", &cfg_now.positional, smenu_onoff, 2);
        smenu_action("Back", DO_PAGE_MAIN);
        return;
    }
    if (smenu_page == PAGE_VIDEO) {
        smenu_choice("Renderer", &cfg_now.renderer, smenu_path, 2);
        smenu_wide[WIDE_PLAY] = !cfg_now.renderer ? "Wide (needs Enhanced)"
                              : smenu_in_game && eng_view_extra_want() > 0 && eng_view_extra_now() == 0 ? "Wide (dimmed here)"
                              : "Wide (changes play)";
        smenu_choice("Widescreen", &cfg_now.wide, (const char *const *)smenu_wide, WIDE_COUNT);
        smenu_choice("HUD", &cfg_now.hud_edge, smenu_hud, 2);
        smenu_number("Sides", &cfg_now.side_dim, 0, 10, 11, "%");
        smenu_choice("Colors", &cfg_now.card_colors, smenu_colors, 2);
        smenu_choice("Interpolation", &cfg_now.interp, smenu_onoff, 2);
        smenu_number("Upscale", &cfg_now.upscale, 1, 1, 4, "x");
        smenu_choice("Sprites", &cfg_now.up_sprites, cfg_upscale_names, ENG_UPSCALE_COUNT);
        smenu_choice("Tiles", &cfg_now.up_tiles, cfg_upscale_names, ENG_UPSCALE_COUNT);
        smenu_choice("Replacement packs", &cfg_now.packs, smenu_onoff, 2);
        smenu_choice("Dump images", &cfg_now.pack_dump, smenu_onoff, 2);
        smenu_action("Back", DO_PAGE_MAIN);
        return;
    }
    if (smenu_page == PAGE_MUSIC) {
        smenu_choice("Custom music", &cfg_now.music, smenu_onoff, 2);
        smenu_number("Music volume", &cfg_now.music_volume, 0, 5, 21, "%");
        smenu_number("Under effects", &cfg_now.music_duck, 20, 10, 9, "%");
        smenu_choice("Game jingles", &cfg_now.music_mute_jingles, smenu_jingles, 2);
        smenu_number("Fade", &cfg_now.music_fade_ms, 0, 250, 13, " ms");
        smenu_action("Back", DO_PAGE_MAIN);
        return;
    }
    if (smenu_page == PAGE_CONTROLS) {
        for (int c = 0; c < BIND_COUNT; c++) {
            SmenuItem *it = smenu_add(bind_name(c));
            it->action = DO_BIND;
            it->control = c;
        }
        smenu_action("Reset controls", DO_BIND_RESET);
#ifdef __ANDROID__
        smenu_choice("Touch controls", &cfg_now.touch_mode, cfg_touch_names, 3);
        smenu_choice("Touch size", &cfg_now.touch_size, cfg_touch_sizes, 9);
        smenu_number("Touch opacity", &cfg_now.touch_opacity, 30, 10, 8, "%");
#endif
        smenu_action("Back", DO_PAGE_MAIN);
        return;
    }
    if (smenu_page == PAGE_STATES) {
        if (smenu_in_game) {
            smenu_action("Save state", DO_STATE_SAVE);
            smenu_action("Load state", DO_STATE_LOAD);
            smenu_number("Slot", &state_slot, 1, 1, 9, "");
            smenu_action("Restart stage", DO_RESTART);
        }
        smenu_choice("Rewind", &cfg_now.rewind, smenu_onoff, 2);
        smenu_number("Rewind length", &cfg_now.rewind_seconds, 10, 10, 6, " s");
        smenu_action("Back", DO_PAGE_MAIN);
        return;
    }
    if (smenu_page == PAGE_ABOUT) {
        smenu_text("mmdos-duo " MMDOS_VERSION, 1);
        smenu_text("by wootbeer", 1);
        smenu_text("github.com/wootbeer", 0);
        smenu_text("", 0);
        smenu_text("Mega Man and Mega Man 3 for DOS, rebuilt", 0);
        smenu_text("in C from the original games. Mega Man is", 0);
        smenu_text("a trademark of Capcom; not affiliated.", 0);
        smenu_text("", 0);
        smenu_text("Thanks to:", 1);
        smenu_text("SDL2 (the SDL team)", 0);
        smenu_text("stb_image, stb_vorbis (Sean Barrett)", 0);
        smenu_text("dr_mp3, dr_flac, dr_wav (David Reid)", 0);
        smenu_text("minimp3 (lieff), DejaVu Sans Mono", 0);
        smenu_text("CRT (Timothy Lottes), LCD3x (Gigaherz)", 0);
        smenu_text("xBR-lv2 (Hyllian), Freeverb (Jezar)", 0);
        smenu_text("Scale2x/3x (Andrea Mazzoleni)", 0);
        smenu_text("", 0);
        smenu_action("Open github.com/wootbeer", DO_OPEN_URL);
        smenu_action("Back", DO_PAGE_MAIN);
        return;
    }
    if (smenu_page == PAGE_GAME || smenu_page == PAGE_DISPLAY || smenu_page == PAGE_SOUND) {
        smenu_build_more();
        return;
    }
    smenu_action("Resume", DO_RESUME);
    smenu_action("Save states...", DO_PAGE_STATES);
    smenu_action("Controls...", DO_PAGE_CONTROLS);
    smenu_action("Game...", DO_PAGE_GAME);
    smenu_action("Display...", DO_PAGE_DISPLAY);
    smenu_action("Enhanced video...", DO_PAGE_VIDEO);
    smenu_action("Sound...", DO_PAGE_SOUND);
    smenu_action("Sound volumes...", DO_PAGE_VOLUMES);
    smenu_action("Custom music...", DO_PAGE_MUSIC);
    smenu_action("Enhanced sound...", DO_PAGE_VOICES);
    smenu_action("About...", DO_PAGE_ABOUT);
    smenu_action("Reset to defaults", DO_RESET);
    if (smenu_in_game) smenu_action("Back to the game list", DO_LIST);
#ifndef __ANDROID__
    smenu_action("Quit", DO_QUIT);
#endif
}

/* the pages split from the main one */
static void smenu_build_more(void)
{
    if (smenu_page == PAGE_GAME) {
        smenu_number("Game speed", &cfg_now.speed, SPEED_MIN, SPEED_STEP, (SPEED_MAX - SPEED_MIN) / SPEED_STEP + 1, "%");
        smenu_number("Game slowdown", &cfg_now.slowdown, 0, 1, SLOWDOWN_STEPS + 1, "");
        smenu_choice("God mode", &cfg_now.god, smenu_onoff, 2);
        smenu_action("Back", DO_PAGE_MAIN);
        return;
    }
    if (smenu_page == PAGE_DISPLAY) {
        smenu_choice("Display", &cfg_now.display, cfg_display_names, DISPLAY_COUNT);
        smenu_choice("Aspect", &cfg_now.square, smenu_aspect, 2);
#ifndef __ANDROID__
        smenu_choice("Full screen", &cfg_now.fullscreen, smenu_onoff, 2);
#endif
        smenu_choice("Screen filter", &cfg_now.filter, cfg_filter_names, FILTER_COUNT);
        smenu_choice("Color", &cfg_now.look, cfg_look_names, LOOK_COUNT);
        smenu_number("Brightness", &cfg_now.brightness, 50, 5, 21, "%");
        smenu_choice("Show frame rate", &cfg_now.show_fps, smenu_onoff, 2);
        smenu_action("Back", DO_PAGE_MAIN);
        return;
    }
    /* PAGE_SOUND */
    smenu_number("Volume", &cfg_now.volume, 0, 5, 21, "");
    smenu_choice("Speaker tone", &cfg_now.speaker, smenu_onoff, 2);
    smenu_choice("Soft tone", &cfg_now.soft, smenu_onoff, 2);
    smenu_choice("Stereo", &cfg_now.stereo, smenu_onoff, 2);
    smenu_choice("Reverb", &cfg_now.reverb, cfg_reverb_names, REVERB_COUNT);
    smenu_choice("Bass boost", &cfg_now.bass, smenu_onoff, 2);
    smenu_action("Back", DO_PAGE_MAIN);
}

void smenu_open(int in_game)
{
    smenu_shown = 1;
    smenu_in_game = in_game;
    smenu_sel = 0;
    smenu_page = PAGE_MAIN;
    smenu_changed = 0;
    smenu_build();
}

int smenu_is_open(void) { return smenu_shown; }

void smenu_close(void)
{
    if (!smenu_shown) return;
    smenu_shown = 0;
    bind_start(-1);
    if (smenu_changed || bind_unsaved()) cfg_save();
    smenu_changed = 0;
}

int smenu_take_request(void)
{
    int r = smenu_request;
    smenu_request = SMENU_NONE;
    return r;
}

/* the value of a setting, as an index 0..count-1 */
static int smenu_index(const SmenuItem *it)
{
    int v = *it->value;
    int i = it->names ? v : (v - it->first) / it->step;
    return i < 0 ? 0 : i >= it->count ? it->count - 1 : i;
}

static void smenu_change(SmenuItem *it, int dir)
{
    int i = smenu_index(it) + dir;
    if (it->names) i = (i + it->count) % it->count;            /* choices go round */
    else i = i < 0 ? 0 : i >= it->count ? it->count - 1 : i;   /* numbers stop at the ends */
    int v = it->names ? i : it->first + i * it->step;
    if (v == *it->value) return;
    *it->value = v;
    if (it->value == &state_slot) return;          /* not a setting: not saved */
    smenu_changed = 1;
    if (it->value == &cfg_now.fullscreen) smenu_request = SMENU_FULLSCREEN;
    if (it->value == &cfg_now.rewind || it->value == &cfg_now.rewind_seconds) smenu_request = SMENU_REWIND;
}

static void smenu_do(SmenuItem *it)
{
    switch (it->action) {
    case DO_RESUME: smenu_close(); break;
    case DO_RESET: {
        int fs = cfg_now.fullscreen;
        cfg_now = cfg_defaults;
        cfg_now.fullscreen = fs;        /* a window change is a separate thing */
        smenu_changed = 1;
        break; }
    case DO_LIST: smenu_close(); smenu_request = SMENU_TO_LIST; break;
    case DO_QUIT: smenu_close(); smenu_request = SMENU_QUIT; break;
    case DO_STATE_SAVE: smenu_close(); smenu_request = SMENU_STATE_SAVE; break;
    case DO_STATE_LOAD: smenu_close(); smenu_request = SMENU_STATE_LOAD; break;
    case DO_RESTART: smenu_close(); smenu_request = SMENU_RESTART; break;
    case DO_BIND: bind_start(it->control); break;
    case DO_BIND_RESET: bind_reset(); break;
    case DO_OPEN_URL:
        if (SDL_OpenURL(ABOUT_URL) != 0) SDL_Log("cannot open %s: %s", ABOUT_URL, SDL_GetError());
        break;
    default:
        if (it->action >= DO_PAGE_MAIN) {
            int from = smenu_page;
            smenu_page = it->action - DO_PAGE_MAIN;
            smenu_build();
            smenu_sel = smenu_pickable(0, 1);
            if (smenu_page == PAGE_MAIN)    /* select the entry of the page left */
                for (int i = 0; i < smenu_n; i++)
                    if (smenu_items[i].action == DO_PAGE_MAIN + from) smenu_sel = i;
        }
        break;
    }
}

void smenu_input(int what)
{
    if (!smenu_shown) return;
    if (bind_waiting() >= 0) { bind_start(-1); return; }      /* any other input cancels binding */
    SmenuItem *it = &smenu_items[smenu_sel];
    switch (what) {
    case SMENU_UP: smenu_sel = smenu_pickable((smenu_sel + smenu_n - 1) % smenu_n, -1); break;
    case SMENU_DOWN: smenu_sel = smenu_pickable((smenu_sel + 1) % smenu_n, 1); break;
    case SMENU_LEFT: if (it->value) smenu_change(it, -1); else if (it->action == DO_BIND) bind_clear_key(it->control); break;
    case SMENU_RIGHT: if (it->value) smenu_change(it, 1); break;
    case SMENU_OK: if (it->value) smenu_change(it, 1); else smenu_do(it); break;
    case SMENU_CLOSE:
        if (smenu_page != PAGE_MAIN) { SmenuItem back = { 0 }; back.action = DO_PAGE_MAIN; smenu_do(&back); }
        else smenu_close();
        break;
    }
}

void smenu_tap(float x, float y)
{
    if (!smenu_shown) return;
    if (bind_waiting() >= 0) { bind_start(-1); return; }
    if (x < smenu_x || x >= smenu_x + smenu_w || y < smenu_y) { smenu_close(); return; }
    int row = (int)((y - smenu_y) / smenu_row) - 2;     /* the title takes two rows */
    if (row >= smenu_vis) {
        if (row > smenu_vis + 2) smenu_close();         /* below the panel */
        return;
    }
    if (row < 0) return;
    row += smenu_top;
    if (row >= smenu_n || smenu_items[row].text) return;
    smenu_sel = row;
    SmenuItem *it = &smenu_items[row];
    if (!it->value) { smenu_do(it); return; }
    if (x < smenu_val_x) smenu_change(it, 1);
    else smenu_change(it, x < smenu_val_x + (smenu_x + smenu_w - smenu_val_x) / 2 ? -1 : 1);
}

void smenu_draw(int w, int h)
{
    if (!smenu_shown) return;
    /* whole-number font scale: 1 up to 450 rows, 2 up to 900, ... */
    float s = (float)(h / 450 > 1 ? h / 450 : 1);
    const int cols = smenu_page == PAGE_CONTROLS ? 54 : 44;
    float row = 19 * s, cw = 8 * s;
    float pw = (cols + 4) * cw;
    if (pw > w) { s = w / ((cols + 4) * 8.0f); if (s < 0.5f) s = 0.5f; cw = 8 * s; row = 19 * s; pw = (cols + 4) * cw; }
    /* the rows that fit (with the title and the two lines below); the rest scroll with the choice */
    int fit = (int)(h / row) - 5;
    smenu_vis = smenu_n < (fit > 3 ? fit : 3) ? smenu_n : (fit > 3 ? fit : 3);
    if (smenu_sel < smenu_top) smenu_top = smenu_sel;
    if (smenu_sel >= smenu_top + smenu_vis) smenu_top = smenu_sel - smenu_vis + 1;
    if (smenu_top > smenu_n - smenu_vis) smenu_top = smenu_n - smenu_vis;
    if (smenu_top < 0) smenu_top = 0;
    float ph = (smenu_vis + 5) * row;
    float x = (w - pw) / 2, y = (h - ph) / 2;
    if (y < 0) y = 0;
    smenu_x = x; smenu_y = y; smenu_w = pw; smenu_row = row;
    smenu_val_x = x + 2 * cw + 20 * cw;
    float ty = (row - 16 * s) / 2;      /* the text in the middle of its row */

    olay_rect(0, 0, (float)w, (float)h, 0, 0, 0, 120);
    olay_rect(x, y, pw, ph, 16, 18, 34, 235);
    olay_rect(x, y, pw, 2 * s, 90, 110, 200, 255);
    olay_text(x + 2 * cw, y + ty + row * 0.4f, smenu_titles[smenu_page], s, 255, 255, 255, 255);
    for (int i = smenu_top; i < smenu_top + smenu_vis; i++) {
        const SmenuItem *it = &smenu_items[i];
        float ry = y + (i - smenu_top + 2) * row;
        int sel = i == smenu_sel;
        if (sel) olay_rect(x + cw, ry, pw - 2 * cw, row, 60, 80, 170, 255);
        Uint8 c = sel ? 255 : 210;
        if (it->action == DO_BIND) {
            /* green while held, so each control can be tried here */
            int held = bind_held(it->control);
            olay_text(x + 2 * cw, ry + ty, it->label, s, held ? 120 : c, 255, held ? 120 : c, 255);
            if (held) olay_text(x + 9 * cw, ry + ty, "held", s, 120, 255, 120, 255);
            char v[64];
            int wait = bind_waiting() == it->control;
            if (wait) snprintf(v, sizeof v, "Press a key or button...");
            else bind_describe(it->control, v, sizeof v);
            olay_text(smenu_val_x - 6 * cw, ry + ty, v, s, 255, 255, wait ? 100 : 160, 255);
            continue;
        }
        if (it->text) {
            if (it->text == 2) olay_text(x + 2 * cw, ry + ty, it->label, s, 255, 255, 160, 255);
            else olay_text(x + 2 * cw, ry + ty, it->label, s, 190, 190, 205, 255);
            continue;
        }
        olay_text(x + 2 * cw, ry + ty, it->label, s, c, c, c, 255);
        if (!it->value) continue;
        char v[48];
        if (it->names) snprintf(v, sizeof v, "%s", it->names[smenu_index(it)]);
        else snprintf(v, sizeof v, "%d%s", *it->value, it->suffix ? it->suffix : "");
        int dim = !scr_is_gl() && it->value == &cfg_now.filter && cfg_now.filter != FILTER_OFF;
        if (sel) {
            olay_text(smenu_val_x - 2 * cw, ry + ty, "<", s, 255, 255, 160, 255);
            olay_text(smenu_val_x + (float)(strlen(v) + 1) * cw, ry + ty, ">", s, 255, 255, 160, 255);
        }
        olay_text(smenu_val_x, ry + ty, v, s, dim ? 140 : 255, dim ? 140 : 255, dim ? 140 : 160, 255);
    }
    /* more above or below: a mark at the first or last row shown */
    if (smenu_top > 0) olay_text(x + pw - 3 * cw, y + 2 * row + ty, "^", s, 255, 255, 160, 255);
    if (smenu_top + smenu_vis < smenu_n) olay_text(x + pw - 3 * cw, y + (smenu_vis + 1) * row + ty, "v", s, 255, 255, 160, 255);
    float fy = y + (smenu_vis + 2.5f) * row + ty;
    if (smenu_page == PAGE_CONTROLS) {
        olay_text(x + 2 * cw, fy, bind_waiting() >= 0 ? "Esc cancels" : "Enter sets a key or button, Left clears the key", s, 150, 150, 170, 255);
        char p[80];
        snprintf(p, sizeof p, "Gamepad: %.60s", bind_pad_name());
        olay_text(x + 2 * cw, fy + row, p, s, 150, 150, 170, 255);
        return;
    }
    olay_text(x + 2 * cw, fy, "Up/Down pick, Left/Right change, Esc closes", s, 150, 150, 170, 255);
    if (!scr_is_gl())
        olay_text(x + 2 * cw, fy + row, "Screen filters need OpenGL (not in use)", s, 200, 150, 120, 255);
    else
        olay_text(x + 2 * cw, fy + row, smenu_in_game ? "The game waits while this is open" : "Saved to mmdos-duo.ini", s, 150, 150, 170, 255);
}
