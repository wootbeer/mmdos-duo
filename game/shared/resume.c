/* resume.c - safe points (game/resume.h): the engine listens (engine/state.c); the rig does not */
#include "../resume.h"

GameResume game_resume;
void (*game_safe_point_hook)(int point);
void (*game_event_hook)(int ev);
