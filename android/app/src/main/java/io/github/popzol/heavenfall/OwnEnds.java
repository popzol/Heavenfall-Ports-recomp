package io.github.popzol.heavenfall;

import java.util.ArrayList;
import java.util.List;

/**
 * The app's own ends of its processes, for the log (B367). Home's Options and the game's screen end their process
 * with {@code Process.killProcess} once the native main has returned; Android records that as "killed by a signal,
 * status 9", which reads like a crash. The process writes a line (when, its name, why) just before it kills itself;
 * the exit list of Share log names an exit that matches one as the app's own end.
 */
public final class OwnEnds {
    /** The lines the file keeps. */
    public static final int KEEP = 20;
    /** An exit this long after the line (or this much before it: clocks) is that line's. */
    private static final long WINDOW_MS = 15_000, SKEW_MS = 2_000;
    private static final int SIGNALED = 2, SIGKILL = 9;

    private OwnEnds() {
    }

    public static final class End {
        public final long time;
        public final String process, why;

        End(long time, String process, String why) {
            this.time = time;
            this.process = process;
            this.why = why;
        }
    }

    /** One line of the file: tab-separated, newline-ended. */
    public static String line(long timeMs, String process, String why) {
        return timeMs + "\t" + clean(process) + "\t" + clean(why) + "\n";
    }

    private static String clean(String s) {
        return s == null ? "" : s.replace('\t', ' ').replace('\n', ' ').replace('\r', ' ');
    }

    /** The lines of {@code text} that are lines of the file (the others are skipped). */
    public static List<End> parse(String text) {
        List<End> out = new ArrayList<>();
        if (text == null) return out;
        for (String l : text.split("\n")) {
            String[] f = l.split("\t", -1);
            if (f.length != 3 || f[1].isEmpty() || f[2].isEmpty()) continue;
            try {
                out.add(new End(Long.parseLong(f[0].trim()), f[1], f[2]));
            } catch (NumberFormatException e) {
                // not a line of the file
            }
        }
        return out;
    }

    /** {@code text} with only its latest {@link #KEEP} lines. */
    public static String keep(String text) {
        List<End> all = parse(text);
        StringBuilder out = new StringBuilder();
        for (int i = Math.max(0, all.size() - KEEP); i < all.size(); i++) {
            End e = all.get(i);
            out.append(line(e.time, e.process, e.why));
        }
        return out.toString();
    }

    /**
     * Why the app ended this exit itself, or null when it did not: a signal 9 of this process recorded within a few
     * seconds after the app wrote its own line.
     */
    public static String why(List<End> ends, String process, long exitTime, int reason, int status) {
        if (reason != SIGNALED || status != SIGKILL || process == null) return null;
        String found = null;
        for (End e : ends) {
            long after = exitTime - e.time;
            if (e.process.equals(process) && after >= -SKEW_MS && after <= WINDOW_MS) found = e.why;
        }
        return found;
    }
}
