package io.github.popzol.heavenfall;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

import org.junit.After;
import org.junit.Before;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;


/** The whole job against a local server and stand-ins for the phone's parts (the installer, the applier, the builder). */
public class UpdateRunnerTest {
    private static final String CODE = Support.sha('c');
    private static final String LIB_ID = "tools-1";

    @Rule
    public TemporaryFolder tmp = new TemporaryFolder();

    private FakeServer server;
    private Editions editions;
    private Editions.Edition beta;
    private JobPaths paths;
    private final List<JobProgress> seen = new ArrayList<>();
    private final Map<String, byte[]> files = new LinkedHashMap<>();

    // the phone's parts
    private final List<String> calls = new ArrayList<>();
    private UpdateException applyFails;
    private UpdateException buildFails;
    private UpdateException installFails;
    private String appliedCode = CODE;
    private boolean libraryPresent;
    /** The phone is on the by-hand list: the installer refuses at once, before it waits for the player to leave. */
    private boolean byHandAtOnce;
    private String libraryId = "";
    private File installedApk;
    private File gameFolder;
    private File libFile;
    private UpdateRunner.Conditions conditions;
    private long buildMsLeft = -1;
    /** The save's backup: what it was told, and the phone's calls made before it (its place among the steps); it may fail. */
    private UpdateException backupFails;
    private final List<String> backups = new ArrayList<>();
    private final List<List<String>> callsBeforeBackup = new ArrayList<>();
    /** (E3) What happens to the save when the game changes region: null (the job does nothing about it) or a rule over test folders. */
    private RegionSave regionSave;
    private final SaveBackup saveBackup = (modVersion, appVersion) -> {
        backups.add(modVersion + " " + appVersion);
        callsBeforeBackup.add(new ArrayList<>(calls));
        if (backupFails != null) throw backupFails;
    };

    @Before
    public void start() throws IOException {
        server = new FakeServer();
        editions = Support.editionsWithMh4g();
        beta = editions.first();
        File root = tmp.newFolder("job");
        gameFolder = tmp.newFolder("game folder");
        File game = new File(gameFolder, "game.cci"), update = new File(gameFolder, "update.cia");
        Files.write(game.toPath(), new byte[] {1});
        Files.write(update.toPath(), new byte[] {2});
        paths = new JobPaths(new JobPaths.Places(new File(root, "downloads"), new File(root, "staging"),
                new File(root, "mod"), new File(root, "installed.json"), new File(root, "resume.json"),
                new File(root, "job.json"), new File(root, "lib")), game, update, null);
        libFile = new File(paths.libraryDir, "libmh4u_code_native.so");
    }

    /** The mod's folder as an applier leaves it, its executable made of {@code code}; its code digest. */
    private String writeMod(String code) {
        try {
            File exefs = new File(paths.modDir, "exefs");
            Files.createDirectories(exefs.toPath());
            Files.write(new File(exefs, "code.bin").toPath(), code.getBytes(StandardCharsets.UTF_8));
            return ModCode.digest(paths.modDir);
        } catch (IOException e) {
            throw new IllegalStateException(e);
        }
    }

    /** The library a build leaves, and its record. */
    private LibraryFile writeLibrary(int seed) {
        try {
            Files.createDirectories(paths.libraryDir.toPath());
            Files.write(libFile.toPath(), bytes(4096, seed));
            return LibraryFile.of(libFile);
        } catch (IOException e) {
            throw new IllegalStateException(e);
        }
    }

    @After
    public void stop() {
        server.close();
    }

    // ---- the releases

    private static byte[] bytes(int n, int seed) {
        return DownloaderTest.data(n, seed);
    }

    /** Publishes {@code repo}'s latest release {@code tag} with these files. */
    private void publish(String repo, String tag, Map<String, byte[]> assets) {
        List<String> list = new ArrayList<>();
        for (Map.Entry<String, byte[]> e : assets.entrySet()) {
            String url = Support.url(repo, tag, e.getKey());
            list.add(Support.asset(e.getKey(), String.valueOf(e.getValue().length),
                    "\"sha256:" + DownloaderTest.sha(e.getValue()) + "\"", url));
            server.file("/github/" + repo + "/releases/download/" + tag + "/" + e.getKey(), e.getValue());
            files.put(repo + "/" + tag + "/" + e.getKey(), e.getValue());
        }
        server.json("/api/repos/" + repo + "/releases/latest", Support.release(tag, list.toArray(new String[0])));
    }

    private Map<String, byte[]> modFiles(boolean xx) {
        Map<String, byte[]> m = new LinkedHashMap<>();
        m.put(beta.setName("usa", false), bytes(300_000, 21));
        if (xx) m.put(beta.setName("usa", true), bytes(310_000, 22));
        m.put(beta.sharedFile, bytes(500_000, 23));
        return m;
    }

    private void publishMod(String tag, boolean xx) {
        publish(beta.repository, tag, modFiles(xx));
    }

    private void publishApp(String tag) {
        Map<String, byte[]> m = new LinkedHashMap<>();
        m.put(editions.app().apk, bytes(200_000, 24));
        publish(editions.app().repository, tag, m);
    }

    // ---- the parts

    private UpdateRunner runner() {
        ModApplier applier = new ModApplier() {
            @Override
            public Applied apply(JobPaths p, File set, File shared, boolean xx, Control control, Fraction progress)
                    throws UpdateException {
                return apply(p, set, null, shared, xx, false, control, progress);
            }

            @Override
            public Applied apply(JobPaths p, File set, File variant, File shared, boolean xx, boolean mh4g,
                                 Control control, Fraction progress) throws UpdateException {   // (A16: a variant's set goes over the default's)
                if (mh4g) assertTrue(variant != null && p.mh4gDump != null && variant.getName().contains("-4G"));
                calls.add("apply " + set.getName() + (variant != null ? " +" + variant.getName() : "")
                        + (shared != null ? " +shared" : ""));
                progress.fraction(0.5);
                try {
                    if (!p.staging.isDirectory()) Files.createDirectories(p.staging.toPath());
                    Files.write(new File(p.staging, "half.bin").toPath(), new byte[] {1});
                } catch (IOException e) {
                    throw new IllegalStateException(e);
                }
                if (applyFails != null) throw applyFails;
                progress.fraction(1.0);
                return new ModApplier.Applied(appliedCode, writeMod(appliedCode));
            }
        };
        LibraryBuilder builder = new LibraryBuilder() {
            @Override
            public State state() {
                return new State(libraryPresent, libraryId, libraryPresent ? libFile : null);
            }

            @Override
            public String wantedId() {
                return LIB_ID;
            }

            @Override
            public Built build(JobPaths p, Control control, Fraction progress) throws UpdateException {
                calls.add("build");
                if (buildMsLeft >= 0) progress.msLeft(buildMsLeft);
                progress.fraction(0.5);
                if (buildFails != null) throw buildFails;
                libraryPresent = true;
                libraryId = LIB_ID;
                return new Built(LIB_ID, writeLibrary(7));
            }
        };
        AppInstaller installer = new AppInstaller() {
            @Override
            public String libraryId(File apk) {
                return apkLibraryId;
            }

            @Override
            public void install(File apk, Control control, Waiting waiting) throws UpdateException {
                calls.add("install " + apk.getName());
                installedApk = apk;
                installedApkBytes = readQuietly(apk);
                if (byHandAtOnce) throw new UpdateException(UpdateFailure.SELF_REFUSED, "by hand");
                waiting.waitingToLeave();
                waiting.installing();
                if (installFails != null) throw installFails;
            }
        };
        UpdateRunner.Parts parts = new UpdateRunner.Parts(new ReleaseClient(server.map()), new Downloader(server.map(),
                d -> Long.MAX_VALUE), installer, applierOverride != null ? applierOverride : applier, builder, editions,
                Support.tuning(), null, conditions, saveBackup, regionSave);
        return new UpdateRunner(parts, seen::add);
    }

    /** What a job ended as, and every request the server saw: a failure then says what the server was asked and what it answered. */
    private String why(JobProgress end) {
        return end + " requests=" + server.requests;
    }

    private String apkLibraryId = "";
    private ModApplier applierOverride;
    private byte[] installedApkBytes;

    private static byte[] readQuietly(File f) {
        try {
            return Files.readAllBytes(f.toPath());
        } catch (IOException e) {
            return null;
        }
    }

    private UpdateRequest request(String appVersion, boolean xx) {
        return new UpdateRequest("heavenfall_beta", paths, appVersion, xx, false, false, 0);
    }

    private UpdateRequest request(String appVersion, boolean xx, String variant) {   // (A16)
        return new UpdateRequest("heavenfall_beta", paths, appVersion, xx, false, false, 0, variant);
    }

    private JobProgress run(UpdateRequest r) {
        return runner().run(r, new Control());
    }

