package org.lwjgl.util.vector;

import java.nio.FloatBuffer;

public class Matrix3f extends Matrix implements java.io.Serializable {
    private static final long serialVersionUID = 1L;
    public float m00, m01, m02;
    public float m10, m11, m12;
    public float m20, m21, m22;

    public Matrix3f() { setIdentity(); }

    public Matrix3f load(Matrix3f other) {
        m00 = other.m00; m01 = other.m01; m02 = other.m02;
        m10 = other.m10; m11 = other.m11; m12 = other.m12;
        m20 = other.m20; m21 = other.m21; m22 = other.m22;
        return this;
    }

    public static Matrix3f load(Matrix3f src, Matrix3f dest) {
        if (dest == null) dest = new Matrix3f();
        return dest.load(src);
    }

    @Override
    public Matrix load(FloatBuffer buffer) {
        m00 = buffer.get(); m01 = buffer.get(); m02 = buffer.get();
        m10 = buffer.get(); m11 = buffer.get(); m12 = buffer.get();
        m20 = buffer.get(); m21 = buffer.get(); m22 = buffer.get();
        return this;
    }

    @Override
    public Matrix loadTranspose(FloatBuffer buffer) {
        m00 = buffer.get(); m10 = buffer.get(); m20 = buffer.get();
        m01 = buffer.get(); m11 = buffer.get(); m21 = buffer.get();
        m02 = buffer.get(); m12 = buffer.get(); m22 = buffer.get();
        return this;
    }

    @Override
    public Matrix store(FloatBuffer buffer) {
        buffer.put(m00); buffer.put(m01); buffer.put(m02);
        buffer.put(m10); buffer.put(m11); buffer.put(m12);
        buffer.put(m20); buffer.put(m21); buffer.put(m22);
        return this;
    }

    @Override
    public Matrix storeTranspose(FloatBuffer buffer) {
        buffer.put(m00); buffer.put(m10); buffer.put(m20);
        buffer.put(m01); buffer.put(m11); buffer.put(m21);
        buffer.put(m02); buffer.put(m12); buffer.put(m22);
        return this;
    }

    public static Matrix3f add(Matrix3f left, Matrix3f right, Matrix3f dest) {
        if (dest == null) dest = new Matrix3f();
        dest.m00 = left.m00 + right.m00; dest.m01 = left.m01 + right.m01; dest.m02 = left.m02 + right.m02;
        dest.m10 = left.m10 + right.m10; dest.m11 = left.m11 + right.m11; dest.m12 = left.m12 + right.m12;
        dest.m20 = left.m20 + right.m20; dest.m21 = left.m21 + right.m21; dest.m22 = left.m22 + right.m22;
        return dest;
    }

    public static Matrix3f sub(Matrix3f left, Matrix3f right, Matrix3f dest) {
        if (dest == null) dest = new Matrix3f();
        dest.m00 = left.m00 - right.m00; dest.m01 = left.m01 - right.m01; dest.m02 = left.m02 - right.m02;
        dest.m10 = left.m10 - right.m10; dest.m11 = left.m11 - right.m11; dest.m12 = left.m12 - right.m12;
        dest.m20 = left.m20 - right.m20; dest.m21 = left.m21 - right.m21; dest.m22 = left.m22 - right.m22;
        return dest;
    }

    public static Matrix3f mul(Matrix3f left, Matrix3f right, Matrix3f dest) {
        if (dest == null) dest = new Matrix3f();
        float t00 = left.m00 * right.m00 + left.m10 * right.m01 + left.m20 * right.m02;
        float t01 = left.m01 * right.m00 + left.m11 * right.m01 + left.m21 * right.m02;
        float t02 = left.m02 * right.m00 + left.m12 * right.m01 + left.m22 * right.m02;
        float t10 = left.m00 * right.m10 + left.m10 * right.m11 + left.m20 * right.m12;
        float t11 = left.m01 * right.m10 + left.m11 * right.m11 + left.m21 * right.m12;
        float t12 = left.m02 * right.m10 + left.m12 * right.m11 + left.m22 * right.m12;
        float t20 = left.m00 * right.m20 + left.m10 * right.m21 + left.m20 * right.m22;
        float t21 = left.m01 * right.m20 + left.m11 * right.m21 + left.m21 * right.m22;
        float t22 = left.m02 * right.m20 + left.m12 * right.m21 + left.m22 * right.m22;
        dest.m00 = t00; dest.m01 = t01; dest.m02 = t02;
        dest.m10 = t10; dest.m11 = t11; dest.m12 = t12;
        dest.m20 = t20; dest.m21 = t21; dest.m22 = t22;
        return dest;
    }

