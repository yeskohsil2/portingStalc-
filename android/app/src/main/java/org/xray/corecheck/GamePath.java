package org.xray.corecheck;

import java.util.Locale;

final class GamePath {
    static String[] parts(String relative) {
        if (relative == null || relative.indexOf(':') >= 0 || relative.indexOf('\0') >= 0)
            throw new IllegalArgumentException("Недопустимый путь");
        String[] names = relative.replace('\\', '/').split("/", -1);
        for (String name : names)
            if (name.isEmpty() || name.equals(".") || name.equals(".."))
                throw new IllegalArgumentException("Недопустимый путь");
        return names;
    }

    static boolean archive(String name) {
        return name != null && name.toLowerCase(Locale.ROOT).matches("gamedata\\.db[0-9a-z]*");
    }
}
