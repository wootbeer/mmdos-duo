/* state.c - save states, quick restart and rewind (state.h) */
#include "osfile.h"
#include "state.h"
#include "engine.h"
#include "machine.h"
#include "run.h"
#include "files.h"
#include "../game/shared/vtap.h"
#include "../game/shared/view.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STATE_MAGIC "MMDUOST\x1A"
#define STATE_VERSION 2              /* 2: Widescreen "Wide" (the view's extension) in the C state */

/* ---------------- bytes ---------------- */
typedef struct { uint8_t *p; size_t n, cap; int bad; } Buf;

static void buf_put(Buf *b, const void *p, size_t n)
{
    if (b->bad) return;
    if (b->n + n > b->cap) {
        size_t cap = b->cap ? b->cap : 1 << 16;
        while (cap < b->n + n) cap *= 2;
        uint8_t *q = (uint8_t *)realloc(b->p, cap);
        if (!q) { b->bad = 1; return; }
        b->p = q; b->cap = cap;
    }
    if (n) memcpy(b->p + b->n, p, n);
    b->n += n;
}
static void buf_u32(Buf *b, uint32_t v) { buf_put(b, &v, 4); }
static void buf_u64(Buf *b, uint64_t v) { buf_put(b, &v, 8); }

typedef struct { const uint8_t *p, *end; int bad; } Rd;
static const uint8_t *rd_take(Rd *r, size_t n)
{
    if (r->bad || (size_t)(r->end - r->p) < n) { r->bad = 1; return NULL; }
    const uint8_t *q = r->p;
    r->p += n;
    return q;
}
static uint32_t rd_u32(Rd *r) { uint32_t v = 0; const uint8_t *q = rd_take(r, 4); if (q) memcpy(&v, q, 4); return v; }
static uint64_t rd_u64(Rd *r) { uint64_t v = 0; const uint8_t *q = rd_take(r, 8); if (q) memcpy(&v, q, 8); return v; }

/* lists of variables (GameVar) to bytes and back */
static void vars_put(Buf *b, const GameVar *l)
{
    for (; l && l->p; l++) buf_put(b, l->p, l->n);
}
static size_t vars_size(const GameVar *l)
{
    size_t n = 0;
    for (; l && l->p; l++) n += l->n;
    return n;
}
static void vars_get(Rd *r, const GameVar *l)
{
    for (; l && l->p; l++) { const uint8_t *q = rd_take(r, l->n); if (q) memcpy(l->p, q, l->n); }
}

/* the C state besides the machine: the engine's, the clock's, the dispatch's, the game's */
static void cstate_put(Buf *b)
{
    const GameModule *g = eng_game();
    vars_put(b, eng_vars);
    vars_put(b, eng_clock_vars);
    vars_put(b, lift_vars);
    for (const GameVar *const *l = g->saved; l && *l; l++) vars_put(b, *l);
}
static size_t cstate_size(void)
{
    const GameModule *g = eng_game();
    size_t n = vars_size(eng_vars) + vars_size(eng_clock_vars) + vars_size(lift_vars);
    for (const GameVar *const *l = g->saved; l && *l; l++) n += vars_size(*l);
    return n;
}
static void cstate_get(Rd *r)
{
    const GameModule *g = eng_game();
    vars_get(r, eng_vars);
    vars_get(r, eng_clock_vars);
    vars_get(r, lift_vars);
    for (const GameVar *const *l = g->saved; l && *l; l++) vars_get(r, *l);
}

/* what is only seen and heard: the sound being made, the scene, the tap's sources */
static size_t view_size_sound(void)
{
    size_t n = 0;
    for (const GameVar *const *l = (const GameVar *const *)eng_audio_vars; *l; l++) n += vars_size(*l);
    return n;
}

/* ---------------- the latest safe point, and the input since ---------------- */
typedef struct { uint64_t frame; int8_t kind, a, b, c, d; } Input;
#define INPUT_BYTES 13

static struct {
    int valid, point;
    uint64_t frame;
    void *machine;                      /* eng_image_snap_* */
    Buf cstate, files;
} snap;
static Input *ilog;
static size_t nilog, capilog;
static int stage_mark, restart_pending;
void eng_rewind_tick(void);
static EngState *restart;

