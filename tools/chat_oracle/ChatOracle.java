/*
 * Oracle of the HIGH chat (tests/fixtures/chat/chat.txt): text components from the real
 * 26.3 classes. Each sample component (given as JSON, as a server writes it) is encoded with
 * ComponentSerialization.TRUSTED_STREAM_CODEC, the codec of the system_chat and action_bar
 * packets, and the oracle writes
 *   - the wire bytes (what render.m decodes),
 *   - the visual order text with the real Language (en_us.json of the client jar) and the
 *     section sign decoding of StringDecomposer: runs of (colour, flags, text),
 *   - the lines ComponentRenderUtils.wrapComponents makes at several widths, with the
 *     StringSplitter of the client, flag "wrapped" and width of every line.
 * The glyph widths come from font/ascii.png of the client jar the way the bitmap font
 * provider measures them (last opaque column + 1, plus the 1 px spacing; the space is 4),
 * because the real Font needs a GPU. No Mojang code or asset is committed, only the output.
 * Lines of the fixture:
 *   CASE <name> <hex of the wire bytes>
 *   RUN <colour or -1> <flags> <hex of the UTF-8 text>        flags 1 bold 2 italic 4 underlined 8 strikethrough 16 obfuscated
 *   WRAP <width> <number of lines>
 *   LINE <wrapped 0|1> <width> <hex of the text of the line>
 */

import com.google.gson.JsonParser;
import com.mojang.serialization.JsonOps;
import java.awt.image.BufferedImage;
import java.io.InputStream;
import java.io.PrintStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.HexFormat;
import java.util.List;
import java.util.Optional;
import javax.imageio.ImageIO;
import net.minecraft.client.ComponentCollector;
import net.minecraft.client.StringSplitter;
import net.minecraft.network.RegistryFriendlyByteBuf;
import net.minecraft.network.chat.Component;
import net.minecraft.network.chat.ComponentSerialization;
import net.minecraft.network.chat.FormattedText;
import net.minecraft.network.chat.Style;
import net.minecraft.locale.Language;
import net.minecraft.util.FormattedCharSequence;

public final class ChatOracle {
    static final HexFormat HEX = HexFormat.of();
    static final int[] ADVANCE = new int[128];

    private ChatOracle() {
    }

    static void loadFont() throws Exception {
        try (InputStream in = ChatOracle.class.getResourceAsStream("/assets/minecraft/textures/font/ascii.png")) {
            BufferedImage img = ImageIO.read(in);
            for (int c = 32; c < 127; c++) {
                int cx = (c & 15) * 8, cy = (c >> 4) * 8, last = -1;
                for (int x = 0; x < 8; x++) {
                    for (int y = 0; y < 8; y++) {
                        if ((img.getRGB(cx + x, cy + y) >>> 24) != 0) last = x;
                    }
                }
                ADVANCE[c] = c == ' ' ? 4 : last + 2;
            }
        }
    }

    static float width(final int cp, final Style style) {
        int c = cp < 32 || cp > 126 ? '?' : cp;
        return ADVANCE[c] + (style.isBold() ? 1 : 0);
    }

    static final class Run {
        int color;
        int flags;
        final StringBuilder text = new StringBuilder();
    }

    static List<Run> runs(final FormattedCharSequence seq) {
        List<Run> out = new ArrayList<>();
        seq.accept((position, style, cp) -> {
            int color = style.getColor() != null ? style.getColor().getValue() : -1;
            int flags = (style.isBold() ? 1 : 0) | (style.isItalic() ? 2 : 0) | (style.isUnderlined() ? 4 : 0)
                | (style.isStrikethrough() ? 8 : 0) | (style.isObfuscated() ? 16 : 0);
            Run last = out.isEmpty() ? null : out.get(out.size() - 1);
            if (last == null || last.color != color || last.flags != flags) {
                last = new Run();
                last.color = color;
                last.flags = flags;
                out.add(last);
            }
            last.text.appendCodePoint(cp);
            return true;
        });
        return out;
    }

    static String hex(final String s) {
        return HEX.formatHex(s.getBytes(StandardCharsets.UTF_8));
    }

    static final String LOREM = "The quick brown fox jumps over the lazy dog and keeps running through the forest until it reaches "
        + "the river where it stops to drink some water before the long walk back home";

