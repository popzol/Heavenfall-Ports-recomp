package io.github.popzol.heavenfall;

import static io.github.popzol.heavenfall.DumpIdentifier.Identity;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

/** B563: the game folder's log (what Share log tells of the folder: its files, what each is, what the app took). */
public class FolderLogTest {
    @Rule
    public TemporaryFolder tmp = new TemporaryFolder();

    private final Map<String, Identity> known = new HashMap<>();
    private final DumpIdentifier identifier = f -> known.getOrDefault(f.getName(), Identity.NOT_A_DUMP);

    private File folderWith(String... names) throws IOException {
        File dir = tmp.newFolder();
        for (String n : names) {
            File f = new File(dir, n);
            f.getParentFile().mkdirs();
            Files.write(f.toPath(), new byte[n.length()]);
        }
        return dir;
    }

    /**
     * Catches a log that does not show which file is the wrong one: every file of the folder is named with its size and
     * what the reader said, the subfolders holding dumps (never read) are named, and the three choices close the look.
     */
    @Test
    public void aLookNamesEveryFileAndWhatWasTaken() throws IOException {
        known.put("game.cci", new Identity(Identity.Kind.GAME, Identity.Region.USA, false, -1, "", true, "rc=0 game usa"));
        known.put("old.cia", new Identity(Identity.Kind.UPDATE, Identity.Region.USA, false, (1 << 10) | (1 << 4),
                "11" + DumpScan.UPDATE_EXEFS_SHA256.substring(2), true));
        known.put("update (1).cia", new Identity(Identity.Kind.UPDATE, Identity.Region.USA, false, 1,
                DumpScan.UPDATE_EXEFS_SHA256, false));
        known.put("junk.3ds", Identity.NOT_A_DUMP.withDetail("native code -6, NONE unknown"));
        File dir = folderWith("game.cci", "old.cia", "update (1).cia", "junk.3ds", "notes.txt", "Heavenfall files/update.cia");
        DumpScan.Found found = DumpScan.scan(dir, identifier, Regions.USA);
        List<String> lines = FolderLog.scanLines(found, Regions.USA);
        String text = String.join("\n", lines);

        assertTrue(text, text.contains("files in the folder: 5 (with a dump's extension: 4)"));
        assertTrue(text, text.contains("  game.cci  8 bytes  game usa decrypted whole -> GOOD (the reader: rc=0 game usa)"));
        assertTrue(text, text.contains("  old.cia  7 bytes  update usa decrypted whole, code 11441523058b231b, TMD 1.1.0 -> WRONG_VERSION"));
        assertTrue(text, text.contains("  update (1).cia  14 bytes  update usa decrypted CUT SHORT, code 12441523058b231b, TMD 0.0.1 -> INCOMPLETE"));
        assertTrue(text, text.contains("  junk.3ds  8 bytes  not a game, update or MH XX (the reader: native code -6, NONE unknown)"));
        assertTrue(text, text.contains("  notes.txt  9 bytes  (not a dump's extension: not read)"));
        assertTrue(text, text.contains("subfolders with dumps (not read: only the folder's own files are): Heavenfall files/ (1)"));
        assertTrue(text, text.contains("taken: game GOOD (game.cci); update INCOMPLETE (update (1).cia); MH XX MISSING"));
        assertTrue(text, text.contains("region: usa (the installed mod's: usa)"));
    }

    /** The 3DS's packing of a title version, in words. */
    @Test
    public void versionsInWords() {
        assertEquals("1.3.0", FolderLog.version(1072));
        assertEquals("1.1.0", FolderLog.version(1040));
        assertEquals("0.0.1", FolderLog.version(1));
    }

    /** Catches the log growing without end, or losing the newest look: the oldest entries go, whole. */
    @Test
    public void theFileKeepsItsNewestEntriesWithinItsCap() throws IOException {
        File log = new File(tmp.getRoot(), "sub/" + FolderLog.FILE);
        for (int i = 0; i < 50; i++) {
            FolderLog.append(log, "look " + i, Arrays.asList("line A of " + i, "line B of " + i), 1_700_000_000_000L + i, 1000);
        }
        String text = new String(Files.readAllBytes(log.toPath()), StandardCharsets.UTF_8);
        assertTrue(text.getBytes(StandardCharsets.UTF_8).length <= 1000);
        assertTrue(text, text.startsWith("----- "));
        assertTrue(text, text.contains("look 49\nline A of 49\nline B of 49\n"));
        assertFalse(text, text.contains("look 0\n"));
        // an entry alone bigger than the cap is kept whole
        FolderLog.append(log, "big", Arrays.asList(new String(new char[2000]).replace('\0', 'x')), 1_700_000_000_100L, 1000);
        String big = new String(Files.readAllBytes(log.toPath()), StandardCharsets.UTF_8);
        assertTrue(big.startsWith("----- ") && big.contains("big\n") && !big.contains("look 49"));
    }
}
