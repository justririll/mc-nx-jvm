package net.minecraft.client.main;

import fixture.DispatchChecks;
import fixture.FixtureLib;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.IntBuffer;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import org.lwjgl.BufferUtils;
import org.lwjgl.Sys;
import org.lwjgl.input.Controllers;
import org.lwjgl.input.Cursor;
import org.lwjgl.input.Keyboard;
import org.lwjgl.input.Mouse;
import org.lwjgl.opengl.Display;
import org.lwjgl.opengl.DisplayMode;
import org.lwjgl.opengl.PixelFormat;
import org.lwjgl.opengl.Util;
import org.lwjgl.openal.AL;
import org.lwjgl.util.glu.GLU;
import org.lwjgl.util.vector.Matrix3f;
import org.lwjgl.util.vector.Matrix4f;
import org.lwjgl.util.vector.Quaternion;
import org.lwjgl.util.vector.Vector3f;

/**
 * Host fixture for the generalized LWJGL 2 main.Main launch path. Compiled against the cached
 * official LWJGL 2.9.0/2.9.0-util jars and run through Launch with only the bridge jar and
 * host LWJGL 3 jars on the system classpath; the extra FixtureLib jar arrives through
 * -Dmcnx.legacy.gameClasspath.
 */
public final class Main {
    private Main() {}

    private static float maxIdentityError(Matrix4f m) {
        float[] actual = {
            m.m00, m.m01, m.m02, m.m03,
            m.m10, m.m11, m.m12, m.m13,
            m.m20, m.m21, m.m22, m.m23,
            m.m30, m.m31, m.m32, m.m33
        };
        float[] expected = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
        float worst = 0f;
        for (int i = 0; i < actual.length; i++) worst = Math.max(worst, Math.abs(actual[i] - expected[i]));
        return worst;
    }

    private static float maxIdentityError(Matrix3f m) {
        float[] actual = {
            m.m00, m.m01, m.m02,
            m.m10, m.m11, m.m12,
            m.m20, m.m21, m.m22
        };
        float[] expected = {1,0,0, 0,1,0, 0,0,1};
        float worst = 0f;
        for (int i = 0; i < actual.length; i++) worst = Math.max(worst, Math.abs(actual[i] - expected[i]));
        return worst;
    }

    private static String readResource(String name) throws Exception {
        try (InputStream in = Main.class.getResourceAsStream(name)) {
            return in == null ? "missing" : new String(in.readAllBytes(), StandardCharsets.UTF_8);
        }
    }

    private static String recorderDump() {
        try {
            Class<?> recorder = Class.forName("mcnx.test.Recorder");
            return String.valueOf(recorder.getMethod("dump").invoke(null));
        } catch (Throwable t) {
            return "absent:" + t;
        }
    }

