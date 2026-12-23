package io.github.popzol.heavenfall.app;

import android.app.ActivityManager;
import android.content.Context;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.util.Log;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.atomic.AtomicBoolean;

import io.github.popzol.heavenfall.GameOpen;
import io.github.popzol.heavenfall.LauncherMod;
import io.github.popzol.heavenfall.Records;
import io.github.popzol.heavenfall.SongLibrary;
import io.github.popzol.heavenfall.SongMaking;
import io.github.popzol.heavenfall.SongProblem;
import io.github.popzol.heavenfall.SongSettings;
import io.github.popzol.heavenfall.SongWork;
import io.github.popzol.heavenfall.SongsPresenter;
import io.github.popzol.heavenfall.Text;

/**
 * Adding one song, on a thread of its own that outlives the screen: the file decoded into the app's private storage, the
 * kernel over it, the finished song into the library. One at a time in the process: each needs the memory for itself.
 * All of it is asked, answered and told on the main thread but the work.
 *
 * <p>Memory: the decoded audio and the song's file are mapped files, so what is held is the kernel's own
 * ({@link SongSettings#kernelBytes}): 157 MB for ten minutes in stereo.
 *
 * <p>While it runs {@link SongWork} says so to the rest of the app, which waits or refuses in words. What still ends the
 * process (Android short of memory, the player closing the app) leaves {@link #MARK}: the page then says which song was
 * lost ({@link #takeCut}).
 */
final class SongJob {
    enum Stage { IDLE, READING, MAKING, STOPPING }

    interface Listener {
        /** Something of the job changed: {@link #stage}, {@link #permille} or {@link #outcome}. */
        void onSongJob();
    }

    private static final String TAG = "Heavenfall";
    private static final String WORK = "songs_work";
    /** There while a song is made: its number and its title. */
    private static final String MARK = "songs_job.txt";
    private static final Object WORK_LOCK = new Object();
    private static final SongJob INSTANCE = new SongJob();

    private final Handler main = new Handler(Looper.getMainLooper());
    private final List<Listener> listeners = new ArrayList<>();
    private Stage stage = Stage.IDLE;
    private int permille = -1;
    private Text outcome;
    private AtomicBoolean cancel;

    private SongJob() {
    }

    static SongJob get() {
        return INSTANCE;
    }

    void listen(Listener l) {
        if (!listeners.contains(l)) listeners.add(l);
    }

    void forget(Listener l) {
        listeners.remove(l);
    }

    Stage stage() {
        return stage;
    }

    /** How much of the file is read, 0 to 1000; -1 when that is not known. */
    int permille() {
        return permille;
    }

    /** What the last job came to, until the page is left or another job starts; null when there is nothing to say. */
    Text outcome() {
        return outcome;
    }

    void say(Text t) {
        outcome = t;
    }

    /** Starts the job; what keeps it from starting, or null. */
    Text start(Context context, Uri source, String title, boolean auto) {
        if (stage != Stage.IDLE) return SongsPresenter.BUSY;
        if (GameOpen.isOpen()) return SongsPresenter.GAME_OPEN;
        if (UpdateService.running()) return SongsPresenter.JOB_RUNS;
        Context c = context.getApplicationContext();
        AtomicBoolean stop = new AtomicBoolean();
        cancel = stop;
        outcome = null;
        permille = -1;
        stage = Stage.READING;
        SongWork.started();
        Thread worker = new Thread(() -> {
            Text said = null;
            try {
                said = work(c, source, title, auto, stop);
            } catch (SongDecoder.CancelledException e) {
                Log.i(TAG, "song: cancelled");
            } catch (SongDecoder.ProblemException e) {
                Log.w(TAG, "song: " + e.problem + ": " + e.getMessage());
                said = e.problem.text(Config.songs(c));
            } catch (SongLibrary.FullException e) {
                said = SongProblem.FULL.text(Config.songs(c));
            } catch (SongLibrary.DamagedException e) {
                Log.w(TAG, "song: " + e.getMessage());
                said = SongsPresenter.damaged(e.later);
            } catch (IOException | RuntimeException | LinkageError | OutOfMemoryError e) {
                Log.e(TAG, "song: not made", e);
                boolean space = c.getFilesDir().getUsableSpace() < Config.tuning(c).songs.freeMarginBytes;
                said = (space ? SongProblem.SPACE : SongProblem.FAILED).text(Config.songs(c));
            }
            clean(c);
            Records.delete(mark(c));
            Text told = said;
            main.post(() -> {
                stage = Stage.IDLE;
                outcome = told;
                SongWork.ended();
                tell();
            });
        }, "song");
        worker.start();
        tell();
        return null;
    }

    /** Stops the reading at once; the kernel ends by itself and its song is thrown away. */
    void cancel() {
        if (stage == Stage.IDLE || cancel == null) return;
        cancel.set(true);
        stage = Stage.STOPPING;
        tell();
    }

