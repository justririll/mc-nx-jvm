package org.lwjgl.input;

import java.nio.IntBuffer;
import org.lwjgl.LWJGLException;

public class Cursor {
    public static final int CURSOR_ONE_BIT_TRANSPARENCY = 1;
    public static final int CURSOR_8_BIT_ALPHA = 2;
    public static final int CURSOR_ANIMATION = 4;

    private final int width;
    private final int height;
    private final int hotSpotX;
    private final int hotSpotY;
    private final int numImages;
    private final int[] pixels;
    private final int[] delays;
    private boolean destroyed;

    public Cursor(int width, int height, int hotSpotX, int hotSpotY, int numImages,
                  IntBuffer images, IntBuffer delays) throws LWJGLException {
        if (width <= 0 || height <= 0) throw new LWJGLException("Invalid cursor dimensions");
        if (hotSpotX < 0 || hotSpotX >= width || hotSpotY < 0 || hotSpotY >= height)
            throw new LWJGLException("Invalid cursor hotspot");
        if (numImages <= 0) throw new LWJGLException("At least one cursor image is required");
        int imagePixels = width * height;
        long required = (long) imagePixels * numImages;
        if (required > Integer.MAX_VALUE) throw new LWJGLException("Cursor image data is too large");
        if (images == null) throw new LWJGLException("Cursor image buffer is missing");
        IntBuffer copy = images.duplicate();
        if (copy.remaining() < required) throw new LWJGLException("Cursor image buffer is too short");
        this.width = width;
        this.height = height;
        this.hotSpotX = hotSpotX;
        this.hotSpotY = hotSpotY;
        this.numImages = numImages;
        this.pixels = new int[(int) required];
        copy.get(this.pixels);
        if (delays == null) {
            this.delays = null;
        } else {
            IntBuffer delayCopy = delays.duplicate();
            if (delayCopy.remaining() < numImages) throw new LWJGLException("Cursor delay buffer is too short");
            this.delays = new int[numImages];
            delayCopy.get(this.delays);
        }
    }

    public static int getMinCursorSize() { return 1; }
    public static int getMaxCursorSize() { return 256; }
    public static int getCapabilities() { return CURSOR_ONE_BIT_TRANSPARENCY | CURSOR_8_BIT_ALPHA | CURSOR_ANIMATION; }

    int getWidth() { return width; }
    int getHeight() { return height; }
    int getHotSpotX() { return hotSpotX; }
    int getHotSpotY() { return hotSpotY; }
    int getNumImages() { return numImages; }

    int[] firstFrameRGBA() {
        int count = width * height;
        int[] rgba = new int[count];
        for (int i = 0; i < count; i++) {
            int argb = pixels[i];
            int a = (argb >>> 24) & 0xff;
            int r = (argb >>> 16) & 0xff;
            int g = (argb >>> 8) & 0xff;
            int b = argb & 0xff;
            // Pack the bytes in the big-endian int order expected by ByteBuffer.putInt.
            rgba[i] = (r << 24) | (g << 16) | (b << 8) | a;
        }
        return rgba;
    }

    boolean isDestroyed() { return destroyed; }

    public void destroy() {
        destroyed = true;
    }
}
