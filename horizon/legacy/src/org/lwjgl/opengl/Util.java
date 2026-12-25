package org.lwjgl.opengl;

public final class Util {
    private Util() {}

    public static String translateGLErrorString(int error) {
        return switch (error) {
            case GL11.GL_NO_ERROR -> "No error";
            case GL11.GL_INVALID_ENUM -> "Invalid enum";
            case GL11.GL_INVALID_VALUE -> "Invalid value";
            case GL11.GL_INVALID_OPERATION -> "Invalid operation";
            case GL11.GL_STACK_OVERFLOW -> "Stack overflow";
            case GL11.GL_STACK_UNDERFLOW -> "Stack underflow";
            case GL11.GL_OUT_OF_MEMORY -> "Out of memory";
            case 0x0506 -> "Invalid framebuffer operation";
            default -> "OpenGL error " + error;
        };
    }

    public static void checkGLError() throws OpenGLException {
        int error = GL11.glGetError();
        if (error != GL11.GL_NO_ERROR) throw new OpenGLException(error);
    }
}
