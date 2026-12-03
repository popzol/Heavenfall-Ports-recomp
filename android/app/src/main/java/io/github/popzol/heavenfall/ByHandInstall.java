package io.github.popzol.heavenfall;

import java.io.File;
import java.io.IOException;

/**
 * The app's own update when the phone does not let the app install itself (B367: HyperOS answers the silent session
 * "Permission denied" and, on the brands of the tuning's {@code self_install_by_hand_brands}, none is tried): the job
 * stops with {@link UpdateFailure#SELF_REFUSED} and Home offers the button Install the new version, which hands the
 * downloaded APK to Android's own installer with the player on the screen.
 *
 * <p>What the button needs is the job's resume note (the new app goes on with the job from it, as after the silent
 * install). The job keeps a copy beside {@code resume.json} when the install is refused, and the offer lasts while
 * that copy and the APK are there and the running app is still older than the APK. The button writes the resume note
 * from the copy; a cancel in Android's installer leaves the copy, so the button is offered again, and the resume
 * note it wrote is forgotten at the next start of Home ({@link JobState#left}), so nothing resumes by itself.
 */
public final class ByHandInstall {
    public static final String FILE = "install_by_hand.json";

    private ByHandInstall() {
    }

    /** The copy of the note, beside {@code resume.json}. */
    public static File file(JobPaths.Places places) {
        File dir = places.resumeFile.getAbsoluteFile().getParentFile();
        return new File(dir, FILE);
    }

    /** Keeps {@code note} for the button (the install of the app was refused). */
    public static void remember(JobPaths.Places places, Resume note) throws IOException {
        Records.write(file(places), note.toJson());
    }

    /** The kept note, or null when there is none or it is not one this app understands. */
    public static Resume read(JobPaths.Places places) {
        return Resume.tryParse(Records.read(file(places)));
    }

    /** Whether the button is offered: a kept note, the APK, and a running app older than the APK's. */
    public static boolean pending(JobPaths.Places places, File apk, String runningApp) {
        Resume note = read(places);
        return note != null && apk != null && apk.isFile() && Version.newer(note.appTarget, runningApp) == 1;
    }

    /**
     * What the button does before it hands the APK over: writes the job's resume note from the kept one. False (and
     * nothing written) when the offer is not pending.
     */
    public static boolean prepare(JobPaths.Places places, File apk, String runningApp) throws IOException {
        if (!pending(places, apk, runningApp)) return false;
        Records.write(places.resumeFile, read(places).toJson());
        return true;
    }

    /** Ends the offer (the job ended, was discarded or starts again). */
    public static void forget(JobPaths.Places places) {
        Records.delete(file(places));
    }
}
