package io.github.popzol.heavenfall;

import java.io.File;
import java.io.IOException;
import java.util.List;

/**
 * Runs one update job: asks for the latest releases, makes the {@link UpdatePlan} and does its steps one after the
 * other, telling {@link JobProgress} to a listener. APP downloads the APK, and once it is there says where its install
 * goes ({@link UpdatePlan#withInstall}: as late as this app can do the rest for the new one); APP_INSTALL hands it to
 * the {@link AppInstaller} (after writing the resume note: installing ends this process, and the installer waits
 * for the player to leave the app first); SET and SHARED download; APPLY makes the mod through
 * the {@link ModApplier} and then writes {@code installed.json}; BUILD runs the {@link LibraryBuilder} and records
 * the library it made. A step that fails or is cancelled leaves what the plan says it leaves, so the same request
 * can be run again and goes on from there. Pure Java: the phone's parts come in through the interfaces.
 */
public final class UpdateRunner {
    /** Where progress goes (called on the job's own thread). */
    public interface Listener {
        void progress(JobProgress progress);
    }

    /** A line for the app's log. */
    public interface Log {
        void line(String line);
    }

    /**
     * The phone's state the build step checks when it starts: the battery (-1, and not charging, when not known). The
     * space and the memory a build needs are the build's own checks, its first ones (named stops: BuildFailures).
     */
    public interface Conditions {
        int batteryPercent();

        boolean charging();
    }

    /** Nothing known: no build is stopped by the phone's state. */
    public static final Conditions UNKNOWN_CONDITIONS = new Conditions() {
        @Override
        public int batteryPercent() {
            return -1;
        }

        @Override
        public boolean charging() {
            return false;
        }
    };

    /** What the runner works with. */
    public static final class Parts {
        public final ReleaseClient client;
        public final Downloader downloader;
        public final AppInstaller appInstaller;
        public final ModApplier applier;
        public final LibraryBuilder builder;
        public final Editions editions;
        public final Tuning tuning;
        public final Log log;
        public final Conditions conditions;
        /** Keeps the save before the update writes anything (see {@link SaveBackup}). */
        public final SaveBackup saveBackup;
        /** (E3) What happens to the save when the game changes region (see {@link RegionSave}); null: nothing is done. */
        public final RegionSave regionSave;

        public Parts(ReleaseClient client, Downloader downloader, AppInstaller appInstaller, ModApplier applier,
                     LibraryBuilder builder, Editions editions, Tuning tuning, Log log, Conditions conditions,
                     SaveBackup saveBackup, RegionSave regionSave) {
            this.client = client;
            this.downloader = downloader;
            this.appInstaller = appInstaller;
            this.applier = applier;
            this.builder = builder;
            this.editions = editions;
            this.tuning = tuning;
            this.conditions = conditions == null ? UNKNOWN_CONDITIONS : conditions;
            this.saveBackup = saveBackup == null ? SaveBackup.NONE : saveBackup;
            this.regionSave = regionSave;
            this.log = log == null ? new Log() {
                @Override
                public void line(String line) {
                }
            } : log;
        }

        public Parts(ReleaseClient client, Downloader downloader, AppInstaller appInstaller, ModApplier applier,
                     LibraryBuilder builder, Editions editions, Tuning tuning, Log log) {
            this(client, downloader, appInstaller, applier, builder, editions, tuning, log, null);
        }

        public Parts(ReleaseClient client, Downloader downloader, AppInstaller appInstaller, ModApplier applier,
                     LibraryBuilder builder, Editions editions, Tuning tuning, Log log, Conditions conditions) {
            this(client, downloader, appInstaller, applier, builder, editions, tuning, log, conditions, null);
        }

        public Parts(ReleaseClient client, Downloader downloader, AppInstaller appInstaller, ModApplier applier,
                     LibraryBuilder builder, Editions editions, Tuning tuning, Log log, Conditions conditions,
                     SaveBackup saveBackup) {
            this(client, downloader, appInstaller, applier, builder, editions, tuning, log, conditions, saveBackup, null);
        }
    }

    private static final long PUBLISH_EVERY_MS = 200;

    private final Parts parts;
    private final Listener listener;

    public UpdateRunner(Parts parts, Listener listener) {
        this.parts = parts;
        this.listener = listener;
    }

