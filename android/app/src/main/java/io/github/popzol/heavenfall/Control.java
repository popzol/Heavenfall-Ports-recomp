package io.github.popzol.heavenfall;

/** The cancel button of a running job: every long step looks at it between its small pieces of work. */
public final class Control {
    private volatile boolean cancelled;
    private volatile boolean bySystem;

    public void cancel() {
        cancelled = true;
    }

    /**
     * The system stops the job (a service's time limit): cancelled like the player's Cancel, but the steps that wait for
     * what they stop wait only the seconds Android gives, and the build is recorded as cut by the phone.
     */
    public void cancelBySystem() {
        bySystem = true;
        cancelled = true;
    }

    public boolean isCancelled() {
        return cancelled;
    }

    /** The stop is the system's, not the player's. */
    public boolean isBySystem() {
        return bySystem;
    }

    /** Stops the step with {@link UpdateFailure#CANCELLED} when the player cancelled. */
    public void check() throws UpdateException {
        if (cancelled) throw new UpdateException(UpdateFailure.CANCELLED, "");
    }
}
