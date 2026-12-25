package org.lwjgl.openal;

import java.nio.Buffer;
import java.nio.FloatBuffer;
import java.nio.IntBuffer;
import mcnx.test.Recorder;

/** Host-only recording stand-in for the LWJGL 3 OpenAL functions reached through LegacyBindings. */
public final class AL10 {
    private AL10() {}

    private static String buf(Buffer b) {
        return b == null ? "null" : b.getClass().getSimpleName() + ":" + b.remaining();
    }

    public static void alListenerfv(int param, FloatBuffer value) {
        Recorder.add("AL10.alListenerfv:" + param + ":" + buf(value));
    }

    public static void alSourcefv(int source, int param, FloatBuffer value) {
        Recorder.add("AL10.alSourcefv:" + source + ":" + param + ":" + buf(value));
    }

    public static void alSourceStopv(IntBuffer sources) {
        Recorder.add("AL10.alSourceStopv:" + buf(sources));
    }
}