    /** Runs the job to its end and returns the last progress (DONE, RESTARTING, FAILED or CANCELLED). */
    public JobProgress run(UpdateRequest request, Control control) {
        Run run = new Run(request, control);
        try {
            run.execute();
        } catch (UpdateException e) {
            run.stopped(e);
        } catch (RuntimeException e) {
            parts.log.line("update job: unexpected " + e);
            run.stopped(new UpdateException(UpdateFailure.UNEXPECTED, e.getClass().getSimpleName(), e));
        }
        return run.last;
    }

    private final class Run {
        final UpdateRequest request;
        final JobPaths paths;
        final Control control;
        UpdatePlan plan;
        /** Work is left for the new app after the app's install (the bar says so while the install waits). */
        boolean moreAfterInstall;
        /** The save was kept for this job (see {@link #saveKept}). */
        boolean savedUp;
        int index;
        JobProgress last = JobProgress.IDLE;
        Text lastState;
        int lastPermille = -1;
        long lastTime;
        Installed installed;
        /** The running step's own measure of its time left ({@link Fraction#msLeft}); -1 when it has none. */
        volatile long stepMsLeft = -1;

        Run(UpdateRequest request, Control control) {
            this.request = request;
            this.paths = request.paths;
            this.control = control;
        }

        void execute() throws UpdateException {
            publish(JobProgress.Phase.RUNNING, request.basePermille, new Text("hf_state_job_checking"), 0, null, 0, 0, true);
            parts.log.line("update job: " + request.editionId + ", app " + request.appVersion + ", base " + request.basePermille);
            Editions.Edition edition = parts.editions.byId(request.editionId);
            if (edition == null) throw new UpdateException(UpdateFailure.UNEXPECTED, "edition " + request.editionId);
            writeText(paths.jobFile, request.toJson());
            ByHandInstall.forget(paths.places);   // (a refused install's offer: this job decides again)
            UpdateCheck.Latest latest = request.forceBuild ? null : UpdateCheck.fetch(parts.client, parts.editions, edition);
            control.check();
            installed = UpdateCheck.readInstalled(paths.installedFile);
            if (installed != null && !installed.edition.equals(edition.id)) installed = null;
            LibraryBuilder.State library = parts.builder.state();
            HomeModel.Library state = installed == null ? Installed.libraryStateWithoutRecord(library.present)
                    : installed.libraryState(library.present, library.id, parts.builder.wantedId(),
                            library.matches(installed));
            UpdatePlan.Input input = UpdateCheck.planInput(latest, parts.editions, request, installed, state);
            plan = UpdatePlan.make(edition.id, input, parts.tuning);
            if (plan.status == UpdatePlan.Status.REFUSED) {
                if (plan.refusal == UpdatePlan.Refusal.NO_RELEASE && latest != null && latest.mod.failure != null) {
                    throw latest.mod.failure;
                }
                throw new UpdateException(plan.refusal);
            }
            if (plan.has(UpdatePlan.StepKind.APPLY)) {
                // A release fetched again after Home (or on resume) may no longer carry a set the player kept.
                if (installed != null && ((installed.withXx && request.xx && !plan.withXx)
                        || (installed.withMh4g && request.mh4g && !plan.withMh4g))) {
                    throw new UpdateException(UpdatePlan.Refusal.NO_SET);
                }
                if (plan.withXx && (paths.xxDump == null || !paths.xxDump.isFile())) {
                    throw BuilderApplier.exception(ApplyError.of(ApplyError.Failure.XX_NEEDED), null);
                }
                if (plan.withMh4g && (paths.mh4gDump == null || !paths.mh4gDump.isFile())) {
                    throw BuilderApplier.exception(ApplyError.of(ApplyError.Failure.MH4G_NEEDED), null);
                }
            }
            if (!plan.has(UpdatePlan.StepKind.APP)) {
                delete(new File(paths.downloads, parts.editions.app().apk));
                delete(Downloader.partOf(paths.downloads, parts.editions.app().apk));
            }
            if (plan.status == UpdatePlan.Status.UP_TO_DATE) {
                done();
                return;
            }
            File set = null;
            File variantSet = null;   // heavenfall (A16)
            File shared = null;
            ReleaseRules.Release release = latest == null ? null : latest.mod.release;
            for (index = 0; index < plan.steps().size(); index++) {
                UpdatePlan.Step step = plan.steps().get(index);
                control.check();
                if (step.kind == UpdatePlan.StepKind.APPLY || step.kind == UpdatePlan.StepKind.APP_INSTALL) saveKept();
                Text label = new Text(step.kind.labelKey());
                switch (step.kind) {
                    case APP:
                        download(step, label, 0, 1);
                        placeInstall();
                        break;
                    case APP_INSTALL:
                        installApp(step);
                        return;
                    case SET:
                        set = download(step, label, 0, 1);
                        break;
                    case VARIANT:   // heavenfall (A16): the set of the options' variant, applied over the default's
                        variantSet = download(step, label, 0, 1);
                        break;
                    case SHARED:
                        shared = download(step, label, 0, 1);
                        break;
                    case APPLY:
                        try {
                            applyStep(edition, release, input, set, variantSet, shared, label);
                        } catch (UpdateException e) {
                            if (!AppInstallRules.needsNewerApp(e) || !plan.has(UpdatePlan.StepKind.APP_INSTALL)) throw e;
                            // the set is made for the app that is waiting to be installed: it goes first, the rest after it
                            parts.log.line("update job: the set needs the new app, installing it first");
                            plan = plan.withInstall(UpdatePlan.InstallAt.FIRST);
                            moreAfterInstall = true;
                            index = plan.indexOf(UpdatePlan.StepKind.APP_INSTALL) - 1;
                            break;
                        }
                        set = null;
                        variantSet = null;
                        shared = null;
                        break;
                    case BUILD:
                        if (step.conditional && !buildNeeded()) {
                            plan = plan.withoutBuild();
                            index--;   // the step after the build (the app's install, when it is last) is now here
                        } else {
                            plan = plan.withBuildConfirmed();   // from here the build is in the time left and the count
                            buildStep(label);
                        }
                        break;
                    default:
                        throw new UpdateException(UpdateFailure.UNEXPECTED, String.valueOf(step.kind));
                }
            }
            done();
        }