struct EngState { uint8_t *p; size_t n; uint64_t frame; };
static int loaded_view_extra;
int eng_state_view_extra(void) { return loaded_view_extra; }

/* the open files: handle, mode, name */
static void files_put(Buf *b)
{
    uint32_t n = 0;
    for (int h = 0; h < ENG_FILES; h++) if (eng_files_name(h, NULL)) n++;
    buf_u32(b, n);
    for (int h = 0; h < ENG_FILES; h++) {
        const char *mode, *name = eng_files_name(h, &mode);
        if (!name) continue;
        char rec[4 + 4 + 64] = { 0 };
        rec[0] = (char)h;
        snprintf(rec + 4, 4, "%s", mode);
        snprintf(rec + 8, 64, "%s", name);
        buf_put(b, rec, sizeof rec);
    }
}

static void take(int point)
{
    if (!snap.machine && !(snap.machine = eng_image_snap_new())) return;
    eng_image_snap_take(snap.machine);
    snap.cstate.n = 0;
    cstate_put(&snap.cstate);
    snap.files.n = 0;
    files_put(&snap.files);
    snap.valid = !snap.cstate.bad && !snap.files.bad;
    snap.point = point;
    snap.frame = eng_clock_frame();
    nilog = 0;
    if (stage_mark) { stage_mark = 0; restart_pending = 1; }
}

/* the game at a safe point (on its stack): the first one of each display frame is kept. Widescreen
   "Wide" changes here (eng_set_view_extra), so the snapshot has the value the frame plays with */
static void safe_point(int point)
{
    game_view_extra = eng_view_extra_want();
    if (snap.valid && snap.point && snap.frame == eng_clock_frame() && !stage_mark) return;
    take(point);
}

static void game_ev(int ev)
{
    if (ev == GAME_EV_STAGE) stage_mark = 1;
}

void eng_state_input(int kind, int a, int b, int c, int d)
{
    if (nilog == capilog) {
        size_t cap = capilog ? capilog * 2 : 1024;
        Input *q = (Input *)realloc(ilog, cap * sizeof *q);
        if (!q) { snap.valid = 0; return; }   /* (no state can be taken until the next safe point) */
        ilog = q; capilog = cap;
    }
    Input *e = &ilog[nilog++];
    e->frame = eng_clock_frame();
    e->kind = (int8_t)kind; e->a = (int8_t)a; e->b = (int8_t)b; e->c = (int8_t)c; e->d = (int8_t)d;
}

void eng_state_start(void)
{
    snap.valid = 0;
    stage_mark = restart_pending = 0;
    eng_state_free(restart);
    restart = NULL;
    eng_rewind_clear();
    game_view_extra = eng_view_extra_want();
    take(0);                            /* the EXE's entry */
    game_safe_point_hook = safe_point;
    game_event_hook = game_ev;
}

void eng_state_stop(void)
{
    game_safe_point_hook = NULL;
    game_event_hook = NULL;
    snap.valid = 0;
    eng_rewind_clear();
}

