package io.github.popzol.heavenfall;

import org.json.JSONObject;

/**
 * What is installed, as {@code installed.json} (in the app's private storage) records it, written by the app only
 * after the mod's folder replaced the old one: the edition, the mod's version, the set it was made from (its name and
 * SHA-256, and whether it is the one with MH XX), the SHA-256 of the mod's executable, the digest of the mod's code
 * ({@link ModCode}) when it was applied, and what the code library was built for: the id of the tools that built it,
 * the mod code digest it was built from and the library file it left ({@link LibraryFile}). The library's three are
 * all empty while there is none. Immutable.
 */
public final class Installed {
    public static final String FILE = "installed.json";
    /** 2: the mod's code digest and the library file are recorded (1 had neither: read as nothing installed). */
    public static final int FORMAT = 2;

    /** The text is not an installed.json this app understands. */
    public static final class InvalidException extends RuntimeException {
        InvalidException(String message) {
            super(message);
        }
    }

    public final String edition;
    public final String modVersion;
    public final String setName;
    public final String setSha256;
    public final boolean withXx, withMh4g;
    public final String codeSha256;
    /** The mod's code digest when it was applied ({@link ModCode}). */
    public final String modCodeSha256;
    public final String libraryId;           // "" when no library was built
    public final String libraryCodeSha256;   // the mod code digest the library was built from; "" when none
    public final LibraryFile libraryFile;    // null when no library was built
    /**
     * The objects' key the library was built with ({@code BuildInfo#objectsKey}'s kind), "" when not known (a library
     * of an app that did not record it). A hint for an update's cost ({@link UpdateCost}): never part of what is good.
     */
    public final String libraryKey;
    /**
     * Seconds this phone's last build that compiled most of the units took (0 when none did): what "from zero" costs
     * here, said before an update that builds everything again. Kept across builds that compiled little.
     */
    public final long fullBuildSeconds;
    /**
     * BEGIN heavenfall (A16): the variant of the set the mod was made from ({@link Variants}: "" the default, "HUD80",
     * "TwoScreens"); a record without it is the default. {@link #setName} stays the default set's name.
     */
    public final String variant;
    // END heavenfall
    /**
     * BEGIN heavenfall (E3): the region of the game the mod was made for ({@link Regions}: "usa" or "eur"); a record without
     * it is "usa" (every one written before the European game was supported). The set's name is of this region's.
     */
    public final String region;
    // END heavenfall

    public Installed(String edition, String modVersion, String setName, String setSha256, boolean withXx,
                     String codeSha256, String modCodeSha256, String libraryId, String libraryCodeSha256,
                     LibraryFile libraryFile) {
        this(edition, modVersion, setName, setSha256, withXx, codeSha256, modCodeSha256, libraryId, libraryCodeSha256,
                libraryFile, "", 0);
    }

    public Installed(String edition, String modVersion, String setName, String setSha256, boolean withXx,
                     String codeSha256, String modCodeSha256, String libraryId, String libraryCodeSha256,
                     LibraryFile libraryFile, String libraryKey, long fullBuildSeconds) {
        this(edition, modVersion, setName, setSha256, withXx, codeSha256, modCodeSha256, libraryId, libraryCodeSha256,
                libraryFile, libraryKey, fullBuildSeconds, "");
    }

    public Installed(String edition, String modVersion, String setName, String setSha256, boolean withXx,
                     String codeSha256, String modCodeSha256, String libraryId, String libraryCodeSha256,
                     LibraryFile libraryFile, String libraryKey, long fullBuildSeconds, String variant) {
        this(edition, modVersion, setName, setSha256, withXx, codeSha256, modCodeSha256, libraryId, libraryCodeSha256,
                libraryFile, libraryKey, fullBuildSeconds, variant, Regions.USA);
    }

    public Installed(String edition, String modVersion, String setName, String setSha256, boolean withXx,
                     String codeSha256, String modCodeSha256, String libraryId, String libraryCodeSha256,
                     LibraryFile libraryFile, String libraryKey, long fullBuildSeconds, String variant, String region) {
        this(edition, modVersion, setName, setSha256, withXx, false, codeSha256, modCodeSha256, libraryId,
                libraryCodeSha256, libraryFile, libraryKey, fullBuildSeconds, variant, region);
    }

