/* A song of the player's: decoded audio in, the `.mca` a slot of the game plays out (docs/music/custom_songs_kernel.md).
   The C twin of core/music/custom/make.py, for the PC program and for apps with no Python. Plain C11 over the C library
   and libm: no global state, no files, no threads; several songs may be made at once, each call in its own thread.

   An app compiles hf_song.h, heavenfall_native.h, song_internal.h, song.c, song_adpcm.c, song_fft.c, song_loop.c and
   song_resample.c, with -O2 -std=c11 -ffp-contract=off -fno-fast-math -fno-math-errno. A
   compiler that joins products and sums (gcc for ARM by default, clang with -ffast-math) makes a song that is no longer
   byte for byte the PC's.

   Memory, besides the caller's audio and output, all of it freed before returning (S: the finished song's seconds):
     the song's samples         131 KB x S
     the encoder's statistics   131 KB x S for a mono or stereo source (one channel at a time)
     the loop search            does not grow with the song but for 100 bytes a second: under 8 MB up to 48000 Hz and
                                under 32 MB up to 192000 Hz, freed before the two above are taken. It holds one row of
                                44 numbers per step of the song, at most max_frames steps, and two seconds of audio at a
                                time; it compares steps along each lag, with no table of all the pairs.
   For a song of 10 minutes: 157 MB, and 22.5 MB of output. Its audio at 48000 Hz in stereo is another 115 MB. */

#ifndef HF_SONG_H
#define HF_SONG_H

#include "heavenfall_native.h"

/* The method, the same in the Python twin (core/music/audio/madp.py, core/music/custom/resample.py); not limits. */
#define HF_SONG_RATE 32728                  /* RATE */
#define HF_SONG_FRAME 14                    /* FRAME_SAMPLES */
#define HF_SONG_TAIL 32                     /* LOOP_TAIL */
#define HF_SONG_SEEK (56 * 1176)            /* SEEK_SPACING */
#define HF_SONG_MAX_SCALE 12                /* MAX_SCALE */
#define HF_SONG_CANDIDATES 4                /* CANDIDATES */
#define HF_SONG_ITERATIONS 24               /* COEF_ITERATIONS */
#define HF_SONG_SILENT_FRAME (14 * 64 * 64) /* SILENT_FRAME_ENERGY */
#define HF_SONG_ZEROS 32                    /* ZEROS */
#define HF_SONG_PHASES 512                  /* PHASES */
#define HF_SONG_BETA 9.0                    /* BETA */
#define HF_SONG_PASS 0.95                   /* PASS */

/* What a call answers. HF_DONE (0): the song is in `out`. */
#define HF_SONG_REFUSED HF_REFUSED  /* 1: an argument no song can have (rate, channels, mode, a value not finite) */
#define HF_SONG_NO_MEMORY 2
#define HF_SONG_NO_ROOM 3           /* `out` is too small; result->size holds the bytes it needs */
#define HF_SONG_SILENT 4            /* nothing sounds */
#define HF_SONG_LONG 5              /* over max_seconds */
#define HF_SONG_SHORT 6             /* the loop is under min_loop_seconds */
#define HF_SONG_OUTSIDE 7           /* the given loop is outside the audio */

/* mode */
#define HF_SONG_WHOLE 0             /* the whole song is the loop, without the silence at its ends */
#define HF_SONG_AUTO 1              /* the loop the search finds; the whole song when there is none (fell_back) */
#define HF_SONG_GIVEN 2             /* loop_start and loop_end, in samples of the source, the end exclusive */

/* The limits: core/game/data/curated/custom_songs.json. */
typedef struct {
    double level;                   /* dBFS RMS of what plays; a peak that would pass full scale lowers it */
    double max_seconds;             /* of the finished song, up to the loop's end */
    double min_loop_seconds;
} hf_song_limits;

/* The loop search's tuning: core/game/data/curated/music_loops.json, "suggest" then "refine", by these very names. */
typedef struct {
    double window_s, hop_s, coarse_s, max_frames, mel_bands, low_hz, high_hz, chroma_high_hz, chroma_weight, min_loop_s,
           smooth_s, repeat_similarity, min_repeat_s, same_lag_s, count;
    double radius_s, segment_s, block_s, match_residual, hold_s, gap_s, local_s, silence_floor;
} hf_song_tuning;

typedef struct {
    int64_t size;                   /* bytes of the .mca */
    int64_t loop_start, loop_end;   /* the file's loop, in its own samples */
    int64_t source_start, source_end;   /* the same loop in the source's samples */
    int64_t fell_back;              /* 1: HF_SONG_AUTO found no loop */
    double gain;                    /* what the source was multiplied by */
} hf_song_result;

/* *size: bytes enough for the .mca of any part of `frames` samples at `rate` that max_seconds allows, whatever the
   mode and the loop: hf_song_make given that room never answers HF_SONG_NO_ROOM. It is more than most songs take (the
   space of half of `frames` samples more, up to the longest song's), so keep result->size bytes of it. */
HF_EXPORT int hf_song_room(int64_t frames, int64_t rate, double max_seconds, int64_t *size);

/* The .mca of `frames` samples (of `channels`, 1 or 2, interleaved) at `rate`, into `out`, which has `room` bytes. With
   HF_SONG_NO_ROOM result->source_start and source_end hold the loop too: a second call may give them back with
   HF_SONG_GIVEN, unless fell_back or the mode is HF_SONG_WHOLE. `result` is only filled for HF_DONE and HF_SONG_NO_ROOM. */
HF_EXPORT int hf_song_make(const int16_t *pcm, int64_t frames, int64_t rate, int64_t channels, int64_t mode,
                           int64_t loop_start, int64_t loop_end, const hf_song_limits *limits,
                           const hf_song_tuning *tuning, uint8_t *out, int64_t room, hf_song_result *result);

/* The loop HF_SONG_AUTO would take: found[0] whether there is one, then its start and end in the source's samples. */
HF_EXPORT int hf_song_loop(const int16_t *pcm, int64_t frames, int64_t rate, int64_t channels,
                           double min_loop_seconds, const hf_song_tuning *tuning, int64_t *found);

/* *faults: 0 for a file a slot takes, else a bit per fault, in the order of make.py's FAULTS. */
HF_EXPORT int hf_song_check(const uint8_t *data, int64_t size, int64_t *faults);

/* The encoder alone (madp.py compute_coefs and encode_channel), for one channel at a time. */
HF_EXPORT int hf_dsp_coefs(const int16_t *pcm, int64_t samples, int16_t *coefs);
/* `frames`: 8 bytes per 14 samples. states[3 i]: the decoder's ps, hist1 and hist2 at sample watch[i], a frame's first,
   in rising order. */
HF_EXPORT int hf_dsp_frames(const int16_t *pcm, int64_t samples, const int16_t *coefs, const int64_t *watch,
                            int64_t watched, uint8_t *frames, int64_t *states);

#endif
