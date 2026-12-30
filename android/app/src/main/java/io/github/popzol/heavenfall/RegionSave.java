package io.github.popzol.heavenfall;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.time.Instant;
import java.time.ZoneId;
import java.time.format.DateTimeFormatter;
import java.util.function.LongSupplier;

/**
 * What happens to the save when the game in the folder changes region (the American game's 1.3.0 update to the European
 * game's 1.1.0 update, or back): the rule the PC program has too.
 *
 * <p>Let {@code old} be the region {@code installed.json} names and {@code new} the region of the game now in the
 * folder. The save of a game is its save data ({@code title/00040000/<00126300 or 00126100>/data/00000001}, with its
 * {@code .metadata}) and its extra data ({@code extdata/00000000/<00001263 or 00001261>}).
 * <ol>
 * <li>{@code old} has no save with hunters ({@code user1}, {@code user2} or {@code user3} with bytes): nothing to do.
 * <li>{@code new} has none either: both regions' save and extra data folders, whatever is there, are copied to
 *     {@code save_backups/region/<yyyy-mm-dd_hh-mm-ss>/} keeping their paths; only then {@code old}'s save and extra data
 *     move to {@code new}'s place ({@link Outcome#MOVED}). The player is told once ({@link #noticeKey}).
 * <li>Both have: nothing moves; the player is told that each game keeps its own save ({@link Outcome#EACH_KEEPS_OWN}).
 * </ol>
 * A save is never deleted without its copy, no other title's file is touched and no save file's bytes change (the saves
 * of both regions share a format). Without Android: the folders come in from outside.
 */
public class RegionSave {
    /** A note about an earlier move was just answered: this update stops, the next one moves the save. */
    public static final class Again extends IOException { }

    /** The folder inside the backups' folder, and the notice's file name beside the installed record. */
    public static final String BACKUP_DIR = "region";
    public static final String NOTICE_FILE = "region_notice.txt";

    private static final String ZEROS = "00000000000000000000000000000000";
    private static final String[] USER_FILES = {"user1", "user2", "user3"};
    private static final DateTimeFormatter STAMP = DateTimeFormatter.ofPattern("yyyy-MM-dd_HH-mm-ss");

    /** What the rule did. */
    public enum Outcome { NOTHING, MOVED, EACH_KEEPS_OWN }

    /** The outcome, with the regions it was about and the one line for the log. */
    public static final class Result {
        public final Outcome outcome;
        public final String from, to;
        /** The backup folder made ({@link Outcome#MOVED}), else null. */
        public final File backup;

        Result(Outcome outcome, String from, String to, File backup) {
            this.outcome = outcome;
            this.from = from;
            this.to = to;
            this.backup = backup;
        }

        public String logLine() {
            switch (outcome) {
                case MOVED:
                    return "region save: the save moved from the " + from + " game to the " + to + " game (copy in " + backup + ")";
                case EACH_KEEPS_OWN:
                    return "region save: both games have a save with hunters, nothing moved";
                default:
                    return "region save: nothing to move (the " + from + " game has no save with hunters)";
            }
        }
    }

    private final File root;
    private final File backups;
    private final LongSupplier clock;

    /**
     * @param root    the folder that holds {@code sdmc/} (the save's, which the player may have chosen)
     * @param backups the app's own backups folder ({@code save_backups}); the copy goes in its {@code region/} folder
     * @param clock   the time in milliseconds, for the copy's name
     */
    public RegionSave(File root, File backups, LongSupplier clock) {
        this.root = root;
        this.backups = backups;
        this.clock = clock;
    }

    public RegionSave(File root, File backups) {
        this(root, backups, System::currentTimeMillis);
    }

    /** Applies the rule for a game that changed from {@code oldRegion} to {@code newRegion}. */
    public Result move(String oldRegion, String newRegion) throws IOException {
        if (!Regions.isKnown(oldRegion) || !Regions.isKnown(newRegion)) throw new IllegalArgumentException("region");
        if (oldRegion.equals(newRegion) || !hasHunters(oldRegion)) return new Result(Outcome.NOTHING, oldRegion, newRegion, null);
        if (hasHunters(newRegion)) return new Result(Outcome.EACH_KEEPS_OWN, oldRegion, newRegion, null);
        File copy = backUp();
        // whole folders renamed, each only while the old game still has it (what a run cut short already took stays in the
        // new place); the extdata first and the save's folder last, so that until the last step the old game keeps its
        // hunters and the next run finishes the move; what is in the new places is set aside (the copy has it) and goes
        // only at the end; a step that fails puts back every one before it (Heavenfall's docs/bugs.md B509; the PC
        // program's save_move_for_region)
        java.util.List<File[]> aside = new java.util.ArrayList<>(), moved = new java.util.ArrayList<>();
        try {
            relocate(extdata(oldRegion), extdata(newRegion), aside, moved);
            relocate(meta(oldRegion), meta(newRegion), aside, moved);
            relocate(data(oldRegion), data(newRegion), aside, moved);
        } catch (IOException e) {
            boolean back = true;
            for (int i = moved.size() - 1; i >= 0; i--) back &= moved.get(i)[1].renameTo(moved.get(i)[0]);
            for (int i = aside.size() - 1; i >= 0; i--) back &= aside.get(i)[1].renameTo(aside.get(i)[0]);
            throw new IOException("the save was not moved (" + e.getMessage() + "): "
                    + (back ? "everything put back" : "NOT everything could be put back") + ", the copy in " + copy, e);
        }
        for (File[] a : aside) UpdateBackups.deleteTree(a[1]);
        return new Result(Outcome.MOVED, oldRegion, newRegion, copy);
    }

