/* A finished `.mca` out of decoded audio: the twin of core/music/custom/make.py make_song and check_song (hf_song.h).
   The silence cut and the level are whole numbers and single quotients, the same as Python's to the bit. */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "song_internal.h"

#define INTERLEAVE 0x100
#define SEEK_AT 0x30
#define SEEK_ENTRY (8 + 6 * 2)
#define CHANNEL_INFO 0x30
#define DATA_ALIGN 0x20
#define FINE 4096           /* a sample is kept in 1 / FINE until its level is known (make.py FINE) */

static int64_t seek_points(int64_t samples) { return samples > 0 ? (samples - 1) / HF_SONG_SEEK : 0; }

static int64_t data_offset(int64_t samples) {
    int64_t end = SEEK_AT + SEEK_ENTRY * seek_points(samples) + CHANNEL_INFO * 2;
    return (end + DATA_ALIGN - 1) / DATA_ALIGN * DATA_ALIGN;
}

static int64_t data_size(int64_t samples) {
    int64_t block = INTERLEAVE / 8 * HF_SONG_FRAME;
    return (samples + block - 1) / block * INTERLEAVE * 2;
}

static int audio_fits(int64_t frames, int64_t rate) {
    return frames >= 1 && frames <= INT32_MAX && rate >= 1 && rate <= 1000000
           && frames * HF_SONG_RATE / rate <= INT32_MAX - 4096;
}

HF_EXPORT int hf_song_room(int64_t frames, int64_t rate, double max_seconds, int64_t *size) {
    if (!audio_fits(frames, rate) || !(max_seconds >= 0)) return HF_REFUSED;
    /* The loop's length is rounded to a whole sample (half a sample at most) and its start is moved by the rounded
       ratio, so half a sample more for each length of the loop before it: with a loop of one sample at the end, half of
       `frames`. Then the start's own rounding and the silence that puts it on a frame. */
    int64_t samples = frames * HF_SONG_RATE / rate + frames / 2 + 2 + HF_SONG_FRAME;
    if (max_seconds * HF_SONG_RATE < (double)samples) samples = (int64_t)(max_seconds * HF_SONG_RATE);
    samples += HF_SONG_TAIL;
    *size = data_offset(samples) + data_size(samples);
    return HF_DONE;
}

/* make.sounding; 0 when all is silent */
static int sounding(const int16_t *pcm, int64_t frames, int64_t channels, double silence_floor, int64_t *start,
                    int64_t *end) {
    int64_t energy = 0, first = 0, last = frames - 1;
    double size = (double)(frames * channels);
    for (int64_t i = 0; i < frames * channels; i++) energy += (int64_t)pcm[i] * pcm[i];
    double floor = silence_floor * (double)energy;
    for (;; first++) {
        if (first == frames) return 0;
        int loud = 0;
        for (int64_t c = 0; c < channels; c++) {
            int64_t x = pcm[first * channels + c];
            loud |= (double)(x * x) * size > floor;
        }
        if (loud) break;
    }
    for (;; last--) {
        int loud = 0;
        for (int64_t c = 0; c < channels; c++) {
            int64_t x = pcm[last * channels + c];
            loud |= (double)(x * x) * size > floor;
        }
        if (loud) break;
    }
    *start = first;
    *end = last + 1;
    return 1;
}

static void put_state(uint8_t *at, const int64_t *state) {
    for (int i = 0; i < 3; i++) hf_put16(at + 2 * i, (uint32_t)(state[i] & 0xFFFF));
}

