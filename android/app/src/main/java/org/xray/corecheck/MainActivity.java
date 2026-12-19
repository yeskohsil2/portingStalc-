package org.xray.corecheck;

import android.app.Activity;
import android.os.Bundle;
import android.view.Gravity;
import android.widget.TextView;

public final class MainActivity extends Activity {
    private static native boolean checkCore();

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        TextView result = new TextView(this);
        result.setGravity(Gravity.CENTER);
        result.setTextSize(22);
        try {
            System.loadLibrary("xrcore_check");
            result.setText(checkCore() ? "xrCore 0.2 · ARM64 PASS\nCRC32 PASS" : "xrCore · CRC32 FAIL");
        } catch (UnsatisfiedLinkError error) {
            android.util.Log.e("xrCore", "JNI load failed", error);
            result.setText("xrCore · JNI ERROR");
        }
        setContentView(result);
    }
}