    private void writeInstalled(String modTag, boolean xx, boolean libraryGood) throws IOException {
        String modCode = writeMod(CODE);
        Installed i = Installed.fresh("heavenfall_beta", modTag, beta.setName("usa", xx), Support.sha('a'), xx, CODE,
                modCode);
        if (libraryGood) i = i.withLibrary(LIB_ID, modCode, writeLibrary(5));
        Files.write(paths.installedFile.toPath(), i.toJson().getBytes(StandardCharsets.UTF_8));
        libraryPresent = libraryGood;
        libraryId = libraryGood ? LIB_ID : "";
    }

    private static void assertMonotonic(List<JobProgress> list) {
        int last = 0;
        for (JobProgress p : list) {
            if (p.phase == JobProgress.Phase.FAILED || p.phase == JobProgress.Phase.CANCELLED) continue;
            assertTrue("the bar went back: " + last + " -> " + p.permille, p.permille >= last);
            last = p.permille;
        }
    }

    /** The step count the player is told, and the longest time left it was shown, over the running progress. */
    private java.util.Set<Integer> stepCounts() {
        java.util.Set<Integer> counts = new java.util.TreeSet<>();
        for (JobProgress p : seen) if (p.phase == JobProgress.Phase.RUNNING && p.stepCount > 0) counts.add(p.stepCount);
        return counts;
    }

    private long longestMsLeft() {
        long most = 0;
        for (JobProgress p : seen) if (p.phase == JobProgress.Phase.RUNNING) most = Math.max(most, p.msLeft);
        return most;
    }

    // ---- the cases

    /** A first install: the set and the shared file, applying, building; installed.json says what was made. */
    @Test
    public void aFreshInstallDoesEveryStep() throws Exception {
        publishMod("v0.3", false);
        JobProgress end = run(request("1.0.0", false));
        assertEquals(why(end), JobProgress.Phase.DONE, end.phase);
        assertEquals(1000, end.permille);
        assertMonotonic(seen);
        assertEquals(java.util.Arrays.asList("apply " + beta.setName("usa", false) + " +shared", "build"), calls);
        Installed i = Installed.parse(new String(Files.readAllBytes(paths.installedFile.toPath()), StandardCharsets.UTF_8));
        assertEquals("v0.3", i.modVersion);
        assertEquals(beta.setName("usa", false), i.setName);
        assertEquals(DownloaderTest.sha(files.get(beta.repository + "/v0.3/" + i.setName)), i.setSha256);
        assertFalse(i.withXx);
        assertEquals(CODE, i.codeSha256);
        assertEquals(LIB_ID, i.libraryId);
        assertEquals(HomeModel.Library.GOOD, i.libraryState(true, LIB_ID, LIB_ID, i.libraryFile.matches(libFile)));
        assertEquals("the record holds the code the mod has", ModCode.digest(paths.modDir), i.modCodeSha256);
        assertEquals("downloads are removed once applied", 0, paths.downloads.list().length);
        assertFalse(paths.staging.exists());
        assertFalse("a finished job leaves no saved request", paths.jobFile.exists());
        assertFalse(paths.resumeFile.exists());
        java.util.Set<UpdatePlan.StepKind> kinds = new java.util.HashSet<>();
        for (JobProgress p : seen) if (p.step != null) kinds.add(p.step);
        assertTrue(kinds.containsAll(java.util.Arrays.asList(UpdatePlan.StepKind.SET, UpdatePlan.StepKind.SHARED,
                UpdatePlan.StepKind.APPLY, UpdatePlan.StepKind.BUILD)));
    }

    /** MH XX copied and the release has the set with it: that set goes in, and the record says so. */
    @Test
    public void theSetWithMhXxIsUsedWhenAsked() throws Exception {
        publishMod("v0.3", true);
        paths = new JobPaths(paths.places, paths.gameDump, paths.updateDump, xxDump());
        JobProgress end = run(request("1.0.0", true));
        assertEquals(why(end), JobProgress.Phase.DONE, end.phase);
        assertEquals("apply " + beta.setName("usa", true) + " +shared", calls.get(0));
        Installed i = Installed.parse(new String(Files.readAllBytes(paths.installedFile.toPath()), StandardCharsets.UTF_8));
        assertTrue(i.withXx);
    }

    /** MH XX asked for but the release has no such set: the plain set goes in, as the home screen promised. */
    @Test
    public void withoutAnXxSetThePlainOneIsUsed() throws Exception {
        publishMod("v0.3", false);
        JobProgress end = run(request("1.0.0", true));
        assertEquals(JobProgress.Phase.DONE, end.phase);
        assertEquals("apply " + beta.setName("usa", false) + " +shared", calls.get(0));
    }

    // ---- (A16) the options' variant of the mod

    /** Publishes the mod with a variant's set (the plain set's name for the variant, after the default set). */
    private void publishModWithVariant(String tag, String variant, boolean xx) {
        Map<String, byte[]> m = modFiles(xx);
        m.put(beta.setName("usa", xx, variant), bytes(60_000, 25));
        publish(beta.repository, tag, m);
    }

    /** Catches the variant's set not being downloaded and applied over the default's, and installed.json not saying which. */
    @Test
    public void aVariantIsDownloadedAppliedOverTheDefaultSetAndRecorded() throws Exception {
        publishModWithVariant("v0.3", "HUD80", false);
        JobProgress end = run(request("1.0.0", false, "HUD80"));
        assertEquals(why(end), JobProgress.Phase.DONE, end.phase);
        assertEquals("apply " + beta.setName("usa", false) + " +" + beta.setName("usa", false, "HUD80") + " +shared", calls.get(0));
        Installed i = Installed.parse(new String(Files.readAllBytes(paths.installedFile.toPath()), StandardCharsets.UTF_8));
        assertEquals("HUD80", i.variant);
        assertEquals("downloads are removed once applied", 0, paths.downloads.list().length);
        assertTrue(seen.stream().anyMatch(p -> p.step == UpdatePlan.StepKind.VARIANT));
    }

    /** Catches the options' Apply on an installed mod of the same version doing nothing, or redoing the whole install. */
    @Test
    public void applyingOptionsOnTheInstalledVersionMakesTheVariantsMod() throws Exception {
        publishModWithVariant("v0.3", "TwoScreens", false);
        writeInstalled("v0.3", false, true);
        JobProgress end = run(request("1.0.0", false, "TwoScreens"));
        assertEquals(why(end), JobProgress.Phase.DONE, end.phase);
        assertTrue(calls.get(0).contains("+" + beta.setName("usa", false, "TwoScreens")));
        Installed i = Installed.parse(new String(Files.readAllBytes(paths.installedFile.toPath()), StandardCharsets.UTF_8));
        assertEquals("TwoScreens", i.variant);
        assertEquals("the same mod version", "v0.3", i.modVersion);
        // asked again for the same options: nothing to do
        calls.clear();
        seen.clear();
        JobProgress again = run(request("1.0.0", false, "TwoScreens"));
        assertEquals(JobProgress.Phase.DONE, again.phase);
        assertFalse("no apply the second time", calls.stream().anyMatch(c -> c.startsWith("apply")));
    }

    /** Catches a release without the variant being a failure: the default goes in and the record says so (the home note tells it). */
    @Test
    public void aReleaseWithoutTheVariantInstallsTheDefault() throws Exception {
        publishMod("v0.3", false);
        JobProgress end = run(request("1.0.0", false, "HUD60"));
        assertEquals(why(end), JobProgress.Phase.DONE, end.phase);
        assertEquals("apply " + beta.setName("usa", false) + " +shared", calls.get(0));
        Installed i = Installed.parse(new String(Files.readAllBytes(paths.installedFile.toPath()), StandardCharsets.UTF_8));
        assertEquals("", i.variant);
    }

    /** Catches an apply that fails over a variant leaving the old record or a half-made mod as if it were applied. */
    @Test
    public void aFailedVariantApplyKeepsTheOldRecord() throws Exception {
        publishModWithVariant("v0.3", "HUD70", false);
        writeInstalled("v0.3", false, true);
        String before = new String(Files.readAllBytes(paths.installedFile.toPath()), StandardCharsets.UTF_8);
        applyFails = new UpdateException(UpdateFailure.APPLY_FAILED, "boom");
        JobProgress end = run(request("1.0.0", false, "HUD70"));
        assertEquals(JobProgress.Phase.FAILED, end.phase);
        assertEquals(before, new String(Files.readAllBytes(paths.installedFile.toPath()), StandardCharsets.UTF_8));
        assertFalse(paths.staging.exists());
    }

