package org.xray.corecheck;

import android.app.Activity;
import android.os.Bundle;
import android.view.Gravity;
import android.widget.TextView;

public final class MainActivity extends Activity {
    private static native int[] checkCore(String path);

    private static String describe(int code) {
        if (code > 0) return "PASS (" + code + ")";
        if (code == -android.system.OsConstants.EPERM) return "EPERM (" + code + ")";
        if (code == 0) return "UNCONFIRMED (0)";
        return "FAIL (" + code + ")";
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        TextView result = new TextView(this);
        result.setGravity(Gravity.CENTER);
        result.setTextSize(22);
        try {
            System.loadLibrary("xrcore_check");
            int[] report = checkCore(new java.io.File(getFilesDir(), "xrCore-check.log").getAbsolutePath());
            if (report == null || report.length != 5) {
                result.setText("xrCore · JNI REPORT ERROR");
                setContentView(result);
                return;
            }
            int status = report[0];
            String log = "Logcat INFO " + describe(report[1]);
            if ((status & 2) == 0) {
                log = "Logcat INFO " + report[1] + ", " + report[2] + ", " + report[3]
                        + "\nLogcat WARN " + describe(report[4]);
            }
            result.setText("xrCore 0.3.2 · ARM64 PASS\nCRC32 " + ((status & 1) != 0 ? "PASS" : "FAIL")
                    + "\nFile log " + ((status & 8) != 0 ? "PASS" : "FAIL")
                    + "\n" + log
                    + "\nCallback " + ((status & 4) != 0 ? "PASS" : "FAIL"));
        } catch (UnsatisfiedLinkError error) {
            android.util.Log.e("xrCore", "JNI load failed", error);
            result.setText("xrCore · JNI ERROR");
        }
        setContentView(result);
    }
}
