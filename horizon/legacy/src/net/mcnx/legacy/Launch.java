package net.mcnx.legacy;

import java.awt.Canvas;
import java.io.File;
import java.io.IOException;
import java.lang.classfile.ClassFile;
import java.lang.classfile.ClassTransform;
import java.lang.classfile.MethodModel;
import java.lang.classfile.Opcode;
import java.lang.classfile.constantpool.MethodRefEntry;
import java.lang.classfile.instruction.InvokeInstruction;
import java.lang.constant.ClassDesc;
import java.lang.constant.MethodTypeDesc;
import java.lang.reflect.Constructor;
import java.lang.reflect.Field;
import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.net.URL;
import java.net.URLClassLoader;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HexFormat;
import java.util.LinkedHashMap;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import javax.imageio.ImageIO;

import static java.lang.classfile.ClassFile.ACC_FINAL;
import static java.lang.classfile.ClassFile.ACC_PUBLIC;
import static java.lang.constant.ConstantDescs.*;

public final class Launch {
    private static final String GAME = "net.minecraft.client.Minecraft";
    private static final String MAIN_CLASS = "net.minecraft.client.main.Main";
    private static final String RUBYDUNG_CLASS = "com.mojang.rubydung.RubyDung";
    private static final String MINECRAFT_RUBYDUNG_CLASS = "com.mojang.minecraft.RubyDung";
    // Rewrites in this bridge were validated against the immutable Mojang 1.5.2 client jar only.
    private static final String VALIDATED_152_SHA1 = "465378c9dc2f779ae1d6e8046ebc46fb53a57968";
    private static final String GAME_CLASSPATH_PROPERTY = "mcnx.legacy.gameClasspath";
    private static final ClassFile CLASS_FILE = ClassFile.of();
    private static final byte[] LWJGL_MARKER = "org/lwjgl/".getBytes(StandardCharsets.US_ASCII);
    private static final ClassDesc BINDINGS = ClassDesc.of("net.mcnx.legacy.LegacyBindings");
    private static final ClassDesc CD_SYSTEM = ClassDesc.of("java.lang.System");
    private static final ClassDesc CD_PRINT_STREAM = ClassDesc.of("java.io.PrintStream");
    private static final Set<String> GL11_ALIASES = Set.of(
            "glColorPointer(IZILjava/nio/ByteBuffer;)V",
            "glColorPointer(IILjava/nio/FloatBuffer;)V",
            "glFog(ILjava/nio/FloatBuffer;)V", "glGetFloat(ILjava/nio/FloatBuffer;)V",
            "glGetInteger(ILjava/nio/IntBuffer;)V", "glLight(IILjava/nio/FloatBuffer;)V",
            "glLightModel(ILjava/nio/FloatBuffer;)V", "glMultMatrix(Ljava/nio/FloatBuffer;)V",
            "glNormalPointer(ILjava/nio/ByteBuffer;)V",
            "glTexCoordPointer(IILjava/nio/FloatBuffer;)V", "glTexCoordPointer(IILjava/nio/ShortBuffer;)V",
            "glTexEnv(IILjava/nio/FloatBuffer;)V", "glTexGen(IILjava/nio/FloatBuffer;)V",
            "glVertexPointer(IILjava/nio/FloatBuffer;)V");
    private static final Set<String> GL20_ALIASES = Set.of(
            "glShaderSource(ILjava/nio/ByteBuffer;)V",
            "glUniform1(ILjava/nio/FloatBuffer;)V", "glUniform1(ILjava/nio/IntBuffer;)V",
            "glUniform2(ILjava/nio/FloatBuffer;)V", "glUniform2(ILjava/nio/IntBuffer;)V",
            "glUniform3(ILjava/nio/FloatBuffer;)V", "glUniform3(ILjava/nio/IntBuffer;)V",
            "glUniform4(ILjava/nio/FloatBuffer;)V", "glUniform4(ILjava/nio/IntBuffer;)V",
            "glUniformMatrix2(IZLjava/nio/FloatBuffer;)V",
            "glUniformMatrix3(IZLjava/nio/FloatBuffer;)V",
            "glUniformMatrix4(IZLjava/nio/FloatBuffer;)V");
    private static final Set<String> ARB_SHADER_ALIASES = Set.of(
            "glShaderSourceARB(ILjava/nio/ByteBuffer;)V",
            "glUniform1ARB(ILjava/nio/FloatBuffer;)V", "glUniform1ARB(ILjava/nio/IntBuffer;)V",
            "glUniform2ARB(ILjava/nio/FloatBuffer;)V", "glUniform2ARB(ILjava/nio/IntBuffer;)V",
            "glUniform3ARB(ILjava/nio/FloatBuffer;)V", "glUniform3ARB(ILjava/nio/IntBuffer;)V",
            "glUniform4ARB(ILjava/nio/FloatBuffer;)V", "glUniform4ARB(ILjava/nio/IntBuffer;)V",
            "glUniformMatrix2ARB(IZLjava/nio/FloatBuffer;)V",
            "glUniformMatrix3ARB(IZLjava/nio/FloatBuffer;)V",
            "glUniformMatrix4ARB(IZLjava/nio/FloatBuffer;)V");

