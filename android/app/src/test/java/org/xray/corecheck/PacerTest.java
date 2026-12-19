package org.xray.corecheck;
public class PacerTest {
    public static void main(String[] args) {
        for (int target : new int[]{30, 60}) for (int hz : new int[]{60, 90, 120}) {
            FramePacer pacer = new FramePacer(target);
            int count = 0;
            for (int i = 0; i < hz * 3; ++i)
                if (pacer.shouldDraw(i * 1000000000L / hz)) ++count;
            if (count != target * 3 || !pacer.shouldDraw(5000000000L) || pacer.shouldDraw(5000000001L))
                throw new AssertionError();
            System.out.println(target + " FPS / " + hz + " Hz: " + count);
        }
    }
}
