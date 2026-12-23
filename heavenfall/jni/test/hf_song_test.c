/* The player's songs between two files (hf_song_file.c over the kernel), what the app's JNI calls, built with the host's
 * gcc by run_tests.sh: `hf_song_test <work folder>`. The audio is synthetic. Each test names the break it catches; the
 * exit code is the number of failed tests. The kernel's own results are Heavenfall's tests' to check. */
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <io.h>
#define OPEN(p) _open((p), _O_RDWR | _O_BINARY | _O_CREAT | _O_TRUNC, 0666)
#define WRITE(fd, p, n) _write((fd), (p), (unsigned)(n))
#define CLOSE(fd) _close(fd)
#define LENGTH(fd) ((int64_t)_filelengthi64(fd))
#else
#include <unistd.h>
#define OPEN(p) open((p), O_RDWR | O_CREAT | O_TRUNC, 0666)
#define WRITE(fd, p, n) write((fd), (p), (size_t)(n))
#define CLOSE(fd) close(fd)
#define LENGTH(fd) ((int64_t)lseek((fd), 0, SEEK_END))
#endif

#include "hf_song_file.h"

#define RATE 22050

/* Shape values for the test (Heavenfall's music_loops.json and custom_songs.json hold the app's). */
static const hf_song_limits LIMITS = {-17, 40, 8};
static const hf_song_tuning TUNING = {0.09, 0.045, 0.2, 4000, 32, 60, 8000, 5000, 1, 8, 3, 0.75, 3, 0.5, 8,
                                      0.3, 2, 0.01, 0.1, 1, 0.25, 10, 0.001};
static const char *work;
static int failures, checks_failed;

#define CHECK(cond) do { if (!(cond)) { checks_failed++; printf("    check failed: %s (line %d)\n", #cond, __LINE__); } } while (0)

static void end(const char *name) {
    printf("%s  %s\n", checks_failed ? "FAIL" : "PASS", name);
    if (checks_failed) failures++;
    checks_failed = 0;
}

static int file(const char *name) {
    char path[1024];
    int fd;
    snprintf(path, sizeof path, "%s/%s", work, name);
    fd = OPEN(path);
    if (fd < 0) { printf("cannot open %s\n", path); exit(100); }
    return fd;
}

/* `seconds` of a tune of random notes, a quarter of a second each, that comes back every `period` seconds. */
static int16_t *tune(double seconds, double period, int channels, int64_t *frames) {
    int64_t n = (int64_t)(seconds * RATE), i, back = (int64_t)(period * RATE);
    int16_t *pcm = malloc((size_t)(n * channels) * sizeof *pcm);
    if (!pcm) exit(100);
    for (i = 0; i < n; i++) {
        int64_t at = i % back, note = at / (RATE / 4);
        uint32_t seed = (uint32_t)note * 2654435761u;
        double hz = 200 + (seed >> 8) % 1500, t = (double)(at % (RATE / 4)) / RATE;
        int c;
        for (c = 0; c < channels; c++) pcm[i * channels + c] = (int16_t)(9000 * exp(-4 * t) * sin(6.283185307 * (hz + 40 * c) * t));
    }
    *frames = n;
    return pcm;
}

static int make(const int16_t *pcm, int64_t frames, int channels, int mode, int64_t told, hf_song_result *r, int64_t *faults,
                int64_t *length) {
    int in = file("decoded.pcm"), out = file("made.mca"), status;
    hf_song_result planned;
    static const char old[] = "what the file held before";
    CHECK(WRITE(in, pcm, frames * channels * 2) == frames * channels * 2);
    CHECK(WRITE(out, old, sizeof old) == (int)sizeof old);
    status = hf_song_plan(in, told, RATE, channels, mode, &LIMITS, &TUNING, r);
    *faults = 0;
    if (status != HF_DONE) {                /* as the app: a song that cannot be is refused before its memory is taken */
        CLOSE(in);
        CLOSE(out);
        *length = 0;
        return status;
    }
    planned = *r;
    status = hf_song_file(in, told, RATE, channels, mode == HF_SONG_AUTO && !planned.fell_back ? HF_SONG_GIVEN : HF_SONG_WHOLE,
                          planned.source_start, planned.source_end, &LIMITS, &TUNING, out, planned.size, r, faults);
    CHECK(status != HF_DONE || (r->size == planned.size && r->loop_end == planned.loop_end));
    *length = LENGTH(out);
    CLOSE(in);
    CLOSE(out);
    return status;
}

