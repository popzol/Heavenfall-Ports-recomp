package io.github.popzol.heavenfall.app;

import android.content.Context;

import io.github.popzol.heavenfall.UrlMap;

/**
 * Where the app's downloads really come from. A release build always uses GitHub's addresses as they are. A debug
 * build carries the class {@code io.github.popzol.heavenfall.app.TestReleases} (in src/debug), found here by its name
 * at run time: a release build has none of its bytes.
 */
public final class Networks {
    private static final String TEST_CLASS = "io.github.popzol.heavenfall.app.TestReleases";

    private Networks() {
    }

    public static UrlMap urlMap(Context c) {
        try {
            Object map = Class.forName(TEST_CLASS).getMethod("create", Context.class).invoke(null, c);
            if (map instanceof UrlMap) return (UrlMap) map;
        } catch (ReflectiveOperationException | RuntimeException e) {
            // no such class (a release build) or no test base: GitHub
        }
        return UrlMap.NONE;
    }

    private static final String SWITCHES_CLASS = "io.github.popzol.heavenfall.app.TestSwitches";

    /**
     * Debug builds only (B367, a probe): the app's own update is forced down the by-hand path on any phone (a Samsung,
     * to see what a Xiaomi player sees). A release build has no {@code TestSwitches}: always false.
     */
    public static boolean byHandForced(Context c) {
        try {
            return Boolean.TRUE.equals(Class.forName(SWITCHES_CLASS).getMethod("byHand", Context.class).invoke(null, c));
        } catch (ReflectiveOperationException | RuntimeException e) {
            return false;
        }
    }
}
