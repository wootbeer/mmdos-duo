/* engine.c - loading and running a game, its display frames and its speaker (engine.h) */
#include "engine.h"
#include "../rig/pc.h"
#include <stdio.h>
#include <string.h>

/* rig/lift.c: called as each converted routine is entered (NULL in the rig) */
extern void (*lift_enter_hook)(const Lifted *l);

static const GameModule *eng_cur;
static const EngineHost *eng_host;
static jmp_buf eng_jb;
static EngContext eng_ctx;
static FILE *eng_log;
static char eng_log_last[200];

const GameModule *eng_game(void) { return eng_cur; }
const EngContext *eng_context(void) { return &eng_ctx; }

int eng_game_in(const GameModule *g, const char *dir)
{
    char p[1100];
    return eng_file_find(dir, g->exe, p, sizeof p);
}

/* the speaker changed: at the volume of the kind of sound playing */
static void eng_speaker(double us, int on, uint16_t div)
{
    float gain = 1;
    const GameModule *g = eng_cur;
    if (g && g->context && g->context->sound_now) {
        int n = g->context->sound_now();
        if (n >= 0 && n < g->nsounds) {
            const EngAudioSettings *s = eng_audio_settings();
            int v = s->kind_volume[g->sound_kinds[n]];
            if (v != 100) gain = (v < 0 ? 0 : v > 100 ? 100 : v) / 100.0f;
            if ((g->jingles >> n & 1) && s->music_mute_jingles && eng_music_playing()) gain = 0;
        }
    }
    eng_audio_speaker(us, on, div, gain);
}

static void eng_routine(const Lifted *l)
{
    if (eng_cur && eng_cur->context) eng_cur->context->routine(l);
}

static void eng_game_frame(void)
{
    if (eng_cur && eng_cur->context) eng_cur->context->game_frame();
}

/* the end of a display frame: the screen shown (for the music), then the host */
static void eng_display_frame(void)
{
    if (eng_cur && eng_cur->context) {
        char keys[ENG_CTX_KEYS_MAX][64];
        const char *list[ENG_CTX_KEYS_MAX + 1];
        eng_cur->context->frame(&eng_ctx);
        eng_context_keys(eng_cur->id, &eng_ctx, keys, list);
        eng_music_context(list);
        if (eng_log) {
            char d[160], line[200];
            eng_context_describe(&eng_ctx, d, sizeof d);
            snprintf(line, sizeof line, "%s | %s", d, eng_music_now());
            if (strcmp(line, eng_log_last)) {
                fprintf(eng_log, "%llu %s %s\n", (unsigned long long)eng_clock_frame(), eng_cur->id, line);
                memcpy(eng_log_last, line, sizeof line);
            }
        }
    }
    if (eng_host && eng_host->frame) eng_host->frame();
}

/* the DOS EXE from dir into memory, unpacked, at its entry; the converted routines in */
static int eng_load_exe(const GameModule *g, const char *dir)
{
    char exe[1100];
    if (!eng_file_find(dir, g->exe, exe, sizeof exe)) snprintf(exe, sizeof exe, "%s/%s", dir, g->exe);
    pc_init(dir);
    if (pc_load(exe) || pc_unpack() < 0) { fprintf(stderr, "cannot load %s\n", exe); return 0; }
    lift_init(g->lifted, *g->nlifted, g->code_para, g->data_para, 1, 0, 0);
    return 1;
}

/* the game's own main: frame after frame until it goes back to DOS */
static void eng_run_dos(void)
{
    while (eng_clock_run_frame()) {}
}

int eng_start(const GameModule *g, const char *dir, const EngineHost *host)
{
    for (int k = 0; k < ENG_NGAMES; k++) if (eng_games[k]->frame_hook) *eng_games[k]->frame_hook = NULL;
    eng_cur = NULL;
    if (!(g->load ? g->load(g, dir) : eng_load_exe(g, dir))) return 0;
    eng_cur = g;
    eng_host = host;
    memset(&eng_ctx, 0, sizeof eng_ctx);
    eng_log_last[0] = 0;
    if (g->context) g->context->reset();
    if (g->frame_hook) *g->frame_hook = eng_game_frame;
    lift_enter_hook = eng_routine;
    pc_speaker = eng_speaker;
    eng_clock_on_frame(eng_display_frame);
    eng_audio_reset(eng_clock_us());
    eng_scene_reset(g->video);
    vtap_hook = eng_scene_tap;
    return 1;
}

int eng_run(void)
{
    if (!eng_cur) return 0;
    int r = setjmp(eng_jb);
    if (r == 0) {
        lift_on_exit(&eng_jb);
        if (eng_cur->run) eng_cur->run();
        else eng_run_dos();
        r = 2;
    }
    if (eng_cur && eng_cur->frame_hook) *eng_cur->frame_hook = NULL;
    lift_enter_hook = NULL;
    vtap_hook = NULL;
    eng_cur = NULL;
    return r == 1;
}

void eng_leave(void) { longjmp(eng_jb, 1); }

void eng_key(uint8_t scancode) { key_event(scancode); }
void eng_joystick(int x, int y, int b1, int b2) { pc_joystick(x, y, b1, b2); }

int eng_log_context(const char *path)
{
    eng_log = fopen(path, "w");
    if (!eng_log) { perror(path); return 0; }
    return 1;
}

void eng_log_close(void)
{
    if (eng_log) fclose(eng_log);
    eng_log = NULL;
}
