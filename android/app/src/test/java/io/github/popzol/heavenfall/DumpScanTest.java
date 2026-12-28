package io.github.popzol.heavenfall;

import static io.github.popzol.heavenfall.DumpIdentifier.Identity;
import static io.github.popzol.heavenfall.HomeModel.Source;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;

import java.io.File;
import java.io.IOException;
import java.util.HashMap;
import java.util.Map;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

public class DumpScanTest {
    @Rule
    public TemporaryFolder tmp = new TemporaryFolder();

    private final Map<String, Identity> known = new HashMap<>();
    private final DumpIdentifier identifier = f -> known.getOrDefault(f.getName(), Identity.NOT_A_DUMP);

    private static Identity game(Identity.Region region, boolean encrypted) {
        return new Identity(Identity.Kind.GAME, region, encrypted, -1);
    }

    private static Identity update(Identity.Region region, boolean encrypted, int version) {
        return new Identity(Identity.Kind.UPDATE, region, encrypted, version);
    }

    private static Identity update(Identity.Region region, boolean encrypted, int version, String exefsSha256) {
        return new Identity(Identity.Kind.UPDATE, region, encrypted, version, exefsSha256);
    }

    private File folderWith(String... names) throws IOException {
        File dir = tmp.newFolder();
        for (String n : names) new File(dir, n).createNewFile();
        return dir;
    }

    private DumpScan.Found scan(String... names) throws IOException {
        return DumpScan.scan(folderWith(names), identifier);
    }

    /** The title version of 1.3.0 is the 3DS's packing of 1.3.0, the number the real update's TMD carries. */
    @Test
    public void updateVersionIsTheRealOne() {
        assertEquals(1072, DumpScan.UPDATE_TITLE_VERSION);
    }

    /** The game, its update and MH XX are found by what they are, whatever their names. */
    @Test
    public void findsTheThreeByWhatTheyAre() throws IOException {
        known.put("a.3ds", game(Identity.Region.USA, false));
        known.put("b.cia", update(Identity.Region.USA, false, DumpScan.UPDATE_TITLE_VERSION));
        known.put("c.cci", new Identity(Identity.Kind.XX, Identity.Region.OTHER, false, -1));
        DumpScan.Found f = scan("a.3ds", "b.cia", "c.cci", "notes.txt");
        assertEquals(Source.GOOD, f.game);
        assertEquals("a.3ds", f.gameFile.getName());
        assertEquals(Source.GOOD, f.update);
        assertEquals("b.cia", f.updateFile.getName());
        assertEquals(Source.GOOD, f.xx);
        assertEquals("c.cci", f.xxFile.getName());
    }

    /** An empty folder, a missing one and no folder at all hold nothing. */
    @Test
    public void nothingFound() throws IOException {
        assertEquals(Source.MISSING, scan().game);
        assertEquals(Source.MISSING, DumpScan.scan(new File(tmp.getRoot(), "gone"), identifier).update);
        assertEquals(Source.MISSING, DumpScan.scan(null, identifier).xx);
        assertNull(scan().gameFile);
    }

    /** A file whose extension is not a dump's is never read, whatever the identifier would say. */
    @Test
    public void onlyDumpExtensionsAreRead() throws IOException {
        known.put("game.txt", game(Identity.Region.USA, false));
        assertEquals(Source.MISSING, scan("game.txt").game);
        known.put("GAME.3DS", game(Identity.Region.USA, false));
        assertEquals("extensions are not case sensitive", Source.GOOD, scan("GAME.3DS").game);
    }

    /** The encrypted copy, a game of no region the app plays and Monster Hunter 4G each read as their own problem. */
    @Test
    public void gameProblems() throws IOException {
        known.put("a.3ds", game(Identity.Region.USA, true));
        assertEquals(Source.ENCRYPTED, scan("a.3ds").game);
        known.put("a.3ds", game(Identity.Region.EUR, false));
        assertEquals("the European game is played now (E3)", Source.GOOD, scan("a.3ds").game);
        known.put("a.3ds", game(Identity.Region.EUR, true));
        assertEquals(Source.ENCRYPTED, scan("a.3ds").game);
        known.put("a.3ds", game(Identity.Region.OTHER, false));
        assertEquals(Source.WRONG_VERSION, scan("a.3ds").game);
        known.put("a.3ds", game(Identity.Region.JPN, false));
        assertEquals("Monster Hunter 4G cannot replace MH4U", Source.MH4G, scan("a.3ds").game);
        known.put("b.3ds", game(Identity.Region.EUR, false));
        assertEquals("a game that is usable beats one that is not", Source.GOOD, scan("a.3ds", "b.3ds").game);
    }

