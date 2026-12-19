package org.xray.corecheck;

import java.util.Arrays;

public class GamePathTest {
    public static void main(String[] args) {
        if (!Arrays.equals(GamePath.parts("gamedata\\config/system.ltx"),
                new String[]{"gamedata", "config", "system.ltx"}))
            throw new AssertionError();
        for (String path : new String[]{"", "/", "C:\\x", "../config", "x/../y", "x//y", "x\0y"}) {
            try {
                GamePath.parts(path);
                throw new AssertionError(path);
            } catch (IllegalArgumentException expected) {
                continue;
            }
        }
        if (!GamePath.archive("GameData.DB0") || !GamePath.archive("gamedata.dba")
                || GamePath.archive("gamedata.db0.bak") || GamePath.archive(null))
            throw new AssertionError();
    }
}
