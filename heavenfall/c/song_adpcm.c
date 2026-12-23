/* The DSP ADPCM encoder: the exact twin of core/music/audio/madp.py compute_coefs and encode_channel. */

#include <stdlib.h>

#include "song_internal.h"

#define INTERLEAVE 0x100

/* ----- the coefficients --------------------------------------------------------------------------------------------*/

enum { R01, R02, R11, R12, R22, KEYS };

typedef struct { double value; int32_t index; } ranked;

static int by_value_then_place(const void *a, const void *b) {
    const ranked *x = a, *y = b;
    if (x->value != y->value) return x->value < y->value ? -1 : 1;
    return x->index < y->index ? -1 : 1;
}

/* Every key's sum over the frames of `group`, as numpy sums consecutive doubles: halves down to 128, eight running
   sums in each. Its order decides the last bits. */
static void pairwise(const double (*stats)[KEYS], const int32_t *group, int64_t n, double *out) {
    if (n < 8) {
        for (int key = 0; key < KEYS; key++) out[key] = 0.0;
        for (int64_t i = 0; i < n; i++) for (int key = 0; key < KEYS; key++) out[key] += stats[group[i]][key];
        return;
    }
    if (n <= 128) {
        double r[8][KEYS];
        int64_t i = 8;
        for (int k = 0; k < 8; k++) for (int key = 0; key < KEYS; key++) r[k][key] = stats[group[k]][key];
        for (; i < n - n % 8; i += 8)
            for (int k = 0; k < 8; k++) for (int key = 0; key < KEYS; key++) r[k][key] += stats[group[i + k]][key];
        for (int key = 0; key < KEYS; key++)
            out[key] = ((r[0][key] + r[1][key]) + (r[2][key] + r[3][key]))
                       + ((r[4][key] + r[5][key]) + (r[6][key] + r[7][key]));
        for (; i < n; i++) for (int key = 0; key < KEYS; key++) out[key] += stats[group[i]][key];
        return;
    }
    int64_t half = n / 2;
    half -= half % 8;
    double rest[KEYS];
    pairwise(stats, group, half, out);
    pairwise(stats, group + half, n - half, rest);
    for (int key = 0; key < KEYS; key++) out[key] += rest[key];
}

/* madp._solve; false when the pair is not finite */
static int solve(const double *r, double ridge, double *a1, double *a2) {
    double r11 = r[R11] + ridge, r22 = r[R22] + ridge, det = r11 * r22 - r[R12] * r[R12];
    if (hf_fabs(det) < 1e-9) {              /* divided by infinity there */
        *a1 = *a2 = 0.0;
        return 1;
    }
    double x = (r[R01] * r22 - r[R02] * r[R12]) / det, y = (r[R02] * r11 - r[R01] * r[R12]) / det;
    if (!hf_finite(x) || !hf_finite(y)) return 0;
    *a1 = x;
    *a2 = y;
    return 1;
}

typedef struct { double p1[8], p2[8], a11[8], a12[8], a22[8]; } expanded;

static void expand(double pairs[8][2], expanded *e) {
    for (int k = 0; k < 8; k++) {
        double a1 = pairs[k][0], a2 = pairs[k][1];
        e->p1[k] = 2 * a1;
        e->p2[k] = 2 * a2;
        e->a11[k] = a1 * a1;
        e->a12[k] = 2 * a1 * a2;
        e->a22[k] = a2 * a2;
    }
}

/* The best pair of a frame, and its error: the first of the smallest, as argmin. */
static inline int nearest_pair(const expanded *e, const double *r, double *error) {
    double all[8];
    for (int k = 0; k < 8; k++)
        all[k] = 1.0 - e->p1[k] * r[R01] - e->p2[k] * r[R02] + e->a11[k] * r[R11] + e->a12[k] * r[R12]
                 + e->a22[k] * r[R22];
    int best = 0;
    for (int k = 1; k < 8; k++) if (all[k] < all[best]) best = k;
    *error = all[best];
    return best;
}

static double clip(double x, double low, double high) { return x < low ? low : x > high ? high : x; }

