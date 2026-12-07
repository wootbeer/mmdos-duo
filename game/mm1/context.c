/* context.c - Mega Man (MM1): which screen the game shows, for the engine's custom music
 * (engine/context.h). Read-only: it never writes the game's memory, and nothing in the game
 * calls it (the engine does: the routines the game enters, its game frames, its display
 * frames). Not part of the game's logic.
 *
 * The screens by the routines entered: the setup screen's drawing; a picture or sprites loaded
 * (which file: file_name_off, read at the next display frame: TITLE.STA's LOGO, WPNSCN, SKULL,
 * CREDITS; SELECT.FRM for the stage select, unless a boss was just beaten); load_stage; the
 * player's frame and death (back in the stage); the weapon menu; the driver's screen tiles while
 * the player is dead (the CONTINUE / STAGES sign: game over); the boss's energy bar (column
 * 0BF5h, drawn every game frame of a boss fight). And by the variables: stage_now, boss_state,
 * the player's energy. F9's pause calls nothing: a stage whose game frames stop for a third of
 * a second (not dying) is paused. */
#include "menus.h"
#include "overlay.h"
#include "../../engine/context.h"
#include "../../engine/scene.h"
#define TILE_ANIM_ALT   0x10            /* Mm1Tiles.kind, as vdrv.h has them */
#define TILE_ANIM_CYCLE 0x20

#define CTX_FILE_NAME       V16(0x1222)     /* file_name_off: the last file loaded */
#define CTX_SOUND_PTR       0x0260          /* sound_ptr */
#define CTX_SOUND_LISTS     0x0246          /* words: sound n's divisors */
#define CTX_SOUNDS          13
#define CTX_BAR_BOSS        0x0BF5          /* the bosses' energy bar's column */
#define CTX_BOSS_RECENT     8               /* game frames a boss counts as fought after his bar */
#define CTX_STALL           20              /* display frames with no game frame: paused */

static int m1ctx_screen, m1ctx_pic, m1ctx_spr;
static long m1ctx_games, m1ctx_boss_at = -1000, m1ctx_last_game_disp, m1ctx_disp;
static int m1ctx_played;                      /* the player's frame ran since the stage loaded */

static void mm1_ctx_reset(void)
{
    m1ctx_screen = ENG_CTX_NONE;
    m1ctx_pic = m1ctx_spr = 0;
    m1ctx_games = 0;
    m1ctx_boss_at = -1000;
    m1ctx_last_game_disp = m1ctx_disp = 0;
    m1ctx_played = 0;
}

static void mm1_ctx_routine(const Lifted *l)
{
    if (l->overlay) return;
    uint16_t off = l->off;
    switch (off) {
    case A_DRAW_SETUP_MENU: m1ctx_screen = ENG_CTX_SETUP; return;
    case A_LOAD_PICTURE: m1ctx_pic = 1; return;
    case A_LOAD_SPRITES: m1ctx_spr = 1; return;
    case A_LOAD_STAGE: m1ctx_screen = ENG_CTX_STAGE; m1ctx_played = 0; return;
    case A_UPDATE_PLAYER: case A_PLAYER_DEATH:
        if (m1ctx_screen != ENG_CTX_GAME_OVER || player_energy != 0) m1ctx_screen = ENG_CTX_STAGE;
        m1ctx_played = 1;
        m1ctx_last_game_disp = m1ctx_disp;      /* the game runs (after a load, a menu) */
        return;
    case A_WEAPON_MENU: m1ctx_screen = ENG_CTX_WEAPON_MENU; return;
    default: break;
    }
    if (off == V16(drv_bar) && lift_enter_arg == CTX_BAR_BOSS) m1ctx_boss_at = m1ctx_games;
    else if (off == V16(drv_screen_tile) && m1ctx_screen == ENG_CTX_STAGE && player_energy == 0) m1ctx_screen = ENG_CTX_GAME_OVER;
}

static void mm1_ctx_game_frame(void)
{
    m1ctx_games++;
    m1ctx_last_game_disp = m1ctx_disp;
}

