package org.xray.corecheck;

import android.app.Activity;
import android.os.Bundle;
import android.view.Gravity;
import android.widget.TextView;

public final class MainActivity extends Activity {
    private static native int checkCore();

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        TextView result = new TextView(this);
        result.setGravity(Gravity.CENTER);
        result.setTextSize(22);
        try {
            System.loadLibrary("xrcore_check");
            int status = checkCore();
            result.setText("xrCore 0.3 · ARM64 PASS\nCRC32 " + ((status & 1) != 0 ? "PASS" : "FAIL")
                    + "\nLogcat " + ((status & 2) != 0 ? "PASS" : "FAIL")
                    + "\nCallback " + ((status & 4) != 0 ? "PASS" : "FAIL"));
        } catch (UnsatisfiedLinkError error) {
            android.util.Log.e("xrCore", "JNI load failed", error);
            result.setText("xrCore · JNI ERROR");
        }
        setContentView(result);
    }
}
