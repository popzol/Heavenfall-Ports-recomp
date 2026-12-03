package io.github.popzol.heavenfall;

import java.io.File;
import java.util.regex.Pattern;

/**
 * The save import's rules that are not its screen (com.mh4u.port.SaveActivity): which game a save may go into, and the
 * copy Undo the import gives back.
 *
 * <p>MH4U's European and USA saves are the same game's files: either goes into the other's places (B210: the app plays
 * the USA game only, and the import refused every European save). The Japanese game (Monster Hunter 4G) is another one.
 *
 * <p>An import keeps the save it replaces in {@code save_backups/<date>-import} (SaveFolder.backup); Undo the import
 * brings the newest such copy back as an import of its own, and marks it {@link #RESTORED} so it is not offered again.
 * The save Undo replaces is kept as {@code <date>-undo}, which Undo never offers.
 */
public final class SaveTransfer {
    /** The save folders' title ids (the low half): USA, Europe, Japan. */
    public static final String USA = "00126300", EUR = "00126100", JPN = "0011d700";
    /** The mark in an import's copy that Undo the import has given it back. */
    public static final String RESTORED = "restored";
    /** The staged import's mark that it is an undo (save_import/undo): the save it replaces is kept as an undo's. */
    public static final String UNDO_MARK = "undo";
    private static final Pattern IMPORT_COPY = Pattern.compile("\\d{4}-\\d{2}-\\d{2}_\\d{2}-\\d{2}-\\d{2}-import(-\\d+)?");

    private SaveTransfer() {
    }

    /** A save whose place names {@code saveTitle} (null: it names none) may go into the game {@code gameTitle}. */
    public static boolean takes(String saveTitle, String gameTitle) {
        if (saveTitle == null || saveTitle.equals(gameTitle)) return true;
        return !japanese(saveTitle) && !japanese(gameTitle);
    }

    public static boolean japanese(String title) {
        return JPN.equals(title);
    }

    /** The newest import's copy not given back yet that holds a save, or null. */
    public static File undoCopy(File backups) {
        File[] kids = backups == null ? null : backups.listFiles(File::isDirectory);
        if (kids == null) return null;
        File best = null;
        for (File k : kids) {
            if (!IMPORT_COPY.matcher(k.getName()).matches() || new File(k, RESTORED).exists() || !holdsSave(k)) continue;
            if (best == null || order(k.getName()).compareTo(order(best.getName())) > 0) best = k;
        }
        return best;
    }

    /** What a copy of the save replaced is named after: an undo's, or an import's. */
    public static String backupKind(boolean undo) {
        return undo ? "undo" : "import";
    }

    // (a copy's name in time order: "-import-2" was made after "-import" in the same second)
    private static String order(String name) {
        int dash = name.indexOf("-import");
        String tail = name.substring(dash + "-import".length());
        int n = tail.isEmpty() ? 1 : Integer.parseInt(tail.substring(1));
        return name.substring(0, dash) + String.format(java.util.Locale.ROOT, "%06d", n);
    }

    private static boolean holdsSave(File copy) {
        for (String t : new String[] {USA, EUR})
            if (new File(copy, t + "/data/system").isFile()) return true;
        // the edition's own save (com.mh4u.port.SaveFolder.OWN: <copy>/own/<id>/user)
        File[] owns = new File(copy, "own").listFiles(File::isDirectory);
        if (owns != null)
            for (File own : owns) if (OwnSave.idOf(own.getName()) > 0 && new File(own, "user/system").isFile()) return true;
        return false;
    }
}
