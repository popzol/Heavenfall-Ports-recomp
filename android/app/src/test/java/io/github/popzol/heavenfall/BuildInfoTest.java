package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.Arrays;
import java.util.Collections;

import org.junit.After;
import org.junit.Before;
import org.junit.Test;

/** A21: the build file of an app release (Heavenfall-android-build.json), through the release rules. */
public class BuildInfoTest {
    private static final String GOOD = "{\"library_id\": \"0123456789abcdef\", \"objects_key\": \"fedcba9876543210\"}";
    private static final String NAME = BuildInfo.ASSET_NAME;

    private FakeServer server;
    private final Editions editions = Support.editions();
    private final Editions.App app = editions.app();

    @Before
    public void start() throws IOException {
        server = new FakeServer();
    }

    @After
    public void stop() {
        server.close();
    }

    private static String sha256(byte[] bytes) throws Exception {
        StringBuilder hex = new StringBuilder();
        for (byte b : MessageDigest.getInstance("SHA-256").digest(bytes)) hex.append(String.format("%02x", b & 0xFF));
        return hex.toString();
    }

    /** The app release with its APK and a build file whose listed size and digest are given (null: the real ones). */
    private ReleaseClient.Answer publish(byte[] body, Long size, String digest, String url) throws Exception {
        String tag = "v1.0.2";
        String apk = Support.goodAsset(app.repository, tag, app.apk, 9_000_000, 'a');
        String build = Support.asset(NAME, String.valueOf(size != null ? size : body.length),
                "\"sha256:" + (digest != null ? digest : sha256(body)) + "\"",
                url != null ? url : Support.url(app.repository, tag, NAME));
        server.json("/api/repos/" + app.repository + "/releases/latest", Support.release(tag, apk, build));
        server.file("/github/" + app.repository + "/releases/download/" + tag + "/" + NAME, body);
        return new ReleaseClient(server.map()).latestApp(app);
    }

    private BuildInfo read(byte[] body, Long size, String digest, String url) throws Exception {
        ReleaseClient client = new ReleaseClient(server.map());
        ReleaseClient.Answer a = publish(body, size, digest, url);
        assertTrue("the release itself is fine", a.ok());
        return client.buildInfo(a);
    }

    /** The file the workflow writes is read: its two fields, from the release's own address. */
    @Test
    public void aGoodFileIsRead() throws Exception {
        BuildInfo b = read(GOOD.getBytes(StandardCharsets.UTF_8), null, null, null);
        assertNotNull(b);
        assertEquals("0123456789abcdef", b.libraryId);
        assertEquals("fedcba9876543210", b.objectsKey);
    }

    /** A release without the file counts as one that says nothing: no failure, no build info. */
    @Test
    public void noFileIsNone() {
        String tag = "v1.0.1";
        server.json("/api/repos/" + app.repository + "/releases/latest",
                Support.release(tag, Support.goodAsset(app.repository, tag, app.apk, 9_000_000, 'a')));
        ReleaseClient client = new ReleaseClient(server.map());
        ReleaseClient.Answer a = client.latestApp(app);
        assertTrue(a.ok());
        assertFalse(a.release.has(NAME));
        assertNull(client.buildInfo(a));
    }

    /**
     * A file whose size or digest differs from what the release lists is not used (the bytes are not the ones the
     * release vouched for): the release counts as one that says nothing.
     */
    @Test
    public void aFileThatIsNotWhatTheReleaseListsIsNotUsed() throws Exception {
        byte[] body = GOOD.getBytes(StandardCharsets.UTF_8);
        assertNull("size", read(body, (long) body.length + 1, null, null));
        assertNull("size", read(body, (long) body.length - 1, null, null));
        assertNull("digest", read(body, null, sha256("other".getBytes(StandardCharsets.UTF_8)), null));
    }

    /** What the file says must be the two fields, 8 to 64 lower-case hex digits each, and nothing else. */
    @Test
    public void onlyTheTwoFieldsAreAccepted() {
        assertNotNull(BuildInfo.parse(GOOD));
        String[] bad = {null, "", "{", "[]", "{}", "{\"library_id\": \"0123456789abcdef\"}",
                "{\"objects_key\": \"fedcba9876543210\"}",
                "{\"library_id\": \"0123456789abcdef\", \"objects_key\": \"fedcba9876543210\", \"more\": \"x\"}",
                "{\"library_id\": \"0123456789ABCDEF\", \"objects_key\": \"fedcba9876543210\"}",
                "{\"library_id\": \"xyz\", \"objects_key\": \"fedcba9876543210\"}",
                "{\"library_id\": 12345678, \"objects_key\": \"fedcba9876543210\"}",
                "{\"library_id\": \"0123456789abcdef\", \"other\": \"fedcba9876543210\"}",
                "{\"library_id\": \"../../etc/passwd\", \"objects_key\": \"fedcba9876543210\"}"};
        for (String json : bad) assertNull(String.valueOf(json), BuildInfo.parse(json));
        StringBuilder big = new StringBuilder("{\"library_id\": \"0123456789abcdef\", \"objects_key\": \"fedcba9876543210\",");
        for (int i = 0; i < BuildInfo.MAX_BYTES; i++) big.append(' ');
        assertNull("a file over the cap", BuildInfo.parse(big.append("}").toString()));
    }

