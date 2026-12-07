/* context.c - Mega Man 3: which screen the game shows, for the engine's custom music
 * (engine/context.h). Read-only: it never writes the game's memory, and nothing in the game
 * calls it (the engine does: the routines the game enters, its game frames, its display
 * frames). Not part of the game's logic.
 *
 * The screens by the routines entered: the setup screen's drawing; a picture loaded (load_name:
 * the three title pictures, the message picture of "game over" and "you got", Wily's castle,
 * the ending); the driver clearing the page (only the stage select does); the player's
 * frame, death and boss-beaten sequence (back in the stage: not stage_start, which loads the
 * stage while the select screen still shows); tiles straight on the screen (the weapon menu);
 * the PAUSE and "Exit to DOS?" messages; the boss's energy bar (column 0BF5h, drawn every game
 * frame of a boss fight). And by the variables: stage_index,
 * wily_part, the boss-room state, the player's status. */
#include "main_loop.h"
#include "../../engine/context.h"
#include "../../engine/scene.h"
#include "video.h"
#include "level_files.h"

#define CTX_LOAD_NAME       V16(0x53BD)     /* load_name: the file to load */
#define CTX_PIC_TITLE1      0x563C
#define CTX_PIC_TITLE2      0x5649
#define CTX_PIC_TITLE3      0x5655
#define CTX_PIC_MESSAGE     0x565E
#define CTX_PIC_WILY        0x566B
#define CTX_PIC_ENDING      0x5678
#define CTX_STAGE_INDEX     V16(0x1958)     /* 0..10 by 2 the robot masters, 0Ch Wily */
#define CTX_WILY_PART       V16(0x1A71)     /* Wily's stage: its part by 2 */
#define CTX_WILY            0x0C
#define CTX_ROOM            V8(0x53BB)      /* the boss room: 20h beaten, 40h sparkled */
#define CTX_ROOM_BEATEN     0x60
#define CTX_STATUS          V8(0x53A2)      /* player_status */
#define CTX_DYING           0x40
#define CTX_MAP_H           V16(0x597E)     /* the map's height in tiles */
#define CTX_MSG_PAUSE       0x2233
#define CTX_MSG_QUIT        0x2221
#define CTX_BAR_BOSS        0x0BF5
#define CTX_BOSS_RECENT     8
#define CTX_SOUND_PTR       0x0270
#define CTX_SOUND_LISTS     0x0256
#define CTX_SOUNDS          13
/* the converted routines, by their address */
#define CTX_SETUP_DRAW      0xD40F
#define CTX_LOAD_PICTURE    0xB344
#define CTX_PLAYER_UPDATE   0xC2FA
#define CTX_PLAYER_DYING    0xCC36
#define CTX_BOSS_BEATEN     0xCDB0

static int m3ctx_screen;
static long m3ctx_games, m3ctx_boss_at = -1000;

static void mm3_ctx_reset(void)
{
    m3ctx_screen = ENG_CTX_NONE;
    m3ctx_games = 0;
    m3ctx_boss_at = -1000;
}

static void mm3_ctx_routine(const Lifted *l)
{
    uint16_t off = l->off;
    switch (off) {
    case CTX_SETUP_DRAW: m3ctx_screen = ENG_CTX_SETUP; return;
    case CTX_LOAD_PICTURE:
        switch (CTX_LOAD_NAME) {
        case CTX_PIC_TITLE1: case CTX_PIC_TITLE2: case CTX_PIC_TITLE3: m3ctx_screen = ENG_CTX_TITLE; break;
        case CTX_PIC_MESSAGE: m3ctx_screen = CTX_STATUS & CTX_DYING ? ENG_CTX_GAME_OVER : ENG_CTX_WEAPON_GET; break;
        case CTX_PIC_WILY: m3ctx_screen = ENG_CTX_WILY_INTRO; break;
        case CTX_PIC_ENDING: m3ctx_screen = ENG_CTX_ENDING; break;
        default: break;
        }
        return;
    case CTX_PLAYER_UPDATE: case CTX_PLAYER_DYING: case CTX_BOSS_BEATEN:
        if (m3ctx_screen != ENG_CTX_GAME_OVER || off != CTX_PLAYER_DYING) m3ctx_screen = ENG_CTX_STAGE;
        return;
    default: break;
    }
    if (off == drv_entry(DRV_CLEAR_PAGE)) m3ctx_screen = ENG_CTX_STAGE_SELECT;
    else if (off == drv_entry(DRV_DRAW_TILE_SHOWN)) m3ctx_screen = ENG_CTX_WEAPON_MENU;
    else if (off == drv_entry(DRV_DRAW_SPRITE_SHOWN) && (lift_enter_arg == CTX_MSG_PAUSE || lift_enter_arg == CTX_MSG_QUIT)) m3ctx_screen = ENG_CTX_PAUSE;
    else if (off == drv_entry(DRV_DRAW_BAR) && lift_enter_arg == CTX_BAR_BOSS) m3ctx_boss_at = m3ctx_games;
}

