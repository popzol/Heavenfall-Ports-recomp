package io.github.popzol.heavenfall;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.List;
import java.util.Locale;

/**
 * (B563) The game folder's log: what the app found in the chosen folder and what it took, each time it looks (Home at
 * its start and when the folder's files change, the game folder screen, Play), so that Share log answers "which file
 * did the app read, and why did it say no" without asking the player for a listing. Every file of the folder's top
 * level is named with its size and, for a dump's extension, what the reader said of it; the subfolders that hold dumps
 * (never read) are named; the four choices close each look. No folder path (only its name), no save, nothing of the
 * player's but the files' names. The file keeps its newest entries within {@link #CAP} bytes.
 */
public final class FolderLog {
    /** The log's name, in the app's folder (Share log takes it). */
    public static final String FILE = "game_folder_log.txt";
    /** The most the file keeps: older entries go first. */
    public static final int CAP = 64 << 10;
    private static final String MARK = "----- ";

    private FolderLog() {
    }

    /** The lines of one look at the folder: its files, what each is, the subfolders with dumps and the four choices. */
    public static List<String> scanLines(DumpScan.Found found, String preferRegion) {
        List<String> out = new ArrayList<>();
        int dumps = 0;
        for (DumpScan.Seen s : found.seen) if (s.id != null) dumps++;
        out.add("files in the folder: " + found.seen.size() + " (with a dump's extension: " + dumps + ")");
        for (DumpScan.Seen s : found.seen) out.add("  " + s.name + "  " + s.size + " bytes  " + describe(s));
        if (!found.subfolders.isEmpty()) {
            out.add("subfolders with dumps (not read: only the folder's own files are): " + String.join(", ", found.subfolders));
        }
        out.add("taken: game " + choice(found.game, found.gameFile) + "; update " + choice(found.update, found.updateFile)
                + "; MH XX " + choice(found.xx, found.xxFile) + "; MH4G " + choice(found.mh4g, found.mh4gFile));
        out.add("region: " + (found.region == null ? "none known" : found.region)
                + (preferRegion == null ? "" : " (the installed mod's: " + preferRegion + ")"));
        return out;
    }

    private static String choice(HomeModel.Source s, File f) {
        return s + (f == null ? "" : " (" + f.getName() + ")");
    }

    /** What a file is, as the scan read it, and the source it counts as for its own kind. */
    static String describe(DumpScan.Seen s) {
        DumpIdentifier.Identity id = s.id;
        if (id == null) return "(not a dump's extension: not read)";
        if (id.kind == DumpIdentifier.Identity.Kind.NOT_A_DUMP) {
            return "not a game, update or MH XX" + (id.detail.isEmpty() ? "" : " (the reader: " + id.detail + ")");
        }
        StringBuilder b = new StringBuilder(id.kind.name().toLowerCase(Locale.ROOT)).append(' ')
                .append(id.region.name().toLowerCase(Locale.ROOT))
                .append(id.encrypted ? " encrypted" : " decrypted").append(id.whole ? " whole" : " CUT SHORT");
        if (id.kind == DumpIdentifier.Identity.Kind.UPDATE) {
            b.append(", code ").append(id.exefsSha256.isEmpty() ? "unknown" : id.exefsSha256.substring(0, Math.min(16, id.exefsSha256.length())));
            b.append(", TMD ").append(id.titleVersion < 0 ? "none" : version(id.titleVersion));
        }
        if (id.mh4g != HomeModel.Source.MISSING) b.append(" -> MH4G ").append(id.mh4g);
        else b.append(" -> ").append(DumpScan.sourceOf(id, id.kind));
        if (!id.detail.isEmpty()) b.append(" (the reader: ").append(id.detail).append(')');
        return b.toString();
    }

    /** A title version as the 3DS packs it (major 6 bits, minor 6, micro 4) in words: 1072 is "1.3.0". */
    static String version(int v) {
        return (v >> 10) + "." + ((v >> 4) & 0x3F) + "." + (v & 0xF);
    }

    /**
     * Adds an entry (its time and title, then its lines) at the end of {@code log}; the file keeps its newest entries
     * within {@code cap} bytes (an entry bigger than that alone is kept whole). A file that cannot be written is left.
     */
    public static void append(File log, String title, List<String> lines, long now, int cap) {
        StringBuilder entry = new StringBuilder(MARK)
                .append(new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.ROOT).format(new Date(now)))
                .append("  ").append(title).append('\n');
        for (String l : lines) entry.append(l).append('\n');
        try {
            String old = log.isFile() ? new String(Files.readAllBytes(log.toPath()), StandardCharsets.UTF_8) : "";
            String all = old + entry;
            byte[] bytes = all.getBytes(StandardCharsets.UTF_8);
            if (bytes.length > cap) {
                // the oldest entries go, whole: from the first entry mark that leaves the rest within the cap
                int from = all.length() - entry.length();
                int at = 0;
                while (at >= 0 && at < from && all.substring(at).getBytes(StandardCharsets.UTF_8).length > cap) {
                    at = all.indexOf("\n" + MARK, at + 1);
                    if (at >= 0) at++;
                }
                all = all.substring(at < 0 || at > from ? from : at);
                bytes = all.getBytes(StandardCharsets.UTF_8);
            }
            File parent = log.getParentFile();
            if (parent != null) parent.mkdirs();
            try (RandomAccessFile out = new RandomAccessFile(log, "rw")) {
                out.setLength(0);
                out.write(bytes);
            }
        } catch (IOException | RuntimeException e) {
            // (a log that cannot be written stops nothing)
        }
    }
}
