package fixture;

import java.nio.ByteBuffer;
import java.nio.FloatBuffer;
import java.nio.IntBuffer;
import java.nio.ShortBuffer;
import java.nio.charset.StandardCharsets;
import org.lwjgl.BufferUtils;
import org.lwjgl.opengl.ARBOcclusionQuery;
import org.lwjgl.opengl.ARBShaderObjects;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL20;
import org.lwjgl.openal.AL10;

/**
 * Compiled against the cached official LWJGL 2.9.0 jar, then loaded through Launch's
 * GameLoader so every descriptor-mismatched call below is rewritten to LegacyBindings and
 * dispatched to the host recording GL20/GL11/ARB/AL10 stand-ins.
 */
public final class DispatchChecks {
    private DispatchChecks() {}

    public static String run() {
        FloatBuffer f = BufferUtils.createFloatBuffer(16);
        f.put(1.25f).position(0);
        IntBuffer i = BufferUtils.createIntBuffer(16);
        i.put(7).position(0);
        ShortBuffer s = BufferUtils.createShortBuffer(16);
        s.put((short) 3).position(0);
        ByteBuffer b = BufferUtils.createByteBuffer(16);
        b.put((byte) 9).position(0);

        GL11.glColorPointer(4, true, 8, b);
        GL11.glColorPointer(4, 8, f);
        GL11.glFog(GL11.GL_FOG, f);
        GL11.glGetFloat(GL11.GL_FOG_DENSITY, f);
        GL11.glGetInteger(GL11.GL_VIEWPORT, i);
        GL11.glLight(GL11.GL_LIGHT0, GL11.GL_POSITION, f);
        GL11.glLightModel(GL11.GL_LIGHT_MODEL_AMBIENT, f);
        GL11.glMultMatrix(f);
        GL11.glNormalPointer(12, b);
        GL11.glTexCoordPointer(2, 8, f);
        GL11.glTexCoordPointer(2, 8, s);
        GL11.glTexEnv(GL11.GL_TEXTURE_ENV, GL11.GL_TEXTURE_ENV_COLOR, f);
        GL11.glTexGen(GL11.GL_S, GL11.GL_EYE_PLANE, f);
        GL11.glVertexPointer(3, 12, f);

        ByteBuffer source = ByteBuffer.wrap("void main() {}\0ignored".getBytes(StandardCharsets.UTF_8));
        GL20.glShaderSource(7, source);
        GL20.glUniform1(10, f);
        GL20.glUniform1(11, i);
        GL20.glUniform2(12, f);
        GL20.glUniform2(13, i);
        GL20.glUniform3(14, f);
        GL20.glUniform3(15, i);
        GL20.glUniform4(16, f);
        GL20.glUniform4(17, i);
        GL20.glUniformMatrix2(18, false, f);
        GL20.glUniformMatrix3(19, true, f);
        GL20.glUniformMatrix4(20, false, f);

        ByteBuffer arbSource = ByteBuffer.wrap("arb source\0tail".getBytes(StandardCharsets.UTF_8));
        ARBShaderObjects.glShaderSourceARB(8, arbSource);
        ARBShaderObjects.glUniform1ARB(21, f);
        ARBShaderObjects.glUniform1ARB(22, i);
        ARBShaderObjects.glUniform2ARB(23, f);
        ARBShaderObjects.glUniform2ARB(24, i);
        ARBShaderObjects.glUniform3ARB(25, f);
        ARBShaderObjects.glUniform3ARB(26, i);
        ARBShaderObjects.glUniform4ARB(27, f);
        ARBShaderObjects.glUniform4ARB(28, i);
        ARBShaderObjects.glUniformMatrix2ARB(29, false, f);
        ARBShaderObjects.glUniformMatrix3ARB(30, true, f);
        ARBShaderObjects.glUniformMatrix4ARB(31, false, f);
        ARBOcclusionQuery.glGetQueryObjectuARB(5, 0, i);

        AL10.alListener(4111, f);
        AL10.alSource(3, 4106, f);
        AL10.alSourceStop(i);
        return "dispatched";
    }
}
