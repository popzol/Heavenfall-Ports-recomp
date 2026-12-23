/* A song of the player's between two files: the decoded audio in, the .mca a slot of the game plays out, over the song
 * kernel (../c/hf_song.h). Both files are mapped, not read: the audio's pages (about 115 MB for ten minutes) can be
 * dropped and read again by the system whenever memory is short, so only the kernel's own buffers are held. */
#ifndef HF_SONG_FILE_H
#define HF_SONG_FILE_H

#include "hf_song.h"

/* Beside the kernel's answers (HF_DONE, HF_SONG_...), which are not negative. */
#define HF_SONG_FILE_ERROR (-1)     /* a file that cannot be mapped, read or written */
#define HF_SONG_FILE_FULL (-2)      /* no space for the song's file */
#define HF_SONG_FILE_BAD (-3)       /* the finished file fails hf_song_check: result's faults */

/* What the song will be, before its memory is taken: every refusal hf_song_make has for the audio itself (silent, long,
 * short), else HF_DONE with result's size and loops. The search of HF_SONG_AUTO runs here (under 32 MB, hf_song.h).
 * pcm_fd: `frames` samples of `channels` (1 or 2), interleaved, 16 bits little endian, from the file's start. */
int hf_song_plan(int pcm_fd, int64_t frames, int64_t rate, int64_t channels, int64_t mode, const hf_song_limits *limits,
                 const hf_song_tuning *tuning, hf_song_result *result);

/* The song of the same audio. A loop hf_song_plan found is given back with HF_SONG_GIVEN and its source_start and
 * source_end, so it is not searched again; `room`: the plan's size. out_fd: a file open for reading and writing; whatever it
 * held is replaced and it ends with the song's size (0 without a song). The song is checked with hf_song_check in the
 * file before HF_DONE. The descriptors stay the caller's. */
int hf_song_file(int pcm_fd, int64_t frames, int64_t rate, int64_t channels, int64_t mode, int64_t loop_start,
                 int64_t loop_end, const hf_song_limits *limits, const hf_song_tuning *tuning, int out_fd, int64_t room,
                 hf_song_result *result, int64_t *faults);

#endif
