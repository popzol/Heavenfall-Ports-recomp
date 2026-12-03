package io.github.popzol.heavenfall.app;

import io.github.popzol.heavenfall.ModBuilder;

/**
 * libheavenfall.so (heavenfall/jni): the patch set's applier. Every file is an open file descriptor the library reads
 * with pread and never closes; the mod is written under a folder path. The answers are the "key=value" text that
 * {@code Identity}, {@code SetInfo} and {@code ApplyResult} parse.
 */
public final class HeavenfallNative implements ModBuilder.Backend {
    static {
        System.loadLibrary("heavenfall");
    }

    private static native String nativeIdentify(int fd);

    private static native String nativeSetInfo(int fd);

    private static native String nativeApply(int setFd, int gameFd, int updateFd, int xxFd, int sharedFd, byte[] outDir,
                                             boolean verifySources, ModBuilder.ProgressSink sink);

    // heavenfall (A16): a variant's set (format 5) over the default set
    private static native String nativeApplyVariant(int setFd, int variantFd, int gameFd, int updateFd, int xxFd,
                                                     int sharedFd, byte[] outDir, boolean verifySources,
                                                     ModBuilder.ProgressSink sink);

    // the saves layer (heavenfall/jni/hf_saves.h): op 0 slots, 1 bring, 2 bring common, 3 export, 4 export common,
    // 5 undo, 6 the move after the update
    private static native String nativeSaves(int op, byte[] sdmc, byte[] title, int ownId, byte[] backups, byte[] state,
                                             int slot, boolean yes);

    public static final int SAVES_SLOTS = 0, SAVES_BRING = 1, SAVES_BRING_COMMON = 2, SAVES_EXPORT = 3,
            SAVES_EXPORT_COMMON = 4, SAVES_UNDO = 5, SAVES_MOVE = 6;

    /** One operation of the saves layer on the save under {@code sdmc}; its "key=value" answer (SavesText reads it). */
    public static String saves(int op, java.io.File sdmc, String title, long ownId, java.io.File backups,
                               java.io.File state, int slot, boolean yes) {
        java.nio.charset.Charset utf8 = java.nio.charset.StandardCharsets.UTF_8;
        return nativeSaves(op, sdmc.getAbsolutePath().getBytes(utf8), title.getBytes(utf8), (int) Math.max(0, ownId),
                backups.getAbsolutePath().getBytes(utf8), state.getAbsolutePath().getBytes(utf8), slot, yes);
    }

    @Override
    public String applyVariant(int setFd, int variantFd, int gameFd, int updateFd, int xxFd, int sharedFd, byte[] outDir,
                               boolean verifySources, ModBuilder.ProgressSink sink) {
        return nativeApplyVariant(setFd, variantFd, gameFd, updateFd, xxFd, sharedFd, outDir, verifySources, sink);
    }

    @Override
    public String identify(int fd) {
        return nativeIdentify(fd);
    }

    @Override
    public String setInfo(int fd) {
        return nativeSetInfo(fd);
    }

    @Override
    public String apply(int setFd, int gameFd, int updateFd, int xxFd, int sharedFd, byte[] outDir, boolean verifySources,
                        ModBuilder.ProgressSink sink) {
        return nativeApply(setFd, gameFd, updateFd, xxFd, sharedFd, outDir, verifySources, sink);
    }
}
