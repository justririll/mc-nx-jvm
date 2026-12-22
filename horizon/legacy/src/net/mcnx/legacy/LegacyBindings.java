package net.mcnx.legacy;

import java.nio.ByteBuffer;
import java.nio.FloatBuffer;
import java.nio.IntBuffer;
import java.nio.ShortBuffer;
import org.lwjgl.LWJGLException;
import org.lwjgl.openal.AL;
import org.lwjgl.openal.AL10;
import org.lwjgl.openal.ALC;
import org.lwjgl.openal.ALC10;
import org.lwjgl.opengl.ARBOcclusionQuery;
import org.lwjgl.opengl.GL11;

public final class LegacyBindings {
    private static long audioDevice;
    private static long audioContext;

    private LegacyBindings() {}

    public static void create() throws LWJGLException {
        if (audioContext != 0) return;
        audioDevice = ALC10.alcOpenDevice((ByteBuffer) null);
        if (audioDevice == 0) throw new LWJGLException("OpenAL device unavailable");
        audioContext = ALC10.alcCreateContext(audioDevice, (IntBuffer) null);
        if (audioContext == 0 || !ALC10.alcMakeContextCurrent(audioContext)) {
            destroy();
            throw new LWJGLException("OpenAL context creation failed");
        }
        AL.createCapabilities(ALC.createCapabilities(audioDevice));
    }

    public static boolean isCreated() { return audioContext != 0; }

    public static void destroy() {
        if (audioContext != 0) {
            ALC10.alcMakeContextCurrent(0);
            AL.setCurrentProcess(null);
            ALC10.alcDestroyContext(audioContext);
            audioContext = 0;
        }
        if (audioDevice != 0) {
            ALC10.alcCloseDevice(audioDevice);
            audioDevice = 0;
        }
    }

    public static void alListener(int param, FloatBuffer value) { AL10.alListenerfv(param, value); }
    public static void alSource(int source, int param, FloatBuffer value) { AL10.alSourcefv(source, param, value); }
    public static void alSourceStop(IntBuffer sources) { AL10.alSourceStopv(sources); }

    public static void glColorPointer(int size, boolean unsigned, int stride, ByteBuffer values) {
        GL11.glColorPointer(size, unsigned ? GL11.GL_UNSIGNED_BYTE : GL11.GL_BYTE, stride, values);
    }
    public static void glFog(int param, FloatBuffer values) { GL11.glFogfv(param, values); }
    public static void glGetFloat(int param, FloatBuffer values) { GL11.glGetFloatv(param, values); }
    public static void glGetInteger(int param, IntBuffer values) { GL11.glGetIntegerv(param, values); }
    public static void glLight(int light, int param, FloatBuffer values) { GL11.glLightfv(light, param, values); }
    public static void glLightModel(int param, FloatBuffer values) { GL11.glLightModelfv(param, values); }
    public static void glMultMatrix(FloatBuffer values) { GL11.glMultMatrixf(values); }
    public static void glNormalPointer(int stride, ByteBuffer values) {
        GL11.glNormalPointer(GL11.GL_BYTE, stride, values);
    }
    public static void glTexCoordPointer(int size, int stride, FloatBuffer values) {
        GL11.glTexCoordPointer(size, GL11.GL_FLOAT, stride, values);
    }
    public static void glTexCoordPointer(int size, int stride, ShortBuffer values) {
        GL11.glTexCoordPointer(size, GL11.GL_SHORT, stride, values);
    }
    public static void glTexGen(int coord, int param, FloatBuffer values) { GL11.glTexGenfv(coord, param, values); }
    public static void glVertexPointer(int size, int stride, FloatBuffer values) {
        GL11.glVertexPointer(size, GL11.GL_FLOAT, stride, values);
    }
    public static void glGetQueryObjectuARB(int id, int param, IntBuffer values) {
        ARBOcclusionQuery.glGetQueryObjectuivARB(id, param, values);
    }

    public static String translateGLErrorString(int error) {
        return switch (error) {
            case 0 -> "No error";
            case GL11.GL_INVALID_ENUM -> "Invalid enum";
            case GL11.GL_INVALID_VALUE -> "Invalid value";
            case GL11.GL_INVALID_OPERATION -> "Invalid operation";
            case GL11.GL_STACK_OVERFLOW -> "Stack overflow";
            case GL11.GL_STACK_UNDERFLOW -> "Stack underflow";
            case GL11.GL_OUT_OF_MEMORY -> "Out of memory";
            default -> "OpenGL error " + error;
        };
    }
}