/* ---------------- states ---------------- */
EngState *eng_state_capture(void)
{
    if (!eng_game() || !snap.valid) return NULL;
    Buf b = { 0 };
    buf_u32(&b, (uint32_t)snap.point);
    buf_u64(&b, snap.frame);
    buf_u32(&b, (uint32_t)sizeof(EngMachine));
    buf_put(&b, snap.machine, sizeof(EngMachine));
    buf_u32(&b, (uint32_t)snap.cstate.n);
    buf_put(&b, snap.cstate.p, snap.cstate.n);
    buf_put(&b, snap.files.p, snap.files.n);
    buf_u32(&b, (uint32_t)nilog);
    for (size_t i = 0; i < nilog; i++) {
        uint8_t rec[INPUT_BYTES];
        memcpy(rec, &ilog[i].frame, 8);
        rec[8] = (uint8_t)ilog[i].kind; rec[9] = (uint8_t)ilog[i].a; rec[10] = (uint8_t)ilog[i].b;
        rec[11] = (uint8_t)ilog[i].c; rec[12] = (uint8_t)ilog[i].d;
        buf_put(&b, rec, sizeof rec);
    }
    uint64_t frame = eng_clock_frame();
    buf_u64(&b, frame);
    /* what is seen and heard now */
    buf_u32(&b, (uint32_t)view_size_sound());
    for (const GameVar *const *l = (const GameVar *const *)eng_audio_vars; *l; l++) vars_put(&b, *l);
    buf_u32(&b, (uint32_t)vars_size(vtap_vars));
    vars_put(&b, vtap_vars);
    size_t sn = 0;
    uint8_t *scene = eng_scene_save(&sn);
    if (!scene) b.bad = 1;
    buf_u32(&b, (uint32_t)sn);
    buf_put(&b, scene, sn);
    free(scene);
    EngState *s = (EngState *)malloc(sizeof *s);
    if (b.bad || !s) { free(b.p); free(s); return NULL; }
    s->p = b.p; s->n = b.n; s->frame = frame;
    return s;
}

void eng_state_free(EngState *s)
{
    if (!s) return;
    free(s->p);
    free(s);
}

uint64_t eng_state_frame(const EngState *s) { return s ? s->frame : 0; }

int eng_state_apply(const EngState *s)
{
    if (!s || !eng_game()) return 0;
    /* check it all before changing anything */
    Rd r = { s->p, s->p + s->n, 0 };
    int point = (int)rd_u32(&r);
    uint64_t sframe = rd_u64(&r);
    if (rd_u32(&r) != sizeof(EngMachine)) return 0;
    const uint8_t *machine = rd_take(&r, sizeof(EngMachine));
    uint32_t ncs = rd_u32(&r);
    if (ncs != cstate_size()) return 0;
    const uint8_t *cs = rd_take(&r, ncs);
    const uint8_t *files_at = r.p;
    uint32_t nfiles = rd_u32(&r);
    if (nfiles > ENG_FILES) return 0;
    rd_take(&r, (size_t)nfiles * 72);
    const uint8_t *files_end = r.p;
    uint32_t nin = rd_u32(&r);
    const uint8_t *in = rd_take(&r, (size_t)nin * INPUT_BYTES);
    uint64_t frame = rd_u64(&r);
    uint32_t nsound = rd_u32(&r);
    if (nsound != view_size_sound()) return 0;
    const uint8_t *sound = rd_take(&r, nsound);
    uint32_t ntap = rd_u32(&r);
    if (ntap != vars_size(vtap_vars)) return 0;
    const uint8_t *tap = rd_take(&r, ntap);
    uint32_t nscene = rd_u32(&r);
    const uint8_t *scene = rd_take(&r, nscene);
    if (r.bad || frame < sframe) return 0;

    /* the run there is dropped (unwound: no code of it runs), then the machine and the C state at
       the safe point, and a run from it */
    if (!eng_run_from(point)) return 0;
    eng_files_close_all();
    Rd fr = { files_at, files_end, 0 };
    rd_u32(&fr);
    for (uint32_t i = 0; i < nfiles; i++) {
        const uint8_t *rec = rd_take(&fr, 72);
        char mode[4], name[64];
        memcpy(mode, rec + 4, 4); mode[3] = 0;
        memcpy(name, rec + 8, 64); name[63] = 0;
        if (!eng_files_reopen(rec[0], name, mode)) fprintf(stderr, "state: cannot open %s again\n", name);
    }
    eng_image_snap_put(machine);
    Rd cr = { cs, cs + ncs, 0 };
    cstate_get(&cr);
    loaded_view_extra = game_view_extra;
    char ovl[32];
    snprintf(ovl, sizeof ovl, "%s", lift_overlay_now());
    lift_overlay(ovl);                  /* that overlay's routines */
    /* the safe point is the latest one now */
    take(point);
    snap.frame = sframe;
    /* the run to the frame, with the input given then */
    eng_replay(1);
    stage_mark = restart_pending = 0;
    uint32_t k = 0;
    int ok = 1;
    for (;;) {
        /* the input given at this frame's end (at the EXE's entry: before the run starts) */
        for (; k < nin; k++) {
            const uint8_t *e = in + (size_t)k * INPUT_BYTES;
            uint64_t at;
            memcpy(&at, e, 8);
            if (at > eng_clock_frame()) break;
            if (e[8] == ENG_IN_KEY) eng_key(e[9]);
            else if (e[8] == ENG_IN_POKE8 || e[8] == ENG_IN_POKE16)
                eng_poke((uint16_t)(e[9] | e[10] << 8), (uint16_t)(e[11] | e[12] << 8), e[8] == ENG_IN_POKE16);
            else eng_joystick((int8_t)e[9], (int8_t)e[10], (int8_t)e[11], (int8_t)e[12]);
        }
        if (eng_clock_frame() >= frame) break;
        if (!eng_frame()) { ok = 0; break; }
    }
    eng_replay(0);
    if (!ok) return 0;
    /* what was seen and heard */
    Rd sr = { sound, sound + nsound, 0 };
    for (const GameVar *const *l = (const GameVar *const *)eng_audio_vars; *l; l++) vars_get(&sr, *l);
    Rd tr = { tap, tap + ntap, 0 };
    vars_get(&tr, vtap_vars);
    if (!eng_scene_load(scene, nscene)) eng_scene_reset(eng_game()->video);
    return 1;
}