static uint8_t *read_song(int64_t size) {
    char path[1024];
    uint8_t *data = calloc(1, (size_t)size + 1);
    FILE *f;
    snprintf(path, sizeof path, "%s/made.mca", work);
    f = fopen(path, "rb");
    CHECK(f && data && fread(data, 1, (size_t)size, f) == (size_t)size);
    if (f) fclose(f);
    return data;
}

int main(int argc, char **argv) {
    hf_song_result r;
    int64_t frames, faults, length;
    int16_t *pcm;
    int channels;
    if (argc != 2) return 100;
    work = argv[1];

    for (channels = 1; channels <= 2; channels++) {
        pcm = tune(12, 100, channels, &frames);
        CHECK(make(pcm, frames, channels, HF_SONG_WHOLE, frames, &r, &faults, &length) == HF_DONE);
        CHECK(faults == 0 && length == r.size && r.loop_start == 0 && r.loop_end > 11 * HF_SONG_RATE);
        if (length > 0 && length == r.size) {
            uint8_t *song = read_song(length);
            int64_t again = 1, room = 0;
            hf_song_result direct;
            uint8_t *buffer;
            CHECK(hf_song_check(song, length, &again) == HF_DONE && again == 0);
            CHECK(hf_song_room(frames, RATE, LIMITS.max_seconds, &room) == HF_DONE);
            buffer = malloc((size_t)room);
            CHECK(buffer && hf_song_make(pcm, frames, RATE, channels, HF_SONG_WHOLE, 0, 0, &LIMITS, &TUNING, buffer, room,
                                         &direct) == HF_DONE);
            CHECK(buffer && direct.size == length && memcmp(buffer, song, (size_t)length) == 0);
            free(buffer);
            free(song);
        }
        free(pcm);
    }
    end("a song's file is the kernel's bytes and nothing after them (the room left at its end, the old file's rest)");

    pcm = tune(33, 11, 2, &frames);
    CHECK(make(pcm, frames, 2, HF_SONG_AUTO, frames, &r, &faults, &length) == HF_DONE);
    CHECK(length == r.size && r.source_end - r.source_start < frames);
    if (length > 0 && length == r.size) {   /* the loop given back makes the song the search alone makes */
        uint8_t *song = read_song(length), *buffer = malloc((size_t)length);
        hf_song_result direct;
        CHECK(buffer && hf_song_make(pcm, frames, RATE, 2, HF_SONG_AUTO, 0, 0, &LIMITS, &TUNING, buffer, length, &direct) == HF_DONE);
        CHECK(buffer && !direct.fell_back && memcmp(buffer, song, (size_t)length) == 0);
        free(buffer);
        free(song);
    }
    CHECK(llabs((r.source_end - r.source_start) % (11 * RATE)) <= 1);
    free(pcm);
    end("the automatic loop reaches the caller (the mode or the loop's numbers lost on the way)");

    pcm = tune(45, 100, 1, &frames);
    CHECK(make(pcm, frames, 1, HF_SONG_WHOLE, frames, &r, &faults, &length) == HF_SONG_LONG && length == 0);
    CHECK(make(pcm, 5 * RATE, 1, HF_SONG_WHOLE, 5 * RATE, &r, &faults, &length) == HF_SONG_SHORT && length == 0);
    memset(pcm, 0, (size_t)frames * 2);
    CHECK(make(pcm, 10 * RATE, 1, HF_SONG_WHOLE, 10 * RATE, &r, &faults, &length) == HF_SONG_SILENT && length == 0);
    end("a song that cannot be is refused by the plan, with why");

    CHECK(make(pcm, 10 * RATE, 1, HF_SONG_WHOLE, 10 * RATE + 1, &r, &faults, &length) == HF_SONG_FILE_ERROR);
    CHECK(make(pcm, 10 * RATE, 1, HF_SONG_WHOLE, 0, &r, &faults, &length) == HF_SONG_REFUSED);
    free(pcm);
    end("audio shorter than told is refused (a page past the file's end would close the app)");

    printf("%d failed\n", failures);
    return failures;
}
