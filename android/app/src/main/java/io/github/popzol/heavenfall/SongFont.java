package io.github.popzol.heavenfall;

import org.json.JSONArray;
import org.json.JSONObject;

/**
 * The characters a game's font draws in a song's name (the asset {@code heavenfall/song_fonts.json}: inclusive ranges of
 * code points by font, copied from Heavenfall's {@code core/game/data/generated/song_fonts.json}). The European and the
 * American game, the two this app plays, share the font {@link #EUR}.
 */
public final class SongFont {
    public static final String ASSET_PATH = "heavenfall/song_fonts.json";
    public static final String EUR = "eur";
    /** Without the asset: printable ASCII, which every font of the game draws. */
    public static final SongFont ASCII = new SongFont(new int[][] {{0x20, 0x7E}});

    private final int[][] ranges;

    private SongFont(int[][] ranges) {
        this.ranges = ranges;
    }

    /** The font {@code name} of the file's text; {@link #ASCII} when the text is null or does not hold it. */
    public static SongFont parse(String json, String name) {
        JSONObject o = json == null ? null : Json.object(json);
        JSONArray a = o == null ? null : Json.array(o, name);
        if (a == null || a.length() == 0) return ASCII;
        int[][] ranges = new int[a.length()][];
        for (int i = 0; i < ranges.length; i++) {
            JSONArray r = a.optJSONArray(i);
            if (r == null || r.length() != 2 || !(r.opt(0) instanceof Integer) || !(r.opt(1) instanceof Integer)) return ASCII;
            ranges[i] = new int[] {(Integer) r.opt(0), (Integer) r.opt(1)};
        }
        return new SongFont(ranges);
    }

    public boolean draws(int codePoint) {
        for (int[] r : ranges) if (codePoint >= r[0] && codePoint <= r[1]) return true;
        return false;
    }
}
