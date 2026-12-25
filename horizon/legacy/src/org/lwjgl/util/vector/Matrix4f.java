package org.lwjgl.util.vector;

import java.nio.FloatBuffer;

public class Matrix4f extends Matrix implements java.io.Serializable {
    private static final long serialVersionUID = 1L;
    public float m00, m01, m02, m03;
    public float m10, m11, m12, m13;
    public float m20, m21, m22, m23;
    public float m30, m31, m32, m33;

    public Matrix4f() {
        setIdentity();
    }

    public Matrix4f(Matrix4f other) {
        load(other);
    }

    @Override
    public String toString() {
        return "Matrix4f:\n\t" + m00 + " " + m01 + " " + m02 + " " + m03 + "\n\t"
                + m10 + " " + m11 + " " + m12 + " " + m13 + "\n\t"
                + m20 + " " + m21 + " " + m22 + " " + m23 + "\n\t"
                + m30 + " " + m31 + " " + m32 + " " + m33 + "\n";
    }

    @Override
    public Matrix setIdentity() {
        return setIdentity(this);
    }

    public static Matrix4f setIdentity(Matrix4f src) {
        if (src == null) src = new Matrix4f();
        src.m00 = 1.0f; src.m01 = 0.0f; src.m02 = 0.0f; src.m03 = 0.0f;
        src.m10 = 0.0f; src.m11 = 1.0f; src.m12 = 0.0f; src.m13 = 0.0f;
        src.m20 = 0.0f; src.m21 = 0.0f; src.m22 = 1.0f; src.m23 = 0.0f;
        src.m30 = 0.0f; src.m31 = 0.0f; src.m32 = 0.0f; src.m33 = 1.0f;
        return src;
    }

    @Override
    public Matrix setZero() {
        return setZero(this);
    }

    public static Matrix4f setZero(Matrix4f src) {
        if (src == null) src = new Matrix4f();
        src.m00 = 0.0f; src.m01 = 0.0f; src.m02 = 0.0f; src.m03 = 0.0f;
        src.m10 = 0.0f; src.m11 = 0.0f; src.m12 = 0.0f; src.m13 = 0.0f;
        src.m20 = 0.0f; src.m21 = 0.0f; src.m22 = 0.0f; src.m23 = 0.0f;
        src.m30 = 0.0f; src.m31 = 0.0f; src.m32 = 0.0f; src.m33 = 0.0f;
        return src;
    }

    public Matrix4f load(Matrix4f other) {
        m00 = other.m00; m01 = other.m01; m02 = other.m02; m03 = other.m03;
        m10 = other.m10; m11 = other.m11; m12 = other.m12; m13 = other.m13;
        m20 = other.m20; m21 = other.m21; m22 = other.m22; m23 = other.m23;
        m30 = other.m30; m31 = other.m31; m32 = other.m32; m33 = other.m33;
        return this;
    }

    public static Matrix4f load(Matrix4f src, Matrix4f dest) {
        if (dest == null) dest = new Matrix4f();
        return dest.load(src);
    }

    @Override
    public Matrix load(FloatBuffer buffer) {
        m00 = buffer.get(); m01 = buffer.get(); m02 = buffer.get(); m03 = buffer.get();
        m10 = buffer.get(); m11 = buffer.get(); m12 = buffer.get(); m13 = buffer.get();
        m20 = buffer.get(); m21 = buffer.get(); m22 = buffer.get(); m23 = buffer.get();
        m30 = buffer.get(); m31 = buffer.get(); m32 = buffer.get(); m33 = buffer.get();
        return this;
    }

    @Override
    public Matrix loadTranspose(FloatBuffer buffer) {
        m00 = buffer.get(); m10 = buffer.get(); m20 = buffer.get(); m30 = buffer.get();
        m01 = buffer.get(); m11 = buffer.get(); m21 = buffer.get(); m31 = buffer.get();
        m02 = buffer.get(); m12 = buffer.get(); m22 = buffer.get(); m32 = buffer.get();
        m03 = buffer.get(); m13 = buffer.get(); m23 = buffer.get(); m33 = buffer.get();
        return this;
    }

