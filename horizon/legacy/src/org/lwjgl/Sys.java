package org.lwjgl;

public final class Sys {
    private Sys() {}

    public static long getTime() { return System.nanoTime() / 1_000_000; }
    public static long getTimerResolution() { return 1000; }
    public static String getVersion() { return Version.getVersion(); }
    public static boolean is64Bit() {
        String arch = System.getProperty("os.arch", "");
        return arch.contains("64") || arch.equals("aarch64");
    }
    public static boolean openURL(String url) { return false; }
}
