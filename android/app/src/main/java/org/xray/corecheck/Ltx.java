package org.xray.corecheck;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.StringReader;
import java.nio.ByteBuffer;
import java.nio.charset.CharacterCodingException;
import java.nio.charset.Charset;
import java.nio.charset.StandardCharsets;
import java.util.HashMap;
import java.util.HashSet;
import java.util.Locale;
import java.util.Map;
import java.util.Set;

final class Ltx {
    interface Reader { byte[] read(String path) throws IOException; }
    private final Map<String, Map<String, String>> sections = new HashMap<>();
    private final Set<String> stack = new HashSet<>();
    private int bytes, files, keys;

    static boolean selfTest() {
        Ltx test = new Ltx();
        try {
            test.load(GamePath.expand("$game_config$", "system.ltx"), path -> {
                if (path.equals("config/system.ltx"))
                    return "#include \"base.ltx\"\n[child]:base\n".getBytes(StandardCharsets.UTF_8);
                if (path.equals("config/base.ltx"))
                    return "[base]\nname = Зона".getBytes(Charset.forName("windows-1251"));
                throw new IOException(path);
            });
            return test.sections() == 2 && test.files() == 2 && "Зона".equals(test.get("child", "name"));
        } catch (IOException | RuntimeException error) {
            return false;
        }
    }

    int sections() { return sections.size(); }
    int files() { return files; }
    String get(String section, String key) {
        Map<String, String> values = sections.get(section.toLowerCase(Locale.ROOT));
        return values == null ? null : values.get(key);
    }

    private static String decode(byte[] raw) throws IOException {
        if (raw == null || raw.length == 0) throw new IOException("Пустой LTX");
        for (byte b : raw) if (b == 0) throw new IOException("Двоичные данные вместо LTX");
        try {
            String text = StandardCharsets.UTF_8.newDecoder().decode(ByteBuffer.wrap(raw)).toString();
            return text.startsWith("\ufeff") ? text.substring(1) : text;
        } catch (CharacterCodingException ex) {
            return new String(raw, Charset.forName("windows-1251"));
        }
    }

    private static String strip(String line) {
        boolean quoted = false;
        for (int i = 0; i < line.length(); i++) {
            char c = line.charAt(i);
            if (c == '"') quoted = !quoted;
            if (!quoted && (c == ';' || line.startsWith("//", i)))
                return line.substring(0, i).trim();
        }
        return line.trim();
    }

    void load(String path, Reader reader) throws IOException {
        if (stack.size() >= 24 || ++files > 512) throw new IOException("Лимит #include");
        if (!stack.add(path)) throw new IOException("Цикл #include " + path);
        try {
            byte[] raw = reader.read(path);
            if (raw == null || raw.length > 8 * 1024 * 1024 - bytes)
                throw new IOException("Лимит LTX 8 МиБ");
            bytes += raw.length;
            BufferedReader lines = new BufferedReader(new StringReader(decode(raw)));
            Map<String, String> current = null;
            String line;
            while ((line = lines.readLine()) != null) {
                if (line.length() > 4095) throw new IOException("Длинная строка " + path);
                line = strip(line);
                if (line.isEmpty()) continue;
                if (line.startsWith("#include")) {
                    String arg = line.substring(8).trim();
                    if (arg.length() < 3 || !arg.startsWith("\"") || !arg.endsWith("\""))
                        throw new IOException("Ошибка #include " + path);
                    String child = arg.substring(1, arg.length() - 1);
                    load(GamePath.relative(path.substring(0, path.lastIndexOf('/') + 1) + child), reader);
                } else if (line.startsWith("[")) {
                    int end = line.indexOf(']');
                    if (end < 2) throw new IOException("Ошибка секции " + path);
                    String name = line.substring(1, end).trim().toLowerCase(Locale.ROOT);
                    if (name.isEmpty() || sections.containsKey(name))
                        throw new IOException("Неверная или повторная секция " + name);
                    if (sections.size() >= 20000) throw new IOException("Лимит секций");
                    current = new HashMap<>();
                    String rest = line.substring(end + 1).trim();
                    if (rest.startsWith(":")) {
                        for (String parent : rest.substring(1).split(",")) {
                            Map<String, String> source = sections.get(parent.trim().toLowerCase(Locale.ROOT));
                            if (source == null) throw new IOException("Нет секции " + parent);
                            keys += source.size();
                            if (keys > 150000) throw new IOException("Лимит ключей");
                            current.putAll(source);
                        }
                    }
                    sections.put(name, current);
                } else if (current != null) {
                    if (++keys > 150000) throw new IOException("Лимит ключей");
                    int eq = line.indexOf('=');
                    current.put(eq < 0 ? line : line.substring(0, eq).trim(),
                            eq < 0 ? "" : line.substring(eq + 1).trim());
                } else throw new IOException("Ожидалась секция " + path);
            }
        } finally {
            stack.remove(path);
        }
    }
}
