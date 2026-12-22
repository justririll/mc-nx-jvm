package net.mcnx.legacy;

import java.awt.Canvas;
import java.io.IOException;
import java.lang.classfile.ClassFile;
import java.lang.classfile.ClassTransform;
import java.lang.classfile.MethodModel;
import java.lang.classfile.Opcode;
import java.lang.classfile.constantpool.MethodRefEntry;
import java.lang.classfile.instruction.InvokeInstruction;
import java.lang.constant.ClassDesc;
import java.lang.constant.MethodTypeDesc;
import java.lang.reflect.Field;
import java.net.URL;
import java.net.URLClassLoader;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Arrays;
import java.util.Set;
import javax.imageio.ImageIO;

import static java.lang.classfile.ClassFile.ACC_FINAL;
import static java.lang.classfile.ClassFile.ACC_PUBLIC;
import static java.lang.constant.ConstantDescs.*;

public final class Launch {
    private static final String GAME = "net.minecraft.client.Minecraft";
    private static final ClassFile CLASS_FILE = ClassFile.of();
    private static final byte[] LWJGL_MARKER = "org/lwjgl/".getBytes(StandardCharsets.US_ASCII);
    private static final ClassDesc BINDINGS = ClassDesc.of("net.mcnx.legacy.LegacyBindings");
    private static final Set<String> GL11_ALIASES = Set.of(
            "glColorPointer(IZILjava/nio/ByteBuffer;)V", "glFog(ILjava/nio/FloatBuffer;)V",
            "glGetFloat(ILjava/nio/FloatBuffer;)V", "glGetInteger(ILjava/nio/IntBuffer;)V",
            "glLight(IILjava/nio/FloatBuffer;)V", "glLightModel(ILjava/nio/FloatBuffer;)V",
            "glMultMatrix(Ljava/nio/FloatBuffer;)V", "glNormalPointer(ILjava/nio/ByteBuffer;)V",
            "glTexCoordPointer(IILjava/nio/FloatBuffer;)V", "glTexCoordPointer(IILjava/nio/ShortBuffer;)V",
            "glTexGen(IILjava/nio/FloatBuffer;)V", "glVertexPointer(IILjava/nio/FloatBuffer;)V");

    private Launch() {}

    private static boolean needsBridge(String owner, String name, String descriptor) {
        return switch (owner) {
            case "org/lwjgl/opengl/GL11" -> GL11_ALIASES.contains(name + descriptor);
            case "org/lwjgl/opengl/ARBOcclusionQuery" -> name.equals("glGetQueryObjectuARB");
            case "org/lwjgl/opengl/Util" -> name.equals("translateGLErrorString");
            case "org/lwjgl/openal/AL" -> name.equals("create") || name.equals("isCreated") || name.equals("destroy");
            case "org/lwjgl/openal/AL10" -> name.equals("alListener") || name.equals("alSource")
                    || (name.equals("alSourceStop") && descriptor.equals("(Ljava/nio/IntBuffer;)V"));
            default -> false;
        };
    }

    private static boolean referencesLwjgl(byte[] bytes) {
        for (int p = 0; p + LWJGL_MARKER.length <= bytes.length; p++) {
            if (bytes[p] == LWJGL_MARKER[0] &&
                    Arrays.equals(bytes, p, p + LWJGL_MARKER.length, LWJGL_MARKER, 0, LWJGL_MARKER.length)) return true;
        }
        return false;
    }

    private static byte[] bridgeClass(String className, byte[] original) {
        if (className.equals("aus")) return useLocalResources(original);
        boolean missingTexture = className.equals("bge");
        if (!missingTexture && !referencesLwjgl(original)) return original;
        var model = CLASS_FILE.parse(original);
        boolean transform = missingTexture;
        for (var entry : model.constantPool()) {
            if (entry instanceof MethodRefEntry method &&
                    needsBridge(method.owner().asInternalName(), method.name().stringValue(), method.type().stringValue())) {
                transform = true;
                break;
            }
        }
        if (!transform) return original;
        return CLASS_FILE.transformClass(model, ClassTransform.transformingMethodBodies((code, element) -> {
            if (element instanceof InvokeInstruction call) {
                String owner = call.owner().asInternalName();
                String name = call.name().stringValue();
                String type = call.type().stringValue();
                if (call.opcode() == Opcode.INVOKESTATIC && needsBridge(owner, name, type)) {
                    code.invokestatic(BINDINGS, name, call.typeSymbol());
                    return;
                }
                // The fallback texture's decorative text requires desktop fontconfig.
                if (missingTexture && owner.equals("java/awt/Graphics") && name.equals("drawString")
                        && type.equals("(Ljava/lang/String;II)V")) {
                    code.pop2().pop2();
                    return;
                }
            }
            code.with(element);
        }));
    }

