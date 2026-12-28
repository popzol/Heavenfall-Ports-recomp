package io.github.popzol.heavenfall;

import io.github.popzol.heavenfall.HomeModel.Source;

/**
 * What the home screen's checklist says about a file the player gave, from what the native layer made of it: the base
 * game, MH4U's update and MH XX each map onto {@link Source}. A null identity is no file at all (MISSING); a file that
 * is something else is WRONG_VERSION ("this is not ..."); a decrypted-only dump that is not decrypted is ENCRYPTED.
 */
public final class SourceCheck {
    private SourceCheck() {
    }

    /**
     * The base game: MH4U's of {@code wantedRegion} ("usa"), decrypted. The European game is WRONG_REGION; the Japanese
     * one, Monster Hunter 4G, MH4G (optional content only); MH XX, an update or any other file is WRONG_VERSION.
     */
    public static Source game(Identity id, String wantedRegion) {
        if (id == null) return Source.MISSING;
        if (id.kind != Identity.Kind.GAME) return Source.WRONG_VERSION;
        if ("jpn".equals(id.region)) return Source.MH4G;
        if (id.encrypted) return Source.ENCRYPTED;
        return id.region.equals(wantedRegion) ? Source.GOOD : Source.WRONG_REGION;
    }

    /**
     * MH4U's update: of {@code wantedRegion}, decrypted, and (when {@code wantedExefsSha256} is not empty: the one the
     * set was made for) the same revision. The other region's update is WRONG_REGION; another revision, the game or
     * any other file is WRONG_VERSION.
     */
    public static Source update(Identity id, String wantedRegion, String wantedExefsSha256) {
        if (id == null) return Source.MISSING;
        if (id.kind != Identity.Kind.UPDATE) return Source.WRONG_VERSION;
        if (id.encrypted) return Source.ENCRYPTED;
        if (!id.region.equals(wantedRegion)) return Source.WRONG_REGION;
        if (!wantedExefsSha256.isEmpty() && !wantedExefsSha256.equalsIgnoreCase(id.revision)) return Source.WRONG_VERSION;
        return Source.GOOD;
    }

    /**
     * MH XX, decrypted, and (when {@code wantedRomfsSha256} is not empty: the one the set was made with) the same
     * revision. Any other file is WRONG_VERSION ("this copy cannot be used").
     */
    public static Source xx(Identity id, String wantedRomfsSha256) {
        if (id == null) return Source.MISSING;
        if (id.kind != Identity.Kind.XX) return Source.WRONG_VERSION;
        if (id.encrypted) return Source.ENCRYPTED;
        if (!wantedRomfsSha256.isEmpty() && !wantedRomfsSha256.equalsIgnoreCase(id.revision)) return Source.WRONG_VERSION;
        return Source.GOOD;
    }

    // NCCH superblock hashes of Monster Hunter 4G 1.2 (Rev 1).
    static final String MH4G_ROMFS = "ba2796fea327657c188e0179bdf6d87deac2d207a28c8506fae66cbce44414fd";
    static final String MH4G_EXEFS = "e2dde589c73542aabc0a7ced08067a6000d966ccd7e3732e1fb03d8da24990dd";

    public static Source mh4g(Identity id) {
        if (id == null) return Source.MISSING;
        if (id.kind != Identity.Kind.GAME) return Source.WRONG_VERSION;
        if ("usa".equals(id.region) || "eur".equals(id.region)) return Source.MH4U;
        if (!"000400000011D700".equals(id.titleId)) return Source.WRONG_VERSION;
        if (id.encrypted) return Source.ENCRYPTED;
        if (!MH4G_ROMFS.equals(id.revision) || !MH4G_EXEFS.equals(id.exefs)) return Source.WRONG_VERSION;
        return id.whole ? Source.GOOD : Source.INCOMPLETE;
    }
}
