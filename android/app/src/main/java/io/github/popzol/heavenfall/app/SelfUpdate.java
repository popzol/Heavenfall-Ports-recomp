package io.github.popzol.heavenfall.app;

import android.app.ActivityManager;
import android.content.Context;
import android.content.Intent;
import android.content.IntentSender;
import android.content.pm.PackageInfo;
import android.content.pm.PackageInstaller;
import android.content.pm.PackageManager;
import android.content.pm.SigningInfo;
import android.app.PendingIntent;
import android.os.Build;
import android.provider.Settings;
import android.util.Log;
import android.net.Uri;
import android.content.pm.Signature;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.HashSet;
import java.util.List;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.TimeUnit;

import io.github.popzol.heavenfall.AppInstaller;
import io.github.popzol.heavenfall.Control;
import io.github.popzol.heavenfall.GameOpen;
import io.github.popzol.heavenfall.LeaveGate;
import io.github.popzol.heavenfall.SelfUpdateRules;
import io.github.popzol.heavenfall.SongWork;
import io.github.popzol.heavenfall.Tuning;
import io.github.popzol.heavenfall.UpdateException;
import io.github.popzol.heavenfall.UpdateFailure;

/**
 * Replaces the running app with a downloaded APK. Before anything is installed the APK must be this app (the same
 * package name), have a higher version code and carry the same signing certificates as the installed app (the
 * SHA-256 of each certificate compared: {@link SelfUpdateRules}). The install is a PackageInstaller session.
 *
 * <p>The APK is written into the session at once, but the session is committed only when the player has left the app
 * ({@link LeaveGate} over {@link #appOnScreen}): committing replaces the APK, and Android then stops the app (the
 * platform's own words: "By default, all installs will result in the package's running processes being killed
 * before the install completes", SessionParams.setDontKillApp) and an app in the background cannot bring its screen
 * back (Android 10's background activity starts), which put the player outside the app with the update going on out
 * of sight. Where Android lets an app update itself without asking (API 31 and later, with the manifest's
 * UPDATE_PACKAGES_WITHOUT_USER_ACTION) the commit installs; otherwise the system's confirmation is kept as a
 * notification (the player is away from the app) and the job waits for the player's answer.
 */
public final class SelfUpdate implements AppInstaller {
    static final String ACTION = "io.github.popzol.heavenfall.INSTALL_RESULT";
    /** How long a session may stay without any answer from the system, and how long the player has to confirm. */
    static final long FIRST_ANSWER_MS = 120_000;
    static final long CONFIRM_MS = 10 * 60_000;

    /** One message of the installer to the waiting job. */
    static final class Result {
        final int status;
        final String message;
        final Intent confirm;

        Result(int status, String message, Intent confirm) {
            this.status = status;
            this.message = message;
            this.confirm = confirm;
        }
    }

    private static final ConcurrentHashMap<Integer, LinkedBlockingQueue<Result>> WAITING = new ConcurrentHashMap<>();

    private final Context context;
    private final Tuning tuning;

    public SelfUpdate(Context context, Tuning tuning) {
        this.context = context.getApplicationContext();
        this.tuning = tuning;
    }

    /** Whether the player allowed this app to install apps (a store-less app asks for it once in Android's settings). */
    public static boolean canInstall(Context c) {
        return c.getPackageManager().canRequestPackageInstalls();
    }

    /** Android's screen where the player allows this app to install apps. */
    public static Intent allowInstallsIntent(Context c) {
        return new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:" + c.getPackageName()))
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
    }

