package org.lwjgl.opengl;

import java.nio.Buffer;
import java.nio.FloatBuffer;
import java.nio.IntBuffer;
import mcnx.test.Recorder;

/** Host-only recording stand-in for the LWJGL 3 GL20 functions reached through LegacyBindings. */
public final class GL20 {
    private GL20() {}

    private static String buf(Buffer b) {
        return b == null ? "null" : b.getClass().getSimpleName() + ":" + b.remaining();
    }

    public static void glShaderSource(int shader, CharSequence source) {
        Recorder.add("GL20.glShaderSource:" + shader + ":" + source);
    }

    public static void glUniform1fv(int location, FloatBuffer values) { Recorder.add("GL20.glUniform1fv:" + location + ":" + buf(values)); }
    public static void glUniform1iv(int location, IntBuffer values) { Recorder.add("GL20.glUniform1iv:" + location + ":" + buf(values)); }
    public static void glUniform2fv(int location, FloatBuffer values) { Recorder.add("GL20.glUniform2fv:" + location + ":" + buf(values)); }
    public static void glUniform2iv(int location, IntBuffer values) { Recorder.add("GL20.glUniform2iv:" + location + ":" + buf(values)); }
    public static void glUniform3fv(int location, FloatBuffer values) { Recorder.add("GL20.glUniform3fv:" + location + ":" + buf(values)); }
    public static void glUniform3iv(int location, IntBuffer values) { Recorder.add("GL20.glUniform3iv:" + location + ":" + buf(values)); }
    public static void glUniform4fv(int location, FloatBuffer values) { Recorder.add("GL20.glUniform4fv:" + location + ":" + buf(values)); }
    public static void glUniform4iv(int location, IntBuffer values) { Recorder.add("GL20.glUniform4iv:" + location + ":" + buf(values)); }
    public static void glUniformMatrix2fv(int location, boolean transpose, FloatBuffer values) {
        Recorder.add("GL20.glUniformMatrix2fv:" + location + ":" + transpose + ":" + buf(values));
    }
    public static void glUniformMatrix3fv(int location, boolean transpose, FloatBuffer values) {
        Recorder.add("GL20.glUniformMatrix3fv:" + location + ":" + transpose + ":" + buf(values));
    }
    public static void glUniformMatrix4fv(int location, boolean transpose, FloatBuffer values) {
        Recorder.add("GL20.glUniformMatrix4fv:" + location + ":" + transpose + ":" + buf(values));
    }
}
