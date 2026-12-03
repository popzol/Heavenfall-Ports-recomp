package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.util.List;

import org.junit.Test;

/**
 * B367 (the log): Home's Options and the game end their own process with Process.killProcess, which Android records
 * as "killed by a signal, status 9"; the log names those ends as the app's own, so nobody reads them as a crash.
 */
public class OwnEndsTest {
    private static final String P = "io.github.popzol.heavenfall:options";

    @Test
    public void anEndOfTheAppsOwnIsNamedAndOneOfTheSystemsIsNot() {
        String text = OwnEnds.line(1_000_000, P, "the options panel closed")
                + OwnEnds.line(2_000_000, "io.github.popzol.heavenfall", "the game's screen closed");
        List<OwnEnds.End> ends = OwnEnds.parse(text);
        assertEquals(2, ends.size());
        assertEquals("the options panel closed", OwnEnds.why(ends, P, 1_000_400, 2, 9));
        assertEquals("the game's screen closed", OwnEnds.why(ends, "io.github.popzol.heavenfall", 2_003_000, 2, 9));
        assertNull("another process", OwnEnds.why(ends, "io.github.popzol.heavenfall:share", 1_000_400, 2, 9));
        assertNull("long after: another kill", OwnEnds.why(ends, P, 1_000_000 + 60_000, 2, 9));
        assertNull("before the record", OwnEnds.why(ends, P, 900_000, 2, 9));
        assertNull("not a signal 9", OwnEnds.why(ends, P, 1_000_400, 2, 6));
        assertNull("not a signal", OwnEnds.why(ends, P, 1_000_400, 5, 9));
    }

    @Test
    public void theExitLineSaysTheAppsOwnEnd() {
        String own = ProcessExit.reasonText(2, 9, "the options panel closed");
        assertTrue(own, own.contains("the app's own end") && own.contains("the options panel closed"));
        assertEquals("killed by a signal", ProcessExit.reasonText(2, 9, null));
        assertEquals("crash (native)", ProcessExit.reasonText(5, 6, null));
    }

    /** A damaged or hand-edited file never throws; the file keeps only the latest ends. */
    @Test
    public void aBadFileIsReadAsFarAsItGoes() {
        assertTrue(OwnEnds.parse(null).isEmpty());
        assertTrue(OwnEnds.parse("nope\n\t\t\n12\tonly two").isEmpty());
        StringBuilder many = new StringBuilder();
        for (int i = 0; i < OwnEnds.KEEP + 5; i++) many.append(OwnEnds.line(i, "p", "w" + i));
        String kept = OwnEnds.keep(many.toString());
        assertEquals(OwnEnds.KEEP, OwnEnds.parse(kept).size());
        assertTrue(kept.contains("\tw" + (OwnEnds.KEEP + 4) + "\n"));
        assertFalse(kept.contains("\tw0\n"));
    }
}
