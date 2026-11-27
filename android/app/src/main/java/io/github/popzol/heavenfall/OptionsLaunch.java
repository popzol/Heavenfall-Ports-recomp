package io.github.popzol.heavenfall;

/**
 * The options from Home: the game's native main started with one argument and no game. The activity hands SDL the
 * argument ({@code SDLActivity.getArguments}); the native main (app_native/android_main.cpp) looks for the same word.
 * A second argument (A16) opens the panel on a page and row of its own, as Search options does: More's Controllers entry
 * opens Controls > Controller.
 */
public final class OptionsLaunch {
    /** The word the native main reads: the settings panel open over a plain background, no game started. */
    public static final String ARGUMENT = "--options-only";
    /** The second argument's start: {@code --options-page=<page id>:<row id>} (the row may be empty). */
    public static final String PAGE_ARGUMENT = "--options-page=";
    /** The intent extras the activity reads them from. */
    public static final String EXTRA_PAGE = "options_page", EXTRA_ROW = "options_row";
    /** Controls > Controller and its first action, Connect a controller (the panel's own ids). */
    public static final String CONTROLLER_PAGE = "controls/pad", CONTROLLER_ROW = "pad.connect";

    private OptionsLaunch() {
    }

    /** What SDL passes to the native main after the program's name. */
    public static String[] arguments() {
        return new String[] {ARGUMENT};
    }

    /** The same, opening the panel on {@code page} at {@code row} ({@code page} empty: the panel's own start). */
    public static String[] arguments(String page, String row) {
        if (page == null || page.isEmpty()) return arguments();
        return new String[] {ARGUMENT, PAGE_ARGUMENT + page + ":" + (row == null ? "" : row)};
    }

    /** The page a main started with {@code args} opens on, or "" (no page argument). */
    public static String pageOf(String[] args) {
        String value = pageValue(args);
        int colon = value.indexOf(':');
        return colon < 0 ? value : value.substring(0, colon);
    }

    /** The row in that page, or "". */
    public static String rowOf(String[] args) {
        String value = pageValue(args);
        int colon = value.indexOf(':');
        return colon < 0 ? "" : value.substring(colon + 1);
    }

    private static String pageValue(String[] args) {
        if (args == null) return "";
        for (String a : args) {
            if (a != null && a.startsWith(PAGE_ARGUMENT)) return a.substring(PAGE_ARGUMENT.length());
        }
        return "";
    }

    /** Whether a main started with {@code args} is the options' one. */
    public static boolean isOptionsOnly(String[] args) {
        if (args == null) return false;
        for (String a : args) {
            if (ARGUMENT.equals(a)) return true;
        }
        return false;
    }
}