void eng_state_between(void)
{
    if (restart_pending && !eng_replaying()) {
        eng_state_free(restart);
        restart = eng_state_capture();
        restart_pending = 0;
    }
    eng_rewind_tick();
}

int eng_state_restart(void)
{
    return restart && eng_state_apply(restart);
}

/* ---------------- packing: runs of a byte, and literals ----------------
   A token byte t: 0..127, t + 1 bytes as they are follow; 128..255, (t - 128) + 3 copies of
   the next byte */
static void pack(Buf *o, const uint8_t *p, size_t n)
{
    size_t i = 0, lit = 0;
    while (i < n) {
        size_t run = 1;
        while (i + run < n && run < 130 && p[i + run] == p[i]) run++;
        if (run >= 3) {
            while (lit) { size_t k = lit > 128 ? 128 : lit; uint8_t t = (uint8_t)(k - 1); buf_put(o, &t, 1); buf_put(o, p + i - lit, k); lit -= k; }
            uint8_t t[2] = { (uint8_t)(128 + run - 3), p[i] };
            buf_put(o, t, 2);
            i += run;
        } else {
            lit++;
            i++;
            if (lit == 128) { uint8_t t = 127; buf_put(o, &t, 1); buf_put(o, p + i - lit, lit); lit = 0; }
        }
    }
    if (lit) { uint8_t t = (uint8_t)(lit - 1); buf_put(o, &t, 1); buf_put(o, p + n - lit, lit); }
}

static int unpack(const uint8_t *p, size_t n, uint8_t *out, size_t want)
{
    size_t i = 0, o = 0;
    while (i < n) {
        uint8_t t = p[i++];
        if (t < 128) {
            size_t k = (size_t)t + 1;
            if (i + k > n || o + k > want) return 0;
            memcpy(out + o, p + i, k);
            i += k; o += k;
        } else {
            size_t k = (size_t)t - 128 + 3;
            if (i >= n || o + k > want) return 0;
            memset(out + o, p[i++], k);
            o += k;
        }
    }
    return o == want;
}

/* ---------------- files ---------------- */
typedef struct {
    char magic[8];
    uint32_t version, exe_size;
    char game[8];
    uint64_t exe_hash, frame;
    uint32_t machine, raw, packed, pad;
} StateHeader;

