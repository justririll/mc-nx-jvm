package org.lwjgl.opengl;

import java.nio.Buffer;
import java.nio.ByteBuffer;
import java.nio.FloatBuffer;
import java.nio.IntBuffer;
import java.nio.ShortBuffer;
import mcnx.test.Recorder;

/** Host-only recording stand-in for the LWJGL 3 GL11 functions reached through LegacyBindings. */
public final class GL11 {
    public static final int GL_NO_ERROR = 0;
    public static final int GL_INVALID_ENUM = 1280;
    public static final int GL_INVALID_VALUE = 1281;
    public static final int GL_INVALID_OPERATION = 1282;
    public static final int GL_STACK_OVERFLOW = 1283;
    public static final int GL_STACK_UNDERFLOW = 1284;
    public static final int GL_OUT_OF_MEMORY = 1285;
    public static final int GL_BYTE = 5120;
    public static final int GL_UNSIGNED_BYTE = 5121;
    public static final int GL_SHORT = 5122;
    public static final int GL_FLOAT = 5126;

    public static int nextError;

    private GL11() {}

    private static String buf(Buffer buffer) {
        return buffer == null ? "null" : buffer.getClass().getSimpleName() + ":" + buffer.remaining();
    }

    public static void glColorPointer(int size, int type, int stride, ByteBuffer values) {
        Recorder.add("glColorPointer:" + size + ":" + type + ":" + stride + ":" + buf(values));
    }

    public static void glColorPointer(int size, int type, int stride, FloatBuffer values) {
        Recorder.add("glColorPointer:" + size + ":" + type + ":" + stride + ":" + buf(values));
    }

    public static void glFogfv(int param, FloatBuffer values) {
        Recorder.add("glFogfv:" + param + ":" + buf(values));
    }

    public static void glGetFloatv(int param, FloatBuffer values) {
        Recorder.add("glGetFloatv:" + param + ":" + buf(values));
    }

    public static void glGetIntegerv(int param, IntBuffer values) {
        Recorder.add("glGetIntegerv:" + param + ":" + buf(values));
    }

    public static void glLightfv(int light, int param, FloatBuffer values) {
        Recorder.add("glLightfv:" + light + ":" + param + ":" + buf(values));
    }

    public static void glLightModelfv(int param, FloatBuffer values) {
        Recorder.add("glLightModelfv:" + param + ":" + buf(values));
    }

    public static void glMultMatrixf(FloatBuffer values) {
        Recorder.add("glMultMatrixf:" + buf(values));
    }

    public static void glNormalPointer(int type, int stride, ByteBuffer values) {
        Recorder.add("glNormalPointer:" + type + ":" + stride + ":" + buf(values));
    }

    public static void glTexCoordPointer(int size, int type, int stride, FloatBuffer values) {
        Recorder.add("glTexCoordPointer:" + size + ":" + type + ":" + stride + ":" + buf(values));
    }

    public static void glTexCoordPointer(int size, int type, int stride, ShortBuffer values) {
        Recorder.add("glTexCoordPointer:" + size + ":" + type + ":" + stride + ":" + buf(values));
    }

    public static void glTexEnvfv(int target, int param, FloatBuffer values) {
        Recorder.add("glTexEnvfv:" + target + ":" + param + ":" + buf(values));
    }

    public static void glTexGenfv(int coord, int param, FloatBuffer values) {
        Recorder.add("glTexGenfv:" + coord + ":" + param + ":" + buf(values));
    }

    public static void glVertexPointer(int size, int type, int stride, FloatBuffer values) {
        Recorder.add("glVertexPointer:" + size + ":" + type + ":" + stride + ":" + buf(values));
    }

    public static int glGetError() {
        Recorder.add("glGetError");
        return nextError;
    }
}