    /** The release rules for the file: the exact name, a size, a sha256 digest, the repository's own address. */
    @Test
    public void theReleaseRulesHoldForTheFile() {
        String repo = app.repository;
        String tag = "v1.0.2";
        String apk = Support.goodAsset(repo, tag, app.apk, 9_000_000, 'a');
        java.util.List<String> wanted = Collections.singletonList(app.apk);
        java.util.List<String> optional = Collections.singletonList(NAME);
        String[] broken = {
                Support.asset(NAME, null, "\"sha256:" + Support.sha('b') + "\"", Support.url(repo, tag, NAME)),
                Support.asset(NAME, "0", "\"sha256:" + Support.sha('b') + "\"", Support.url(repo, tag, NAME)),
                Support.asset(NAME, "100", null, Support.url(repo, tag, NAME)),
                Support.asset(NAME, "100", "\"md5:" + Support.sha('b') + "\"", Support.url(repo, tag, NAME)),
                Support.asset(NAME, "100", "\"sha256:" + Support.sha('b') + "\"", "https://evil.example/" + NAME),
                Support.asset(NAME, "100", "\"sha256:" + Support.sha('b') + "\"", Support.url(repo, tag, "other.json")),
                Support.asset(NAME, "100", "\"sha256:" + Support.sha('b') + "\"", Support.url(repo, tag, "../" + NAME)),
        };
        for (String asset : broken) {
            ReleaseRules.Result r = ReleaseRules.parse(Support.release(tag, apk, asset), repo, wanted, optional);
            assertTrue("a bad optional file never refuses the release: " + asset, r.ok());
            assertFalse("a bad optional file is left out: " + asset, r.release.has(NAME));
            assertTrue(r.release.has(app.apk));
            // the same file asked for as a wanted one is refused, as every wanted file is
            assertFalse(asset, ReleaseRules.parse(Support.release(tag, apk, asset), repo, Arrays.asList(app.apk, NAME)).ok());
        }
        String good = Support.goodAsset(repo, tag, NAME, 100, 'b');
        assertTrue(ReleaseRules.parse(Support.release(tag, apk, good), repo, wanted, optional).release.has(NAME));
        // a name that is not the exact one is not the file
        String other = Support.goodAsset(repo, tag, "heavenfall-android-build.json", 100, 'b');
        assertFalse(ReleaseRules.parse(Support.release(tag, apk, other), repo, wanted, optional).release
                .has("heavenfall-android-build.json"));
        // twice: neither is used
        ReleaseRules.Result twice = ReleaseRules.parse(Support.release(tag, apk, good, good), repo, wanted, optional);
        assertTrue(twice.ok());
        assertFalse(twice.release.has(NAME));
    }

    /** The update check carries the file's two fields and the sizes of what is on offer into the home screen's input. */
    @Test
    public void theCheckFillsTheCostsInputs() throws Exception {
        byte[] body = GOOD.getBytes(StandardCharsets.UTF_8);
        ReleaseClient client = new ReleaseClient(server.map());
        publish(body, null, null, null);
        Editions.Edition beta = editions.first();
        String modTag = "v0.4";
        server.json("/api/repos/" + beta.repository + "/releases/latest", Support.release(modTag,
                Support.goodAsset(beta.repository, modTag, beta.setName("usa", false), 30_000_000, 'c'),
                Support.goodAsset(beta.repository, modTag, beta.setName("usa", true), 60_000_000, 'd'),
                Support.goodAsset(beta.repository, modTag, beta.sharedFile, 5_000_000, 'e')));
        HomeModel.Input in = new HomeModel.Input();
        UpdateCheck.fill(UpdateCheck.fetch(client, editions, beta), editions, in);
        assertEquals("v1.0.2", in.latestApp);
        assertNotNull(in.latestAppBuild);
        assertEquals("0123456789abcdef", in.latestAppBuild.libraryId);
        assertEquals(9_000_000, in.appBytes);
        assertEquals(30_000_000, in.setBytes);
        assertEquals(60_000_000, in.setXxBytes);
        assertEquals(5_000_000, in.sharedBytes);
        // a build file that does not match its digest: the app release is still offered, with no build info
        publish(body, null, Support.sha('0'), null);
        HomeModel.Input again = new HomeModel.Input();
        UpdateCheck.fill(UpdateCheck.fetch(client, editions, beta), editions, again);
        assertEquals("v1.0.2", again.latestApp);
        assertNull(again.latestAppBuild);
    }
}
