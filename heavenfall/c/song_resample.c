/* A song's samples at the game's rate: the exact twin of core/music/custom/resample.py, value by value (its sums, in
   its order, in the same single precision). The source is read as it is played, so nothing here grows with the song. */

#include <stdlib.h>

#include "song_internal.h"

#define PI 3.14159265358979323846

void song_make_plan(int64_t rate, int64_t start, int64_t end, int whole, song_plan *plan) {
    int64_t body = end - start, out_body = (2 * body * HF_SONG_RATE + rate) / (2 * rate);
    plan->first = whole ? start : 0;
    plan->start = start;
    plan->end = end;
    plan->wraps = whole;
    int64_t out_start = whole ? 0 : (2 * start * out_body + body) / (2 * body);
    plan->pad = (HF_SONG_FRAME - out_start % HF_SONG_FRAME) % HF_SONG_FRAME;
    plan->out_start = plan->pad + out_start;
    plan->out_end = plan->out_start + out_body;
}

static double sinc(double x) {
    if (x == 0) return 1.0;
    double turns = song_rint(x), r = (x - turns) * PI, s = r * r, p = 1.0;
    for (int k = 22; k > 0; k -= 2) p = 1.0 - s / (double)(k * (k + 1)) * p;
    double sine = (int64_t)turns & 1 ? -(r * p) : r * p;
    return sine / (PI * x);
}

static double bessel(double z) {
    double q = z * z / 4.0, p = 1.0;
    for (int k = 40; k > 0; k--) p = 1.0 + q / (double)(k * k) * p;
    return p;
}

int song_open(song_player *player, const int16_t *pcm, int64_t channels, const song_plan *plan) {
    player->pcm = pcm;
    player->channels = channels;
    player->plan = *plan;
    player->body = plan->end - plan->start;
    player->out_body = plan->out_end - plan->out_start;
    player->table = 0;
    player->near = 0;
    player->taps = 0;
    if (player->body == player->out_body) return 1;
    double ratio = (double)player->out_body / (double)player->body;
    double scale = (ratio < 1.0 ? ratio : 1.0) * HF_SONG_PASS, width = HF_SONG_ZEROS / scale;
    int64_t taps = (int64_t)width;
    if ((double)taps < width) taps++;
    taps = (taps + 3) / 4 * 4;
    player->taps = taps;
    player->table = malloc((size_t)(2 * taps * (HF_SONG_PHASES + 1)) * sizeof(float));
    player->near = malloc((size_t)(2 * (2 * taps + SONG_PIECE * player->body / player->out_body + 2)) * sizeof(float));
    if (!player->table || !player->near) return 0;
    double whole = bessel(HF_SONG_BETA);
    for (int64_t phase = 0; phase <= HF_SONG_PHASES; phase++)
        for (int64_t tap = 0; tap < 2 * taps; tap++) {
            double away = hf_fabs((double)(tap - taps + 1) - (double)phase / (double)HF_SONG_PHASES), y = away / width;
            if (y > 1.0) y = 1.0;
            double window = bessel(HF_SONG_BETA * hf_sqrt(1.0 - y * y)) / whole;
            player->table[phase * 2 * taps + tap] = away >= width ? 0.0f : (float)(scale * sinc(scale * away) * window);
        }
    return 1;
}

void song_close(song_player *player) {
    free(player->table);
    free(player->near);
    player->table = player->near = 0;
}

/* The sample `index` after the song's first, as the song plays them: after the loop's end the loop again, before the
   first silence or the loop's end. */
static float sample_at(const song_player *s, int64_t index, int64_t channel) {
    const song_plan *p = &s->plan;
    int64_t at = p->first + index;
    if (at >= p->end) at = p->start + (at - p->end) % s->body;
    else if (index < 0) {
        if (!p->wraps) return 0.0f;
        int64_t back = index % s->body;
        at = p->start + (back ? back + s->body : 0);
    }
    return (float)s->pcm[at * s->channels + channel];
}

void song_play(const song_player *s, int64_t at, int64_t count, double *const out[2]) {
    int64_t channels = s->channels, width = 2 * s->taps;
    if (!s->table) {
        for (int64_t c = 0; c < channels; c++)
            for (int64_t i = 0; i < count; i++) out[c][i] = (double)sample_at(s, at + i, c);
        return;
    }
    /* the source around these samples, a row per channel */
    int64_t from = at * s->body / s->out_body - s->taps + 1;
    int64_t held = (at + count - 1) * s->body / s->out_body + s->taps + 1 - from;
    for (int64_t c = 0; c < channels; c++)
        for (int64_t i = 0; i < held; i++) s->near[c * held + i] = sample_at(s, from + i, c);
    for (int64_t i = 0; i < count; i++) {
        int64_t place = (at + i) * s->body, nearest = place / s->out_body;
        double way = (double)(place - nearest * s->out_body) / (double)s->out_body * HF_SONG_PHASES;
        int64_t phase = (int64_t)way;       /* under PHASES: the quotient is under 1 */
        const float u = (float)(way - (double)phase), *row = s->table + phase * width, *next = row + width;
        for (int64_t c = 0; c < channels; c++) {
            const float *x = s->near + c * held + (nearest - s->taps + 1 - from);
            float sums[8] = {0, 0, 0, 0, 0, 0, 0, 0};
            for (int64_t tap = 0; tap < width; tap += 8)
                for (int k = 0; k < 8; k++)
                    sums[k] += (row[tap + k] + u * (next[tap + k] - row[tap + k])) * x[tap + k];
            out[c][i] = (double)(((sums[0] + sums[1]) + (sums[2] + sums[3]))
                                 + ((sums[4] + sums[5]) + (sums[6] + sums[7])));
        }
    }
}
