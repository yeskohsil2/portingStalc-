package org.xray.corecheck;

import android.app.Activity;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.opengl.GLES30;
import android.opengl.GLSurfaceView;
import android.os.Bundle;
import android.view.Choreographer;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.TextView;
import java.util.Locale;
import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

public final class LevelActivity extends Activity implements GLSurfaceView.Renderer,
        Choreographer.FrameCallback {
    private static native String createScene(float x, float y, float z, String file);
    private static native float renderScene(int w, int h, float dt, float dx, float dz,
                                             float yaw, float pitch, float[] coords);
    private GLSurfaceView surface;
    private TextView info;
    private Pad controls;
    private FramePacer pacer;
    private boolean active;
    private volatile float yaw, pitch, dx, dz;
    private final float[] coords = {0, -7, Float.NaN};
    private String mapFile;
    private int target;
    private long maxFrame;
    private boolean flight, demo;
    private int width, height, frames;
    private long last, sample;
    private String gpu;
    private boolean ready, reached;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        System.loadLibrary("xrcore_check");
        android.content.SharedPreferences options = getSharedPreferences("video", MODE_PRIVATE);
        target = options.getInt("fps", 60);
        int mode = options.getInt("mode", 0);
        demo = getIntent().getBooleanExtra("valley", false);
        flight = demo || getIntent().getBooleanExtra("preview", false);
        if (flight) {
            mapFile = new java.io.File(getCacheDir(), demo ? "valley.cform" : "preview.cform").getAbsolutePath();
            pitch = -.48f;
        }
        if (target == 60) {
            android.view.WindowManager.LayoutParams params = getWindow().getAttributes();
            params.preferredRefreshRate = 60f;
            getWindow().setAttributes(params);
        }
        FrameLayout root = new FrameLayout(this);
        surface = new GLSurfaceView(this);
        surface.setEGLContextClientVersion(3);
        surface.setEGLConfigChooser(8, 8, 8, 8, 16, 0);
        surface.setRenderer(this);
        surface.setRenderMode(GLSurfaceView.RENDERMODE_WHEN_DIRTY);
        if (mode != 2) {
            int limit = mode == 1 ? 540 : 720;
            surface.addOnLayoutChangeListener((v,l,t,r,b,ol,ot,or,ob) -> {
                int w = r-l, h = b-t;
                if (w <= 0 || h <= 0) return;
                int height = Math.min(h, limit);
                surface.getHolder().setFixedSize(Math.round(w * (float)height / h), height);
            });
        }
        root.addView(surface);
        controls = new Pad();
        root.addView(controls);
        info = new TextView(this);
        info.setTextColor(0xffffe8ad);
        info.setTextSize(15);
        info.setBackgroundColor(0x990e1516);
        info.setPadding(24, 14, 24, 14);
        info.setText(flight ? "Загрузка CFORM" : "БЛОКПОСТ   /   Загрузка");
        root.addView(info, new FrameLayout.LayoutParams(-2,-2,Gravity.TOP|Gravity.START));
        Button back = new Button(this);
        back.setText("Выйти");
        back.setOnClickListener(v -> finish());
        root.addView(back, new FrameLayout.LayoutParams(-2,-2,Gravity.TOP|Gravity.END));
        setContentView(root);
    }

    @Override public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (focus) getWindow().getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
        else if (controls != null) controls.reset();
    }

    @Override protected void onResume() {
        super.onResume();
        surface.onResume();
        active = true;
        pacer = new FramePacer(target);
        Choreographer.getInstance().postFrameCallback(this);
    }

    @Override protected void onPause() {
        active = false;
        Choreographer.getInstance().removeFrameCallback(this);
        controls.reset();
        surface.onPause();
        super.onPause();
    }

    @Override public void doFrame(long now) {
        if (!active) return;
        if (pacer.shouldDraw(now)) surface.requestRender();
        Choreographer.getInstance().postFrameCallback(this);
    }

    private void show(String text) {
        runOnUiThread(() -> { if (!isDestroyed()) info.setText(text); });
    }

    @Override public void onSurfaceCreated(GL10 gl, EGLConfig config) {
        if (demo) {
            try (java.io.InputStream in = getAssets().open("valley.cform")) {
                java.nio.file.Files.copy(in, new java.io.File(mapFile).toPath(),
                        java.nio.file.StandardCopyOption.REPLACE_EXISTING);
            } catch (java.io.IOException error) {
                ready = false;
                show("Ошибка чтения Долины");
                return;
            }
        }
        String error = createScene(coords[0], coords[2], coords[1], mapFile);
        ready = error == null;
        if (!ready) {
            show("Ошибка загрузки сцены\n" + error);
            return;
        }
        int[] count = new int[1];
        GLES30.glGetIntegerv(GLES30.GL_NUM_EXTENSIONS, count, 0);
        gpu = GLES30.glGetString(GLES30.GL_RENDERER) + " · " + count[0] + " расширений";
        last = sample = maxFrame = 0;
        frames = 0;
        show((flight ? "CFORM · полёт по направлению взгляда" : "БЛОКПОСТ   /   Дойдите до маяка") + "\n" + gpu);
    }

    @Override public void onSurfaceChanged(GL10 gl, int w, int h) {
        width = w;
        height = h;
    }

    @Override public void onDrawFrame(GL10 gl) {
        if (!ready || width == 0 || height == 0) return;
        long now = System.nanoTime();
        float dt = last == 0 ? 0 : Math.min(.06f, (now-last)*1e-9f);
        if (last != 0) maxFrame = Math.max(maxFrame, now-last);
        last = now;
        float distance = renderScene(width,height,dt,dx,dz,yaw,pitch,coords);
        if (distance < 0) {
            ready = false;
            show("Ошибка отрисовки GLES");
            return;
        }
        boolean arrived = !flight && !reached && distance < 2.2f;
        reached |= arrived;
        if (sample == 0) { sample = now; return; }
        ++frames;
        if (now - sample >= 1000000000L || arrived) {
            String goal = reached ? "Маяк найден" : "До маяка " + Math.round(distance) + " м";
            if (flight) goal = demo ? "Долина" : "CFORM";
            show(String.format(Locale.ROOT, "%s  ·  %.1f/%d FPS  ·  макс. %.1f мс\n%s  ·  %d×%d",
                    goal, frames * 1e9 / Math.max(1L, now-sample), target, maxFrame / 1e6,
                    gpu, width, height));
            maxFrame = 0;
            frames = 0;
            sample = now;
        }
    }

    private final class Pad extends View {
        final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        int walk = -1, look = -1;
        float cx, cy, oldX, oldY;
        Pad() { super(LevelActivity.this); }
        void reset() { walk = look = -1; dx = dz = 0; invalidate(); }

        @Override protected void onDraw(Canvas c) {
            float r = getHeight()*.14f;
            float x = walk < 0 ? r*1.55f : cx;
            float y = walk < 0 ? getHeight()-r*1.5f : cy;
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(3);
            paint.setColor(0x9afff5dd);
            c.drawCircle(x,y,r,paint);
            c.drawCircle(getWidth()*.5f,getHeight()*.5f,5,paint);
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(0x78fff5dd);
            c.drawCircle(x+dx*r,y-dz*r,r*.37f,paint);
        }

        @Override public boolean onTouchEvent(MotionEvent event) {
            int a = event.getActionMasked(), i = event.getActionIndex();
            if (a == MotionEvent.ACTION_CANCEL || a == MotionEvent.ACTION_UP) {
                reset();
                return true;
            }
            int id = event.getPointerId(i);
            if (a == MotionEvent.ACTION_DOWN || a == MotionEvent.ACTION_POINTER_DOWN) {
                float x = event.getX(i), y = event.getY(i);
                if (x < getWidth()*.5f && walk < 0) { walk = id; cx = x; cy = y; }
                if (x >= getWidth()*.5f && look < 0) { look = id; oldX = x; oldY = y; }
            } else if (a == MotionEvent.ACTION_POINTER_UP) {
                if (id == walk) { walk = -1; dx = dz = 0; }
                if (id == look) look = -1;
            } else if (a == MotionEvent.ACTION_MOVE) {
                for (int j=0; j<event.getPointerCount(); j++) {
                    float x = event.getX(j), y = event.getY(j);
                    if (event.getPointerId(j) == walk) {
                        float scale = Math.max(getHeight()*.14f,(float)Math.hypot(x-cx,y-cy));
                        dx = (x-cx)/scale;
                        dz = (cy-y)/scale;
                    }
                    if (event.getPointerId(j) == look) {
                        yaw += (x-oldX)*3.5f/getWidth();
                        pitch = Math.max(-1.35f,Math.min(1.35f,pitch+(oldY-y)*1.8f/getHeight()));
                        oldX = x; oldY = y;
                    }
                }
            }
            invalidate();
            return true;
        }
    }
}
