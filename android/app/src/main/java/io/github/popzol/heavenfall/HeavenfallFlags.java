package io.github.popzol.heavenfall;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;

/**
 * The two small files the game reads at its start, in its extra data ({@code .../extdata/00000000/<00001263 or
 * 00001261>/user/}), from the options: {@code hfcheat} (Cheats allowed) and {@code hfoption} (the bits of what is turned
 * off: bit 0 Layered Gear, bit 1 Jukebox). 16 bytes each: a magic, then three little-endian words (version 1, the
 * value, 0). A file is written only when the folder {@code user/} is there (the game has made its extra data; before
 * that the game finds nothing and everything it asks for is off), in place or made, never deleted: a missing, short or
 * foreign file means Cheats off and nothing turned off.
 */
public final class HeavenfallFlags {
    public static final String CHEAT_FILE = "hfcheat";
    public static final String OPTION_FILE = "hfoption";
    public static final int SIZE = 16;
    /** The off bits of {@code hfoption}. */
    public static final int OFF_LAYERED_GEAR = 1, OFF_JUKEBOX = 2;
    /** The game's extra data folders: the American game's and the European game's. */
    public static final String[] EXTDATA_IDS = {"00001263", "00001261"};

    private HeavenfallFlags() {
    }

    /** {@code hfcheat}: "HFCH", 1, allowed (1 or 0), 0. */
    public static byte[] cheatBytes(boolean allowed) {
        return bytes("HFCH", allowed ? 1 : 0);
    }

    /** {@code hfoption}: "HFOP", 1, the bits turned off, 0. */
    public static byte[] optionBytes(boolean layeredGear, boolean jukebox) {
        return bytes("HFOP", (layeredGear ? 0 : OFF_LAYERED_GEAR) | (jukebox ? 0 : OFF_JUKEBOX));
    }

    private static byte[] bytes(String magic, int word) {
        byte[] out = new byte[SIZE];
        for (int i = 0; i < 4; i++) out[i] = (byte) magic.charAt(i);
        out[4] = 1;            // the version, a little-endian word
        out[8] = (byte) word;  // the value
        return out;
    }

    /**
     * Writes both files into every {@code user/} folder of {@code extdataRoot} (the folder that holds the
     * {@code 00001263} and {@code 00001261} folders); returns how many folders were written whole. A folder that is not
     * there is skipped, a file that cannot be written is left as it is (the game then reads what it had).
     */
    public static int write(File extdataRoot, HeavenfallOptions options) {
        int written = 0;
        for (String id : EXTDATA_IDS) {
            File user = new File(new File(extdataRoot, id), "user");
            if (!user.isDirectory()) continue;
            boolean cheat = put(new File(user, CHEAT_FILE), cheatBytes(options.cheats));
            boolean option = put(new File(user, OPTION_FILE), optionBytes(options.layeredGear, options.jukebox));
            if (cheat && option) written++;
        }
        return written;
    }

    /** The bytes written over the file's own (made when missing), then synced. */
    static boolean put(File file, byte[] data) {
        try (RandomAccessFile f = new RandomAccessFile(file, "rw")) {
            f.seek(0);
            f.write(data);
            f.setLength(data.length);
            f.getFD().sync();
            return true;
        } catch (IOException e) {
            return false;
        }
    }
}