int song_coefs(const int16_t *pcm, int64_t samples, int16_t *coefs) {
    int64_t frames = (samples + HF_SONG_FRAME - 1) / HF_SONG_FRAME, kept = 0;
    for (int i = 0; i < 16; i++) coefs[i] = 0;
    double (*stats)[KEYS] = malloc((size_t)(frames ? frames : 1) * sizeof *stats);
    if (!stats) return HF_SONG_NO_MEMORY;
    for (int64_t f = 0; f < frames; f++) {
        int64_t sums[KEYS] = {0}, energy = 0;
        for (int64_t n = f * HF_SONG_FRAME; n < (f + 1) * HF_SONG_FRAME; n++) {
            int64_t x0 = n < samples ? pcm[n] : 0, x1 = n >= 1 && n - 1 < samples ? pcm[n - 1] : 0,
                    x2 = n >= 2 && n - 2 < samples ? pcm[n - 2] : 0;
            energy += x0 * x0;
            sums[R01] += x0 * x1;
            sums[R02] += x0 * x2;
            sums[R11] += x1 * x1;
            sums[R12] += x1 * x2;
            sums[R22] += x2 * x2;
        }
        if (energy <= HF_SONG_SILENT_FRAME) continue;
        for (int i = 0; i < KEYS; i++) stats[kept][i] = (double)sums[i] / (double)energy;
        kept++;
    }
    if (!kept) {
        free(stats);
        return HF_DONE;
    }

    /* the starting pairs: each frame's own best, taken at eight even places of their order */
    double pairs[8][2];
    ranked *order = malloc((size_t)kept * sizeof *order);
    if (!order) {
        free(stats);
        return HF_SONG_NO_MEMORY;
    }
    int refused = 0;
    for (int64_t i = 0; i < kept; i++) {
        double a2;
        refused |= !solve(stats[i], 1e-6, &order[i].value, &a2);
        order[i].index = (int32_t)i;
    }
    if (!refused) {
        qsort(order, (size_t)kept, sizeof *order, by_value_then_place);
        double step = (double)(kept - 1) / 7.0;
        for (int k = 0; k < 8; k++) {
            int64_t place = k == 7 ? kept - 1 : (int64_t)((double)k * step);
            solve(stats[order[place].index], 1e-6, &pairs[k][0], &pairs[k][1]);
        }
    }
    free(order);

    uint8_t *assigned = malloc((size_t)kept);
    int32_t *grouped = malloc((size_t)kept * sizeof *grouped);     /* the frames of each pair, in their order */
    if (refused || !assigned || !grouped) {
        int status = refused ? HF_REFUSED : HF_SONG_NO_MEMORY;
        free(assigned);
        free(grouped);
        free(stats);
        return status;
    }
    for (int round = 0; round < HF_SONG_ITERATIONS; round++) {
        int64_t counts[8] = {0}, places[8], ends[8];
        double before[8][2], error;
        expanded e;
        for (int k = 0; k < 8; k++)
            for (int i = 0; i < 2; i++) before[k][i] = pairs[k][i] = clip(pairs[k][i], -32768 / 2048.0, 32767 / 2048.0);
        expand(pairs, &e);
        for (int64_t i = 0; i < kept; i++) {
            int k = nearest_pair(&e, stats[i], &error);
            assigned[i] = (uint8_t)k;
            counts[k]++;
        }
        for (int k = 0; k < 8; k++) ends[k] = places[k] = k ? places[k - 1] + counts[k - 1] : 0;
        for (int64_t i = 0; i < kept; i++) grouped[ends[assigned[i]]++] = (int32_t)i;
        for (int k = 0; k < 8; k++) {
            if (!counts[k]) {               /* an empty group starts again on the worst-predicted frame */
                int64_t worst = 0;
                double most = 0;
                expand(pairs, &e);
                for (int64_t i = 0; i < kept; i++) {
                    nearest_pair(&e, stats[i], &error);
                    if (i == 0 || error > most) { most = error; worst = i; }
                }
                solve(stats[worst], 1e-6, &pairs[k][0], &pairs[k][1]);
                continue;
            }
            double sums[KEYS];
            pairwise((const double (*)[KEYS])stats, grouped + places[k], counts[k], sums);
            solve(sums, 0.0, &pairs[k][0], &pairs[k][1]);
        }
        int same = 1;                       /* nothing moved: every round left would end the same */
        for (int k = 0; k < 8; k++) same &= before[k][0] == pairs[k][0] && before[k][1] == pairs[k][1];
        if (same) break;
    }
    for (int k = 0; k < 8; k++)
        for (int i = 0; i < 2; i++) coefs[2 * k + i] = (int16_t)clip(song_rint(pairs[k][i] * 2048), -32768, 32767);
    free(assigned);
    free(grouped);
    free(stats);
    return HF_DONE;
}

/* ----- the frames --------------------------------------------------------------------------------------------------*/

typedef struct {
    int64_t error, hist1, hist2;
    int nibbles[HF_SONG_FRAME], clipped;
} trial;

