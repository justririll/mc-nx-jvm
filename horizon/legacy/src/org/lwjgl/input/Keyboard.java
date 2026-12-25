package org.lwjgl.input;

import java.util.ArrayDeque;
import java.util.Arrays;
import org.lwjgl.LWJGLException;
import org.lwjgl.opengl.Display;

import static org.lwjgl.glfw.GLFW.*;

public final class Keyboard {
    public static final int EVENT_SIZE = 18;
    public static final int CHAR_NONE = 0;
    public static final int KEY_NONE = 0;

    private record Event(int key, char character, boolean down, boolean repeat, long nanos) {}
    private static final ArrayDeque<Event> events = new ArrayDeque<>();
    private static final boolean[] pressed = new boolean[256];
    private static final int[] keys = new int[GLFW_KEY_LAST + 1];
    private static final String[] names = new String[256];
    private static Event current;
    private static long attachedWindow;
    private static boolean created;
    private static boolean repeatEvents;

    static {
        int[] letters = {30, 48, 46, 32, 18, 33, 34, 35, 23, 36, 37, 38, 50, 49, 24, 25, 16, 19, 31, 20, 22, 47, 17, 45, 21, 44};
        for (int i = 0; i < letters.length; i++) bind(GLFW_KEY_A + i, letters[i], String.valueOf((char)('A' + i)));
        for (int i = 0; i < 10; i++) bind(GLFW_KEY_0 + i, i == 0 ? 11 : i + 1, String.valueOf(i));
        for (int i = 0; i < 12; i++) bind(GLFW_KEY_F1 + i, i < 10 ? 59 + i : 87 + i - 10, "F" + (i + 1));
        bind(GLFW_KEY_ESCAPE, 1, "ESCAPE");
        bind(GLFW_KEY_MINUS, 12, "MINUS");
        bind(GLFW_KEY_EQUAL, 13, "EQUALS");
        bind(GLFW_KEY_BACKSPACE, 14, "BACK");
        bind(GLFW_KEY_TAB, 15, "TAB");
        bind(GLFW_KEY_LEFT_BRACKET, 26, "LBRACKET");
        bind(GLFW_KEY_RIGHT_BRACKET, 27, "RBRACKET");
        bind(GLFW_KEY_ENTER, 28, "RETURN");
        bind(GLFW_KEY_LEFT_CONTROL, 29, "LCONTROL");
        bind(GLFW_KEY_SEMICOLON, 39, "SEMICOLON");
        bind(GLFW_KEY_APOSTROPHE, 40, "APOSTROPHE");
        bind(GLFW_KEY_GRAVE_ACCENT, 41, "GRAVE");
        bind(GLFW_KEY_LEFT_SHIFT, 42, "LSHIFT");
        bind(GLFW_KEY_BACKSLASH, 43, "BACKSLASH");
        bind(GLFW_KEY_COMMA, 51, "COMMA");
        bind(GLFW_KEY_PERIOD, 52, "PERIOD");
        bind(GLFW_KEY_SLASH, 53, "SLASH");
        bind(GLFW_KEY_RIGHT_SHIFT, 54, "RSHIFT");
        bind(GLFW_KEY_LEFT_ALT, 56, "LMENU");
        bind(GLFW_KEY_SPACE, 57, "SPACE");
        bind(GLFW_KEY_RIGHT_CONTROL, 157, "RCONTROL");
        bind(GLFW_KEY_RIGHT_ALT, 184, "RMENU");
        bind(GLFW_KEY_HOME, 199, "HOME");
        bind(GLFW_KEY_UP, 200, "UP");
        bind(GLFW_KEY_PAGE_UP, 201, "PRIOR");
        bind(GLFW_KEY_LEFT, 203, "LEFT");
        bind(GLFW_KEY_RIGHT, 205, "RIGHT");
        bind(GLFW_KEY_END, 207, "END");
        bind(GLFW_KEY_DOWN, 208, "DOWN");
        bind(GLFW_KEY_PAGE_DOWN, 209, "NEXT");
        bind(GLFW_KEY_INSERT, 210, "INSERT");
        bind(GLFW_KEY_DELETE, 211, "DELETE");
    }

    private Keyboard() {}

    private static void bind(int glfw, int legacy, String name) {
        keys[glfw] = legacy;
        names[legacy] = name;
    }

    public static void attach(long window) {
        if (window == 0 || attachedWindow == window) return;
        attachedWindow = window;
        created = true;
        glfwSetKeyCallback(window, (handle, key, scancode, action, mods) -> {
            int legacy = key >= 0 && key < keys.length ? keys[key] : 0;
            if (legacy == 0) return;
            boolean repeat = action == GLFW_REPEAT;
            if (repeat && !repeatEvents) return;
            boolean down = action != GLFW_RELEASE;
            pressed[legacy] = down;
            events.add(new Event(legacy, '\0', down, repeat, System.nanoTime()));
        });
        glfwSetCharCallback(window, (handle, codepoint) -> {
            if (codepoint > Character.MAX_VALUE) return;
            Event key = events.peekLast();
            if (key != null && key.down() && key.character() == '\0') {
                events.removeLast();
                events.add(new Event(key.key(), (char) codepoint, true, key.repeat(), key.nanos()));
            } else {
                events.add(new Event(0, (char) codepoint, true, false, System.nanoTime()));
            }
        });
    }

    public static void create() throws LWJGLException {
        if (created) return;
        long window = Display.window();
        if (window != 0) attach(window);
        else created = true;
    }

    public static boolean isCreated() { return created; }

    public static void destroy() {
        created = false;
        attachedWindow = 0;
        events.clear();
        current = null;
        Arrays.fill(pressed, false);
    }

    public static void poll() {
        if (Display.window() != 0) glfwPollEvents();
    }

    public static void enableRepeatEvents(boolean enabled) { repeatEvents = enabled; }
    public static boolean areRepeatEventsEnabled() { return repeatEvents; }
    public static int getNumKeyboardEvents() { return events.size(); }
    public static int getKeyCount() { return 256; }

    public static boolean next() {
        current = events.poll();
        return current != null;
    }

    public static int getEventKey() { return current == null ? 0 : current.key(); }
    public static char getEventCharacter() { return current == null ? '\0' : current.character(); }
    public static boolean getEventKeyState() { return current != null && current.down(); }
    public static long getEventNanoseconds() { return current == null ? 0L : current.nanos(); }
    public static boolean isRepeatEvent() { return current != null && current.repeat(); }

    public static boolean isKeyDown(int key) { return key > 0 && key < pressed.length && pressed[key]; }

    public static String getKeyName(int key) {
        return key >= 0 && key < names.length && names[key] != null ? names[key] : "NONE";
    }

    public static synchronized int getKeyIndex(String keyName) {
        if (keyName != null) {
            for (int i = 0; i < names.length; i++) if (keyName.equals(names[i])) return i;
        }
        return 0;
    }
}
