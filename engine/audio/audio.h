/* audio.h - the engine's sound: the PC speaker as a band-limited square (speaker.c), the sound
 * options (effects.c), the Enhanced voices (sequencer.c, voices.c), custom music (music.c) and
 * the mixer (mixer.c). No SDL: the platform pulls the samples with eng_audio_render.
 * Output is 44100 Hz stereo 16-bit. Times are machine time in microseconds. */
#ifndef ENG_AUDIO_H
#define ENG_AUDIO_H
#include <stdint.h>
#include <stdio.h>

#define ENG_AUDIO_RATE 44100

/* kinds of sound, for the volume of each (a table by sound number per game, engine.h) */
enum { ENG_KIND_SHOTS, ENG_KIND_HITS, ENG_KIND_BLASTS, ENG_KIND_ITEMS, ENG_KIND_MENU, ENG_KIND_OTHER, ENG_KINDS };
extern const char *const eng_kind_names[ENG_KINDS];     /* "Shots", ... (menu) */
extern const char *const eng_kind_keys[ENG_KINDS];      /* "shots", ... (ini) */

enum { ENG_REVERB_OFF, ENG_REVERB_LOW, ENG_REVERB_MEDIUM, ENG_REVERB_HIGH, ENG_REVERB_COUNT };

/* the Enhanced path's instruments (voices.c) */
enum { ENG_INST_SQUARE, ENG_INST_PULSE25, ENG_INST_PULSE12, ENG_INST_TRIANGLE, ENG_INST_SOFT, ENG_INST_COUNT };
extern const char *const eng_inst_names[ENG_INST_COUNT];    /* "Square", "Pulse 25%", ... (menu) */
extern const char *const eng_inst_keys[ENG_INST_COUNT];     /* "square", "pulse25", ... (ini) */
#define ENG_MAX_CHANNELS 8

typedef struct {
    int volume;         /* 0 to 100 */
    int speaker;        /* a small speaker's gentle low pass */
    int soft;           /* the square rounded toward a warmer wave */
    int stereo;         /* stereo width (chorus) */
    int reverb;         /* ENG_REVERB_* */
    int bass;           /* bass boost */
    int bandlimit;      /* 1: band-limited square; 0: edges on whole samples */
    int kind_volume[ENG_KINDS];     /* percent, 0 to 100 (100: as the game has it) */
    /* custom music (music.c) */
    int music;          /* 0: off (the default) */
    int music_volume;   /* 0 to 100 */
    int music_duck;     /* percent the music goes down to while an effect sounds; 100: no ducking */
    int music_mute_jingles; /* the game's jingles (death, boss beaten) silent while a track plays */
    int music_fade_ms;  /* fade between tracks */
    /* the Enhanced path (sequencer.c, voices.c): the game's sound lists played on voices */
    int enhanced;       /* 0: the speaker (the Original path, the default) */
    int channels;       /* voices, 1 to ENG_MAX_CHANNELS: a new sound takes a free one */
    int instruments;    /* 0: every sound a plain square; 1: inst[] by kind, with envelopes */
    int inst[ENG_KINDS];            /* ENG_INST_* of each kind of sound */
    int chorus;         /* a second, detuned oscillator on each voice */
    int positional;     /* a sound panned by where its source is on the screen */
} EngAudioSettings;

/* the settings used from the next render on */
void eng_audio_configure(const EngAudioSettings *s);
const EngAudioSettings *eng_audio_settings(void);

/* a game starts: its machine time starts here (also clears the music) */
void eng_audio_reset(double now_us);
/* the speaker changed at machine time us: on (gate and data), the PIT 2 divisor, and the gain
   of the sound playing (1: as it is; the volume of its kind) */
void eng_audio_speaker(double us, int on, uint16_t div, float gain);
extern long eng_audio_changes;          /* speaker changes so far */

/* make the sound up to machine time now_us; up to max frames (stereo pairs) into out. Returns
   the frames made. max must be at least 16384 to keep every sample */
#define ENG_AUDIO_MAX_FRAMES 16384
int eng_audio_render(double now_us, int16_t *out, int max);
/* the sound's time: how far it is made (after a state load, where the state left it) */
double eng_audio_time(void);

/* ---- the sequencer (sequencer.c) ----
   The game reports each sound it starts and each timer tick (game/shared/sound.h), and the
   Enhanced path plays the same divisor lists on voices. */
/* sound n started: its divisors (0-terminated), its kind (ENG_KIND_*), and whether it is a
   jingle (the others stop for it) */
void eng_seq_start(double us, int n, const uint16_t *notes, int len, int kind, int jingle);
void eng_seq_tick(double us);           /* a timer tick: each voice its next divisor */
void eng_seq_stop(double us);           /* the speaker off for good (the game left) */
/* the sound n started last comes from pan -1 (left) .. 1 (right) */
void eng_seq_at(double us, int n, float pan);
/* the self-check (docs/ENGINE.md, "Sound"): one square voice must give the same events as the
   speaker. path is the report file (NULL: stderr only); close returns the mismatches */
int eng_seq_check_open(const char *path);
void eng_seq_check_speaker(double us, int on, uint16_t div);
long eng_seq_check_close(long *compared);

/* ---- custom music (music.c) ---- */
/* the music folder; a track's name is relative to it (or absolute) */
void eng_music_folder(const char *dir);
/* a [music] line (README): key is a context key or key.loop; value a file, "file@12.5",
   "file@12.5-95", "none" or "keep". 1 if the key was taken */
int eng_music_map(const char *key, const char *value);
void eng_music_clear_map(void);
/* the screen's keys now, most particular first, NULL-terminated; the first mapped one decides.
   Called every display frame; a change takes effect after a few frames */
void eng_music_context(const char *const *keys);
/* 1 while a track plays (not fading out) */
int eng_music_playing(void);
/* the track playing, for the log: its file name or "" */
const char *eng_music_now(void);

/* ---- save states ---- */
/* the sound's state (GameVar lists, NULL-terminated); not the custom music, which plays on */
extern const struct GameVar *const eng_audio_vars[];

/* ---- WAV output (wav_out.c) ---- */
typedef struct { FILE *f; long bytes; } EngWav;
int eng_wav_open(EngWav *w, const char *path);
void eng_wav_write(EngWav *w, const int16_t *frames, int n);
void eng_wav_close(EngWav *w);
#endif
