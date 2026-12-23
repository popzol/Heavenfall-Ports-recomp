/* The JNI of the player's own songs: io.github.popzol.heavenfall.app.SongNative over hf_song_file.c. */
#include <jni.h>

#include "hf_song_file.h"

#define LIMITS 3
#define TUNING ((jsize)(sizeof(hf_song_tuning) / sizeof(double)))
#define RESULT 7

_Static_assert(sizeof(hf_song_limits) == LIMITS * sizeof(double), "hf_song_limits is doubles alone");
_Static_assert(sizeof(hf_song_tuning) % sizeof(double) == 0, "hf_song_tuning is doubles alone");

/* limits and tuning: the structs' fields in their order. result: size, loop start and end in the file, the same in the
 * source, whether the automatic loop fell back to the whole song, the check's faults. The answer: hf_song_file's. */
JNIEXPORT jint JNICALL Java_io_github_popzol_heavenfall_app_SongNative_nativeMake(
    JNIEnv *env, jclass cls, jint pcm_fd, jlong frames, jint rate, jint channels, jint mode, jdoubleArray limits,
    jdoubleArray tuning, jint out_fd, jlongArray result) {
    hf_song_limits l;
    hf_song_tuning t;
    hf_song_result r;
    int64_t faults = 0;
    jlong values[RESULT];
    int status;
    (void)cls;
    if (!limits || !tuning || !result || (*env)->GetArrayLength(env, limits) != LIMITS
        || (*env)->GetArrayLength(env, tuning) != TUNING || (*env)->GetArrayLength(env, result) != RESULT) {
        return HF_SONG_REFUSED;
    }
    (*env)->GetDoubleArrayRegion(env, limits, 0, LIMITS, (jdouble *)&l);
    (*env)->GetDoubleArrayRegion(env, tuning, 0, TUNING, (jdouble *)&t);
    status = hf_song_file(pcm_fd, frames, rate, channels, mode, &l, &t, out_fd, &r, &faults);
    values[0] = r.size;
    values[1] = r.loop_start;
    values[2] = r.loop_end;
    values[3] = r.source_start;
    values[4] = r.source_end;
    values[5] = r.fell_back;
    values[6] = faults;
    (*env)->SetLongArrayRegion(env, result, 0, RESULT, values);
    return status;
}
