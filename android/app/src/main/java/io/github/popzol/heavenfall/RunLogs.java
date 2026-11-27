package io.github.popzol.heavenfall;

import java.io.File;
import java.util.ArrayList;
import java.util.List;

/**
 * The builder's logs of the last runs: {@code builder_log.txt} is the run going on (or the last one), and the runs before
 * it are {@code builder_log.txt.1} (the one before), {@code builder_log.txt.2}, ... up to the number kept. Share log
 * takes all of them: a player's fifth attempt shows what the first four did.
 */
public final class RunLogs {
    private RunLogs() {
    }

    /** The file of the run {@code age} runs ago (0 is the newest). */
    public static File of(File dir, String name, int age) {
        return new File(dir, age == 0 ? name : name + "." + age);
    }

    /**
     * Makes room for a new run's log: each log moves one place back, the oldest beyond {@code keep} is deleted, and
     * {@code name} is free. Call it before the run opens {@code name}.
     */
    public static void rotate(File dir, String name, int keep) {
        if (keep < 1) throw new IllegalArgumentException("keep at least one log");
        of(dir, name, keep - 1).delete();   // (the oldest kept leaves; with keep 1 this is the log itself)
        for (int age = keep - 2; age >= 0; age--) {
            File from = of(dir, name, age);
            if (from.isFile() && !from.renameTo(of(dir, name, age + 1))) from.delete();
        }
        // a log older than the ones kept (a lower setting of an earlier version) goes too
        for (int age = keep; of(dir, name, age).exists(); age++) of(dir, name, age).delete();
    }

    /** The logs there are, the oldest first (the order Share log writes them in). */
    public static List<File> existing(File dir, String name, int keep) {
        List<File> out = new ArrayList<>();
        for (int age = keep - 1; age >= 0; age--) {
            File f = of(dir, name, age);
            if (f.isFile()) out.add(f);
        }
        return out;
    }
}