    private Installed(String edition, String modVersion, String setName, String setSha256, boolean withXx, boolean withMh4g,
                     String codeSha256, String modCodeSha256, String libraryId, String libraryCodeSha256,
                     LibraryFile libraryFile, String libraryKey, long fullBuildSeconds, String variant, String region) {
        if (!Regions.isKnown(region)) throw new InvalidException("installed.json: region " + region);
        this.region = region;
        this.variant = variant == null ? "" : variant;
        this.libraryKey = libraryKey == null || libraryFile == null ? "" : libraryKey;
        this.fullBuildSeconds = Math.max(0, fullBuildSeconds);
        this.edition = require(edition, "edition");
        this.modVersion = require(modVersion, "mod_version");
        this.setName = require(setName, "set_name");
        this.setSha256 = sha(setSha256, "set_sha256", false);
        this.withXx = withXx;
        this.withMh4g = withMh4g;
        this.codeSha256 = sha(codeSha256, "code_sha256", false);
        this.modCodeSha256 = sha(modCodeSha256, "mod_code_sha256", false);
        this.libraryId = libraryId == null ? "" : libraryId;
        this.libraryCodeSha256 = sha(libraryCodeSha256, "library_code_sha256", true);
        this.libraryFile = libraryFile;
        boolean none = this.libraryId.isEmpty();
        if (none != this.libraryCodeSha256.isEmpty() || none != (libraryFile == null)) {
            throw new InvalidException("installed.json: the library's id, its code's digest and its file go together");
        }
    }

    private static String require(String value, String field) {
        if (value == null || value.trim().isEmpty()) throw new InvalidException("installed.json: no " + field);
        return value;
    }

    private static String sha(String value, String field, boolean mayBeEmpty) {
        if (value == null || (value.isEmpty() && mayBeEmpty)) {
            if (mayBeEmpty) return "";
            throw new InvalidException("installed.json: no " + field);
        }
        if (!Json.isSha256(value)) throw new InvalidException("installed.json: " + field + " is not a SHA-256");
        return Json.lower(value);
    }

    /** Whether a library was built and recorded. */
    public boolean hasLibrary() {
        return libraryFile != null;
    }

    /** The same record after the library was built by {@code libraryId} from the mod code {@code builtFrom}. */
    public Installed withLibrary(String libraryId, String builtFrom, LibraryFile file) {
        if (libraryId == null || libraryId.trim().isEmpty() || file == null) {
            throw new InvalidException("installed.json: a library needs its tools' id and its file");
        }
        return withLibrary(libraryId, builtFrom, file, "", 0);
    }

    /**
     * The same, with the objects' key the build used ("" when not known) and, when this build compiled most of the
     * units, the seconds it took ({@code fullBuildSeconds}; 0 keeps the last full build's).
     */
    public Installed withLibrary(String libraryId, String builtFrom, LibraryFile file, String objectsKey,
                                 long fullBuildSeconds) {
        if (libraryId == null || libraryId.trim().isEmpty() || file == null) {
            throw new InvalidException("installed.json: a library needs its tools' id and its file");
        }
        return new Installed(edition, modVersion, setName, setSha256, withXx, withMh4g, codeSha256, modCodeSha256, libraryId,
                builtFrom, file, objectsKey, fullBuildSeconds > 0 ? fullBuildSeconds : this.fullBuildSeconds, variant, region);
    }

    /**
     * The record after a new mod was applied. The library's record stays: it stays good when the mod's code did not
     * change, and {@link #libraryState} finds it stale when it did.
     */
    public Installed applied(String modVersion, String setName, String setSha256, boolean withXx, String codeSha256,
                             String modCodeSha256) {
        return applied(modVersion, setName, setSha256, withXx, codeSha256, modCodeSha256, "");
    }

    /** The same for the set of {@code variant} ({@link Variants}), applied over the default set {@code setName}. */
    public Installed applied(String modVersion, String setName, String setSha256, boolean withXx, String codeSha256,
                             String modCodeSha256, String variant) {
        return new Installed(edition, modVersion, setName, setSha256, withXx, withMh4g, codeSha256, modCodeSha256, libraryId,
                libraryCodeSha256, libraryFile, libraryKey, fullBuildSeconds, variant, region);
    }

