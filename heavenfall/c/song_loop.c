/* The loop search: the twin of core/music/custom/make.py _auto_loop over core/music/audio/loops.py suggest, without the
   places that only sound alike (they are never the program's choice). The waveform's comparisons are whole numbers and
   the same as Python's to the bit. The sound's description and the correlation go through a Fourier transform and a
   logarithm, whose last bits differ from numpy's (about 1e-15 of the value): every similarity is rounded to 1e-9 before
   it is compared, there and here, so both take the same places. */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "song_internal.h"

#define PI 3.14159265358979323846
#define PITCHES 12
#define MOST_BANDS 256

typedef struct {
    const int16_t *pcm;
    int64_t frames, rate, channels;
} audio;

/* Twice the mono mix: a whole number. */
static inline int64_t mono2(const audio *a, int64_t at) {
    return a->channels == 2 ? (int64_t)a->pcm[2 * at] + a->pcm[2 * at + 1] : 2 * (int64_t)a->pcm[at];
}

static double steady(double x) { return song_rint(x * 1e9) / 1e9; }

static int64_t nearest(double x) {
    int64_t out = 0;
    return hf_round(x, &out) ? out : 0;
}

static int64_t at_least(int64_t x, int64_t low) { return x < low ? low : x; }

int song_tuning_fits(const hf_song_tuning *t, int64_t rate) {
    const double *values = (const double *)t;
    for (size_t i = 0; i < sizeof *t / sizeof *values; i++)
        if (!hf_finite(values[i]) || values[i] < 0 || values[i] > 1e6) return 0;
    double seconds = song_max(song_max(t->window_s, t->radius_s), song_max(t->segment_s, t->hop_s));
    return seconds * (double)rate < 16777216.0 && t->max_frames >= 1 && t->hop_s > 0 && t->mel_bands >= 1
           && t->mel_bands <= MOST_BANDS && t->low_hz > 0 && t->block_s > 0;
}

/* ----- the sound's description -------------------------------------------------------------------------------------*/

typedef struct {
    double *rows;           /* count x width, each of length 1 */
    int64_t count, width, step;
} description;

/* loops._banks: per band the weights of its bins, and per bin its pitch class (-1: none) */
static int banks(const hf_song_tuning *t, int64_t rate, int64_t bins, int64_t n_fft, double *weights, int8_t *pitch) {
    int64_t bands = (int64_t)t->mel_bands;
    double edges[MOST_BANDS + 2], limit = (double)rate * 0.45, unit = 1.0 / ((double)n_fft * (1 / (double)rate));
    double low = 2595 * log10(1 + t->low_hz / 700);
    double high = 2595 * log10(1 + (t->high_hz < limit ? t->high_hz : limit) / 700);
    for (int64_t i = 0; i < bands + 2; i++) {
        double mel = i == bands + 1 ? high : (double)i * ((high - low) / (double)(bands + 1)) + low;
        edges[i] = 700 * (pow(10, mel / 2595) - 1);
    }
    for (int64_t b = 0; b < bands; b++)
        for (int64_t k = 0; k < bins; k++) {
            double f = (double)k * unit, up = (f - edges[b]) / (edges[b + 1] - edges[b]),
                   down = (edges[b + 2] - f) / (edges[b + 2] - edges[b + 1]), w = up < down ? up : down;
            weights[b * bins + k] = w > 0 ? w : 0;
        }
    double top = t->chroma_high_hz < limit ? t->chroma_high_hz : limit;
    for (int64_t k = 0; k < bins; k++) {
        double f = (double)k * unit;
        pitch[k] = -1;
        if (f >= t->low_hz && f <= top) {
            int64_t class = nearest(12 * log2(f / 440)) % PITCHES;
            pitch[k] = (int8_t)(class < 0 ? class + PITCHES : class);
        }
    }
    return high > low;
}