        /**
         * Keeps the save before the first step that writes the app or the mod (once per job): named after the mod and the
         * app being replaced. A job that goes on after the app's install (its note is there) made its copy before that
         * install, of the same save: it makes no second one, so the copy keeps the old app's name.
         */
        void saveKept() throws UpdateException {
            if (savedUp) return;
            if (!paths.resumeFile.exists()) {
                parts.saveBackup.beforeUpdate(installed != null ? installed.modVersion : "none", request.appVersion);
                parts.log.line("update job: the save kept before the update");
            }
            savedUp = true;
        }

        /**
         * The APK is downloaded: decides where its install goes among the steps. As late as possible: the mod, and the
         * library too when the new app's tools make the same one, are done by this app while the player is in it; the
         * player must leave the app before its install (see {@link AppInstaller}).
         */
        void placeInstall() {
            File apk = new File(paths.downloads, parts.editions.app().apk);
            String apkId = parts.appInstaller.libraryId(apk);
            UpdatePlan.InstallAt at = AppInstallRules.placement(parts.builder.wantedId(), apkId);
            parts.log.line("update job: the app's install goes " + at + " (library of the new app '" + apkId
                    + "', of this one '" + parts.builder.wantedId() + "')");
            plan = plan.withInstall(at);
            // an install that leaves the build to the new app has work after it, whatever this plan lists
            moreAfterInstall = at != UpdatePlan.InstallAt.LAST || plan.stepsAfterInstall();
        }

        /** Installs the downloaded APK (this job ends there: it goes on in the new app, which tells how it ended). */
        void installApp(UpdatePlan.Step step) throws UpdateException {
            File apk = new File(paths.downloads, parts.editions.app().apk);
            Resume note = plan.resumeNote();
            if (note != null) writeText(paths.resumeFile, note.toJson());
            Text leave = new Text(moreAfterInstall ? "hf_state_job_leave_app_then" : "hf_state_job_leave_app_last");
            try {
                parts.appInstaller.install(apk, control, new AppInstaller.Waiting() {
                    @Override
                    public void needsConfirmation() {
                        publishStep(0, new Text("hf_state_job_confirm_install"));
                    }

                    @Override
                    public void waitingToLeave() {
                        publishStep(0, leave);
                    }

                    @Override
                    public void installing() {
                        publishStep(0.5, new Text("hf_state_job_installing_app"));
                    }
                });
            } catch (UpdateException e) {
                delete(paths.resumeFile);
                if (e.failure == UpdateFailure.SELF_REFUSED && note != null) keepForTheButton(note);
                throw e;
            }
            publish(JobProgress.Phase.RESTARTING, lastPermille, new Text("hf_state_job_restarting"), 0, step.kind,
                    index + 1, plan.stepCount(), true);
        }