int eng_state_write(const EngState *s, const char *path, char *err, size_t n)
{
    const GameModule *g = eng_game();
    if (!s || !g) { snprintf(err, n, "no game"); return 0; }
    StateHeader h;
    memset(&h, 0, sizeof h);
    memcpy(h.magic, STATE_MAGIC, 8);
    h.version = STATE_VERSION;
    snprintf(h.game, sizeof h.game, "%s", g->id);
    h.exe_size = eng_exe_size();
    h.exe_hash = eng_exe_hash();
    h.frame = s->frame;
    h.machine = (uint32_t)sizeof(EngMachine);
    h.raw = (uint32_t)s->n;
    Buf b = { 0 };
    pack(&b, s->p, s->n);
    if (b.bad) { snprintf(err, n, "out of memory"); return 0; }
    h.packed = (uint32_t)b.n;
    FILE *f = eng_fopen(path, "wb");
    if (!f) { snprintf(err, n, "cannot write %s", path); free(b.p); return 0; }
    int ok = fwrite(&h, sizeof h, 1, f) == 1 && fwrite(b.p, 1, b.n, f) == b.n;
    ok = (fclose(f) == 0) && ok;
    free(b.p);
    if (!ok) snprintf(err, n, "cannot write %s", path);
    return ok;
}

EngState *eng_state_read(const char *path, char *err, size_t n)
{
    const GameModule *g = eng_game();
    if (!g) { snprintf(err, n, "no game"); return NULL; }
    FILE *f = eng_fopen(path, "rb");
    if (!f) { snprintf(err, n, "no state there"); return NULL; }
    StateHeader h;
    char game[9] = { 0 };
    if (fread(&h, sizeof h, 1, f) != 1 || memcmp(h.magic, STATE_MAGIC, 8)) { fclose(f); snprintf(err, n, "not a state"); return NULL; }
    memcpy(game, h.game, 8);
    if (strcmp(game, g->id)) { fclose(f); snprintf(err, n, "a state of %s, not %s", game, g->id); return NULL; }
    if (h.exe_size != eng_exe_size() || h.exe_hash != eng_exe_hash()) { fclose(f); snprintf(err, n, "made with another %s", g->exe); return NULL; }
    if (h.version != STATE_VERSION || h.machine != sizeof(EngMachine)) { fclose(f); snprintf(err, n, "made by another build"); return NULL; }
    uint8_t *packed = (uint8_t *)malloc(h.packed ? h.packed : 1);
    EngState *s = (EngState *)malloc(sizeof *s);
    uint8_t *raw = (uint8_t *)malloc(h.raw ? h.raw : 1);
    int ok = packed && s && raw && fread(packed, 1, h.packed, f) == h.packed && unpack(packed, h.packed, raw, h.raw);
    fclose(f);
    free(packed);
    if (!ok) { free(s); free(raw); snprintf(err, n, "a damaged state"); return NULL; }
    s->p = raw; s->n = h.raw; s->frame = h.frame;
    return s;
}

int eng_state_save(const char *path, char *err, size_t n)
{
    EngState *s = eng_state_capture();
    if (!s) { snprintf(err, n, "no state to take"); return 0; }
    int ok = eng_state_write(s, path, err, n);
    eng_state_free(s);
    return ok;
}

int eng_state_load(const char *path, char *err, size_t n)
{
    EngState *s = eng_state_read(path, err, n);
    if (!s) return 0;
    int ok = eng_state_apply(s);
    if (!ok) snprintf(err, n, "this state does not fit the game");
    eng_state_free(s);
    return ok;
}

/* ---------------- rewind ----------------
   The newest state is kept whole; each older one as its difference from the one after it
   (xor, then packed), so going back one is an unpack and an xor */
static struct {
    int every, keep;
    uint8_t **ent; size_t *len;         /* entries, oldest first: [0, n) */
    int n;
    uint8_t *newest; size_t newest_n;
    uint64_t newest_frame, *frames;
    uint64_t last_push;
    size_t bytes;
} RW = { 6, 300 };

void eng_rewind_setup(int every, int keep)
{
    eng_rewind_clear();
    RW.every = every < 1 ? 1 : every;
    RW.keep = keep < 1 ? 1 : keep;
}

void eng_rewind_clear(void)
{
    for (int i = 0; i < RW.n; i++) free(RW.ent[i]);
    free(RW.ent); free(RW.len); free(RW.frames); free(RW.newest);
    RW.ent = NULL; RW.len = NULL; RW.frames = NULL; RW.newest = NULL;
    RW.n = 0; RW.newest_n = 0; RW.bytes = 0; RW.last_push = 0;
}

