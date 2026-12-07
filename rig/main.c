/* main.c - headless runner for the test rig.
 *
 *   rig GAMEDIR EXE [-f FRAMES] [-i SCRIPT] [-s DIR] [-e N] [-t]
 *
 *   -f  frames to run (60 per second of game time), default 600
 *   -i  input script: lines of "<frame> down|up|tap <key>", or "<frame> poke|pokew <offset> <value>"
 *       (hex, in the game's data segment; needs -g) to set up a state for a test. # comments
 *   -s  write a screenshot (PPM) every N frames (-e, default 60) and at the end into DIR
 *   -t  print the text screen at the end (and with each screenshot)
 *   -H  print a hash of the screen at every frame end ("H frame hash"), to compare runs' timing
 *       (tools/timing.py)
 *   -S FILE  the state trace (needs -g, and -c or -v): a line at the end of every game frame,
 *       "display-frame game-frame digest" (game/digest.h; tools/statediff.py compares two)
 *   -Sraw FILE  with -S: the state itself at every game frame, as changes (for statediff.py)
 *   -A FILE  the speaker's events: "time-us on divisor" at each change of the gate or divisor
 */
#include "../engine/cpu.h"
#include "../engine/clock.h"
#include "../engine/image.h"
#include "../engine/dos.h"
#include "../engine/ports.h"
#include "../engine/display/display.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include "../game/x86.h"
#include "../game/digest.h"
#include "verify.h"

void cpu_step(void);                    /* the 8086 interpreter (cpu.c) */

extern const Lifted mm3_lifted[]; extern const int mm3_nlifted;
extern const Lifted mm1_lifted[]; extern const int mm1_nlifted;
void ovl_loaded(void);

typedef struct { const char *name; uint8_t sc; } Key;
static const Key keys[] = {
    {"esc",1},{"1",2},{"2",3},{"3",4},{"4",5},{"5",6},{"6",7},{"7",8},{"8",9},{"9",10},{"0",11},
    {"minus",12},{"equals",13},{"backspace",14},{"tab",15},{"q",16},{"w",17},{"e",18},{"r",19},{"t",20},
    {"y",21},{"u",22},{"i",23},{"o",24},{"p",25},{"enter",28},{"ctrl",29},{"a",30},{"s",31},{"d",32},
    {"f",33},{"g",34},{"h",35},{"j",36},{"k",37},{"l",38},{"lshift",42},{"z",44},{"x",45},{"c",46},
    {"v",47},{"b",48},{"n",49},{"m",50},{"rshift",54},{"alt",56},{"space",57},{"f1",59},{"f2",60},
    {"f3",61},{"f4",62},{"f5",63},{"f6",64},{"f7",65},{"f8",66},{"f9",67},{"f10",68},
    {"up",72},{"left",75},{"right",77},{"down",80},{NULL,0}
};

typedef struct { long frame; int down; uint8_t sc; int poke; uint16_t off, val; } Ev;   /* poke: 1 byte, 2 word */
static Ev evs[4096]; static int nev;

static int keycode(const char *n)
{
    for (int i = 0; keys[i].name; i++) if (!strcmp(keys[i].name, n)) return keys[i].sc;
    fprintf(stderr, "unknown key %s\n", n); exit(1);
}

static void load_script(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) { perror(path); exit(1); }
    char line[256];
    while (fgets(line, sizeof line, f)) {
        long fr; char act[16], key[32]; unsigned o, v;
        if (line[0] == '#') continue;
        if (sscanf(line, "%ld %15s %x %x", &fr, act, &o, &v) == 4 && !strncmp(act, "poke", 4)) {
            evs[nev++] = (Ev){fr, 0, 0, act[4] == 'w' ? 2 : 1, o, v};
            continue;
        }
        if (sscanf(line, "%ld %15s %31s", &fr, act, key) != 3) continue;
        int sc = keycode(key);
        if (!strcmp(act, "tap")) {
            evs[nev++] = (Ev){fr, 1, sc, 0, 0, 0}; evs[nev++] = (Ev){fr + 8, 0, sc, 0, 0, 0};
        } else evs[nev++] = (Ev){fr, !strcmp(act, "down"), sc, 0, 0, 0};
    }
    fclose(f);
}

