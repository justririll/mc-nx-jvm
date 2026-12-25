package org.lwjgl.opengl;

import java.awt.Canvas;
import java.nio.ByteBuffer;
import java.util.ArrayList;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.concurrent.locks.LockSupport;
import org.lwjgl.LWJGLException;
import org.lwjgl.glfw.Callbacks;
import org.lwjgl.glfw.GLFWImage;
import org.lwjgl.glfw.GLFWVidMode;
import org.lwjgl.input.Keyboard;
import org.lwjgl.input.Mouse;
import org.lwjgl.system.MemoryStack;
import org.lwjgl.system.MemoryUtil;

import static org.lwjgl.glfw.GLFW.*;
import static org.lwjgl.opengl.GL11.*;

public final class Display {
    private static long window;
    private static long nextFrame;
    private static String title = "Minecraft";
    private static DisplayMode mode = new DisplayMode(854, 480);
    private static DisplayMode createdMode = new DisplayMode(854, 480);
    private static boolean created;
    private static boolean resizable = true;
    private static boolean wasResized;
    private static boolean fullscreen;
    private static byte[][] iconPixels = new byte[0][];

    private Display() {}

    public static long window() { return window; }

    public static void create() throws LWJGLException {
        create(new PixelFormat());
    }

    public static void create(PixelFormat format) throws LWJGLException {
        if (window != 0) return;
        if (format == null) format = new PixelFormat();
        if (!glfwInit()) throw new LWJGLException("GLFW initialization failed");
        glfwDefaultWindowHints();
        glfwWindowHint(GLFW_DEPTH_BITS, format.getDepthBits());
        glfwWindowHint(GLFW_STENCIL_BITS, format.getStencilBits());
        glfwWindowHint(GLFW_ALPHA_BITS, format.getAlphaBits());
        glfwWindowHint(GLFW_SAMPLES, format.getSamples());
        glfwWindowHint(GLFW_RESIZABLE, resizable ? GLFW_TRUE : GLFW_FALSE);
        window = glfwCreateWindow(mode.getWidth(), mode.getHeight(), title, 0, 0);
        if (window == 0) {
            glfwTerminate();
            throw new LWJGLException("OpenGL window creation failed");
        }
        createdMode = new DisplayMode(mode.getWidth(), mode.getHeight(), 24, 60);
        glfwMakeContextCurrent(window);
        GL.createCapabilities();
        glfwSetFramebufferSizeCallback(window, (handle, width, height) -> wasResized = true);
        Keyboard.attach(window);
        Mouse.attach(window);
        created = true;
        wasResized = false;
        applyIcons();
    }

    public static void destroy() {
        if (window == 0) {
            created = false;
            return;
        }
        Keyboard.destroy();
        Mouse.destroy();
        Callbacks.glfwFreeCallbacks(window);
        glfwDestroyWindow(window);
        glfwTerminate();
        GL.setCapabilities(null);
        window = 0;
        created = false;
        wasResized = false;
    }

    public static DisplayMode getDisplayMode() {
        if (window == 0) return mode;
        int[] width = new int[1];
        int[] height = new int[1];
        glfwGetFramebufferSize(window, width, height);
        if (width[0] <= 0 || height[0] <= 0) return createdMode;
        return new DisplayMode(width[0], height[0], 24, 60);
    }

    public static DisplayMode getDesktopDisplayMode() {
        if (window != 0) return getDisplayMode();
        if (!glfwInit()) return mode;
        GLFWVidMode desktop = glfwGetVideoMode(glfwGetPrimaryMonitor());
        if (desktop == null) return mode;
        int bpp = desktop.redBits() + desktop.greenBits() + desktop.blueBits();
        return new DisplayMode(desktop.width(), desktop.height(), bpp, desktop.refreshRate());
    }

    public static DisplayMode[] getAvailableDisplayModes() throws LWJGLException {
        if (window == 0 && !glfwInit()) throw new LWJGLException("GLFW initialization failed");
        long monitor = glfwGetPrimaryMonitor();
        if (monitor == 0) throw new LWJGLException("No display monitor available");
        List<DisplayMode> modes = new ArrayList<>();
        GLFWVidMode.Buffer available = glfwGetVideoModes(monitor);
        if (available != null) {
            for (int i = 0; i < available.limit(); i++) {
                GLFWVidMode vid = available.get(i);
                int bpp = vid.redBits() + vid.greenBits() + vid.blueBits();
                modes.add(new DisplayMode(vid.width(), vid.height(), bpp, vid.refreshRate()));
            }
        }
        modes.add(getDesktopDisplayMode());
        return new LinkedHashSet<>(modes).toArray(DisplayMode[]::new);
    }

    public static void setDisplayMode(DisplayMode requested) {
        if (requested == null) throw new NullPointerException("requested");
        if (requested.getWidth() <= 0 || requested.getHeight() <= 0)
            throw new IllegalArgumentException("Display mode dimensions must be positive");
        mode = requested;
        if (window != 0) glfwSetWindowSize(window, mode.getWidth(), mode.getHeight());
    }

    public static void setDisplayModeAndFullscreen(DisplayMode requested) throws LWJGLException {
        setDisplayMode(requested);
        setFullscreen(true);
    }

    public static void setParent(Canvas parent) throws LWJGLException {
        if (parent != null) throw new LWJGLException("AWT window embedding is unavailable");
    }

