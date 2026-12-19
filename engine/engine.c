/* engine.c - loading and running a game one display frame at a time, and its sound hooks.
 * The game runs on its own stack (fiber.h) and yields at the end of each display frame. */
#include "osfile.h"
#include "engine.h"
#include "fiber.h"
#include "state.h"
#include "run.h"
#include "ports.h"
#include "display/display.h"
#include "../game/shared/sound.h"
#include "../game/shared/view.h"
#include <stdio.h>
#include <string.h>

/* engine/lift.c: called as each converted routine is entered (NULL in the rig) */
extern void (*lift_enter_hook)(const Lifted *l);

static const GameModule *eng_cur;
static jmp_buf eng_task_jb;             /* where DOS exit and eng_stop land, on the game's stack */
static void (*eng_task_body)(void);     /* the game from its entry, or from a safe point */
static int eng_task_running, eng_abort;
static int eng_replay_on;               /* a state load's replay (eng_replay) */
static uint8_t eng_keys_down[128];      /* the keys pressed and not released */
static uint32_t eng_exe_len;
static uint64_t eng_exe_fnv;
static EngContext eng_ctx;
static FILE *eng_log;
static FILE *eng_state;                 /* --state: the state trace */
static unsigned long eng_state_frames;
static char eng_log_last[200];
const GameVar eng_vars[] = {
    { &eng_state_frames, sizeof eng_state_frames }, { &eng_ctx, sizeof eng_ctx },
    { eng_log_last, sizeof eng_log_last }, { eng_keys_down, sizeof eng_keys_down },
    { &game_view_extra, sizeof game_view_extra }, { 0, 0 },
};

static int eng_view_want;
void eng_set_view_extra(int px) { eng_view_want = px < 0 ? 0 : px; }
int eng_view_extra_want(void) { return eng_view_want; }
int eng_view_extra_now(void)
{
    const GameModule *g = eng_cur;
    return g && g->video && g->video->view_extra ? g->video->view_extra() : 0;
}

const GameModule *eng_game(void) { return eng_cur; }

static long file_size(const char *path)
{
    FILE *f = eng_fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fclose(f);
    return n;
}

/* Find a game's EXE in dir. Some copies have another name (Mega Man 3 as MM.EXE), so any of
   the known names is taken if its size is the game's. The game's own name is taken unless its
   size is another game's. */
static int find_exe(const GameModule *g, const char *dir, char *path, size_t n)
{
    static const char *const names[] = { "MM.EXE", "MM3.EXE", "MM1.EXE", "MEGAMAN.EXE", "MEGAMAN3.EXE" };
    if (eng_file_find(dir, g->exe, path, n)) {
        long sz = file_size(path);
        int other = 0;
        for (int k = 0; k < ENG_NGAMES; k++)
            if (eng_games[k] != g && eng_games[k]->exe_size == sz) other = 1;
        if (!other) return 1;
    }
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
        if (eng_file_find(dir, names[i], path, n) && file_size(path) == g->exe_size) return 1;
    return 0;
}

int eng_game_in(const GameModule *g, const char *dir)
{
    char p[1100];
    return find_exe(g, dir, p, sizeof p);
}

/* The game speed: the machine's time runs at speed percent of real time. The sound is made on
   its own clock, which runs that much slower than the machine's (longer notes at the same
   pitch), so it keeps up with real time. At 100% it is the machine's clock, untouched, until
   the speed is first changed. */
static int eng_speed_pc = 100;
static int aud_mapped;                  /* the sound's clock is not the machine's */
static double aud_v0, aud_a0;           /* machine time aud_v0 is sound time aud_a0 */

static double aud_us(double us)
{
    return aud_mapped ? aud_a0 + (us - aud_v0) * 100.0 / eng_speed_pc : us;
}

double eng_audio_clock(void) { return aud_us(eng_clock_us()); }

void eng_set_speed(int percent)
{
    if (percent < 10) percent = 10;
    if (percent > 400) percent = 400;
    if (percent == eng_speed_pc) return;
    double now = eng_clock_us(), a = aud_us(now);
    eng_speed_pc = percent;
    aud_v0 = now;
    aud_a0 = a;
    aud_mapped = 1;
}

int eng_speed(void) { return eng_speed_pc; }

/* a game started, or a state was loaded: the sound goes on from where it is */
static void aud_clock_sync(double sound_us)
{
    if (!aud_mapped) return;
    aud_v0 = eng_clock_us();
    aud_a0 = sound_us;
}

void eng_audio_clock_loaded(void) { aud_clock_sync(eng_audio_time()); }

/* the speaker changed: at the volume of the kind of sound playing */
static void eng_speaker(double us, int on, uint16_t div)
{
    us = aud_us(us);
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
    eng_seq_check_speaker(us, on, div);
}