    private Launch() {}

    private static boolean needsBridge(String owner, String name, String descriptor) {
        String member = name + descriptor;
        return switch (owner) {
            case "org/lwjgl/opengl/GL11" -> GL11_ALIASES.contains(member);
            case "org/lwjgl/opengl/GL20" -> GL20_ALIASES.contains(member);
            case "org/lwjgl/opengl/ARBShaderObjects" -> ARB_SHADER_ALIASES.contains(member);
            case "org/lwjgl/opengl/ARBOcclusionQuery" ->
                    name.equals("glGetQueryObjectuARB") && descriptor.equals("(IILjava/nio/IntBuffer;)V");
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

    /**
     * Rewrites descriptor-mismatched LWJGL 2 calls to LegacyBindings. The 1.5.2-specific class
     * rewrites (the aus downloader and bge fallback texture) are gated by validated152 and are
     * never applied to generalized clients.
     */
    static byte[] bridgeClass(String className, byte[] original, boolean validated152) {
        if (validated152 && className.equals("aus")) return useLocalResources(original);
        boolean missingTexture = validated152 && className.equals("bge");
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
                // The 1.5.2 fallback texture's decorative text requires desktop fontconfig.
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
        private final boolean validated152;

        GameLoader(URL[] jars, boolean validated152) {
            super(jars, Launch.class.getClassLoader());
            this.validated152 = validated152;
        }

        @Override
        protected Class<?> findClass(String name) throws ClassNotFoundException {
            URL resource = findResource(name.replace('.', '/') + ".class");
            if (resource == null) throw new ClassNotFoundException(name);
            try (var stream = resource.openStream()) {
                byte[] bytes = bridgeClass(name, stream.readAllBytes(), validated152);
                return defineClass(name, bytes, 0, bytes.length);
            } catch (IOException e) {
                throw new ClassNotFoundException(name, e);
            }
        }

        Class<?> defineGenerated(String name, byte[] bytes) {
            return defineClass(name, bytes, 0, bytes.length);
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

    private static void launchClassic152(String[] args) throws Exception {
        if (args.length != 5) throw new IllegalArgumentException("Expected game jar, utility jar, game directory, user and height");
        Path gameJar = Path.of(args[0]);
        if (!Files.isRegularFile(gameJar))
            throw new IllegalArgumentException("Validated 1.5.2 game jar is missing: " + gameJar);
        // Scope all 1.5.2-specific class rewrites (aus downloader, bge fallback texture and the
        // obfuscated Minecraft fields below) to the exact Mojang client jar digest they were validated on.
        String jarDigest = HexFormat.of().formatHex(MessageDigest.getInstance("SHA-1").digest(Files.readAllBytes(gameJar)));
        boolean validated152 = VALIDATED_152_SHA1.equalsIgnoreCase(jarDigest);
        if (!validated152) {
            throw new IllegalStateException("Unvalidated legacy client jar SHA-1 " + jarDigest
                    + "; this LWJGL 2 bridge is only validated for Mojang 1.5.2 ("
                    + VALIDATED_152_SHA1 + ") for the classic entry, and non-1.5.2 clients must use an explicit legacy-bridge mode");
        }
        Path directory = Path.of(args[2]);
        Files.createDirectories(directory);
        ImageIO.setUseCache(false);
        int height = Integer.parseInt(args[4]);
        URL[] jars = {gameJar.toUri().toURL(), Path.of(args[1]).toUri().toURL()};
        try (GameLoader loader = new GameLoader(jars, validated152)) {
            Thread.currentThread().setContextClassLoader(loader);
            Class<?> game = loader.loadClass(GAME);
            Class<?> applet = loader.loadClass(GAME + "Applet");
            // These are the working directory and session fields in Mojang's unmodified 1.5.2 jar.
            Field workingDirectory;
            Field session;
            try {
                workingDirectory = game.getDeclaredField("an");
                workingDirectory.setAccessible(true);
                session = game.getField("k");
            } catch (ReflectiveOperationException e) {
                throw new IllegalStateException("Validated 1.5.2 client layout mismatch while binding entry fields", e);
            }
            workingDirectory.set(null, directory.toFile());
            Runnable instance = (Runnable) loader.headlessClient()
                    .getConstructor(Canvas.class, applet, int.class, int.class, boolean.class)
                    .newInstance(null, null, height * 16 / 9, height, false);
            session.set(instance, session.getType().getConstructor(String.class, String.class).newInstance(args[3], "-"));
            instance.run();
        }
    }

    private static URL[] gameLoaderUrls(Path gameJar) throws IOException {
        LinkedHashSet<String> seen = new LinkedHashSet<>();
        List<URL> urls = new ArrayList<>();
        String jar = gameJar.toAbsolutePath().normalize().toString();
        seen.add(jar);
        urls.add(Path.of(jar).toUri().toURL());
        String extra = System.getProperty(GAME_CLASSPATH_PROPERTY, "");
        if (!extra.isEmpty()) {
            for (String entry : extra.split(File.pathSeparator, -1)) {
                if (entry.isEmpty()) continue;
                Path path = Path.of(entry);
                if (!Files.isRegularFile(path))
                    throw new IllegalArgumentException("Legacy game library is missing: " + entry);
                String normalized = path.toAbsolutePath().normalize().toString();
                if (seen.add(normalized)) urls.add(Path.of(normalized).toUri().toURL());
            }
        }
        return urls.toArray(URL[]::new);
    }

    private static void invokeMain(ClassLoader loader, String mainClass, String[] gameArgs) throws Exception {
        Class<?> entry = Class.forName(mainClass, true, loader);
        Method main = entry.getMethod("main", String[].class);
        if (!Modifier.isStatic(main.getModifiers()) || main.getReturnType() != void.class)
            throw new IllegalStateException("Entry point " + mainClass + ".main(String[]) is not a static void method");
        try {
            main.invoke(null, (Object) gameArgs);
        } catch (InvocationTargetException e) {
            Throwable cause = e.getCause();
            if (cause instanceof Exception exception) throw exception;
            if (cause instanceof Error error) throw error;
            throw new RuntimeException(cause);
        }
    }

    private static void launchGeneral(String[] args) throws Exception {
        String mode = args[0];
        switch (mode) {
            case "main" -> launchMain(args);
            case "rubydung" -> launchRubyDung(args);
            case "headless" -> launchHeadless(args);
            default -> throw new IllegalArgumentException("Unknown legacy bridge mode: " + mode);
        }
    }

    private static void launchMain(String[] args) throws Exception {
        if (args.length < 6)
            throw new IllegalArgumentException("Expected: main <mainClass> <gameJar> <gameDir> <width> <height> [gameArgs...]");
        String mainClass = args[1];
        if (!MAIN_CLASS.equals(mainClass))
            throw new IllegalArgumentException("Unsupported generalized main entry point: " + mainClass
                    + " (validated: " + MAIN_CLASS + ")");
        Path gameJar = Path.of(args[2]);
        if (!Files.isRegularFile(gameJar))
            throw new IllegalArgumentException("Generalized legacy client jar is missing: " + gameJar);
        Path directory = Path.of(args[3]);
        Files.createDirectories(directory);
        ImageIO.setUseCache(false);
        int width = Integer.parseInt(args[4]);
        int height = Integer.parseInt(args[5]);
        if (width <= 0 || height <= 0)
            throw new IllegalArgumentException("Display dimensions must be positive: " + width + "x" + height);
        List<String> gameArgs = new ArrayList<>(Arrays.asList(args).subList(6, args.length));
        if (!hasOption(gameArgs, "--width")) {
            gameArgs.add("--width");
            gameArgs.add(Integer.toString(width));
        }
        if (!hasOption(gameArgs, "--height")) {
            gameArgs.add("--height");
            gameArgs.add(Integer.toString(height));
        }
        GameLoader loader = new GameLoader(gameLoaderUrls(gameJar), false);
        Thread.currentThread().setContextClassLoader(loader);
        invokeMain(loader, mainClass, gameArgs.toArray(String[]::new));
        // Keep the loader open: the client and its worker threads may outlive main().
    }

    private static boolean hasOption(List<String> args, String option) {
        for (String arg : args) {
            if (arg.equals(option) || arg.startsWith(option + "=")) return true;
        }
        return false;
    }

    private static void launchRubyDung(String[] args) throws Exception {
        if (args.length < 4)
            throw new IllegalArgumentException("Expected: rubydung <mainClass> <gameJar> <gameDir>");
        String mainClass = args[1];
        if (!RUBYDUNG_CLASS.equals(mainClass) && !MINECRAFT_RUBYDUNG_CLASS.equals(mainClass))
            throw new IllegalArgumentException("Unsupported RubyDung entry point: " + mainClass
                    + " (validated: " + RUBYDUNG_CLASS + ", " + MINECRAFT_RUBYDUNG_CLASS + ")");
        Path gameJar = Path.of(args[2]);
        if (!Files.isRegularFile(gameJar))
            throw new IllegalArgumentException("RubyDung client jar is missing: " + gameJar);
        Path directory = Path.of(args[3]);
        Files.createDirectories(directory);
        ImageIO.setUseCache(false);
        GameLoader loader = new GameLoader(gameLoaderUrls(gameJar), false);
        Thread.currentThread().setContextClassLoader(loader);
        invokeMain(loader, mainClass, new String[0]);
        // RubyDung.main starts a non-daemon game thread and returns. The URL loader must stay open
        // for classes and resources loaded by that thread.
    }

    private static String descriptor(Class<?> type) {
        if (type == void.class) return "V";
        if (type == boolean.class) return "Z";
        if (type == byte.class) return "B";
        if (type == short.class) return "S";
        if (type == char.class) return "C";
        if (type == int.class) return "I";
        if (type == long.class) return "J";
        if (type == float.class) return "F";
        if (type == double.class) return "D";
        if (type.isArray()) return "[" + descriptor(type.getComponentType());
        return "L" + type.getName().replace('.', '/') + ";";
    }

    private static String methodDescriptor(Method method) {
        StringBuilder result = new StringBuilder("(");
        for (Class<?> parameter : method.getParameterTypes()) result.append(descriptor(parameter));
        return result.append(')').append(descriptor(method.getReturnType())).toString();
    }

    private static boolean looksLikeSessionType(Class<?> type) {
        // Pre-1.6 Session holders are plain data classes with the (String,String) constructor
        // and no instance accessors. Other holders with the same constructor (for example the
        // ServerData entry in 1.4.7) expose accessor methods and must not be selected.
        for (Method method : type.getDeclaredMethods()) {
            if (method.isSynthetic() || method.isBridge()) continue;
            if (Modifier.isStatic(method.getModifiers())) continue;
            return false;
        }
        return true;
    }

    private static List<Method> unimplementedAbstractMethods(Class<?> type) {
        Map<String, Method> abstractMethods = new LinkedHashMap<>();
        Set<String> concreteMethods = new LinkedHashSet<>();
        for (Class<?> current = type; current != null && current != Object.class; current = current.getSuperclass()) {
            for (Method method : current.getDeclaredMethods()) {
                if (method.isSynthetic() || method.isBridge()) continue;
                String key = method.getName() + methodDescriptor(method);
                int modifiers = method.getModifiers();
                if (!Modifier.isAbstract(modifiers) && !Modifier.isStatic(modifiers) && !Modifier.isPrivate(modifiers))
                    concreteMethods.add(key);
                if (Modifier.isAbstract(modifiers) && !Modifier.isStatic(modifiers) && !Modifier.isPrivate(modifiers))
                    abstractMethods.putIfAbsent(key, method);
            }
        }
        for (Method method : type.getMethods()) {
            if (method.isSynthetic() || method.isBridge()) continue;
            int modifiers = method.getModifiers();
            if (Modifier.isAbstract(modifiers) && !Modifier.isStatic(modifiers)) {
                String key = method.getName() + methodDescriptor(method);
                abstractMethods.putIfAbsent(key, method);
            }
        }
        List<Method> result = new ArrayList<>();
        for (var entry : abstractMethods.entrySet()) {
            if (!concreteMethods.contains(entry.getKey())) result.add(entry.getValue());
        }
        return result;
    }

    private static byte[] generateHeadlessSubclass(Class<?> game, Constructor<?> constructor, List<Method> abstractMethods) {
        String packageName = game.getPackageName();
        String generatedName = (packageName.isEmpty() ? "" : packageName + ".") + "McnxHeadlessClient";
        ClassDesc superDesc = ClassDesc.of(game.getName());
        ClassDesc generatedDesc = ClassDesc.of(generatedName);
        StringBuilder constructorDescriptor = new StringBuilder("(");
        for (Class<?> parameter : constructor.getParameterTypes()) constructorDescriptor.append(descriptor(parameter));
        constructorDescriptor.append(")V");
        MethodTypeDesc constructorType = MethodTypeDesc.ofDescriptor(constructorDescriptor.toString());
        Class<?>[] constructorParams = constructor.getParameterTypes();
        return CLASS_FILE.build(generatedDesc, builder -> {
            builder.withFlags(ACC_PUBLIC | ACC_FINAL).withSuperclass(superDesc);
            builder.withMethodBody("<init>", constructorType, ACC_PUBLIC, code -> {
                code.aload(0);
                int count = constructorParams.length;
                for (int i = 0; i < count; i++) {
                    Class<?> parameter = constructorParams[i];
                    if (!parameter.isPrimitive()) {
                        code.aconst_null();
                    } else if (parameter == int.class && (i == count - 3 || i == count - 2)) {
                        code.iload(1 + i);
                    } else if (parameter == boolean.class || parameter == int.class) {
                        code.iconst_0();
                    } else {
                        throw new IllegalStateException("Unsupported constructor parameter " + parameter.getName());
                    }
                }
                code.invokespecial(superDesc, "<init>", constructorType).return_();
            });
            for (Method method : abstractMethods) {
                MethodTypeDesc methodType = MethodTypeDesc.ofDescriptor(methodDescriptor(method));
                builder.withMethodBody(method.getName(), methodType, ACC_PUBLIC, code -> code
                        .getstatic(CD_SYSTEM, "err", CD_PRINT_STREAM)
                        .aload(1)
                        .invokestatic(ClassDesc.of("java.lang.String"), "valueOf",
                                MethodTypeDesc.of(CD_String, CD_Object))
                        .invokevirtual(CD_PRINT_STREAM, "println", MethodTypeDesc.of(CD_void, CD_String))
                        .iconst_1()
                        .invokestatic(CD_SYSTEM, "exit", MethodTypeDesc.of(CD_void, CD_int))
                        .return_());
            }
        });
    }

    private static void launchHeadless(String[] args) throws Exception {
        if (args.length != 7)
            throw new IllegalArgumentException("Expected: headless <targetClass> <gameJar> <gameDir> <width> <height> <username>");
        String targetClass = args[1];
        if (!GAME.equals(targetClass))
            throw new IllegalArgumentException("Unsupported legacy headless entry class: " + targetClass
                    + " (validated: " + GAME + ")");
        Path gameJar = Path.of(args[2]);
        if (!Files.isRegularFile(gameJar))
            throw new IllegalArgumentException("Legacy client jar is missing: " + gameJar);
        Path directory = Path.of(args[3]);
        Files.createDirectories(directory);
        ImageIO.setUseCache(false);
        int width = Integer.parseInt(args[4]);
        int height = Integer.parseInt(args[5]);
        String username = args[6];
        if (width <= 0 || height <= 0)
            throw new IllegalArgumentException("Display dimensions must be positive: " + width + "x" + height);
        GameLoader loader = new GameLoader(gameLoaderUrls(gameJar), false);
        Thread.currentThread().setContextClassLoader(loader);
        Class<?> game = Class.forName(targetClass, true, loader);
        if (game.isInterface() || game.isEnum() || Modifier.isFinal(game.getModifiers()))
            throw new IllegalStateException("Legacy client layout mismatch: " + targetClass + " cannot be subclassed");

        Field workingDirectory = null;
        for (Field field : game.getDeclaredFields()) {
            if (Modifier.isStatic(field.getModifiers()) && field.getType() == File.class) {
                if (workingDirectory != null)
                    throw new IllegalStateException("Legacy client layout mismatch: multiple static File working-directory fields in "
                            + targetClass);
                workingDirectory = field;
            }
        }
        if (workingDirectory == null)
            throw new IllegalStateException("Legacy client layout mismatch: no static File working-directory field in " + targetClass);
        if (Modifier.isFinal(workingDirectory.getModifiers()))
            throw new IllegalStateException("Legacy client layout mismatch: working-directory field is final in " + targetClass);
        workingDirectory.setAccessible(true);
        workingDirectory.set(null, directory.toFile());

        Constructor<?> clientConstructor = null;
        for (Constructor<?> candidate : game.getDeclaredConstructors()) {
            if (Modifier.isPrivate(candidate.getModifiers()) || candidate.isSynthetic()) continue;
            Class<?>[] params = candidate.getParameterTypes();
            if (params.length < 3) continue;
            if (params[params.length - 3] != int.class || params[params.length - 2] != int.class
                    || params[params.length - 1] != boolean.class) continue;
            boolean supported = true;
            for (int i = 0; i < params.length - 3; i++) {
                if (params[i].isPrimitive()) {
                    supported = false;
                    break;
                }
            }
            for (int i = params.length - 3; i < params.length - 1 && supported; i++)
                if (params[i] != int.class) supported = false;
            if (!supported) continue;
            if (clientConstructor != null)
                throw new IllegalStateException("Legacy client layout mismatch: multiple client constructors in " + targetClass);
            clientConstructor = candidate;
        }
        if (clientConstructor == null)
            throw new IllegalStateException("Legacy client layout mismatch: no (..., int width, int height, boolean) constructor in "
                    + targetClass);

        Field sessionField = null;
        Constructor<?> sessionConstructor = null;
        for (Field field : game.getDeclaredFields()) {
            if (Modifier.isStatic(field.getModifiers()) || field.getType().isPrimitive()) continue;
            if (!looksLikeSessionType(field.getType())) continue;
            try {
                Constructor<?> candidate = field.getType().getConstructor(String.class, String.class);
                if (sessionField != null)
                    throw new IllegalStateException("Legacy client layout mismatch: multiple session fields in " + targetClass);
                sessionField = field;
                sessionConstructor = candidate;
            } catch (NoSuchMethodException ignored) {
                // Not a session field.
            }
        }
        if (sessionField == null)
            throw new IllegalStateException("Legacy client layout mismatch: no session field with (String,String) constructor in "
                    + targetClass);
        sessionField.setAccessible(true);

        List<Method> abstractMethods = unimplementedAbstractMethods(game);
        if (abstractMethods.isEmpty())
            throw new IllegalStateException("Legacy client layout mismatch: " + targetClass
                    + " has no abstract crash-report entry to implement");
        for (Method method : abstractMethods) {
            if (method.getReturnType() != void.class || method.getParameterCount() != 1
                    || method.getParameterTypes()[0].isPrimitive())
                throw new IllegalStateException("Legacy client layout mismatch: unsupported abstract method "
                        + method.getName() + methodDescriptor(method) + " in " + targetClass);
        }

        byte[] generated = generateHeadlessSubclass(game, clientConstructor, abstractMethods);
        String generatedName = (game.getPackageName().isEmpty() ? "" : game.getPackageName() + ".") + "McnxHeadlessClient";
        Class<?> subclass = loader.defineGenerated(generatedName, generated);
        Class<?>[] params = clientConstructor.getParameterTypes();
        Object[] arguments = new Object[params.length];
        java.awt.Component headlessComponent = new HeadlessComponent(width, height);
        for (int i = 0; i < params.length; i++) {
            Class<?> parameter = params[i];
            if (parameter == int.class && i == params.length - 3) arguments[i] = width;
            else if (parameter == int.class && i == params.length - 2) arguments[i] = height;
            else if (parameter == int.class) arguments[i] = 0;
            else if (parameter == boolean.class) arguments[i] = Boolean.FALSE;
            else if (parameter == java.awt.Component.class) arguments[i] = headlessComponent;
            else arguments[i] = null;
        }
        Object instance;
        try {
            instance = subclass.getConstructor(params).newInstance(arguments);
        } catch (InvocationTargetException e) {
            Throwable cause = e.getCause();
            if (cause instanceof Exception exception) throw exception;
            if (cause instanceof Error error) throw error;
            throw new RuntimeException(cause);
        }
        Object session = sessionConstructor.newInstance(username, "-");
        sessionField.set(instance, session);
        if (!(instance instanceof Runnable runnable))
            throw new IllegalStateException("Legacy client layout mismatch: " + targetClass + " is not Runnable");
        runnable.run();
    }

    private static final class HeadlessComponent extends java.awt.Component {
        private final int fallbackWidth;
        private final int fallbackHeight;

        HeadlessComponent(int fallbackWidth, int fallbackHeight) {
            this.fallbackWidth = fallbackWidth;
            this.fallbackHeight = fallbackHeight;
        }

        @Override
        public int getWidth() {
            int displayWidth = org.lwjgl.opengl.Display.getWidth();
            return displayWidth > 0 ? displayWidth : fallbackWidth;
        }

        @Override
        public int getHeight() {
            int displayHeight = org.lwjgl.opengl.Display.getHeight();
            return displayHeight > 0 ? displayHeight : fallbackHeight;
        }

        @Override
        public boolean isDisplayable() { return true; }

        @Override
        public boolean isShowing() { return true; }
    }

    public static void main(String[] args) throws Exception {
        if (args.length > 0 && (args[0].equals("main") || args[0].equals("rubydung") || args[0].equals("headless"))) {
            launchGeneral(args);
            return;
        }
        launchClassic152(args);
    }
}