/* Centred per column, scaled as a whole. */
static void standard(double *rows, int64_t count, int64_t width, int64_t from, int64_t to, double weight) {
    for (int64_t c = from; c < to; c++) {
        double mean = 0;
        for (int64_t i = 0; i < count; i++) mean += rows[i * width + c];
        mean /= (double)count;
        for (int64_t i = 0; i < count; i++) rows[i * width + c] -= mean;
    }
    double mean = 0, spread = 0, n = (double)(count * (to - from));
    for (int64_t i = 0; i < count; i++) for (int64_t c = from; c < to; c++) mean += rows[i * width + c];
    mean /= n;
    for (int64_t i = 0; i < count; i++)
        for (int64_t c = from; c < to; c++) {
            double away = rows[i * width + c] - mean;
            spread += away * away;
        }
    double scale = hf_sqrt(spread / n) + 1e-9;
    for (int64_t i = 0; i < count; i++)
        for (int64_t c = from; c < to; c++) rows[i * width + c] = rows[i * width + c] / scale * weight;
}

/* loops._description */
static int describe(const audio *a, const hf_song_tuning *t, description *out) {
    int64_t exponent = at_least(nearest(log2(t->window_s * (double)a->rate)), 8), n_fft = (int64_t)1 << exponent;
    int64_t hop = at_least(nearest(t->hop_s * (double)a->rate), 1), bins = n_fft / 2 + 1;
    int64_t length = a->frames < n_fft ? n_fft : a->frames, frames = (length - n_fft) / hop + 1;
    int64_t bands = (int64_t)t->mel_bands, width = bands + PITCHES;
    int64_t k = at_least(nearest(t->coarse_s * (double)a->rate / (double)hop), 1);
    k = at_least(k, (int64_t)ceil((double)frames / t->max_frames));
    if (k > frames) k = frames;
    int64_t count = at_least(frames / k, 1);

    int status = HF_SONG_NO_MEMORY;
    song_fft fft = {0, 0};
    double *weights = malloc((size_t)(bands * bins) * sizeof *weights), *window = malloc((size_t)n_fft * sizeof *window);
    int8_t *pitch = malloc((size_t)bins);
    song_complex *x = malloc((size_t)n_fft * 2 * sizeof *x);
    double *rows = calloc((size_t)(count * width), sizeof *rows);
    if (!weights || !window || !pitch || !x || !rows || !song_fft_open(&fft, n_fft)) goto done;
    status = HF_REFUSED;
    if (!banks(t, a->rate, bins, n_fft, weights, pitch)) goto done;
    int64_t firsts[MOST_BANDS], lasts[MOST_BANDS];      /* the bins a band has */
    for (int64_t b = 0; b < bands; b++) {
        firsts[b] = 0;
        lasts[b] = 0;
        for (int64_t i = 0; i < bins; i++)
            if (weights[b * bins + i] > 0) {
                if (!lasts[b]) firsts[b] = i;
                lasts[b] = i + 1;
            }
    }
    for (int64_t i = 0; i < n_fft; i++)
        window[i] = 0.5 + 0.5 * cos(PI * (double)(2 * i + 1 - n_fft) / (double)(n_fft - 1));

    for (int64_t f = 0; f < count * k; f += 2) {    /* two real spectra at a time, as one complex one */
        int pair = f + 1 < count * k;
        for (int64_t i = 0; i < n_fft; i++) {
            int64_t at = f * hop + i;
            x[i].re = at < a->frames ? 0.5 * (double)mono2(a, at) * window[i] : 0;
            x[i].im = pair && at + hop < a->frames ? 0.5 * (double)mono2(a, at + hop) * window[i] : 0;
        }
        song_fft_run(&fft, x, x + n_fft);
        for (int side = 0; side <= pair; side++) {
            double *row = rows + (f + side) / k * width, *power = &x[n_fft].re;      /* the transform's work, free now */
            for (int64_t i = 0; i < bins; i++) {
                song_complex p = x[i], q = x[(n_fft - i) & (n_fft - 1)];
                double re = side ? p.im + q.im : p.re + q.re, im = side ? q.re - p.re : p.im - q.im;
                power[i] = 0.25 * (re * re + im * im);
            }
            for (int64_t b = 0; b < bands; b++) {
                double total = 0;
                for (int64_t i = firsts[b]; i < lasts[b]; i++) total += power[i] * weights[b * bins + i];
                row[b] += total;
            }
            for (int64_t i = 0; i < bins; i++) if (pitch[i] >= 0) row[bands + pitch[i]] += power[i];
        }
    }
    double level = 0;
    for (int64_t i = 0; i < count * width; i++) rows[i] /= (double)k;
    for (int64_t i = 0; i < count; i++) for (int64_t b = 0; b < bands; b++) level += rows[i * width + b];
    level = 1e-6 * (level / (double)(count * bands));
    for (int64_t i = 0; i < count; i++) {
        double *row = rows + i * width, total = 0;
        for (int64_t b = 0; b < bands; b++) row[b] = log10(row[b] + level + 1e-12);
        for (int64_t c = bands; c < width; c++) total += row[c];
        for (int64_t c = bands; c < width; c++) row[c] /= total + 1e-12;
    }
    standard(rows, count, width, 0, bands, 1.0);
    standard(rows, count, width, bands, width, t->chroma_weight);
    for (int64_t i = 0; i < count; i++) {
        double *row = rows + i * width, total = 0;
        for (int64_t c = 0; c < width; c++) total += row[c] * row[c];
        total = hf_sqrt(total) + 1e-12;
        for (int64_t c = 0; c < width; c++) row[c] /= total;
    }
    out->rows = rows;
    out->count = count;
    out->width = width;
    out->step = k * hop;
    rows = 0;
    status = HF_DONE;
done:
    song_fft_close(&fft);
    free(weights);
    free(window);
    free(pitch);
    free(x);
    free(rows);
    return status;
}