    /** Applying fails: the staging folder goes, the record is not written, the downloads stay and the next run reuses them. */
    @Test
    public void aFailedApplyLeavesThingsReadyToTryAgain() throws Exception {
        publishMod("v0.3", false);
        applyFails = new UpdateException(UpdateFailure.APPLY_FAILED, "boom");
        JobProgress end = run(request("1.0.0", false));
        assertEquals(JobProgress.Phase.FAILED, end.phase);
        assertEquals("hf_fail_apply_failed", end.failureReason.key);
        assertNotNull(end.failureAdvice);
        assertFalse(paths.staging.exists());
        assertFalse("no record before the mod was applied", paths.installedFile.exists());
        assertTrue(paths.jobFile.exists());
        String setPath = "/github/" + beta.repository + "/releases/download/v0.3/" + beta.setName("usa", false);
        assertEquals(1, server.count(setPath));
        applyFails = null;
        seen.clear();
        JobProgress again = run(request("1.0.0", false));
        assertEquals(why(again), JobProgress.Phase.DONE, again.phase);
        assertEquals("the verified download is not fetched again", 1, server.count(setPath));
        assertTrue(paths.installedFile.isFile());
    }

    /** Everything current and the library good: nothing is downloaded and the job is done at once. */
    @Test
    public void upToDateDoesNothing() throws Exception {
        publishMod("v0.3", false);
        publishApp("v1.0.0");
        writeInstalled("v0.3", false, true);
        JobProgress end = run(request("1.0.0", false));
        assertEquals(JobProgress.Phase.DONE, end.phase);
        assertTrue(calls.isEmpty());
        for (String r : server.requests) assertFalse(r, r.contains("/releases/download/"));
    }

    /** A new mod with the same code keeps its library: the build step is dropped after applying. */
    @Test
    public void aNewModWithTheSameCodeNeedsNoBuild() throws Exception {
        publishMod("v0.3", false);
        writeInstalled("v0.2", false, true);
        JobProgress end = run(request("1.0.0", false));
        assertEquals(why(end), JobProgress.Phase.DONE, end.phase);
        assertEquals(java.util.Arrays.asList("apply " + beta.setName("usa", false) + " +shared"), calls);
        Installed i = Installed.parse(new String(Files.readAllBytes(paths.installedFile.toPath()), StandardCharsets.UTF_8));
        assertEquals("v0.3", i.modVersion);
        assertEquals(LIB_ID, i.libraryId);
        // the build was never told: not in the step count (it never went from 4 to 3) nor in the time left
        assertEquals(java.util.Collections.singleton(3), stepCounts());
        assertTrue("no build in the time left: " + longestMsLeft(), longestMsLeft() < Support.tuning().buildSeconds * 1000L);
    }

    /** A new mod with other code builds again, and the record then names the library. */
    @Test
    public void aNewModWithOtherCodeBuilds() throws Exception {
        publishMod("v0.3", false);
        writeInstalled("v0.2", false, true);
        appliedCode = Support.sha('d');
        JobProgress end = run(request("1.0.0", false));
        assertEquals(why(end), JobProgress.Phase.DONE, end.phase);
        assertEquals(java.util.Arrays.asList("apply " + beta.setName("usa", false) + " +shared", "build"), calls);
        Installed i = Installed.parse(new String(Files.readAllBytes(paths.installedFile.toPath()), StandardCharsets.UTF_8));
        assertEquals(Support.sha('d'), i.codeSha256);
        assertEquals("the library is recorded as built from the new code", i.modCodeSha256, i.libraryCodeSha256);
        assertEquals("the build joins the count when it is known to run", new java.util.TreeSet<>(java.util.Arrays.asList(3, 4)),
                stepCounts());
        assertMonotonic(seen);
    }

    /** A build that fails after applying leaves the new mod recorded and the library not good: the home offers Build. */
    @Test
    public void aFailedBuildLeavesTheModRecorded() throws Exception {
        publishMod("v0.3", false);
        buildFails = new UpdateException(UpdateFailure.BUILD_MEMORY, "killed");
        JobProgress end = run(request("1.0.0", false));
        assertEquals(JobProgress.Phase.FAILED, end.phase);
        assertEquals("hf_fail_build_memory", end.failureReason.key);
        assertEquals(UpdatePlan.StepKind.BUILD, end.step);
        Installed i = Installed.parse(new String(Files.readAllBytes(paths.installedFile.toPath()), StandardCharsets.UTF_8));
        assertEquals("v0.3", i.modVersion);
        assertTrue(i.libraryState(libraryPresent, libraryId, LIB_ID, false) != HomeModel.Library.GOOD);
    }

    /** The mod's release cannot be had and nothing is installed: the network's reason, not a vague one. */
    @Test
    public void noReleaseAndNothingInstalledSaysWhy() throws Exception {
        JobProgress end = run(request("1.0.0", false));   // the fake server knows no release: 404
        assertEquals(JobProgress.Phase.FAILED, end.phase);
        assertEquals("hf_fail_server", end.failureReason.key);
        assertEquals(java.util.Arrays.asList("404"), end.failureReason.args);
    }

    @Test
    public void aMissingReleaseLeavesEachPendingModChangeForRetry() throws Exception {
        writeInstalled("v0.3", false, true);
        JobPaths withXx = new JobPaths(paths.places, paths.gameDump, paths.updateDump, xxDump());
        UpdateRequest[] changes = {
                new UpdateRequest(beta.id, withXx, "1.0.0", true, false, false, 0),
                request("1.0.0", false, "HUD80"),
                withMh4g(false, "").resumed(new Resume(beta.id, "v1.1", "v0.3", false, true, 250), "1.1")
        };
        for (UpdateRequest change : changes) {
            JobProgress end = run(change);
            assertEquals(why(end), JobProgress.Phase.FAILED, end.phase);
            assertEquals(new Text("hf_fail_server", "404"), end.failureReason);
            UpdateRequest saved = JobState.savedRequest(paths.places, gameFolder);
            assertNotNull(saved);
            assertEquals(change.xx, saved.xx);
            assertEquals(change.mh4g, saved.mh4g);
            assertEquals(change.variant, saved.variant);
            assertTrue(calls.isEmpty());
        }
        Map<String, byte[]> files = modFiles(false);
        files.put(beta.setName("usa", false, true, ""), bytes(53000, 12));
        publish(beta.repository, "v0.3", files);
        JobProgress retry = run(JobState.savedRequest(paths.places, gameFolder).resumed(null, "1.1"));
        assertEquals(why(retry), JobProgress.Phase.DONE, retry.phase);
        assertTrue(InstalledStore.read(paths.installedFile).withMh4g);
        assertFalse(paths.jobFile.exists());
    }

    private List<String> stateKeys() {
        List<String> keys = new ArrayList<>();
        for (JobProgress p : seen) if (keys.isEmpty() || !keys.get(keys.size() - 1).equals(p.state.key)) keys.add(p.state.key);
        return keys;
    }

    /**
     * The new app's tools make the library this app's tools make: the mod and the library are done here, in the app
     * the player is in, and the APK is the very last step (it waits for the player to leave the app); the note is
     * written before it, and the new app finds nothing to do but to say the update is done.
     */
    @Test
    public void theAppsInstallIsLastWhenTheNewAppMakesTheSameLibrary() throws Exception {
        apkLibraryId = LIB_ID;
        publishApp("v1.1.0");
        publishMod("v0.3", false);
        writeInstalled("v0.2", false, false);
        JobProgress end = run(request("1.0.0", false));
        assertEquals(why(end), JobProgress.Phase.RESTARTING, end.phase);
        assertEquals(java.util.Arrays.asList("apply " + beta.setName("usa", false) + " +shared", "build",
                "install " + editions.app().apk), calls);
        assertMonotonic(seen);
        assertArrayEquals(files.get(editions.app().repository + "/v1.1.0/" + editions.app().apk), installedApkBytes);
        assertTrue("nothing is left for the new app, so the bar says so",
                stateKeys().contains("hf_state_job_leave_app_last") && !stateKeys().contains("hf_state_job_leave_app_then"));
        boolean leaves = false;
        for (JobProgress p : seen) leaves |= AutoLeave.now(p, true, false);
        assertTrue("the home screen takes the player out while the install waits (AutoLeave knows the state)", leaves);
        Resume note = Resume.tryParse(new String(Files.readAllBytes(paths.resumeFile.toPath()), StandardCharsets.UTF_8));
        assertNotNull(note);
        assertEquals("v1.1.0", note.appTarget);
        assertTrue("the bar was almost at its end when the install began", note.basePermille > 500);
        // the new app starts: the saved request goes on from the note; the mod and the library are good already
        assertEquals(HomeModel.Job.HALF_DONE, JobState.left(paths.places, gameFolder, "1.1.0", false));
        UpdateRequest saved = JobState.savedRequest(paths.places, gameFolder);
        assertNotNull(saved);
        seen.clear();
        calls.clear();
        JobProgress done = runner().run(saved.resumed(note, "1.1.0"), new Control());
        assertEquals(done.toString(), JobProgress.Phase.DONE, done.phase);
        assertEquals("the new app does nothing but tell it is done", new ArrayList<String>(), calls);
        assertFalse(paths.resumeFile.exists());
        assertFalse("the downloaded APK is gone", new File(paths.downloads, editions.app().apk).exists());
    }