    @Override
    public Matrix store(FloatBuffer buffer) {
        buffer.put(m00); buffer.put(m01); buffer.put(m02); buffer.put(m03);
        buffer.put(m10); buffer.put(m11); buffer.put(m12); buffer.put(m13);
        buffer.put(m20); buffer.put(m21); buffer.put(m22); buffer.put(m23);
        buffer.put(m30); buffer.put(m31); buffer.put(m32); buffer.put(m33);
        return this;
    }

    @Override
    public Matrix storeTranspose(FloatBuffer buffer) {
        buffer.put(m00); buffer.put(m10); buffer.put(m20); buffer.put(m30);
        buffer.put(m01); buffer.put(m11); buffer.put(m21); buffer.put(m31);
        buffer.put(m02); buffer.put(m12); buffer.put(m22); buffer.put(m32);
        buffer.put(m03); buffer.put(m13); buffer.put(m23); buffer.put(m33);
        return this;
    }

    public Matrix store3f(FloatBuffer buffer) {
        buffer.put(m00); buffer.put(m01); buffer.put(m02);
        buffer.put(m10); buffer.put(m11); buffer.put(m12);
        buffer.put(m20); buffer.put(m21); buffer.put(m22);
        return this;
    }

    public static Matrix4f add(Matrix4f left, Matrix4f right, Matrix4f dest) {
        if (dest == null) dest = new Matrix4f();
        dest.m00 = left.m00 + right.m00; dest.m01 = left.m01 + right.m01;
        dest.m02 = left.m02 + right.m02; dest.m03 = left.m03 + right.m03;
        dest.m10 = left.m10 + right.m10; dest.m11 = left.m11 + right.m11;
        dest.m12 = left.m12 + right.m12; dest.m13 = left.m13 + right.m13;
        dest.m20 = left.m20 + right.m20; dest.m21 = left.m21 + right.m21;
        dest.m22 = left.m22 + right.m22; dest.m23 = left.m23 + right.m23;
        dest.m30 = left.m30 + right.m30; dest.m31 = left.m31 + right.m31;
        dest.m32 = left.m32 + right.m32; dest.m33 = left.m33 + right.m33;
        return dest;
    }

    public static Matrix4f sub(Matrix4f left, Matrix4f right, Matrix4f dest) {
        if (dest == null) dest = new Matrix4f();
        dest.m00 = left.m00 - right.m00; dest.m01 = left.m01 - right.m01;
        dest.m02 = left.m02 - right.m02; dest.m03 = left.m03 - right.m03;
        dest.m10 = left.m10 - right.m10; dest.m11 = left.m11 - right.m11;
        dest.m12 = left.m12 - right.m12; dest.m13 = left.m13 - right.m13;
        dest.m20 = left.m20 - right.m20; dest.m21 = left.m21 - right.m21;
        dest.m22 = left.m22 - right.m22; dest.m23 = left.m23 - right.m23;
        dest.m30 = left.m30 - right.m30; dest.m31 = left.m31 - right.m31;
        dest.m32 = left.m32 - right.m32; dest.m33 = left.m33 - right.m33;
        return dest;
    }