/* ----- the lags that may be the loop's length ----------------------------------------------------------------------*/

typedef struct { double key; int64_t lag, first, covered; } proposal;    /* covered 0: the best match of its lag */

/* Best first: the greater key, then the greater lag (Python's sort of tuples, reversed; one of each lag). */
static int best_first(const void *a, const void *b) {
    const proposal *x = a, *y = b;
    if (x->key != y->key) return x->key > y->key ? -1 : 1;
    return (y->lag > x->lag) - (y->lag < x->lag);
}

/* loops._distinct, in place; `taken` grows */
static int64_t distinct(proposal *items, int64_t count, int64_t near, int64_t most, int64_t *taken, int64_t *takens) {
    int64_t kept = 0;
    qsort(items, (size_t)count, sizeof *items, best_first);
    for (int64_t i = 0; i < count && kept < most; i++) {
        int clear = 1;
        for (int64_t j = 0; j < *takens && clear; j++) clear = llabs(items[i].lag - taken[j]) > near;
        if (!clear) continue;
        taken[(*takens)++] = items[i].lag;
        items[kept++] = items[i];
    }
    return kept;
}

/* loops._lags over the whole song: the repeats, then the matches, each list in its order without near lags. */
static int propose(const description *x, double step_s, const hf_song_tuning *t, proposal **out, int64_t *count,
                   int64_t *smooth) {
    int64_t n = x->count, w = at_least(nearest(t->smooth_s / step_s), 1), repeats = 0, matches = 0, takens = 0;
    proposal *items = malloc((size_t)(n + 1) * 2 * sizeof *items), *found = items + n + 1;
    int64_t *taken = malloc((size_t)(n + 1) * 2 * sizeof *taken);
    double *d = malloc((size_t)(n + 1) * 2 * sizeof *d), *sums = d + n + 1;
    *out = items;
    *smooth = w;
    if (!items || !taken || !d) {
        free(taken);
        free(d);
        return 0;
    }
    for (int64_t lag = at_least((int64_t)ceil(t->min_loop_s / step_s), 1); lag <= n - w && lag < n; lag++) {
        int64_t steps = n - lag, places = steps - w + 1, best = 0, start = -1, longest = -1, longest_at = 0;
        double most = 0;
        sums[0] = 0;
        for (int64_t i = 0; i < steps; i++) {
            const double *a = x->rows + i * x->width, *b = a + lag * x->width;
            double s0 = 0, s1 = 0;
            int64_t c = 0;
            for (; c + 1 < x->width; c += 2) { s0 += a[c] * b[c]; s1 += a[c + 1] * b[c + 1]; }
            if (c < x->width) s0 += a[c] * b[c];
            d[i] = s0 + s1;
            sums[i + 1] = sums[i] + d[i];
        }
        for (int64_t i = 0; i <= places; i++) {
            double m = i < places ? steady((sums[i + w] - sums[i]) / (double)w) : 0;
            if (i < places && (i == 0 || m > most)) { most = m; best = i; }
            int over = i < places && m >= t->repeat_similarity;
            if (over && start < 0) start = i;
            if (!over && start >= 0) {
                if (i - start > longest) { longest = i - start; longest_at = start; }
                start = -1;
            }
        }
        proposal match = {most, lag, best, 0};
        found[matches++] = match;
        if (longest > 0 && (double)(longest + w - 1) * step_s >= t->min_repeat_s) {
            int64_t covered = longest + w - 1;
            double total = 0;
            for (int64_t i = longest_at; i < longest_at + covered; i++) total += d[i];
            proposal repeat = {(double)covered * steady(total / (double)covered), lag, longest_at, covered};
            items[repeats++] = repeat;
        }
    }
    int64_t near = at_least(nearest(t->same_lag_s / step_s), 1);
    repeats = distinct(items, repeats, near, n + 1, taken, &takens);
    matches = distinct(found, matches, near, (int64_t)t->count * 3, taken, &takens);
    memmove(items + repeats, found, (size_t)matches * sizeof *items);
    *count = repeats + matches;
    free(taken);
    free(d);
    return 1;
}

