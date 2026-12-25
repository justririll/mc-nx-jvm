package org.lwjgl.util.vector;

import java.io.Serializable;
import java.nio.FloatBuffer;

public abstract class Matrix implements Serializable {
    private static final long serialVersionUID = 1L;

    protected Matrix() {}

    public abstract Matrix setIdentity();
    public abstract Matrix invert();
    public abstract Matrix load(FloatBuffer buffer);
    public abstract Matrix loadTranspose(FloatBuffer buffer);
    public abstract Matrix negate();
    public abstract Matrix store(FloatBuffer buffer);
    public abstract Matrix storeTranspose(FloatBuffer buffer);
    public abstract Matrix transpose();
    public abstract Matrix setZero();
    public abstract float determinant();
}
