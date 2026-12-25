package org.lwjgl.util.vector;

import java.nio.FloatBuffer;

public class Vector4f extends Vector implements java.io.Serializable, ReadableVector4f, WritableVector4f {
    private static final long serialVersionUID = 1L;
    public float x;
    public float y;
    public float z;
    public float w;

    public Vector4f() {}

    public Vector4f(ReadableVector4f src) {
        set(src);
    }

    public Vector4f(float x, float y, float z, float w) {
        set(x, y, z, w);
    }

    @Override
    public void set(float x, float y) {
        this.x = x;
        this.y = y;
    }

    @Override
    public void set(float x, float y, float z) {
        this.x = x;
        this.y = y;
        this.z = z;
    }

    @Override
    public void set(float x, float y, float z, float w) {
        this.x = x;
        this.y = y;
        this.z = z;
        this.w = w;
    }

    public Vector4f set(ReadableVector4f src) {
        x = src.getX();
        y = src.getY();
        z = src.getZ();
        w = src.getW();
        return this;
    }

    @Override
    public float lengthSquared() {
        return x * x + y * y + z * z + w * w;
    }

    public Vector4f translate(float x, float y, float z, float w) {
        this.x += x;
        this.y += y;
        this.z += z;
        this.w += w;
        return this;
    }

    public static Vector4f add(Vector4f left, Vector4f right, Vector4f dest) {
        if (dest == null)
            return new Vector4f(left.x + right.x, left.y + right.y, left.z + right.z, left.w + right.w);
        dest.set(left.x + right.x, left.y + right.y, left.z + right.z, left.w + right.w);
        return dest;
    }

    public static Vector4f sub(Vector4f left, Vector4f right, Vector4f dest) {
        if (dest == null)
            return new Vector4f(left.x - right.x, left.y - right.y, left.z - right.z, left.w - right.w);
        dest.set(left.x - right.x, left.y - right.y, left.z - right.z, left.w - right.w);
        return dest;
    }

    @Override
    public Vector negate() {
        x = -x;
        y = -y;
        z = -z;
        w = -w;
        return this;
    }

    public Vector4f negate(Vector4f dest) {
        if (dest == null) dest = new Vector4f();
        dest.set(-x, -y, -z, -w);
        return dest;
    }

    public Vector4f normalise(Vector4f dest) {
        float l = length();
        if (dest == null) dest = new Vector4f(x / l, y / l, z / l, w / l);
        else dest.set(x / l, y / l, z / l, w / l);
        return dest;
    }

    public static float dot(Vector4f left, Vector4f right) {
        return left.x * right.x + left.y * right.y + left.z * right.z + left.w * right.w;
    }

    public static float angle(Vector4f a, Vector4f b) {
        float d = dot(a, b) / (a.length() * b.length());
        if (d < -1.0f) d = -1.0f;
        if (d > 1.0f) d = 1.0f;
        return (float) Math.acos(d);
    }

    @Override
    public Vector load(FloatBuffer buffer) {
        x = buffer.get();
        y = buffer.get();
        z = buffer.get();
        w = buffer.get();
        return this;
    }

    @Override
    public Vector scale(float scale) {
        x *= scale;
        y *= scale;
        z *= scale;
        w *= scale;
        return this;
    }

    @Override
    public Vector store(FloatBuffer buffer) {
        buffer.put(x);
        buffer.put(y);
        buffer.put(z);
        buffer.put(w);
        return this;
    }

    @Override
    public String toString() {
        return "Vector4f[" + x + ", " + y + ", " + z + ", " + w + "]";
    }

    @Override
    public final float getX() { return x; }
    @Override
    public final float getY() { return y; }
    @Override
    public final void setX(float x) { this.x = x; }
    @Override
    public final void setY(float y) { this.y = y; }
    @Override
    public void setZ(float z) { this.z = z; }
    @Override
    public float getZ() { return z; }
    @Override
    public void setW(float w) { this.w = w; }
    @Override
    public float getW() { return w; }
}
