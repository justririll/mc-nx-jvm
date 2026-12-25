package org.lwjgl.opengl;

import java.util.Objects;

public final class DisplayMode {
    private final int width;
    private final int height;
    private final int bitsPerPixel;
    private final int frequency;
    private final boolean fullscreen;

    public DisplayMode(int width, int height) {
        this(width, height, 0, 0, false);
    }

    DisplayMode(int width, int height, int bitsPerPixel, int frequency) {
        this(width, height, bitsPerPixel, frequency, true);
    }

    private DisplayMode(int width, int height, int bitsPerPixel, int frequency, boolean fullscreen) {
        this.width = width;
        this.height = height;
        this.bitsPerPixel = bitsPerPixel;
        this.frequency = frequency;
        this.fullscreen = fullscreen;
    }

    public boolean isFullscreenCapable() { return fullscreen; }
    public int getWidth() { return width; }
    public int getHeight() { return height; }
    public int getBitsPerPixel() { return bitsPerPixel; }
    public int getFrequency() { return frequency; }

    @Override
    public boolean equals(Object other) {
        if (!(other instanceof DisplayMode mode)) return false;
        return width == mode.width && height == mode.height && bitsPerPixel == mode.bitsPerPixel
                && frequency == mode.frequency && fullscreen == mode.fullscreen;
    }

    @Override
    public int hashCode() {
        return Objects.hash(width, height, bitsPerPixel, frequency, fullscreen);
    }

    @Override
    public String toString() {
        return width + " x " + height + " x " + bitsPerPixel + " @ " + frequency + (fullscreen ? " fullscreen" : " windowed");
    }
}
