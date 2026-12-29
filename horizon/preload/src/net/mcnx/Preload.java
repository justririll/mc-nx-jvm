package net.mcnx;

import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Method;

public final class Preload {
    public static void main(String[] args) throws Throwable {
        if (args.length < 1) {
            throw new IllegalArgumentException("Missing target main class");
        }
        try {
            System.loadLibrary("glfw");
        } catch (Throwable t) {
            System.err.println("[mcnx] preload glfw failed: " + t);
        }
        String mainClass = args[0];
        String[] forwarded = new String[args.length - 1];
        System.arraycopy(args, 1, forwarded, 0, forwarded.length);
        Class<?> cls = Class.forName(mainClass);
        Method m = cls.getMethod("main", String[].class);
        try {
            m.invoke(null, (Object) forwarded);
        } catch (InvocationTargetException e) {
            Throwable cause = e.getCause();
            throw (cause != null) ? cause : e;
        }
    }
}
