package io.github.popzol.heavenfall;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Iterator;
import java.util.Locale;
import java.util.regex.Pattern;

import org.json.JSONObject;

/**
 * What an app release says about the game's code library it builds, before anything of it is downloaded: its small
 * asset {@code Heavenfall-android-build.json} ({@code {"library_id": ..., "objects_key": ...}}, made by the release's
 * workflow). The library's id is the id of the tools the release builds with; the objects' key is what the objects'
 * cache keys every unit by apart from its C (the compile flags, the compiler, the runtime's headers). The same id as the
 * installed library: nothing to build; another id with the same key: the units that changed; another key: every unit
 * from zero ({@link UpdateCost}). The file is read through the release rules ({@link ReleaseRules}: exact name, size,
 * SHA-256 digest, the release's own address) and is itself held to a strict shape: two fields, nothing else.
 */
public final class BuildInfo {
    /**
     * The release's file, by this exact name (a constant here, not a line of editions.json: that table is made by the mod's
     * release tools, which would not know it).
     */
    public static final String ASSET_NAME = "Heavenfall-android-build.json";
    /** The most bytes the file may have: it is two short strings. */
    public static final int MAX_BYTES = 4096;
    private static final Pattern HEX = Pattern.compile("[0-9a-f]{8,64}");

    public final String libraryId;
    public final String objectsKey;

    private BuildInfo(String libraryId, String objectsKey) {
        this.libraryId = libraryId;
        this.objectsKey = objectsKey;
    }

    /** The file's content, or null when it is not what the release's workflow writes. */
    public static BuildInfo parse(String json) {
        if (json == null || json.length() > MAX_BYTES) return null;
        JSONObject o = Json.object(json);
        if (o == null || o.length() != 2) return null;
        String id = Json.string(o, "library_id");
        String key = Json.string(o, "objects_key");
        if (id == null || key == null || !HEX.matcher(id).matches() || !HEX.matcher(key).matches()) return null;
        Iterator<String> names = o.keys();
        while (names.hasNext()) {
            String name = names.next();
            if (!name.equals("library_id") && !name.equals("objects_key")) return null;
        }
        return new BuildInfo(id, key);
    }

    /**
     * The file {@code asset} of a release (already through {@link ReleaseRules}), read and checked against its size and
     * digest; null when it cannot be had or is not right (the release then counts as one that builds a part).
     */
    static BuildInfo fetch(ReleaseRules.Asset asset, UrlMap map) {
        if (asset == null || asset.size > MAX_BYTES) return null;
        try (Http.Response r = Http.get(asset.url, false, map, 0, "application/octet-stream")) {
            if (!r.ok()) return null;
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            try (InputStream in = r.body()) {
                byte[] buffer = new byte[1024];
                int n;
                while ((n = in.read(buffer)) > 0) {
                    out.write(buffer, 0, n);
                    if (out.size() > MAX_BYTES) return null;
                }
            }
            byte[] bytes = out.toByteArray();
            if (bytes.length != asset.size || !sha256(bytes).equals(asset.sha256)) return null;
            return parse(new String(bytes, StandardCharsets.UTF_8));
        } catch (UpdateException | IOException e) {
            return null;
        }
    }

    private static String sha256(byte[] bytes) {
        try {
            StringBuilder hex = new StringBuilder();
            for (byte b : MessageDigest.getInstance("SHA-256").digest(bytes)) hex.append(String.format(Locale.ROOT, "%02x", b & 0xFF));
            return hex.toString();
        } catch (NoSuchAlgorithmException e) {
            throw new IllegalStateException(e);
        }
    }
}
