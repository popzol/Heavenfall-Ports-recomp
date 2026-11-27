package io.github.popzol.heavenfall;

import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;
import static org.junit.Assert.fail;

import org.junit.Test;

/** The job's stop button, the player's and the system's. */
public class ControlTest {
    /**
     * Catches (A20) the system's time limit waited for like the player's Cancel (a minute where Android gives seconds):
     * the two stops must be told apart, and both must stop the job's steps.
     */
    @Test
    public void theSystemsStopIsACancelThatSaysWhoStopped() throws Exception {
        Control player = new Control();
        assertFalse(player.isCancelled());
        player.cancel();
        assertTrue(player.isCancelled());
        assertFalse("the player's Cancel is not the system's", player.isBySystem());

        Control system = new Control();
        assertFalse(system.isBySystem());
        system.cancelBySystem();
        assertTrue(system.isCancelled());
        assertTrue(system.isBySystem());
        try {
            system.check();
            fail("a stopped job's step must stop");
        } catch (UpdateException e) {
            assertTrue(e.cancelled());
        }
    }
}
