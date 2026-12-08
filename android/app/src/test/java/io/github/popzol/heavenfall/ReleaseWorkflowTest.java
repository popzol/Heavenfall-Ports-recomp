package io.github.popzol.heavenfall;

import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import java.util.ArrayList;
import java.util.List;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

import org.junit.Test;

/** F7: what builds the APK never holds the signing key, and what signs it runs alone, approved, from main. */
public class ReleaseWorkflowTest {
    private static String workflow() {
        return Support.readRepo(".github/workflows/build.yml");
    }

    private static String job(String all, String name) {
        int at = all.indexOf("\n  " + name + ":\n");
        assertTrue("no job " + name, at >= 0);
        Matcher next = Pattern.compile("\n  [a-z][a-z0-9_-]*:\n").matcher(all);
        int end = all.length();
        if (next.find(at + 1)) end = next.start();
        return all.substring(at, end);
    }

    /**
     * Catches the key in the job that runs the build's code (any script of the repository, any dependency, could read
     * it), a release job that builds, one without its environment (no reviewers), and a tag released from a commit
     * that is not on main.
     */
    @Test
    public void theKeyIsOnlyInTheApprovedReleaseJob() {
        String all = workflow();
        String build = job(all, "build");
        String release = job(all, "release");
        assertFalse("the build job sees no secret", build.contains("secrets."));
        assertTrue(build.contains("contents: read"));
        assertFalse("the build job writes no key", build.contains("base64 -d") || build.contains("> android/keystore.properties"));
        assertTrue(release.contains("environment: release"));
        assertTrue(release.contains("needs: [build, pc]"));
        String pc = job(all, "pc");
        assertFalse("the PC job sees no secret", pc.contains("secrets."));
        assertTrue(pc.contains("contents: read"));
        assertTrue("the PC job is gated by the tag too", pc.contains("heavenfall/VERSION"));
        assertFalse("the PC job signs and publishes nothing", pc.contains("gh release") || pc.contains("environment:"));
        assertTrue(release.contains("git merge-base --is-ancestor \"$GITHUB_SHA\" origin/main"));
        for (String building : new String[] {"gradlew", "build_apk", "build_sdl3", "pip install", "run_tests"}) {
            assertFalse("the release job builds nothing: " + building, release.contains(building));
        }
        assertTrue(release.contains("zipalign\" -f -P 16 4"));
        assertTrue(release.contains("apksigner\" verify --print-certs"));
        assertTrue(release.contains("Android Debug"));
    }

    /**
     * Catches a release that does not carry the build file the phone reads before an update (its library id and the
     * objects' key): made in the build job from the same tools, checked against the APK's own id, listed in the release
     * file and attached to the release, under the exact name the app asks for.
     */
    @Test
    public void theReleaseCarriesItsBuildFile() {
        String all = workflow();
        String build = job(all, "build");
        String release = job(all, "release");
        assertTrue(build.contains("heavenfall/tools/make_build_json.py --out " + BuildInfo.ASSET_NAME));
        assertTrue("checked against the APK's id", build.contains("assets/code_library_id.txt"));
        assertTrue(build.contains(BuildInfo.ASSET_NAME));
        assertTrue("listed in the release file", release.contains("make_release_json.py")
                && release.contains("Heavenfall-android.apk.sha256 \\\n            " + BuildInfo.ASSET_NAME));
        assertTrue("attached", release.contains("gh release create \"$TAG\" Heavenfall-android.apk "
                + "Heavenfall-android.apk.sha256 " + BuildInfo.ASSET_NAME));
        assertTrue("the Python test of the asset maker runs", all.contains("python -m unittest discover -s heavenfall/tools"));
    }

    /**
     * Catches a release without the PC zip, one whose legacy release file is not under the repository's old name (the
     * installed APKs 1.1.x would refuse every address in it: ReleaseRules.urlOk), a release file attached under another
     * name, and a toolchain downloaded without its SHA-256 pinned.
     */
    @Test
    public void thePcZipAndBothReleaseFilesAreInOneRelease() {
        String all = workflow();
        String pc = job(all, "pc");
        String release = job(all, "release");
        assertTrue(pc.contains("PACK=1 bash scripts/build_pc.sh"));
        assertTrue("llvm-mingw pinned by SHA-256", pc.matches("(?s).*20241217.*\\$expected = '[0-9a-f]{64}'.*"));
        assertTrue(pc.contains("MH4UHeavenfallPC-windows.zip.sha256"));
        assertTrue(release.contains("--legacy-repository popzol/heavenfall-recomp-android "
                + "--legacy-out Heavenfall-android-release.json"));
        assertTrue(release.contains("--out Heavenfall-release.json"));
        assertTrue("the release carries the PC zip and both release files", release.contains(
                "MH4UHeavenfallPC-windows.zip MH4UHeavenfallPC-windows.zip.sha256 \\\n"
                + "            Heavenfall-release.json Heavenfall-android-release.json"));
        assertTrue(release.contains("sha256sum -c MH4UHeavenfallPC-windows.zip.sha256"));
    }

    /** Catches an action, a Python package or the Gradle wrapper that can change under the same name. */
    @Test
    public void everythingTheBuildFetchesIsPinned() {
        String all = workflow();
        Matcher uses = Pattern.compile("uses: ([^\\s]+)").matcher(all);
        List<String> loose = new ArrayList<>();
        int n = 0;
        while (uses.find()) {
            n++;
            if (!uses.group(1).matches("[\\w.-]+/[\\w./-]+@[0-9a-f]{40}")) loose.add(uses.group(1));
        }
        assertTrue(n > 5);
        assertTrue("actions not pinned to a commit: " + loose, loose.isEmpty());
        assertTrue(all.contains("gradle/actions/wrapper-validation@"));
        assertTrue(all.contains("pip install --require-hashes --only-binary :all: -r .github/ci-requirements.txt"));
        assertFalse(all.contains("pip install cmake"));
        String reqs = Support.readRepo(".github/ci-requirements.txt");
        for (String line : reqs.split("\n")) {
            String t = line.trim();
            if (t.isEmpty() || t.startsWith("#") || t.startsWith("--hash=")) continue;
            assertTrue("pinned to one version: " + t, t.matches("[a-z0-9_-]+==[0-9][0-9a-z.]* \\\\"));
        }
        assertTrue(reqs.contains("--hash=sha256:"));
        String wrapper = Support.readRepo("android/gradle/wrapper/gradle-wrapper.properties");
        assertTrue(wrapper.matches("(?s).*distributionSha256Sum=[0-9a-f]{64}.*"));
    }
}
