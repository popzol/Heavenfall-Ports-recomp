package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

/** The question about leaving the app out of battery optimisation. */
public class BatteryAskTest {
    private static final class Memory implements BatteryAsk.Memory {
        boolean asked;
        int remembered;

        @Override
        public boolean asked() {
            return asked;
        }

        @Override
        public void remember() {
            asked = true;
            remembered++;
        }
    }

    /**
     * Catches (A20) a question put twice (every build asking again), one put before a job that builds nothing, one put on
     * a phone that cannot take it (before Android 6) or to an app that is left out already.
     */
    @Test
    public void askedOnceBeforeABuildWhileTheAppIsUnderTheBatteryRules() {
        Memory memory = new Memory();
        assertTrue(BatteryAsk.ask(34, false, true, memory));
        assertEquals(1, memory.remembered);
        assertFalse("never twice, whatever the answer was", BatteryAsk.ask(34, false, true, memory));
        assertEquals(1, memory.remembered);

        assertFalse("a job that builds nothing", BatteryAsk.ask(34, false, false, new Memory()));
        assertFalse("before Android 6", BatteryAsk.ask(BatteryAsk.FIRST_SDK - 1, false, true, new Memory()));
        assertFalse("left out already", BatteryAsk.ask(34, true, true, new Memory()));
        assertTrue(BatteryAsk.ask(BatteryAsk.FIRST_SDK, false, true, new Memory()));
    }

    /** Catches a question that is remembered when it was not asked (a job without a build would use up the one chance). */
    @Test
    public void nothingIsRememberedWhenNothingIsAsked() {
        Memory memory = new Memory();
        assertFalse(BatteryAsk.ask(34, false, false, memory));
        assertFalse(BatteryAsk.ask(34, true, true, memory));
        assertEquals(0, memory.remembered);
        assertFalse(memory.asked);
    }
}
