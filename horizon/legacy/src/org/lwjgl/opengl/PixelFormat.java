package org.lwjgl.opengl;

public final class PixelFormat {
    private int bpp;
    private int alpha;
    private int depth;
    private int stencil;
    private int samples;
    private int colorSamples;
    private int numAuxBuffers;
    private int accumBpp;
    private int accumAlpha;
    private boolean stereo;
    private boolean floatingPoint;
    private boolean floatingPointPacked;
    private boolean sRGB;

    public PixelFormat() {
        this(0, 8, 0);
    }

    public PixelFormat(int alpha, int depth, int stencil) {
        this(alpha, depth, stencil, 0);
    }

    public PixelFormat(int alpha, int depth, int stencil, int samples) {
        this(0, alpha, depth, stencil, samples);
    }

    public PixelFormat(int bpp, int alpha, int depth, int stencil, int samples) {
        this(bpp, alpha, depth, stencil, samples, 0, 0, 0, false, false);
    }

    public PixelFormat(int bpp, int alpha, int depth, int stencil, int samples,
                      int numAuxBuffers, int accumBpp, int accumAlpha, boolean stereo) {
        this(bpp, alpha, depth, stencil, samples, numAuxBuffers, accumBpp, accumAlpha, stereo, false);
    }

    public PixelFormat(int bpp, int alpha, int depth, int stencil, int samples,
                      int numAuxBuffers, int accumBpp, int accumAlpha, boolean stereo, boolean floatingPoint) {
        this.bpp = bpp;
        this.alpha = alpha;
        this.depth = depth;
        this.stencil = stencil;
        this.samples = samples;
        this.numAuxBuffers = numAuxBuffers;
        this.accumBpp = accumBpp;
        this.accumAlpha = accumAlpha;
        this.stereo = stereo;
        this.floatingPoint = floatingPoint;
    }

    private PixelFormat(PixelFormat other) {
        bpp = other.bpp;
        alpha = other.alpha;
        depth = other.depth;
        stencil = other.stencil;
        samples = other.samples;
        colorSamples = other.colorSamples;
        numAuxBuffers = other.numAuxBuffers;
        accumBpp = other.accumBpp;
        accumAlpha = other.accumAlpha;
        stereo = other.stereo;
        floatingPoint = other.floatingPoint;
        floatingPointPacked = other.floatingPointPacked;
        sRGB = other.sRGB;
    }

    public int getBitsPerPixel() { return bpp; }
    public PixelFormat withBitsPerPixel(int value) { PixelFormat copy = new PixelFormat(this); copy.bpp = value; return copy; }
    public int getAlphaBits() { return alpha; }
    public PixelFormat withAlphaBits(int value) { PixelFormat copy = new PixelFormat(this); copy.alpha = value; return copy; }
    public int getDepthBits() { return depth; }
    public PixelFormat withDepthBits(int value) { PixelFormat copy = new PixelFormat(this); copy.depth = value; return copy; }
    public int getStencilBits() { return stencil; }
    public PixelFormat withStencilBits(int value) { PixelFormat copy = new PixelFormat(this); copy.stencil = value; return copy; }
    public int getSamples() { return samples; }
    public PixelFormat withSamples(int value) { PixelFormat copy = new PixelFormat(this); copy.samples = value; return copy; }
    public PixelFormat withCoverageSamples(int value) {
        PixelFormat copy = new PixelFormat(this);
        copy.colorSamples = value;
        return copy;
    }
    public PixelFormat withCoverageSamples(int value, int coverage) {
        PixelFormat copy = new PixelFormat(this);
        copy.samples = value;
        copy.colorSamples = coverage;
        return copy;
    }
    public int getAuxBuffers() { return numAuxBuffers; }
    public PixelFormat withAuxBuffers(int value) { PixelFormat copy = new PixelFormat(this); copy.numAuxBuffers = value; return copy; }
    public int getAccumulationBitsPerPixel() { return accumBpp; }
    public PixelFormat withAccumulationBitsPerPixel(int value) { PixelFormat copy = new PixelFormat(this); copy.accumBpp = value; return copy; }
    public int getAccumulationAlpha() { return accumAlpha; }
    public PixelFormat withAccumulationAlpha(int value) { PixelFormat copy = new PixelFormat(this); copy.accumAlpha = value; return copy; }
    public boolean isStereo() { return stereo; }
    public PixelFormat withStereo(boolean value) { PixelFormat copy = new PixelFormat(this); copy.stereo = value; return copy; }
    public boolean isFloatingPoint() { return floatingPoint; }
    public PixelFormat withFloatingPoint(boolean value) { PixelFormat copy = new PixelFormat(this); copy.floatingPoint = value; return copy; }
    public PixelFormat withFloatingPointPacked(boolean value) {
        PixelFormat copy = new PixelFormat(this);
        copy.floatingPointPacked = value;
        return copy;
    }
    public boolean isSRGB() { return sRGB; }
    public PixelFormat withSRGB(boolean value) { PixelFormat copy = new PixelFormat(this); copy.sRGB = value; return copy; }
}