    /** The update: encrypted, another region, another version; an unknown version (a bare NCCH) is not refused. */
    @Test
    public void updateProblems() throws IOException {
        known.put("u.cia", update(Identity.Region.USA, true, DumpScan.UPDATE_TITLE_VERSION));
        assertEquals(Source.ENCRYPTED, scan("u.cia").update);
        known.put("u.cia", update(Identity.Region.OTHER, false, DumpScan.UPDATE_TITLE_VERSION));
        assertEquals(Source.WRONG_REGION, scan("u.cia").update);
        known.put("u.cia", update(Identity.Region.USA, false, (1 << 10) | (1 << 4)));
        assertEquals("1.1.0 is the European number, not the American one", Source.WRONG_VERSION, scan("u.cia").update);
        known.put("u.cia", update(Identity.Region.EUR, false, DumpScan.UPDATE_TITLE_VERSION));
        assertEquals("1.3.0 is the American number, not the European one", Source.WRONG_VERSION, scan("u.cia").update);
        known.put("u.cia", update(Identity.Region.EUR, false, DumpScan.EUR_UPDATE_TITLE_VERSION));
        assertEquals(Source.GOOD, scan("u.cia").update);
        known.put("u.cia", update(Identity.Region.EUR, true, DumpScan.EUR_UPDATE_TITLE_VERSION));
        assertEquals(Source.ENCRYPTED, scan("u.cia").update);
        known.put("u.cia", update(Identity.Region.USA, false, -1));
        assertEquals(Source.GOOD, scan("u.cia").update);
    }

    /**
     * B191: a decrypted 1.3.0 update whose CIA was rebuilt by its decryptor says another title version in its TMD (often
     * 0, "v0.0.0", or 1.0.0) while its code is 1.3.0's. Catches the TMD's number refusing the right update ("This is
     * not the 1.3.0 update") although its ExeFS is 1.3.0's; another ExeFS still goes by the TMD's number.
     */
    @Test
    public void theUpdatesCodeDecidesOverItsTmdVersion() throws IOException {
        assertEquals("12441523058b231b6dcd7d79945966f8f11df068319bf8b836ce31163d32cb06", DumpScan.UPDATE_EXEFS_SHA256);
        for (int tmd : new int[] {0, 1, 1 << 10, (1 << 10) | (1 << 4)}) {   // 1: 0.0.1, what a rebuilt single-content CIA says (B563)
            known.put("u.cia", update(Identity.Region.USA, false, tmd, DumpScan.UPDATE_EXEFS_SHA256.toUpperCase()));
            assertEquals("TMD version " + tmd, Source.GOOD, scan("u.cia").update);
        }
        known.put("u.cia", update(Identity.Region.USA, false, 0, "00" + DumpScan.UPDATE_EXEFS_SHA256.substring(2)));
        assertEquals(Source.WRONG_VERSION, scan("u.cia").update);
        // the European update the same way: its code decides, never the American update's
        assertEquals("d979af9d39ccdb69ca064e6cd833620a8d1dcd1883e00dc6bbd27248ecbe2712", DumpScan.EUR_UPDATE_EXEFS_SHA256);
        for (int tmd : new int[] {0, 1, 1 << 10, DumpScan.EUR_UPDATE_TITLE_VERSION}) {
            known.put("u.cia", update(Identity.Region.EUR, false, tmd, DumpScan.EUR_UPDATE_EXEFS_SHA256.toUpperCase()));
            assertEquals("European, TMD version " + tmd, Source.GOOD, scan("u.cia").update);
        }
        known.put("u.cia", update(Identity.Region.EUR, false, 0, DumpScan.UPDATE_EXEFS_SHA256));
        assertEquals("the American code is not the European update", Source.WRONG_VERSION, scan("u.cia").update);
        known.put("u.cia", update(Identity.Region.USA, false, 0, DumpScan.EUR_UPDATE_EXEFS_SHA256));
        assertEquals("the European code is not the American update", Source.WRONG_VERSION, scan("u.cia").update);
    }

