package org.lwjgl.input;

import java.util.ArrayDeque;
import org.lwjgl.LWJGLException;
import org.lwjgl.opengl.Display;
import org.lwjgl.system.MemoryStack;
import org.lwjgl.system.MemoryUtil;
import org.lwjgl.glfw.GLFWImage;

import static org.lwjgl.glfw.GLFW.*;

public final class Mouse {
    public static final int EVENT_SIZE = 22;

    private record Event(int x, int y, int button, boolean down, int wheel, int dx, int dy, long nanos) {}
    private static final ArrayDeque<Event> events = new ArrayDeque<>();
    private static Event current;
    private static int height, x, y, dx, dy, wheel;
    private static long attachedWindow;
    private static boolean created;
    private static boolean grabbed;
    private static Cursor nativeCursor;
    private static long cursorHandle;

    private Mouse() {}

    public static void create() throws LWJGLException {
        if (created) return;
        long window = Display.window();
        if (window != 0) attach(window);
        else created = true;
    }

    public static boolean isCreated() { return created; }

    public static void attach(long window) {
        if (window == 0 || attachedWindow == window) return;
        attachedWindow = window;
        created = true;
        height = Display.getDisplayMode().getHeight();
        double[] initialX = new double[1], initialY = new double[1];
        glfwGetCursorPos(window, initialX, initialY);
        x = (int) initialX[0];
        y = height - 1 - (int) initialY[0];
        dx = dy = wheel = 0;
        glfwSetCursorPosCallback(window, (handle, nx, ny) -> {
            int oldX = x, oldY = y;
            x = (int) nx;
            y = height - 1 - (int) ny;
            int stepX = x - oldX;
            int stepY = y - oldY;
            dx += stepX;
            dy += stepY;
            if (!grabbed) events.add(new Event(x, y, -1, false, 0, stepX, stepY, System.nanoTime()));
        });
        glfwSetMouseButtonCallback(window, (handle, button, action, mods) ->
                events.add(new Event(x, y, button, action == GLFW_PRESS, 0, 0, 0, System.nanoTime())));
        glfwSetScrollCallback(window, (handle, horizontal, vertical) -> {
            int delta = (int) Math.round(vertical * 120);
            wheel += delta;
            events.add(new Event(x, y, -1, false, delta, 0, 0, System.nanoTime()));
        });
    }

    public static void destroy() {
        created = false;
        attachedWindow = 0;
        events.clear();
        current = null;
        x = y = dx = dy = wheel = 0;
        grabbed = false;
        nativeCursor = null;
        destroyCursorHandle();
    }

    public static void poll() {
        if (Display.window() != 0) glfwPollEvents();
    }

    public static boolean next() {
        current = events.poll();
        return current != null;
    }

    private static int evX() { return current == null ? 0 : current.x(); }
    private static int evY() { return current == null ? 0 : current.y(); }

    public static int getEventX() { return evX(); }
    public static int getEventY() { return evY(); }
    public static int getEventButton() { return current == null ? -1 : current.button(); }
    public static boolean getEventButtonState() { return current != null && current.down(); }
    public static int getEventDWheel() { return current == null ? 0 : current.wheel(); }
    public static int getEventDX() { return current == null ? 0 : current.dx(); }
    public static int getEventDY() { return current == null ? 0 : current.dy(); }
    public static long getEventNanoseconds() { return current == null ? 0L : current.nanos(); }

    public static int getX() { return x; }
    public static int getY() { return y; }
    public static int getDX() { int value = dx; dx = 0; return value; }
    public static int getDY() { int value = dy; dy = 0; return value; }
    public static int getDWheel() { int value = wheel; wheel = 0; return value; }

    public static boolean isButtonDown(int button) {
        return Display.window() != 0 && glfwGetMouseButton(Display.window(), button) == GLFW_PRESS;
    }

    public static boolean isGrabbed() { return grabbed; }

    public static boolean isInsideWindow() {
        long window = Display.window();
        if (window == 0) return false;
        int[] width = new int[1], windowHeight = new int[1];
        glfwGetWindowSize(window, width, windowHeight);
        return x >= 0 && y >= 0 && x < width[0] && y < windowHeight[0];
    }

    public static void setCursorPosition(int nx, int ny) {
        x = nx;
        y = ny;
        if (Display.window() != 0) glfwSetCursorPos(Display.window(), nx, height - 1 - ny);
    }

    public static void setGrabbed(boolean capture) {
        grabbed = capture;
        long window = Display.window();
        if (window != 0) glfwSetInputMode(window, GLFW_CURSOR, capture ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
        dx = dy = 0;
    }

    public static Cursor getNativeCursor() { return nativeCursor; }

    private static void destroyCursorHandle() {
        if (cursorHandle != 0) {
            glfwDestroyCursor(cursorHandle);
            cursorHandle = 0;
        }
    }

    public static Cursor setNativeCursor(Cursor cursor) throws LWJGLException {
        if (cursor != null && cursor.isDestroyed()) throw new LWJGLException("Cursor has been destroyed");
        Cursor previous = nativeCursor;
        nativeCursor = cursor;
        destroyCursorHandle();
        long window = Display.window();
        if (window == 0) return previous;
        if (cursor == null) {
            glfwSetCursor(window, 0);
            return previous;
        }
        int[] rgba = cursor.firstFrameRGBA();
        int sideWidth = cursor.getWidth();
        int sideHeight = cursor.getHeight();
        try (MemoryStack stack = MemoryStack.stackPush()) {
            GLFWImage image = GLFWImage.malloc(stack);
            java.nio.ByteBuffer pixels = MemoryUtil.memAlloc(rgba.length);
            try {
                for (int value : rgba) pixels.putInt(Integer.reverseBytes(value));
                pixels.flip();
                try {
                    image.width(sideWidth).height(sideHeight).pixels(pixels);
                    cursorHandle = glfwCreateCursor(image, cursor.getHotSpotX(), cursor.getHotSpotY());
                } catch (RuntimeException e) {
                    throw new LWJGLException("Cursor creation failed", e);
                }
            } finally {
                MemoryUtil.memFree(pixels);
            }
        }
        if (cursorHandle != 0) glfwSetCursor(window, cursorHandle);
        return previous;
    }

    public static void updateCursor() {
        long window = Display.window();
        if (window != 0) glfwSetCursor(window, cursorHandle != 0 ? cursorHandle : 0);
    }
}
