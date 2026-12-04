package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

/** The native saves layer's answers read (heavenfall/jni/hf_saves.h) and what they tell the player. */
public class SavesTextTest {
    /** Catches a field misread (the page would show the wrong hunter, or act on the wrong code). */
    @Test
    public void theAnswerIsReadByItsKeys() {
        SavesText t = SavesText.parse("code=0\nworld=1\ns1.mh4u=hunter\ns1.mh4u.name=Ana=B\ns1.mh4u.hr=7\ns1.mh4u.time=3725\n"
                + "s1.own=empty\n");
        assertEquals(0, t.code());
        assertEquals("a name with '=' in it is whole", "Ana=B", t.side(1, "mh4u").name);
        assertTrue(t.side(1, "mh4u").hunter());
        assertEquals("Ana=B · HR 7 · 1h02", t.side(1, "mh4u").line(false));
        assertFalse(t.side(1, "own").hunter());
        assertEquals("vacío", t.side(1, "own").line(true));
        assertEquals("a missing code is no success", -9999, SavesText.parse("").code());
    }

    /** Catches the move saying nothing when it brought hunters, or speaking when there was nothing to move. */
    @Test
    public void theMoveSaysWhatItDid() {
        assertNull(SavesText.parse("due=0\ncode=0\ndone=1\n").moveNotice(false));
        String[] moved = SavesText.parse("due=1\ncode=0\ntaken=0\nmade=1\ns1.slot=3\ns1.kept=0\ns2.slot=1\ns2.kept=1\n"
                + "s3.slot=0\ns3.kept=0\nexport_code=0\ndone=1\n").moveNotice(false);
        assertTrue(moved[1], moved[1].contains("slots 1, 2"));
        String[] one = SavesText.parse("due=1\ncode=0\ntaken=0\nmade=1\ns1.slot=3\ns1.kept=0\ns2.slot=0\ns2.kept=0\n"
                + "s3.slot=0\ns3.kept=0\nexport_code=0\ndone=1\n").moveNotice(true);
        assertTrue("one hunter is said as one (B385): " + one[1], one[1].contains("Se trajo tu cazador (ranura 1)"));
        assertTrue("slot 2 left in MH4U is said", moved[1].contains("Slot 2: MH4U holds another hunter"));
        String[] taken = SavesText.parse("due=1\ncode=0\ntaken=1\ndone=1\n").moveNotice(true);
        assertTrue(taken[1], taken[1].contains("Más, Partidas de MH4U"));
        String[] again = SavesText.parse("due=1\ncode=-9\nfailed=card1\ndone=0\n").moveNotice(false);
        assertTrue(again[1], again[1].contains("tried again") && again[1].contains("card1"));
        String[] cannot = SavesText.parse("due=1\ncode=-103\nfailed=quest1\ndone=1\n").moveNotice(false);
        assertTrue(cannot[1], cannot[1].contains("not complete (quest1)") && cannot[1].contains("More, MH4U saves"));
    }

    /** Catches a failed write told as done, or a rollback that did not happen told as "nothing changed". */
    @Test
    public void bringAndTakeSayWhetherAnythingChanged() {
        assertEquals("DONE", SavesText.parse("code=0\nleft_over=0\nbackup=/x\n").bringNotice(false, false)[0]);
        assertTrue(SavesText.parse("code=-10\nrolled_back=1\nfailed=user1\n").bringNotice(false, false)[1]
                .contains("Nothing was changed"));
        assertTrue(SavesText.parse("code=-10\nrolled_back=0\n").bringNotice(false, false)[1].contains("save_backups/hunters"));
        assertTrue(SavesText.parse("code=-11\nrolled_back=1\n").exportNotice(false, false)[1].contains("MH4U's save is as it was"));
        assertTrue(SavesText.parse("code=0\n").exportNotice(false, false)[1].contains("Restore MH4U's save undoes it"));
        assertTrue(SavesText.parse("code=-14\n").exportNotice(true, false)[1].contains("nothing to restore"));
    }
}
