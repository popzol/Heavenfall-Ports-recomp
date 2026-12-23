/* A complex Fourier transform of a power of two, in doubles: Stockham's radix 4 (no bit reversal), radix 2 for the
   last step of an odd power. */

#include <math.h>
#include <stdlib.h>

#include "song_internal.h"

int song_fft_open(song_fft *fft, int64_t size) {
    fft->size = size;
    fft->turns = malloc((size_t)size * sizeof *fft->turns);
    if (!fft->turns) return 0;
    for (int64_t i = 0; i < size; i++) {
        double angle = 2 * 3.14159265358979323846 * (double)i / (double)size;
        fft->turns[i].re = cos(angle);
        fft->turns[i].im = -sin(angle);
    }
    return 1;
}

void song_fft_close(song_fft *fft) {
    free(fft->turns);
    fft->turns = 0;
}

static inline song_complex times(song_complex a, song_complex b) {
    song_complex c = {a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re};
    return c;
}

void song_fft_run(const song_fft *fft, song_complex *x, song_complex *work) {
    song_complex *from = x, *to = work;
    int64_t n = fft->size, stride = 1;
    for (; n >= 4; n /= 4, stride *= 4) {
        int64_t quarter = n / 4;
        for (int64_t p = 0; p < quarter; p++) {
            song_complex w1 = fft->turns[p * stride], w2 = fft->turns[2 * p * stride], w3 = fft->turns[3 * p * stride];
            const song_complex *a = from + stride * p, *b = a + stride * quarter, *c = b + stride * quarter,
                               *d = c + stride * quarter;
            song_complex *out = to + stride * 4 * p;
            for (int64_t q = 0; q < stride; q++) {
                song_complex ac = {a[q].re + c[q].re, a[q].im + c[q].im}, a_c = {a[q].re - c[q].re, a[q].im - c[q].im};
                song_complex bd = {b[q].re + d[q].re, b[q].im + d[q].im};
                song_complex jb_d = {d[q].im - b[q].im, b[q].re - d[q].re};     /* i (b - d) */
                song_complex y1 = {a_c.re - jb_d.re, a_c.im - jb_d.im}, y2 = {ac.re - bd.re, ac.im - bd.im};
                song_complex y3 = {a_c.re + jb_d.re, a_c.im + jb_d.im};
                out[q].re = ac.re + bd.re;
                out[q].im = ac.im + bd.im;
                out[q + stride] = times(w1, y1);
                out[q + 2 * stride] = times(w2, y2);
                out[q + 3 * stride] = times(w3, y3);
            }
        }
        song_complex *swap = from; from = to; to = swap;
    }
    if (n == 2) {
        for (int64_t q = 0; q < stride; q++) {
            song_complex a = from[q], b = from[q + stride];
            to[q].re = a.re + b.re; to[q].im = a.im + b.im;
            to[q + stride].re = a.re - b.re; to[q + stride].im = a.im - b.im;
        }
        song_complex *swap = from; from = to; to = swap;
    }
    if (from != x) for (int64_t i = 0; i < fft->size; i++) x[i] = from[i];
}