    /** A new app with other tools: the mod is made here, the library is the new app's to build (it plans it again). */
    @Test
    public void theLibraryIsTheNewAppsWhenItsToolsAreOther() throws Exception {
        apkLibraryId = "tools-2";
        publishApp("v1.1.0");
        publishMod("v0.3", false);
        writeInstalled("v0.2", false, true);
        JobProgress end = run(request("1.0.0", false));
        assertEquals(why(end), JobProgress.Phase.RESTARTING, end.phase);
        assertEquals(java.util.Arrays.asList("apply " + beta.setName("usa", false) + " +shared",
                "install " + editions.app().apk), calls);
        assertTrue("the build is still to come, in the new app",
                stateKeys().contains("hf_state_job_leave_app_then") && !stateKeys().contains("hf_state_job_leave_app_last"));
        Resume note = Resume.tryParse(new String(Files.readAllBytes(paths.resumeFile.toPath()), StandardCharsets.UTF_8));
        assertNotNull(note);
        assertEquals("v0.3", note.modTarget);
    }

    /** An APK whose library id cannot be read is treated like other tools: the build is left to the new app. */
    @Test
    public void anUnreadableLibraryIdLeavesTheBuildToTheNewApp() throws Exception {
        apkLibraryId = "";
        publishApp("v1.1.0");
        writeInstalled("v0.2", false, false);
        publishMod("v0.2", false);
        JobProgress end = run(request("1.0.0", false));
        assertEquals(why(end), JobProgress.Phase.RESTARTING, end.phase);
        assertEquals(java.util.Arrays.asList("install " + editions.app().apk), calls);
        assertTrue("it cannot say nothing is left", stateKeys().contains("hf_state_job_leave_app_then"));
    }

    /**
     * A set made for the new app: this app cannot apply it, so the install goes first and the mod is the new app's.
     * The bar does not go back when the order changes.
     */
    @Test
    public void aSetForTheNewAppMakesTheInstallGoFirst() throws Exception {
        apkLibraryId = LIB_ID;
        publishApp("v1.1.0");
        publishMod("v0.3", false);
        writeInstalled("v0.2", false, true);
        applierOverride = (p, set, shared, xx, control, progress) -> {
            calls.add("apply");
            throw new UpdateException(UpdatePlan.Refusal.NEEDS_NEWER_APP);
        };
        JobProgress end = run(request("1.0.0", false));
        assertEquals(why(end), JobProgress.Phase.RESTARTING, end.phase);
        assertEquals(java.util.Arrays.asList("apply", "install " + editions.app().apk), calls);
        assertMonotonic(seen);
        assertTrue(stateKeys().contains("hf_state_job_leave_app_then"));
        assertTrue("the note is there for the new app", paths.resumeFile.exists());
    }

    /** Another failure of the apply is the apply's, with the APK still not installed. */
    @Test
    public void aFailedApplyBeforeTheInstallInstallsNothing() throws Exception {
        apkLibraryId = LIB_ID;
        publishApp("v1.1.0");
        publishMod("v0.3", false);
        writeInstalled("v0.2", false, true);
        applyFails = new UpdateException(UpdateFailure.APPLY_FAILED, "boom");
        JobProgress end = run(request("1.0.0", false));
        assertEquals(JobProgress.Phase.FAILED, end.phase);
        assertEquals(java.util.Arrays.asList("apply " + beta.setName("usa", false) + " +shared"), calls);
        assertFalse(paths.resumeFile.exists());
    }

    /** A mod with the same code (no build needed) and the install last: the step after the dropped build is the install. */
    @Test
    public void aDroppedBuildStillReachesTheInstall() throws Exception {
        apkLibraryId = LIB_ID;
        publishApp("v1.1.0");
        publishMod("v0.3", false);
        writeInstalled("v0.2", false, true);
        JobProgress end = run(request("1.0.0", false));
        assertEquals(why(end), JobProgress.Phase.RESTARTING, end.phase);
        assertEquals(java.util.Arrays.asList("apply " + beta.setName("usa", false) + " +shared",
                "install " + editions.app().apk), calls);
        assertEquals("the app, the set, the shared file, applying and the install; no build", java.util.Collections.singleton(5),
                stepCounts());
        assertTrue("no build in the time left: " + longestMsLeft(), longestMsLeft() < Support.tuning().buildSeconds * 1000L);
    }

    // ---- the save's backup (before anything of the update is written)

    /** The backup is made once, before the first thing the update writes, naming the versions being replaced. */
    @Test
    public void theSaveIsBackedUpOnceBeforeTheModIsApplied() throws Exception {
        publishMod("v0.3", false);
        writeInstalled("v0.2", false, true);
        JobProgress end = run(request("1.0.0", false));
        assertEquals(why(end), JobProgress.Phase.DONE, end.phase);
        assertEquals(java.util.Arrays.asList("v0.2 1.0.0"), backups);
        assertEquals("nothing was applied yet", java.util.Arrays.asList(new ArrayList<String>()), callsBeforeBackup);
        assertEquals(java.util.Arrays.asList("apply " + beta.setName("usa", false) + " +shared"), calls);
    }

    /** With nothing recorded the version is "none": the save is kept all the same. */
    @Test
    public void aFreshInstallBacksUpUnderNoVersion() throws Exception {
        publishMod("v0.3", false);
        JobProgress end = run(request("1.0.0", false));
        assertEquals(why(end), JobProgress.Phase.DONE, end.phase);
        assertEquals(java.util.Arrays.asList("none 1.0.0"), backups);
    }

    /** A copy that cannot be made stops the update before the mod is touched, with its own reason, and it can be run again. */
    @Test
    public void aFailedBackupStopsTheUpdateBeforeAnythingIsApplied() throws Exception {
        publishMod("v0.3", false);
        writeInstalled("v0.2", false, true);
        String before = new String(Files.readAllBytes(paths.installedFile.toPath()), StandardCharsets.UTF_8);
        backupFails = new UpdateException(UpdateFailure.BACKUP_FAILED, "no space left");
        JobProgress end = run(request("1.0.0", false));
        assertEquals(JobProgress.Phase.FAILED, end.phase);
        assertEquals("hf_fail_backup_failed", end.failureReason.key);
        assertEquals("hf_advice_backup_failed", end.failureAdvice.key);
        assertTrue("the mod was never applied: " + calls, calls.isEmpty());
        assertFalse(paths.staging.exists());
        assertEquals("the record is as it was", before,
                new String(Files.readAllBytes(paths.installedFile.toPath()), StandardCharsets.UTF_8));
        backupFails = null;
        seen.clear();
        JobProgress again = run(request("1.0.0", false));
        assertEquals(why(again), JobProgress.Phase.DONE, again.phase);
        assertEquals(2, backups.size());
    }

    @Test
    public void interruptedRepairStaysForcedUntilTheModIsApplied() throws Exception {
        publishMod("v0.3", false);
        writeInstalled("v0.3", false, true);
        UpdateRequest repair = new UpdateRequest(beta.id, paths, "1.0.0", false, true, false, 0);
        repair.save();
        Files.createDirectories(paths.staging.toPath());
        Files.write(new File(paths.staging, "half.bin").toPath(), new byte[] {1});
        assertEquals(HomeModel.Job.HALF_DONE, JobState.left(paths.places, gameFolder, "1.0.0", false));
        UpdateRequest retry = JobState.savedRequest(paths.places, gameFolder).resumed(null, "1.0.0");
        assertTrue(retry.forceMod);
        applyFails = new UpdateException(UpdateFailure.UNEXPECTED, "interrupted");
        assertEquals(JobProgress.Phase.FAILED, run(retry).phase);
        retry = JobState.savedRequest(paths.places, gameFolder).resumed(null, "1.0.0");
        assertTrue(retry.forceMod);
        applyFails = null;
        appliedCode = Support.sha('d');
        buildFails = new UpdateException(UpdateFailure.BUILD_MEMORY, "interrupted");
        assertEquals(JobProgress.Phase.FAILED, run(retry).phase);
        retry = JobState.savedRequest(paths.places, gameFolder).resumed(null, "1.0.0");
        assertFalse(retry.forceMod);
        buildFails = null;
        calls.clear();
        assertEquals(JobProgress.Phase.DONE, run(retry).phase);
        assertEquals(java.util.Collections.singletonList("build"), calls);
    }

