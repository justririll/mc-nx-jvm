package com.mojang.minecraft;

import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;

/** Second validated RubyDung entry class, also exercising asynchronous resource loading. */
public final class RubyDung {
    private RubyDung() {}

    public static void main(String[] args) {
        Thread worker = new Thread(() -> {
            try {
                Thread.sleep(150);
                String resource;
                try (InputStream in = RubyDung.class.getResourceAsStream("/rubydung.txt")) {
                    resource = in == null ? "missing" : new String(in.readAllBytes(), StandardCharsets.UTF_8);
                }
                Path dir = Path.of(System.getProperty("mcnx.fixture.dir", "."));
                Files.createDirectories(dir);
                Files.writeString(dir.resolve("rubydung-result.txt"),
                        "class=com.mojang.minecraft.RubyDung\nresource=" + resource + "\n");
            } catch (Throwable t) {
                try {
                    Path dir = Path.of(System.getProperty("mcnx.fixture.dir", "."));
                    Files.createDirectories(dir);
                    Files.writeString(dir.resolve("rubydung-error.txt"), t.toString());
                } catch (Throwable ignored) {}
            }
        }, "RubyDungMinecraftFixtureWorker");
        worker.setDaemon(false);
        worker.start();
    }
}
