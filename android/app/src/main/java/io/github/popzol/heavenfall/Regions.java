package io.github.popzol.heavenfall;

/**
 * The regions of MH4U the app plays: the American game with its 1.3.0 update (what the player reads as 1.1) and the
 * European game with its 1.1.0 update. The region comes from the game the player gave (its title), is recorded in
 * {@code installed.json} and picks the release's {@code usa*} or {@code eur*} sets. Everything written before the
 * European game was supported is the American one: a record without a region is {@link #USA}.
 */
public final class Regions {
    public static final String USA = "usa";
    public static final String EUR = "eur";

    /** The title (16 hex digits) of each region's game and of its update. */
    public static final String USA_TITLE = "0004000000126300", USA_UPDATE_TITLE = "0004000E00126300";
    public static final String EUR_TITLE = "0004000000126100", EUR_UPDATE_TITLE = "0004000E00126100";

    private Regions() {
    }

    /** A region the app plays. */
    public static boolean isKnown(String region) {
        return USA.equals(region) || EUR.equals(region);
    }

    /** {@code region} when it is one the app plays; the American one for null or anything else (what was written before). */
    public static String orUsa(String region) {
        return EUR.equals(region) ? EUR : USA;
    }

    /** The game's title of a region. */
    public static String titleOf(String region) {
        return EUR.equals(region) ? EUR_TITLE : USA_TITLE;
    }

    /** The update's title of a region. */
    public static String updateTitleOf(String region) {
        return EUR.equals(region) ? EUR_UPDATE_TITLE : USA_UPDATE_TITLE;
    }

    /** The region a title (the game's or the update's, any case) belongs to; null when it is neither one's. */
    public static String ofTitle(String title) {
        String t = title == null ? "" : TitleIds.normalize(title);
        if (t.equals(USA_TITLE) || t.equals(USA_UPDATE_TITLE)) return USA;
        if (t.equals(EUR_TITLE) || t.equals(EUR_UPDATE_TITLE)) return EUR;
        return null;
    }

    /** The folder name the save's data uses for a region's game ({@code 00126300} / {@code 00126100}). */
    public static String saveTitleOf(String region) {
        return titleOf(region).substring(8).toLowerCase(java.util.Locale.ROOT);
    }

    /** The extra data's folder of a region's game ({@code 00001263} / {@code 00001261}). */
    public static String extdataOf(String region) {
        return EUR.equals(region) ? "00001261" : "00001263";
    }
}