    @Test
    public void aGoodLibraryCannotFinishAJobWithChangedOrMissingCode() throws Exception {
        publishMod("v0.3", false);
        writeInstalled("v0.3", false, true);
        writeMod("edited");
        assertEquals(JobProgress.Phase.FAILED, run(request("1.0.0", false)).phase);
        Files.delete(new File(paths.modDir, "exefs/code.bin").toPath());
        assertEquals(JobProgress.Phase.FAILED, run(request("1.0.0", false)).phase);
        UpdateRequest repair = new UpdateRequest(beta.id, paths, "1.0.0", false, true, false, 0);
        assertEquals(JobProgress.Phase.DONE, run(repair.resumed(null, "1.0.0")).phase);
        assertTrue(calls.get(0).startsWith("apply "));
    }

    @Test
    public void applyingOptionsUsesOnlyTheAgreedModAndNeverTheSkippedApk() throws Exception {
        writeInstalled("v0.3", false, true);
        publishApp("v1.1");
        HomeModel.Input in = new HomeModel.Input();
        in.installed = InstalledStore.read(paths.installedFile);
        in.appVersion = "1.0.0";
        in.latestApp = "v1.1";
        in.latestMod = "v0.4";
        StartChoice choice = StartChoice.forAction(HomeModel.Action.APPLY_OPTIONS, in);
        new UpdateRequest(beta.id, paths, in.appVersion, choice, "HUD70", Regions.USA).save();
        UpdateRequest retry = JobState.savedRequest(paths.places, gameFolder).resumed(null, in.appVersion);
        publishModWithVariant("v0.5", "HUD70", false);
        assertEquals(JobProgress.Phase.FAILED, run(retry).phase);
        publishModWithVariant("v0.2", "HUD70", false);
        assertEquals(JobProgress.Phase.FAILED, run(retry).phase);
        publishMod("v0.4", false);
        assertEquals(JobProgress.Phase.FAILED, run(retry).phase);
        assertTrue(calls.isEmpty());
        assertEquals("v0.3", InstalledStore.read(paths.installedFile).modVersion);
        publishModWithVariant("v0.4", "HUD70", false);
        assertEquals(JobProgress.Phase.DONE, run(retry).phase);
        assertEquals("v0.4", InstalledStore.read(paths.installedFile).modVersion);
        assertEquals("HUD70", InstalledStore.read(paths.installedFile).variant);
        assertNull(installedApkBytes);
    }

    /** A test build's mod with MH4G, whose removal was skipped: changing the options makes the mod without it. */
    @Test
    public void applyingOptionsWithoutMh4gSetsMakesTheModWithoutIt() throws Exception {
        editions = Support.editions();
        writeInstalled("v0.4", false, true);
        HomeModel.Input in = new HomeModel.Input();
        Installed was = InstalledStore.read(paths.installedFile);
        in.installed = was.applied(was.modVersion, was.setName, was.setSha256, false, true, was.codeSha256, was.modCodeSha256, "",
                Regions.USA);
        InstalledStore.write(paths.installedFile, in.installed);
        in.mh4gOffered = false;
        in.appVersion = "1.0.0";
        in.latestMod = "v0.4";
        StartChoice choice = StartChoice.forAction(HomeModel.Action.APPLY_OPTIONS, in);
        publishModWithVariant("v0.4", "HUD70", false);
        assertEquals(JobProgress.Phase.DONE,
                run(new UpdateRequest(beta.id, paths, in.appVersion, choice, "HUD70", Regions.USA)).phase);
        Installed now = InstalledStore.read(paths.installedFile);
        assertEquals("HUD70", now.variant);
        assertFalse(now.withMh4g);
    }

    @Test
    public void anAppOnlyUpdateStaysAppOnlyAfterRestart() throws Exception {
        writeInstalled("v0.5.1", false, true);
        publishApp("v1.1");
        publishMod("v0.5.0", false);
        HomeModel.Input in = new HomeModel.Input();
        in.installed = InstalledStore.read(paths.installedFile);
        in.appVersion = "1.0.0";
        in.latestApp = "v1.1";
        in.latestMod = "v0.5.0";
        StartChoice choice = StartChoice.forAction(HomeModel.Action.UPDATE, in);
        UpdateRequest request = new UpdateRequest(beta.id, paths, in.appVersion, choice, "HUD70", Regions.USA);
        assertEquals(JobProgress.Phase.RESTARTING, run(request).phase);
        publishModWithVariant("v0.5.2", "HUD70", false);
        UpdateRequest saved = JobState.savedRequest(paths.places, gameFolder);
        assertEquals(JobProgress.Phase.DONE, run(saved.resumed(JobState.note(paths.places), "1.1")).phase);
        assertEquals("v0.5.1", InstalledStore.read(paths.installedFile).modVersion);
        assertEquals(java.util.Collections.singletonList("install " + editions.app().apk), calls);
    }

    /** Nothing to update, nothing backed up. */
    @Test
    public void aJobWithNothingToUpdateMakesNoBackup() throws Exception {
        publishMod("v0.3", false);
        publishApp("v1.0.0");
        writeInstalled("v0.3", false, true);
        JobProgress end = run(request("1.0.0", false));
        assertEquals(JobProgress.Phase.DONE, end.phase);
        assertTrue(backups.isEmpty());
    }

    /** The app's own update is backed up before its install, and the new app, going on, does not make a second one. */
    @Test
    public void theAppsUpdateIsBackedUpBeforeItsInstallAndNotAgainWhenItGoesOn() throws Exception {
        apkLibraryId = "";
        publishApp("v1.1.0");
        writeInstalled("v0.2", false, false);
        publishMod("v0.2", false);
        JobProgress end = run(request("1.0.0", false));
        assertEquals(why(end), JobProgress.Phase.RESTARTING, end.phase);
        assertEquals(java.util.Arrays.asList("v0.2 1.0.0"), backups);
        assertEquals(java.util.Arrays.asList(new ArrayList<String>()), callsBeforeBackup);
        Resume note = Resume.tryParse(new String(Files.readAllBytes(paths.resumeFile.toPath()), StandardCharsets.UTF_8));
        UpdateRequest saved = JobState.savedRequest(paths.places, gameFolder);
        assertNotNull(saved);
        publishMod("v0.3", false);
        calls.clear();
        JobProgress done = runner().run(saved.resumed(note, "1.1.0"), new Control());
        assertEquals(why(done), JobProgress.Phase.DONE, done.phase);
        assertEquals("the new app did apply the mod", "apply " + beta.setName("usa", false) + " +shared", calls.get(0));
        assertEquals("the copy of the old app's save stays the one: " + backups, 1, backups.size());
    }

    /** A note whose install never happened (the app is still the old one) is forgotten, not resumed. */
    @Test
    public void aNoteThatWasNeverInstalledIsDropped() throws Exception {
        publishApp("v1.1.0");
        publishMod("v0.3", false);
        writeInstalled("v0.2", false, true);
        installFails = new UpdateException(UpdateFailure.SELF_ABORTED, "no");
        JobProgress end = run(request("1.0.0", false));
        assertEquals(JobProgress.Phase.FAILED, end.phase);
        assertEquals("hf_fail_self_aborted", end.failureReason.key);
        assertFalse("a refused install leaves no note", paths.resumeFile.exists());
        assertEquals("the mod was made first, nothing ran after the refused APK", 2, calls.size());
        // a note left by an install that did not happen (the process died) is dropped by the home's check
        Files.write(paths.resumeFile.toPath(), new Resume("heavenfall_beta", "v1.1.0", "v0.3", false, 100).toJson().getBytes(StandardCharsets.UTF_8));
        assertEquals(HomeModel.Job.NONE, JobState.left(paths.places, gameFolder, "1.0.0", false));
        assertFalse(paths.resumeFile.exists());
    }

