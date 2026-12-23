/* What the song's sources share (hf_song.h). */

#ifndef SONG_INTERNAL_H
#define SONG_INTERNAL_H

#include "hf_song.h"

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

/* The nearest whole number, half to even, of |x| < 2^51: numpy's rint. */
static inline double song_rint(double x) {
    double y = hf_fabs(x) + 4503599627370496.0;     /* 2^52: what is under the units is rounded off */
    y -= 4503599627370496.0;
    return x < 0 ? -y : y;
}

static inline double song_max(double a, double b) { return a > b ? a : b; }

/* What part of the source is played and where it lands: core/music/custom/resample.py Plan. */
typedef struct {
    int64_t first, start, end;      /* source */
    int wraps;
    int64_t pad, out_start, out_end;    /* song */
} song_plan;

void song_make_plan(int64_t rate, int64_t start, int64_t end, int whole, song_plan *plan);

/* The song's samples as they come, from `pad` on. */
typedef struct {
    const int16_t *pcm;
    int64_t channels;
    song_plan plan;
    int64_t body, out_body, taps;
    float *table;                   /* (PHASES + 1) rows of 2 taps; 0 when the rates are the same */
    float *near;                    /* the source around the samples being played */
} song_player;

#define SONG_PIECE 4096             /* the most samples song_play gives at once */

int song_open(song_player *player, const int16_t *pcm, int64_t channels, const song_plan *plan);
void song_close(song_player *player);
/* `count` samples from `at` (counted from plan.pad) into out[channel][...]. */
void song_play(const song_player *player, int64_t at, int64_t count, double *const out[2]);

/* A transform of 2^bits complex numbers, forwards; `work` is as large as `x`. The result is in `x`. */
typedef struct { double re, im; } song_complex;
typedef struct {
    int64_t size;
    song_complex *turns;
} song_fft;

int song_fft_open(song_fft *fft, int64_t size);
void song_fft_close(song_fft *fft);
void song_fft_run(const song_fft *fft, song_complex *x, song_complex *work);

/* hf_song_loop without the arguments' checks; HF_DONE or HF_SONG_NO_MEMORY or HF_SONG_REFUSED. */
int song_find_loop(const int16_t *pcm, int64_t frames, int64_t rate, int64_t channels, double min_loop_seconds,
                   const hf_song_tuning *tuning, int64_t *found);

/* hf_dsp_coefs and hf_dsp_frames for the song: `channel` 0 or 1 writes the frames where a stereo .mca's data has them
   (blocks of 0x100 bytes per channel), -1 one after the other. */
int song_coefs(const int16_t *pcm, int64_t samples, int16_t *coefs);
void song_frames(const int16_t *pcm, int64_t samples, const int16_t *coefs, const int64_t *watch, int64_t watched,
                 int channel, uint8_t *frames, int64_t *states);

int song_tuning_fits(const hf_song_tuning *tuning, int64_t rate);

#endif
