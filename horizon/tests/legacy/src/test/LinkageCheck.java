import java.lang.classfile.ClassFile;
import java.lang.classfile.ClassModel;
import java.lang.classfile.constantpool.ClassEntry;
import java.lang.classfile.instruction.FieldInstruction;
import java.lang.classfile.instruction.InvokeInstruction;
import java.lang.reflect.Constructor;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.net.URL;
import java.net.URLClassLoader;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashSet;
import java.util.List;
import java.util.Set;
import java.util.TreeSet;
import java.util.jar.JarFile;

/**
 * Applies Launch.bridgeClass to every class in a client jar and resolves every resulting
 * LWJGL/bridge method/field/class reference through reflection against the actual bridge jar
 * and LWJGL 3 jars. Host-only static runtime-linkage proof; does not execute client code.
 */
public final class LinkageCheck {
    private LinkageCheck() {}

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

    private static String constructorDescriptor(Constructor<?> constructor) {
        StringBuilder result = new StringBuilder("(");
        for (Class<?> parameter : constructor.getParameterTypes()) result.append(descriptor(parameter));
        return result.append(")V").toString();
    }

    private static boolean hasMethod(Class<?> type, String name, String desc, Set<Class<?>> seen) {
        if (type == null || !seen.add(type)) return false;
        if (name.equals("<init>")) {
            for (Constructor<?> constructor : type.getDeclaredConstructors()) {
                if (!Modifier.isPrivate(constructor.getModifiers())
                        && constructorDescriptor(constructor).equals(desc)) return true;
            }
            return false;
        }
        for (Method method : type.getDeclaredMethods()) {
            if (!Modifier.isPrivate(method.getModifiers())
                    && method.getName().equals(name) && methodDescriptor(method).equals(desc)) return true;
        }
        if (hasMethod(type.getSuperclass(), name, desc, seen)) return true;
        for (Class<?> iface : type.getInterfaces())
            if (hasMethod(iface, name, desc, seen)) return true;
        return false;
    }

    private static boolean hasField(Class<?> type, String name, String desc, Set<Class<?>> seen) {
        if (type == null || !seen.add(type)) return false;
        for (Field field : type.getDeclaredFields()) {
            if (!Modifier.isPrivate(field.getModifiers())
                    && field.getName().equals(name) && descriptor(field.getType()).equals(desc)) return true;
        }
        if (hasField(type.getSuperclass(), name, desc, seen)) return true;
        for (Class<?> iface : type.getInterfaces())
            if (hasField(iface, name, desc, seen)) return true;
        return false;
    }

    private static Class<?> loadOwner(ClassLoader loader, String owner) {
        try {
            return Class.forName(owner.replace('/', '.'), false, loader);
        } catch (Throwable t) {
            return null;
        }
    }

    private record Ref(String kind, String owner, String name, String desc) {
        public String key() { return kind + "|" + owner + "|" + name + "|" + desc; }
    }

    public static void main(String[] args) throws Exception {
        if (args.length < 4) {
            throw new IllegalArgumentException(
                    "usage: LinkageCheck <true|false> <bridge.jar> <client.jar> <lwjgl jars...>");
        }
        boolean validated152 = Boolean.parseBoolean(args[0]);
        Path bridgeJar = Path.of(args[1]);
        Path clientJar = Path.of(args[2]);
        List<URL> urls = new ArrayList<>();
        urls.add(bridgeJar.toUri().toURL());
        for (int i = 3; i < args.length; i++) urls.add(Path.of(args[i]).toUri().toURL());
        try (URLClassLoader loader = new URLClassLoader(urls.toArray(URL[]::new),
                ClassLoader.getPlatformClassLoader())) {
            Class<?> launch = Class.forName("net.mcnx.legacy.Launch", true, loader);
            Method bridge = launch.getDeclaredMethod("bridgeClass", String.class, byte[].class, boolean.class);
            bridge.setAccessible(true);

            TreeSet<String> missing = new TreeSet<>();
            TreeSet<Ref> refs = new TreeSet<>((a, b) -> a.key().compareTo(b.key()));
            int transformed = 0;
            int classes = 0;
            try (JarFile jf = new JarFile(clientJar.toFile())) {
                var entries = jf.entries();
                while (entries.hasMoreElements()) {
                    var entry = entries.nextElement();
                    if (!entry.getName().endsWith(".class") || entry.getName().equals("module-info.class")) continue;
                    classes++;
                    byte[] original = jf.getInputStream(entry).readAllBytes();
                    String binaryName = entry.getName().substring(0, entry.getName().length() - 6)
                            .replace('/', '.');
                    byte[] bytes = (byte[]) bridge.invoke(null, binaryName, original, validated152);
                    if (!Arrays.equals(original, bytes)) transformed++;
                    ClassModel model = ClassFile.of().parse(bytes);
                    for (var method : model.methods()) {
                        if (method.code().isEmpty()) continue;
                        for (var element : method.code().get()) {
                            if (element instanceof InvokeInstruction call) {
                                String owner = call.owner().asInternalName();
                                if (owner.startsWith("org/lwjgl/") || owner.startsWith("net/mcnx/legacy/"))
                                    refs.add(new Ref("METHOD", owner, call.name().stringValue(),
                                            call.type().stringValue()));
                            } else if (element instanceof FieldInstruction field) {
                                String owner = field.owner().asInternalName();
                                if (owner.startsWith("org/lwjgl/") || owner.startsWith("net/mcnx/legacy/"))
                                    refs.add(new Ref("FIELD", owner, field.name().stringValue(),
                                            field.type().stringValue()));
                            }
                        }
                    }
                    for (var cp : model.constantPool()) {
                        if (cp instanceof ClassEntry ce) {
                            String name = ce.asInternalName();
                            if (name.startsWith("org/lwjgl/") || name.startsWith("net/mcnx/legacy/"))
                                refs.add(new Ref("CLASS", name, "", ""));
                        }
                    }
                }
            }
            for (Ref ref : refs) {
                Class<?> owner = loadOwner(loader, ref.owner());
                if (owner == null) {
                    missing.add("MISSING_CLASS " + ref.owner);
                } else if (ref.kind().equals("METHOD")) {
                    if (!hasMethod(owner, ref.name(), ref.desc(), new HashSet<>()))
                        missing.add("MISSING_METHOD " + ref.owner + "." + ref.name() + ref.desc());
                } else if (ref.kind().equals("FIELD")) {
                    if (!hasField(owner, ref.name(), ref.desc(), new HashSet<>()))
                        missing.add("MISSING_FIELD " + ref.owner + "." + ref.name() + ":" + ref.desc());
                }
            }
            String label = clientJar.getFileName().toString().replace(".jar", "");
            System.out.println("linkage client=" + label + " validated152=" + validated152
                    + " classes=" + classes + " transformed=" + transformed
                    + " refs=" + refs.size() + " missing=" + missing.size());
            for (String m : missing) System.out.println("  " + m);
            if (!missing.isEmpty()) System.exit(1);
        }
    }
}
