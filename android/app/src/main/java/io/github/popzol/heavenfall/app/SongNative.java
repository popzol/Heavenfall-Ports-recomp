package io.github.popzol.heavenfall.app;

/**
 * The song kernel in libheavenfall.so (heavenfall/jni/hf_song_jni.c): decoded audio in one file, the finished .mca in
 * another, both given as descriptors the library never closes. It takes up to a minute, reports no progress and cannot be
 * stopped: a worker thread's call.
 */
final class SongNative {
    static {
        System.loadLibrary("heavenfall");
    }

    /** hf_song.h's modes. */
    static final int WHOLE = 0, AUTO = 1;
    /** The numbers {@link #make} fills: the .mca's size, its loop, the loop in the source, the fallback, the check. */
    static final int RESULT = 7, SIZE = 0, FELL_BACK = 5, FAULTS = 6;

    private SongNative() {
    }

    /**
     * {@code frames} samples of {@code channels} at {@code rate} (16 bits, interleaved) into {@code outFd}; the answer is
     * {@link io.github.popzol.heavenfall.SongProblem#of}'s. The file is checked before the answer says it is made.
     */
    static int make(int pcmFd, long frames, int rate, int channels, int mode, double[] limits, double[] tuning, int outFd,
                    long[] result) {
        return nativeMake(pcmFd, frames, rate, channels, mode, limits, tuning, outFd, result);
    }

    private static native int nativeMake(int pcmFd, long frames, int rate, int channels, int mode, double[] limits,
                                         double[] tuning, int outFd, long[] result);
}
