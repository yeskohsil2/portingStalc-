package org.xray.corecheck;

import android.app.Activity;
import android.os.Bundle;
import android.view.Gravity;
import android.view.Choreographer;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import java.util.Locale;
import android.widget.TextView;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

public final class MainActivity extends Activity {
    private IntroMusic music;
    private GameFolder folder;

    @Override
    protected void onDestroy() {
        folder.close();
        super.onDestroy();
    }

    @Override
    protected void onResume() {
        super.onResume();
        music.resume();
    }

    @Override
    protected void onActivityResult(int request, int code, android.content.Intent data) {
        super.onActivityResult(request, code, data);
        if (request == IntroMusic.REQUEST && code == RESULT_OK && data != null)
            music.select(data.getData());
        if (request == GameFolder.REQUEST && code == RESULT_OK && data != null)
            folder.select(data.getData());
    }

    private Button run;
    private TextView timing;
    private ProgressBar bar;
    private Choreographer.FrameCallback probe;

    private void startProbe() {
        if (probe != null) return;
        run.setEnabled(false);
        timing.setText("Проверка частоты обновлений");
        bar.setProgress(0);
        probe = new Choreographer.FrameCallback() {
            private final FramePacer pacer = new FramePacer();
            private int frames;
            private long start;
            private long last;
            private long longest;

            @Override
            public void doFrame(long now) {
                if (probe != this) return;
                if (pacer.shouldDraw(now)) {
                    if (frames == 0) start = now;
                    else longest = Math.max(longest, now - last);
                    last = now;
                    ++frames;
                    long elapsed = now - start;
                    bar.setProgress((int) Math.min(3000L, elapsed / 1_000_000L));
                    if (elapsed >= 3_000_000_000L) {
                        timing.setText(String.format(Locale.getDefault(),
                                "%.1f обновл./с · макс. интервал %.1f мс",
                                (frames - 1) * 1.0e9 / elapsed, longest / 1.0e6));
                        probe = null;
                        run.setEnabled(true);
                        return;
                    }
                }
                Choreographer.getInstance().postFrameCallback(this);
            }
        };
        Choreographer.getInstance().postFrameCallback(probe);
    }

    @Override
    protected void onPause() {
        if (probe != null) {
            Choreographer.getInstance().removeFrameCallback(probe);
            probe = null;
            run.setEnabled(true);
            timing.setText("Проверка остановлена");
            bar.setProgress(0);
        }
        music.suspend();
        super.onPause();
    }

    private static native int checkCore(String path);

    private static String report(File file) {
        int status = checkCore(file.getAbsolutePath());
        if (status < 0) return "xrCore · JNI ERROR";
        String checks = "xrCore 0.10 · ARM64 PASS\nCRC32 " + ((status & 1) != 0 ? "PASS" : "FAIL")
                + "\nxrMemory " + ((status & 16) != 0 ? "PASS" : "FAIL")
                + "\nshared_str " + ((status & 32) != 0 ? "PASS" : "FAIL")
                + "\nThreads + timer " + ((status & 64) != 0 ? "PASS" : "FAIL")
                + "\nDB self-test " + ((status & 128) != 0 ? "PASS" : "FAIL")
                + "\nLTX self-test " + (Ltx.selfTest() ? "PASS" : "FAIL")
                + "\nFile log " + ((status & 10) == 10 ? "PASS" : "FAIL")
                + "\nCallback " + ((status & 4) != 0 ? "PASS" : "FAIL");
        if ((status & 10) != 10)
            return checks + "\nНе удалось записать или проверить журнал.";
        try {
            byte[] data = Files.readAllBytes(file.toPath());
            return checks + "\n\nЖурнал запуска\n" + new String(data, StandardCharsets.UTF_8);
        } catch (IOException | SecurityException error) {
            return checks + "\nОшибка чтения журнала\n" + error.getMessage();
        }
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        TextView result = new TextView(this);
        result.setGravity(Gravity.CENTER);
        result.setTextSize(20);
        result.setTextIsSelectable(true);
        LinearLayout column = new LinearLayout(this);
        column.setOrientation(LinearLayout.VERTICAL);
        column.setGravity(Gravity.CENTER);
        int pad = Math.round(20 * getResources().getDisplayMetrics().density);
        column.setPadding(pad, 2 * pad, pad, 2 * pad);
        Button play = new Button(this);
        play.setText("Войти на блокпост · 3D");
        play.setOnClickListener(v -> startActivity(new android.content.Intent(this, LevelActivity.class)));
        column.addView(play);
        music = new IntroMusic(this, column);
        column.addView(result);
        folder = new GameFolder(this, column);
        run = new Button(this);
        run.setText("Тест 30 FPS · 3 с");
        run.setOnClickListener(view -> startProbe());
        column.addView(run);
        bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        bar.setMax(3000);
        column.addView(bar, LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT);
        timing = new TextView(this);
        timing.setGravity(Gravity.CENTER);
        timing.setText("Проверка интервалов интерфейса");
        column.addView(timing);
        scroll.addView(column);
        setContentView(scroll);
        try {
            System.loadLibrary("xrcore_check");
            folder.start();
            File dir = getFilesDir();
            result.setText(dir == null ? "Хранилище недоступно"
                    : report(new File(dir, "xrCore-check.log")));
        } catch (UnsatisfiedLinkError error) {
            result.setText("xrCore · JNI ERROR\n" + error.getMessage());
        }
    }
}
