package io.github.popzol.heavenfall;

/**
 * Whether a build that just ended compiled most of the game's code, so that its time says what a build from zero takes on
 * this phone ({@link Installed#fullBuildSeconds}). "Most" is {@code tuning.json}'s percent of the units compiled (the
 * rest came from the objects' cache).
 */
public final class FullBuild {
    private FullBuild() {
    }

    /**
     * The seconds the build took, or 0 when it is not one to remember: {@code toCompile} units compiled and
     * {@code fromCache} taken from the cache (negative: not known), {@code elapsedMs} from its start to its end.
     */
    public static long seconds(long toCompile, long fromCache, long elapsedMs, int minPercent) {
        if (toCompile <= 0 || fromCache < 0 || elapsedMs <= 0) return 0;
        long all = toCompile + fromCache;
        if (toCompile * 100 < all * minPercent) return 0;
        return Math.max(1, (elapsedMs + 500) / 1000);
    }
}
