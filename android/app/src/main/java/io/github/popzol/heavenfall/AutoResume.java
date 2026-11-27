package io.github.popzol.heavenfall;

import java.util.Collections;
import java.util.List;

/**
 * Whether Home resumes a build by itself when it opens. A build the phone stopped (a cleaner ending the app swiped from
 * the recent apps, Android's memory killer, a system time limit) goes on where it was without a tap; one the player
 * cancelled, one that failed on its own (the tool's error) and one that nothing says was cut never does. Never with
 * the game open, never when the space, the battery or the memory stop a build (Home then shows today's Resume with
 * the reason) and never more than {@code auto_resume_max} times in a row (a build that is cut every time is left to
 * the player). Pure Java: the Android side reads the evidence.
 */
public final class AutoResume {
    /** How the builder's last run ended. */
    public enum Stop {
        /** Nothing was cut: no run, a finished one. */
        NONE,
        /** The player's Cancel, or the player stopping the app from the phone's settings. */
        PLAYER,
        /** The phone ended it: a cleaner, the memory killer, a time limit, a process cut off. */
        SYSTEM,
        /** The build stopped on its own (a failure that is its own, not the phone's). */
        ERROR
    }

    private AutoResume() {
    }

    /**
     * How the last run ended, from the builder's records.
     *
     * @param builderState  the builder's {@code state.txt} (its first word: running, done, failed, cancelled), "" for none
     * @param systemMarker  the builder wrote that the phone ended the run (a time limit, a process closed by Android)
     * @param exits         how the app's processes ended, newest first (Android 11 and later; empty before)
     * @param sinceMs       when the last run started ({@code state.txt}'s time): earlier exits are not its
     */
    public static Stop classify(String builderState, boolean systemMarker, List<ProcessExit> exits, long sinceMs,
                                List<String> cleanerWords) {
        String state = builderState == null ? "" : builderState.trim();
        if (state.startsWith("running")) {
            // the run never wrote its end: the app was ended. The player's own stop from the phone's settings is the
            // one ending that is theirs; the phone's cleaners and killers are not
            for (ProcessExit e : exits) {
                if (e.timestamp < sinceMs) continue;
                return e.playerStop(cleanerWords) ? Stop.PLAYER : Stop.SYSTEM;
            }
            return Stop.SYSTEM;
        }
        if (state.startsWith("cancelled")) return systemMarker ? Stop.SYSTEM : Stop.PLAYER;
        if (state.startsWith("failed")) return systemMarker ? Stop.SYSTEM : Stop.ERROR;
        return Stop.NONE;
    }

    /** Home's decision: resume now (the job starts), or not (and, when space or battery stop it, why). */
    public static final class Decision {
        public final boolean go;
        /** What stops the build: shown above Resume. Empty when it is not what stops the resume. */
        public final List<HomeModel.Block> held;

        Decision(boolean go, List<HomeModel.Block> held) {
            this.go = go;
            this.held = held;
        }
    }

    private static final Decision NO = new Decision(false, Collections.<HomeModel.Block>emptyList());

    /**
     * @param action      what Home's big button is (only RESUME can resume)
     * @param attempts    how many times in a row Home resumed by itself without a build ending well
     * @param buildStops  {@link HomeModel#buildStops}
     */
    public static Decision decide(HomeModel.Action action, boolean gameOpen, Stop stop, int attempts, int maxAttempts,
                                  List<HomeModel.Block> buildStops) {
        if (action != HomeModel.Action.RESUME || stop != Stop.SYSTEM || gameOpen || attempts >= maxAttempts) return NO;
        if (!buildStops.isEmpty()) return new Decision(false, buildStops);
        return new Decision(true, Collections.<HomeModel.Block>emptyList());
    }
}
