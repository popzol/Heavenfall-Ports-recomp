package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

/**
 * B367: the content provider that hands the downloaded APK to Android's installer shows one folder (the job's
 * downloads) and only APK files right in it; any other name, a path out of the folder or a link is no file.
 */
public class ApkProviderRulesTest {
    @Rule
    public TemporaryFolder tmp = new TemporaryFolder();

    @Test
    public void onlyAnApkRightInTheDownloadsIsServed() throws IOException {
        File downloads = tmp.newFolder("downloads");
        File apk = new File(downloads, "heavenfall.apk");
        Files.write(apk.toPath(), new byte[] {1});
        File other = new File(downloads, "set.hfpatch");
        Files.write(other.toPath(), new byte[] {1});
        File outside = new File(tmp.getRoot(), "secret.apk");
        Files.write(outside.toPath(), new byte[] {1});
        assertEquals(apk.getCanonicalFile(), ApkProviderRules.resolve(downloads, "heavenfall.apk"));
        assertNull("not an APK", ApkProviderRules.resolve(downloads, "set.hfpatch"));
        assertNull("not there", ApkProviderRules.resolve(downloads, "missing.apk"));
        assertNull("out of the folder", ApkProviderRules.resolve(downloads, "../secret.apk"));
        assertNull("a path, not a name", ApkProviderRules.resolve(downloads, "sub/heavenfall.apk"));
        assertNull(ApkProviderRules.resolve(downloads, null));
        assertNull(ApkProviderRules.resolve(downloads, ""));
        assertNull(ApkProviderRules.resolve(null, "heavenfall.apk"));
    }
}
