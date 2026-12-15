/* games.c - the two GameModules: Mega Man (1990) and Mega Man 3 (1992).
 *
 * The sounds by kind, for the per-kind volume. Both games have the same 13 sound lists (0 is
 * silence) and use them alike, so one table serves both:
 *   1 the Plasma Cannon (shots)           7 the player bursts, a boss beaten (blasts, jingle)
 *   2 landing (other)                     8 MM1's gates (other)
 *   3 a shot hits (hits)                  9 explosions, a block breaks, MM3's boss beaten (blasts)
 *   4 the player hurt (hits)             10 the stage select's cursor, thrown things (menus)
 *   5 an item (items)                    11 a stage chosen, splashes, MM3's disk prompt (menus)
 *   6 the weapon menu, MM3's clink (menus) 12 MM1's "wrong", hums and jets (other)
 */
#include "engine.h"
#include "../game/digest.h"

static const uint8_t eng_sound_kinds[13] = {
    ENG_KIND_OTHER, ENG_KIND_SHOTS, ENG_KIND_OTHER, ENG_KIND_HITS, ENG_KIND_HITS, ENG_KIND_ITEMS,
    ENG_KIND_MENU, ENG_KIND_BLASTS, ENG_KIND_OTHER, ENG_KIND_BLASTS, ENG_KIND_MENU, ENG_KIND_MENU,
    ENG_KIND_OTHER,
};
#define ENG_JINGLES (1 << 7)

const GameModule mm1_module = {
    .id = "mm1", .title = "Mega Man (1990)", .exe = "MM.EXE", .exe_size = 20349,
    .main = mm1_main, .saved = mm1_saved_vars,
    .digest = mm1_state_digest, .frame_hook = &mm1_frame_hook,
    .sound_lists = 0x0246, .nsounds = 13, .sound_kinds = eng_sound_kinds, .jingles = ENG_JINGLES,
    .context = &mm1_context_hooks, .video = &mm1_video_ops,
    .lifted = mm1_lifted, .nlifted = &mm1_nlifted, .code_para = 0x0FFA, .data_para = 0x0FFA,
    /* MM1 counts the one-shot in a loop of 255 rounds (6 instructions each), with a dead zone of
       32 either side of the centre: this gives about 128 at rest and 16 or 240 pushed. The
       defaults (40, 30) would read as left held. */
    .joy_mid = 192, .joy_reach = 168, .slowdown_loc = 0x1206,
};

const GameModule mm3_module = {
    .id = "mm3", .title = "Mega Man 3: The Robots are Revolting (1992)", .exe = "MM3.EXE", .exe_size = 36114,
    .main = mm3_main, .saved = mm3_saved_vars,
    .digest = mm3_state_digest, .frame_hook = &mm3_frame_hook,
    .sound_lists = 0x0256, .nsounds = 13, .sound_kinds = eng_sound_kinds, .jingles = ENG_JINGLES,
    .context = &mm3_context_hooks, .video = &mm3_video_ops,
    .lifted = mm3_lifted, .nlifted = &mm3_nlifted, .code_para = 0x0000, .data_para = 0x0000,
    .slowdown_loc = 0x5390,
};

const GameModule *const eng_games[ENG_NGAMES] = { &mm1_module, &mm3_module };