        /**
         * The phone did not let the app install itself (B367): the job ends here, with the APK kept and the note the
         * new app would go on from, for Home's button Install the new version ({@link ByHandInstall}). Nothing is
         * resumed or waited for: the player's tap hands the APK to Android's own installer.
         */
        void keepForTheButton(Resume note) {
            try {
                ByHandInstall.remember(paths.places, note);
                parts.log.line("update job: the install of the app is left to the player's button (APK kept, note kept)");
            } catch (IOException e) {
                parts.log.line("update job: the note for the install button could not be kept: " + e);
            }
        }

        File download(UpdatePlan.Step step, Text label, double from, double span) throws UpdateException {
            return parts.downloader.download(step.asset, paths.downloads, new Fraction() {
                @Override
                public void fraction(double done) {
                    publishStep(from + span * done, label);
                }
            }, control);
        }

        void applyStep(Editions.Edition edition, ReleaseRules.Release release, UpdatePlan.Input input, File set,
                       File variantSet, File shared, Text label) throws UpdateException {
            if (set == null || release == null) throw new UpdateException(UpdateFailure.UNEXPECTED, "apply without a set");
            ModApplier.Applied applied;
            try {
                applied = parts.applier.apply(paths, set, variantSet, shared, plan.withXx, plan.withMh4g, control, new Fraction() {
                    @Override
                    public void fraction(double done) {
                        publishStep(done, label);
                    }
                });
                if (applied == null) throw new UpdateException(UpdateFailure.APPLY_FAILED, "no result");
            } catch (UpdateException e) {
                deleteTree(paths.staging);
                throw e;
            } catch (RuntimeException e) {
                deleteTree(paths.staging);
                throw new UpdateException(UpdateFailure.APPLY_FAILED, e.getClass().getSimpleName(), e);
            }
            String region = request.region;   // (E3) the sets of the player's game's region
            String setName = edition.setName(region, plan.withXx);
            ReleaseRules.Asset setAsset = release.asset(setName);
            // (E3) the game changed region: the save moves with it, after its copy and before the record that says so
            if (installed != null && !installed.region.equals(region)) saveMoved(installed.region, region);
            installed = InstalledStore.after(installed, edition.id, release.tag, setName, setAsset.sha256,
                    plan.withXx, plan.withMh4g, applied.codeSha256, applied.modCodeSha256, plan.variant, region);
            writeText(paths.installedFile, installed.toJson());
            parts.log.line("update job: applied " + release.tag + (plan.withXx ? " with MH XX" : "")
                    + (plan.withMh4g ? " with MH4G" : request.mh4g ? " without MH4G (no matching delta)" : "")
                    + (plan.variant.isEmpty() ? "" : ", variant " + plan.variant));
            deleteTree(paths.staging);
            delete(set);
            if (variantSet != null) delete(variantSet);
            if (shared != null) delete(shared);
        }

        /**
         * (E3) The rule for the save of a game that changed region ({@link RegionSave}): the copy, the move and the one
         * notice the home screen shows once. A copy that cannot be made stops the job before anything moves; the mod
         * is then the new one and the record the old one, so Home offers to make it again and the rule runs again.
         */
        void saveMoved(String from, String to) throws UpdateException {
            if (parts.regionSave == null) return;
            try {
                RegionSave.Result result = parts.regionSave.move(from, to);
                parts.log.line(result.logLine());
                String key = RegionSave.noticeKey(result);
                if (key != null) writeText(new File(paths.installedFile.getParentFile(), RegionSave.NOTICE_FILE), key);
            } catch (RegionSave.Again e) {
                throw new UpdateException(UpdateFailure.START_AGAIN, "save question answered", e);
            } catch (IOException | RuntimeException e) {
                throw new UpdateException(UpdateFailure.BACKUP_FAILED, String.valueOf(e.getMessage()), e);
            }
        }

        boolean buildNeeded() {
            return installed == null
                    || UpdatePlan.buildStillNeeded(installed, parts.builder.state(), parts.builder.wantedId());
        }

        void buildStep(Text label) throws UpdateException {
            if (installed == null) throw new UpdateException(UpdateFailure.BUILD_FAILED, "nothing installed");
            String code = modCodeChecked(paths.modDir, installed);
            conditionsChecked(parts.conditions, parts.tuning);
            LibraryBuilder.Built built = parts.builder.build(paths, control, new Fraction() {
                @Override
                public void fraction(double done) {
                    publishStep(done, label);
                }

                @Override
                public void msLeft(long ms) {
                    stepMsLeft = ms;
                }
            });
            stepMsLeft = -1;
            if (built == null) throw new UpdateException(UpdateFailure.BUILD_FAILED, "no library");
            installed = installed.withLibrary(built.toolsId, code, built.file, built.objectsKey, built.fullBuildSeconds);
            writeText(paths.installedFile, installed.toJson());
            parts.log.line("update job: library built by " + built.toolsId);
        }