    public static void main(String[] args) throws Exception {
        String gameDirArg = null;
        int widthCount = 0, heightCount = 0;
        for (int i = 0; i < args.length; i++) {
            if (args[i].equals("--gameDir") && i + 1 < args.length) gameDirArg = args[i + 1];
            if (args[i].equals("--width")) widthCount++;
            if (args[i].equals("--height")) heightCount++;
        }
        Path resultDir = gameDirArg != null ? Path.of(gameDirArg)
                : Path.of(System.getProperty("mcnx.fixture.dir", "."));
        Files.createDirectories(resultDir);

        StringBuilder out = new StringBuilder();
        out.append("args=").append(String.join("|", args)).append('\n');
        out.append("widthCount=").append(widthCount).append('\n');
        out.append("heightCount=").append(heightCount).append('\n');
        out.append("lib=").append(FixtureLib.message()).append('\n');
        out.append("resource=").append(readResource("/fixture-main.txt")).append('\n');
        out.append("gameClasspath=").append(System.getProperty("mcnx.legacy.gameClasspath", "")).append('\n');

        out.append("alCreated=").append(AL.isCreated()).append('\n');
        AL.destroy();
        out.append("glError=").append(Util.translateGLErrorString(1280)).append('\n');
        Util.checkGLError();
        out.append("dispatch=").append(DispatchChecks.run()).append('\n');
        out.append("rec=").append(recorderDump()).append('\n');

        Display.setTitle("LegacyFixture");
        int iconCount = Display.setIcon(new ByteBuffer[]{BufferUtils.createByteBuffer(16 * 16 * 4)});
        Display.setResizable(false);
        DisplayMode dm = Display.getDisplayMode();
        out.append("display=").append(Display.getTitle()).append(',')
                .append(dm.getWidth()).append('x').append(dm.getHeight()).append(',')
                .append(Display.getWidth()).append('x').append(Display.getHeight()).append(',')
                .append(iconCount).append(',').append(Display.isResizable()).append(',')
                .append(Display.isCreated()).append(',').append(Display.wasResized()).append('\n');

        out.append("keyboard=").append(Keyboard.getKeyName(30)).append(',')
                .append(Keyboard.getKeyName(57)).append(',')
                .append(Keyboard.getKeyIndex("SPACE")).append(',')
                .append(Keyboard.getKeyCount()).append(',')
                .append(Keyboard.isKeyDown(30)).append('\n');

        Mouse.create();
        Mouse.setGrabbed(true);
        out.append("mouse=").append(Mouse.isCreated()).append(',')
                .append(Mouse.isGrabbed()).append(',')
                .append(Mouse.getEventX()).append(',')
                .append(Mouse.getDX()).append(',')
                .append(Mouse.getDWheel()).append('\n');
        Mouse.destroy();

        Controllers.create();
        out.append("controllers=").append(Controllers.isCreated()).append(',')
                .append(Controllers.getControllerCount()).append('\n');
        Controllers.destroy();

        Cursor cursor = new Cursor(16, 16, 0, 0, 1,
                IntBuffer.wrap(new int[256]), IntBuffer.wrap(new int[]{10}));
        out.append("cursor=").append(Cursor.getMinCursorSize()).append(',')
                .append(Cursor.getMaxCursorSize()).append(',')
                .append(Cursor.getCapabilities()).append('\n');
        cursor.destroy();

        PixelFormat pf = new PixelFormat().withDepthBits(24).withStencilBits(8)
                .withAlphaBits(8).withSamples(4);
        out.append("pixelFormat=").append(pf.getDepthBits()).append(',')
                .append(pf.getStencilBits()).append(',').append(pf.getAlphaBits()).append(',')
                .append(pf.getSamples()).append('\n');

        out.append("glu=").append(GLU.gluGetString(GLU.GLU_VERSION)).append(',')
                .append(GLU.gluCheckExtension("GL_ARB_test", "GL_ARB_test GL_EXT_other")).append(',')
                .append(GLU.gluErrorString(1280)).append('\n');
        out.append("sys=").append(Sys.getTimerResolution()).append(',')
                .append(Sys.is64Bit()).append(',').append(Sys.getVersion() != null).append('\n');

        Matrix4f translate = new Matrix4f();
        translate.translate(new Vector3f(1, 2, 3));
        float translateM30 = translate.m30, translateM31 = translate.m31, translateM32 = translate.m32;
        translate.rotate(0.5f, new Vector3f(0, 0, 1));
        out.append("translate=").append(translateM30).append(',').append(translateM31).append(',')
                .append(translateM32).append(',')
                .append(translate.m30).append(',').append(translate.m31).append(',')
                .append(translate.m32).append(',').append(translate.m33).append('\n');

        Matrix4f m4 = new Matrix4f();
        m4.m00 = 2; m4.m01 = 1; m4.m02 = 0; m4.m03 = 0;
        m4.m10 = 0; m4.m11 = 3; m4.m12 = 1; m4.m13 = 0;
        m4.m20 = 1; m4.m21 = 0; m4.m22 = 4; m4.m23 = 0;
        m4.m30 = 5; m4.m31 = 6; m4.m32 = 7; m4.m33 = 1;
        float det4 = m4.determinant();
        Matrix4f inv4 = Matrix4f.invert(m4, null);
        Matrix4f prod4 = Matrix4f.mul(m4, inv4, null);
        out.append("matrix4=").append(det4).append(',')
                .append(m4.determinant() * inv4.determinant()).append(',')
                .append(maxIdentityError(prod4)).append('\n');

        Matrix3f m3 = new Matrix3f();
        m3.m00 = 2; m3.m01 = 1; m3.m02 = 0;
        m3.m10 = 0; m3.m11 = 3; m3.m12 = 1;
        m3.m20 = 1; m3.m21 = 0; m3.m22 = 4;
        Matrix3f inv3 = Matrix3f.invert(m3, null);
        Matrix3f prod3 = Matrix3f.mul(m3, inv3, null);
        out.append("matrix3=").append(m3.determinant()).append(',')
                .append(m3.determinant() * inv3.determinant()).append(',')
                .append(maxIdentityError(prod3)).append('\n');

        Matrix4f rot = new Matrix4f();
        rot.rotate((float) (Math.PI / 2.0), new Vector3f(0, 0, 1));
        Quaternion q = Quaternion.setFromMatrix(rot, null);
        out.append("quat=").append(q.x).append(',').append(q.y).append(',')
                .append(q.z).append(',').append(q.w).append(',')
                .append(q.length()).append('\n');

        Files.writeString(resultDir.resolve("main-result.txt"), out.toString());
    }
}
