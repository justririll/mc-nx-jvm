package org.lwjgl.util.vector;

import java.io.Serializable;
import java.nio.FloatBuffer;

public abstract class Vector implements Serializable, ReadableVector {
    private static final long serialVersionUID = 1L;

    protected Vector() {}

    public final float length() {
        return (float) Math.sqrt(lengthSquared());
    }

    public abstract float lengthSquared();
    public abstract Vector load(FloatBuffer buffer);
    public abstract Vector negate();
    public abstract Vector store(FloatBuffer buffer);
    public abstract Vector scale(float scale);

    public final Vector normalise() {
        float length = length();
        if (length != 0.0f) {
            float factor = 1.0f / length;
            scale(factor);
        }
        return this;
    }
}
