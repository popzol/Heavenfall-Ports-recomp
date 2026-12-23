package io.github.popzol.heavenfall;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.HashMap;
import java.util.Iterator;
import java.util.Locale;
import java.util.Map;

/**
 * The numbers of the player's own songs (the asset {@code heavenfall/songs.json}, written by Heavenfall's
 * {@code tools/release/export_android.py} from the mod's own data): the slots every build of the mod has, where a slot's
 * file and the index go, a song's limits, the loop search's tuning in the kernel's order, and what cuts a name to a row.
 */
public final class SongSettings {
    public static final String ASSET_PATH = "heavenfall/songs.json";
    public static final int FORMAT = 1;
    private static final String SLOT = "{slot:03d}";

    /** The file does not hold what this app understands. */
    public static final class InvalidException extends RuntimeException {
        InvalidException(String message) {
            super("songs.json: " + message);
        }
    }

    public final int slots;
    /** The songs' rate in Hz. */
    public final int rate;
    public final int maxSeconds, minLoopSeconds;
    public final double levelDbfs;
    public final int nameUnits, namePx, nameFont;
    public final String nameCut;
    private final String path, index;
    private final double[] tuning;
    private final Map<Character, Integer> advance = new HashMap<>();
    private final int advanceOther;

    private SongSettings(JSONObject o) {
        slots = whole(o, "slots", 1, SongIndex.MAX_SLOTS);
        rate = whole(o, "rate", 1, 192000);
        path = text(o, "path");
        index = text(o, "index");
        if (!path.contains(SLOT) || unsafe(path) || unsafe(index)) throw new InvalidException("path or index");
        maxSeconds = whole(o, "max_seconds", 1, 3600);
        minLoopSeconds = whole(o, "min_loop_seconds", 1, maxSeconds);
        levelDbfs = number(o.opt("level_dbfs"), "level_dbfs");
        JSONArray t = Json.array(o, "tuning");
        if (t == null || t.length() == 0) throw new InvalidException("tuning");
        tuning = new double[t.length()];
        for (int i = 0; i < tuning.length; i++) tuning[i] = number(t.opt(i), "tuning");
        JSONObject name = Json.child(o, "name"), widths = name == null ? null : Json.child(name, "advance");
        if (widths == null) throw new InvalidException("name");
        nameUnits = whole(name, "units", 1, SongIndex.NAME_UNITS);
        namePx = whole(name, "px", 1, 1000);
        nameFont = whole(name, "font", 1, 100);
        nameCut = text(name, "cut");
        advanceOther = whole(name, "advance_other", 1, 10000);
        for (Iterator<String> keys = widths.keys(); keys.hasNext(); ) {
            String key = keys.next();
            if (key.length() != 1) throw new InvalidException("name advance " + key);
            advance.put(key.charAt(0), whole(widths, key, 0, 10000));
        }
    }

    public static SongSettings parse(String json) {
        JSONObject o = Json.object(json);
        if (o == null) throw new InvalidException("not a JSON object");
        Long format = Json.integer(o, "format");
        if (format == null || format != FORMAT) throw new InvalidException("format " + format);
        return new SongSettings(o);
    }

    /** A slot's file in the game's files ({@code sound/bgm/custom/c000.mca}). */
    public String slotPath(int slot) {
        if (slot < 0 || slot >= slots) throw new IllegalArgumentException("slot " + slot);
        return path.replace(SLOT, String.format(Locale.ROOT, "%03d", slot));
    }

    /** The index in the game's files ({@code sound/bgm/custom/songs.bin}). */
    public String indexPath() {
        return index;
    }

    /** The kernel's limits (hf_song_limits, its fields in order). */
    public double[] limits() {
        return new double[] {levelDbfs, maxSeconds, minLoopSeconds};
    }

    /**
     * The memory the kernel holds for a source of {@code seconds}: 32 bits for each sample of two channels of the finished
     * song, first the samples and then the encoder's statistics (Heavenfall's docs/music/custom_songs_kernel.md).
     */
    public long kernelBytes(double seconds) {
        return (long) (Math.min(maxSeconds, seconds) * rate * 2 * 4);
    }

    /** The kernel's tuning (hf_song_tuning, its fields in order). */
    public double[] tuning() {
        return tuning.clone();
    }

    /** A character's width in 1/1000 em, or -1 when the table has none of its own. */
    int advanceOf(char c) {
        Integer v = advance.get(c);
        return v == null ? -1 : v;
    }

    int advanceOther() {
        return advanceOther;
    }

    private static boolean unsafe(String path) {
        return path.isEmpty() || path.startsWith("/") || path.contains("..") || path.contains("\\");
    }

    private static String text(JSONObject o, String key) {
        String s = Json.string(o, key);
        if (s == null || s.isEmpty()) throw new InvalidException(key);
        return s;
    }

    private static int whole(JSONObject o, String key, int min, int max) {
        Long v = Json.integer(o, key);
        if (v == null || v < min || v > max) throw new InvalidException(key + " " + v);
        return v.intValue();
    }

    private static double number(Object v, String key) {
        if (!(v instanceof Number)) throw new InvalidException(key);
        double d = ((Number) v).doubleValue();
        if (Double.isNaN(d) || Double.isInfinite(d)) throw new InvalidException(key);
        return d;
    }
}
