/* audio_int.h - what the parts of engine/audio share inside it */
#ifndef ENG_AUDIO_INT_H
#define ENG_AUDIO_INT_H
#include "audio.h"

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

/* effects.c: the options, one sample of the wave (f its note) to left and right, before the
   limiter */
void fx_setup(void);
void fx_reverb_check(void);             /* clears the reverb when its setting changed */
void fx_run(float x, float f, float *l, float *r);
float fx_limit(float y);                /* never clips */
extern int fx_ready;

/* music.c: n frames of music (stereo floats, interleaved, at full level) added to out, already
   at the music volume and fades; 0 if nothing plays (out untouched) */
int mus_render(float *out, int n);
void mus_reset(void);
#endif
