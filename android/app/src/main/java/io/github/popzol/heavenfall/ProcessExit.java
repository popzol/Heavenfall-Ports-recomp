package io.github.popzol.heavenfall;

import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.List;
import java.util.Locale;

/**
 * How one of the app's processes ended, as Android recorded it ({@code ApplicationExitInfo}, Android 11 and later), in
 * plain values: for the builder's log after a killed build, and for telling the player's own stop from the phone's.
 */
public final class ProcessExit {
    /** Android's {@code ApplicationExitInfo.REASON_*} values the rules use. */
    public static final int REASON_OTHER = 13, REASON_USER_REQUESTED = 10, REASON_USER_STOPPED = 11;

    private static final String[] REASONS = {"unknown", "exited by itself", "killed by a signal", "low memory (the system killed it)",
            "crash (Java)", "crash (native)", "ANR (not answering)", "failed to start", "a permission changed",
            "too much resource use", "stopped by the player", "stopped by the player (user)", "a process it needs died", "other",
            "frozen", "its package changed", "the app was updated"};

    public final int reason;
    public final String description;
    public final int importance;
    public final long timestamp;
    public final String process;

    public ProcessExit(int reason, String description, int importance, long timestamp, String process) {
        this.reason = reason;
        this.description = description == null ? "" : description;
        this.importance = importance;
        this.timestamp = timestamp;
        this.process = process == null ? "" : process;
    }

    /**
     * Whether the player ended the process on purpose (the app stopped from the phone's settings): the phone's own
     * cleaners end an app swiped from the recent apps as "other" (or the same reason with their own words in the
     * description, {@code cleanerWords}), which is not the player's stop.
     */
    public boolean playerStop(List<String> cleanerWords) {
        if (reason != REASON_USER_REQUESTED && reason != REASON_USER_STOPPED) return false;
        String text = description.toLowerCase(Locale.ROOT);
        for (String word : cleanerWords) if (text.contains(word)) return false;
        return true;
    }

    public static String reasonName(int reason) {
        return reason >= 0 && reason < REASONS.length ? REASONS[reason] : "reason " + reason;
    }

    /**
     * The words of an exit's reason: a signal 9 the app wrote its own line for ({@link OwnEnds}) is the app's own end,
     * never a bare "killed by a signal" (B367).
     */
    public static String reasonText(int reason, int status, String ownEndWhy) {
        if (ownEndWhy != null && reason == 2 && status == 9) {
            return "the app's own end: " + ownEndWhy + " (it ended its own process, signal 9)";
        }
        return reasonName(reason);
    }

    /** The builder log's line of the exit: when, which process, why, how important it was and the system's words. */
    public String line() {
        String when = new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.ROOT).format(new Date(timestamp));
        return "exit of the app: " + when + ", " + process + ": " + reasonName(reason) + ", importance " + importance
                + (description.isEmpty() ? "" : ", \"" + description + "\"");
    }
}