    /**
     * (E3) The same for the set of {@code region}'s game. A mod made for another region's game is another mod and its
     * library cannot be this one's: the library's record is dropped then (the file on the phone is not known any more, so
     * the library counts as not made for this mod and is built again).
     */
    public Installed applied(String modVersion, String setName, String setSha256, boolean withXx, String codeSha256,
                             String modCodeSha256, String variant, String region) {
        return applied(modVersion, setName, setSha256, withXx, withMh4g, codeSha256, modCodeSha256, variant, region);
    }

    public Installed applied(String modVersion, String setName, String setSha256, boolean withXx, boolean withMh4g,
                             String codeSha256, String modCodeSha256, String variant, String region) {
        if (region.equals(this.region)) {
            return new Installed(edition, modVersion, setName, setSha256, withXx, withMh4g, codeSha256, modCodeSha256,
                    libraryId, libraryCodeSha256, libraryFile, libraryKey, fullBuildSeconds, variant, region);
        }
        return new Installed(edition, modVersion, setName, setSha256, withXx, withMh4g, codeSha256, modCodeSha256, "", "", null, "",
                fullBuildSeconds, variant, region);
    }

    /** The record for an edition's first install. */
    public static Installed fresh(String edition, String modVersion, String setName, String setSha256, boolean withXx,
                                  String codeSha256, String modCodeSha256) {
        return fresh(edition, modVersion, setName, setSha256, withXx, codeSha256, modCodeSha256, "");
    }

    /** The record for an edition's first install of the set of {@code variant}. */
    public static Installed fresh(String edition, String modVersion, String setName, String setSha256, boolean withXx,
                                  String codeSha256, String modCodeSha256, String variant) {
        return new Installed(edition, modVersion, setName, setSha256, withXx, codeSha256, modCodeSha256, "", "", null, "", 0,
                variant);
    }

    /** (E3) The record for an edition's first install of {@code region}'s game. */
    public static Installed fresh(String edition, String modVersion, String setName, String setSha256, boolean withXx,
                                  String codeSha256, String modCodeSha256, String variant, String region) {
        return fresh(edition, modVersion, setName, setSha256, withXx, false, codeSha256, modCodeSha256, variant, region);
    }

    public static Installed fresh(String edition, String modVersion, String setName, String setSha256, boolean withXx,
                                  boolean withMh4g, String codeSha256, String modCodeSha256, String variant, String region) {
        return new Installed(edition, modVersion, setName, setSha256, withXx, withMh4g, codeSha256, modCodeSha256, "", "",
                null, "", 0, variant, region);
    }

    /**
     * The state of the code library for the home screen: {@code libraryPresent} (the file is in the app's private
     * storage), the id found beside it ({@code onDiskId}, null when none), the id the app's tools make
     * ({@code wantedId}) and whether the file is the one this record names ({@code fileMatches}, {@link LibraryFile}).
     * The library is good when it is that file, built by these tools from the code of the installed mod.
     */
    public HomeModel.Library libraryState(boolean libraryPresent, String onDiskId, String wantedId, boolean fileMatches) {
        if (!libraryPresent) return HomeModel.Library.NONE;
        if (!hasLibrary() || !fileMatches) return HomeModel.Library.UNKNOWN;
        if (onDiskId == null || !onDiskId.equals(wantedId) || !libraryId.equals(wantedId)) return HomeModel.Library.OTHER_TOOLS;
        if (!libraryCodeSha256.equals(modCodeSha256)) return HomeModel.Library.OTHER_MOD;
        return HomeModel.Library.GOOD;
    }

    /** The state with no record at all: a library on the phone that no record names is not one this app built. */
    public static HomeModel.Library libraryStateWithoutRecord(boolean libraryPresent) {
        return libraryPresent ? HomeModel.Library.UNKNOWN : HomeModel.Library.NONE;
    }