    /** A usable copy beats an encrypted one beside it, and the encrypted one beats a wrong version, whatever the names. */
    @Test
    public void theBestCandidateDecides() throws IOException {
        known.put("a.3ds", game(Identity.Region.USA, true));
        known.put("b.3ds", game(Identity.Region.USA, false));
        known.put("c.3ds", game(Identity.Region.OTHER, false));
        DumpScan.Found f = scan("a.3ds", "b.3ds", "c.3ds");
        assertEquals(Source.GOOD, f.game);
        assertEquals("b.3ds", f.gameFile.getName());

        DumpScan.Found g = scan("a.3ds", "c.3ds");
        assertEquals(Source.ENCRYPTED, g.game);
        assertEquals("a.3ds", g.gameFile.getName());
    }

    // ---- (E3) the European game beside the American one

    private static final int USA_V = DumpScan.UPDATE_TITLE_VERSION, EUR_V = DumpScan.EUR_UPDATE_TITLE_VERSION;

    /** The American pair is read exactly as before and says its region; nothing found says none, read as American. */
    @Test
    public void theAmericanPairKeepsItsRegion() throws IOException {
        known.put("g.3ds", game(Identity.Region.USA, false));
        known.put("u.cia", update(Identity.Region.USA, false, USA_V));
        DumpScan.Found f = scan("g.3ds", "u.cia");
        assertEquals(Source.GOOD, f.game);
        assertEquals(Source.GOOD, f.update);
        assertEquals(Regions.USA, f.region);
        assertEquals(Regions.USA, DumpScan.Found.NONE.regionOrUsa());
        assertEquals(Regions.USA, scan("nothing.txt").regionOrUsa());
    }

    /** The European game with its 1.1.0 update is a good pair of the European region. */
    @Test
    public void theEuropeanPairIsGood() throws IOException {
        known.put("g.3ds", game(Identity.Region.EUR, false));
        known.put("u.cia", update(Identity.Region.EUR, false, EUR_V));
        DumpScan.Found f = scan("g.3ds", "u.cia");
        assertEquals(Source.GOOD, f.game);
        assertEquals(Source.GOOD, f.update);
        assertEquals(Regions.EUR, f.region);
        assertEquals("u.cia", f.updateFile.getName());
    }

    /** A mixed pair is refused, whichever way it is mixed: the update is the one that does not fit the game. */
    @Test
    public void aMixedPairIsRefused() throws IOException {
        known.put("g.3ds", game(Identity.Region.EUR, false));
        known.put("u.cia", update(Identity.Region.USA, false, USA_V));
        DumpScan.Found f = scan("g.3ds", "u.cia");
        assertEquals(Source.GOOD, f.game);
        assertEquals("an American update with the European game", Source.WRONG_REGION, f.update);
        assertEquals(Regions.EUR, f.region);

        known.put("g.3ds", game(Identity.Region.USA, false));
        known.put("u.cia", update(Identity.Region.EUR, false, EUR_V));
        DumpScan.Found g = scan("g.3ds", "u.cia");
        assertEquals("a European update with the American game", Source.WRONG_REGION, g.update);
        assertEquals(Regions.USA, g.region);
    }

    /** The update of the game's own region is taken over one of the other region, whatever the names. */
    @Test
    public void theUpdateOfTheGamesRegionIsTaken() throws IOException {
        known.put("g.3ds", game(Identity.Region.EUR, false));
        known.put("a.cia", update(Identity.Region.USA, false, USA_V));
        known.put("b.cia", update(Identity.Region.EUR, false, EUR_V));
        DumpScan.Found f = scan("g.3ds", "a.cia", "b.cia");
        assertEquals(Source.GOOD, f.update);
        assertEquals("b.cia", f.updateFile.getName());
    }

