/* games.c - the two GameModules: Mega Man (1990) and Mega Man 3 (1992) on the engine.
 *
 * Their sounds by kind, for the volume of each (Settings, [sound] vol_*). Both games have the
 * same 13 sound lists (sound 0 is silence) and use them alike, so one table serves both; a
 * number serves several sounds (the name before is the player's):
 *   1 the buster (shots)                  7 the player bursts, a boss beaten (blasts, jingle)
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
    .id = "mm1", .title = "Mega Man (1990)", .exe = "MM.EXE",
    .main = mm1_main, .saved = mm1_saved_vars,
    .digest = mm1_state_digest, .frame_hook = &mm1_frame_hook,
    .sound_lists = 0x0246, .nsounds = 13, .sound_kinds = eng_sound_kinds, .jingles = ENG_JINGLES,
    .context = &mm1_context_hooks, .video = &mm1_video_ops,
    .lifted = mm1_lifted, .nlifted = &mm1_nlifted, .code_para = 0x0FFA, .data_para = 0x0FFA,
    /* MM1 counts the one-shots in a loop of 255 rounds (6 instructions each) and takes 32
       counts either side of the centre as still: at rest about 128 counts, pushed about 16 or
       240 (40 and 30 give 27 at rest, under its dead zone, so it saw left held for good) */
    .joy_mid = 192, .joy_reach = 168, .slowdown_loc = 0x1206,
};

const GameModule mm3_module = {
    .id = "mm3", .title = "Mega Man 3: The Robots are Revolting (1992)", .exe = "MM3.EXE",
    .main = mm3_main, .saved = mm3_saved_vars,
    .digest = mm3_state_digest, .frame_hook = &mm3_frame_hook,
    .sound_lists = 0x0256, .nsounds = 13, .sound_kinds = eng_sound_kinds, .jingles = ENG_JINGLES,
    .context = &mm3_context_hooks, .video = &mm3_video_ops,
    .lifted = mm3_lifted, .nlifted = &mm3_nlifted, .code_para = 0x0000, .data_para = 0x0000,
    .slowdown_loc = 0x5390,
};

const GameModule *const eng_games[ENG_NGAMES] = { &mm1_module, &mm3_module };
