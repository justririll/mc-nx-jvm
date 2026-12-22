package org.lwjgl.opengl;

public final class GLContext {
    private static GLCapabilities source;
    private static ContextCapabilities legacy;

    private GLContext() {}

    public static ContextCapabilities getCapabilities() {
        GLCapabilities current = GL.getCapabilities();
        if (current != source) {
            legacy = new ContextCapabilities(current);
            source = current;
        }
        return legacy;
    }
}
