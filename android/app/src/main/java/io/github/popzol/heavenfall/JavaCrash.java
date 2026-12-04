package io.github.popzol.heavenfall;

import java.util.ArrayList;
import java.util.List;
import java.util.Map;

/**
 * Heavenfall (1.1.2): what a Java exception's report says besides its own stack (com.mh4u.port.Diag's handler writes
 * java_crash.txt, which Share log takes): the memory as the process sees it then, and every other thread's stack at
 * that moment. Everything is read when the exception ends the app, and only then.
 */
public final class JavaCrash {
    /** The other threads' part stops past this many characters (java_crash.txt keeps its last 48 KB). */
    static final int MOST_THREADS_TEXT = 24 << 10;
    /** The frames shown of each other thread. */
    static final int MOST_FRAMES = 12;

    private JavaCrash() {}

    /**
     * "memory: the Java heap 12 of 256 MB (64 MB taken), the native heap 300 MB (310 MB taken); resident 812 MB (the
     * most 900 MB), swapped out 12 MB": the Java heap's used, most and total, the native heap's allocated and size, and
     * /proc/self/status's VmRSS, VmHWM and VmSwap (its text, or "" when it can't be read).
     */
    public static String memory(long javaTotal, long javaFree, long javaMax, long nativeAllocated, long nativeSize,
                                String procStatus) {
        StringBuilder s = new StringBuilder("memory: the Java heap ");
        s.append((javaTotal - javaFree) >> 20).append(" of ").append(javaMax >> 20).append(" MB (")
         .append(javaTotal >> 20).append(" MB taken), the native heap ").append(nativeAllocated >> 20).append(" MB (")
         .append(nativeSize >> 20).append(" MB taken)");
        long rss = kb(procStatus, "VmRSS:"), hwm = kb(procStatus, "VmHWM:"), swap = kb(procStatus, "VmSwap:");
        if (rss >= 0) {
            s.append("; resident ").append(rss >> 10).append(" MB");
            if (hwm >= 0) s.append(" (the most ").append(hwm >> 10).append(" MB)");
            if (swap >= 0) s.append(", swapped out ").append(swap >> 10).append(" MB");
        }
        return s.toString();
    }

    /** The number after `name` at a line's start of /proc's text ("VmRSS:\t  81234 kB": 81234); -1 when none. */
    static long kb(String text, String name) {
        if (text == null) return -1;
        for (String line : text.split("\n")) {
            if (!line.startsWith(name)) continue;
            String rest = line.substring(name.length()).trim();
            int end = 0;
            while (end < rest.length() && Character.isDigit(rest.charAt(end))) end++;
            if (end == 0) return -1;
            try {
                return Long.parseLong(rest.substring(0, end));
            } catch (NumberFormatException e) {
                return -1;
            }
        }
        return -1;
    }

    /**
     * Every thread's stack but the one that stopped (its stack is the exception's), by name: "thread "name" (state,
     * daemon):" and its first frames, each "    at ...". Past MOST_THREADS_TEXT characters, how many were left out.
     */
    public static String threads(Map<Thread, StackTraceElement[]> all, Thread stopped) {
        List<Map.Entry<Thread, StackTraceElement[]>> list = new ArrayList<>(all.entrySet());
        list.removeIf(e -> e.getKey() == stopped);
        list.sort((a, b) -> a.getKey().getName().compareTo(b.getKey().getName()));
        StringBuilder s = new StringBuilder("the other threads (").append(list.size()).append(") at that moment:\n");
        int shown = 0;
        for (Map.Entry<Thread, StackTraceElement[]> e : list) {
            if (s.length() > MOST_THREADS_TEXT) break;
            Thread t = e.getKey();
            StackTraceElement[] frames = e.getValue() != null ? e.getValue() : new StackTraceElement[0];
            s.append("  thread \"").append(t.getName()).append("\" (").append(t.getState())
             .append(t.isDaemon() ? ", daemon" : "").append("):");
            if (frames.length == 0) s.append(" no Java frames");
            s.append('\n');
            for (int i = 0; i < frames.length && i < MOST_FRAMES; i++) s.append("      at ").append(frames[i]).append('\n');
            if (frames.length > MOST_FRAMES) s.append("      ... ").append(frames.length - MOST_FRAMES).append(" more\n");
            shown++;
        }
        if (shown < list.size()) s.append("  ... ").append(list.size() - shown).append(" more threads left out\n");
        return s.toString();
    }

    /** The log's line for it (log.txt, where the game's process has one): the thread, the exception, where the rest is. */
    public static String logLine(String threadName, Throwable error) {
        return "*** MH4U: a Java exception ended the app on thread \"" + threadName + "\": " + error
               + " (its report, with every thread's stack: java_crash.txt, in Share log)";
    }
}
