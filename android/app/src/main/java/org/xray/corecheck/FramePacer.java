package org.xray.corecheck;

final class FramePacer {
    private static final long PERIOD = 1_000_000_000L / 30;
    private static final long TOLERANCE = 2_000_000L;
    private long next;
    private boolean started;

    boolean shouldDraw(long now) {
        if (!started || now - next >= PERIOD) {
            started = true;
            next = now + PERIOD;
            return true;
        }
        if (now - next < -TOLERANCE) return false;
        next += PERIOD;
        return true;
    }
}