    /**
     * B367: HyperOS refuses the install of the app by itself. The job stops with the refusal (not "not confirmed, try
     * again"), no note is left to resume, the mod and the library are done, and what the player's own button needs
     * (the resume note and the APK) is kept: nothing loops, nothing waits.
     */
    @Test
    public void aRefusedAppInstallLeavesTheButtonsNoteAndNoResumeLoop() throws Exception {
        apkLibraryId = LIB_ID;
        publishApp("v1.1.0");
        publishMod("v0.3", false);
        writeInstalled("v0.2", false, false);
        installFails = new UpdateException(SelfUpdateRules.forStatus(SelfUpdateRules.STATUS_FAILURE_ABORTED,
                "INSTALL_FAILED_ABORTED: Permission denied"), "status 3");
        JobProgress end = run(request("1.0.0", false));
        assertEquals(why(end), JobProgress.Phase.FAILED, end.phase);
        assertEquals("hf_fail_self_refused", end.failureReason.key);
        assertEquals("hf_advice_install_by_hand", end.failureAdvice.key);
        assertFalse("no note: the silent path is not resumed", paths.resumeFile.exists());
        assertEquals("nothing half-done to resume", HomeModel.Job.NONE, JobState.left(paths.places, gameFolder, "1.0.0", false));
        File apk = new File(paths.downloads, editions.app().apk);
        assertTrue("the APK stays for the button", apk.isFile());
        assertTrue(ByHandInstall.pending(paths.places, apk, "1.0.0"));
        Resume kept = ByHandInstall.read(paths.places);
        assertEquals("v1.1.0", kept.appTarget);
        assertEquals("v0.3", kept.modTarget);
        // the button writes the note; the new app goes on from it and ends the job
        assertTrue(ByHandInstall.prepare(paths.places, apk, "1.0.0"));
        Resume note = Resume.tryParse(new String(Files.readAllBytes(paths.resumeFile.toPath()), StandardCharsets.UTF_8));
        assertEquals(HomeModel.Job.HALF_DONE, JobState.left(paths.places, gameFolder, "1.1.0", false));
        seen.clear();
        calls.clear();
        installFails = null;
        JobProgress done = runner().run(JobState.savedRequest(paths.places, gameFolder).resumed(note, "1.1.0"), new Control());
        assertEquals(done.toString(), JobProgress.Phase.DONE, done.phase);
        assertFalse("the offer ends with the job", ByHandInstall.file(paths.places).exists());
    }

    /** Every refusal is the same on the screen; a player's own no is not offered the button. */
    @Test
    public void aDeclinedConfirmationOffersNoButton() throws Exception {
        apkLibraryId = LIB_ID;
        publishApp("v1.1.0");
        publishMod("v0.3", false);
        writeInstalled("v0.2", false, false);
        installFails = new UpdateException(SelfUpdateRules.forStatus(SelfUpdateRules.STATUS_FAILURE_ABORTED,
                "INSTALL_FAILED_ABORTED: User rejected permissions"), "status 3");
        JobProgress end = run(request("1.0.0", false));
        assertEquals("hf_fail_self_aborted", end.failureReason.key);
        assertFalse(ByHandInstall.file(paths.places).exists());
    }

    /** A new job decides again: the old offer is dropped when the job starts. */
    @Test
    public void aNewJobDropsTheOldOffer() throws Exception {
        publishApp("v1.1.0");
        publishMod("v0.2", false);
        writeInstalled("v0.2", false, true);
        ByHandInstall.remember(paths.places, new Resume("heavenfall_beta", "v1.1.0", null, false, 100));
        JobProgress end = run(request("1.1.0", false));
        assertEquals(why(end), JobProgress.Phase.DONE, end.phase);
        assertFalse(ByHandInstall.file(paths.places).exists());
    }

    /** B367: a refused install reached before waiting never takes the player out of the app (AutoLeave). */
    @Test
    public void aRefusalBeforeTheLeaveWaitNeverLeavesTheApp() throws Exception {
        apkLibraryId = LIB_ID;
        publishApp("v1.1.0");
        publishMod("v0.3", false);
        writeInstalled("v0.2", false, false);
        byHandAtOnce = true;
        JobProgress end = run(request("1.0.0", false));
        assertEquals("hf_fail_self_refused", end.failureReason.key);
        for (JobProgress p : seen) assertFalse(p.toString(), AutoLeave.now(p, true, false));
        assertTrue(ByHandInstall.pending(paths.places, new File(paths.downloads, editions.app().apk), "1.0.0"));
    }

    /** A cancel in the middle of a download keeps the part; the next run asks only for the rest. */
    @Test
    public void cancelInTheMiddleOfADownloadResumes() throws Exception {
        publishMod("v0.3", false);
        String setName = beta.setName("usa", false);
        byte[] set = files.get(beta.repository + "/v0.3/" + setName);
        Control control = new Control();
        server.route("/github/" + beta.repository + "/releases/download/v0.3/" + setName, ex -> {
            ex.sendResponseHeaders(200, set.length);
            java.io.OutputStream out = ex.getResponseBody();
            out.write(set, 0, set.length / 2);
            out.flush();
            try {
                Thread.sleep(300);   // the client has read the first half by now, and waits for the rest
                control.cancel();
                Thread.sleep(300);
                out.write(set, set.length / 2, set.length - set.length / 2);
            } catch (IOException | InterruptedException ignored) {
                // the client has gone
            }
        });
        JobProgress end = runner().run(request("1.0.0", false), control);
        assertEquals(why(end), JobProgress.Phase.CANCELLED, end.phase);
        File part = Downloader.partOf(paths.downloads, setName);
        assertTrue(part.isFile());
        assertEquals("F3: a download cut short is not a half-done job (Play stays; Update goes on from the part)",
                HomeModel.Job.NONE, JobState.left(paths.places, gameFolder, "1.0.0", false));
        long have = part.length();
        server.file("/github/" + beta.repository + "/releases/download/v0.3/" + setName, set);
        JobProgress again = run(request("1.0.0", false));
        assertEquals(why(again), JobProgress.Phase.DONE, again.phase);
        assertTrue("the rest was asked for by range: " + have + " in " + server.ranges, server.ranges.contains("bytes=" + have + "-"));
    }

    // ---- (E3) the European game beside the American one

    private static final String ZEROS = "00000000000000000000000000000000";
    private File saveRoot;
    private File saveBackups;

    /** The editions table with the European sets beside the American ones (the table of the real file, whatever it lists). */
    private void useBothRegions() throws Exception {
        org.json.JSONObject root = new org.json.JSONObject(Support.editionsJson());
        org.json.JSONObject sets = root.getJSONArray("editions").getJSONObject(0).getJSONObject("sets");
        sets.put("eur", "HeavenfallBeta-android-EUR.hfpatch");
        sets.put("eur_xx", "HeavenfallBeta-android-EUR-XX.hfpatch");
        editions = Editions.parse(root.toString());
        beta = editions.first();
    }

    /** The release carries both regions' default sets and the shared file. */
    private void publishBothRegions(String tag) {
        Map<String, byte[]> m = new LinkedHashMap<>();
        m.put(beta.setName("usa", false), bytes(300_000, 21));
        m.put(beta.setName("eur", false), bytes(305_000, 31));
        m.put(beta.sharedFile, bytes(500_000, 23));
        publish(beta.repository, tag, m);
    }

    private UpdateRequest european() {
        return new UpdateRequest("heavenfall_beta", paths, "1.0.0", false, false, false, 0, "", Regions.EUR);
    }

    /** A game's save with one hunter under the test save folder; returns its hunter file. */
    private File saveWithHunter(String title) throws IOException {
        File data = new File(saveRoot, "sdmc/Nintendo 3DS/" + ZEROS + "/" + ZEROS + "/title/00040000/" + title + "/data/00000001");
        Files.createDirectories(data.toPath());
        Files.write(new File(data, "system").toPath(), new byte[] {1, 2, 3});
        File hunter = new File(data, "user1");
        Files.write(hunter.toPath(), bytes(300, title.hashCode()));
        return hunter;
    }

    private void withSaveRule() throws IOException {
        saveRoot = tmp.newFolder("save root");
        saveBackups = tmp.newFolder("save_backups");
        regionSave = new RegionSave(saveRoot, saveBackups, () -> 1_800_000_000_000L);
    }

    private File notice() {
        return new File(paths.installedFile.getParentFile(), RegionSave.NOTICE_FILE);
    }

    private Installed installedNow() throws IOException {
        return Installed.parse(new String(Files.readAllBytes(paths.installedFile.toPath()), StandardCharsets.UTF_8));
    }

    /**
     * The game in the folder changed from the American to the European one at the latest mod version: the European set
     * is applied, the library is built again, installed.json says "eur", and the save moves after its copy with one notice.
     * Catches a region change that plays the American mod on the European game, or leaves the American library standing.
     */
    @Test
    public void aGameOfAnotherRegionMakesTheModAndTheLibraryAgainAndMovesTheSave() throws Exception {
        useBothRegions();
        withSaveRule();
        publishBothRegions("v0.3");
        writeInstalled("v0.3", false, true);
        File americanHunter = saveWithHunter("00126300");
        byte[] hunter = Files.readAllBytes(americanHunter.toPath());

        JobProgress end = run(european());

        assertEquals(why(end), JobProgress.Phase.DONE, end.phase);
        assertEquals(java.util.Arrays.asList("apply " + beta.setName("eur", false) + " +shared", "build"), calls);
        Installed i = installedNow();
        assertEquals(Regions.EUR, i.region);
        assertEquals(beta.setName("eur", false), i.setName);
        assertEquals(DownloaderTest.sha(files.get(beta.repository + "/v0.3/" + i.setName)), i.setSha256);
        assertEquals("the library was built for the European mod", LIB_ID, i.libraryId);
        assertEquals(HomeModel.Library.GOOD, i.libraryState(true, LIB_ID, LIB_ID, i.libraryFile.matches(libFile)));
        // the save went with it, byte for byte, after a copy of both games' folders
        File europeanHunter = new File(americanHunter.getParentFile().getParentFile().getParentFile().getParentFile(),
                "00126100/data/00000001/user1");
        assertArrayEquals(hunter, Files.readAllBytes(europeanHunter.toPath()));
        assertFalse(americanHunter.exists());
        File[] copies = new File(saveBackups, "region").listFiles();
        assertNotNull(copies);
        assertEquals(1, copies.length);
        assertTrue(new File(copies[0], "sdmc/Nintendo 3DS/" + ZEROS + "/" + ZEROS
                + "/title/00040000/00126300/data/00000001/user1").isFile());
        assertEquals("hf_note_save_moved_eur", new String(Files.readAllBytes(notice().toPath()), StandardCharsets.UTF_8));
    }

