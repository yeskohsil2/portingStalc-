package org.xray.corecheck;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.res.AssetFileDescriptor;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.media.MediaPlayer;
import android.net.Uri;
import android.view.Gravity;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.IOException;

final class IntroMusic {
    static final int REQUEST = 106;
    private final Activity activity;
    private final SharedPreferences prefs;
    private final AudioManager audio;
    private final AudioAttributes attributes = new AudioAttributes.Builder()
            .setUsage(AudioAttributes.USAGE_GAME)
            .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build();
    private final Button toggle;
    private final Button restore;
    private boolean bundled;
    private final TextView status;
    private MediaPlayer player;
    private AudioFocusRequest focus;
    private boolean active;
    private int position;

    IntroMusic(Activity owner, LinearLayout column) {
        activity = owner;
        prefs = owner.getSharedPreferences("intro", Activity.MODE_PRIVATE);
        audio = owner.getSystemService(AudioManager.class);
        try (AssetFileDescriptor asset = owner.getAssets().openFd("menu_theme.mp3")) {
            bundled = asset.getLength() > 0;
        } catch (IOException missing) {
            bundled = false;
        }
        if (bundled && !prefs.getBoolean("theme07", false)) {
            prefs.edit().putBoolean("theme07", true).putBoolean("useTheme", true).apply();
        }
        Button choose = new Button(owner);
        choose.setText("Выбрать музыку заставки");
        choose.setOnClickListener(view -> {
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT)
                    .addCategory(Intent.CATEGORY_OPENABLE)
                    .setType("*/*")
                    .putExtra(Intent.EXTRA_MIME_TYPES, new String[]{"audio/*", "application/ogg"})
                    .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION
                            | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
            try {
                owner.startActivityForResult(intent, REQUEST);
            } catch (ActivityNotFoundException error) {
                statusMessage("Системный выбор файлов недоступен");
            }
        });
        column.addView(choose);
        restore = new Button(owner);
        restore.setOnClickListener(view -> {
            release();
            position = 0;
            boolean theme = !prefs.getBoolean("useTheme", false);
            prefs.edit().putBoolean("useTheme", theme).putBoolean("enabled", true).apply();
            update();
        });
        column.addView(restore);
        toggle = new Button(owner);
        toggle.setOnClickListener(view -> {
            prefs.edit().putBoolean("enabled", !prefs.getBoolean("enabled", true)).apply();
            update();
        });
        column.addView(toggle);
        status = new TextView(owner);
        status.setGravity(Gravity.CENTER);
        column.addView(status);
    }

    private void statusMessage(String text) { status.setText(text); }

    void select(Uri uri) {
        if (uri == null || !"content".equals(uri.getScheme())) return;
        String previous = prefs.getString("track", null);
        try {
            activity.getContentResolver().takePersistableUriPermission(uri,
                    Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } catch (SecurityException error) {
            statusMessage("Нет постоянного доступа. Выберите локальный файл.");
            return;
        }
        release();
        position = 0;
        prefs.edit().putBoolean("useTheme", false).putString("track", uri.toString()).putBoolean("enabled", true).apply();
        if (previous != null && !previous.equals(uri.toString())) {
            try {
                activity.getContentResolver().releasePersistableUriPermission(
                        Uri.parse(previous), Intent.FLAG_GRANT_READ_URI_PERMISSION);
            } catch (SecurityException ignored) {
                // The document provider already revoked the old grant.
            }
        }
        if (active) update();
    }

    void resume() {
        active = true;
        update();
    }

    void suspend() {
        active = false;
        release();
    }

    private void release() {
        MediaPlayer old = player;
        player = null;
        if (old != null) {
            if (focus != null) {
                try {
                    position = Math.max(0, old.getCurrentPosition());
                } catch (IllegalStateException error) {
                    position = 0;
                }
            }
            old.release();
        }
        if (focus != null && audio != null) audio.abandonAudioFocusRequest(focus);
        focus = null;
    }

    private void fail(String message) {
        release();
        statusMessage(message);
    }

    private void update() {
        release();
        String track = prefs.getString("track", null);
        boolean enabled = prefs.getBoolean("enabled", true);
        boolean theme = bundled && (track == null || prefs.getBoolean("useTheme", false));
        restore.setVisibility(bundled && track != null ? android.view.View.VISIBLE : android.view.View.GONE);
        restore.setText(theme ? "Мой трек" : "Вернуть тему меню");
        toggle.setVisibility(track == null && !theme ? android.view.View.GONE : android.view.View.VISIBLE);
        toggle.setText(enabled ? "Выключить музыку" : "Включить музыку");
        if ((!theme && track == null) || !enabled) {
            statusMessage(!theme && track == null ? "Выберите свой OGG, MP3 или WAV" : "Музыка выключена");
            return;
        }
        statusMessage("Загрузка музыки");
        try {
            MediaPlayer current = new MediaPlayer();
            player = current;
            current.setAudioAttributes(attributes);
            current.setOnErrorListener((mp, what, extra) -> {
                if (mp == player) fail("Ошибка аудио " + what + " / " + extra + ". Смените файл.");
                return true;
            });
            current.setOnPreparedListener(this::play);
            if (theme) {
                try (AssetFileDescriptor asset = activity.getAssets().openFd("menu_theme.mp3")) {
                    current.setDataSource(asset.getFileDescriptor(), asset.getStartOffset(), asset.getLength());
                }
            } else {
                current.setDataSource(activity, Uri.parse(track));
            }
            current.prepareAsync();
        } catch (IOException | RuntimeException error) {
            fail("Не удалось открыть трек. Выберите файл заново.");
        }
    }

    private void play(MediaPlayer current) {
        if (current != player || !active) return;
        if (audio == null) {
            fail("Аудиосистема недоступна");
            return;
        }
        try {
            focus = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
                    .setAudioAttributes(attributes)
                    .setOnAudioFocusChangeListener(change -> {
                        if (current != player || !active) return;
                        try {
                            if (change == AudioManager.AUDIOFOCUS_GAIN) {
                                current.start();
                                statusMessage("Музыка заставки");
                            } else if (change == AudioManager.AUDIOFOCUS_LOSS) {
                                fail("Воспроизведение остановлено другой программой");
                            } else {
                                if (current.isPlaying()) current.pause();
                                statusMessage("Музыка на паузе");
                            }
                        } catch (IllegalStateException error) {
                            fail("Ошибка воспроизведения");
                        }
                    }).build();
            if (audio.requestAudioFocus(focus) != AudioManager.AUDIOFOCUS_REQUEST_GRANTED) {
                fail("Звук занят. Выключите и включите музыку.");
                return;
            }
            current.setLooping(true);
            if (position > 0 && position < current.getDuration()) current.seekTo(position);
            current.start();
            statusMessage("Музыка заставки");
        } catch (RuntimeException error) {
            fail("Не удалось запустить музыку");
        }
    }
}
