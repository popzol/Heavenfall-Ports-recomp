package io.github.popzol.heavenfall.app;

import io.github.popzol.heavenfall.SongMaking;
import io.github.popzol.heavenfall.SongSettings;

/**
 * The song kernel in libheavenfall.so (heavenfall/jni/hf_song_jni.c) over one decoded file: its samples in one file, the
 * finished .mca in another, both given as descriptors the library never closes. A call takes up to a minute, reports no
 * progress and cannot be stopped: a worker thread's. A made file is checked before the answer says it is made.
 */
final class SongNative implements SongMaking.Kernel {
    static {
        System.loadLibrary("heavenfall");
    }

    private final int pcmFd, outFd;
    private final SongDecoder.Decoded audio;
    private final double[] limits, tuning;

    SongNative(int pcmFd, int outFd, SongDecoder.Decoded audio, SongSettings settings) {
        this.pcmFd = pcmFd;
        this.outFd = outFd;
        this.audio = audio;
        this.limits = settings.limits();
        this.tuning = settings.tuning();
    }

    @Override
    public int plan(int mode, long[] result) {
        return nativePlan(pcmFd, audio.frames, audio.rate, audio.channels, mode, limits, tuning, result);
    }

    @Override
    public int make(int mode, long loopStart, long loopEnd, long size, long[] result) {
        return nativeMake(pcmFd, audio.frames, audio.rate, audio.channels, mode, loopStart, loopEnd, limits, tuning, outFd,
                size, result);
    }

    private static native int nativePlan(int pcmFd, long frames, int rate, int channels, int mode, double[] limits,
                                         double[] tuning, long[] result);

    private static native int nativeMake(int pcmFd, long frames, int rate, int channels, int mode, long loopStart,
                                         long loopEnd, double[] limits, double[] tuning, int outFd, long room, long[] result);
}
