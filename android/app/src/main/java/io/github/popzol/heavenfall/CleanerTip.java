package io.github.popzol.heavenfall;

import java.util.List;
import java.util.Locale;

/**
 * The one-time tip of the first build: on the brands whose cleaners end an app swiped from the recent apps (the list is
 * {@code tuning.json}'s {@code keep_alive}), the player is told to lock Heavenfall in the recent apps. Another phone
 * is never told.
 */
public final class CleanerTip {
    private CleanerTip() {
    }

    /**
     * Whether any of {@code names} (the phone's manufacturer and brand) is one of {@code brands}: a word of the name
     * equals the brand ("INFINIX MOBILITY LIMITED" is Infinix, "Xiaomi" is Xiaomi), never a part of a longer word.
     */
    public static boolean matches(List<String> brands, String... names) {
        for (String name : names) {
            if (name == null) continue;
            for (String word : name.toLowerCase(Locale.ROOT).split("[^a-z0-9]+")) {
                if (!word.isEmpty() && brands.contains(word)) return true;
            }
        }
        return false;
    }

    /** Whether the tip is due: a brand of the list and not shown through a whole build yet. */
    public static boolean due(Tuning.KeepAlive keepAlive, boolean shownBefore, String manufacturer, String brand) {
        return !shownBefore && matches(keepAlive.cleanerBrands, manufacturer, brand);
    }
}