/* ----- the waveform ------------------------------------------------------------------------------------------------*/

typedef struct {
    song_fft fft;
    song_complex *x, *work;
    double *sums;
    int64_t radius, segment;
} aligner;

static int open_aligner(aligner *s, const audio *a, const hf_song_tuning *t) {
    s->radius = at_least(nearest(t->radius_s * (double)a->rate), 1);
    s->segment = nearest(t->segment_s * (double)a->rate);
    int64_t span = 2 * s->radius + s->segment, size = 2;
    while (size < span) size *= 2;      /* only lags 0 to 2 radius are read: they do not wrap */
    s->x = malloc((size_t)size * 2 * sizeof *s->x);
    s->sums = malloc((size_t)(span + 1) * sizeof *s->sums);
    s->work = s->x + size;
    s->fft.turns = 0;
    return s->x && s->sums && song_fft_open(&s->fft, size);
}

static void close_aligner(aligner *s) {
    song_fft_close(&s->fft);
    free(s->x);
    free(s->sums);
}

/* loops._correlate: 0 without the audio */
static int correlate(aligner *s, const audio *a, int64_t ref, int64_t guess, int after, int64_t *place, double *alike) {
    int64_t r = s->radius, seg = s->segment, span = 2 * r + seg, size = s->fft.size;
    int64_t u = after ? ref : ref - seg, v = after ? guess - r : guess - r - seg;
    if (seg < 64 || u < 0 || v < 0 || u + seg > a->frames || v + span > a->frames) return 0;
    double loud = 0;
    s->sums[0] = 0;
    for (int64_t i = 0; i < size; i++) {
        double x = i < seg ? 0.5 * (double)mono2(a, u + i) : 0, y = i < span ? 0.5 * (double)mono2(a, v + i) : 0;
        s->x[i].re = x;
        s->x[i].im = y;
        loud += x * x;
        if (i < span) s->sums[i + 1] = s->sums[i] + y * y;
    }
    song_fft_run(&s->fft, s->x, s->work);
    /* With U and V the spectra of both, V conj(U), conjugated: transformed forwards, it gives the correlation. */
    for (int64_t i = 0; i <= size / 2; i++) {
        int64_t j = (size - i) & (size - 1);
        song_complex p = s->x[i], q = s->x[j];
        double ur = 0.5 * (p.re + q.re), ui = 0.5 * (p.im - q.im), vr = 0.5 * (p.im + q.im), vi = 0.5 * (q.re - p.re);
        double re = vr * ur + vi * ui, im = vi * ur - vr * ui;
        s->x[i].re = re;
        s->x[i].im = -im;
        s->x[j].re = re;
        s->x[j].im = im;
    }
    song_fft_run(&s->fft, s->x, s->work);
    for (int64_t i = 0; i <= 2 * r; i++) {
        double energy = song_max(s->sums[i + seg] - s->sums[i], 1e-9) * song_max(loud, 1e-9);
        double value = steady(s->x[i].re / (double)size / hf_sqrt(energy));
        if (i == 0 || value > *alike) { *alike = value; *place = guess - r + i; }
    }
    return 1;
}

