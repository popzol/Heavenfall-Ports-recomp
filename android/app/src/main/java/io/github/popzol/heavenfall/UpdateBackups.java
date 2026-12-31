package io.github.popzol.heavenfall;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.text.SimpleDateFormat;
import java.util.Arrays;
import java.util.Date;
import java.util.Locale;
import java.util.function.BooleanSupplier;

/**
 * The copy of the save an update keeps (a {@link SaveBackup}), in {@code save_backups/update/}: one folder named
 * {@code <date>_mod-<version>_app-<version>} (the versions the update replaces), the save as the import's copies keep
 * it ({@code <title>/data}, {@code <title>/extdata}, ...), and {@link #MARKER}, written last, which says the copy is
 * whole and which folder it marks.
 *
 * <p>A copy with unique files stays. {@link #POINTER} names the folder the last update made; the next update makes its own
 * copy first and removes that one afterwards, and only when it is still that folder with its marker intact (a folder
 * the player renamed or moved, or whose marker is gone, is theirs and stays). A copy that cannot be made leaves the
 * previous one as it was and the update stops. Nothing else is read or removed: not the import's copies
 * ({@code save_backups/<date>-import}), not a folder the player put in here.
 */
public final class UpdateBackups implements SaveBackup {
    /** The marker's file name; its first line is {@link #MAGIC} and one of the others {@code folder=<the folder's name>}. */
    public static final String MARKER = ".heavenfall-update-backup";
    public static final String MAGIC = "heavenfall-update-backup 1";
    /** The file that names the folder of the last copy. */
    public static final String POINTER = "latest.txt";
    private static final String PARTIAL = ".partial";

    /** The phone's side: copies the save the game uses into a folder. */
    public interface Source {
        /** Copies the save into {@code folder}; false (and nothing written) when there is no save to keep. */
        boolean copyInto(File folder) throws IOException;
    }

    private final File dir;
    private final Source source;
    private final BooleanSupplier sound;

    public UpdateBackups(File dir, Source source, BooleanSupplier sound) {
        this.dir = dir;
        this.source = source;
        this.sound = sound;
    }

    @Override
    public void beforeUpdate(String modVersion, String appVersion) throws UpdateException {
        try {
            make(modVersion, appVersion, System.currentTimeMillis());
        } catch (IOException | RuntimeException e) {
            throw new UpdateException(UpdateFailure.BACKUP_FAILED, String.valueOf(e.getMessage()), e);
        }
    }

    /**
     * Makes the copy and removes the previous one; the new folder, or null when there is no save. An IOException leaves
     * the previous copy as it was and no half copy.
     */
    public File make(String modVersion, String appVersion, long timeMs) throws IOException {
        File previous = expected();
        if (!dir.isDirectory() && !dir.mkdirs() && !dir.isDirectory()) throw new IOException("no folder " + dir);
        File partial = Files.createTempDirectory(Files.createDirectories(dir.toPath()), PARTIAL).toFile();
        boolean any;
        try {
            any = source.copyInto(partial);
        } catch (IOException | RuntimeException e) {
            deleteTree(partial);
            throw e;
        }
        if (!any) {
            deleteTree(partial);
            return null;
        }
        String base = new SimpleDateFormat("yyyy-MM-dd_HH-mm-ss", Locale.US).format(new Date(timeMs))
                + "_mod-" + clean(modVersion) + "_app-" + clean(appVersion);
        String name = base;
        for (int n = 2; new File(dir, name).exists(); n++) name = base + "-" + n;
        File made = new File(dir, name);
        try {
            Records.write(new File(partial, MARKER), MAGIC + "\nfolder=" + name + "\nmod=" + modVersion + "\napp="
                    + appVersion + "\ntime=" + timeMs + "\n");
            if (!partial.renameTo(made)) throw new IOException("couldn't name " + made);
            try {
                Records.write(new File(dir, POINTER), name);
            } catch (IOException e) {
                deleteTree(made);
                throw e;
            }
        } catch (IOException e) {
            deleteTree(partial);
            throw e;
        }
        if (previous != null && !previous.equals(made) && sound.getAsBoolean() && covers(made,previous)) deleteTree(previous);
        return made;
    }

    /** The folder of the last copy when it is still there under its name with its marker intact, else null. */
    public File expected() {
        String text = Records.read(new File(dir, POINTER));
        if (text == null) return null;
        String name = text.trim();
        if (name.isEmpty() || name.startsWith(".") || name.indexOf('/') >= 0 || name.indexOf('\\') >= 0) return null;
        File folder = new File(dir, name);
        try {
            if (!folder.isDirectory() || Files.isSymbolicLink(folder.toPath())
                    || !dir.getCanonicalFile().equals(folder.getCanonicalFile().getParentFile())) return null;
        } catch (IOException e) {
            return null;
        }
        String marker = Records.read(new File(folder, MARKER));
        if (marker == null) return null;
        String[] lines = marker.split("\n");
        boolean magic = lines.length > 0 && lines[0].trim().equals(MAGIC), named = false;
        for (String line : lines) named |= line.trim().equals("folder=" + name);
        return magic && named ? folder : null;
    }

    /** A version as a part of a folder's name: no separators, nothing the file system reads as a path. */
    static String clean(String version) {
        String v = version == null ? "" : version.replaceAll("[^A-Za-z0-9._-]+", "_");
        return v.isEmpty() ? "unknown" : v;
    }

    /** Retain copies with extra files, including anything added by hand after publication. */
    public static boolean covers(File newer, File old) {
        if (Files.isSymbolicLink(old.toPath()) || Files.isSymbolicLink(newer.toPath())) return false;
        // The same archive number can hold a different hunter or an unfinished replacement.
        if (old.isFile() && old.getName().matches("hfkeep[123]([0-5][0-9]|6[0-3])")) {
            try {
                return newer.isFile() && old.length() <= 0xe000 && newer.length() == old.length()
                        && Arrays.equals(Files.readAllBytes(old.toPath()), Files.readAllBytes(newer.toPath()));
            } catch (IOException e) {
                return false;
            }
        }
        if (old.isFile()) return newer.isFile() && (old.length()==0 || newer.length()>0);
        File[] children = old.listFiles();
        if (children==null || !newer.isDirectory()) return false;
        for (File child : children) if (!covers(new File(newer,child.getName()),child)) return false;
        return true;
    }

    /** Removes a folder with what is in it; a link is removed itself, never followed. */
    static void deleteTree(File file) {
        if (!Files.isSymbolicLink(file.toPath())) {
            File[] children = file.listFiles();
            if (children != null) for (File child : children) deleteTree(child);
        }
        file.delete();
    }
}
