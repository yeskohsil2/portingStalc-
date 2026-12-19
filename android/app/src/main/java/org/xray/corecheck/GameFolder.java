package org.xray.corecheck;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.ContentResolver;
import android.content.Intent;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import android.view.Gravity;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.IOException;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

final class GameFolder {
    static final int REQUEST = 107;
    private static final int READ = Intent.FLAG_GRANT_READ_URI_PERMISSION;
    private static final String[] COLUMNS = {Document.COLUMN_DOCUMENT_ID,
            Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE};
    private final Activity owner;
    private final ContentResolver resolver;
    private final SharedPreferences prefs;
    private final Button choose;
    private final TextView status;
    private final ExecutorService io = Executors.newSingleThreadExecutor();
    private int generation;
    private java.util.concurrent.Future<?> pending;

    private static native int readPrefix(int fd);

    private static native int[] inspectArchive(int fd);

    private String inspectDb(Uri root, String id, String name) throws IOException {
        Uri file = DocumentsContract.buildDocumentUriUsingTree(root, id);
        try (ParcelFileDescriptor fd = resolver.openFileDescriptor(file, "r")) {
            if (fd == null) throw new IOException("Файл недоступен");
            int[] report = inspectArchive(fd.getFd());
            if (report == null || report.length != 5) return name + " · ошибка JNI";
            String[] errors = {"", "Нужен локальный файл с произвольным доступом",
                    "Повреждённый или неизвестный формат блоков",
                    "Не удалось прочитать таблицу файлов",
                    "Превышен лимит памяти для таблицы",
                    "Ошибка распаковки LZO1X", "CRC32 не совпадает"};
            if (report[0] != 0) return name + " · " + errors[report[0]];
            String checked = report[3] == 0 ? "Нет образца до 4 МиБ"
                    : (report[4] == 1 ? "system.ltx" : "Один файл") + " · CRC32 PASS";
            return name + " · файлов " + report[1] + ", сжато " + report[2] + "\n" + checked;
        }
    }

    GameFolder(Activity activity, LinearLayout column) {
        owner = activity;
        resolver = owner.getContentResolver();
        prefs = owner.getSharedPreferences("filesystem", Activity.MODE_PRIVATE);
        choose = new Button(owner);
        choose.setText("Выбрать папку игры");
        choose.setEnabled(false);
        choose.setOnClickListener(view -> pick());
        column.addView(choose);
        status = new TextView(owner);
        status.setGravity(Gravity.CENTER);
        column.addView(status);
    }

    void start() {
        choose.setEnabled(true);
        String saved = prefs.getString("root", null);
        if (saved == null) status.setText("Подойдёт gamedata или папка с gamedata.db0");
        else inspect(Uri.parse(saved));
    }

    private void pick() {
        try {
            owner.startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE)
                    .addFlags(READ | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION), REQUEST);
        } catch (ActivityNotFoundException error) {
            status.setText("Системный выбор папки недоступен");
        }
    }

    void select(Uri root) {
        if (root == null || !DocumentsContract.isTreeUri(root)) return;
        try {
            resolver.takePersistableUriPermission(root, READ);
        } catch (SecurityException error) {
            status.setText("Нет постоянного доступа к папке");
            return;
        }
        String old = prefs.getString("root", null);
        prefs.edit().putString("root", root.toString()).apply();
        if (old != null && !old.equals(root.toString())) {
            try {
                resolver.releasePersistableUriPermission(Uri.parse(old), READ);
            } catch (SecurityException ignored) {
                // The old permission was already revoked.
            }
        }
        inspect(root);
    }

    private Cursor children(Uri root, String id) throws IOException {
        Uri list = DocumentsContract.buildChildDocumentsUriUsingTree(root, id);
        Cursor cursor = resolver.query(list, COLUMNS, null, null, null);
        if (cursor == null) throw new IOException("Папка недоступна");
        return cursor;
    }

    private String resolve(Uri root, String relative) throws IOException {
        String id = DocumentsContract.getTreeDocumentId(root);
        for (String name : GamePath.parts(relative)) {
            String match = null;
            boolean ambiguous = false;
            try (Cursor cursor = children(root, id)) {
                while (cursor.moveToNext()) {
                    String candidate = cursor.getString(1);
                    if (name.equals(candidate)) {
                        match = cursor.getString(0);
                        ambiguous = false;
                        break;
                    }
                    if (name.equalsIgnoreCase(candidate)) {
                        ambiguous |= match != null;
                        match = cursor.getString(0);
                    }
                }
            }
            if (ambiguous) throw new IOException("Неоднозначный регистр имени " + name);
            if (match == null) return null;
            id = match;
        }
        return id;
    }

    private String probe(Uri root, String id, String name) throws IOException {
        Uri file = DocumentsContract.buildDocumentUriUsingTree(root, id);
        try (ParcelFileDescriptor fd = resolver.openFileDescriptor(file, "r")) {
            if (fd == null) throw new IOException("Файл недоступен");
            int bytes = readPrefix(fd.getFd());
            if (bytes < 0) throw new IOException("Ошибка чтения " + bytes);
            if (bytes == 0) throw new IOException("Пустой файл " + name);
            return "Чтение PASS · " + name + "\nПрочитано байт " + bytes;
        }
    }

    private String scan(Uri root) throws IOException {
        StringBuilder result = new StringBuilder();
        for (String path : new String[]{"config\\system.ltx", "gamedata\\config\\system.ltx"}) {
            String id = resolve(root, path);
            if (id != null) {
                result.append(probe(root, id, path)).append("\n");
                break;
            }
        }
        java.util.Map<String, String> archives = new java.util.TreeMap<>();
        try (Cursor cursor = children(root, DocumentsContract.getTreeDocumentId(root))) {
            while (cursor.moveToNext()) {
                String name = cursor.getString(1);
                if (Document.MIME_TYPE_DIR.equals(cursor.getString(2)) || !GamePath.archive(name))
                    continue;
                if (archives.size() >= 128) throw new IOException("Больше 128 архивов");
                archives.put(name, cursor.getString(0));
            }
        }
        if (archives.isEmpty() && result.length() == 0)
            return "Не найдены config/system.ltx или gamedata.db*";
        for (java.util.Map.Entry<String, String> item : archives.entrySet()) {
            if (Thread.currentThread().isInterrupted()) break;
            try {
                result.append(inspectDb(root, item.getValue(), item.getKey()));
            } catch (IOException | SecurityException error) {
                result.append(item.getKey()).append(" · файл недоступен");
            }
            result.append("\n");
        }
        return result.toString().trim();
    }

    private void inspect(Uri root) {
        int request = ++generation;
        status.setText("Проверка папки");
        if (pending != null) pending.cancel(true);
        pending = io.submit(() -> {
            String message;
            try {
                message = scan(root);
            } catch (IOException | RuntimeException error) {
                message = "Проверьте доступ к папке\n" + error.getMessage();
            }
            String result = message;
            owner.runOnUiThread(() -> {
                if (request == generation) status.setText(result);
            });
        });
    }

    void close() {
        ++generation;
        io.shutdownNow();
    }
}
