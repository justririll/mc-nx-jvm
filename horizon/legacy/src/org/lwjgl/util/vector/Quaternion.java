package org.lwjgl.util.vector;

import java.nio.FloatBuffer;

public class Quaternion extends Vector implements ReadableVector4f {
    private static final long serialVersionUID = 1L;
    public float x, y, z, w;

    public Quaternion() { setIdentity(); }

    public Quaternion(ReadableVector4f src) { set(src); }

    public Quaternion(float x, float y, float z, float w) { set(x, y, z, w); }

    public void set(float x, float y) { this.x = x; this.y = y; }

    public void set(float x, float y, float z) { this.x = x; this.y = y; this.z = z; }

    public void set(float x, float y, float z, float w) {
        this.x = x; this.y = y; this.z = z; this.w = w;
    }

    public Quaternion set(ReadableVector4f src) {
        x = src.getX(); y = src.getY(); z = src.getZ(); w = src.getW();
        return this;
    }

    public Quaternion setIdentity() {
        x = 0; y = 0; z = 0; w = 1;
        return this;
    }

    public static Quaternion setIdentity(Quaternion dest) {
        if (dest == null) dest = new Quaternion();
        dest.setIdentity();
        return dest;
    }

    @Override
    public float lengthSquared() {
        return x * x + y * y + z * z + w * w;
    }

    public static Quaternion normalise(Quaternion src, Quaternion dest) {
        if (dest == null) dest = new Quaternion();
        float l = src.length();
        if (l != 0.0f) {
            float inv = 1.0f / l;
            dest.x = src.x * inv; dest.y = src.y * inv; dest.z = src.z * inv; dest.w = src.w * inv;
        } else {
            dest.set(0, 0, 0, 1);
        }
        return dest;
    }

    public Quaternion normalise(Quaternion dest) {
        return normalise(this, dest);
    }

    public static float dot(Quaternion a, Quaternion b) {
        return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    }

    public Quaternion negate(Quaternion dest) {
        return negate(this, dest);
    }

    public static Quaternion negate(Quaternion src, Quaternion dest) {
        if (dest == null) dest = new Quaternion();
        dest.x = -src.x; dest.y = -src.y; dest.z = -src.z; dest.w = -src.w;
        return dest;
    }

    @Override
    public Vector negate() {
        x = -x; y = -y; z = -z; w = -w;
        return this;
    }

    @Override
    public Vector load(FloatBuffer buffer) {
        x = buffer.get(); y = buffer.get(); z = buffer.get(); w = buffer.get();
        return this;
    }

    @Override
    public Vector scale(float scale) {
        x *= scale; y *= scale; z *= scale; w *= scale;
        return this;
    }

    public static Quaternion scale(float scale, Quaternion src, Quaternion dest) {
        if (dest == null) dest = new Quaternion();
        dest.x = src.x * scale; dest.y = src.y * scale; dest.z = src.z * scale; dest.w = src.w * scale;
        return dest;
    }

    @Override
    public Vector store(FloatBuffer buffer) {
        buffer.put(x); buffer.put(y); buffer.put(z); buffer.put(w);
        return this;
    }

    @Override public final float getX() { return x; }
    @Override public final float getY() { return y; }
    public final void setX(float x) { this.x = x; }
    public final void setY(float y) { this.y = y; }
    public void setZ(float z) { this.z = z; }
    public float getZ() { return z; }
    public void setW(float w) { this.w = w; }
    public float getW() { return w; }

    @Override
    public String toString() {
        return "Quaternion[" + x + ", " + y + ", " + z + ", " + w + "]";
    }

    public static Quaternion mul(Quaternion left, Quaternion right, Quaternion dest) {
        if (dest == null) dest = new Quaternion();
        float x = left.w * right.x + left.x * right.w + left.y * right.z - left.z * right.y;
        float y = left.w * right.y - left.x * right.z + left.y * right.w + left.z * right.x;
        float z = left.w * right.z + left.x * right.y - left.y * right.x + left.z * right.w;
        float w = left.w * right.w - left.x * right.x - left.y * right.y - left.z * right.z;
        dest.x = x; dest.y = y; dest.z = z; dest.w = w;
        return dest;
    }