static void mm1_ctx_frame(EngContext *c)
{
    m1ctx_disp++;
    if (m1ctx_pic || m1ctx_spr) {
        uint16_t f = CTX_FILE_NAME;
        if (m1ctx_pic) {
            if (f == FILE_TITLE_STA) m1ctx_screen = ENG_CTX_TITLE;
            else if (f == FILE_ENDING_STA) m1ctx_screen = ENG_CTX_ENDING;
            else if (f == FILE_WPNSCN_STA) m1ctx_screen = ENG_CTX_WEAPON_GET;
            else if (f == FILE_SKULL_STA) m1ctx_screen = ENG_CTX_WILY_INTRO;
        }
        if (m1ctx_spr && f == FILE_SELECT_FRM && !(boss_state & BOSS_BEATEN)) m1ctx_screen = ENG_CTX_STAGE_SELECT;
        m1ctx_pic = m1ctx_spr = 0;
    }
    memset(c, 0, sizeof *c);
    c->screen = m1ctx_screen;
    if (m1ctx_screen != ENG_CTX_STAGE) return;
    static const struct { uint8_t bit; const char *name; int no; } stages[] = {
        { STAGE_SONIC, "sonic", 1 }, { STAGE_VOLT, "volt", 2 }, { STAGE_DYNA, "dyna", 3 },
        { STAGE_INTRO, "intro", 0 }, { STAGE_WILY, "wily", 0 },
    };
    for (int i = 0; i < 5; i++)
        if (stage_now == stages[i].bit) { c->stage = stages[i].name; c->stage_no = stages[i].no; }
    if (!c->stage) c->stage = "unknown";
    c->boss = m1ctx_games - m1ctx_boss_at < CTX_BOSS_RECENT;
    if (boss_state & BOSS_BEATEN) c->screen = ENG_CTX_STAGE_CLEAR;
    else if (player_energy == 0) c->screen = ENG_CTX_DEATH;
    else if (m1ctx_played && m1ctx_disp - m1ctx_last_game_disp > CTX_STALL) c->screen = ENG_CTX_PAUSE;
}

/* the sound playing: the list sound_ptr is in (they lie one after another) */
static int mm1_ctx_sound_now(void)
{
    uint16_t p = V16(CTX_SOUND_PTR);
    int best = -1;
    for (int n = 0; n < CTX_SOUNDS; n++) {
        uint16_t s = V16(CTX_SOUND_LISTS + 2 * n);
        if (s <= p && (best < 0 || s >= V16(CTX_SOUND_LISTS + 2 * best))) best = n;
    }
    return best;
}

/* map x on the screen: from the camera as drawn (positional sound) */
static int mm1_ctx_screen_x(int map_x)
{
    return (int16_t)(uint16_t)(map_x - scroll_x);
}

const EngContextHooks mm1_context_hooks = {
    mm1_ctx_reset, mm1_ctx_routine, mm1_ctx_game_frame, mm1_ctx_frame, mm1_ctx_sound_now, mm1_ctx_screen_x,
};

/* ---- the map and the camera's limits, for the Enhanced picture's wide sides (engine/scene.h).
   Read-only like the rest: they read the map, the tile kinds and the counters. ---- */

/* the tile an animated tile shows now (what vdrv_anim_tile draws when its time comes; between
   its times the counters still give the frame it drew last) */
static int m1v_anim(uint8_t tile)
{
    const Mm1Screen *s = mm1_screen();
    uint8_t kind = mm1_tiles()->kind[tile], f;
    if (kind & TILE_ANIM_ALT) {
        f = (uint8_t)((s->tick >> ((kind & 3) * 2)) + (kind >> 2));
        f &= (kind & TILE_ANIM_CYCLE) && (f & 3) != 3 ? 3 : 1;
    } else if (kind & TILE_ANIM_CYCLE) {
        f = (uint8_t)(((kind >> 2) & 3) + s->phase[kind & 3]);
        if (f >= 3) f -= 3;
    } else return tile;
    return (uint8_t)(tile + f);
}

static int m1v_map_tile(int col, int row)
{
    const Mm1Screen *s = mm1_screen();
    if (col < 0 || row < 0 || col >= s->width || row >= s->height || row >= 200) return -1;
    return m1v_anim(map_cell(map_row_start(row) + col));
}

/* the map: the camera stops at its edges (x_max, y_max) */
static int m1v_limits(int *x0, int *y0, int *x1, int *y1)
{
    const Mm1Screen *s = mm1_screen();
    if (!s->width || !s->height) return 0;
    *x0 = 0; *y0 = 0; *x1 = s->width * 16; *y1 = s->height * 16;
    return 1;
}

const EngVideoOps mm1_video_ops = { m1v_map_tile, m1v_limits, mm1_view_extra };

/* ---- what a snapshot holds besides the machine (save states, game/resume.h): the game's own
   C statics, and this file's (so the screen seen is the same after a load) ---- */
static const GameVar m1ctx_vars[] = {
    { &m1ctx_screen, sizeof m1ctx_screen }, { &m1ctx_pic, sizeof m1ctx_pic }, { &m1ctx_spr, sizeof m1ctx_spr },
    { &m1ctx_games, sizeof m1ctx_games }, { &m1ctx_boss_at, sizeof m1ctx_boss_at },
    { &m1ctx_last_game_disp, sizeof m1ctx_last_game_disp }, { &m1ctx_disp, sizeof m1ctx_disp },
    { &m1ctx_played, sizeof m1ctx_played }, { 0, 0 },
};
static const GameVar m1_overlay_vars[] = { { ovl_name, sizeof ovl_name }, { 0, 0 } };
const GameVar *const mm1_saved_vars[] = { mm1_main_vars, m1_overlay_vars, m1ctx_vars, NULL };
