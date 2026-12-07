/* audio_int.h - what the parts of engine/audio share inside it */
#ifndef ENG_AUDIO_INT_H
#define ENG_AUDIO_INT_H
#include "audio.h"
#include "../../game/resume.h"

#define AUD_RATE ENG_AUDIO_RATE
#define AUD_PI 3.14159265358979323846
#define BLEP_HALF 16                    /* taps each side of a band-limited step */
#define BLEP_TAPS (BLEP_HALF * 2)
#define AUD_RING 16384                  /* samples, a power of two */

extern EngAudioSettings aud_cfg;        /* the settings in use */

/* speaker.c: the square from the speaker's changes */
void spk_reset(double now_us);
/* make the square up to machine time now_us; *first..*upto are then the samples final (no later
   step reaches them): take them with spk_take */
void spk_advance(double now_us, long long *first, long long *upto);
/* sample n's wave (the steps summed) and its note (0: silent) */
void spk_take(long long n, float *wave, float *note);
/* the machine time of sample n */
double spk_time_us(long long n);

/* voices.c: the Enhanced path's voices, driven by the sequencer's events in machine time */
enum { VEV_START, VEV_NOTE, VEV_PAN, VEV_OFF };
void seq_reset(void);                   /* sequencer.c: no sound plays (also the voices) */
void voice_event(double us, int type, int v, int a, int b);
void voices_reset(void);
/* sample n of the voices, stereo; *active: one sounds (for the music's ducking) */
void voices_take(long long n, float *l, float *r, int *active);
/* the events up to sample n applied, nothing made (the Original path is on) */
void voices_skip(long long n);

/* effects.c: the options, one sample of the wave (f its note) to left and right, before the
   limiter */
void fx_setup(void);
void fx_reverb_check(void);             /* clears the reverb when its setting changed */
void fx_run(float x, float f, float *l, float *r);
float fx_limit(float y);                /* never clips */
/* the same for a stereo input (the Enhanced path's voices): no Soft tone (its instruments
   take its place) */
void fx_run_stereo(float xl, float xr, float *l, float *r);
extern int fx_ready;

/* music.c: n frames of music (stereo floats, interleaved, at full level) added to out, already
   at the music volume and fades; 0 if nothing plays (out untouched) */
int mus_render(float *out, int n);
void mus_reset(void);

/* each part's state, for save states (eng_audio_vars) */
extern const GameVar aud_spk_vars[], aud_fx_vars[], aud_seq_vars[], aud_voice_vars[];
#endif
