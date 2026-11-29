package io.github.popzol.heavenfall;

/**
 * What the options leave for Home (the settings panel's System › Game code › Build the game code and System › Your game
 * › Game folder, while Heavenfall is installed): Home opens More's own entry for it once it is back. A small file in the
 * app's folder, "&lt;word&gt; &lt;time in ms&gt;"; Home reads it once and deletes it, and only a fresh one counts (the
 * options closed without going home, or the app ended, leave an old one behind).
 */
public final class HomeRequest {
    public static final String FILE = "home_request.txt";

    public enum Kind {
        /** More's Build again (it asks first). */
        REBUILD("rebuild"),
        /** More's Game folder: the choice of the folder with the game and its update. */
        FOLDER("folder");

        final String word;

        Kind(String word) {
            this.word = word;
        }
    }

    private HomeRequest() {
    }

    public static String write(Kind kind, long nowMs) {
        return kind.word + " " + nowMs;
    }

    /** The request in {@code text}, or null: none, not one of ours, older than {@code freshMs} or from the future. */
    public static Kind read(String text, long nowMs, long freshMs) {
        if (text == null) return null;
        String[] parts = text.trim().split(" ");
        if (parts.length != 2) return null;
        long at;
        try {
            at = Long.parseLong(parts[1]);
        } catch (NumberFormatException e) {
            return null;
        }
        if (at > nowMs || nowMs - at > freshMs) return null;
        for (Kind k : Kind.values()) if (k.word.equals(parts[0])) return k;
        return null;
    }
}
