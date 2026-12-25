package org.lwjgl.opengl;

import java.nio.Buffer;
import java.nio.IntBuffer;
import mcnx.test.Recorder;

public final class ARBOcclusionQuery {
    private ARBOcclusionQuery() {}

    public static void glGetQueryObjectuivARB(int id, int param, IntBuffer values) {
        String buf = values == null ? "null" : values.getClass().getSimpleName() + ":" + values.remaining();
        Recorder.add("ARBOcclusionQuery.glGetQueryObjectuivARB:" + id + ":" + param + ":" + buf);
    }
}
