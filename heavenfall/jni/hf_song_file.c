/* The song kernel between two files (hf_song_file.h). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#define _FILE_OFFSET_BITS 64

#include "hf_song_file.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#ifdef _WIN32                       /* the tests' host only: the same steps over plain buffers */
#include <io.h>
#define TRUNCATE(fd, size) (_chsize_s((fd), (size)) == 0 ? 0 : -1)
#define SEEK(fd, at) _lseeki64((fd), (at), SEEK_SET)
#define WRITE(fd, p, n) _write((fd), (p), (unsigned)(n))
#define READ(fd, p, n) _read((fd), (p), (unsigned)(n))
#else
#include <sys/mman.h>
#include <unistd.h>
#define TRUNCATE(fd, size) ftruncate((fd), (off_t)(size))
#define SEEK(fd, at) lseek((fd), (off_t)(at), SEEK_SET)
#define WRITE(fd, p, n) write((fd), (p), (size_t)(n))
#endif
#include <stdio.h>                  /* SEEK_SET */

#ifndef EDQUOT                      /* (not every host has it) */
#define EDQUOT ENOSPC
#endif

#define PIECE 65536

/* Real bytes, not a hole: a page of a hole that finds the storage full when it is written ends the program. */
static int fill(int fd, int64_t size) {
    static const uint8_t zeros[PIECE];
    int64_t left = size;
    if (TRUNCATE(fd, 0) != 0 || SEEK(fd, 0) != 0) return HF_SONG_FILE_ERROR;
    while (left > 0) {
        int64_t n = (int64_t)WRITE(fd, zeros, left < PIECE ? left : PIECE);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return n == 0 || errno == ENOSPC || errno == EDQUOT ? HF_SONG_FILE_FULL : HF_SONG_FILE_ERROR;
        left -= n;
    }
    return HF_DONE;
}

#ifdef _WIN32
static void *map(int fd, int64_t size, int writable) {
    uint8_t *p = malloc((size_t)size);
    int64_t at = 0;
    (void)writable;
    if (!p || SEEK(fd, 0) != 0) { free(p); return NULL; }
    while (at < size) {
        int n = READ(fd, p + at, size - at < PIECE ? size - at : PIECE);
        if (n <= 0) { free(p); return NULL; }
        at += n;
    }
    return p;
}

static int unmap(int fd, void *p, int64_t size, int written) {
    int64_t at = 0;
    if (written && SEEK(fd, 0) != 0) written = 0;
    while (written && at < size) {
        int n = WRITE(fd, (uint8_t *)p + at, size - at < PIECE ? size - at : PIECE);
        if (n <= 0) break;
        at += n;
    }
    free(p);
    return 0;
}
#else
static void *map(int fd, int64_t size, int writable) {
    void *p = mmap(NULL, (size_t)size, writable ? PROT_READ | PROT_WRITE : PROT_READ, MAP_SHARED, fd, 0);
    return p == MAP_FAILED ? NULL : p;
}

static int unmap(int fd, void *p, int64_t size, int written) {
    int status = written ? msync(p, (size_t)size, MS_SYNC) : 0;
    (void)fd;
    return munmap(p, (size_t)size) != 0 ? -1 : status;
}
#endif

/* Whether the file holds `size` bytes: past its end a mapped page ends the program. */
static int holds(int fd, int64_t size) {
#ifdef _WIN32
    return _filelengthi64(fd) >= size;
#else
    return lseek(fd, 0, SEEK_END) >= (off_t)size;
#endif
}

/* The audio mapped, its size in *bytes; NULL with *status set when it cannot be. */
static int16_t *map_audio(int fd, int64_t frames, int64_t channels, int64_t *bytes, int *status) {
    int16_t *pcm;
    *status = HF_SONG_REFUSED;
    if (frames <= 0 || frames > INT64_MAX / 8 || (channels != 1 && channels != 2)) return NULL;
    *bytes = frames * channels * 2;
    *status = HF_SONG_NO_MEMORY;
    if ((uint64_t)*bytes > SIZE_MAX / 2) return NULL;
    *status = HF_SONG_FILE_ERROR;
    pcm = holds(fd, *bytes) ? map(fd, *bytes, 0) : NULL;
    if (pcm) *status = HF_DONE;
    return pcm;
}

int hf_song_plan(int pcm_fd, int64_t frames, int64_t rate, int64_t channels, int64_t mode, const hf_song_limits *limits,
                 const hf_song_tuning *tuning, hf_song_result *result) {
    int64_t bytes;
    int status;
    int16_t *pcm = map_audio(pcm_fd, frames, channels, &bytes, &status);
    memset(result, 0, sizeof *result);
    if (!pcm) return status;
    status = hf_song_make(pcm, frames, rate, channels, mode, 0, 0, limits, tuning, NULL, 0, result);
    unmap(pcm_fd, pcm, bytes, 0);
    return status == HF_SONG_NO_ROOM ? HF_DONE : status;
}

int hf_song_file(int pcm_fd, int64_t frames, int64_t rate, int64_t channels, int64_t mode, int64_t loop_start,
                 int64_t loop_end, const hf_song_limits *limits, const hf_song_tuning *tuning, int out_fd, int64_t room,
                 hf_song_result *result, int64_t *faults) {
    int64_t bytes;
    int16_t *pcm;
    uint8_t *out;
    int status;
    memset(result, 0, sizeof *result);
    *faults = 0;
    status = room > 0 && (uint64_t)room <= SIZE_MAX / 2 ? fill(out_fd, room) : HF_SONG_REFUSED;
    pcm = status == HF_DONE ? map_audio(pcm_fd, frames, channels, &bytes, &status) : NULL;
    if (pcm) {
        out = map(out_fd, room, 1);
        if (out) {
            status = hf_song_make(pcm, frames, rate, channels, mode, loop_start, loop_end, limits, tuning, out, room, result);
            if (status == HF_DONE && (hf_song_check(out, result->size, faults) != HF_DONE || *faults)) status = HF_SONG_FILE_BAD;
            if (unmap(out_fd, out, room, status == HF_DONE) != 0 && status == HF_DONE) status = HF_SONG_FILE_ERROR;
        } else {
            status = HF_SONG_FILE_ERROR;
        }
        unmap(pcm_fd, pcm, bytes, 0);
    }
    if (TRUNCATE(out_fd, status == HF_DONE ? result->size : 0) != 0 && status == HF_DONE) status = HF_SONG_FILE_ERROR;
    return status;
}
