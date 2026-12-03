package io.github.popzol.heavenfall;

import java.io.File;
import java.io.IOException;

/**
 * Which file the app's content provider hands to Android's installer (B367, Install the new version): the job's
 * downloads folder is the only one shown, and only an APK right in it, by its plain name; a path, a name that leaves
 * the folder and a link out of it are no file.
 */
public final class ApkProviderRules {
    private ApkProviderRules() {
    }

    /** The APK named {@code name} in {@code downloads} (canonical), or null. */
    public static File resolve(File downloads, String name) {
        if (downloads == null || name == null || name.isEmpty() || !name.endsWith(".apk")
                || name.indexOf('/') >= 0 || name.indexOf('\\') >= 0 || name.equals(".") || name.equals("..")) {
            return null;
        }
        try {
            File folder = downloads.getCanonicalFile();
            File file = new File(folder, name).getCanonicalFile();
            return file.isFile() && folder.equals(file.getParentFile()) ? file : null;
        } catch (IOException | RuntimeException e) {
            return null;
        }
    }
}
