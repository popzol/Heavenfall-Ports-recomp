package io.github.popzol.heavenfall;

import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

/**
 * What "Update to X" costs the player, said on Home before it starts: the download's size, whether the game's code is
 * built again (none of it, part of it, all of it from zero) and whether the app is replaced; with the reasons to skip the
 * update when it is heavy. Pure: from what the update check found and what is installed, nothing is downloaded for it.
 *
 * <p>How the build is known before downloading. An app release carries a small build file ({@link BuildInfo}): the id of the
 * tools it builds with and the objects' key. The installed library's id and key were recorded when it was built
 * ({@link Installed#libraryId}, {@link Installed#libraryKey}). The same id: nothing to build for the app's sake. Another
 * id with the same key: the units that changed (a part). Another key (both known): every unit from zero. A release
 * without the file (1.0.0, 1.0.1) or an installed library without a key counts as a part: nothing says it is more. A mod
 * release changes the game's code only when its mod-code digest differs from the installed one: a different digest is a
 * part, the same none; while the digest is not known (it is in the set, which is downloaded later) the build "may" be a
 * part. A library that is not good is built whatever is skipped: from zero when the phone keeps no objects, or the new
 * app's objects differ from the installed ones; else a part.
 */
public final class UpdateCost {
    public enum Build { NONE, PART, MAYBE_PART, ALL }

    /** Bytes to download (the app, the set and the shared file as they are on offer); 0 when none or not known. */
    public final long downloadBytes;
    public final boolean replacesApp;
    public final Build build;
    /** About how long a build from zero takes on this phone (only with {@link Build#ALL}). */
    public final long minutes;
    /** The download is over the tuning's size. */
    public final boolean bigDownload;
    private final long bigMb;

    private UpdateCost(long downloadBytes, boolean replacesApp, Build build, long minutes, long bigMb) {
        this.downloadBytes = downloadBytes;
        this.replacesApp = replacesApp;
        this.build = build;
        this.minutes = minutes;
        this.bigMb = bigMb;
        this.bigDownload = downloadBytes > bigMb * (1L << 20);
    }

    /** Whether the update is a heavy one: a reason to skip it is given. */
    public boolean heavy() {
        return build == Build.ALL || bigDownload;
    }

    /** The cost, one line each: the download, the build, the app. */
    public List<Text> lines() {
        List<Text> list = new ArrayList<>();
        if (downloadBytes > 0) list.add(new Text("hf_cost_download", megabytes(downloadBytes)));
        switch (build) {
            case NONE:
                list.add(new Text("hf_cost_build_none"));
                break;
            case PART:
                list.add(new Text("hf_cost_build_part"));
                break;
            case MAYBE_PART:
                list.add(new Text("hf_cost_build_maybe"));
                break;
            default:
                list.add(new Text("hf_cost_build_all", String.valueOf(minutes)));
                break;
        }
        if (replacesApp) list.add(new Text("hf_cost_app"));
        return Collections.unmodifiableList(list);
    }

    /** Why to skip this update; empty unless it is heavy. */
    public List<Text> reasons() {
        List<Text> list = new ArrayList<>();
        if (build == Build.ALL) list.add(new Text("hf_skip_reason_all", String.valueOf(minutes)));
        if (bigDownload) list.add(new Text("hf_skip_reason_big", megabytes(downloadBytes)));
        return Collections.unmodifiableList(list);
    }

    private static String megabytes(long bytes) {
        return String.valueOf((bytes + (1L << 20) - 1) >> 20);
    }

    /**
     * (A16) The cost of "Apply your Heavenfall options": the installed mod's default set and the variant's (the default
     * only, going back to it) and the shared file, and a part of the game's code built again (a HUD size changes a few
     * of its units, Single Screen off most of its menus'); from zero only when the library is not good and the phone keeps
     * no objects. The app is not replaced.
     */
    static UpdateCost ofVariant(HomeModel.Input in, Installed installed, String variant, boolean libraryBad, Tuning tuning) {
        long bytes = 0;
        long set = installed.withXx ? in.setXxBytes : in.setBytes;
        if (set > 0) bytes += set;
        java.util.Map<String, Long> sizes = installed.withXx ? in.variantXxBytes : in.variantBytes;
        Long extra = variant.isEmpty() || sizes == null ? null : sizes.get(variant);
        if (extra != null && extra > 0) bytes += extra;
        if (in.sharedBytes > 0) bytes += in.sharedBytes;
        Build build = libraryBad && in.objectCacheBytes <= 0 ? Build.ALL : Build.PART;
        long seconds = installed.fullBuildSeconds > 0 ? installed.fullBuildSeconds : tuning.buildSeconds;
        return new UpdateCost(bytes, false, build, Math.max(1, (seconds + 59) / 60), tuning.bigDownloadMb);
    }

    /**
     * The cost of an update from {@code in} (what the check found: sizes, the app's build file, the mod's code digest when
     * known) and {@code installed}. {@code appNewer}, {@code modNewer} and {@code xxCame} are the parts on offer;
     * {@code libraryBad} that the library is not good (it is built whatever the update is).
     */
    static UpdateCost of(HomeModel.Input in, Installed installed, boolean appNewer, boolean modNewer, boolean xxCame,
                         boolean libraryBad, Tuning tuning) {
        boolean withXx = installed.withXx || xxCame;
        long bytes = 0;
        if (appNewer && in.appBytes > 0) bytes += in.appBytes;
        if (modNewer || xxCame) {
            long set = withXx ? in.setXxBytes : in.setBytes;
            if (set > 0) bytes += set;
            if (in.sharedBytes > 0) bytes += in.sharedBytes;
        }
        Build build = buildOf(in, installed, appNewer, modNewer || xxCame, libraryBad);
        long seconds = installed.fullBuildSeconds > 0 ? installed.fullBuildSeconds : tuning.buildSeconds;
        long minutes = Math.max(1, (seconds + 59) / 60);
        return new UpdateCost(bytes, appNewer, build, minutes, tuning.bigDownloadMb);
    }

    private static Build buildOf(HomeModel.Input in, Installed installed, boolean appNewer, boolean modOffered,
                                 boolean libraryBad) {
        BuildInfo info = appNewer ? in.latestAppBuild : null;
        boolean keysDiffer = info != null && !installed.libraryKey.isEmpty() && !info.objectsKey.equals(installed.libraryKey);
        if (libraryBad) {
            // built whatever is skipped: the phone's objects serve it unless there are none, or the new app compiles otherwise
            if (keysDiffer || in.objectCacheBytes <= 0) return Build.ALL;
            return Build.PART;
        }
        if (appNewer) {
            if (info == null) return Build.PART;   // a release that says nothing counts as a part
            if (!info.libraryId.equals(installed.libraryId)) return keysDiffer ? Build.ALL : Build.PART;
        }
        if (modOffered) {
            if (in.latestModCodeSha256 == null) return Build.MAYBE_PART;
            return in.latestModCodeSha256.equals(installed.modCodeSha256) ? Build.NONE : Build.PART;
        }
        return Build.NONE;
    }
}
