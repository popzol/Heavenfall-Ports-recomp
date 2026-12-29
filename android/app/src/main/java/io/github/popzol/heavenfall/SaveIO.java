package io.github.popzol.heavenfall;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.ArrayList;
import java.util.List;

/** Save files are replaced only after their contents have reached disk and the file has closed. */
public final class SaveIO {
    private SaveIO() {}

    interface Writer {
        void write(FileOutputStream file) throws IOException;
    }

    private static void mkdir(File dir) throws IOException {
        if (dir.isDirectory()) return;
        File parent = dir.getAbsoluteFile().getParentFile();
        if (parent == null) throw new IOException("can't make " + dir);
        mkdir(parent);
        if (!dir.mkdir() && !dir.isDirectory()) throw new IOException("can't make " + dir);
        Records.requireSync(parent);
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
            Records.requireSync(dir);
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
        if (Files.isSymbolicLink(src.toPath())) throw new IOException("unexpected link " + src);
        if (!src.isDirectory()) {
            copy(src, dst);
            return;
        }
        mkdir(dst);
        File[] files = src.listFiles();
        if (files == null) throw new IOException("can't read " + src);
        for (File file : files) {
            if (file.getName().startsWith(".mh4n-")) continue;
            copyTree(file, new File(dst, file.getName()));
        }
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

    /** A partial or hunterless backup must never retire the last complete one. */
    public static boolean covers(File previous, File next) {
        File[] files = previous.listFiles();
        if (files == null) return false;
        for (File f : files) {
            File replacement = new File(next, f.getName());
            if (f.isDirectory()) {
                if (!covers(f, replacement)) return false;
            } else if (f.getName().matches("system|user[123]|hfx[uc][123][ab]") && f.length() > 0
                    && (!replacement.isFile() || replacement.length() < f.length())) return false;
        }
        return true;
    }

    public static void verify(InputStream actual, File expected) throws IOException {
        if (actual == null) throw new IOException("missing copy of " + expected);
        try (FileInputStream in = new FileInputStream(expected)) {
            byte[] a = new byte[65536], b = new byte[65536];
            for (int n; (n = in.read(a)) != -1; ) {
                for (int at = 0; at < n; ) {
                    int got = actual.read(b, at, n - at);
                    if (got < 1) throw new IOException("short copy of " + expected);
                    at += got;
                }
                for (int i = 0; i < n; i++) if (a[i] != b[i]) throw new IOException("changed " + expected);
            }
            if (actual.read() != -1) throw new IOException("long copy of " + expected);
        }
    }

    public static void same(File src, File dst) throws IOException {
        if (!present(src) && !present(dst)) return;
        if (!src.isDirectory()) {
            try (FileInputStream in = new FileInputStream(dst)) {
                verify(in, src);
            }
            return;
        }
        String[] names = src.list((dir, name) -> !name.startsWith(".mh4n-")), copy = dst.list();
        if (names == null || copy == null || names.length != copy.length) throw new IOException("changed " + src);
        for (String name : names) same(new File(src, name), new File(dst, name));
    }

    public static void move(File from, File to) throws IOException {
        mkdir(to.getParentFile());
        if (present(to)) throw new IOException("occupied " + to);
        Files.move(from.toPath(), to.toPath(), StandardCopyOption.ATOMIC_MOVE);
        Records.requireSync(to.getParentFile());
        if (!to.getParentFile().equals(from.getParentFile())) Records.requireSync(from.getParentFile());
    }

    public static void consume(File file) throws IOException {
        Files.delete(file.toPath());
        Records.requireSync(file.getParentFile());
    }

    public interface Finish {
        void run() throws IOException;
    }

    private static File inside(File root, String name) throws IOException {
        File file = new File(root, name);
        if (name.isEmpty() || name.contains("\\") || name.contains(":") || name.contains("\n") || name.contains("\r")
                || !file.getCanonicalFile().toPath().startsWith(root.getCanonicalFile().toPath())
                || Arrays.asList(name.split("/")).contains("..") || Arrays.asList(name.split("/")).contains("."))
            throw new IOException("invalid save path " + name);
        return file;
    }

    private static void clear(File file) throws IOException {
        if (!present(file)) return;
        if (Files.isSymbolicLink(file.toPath())) throw new IOException("unexpected link " + file);
        if (file.isDirectory()) {
            File[] files = file.listFiles();
            if (files == null) throw new IOException("unreadable " + file);
            for (File child : files) clear(child);
        }
        Files.delete(file.toPath());
    }

    // Same HF1 manifest as save_journal.h. Only a committed generation may
    // retire its predecessor. Undo is safe to interrupt after either rename.
    public static synchronized void recover(File root) throws IOException {
        recover(root, true);
    }

    private static void recover(File root, boolean restart) throws IOException {
        File pending = new File(root, ".mh4n-txn"), done = new File(root, ".mh4n-done");
        if (present(done)) {
            if (present(pending)) throw new IOException("conflicting save journals in " + root);
            Records.requireSync(root);
            clear(new File(root, ".mh4n-prior"));
            consume(done);
        }
        if (!present(pending)) return;
        List<String> plan = Files.readAllLines(pending.toPath(), StandardCharsets.UTF_8);
        if (plan.size() < 6 || (plan.size() - 2) % 4 != 0 || !plan.get(0).equals("HF1")
                || !plan.get(plan.size() - 1).equals("end")) throw new IOException("incomplete " + pending);
        for (int i = plan.size() - 5; i > 0; i -= 4) {
            File live = inside(root, plan.get(i + 2)), old = inside(root, plan.get(i + 3));
            if (plan.get(i).equals("1") && !present(old)) {
                if (!present(live)) throw new IOException("missing " + live);
                continue;
            }
            if (!plan.get(i).matches("[01]")) throw new IOException("bad " + pending);
            if (present(live)) {
                File stage = plan.get(i + 1).isEmpty() ? null : inside(root, plan.get(i + 1));
                // Keep anything 1.3.0 could have written while a move was
                // interrupted. A region's real source still goes back in place.
                String src = plan.get(i + 1);
                boolean scratch = src.startsWith(".mh4") || src.endsWith(".importing");
                if (stage == null || (restart && scratch) || present(stage))
                    stage = unique(new File(root, ".mh4n-rescued/0"));
                move(live, stage);
            }
            if (present(old)) move(old, live);
        }
        consume(pending);
    }

    public static final class Transfer {
        private final List<Part> parts = new ArrayList<>();
        private File root;

        public Transfer(File root) { this.root = root; }
        public Transfer() {}

        public void add(File staged, File live, File old) {
            if (root == null) root = old.getParentFile().getParentFile();
            parts.add(new Part(staged, live, old));
        }

        public void install(Finish finish) throws IOException {
            synchronized (SaveIO.class) {
                installLocked(finish);
            }
        }

        private void installLocked(Finish finish) throws IOException {
            if (parts.isEmpty()) throw new IOException("nothing staged");
            recover(root);
            StringBuilder plan = new StringBuilder("HF1\n");
            for (Part p : parts) {
                if (present(p.old) || (p.staged != null && !present(p.staged))) throw new IOException("incomplete transfer " + p.live);
                p.saved = present(p.live);
                plan.append(p.saved ? "1\n" : "0\n");
                for (File f : new File[]{p.staged, p.live, p.old}) {
                    if (f != null) {
                        String name = root.toPath().relativize(f.toPath()).toString().replace(File.separatorChar, '/');
                        inside(root, name);
                        plan.append(name);
                    }
                    plan.append('\n');
                }
                mkdir(p.old.getParentFile());
                mkdir(p.live.getParentFile());
            }
            File pending = new File(root, ".mh4n-txn");
            write(pending, plan.append("end\n").toString().getBytes(StandardCharsets.UTF_8));
            try {
                for (Part p : parts) {
                    if (p.saved) move(p.live, p.old);
                    if (p.staged != null) move(p.staged, p.live);
                }
                finish.run();
                move(pending, new File(root, ".mh4n-done"));
            } catch (IOException | RuntimeException failure) {
                try {
                    recover(root, false);
                } catch (IOException | RuntimeException recovery) {
                    IOException blocked = new IOException("Save recovery pending at " + root, failure);
                    blocked.addSuppressed(recovery);
                    throw blocked;
                }
                throw failure;
            }
            recover(root);
        }
    }

    private static final class Part {
        final File staged, live, old;
        boolean saved;

        Part(File staged, File live, File old) {
            this.staged = staged;
            this.live = live;
            this.old = old;
        }
    }
}
