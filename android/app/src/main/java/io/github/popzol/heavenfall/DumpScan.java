package io.github.popzol.heavenfall;

import java.io.File;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;

/**
 * Reads a game folder into four {@link HomeModel.Source} values (the game, its update, MH XX, MH4G): every
 * file with a dump's extension in the folder is identified, and for each source the best candidate decides
 * (a usable one over one cut short over an encrypted one over one of another version or region; equals by name).
 * Nothing is read below the folder's top level, as the app's own game folder check does, which takes the same files
 * (B563: other copies in the folder never hide the right one).
 *
 * <p>The game may be the American one with its 1.3.0 update or the European one with its 1.1.0 update (E3). The
 * region is the game's; an update of the other region is {@link HomeModel.Source#WRONG_REGION} (a mixed pair is never
 * used), and a folder with both regions' files keeps the region the player had ({@code preferRegion}) when the files
 * of both are as good.
 */
public final class DumpScan {
    /** The title version of MH4U's 1.3.0 update (major 1, minor 3, micro 0 as the 3DS packs it: 1 &lt;&lt; 10 | 3 &lt;&lt; 4). */
    public static final int UPDATE_TITLE_VERSION = (1 << 10) | (3 << 4);
    /**
     * The ExeFS superblock hash in the NCCH header of MH4U's USA 1.3.0 update (the same in a CIA, a CCI or a bare
     * NCCH, encrypted or not: the hash is of the plain ExeFS; app_native/verify_files.cpp's KNOWN has it too).
     */
    public static final String UPDATE_EXEFS_SHA256 = "12441523058b231b6dcd7d79945966f8f11df068319bf8b836ce31163d32cb06";
    /** (E3) The title version of the European update, 1.1.0 (1 &lt;&lt; 10 | 1 &lt;&lt; 4), and its ExeFS hash (the same kind of hash). */
    public static final int EUR_UPDATE_TITLE_VERSION = (1 << 10) | (1 << 4);
    public static final String EUR_UPDATE_EXEFS_SHA256 = "d979af9d39ccdb69ca064e6cd833620a8d1dcd1883e00dc6bbd27248ecbe2712";

    private static final String[] EXTENSIONS = {".3ds", ".cci", ".cxi", ".cia"};

    private DumpScan() {
    }

    /** What the folder holds: the four sources and the file each came from (null when MISSING). */
    public static final class Found {
        public static final Found NONE = new Found(HomeModel.Source.MISSING, null, HomeModel.Source.MISSING, null,
                HomeModel.Source.MISSING, null);

        public final HomeModel.Source game;
        public final File gameFile;
        public final HomeModel.Source update;
        public final File updateFile;
        public final HomeModel.Source xx;
        public final File xxFile;
        public final HomeModel.Source mh4g;
        public final File mh4gFile;
        /**
         * (E3) The region the files are of ({@link Regions}): the game's, else the update's; null when none is
         * known (nothing found, or a file of no region the app plays). Use {@link #regionOrUsa}.
         */
        public final String region;
        /** (B563) Every file of the folder's top level as the scan saw it, by name, for the game folder's log. */
        public final List<Seen> seen;
        /** (B563) The folder's subfolders that hold files with a dump's extension (never read): "name/ (n)". */
        public final List<String> subfolders;

        public Found(HomeModel.Source game, File gameFile, HomeModel.Source update, File updateFile,
                     HomeModel.Source xx, File xxFile) {
            this(game, gameFile, update, updateFile, xx, xxFile, Regions.USA);
        }

        public Found(HomeModel.Source game, File gameFile, HomeModel.Source update, File updateFile,
                     HomeModel.Source xx, File xxFile, String region) {
            this(game, gameFile, update, updateFile, xx, xxFile, HomeModel.Source.MISSING, null, region, new ArrayList<>(), new ArrayList<>());
        }

        Found(HomeModel.Source game, File gameFile, HomeModel.Source update, File updateFile,
              HomeModel.Source xx, File xxFile, HomeModel.Source mh4g, File mh4gFile,
              String region, List<Seen> seen, List<String> subfolders) {
            this.seen = java.util.Collections.unmodifiableList(seen);
            this.subfolders = java.util.Collections.unmodifiableList(subfolders);
            this.region = region;
            this.game = game;
            this.gameFile = gameFile;
            this.update = update;
            this.updateFile = updateFile;
            this.mh4g = mh4g;
            this.mh4gFile = mh4gFile;
            this.xx = xx;
            this.xxFile = xxFile;
        }

        /** The region of the files; the American one when none is known (what the app played before the European game). */
        public String regionOrUsa() {
            return Regions.orUsa(region);
        }
    }

    /** (B563) A file of the folder as the scan saw it: its name, its size and, for a dump's extension, its identity. */
    public static final class Seen {
        public final String name;
        public final long size;
        /** Null for a file without a dump's extension (never read). */
        public final DumpIdentifier.Identity id;

