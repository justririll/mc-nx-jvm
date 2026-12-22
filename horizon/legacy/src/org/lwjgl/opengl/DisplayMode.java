package org.lwjgl.opengl;

public final class DisplayMode {
    private final int width;
    private final int height;
    private final int frequency;

    public DisplayMode(int width, int height) { this(width, height, 0); }

    DisplayMode(int width, int height, int frequency) {
        this.width = width;
        this.height = height;
        this.frequency = frequency;
    }

    public int getWidth() { return width; }
    public int getHeight() { return height; }
    public int getFrequency() { return frequency; }
}
