package io.github.popzol.heavenfall;

/**
 * The options from Home: the game's native main started with one argument and no game. The activity hands SDL the
 * argument ({@code SDLActivity.getArguments}); the native main (app_native/android_main.cpp) looks for the same word.
 */
public final class OptionsLaunch {
    /** The word the native main reads: the settings panel open over a plain background, no game started. */
    public static final String ARGUMENT = "--options-only";

    private OptionsLaunch() {
    }

    /** What SDL passes to the native main after the program's name. */
    public static String[] arguments() {
        return new String[] {ARGUMENT};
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