        public Seen(String name, long size, DumpIdentifier.Identity id) {
            this.name = name;
            this.size = size;
            this.id = id;
        }
    }

    /**
     * The source a file counts as; MISSING for a file that is none of the three kinds {@code kind}. A copy cut short
     * that would be usable whole is INCOMPLETE (B563): it is never taken over a whole one, nor called usable.
     */
    static HomeModel.Source sourceOf(DumpIdentifier.Identity id, DumpIdentifier.Identity.Kind kind) {
        HomeModel.Source s = sourceOfWhole(id, kind);
        return s == HomeModel.Source.GOOD && !id.whole ? HomeModel.Source.INCOMPLETE : s;
    }

    /** The source the file would be if it were whole. */
    private static HomeModel.Source sourceOfWhole(DumpIdentifier.Identity id, DumpIdentifier.Identity.Kind kind) {
        if (id == null || id.kind != kind) return HomeModel.Source.MISSING;
        switch (kind) {
            case GAME:
                if (id.region == DumpIdentifier.Identity.Region.JPN) return HomeModel.Source.MH4G;   // optional content only
                if (id.region != DumpIdentifier.Identity.Region.USA && id.region != DumpIdentifier.Identity.Region.EUR) {
                    return HomeModel.Source.WRONG_VERSION;
                }
                return id.encrypted ? HomeModel.Source.ENCRYPTED : HomeModel.Source.GOOD;
            case UPDATE:
                boolean usa = id.region == DumpIdentifier.Identity.Region.USA;
                if (!usa && id.region != DumpIdentifier.Identity.Region.EUR) return HomeModel.Source.WRONG_REGION;
                if (id.encrypted) return HomeModel.Source.ENCRYPTED;
                // the code decides alone when it is known: a decryptor that rebuilds the CIA often writes 0 or 1.0.0
                // in the TMD (B191), and a CIA whose TMD says 1.3.0 over other code (another version's, or a code
                // changed by hand) is not the update the build takes: it never ties with the right one beside it (B563)
                if (!id.exefsSha256.isEmpty()) {
                    return (usa ? UPDATE_EXEFS_SHA256 : EUR_UPDATE_EXEFS_SHA256).equalsIgnoreCase(id.exefsSha256)
                            ? HomeModel.Source.GOOD : HomeModel.Source.WRONG_VERSION;
                }
                // (no code known: only a made-up identity; the TMD's number is all there is)
                int wanted = usa ? UPDATE_TITLE_VERSION : EUR_UPDATE_TITLE_VERSION;
                if (id.titleVersion >= 0 && id.titleVersion != wanted) return HomeModel.Source.WRONG_VERSION;
                return HomeModel.Source.GOOD;
            case XX:
                return id.encrypted ? HomeModel.Source.ENCRYPTED : HomeModel.Source.GOOD;
            default:
                return HomeModel.Source.MISSING;
        }
    }

    /** How near a problem is to a usable file: the best candidate is the one with the lowest rank. */
    private static int rank(HomeModel.Source s) {
        switch (s) {
            case GOOD: return 0;
            case INCOMPLETE: return 1;
            case ENCRYPTED: return 2;
            case WRONG_VERSION: return 3;
            case WRONG_REGION: return 4;
            case MH4G: return 5;
            default: return 6;
        }
    }

    /** The four sources of {@code folder} (a null or missing folder holds nothing). */
    public static Found scan(File folder, DumpIdentifier identifier) {
        return scan(folder, identifier, null);
    }

