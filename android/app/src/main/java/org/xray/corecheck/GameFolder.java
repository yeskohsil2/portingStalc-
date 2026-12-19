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
    private final Button preview;
    private static native boolean copyCollision(int fd, int out, byte[] path);
    private final TextView status;
    private final ExecutorService io = Executors.newSingleThreadExecutor();
    private int generation;
    private java.util.concurrent.Future<?> pending;

    private static native int catalogSize(boolean clear);
    private static native int sourceOf(byte[] path);
    private static native byte[] readEntry(int fd, byte[] path);

    private static native int[] inspectArchive(int fd, int source);

    private String inspectDb(Uri root, String id, String name, int source) throws IOException {
        Uri file = DocumentsContract.buildDocumentUriUsingTree(root, id);
        try (ParcelFileDescriptor fd = resolver.openFileDescriptor(file, "r")) {
            if (fd == null) throw new IOException("Файл недоступен");
            int[] report = inspectArchive(fd.getFd(), source);
            if (report == null || report.length != 5) return name + " · ошибка JNI";
            String[] errors = {"", "Нужен локальный файл с произвольным доступом",
                    "Повреждённый или неизвестный формат блоков",
                    "Не удалось прочитать таблицу файлов",
                    "Лимит таблицы или индекса",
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
        preview = new Button(owner);
        preview.setText("Открыть 3D-сетку уровня · CFORM");
        preview.setVisibility(android.view.View.GONE);
        preview.setOnClickListener(v -> owner.startActivity(
                new Intent(owner, LevelActivity.class).putExtra("preview", true)));
        column.addView(preview);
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

    private static final int MAX_FILE = 4 * 1024 * 1024;

    private byte[] readLoose(Uri root, String id) throws IOException {
        Uri file = DocumentsContract.buildDocumentUriUsingTree(root, id);
        try (java.io.InputStream in = resolver.openInputStream(file)) {
            if (in == null) throw new IOException("Файл недоступен");
            java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
            byte[] block = new byte[16384];
            int n;
            while ((n = in.read(block)) != -1) {
                if (n == 0 || out.size() + n > MAX_FILE) throw new IOException("Ошибка чтения или лимит 4 МиБ");
                out.write(block, 0, n);
            }
            return out.toByteArray();
        }
    }

    private final class Mount implements Ltx.Reader {
        final Uri root;
        final java.util.List<String> ids = new java.util.ArrayList<>();
        final java.util.List<String> names = new java.util.ArrayList<>();
        String origin;

        Mount(Uri root) { this.root = root; }

        public byte[] read(String relative) throws IOException {
            if (Thread.currentThread().isInterrupted()) throw new IOException("Остановлено");
            String path = GamePath.relative(relative);
            for (String candidate : new String[]{"gamedata/" + path, path}) {
                String id = resolve(root, candidate);
                if (id != null) {
                    if (origin == null) origin = candidate;
                    return readLoose(root, id);
                }
            }
            byte[] key = path.getBytes(java.nio.charset.Charset.forName("windows-1251"));
            int source = sourceOf(key);
            if (source < 0 || source >= ids.size()) throw new IOException("Не найден " + path);
            if (origin == null) origin = names.get(source);
            Uri file = DocumentsContract.buildDocumentUriUsingTree(root, ids.get(source));
            try (ParcelFileDescriptor fd = resolver.openFileDescriptor(file, "r")) {
                if (fd == null) throw new IOException("Файл недоступен");
                byte[] data = readEntry(fd.getFd(), key);
                if (data == null) throw new IOException("Ошибка чтения, CRC или лимит 4 МиБ для " + path);
                return data;
            }
        }

        String level(int request) throws IOException {
            String base = "levels/l01_escape/";
            String[] files = {"level", "level.ltx", "level.geom", "level.cform"};
            int found = 0;
            StringBuilder missing = new StringBuilder();
            String loose = null;
            int archive = -1;
            for (String file : files) {
                String path = base + file;
                String id = null;
                for (String candidate : new String[]{"gamedata/" + path, path, "l01_escape/" + file, file}) {
                    id = resolve(root, candidate);
                    if (id != null) break;
                }
                int source = sourceOf(path.getBytes(java.nio.charset.StandardCharsets.US_ASCII));
                if (id == null && source < 0) missing.append(" ").append(file);
                else found++;
                if (file.equals("level.cform")) {
                    loose = id;
                    archive = source;
                }
            }
            String summary = "Файлы уровня " + found + "/4"
                    + (missing.length() == 0 ? "" : "\nНет:" + missing);
            if (loose == null && archive < 0) return summary;
            java.io.File target = new java.io.File(owner.getCacheDir(), "preview.cform");
            java.io.File temp = java.io.File.createTempFile("level", ".part", owner.getCacheDir());
            try {
                try (java.io.FileOutputStream out = new java.io.FileOutputStream(temp)) {
                    if (loose != null) {
                        Uri uri = DocumentsContract.buildDocumentUriUsingTree(root, loose);
                        try (java.io.InputStream in = resolver.openInputStream(uri)) {
                            if (in == null) throw new IOException("Нет доступа к CFORM");
                            byte[] buffer = new byte[65536];
                            int total = 0, n;
                            while ((n = in.read(buffer)) != -1) {
                                if (Thread.currentThread().isInterrupted()) throw new IOException("Отменено");
                                if (n == 0 || (total += n) > 56 * 1024 * 1024)
                                    throw new IOException("Размер CFORM превышает лимит или ошибка чтения");
                                out.write(buffer, 0, n);
                            }
                        }
                    } else {
                        Uri uri = DocumentsContract.buildDocumentUriUsingTree(root, ids.get(archive));
                        try (ParcelFileDescriptor fd = resolver.openFileDescriptor(uri, "r");
                             ParcelFileDescriptor output = ParcelFileDescriptor.dup(out.getFD())) {
                            if (fd == null || !copyCollision(fd.getFd(), output.getFd(),
                                    (base + "level.cform").getBytes(java.nio.charset.StandardCharsets.US_ASCII)))
                                throw new IOException("Не удалось прочитать CFORM из архива");
                        }
                    }
                }
                if (Thread.currentThread().isInterrupted()) throw new IOException("Отменено");
                java.nio.file.Files.move(temp.toPath(), target.toPath(),
                        java.nio.file.StandardCopyOption.REPLACE_EXISTING);
                owner.runOnUiThread(() -> {
                    if (request == generation) preview.setVisibility(android.view.View.VISIBLE);
                });
                return summary + "\nCFORM · " + target.length() / 1024 + " КиБ";
            } finally {
                if (temp.exists()) temp.delete();
            }
        }

        String describe(String file) {
            origin = null;
            Ltx config = new Ltx();
            try {
                config.load(GamePath.expand("$game_config$", file), this);
                if (config.sections() == 0) throw new IOException("Нет секций");
                return file + " · " + origin + "\nСекций " + config.sections() + ", файлов " + config.files();
            } catch (IOException | IllegalArgumentException error) {
                return file + (origin == null ? "" : " · " + origin) + "\n" + error.getMessage();
            }
        }
    }

    private String scan(Uri root, int request) throws IOException {
        catalogSize(true);
        try {
            return mountedScan(root, request);
        } finally {
            catalogSize(true);
        }
    }

    private String mountedScan(Uri root, int request) throws IOException {
        Mount mount = new Mount(root);
        StringBuilder result = new StringBuilder();
        java.util.Map<String, String> archives = new java.util.TreeMap<>(String.CASE_INSENSITIVE_ORDER);
        try (Cursor cursor = children(root, DocumentsContract.getTreeDocumentId(root))) {
            while (cursor.moveToNext()) {
                String name = cursor.getString(1);
                if (Document.MIME_TYPE_DIR.equals(cursor.getString(2)) || !GamePath.archive(name))
                    continue;
                if (archives.size() >= 128) throw new IOException("Больше 128 архивов");
                archives.put(name, cursor.getString(0));
            }
        }
        for (java.util.Map.Entry<String, String> item : archives.entrySet()) {
            if (Thread.currentThread().isInterrupted()) break;
            try {
                int source = mount.ids.size();
                mount.ids.add(item.getValue());
                mount.names.add(item.getKey());
                result.append(inspectDb(root, item.getValue(), item.getKey(), source));
            } catch (IOException | SecurityException error) {
                result.append(item.getKey()).append(" · файл недоступен");
            }
            result.append("\n");
        }
        String level;
        try {
            level = mount.level(request);
        } catch (IOException | SecurityException failure) {
            level = "CFORM · " + failure.getMessage();
        }
        return level + "\nИндекс архивов · " + catalogSize(false) + "\n" + mount.describe("system.ltx")
                + "\n" + mount.describe("game.ltx") + "\n" + result.toString().trim();
    }

    private void inspect(Uri root) {
        preview.setVisibility(android.view.View.GONE);
        int request = ++generation;
        status.setText("Проверка папки");
        if (pending != null) pending.cancel(true);
        pending = io.submit(() -> {
            String message;
            try {
                message = scan(root, request);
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
