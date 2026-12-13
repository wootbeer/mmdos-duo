/* resume.c - safe point state and hooks (game/resume.h); the engine sets the hooks, the rig does not */
#include "../resume.h"

GameResume game_resume;
void (*game_safe_point_hook)(int point);
void (*game_event_hook)(int ev);
