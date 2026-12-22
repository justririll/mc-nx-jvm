package org.lwjgl.opengl;

public final class PixelFormat {
    int depthBits = 8;

    public PixelFormat withDepthBits(int bits) {
        PixelFormat format = new PixelFormat();
        format.depthBits = bits;
        return format;
    }
}
