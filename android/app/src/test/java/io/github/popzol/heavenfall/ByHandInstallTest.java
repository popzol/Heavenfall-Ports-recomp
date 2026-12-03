package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

import org.junit.Before;
import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

/**
 * B367: the install the phone refused is left to the player's own button. What the button needs (the job's resume
 * note and the downloaded APK) is kept beside the job, and offered only while the app is still older than the APK.
 */
public class ByHandInstallTest {
    @Rule
    public TemporaryFolder tmp = new TemporaryFolder();

    private JobPaths.Places places;
    private File apk;

    @Before
    public void start() throws IOException {
        File root = tmp.newFolder("job");
        places = new JobPaths.Places(new File(root, "downloads"), new File(root, "staging"), new File(root, "mod"),
                new File(root, "installed.json"), new File(root, "resume.json"), new File(root, "job.json"),
                new File(root, "lib"));
        apk = new File(places.downloads, "app.apk");
        Files.createDirectories(places.downloads.toPath());
        Files.write(apk.toPath(), new byte[] {1, 2, 3});
    }

    private static Resume note() {
        return new Resume("heavenfall_beta", "v1.1.2", "v0.3", false, 900);
    }

    @Test
    public void nothingIsPendingWithoutARefusal() {
        assertFalse(ByHandInstall.pending(places, apk, "1.1.0"));
        assertNull(ByHandInstall.read(places));
    }

    /** A refused install is offered as long as the app is older than the APK and the APK is there. */
    @Test
    public void aRefusedInstallIsPendingWhileTheAppIsOlder() throws IOException {
        ByHandInstall.remember(places, note());
        assertTrue(ByHandInstall.pending(places, apk, "1.1.0"));
        assertEquals("v1.1.2", ByHandInstall.read(places).appTarget);
        assertFalse("the app was replaced: nothing is pending", ByHandInstall.pending(places, apk, "1.1.2"));
        assertFalse("an app newer than the APK", ByHandInstall.pending(places, apk, "1.2.0"));
        assertTrue(Records.delete(apk));
        assertFalse("the APK is gone: no button", ByHandInstall.pending(places, apk, "1.1.0"));
    }

    /** The button writes the job's resume note, exactly the one the silent path writes, and keeps its own copy. */
    @Test
    public void thePreparedNoteIsTheJobsResumeNote() throws IOException {
        ByHandInstall.remember(places, note());
        assertTrue(ByHandInstall.prepare(places, apk, "1.1.0"));
        Resume written = Resume.tryParse(new String(Files.readAllBytes(places.resumeFile.toPath()), StandardCharsets.UTF_8));
        assertNotNull(written);
        assertEquals(note().toJson(), written.toJson());
        assertTrue("a cancel in Android's installer: the button is offered again", ByHandInstall.pending(places, apk, "1.1.0"));
    }

    @Test
    public void nothingIsPreparedWhenNothingIsPending() throws IOException {
        assertFalse(ByHandInstall.prepare(places, apk, "1.1.0"));
        assertFalse(places.resumeFile.exists());
        ByHandInstall.remember(places, note());
        assertFalse(ByHandInstall.prepare(places, apk, "1.1.2"));
        assertFalse(places.resumeFile.exists());
    }

    @Test
    public void forgettingEndsTheOffer() throws IOException {
        ByHandInstall.remember(places, note());
        ByHandInstall.forget(places);
        assertFalse(ByHandInstall.pending(places, apk, "1.1.0"));
    }

    /** A discarded job takes the offer with it (its APK goes with the downloads). */
    @Test
    public void discardingTheJobForgetsTheOffer() throws IOException {
        ByHandInstall.remember(places, note());
        JobState.discard(places);
        assertFalse(ByHandInstall.file(places).exists());
    }

    @Test
    public void aBrokenRecordIsNoOffer() throws IOException {
        Files.write(ByHandInstall.file(places).toPath(), "{nope".getBytes(StandardCharsets.UTF_8));
        assertFalse(ByHandInstall.pending(places, apk, "1.1.0"));
    }
}
