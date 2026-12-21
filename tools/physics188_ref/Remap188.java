import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Enumeration;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.TreeMap;
import java.util.jar.JarEntry;
import java.util.jar.JarFile;
import java.util.jar.JarOutputStream;
import org.objectweb.asm.ClassReader;
import org.objectweb.asm.ClassWriter;
import org.objectweb.asm.commons.ClassRemapper;
import org.objectweb.asm.commons.Remapper;

/**
 * Renames the official (obfuscated) 1.8.8 client.jar to MCP names, touching
 * nothing but names: the bytecode the oracle runs stays Mojang's own.
 *
 * Usage: java Remap188 client.jar joined.srg methods.csv fields.csv out.jar
 *
 * joined.srg maps each declared member (notch -> searge), the CSVs map searge
 * names to readable ones. A reference through a subclass owner is resolved by
 * walking the superclass/interface chain of the jar, like the JVM does.
 */
public final class Remap188 {
    private final Map<String, String> classes = new HashMap<>();
    private final Map<String, String> fields = new HashMap<>();
    private final Map<String, String> methods = new HashMap<>();
    private final Map<String, String> readable = new HashMap<>();
    private final Map<String, String[]> parents = new HashMap<>();

    public static void main(final String[] args) throws Exception {
        new Remap188().run(args);
    }

    private void run(final String[] args) throws IOException {
        readCsv(Path.of(args[2]));
        readCsv(Path.of(args[3]));
        readSrg(Path.of(args[1]));
        final Map<String, byte[]> input = new TreeMap<>();
        try (JarFile jar = new JarFile(args[0])) {
            for (final Enumeration<JarEntry> e = jar.entries(); e.hasMoreElements();) {
                final JarEntry entry = e.nextElement();
                if (entry.isDirectory() || entry.getName().startsWith("META-INF/")) continue;
                try (InputStream in = jar.getInputStream(entry)) {
                    input.put(entry.getName(), readAll(in));
                }
            }
        }
        for (final Map.Entry<String, byte[]> e : input.entrySet()) {
            if (!e.getKey().endsWith(".class")) continue;
            final ClassReader reader = new ClassReader(e.getValue());
            final List<String> up = new ArrayList<>();
            if (reader.getSuperName() != null) up.add(reader.getSuperName());
            for (final String i : reader.getInterfaces()) up.add(i);
            parents.put(reader.getClassName(), up.toArray(new String[0]));
        }
        final Remapper remapper = new Remapper() {
            @Override
            public String map(final String name) {
                return classes.getOrDefault(name, name);
            }

            @Override
            public String mapFieldName(final String owner, final String name, final String desc) {
                return lookup(fields, owner, name, name);
            }

            @Override
            public String mapMethodName(final String owner, final String name, final String desc) {
                if (name.startsWith("<")) return name;
                return lookup(methods, owner, name + desc, name);
            }
        };
        int count = 0;
        try (OutputStream raw = Files.newOutputStream(Path.of(args[4]));
             JarOutputStream out = new JarOutputStream(raw)) {
            for (final Map.Entry<String, byte[]> e : input.entrySet()) {
                String name = e.getKey();
                byte[] data = e.getValue();
                if (name.endsWith(".class")) {
                    final ClassReader reader = new ClassReader(data);
                    final ClassWriter writer = new ClassWriter(0);
                    /* Every local is named U+2603 in the official jar: drop the debug tables so a
                     * decompiler can tell the variables apart. Execution is not affected. */
                    reader.accept(new ClassRemapper(writer, remapper), ClassReader.SKIP_DEBUG);
                    data = writer.toByteArray();
                    name = classes.getOrDefault(reader.getClassName(), reader.getClassName()) + ".class";
                    count++;
                }
                final JarEntry entry = new JarEntry(name);
                entry.setTime(0L);
                out.putNextEntry(entry);
                out.write(data);
                out.closeEntry();
            }
        }
        System.err.println("remapped " + count + " classes");
    }

    private String lookup(final Map<String, String> table, final String owner,
        final String member, final String fallback) {
        final String hit = find(table, owner, member);
        return hit != null ? hit : fallback;
    }

    private String find(final Map<String, String> table, final String owner, final String member) {
        final String direct = table.get(owner + '/' + member);
        if (direct != null) return direct;
        final String[] up = parents.get(owner);
        if (up == null) return null;
        for (final String p : up) {
            final String hit = find(table, p, member);
            if (hit != null) return hit;
        }
        return null;
    }

    private void readCsv(final Path path) throws IOException {
        for (final String line : Files.readAllLines(path, StandardCharsets.UTF_8)) {
            final String[] cols = line.split(",", 3);
            if (cols.length >= 2 && (cols[0].startsWith("func_") || cols[0].startsWith("field_"))) {
                readable.put(cols[0], cols[1]);
            }
        }
    }

    private void readSrg(final Path path) throws IOException {
        for (final String line : Files.readAllLines(path, StandardCharsets.UTF_8)) {
            final String[] c = line.split(" ");
            if (c[0].equals("CL:")) {
                classes.put(c[1], c[2]);
            } else if (c[0].equals("FD:")) {
                fields.put(c[1], name(c[2]));
            } else if (c[0].equals("MD:")) {
                methods.put(c[1] + c[2], name(c[3]));
            }
        }
    }

    private String name(final String searge) {
        final String last = searge.substring(searge.lastIndexOf('/') + 1);
        return readable.getOrDefault(last, last);
    }

    private static byte[] readAll(final InputStream in) throws IOException {
        final ByteArrayOutputStream out = new ByteArrayOutputStream();
        final byte[] buffer = new byte[65536];
        for (int n; (n = in.read(buffer)) > 0;) out.write(buffer, 0, n);
        return out.toByteArray();
    }
}
