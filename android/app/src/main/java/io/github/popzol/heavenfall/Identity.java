package io.github.popzol.heavenfall;

/**
 * What a file the player gave is, as the native layer reads it: MH4U's base game, its update, MH XX, a container of
 * another title or not a game at all; its region; whether it is encrypted; and its revision (the game's and MH XX's
 * RomFS hash, the update's ExeFS hash: the update's exact identity, which a set records).
 */
public final class Identity {
    public enum Kind { NONE, OTHER, GAME, UPDATE, XX }

    /** The reader's own code (0: it read the file; else the error that stopped it, see {@link ApplyError}). */
    public final int rc;
    public final Kind kind;
    /** "usa", "eur", "jpn" or "unknown". */
    public final String region;
    public final boolean encrypted;
    /** 16 upper-case hex digits. */
    public final String titleId;
    /** 64 lower-case hex digits, or "" when the file is encrypted or has none. */
    public final String revision;
    /** MH4G also needs the ExeFS hash to identify Rev 1. */
    public final String exefs;
    /**
     * False for a copy cut short: the file ends before the end of the game its header names (a download or a copy
     * stopped half way). True when it holds all of it, or when that cannot be told (an encrypted copy) (B563).
     */
    public final boolean whole;

    Identity(int rc, Kind kind, String region, boolean encrypted, String titleId, String revision) {
        this(rc, kind, region, encrypted, titleId, revision, true);
    }

    Identity(int rc, Kind kind, String region, boolean encrypted, String titleId, String revision, boolean whole) {
        this(rc, kind, region, encrypted, titleId, revision, whole, "");
    }

    private Identity(int rc, Kind kind, String region, boolean encrypted, String titleId, String revision,
                     boolean whole, String exefs) {
        this.exefs = exefs;
        this.rc = rc;
        this.kind = kind;
        this.region = region;
        this.encrypted = encrypted;
        this.titleId = titleId;
        this.revision = revision;
        this.whole = whole;
    }

    /** A made-up identity (the screens' tests, the source rules' tests). */
    public static Identity of(Kind kind, String region, boolean encrypted, String revision) {
        return new Identity(0, kind, region, encrypted, "0000000000000000", revision == null ? "" : revision);
    }

    /** The same, cut short or whole. */
    public static Identity of(Kind kind, String region, boolean encrypted, String revision, boolean whole) {
        return new Identity(0, kind, region, encrypted, "0000000000000000", revision == null ? "" : revision, whole);
    }

    /** The native layer's answer; {@link IllegalArgumentException} when it is not one. */
    public static Identity parse(String text) {
        KeyValues kv = KeyValues.parse(text);
        Kind kind;
        switch (kv.string("kind")) {
            case "none": kind = Kind.NONE; break;
            case "other": kind = Kind.OTHER; break;
            case "game": kind = Kind.GAME; break;
            case "update": kind = Kind.UPDATE; break;
            case "xx": kind = Kind.XX; break;
            default: throw new IllegalArgumentException("unknown kind " + kv.string("kind"));
        }
        return new Identity(kv.integer("rc"), kind, kv.string("region"), kv.flag("encrypted"),
                TitleIds.normalize(kv.string("title")),
                kv.hash("revision"), kv.flag("whole", true), kv.optionalHash("exefs"));
    }

    @Override
    public String toString() {
        return kind + " " + region + (encrypted ? " encrypted" : "") + (whole ? "" : " cut")
                + (revision.isEmpty() ? "" : " " + revision.substring(0, 8));
    }
}