/* madp.encode_madp and build_madp of a stereo loop, into a buffer of zeros */
static int write_mca(int16_t *const song[2], int64_t channels, const song_plan *plan, uint8_t *out) {
    int64_t samples = plan->out_end + HF_SONG_TAIL, points = seek_points(samples), info = SEEK_AT + SEEK_ENTRY * points;
    int64_t offset = data_offset(samples), size = data_size(samples), watched = 0, loop_at = 0;
    int64_t *watch = malloc((size_t)(points + 1) * sizeof *watch);
    int64_t *states = malloc((size_t)(points + 1) * 3 * sizeof *states);
    int status = watch && states ? HF_DONE : HF_SONG_NO_MEMORY;
    for (int64_t i = 0; status == HF_DONE && i <= points; i++) {    /* the seek points and the loop's start, in order */
        int64_t next = i < points ? (i + 1) * HF_SONG_SEEK : INT64_MAX;
        int64_t before = i ? i * HF_SONG_SEEK : -1;
        if (plan->out_start > before && plan->out_start < next) {
            loop_at = watched;
            watch[watched++] = plan->out_start;
        }
        if (i < points) {
            if (plan->out_start == next) loop_at = watched;
            watch[watched++] = next;
        }
    }
    float seconds = (float)((double)samples / (double)HF_SONG_RATE);
    uint32_t bits;
    memcpy(&bits, &seconds, 4);
    memcpy(out, "MADP", 4);
    hf_put16(out + 4, 5);
    out[8] = 2;
    hf_put16(out + 0x0A, INTERLEAVE);
    hf_put32(out + 0x0C, (uint32_t)samples);
    hf_put32(out + 0x10, HF_SONG_RATE);
    hf_put32(out + 0x14, (uint32_t)plan->out_start);
    hf_put32(out + 0x18, (uint32_t)plan->out_end);
    hf_put32(out + 0x1C, SEEK_AT + CHANNEL_INFO * 2);
    hf_put32(out + 0x20, (uint32_t)size);
    hf_put32(out + 0x24, bits);
    hf_put32(out + 0x28, (uint32_t)points);
    hf_put32(out + 0x2C, (uint32_t)offset);
    for (int c = 0; status == HF_DONE && c < 2; c++) {
        uint8_t *at = out + info + CHANNEL_INFO * c;
        if (c >= channels) {            /* a mono source: the first channel again */
            memcpy(at, at - CHANNEL_INFO, CHANNEL_INFO);
            for (int64_t i = 0; i < points; i++) memcpy(out + SEEK_AT + SEEK_ENTRY * i + 14, out + SEEK_AT + SEEK_ENTRY * i + 8, 6);
            for (int64_t i = 0; i < size; i += 2 * INTERLEAVE) memcpy(out + offset + i + INTERLEAVE, out + offset + i, INTERLEAVE);
            break;
        }
        int16_t coefs[16];
        status = song_coefs(song[c], samples, coefs);
        if (status != HF_DONE) break;
        song_frames(song[c], samples, coefs, watch, watched, c, out + offset, states);
        for (int i = 0; i < 16; i++) hf_put16(at + 2 * i, (uint16_t)coefs[i]);
        hf_put16(at + 0x22, out[offset + INTERLEAVE * c]);
        put_state(at + 0x28, states + 3 * loop_at);
        for (int64_t i = 0, w = 0; i < points; i++, w++) {
            while (watch[w] != (i + 1) * HF_SONG_SEEK) w++;
            uint8_t *entry = out + SEEK_AT + SEEK_ENTRY * i;
            hf_put32(entry, (uint32_t)(i + 1));
            hf_put32(entry + 4, (uint32_t)((i + 1) * HF_SONG_SEEK));
            put_state(entry + 8 + 6 * c, states + 3 * w);
        }
    }
    free(watch);
    free(states);
    return status;
}

/* The song at its level: `samples` int16 per channel of the source, one row after the other, at the start of `room`,
   which has 4 bytes for each. */
static int render(const int16_t *pcm, int64_t channels, const song_plan *plan, double level, void *room, double *gain) {
    double left[SONG_PIECE], right[SONG_PIECE], *piece[2] = {left, right}, peak = 0;
    int64_t samples = plan->out_end + HF_SONG_TAIL, count = samples - plan->pad, sounds = plan->out_end - plan->pad;
    int64_t energy = 0;
    int32_t *fine = room;
    song_player player;
    if (!song_open(&player, pcm, channels, plan)) {
        song_close(&player);
        return HF_SONG_NO_MEMORY;
    }
    for (int64_t c = 0; c < channels; c++)
        for (int64_t i = 0; i < plan->pad; i++) fine[c * samples + i] = 0;
    for (int64_t at = 0; at < count; at += SONG_PIECE) {
        int64_t n = count - at < SONG_PIECE ? count - at : SONG_PIECE;
        song_play(&player, at, n, piece);
        for (int64_t c = 0; c < channels; c++) {
            int32_t *row = fine + c * samples + plan->pad + at;
            for (int64_t i = 0; i < n; i++) {
                double x = piece[c][i], loud = hf_fabs(x);
                if (loud > peak) peak = loud;
                row[i] = (int32_t)song_rint(x * FINE);
                if (at + i < sounds) {
                    int64_t whole = (int64_t)song_rint(x);
                    energy += whole * whole;
                }
            }
        }
    }
    song_close(&player);
    if (!energy) return HF_SONG_SILENT;
    double target = song_rint(32768 * pow(10, level / 20));
    double wanted = target / hf_sqrt((double)energy / (double)(sounds * channels)), most = 32767 / peak;
    *gain = most < wanted ? most : wanted;
    double fine_gain = *gain / FINE;
    for (int64_t i = 0; i < samples * channels; i++) {      /* in place: a sample's new bytes are never past its old */
        int32_t x;
        memcpy(&x, (const char *)room + 4 * i, 4);
        double y = song_rint((double)x * fine_gain);
        int16_t z = (int16_t)(y < -32768 ? -32768 : y > 32767 ? 32767 : y);
        memcpy((char *)room + 2 * i, &z, 2);
    }
    return HF_DONE;
}

