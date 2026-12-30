package com.mh4u.port;

import java.io.File;
import java.io.IOException;

final class Snapshots {
    static { System.loadLibrary("heavenfall"); }
    private static native String run(String action, String root, String home, String file) throws IOException;
    static String apply(String action, File root, File home, File file) throws IOException {
        return run(action, root.getAbsolutePath(), home.getAbsolutePath(), file == null ? null : file.getAbsolutePath());
    }
    static String recover(File home, File root) {
        try { return apply("start",root,home,null); }
        catch (IOException e) { return e.toString(); }
    }
}
