/* sound.c - the sound device: the engine makes the sound (engine/audio: the PC speaker as a
 * band-limited square, the sound options, custom music, the mixer); this pulls its samples at
 * each frame of the game, queues them to SDL's audio device, and writes them to a WAV file with
 * --wav. The settings go to the engine before each pull.
 * The output is 44100 Hz stereo, 16 bits. */
#include "platform.h"
#include <string.h>

static SDL_AudioDeviceID aud_dev;
static EngWav aud_wav;

/* the settings, as the engine takes them */
static void aud_configure(void)
{
    const ClientSettings *c = &cfg_now;
    EngAudioSettings s;
    s.volume = c->volume;
    s.speaker = c->speaker;
    s.soft = c->soft;
    s.stereo = c->stereo;
    s.reverb = c->reverb;
    s.bass = c->bass;
    s.bandlimit = c->bandlimit;
    memcpy(s.kind_volume, c->kind_volume, sizeof s.kind_volume);
    s.music = c->music;
    s.music_volume = c->music_volume;
    s.music_duck = c->music_duck;
    s.music_mute_jingles = c->music_mute_jingles;
    s.music_fade_ms = c->music_fade_ms;
    s.enhanced = c->enhanced;
    s.channels = c->channels;
    s.instruments = c->instruments;
    memcpy(s.inst, c->inst, sizeof s.inst);
    s.chorus = c->chorus;
    s.positional = c->positional;
    eng_audio_configure(&s);
}

int aud_wav_open(const char *path) { return eng_wav_open(&aud_wav, path); }
void aud_wav_close(void) { eng_wav_close(&aud_wav); }

void aud_open(void)
{
    aud_configure();
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = ENG_AUDIO_RATE; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024;
    aud_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (aud_dev) SDL_PauseAudioDevice(aud_dev, 0);
    if (aud_dev) SDL_Log("sound: %d Hz, %d channels", have.freq, have.channels);
    else SDL_Log("no sound device: %s", SDL_GetError());
}

void aud_close(void)
{
    aud_wav_close();
    if (aud_dev) SDL_CloseAudioDevice(aud_dev);
    aud_dev = 0;
}

void aud_flush(void)
{
    static int16_t buf[ENG_AUDIO_MAX_FRAMES * 2];
    aud_configure();
    int n = eng_audio_render(eng_clock_us(), buf, ENG_AUDIO_MAX_FRAMES);
    eng_wav_write(&aud_wav, buf, n);
    if (!aud_dev || !n) return;
    if (SDL_GetQueuedAudioSize(aud_dev) > ENG_AUDIO_RATE / 5 * 4) SDL_ClearQueuedAudio(aud_dev);    /* keep the lag short */
    SDL_QueueAudio(aud_dev, buf, (Uint32)n * 4);
}