    public static Quaternion mulInverse(Quaternion left, Quaternion right, Quaternion dest) {
        if (dest == null) dest = new Quaternion();
        float rx = -right.x, ry = -right.y, rz = -right.z;
        float x = left.w * rx + left.x * right.w + left.y * rz - left.z * ry;
        float y = left.w * ry - left.x * rz + left.y * right.w + left.z * rx;
        float z = left.w * rz + left.x * ry - left.y * rx + left.z * right.w;
        float w = left.w * right.w - left.x * rx - left.y * ry - left.z * rz;
        dest.x = x; dest.y = y; dest.z = z; dest.w = w;
        return dest;
    }

    public final void setFromAxisAngle(Vector4f axisAngle) {
        float axisX = axisAngle.x, axisY = axisAngle.y, axisZ = axisAngle.z;
        float len = (float) Math.sqrt(axisX * axisX + axisY * axisY + axisZ * axisZ);
        float half = axisAngle.w * 0.5f;
        float s = (float) Math.sin(half);
        if (len != 0.0f) {
            float inv = s / len;
            x = axisX * inv; y = axisY * inv; z = axisZ * inv;
        } else {
            x = y = z = 0.0f;
        }
        w = (float) Math.cos(half);
    }

    public final Quaternion setFromMatrix(Matrix4f m) {
        return setFromMatrix(m, this);
    }

    public static Quaternion setFromMatrix(Matrix4f m, Quaternion q) {
        if (q == null) q = new Quaternion();
        // m[row][col] = field m_{col,row}
        float m00 = m.m00, m01 = m.m10, m02 = m.m20;
        float m10 = m.m01, m11 = m.m11, m12 = m.m21;
        float m20 = m.m02, m21 = m.m12, m22 = m.m22;
        float trace = m00 + m11 + m22 + 1.0f;
        if (trace > 0.0f) {
            float s = 0.5f / (float) Math.sqrt(trace);
            q.w = 0.25f / s;
            q.x = (m12 - m21) * s;
            q.y = (m20 - m02) * s;
            q.z = (m01 - m10) * s;
        } else if (m00 > m11 && m00 > m22) {
            float s = 2.0f * (float) Math.sqrt(1.0f + m00 - m11 - m22);
            q.w = (m12 - m21) / s;
            q.x = 0.25f * s;
            q.y = (m01 + m10) / s;
            q.z = (m02 + m20) / s;
        } else if (m11 > m22) {
            float s = 2.0f * (float) Math.sqrt(1.0f + m11 - m00 - m22);
            q.w = (m20 - m02) / s;
            q.x = (m01 + m10) / s;
            q.y = 0.25f * s;
            q.z = (m12 + m21) / s;
        } else {
            float s = 2.0f * (float) Math.sqrt(1.0f + m22 - m00 - m11);
            q.w = (m01 - m10) / s;
            q.x = (m02 + m20) / s;
            q.y = (m12 + m21) / s;
            q.z = 0.25f * s;
        }
        return q;
    }

    public final Quaternion setFromMatrix(Matrix3f m) {
        return setFromMatrix(m, this);
    }

    public static Quaternion setFromMatrix(Matrix3f m, Quaternion q) {
        if (q == null) q = new Quaternion();
        // m[row][col] = field m_{col,row}
        float m00 = m.m00, m01 = m.m10, m02 = m.m20;
        float m10 = m.m01, m11 = m.m11, m12 = m.m21;
        float m20 = m.m02, m21 = m.m12, m22 = m.m22;
        float trace = m00 + m11 + m22 + 1.0f;
        if (trace > 0.0f) {
            float s = 0.5f / (float) Math.sqrt(trace);
            q.w = 0.25f / s;
            q.x = (m12 - m21) * s;
            q.y = (m20 - m02) * s;
            q.z = (m01 - m10) * s;
        } else if (m00 > m11 && m00 > m22) {
            float s = 2.0f * (float) Math.sqrt(1.0f + m00 - m11 - m22);
            q.w = (m12 - m21) / s;
            q.x = 0.25f * s;
            q.y = (m01 + m10) / s;
            q.z = (m02 + m20) / s;
        } else if (m11 > m22) {
            float s = 2.0f * (float) Math.sqrt(1.0f + m11 - m00 - m22);
            q.w = (m20 - m02) / s;
            q.x = (m01 + m10) / s;
            q.y = 0.25f * s;
            q.z = (m12 + m21) / s;
        } else {
            float s = 2.0f * (float) Math.sqrt(1.0f + m22 - m00 - m11);
            q.w = (m01 - m10) / s;
            q.x = (m02 + m20) / s;
            q.y = (m12 + m21) / s;
            q.z = 0.25f * s;
        }
        return q;
    }
}
