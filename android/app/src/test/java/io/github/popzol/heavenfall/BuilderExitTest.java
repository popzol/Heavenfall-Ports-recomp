package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;

import org.junit.Test;

/**
 * B168's open point: the builder's own end in the build's log. A build killed by Android (SIGKILL) or aborted (SIGABRT)
 * logged only "exit 137" or "exit 134", which nobody reading a player's log takes for a kill; the line keeps its number
 * (tools read it) and names the signal.
 */
public class BuilderExitTest {
    @Test
    public void aPlainExitStaysItsNumber() {
        assertEquals("exit 0", BuilderExit.describe(0));
        assertEquals("exit 1", BuilderExit.describe(1));
        assertEquals("exit 127", BuilderExit.describe(127));
    }

    @Test
    public void anEndBySignalNamesTheSignal() {
        assertEquals("exit 137 (killed by signal 9, SIGKILL: the system ended the build)", BuilderExit.describe(137));
        assertEquals("exit 134 (killed by signal 6, SIGABRT: the build aborted)", BuilderExit.describe(134));
        assertEquals("exit 139 (killed by signal 11, SIGSEGV: the build crashed)", BuilderExit.describe(139));
        assertEquals("exit 143 (killed by signal 15, SIGTERM: asked to stop)", BuilderExit.describe(143));
    }

    @Test
    public void anUnnamedSignalStillSaysItIsOne() {
        assertEquals("exit 158 (killed by signal 30)", BuilderExit.describe(158));
    }

    @Test
    public void numbersPastTheSignalsAreLeftAlone() {
        assertEquals("exit 128", BuilderExit.describe(128));
        assertEquals("exit 200", BuilderExit.describe(200));
        assertEquals("exit -1", BuilderExit.describe(-1));
    }
}
