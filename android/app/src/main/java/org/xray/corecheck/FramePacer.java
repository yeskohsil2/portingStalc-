package org.xray.corecheck;

final class FramePacer {
    private final long period;
    FramePacer() { this(30); }

    FramePacer(int fps) {
        if (fps != 30 && fps != 60) throw new IllegalArgumentException("FPS");
        period = 1_000_000_000L / fps;
    }
    private static final long TOLERANCE = 2_000_000L;
    private long next;
    private boolean started;

    boolean shouldDraw(long now) {
        if (!started || now - next >= period) {
            started = true;
            next = now + period;
            return true;
        }
        if (now - next < -TOLERANCE) return false;
        next += period;
        return true;
    }
}