    private static byte[] useLocalResources(byte[] original) {
        ClassDesc downloader = ClassDesc.of("aus");
        ClassDesc file = ClassDesc.of("java.io.File");
        var model = CLASS_FILE.parse(original);
        // The launcher already installed the resources. Use the client's local scan directly.
        return CLASS_FILE.transformClass(model, (builder, element) -> {
            if (element instanceof MethodModel method && method.methodName().equalsString("run")) {
                builder.withMethodBody("run", MethodTypeDesc.of(CD_void), ACC_PUBLIC, code -> code
                        .aload(0).aload(0).getfield(downloader, "a", file).ldc("")
                        .invokespecial(downloader, "a", MethodTypeDesc.of(CD_void, file, CD_String))
                        .return_());
            } else {
                builder.with(element);
            }
        });
    }

    private static final class GameLoader extends URLClassLoader {
        GameLoader(URL[] jars) {
            super(jars, Launch.class.getClassLoader());
        }

        @Override
        protected Class<?> findClass(String name) throws ClassNotFoundException {
            URL resource = findResource(name.replace('.', '/') + ".class");
            if (resource == null) throw new ClassNotFoundException(name);
            try (var stream = resource.openStream()) {
                byte[] bytes = bridgeClass(name, stream.readAllBytes());
                return defineClass(name, bytes, 0, bytes.length);
            } catch (IOException e) {
                throw new ClassNotFoundException(name, e);
            }
        }

        Class<?> headlessClient() {
            String name = "net.minecraft.client.SwitchClient";
            ClassDesc minecraft = ClassDesc.of(GAME);
            ClassDesc report = ClassDesc.of("b");
            ClassDesc printStream = ClassDesc.of("java.io.PrintStream");
            MethodTypeDesc constructor = MethodTypeDesc.of(CD_void, ClassDesc.of("java.awt.Canvas"),
                    ClassDesc.of(GAME + "Applet"), CD_int, CD_int, CD_boolean);

            // The original client is abstract. Its applet subclass shows crash reports in AWT.
            byte[] bytes = CLASS_FILE.build(ClassDesc.of(name), builder -> builder
                    .withFlags(ACC_PUBLIC | ACC_FINAL)
                    .withSuperclass(minecraft)
                    .withMethodBody("<init>", constructor, ACC_PUBLIC, code -> code
                            .aload(0).aload(1).aload(2).iload(3).iload(4).iload(5)
                            .invokespecial(minecraft, "<init>", constructor).return_())
                    .withMethodBody("d", MethodTypeDesc.of(CD_void, report), ACC_PUBLIC, code -> code
                            .getstatic(ClassDesc.of("java.lang.System"), "err", printStream)
                            .aload(1).invokevirtual(report, "e", MethodTypeDesc.of(CD_String))
                            .invokevirtual(printStream, "println", MethodTypeDesc.of(CD_void, CD_String))
                            .iconst_1().invokestatic(ClassDesc.of("java.lang.System"), "exit", MethodTypeDesc.of(CD_void, CD_int))
                            .return_()));
            return defineClass(name, bytes, 0, bytes.length);
        }
    }

    public static void main(String[] args) throws Exception {
        if (args.length != 5) throw new IllegalArgumentException("Expected game jar, utility jar, game directory, user and height");
        Path directory = Path.of(args[2]);
        Files.createDirectories(directory);
        ImageIO.setUseCache(false);
        int height = Integer.parseInt(args[4]);
        URL[] jars = {Path.of(args[0]).toUri().toURL(), Path.of(args[1]).toUri().toURL()};
        try (GameLoader loader = new GameLoader(jars)) {
            Thread.currentThread().setContextClassLoader(loader);
            Class<?> game = loader.loadClass(GAME);
            Class<?> applet = loader.loadClass(GAME + "Applet");
            // These are the working directory and session fields in Mojang's unmodified 1.5.2 jar.
            Field workingDirectory = game.getDeclaredField("an");
            workingDirectory.setAccessible(true);
            workingDirectory.set(null, directory.toFile());
            Runnable instance = (Runnable) loader.headlessClient()
                    .getConstructor(Canvas.class, applet, int.class, int.class, boolean.class)
                    .newInstance(null, null, height * 16 / 9, height, false);
            Field session = game.getField("k");
            session.set(instance, session.getType().getConstructor(String.class, String.class).newInstance(args[3], "-"));
            instance.run();
        }
    }
}