/* the game's sound events (game/shared/sound.h), for the Enhanced sequencer; read-only */
static void eng_sound_tap(int what, uint16_t n, const uint8_t *list, int x)
{
    const GameModule *g = eng_cur;
    double us = eng_audio_clock();
    switch (what) {
    case SH_TAP_START: {
        static uint16_t notes[1024];
        int len = 0;
        const uint8_t *end = eng_image_mem() + 0x110000;
        while (len < 1024 && list + 2 * len + 1 < end) {
            notes[len] = (uint16_t)(list[2 * len] | list[2 * len + 1] << 8);
            if (!notes[len++]) break;
        }
        int kind = g && n < g->nsounds ? g->sound_kinds[n] : ENG_KIND_OTHER;
        int jingle = g && n < 16 && (g->jingles >> n & 1);
        eng_seq_start(us, n, notes, len, kind, jingle);
        break; }
    case SH_TAP_TICK: eng_seq_tick(us); break;
    case SH_TAP_STOP: eng_seq_stop(us); break;
    case SH_TAP_AT:
        if (g && g->context && g->context->screen_x) {
            /* the source's place on the screen, 0..319: -1 at the left edge, 1 at the right */
            int sx = g->context->screen_x(x);
            eng_seq_at(us, n, (float)(sx - 160) / 160.0f * 0.8f);
        }
        break;
    default: break;
    }
}

static void eng_routine(const Lifted *l)
{
    if (eng_cur && eng_cur->context) eng_cur->context->routine(l);
}

unsigned long eng_game_frames;

static void eng_game_frame(void)
{
    eng_game_frames++;
    if (eng_cur && eng_cur->context) eng_cur->context->game_frame();
    if (eng_replay_on) { eng_state_frames++; return; }
    if (eng_state && eng_cur && eng_cur->digest)
        fprintf(eng_state, "%llu %lu %016llX\n", (unsigned long long)eng_clock_frame(), eng_state_frames++,
                (unsigned long long)eng_cur->digest());
}

/* back to the platform until it resumes the game; unwind if it was stopped */
static void eng_yield(void)
{
    if (eng_fiber_on()) {
        eng_fiber_yield();
        if (eng_abort) longjmp(eng_task_jb, 1);
    }
}

/* the end of a display frame: update the music's context, then back to the platform */
static void eng_display_frame(void)
{
    if (eng_cur && eng_cur->context) {
        char keys[ENG_CTX_KEYS_MAX][64];
        const char *list[ENG_CTX_KEYS_MAX + 1];
        eng_cur->context->frame(&eng_ctx);
        eng_context_keys(eng_cur->id, &eng_ctx, keys, list);
        if (!eng_replay_on) eng_music_context(list);
        if (eng_log && !eng_replay_on) {
            char d[160], line[200];
            eng_context_describe(&eng_ctx, d, sizeof d);
            snprintf(line, sizeof line, "%s | %s", d, eng_music_now());
            if (strcmp(line, eng_log_last)) {
                fprintf(eng_log, "%llu %s %s\n", (unsigned long long)eng_clock_frame(), eng_cur->id, line);
                memcpy(eng_log_last, line, sizeof line);
            }
        }
    }
    eng_yield();
}

/* load the EXE from dir, unpack it and set up the converted routines */
static int eng_load_exe(const GameModule *g, const char *dir)
{
    char exe[1100];
    if (!find_exe(g, dir, exe, sizeof exe)) snprintf(exe, sizeof exe, "%s/%s", dir, g->exe);
    eng_image_init(dir);
    if (eng_image_load(exe) || eng_image_unpack() < 0) { fprintf(stderr, "cannot load %s\n", exe); return 0; }
    lift_init(g->lifted, *g->nlifted, g->code_para, g->data_para, 1);
    /* the EXE's size and hash, for save states */
    eng_exe_len = 0;
    eng_exe_fnv = 0xCBF29CE484222325ull;
    FILE *f = eng_fopen(exe, "rb");
    if (f) {
        int c;
        while ((c = getc(f)) != EOF) { eng_exe_fnv = (eng_exe_fnv ^ (uint8_t)c) * 0x100000001B3ull; eng_exe_len++; }
        fclose(f);
    }
    return 1;
}

uint32_t eng_exe_size(void) { return eng_exe_len; }
uint64_t eng_exe_hash(void) { return eng_exe_fnv; }

/* a game run, on the game's stack, until it goes back to DOS or eng_stop unwinds it */
static void eng_task(void)
{
    if (setjmp(eng_task_jb) == 0) {
        lift_on_exit(&eng_task_jb);
        eng_task_body();
    }
}

static void eng_game_main(void)
{
    if (eng_cur->run) eng_cur->run();
    else while (eng_clock_run_frame()) {}
}

/* a run resumed at a safe point: the game's main jumps there (game/resume.h) */
static void eng_resume_main(void)
{
    eng_cur->main();
}

/* unwind the run, which waits between two frames (one not yet begun is just dropped) */
static void eng_unwind(void)
{
    if (eng_task_running && !eng_fiber_done() && eng_fiber_begun()) {
        eng_abort = 1;
        eng_fiber_resume();
        eng_abort = 0;
    }
    eng_task_running = 0;
}

