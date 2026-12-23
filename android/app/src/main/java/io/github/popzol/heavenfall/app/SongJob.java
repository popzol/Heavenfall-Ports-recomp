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
import java.util.concurrent.atomic.AtomicBoolean;

import io.github.popzol.heavenfall.LauncherMod;
import io.github.popzol.heavenfall.SongLibrary;
import io.github.popzol.heavenfall.SongProblem;
import io.github.popzol.heavenfall.SongSettings;
import io.github.popzol.heavenfall.SongsPresenter;
import io.github.popzol.heavenfall.Text;

/**
 * Adding one song, on a thread of its own that outlives the screen: the file decoded into the app's private storage, the
 * kernel over it, the finished song into the library. One at a time in the process: each needs the memory for itself.
 * All of it is asked, answered and told on the main thread but the work.
 *
 * <p>Memory: the decoded audio and the song's file are mapped files, so what is held is the kernel's own
 * ({@link SongSettings#kernelBytes}): 157 MB for ten minutes.
 */
final class SongJob {
    enum Stage { IDLE, READING, MAKING, STOPPING }

    interface Listener {
        /** Something of the job changed: {@link #stage}, {@link #permille} or {@link #takeOutcome}. */
        void onSongJob();
    }

    private static final String TAG = "Heavenfall";
    private static final String WORK = "songs_work";
    private static final SongJob INSTANCE = new SongJob();

    private final Handler main = new Handler(Looper.getMainLooper());
    private Stage stage = Stage.IDLE;
    private int permille = -1;
    private Text outcome;
    private AtomicBoolean cancel;
    private Listener listener;

    private SongJob() {
    }

    static SongJob get() {
        return INSTANCE;
    }

    /** The screen that shows the job, or null when it goes. */
    void listen(Listener l) {
        listener = l;
    }

    Stage stage() {
        return stage;
    }

    /** How much of the file is read, 0 to 1000; -1 when that is not known. */
    int permille() {
        return permille;
    }

    /** What the last job came to, once; null when there is nothing new to say. */
    Text takeOutcome() {
        Text t = outcome;
        outcome = null;
        return t;
    }

    void start(Context context, Uri source, String title, boolean auto) {
        if (stage != Stage.IDLE) return;
        Context c = context.getApplicationContext();
        AtomicBoolean stop = new AtomicBoolean();
        cancel = stop;
        outcome = null;
        permille = -1;
        stage = Stage.READING;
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
            } catch (IOException | RuntimeException | UnsatisfiedLinkError e) {
                Log.e(TAG, "song: not made", e);
                boolean space = c.getFilesDir().getUsableSpace() < Config.tuning(c).songs.freeMarginBytes;
                said = (space ? SongProblem.SPACE : SongProblem.FAILED).text(Config.songs(c));
            }
            clean(c);
            Text told = said;
            main.post(() -> {
                stage = Stage.IDLE;
                outcome = told;
                tell();
            });
        }, "song");
        worker.start();
        tell();
    }

    /** Stops the reading at once; the kernel ends by itself and its song is thrown away. */
    void cancel() {
        if (stage == Stage.IDLE || cancel == null) return;
        cancel.set(true);
        stage = Stage.STOPPING;
        tell();
    }

    private void tell() {
        if (listener != null) listener.onSongJob();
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
        if (SongsPresenter.full(library.list(), settings)) throw new SongDecoder.ProblemException(SongProblem.FULL, "no slot");
        File work = clean(c);
        File pcm = new File(work, "decoded.pcm"), made = new File(work, "made.mca");
        int[] last = {-1};
        SongDecoder.Decoded audio = SongDecoder.decode(c, source, pcm, Config.tuning(c).songs, stop, at -> {
            if (at / 10 == last[0]) return;   // (the bar moves by hundredths: the decoder gives dozens of blocks a second)
            last[0] = at / 10;
            show(Stage.READING, at);
        });
        needMemory(c, audio, settings);
        if (stop.get()) throw new SongDecoder.CancelledException();
        show(Stage.MAKING, -1);
        long[] result = new long[SongNative.RESULT];
        int status;
        try (ParcelFileDescriptor in = ParcelFileDescriptor.open(pcm, ParcelFileDescriptor.MODE_READ_ONLY);
             ParcelFileDescriptor out = ParcelFileDescriptor.open(made, ParcelFileDescriptor.MODE_READ_WRITE
                     | ParcelFileDescriptor.MODE_CREATE | ParcelFileDescriptor.MODE_TRUNCATE)) {
            status = SongNative.make(in.getFd(), audio.frames, audio.rate, audio.channels,
                    auto ? SongNative.AUTO : SongNative.WHOLE, settings.limits(), settings.tuning(), out.getFd(), result);
        }
        if (stop.get()) throw new SongDecoder.CancelledException();
        SongProblem problem = SongProblem.of(status);
        if (problem != null) {
            throw new SongDecoder.ProblemException(problem, "status " + status + ", faults " + result[SongNative.FAULTS]);
        }
        if (made.length() != result[SongNative.SIZE]) throw new IOException("the song's file is cut short");
        SongLibrary.Song song = library.add(made, title);
        Log.i(TAG, "song: slot " + song.slot + ", " + audio.frames + " samples at " + audio.rate + " Hz, " + song.size + " bytes");
        return SongsPresenter.added(song, result[SongNative.FELL_BACK] != 0);
    }

    /** Refused here, in words, rather than by Android ending the app half way. */
    private static void needMemory(Context c, SongDecoder.Decoded audio, SongSettings settings) throws SongDecoder.ProblemException {
        long need = settings.kernelBytes(audio.frames / (double) audio.rate);
        ActivityManager.MemoryInfo info = new ActivityManager.MemoryInfo();
        c.getSystemService(ActivityManager.class).getMemoryInfo(info);
        if (info.availMem - info.threshold < need) {
            throw new SongDecoder.ProblemException(SongProblem.MEMORY, "needs " + need + ", free " + info.availMem
                    + ", the system's threshold " + info.threshold);
        }
    }

    static SongLibrary library(Context c) {
        return new SongLibrary(LauncherMod.songsDir(Locations.home(c)), Config.songs(c), Config.songFont(c));
    }

    /** The work folder, empty: its files are up to a hundred megabytes and more. */
    private static File clean(Context c) {
        File work = new File(Locations.base(c), WORK);
        work.mkdirs();
        File[] left = work.listFiles();
        if (left != null) for (File f : left) if (!f.delete()) Log.w(TAG, "song: left behind: " + f);
        return work;
    }
}
