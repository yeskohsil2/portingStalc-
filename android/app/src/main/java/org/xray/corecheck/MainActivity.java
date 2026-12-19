package org.xray.corecheck;

import android.app.Activity;
import android.os.Bundle;
import android.view.Gravity;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

public final class MainActivity extends Activity {
    private static native int checkCore(String path);

    private static String report(File file) {
        int status = checkCore(file.getAbsolutePath());
        if (status < 0) return "xrCore · JNI ERROR";
        String checks = "xrCore 0.4 · ARM64 PASS\nCRC32 " + ((status & 1) != 0 ? "PASS" : "FAIL")
                + "\nxrMemory " + ((status & 16) != 0 ? "PASS" : "FAIL")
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
        scroll.addView(result);
        setContentView(scroll);
        try {
            System.loadLibrary("xrcore_check");
            File dir = getFilesDir();
            result.setText(dir == null ? "Хранилище недоступно"
                    : report(new File(dir, "xrCore-check.log")));
        } catch (UnsatisfiedLinkError error) {
            result.setText("xrCore · JNI ERROR\n" + error.getMessage());
        }
    }
}
