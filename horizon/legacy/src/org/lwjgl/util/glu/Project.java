package org.lwjgl.util.glu;

import java.nio.FloatBuffer;
import java.nio.IntBuffer;
import org.lwjgl.BufferUtils;
import org.lwjgl.opengl.GL11;

/** Pure-Java port of the LWJGL 2 / Mesa GLU projection helpers used by old clients. */
public class Project {
    private static final float[] IDENTITY_MATRIX = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };

    private static final FloatBuffer matrix = BufferUtils.createFloatBuffer(16);
    private static final FloatBuffer finalMatrix = BufferUtils.createFloatBuffer(16);
    private static final FloatBuffer tempMatrix = BufferUtils.createFloatBuffer(16);
    private static final float[] in = new float[4];
    private static final float[] out = new float[4];
    private static final float[] forward = new float[3];
    private static final float[] side = new float[3];
    private static final float[] up = new float[3];

    protected Project() {}

    private static void makeIdentity(FloatBuffer buffer) {
        int position = buffer.position();
        buffer.put(IDENTITY_MATRIX);
        buffer.position(position);
    }

    private static void multMatrixVec(FloatBuffer m, float[] in, float[] out) {
        int p = m.position();
        for (int i = 0; i < 4; i++) {
            out[i] = in[0] * m.get(p + i)
                    + in[1] * m.get(p + 4 + i)
                    + in[2] * m.get(p + 8 + i)
                    + in[3] * m.get(p + 12 + i);
        }
    }

    private static void multMatrices(FloatBuffer a, FloatBuffer b, FloatBuffer result) {
        int pa = a.position(), pb = b.position(), pr = result.position();
        for (int col = 0; col < 4; col++) {
            for (int row = 0; row < 4; row++) {
                float sum = 0.0f;
                for (int k = 0; k < 4; k++) sum += a.get(pa + k * 4 + row) * b.get(pb + col * 4 + k);
                result.put(pr + col * 4 + row, sum);
            }
        }
    }

    private static boolean invertMatrix(FloatBuffer src, FloatBuffer dest) {
        int ps = src.position(), pd = dest.position();
        double[][] a = new double[4][8];
        for (int row = 0; row < 4; row++) {
            for (int col = 0; col < 4; col++) a[row][col] = src.get(ps + col * 4 + row);
            a[row][row + 4] = 1.0;
        }
        for (int col = 0; col < 4; col++) {
            int pivot = col;
            for (int row = col + 1; row < 4; row++)
                if (Math.abs(a[row][col]) > Math.abs(a[pivot][col])) pivot = row;
            if (Math.abs(a[pivot][col]) < 1e-20) return false;
            double[] tmp = a[col]; a[col] = a[pivot]; a[pivot] = tmp;
            double p = a[col][col];
            for (int c = 0; c < 8; c++) a[col][c] /= p;
            for (int row = 0; row < 4; row++) {
                if (row == col) continue;
                double f = a[row][col];
                for (int c = 0; c < 8; c++) a[row][c] -= f * a[col][c];
            }
        }
        for (int col = 0; col < 4; col++)
            for (int row = 0; row < 4; row++)
                dest.put(pd + col * 4 + row, (float) a[row][col + 4]);
        return true;
    }

    public static void gluPerspective(float fovy, float aspect, float zNear, float zFar) {
        float radians = fovy / 2.0f * (float) Math.PI / 180.0f;
        float deltaZ = zFar - zNear;
        float sine = (float) Math.sin(radians);
        if (deltaZ == 0.0f || sine == 0.0f || aspect == 0.0f) return;
        float cotangent = (float) Math.cos(radians) / sine;
        makeIdentity(matrix);
        matrix.put(0, cotangent / aspect);
        matrix.put(5, cotangent);
        matrix.put(10, -(zFar + zNear) / deltaZ);
        matrix.put(11, -1.0f);
        matrix.put(14, -2.0f * zNear * zFar / deltaZ);
        matrix.put(15, 0.0f);
        GL11.glMultMatrixf(matrix);
    }

    public static void gluLookAt(float eyeX, float eyeY, float eyeZ,
                                 float centerX, float centerY, float centerZ,
                                 float upX, float upY, float upZ) {
        forward[0] = centerX - eyeX;
        forward[1] = centerY - eyeY;
        forward[2] = centerZ - eyeZ;
        float length = (float) Math.sqrt(forward[0] * forward[0] + forward[1] * forward[1] + forward[2] * forward[2]);
        if (length != 0.0f) {
            forward[0] /= length; forward[1] /= length; forward[2] /= length;
        }
        float ux = upX, uy = upY, uz = upZ;
        float ul = (float) Math.sqrt(ux * ux + uy * uy + uz * uz);
        if (ul != 0.0f) { ux /= ul; uy /= ul; uz /= ul; }
        side[0] = forward[1] * uz - forward[2] * uy;
        side[1] = forward[2] * ux - forward[0] * uz;
        side[2] = forward[0] * uy - forward[1] * ux;
        float sl = (float) Math.sqrt(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
        if (sl != 0.0f) { side[0] /= sl; side[1] /= sl; side[2] /= sl; }
        up[0] = side[1] * forward[2] - side[2] * forward[1];
        up[1] = side[2] * forward[0] - side[0] * forward[2];
        up[2] = side[0] * forward[1] - side[1] * forward[0];
        makeIdentity(matrix);
        matrix.put(0, side[0]);
        matrix.put(1, up[0]);
        matrix.put(2, -forward[0]);
        matrix.put(4, side[1]);
        matrix.put(5, up[1]);
        matrix.put(6, -forward[1]);
        matrix.put(8, side[2]);
        matrix.put(9, up[2]);
        matrix.put(10, -forward[2]);
        matrix.put(12, -(side[0] * eyeX + side[1] * eyeY + side[2] * eyeZ));
        matrix.put(13, -(up[0] * eyeX + up[1] * eyeY + up[2] * eyeZ));
        matrix.put(14, forward[0] * eyeX + forward[1] * eyeY + forward[2] * eyeZ);
        GL11.glMultMatrixf(matrix);
    }

    public static boolean gluProject(float objx, float objy, float objz,
                                     FloatBuffer modelMatrix, FloatBuffer projMatrix,
                                     IntBuffer viewport, FloatBuffer winPos) {
        in[0] = objx; in[1] = objy; in[2] = objz; in[3] = 1.0f;
        multMatrixVec(modelMatrix, in, out);
        multMatrixVec(projMatrix, out, in);
        if (in[3] == 0.0f) return false;
        float invW = 1.0f / in[3] * 0.5f;
        in[0] = in[0] * invW + 0.5f;
        in[1] = in[1] * invW + 0.5f;
        in[2] = in[2] * invW + 0.5f;
        int vp = viewport.position();
        winPos.put(0, in[0] * viewport.get(vp + 2) + viewport.get(vp));
        winPos.put(1, in[1] * viewport.get(vp + 3) + viewport.get(vp + 1));
        winPos.put(2, in[2]);
        return true;
    }

    public static boolean gluUnProject(float winx, float winy, float winz,
                                       FloatBuffer modelMatrix, FloatBuffer projMatrix,
                                       IntBuffer viewport, FloatBuffer objPos) {
        multMatrices(modelMatrix, projMatrix, finalMatrix);
        if (!invertMatrix(finalMatrix, finalMatrix)) return false;
        int vp = viewport.position();
        in[0] = (winx - viewport.get(vp)) / viewport.get(vp + 2);
        in[1] = (winy - viewport.get(vp + 1)) / viewport.get(vp + 3);
        in[2] = 2.0f * winz - 1.0f;
        in[3] = 1.0f;
        multMatrixVec(finalMatrix, in, out);
        if (out[3] == 0.0f) return false;
        out[3] = 1.0f / out[3];
        int op = objPos.position();
        objPos.put(op, out[0] * out[3]);
        objPos.put(op + 1, out[1] * out[3]);
        objPos.put(op + 2, out[2] * out[3]);
        return true;
    }

    public static void gluPickMatrix(float x, float y, float width, float height, IntBuffer viewport) {
        if (width <= 0.0f || height <= 0.0f) return;
        int vp = viewport.position();
        makeIdentity(matrix);
        float translateX = (viewport.get(vp + 2) - 2.0f * (x - viewport.get(vp))) / width;
        float translateY = (viewport.get(vp + 3) - 2.0f * (y - viewport.get(vp + 1))) / height;
        matrix.put(0, viewport.get(vp + 2) / width);
        matrix.put(5, viewport.get(vp + 3) / height);
        matrix.put(12, translateX);
        matrix.put(13, translateY);
        GL11.glMultMatrixf(matrix);
    }
}
