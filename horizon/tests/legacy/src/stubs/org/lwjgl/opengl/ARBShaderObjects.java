package org.lwjgl.opengl;

import java.nio.Buffer;
import java.nio.FloatBuffer;
import java.nio.IntBuffer;
import mcnx.test.Recorder;

/** Host-only recording stand-in for the LWJGL 3 ARB shader functions reached through LegacyBindings. */
public final class ARBShaderObjects {
    private ARBShaderObjects() {}

    private static String buf(Buffer b) {
        return b == null ? "null" : b.getClass().getSimpleName() + ":" + b.remaining();
    }

    public static void glShaderSourceARB(int shader, CharSequence source) {
        Recorder.add("ARB.glShaderSourceARB:" + shader + ":" + source);
    }

    public static void glUniform1fvARB(int location, FloatBuffer values) { Recorder.add("ARB.glUniform1fvARB:" + location + ":" + buf(values)); }
    public static void glUniform1ivARB(int location, IntBuffer values) { Recorder.add("ARB.glUniform1ivARB:" + location + ":" + buf(values)); }
    public static void glUniform2fvARB(int location, FloatBuffer values) { Recorder.add("ARB.glUniform2fvARB:" + location + ":" + buf(values)); }
    public static void glUniform2ivARB(int location, IntBuffer values) { Recorder.add("ARB.glUniform2ivARB:" + location + ":" + buf(values)); }
    public static void glUniform3fvARB(int location, FloatBuffer values) { Recorder.add("ARB.glUniform3fvARB:" + location + ":" + buf(values)); }
    public static void glUniform3ivARB(int location, IntBuffer values) { Recorder.add("ARB.glUniform3ivARB:" + location + ":" + buf(values)); }
    public static void glUniform4fvARB(int location, FloatBuffer values) { Recorder.add("ARB.glUniform4fvARB:" + location + ":" + buf(values)); }
    public static void glUniform4ivARB(int location, IntBuffer values) { Recorder.add("ARB.glUniform4ivARB:" + location + ":" + buf(values)); }
    public static void glUniformMatrix2fvARB(int location, boolean transpose, FloatBuffer values) {
        Recorder.add("ARB.glUniformMatrix2fvARB:" + location + ":" + transpose + ":" + buf(values));
    }
    public static void glUniformMatrix3fvARB(int location, boolean transpose, FloatBuffer values) {
        Recorder.add("ARB.glUniformMatrix3fvARB:" + location + ":" + transpose + ":" + buf(values));
    }
    public static void glUniformMatrix4fvARB(int location, boolean transpose, FloatBuffer values) {
        Recorder.add("ARB.glUniformMatrix4fvARB:" + location + ":" + transpose + ":" + buf(values));
    }
}
