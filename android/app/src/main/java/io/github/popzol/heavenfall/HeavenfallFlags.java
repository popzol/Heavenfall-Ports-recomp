package io.github.popzol.heavenfall;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;

/**
 * The two small files the game reads at its start, in its extra data ({@code .../extdata/00000000/<00001263 or
 * 00001261>/user/}), from the options: {@code hfcheat} (Cheats allowed) and {@code hfoption} (the options turned off
 * and those turned on, each from its default). 16 bytes each: a magic, then three little-endian words: {@code hfcheat}
 * version 1, allowed, 0; {@code hfoption} version 1, the off bits, the on bits (Heavenfall's docs/install/android_app.md,
 * "Heavenfall's options at run time"). A file is written only when the folder {@code user/} is there (the game has made
 * its extra data; before that the game finds nothing and everything it asks for is off), in place or made, never
 * deleted: a missing, short or foreign file means Cheats off and every other option at its default.
 */
public final class HeavenfallFlags {
    public static final String CHEAT_FILE = "hfcheat";
    public static final String OPTION_FILE = "hfoption";
    public static final int SIZE = 16;
    /** The off bits of {@code hfoption} (its third word): options that start on (Heavenfall's core/save/files.py). */
    public static final int OFF_LAYERED_GEAR = 0x01, OFF_JUKEBOX = 0x02, OFF_BY_RANK = 0x04, OFF_EXCHANGE = 0x08,
            OFF_XX_SONGS = 0x10, OFF_QUALITY_OF_LIFE = 0x20;
    /** The on bits of {@code hfoption} (its last word): options that start off. */
    public static final int ON_SKIP_INTRO = 0x01;
    /** The game's extra data folders: the American game's and the European game's. */
    public static final String[] EXTDATA_IDS = {"00001263", "00001261"};

    private HeavenfallFlags() {
    }

    /** {@code hfcheat}: "HFCH", 1, allowed (1 or 0), 0. */
    public static byte[] cheatBytes(boolean allowed) {
        return bytes("HFCH", allowed ? 1 : 0, 0);
    }

    /** The off bits of {@code o}: each switch that starts on and is off. */
    public static int offBits(HeavenfallOptions o) {
        return (o.layeredGear ? 0 : OFF_LAYERED_GEAR) | (o.jukebox ? 0 : OFF_JUKEBOX) | (o.layeredByRank ? 0 : OFF_BY_RANK)
                | (o.rareExchange ? 0 : OFF_EXCHANGE) | (o.jukeboxXx ? 0 : OFF_XX_SONGS)
                | (o.qualityOfLife ? 0 : OFF_QUALITY_OF_LIFE);
    }

    /** The on bits of {@code o}: each switch that starts off and is on. */
    public static int onBits(HeavenfallOptions o) {
        return o.skipIntro ? ON_SKIP_INTRO : 0;
    }

    /** {@code hfoption}: "HFOP", 1, the off bits, the on bits. */
    public static byte[] optionBytes(HeavenfallOptions options) {
        return bytes("HFOP", offBits(options), onBits(options));
    }

    private static byte[] bytes(String magic, int word, int last) {
        byte[] out = new byte[SIZE];
        for (int i = 0; i < 4; i++) out[i] = (byte) magic.charAt(i);
        out[4] = 1;              // the version, a little-endian word
        out[8] = (byte) word;    // the value (the low byte of its word: the game reads no more)
        out[12] = (byte) last;   // the last word (hfcheat's is 0)
        return out;
    }

    /**
     * Writes both files into every {@code user/} folder of {@code extdataRoot} (the folder that holds the
     * {@code 00001263} and {@code 00001261} folders), and of the edition's own extdata beside them (a set playing on its
     * own save reads them there: {@link OwnSave}); returns how many folders were written whole. A folder that is not
     * there is skipped, a file that cannot be written is left as it is (the game then reads what it had).
     */
    public static int write(File extdataRoot, HeavenfallOptions options) {
        int written = 0;
        java.util.List<String> ids = new java.util.ArrayList<>(java.util.Arrays.asList(EXTDATA_IDS));
        String[] kids = extdataRoot.list();
        if (kids != null) {
            java.util.Arrays.sort(kids);
            for (String kid : kids) if (OwnSave.idOf(kid) > 0) ids.add(kid);
        }
        for (String id : ids) {
            File user = new File(new File(extdataRoot, id), "user");
            if (!user.isDirectory()) continue;
            boolean cheat = put(new File(user, CHEAT_FILE), cheatBytes(options.cheats));
            boolean option = put(new File(user, OPTION_FILE), optionBytes(options));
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