    public static Matrix4f mul(Matrix4f left, Matrix4f right, Matrix4f dest) {
        if (dest == null) dest = new Matrix4f();
        float t00 = left.m00 * right.m00 + left.m10 * right.m01 + left.m20 * right.m02 + left.m30 * right.m03;
        float t01 = left.m01 * right.m00 + left.m11 * right.m01 + left.m21 * right.m02 + left.m31 * right.m03;
        float t02 = left.m02 * right.m00 + left.m12 * right.m01 + left.m22 * right.m02 + left.m32 * right.m03;
        float t03 = left.m03 * right.m00 + left.m13 * right.m01 + left.m23 * right.m02 + left.m33 * right.m03;
        float t10 = left.m00 * right.m10 + left.m10 * right.m11 + left.m20 * right.m12 + left.m30 * right.m13;
        float t11 = left.m01 * right.m10 + left.m11 * right.m11 + left.m21 * right.m12 + left.m31 * right.m13;
        float t12 = left.m02 * right.m10 + left.m12 * right.m11 + left.m22 * right.m12 + left.m32 * right.m13;
        float t13 = left.m03 * right.m10 + left.m13 * right.m11 + left.m23 * right.m12 + left.m33 * right.m13;
        float t20 = left.m00 * right.m20 + left.m10 * right.m21 + left.m20 * right.m22 + left.m30 * right.m23;
        float t21 = left.m01 * right.m20 + left.m11 * right.m21 + left.m21 * right.m22 + left.m31 * right.m23;
        float t22 = left.m02 * right.m20 + left.m12 * right.m21 + left.m22 * right.m22 + left.m32 * right.m23;
        float t23 = left.m03 * right.m20 + left.m13 * right.m21 + left.m23 * right.m22 + left.m33 * right.m23;
        float t30 = left.m00 * right.m30 + left.m10 * right.m31 + left.m20 * right.m32 + left.m30 * right.m33;
        float t31 = left.m01 * right.m30 + left.m11 * right.m31 + left.m21 * right.m32 + left.m31 * right.m33;
        float t32 = left.m02 * right.m30 + left.m12 * right.m31 + left.m22 * right.m32 + left.m32 * right.m33;
        float t33 = left.m03 * right.m30 + left.m13 * right.m31 + left.m23 * right.m32 + left.m33 * right.m33;
        dest.m00 = t00; dest.m01 = t01; dest.m02 = t02; dest.m03 = t03;
        dest.m10 = t10; dest.m11 = t11; dest.m12 = t12; dest.m13 = t13;
        dest.m20 = t20; dest.m21 = t21; dest.m22 = t22; dest.m23 = t23;
        dest.m30 = t30; dest.m31 = t31; dest.m32 = t32; dest.m33 = t33;
        return dest;
    }

    public static Vector4f transform(Matrix4f left, Vector4f right, Vector4f dest) {
        if (dest == null) dest = new Vector4f();
        float x = left.m00 * right.x + left.m10 * right.y + left.m20 * right.z + left.m30 * right.w;
        float y = left.m01 * right.x + left.m11 * right.y + left.m21 * right.z + left.m31 * right.w;
        float z = left.m02 * right.x + left.m12 * right.y + left.m22 * right.z + left.m32 * right.w;
        float w = left.m03 * right.x + left.m13 * right.y + left.m23 * right.z + left.m33 * right.w;
        dest.x = x; dest.y = y; dest.z = z; dest.w = w;
        return dest;
    }

    @Override
    public Matrix transpose() {
        return transpose(this, this);
    }

    public Matrix4f translate(Vector2f vec) {
        return translate(vec, this);
    }

    public Matrix4f translate(Vector3f vec) {
        return translate(vec, this);
    }

    public Matrix4f scale(Vector3f vec) {
        return scale(vec, this, this);
    }

    public static Matrix4f scale(Vector3f vec, Matrix4f src, Matrix4f dest) {
        if (dest == null) dest = new Matrix4f();
        dest.m00 = src.m00 * vec.x; dest.m01 = src.m01 * vec.x; dest.m02 = src.m02 * vec.x; dest.m03 = src.m03 * vec.x;
        dest.m10 = src.m10 * vec.y; dest.m11 = src.m11 * vec.y; dest.m12 = src.m12 * vec.y; dest.m13 = src.m13 * vec.y;
        dest.m20 = src.m20 * vec.z; dest.m21 = src.m21 * vec.z; dest.m22 = src.m22 * vec.z; dest.m23 = src.m23 * vec.z;
        return dest;
    }

    public Matrix4f rotate(float angle, Vector3f axis) {
        return rotate(angle, axis, this);
    }

    public Matrix4f rotate(float angle, Vector3f axis, Matrix4f dest) {
        return rotate(angle, axis, this, dest);
    }