/* loops._align */
static int64_t align(aligner *s, const audio *a, int64_t ref, int64_t guess) {
    int64_t after, before;
    double after_alike, before_alike;
    int has_after = correlate(s, a, ref, guess, 1, &after, &after_alike);
    int has_before = correlate(s, a, ref, guess, 0, &before, &before_alike);
    if (has_after && has_before) return before_alike > after_alike ? before : after;
    return has_after ? after : has_before ? before : guess;
}

/* loops._repeat: the stretch's first sample and its blocks; 0 when none holds. `last` < 0: anywhere. */
static int repeat(const audio *a, const hf_song_tuning *t, int64_t length, double mean_square, int64_t first,
                  int64_t last, uint8_t *good, int64_t *at, int64_t *held) {
    int64_t block = at_least(nearest(t->block_s * (double)a->rate), 1), stop = a->frames - length;
    if (first < 0) first = 0;
    if (last >= 0) {
        int64_t local = last + nearest(t->local_s * (double)a->rate);
        if (local < stop) stop = local;
    }
    if (stop - first < block || length < 0) return 0;
    int64_t count = (stop - first) / block;
    double floor = t->silence_floor * mean_square * (double)block;
    for (int64_t i = 0; i < count; i++) {
        int64_t apart = 0, sound = 0, from = first + i * block;
        for (int64_t j = from; j < from + block; j++) {
            int64_t x = mono2(a, j), y = mono2(a, j + length);
            apart += (x - y) * (x - y);
            sound += x * x + y * y;
        }
        good[i] = 0.25 * (double)apart <= t->match_residual * (0.25 * (double)sound + floor);
    }
    int64_t gap = nearest(t->gap_s / t->block_s);
    for (int64_t s = 0; s < count;) {       /* a short difference inside a repeat does not end it */
        int64_t e = s;
        while (e < count && !good[e]) e++;
        if (e > s && e - s <= gap && s > 0 && e < count) memset(good + s, 1, (size_t)(e - s));
        s = e + 1;
    }
    int64_t longest = 0, start = 0;
    for (int64_t s = 0; s < count;) {
        if (last >= 0 && s > (last - first) / block) break;
        int64_t e = s;
        while (e < count && good[e]) e++;
        if (e - s > longest) { longest = e - s; start = s; }
        s = e + 1;
    }
    if (!longest || (double)longest * t->block_s < t->hold_s) return 0;
    *held = longest;
    *at = first + start * block;
    if (start == 0) return 1;
    /* to the sample: just after the last one that differs, in the block before and the first good one */
    int64_t sound = 0;
    for (int64_t j = *at - block; j < *at + block; j++) {
        int64_t x = mono2(a, j), y = mono2(a, j + length);
        sound += x * x + y * y;
    }
    double limit = t->match_residual * (0.25 * (double)sound / (double)(2 * block)) + floor / (double)block;
    for (int64_t j = *at + block - 1; j >= *at - block; j--) {
        int64_t away = mono2(a, j) - mono2(a, j + length);
        if (0.25 * (double)(away * away) > limit) {
            *at = j + 1;
            break;
        }
    }
    return 1;
}

