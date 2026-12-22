package org.lwjgl.input;

import java.util.ArrayDeque;
import org.lwjgl.opengl.Display;

import static org.lwjgl.glfw.GLFW.*;

public final class Mouse {
    private record Event(int x, int y, int button, boolean down, int wheel) {}
    private static final ArrayDeque<Event> events = new ArrayDeque<>();
    private static Event current;
    private static int height, x, y, dx, dy;
    private static boolean grabbed;

    private Mouse() {}

    public static void attach(long window) {
        height = Display.getDisplayMode().getHeight();
        double[] initialX = new double[1], initialY = new double[1];
        glfwGetCursorPos(window, initialX, initialY);
        x = (int) initialX[0];
        y = height - 1 - (int) initialY[0];
        glfwSetCursorPosCallback(window, (handle, nx, ny) -> {
            int oldX = x, oldY = y;
            x = (int) nx;
            y = height - 1 - (int) ny;
            dx += x - oldX;
            dy += y - oldY;
            if (!grabbed) events.add(new Event(x, y, -1, false, 0));
        });
        glfwSetMouseButtonCallback(window, (handle, button, action, mods) ->
                events.add(new Event(x, y, button, action == GLFW_PRESS, 0)));
        glfwSetScrollCallback(window, (handle, horizontal, vertical) ->
                events.add(new Event(x, y, -1, false, (int) Math.round(vertical * 120))));
    }

    public static void create() {}
    public static void destroy() { events.clear(); }
    public static boolean next() { return (current = events.poll()) != null; }
    public static int getEventX() { return current.x(); }
    public static int getEventY() { return current.y(); }
    public static int getEventButton() { return current.button(); }
    public static boolean getEventButtonState() { return current.down(); }
    public static int getEventDWheel() { return current.wheel(); }
    public static int getX() { return x; }
    public static int getY() { return y; }
    public static int getDX() { int value = dx; dx = 0; return value; }
    public static int getDY() { int value = dy; dy = 0; return value; }
    public static boolean isButtonDown(int button) { return glfwGetMouseButton(Display.window(), button) == GLFW_PRESS; }

    public static void setCursorPosition(int nx, int ny) {
        x = nx;
        y = ny;
        glfwSetCursorPos(Display.window(), nx, height - 1 - ny);
    }

    public static void setGrabbed(boolean capture) {
        grabbed = capture;
        glfwSetInputMode(Display.window(), GLFW_CURSOR, capture ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
        dx = dy = 0;
    }
}