    /**
     * A folder with both regions' games and updates keeps the region of the installed mod (the preferred one) when
     * both pairs are as good; without a preference the first by name, as before.
     */
    @Test
    public void bothRegionsInOneFolderKeepThePreferredOne() throws IOException {
        known.put("a_usa.3ds", game(Identity.Region.USA, false));
        known.put("a_usa.cia", update(Identity.Region.USA, false, USA_V));
        known.put("b_eur.3ds", game(Identity.Region.EUR, false));
        known.put("b_eur.cia", update(Identity.Region.EUR, false, EUR_V));
        File dir = folderWith("a_usa.3ds", "a_usa.cia", "b_eur.3ds", "b_eur.cia");
        DumpScan.Found none = DumpScan.scan(dir, identifier);
        assertEquals("a_usa.3ds", none.gameFile.getName());
        assertEquals("a_usa.cia", none.updateFile.getName());
        assertEquals(Regions.USA, none.region);

        DumpScan.Found eur = DumpScan.scan(dir, identifier, Regions.EUR);
        assertEquals("b_eur.3ds", eur.gameFile.getName());
        assertEquals("b_eur.cia", eur.updateFile.getName());
        assertEquals(Source.GOOD, eur.update);
        assertEquals(Regions.EUR, eur.region);

        DumpScan.Found usa = DumpScan.scan(dir, identifier, Regions.USA);
        assertEquals("a_usa.3ds", usa.gameFile.getName());
        assertEquals("a_usa.cia", usa.updateFile.getName());
    }

    /**
     * Catches a complete pair hidden by the other region's game beside it: with both games and one update, the pair that
     * can be played is taken, whatever the names and the installed mod's region (the PC program's folder screen too).
     */
    @Test
    public void aCompletePairWinsOverAGameWithoutItsUpdate() throws IOException {
        known.put("a_usa.3ds", game(Identity.Region.USA, false));
        known.put("b_eur.3ds", game(Identity.Region.EUR, false));
        known.put("b_eur.cia", update(Identity.Region.EUR, false, EUR_V));
        File dir = folderWith("a_usa.3ds", "b_eur.3ds", "b_eur.cia");
        for (String prefer : new String[] {null, Regions.USA, Regions.EUR}) {
            DumpScan.Found f = DumpScan.scan(dir, identifier, prefer);
            assertEquals("b_eur.3ds", f.gameFile.getName());
            assertEquals("b_eur.cia", f.updateFile.getName());
            assertEquals(Source.GOOD, f.update);
            assertEquals(Regions.EUR, f.region);
        }
    }

    /** With no game in the folder, the update says the region (a folder being filled in). */
    @Test
    public void anUpdateAloneSaysItsRegion() throws IOException {
        known.put("u.cia", update(Identity.Region.EUR, false, EUR_V));
        DumpScan.Found f = scan("u.cia");
        assertEquals(Source.MISSING, f.game);
        assertEquals(Source.GOOD, f.update);
        assertEquals(Regions.EUR, f.region);
    }

    // ---- (B563) other files beside the right ones

    private static final String OTHER_CODE = "11" + DumpScan.UPDATE_EXEFS_SHA256.substring(2),
            CHANGED_CODE = "22" + DumpScan.UPDATE_EXEFS_SHA256.substring(2);

    private static Identity cut(Identity id) {
        return new Identity(id.kind, id.region, id.encrypted, id.titleVersion, id.exefsSha256, false);
    }

