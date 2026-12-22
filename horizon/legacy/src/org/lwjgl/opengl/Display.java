package org.lwjgl.opengl;

import java.awt.Canvas;
import java.util.concurrent.locks.LockSupport;
import org.lwjgl.LWJGLException;
import org.lwjgl.glfw.Callbacks;
import org.lwjgl.glfw.GLFWVidMode;
import org.lwjgl.input.Keyboard;
import org.lwjgl.input.Mouse;

import static org.lwjgl.glfw.GLFW.*;

public final class Display {
    private static long window;
    private static long nextFrame;
    private static String title = "Minecraft";
    private static DisplayMode mode = new DisplayMode(854, 480);

    private Display() {}

    public static long window() { return window; }

    public static void create() throws LWJGLException {
        create(new PixelFormat());
    }

    public static void create(PixelFormat format) throws LWJGLException {
        if (window != 0) return;
        if (!glfwInit()) throw new LWJGLException("GLFW initialization failed");
        glfwWindowHint(GLFW_DEPTH_BITS, format.depthBits);
        window = glfwCreateWindow(mode.getWidth(), mode.getHeight(), title, 0, 0);
        if (window == 0) {
            glfwTerminate();
            throw new LWJGLException("OpenGL window creation failed");
        }
        glfwMakeContextCurrent(window);
        GL.createCapabilities();
        Keyboard.attach(window);
        Mouse.attach(window);
    }

    public static void destroy() {
        if (window == 0) return;
        Callbacks.glfwFreeCallbacks(window);
        glfwDestroyWindow(window);
        glfwTerminate();
        GL.setCapabilities(null);
        window = 0;
    }

    public static DisplayMode getDisplayMode() {
        if (window == 0) return mode;
        int[] width = new int[1];
        int[] height = new int[1];
        glfwGetFramebufferSize(window, width, height);
        return new DisplayMode(width[0], height[0], 60);
    }

    public static DisplayMode getDesktopDisplayMode() {
        if (window != 0) return getDisplayMode();
        if (!glfwInit()) return mode;
        GLFWVidMode desktop = glfwGetVideoMode(glfwGetPrimaryMonitor());
        return desktop == null ? mode : new DisplayMode(desktop.width(), desktop.height(), desktop.refreshRate());
    }

    public static void setDisplayMode(DisplayMode requested) {
        mode = requested;
        if (window != 0) glfwSetWindowSize(window, mode.getWidth(), mode.getHeight());
    }

    public static void setParent(Canvas parent) throws LWJGLException {
        if (parent != null) throw new LWJGLException("AWT window embedding is unavailable");
    }

    // Horizon's native window already covers the display.
    public static void setFullscreen(boolean fullscreen) {}
    public static boolean isActive() { return window != 0 && glfwGetWindowAttrib(window, GLFW_FOCUSED) != 0; }
    public static boolean isCloseRequested() { return window != 0 && glfwWindowShouldClose(window); }

    public static void setTitle(String value) {
        title = value;
        if (window != 0) glfwSetWindowTitle(window, title);
    }

    public static void setVSyncEnabled(boolean enabled) { glfwSwapInterval(enabled ? 1 : 0); }
    public static void swapBuffers() { glfwSwapBuffers(window); }

    public static void update() {
        swapBuffers();
        glfwPollEvents();
    }

    public static void sync(int fps) {
        if (fps <= 0) return;
        long now = System.nanoTime();
        long interval = 1_000_000_000L / fps;
        long delay = nextFrame - now;
        if (delay > 0) LockSupport.parkNanos(delay);
        nextFrame = Math.max(nextFrame + interval, now + interval);
    }
}