int eng_run_from(int point)
{
    if (!eng_cur || (point && !eng_cur->main)) return 0;
    eng_unwind();
    game_resume.point = point;
    eng_task_body = point ? eng_resume_main : eng_game_main;
    if (!eng_fiber_start(eng_task)) return 0;
    eng_task_running = 1;
    return 1;
}

void eng_replay(int on)
{
    eng_replay_on = on;
    vtap_hook = on ? NULL : eng_scene_tap;
    sh_sound_tap = on ? NULL : eng_sound_tap;
    eng_clock_speaker = on ? NULL : eng_speaker;
}

int eng_replaying(void) { return eng_replay_on; }

/* the run is over: the hooks off */
static void eng_finish(void)
{
    if (eng_cur) eng_state_stop();
    if (eng_cur && eng_cur->frame_hook) *eng_cur->frame_hook = NULL;
    lift_enter_hook = NULL;
    vtap_hook = NULL;
    sh_sound_tap = NULL;
    eng_cur = NULL;
    eng_task_running = 0;
}

void eng_stop(void)
{
    eng_unwind();
    eng_finish();
}

static int eng_between_done;            /* eng_picture took the frame's turn of eng_state_between */

int eng_start(const GameModule *g, const char *dir)
{
    eng_stop();
    for (int k = 0; k < ENG_NGAMES; k++) if (eng_games[k]->frame_hook) *eng_games[k]->frame_hook = NULL;
    if (!(g->load ? g->load(g, dir) : eng_load_exe(g, dir))) return 0;
    eng_cur = g;
    eng_ports_joystick_range(g->joy_mid ? g->joy_mid : 40, g->joy_reach ? g->joy_reach : 30);
    memset(&eng_ctx, 0, sizeof eng_ctx);
    eng_log_last[0] = 0;
    eng_between_done = 0;
    if (g->context) g->context->reset();
    if (g->frame_hook) *g->frame_hook = eng_game_frame;
    lift_enter_hook = eng_routine;
    sh_sound_tap = eng_sound_tap;
    eng_clock_speaker = eng_speaker;
    eng_clock_on_frame(eng_display_frame);
    eng_clock_on_picture(eng_yield);
    aud_clock_sync(eng_clock_us());
    eng_audio_reset(eng_audio_clock());
    eng_scene_reset(g->video);
    vtap_hook = eng_scene_tap;
    eng_replay_on = 0;
    memset(eng_keys_down, 0, sizeof eng_keys_down);
    eng_state_start();
    eng_task_body = eng_game_main;
    if (!eng_fiber_start(eng_task)) { fprintf(stderr, "cannot make the game's stack\n"); eng_finish(); return 0; }
    eng_task_running = 1;
    return 1;
}


int eng_frame(void)
{
    if (!eng_cur || !eng_task_running) return 0;
    if (!eng_between_done) eng_state_between();
    eng_between_done = 0;
    eng_fiber_resume();
    if (eng_fiber_done()) { eng_finish(); return 0; }
    return 1;
}

int eng_picture(void)
{
    if (!eng_cur || !eng_task_running) return 0;
    eng_state_between();
    eng_between_done = 1;
    eng_clock_picture_arm();
    eng_fiber_resume();
    if (eng_fiber_done()) { eng_finish(); return 0; }
    return 1;
}

void eng_key(uint8_t scancode)
{
    if (eng_cur) eng_state_input(ENG_IN_KEY, scancode, 0, 0, 0);
    eng_keys_down[scancode & 0x7F] = !(scancode & 0x80);
    eng_input_key(scancode);
}

void eng_joystick(int x, int y, int b1, int b2)
{
    if (eng_cur) eng_state_input(ENG_IN_JOY, x, y, b1, b2);
    eng_input_joystick(x, y, b1, b2);
}

void eng_poke(uint16_t off, uint16_t val, int word)
{
    if (!eng_cur) return;
    eng_state_input(word ? ENG_IN_POKE16 : ENG_IN_POKE8, off & 0xFF, off >> 8, val & 0xFF, val >> 8);
    if (word) V16(off) = val;
    else V8(off) = (uint8_t)val;
}

uint16_t eng_peek16(uint16_t off) { return eng_cur ? V16(off) : 0; }

int eng_key_held(uint8_t scancode) { return eng_cur && eng_keys_down[scancode & 0x7F]; }

int eng_log_context(const char *path)
{
    eng_log_close();
    eng_log = eng_fopen(path, "w");
    if (!eng_log) { perror(path); return 0; }
    return 1;
}

void eng_log_close(void)
{
    if (eng_log) fclose(eng_log);
    eng_log = NULL;
}

int eng_state_log(const char *path)
{
    eng_state_close();
    eng_state = eng_fopen(path, "w");
    if (!eng_state) { perror(path); return 0; }
    eng_state_frames = 0;
    fprintf(eng_state, "# state trace: display-frame game-frame digest\n");
    return 1;
}

void eng_state_close(void)
{
    if (eng_state) fclose(eng_state);
    eng_state = NULL;
}