static void shot(const char *dir, long fr, int text)
{
    static uint8_t rgb[320 * 200 * 3];
    char path[512];
    if (text) { static char t[4096]; eng_display_text(t); printf("--- frame %ld (mode %02X)\n%s", fr, eng_display_mode(), t); if (text > 1) eng_display_attrs(); }
    if (!dir) return;
    eng_display_render(rgb);
    snprintf(path, sizeof path, "%s/f%06ld.ppm", dir, fr);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n320 200\n255\n");
    fwrite(rgb, 1, sizeof rgb, f);
    fclose(f);
}

static struct { long frames, every; const char *dir; int text, hash; jmp_buf done; } run;

static void hash_screen(long fr)
{
    static uint8_t rgb[320 * 200 * 3];
    static char t[4096];
    uint32_t h = 2166136261u;
    if (eng_display_mode() <= 3) { eng_display_text(t); for (char *p = t; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u; }
    else { eng_display_render(rgb); for (size_t i = 0; i < sizeof rgb; i++) h = (h ^ rgb[i]) * 16777619u; }
    printf("H %ld %08X\n", fr, h);
}

static void apply_events(long fr)
{
    void (*wh)(uint32_t) = cpu_write_hook;
    cpu_write_hook = NULL;                      /* a poke is the script's, not the routine's that runs (RIG_WRITERS) */
    for (int i = 0; i < nev; i++) if (evs[i].frame == fr) {
        if (evs[i].poke == 1) SET8(game_dseg, evs[i].off, evs[i].val);
        else if (evs[i].poke == 2) SET16(game_dseg, evs[i].off, evs[i].val);
        else eng_input_key(evs[i].down ? evs[i].sc : evs[i].sc | 0x80);
    }
    cpu_write_hook = wh;
}

/* ---- the state trace (-S, -Sraw) ---- */
static struct {
    FILE *f, *raw;
    int (*regions)(StateRegion *r);
    uint64_t (*digest)(void);
    unsigned long frames;                   /* game frames so far */
    uint8_t *prev, *now;                    /* the state, regions one after another */
    uint32_t size;
} st;

static void put32(FILE *f, uint32_t v) { uint8_t b[4] = { v, v >> 8, v >> 16, v >> 24 }; fwrite(b, 1, 4, f); }

/* the regions once, at the head of the raw file; their layout is the game's, the same every frame */
static void state_raw_head(const char *game)
{
    StateRegion r[STATE_REGIONS_MAX];
    int n = st.regions(r);
    fprintf(st.raw, "MMSTATE 1 %s\n", game);
    st.size = 0;
    for (int i = 0; i < n; i++) { fprintf(st.raw, "R %s %04X %X\n", r[i].seg, r[i].off, r[i].len); st.size += r[i].len; }
    fprintf(st.raw, "END\n");
    st.prev = calloc(1, st.size); st.now = calloc(1, st.size);
}

/* a game frame has ended: its digest, and the bytes that changed since the last one */
static void state_frame(void)
{
    unsigned long g = st.frames++;
    fprintf(st.f, "%llu %lu %016llX\n", (unsigned long long)eng_clock_frame(), g, (unsigned long long)st.digest());
    if (!st.raw) return;
    StateRegion r[STATE_REGIONS_MAX];
    int n = st.regions(r);
    uint32_t at = 0;
    for (int i = 0; i < n; i++) { memcpy(st.now + at, &cpu.memory[r[i].lin], r[i].len); at += r[i].len; }
    /* runs of changed bytes (the first frame: all), joined across gaps under 8 bytes */
    uint32_t runs[2 * 4096]; int nr = 0;
    for (uint32_t a = 0; a < st.size && nr < 4096;) {
        if (g && st.now[a] == st.prev[a]) { a++; continue; }
        uint32_t b = a + 1, same = 0;
        while (b < st.size && (same < 8 || nr == 4095)) {
            if (g && st.now[b] == st.prev[b]) same++; else same = 0;
            b++;
        }
        b -= same;
        runs[2 * nr] = a; runs[2 * nr + 1] = b - a; nr++;
        a = b;
    }
    fputc('F', st.raw); put32(st.raw, (uint32_t)eng_clock_frame()); put32(st.raw, (uint32_t)g); put32(st.raw, (uint32_t)nr);
    for (int i = 0; i < nr; i++) {
        put32(st.raw, runs[2 * i]); put32(st.raw, runs[2 * i + 1]);
        fwrite(st.now + runs[2 * i], 1, runs[2 * i + 1], st.raw);
    }
    uint8_t *t = st.prev; st.prev = st.now; st.now = t;
}

/* ---- the speaker's events (-A) ---- */
static FILE *spk;
static void speaker_event(double us, int on, uint16_t div)
{
    fprintf(spk, "%.1f %d %u\n", us, on, div);
}

/* ---- RIG_PROF: where the time goes, sampled every 256 instructions ---- */
static uint32_t prof[0x10000];
static void prof_sample(void) { if (!(eng_icount & 255)) prof[cpu.ip]++; }
static void prof_dump(void)
{
    for (int k = 0; k < 15; k++) { int best = 0; for (int i = 1; i < 0x10000; i++) if (prof[i] > prof[best]) best = i; if (!prof[best]) break; fprintf(stderr, "prof %04X: %u\n", best, prof[best]); prof[best] = 0; }
}

/* frame fr has just ended */
static void on_frame(void)
{
    long fr = (long)eng_clock_frame() - 1;
    if (run.hash) hash_screen(fr);
    if (run.every && fr % run.every == 0 && fr) shot(run.dir, fr, run.text);
    if (fr + 1 >= run.frames) longjmp(run.done, 1);
    apply_events(fr + 1);
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: rig GAMEDIR EXE [-f N] [-i SCRIPT] [-s DIR] [-e N] [-t]\n"); return 1; }
    long frames = 600, every = 60; const char *dir = NULL; int text = 0;
    const char *game = NULL; int lmode = 0, strict = 0, lim = 0;
    const char *state_file = NULL, *raw_file = NULL, *spk_file = NULL;
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "-f") && i + 1 < argc) frames = atol(argv[++i]);
        else if (!strcmp(argv[i], "-i") && i + 1 < argc) load_script(argv[++i]);
        else if (!strcmp(argv[i], "-s") && i + 1 < argc) dir = argv[++i];
        else if (!strcmp(argv[i], "-e") && i + 1 < argc) every = atol(argv[++i]);
        else if (!strcmp(argv[i], "-t")) text = 1;
        else if (!strcmp(argv[i], "-H")) run.hash = 1;
        else if (!strcmp(argv[i], "-g") && i + 1 < argc) game = argv[++i];
        else if (!strcmp(argv[i], "-c")) lmode = 1;
        else if (!strcmp(argv[i], "-v")) lmode = 2;
        else if (!strcmp(argv[i], "-vf")) { lmode = 2; strict = 1; }
        else if (!strcmp(argv[i], "-n") && i + 1 < argc) lim = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-ta")) text = 2;
        else if (!strcmp(argv[i], "-S") && i + 1 < argc) state_file = argv[++i];
        else if (!strcmp(argv[i], "-Sraw") && i + 1 < argc) raw_file = argv[++i];
        else if (!strcmp(argv[i], "-A") && i + 1 < argc) spk_file = argv[++i];
    }
    eng_interpreter = cpu_step;            /* the engine runs the original's instructions here */
    eng_image_init(argv[1]);
    if (eng_image_load(argv[2])) { fprintf(stderr, "cannot load %s\n", argv[2]); return 1; }
    if (getenv("RIG_UNPACK_CHECK")) {
        /* the C unpacking against LINK's stub run on the interpreter: the same machine at the entry? */
        void *c = eng_image_snap_new();
        if (eng_image_unpack() != 1) { fprintf(stderr, "not EXEPACKed\n"); return 1; }
        uint16_t ecs = cpu.s[CS], eip = cpu.ip; uint64_t eic = eng_icount;
        eng_image_snap_take(c);
        eng_icount = 0;
        eng_image_init(argv[1]);
        eng_image_load(argv[2]);
        while (!(cpu.s[CS] == ecs && cpu.ip == eip)) { eng_step(); eng_clock_service(); }
        int d = eng_image_snap_diff(c, 0xFFFF, 20);
        printf("unpack check: entry %04X:%04X, %d differences, instructions %llu (C) %llu (stub)\n", ecs, eip, d,
               (unsigned long long)eic, (unsigned long long)eng_icount);
        return d || eic != eng_icount;
    }
    /* -c runs no original code at all: the C unpacks the EXE too (RIG_STUB=1: the stub does, as in -v) */
    if (lmode == 1 && !getenv("RIG_STUB") && eng_image_unpack() < 0) return 1;
    const Lifted *lt = NULL; int ln = 0;
    if (game && !strcmp(game, "mm3")) { lt = mm3_lifted; ln = mm3_nlifted; lift_init(lt, ln, 0x0000, 0x0000, lmode); verify_init(strict, lim); }
    else if (game && !strcmp(game, "mm1")) { lt = mm1_lifted; ln = mm1_nlifted; lift_init(lt, ln, 0x0FFA, 0x0FFA, lmode); verify_init(strict, lim); verify_measure_overlays(0x2FB0, ovl_loaded); }
    if (state_file) {
        if (!game || (strcmp(game, "mm1") && strcmp(game, "mm3"))) { fprintf(stderr, "-S needs -g mm1|mm3\n"); return 1; }
        if (!(st.f = fopen(state_file, "w"))) { perror(state_file); return 1; }
        int mm1 = !strcmp(game, "mm1");
        st.regions = mm1 ? mm1_state_regions : mm3_state_regions;
        st.digest = mm1 ? mm1_state_digest : mm3_state_digest;
        if (mm1) mm1_frame_hook = state_frame; else mm3_frame_hook = state_frame;
        fprintf(st.f, "# state trace %s: display-frame game-frame digest\n", game);
        if (raw_file) {
            if (!(st.raw = fopen(raw_file, "wb"))) { perror(raw_file); return 1; }
            state_raw_head(game);
        }
    }
    if (spk_file) {
        if (!(spk = fopen(spk_file, "w"))) { perror(spk_file); return 1; }
        fprintf(spk, "# speaker: time-us on divisor\n");
        eng_clock_speaker = speaker_event;
    }
    /* the per-frame work happens in on_frame, which the machine calls at every frame end,
       even when the game is deep in converted C that never comes back to this loop */
    run.frames = frames; run.every = every; run.dir = dir; run.text = text;
    apply_events(0);
    eng_clock_on_frame(on_frame);
    lift_on_exit(&run.done);
    if (getenv("RIG_PROF")) eng_clock_probe = prof_sample;
    int how = setjmp(run.done);
    if (!how) while (eng_clock_run_frame()) {}
    if (how != 1) printf("exited at frame %llu\n", (unsigned long long)eng_clock_frame());
    if (st.f) fclose(st.f);
    if (st.raw) fclose(st.raw);
    if (spk) fclose(spk);
    shot(dir, frames, text);
    eng_display_debug();
    if (lt) verify_report(lt, ln);
    if (getenv("RIG_PROF")) prof_dump();
    printf("frames %llu, instructions %llu, mode %02X, CS:IP %04X:%04X\n",
           (unsigned long long)eng_clock_frame(), (unsigned long long)eng_icount, eng_display_mode(), cpu.s[CS], cpu.ip);
    return 0;
}
