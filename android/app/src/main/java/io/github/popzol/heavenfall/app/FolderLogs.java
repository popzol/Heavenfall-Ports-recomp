package io.github.popzol.heavenfall.app;

import android.content.Context;
import android.os.Environment;

import java.io.File;
import java.util.ArrayList;
import java.util.List;

import io.github.popzol.heavenfall.DumpScan;
import io.github.popzol.heavenfall.FolderLog;

/**
 * (B563) Writes the game folder's log ({@link FolderLog}) in the app's folder, which Share log takes: each look at the
 * folder (Home's, at the app's start and whenever what it finds changes; the game folder screen's), and what Play and
 * the game folder screen did with the files. Off the main thread, as the looks themselves.
 */
public final class FolderLogs {
    private static String last;   // this process's last look, without its time: the same look is not written again

    private FolderLogs() {
    }

    /** A look at the folder: where it is, the permission, and what the scan found and took. */
    public static synchronized void look(Context c, String who, boolean permission, File saved, DumpScan.Found found,
                                         String preferRegion) {
        List<String> lines = new ArrayList<>();
        lines.add("app " + appVersion(c) + ", access to the files: " + (permission ? "yes" : "no"));
        if (saved == null) {
            lines.add("folder: none chosen");
        } else {
            lines.add("folder: " + saved.getName() + " (" + storage(saved) + ")" + (saved.isDirectory() ? "" : ", NOT THERE"));
        }
        if (found != null && saved != null && saved.isDirectory()) lines.addAll(FolderLog.scanLines(found, preferRegion));
        String text = who + "\n" + String.join("\n", lines);
        if (text.equals(last)) return;
        last = text;
        FolderLog.append(file(c), who, lines, System.currentTimeMillis(), FolderLog.CAP);
    }

    /** Something done with the files (Play, the game folder screen's check), in a few lines. */
    public static synchronized void note(Context c, String title, List<String> lines) {
        FolderLog.append(file(c), title, lines, System.currentTimeMillis(), FolderLog.CAP);
    }

    /** The log's file in the app's folder. */
    public static File file(Context c) {
        return new File(Locations.home(c), FolderLog.FILE);
    }

    /** Where the folder is, by kind only (its path can name the player). */
    private static String storage(File folder) {
        File own = Environment.getExternalStorageDirectory();
        String path = folder.getAbsolutePath();
        if (own != null && path.startsWith(own.getAbsolutePath())) return "the phone's own storage";
        if (path.startsWith("/storage/")) return "another storage: an SD card or a USB drive";
        return "the app's or the system's storage";
    }

    private static String appVersion(Context c) {
        try {
            return c.getPackageManager().getPackageInfo(c.getPackageName(), 0).versionName;
        } catch (Exception e) {
            return "?";
        }
    }
}
