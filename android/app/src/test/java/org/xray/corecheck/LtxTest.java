package org.xray.corecheck;

import java.io.IOException;
import java.nio.charset.Charset;
import java.nio.charset.StandardCharsets;

public class LtxTest {
    public static void main(String[] args) throws IOException {
        if (!Ltx.selfTest()) throw new AssertionError();
        if (!GamePath.expand("$game_data$", "A\\B").equals("a/b")
                || !GamePath.expand("$game_textures$", "TEST.dds").equals("textures/test.dds"))
            throw new AssertionError();
        Ltx data = new Ltx();
        data.load(GamePath.expand("$game_config$", "System.LTX"), path -> {
            if (path.equals("config/system.ltx"))
                return ("\ufeff#include \"Sub\\base.ltx\"\n[child]:base\n"
                        + "v = \"a;b//c\" // comment").getBytes(StandardCharsets.UTF_8);
            if (path.equals("config/sub/base.ltx"))
                return "[base]\nname = Зона ; note\nv = parent".getBytes(Charset.forName("windows-1251"));
            throw new AssertionError(path);
        });
        if (data.sections() != 2 || data.files() != 2 || !"Зона".equals(data.get("child", "name"))
                || !"\"a;b//c\"".equals(data.get("child", "v"))) throw new AssertionError();
        for (String invalid : new String[]{"#include \"loop\"", "[x]:missing", "[a]\n[a]", "[abc", "a\0b"}) {
            try {
                new Ltx().load("loop", path -> invalid.getBytes(StandardCharsets.UTF_8));
                throw new AssertionError(invalid);
            } catch (IOException expected) {
                continue;
            }
        }
    }
}
