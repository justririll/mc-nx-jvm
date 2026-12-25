package fixturetest;

import java.lang.classfile.ClassFile;
import java.lang.classfile.ClassModel;
import java.lang.classfile.instruction.InvokeInstruction;
import java.lang.reflect.Method;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Arrays;
import java.util.jar.JarFile;

/** Verifies 1.5.2 class rewrites stay gated and generalized descriptor rewrites apply. */
public final class BridgeGatingTest {
    private BridgeGatingTest() {}

    private static Method bridgeMethod() throws Exception {
        Method m = Class.forName("net.mcnx.legacy.Launch")
                .getDeclaredMethod("bridgeClass", String.class, byte[].class, boolean.class);
        m.setAccessible(true);
        return m;
    }

    private static byte[] jarClass(Path jar, String entry) throws Exception {
        try (JarFile jf = new JarFile(jar.toFile())) {
            var en = jf.getJarEntry(entry);
            if (en == null) throw new IllegalStateException("missing " + entry + " in " + jar);
            return jf.getInputStream(en).readAllBytes();
        }
    }

    private static int invokeCount(byte[] bytes, String owner, String name) throws Exception {
        ClassModel cm = ClassFile.of().parse(bytes);
        int count = 0;
        for (var m : cm.methods()) {
            if (m.code().isEmpty()) continue;
            for (var element : m.code().get()) {
                if (element instanceof InvokeInstruction call
                        && call.owner().asInternalName().equals(owner)
                        && call.name().stringValue().equals(name)) {
                    count++;
                }
            }
        }
        return count;
    }

    public static void main(String[] args) throws Exception {
        if (args.length != 3) {
            throw new IllegalArgumentException("usage: BridgeGatingTest <1.5.2.jar> <DispatchChecks.class> <out>");
        }
        Path client152 = Path.of(args[0]);
        Path dispatchClass = Path.of(args[1]);
        Path out = Path.of(args[2]);
        Method bridge = bridgeMethod();

        byte[] aus = jarClass(client152, "aus.class");
        byte[] ausOff = (byte[]) bridge.invoke(null, "aus", aus, false);
        byte[] ausOn = (byte[]) bridge.invoke(null, "aus", aus, true);

        byte[] bge = jarClass(client152, "bge.class");
        byte[] bgeOff = (byte[]) bridge.invoke(null, "bge", bge, false);
        byte[] bgeOn = (byte[]) bridge.invoke(null, "bge", bge, true);
        int bgeOffDraw = invokeCount(bgeOff, "java/awt/Graphics", "drawString");
        int bgeOnDraw = invokeCount(bgeOn, "java/awt/Graphics", "drawString");

        byte[] dispatch = Files.readAllBytes(dispatchClass);
        byte[] dispatchOff = (byte[]) bridge.invoke(null, "fixture.DispatchChecks", dispatch, false);
        int dispatchOffBindings = 0;
        ClassModel cm = ClassFile.of().parse(dispatchOff);
        for (var m : cm.methods()) {
            if (m.code().isEmpty()) continue;
            for (var element : m.code().get()) {
                if (element instanceof InvokeInstruction call
                        && call.owner().asInternalName().equals("net/mcnx/legacy/LegacyBindings")) {
                    dispatchOffBindings++;
                }
            }
        }

        boolean pass = Arrays.equals(aus, ausOff) && !Arrays.equals(aus, ausOn)
                && !Arrays.equals(bge, bgeOn) && bgeOffDraw > 0 && bgeOnDraw == 0
                && dispatchOffBindings > 10;
        String result = "ausOffEqualsOriginal=" + Arrays.equals(aus, ausOff)
                + "\nausOnDiffers=" + !Arrays.equals(aus, ausOn)
                + "\nbgeOffDrawString=" + bgeOffDraw
                + "\nbgeOnDrawString=" + bgeOnDraw
                + "\nbgeOnDiffers=" + !Arrays.equals(bge, bgeOn)
                + "\ndispatchBindingsCalls=" + dispatchOffBindings
                + "\npass=" + pass + "\n";
        Files.writeString(out, result);
        System.out.print(result);
        if (!pass) System.exit(1);
    }
}