    public static Vector3f transform(Matrix3f left, Vector3f right, Vector3f dest) {
        if (dest == null) dest = new Vector3f();
        float x = left.m00 * right.x + left.m10 * right.y + left.m20 * right.z;
        float y = left.m01 * right.x + left.m11 * right.y + left.m21 * right.z;
        float z = left.m02 * right.x + left.m12 * right.y + left.m22 * right.z;
        dest.set(x, y, z);
        return dest;
    }

    @Override
    public Matrix transpose() {
        return transpose(this, this);
    }

    public Matrix3f transpose(Matrix3f dest) {
        return transpose(this, dest);
    }

    public static Matrix3f transpose(Matrix3f src, Matrix3f dest) {
        if (dest == null) dest = new Matrix3f();
        float a = src.m01, b = src.m02, c = src.m12;
        dest.m00 = src.m00; dest.m01 = src.m10; dest.m02 = src.m20;
        dest.m10 = a; dest.m11 = src.m11; dest.m12 = src.m21;
        dest.m20 = b; dest.m21 = c; dest.m22 = src.m22;
        return dest;
    }

    @Override
    public float determinant() {
        return m00 * (m11 * m22 - m12 * m21)
                + m01 * (m12 * m20 - m10 * m22)
                + m02 * (m10 * m21 - m11 * m20);
    }

    @Override
    public Matrix invert() {
        return invert(this, this);
    }

    public static Matrix3f invert(Matrix3f src, Matrix3f dest) {
        if (dest == null) dest = new Matrix3f();
        float det = src.determinant();
        if (det == 0.0f) { dest.setZero(); return dest; }
        double[][] m = {
            {src.m00, src.m10, src.m20, 1, 0, 0},
            {src.m01, src.m11, src.m21, 0, 1, 0},
            {src.m02, src.m12, src.m22, 0, 0, 1}
        };
        for (int col = 0; col < 3; col++) {
            int pivot = col;
            for (int r = col + 1; r < 3; r++) if (Math.abs(m[r][col]) > Math.abs(m[pivot][col])) pivot = r;
            double[] tmp = m[col]; m[col] = m[pivot]; m[pivot] = tmp;
            double p = m[col][col];
            for (int c = 0; c < 6; c++) m[col][c] /= p;
            for (int r = 0; r < 3; r++) {
                if (r == col) continue;
                double f = m[r][col];
                for (int c = 0; c < 6; c++) m[r][c] -= f * m[col][c];
            }
        }
        dest.m00 = (float) m[0][3]; dest.m10 = (float) m[0][4]; dest.m20 = (float) m[0][5];
        dest.m01 = (float) m[1][3]; dest.m11 = (float) m[1][4]; dest.m21 = (float) m[1][5];
        dest.m02 = (float) m[2][3]; dest.m12 = (float) m[2][4]; dest.m22 = (float) m[2][5];
        return dest;
    }

    @Override
    public Matrix negate() {
        m00 = -m00; m01 = -m01; m02 = -m02;
        m10 = -m10; m11 = -m11; m12 = -m12;
        m20 = -m20; m21 = -m21; m22 = -m22;
        return this;
    }

    public Matrix3f negate(Matrix3f dest) {
        return negate(dest, this);
    }

    public static Matrix3f negate(Matrix3f src, Matrix3f dest) {
        if (dest == null) dest = new Matrix3f();
        dest.m00 = -src.m00; dest.m01 = -src.m01; dest.m02 = -src.m02;
        dest.m10 = -src.m10; dest.m11 = -src.m11; dest.m12 = -src.m12;
        dest.m20 = -src.m20; dest.m21 = -src.m21; dest.m22 = -src.m22;
        return dest;
    }

    @Override
    public Matrix setIdentity() {
        m00 = 1; m01 = 0; m02 = 0;
        m10 = 0; m11 = 1; m12 = 0;
        m20 = 0; m21 = 0; m22 = 1;
        return this;
    }

    public static Matrix3f setIdentity(Matrix3f src) {
        if (src == null) src = new Matrix3f();
        src.setIdentity();
        return src;
    }

    @Override
    public Matrix setZero() {
        m00 = m01 = m02 = m10 = m11 = m12 = m20 = m21 = m22 = 0;
        return this;
    }

    public static Matrix3f setZero(Matrix3f src) {
        if (src == null) src = new Matrix3f();
        src.setZero();
        return src;
    }

    @Override
    public String toString() {
        return "Matrix3f[" + m00 + ", " + m01 + ", " + m02 + "\n"
                + m10 + ", " + m11 + ", " + m12 + "\n"
                + m20 + ", " + m21 + ", " + m22 + "]";
    }
}
