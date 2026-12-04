package io.github.popzol.heavenfall;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.util.Locale;

/**
 * Which save the installed mod plays on, and the mark of the move its update owes (Heavenfall's
 * docs/install/android_app.md, "The own save on the phone").
 *
 * <p>Heavenfall Beta's earlier sets played on MH4U's own save (the save archive 00126300 and the extdata 00001263),
 * with what MH4U lacks in sidecar files beside the cards; its later sets play on the edition's own extdata (0x69694 for
 * the USA game), whose id the set's exheader names (its storage info's extdata id, the u64 at 0x230: Heavenfall's
 * core/save/own_extdata.py own_exheader). The first update from the one to the other leaves a mark beside
 * installed.json; while it is there, the app moves the hunters into the own save (the native saves layer,
 * heavenfall/jni/hf_saves.h hf_saves_move) before the game starts, and removes the mark once the move is made or has
 * nothing to do. A fresh install, or an update between two sets of the same kind, makes no mark: hunters move only by the
 * player's Bring then.
 */
public final class OwnSave {
    /** The mark's file, beside installed.json. */
    public static final String MARK = "save_move.txt";
    /** The extdata id in an exheader (its storage info). */
    static final int EXTDATA_AT = 0x230;
    static final int EXHEADER_SIZE = 0x800;
    /** MH4U's own extdata ids (Europe, USA) and MH4G's: a set naming one of them plays on the game's own save. */
    static final long[] GAME_IDS = {0x1261L, 0x1263L, 0x11D7L};

    private OwnSave() {
    }

    /** The extdata id the exheader names, or -1 when there is no exheader (no mod installed) or it does not read. */
    public static long extdataId(File exheader) {
        if (exheader == null || exheader.length() != EXHEADER_SIZE) return -1;
        try (RandomAccessFile f = new RandomAccessFile(exheader, "r")) {
            byte[] b = new byte[8];
            f.seek(EXTDATA_AT);
            f.readFully(b);
            long id = 0;
            for (int i = 7; i >= 0; i--) id = (id << 8) | (b[i] & 0xffL);
            return id;
        } catch (IOException e) {
            return -1;
        }
    }

    /** The installed mod's extdata id (its folder's exheader.bin), or -1. */
    public static long modExtdataId(File modDir) {
        return extdataId(new File(modDir, "exheader.bin"));
    }

    /**
     * An id that is a Heavenfall edition's own extdata: its titles' unique ids, 0x69691 to 0x69696 (the full mod's and
     * Heavenfall Beta's, Europe, USA and MH4G: Heavenfall's core/save/files.py). Never another game's: a save folder can
     * be an emulator's whole SD card, with every game's extdata beside these.
     */
    public static boolean isOwn(long id) {
        return id >= 0x69691L && id <= 0x69696L;
    }

    /** The game an own id belongs to, as the save folders' title ids name it: Europe, USA or Japan (MH4G). */
    public static String region(long id) {
        long n = id - 0x69690L;
        return n == 1 || n == 3 ? SaveTransfer.EUR : n == 2 || n == 4 ? SaveTransfer.USA : SaveTransfer.JPN;
    }

    /** The id an extdata folder's name gives, when it is an own one; else -1. */
    public static long idOf(String folderName) {
        if (folderName == null || folderName.length() != 8) return -1;
        try {
            long id = Long.parseLong(folderName, 16);
            return isOwn(id) ? id : -1;
        } catch (NumberFormatException e) {
            return -1;
        }
    }

    /** The id's folder name under extdata/00000000, as the engine names it (eight upper-case hex digits). */
    public static String folder(long id) {
        return String.format(Locale.ROOT, "%08X", id);
    }

    public static File mark(File installedFile) {
        return new File(installedFile.getParentFile(), MARK);
    }

    /**
     * After the update replaced the mod: a mark when the mod before played on MH4U's save ({@code before}, one of the
     * game's ids) and the new one on its own ({@code after}). True when it made one.
     */
    public static boolean markIfMoving(File installedFile, long before, long after) throws IOException {
        boolean game = false;
        for (long id : GAME_IDS) game |= before == id;
        if (!game || !isOwn(after)) return false;
        File mark = mark(installedFile);
        try (FileOutputStream out = new FileOutputStream(mark)) {
            out.write(("own=" + folder(after) + "\n").getBytes(StandardCharsets.UTF_8));
            out.getFD().sync();
        }
        return true;
    }

    /** The own extdata id the mark names, or -1 when there is no mark (or it does not read). */
    public static long pending(File installedFile) {
        File mark = mark(installedFile);
        if (!mark.isFile()) return -1;
        try {
            String text = new String(java.nio.file.Files.readAllBytes(mark.toPath()), StandardCharsets.UTF_8).trim();
            if (!text.startsWith("own=")) return -1;
            long id = Long.parseLong(text.substring(4).trim(), 16);
            return isOwn(id) ? id : -1;
        } catch (IOException | NumberFormatException e) {
            return -1;
        }
    }

    /** The move is made, or has nothing left to do. */
    public static void clear(File installedFile) {
        //noinspection ResultOfMethodCallIgnored
        mark(installedFile).delete();
    }
}
