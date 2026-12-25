package org.lwjgl.input;

import org.lwjgl.LWJGLException;

/**
 * Legacy controller enumeration entry. The Switch bridge does not attach JInput controllers here;
 * the launcher's native input path handles gamepads. This class therefore truthfully reports zero
 * legacy JInput controllers instead of fabricating devices.
 */
public class Controllers {
    private static boolean created;

    public Controllers() {}

    public static void create() throws LWJGLException {
        created = true;
    }

    public static Controller getController(int index) {
        checkCreated();
        throw new IndexOutOfBoundsException("No legacy controllers are available (index " + index + ")");
    }

    public static int getControllerCount() {
        checkCreated();
        return 0;
    }

    public static void poll() {
        checkCreated();
    }

    public static void clearEvents() {
        checkCreated();
    }

    public static boolean next() {
        checkCreated();
        return false;
    }

    public static boolean isCreated() { return created; }

    public static void destroy() { created = false; }

    private static void checkCreated() {
        if (!created) throw new IllegalStateException("Controllers have not been created");
    }

    public static Controller getEventSource() {
        checkCreated();
        throw new IllegalStateException("No legacy controller event is available");
    }

    public static int getEventControlIndex() {
        checkCreated();
        throw new IllegalStateException("No legacy controller event is available");
    }

    public static boolean isEventButton() {
        checkCreated();
        throw new IllegalStateException("No legacy controller event is available");
    }

    public static boolean isEventAxis() {
        checkCreated();
        throw new IllegalStateException("No legacy controller event is available");
    }

    public static boolean isEventXAxis() {
        checkCreated();
        throw new IllegalStateException("No legacy controller event is available");
    }

    public static boolean isEventYAxis() {
        checkCreated();
        throw new IllegalStateException("No legacy controller event is available");
    }

    public static boolean isEventPovX() {
        checkCreated();
        throw new IllegalStateException("No legacy controller event is available");
    }

    public static boolean isEventPovY() {
        checkCreated();
        throw new IllegalStateException("No legacy controller event is available");
    }

    public static long getEventNanoseconds() {
        checkCreated();
        throw new IllegalStateException("No legacy controller event is available");
    }
}