/* madp._quantize; it stops once its error reaches `limit` (such a try is not taken) */
static void quantize(const int64_t *frame, int64_t c1, int64_t c2, int64_t hist1, int64_t hist2, int scale,
                     int64_t limit, trial *out) {
    int shift = scale + 11;
    int64_t half = (int64_t)1 << (shift - 1), mask = ((int64_t)1 << shift) - 1, error = 0;
    int clipped = 0;
    for (int n = 0; n < HF_SONG_FRAME; n++) {
        int64_t prediction = c1 * hist1 + c2 * hist2, left = frame[n] * 2048 - prediction;
        int64_t q = left >> shift, rest = left & mask;      /* the quotient, to the nearest, half to even */
        q += rest > half || (rest == half && (q & 1));
        if (q > 7) { q = 7; clipped = 1; }
        else if (q < -8) { q = -8; clipped = 1; }
        int64_t sample = (prediction + q * ((int64_t)1 << shift) + 1024) >> 11;
        sample = sample < -32768 ? -32768 : sample > 32767 ? 32767 : sample;
        error += (frame[n] - sample) * (frame[n] - sample);
        if (error >= limit) break;
        hist2 = hist1;
        hist1 = sample;
        out->nibbles[n] = (int)q;
    }
    out->error = error;
    out->clipped = clipped;
    out->hist1 = hist1;
    out->hist2 = hist2;
}

void song_frames(const int16_t *pcm, int64_t samples, const int16_t *coefs, const int64_t *watch, int64_t watched,
                 int channel, uint8_t *frames, int64_t *states) {
    int64_t count = (samples + HF_SONG_FRAME - 1) / HF_SONG_FRAME, hist1 = 0, hist2 = 0, next = 0;
    for (int64_t f = 0; f < count; f++) {
        int64_t x[HF_SONG_FRAME + 2], *frame = x + 2;
        for (int n = -2; n < HF_SONG_FRAME; n++) {
            int64_t at = f * HF_SONG_FRAME + n;
            frame[n] = at >= 0 && at < samples ? pcm[at] : 0;
        }
        /* the predictors with the lowest peaks when they predict from the source, and the scale each peak asks for */
        int64_t peaks[8];
        int order[8], scales[8];
        for (int k = 0; k < 8; k++) {
            int64_t peak = 0;
            for (int n = 0; n < HF_SONG_FRAME; n++) {
                int64_t left = frame[n] * 2048 - coefs[2 * k] * frame[n - 1] - coefs[2 * k + 1] * frame[n - 2];
                if (left < 0) left = -left;
                if (left > peak) peak = left;
            }
            peaks[k] = peak;
            int scale = 0;
            while (scale < HF_SONG_MAX_SCALE && peak > (int64_t)15360 << scale) scale++;    /* 7.5 * 2048 */
            scales[k] = scale;
            int place = k;
            for (; place > 0 && peaks[order[place - 1]] > peak; place--) order[place] = order[place - 1];
            order[place] = k;
        }
        trial tries[2], *best = 0, *spare = &tries[0];
        int best_pair = 0, best_scale = 0;
        for (int i = 0; i < HF_SONG_CANDIDATES; i++) {
            int k = order[i], scale = scales[k];
            trial again;
            quantize(frame, coefs[2 * k], coefs[2 * k + 1], hist1, hist2, scale, INT64_MAX, spare);
            if (spare->clipped && scale < HF_SONG_MAX_SCALE) {
                quantize(frame, coefs[2 * k], coefs[2 * k + 1], hist1, hist2, scale + 1, spare->error, &again);
                if (again.error < spare->error) {
                    *spare = again;
                    scale++;
                }
            }
            if (!best || spare->error < best->error) {
                trial *old = best;
                best = spare;
                spare = old ? old : &tries[1];
                best_pair = k;
                best_scale = scale;
            }
        }
        if (next < watched && watch[next] == f * HF_SONG_FRAME) {
            states[3 * next] = best_pair << 4 | best_scale;
            states[3 * next + 1] = hist1;
            states[3 * next + 2] = hist2;
            next++;
        }
        hist1 = best->hist1;
        hist2 = best->hist2;
        uint8_t *out = frames + f * 8;
        if (channel >= 0) out = frames + (f / 32 * 2 + channel) * INTERLEAVE + f % 32 * 8;
        out[0] = (uint8_t)(best_pair << 4 | best_scale);
        for (int n = 0; n < HF_SONG_FRAME; n += 2)
            out[1 + n / 2] = (uint8_t)((best->nibbles[n] & 0xF) << 4 | (best->nibbles[n + 1] & 0xF));
    }
}

HF_EXPORT int hf_dsp_coefs(const int16_t *pcm, int64_t samples, int16_t *coefs) {
    if (samples < 1 || samples > INT32_MAX) return HF_REFUSED;
    return song_coefs(pcm, samples, coefs);
}

HF_EXPORT int hf_dsp_frames(const int16_t *pcm, int64_t samples, const int16_t *coefs, const int64_t *watch,
                            int64_t watched, uint8_t *frames, int64_t *states) {
    if (samples < 1 || samples > INT32_MAX) return HF_REFUSED;
    for (int64_t i = 0; i < watched; i++)
        if (watch[i] < 0 || watch[i] >= samples || watch[i] % HF_SONG_FRAME || (i && watch[i] <= watch[i - 1]))
            return HF_REFUSED;
    song_frames(pcm, samples, coefs, watch, watched, -1, frames, states);
    return HF_DONE;
}