    /** {@code from} renamed to {@code to} when {@code from} is there, what {@code to} held set aside first. */
    private static void relocate(File from, File to, java.util.List<File[]> aside, java.util.List<File[]> moved) throws IOException {
        if (!from.exists()) return;
        if (to.exists()) {
            File away = new File(to.getParentFile(), to.getName() + ".region-replaced");
            for (int n = 2; away.exists(); n++) away = new File(to.getParentFile(), to.getName() + ".region-replaced-" + n);
            if (!to.renameTo(away)) throw new IOException("couldn't set aside " + to);
            aside.add(new File[] {to, away});
        }
        File parent = to.getParentFile();
        if (parent != null && !parent.isDirectory() && !parent.mkdirs()) throw new IOException("no folder " + parent);
        if (!from.renameTo(to)) throw new IOException("couldn't move " + from);
        moved.add(new File[] {from, to});
    }

    /**
     * The other MH4U region's save in this save folder when it has a hunter, else null. A change of region leaves it
     * there when both games had hunters ({@link Outcome#EACH_KEEPS_OWN}), and the notice sends the player to Import save
     * for it: it is not the save the game uses (Heavenfall's docs/bugs.md B507; the PC program's OwnOtherSave).
     */
    public File otherSave(String region) {
        if (!Regions.isKnown(region)) return null;
        String other = Regions.EUR.equals(region) ? Regions.USA : Regions.EUR;
        return hasHunters(other) ? data(other) : null;
    }

    /** The region's save has a hunter: {@code user1}, {@code user2} or {@code user3} with bytes. */
    public boolean hasHunters(String region) {
        for (String name : USER_FILES) {
            File f = new File(data(region), name);
            if (f.isFile() && f.length() > 0) return true;
        }
        return false;
    }

    // ---- the notice

    /** The string resource of the notice a result calls for, or null when it calls for none. */
    public static String noticeKey(Result result) {
        switch (result.outcome) {
            case MOVED:
                return Regions.EUR.equals(result.to) ? "hf_note_save_moved_eur" : "hf_note_save_moved_usa";
            case EACH_KEEPS_OWN:
                return "hf_note_save_each_own";
            default:
                return null;
        }
    }

    /** Whether {@code key} is one the notice file may name. */
    public static boolean isNoticeKey(String key) {
        return "hf_note_save_moved_eur".equals(key) || "hf_note_save_moved_usa".equals(key)
                || "hf_note_save_each_own".equals(key);
    }

    // ---- the places

    private File sdmc() {
        return new File(root, "sdmc/Nintendo 3DS/" + ZEROS + "/" + ZEROS);
    }

    private File titleDir(String region) {
        return new File(sdmc(), "title/00040000/" + Regions.saveTitleOf(region));
    }

    private File data(String region) {
        return new File(titleDir(region), "data/00000001");
    }

    private File meta(String region) {
        return new File(titleDir(region), "data/00000001.metadata");
    }

    private File extdata(String region) {
        return new File(sdmc(), "extdata/00000000/" + Regions.extdataOf(region));
    }

    // ---- the copy

    /** Both regions' save-data and extra-data folders, whatever is there, into {@code save_backups/region/<stamp>/}. */
    private File backUp() throws IOException {
        File dir = new File(backups, BACKUP_DIR);
        String stamp = STAMP.format(Instant.ofEpochMilli(clock.getAsLong()).atZone(ZoneId.systemDefault()));
        File made = new File(dir, stamp);
        for (int n = 2; made.exists(); n++) made = new File(dir, stamp + "-" + n);
        File partial = Files.createTempDirectory(Files.createDirectories(dir.toPath()), ".partial-").toFile();
        for (String region : new String[] {Regions.USA, Regions.EUR}) {
            copyTree(new File(titleDir(region), "data"), new File(partial, relative(new File(titleDir(region), "data"))));
            copyTree(extdata(region), new File(partial, relative(extdata(region))));
        }
        if (!partial.renameTo(made)) throw new IOException("couldn't name " + made);
        return made;
    }

    private String relative(File inside) {
        return root.toPath().relativize(inside.toPath()).toString();
    }

    private static void copyTree(File from, File to) throws IOException {
        if (from.isDirectory()) {
            if (!to.isDirectory() && !to.mkdirs()) throw new IOException("no folder " + to);
            File[] children = from.listFiles();
            if (children != null) for (File child : children) copyTree(child, new File(to, child.getName()));
        } else if (from.isFile()) {
            File parent = to.getParentFile();
            if (parent != null && !parent.isDirectory() && !parent.mkdirs()) throw new IOException("no folder " + parent);
            Files.copy(from.toPath(), to.toPath(), StandardCopyOption.REPLACE_EXISTING);
        }
    }
}
