/* context.c - Mega Man 3: which screen the game shows, for the engine's custom music
 * (engine/context.h). Read-only: it never writes the game's memory, and nothing in the game
 * calls it (the engine does: the routines the game enters, its game frames, its display
 * frames). Not part of the game's logic.
 *
 * The screens by the routines entered: the setup screen's drawing; a picture loaded (load_name:
 * the three title pictures, the message picture of "game over" and "you got", Wily's castle,
 * the ending); the driver clearing the page (only the stage select does); stage_start; the
 * player's frame, death and boss-beaten sequence (back in the stage); tiles straight on the
 * screen (the weapon menu); the PAUSE and "Exit to DOS?" messages; the boss's energy bar
 * (column 0BF5h, drawn every game frame of a boss fight). And by the variables: stage_index,
 * wily_part, the boss-room state, the player's status. */
#include "main_loop.h"
#include "../../engine/context.h"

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
#define CTX_STAGE_START     0xD314
#define CTX_PLAYER_UPDATE   0xC2FA
#define CTX_PLAYER_DYING    0xCC36
#define CTX_BOSS_BEATEN     0xCDB0
#define CTX_MESSAGE         (-2)            /* a message picture: game over or the weapon got */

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
        case CTX_PIC_MESSAGE: m3ctx_screen = CTX_MESSAGE; break;
        case CTX_PIC_WILY: m3ctx_screen = ENG_CTX_WILY_INTRO; break;
        case CTX_PIC_ENDING: m3ctx_screen = ENG_CTX_ENDING; break;
        default: break;
        }
        return;
    case CTX_STAGE_START: case CTX_PLAYER_UPDATE: case CTX_PLAYER_DYING: case CTX_BOSS_BEATEN:
        if (m3ctx_screen != CTX_MESSAGE || off != CTX_PLAYER_DYING) m3ctx_screen = ENG_CTX_STAGE;
        return;
    default: break;
    }
    if (off == drv_entry(DRV_CLEAR_PAGE)) m3ctx_screen = ENG_CTX_STAGE_SELECT;
    else if (off == drv_entry(DRV_DRAW_TILE_SHOWN)) m3ctx_screen = ENG_CTX_WEAPON_MENU;
    else if (off == drv_entry(DRV_DRAW_SPRITE_SHOWN) && (di == CTX_MSG_PAUSE || di == CTX_MSG_QUIT)) m3ctx_screen = ENG_CTX_PAUSE;
    else if (off == drv_entry(DRV_DRAW_BAR) && di == CTX_BAR_BOSS) m3ctx_boss_at = m3ctx_games;
}

static void mm3_ctx_game_frame(void) { m3ctx_games++; }

static void mm3_ctx_frame(EngContext *c)
{
    memset(c, 0, sizeof *c);
    if (m3ctx_screen == CTX_MESSAGE) {
        c->screen = CTX_STATUS & CTX_DYING ? ENG_CTX_GAME_OVER : ENG_CTX_WEAPON_GET;
        return;
    }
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

const EngContextHooks mm3_context_hooks = {
    mm3_ctx_reset, mm3_ctx_routine, mm3_ctx_game_frame, mm3_ctx_frame, mm3_ctx_sound_now,
};
