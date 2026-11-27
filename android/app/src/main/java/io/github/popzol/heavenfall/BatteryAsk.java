package io.github.popzol.heavenfall;

/**
 * When the app asks Android to leave it out of battery optimisation. A phone's battery manager may end an app that works
 * for a long time in the background; a build is that kind of work, so before a job that builds the app says why and
 * asks, once. The answer decides nothing: the build starts either way.
 */
public final class BatteryAsk {
    /** The first Android version with the battery optimisation's request (Marshmallow). */
    public static final int FIRST_SDK = 23;

    private BatteryAsk() {
    }

    /** Whether the question was put to the player before (kept by the Android side). */
    public interface Memory {
        boolean asked();

        void remember();
    }

    /**
     * Whether to show the question now, and remembers that it was shown (whatever the answer): only before a job that
     * builds, only while the app is still under the battery's rules, never twice.
     *
     * @param ignoring   Android's own answer: the app is left out of battery optimisation already
     * @param jobBuilds  the job about to start builds the library (Install, Update with a build, Build, Resume)
     */
    public static boolean ask(int sdk, boolean ignoring, boolean jobBuilds, Memory memory) {
        if (!jobBuilds || sdk < FIRST_SDK || ignoring || memory.asked()) return false;
        memory.remember();
        return true;
    }
}
