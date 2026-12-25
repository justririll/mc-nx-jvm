package org.lwjgl.util.vector;

import java.nio.FloatBuffer;

public class Matrix2f extends Matrix implements java.io.Serializable {
    private static final long serialVersionUID = 1L;
    public float m00, m01, m10, m11;

    public Matrix2f() { setIdentity(); }

    public Matrix2f(Matrix2f other) { load(other); }

    public Matrix2f load(Matrix2f other) {
        m00 = other.m00; m01 = other.m01;
        m10 = other.m10; m11 = other.m11;
        return this;
    }

    public static Matrix2f load(Matrix2f source, Matrix2f dest) {
        if (dest == null) dest = new Matrix2f();
        return dest.load(source);
    }

    @Override
    public Matrix load(FloatBuffer buffer) {
        m00 = buffer.get(); m01 = buffer.get();
        m10 = buffer.get(); m11 = buffer.get();
        return this;
    }

    @Override
    public Matrix loadTranspose(FloatBuffer buffer) {
        m00 = buffer.get(); m10 = buffer.get();
        m01 = buffer.get(); m11 = buffer.get();
        return this;
    }

    @Override
    public Matrix store(FloatBuffer buffer) {
        buffer.put(m00); buffer.put(m01);
        buffer.put(m10); buffer.put(m11);
        return this;
    }

    @Override
    public Matrix storeTranspose(FloatBuffer buffer) {
        buffer.put(m00); buffer.put(m10);
        buffer.put(m01); buffer.put(m11);
        return this;
    }

    public static Matrix2f add(Matrix2f left, Matrix2f right, Matrix2f dest) {
        if (dest == null) dest = new Matrix2f();
        dest.m00 = left.m00 + right.m00; dest.m01 = left.m01 + right.m01;
        dest.m10 = left.m10 + right.m10; dest.m11 = left.m11 + right.m11;
        return dest;
    }

    public static Matrix2f sub(Matrix2f left, Matrix2f right, Matrix2f dest) {
        if (dest == null) dest = new Matrix2f();
        dest.m00 = left.m00 - right.m00; dest.m01 = left.m01 - right.m01;
        dest.m10 = left.m10 - right.m10; dest.m11 = left.m11 - right.m11;
        return dest;
    }

    public static Matrix2f mul(Matrix2f left, Matrix2f right, Matrix2f dest) {
        if (dest == null) dest = new Matrix2f();
        float t00 = left.m00 * right.m00 + left.m10 * right.m01;
        float t01 = left.m01 * right.m00 + left.m11 * right.m01;
        float t10 = left.m00 * right.m10 + left.m10 * right.m11;
        float t11 = left.m01 * right.m10 + left.m11 * right.m11;
        dest.m00 = t00; dest.m01 = t01; dest.m10 = t10; dest.m11 = t11;
        return dest;
    }

    public static Vector2f transform(Matrix2f left, Vector2f right, Vector2f dest) {
        if (dest == null) dest = new Vector2f();
        float x = left.m00 * right.x + left.m10 * right.y;
        float y = left.m01 * right.x + left.m11 * right.y;
        dest.x = x; dest.y = y;
        return dest;
    }

    @Override
    public Matrix transpose() {
        float a = m01; m01 = m10; m10 = a;
        return this;
    }

    public Matrix2f transpose(Matrix2f dest) {
        return transpose(dest, this);
    }

    public static Matrix2f transpose(Matrix2f src, Matrix2f dest) {
        if (dest == null) dest = new Matrix2f();
        dest.m00 = src.m00; dest.m01 = src.m10;
        dest.m10 = src.m01; dest.m11 = src.m11;
        return dest;
    }

    @Override
    public float determinant() {
        return m00 * m11 - m01 * m10;
    }

    @Override
    public Matrix invert() {
        float det = determinant();
        if (det == 0.0f) return this;
        float inv = 1.0f / det;
        float t00 = m11 * inv, t01 = -m01 * inv, t10 = -m10 * inv, t11 = m00 * inv;
        m00 = t00; m01 = t01; m10 = t10; m11 = t11;
        return this;
    }

    public static Matrix2f invert(Matrix2f src, Matrix2f dest) {
        if (dest == null) dest = new Matrix2f();
        float det = src.determinant();
        if (det == 0.0f) { dest.load(src); return dest; }
        float inv = 1.0f / det;
        dest.m00 = src.m11 * inv; dest.m01 = -src.m01 * inv;
        dest.m10 = -src.m10 * inv; dest.m11 = src.m00 * inv;
        return dest;
    }

    @Override
    public Matrix negate() {
        m00 = -m00; m01 = -m01; m10 = -m10; m11 = -m11;
        return this;
    }

    public Matrix2f negate(Matrix2f dest) {
        return negate(dest, this);
    }

    public static Matrix2f negate(Matrix2f src, Matrix2f dest) {
        if (dest == null) dest = new Matrix2f();
        dest.m00 = -src.m00; dest.m01 = -src.m01;
        dest.m10 = -src.m10; dest.m11 = -src.m11;
        return dest;
    }

    @Override
    public Matrix setIdentity() {
        m00 = 1.0f; m01 = 0.0f; m10 = 0.0f; m11 = 1.0f;
        return this;
    }

    public static Matrix2f setIdentity(Matrix2f src) {
        if (src == null) src = new Matrix2f();
        src.setIdentity();
        return src;
    }

    @Override
    public Matrix setZero() {
        m00 = m01 = m10 = m11 = 0.0f;
        return this;
    }

    public static Matrix2f setZero(Matrix2f src) {
        if (src == null) src = new Matrix2f();
        src.setZero();
        return src;
    }

    @Override
    public String toString() {
        return "Matrix2f[" + m00 + ", " + m01 + "\n" + m10 + ", " + m11 + "]";
    }
}
