package net.mcnx.legacy;

import java.nio.ByteBuffer;
import java.nio.FloatBuffer;
import java.nio.IntBuffer;
import java.nio.ShortBuffer;
import java.nio.charset.StandardCharsets;
import org.lwjgl.LWJGLException;
import org.lwjgl.openal.AL;
import org.lwjgl.openal.AL10;
import org.lwjgl.openal.ALC;
import org.lwjgl.openal.ALC10;
import org.lwjgl.opengl.ARBOcclusionQuery;
import org.lwjgl.opengl.ARBShaderObjects;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL20;

/**
 * Adapter for the descriptor differences between the fixed-function LWJGL 2 API used by old
 * Minecraft clients and the explicit-target LWJGL 3 bindings used by the Switch runtime.
 *
 * The client classes are rewritten by {@link Launch} so every call that only differs by an
 * implicit type/parameter (or a Buffer suffix) lands on the matching real LWJGL 3 call here.
 */
public final class LegacyBindings {
    private static long audioDevice;
    private static long audioContext;

    private LegacyBindings() {}

    private static String shaderSource(ByteBuffer source) {
        if (source == null) throw new NullPointerException("source");
        ByteBuffer dup = source.duplicate();
        int remaining = dup.remaining();
        byte[] bytes = new byte[remaining];
        dup.get(bytes);
        int length = bytes.length;
        for (int i = 0; i < length; i++) {
            if (bytes[i] == 0) {
                length = i;
                break;
            }
        }
        return new String(bytes, 0, length, StandardCharsets.UTF_8);
    }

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
    public static void glColorPointer(int size, int stride, FloatBuffer values) {
        GL11.glColorPointer(size, GL11.GL_FLOAT, stride, values);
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
    public static void glTexEnv(int target, int param, FloatBuffer values) { GL11.glTexEnvfv(target, param, values); }
    public static void glTexGen(int coord, int param, FloatBuffer values) { GL11.glTexGenfv(coord, param, values); }
    public static void glVertexPointer(int size, int stride, FloatBuffer values) {
        GL11.glVertexPointer(size, GL11.GL_FLOAT, stride, values);
    }

    public static void glGetQueryObjectuARB(int id, int param, IntBuffer values) {
        ARBOcclusionQuery.glGetQueryObjectuivARB(id, param, values);
    }

    public static void glShaderSource(int shader, ByteBuffer source) {
        GL20.glShaderSource(shader, shaderSource(source));
    }
    public static void glUniform1(int location, FloatBuffer values) { GL20.glUniform1fv(location, values); }
    public static void glUniform1(int location, IntBuffer values) { GL20.glUniform1iv(location, values); }
    public static void glUniform2(int location, FloatBuffer values) { GL20.glUniform2fv(location, values); }
    public static void glUniform2(int location, IntBuffer values) { GL20.glUniform2iv(location, values); }
    public static void glUniform3(int location, FloatBuffer values) { GL20.glUniform3fv(location, values); }
    public static void glUniform3(int location, IntBuffer values) { GL20.glUniform3iv(location, values); }
    public static void glUniform4(int location, FloatBuffer values) { GL20.glUniform4fv(location, values); }
    public static void glUniform4(int location, IntBuffer values) { GL20.glUniform4iv(location, values); }
    public static void glUniformMatrix2(int location, boolean transpose, FloatBuffer values) {
        GL20.glUniformMatrix2fv(location, transpose, values);
    }
    public static void glUniformMatrix3(int location, boolean transpose, FloatBuffer values) {
        GL20.glUniformMatrix3fv(location, transpose, values);
    }
    public static void glUniformMatrix4(int location, boolean transpose, FloatBuffer values) {
        GL20.glUniformMatrix4fv(location, transpose, values);
    }

    public static void glShaderSourceARB(int shader, ByteBuffer source) {
        ARBShaderObjects.glShaderSourceARB(shader, shaderSource(source));
    }
    public static void glUniform1ARB(int location, FloatBuffer values) { ARBShaderObjects.glUniform1fvARB(location, values); }
    public static void glUniform1ARB(int location, IntBuffer values) { ARBShaderObjects.glUniform1ivARB(location, values); }
    public static void glUniform2ARB(int location, FloatBuffer values) { ARBShaderObjects.glUniform2fvARB(location, values); }
    public static void glUniform2ARB(int location, IntBuffer values) { ARBShaderObjects.glUniform2ivARB(location, values); }
    public static void glUniform3ARB(int location, FloatBuffer values) { ARBShaderObjects.glUniform3fvARB(location, values); }
    public static void glUniform3ARB(int location, IntBuffer values) { ARBShaderObjects.glUniform3ivARB(location, values); }
    public static void glUniform4ARB(int location, FloatBuffer values) { ARBShaderObjects.glUniform4fvARB(location, values); }
    public static void glUniform4ARB(int location, IntBuffer values) { ARBShaderObjects.glUniform4ivARB(location, values); }
    public static void glUniformMatrix2ARB(int location, boolean transpose, FloatBuffer values) {
        ARBShaderObjects.glUniformMatrix2fvARB(location, transpose, values);
    }
    public static void glUniformMatrix3ARB(int location, boolean transpose, FloatBuffer values) {
        ARBShaderObjects.glUniformMatrix3fvARB(location, transpose, values);
    }
    public static void glUniformMatrix4ARB(int location, boolean transpose, FloatBuffer values) {
        ARBShaderObjects.glUniformMatrix4fvARB(location, transpose, values);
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