static void mm3_ctx_game_frame(void) { m3ctx_games++; }

static void mm3_ctx_frame(EngContext *c)
{
    memset(c, 0, sizeof *c);
    c->screen = m3ctx_screen;
    if (m3ctx_screen != ENG_CTX_STAGE) return;
    /* the stages by their maps (FOILRIG, FOCEAN, ...), then Wily's castle */
    static const char *const names[7] = { "oilrig", "ocean", "tanker", "refinery", "sewer", "city", "wily" };
    uint16_t s = CTX_STAGE_INDEX;
    c->stage = s <= CTX_WILY && !(s & 1) ? names[s / 2] : "unknown";
    if (s < CTX_WILY) c->stage_no = s / 2 + 1;
    if (s == CTX_WILY) c->part = (CTX_WILY_PART & 0x0F) / 2 + 1;
    c->boss = m3ctx_games - m3ctx_boss_at < CTX_BOSS_RECENT;
    if (CTX_ROOM & CTX_ROOM_BEATEN) c->screen = ENG_CTX_STAGE_CLEAR;
    else if (CTX_STATUS & CTX_DYING) c->screen = ENG_CTX_DEATH;
}

/* the sound playing: the list sound_ptr is in (they lie one after another) */
static int mm3_ctx_sound_now(void)
{
    uint16_t p = V16(CTX_SOUND_PTR);
    int best = -1;
    for (int n = 0; n < CTX_SOUNDS; n++) {
        uint16_t s = V16(CTX_SOUND_LISTS + 2 * n);
        if (s <= p && (best < 0 || s >= V16(CTX_SOUND_LISTS + 2 * best))) best = n;
    }
    return best;
}

/* map x on the screen: from the camera (positional sound) */
static int mm3_ctx_screen_x(int map_x)
{
    return (int16_t)(uint16_t)(map_x - camera_x);
}

const EngContextHooks mm3_context_hooks = {
    mm3_ctx_reset, mm3_ctx_routine, mm3_ctx_game_frame, mm3_ctx_frame, mm3_ctx_sound_now, mm3_ctx_screen_x,
};

/* ---- the map and the camera's limits, for the Enhanced picture's wide sides (engine/scene.h).
   Read-only like the rest: they read the map, the tile attributes and the counters. ---- */

/* the tile an animated tile shows now (what video_anim_frame draws when its time comes; between
   its times the counters still give the frame it drew last) */
static int m3v_anim(uint8_t tile)
{
    const Mm3Screen *s = mm3_screen();
    uint8_t attr = tile_attr(tile), f;
    if (attr & ANIM_BY_CLOCK) {
        f = (uint8_t)(s->anim_clock >> ((attr & 3) * 2));
        f &= (attr & ANIM_BY_PHASE) && (f & 3) != 3 ? 3 : 1;
    } else if (attr & ANIM_BY_PHASE) f = s->anim_phase[attr & 3];
    else return tile;
    return (uint8_t)(tile + f);
}

/* the map from the view: its top left cell is map_at, at map column col, row row */
static int m3v_map_tile(int col, int row)
{
    const Mm3Screen *s = mm3_screen();
    if (col < 0 || row < 0 || col >= s->width || row >= CTX_MAP_H) return -1;
    uint16_t origin = (uint16_t)(s->cur.map_at - s->cur.col - s->cur.row * s->width);
    return m3v_anim(map_byte((uint16_t)(origin + row * s->width + col)));
}

static int m3v_limits(int *x0, int *y0, int *x1, int *y1)
{
    const Mm3Screen *s = mm3_screen();
    if (!s->width || !CTX_MAP_H) return 0;
    *x0 = 0; *y0 = 0; *x1 = s->width * 16; *y1 = CTX_MAP_H * 16;
    return 1;
}

const EngVideoOps mm3_video_ops = { m3v_map_tile, m3v_limits, mm3_view_extra };

/* ---- what a snapshot holds besides the machine (save states, game/resume.h): the game's own
   C statics, and this file's (so the screen seen is the same after a load) ---- */
static const GameVar m3ctx_vars[] = {
    { &m3ctx_screen, sizeof m3ctx_screen }, { &m3ctx_games, sizeof m3ctx_games },
    { &m3ctx_boss_at, sizeof m3ctx_boss_at }, { 0, 0 },
};
static const GameVar m3_lzw_vars[] = { { &lzw_flags, sizeof lzw_flags }, { 0, 0 } };
const GameVar *const mm3_saved_vars[] = { m3_lzw_vars, mm3_cga_vars, m3ctx_vars, NULL };
