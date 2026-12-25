package com.mojang.rubydung;

import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;

/** Host fixture for the RubyDung entry: main() returns while a non-daemon thread keeps using the loader. */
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
                String out = "class=com.mojang.rubydung.RubyDung\nresource=" + resource
                        + "\nthread=" + Thread.currentThread().getName() + "\n";
                Path dir = Path.of(System.getProperty("mcnx.fixture.dir", "."));
                Files.createDirectories(dir);
                Files.writeString(dir.resolve("rubydung-result.txt"), out);
            } catch (Throwable t) {
                try {
                    Path dir = Path.of(System.getProperty("mcnx.fixture.dir", "."));
                    Files.createDirectories(dir);
                    Files.writeString(dir.resolve("rubydung-error.txt"), t.toString());
                } catch (Throwable ignored) {}
            }
        }, "RubyDungFixtureWorker");
        worker.setDaemon(false);
        worker.start();
    }
}
