/*
 * Oracle of the HIGH unihex font provider (tests/fixtures/font/unihex.txt): the real
 * 26.3 UnihexProvider reads font/unifont.zip with the size_overrides of
 * font/include/unifont.json and reports, for a list of code points, the numbers that the
 * C port must reproduce: the advance of the glyph, its pixel width, left and right column
 * and a hash of its 16 rows masked to those columns. No Mojang data is committed, only
 * the numbers. Arguments: unifont.json unifont.zip out.txt
 * Lines of the fixture:
 *   GLYPH <hex code point> <advance> <width> <left> <right> <hash>
 *   ABSENT <hex code point>
 *   ALL <count> <sum of advances> <xor of hash*31+code point>
 */

import com.google.gson.JsonElement;
import com.google.gson.JsonObject;
import com.google.gson.JsonParser;
import com.mojang.blaze3d.font.UnbakedGlyph;
import com.mojang.serialization.JsonOps;
import java.io.FileInputStream;
import java.io.InputStream;
import java.io.PrintStream;
import java.lang.reflect.Method;
import java.nio.file.Files;
import java.nio.file.Path;
import net.minecraft.client.gui.font.providers.UnihexProvider;

public final class FontOracle {
    private FontOracle() {
    }

    static final int[] SAMPLE = {
        0x20, 0x41, 0x61, 0x7E, 0xA0, 0xE9, 0xFC, 0x131, 0x3B1, 0x416, 0x5D0, 0x627, 0x902, 0xE01,
        0x1D00, 0x1D04, 0x1D07, 0x1D0D, 0x1D18, 0x1D20, 0x262, 0x28F, 0x29F, 0xA730, 0xA731,
        0x2605, 0x2714, 0x2764, 0x1100, 0x314E, 0x3001, 0x3042, 0x30AB, 0x3200, 0x4E00, 0x65E5, 0x672C,
        0x8A9E, 0x9FFF, 0xAC00, 0xD55C, 0xD7AF, 0xF900, 0xFF01, 0xFF21, 0x1F600, 0x1F4A9, 0x20000, 0x3B2, 0x378, 0x10FFFF
    };

    static int hashOf(Object glyph, Method contents, Method line, int left, int right) throws Exception {
        Object lines = contents.invoke(glyph);
        int mask = 0;
        for (int i = left; i <= right && i < 32; i++) {
            mask |= 1 << (31 - i);
        }
        int h = 0x811C9DC5;
        for (int row = 0; row < 16; row++) {
            int v = (int) line.invoke(lines, row) & mask;
            for (int b = 0; b < 4; b++) {
                h ^= (v >>> (b * 8)) & 0xFF;
                h *= 0x01000193;
            }
        }
        return h;
    }

    public static void main(String[] args) throws Exception {
        JsonObject json = JsonParser.parseString(Files.readString(Path.of(args[0]))).getAsJsonObject();
        JsonElement def = null;
        for (JsonElement p : json.getAsJsonArray("providers")) {
            JsonObject o = p.getAsJsonObject();
            if (o.get("hex_file").getAsString().endsWith("font/unifont.zip")) def = o;
        }
        UnihexProvider.Definition d = UnihexProvider.Definition.CODEC.codec().parse(JsonOps.INSTANCE, def).getOrThrow();
        Method load = UnihexProvider.Definition.class.getDeclaredMethod("loadData", InputStream.class);
        load.setAccessible(true);
        UnihexProvider provider;
        try (InputStream in = new FileInputStream(args[1])) {
            provider = (UnihexProvider) load.invoke(d, in);
        }
        Class<?> glyphClass = Class.forName("net.minecraft.client.gui.font.providers.UnihexProvider$Glyph");
        Method contents = glyphClass.getDeclaredMethod("contents");
        Method left = glyphClass.getDeclaredMethod("left");
        Method right = glyphClass.getDeclaredMethod("right");
        Method width = glyphClass.getDeclaredMethod("width");
        Class<?> lineData = Class.forName("net.minecraft.client.gui.font.providers.UnihexProvider$LineData");
        Method line = lineData.getDeclaredMethod("line", int.class);
        for (Method m : new Method[] {contents, left, right, width, line}) m.setAccessible(true);
        try (PrintStream out = new PrintStream(args[2], "UTF-8")) {
            out.println("# unihex oracle: UnihexProvider of the 26.3 client, unifont.zip with the size_overrides of include/unifont.json");
            for (int cp : SAMPLE) {
                UnbakedGlyph g = provider.getGlyph(cp);
                if (g == null) {
                    out.printf("ABSENT %X%n", cp);
                    continue;
                }
                int l = (int) left.invoke(g), r = (int) right.invoke(g);
                out.printf("GLYPH %X %d %d %d %d %08X%n", cp, (int) g.info().getAdvance(), (int) width.invoke(g), l, r,
                    hashOf(g, contents, line, l, r));
            }
            long count = 0, sum = 0;
            int xor = 0;
            for (int cp : provider.getSupportedGlyphs().toIntArray()) {
                UnbakedGlyph g = provider.getGlyph(cp);
                int l = (int) left.invoke(g), r = (int) right.invoke(g);
                count++;
                sum += (long) g.info().getAdvance();
                xor ^= hashOf(g, contents, line, l, r) * 31 + cp;
            }
            out.printf("ALL %d %d %08X%n", count, sum, xor);
        }
    }
}