    public static Canvas getParent() { return null; }

    // Horizon's native window already covers the display; keep the requested state observable.
    public static void setFullscreen(boolean value) {
        fullscreen = value;
    }

    public static boolean isFullscreen() { return fullscreen; }
    public static boolean isActive() { return window != 0 && glfwGetWindowAttrib(window, GLFW_FOCUSED) != 0; }
    public static boolean isCloseRequested() { return window != 0 && glfwWindowShouldClose(window); }
    public static boolean isCreated() { return true == (window != 0); }
    public static boolean isVisible() { return window != 0 && glfwGetWindowAttrib(window, GLFW_VISIBLE) != 0; }

    public static void setTitle(String value) {
        title = value == null ? "" : value;
        if (window != 0) glfwSetWindowTitle(window, title);
    }

    public static String getTitle() { return title; }

    public static void setVSyncEnabled(boolean enabled) { glfwSwapInterval(enabled ? 1 : 0); }
    public static void setSwapInterval(int interval) { glfwSwapInterval(interval); }
    public static void swapBuffers() { glfwSwapBuffers(window); }

    public static void update() {
        swapBuffers();
        glfwPollEvents();
    }

    public static void update(boolean processMessages) {
        if (processMessages) update();
        else swapBuffers();
    }

    public static void processMessages() { glfwPollEvents(); }

    public static void sync(int fps) {
        if (fps <= 0) return;
        long now = System.nanoTime();
        long interval = 1_000_000_000L / fps;
        long delay = nextFrame - now;
        if (delay > 0) LockSupport.parkNanos(delay);
        nextFrame = Math.max(nextFrame + interval, now + interval);
    }

    public static int getWidth() {
        return getDisplayMode().getWidth();
    }

    public static int getHeight() {
        return getDisplayMode().getHeight();
    }

    public static void setResizable(boolean value) {
        resizable = value;
        if (window != 0) glfwSetWindowAttrib(window, GLFW_RESIZABLE, value ? GLFW_TRUE : GLFW_FALSE);
    }

    public static boolean isResizable() { return resizable; }

    public static boolean wasResized() {
        boolean value = wasResized;
        wasResized = false;
        return value;
    }

    public static int setIcon(ByteBuffer[] icons) {
        if (icons == null) throw new NullPointerException("icons");
        byte[][] copy = new byte[icons.length][];
        for (int i = 0; i < icons.length; i++) {
            ByteBuffer icon = icons[i];
            if (icon == null) throw new NullPointerException("icons[" + i + "]");
            ByteBuffer dup = icon.duplicate();
            byte[] data = new byte[dup.remaining()];
            dup.get(data);
            copy[i] = data;
        }
        iconPixels = copy;
        applyIcons();
        return copy.length;
    }

    private static void applyIcons() {
        if (window == 0 || iconPixels.length == 0) return;
        List<byte[]> valid = new ArrayList<>();
        List<Integer> sides = new ArrayList<>();
        for (byte[] pixels : iconPixels) {
            if (pixels.length == 0 || pixels.length % 4 != 0) continue;
            int pixelCount = pixels.length / 4;
            int side = (int) Math.round(Math.sqrt(pixelCount));
            if (side <= 0 || side * side != pixelCount) continue;
            valid.add(pixels);
            sides.add(side);
        }
        if (valid.isEmpty()) return;
        try (MemoryStack stack = MemoryStack.stackPush()) {
            GLFWImage.Buffer images = GLFWImage.malloc(valid.size(), stack);
            ByteBuffer[] nativePixels = new ByteBuffer[valid.size()];
            try {
                for (int i = 0; i < valid.size(); i++) {
                    ByteBuffer nativePixelsForIcon = MemoryUtil.memAlloc(valid.get(i).length);
                    nativePixelsForIcon.put(valid.get(i)).flip();
                    nativePixels[i] = nativePixelsForIcon;
                    images.position(i);
                    images.width(sides.get(i));
                    images.height(sides.get(i));
                    images.pixels(nativePixelsForIcon);
                }
                glfwSetWindowIcon(window, images);
            } finally {
                for (ByteBuffer nativePixelsForIcon : nativePixels) {
                    if (nativePixelsForIcon != null) MemoryUtil.memFree(nativePixelsForIcon);
                }
            }
        }
    }

    public static int getX() { int[] value = new int[1]; if (window != 0) glfwGetWindowPos(window, value, new int[1]); return value[0]; }
    public static int getY() { int[] value = new int[1]; if (window != 0) glfwGetWindowPos(window, new int[1], value); return value[0]; }
    public static void setLocation(int x, int y) { if (window != 0) glfwSetWindowPos(window, x, y); }
    public static String getAdapter() { return GL11.glGetString(GL_RENDERER); }
    public static String getVersion() { return GL11.glGetString(GL_VERSION); }

    public static boolean isCurrent() { return window != 0 && glfwGetCurrentContext() == window; }
    public static void makeCurrent() throws LWJGLException {
        if (window == 0) throw new LWJGLException("Display not created");
        glfwMakeContextCurrent(window);
    }
    public static void releaseContext() throws LWJGLException {
        if (window == 0) throw new LWJGLException("Display not created");
        glfwMakeContextCurrent(0);
    }
}
