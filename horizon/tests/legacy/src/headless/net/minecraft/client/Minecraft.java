package net.minecraft.client;

import fixture.ServerData;
import fixture.Session;
import java.io.File;
import java.nio.file.Files;
import java.nio.file.Path;

/**
 * Host fixture mirroring the default pre-1.6 Minecraft layout consumed by Launch's generic
 * headless subclass generator: one static File working dir, a (..., int width, int height,
 * boolean) constructor, one session field with a (String,String) constructor, and one abstract
 * single-reference-argument void crash-report method.
 */
public abstract class Minecraft implements Runnable {
    public static File workingDirectory;
    private final Object host;
    private final int width;
    private final int height;
    private final boolean fullscreen;
    private ServerData serverData;
    private Session session;

    protected Minecraft(Object host, int width, int height, boolean fullscreen) {
        this.host = host;
        this.width = width;
        this.height = height;
        this.fullscreen = fullscreen;
    }

    protected abstract void reportCrash(Object crashReport);

    @Override
    public void run() {
        try {
            String out = "class=" + getClass().getName()
                    + "\nsuper=" + Minecraft.class.getName()
                    + "\nhostNull=" + (host == null)
                    + "\nwidth=" + width
                    + "\nheight=" + height
                    + "\nfullscreen=" + fullscreen
                    + "\nworkDir=" + workingDirectory.getAbsolutePath()
                    + "\nsessionUser=" + (session == null ? "null" : session.username)
                    + "\nsessionId=" + (session == null ? "null" : session.sessionId)
                    + "\n";
            Path dir = workingDirectory.toPath();
            Files.createDirectories(dir);
            Files.writeString(dir.resolve("headless-result.txt"), out);
        } catch (Throwable t) {
            throw new RuntimeException(t);
        }
    }
}
