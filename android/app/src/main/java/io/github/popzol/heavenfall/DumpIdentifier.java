package io.github.popzol.heavenfall;

import java.io.File;

/**
 * What a file of the game folder is, as far as the game and its sources go: MH4U, its update, MH XX and MH4G. One
 * small seam: the implementation over the checks of the app's own game folder (upstream's {@code Dump}) lives in the
 * Android classes, and the native reader of the dumps replaces it behind this interface.
 */
public interface DumpIdentifier {
    /** The answer for {@code file}; {@link Identity#NOT_A_DUMP} for anything that is none of these. */
    Identity identify(File file);

    final class Identity {
        public enum Kind { NOT_A_DUMP, GAME, UPDATE, XX }

        /**
         * USA is the American game; EUR the European one; JPN the Japanese one, Monster Hunter 4G (and MH XX's region);
         * OTHER any other.
         */
        public enum Region { USA, EUR, JPN, OTHER }

        public static final Identity NOT_A_DUMP = new Identity(Kind.NOT_A_DUMP, Region.OTHER, false, -1);

        public final Kind kind;
        public final Region region;
        /** The file is not a decrypted copy. */
        public final boolean encrypted;
        /**
         * The update's title version from its TMD (1.3.0 is {@link DumpScan#UPDATE_TITLE_VERSION}); -1 when not known.
         * Only a hint: a decryptor that rebuilds the CIA often writes another number (B191).
         */
        public final int titleVersion;
        /**
         * A decrypted update's ExeFS superblock hash (its NCCH header's, hex): which code it holds, whatever its TMD
         * says (1.3.0's is {@link DumpScan#UPDATE_EXEFS_SHA256}); empty when not known (an encrypted copy, a game).
         */
        public final String exefsSha256;
        /** False for a copy cut short (the file ends before the game its header names ends); see the native Identity. */
        public final boolean whole;
        /** What the reader said of the file, for the game folder's log (FolderLog); "" when nothing more. */
        public final String detail;
        public final HomeModel.Source mh4g;

        public Identity(Kind kind, Region region, boolean encrypted, int titleVersion) {
            this(kind, region, encrypted, titleVersion, "");
        }

        public Identity(Kind kind, Region region, boolean encrypted, int titleVersion, String exefsSha256) {
            this(kind, region, encrypted, titleVersion, exefsSha256, true);
        }

        public Identity(Kind kind, Region region, boolean encrypted, int titleVersion, String exefsSha256, boolean whole) {
            this(kind, region, encrypted, titleVersion, exefsSha256, whole, "");
        }

        public Identity(Kind kind, Region region, boolean encrypted, int titleVersion, String exefsSha256, boolean whole,
                        String detail) {
            this(kind, region, encrypted, titleVersion, exefsSha256, whole, detail, HomeModel.Source.MISSING);
        }

        Identity(Kind kind, Region region, boolean encrypted, int titleVersion, String exefsSha256, boolean whole,
                 String detail, HomeModel.Source mh4g) {
            this.mh4g = mh4g;
            this.kind = kind;
            this.region = region;
            this.encrypted = encrypted;
            this.titleVersion = titleVersion;
            this.exefsSha256 = exefsSha256 == null ? "" : exefsSha256;
            this.whole = whole;
            this.detail = detail == null ? "" : detail;
        }

        /** The same identity with what the reader said of the file. */
        public Identity withDetail(String said) {
            return new Identity(kind, region, encrypted, titleVersion, exefsSha256, whole, said, mh4g);
        }
    }
}
