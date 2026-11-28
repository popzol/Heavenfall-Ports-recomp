package io.github.popzol.heavenfall;

import static org.junit.Assert.assertEquals;

import org.junit.Test;

/**
 * B186: the build's stage line and the heat check read the thermal headroom in the same tick; Android answers the second
 * read with NaN, and the heat rule took a severe status on a hot phone as a wrong reading. The source here answers as
 * Android does: NaN to a read under a second after the last.
 */
public class HeadroomTest {
    /** A source like PowerManager's: its value, or NaN when asked again under a second after the last ask. */
    static final class LikeAndroid implements Headroom.Source {
        long now;
        long lastAsk = Long.MIN_VALUE / 2;
        int asks;
        float value = 1.08f;

        @Override
        public float read() {
            asks++;
            boolean tooSoon = now - lastAsk < 1000;
            lastAsk = now;
            return tooSoon ? Float.NaN : value;
        }
    }

    @Test
    public void aSecondReadInTheSameTickGivesTheFirstReadsValue() {
        LikeAndroid android = new LikeAndroid();
        Headroom headroom = new Headroom(android);
        android.now = 10_000;
        assertEquals(1.08f, headroom.get(10_000), 0f);
        android.now = 10_002;
        assertEquals(1.08f, headroom.get(10_002), 0f);
        assertEquals(1, android.asks);
        assertEquals(false, HeatRule.wrongReading(HeatRule.STATUS_SEVERE, headroom.get(10_002), 36.8f));
    }

    @Test
    public void aReadASecondLaterAsksThePhoneAgain() {
        LikeAndroid android = new LikeAndroid();
        Headroom headroom = new Headroom(android);
        android.now = 10_000;
        headroom.get(10_000);
        android.value = 0.70f;
        android.now = 10_000 + Headroom.MIN_MS;
        assertEquals(0.70f, headroom.get(10_000 + Headroom.MIN_MS), 0f);
        assertEquals(2, android.asks);
    }
}