    public String toJson() {
        JSONObject o = new JSONObject();
        Json.put(o, "format", FORMAT);
        Json.put(o, "edition", edition);
        Json.put(o, "mod_version", modVersion);
        Json.put(o, "set_name", setName);
        Json.put(o, "set_sha256", setSha256);
        Json.put(o, "xx", withXx);
        Json.put(o, "mh4g", withMh4g);
        Json.put(o, "code_sha256", codeSha256);
        Json.put(o, "mod_code_sha256", modCodeSha256);
        Json.put(o, "library_id", libraryId);
        Json.put(o, "library_code_sha256", libraryCodeSha256);
        if (libraryFile != null) {
            Json.put(o, "library_sha256", libraryFile.sha256);
            Json.put(o, "library_size", libraryFile.size);
            Json.put(o, "library_modified_ms", libraryFile.modifiedMs);
            if (!libraryKey.isEmpty()) Json.put(o, "library_key", libraryKey);
        }
        if (fullBuildSeconds > 0) Json.put(o, "full_build_s", fullBuildSeconds);
        if (!variant.isEmpty()) Json.put(o, "variant", variant);   // heavenfall (A16): absent = the default's set
        Json.put(o, "region", region);   // heavenfall (E3): always written; a record without it is "usa"
        return o.toString();
    }

    /** The record in {@code json}; {@link InvalidException} when it is not one. */
    public static Installed parse(String json) {
        JSONObject o = Json.object(json);
        if (o == null) throw new InvalidException("installed.json is not a JSON object");
        Long format = Json.integer(o, "format");
        if (format == null || format != FORMAT) throw new InvalidException("installed.json: format " + format);
        Boolean xx = Json.bool(o, "xx");
        if (xx == null) throw new InvalidException("installed.json: no xx");
        Boolean mh4g = o.has("mh4g") ? Json.bool(o, "mh4g") : Boolean.FALSE;
        if (mh4g == null) throw new InvalidException("installed.json: invalid mh4g");
        String libSha = Json.string(o, "library_sha256");
        Long libSize = Json.integer(o, "library_size");
        Long libTime = Json.integer(o, "library_modified_ms");
        LibraryFile file = null;
        if (libSha != null || libSize != null || libTime != null) {
            if (libSha == null || libSize == null || libTime == null) {
                throw new InvalidException("installed.json: the library file's hash, size and time go together");
            }
            try {
                file = new LibraryFile(libSha, libSize, libTime);
            } catch (IllegalArgumentException e) {
                throw new InvalidException("installed.json: " + e.getMessage());
            }
        }
        return new Installed(Json.string(o, "edition"), Json.string(o, "mod_version"), Json.string(o, "set_name"),
                Json.string(o, "set_sha256"), xx, mh4g, Json.string(o, "code_sha256"), Json.string(o, "mod_code_sha256"),
                Json.string(o, "library_id"), Json.string(o, "library_code_sha256"), file, hint(Json.string(o, "library_key")),
                seconds(Json.integer(o, "full_build_s")), variantOf(Json.string(o, "variant")), regionOf(o));
    }

    /**
     * heavenfall (E3): a record's region. Absent is "usa" (written before the European game); present, it is one the app
     * plays or the record is refused: a mod of a region this app does not know must never be taken for the American one.
     */
    private static String regionOf(JSONObject o) {
        if (!o.has("region")) return Regions.USA;
        String region = Json.string(o, "region");
        if (!Regions.isKnown(region)) throw new InvalidException("installed.json: region " + region);
        return region;
    }

    /** heavenfall (A16): a record's variant, read leniently (a name that is not letters and digits is the default). */
    private static String variantOf(String name) {
        return name != null && name.matches("[A-Za-z0-9]{1,24}") ? name : "";
    }

    /**
     * The two hints of an update's cost are read leniently: a record whose key or time is not right is still the record
     * (a broken hint must never make the installed mod count as "not installed"); the cost then says "a part".
     */
    private static String hint(String key) {
        return key != null && key.matches("[0-9a-f]{8,64}") ? key : "";
    }

    private static long seconds(Long value) {
        return value != null && value > 0 && value < 30L * 24 * 3600 ? value : 0;
    }

    /** The record in {@code json}, or null when there is none or it cannot be read (the mod counts as not installed). */
    public static Installed tryParse(String json) {
        if (json == null) return null;
        try {
            return parse(json);
        } catch (InvalidException e) {
            return null;
        }
    }
}
