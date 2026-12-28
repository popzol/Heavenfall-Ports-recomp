package com.mh4u.port;

import android.content.Context;
import android.os.Environment;
import android.util.Log;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * The port's visible folder (v11, E8: "where are the builder's tools?", and E7's backups): a folder the player can see
 * and open with any file manager, as Android/data can't be opened on most phones. Documents/MH4UHeavenfall by default,
 * or one the player chooses, kept in public_folder.txt in the app's folder.
 *   tools/    the builder's downloads (Python's and Zig's archives, as downloaded and checked: BuilderTools): a build after
 *             Delete the tools, a reinstall or another phone's copy of the folder takes them from here, not the internet
 *   logs/     copies of the app's logs (the game's sessions, the builder's runs, a crash): copied at each start and as a
 *             build ends
 *   backups/  the save's backups (SaveBackup): at the first start after an update, and each day while the save is in the
 *             app's own folder (an uninstall deletes that one)
 * The tools themselves run from the app's private folder (Android runs no program from shared storage): only their
 * archives are kept here. Only with access to all files (Android 11 and later) or the storage permission (10 and below):
 * without it, null, and everything stays in the app's folder as before. The same class as MHGU, MHXX and MH3U for
 * Android's, each with its own name.
 */
final class PublicFolder {
    private static final String TAG = "MH4U";
    // heavenfall (B487): isolated from upstream's Documents/MH4U so saves, backups and logs never mix
    private static final String NAME = "MH4UHeavenfall";
    private static final String TEST_NAME = NAME + "Test";
    private static final String CHOSEN = "public_folder.txt";

    private PublicFolder() {}

    /** A test install must never prune the player's backups, even if both picked the same folder. */
    static File location(String packageName, File documents, File chosen) {
        if (!packageName.endsWith(".test")) return chosen == null ? new File(documents, NAME) : chosen;
        if (chosen == null || chosen.equals(new File(documents, NAME))) return new File(documents, TEST_NAME);
        return new File(chosen, TEST_NAME);
    }

    /** The folder the player chose (public_folder.txt), or null for the default. */
    static File chosen(Context c) {
        String p = AppHome.read(new File(AppHome.home(c), CHOSEN));
        return p.isEmpty() ? null : new File(p);
    }

    /** Keeps `dir` as the folder (null: the default again); false when it can't be written there. */
    static boolean choose(Context c, File dir) {
        if (dir != null && !(dir.isDirectory() || dir.mkdirs()) || dir != null && !dir.canWrite()) return false;
        return AppHome.writeText(new File(AppHome.home(c), CHOSEN), dir == null ? "" : dir.getAbsolutePath());
    }

    /** The folder, made when missing; null without access to it (the app's folder is used instead, as before). */
    static File dir(Context c) {
        if (!SaveFolder.hasAccess(c)) return null;
        File d = location(c.getPackageName(), Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOCUMENTS),
                chosen(c));
        if (!d.isDirectory() && !d.mkdirs()) {
            Log.w(TAG, "visible folder: can't make " + d);
            return null;
        }
        return d.canWrite() ? d : null;
    }

    /** The folder's place as the player reads it, or the default offered in the folder picker. */
    static String shown(Context c, boolean useDefault) {
        File documents = Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOCUMENTS);
        File d = location(c.getPackageName(), documents, useDefault ? null : chosen(c));
        return documents.equals(d.getParentFile()) ? Environment.DIRECTORY_DOCUMENTS + "/" + d.getName() : d.getAbsolutePath();
    }

    static String shown(Context c) { return shown(c, false); }

    private static File sub(Context c, String name) {
        File d = dir(c);
        if (d == null) return null;
        File s = new File(d, name);
        return s.isDirectory() || s.mkdirs() ? s : null;
    }
    static File tools(Context c) { return sub(c, "tools"); }
    static File logs(Context c) { return sub(c, "logs"); }
    static File backups(Context c) { return sub(c, "backups"); }

    /** The app's logs copied into logs/ (each as it is now; a missing one is left out). */
    static void copyLogs(Context c) {
        File to = logs(c);
        if (to == null) return;
        File home = AppHome.home(c);
        for (String name : new String[] {"log.txt", "log_prev.txt", "log_prev2.txt", "builder_log.txt", "builder_log_prev.txt",
                                         Diag.CRASH_FILE}) {
            File f = new File(home, name);
            if (!f.isFile()) continue;
            try {
                copy(f, new File(to, name));
            } catch (IOException e) {
                Log.w(TAG, "visible folder: " + name + ": " + e);
            }
        }
    }

    /** One file to another (a temporary file renamed over it: a cut never leaves half a file). */
    static void copy(File from, File to) throws IOException {
        File tmp = new File(to.getPath() + ".part");
        try (InputStream in = new FileInputStream(from); OutputStream out = new FileOutputStream(tmp)) {
            byte[] buf = new byte[1 << 16];
            for (int n; (n = in.read(buf)) > 0; ) out.write(buf, 0, n);
        }
        if (to.exists() && !to.delete() || !tmp.renameTo(to)) {
            tmp.delete();
            throw new IOException("can't put " + to);
        }
        to.setLastModified(from.lastModified());
    }
}