    /** Both games already have hunters: nothing moves and the notice says each keeps its own. */
    @Test
    public void bothSavesStayAndTheNoticeSaysSo() throws Exception {
        useBothRegions();
        withSaveRule();
        publishBothRegions("v0.3");
        writeInstalled("v0.3", false, true);
        File american = saveWithHunter("00126300");
        File european = saveWithHunter("00126100");
        byte[] a = Files.readAllBytes(american.toPath());
        byte[] e = Files.readAllBytes(european.toPath());
        JobProgress end = run(european());
        assertEquals(why(end), JobProgress.Phase.DONE, end.phase);
        assertEquals(Regions.EUR, installedNow().region);
        assertArrayEquals(a, Files.readAllBytes(american.toPath()));
        assertArrayEquals(e, Files.readAllBytes(european.toPath()));
        assertFalse(new File(saveBackups, "region").exists());
        assertEquals("hf_note_save_each_own", new String(Files.readAllBytes(notice().toPath()), StandardCharsets.UTF_8));
    }

    /** A copy that cannot be made stops the change before the record says "eur" and before anything of the save moves. */
    @Test
    public void aSaveWithoutItsCopyNeverMoves() throws Exception {
        useBothRegions();
        withSaveRule();
        publishBothRegions("v0.3");
        writeInstalled("v0.3", false, true);
        File americanHunter = saveWithHunter("00126300");
        Files.write(new File(saveBackups, "region").toPath(), new byte[] {1});   // a file where the copy's folder goes
        JobProgress end = run(european());
        assertEquals(why(end), JobProgress.Phase.FAILED, end.phase);
        assertEquals("hf_fail_backup_failed", end.failureReason.key);
        assertTrue("the American save is where it was", americanHunter.isFile());
        assertEquals("the record still names the game it was made for", Regions.USA, installedNow().region);
        assertFalse(notice().exists());
    }

    /** After a save question is answered the update stops with the old record, and the player starts it again. */
    @Test
    public void anAnsweredSaveQuestionStopsTheUpdate() throws Exception {
        useBothRegions();
        withSaveRule();
        regionSave = new RegionSave(saveRoot, saveBackups, () -> 1_800_000_000_000L) {
            @Override public Result move(String from, String to) throws java.io.IOException {
                throw new Again();
            }
        };
        publishBothRegions("v0.3");
        writeInstalled("v0.3", false, true);
        File americanHunter = saveWithHunter("00126300");
        JobProgress end = run(european());
        assertEquals(why(end), JobProgress.Phase.FAILED, end.phase);
        assertEquals("hf_fail_start_again", end.failureReason.key);
        assertTrue(americanHunter.isFile());
        assertEquals(Regions.USA, installedNow().region);
    }

    /** A first install on the European game: its region is recorded, its set used, and no save is touched. */
    @Test
    public void aFreshEuropeanInstallRecordsItsRegion() throws Exception {
        useBothRegions();
        withSaveRule();
        publishBothRegions("v0.3");
        File americanHunter = saveWithHunter("00126300");
        JobProgress end = run(european());
        assertEquals(why(end), JobProgress.Phase.DONE, end.phase);
        assertEquals(java.util.Arrays.asList("apply " + beta.setName("eur", false) + " +shared", "build"), calls);
        assertEquals(Regions.EUR, installedNow().region);
        assertTrue("with nothing installed there is no region to leave: the save stays", americanHunter.isFile());
        assertFalse(notice().exists());
    }

    /** The American game is as before: its set, its region in the record, no notice, a job saved without a region key. */
    @Test
    public void theAmericanJobIsAsItWas() throws Exception {
        useBothRegions();
        withSaveRule();
        publishBothRegions("v0.3");
        File hunter = saveWithHunter("00126300");
        JobProgress end = run(request("1.0.0", false));
        assertEquals(why(end), JobProgress.Phase.DONE, end.phase);
        assertEquals(java.util.Arrays.asList("apply " + beta.setName("usa", false) + " +shared", "build"), calls);
        assertEquals(Regions.USA, installedNow().region);
        assertTrue(hunter.isFile());
        assertFalse(notice().exists());
        // an update on the same region does not touch the save either
        calls.clear();
        publishBothRegions("v0.4");
        JobProgress again = run(request("1.0.0", false));
        assertEquals(why(again), JobProgress.Phase.DONE, again.phase);
        assertTrue(hunter.isFile());
        assertFalse(notice().exists());
        assertFalse(new File(saveBackups, "region").exists());
    }

    /** A job built without the rule (the other tests' parts) records the region and leaves every save alone. */
    @Test
    public void withoutTheRuleNothingOfTheSaveIsTouched() throws Exception {
        useBothRegions();
        publishBothRegions("v0.3");
        writeInstalled("v0.3", false, true);
        JobProgress end = run(european());
        assertEquals(why(end), JobProgress.Phase.DONE, end.phase);
        assertEquals(Regions.EUR, installedNow().region);
        assertFalse(notice().exists());
    }

    /** A job that never started its plan still ends in a snapshot the screens can show. */
    @Test
    public void idleSnapshotIsQuiet() {
        assertEquals(JobProgress.Phase.IDLE, JobProgress.IDLE.phase);
        assertFalse(JobProgress.IDLE.active());
        assertTrue(JobProgress.starting(10).active());
        assertNull(JobProgress.IDLE.failureReason);
        JobProgress interrupted = JobProgress.starting(300).interrupted();
        assertEquals(JobProgress.Phase.FAILED, interrupted.phase);
        assertEquals("hf_fail_interrupted", interrupted.failureReason.key);
    }

    /** The request is saved whole and read back (the app goes on with it after replacing itself). */
    @Test
    public void theRequestRoundTrips() throws IOException {
        File xx = new File(gameFolder, "xx.cci");
        Files.write(xx.toPath(), new byte[] {3});
        UpdateRequest r = new UpdateRequest("heavenfall_beta", new JobPaths(paths.places, paths.gameDump, paths.updateDump,
                xx), "1.2.3", true, false, true, 250);
        UpdateRequest back = UpdateRequest.tryParse(r.toJson(), paths.places, gameFolder);
        assertNotNull(back);
        assertEquals(r.toJson(), back.toJson());
        assertEquals(xx.getCanonicalFile(), back.paths.xxDump.getCanonicalFile());
        assertNull(UpdateRequest.tryParse("{\"format\": 1}", paths.places, gameFolder));
        assertNull(UpdateRequest.tryParse("nonsense", paths.places, gameFolder));
    }

    /**
     * F2: the mod's code is checked against the record before every build: a mod changed since it was made is never
     * built (MOD_CHANGED, and Home offers Reinstall).
     */
    @Test
    public void aChangedModIsNeverBuilt() throws Exception {
        publishMod("v0.3", false);
        publishApp("v1.0.0");
        writeInstalled("v0.3", false, false);
        Files.write(new File(paths.modDir, "exefs/code.bin").toPath(), "other code".getBytes(StandardCharsets.UTF_8));
        JobProgress end = run(request("1.0.0", false));
        assertEquals(why(end), JobProgress.Phase.FAILED, end.phase);
        assertEquals("hf_fail_mod_changed", end.failureReason.key);
        assertFalse("nothing was built", calls.contains("build"));
        Files.delete(new File(paths.modDir, "exefs/code.bin").toPath());
        calls.clear();
        JobProgress gone = run(request("1.0.0", false));
        assertEquals("hf_fail_mod_changed", gone.failureReason.key);
        assertFalse(calls.contains("build"));
    }