    private void tell() {
        for (Listener l : new ArrayList<>(listeners)) l.onSongJob();
    }

    private void show(Stage s, int at) {
        main.post(() -> {
            if (stage == Stage.IDLE || stage == Stage.STOPPING) return;
            stage = s;
            permille = at;
            tell();
        });
    }

    // ---- the worker's

    private Text work(Context c, Uri source, String title, boolean auto, AtomicBoolean stop)
            throws SongDecoder.ProblemException, SongDecoder.CancelledException, IOException {
        SongSettings settings = Config.songs(c);
        SongLibrary library = library(c);
        if (SongsPresenter.full(library.repair(), settings)) throw new SongDecoder.ProblemException(SongProblem.FULL, "no slot");
        Records.write(mark(c), library.nextNumber() + "\n" + title);
        File work = clean(c);
        File pcm = new File(work, "decoded.pcm"), made = new File(work, "made.mca");
        int[] last = {-1};
        SongDecoder.Decoded audio = SongDecoder.decode(c, source, pcm, Config.tuning(c).songs, stop, at -> {
            if (at / 10 == last[0]) return;   // (the bar moves by hundredths: the decoder gives dozens of blocks a second)
            last[0] = at / 10;
            show(Stage.READING, at);
        });
        show(Stage.MAKING, -1);
        SongMaking.Outcome song;
        try (ParcelFileDescriptor in = ParcelFileDescriptor.open(pcm, ParcelFileDescriptor.MODE_READ_ONLY);
             ParcelFileDescriptor out = ParcelFileDescriptor.open(made, ParcelFileDescriptor.MODE_READ_WRITE
                     | ParcelFileDescriptor.MODE_CREATE | ParcelFileDescriptor.MODE_TRUNCATE)) {
            song = SongMaking.run(new SongNative(in.getFd(), out.getFd(), audio, settings), auto, audio.channels,
                    need -> free(c, need), stop::get);
        }
        if (song.cancelled || stop.get()) throw new SongDecoder.CancelledException();
        if (song.problem != null) throw new SongDecoder.ProblemException(song.problem, song.detail);
        if (made.length() != song.size) throw new IOException("the song's file is cut short");
        SongLibrary.Song added = library.add(made, title);
        Log.i(TAG, "song: slot " + added.slot + ", " + audio.frames + " samples at " + audio.rate + " Hz, " + added.size + " bytes");
        return SongsPresenter.added(added, song.fellBack);
    }

    /** Whether Android has {@code need} bytes to give: refused in words, rather than by Android ending the app half way. */
    private static boolean free(Context c, long need) {
        ActivityManager.MemoryInfo info = new ActivityManager.MemoryInfo();
        c.getSystemService(ActivityManager.class).getMemoryInfo(info);
        Log.i(TAG, "song: needs " + need + " bytes, free " + info.availMem + ", the system's threshold " + info.threshold);
        return info.availMem - info.threshold >= need;
    }

    static SongLibrary library(Context c) {
        return new SongLibrary(LauncherMod.songsDir(Locations.home(c)), new File(Locations.base(c), SongLibrary.RECORD),
                Config.songs(c), Config.songFont(c));
    }

    // ---- what a job that was cut leaves

    private static File mark(Context c) {
        return new File(Locations.base(c), MARK);
    }

    /**
     * With no job running: the work files of one that was cut go, and what it left in the library is put right
     * ({@link SongLibrary#repair}); the songs. With the game open only the songs are read. Off the main thread.
     */
    static List<SongLibrary.Song> tidy(Context c) throws IOException {
        if (GameOpen.isOpen() || SongWork.isBusy()) return library(c).list();
        synchronized (WORK_LOCK) {
            if (!SongWork.isBusy()) empty(new File(Locations.base(c), WORK));
        }
        return library(c).repair();
    }

    /** The song that was being made when the app was closed, once, in words; null when none was. After {@link #tidy}. */
    static Text takeCut(Context c, List<SongLibrary.Song> songs) {
        if (SongWork.isBusy()) return null;
        String text = Records.read(mark(c));
        if (text == null || !Records.delete(mark(c))) return null;
        int cut = text.indexOf('\n');
        String number = cut < 0 ? "" : text.substring(0, cut), title = text.substring(cut + 1);
        for (SongLibrary.Song s : songs) if (String.valueOf(s.number).equals(number)) return SongsPresenter.added(s, false);
        return SongsPresenter.cut(title);
    }

    /** The work folder, empty: its files are up to a hundred megabytes and more. */
    private static File clean(Context c) {
        File work = new File(Locations.base(c), WORK);
        synchronized (WORK_LOCK) {
            work.mkdirs();
            empty(work);
        }
        return work;
    }

    private static void empty(File work) {
        File[] left = work.listFiles();
        if (left == null) return;
        for (File f : left) {
            try {
                Files.deleteIfExists(f.toPath());
            } catch (IOException e) {
                Log.w(TAG, "song: left behind: " + e);
            }
        }
    }
}