    public static void main(final String[] args) throws Exception {
        OracleEnv env = OracleEnv.load();
        loadFont();
        String[][] cases = {
            {"plain", "\"Hello world\""},
            {"colors", "{\"text\":\"Red \",\"color\":\"red\",\"extra\":[{\"text\":\"bold\",\"bold\":true},{\"text\":\" blue\",\"color\":\"blue\"}]}"},
            {"hex", "{\"text\":\"orange text\",\"color\":\"#ff8800\",\"underlined\":true}"},
            {"chat_type_text", "{\"translate\":\"chat.type.text\",\"with\":[\"Steve\",\"hello there\"]}"},
            {"joined", "{\"translate\":\"multiplayer.player.joined\",\"color\":\"yellow\",\"with\":[{\"text\":\"Alex\",\"italic\":true}]}"},
            {"positional", "{\"translate\":\"death.attack.player\",\"with\":[\"Alex\",\"Steve\"]}"},
            {"list", "[{\"text\":\"a\",\"color\":\"green\"},{\"text\":\"b\"},\"c\"]"},
            {"styles", "{\"text\":\"i \",\"italic\":true,\"extra\":[{\"text\":\"u \",\"underlined\":true},{\"text\":\"s \",\"strikethrough\":true},{\"text\":\"k\",\"obfuscated\":true}]}"},
            {"legacy", "\"§cred §lbold §rreset §anew\""},
            {"fallback", "{\"translate\":\"no.such.key\",\"fallback\":\"Fallback %s and %%\",\"with\":[\"x\"]}"},
            {"number_arg", "{\"translate\":\"multiplayer.player.list.hp\",\"with\":[10]}"},
            {"inherit", "{\"text\":\"A\",\"color\":\"gold\",\"bold\":true,\"extra\":[{\"text\":\"B\",\"bold\":false},{\"text\":\"C\",\"extra\":[{\"text\":\"D\",\"color\":\"aqua\"}]}]}"},
            {"keybind", "{\"keybind\":\"key.jump\"}"},
            {"gamemode", "{\"translate\":\"commands.gamemode.success.other\",\"with\":[\"Alex\",{\"translate\":\"gameMode.creative\"}]}"},
            {"lorem", "\"" + LOREM + "\""},
            {"lorem_bold", "{\"text\":\"" + LOREM.substring(0, 60) + "\",\"extra\":[{\"text\":\"" + LOREM.substring(60) + "\",\"bold\":true,\"color\":\"green\"}]}"},
            {"newlines", "\"first line\\nsecond line is a bit longer than the first one and must wrap around somewhere\\n\\nafter an empty line\\n\""},
            {"longword", "\"abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz0123456789\""},
            {"empty", "\"\""},
        };
        int[] widths = {60, 120, 320};
        PrintStream out = new PrintStream(args[0], "UTF-8");
        out.println("# tools/chat_oracle: text components, their runs and their wrapped lines from the real 26.3 classes");
        for (String[] c : cases) {
            Component comp = ComponentSerialization.CODEC.parse(JsonOps.INSTANCE, JsonParser.parseString(c[1])).getOrThrow();
            RegistryFriendlyByteBuf buf = env.buffer(env.registries);
            ComponentSerialization.TRUSTED_STREAM_CODEC.encode(buf, comp);
            byte[] wire = new byte[buf.readableBytes()];
            buf.readBytes(wire);
            out.println("CASE " + c[0] + " " + HEX.formatHex(wire));
            for (Run r : runs(Language.getInstance().getVisualOrder(comp))) {
                out.println("RUN " + r.color + " " + r.flags + " " + hex(r.text.toString()));
            }
            StringSplitter splitter = new StringSplitter(ChatOracle::width);
            for (int w : widths) {
                ComponentCollector collector = new ComponentCollector();
                comp.visit((style, contents) -> {
                    collector.append(FormattedText.of(contents, style));
                    return Optional.empty();
                }, Style.EMPTY);
                List<String> lines = new ArrayList<>();
                splitter.splitLines(collector.getResultOrEmpty(), w, Style.EMPTY, (text, wrapped) -> {
                    StringBuilder sb = new StringBuilder();
                    for (Run r : runs(Language.getInstance().getVisualOrder(text))) sb.append(r.text);
                    lines.add((wrapped ? "1" : "0") + " " + (int) splitter.stringWidth(text) + " " + hex(sb.toString()));
                });
                if (lines.isEmpty()) lines.add("0 0 ");
                out.println("WRAP " + w + " " + lines.size());
                for (String l : lines) out.println("LINE " + l);
            }
        }
        out.close();
    }
}