    /**
     * A CIA whose TMD says 1.3.0 over another code (another version's, or a code changed by hand) is not the update the
     * build takes. Catches it being called usable, and, beside the right update, being taken first by its name (the
     * build then refuses it, and the game folder screen copies its code).
     */
    @Test
    public void anUpdateWithTheRightNumberAndOtherCodeIsTheWrongOne() throws IOException {
        known.put("a_other.cia", update(Identity.Region.USA, false, USA_V, OTHER_CODE));
        assertEquals(Source.WRONG_VERSION, scan("a_other.cia").update);
        known.put("b_right.cia", update(Identity.Region.USA, false, 1, DumpScan.UPDATE_EXEFS_SHA256));
        DumpScan.Found f = scan("a_other.cia", "b_right.cia");
        assertEquals(Source.GOOD, f.update);
        assertEquals("b_right.cia", f.updateFile.getName());
        // the European ones the same way
        known.put("a_other.cia", update(Identity.Region.EUR, false, EUR_V, OTHER_CODE));
        known.put("b_right.cia", update(Identity.Region.EUR, false, 0, DumpScan.EUR_UPDATE_EXEFS_SHA256));
        assertEquals(Source.WRONG_VERSION, scan("a_other.cia").update);
        assertEquals("b_right.cia", scan("a_other.cia", "b_right.cia").updateFile.getName());
    }

    /**
     * The player's folder held other MH4U updates beside (or instead of) the right one. Whatever the names (before and
     * after the right one's) and however many copies, the right update is the one taken; with none, the problem is the
     * wrong one's, and the file named is one of them, never a file of another kind.
     */
    @Test
    public void otherUpdatesNeverHideTheRightOne() throws IOException {
        known.put("Monster Hunter 4 Ultimate (USA).cci", game(Identity.Region.USA, false));
        known.put("update.cia", update(Identity.Region.USA, false, 1, DumpScan.UPDATE_EXEFS_SHA256));   // rebuilt: TMD 0.0.1
        known.put("MH4U update v1.1.cia", update(Identity.Region.USA, false, (1 << 10) | (1 << 4), OTHER_CODE));
        known.put("zz patched update.cia", update(Identity.Region.USA, false, USA_V, CHANGED_CODE));
        known.put("update (1).cia", cut(update(Identity.Region.USA, false, USA_V, DumpScan.UPDATE_EXEFS_SHA256)));
        known.put("locked update.cia", update(Identity.Region.USA, true, USA_V));
        known.put("eur update.cia", update(Identity.Region.EUR, false, EUR_V, DumpScan.EUR_UPDATE_EXEFS_SHA256));
        String[] all = {"Monster Hunter 4 Ultimate (USA).cci", "update.cia", "MH4U update v1.1.cia", "zz patched update.cia",
                "update (1).cia", "locked update.cia", "eur update.cia", "notes.txt"};
        DumpScan.Found f = scan(all);
        assertEquals(Source.GOOD, f.game);
        assertEquals(Source.GOOD, f.update);
        assertEquals("update.cia", f.updateFile.getName());
        assertEquals(Regions.USA, f.region);

        DumpScan.Found g = scan("Monster Hunter 4 Ultimate (USA).cci", "MH4U update v1.1.cia", "zz patched update.cia");
        assertEquals(Source.WRONG_VERSION, g.update);
        assertEquals("MH4U update v1.1.cia", g.updateFile.getName());
        assertEquals(Source.GOOD, g.game);
    }

    /**
     * A copy cut short (a copy or a download that stopped half way) is never taken over the whole one beside it, even
     * when its name comes first; alone, it is INCOMPLETE (never usable), nearer to a usable one than an encrypted copy.
     */
    @Test
    public void aCopyCutShortIsNeverTheOneTaken() throws IOException {
        known.put("a.3ds", cut(game(Identity.Region.USA, false)));
        known.put("b.3ds", game(Identity.Region.USA, false));
        known.put("c.3ds", game(Identity.Region.USA, true));
        assertEquals("b.3ds", scan("a.3ds", "b.3ds").gameFile.getName());
        assertEquals(Source.INCOMPLETE, scan("a.3ds").game);
        assertEquals("a.3ds", scan("a.3ds", "c.3ds").gameFile.getName());

        known.put("a.cia", cut(update(Identity.Region.USA, false, 1, DumpScan.UPDATE_EXEFS_SHA256)));
        known.put("b.cia", update(Identity.Region.USA, false, 1, DumpScan.UPDATE_EXEFS_SHA256));
        assertEquals("b.cia", scan("a.cia", "b.cia").updateFile.getName());
        assertEquals(Source.INCOMPLETE, scan("a.cia").update);
        known.put("a.cia", cut(update(Identity.Region.USA, false, 1, OTHER_CODE)));
        assertEquals("a cut copy of another update is still another update", Source.WRONG_VERSION, scan("a.cia").update);

        known.put("a.cci", cut(new Identity(Identity.Kind.XX, Identity.Region.JPN, false, -1)));
        known.put("b.cci", new Identity(Identity.Kind.XX, Identity.Region.JPN, false, -1));
        assertEquals("b.cci", scan("a.cci", "b.cci").xxFile.getName());
        assertEquals(Source.INCOMPLETE, scan("a.cci").xx);
    }