    public static Matrix4f rotate(float angle, Vector3f axis, Matrix4f src, Matrix4f dest) {
        if (dest == null) dest = new Matrix4f();
        float c = (float) Math.cos(angle);
        float s = (float) Math.sin(angle);
        float oneminusc = 1.0f - c;
        float xy = axis.x * axis.y;
        float yz = axis.y * axis.z;
        float xz = axis.x * axis.z;
        float xs = axis.x * s;
        float ys = axis.y * s;
        float zs = axis.z * s;
        float f00 = axis.x * axis.x * oneminusc + c;
        float f01 = xy * oneminusc + zs;
        float f02 = xz * oneminusc - ys;
        float f10 = xy * oneminusc - zs;
        float f11 = axis.y * axis.y * oneminusc + c;
        float f12 = yz * oneminusc + xs;
        float f20 = xz * oneminusc + ys;
        float f21 = yz * oneminusc - xs;
        float f22 = axis.z * axis.z * oneminusc + c;
        float t00 = src.m00 * f00 + src.m10 * f01 + src.m20 * f02;
        float t01 = src.m01 * f00 + src.m11 * f01 + src.m21 * f02;
        float t02 = src.m02 * f00 + src.m12 * f01 + src.m22 * f02;
        float t03 = src.m03 * f00 + src.m13 * f01 + src.m23 * f02;
        float t10 = src.m00 * f10 + src.m10 * f11 + src.m20 * f12;
        float t11 = src.m01 * f10 + src.m11 * f11 + src.m21 * f12;
        float t12 = src.m02 * f10 + src.m12 * f11 + src.m22 * f12;
        float t13 = src.m03 * f10 + src.m13 * f11 + src.m23 * f12;
        float t20 = src.m00 * f20 + src.m10 * f21 + src.m20 * f22;
        float t21 = src.m01 * f20 + src.m11 * f21 + src.m21 * f22;
        float t22 = src.m02 * f20 + src.m12 * f21 + src.m22 * f22;
        float t23 = src.m03 * f20 + src.m13 * f21 + src.m23 * f22;
        dest.m20 = t20; dest.m21 = t21; dest.m22 = t22; dest.m23 = t23;
        dest.m00 = t00; dest.m01 = t01; dest.m02 = t02; dest.m03 = t03;
        dest.m10 = t10; dest.m11 = t11; dest.m12 = t12; dest.m13 = t13;
        return dest;
    }

    public Matrix4f translate(Vector3f vec, Matrix4f dest) {
        return translate(vec, this, dest);
    }

    public static Matrix4f translate(Vector3f vec, Matrix4f src, Matrix4f dest) {
        if (dest == null) dest = new Matrix4f();
        if (dest != src) dest.load(src);
        dest.m30 += src.m00 * vec.x + src.m10 * vec.y + src.m20 * vec.z;
        dest.m31 += src.m01 * vec.x + src.m11 * vec.y + src.m21 * vec.z;
        dest.m32 += src.m02 * vec.x + src.m12 * vec.y + src.m22 * vec.z;
        dest.m33 += src.m03 * vec.x + src.m13 * vec.y + src.m23 * vec.z;
        return dest;
    }

    public Matrix4f translate(Vector2f vec, Matrix4f dest) {
        return translate(vec, this, dest);
    }

    public static Matrix4f translate(Vector2f vec, Matrix4f src, Matrix4f dest) {
        if (dest == null) dest = new Matrix4f();
        if (dest != src) dest.load(src);
        dest.m30 += src.m00 * vec.x + src.m10 * vec.y;
        dest.m31 += src.m01 * vec.x + src.m11 * vec.y;
        dest.m32 += src.m02 * vec.x + src.m12 * vec.y;
        dest.m33 += src.m03 * vec.x + src.m13 * vec.y;
        return dest;
    }

    public Matrix4f transpose(Matrix4f dest) {
        return transpose(this, dest);
    }

    public static Matrix4f transpose(Matrix4f src, Matrix4f dest) {
        if (dest == null) dest = new Matrix4f();
        float m00 = src.m00, m01 = src.m10, m02 = src.m20, m03 = src.m30;
        float m10 = src.m01, m11 = src.m11, m12 = src.m21, m13 = src.m31;
        float m20 = src.m02, m21 = src.m12, m22 = src.m22, m23 = src.m32;
        float m30 = src.m03, m31 = src.m13, m32 = src.m23, m33 = src.m33;
        dest.m00 = m00; dest.m01 = m01; dest.m02 = m02; dest.m03 = m03;
        dest.m10 = m10; dest.m11 = m11; dest.m12 = m12; dest.m13 = m13;
        dest.m20 = m20; dest.m21 = m21; dest.m22 = m22; dest.m23 = m23;
        dest.m30 = m30; dest.m31 = m31; dest.m32 = m32; dest.m33 = m33;
        return dest;
    }

