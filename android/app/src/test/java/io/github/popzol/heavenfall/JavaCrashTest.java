package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import java.util.LinkedHashMap;
import java.util.Map;

import org.junit.Test;

/** 1.1.2: a Java exception's report says the memory then and every other thread's stack (JavaCrash). */
public class JavaCrashTest {
    private static final String STATUS = "Name:\tmain\nVmHWM:\t  921600 kB\nVmRSS:\t  831488 kB\nVmSwap:\t   12288 kB\n";

    @Test
    public void memoryNamesTheJavaHeapTheNativeHeapAndTheResidentMemory() {
        String m = JavaCrash.memory(64L << 20, 52L << 20, 256L << 20, 300L << 20, 310L << 20, STATUS);
        assertEquals("memory: the Java heap 12 of 256 MB (64 MB taken), the native heap 300 MB (310 MB taken); "
                     + "resident 812 MB (the most 900 MB), swapped out 12 MB", m);
        // (no /proc text: the heaps only)
        assertEquals("memory: the Java heap 0 of 1 MB (1 MB taken), the native heap 0 MB (0 MB taken)",
                     JavaCrash.memory(1 << 20, 1 << 20, 1 << 20, 0, 0, ""));
    }

    @Test
    public void procNumbersAreReadAtALinesStartOnly() {
        assertEquals(831488, JavaCrash.kb(STATUS, "VmRSS:"));
        assertEquals(-1, JavaCrash.kb(STATUS, "RSS:"));
        assertEquals(-1, JavaCrash.kb(STATUS, "Name:"));
        assertEquals(-1, JavaCrash.kb(null, "VmRSS:"));
    }

    @Test
    public void theOtherThreadsAreListedByNameWithTheirFirstFrames() throws Exception {
        Thread stopped = new Thread(() -> {}, "GLThread");
        Thread b = new Thread(() -> {}, "b-worker");
        Thread a = new Thread(() -> {}, "a-main");
        StackTraceElement[] many = new StackTraceElement[JavaCrash.MOST_FRAMES + 3];
        for (int i = 0; i < many.length; i++) many[i] = new StackTraceElement("C", "m" + i, "C.java", i + 1);
        Map<Thread, StackTraceElement[]> all = new LinkedHashMap<>();
        all.put(stopped, new StackTraceElement[] {new StackTraceElement("X", "boom", "X.java", 1)});
        all.put(b, many);
        all.put(a, new StackTraceElement[0]);
        String s = JavaCrash.threads(all, stopped);
        assertTrue(s, s.startsWith("the other threads (2) at that moment:\n  thread \"a-main\" (NEW): no Java frames\n"
                                   + "  thread \"b-worker\" (NEW):\n      at C.m0(C.java:1)\n"));
        assertTrue(s, s.contains("      at C.m11(C.java:12)\n      ... 3 more\n"));
        assertFalse(s, s.contains("C.m12"));
        assertFalse("the stopped thread's stack is the exception's, above", s.contains("boom"));
    }

    @Test
    public void aLongListStopsAndSaysHowManyWereLeftOut() {
        Map<Thread, StackTraceElement[]> all = new LinkedHashMap<>();
        StackTraceElement[] frames = new StackTraceElement[JavaCrash.MOST_FRAMES];
        for (int i = 0; i < frames.length; i++)
            frames[i] = new StackTraceElement("some.long.package.Name", "method" + i, "Name.java", i);
        for (int i = 0; i < 400; i++) all.put(new Thread(() -> {}, String.format("t%03d", i)), frames);
        String s = JavaCrash.threads(all, null);
        assertTrue(s.length() < JavaCrash.MOST_THREADS_TEXT + 4096);
        assertTrue(s, s.matches("(?s).*\n  \\.\\.\\. \\d+ more threads left out\n$"));
    }

    @Test
    public void theLogLineNamesTheThreadAndTheException() {
        assertEquals("*** MH4U: a Java exception ended the app on thread \"main\": java.lang.IllegalStateException: x"
                     + " (its report, with every thread's stack: java_crash.txt, in Share log)",
                     JavaCrash.logLine("main", new IllegalStateException("x")));
    }
}