        void done() {
            delete(paths.resumeFile);
            delete(paths.jobFile);
            ByHandInstall.forget(paths.places);
            publish(JobProgress.Phase.DONE, 1000, new Text("hf_state_job_done"), 0, null, 0, 0, true);
        }

        void stopped(UpdateException e) {
            parts.log.line("update job: stopped, " + e.getMessage());
            boolean cancelled = e.cancelled();
            UpdatePlan.StepKind kind = plan != null && index < plan.steps().size() ? plan.steps().get(index).kind : null;
            JobProgress.Phase phase = cancelled ? JobProgress.Phase.CANCELLED : JobProgress.Phase.FAILED;
            Text state = new Text(cancelled ? "hf_state_job_cancelled" : "hf_state_job_failed");
            JobProgress p = new JobProgress(phase, Math.max(lastPermille, 0), state, 0, kind,
                    plan == null ? 0 : index + 1, plan == null ? 0 : plan.stepCount(), e.reason, e.advice);
            last = p;
            listener.progress(p);
        }

        // ---- progress

        long downloadMs(long bytes) {
            return bytes * 1000L / (parts.tuning.downloadKibPerSecond * 1024L);
        }

        void publishStep(double stepFraction, Text state) {
            int permille = Math.max(plan.permille(index, stepFraction), lastPermille);   // a plan that changed never sets the bar back
            boolean same = state.equals(lastState);
            if (same && permille == lastPermille) return;
            publish(JobProgress.Phase.RUNNING, permille, state, plan.remainingMs(index, stepFraction, stepMsLeft),
                    plan.steps().get(index).kind, index + 1, plan.stepCount(), !same || stepFraction >= 1.0);
        }

        void publish(JobProgress.Phase phase, int permille, Text state, long msLeft, UpdatePlan.StepKind kind,
                     int number, int count, boolean force) {
            long now = System.currentTimeMillis();
            if (!force && now - lastTime < PUBLISH_EVERY_MS) return;
            lastTime = now;
            lastPermille = permille;
            lastState = state;
            JobProgress p = new JobProgress(phase, permille, state, msLeft, kind, number, count, null, null);
            last = p;
            listener.progress(p);
        }
    }

    // ---- what a build needs

    /**
     * The installed mod's code digest, checked against the one {@code installed.json} recorded when the mod was made:
     * a library is only ever built from that code. A mod changed since, or gone, is {@link UpdateFailure#MOD_CHANGED}
     * (the home screen then offers Reinstall).
     */
    static String modCodeChecked(File modDir, Installed installed) throws UpdateException {
        String code;
        try {
            code = ModCode.digest(modDir);
        } catch (IOException e) {
            throw new UpdateException(UpdateFailure.MOD_CHANGED, e.getClass().getSimpleName(), e);
        }
        if (code == null || !code.equals(installed.modCodeSha256)) {
            throw new UpdateException(UpdateFailure.MOD_CHANGED, code == null ? "no mod code" : "mod code changed");
        }
        return code;
    }

    /**
     * The battery (unless charging) against the tuning, when the build step starts. The space and the memory are the
     * build's own first checks, against its own numbers (config/build_tuning.json), with the room its own files give.
     */
    static void conditionsChecked(Conditions c, Tuning tuning) throws UpdateException {
        int battery = c.batteryPercent();
        if (battery >= 0 && !c.charging() && battery < tuning.minBatteryPercent) {
            throw new UpdateException(UpdateFailure.BUILD_BATTERY, "battery " + battery);
        }
    }

    // ---- files

    /** Writes {@code text} to {@code file} whole or not at all ({@link Records#write}). */
    static void writeText(File file, String text) throws UpdateException {
        try {
            Records.write(file, text);
        } catch (IOException e) {
            throw new UpdateException(UpdateFailure.CANNOT_WRITE, file.getName(), e);
        }
    }

    static void delete(File file) {
        if (file.exists() && !file.delete()) file.deleteOnExit();
    }

    static void deleteTree(File file) {
        File[] children = file.listFiles();
        if (children != null) {
            for (File child : children) deleteTree(child);
        }
        delete(file);
    }
}