HF_EXPORT int hf_song_make(const int16_t *pcm, int64_t frames, int64_t rate, int64_t channels, int64_t mode,
                           int64_t loop_start, int64_t loop_end, const hf_song_limits *limits,
                           const hf_song_tuning *tuning, uint8_t *out, int64_t room, hf_song_result *result) {
    if (!audio_fits(frames, rate) || (channels != 1 && channels != 2) || mode < HF_SONG_WHOLE || mode > HF_SONG_GIVEN
        || !hf_finite(limits->level) || hf_fabs(limits->level) > 200 || !hf_finite(limits->max_seconds)
        || !hf_finite(limits->min_loop_seconds) || !song_tuning_fits(tuning, rate)) return HF_SONG_REFUSED;
    int64_t start = loop_start, end = loop_end, found[3] = {0, 0, 0};
    int whole = mode == HF_SONG_WHOLE;
    if (mode == HF_SONG_AUTO) {
        int status = song_find_loop(pcm, frames, rate, channels, limits->min_loop_seconds, tuning, found);
        if (status != HF_DONE) return status;
        start = found[1];
        end = found[2];
        whole = !found[0];
    }
    if (whole && !sounding(pcm, frames, channels, tuning->silence_floor, &start, &end)) return HF_SONG_SILENT;
    if (!(0 <= start && start < end && end <= frames)) return HF_SONG_OUTSIDE;
    if ((double)(end - start) < limits->min_loop_seconds * (double)rate) return HF_SONG_SHORT;
    song_plan plan;
    song_make_plan(rate, start, end, whole, &plan);
    if (plan.out_end <= plan.out_start) return HF_SONG_REFUSED;
    if ((double)plan.out_end > limits->max_seconds * HF_SONG_RATE) return HF_SONG_LONG;
    int64_t samples = plan.out_end + HF_SONG_TAIL;
    hf_song_result made = {data_offset(samples) + data_size(samples), plan.out_start, plan.out_end, start, end,
                           mode == HF_SONG_AUTO && whole, 0};
    *result = made;
    if (room < made.size) return HF_SONG_NO_ROOM;

    int16_t *rows = malloc((size_t)(samples * channels) * sizeof(int32_t));
    if (!rows) return HF_SONG_NO_MEMORY;
    int status = render(pcm, channels, &plan, limits->level, rows, &made.gain);
    if (status == HF_DONE) {
        int16_t *half = realloc(rows, (size_t)(samples * channels) * sizeof *rows);     /* the encoder needs the rest */
        if (half) rows = half;
        int16_t *const song[2] = {rows, rows + (channels - 1) * samples};
        memset(out, 0, (size_t)made.size);
        status = write_mca(song, channels, &plan, out);
    }
    free(rows);
    *result = made;
    return status;
}

HF_EXPORT int hf_song_check(const uint8_t *data, int64_t size, int64_t *faults) {
    if (size < 0) return HF_REFUSED;
    if (size < SEEK_AT || memcmp(data, "MADP", 4) != 0) {
        *faults = 1;
        return HF_DONE;
    }
    int64_t samples = hf_le32(data + 0x0C), rate = hf_le32(data + 0x10), loop_start = hf_le32(data + 0x14);
    int64_t loop_end = hf_le32(data + 0x18), header = hf_le32(data + 0x1C), held = hf_le32(data + 0x20);
    int64_t seek = hf_le32(data + 0x28), offset = hf_le32(data + 0x2C);
    *faults = (int64_t)(hf_le16(data + 4) != 5) << 1 | (int64_t)(data[8] != 2) << 2
              | (int64_t)(hf_le16(data + 0x0A) != INTERLEAVE) << 3 | (int64_t)(rate != HF_SONG_RATE) << 4
              | (int64_t)!(loop_start < loop_end && loop_end <= samples) << 5
              | (int64_t)(loop_start % HF_SONG_FRAME != 0) << 6 | (int64_t)(offset + held > size) << 7
              | (int64_t)(held < data_size(samples)) << 8
              | (int64_t)(header != SEEK_AT + 2 * CHANNEL_INFO || offset < header + SEEK_ENTRY * seek) << 9;
    return HF_DONE;
}