int eng_rewind_count(void) { return RW.n + (RW.newest != NULL); }
size_t eng_rewind_bytes(void) { return RW.bytes + RW.newest_n; }

/* a's difference from b: a's length, then (a ^ b) packed */
static uint8_t *delta(const uint8_t *a, size_t an, const uint8_t *b, size_t bn, size_t *out_n)
{
    uint8_t *x = (uint8_t *)malloc(an ? an : 1);
    if (!x) return NULL;
    for (size_t i = 0; i < an; i++) x[i] = a[i] ^ (i < bn ? b[i] : 0);
    Buf o = { 0 };
    buf_u64(&o, an);
    pack(&o, x, an);
    free(x);
    if (o.bad) { free(o.p); return NULL; }
    *out_n = o.n;
    return o.p;
}

static void rewind_push(void)
{
    EngState *s = eng_state_capture();
    if (!s) return;
    if (RW.newest) {
        if (!RW.ent) {
            RW.ent = (uint8_t **)calloc((size_t)RW.keep, sizeof *RW.ent);
            RW.len = (size_t *)calloc((size_t)RW.keep, sizeof *RW.len);
            RW.frames = (uint64_t *)calloc((size_t)RW.keep, sizeof *RW.frames);
            if (!RW.ent || !RW.len || !RW.frames) { eng_state_free(s); eng_rewind_clear(); return; }
        }
        size_t dn = 0;
        uint8_t *d = delta(RW.newest, RW.newest_n, s->p, s->n, &dn);
        if (!d) { eng_state_free(s); return; }
        if (RW.n == RW.keep) {          /* the oldest goes */
            RW.bytes -= RW.len[0];
            free(RW.ent[0]);
            memmove(RW.ent, RW.ent + 1, (size_t)(RW.n - 1) * sizeof *RW.ent);
            memmove(RW.len, RW.len + 1, (size_t)(RW.n - 1) * sizeof *RW.len);
            memmove(RW.frames, RW.frames + 1, (size_t)(RW.n - 1) * sizeof *RW.frames);
            RW.n--;
        }
        RW.ent[RW.n] = d; RW.len[RW.n] = dn; RW.frames[RW.n] = RW.newest_frame;
        RW.n++;
        RW.bytes += dn;
        free(RW.newest);
    }
    RW.newest = s->p; RW.newest_n = s->n; RW.newest_frame = s->frame;
    free(s);
}

void eng_rewind_tick(void)
{
    if (eng_replaying() || !eng_game() || !snap.valid) return;
    uint64_t f = eng_clock_frame();
    if (RW.newest && f < RW.last_push + (uint64_t)RW.every) return;
    RW.last_push = f;
    rewind_push();
}

int eng_rewind_back(void)
{
    if (!RW.newest) return 0;
    /* the newest is where the game is (or just after it): go back past it */
    EngState s = { RW.newest, RW.newest_n, RW.newest_frame };
    if (RW.newest_frame + 1 >= eng_clock_frame() && RW.n) {
        /* the one before it */
        Rd r = { RW.ent[RW.n - 1], RW.ent[RW.n - 1] + RW.len[RW.n - 1], 0 };
        size_t an = (size_t)rd_u64(&r);
        uint8_t *a = (uint8_t *)malloc(an ? an : 1);
        if (!a || !unpack(r.p, (size_t)(r.end - r.p), a, an)) { free(a); return 0; }
        for (size_t i = 0; i < an && i < RW.newest_n; i++) a[i] ^= RW.newest[i];
        free(RW.newest);
        RW.bytes -= RW.len[RW.n - 1];
        free(RW.ent[RW.n - 1]);
        RW.newest = a; RW.newest_n = an; RW.newest_frame = RW.frames[RW.n - 1];
        RW.n--;
        s.p = RW.newest; s.n = RW.newest_n; s.frame = RW.newest_frame;
    }
    if (!eng_state_apply(&s)) return 0;
    RW.last_push = eng_clock_frame();   /* the next push after `every` frames of play */
    return 1;
}
