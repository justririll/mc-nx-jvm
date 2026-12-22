package org.lwjgl;

public final class Sys {
    private Sys() {}

    public static long getTime() { return System.nanoTime() / 1_000_000; }
    public static long getTimerResolution() { return 1000; }
    public static String getVersion() { return Version.getVersion(); }
    public static boolean openURL(String url) { return false; }
}