    /** Called by the receiver of the installer's results. */
    static void deliver(Intent intent) {
        int session = intent.getIntExtra(PackageInstaller.EXTRA_SESSION_ID, -1);
        LinkedBlockingQueue<Result> queue = WAITING.get(session);
        int status = intent.getIntExtra(PackageInstaller.EXTRA_STATUS, SelfUpdateRules.STATUS_FAILURE);
        // (B367) every answer of the installer is in the log, with the words the system gave
        Log.w(UpdateService.TAG, "app install: the installer answered session " + session + ": status " + status + " ("
                + statusName(status) + "), message \"" + intent.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE) + "\""
                + (intent.getStringExtra(PackageInstaller.EXTRA_OTHER_PACKAGE_NAME) != null
                        ? ", other package " + intent.getStringExtra(PackageInstaller.EXTRA_OTHER_PACKAGE_NAME) : "")
                + (queue == null ? " (no job was waiting for it)" : ""));
        if (queue == null) return;
        Intent confirm = null;
        if (status == PackageInstaller.STATUS_PENDING_USER_ACTION) {
            confirm = Build.VERSION.SDK_INT >= 33 ? intent.getParcelableExtra(Intent.EXTRA_INTENT, Intent.class)
                    : intent.getParcelableExtra(Intent.EXTRA_INTENT);
        }
        queue.offer(new Result(status, String.valueOf(intent.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE)),
                confirm));
    }

    /** The name of an installer status, for the log. */
    static String statusName(int status) {
        switch (status) {
            case PackageInstaller.STATUS_PENDING_USER_ACTION: return "PENDING_USER_ACTION";
            case PackageInstaller.STATUS_SUCCESS: return "SUCCESS";
            case PackageInstaller.STATUS_FAILURE: return "FAILURE";
            case PackageInstaller.STATUS_FAILURE_BLOCKED: return "FAILURE_BLOCKED";
            case PackageInstaller.STATUS_FAILURE_ABORTED: return "FAILURE_ABORTED";
            case PackageInstaller.STATUS_FAILURE_INVALID: return "FAILURE_INVALID";
            case PackageInstaller.STATUS_FAILURE_CONFLICT: return "FAILURE_CONFLICT";
            case PackageInstaller.STATUS_FAILURE_STORAGE: return "FAILURE_STORAGE";
            case PackageInstaller.STATUS_FAILURE_INCOMPATIBLE: return "FAILURE_INCOMPATIBLE";
            case PackageInstaller.STATUS_FAILURE_TIMEOUT: return "FAILURE_TIMEOUT";
            default: return "unknown";
        }
    }

    /** The phone and who installed this app, for the log (B367: a refusal depends on the maker and the installer of record). */
    static String phoneFacts(Context c) {
        StringBuilder s = new StringBuilder("brand " + Build.BRAND + ", manufacturer " + Build.MANUFACTURER + ", model "
                + Build.MODEL + ", Android " + Build.VERSION.RELEASE + " (API " + Build.VERSION.SDK_INT + ")");
        try {
            PackageManager pm = c.getPackageManager();
            if (Build.VERSION.SDK_INT >= 30) {
                android.content.pm.InstallSourceInfo info = pm.getInstallSourceInfo(c.getPackageName());
                s.append(", installer of record ").append(info.getInstallingPackageName()).append(", initiated by ")
                        .append(info.getInitiatingPackageName());
            } else {
                s.append(", installer of record ").append(pm.getInstallerPackageName(c.getPackageName()));
            }
        } catch (PackageManager.NameNotFoundException | RuntimeException e) {
            s.append(", installer of record unknown (").append(e).append(")");
        }
        return s.toString();
    }

    // ---- the checks

    /** Throws the failure when {@code apk} may not replace this app. */
    public static void verify(Context c, File apk) throws UpdateException {
        PackageManager pm = c.getPackageManager();
        PackageInfo archive = pm.getPackageArchiveInfo(apk.getAbsolutePath(), PackageManager.GET_SIGNING_CERTIFICATES);
        if (archive == null) throw new UpdateException(UpdateFailure.SELF_UNREADABLE, apk.getName());
        PackageInfo installed;
        try {
            installed = pm.getPackageInfo(c.getPackageName(), PackageManager.GET_SIGNING_CERTIFICATES);
        } catch (PackageManager.NameNotFoundException e) {
            throw new UpdateException(UpdateFailure.SELF_FAILED, "own package", e);
        }
        UpdateFailure failure = SelfUpdateRules.check(c.getPackageName(), installed.getLongVersionCode(),
                signers(installed), archive.packageName, archive.getLongVersionCode(), signers(archive));
        if (failure != null) throw new UpdateException(failure, apk.getName());
    }

    /** The SHA-256 of each certificate the package is signed with now. */
    static Set<String> signers(PackageInfo info) {
        Set<String> set = new HashSet<>();
        SigningInfo signing = info.signingInfo;
        if (signing == null) return set;
        Signature[] signatures = signing.getApkContentsSigners();
        if (signatures == null) return set;
        for (Signature s : signatures) set.add(SelfUpdateRules.certificateSha256(s.toByteArray()));
        return set;
    }

    // ---- the install

    @Override
    public void install(File apk, Control control, Waiting waiting) throws UpdateException {
        verify(context, apk);
        // B367: on the brands that refuse the app's silent session (HyperOS) none is made: the player's button hands the
        // APK to Android's installer (ByHandInstall); no waiting for the player to leave, no leaving by itself
        if (SelfUpdateRules.installsByHand(tuning.selfInstallByHandBrands, Build.BRAND, Build.MANUFACTURER)
                || Networks.byHandForced(context)) {
            Log.w(UpdateService.TAG, "app install: this phone installs by hand (" + phoneFacts(context)
                    + "): no silent session, the install button is offered");
            throw new UpdateException(UpdateFailure.SELF_REFUSED, "by hand: " + Build.BRAND + "/" + Build.MANUFACTURER);
        }
        PackageInstaller installer = context.getPackageManager().getPackageInstaller();
        PackageInstaller.SessionParams params = new PackageInstaller.SessionParams(
                PackageInstaller.SessionParams.MODE_FULL_INSTALL);
        params.setAppPackageName(context.getPackageName());
        params.setSize(apk.length());
        if (Build.VERSION.SDK_INT >= 31) {
            params.setRequireUserAction(PackageInstaller.SessionParams.USER_ACTION_NOT_REQUIRED);
        }
        int id;
        try {
            id = installer.createSession(params);
        } catch (IOException | RuntimeException e) {
            throw new UpdateException(UpdateFailure.SELF_FAILED, "session", e);
        }
        LinkedBlockingQueue<Result> queue = new LinkedBlockingQueue<>();
        WAITING.put(id, queue);
        Log.w(UpdateService.TAG, "app install: session " + id + " made, " + (Build.VERSION.SDK_INT >= 31
                ? "no confirmation required (UPDATE_PACKAGES_WITHOUT_USER_ACTION)" : "the system asks for a confirmation")
                + "; " + phoneFacts(context));
        boolean finished = false;
        try {
            write(installer, id, apk);
            awaitLeaving(control, waiting);
            waiting.installing();
            commit(installer, id);
            awaitResult(queue, id, control, waiting);
            finished = true;
        } finally {
            WAITING.remove(id);
            Notes.cancelConfirm(context);
            if (!finished) abandon(installer, id);
        }
    }

    /** The APK goes into the session (nothing is installed until {@link #commit}). */
    private void write(PackageInstaller installer, int id, File apk) throws UpdateException {
        try (PackageInstaller.Session session = installer.openSession(id)) {
            try (InputStream in = new FileInputStream(apk); OutputStream out = session.openWrite("base.apk", 0, apk.length())) {
                byte[] buffer = new byte[64 * 1024];
                int n;
                while ((n = in.read(buffer)) > 0) out.write(buffer, 0, n);
                session.fsync(out);
            }
        } catch (IOException e) {
            String text = String.valueOf(e.getMessage());
            throw new UpdateException(text.contains("ENOSPC") ? UpdateFailure.SELF_STORAGE : UpdateFailure.SELF_FAILED,
                    "write", e);
        } catch (RuntimeException e) {
            throw new UpdateException(UpdateFailure.SELF_FAILED, "write", e);
        }
    }

    /**
     * Waits until the player has left the app (it has stayed off the screen, with no game open and no song being made, for the
     * tuning's quiet time: {@link GameOpen}, {@link SongWork}), telling the job once that it waits. Stops with {@link UpdateFailure#SELF_NOT_LEFT} after the tuning's longest wait: the APK
     * stays downloaded and the next Update goes straight back to this wait.
     */
    private void awaitLeaving(Control control, Waiting waiting) throws UpdateException {
        LeaveGate gate = new LeaveGate(tuning.appLeaveQuietSeconds * 1000L);
        long deadline = System.currentTimeMillis() + tuning.appLeaveWaitMaxSeconds * 1000L;
        boolean told = false;
        while (true) {
            control.check();
            long now = System.currentTimeMillis();
            if (gate.left(appOnScreen(), GameOpen.isOpen() || SongWork.isBusy(), now)) return;
            if (!told) {
                told = true;
                waiting.waitingToLeave();
            }
            if (now > deadline) throw new UpdateException(UpdateFailure.SELF_NOT_LEFT, "install");
            try {
                Thread.sleep(500);
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
                throw new UpdateException(UpdateFailure.INTERRUPTED, "install", e);
            }
        }
    }

    /**
     * Whether the app is on the screen: one of its processes is the foreground UI (importance FOREGROUND, "running
     * the foreground UI; that is, it is the thing currently at the top of the screen that the user is interacting
     * with"). A process that only runs this job's foreground service reports FOREGROUND_SERVICE, a lower rank. An
     * app's own processes are always listed to it (Android 5.1 and later). When Android does not say, the app is
     * taken as away: the update must not wait for ever on a phone that cannot tell.
     */
    private boolean appOnScreen() {
        try {
            ActivityManager am = (ActivityManager) context.getSystemService(Context.ACTIVITY_SERVICE);
            List<ActivityManager.RunningAppProcessInfo> list = am == null ? null : am.getRunningAppProcesses();
            if (list == null) return false;
            for (ActivityManager.RunningAppProcessInfo p : list) {
                if (p.importance <= ActivityManager.RunningAppProcessInfo.IMPORTANCE_FOREGROUND) return true;
            }
            return false;
        } catch (RuntimeException e) {
            return false;
        }
    }

    private void commit(PackageInstaller installer, int id) throws UpdateException {
        try (PackageInstaller.Session session = installer.openSession(id)) {
            Intent result = new Intent(context, InstallResultReceiver.class).setAction(ACTION);
            PendingIntent pi = PendingIntent.getBroadcast(context, id, result,
                    PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_MUTABLE);
            IntentSender sender = pi.getIntentSender();
            session.commit(sender);
        } catch (IOException | RuntimeException e) {
            throw new UpdateException(UpdateFailure.SELF_FAILED, "commit", e);
        }
    }


    private void awaitResult(LinkedBlockingQueue<Result> queue, int id, Control control, Waiting waiting)
                              throws UpdateException {
        long deadline = System.currentTimeMillis() + FIRST_ANSWER_MS;
        boolean asked = false;
        boolean shown = false;   // (the confirmation's screen was started; an app in the background may have none)
        while (true) {
            control.check();
            Result r;
            try {
                r = queue.poll(500, TimeUnit.MILLISECONDS);
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
                throw new UpdateException(UpdateFailure.INTERRUPTED, "install", e);
            }
            if (r == null) {
                if (System.currentTimeMillis() > deadline) throw new UpdateException(UpdateFailure.SELF_NO_ANSWER, "install");
                continue;
            }
            if (r.status == SelfUpdateRules.STATUS_SUCCESS) return;
            if (r.status == SelfUpdateRules.STATUS_PENDING_USER_ACTION) {
                if (!asked) {
                    asked = true;
                    deadline = System.currentTimeMillis() + CONFIRM_MS;
                    waiting.needsConfirmation();
                }
                if (r.confirm != null) {
                    Notes.confirm(context, new Intent(r.confirm), id);
                    try {
                        context.startActivity(new Intent(r.confirm).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
                        shown = true;
                    } catch (RuntimeException e) {
                        // the app is in the background: the notification above is the way to confirm
                    }
                }
                Log.w(UpdateService.TAG, "app install: the installer asks for the player's confirmation (screen started: "
                        + shown + ", notification: " + (r.confirm != null) + ")");
                continue;
            }
            UpdateFailure failure = SelfUpdateRules.forStatus(r.status, r.message, shown);
            Log.w(UpdateService.TAG, "app install: refused with " + failure + " (status " + r.status + ", message \""
                    + r.message + "\", confirmation asked: " + asked + ", shown: " + shown + ")");
            throw new UpdateException(failure, r.message);
        }
    }

    private static void abandon(PackageInstaller installer, int id) {
        try {
            installer.abandonSession(id);
        } catch (RuntimeException ignored) {
            // the session is gone already
        }
    }
}
