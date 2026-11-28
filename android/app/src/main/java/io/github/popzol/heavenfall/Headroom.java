package io.github.popzol.heavenfall;

/**
 * The phone's thermal headroom, read at most once a second. Android's PowerManager.getThermalHeadroom answers NaN to a
 * caller that asks again too soon, and the heat rule (HeatRule) takes NaN as "the phone says nothing": with a battery
 * under 40 C, a severe status read right after another read of the headroom was taken as a wrong reading (B186). A read
 * under MIN_MS after the last one gives the last one's value. No Android classes here: the service hands the source.
 */
public final class Headroom {
    /** Where the headroom comes from (PowerManager on the phone). */
    public interface Source {
        float read();
    }

    /** The shortest time between two reads of the source, in milliseconds. */
    public static final long MIN_MS = 1000;

    private final Source source;
    private boolean read;
    private long at;
    private float last = Float.NaN;

    public Headroom(Source source) {
        this.source = source;
    }

    /** The headroom at `nowMs` (a monotonic clock): the source's, or the last read's when it was under MIN_MS ago. */
    public synchronized float get(long nowMs) {
        if (read && nowMs - at < MIN_MS) return last;
        last = source.read();
        at = nowMs;
        read = true;
        return last;
    }
}