    /** The native answer's flag reaches the scan: a cut answer is a cut identity (B563). */
    @Test
    public void theNativeAnswersCutFlagReachesTheScan() {
        io.github.popzol.heavenfall.Identity whole = io.github.popzol.heavenfall.Identity.of(
                io.github.popzol.heavenfall.Identity.Kind.UPDATE, "usa", false, DumpScan.UPDATE_EXEFS_SHA256);
        io.github.popzol.heavenfall.Identity cutShort = io.github.popzol.heavenfall.Identity.of(
                io.github.popzol.heavenfall.Identity.Kind.UPDATE, "usa", false, DumpScan.UPDATE_EXEFS_SHA256, false);
        assertEquals(Source.GOOD, DumpScan.sourceOf(NativeIdentities.toScreens(whole, () -> 1), Identity.Kind.UPDATE));
        assertEquals(Source.INCOMPLETE, DumpScan.sourceOf(NativeIdentities.toScreens(cutShort, () -> 1), Identity.Kind.UPDATE));
    }

    /** An update is not taken for a game, nor a game for an update, even in the other's place. */
    @Test
    public void kindsStayApart() throws IOException {
        known.put("x.cia", update(Identity.Region.USA, false, DumpScan.UPDATE_TITLE_VERSION));
        DumpScan.Found f = scan("x.cia");
        assertEquals(Source.MISSING, f.game);
        assertEquals(Source.GOOD, f.update);
    }

    private static Identity japanese(String romfs, String exefs, boolean encrypted, boolean whole) {
        return NativeIdentities.toScreens(io.github.popzol.heavenfall.Identity.parse(
                "rc=0\nkind=game\nregion=jpn\ntitle=000400000011D700\nencrypted=" + (encrypted ? 1 : 0)
                + "\nrevision=" + romfs + "\nexefs=" + exefs + "\nwhole=" + (whole ? 1 : 0)), () -> -1);
    }

    @Test
    public void mh4gIsOptionalAndBothRevisionHashesMustMatch() throws IOException {
        String rom = SourceCheck.MH4G_ROMFS, exe = SourceCheck.MH4G_EXEFS;
        known.put("a.cxi", japanese("", "", true, true));
        known.put("b.3ds", japanese(rom, rom, false, true));
        known.put("c.3ds", japanese(exe, exe, false, true));
        known.put("d.3ds", japanese(rom, exe, false, false));
        known.put("e.cci", japanese(rom, exe, false, true));
        known.put("f.3ds", game(Identity.Region.EUR, false));
        known.put("g.cxi", new Identity(Identity.Kind.XX, Identity.Region.JPN, false, -1));
        assertEquals(Source.ENCRYPTED, scan("a.cxi").mh4g);
        assertEquals(Source.WRONG_VERSION, scan("b.3ds", "c.3ds").mh4g);
        assertEquals(Source.INCOMPLETE, scan("d.3ds").mh4g);
        assertEquals(Source.MH4G, scan("e.cci").game);
        assertEquals(Source.MISSING, scan("f.3ds").mh4g);
        DumpScan.Found found = scan("a.cxi", "b.3ds", "c.3ds", "d.3ds", "e.cci", "f.3ds", "g.cxi");
        assertEquals(Source.GOOD, found.mh4g);
        assertEquals("e.cci", found.mh4gFile.getName());
        assertEquals("f.3ds", found.gameFile.getName());
        assertEquals(Regions.EUR, found.region);
        assertEquals("g.cxi", found.xxFile.getName());
        org.junit.Assert.assertTrue(FolderLog.scanLines(found, null).toString().contains("MH4G GOOD (e.cci)"));
    }
}
