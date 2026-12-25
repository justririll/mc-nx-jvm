package org.lwjgl.util.glu;

import java.nio.ByteBuffer;
import java.nio.FloatBuffer;
import java.nio.IntBuffer;
import org.lwjgl.BufferUtils;
import org.lwjgl.opengl.GL11;

public class GLU {
    public static final int GLU_INVALID_ENUM = 100900;
    public static final int GLU_INVALID_VALUE = 100901;
    public static final int GLU_OUT_OF_MEMORY = 100902;
    public static final int GLU_INCOMPATIBLE_GL_VERSION = 100903;
    public static final int GLU_VERSION = 100800;
    public static final int GLU_EXTENSIONS = 100801;
    public static final boolean GLU_TRUE = true;
    public static final boolean GLU_FALSE = false;

    public GLU() {}

    public static void gluLookAt(float eyeX, float eyeY, float eyeZ,
                                 float centerX, float centerY, float centerZ,
                                 float upX, float upY, float upZ) {
        Project.gluLookAt(eyeX, eyeY, eyeZ, centerX, centerY, centerZ, upX, upY, upZ);
    }

    public static void gluOrtho2D(float left, float right, float bottom, float top) {
        GL11.glOrtho(left, right, bottom, top, -1.0, 1.0);
    }

    public static void gluPerspective(float fovy, float aspect, float zNear, float zFar) {
        Project.gluPerspective(fovy, aspect, zNear, zFar);
    }

    public static boolean gluProject(float objx, float objy, float objz,
                                     FloatBuffer modelMatrix, FloatBuffer projMatrix,
                                     IntBuffer viewport, FloatBuffer winPos) {
        return Project.gluProject(objx, objy, objz, modelMatrix, projMatrix, viewport, winPos);
    }

    public static boolean gluUnProject(float winx, float winy, float winz,
                                       FloatBuffer modelMatrix, FloatBuffer projMatrix,
                                       IntBuffer viewport, FloatBuffer objPos) {
        return Project.gluUnProject(winx, winy, winz, modelMatrix, projMatrix, viewport, objPos);
    }

    public static void gluPickMatrix(float x, float y, float width, float height, IntBuffer viewport) {
        Project.gluPickMatrix(x, y, width, height, viewport);
    }

    public static String gluGetString(int name) {
        return switch (name) {
            case GLU_VERSION -> "1.3";
            case GLU_EXTENSIONS -> "";
            default -> null;
        };
    }

    public static boolean gluCheckExtension(String extName, String extString) {
        if (extName == null || extString == null || extName.isEmpty()) return false;
        int from = 0;
        while (from <= extString.length()) {
            int end = extString.indexOf(' ', from);
            if (end < 0) end = extString.length();
            if (end - from == extName.length() && extString.regionMatches(from, extName, 0, extName.length()))
                return true;
            if (end == extString.length()) break;
            int next = end + 1;
            while (next < extString.length() && extString.charAt(next) == ' ') next++;
            from = next;
        }
        return false;
    }

    public static String gluErrorString(int errorCode) {
        return switch (errorCode) {
            case GLU_INVALID_ENUM -> "Invalid enum (glu)";
            case GLU_INVALID_VALUE -> "Invalid value (glu)";
            case GLU_OUT_OF_MEMORY -> "Out of memory (glu)";
            default -> org.lwjgl.opengl.Util.translateGLErrorString(errorCode);
        };
    }

    private static int channelsForFormat(int format) {
        if (format == GL11.GL_RED || format == GL11.GL_LUMINANCE) return 1;
        if (format == GL11.GL_LUMINANCE_ALPHA) return 2;
        if (format == GL11.GL_RGB || format == 0x80E0) return 3;
        if (format == GL11.GL_RGBA || format == 0x80E1) return 4;
        return -1;
    }

    private static byte[] downsample(byte[] source, int width, int height, int channels,
                                     int newWidth, int newHeight) {
        byte[] result = new byte[newWidth * newHeight * channels];
        for (int y = 0; y < newHeight; y++) {
            int y0 = Math.min(height - 1, y * 2);
            int y1 = Math.min(height - 1, y * 2 + 1);
            for (int x = 0; x < newWidth; x++) {
                int x0 = Math.min(width - 1, x * 2);
                int x1 = Math.min(width - 1, x * 2 + 1);
                for (int c = 0; c < channels; c++) {
                    int sum = (source[(y0 * width + x0) * channels + c] & 0xff)
                            + (source[(y0 * width + x1) * channels + c] & 0xff)
                            + (source[(y1 * width + x0) * channels + c] & 0xff)
                            + (source[(y1 * width + x1) * channels + c] & 0xff);
                    result[(y * newWidth + x) * channels + c] = (byte) ((sum + 2) / 4);
                }
            }
        }
        return result;
    }

    public static int gluBuild2DMipmaps(int target, int components, int width, int height,
                                        int format, int type, ByteBuffer data) {
        int channels = channelsForFormat(format);
        if (channels < 0 || type != GL11.GL_UNSIGNED_BYTE || width <= 0 || height <= 0 || data == null)
            return GLU_INVALID_ENUM;
        int required = width * height * channels;
        ByteBuffer source = data.duplicate();
        if (source.remaining() < required) return GLU_INVALID_VALUE;
        byte[] level = new byte[required];
        source.get(level);
        int w = width, h = height, levelIndex = 0;
        while (true) {
            ByteBuffer upload = BufferUtils.createByteBuffer(level.length);
            upload.put(level).flip();
            GL11.glTexImage2D(target, levelIndex, components, w, h, 0, format, type, upload);
            if (w == 1 && h == 1) break;
            int nextW = Math.max(1, w / 2);
            int nextH = Math.max(1, h / 2);
            level = downsample(level, w, h, channels, nextW, nextH);
            w = nextW; h = nextH; levelIndex++;
        }
        return 0;
    }

    public static int gluScaleImage(int format, int widthIn, int heightIn, ByteBuffer dataIn,
                                    int widthOut, int heightOut, ByteBuffer dataOut) {
        int channels = channelsForFormat(format);
        if (channels < 0 || widthIn <= 0 || heightIn <= 0 || widthOut <= 0 || heightOut <= 0
                || dataIn == null || dataOut == null)
            return GLU_INVALID_ENUM;
        int inRequired = widthIn * heightIn * channels;
        int outRequired = widthOut * heightOut * channels;
        ByteBuffer inCopy = dataIn.duplicate();
        if (inCopy.remaining() < inRequired) return GLU_INVALID_VALUE;
        if (dataOut.duplicate().remaining() < outRequired) return GLU_INVALID_VALUE;
        byte[] inBytes = new byte[inRequired];
        inCopy.get(inBytes);
        byte[] outBytes = new byte[outRequired];
        for (int y = 0; y < heightOut; y++) {
            int sy = (int) ((y + 0.5) * heightIn / heightOut);
            if (sy >= heightIn) sy = heightIn - 1;
            for (int x = 0; x < widthOut; x++) {
                int sx = (int) ((x + 0.5) * widthIn / widthOut);
                if (sx >= widthIn) sx = widthIn - 1;
                System.arraycopy(inBytes, (sy * widthIn + sx) * channels,
                        outBytes, (y * widthOut + x) * channels, channels);
            }
        }
        dataOut.put(outBytes);
        return 0;
    }
}
