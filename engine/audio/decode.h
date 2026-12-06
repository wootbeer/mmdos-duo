/* decode.h - music files as stereo floats (decode.c) */
#ifndef ENG_DECODE_H
#define ENG_DECODE_H

typedef struct MusDecoder MusDecoder;
MusDecoder *mdec_open(const char *path);        /* NULL if it is not a file it can read */
int mdec_rate(const MusDecoder *d);
long long mdec_frames(const MusDecoder *d);     /* 0: not known */
int mdec_read(MusDecoder *d, float *out, int n);    /* up to n (at most 4096) frames; 0 at the end */
int mdec_seek(MusDecoder *d, long long frame);  /* 1 if done */
void mdec_close(MusDecoder *d);
#endif