    /** F3: the battery block applies to the build step when it starts, not to the downloads before it. */
    @Test
    public void aLowBatteryStopsTheBuildStepOnly() throws Exception {
        publishMod("v0.3", false);
        conditions = new UpdateRunner.Conditions() {
            @Override
            public int batteryPercent() {
                return 3;
            }

            @Override
            public boolean charging() {
                return false;
            }
        };
        JobProgress end = run(request("1.0.0", false));
        assertEquals(why(end), JobProgress.Phase.FAILED, end.phase);
        assertEquals("hf_fail_build_battery", end.failureReason.key);
        assertEquals(UpdatePlan.StepKind.BUILD, end.step);
        assertEquals("the mod was applied before the build step stopped",
                java.util.Arrays.asList("apply " + beta.setName("usa", false) + " +shared"), calls);
    }

    /** The build's own measure of its time left (BuildEta) is the time the bar shows during the build. */
    @Test
    public void theBuildsOwnTimeLeftIsShown() throws Exception {
        publishMod("v0.3", false);
        buildMsLeft = 123_456;
        JobProgress end = run(request("1.0.0", false));
        assertEquals(why(end), JobProgress.Phase.DONE, end.phase);
        boolean shown = false;
        for (JobProgress p : seen) if (p.step == UpdatePlan.StepKind.BUILD && p.msLeft == 123_456) shown = true;
        assertTrue("the build's measure, not the plan's guess: " + seen, shown);
    }

    /** The app's own update goes on when the mod's release cannot be read, whatever optional game the folder has. */
    @Test
    public void aNewOptionalGameNeverHoldsTheAppsUpdateBack() throws Exception {
        writeInstalled("v0.3", false, true);
        publishApp("v1.1.0");
        for (UpdateRequest change : new UpdateRequest[] {withMh4g(false, ""), withMh4g(true, "")}) {
            calls.clear();
            JobProgress end = run(change);
            assertEquals(why(end), JobProgress.Phase.RESTARTING, end.phase);
            assertTrue(calls.toString(), calls.get(0).startsWith("install "));
            Installed kept = InstalledStore.read(paths.installedFile);
            assertFalse(kept.withXx || kept.withMh4g);
        }
    }

    @Test
    public void buildAgainAndItsRetryUseOnlyTheInstalledMod() throws Exception {
        writeInstalled("v0.3", true, true);
        Installed old = InstalledStore.read(paths.installedFile);
        Installed both = old.applied(old.modVersion, old.setName, old.setSha256, true, true, old.codeSha256,
                old.modCodeSha256, "HUD80", Regions.USA);
        Files.write(paths.installedFile.toPath(), both.toJson().getBytes(StandardCharsets.UTF_8));
        publishApp("v1.1.0");
        publishMod("v0.4", false);
        UpdateRequest rebuild = new UpdateRequest(beta.id, paths, "1.0.0", true, true, false, true, 0, "", Regions.USA);
        buildFails = new UpdateException(UpdateFailure.BUILD_MEMORY, "interrupted");
        assertEquals(JobProgress.Phase.FAILED, run(rebuild).phase);
        buildFails = null;
        JobProgress retry = run(JobState.savedRequest(paths.places, gameFolder).resumed(null, "1.0.0"));
        assertEquals(why(retry), JobProgress.Phase.DONE, retry.phase);
        assertEquals(java.util.Arrays.asList("build", "build"), calls);
        assertTrue(server.requests.isEmpty());
        Installed after = InstalledStore.read(paths.installedFile);
        assertEquals(old.modVersion, after.modVersion);
        assertTrue(after.withXx && after.withMh4g);
        assertEquals("HUD80", after.variant);
    }

    private File xxDump() throws IOException {
        File xx = new File(gameFolder, "xx.cci");
        Files.write(xx.toPath(), new byte[] {3});
        return xx;
    }

    private UpdateRequest withMh4g(boolean xx, String variant) throws IOException {
        File other = new File(gameFolder, "other.cci");
        Files.write(other.toPath(), new byte[] {4});
        JobPaths dumps = new JobPaths(paths.places, paths.gameDump, paths.updateDump, xx ? xxDump() : null, other);
        return new UpdateRequest(beta.id, dumps, "1.0.0", xx, true, false, false, 0, variant, Regions.USA);
    }

    @Test
    public void aSavedOptionsJobWithNoXxFileStopsBeforeDownloading() throws Exception {
        writeInstalled("v0.3", true, true);
        publishModWithVariant("v0.3", "HUD80", true);
        JobProgress end = run(request("1.0.0", true, "HUD80"));
        assertEquals(why(end), JobProgress.Phase.FAILED, end.phase);
        assertEquals("hf_apply_xx_needed", end.failureReason.key);
        for (String r : server.requests) assertFalse(r, r.contains("/releases/download/"));
        assertTrue(calls.isEmpty());
    }

    @Test
    public void aChangedReleaseCannotDropTheInstalledXxBehindHomesBack() throws Exception {
        writeInstalled("v0.3", true, true);
        publishMod("v0.4", false);
        JobProgress end = run(request("1.0.0", true));
        assertEquals(JobProgress.Phase.FAILED, end.phase);
        assertEquals("hf_refusal_no_set", end.failureReason.key);
        assertTrue(InstalledStore.read(paths.installedFile).withXx);
        assertTrue(calls.isEmpty());
    }

    @Test
    public void addingAndRemovingMh4gOnlyRebuildsChangedCode() throws Exception {
        Map<String, byte[]> files = modFiles(false);
        String delta = beta.setName("usa", false, true, "");
        files.put(delta, bytes(53000, 12));
        publish(beta.repository, "v0.3", files);
        writeInstalled("v0.3", false, true);
        JobProgress added = run(withMh4g(false, ""));
        assertEquals(why(added), JobProgress.Phase.DONE, added.phase);
        assertEquals("apply " + beta.setName("usa", false) + " +" + delta + " +shared", calls.get(0));
        assertFalse(calls.contains("build"));
        assertTrue(InstalledStore.read(paths.installedFile).withMh4g);
        calls.clear();
        appliedCode = Support.sha('d');
        JobProgress removed = run(request("1.0.0", false));
        assertEquals(why(removed), JobProgress.Phase.DONE, removed.phase);
        assertEquals("apply " + beta.setName("usa", false) + " +shared", calls.get(0));
        assertTrue(calls.contains("build"));
        assertFalse(InstalledStore.read(paths.installedFile).withMh4g);
    }

    @Test
    public void mh4gWithXxUsesOneCombinedDeltaAndSurvivesARebuild() throws Exception {
        Map<String, byte[]> files = modFiles(true);
        String delta = beta.setName("usa", true, true, "HUD80");
        files.put(delta, bytes(54000, 13));
        files.put(beta.setName("usa", true, "HUD80"), bytes(55000, 14));
        files.put(beta.setName("usa", true, true, ""), bytes(56000, 15));
        publish(beta.repository, "v0.3", files);
        JobProgress added = run(withMh4g(true, "HUD80"));
        assertEquals(why(added), JobProgress.Phase.DONE, added.phase);
        assertEquals("apply " + beta.setName("usa", true) + " +" + delta + " +shared", calls.get(0));
        Installed record = InstalledStore.read(paths.installedFile);
        assertTrue(record.withMh4g && record.withXx && record.hasLibrary());
        assertEquals("HUD80", record.variant);
        calls.clear();
        run(withMh4g(true, "HUD80"));
        assertTrue(calls.isEmpty());
    }

    @Test
    public void releaseMissingTheCombinedSetKeepsTheOrdinaryVariant() throws Exception {
        publishModWithVariant("v0.3", "TwoScreens", false);
        JobProgress end = run(withMh4g(false, "TwoScreens"));
        assertEquals(why(end), JobProgress.Phase.DONE, end.phase);
        assertEquals("apply " + beta.setName("usa", false) + " +" + beta.setName("usa", false, "TwoScreens")
                + " +shared", calls.get(0));
        Installed record = InstalledStore.read(paths.installedFile);
        assertFalse(record.withMh4g);
        assertEquals("TwoScreens", record.variant);
    }

    @Test
    public void restartKeepsMh4gAndRejectsAnOutsidePath() throws IOException {
        UpdateRequest r = withMh4g(false, "HUD70");
        Resume note = Resume.tryParse(new Resume(beta.id, "1.1.0", "v0.3", false, true, 250).toJson());
        UpdateRequest back = UpdateRequest.tryParse(r.toJson(), paths.places, gameFolder).resumed(note, "1.1.0");
        assertTrue(back.mh4g && note.withMh4g);
        assertEquals(r.paths.mh4gDump.getCanonicalFile(), back.paths.mh4gDump);
        assertEquals("HUD70", back.variant);
        JobPaths outside = new JobPaths(paths.places, paths.gameDump, paths.updateDump, null, tmp.newFile());
        UpdateRequest unsafe = new UpdateRequest(beta.id, outside, "1.0.0", false, true, false, false, 0, "", Regions.USA);
        assertNull(UpdateRequest.tryParse(unsafe.toJson(), paths.places, gameFolder));
    }
}