    /**
     * The same; when the folder holds the files of both regions and they are as good, {@code preferRegion} (the region
     * the installed mod was made for; null: none) decides which pair is the one used. A region with both its files usable
     * goes before one that lacks either (the PC program's folder screen does the same).
     */
    public static Found scan(File folder, DumpIdentifier identifier, String preferRegion) {
        File[] files = folder == null ? null : folder.listFiles(File::isFile);
        if (files == null) return Found.NONE;
        Arrays.sort(files, (a, b) -> a.getName().compareTo(b.getName()));
        List<File> dumps = new ArrayList<>();
        List<DumpIdentifier.Identity> ids = new ArrayList<>();
        List<Seen> seen = new ArrayList<>();
        for (File f : files) {
            if (!hasDumpExtension(f.getName())) {
                seen.add(new Seen(f.getName(), f.length(), null));
                continue;
            }
            DumpIdentifier.Identity id = identifier.identify(f);
            dumps.add(f);
            ids.add(id);
            seen.add(new Seen(f.getName(), f.length(), id));
        }
        // (the subfolders are never read; the ones with dumps in them are named in the log: a zip unpacked one level down)
        List<String> subfolders = new ArrayList<>();
        File[] dirs = folder.listFiles(File::isDirectory);
        if (dirs != null) {
            Arrays.sort(dirs, (a, b) -> a.getName().compareTo(b.getName()));
            for (File d : dirs) {
                File[] inside = d.listFiles(f -> f.isFile() && hasDumpExtension(f.getName()));
                if (inside != null && inside.length > 0) subfolders.add(d.getName() + "/ (" + inside.length + ")");
            }
        }
        boolean usaPair = pairOf(Regions.USA, ids), eurPair = pairOf(Regions.EUR, ids);
        if (usaPair != eurPair) preferRegion = usaPair ? Regions.USA : Regions.EUR;
        // the game first: its region is the one the update must be of
        int game = -1;
        HomeModel.Source gameSource = HomeModel.Source.MISSING;
        for (int i = 0; i < dumps.size(); i++) {
            HomeModel.Source s = sourceOf(ids.get(i), DumpIdentifier.Identity.Kind.GAME);
            if (s == HomeModel.Source.MISSING) continue;
            if (rank(s) < rank(gameSource) || (rank(s) == rank(gameSource) && prefers(preferRegion, ids.get(i), ids.get(game)))) {
                gameSource = s;
                game = i;
            }
        }
        String gameRegion = game >= 0 && playsRegion(ids.get(game)) ? regionOf(ids.get(game)) : null;
        String wantedRegion = gameRegion != null ? gameRegion : preferRegion;
        int update = -1;
        HomeModel.Source updateSource = HomeModel.Source.MISSING;
        for (int i = 0; i < dumps.size(); i++) {
            DumpIdentifier.Identity id = ids.get(i);
            HomeModel.Source s = sourceOf(id, DumpIdentifier.Identity.Kind.UPDATE);
            if (s == HomeModel.Source.MISSING) continue;
            // a mixed pair is never used: an update of the other region than the game's is the wrong one
            if (gameRegion != null && playsRegion(id) && !regionOf(id).equals(gameRegion)) s = HomeModel.Source.WRONG_REGION;
            if (rank(s) < rank(updateSource) || (rank(s) == rank(updateSource) && update >= 0
                    && wantedRegion != null && prefers(wantedRegion, id, ids.get(update)))) {
                updateSource = s;
                update = i;
            }
        }
        HomeModel.Source xxSource = HomeModel.Source.MISSING;
        HomeModel.Source mh4gSource = HomeModel.Source.MISSING;
        int xx = -1, mh4g = -1;
        for (int i = 0; i < dumps.size(); i++) {
            DumpIdentifier.Identity id = ids.get(i);
            if (id != null && rank(id.mh4g) < rank(mh4gSource)) {
                mh4gSource = id.mh4g;
                mh4g = i;
            }
            HomeModel.Source s = sourceOf(id, DumpIdentifier.Identity.Kind.XX);
            if (s != HomeModel.Source.MISSING && rank(s) < rank(xxSource)) {
                xxSource = s;
                xx = i;
            }
        }
        String region = gameRegion;
        if (region == null && update >= 0 && playsRegion(ids.get(update))) region = regionOf(ids.get(update));
        return new Found(gameSource, game < 0 ? null : dumps.get(game), updateSource, update < 0 ? null : dumps.get(update),
                xxSource, xx < 0 ? null : dumps.get(xx), mh4gSource, mh4g < 0 ? null : dumps.get(mh4g),
                region, seen, subfolders);
    }

    /** Both files of a region are there and usable. */
    private static boolean pairOf(String region, List<DumpIdentifier.Identity> ids) {
        boolean game = false, update = false;
        for (DumpIdentifier.Identity id : ids) {
            if (!playsRegion(id) || !regionOf(id).equals(region)) continue;
            game |= sourceOf(id, DumpIdentifier.Identity.Kind.GAME) == HomeModel.Source.GOOD;
            update |= sourceOf(id, DumpIdentifier.Identity.Kind.UPDATE) == HomeModel.Source.GOOD;
        }
        return game && update;
    }

    /** The file is of a region the app plays (the American or the European one). */
    private static boolean playsRegion(DumpIdentifier.Identity id) {
        return id.region == DumpIdentifier.Identity.Region.USA || id.region == DumpIdentifier.Identity.Region.EUR;
    }

    private static String regionOf(DumpIdentifier.Identity id) {
        return id.region == DumpIdentifier.Identity.Region.EUR ? Regions.EUR : Regions.USA;
    }

    /** {@code candidate} is of the preferred region and {@code best} (null: none yet) is not. */
    private static boolean prefers(String preferred, DumpIdentifier.Identity candidate, DumpIdentifier.Identity best) {
        if (preferred == null || !playsRegion(candidate) || !regionOf(candidate).equals(preferred)) return false;
        return best == null || !playsRegion(best) || !regionOf(best).equals(preferred);
    }

    static boolean hasDumpExtension(String name) {
        String n = name.toLowerCase(Locale.ROOT);
        for (String e : EXTENSIONS) {
            if (n.endsWith(e)) return true;
        }
        return false;
    }
}