    @Override
    public float determinant() {
        return m00 * (m11 * m22 * m33 + m12 * m23 * m31 + m13 * m21 * m32
                - m13 * m22 * m31 - m11 * m23 * m32 - m12 * m21 * m33)
                - m01 * (m10 * m22 * m33 + m12 * m23 * m30 + m13 * m20 * m32
                - m13 * m22 * m30 - m10 * m23 * m32 - m12 * m20 * m33)
                + m02 * (m10 * m21 * m33 + m11 * m23 * m30 + m13 * m20 * m31
                - m13 * m21 * m30 - m10 * m23 * m31 - m11 * m20 * m33)
                - m03 * (m10 * m21 * m32 + m11 * m22 * m30 + m12 * m20 * m31
                - m12 * m21 * m30 - m10 * m22 * m31 - m11 * m20 * m32);
    }

    @Override
    public Matrix invert() {
        return invert(this, this);
    }

    public static Matrix4f invert(Matrix4f src, Matrix4f dest) {
        if (dest == null) dest = new Matrix4f();
        double[][] a = new double[4][8];
        // A[row][col] = field m_{col,row}
        float[][] f = {
            {src.m00, src.m10, src.m20, src.m30},
            {src.m01, src.m11, src.m21, src.m31},
            {src.m02, src.m12, src.m22, src.m32},
            {src.m03, src.m13, src.m23, src.m33}
        };
        for (int r = 0; r < 4; r++) {
            for (int c = 0; c < 4; c++) a[r][c] = f[r][c];
            a[r][r + 4] = 1.0;
        }
        for (int col = 0; col < 4; col++) {
            int pivot = col;
            for (int r = col + 1; r < 4; r++) if (Math.abs(a[r][col]) > Math.abs(a[pivot][col])) pivot = r;
            if (Math.abs(a[pivot][col]) < 1e-20) {
                // Singular matrix: preserve a zero determinant result, matching an unusable inverse.
                dest.m00 = 0.0f;
                return dest;
            }
            double[] tmp = a[col]; a[col] = a[pivot]; a[pivot] = tmp;
            double p = a[col][col];
            for (int c = 0; c < 8; c++) a[col][c] /= p;
            for (int r = 0; r < 4; r++) {
                if (r == col) continue;
                double factor = a[r][col];
                for (int c = 0; c < 8; c++) a[r][c] -= factor * a[col][c];
            }
        }
        // dest.m_{col,row} = inverseA[row][col] = a[row][col+4]
        dest.m00 = (float) a[0][4]; dest.m10 = (float) a[0][5]; dest.m20 = (float) a[0][6]; dest.m30 = (float) a[0][7];
        dest.m01 = (float) a[1][4]; dest.m11 = (float) a[1][5]; dest.m21 = (float) a[1][6]; dest.m31 = (float) a[1][7];
        dest.m02 = (float) a[2][4]; dest.m12 = (float) a[2][5]; dest.m22 = (float) a[2][6]; dest.m32 = (float) a[2][7];
        dest.m03 = (float) a[3][4]; dest.m13 = (float) a[3][5]; dest.m23 = (float) a[3][6]; dest.m33 = (float) a[3][7];
        return dest;
    }

    @Override
    public Matrix negate() {
        return negate(this, this);
    }

    public Matrix4f negate(Matrix4f dest) {
        return negate(this, dest);
    }

    public static Matrix4f negate(Matrix4f src, Matrix4f dest) {
        if (dest == null) dest = new Matrix4f();
        dest.m00 = -src.m00; dest.m01 = -src.m01; dest.m02 = -src.m02; dest.m03 = -src.m03;
        dest.m10 = -src.m10; dest.m11 = -src.m11; dest.m12 = -src.m12; dest.m13 = -src.m13;
        dest.m20 = -src.m20; dest.m21 = -src.m21; dest.m22 = -src.m22; dest.m23 = -src.m23;
        dest.m30 = -src.m30; dest.m31 = -src.m31; dest.m32 = -src.m32; dest.m33 = -src.m33;
        return dest;
    }
}