typedef struct { int64_t start, length, held, order; } candidate;

static int longest_first(const void *a, const void *b) {
    const candidate *x = a, *y = b;
    if (x->held != y->held) return x->held > y->held ? -1 : 1;
    return x->order < y->order ? -1 : 1;
}

int song_find_loop(const int16_t *pcm, int64_t frames, int64_t rate, int64_t channels, double min_loop_seconds,
                   const hf_song_tuning *t, int64_t *found) {
    audio a = {pcm, frames, rate, channels};
    description x = {0, 0, 0, 0};
    proposal *proposals = 0;
    candidate *same = 0;
    uint8_t *good = 0;
    aligner s = {{0, 0}, 0, 0, 0, 0, 0};
    int64_t count = 0, w = 0, kept = 0;
    found[0] = found[1] = found[2] = 0;
    int status = describe(&a, t, &x);
    if (status != HF_DONE) return status;
    double step_s = (double)x.step / (double)rate;
    status = HF_SONG_NO_MEMORY;
    int proposed = propose(&x, step_s, t, &proposals, &count, &w);
    free(x.rows);
    if (!proposed) goto done;
    same = malloc((size_t)(count + 1) * sizeof *same);
    good = malloc((size_t)(frames / at_least(nearest(t->block_s * (double)rate), 1) + 1));
    if (!same || !good || !open_aligner(&s, &a, t)) goto done;

    int64_t sum = 0;
    for (int64_t i = 0; i < frames; i++) sum += mono2(&a, i) * mono2(&a, i);
    double mean_square = 0.25 * (double)sum / (double)at_least(frames, 1);
    int64_t half = s.segment / 2, local = nearest(t->local_s * (double)rate);
    for (int64_t i = 0; i < count; i++) {
        const proposal *p = &proposals[i];
        int64_t middle = (p->first * 2 + w) * x.step / 2, first = 0, last = -1;
        int64_t anchor = (p->covered ? (p->first + p->covered / 2) * x.step : middle) - half;
        if (anchor < 0) anchor = 0;
        if (!p->covered) {              /* a match: a repeat only near it */
            first = at_least(middle - local, 0);
            last = middle + local;
        }
        candidate c = {0, align(&s, &a, anchor, anchor + p->lag * x.step) - anchor, 0, i};
        if (repeat(&a, t, c.length, mean_square, first, last, good, &c.start, &c.held)) same[kept++] = c;
    }
    qsort(same, (size_t)kept, sizeof *same, longest_first);
    status = HF_DONE;
    double near = t->same_lag_s * (double)rate / 2;
    int64_t listed = 0;
    for (int64_t i = 0; i < kept && listed < (int64_t)t->count; i++) {
        candidate c = same[i];
        int clear = c.start + c.length <= frames;
        for (int64_t j = 0; j < listed && clear; j++) clear = (double)llabs(c.length - same[j].length) > near;
        if (!clear) continue;
        if ((double)c.length >= min_loop_seconds * (double)rate) {
            found[0] = 1;
            found[1] = c.start;
            found[2] = c.start + c.length;
            break;
        }
        same[listed++] = c;
    }
done:
    close_aligner(&s);
    free(proposals);
    free(same);
    free(good);
    return status;
}

HF_EXPORT int hf_song_loop(const int16_t *pcm, int64_t frames, int64_t rate, int64_t channels,
                           double min_loop_seconds, const hf_song_tuning *tuning, int64_t *found) {
    if (frames < 1 || frames > INT32_MAX || rate < 1 || rate > 1000000 || (channels != 1 && channels != 2)
        || !hf_finite(min_loop_seconds) || !song_tuning_fits(tuning, rate)) return HF_REFUSED;
    return song_find_loop(pcm, frames, rate, channels, min_loop_seconds, tuning, found);
}
