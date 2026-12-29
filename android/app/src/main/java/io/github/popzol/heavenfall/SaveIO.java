package io.github.popzol.heavenfall;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.ArrayList;
import java.util.List;

/** Save files are replaced only after their contents have reached disk and the file has closed. */
public final class SaveIO {
    private SaveIO() {}

    interface Writer {
        void write(FileOutputStream file) throws IOException;
    }

    private static void mkdir(File dir) throws IOException {
        if (!dir.isDirectory() && !dir.mkdirs() && !dir.isDirectory()) throw new IOException("can't make " + dir);
    }

    static void replace(File dst, long length, Writer writer) throws IOException {
        File dir = dst.getAbsoluteFile().getParentFile();
        mkdir(dir);
        File tmp = File.createTempFile(".mh4u-", ".part", dir);
        try {
            try (FileOutputStream out = new FileOutputStream(tmp)) {
                writer.write(out);
                out.getFD().sync();
            }
            if (tmp.length() != length) throw new IOException("short write to " + dst);
            Files.move(tmp.toPath(), dst.toPath(), StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
            Records.syncFolder(dir);
        } finally {
            tmp.delete();
        }
    }

    public static void write(File dst, byte[] bytes) throws IOException {
        replace(dst, bytes.length, out -> out.write(bytes));
    }

    public static void copy(File src, File dst) throws IOException {
        replace(dst, Files.size(src.toPath()), out -> {
            try (FileInputStream in = new FileInputStream(src)) {
                byte[] buf = new byte[65536];
                for (int n; (n = in.read(buf)) != -1; ) out.write(buf, 0, n);
            }
        });
        dst.setLastModified(src.lastModified());
    }

    public static void copyTree(File src, File dst) throws IOException {
        if (!src.isDirectory()) {
            copy(src, dst);
            return;
        }
        mkdir(dst);
        File[] files = src.listFiles();
        if (files == null) throw new IOException("can't read " + src);
        for (File file : files) copyTree(file, new File(dst, file.getName()));
    }

    // A document provider can accept an entire stream but save fewer bytes on close.
    public static void checkLength(InputStream in, long expected) throws IOException {
        if (in == null) throw new IOException("can't verify export");
        byte[] buffer = new byte[65536];
        for (int n; (n = in.read(buffer)) != -1; ) expected -= n;
        if (expected != 0) throw new IOException("incomplete export");
    }

    public static File unique(File path) {
        File dst = path;
        for (int n = 2; dst.exists(); ++n) dst = new File(path.getPath() + "-" + n);
        return dst;
    }

    public static boolean present(File file) throws IOException {
        if (file.exists()) return true;
        if (Files.notExists(file.toPath())) return false;
        throw new IOException("can't inspect " + file);
    }

    public static void move(File from, File to) throws IOException {
        mkdir(to.getParentFile());
        if (present(to) || !from.renameTo(to)) throw new IOException("can't move " + from + " to " + to);
        Records.syncFolder(to.getParentFile());
    }

    public interface Finish {
        void run() throws IOException;
    }

    /** Keep displaced files until every title, metadata file, extdata and final marker are in place. */
    public static final class Transfer {
        private final List<Part> parts = new ArrayList<>();

        public void add(File staged, File live, File old) {
            parts.add(new Part(staged, live, old));
        }

        public void install(Finish finish) throws IOException {
            if (parts.isEmpty()) throw new IOException("nothing staged");
            try {
                for (Part part : parts) {
                    if (present(part.old)) throw new IOException("previous save still in " + part.old);
                    if (present(part.live)) {
                        move(part.live, part.old);
                        part.saved = true;
                    }
                    move(part.staged, part.live);
                    part.installed = true;
                }
                finish.run();
            } catch (IOException | RuntimeException failure) {
                for (int i = parts.size() - 1; i >= 0; --i) {
                    Part part = parts.get(i);
                    try {
                        if (part.installed) move(part.live, part.staged);
                        if (part.saved) move(part.old, part.live);
                    } catch (IOException | RuntimeException recovery) {
                        failure.addSuppressed(recovery);
                    }
                }
                throw failure;
            }
        }
    }

    private static final class Part {
        final File staged, live, old;
        boolean saved, installed;

        Part(File staged, File live, File old) {
            this.staged = staged;
            this.live = live;
            this.old = old;
        }
    }
}
