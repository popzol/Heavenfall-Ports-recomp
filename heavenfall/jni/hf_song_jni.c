/* The JNI of the player's own songs: io.github.popzol.heavenfall.app.SongNative over hf_song_file.c. */
#include <jni.h>

#include "hf_song_file.h"

#define LIMITS 3
#define TUNING ((jsize)(sizeof(hf_song_tuning) / sizeof(double)))
#define RESULT 7

_Static_assert(sizeof(hf_song_limits) == LIMITS * sizeof(double), "hf_song_limits is doubles alone");
_Static_assert(sizeof(hf_song_tuning) % sizeof(double) == 0, "hf_song_tuning is doubles alone");

/* limits and tuning: the structs' fields in their order. result: size, loop start and end in the file, the same in the
 * source, whether the automatic loop fell back to the whole song, the check's faults. */
static int arrays_fit(JNIEnv *env, jdoubleArray limits, jdoubleArray tuning, jlongArray result, hf_song_limits *l,
                      hf_song_tuning *t) {
    if (!limits || !tuning || !result || (*env)->GetArrayLength(env, limits) != LIMITS
        || (*env)->GetArrayLength(env, tuning) != TUNING || (*env)->GetArrayLength(env, result) != RESULT) {
        return 0;
    }
    (*env)->GetDoubleArrayRegion(env, limits, 0, LIMITS, (jdouble *)l);
    (*env)->GetDoubleArrayRegion(env, tuning, 0, TUNING, (jdouble *)t);
    return 1;
}

static void result_to_java(JNIEnv *env, jlongArray result, const hf_song_result *r, int64_t faults) {
    const jlong values[RESULT] = {r->size, r->loop_start, r->loop_end, r->source_start, r->source_end, r->fell_back, faults};
    (*env)->SetLongArrayRegion(env, result, 0, RESULT, values);
}

/* The answer: hf_song_plan's. */
JNIEXPORT jint JNICALL Java_io_github_popzol_heavenfall_app_SongNative_nativePlan(
    JNIEnv *env, jclass cls, jint pcm_fd, jlong frames, jint rate, jint channels, jint mode, jdoubleArray limits,
    jdoubleArray tuning, jlongArray result) {
    hf_song_limits l;
    hf_song_tuning t;
    hf_song_result r;
    int status;
    (void)cls;
    if (!arrays_fit(env, limits, tuning, result, &l, &t)) return HF_SONG_REFUSED;
    status = hf_song_plan(pcm_fd, frames, rate, channels, mode, &l, &t, &r);
    result_to_java(env, result, &r, 0);
    return status;
}

/* The answer: hf_song_file's. */
JNIEXPORT jint JNICALL Java_io_github_popzol_heavenfall_app_SongNative_nativeMake(
    JNIEnv *env, jclass cls, jint pcm_fd, jlong frames, jint rate, jint channels, jint mode, jlong loop_start, jlong loop_end,
    jdoubleArray limits, jdoubleArray tuning, jint out_fd, jlong room, jlongArray result) {
    hf_song_limits l;
    hf_song_tuning t;
    hf_song_result r;
    int64_t faults = 0;
    int status;
    (void)cls;
    if (!arrays_fit(env, limits, tuning, result, &l, &t)) return HF_SONG_REFUSED;
    status = hf_song_file(pcm_fd, frames, rate, channels, mode, loop_start, loop_end, &l, &t, out_fd, room, &r, &faults);
    result_to_java(env, result, &r, faults);
    return status;
}
