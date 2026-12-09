/*
 * Generator of the tables of tests/medium_hash_test.c that come from the
 * 26.3 client: the region between the "GENERATED hash tables" markers.
 * run.sh compiles and runs it. Never committed with Mojang code: this file
 * only drives Mojang classes from the 26.3 classpath.
 *
 * Usage: java -cp <26.3 classpath>:<classes> HashTables <data dir> <out>
 *   <data dir> holds the inputs (samples.txt, stacks.txt, mutated.txt,
 *   mutated_keys.txt, each described in its header); <out> receives the
 *   region text.
 *
 * hash_vectors: one row per distinct (component type, stream bytes). The
 *   bytes are DataComponentType.streamCodec() writing the value into a
 *   RegistryFriendlyByteBuf (or the input bytes, for stream samples, which
 *   that codec decodes); the hash is TypedDataComponent.encodeValue over
 *   RegistryOps(HashOps.CRC32C_INSTANCE).asInt(), computed after emptying
 *   DataComponents.ENCODER_CACHE so that it is the Codec's own result. "E":
 *   the Codec cannot encode the value; "D": the stream codec rejects the
 *   bytes. Rows come in this order:
 *     1. samples.txt: values in their persistent form (SNBT) parsed by the
 *        component Codec, and stream bytes (@hex);
 *     2. the default components of every Item, in registry order, at most
 *        PROTOTYPE_CAP distinct values per type (samples included);
 *     3. ids 0..79 of the registry-backed variant components, then ids in
 *        and out of range of the enum components;
 *     4. block_state keys and custom_name strings of malformed UTF-8 drawn
 *        with Random(777);
 *     5. mutated.txt: mutated stream values.
 * key_vectors: every identifier the Codec (JSON) form of a value names, in
 *   every registry that holds it, at the id that registry gives it; also
 *   the identifiers of three Codec defaults and of mutated_keys.txt.
 * tag_vectors: the tags of the registries that component holder sets name.
 * equal_vectors: Objects.equals of the two decoded values of each @eq
 *   sample.
 * stack_vectors: the stacks of stacks.txt: DataComponentPatch.STREAM_CODEC
 *   bytes of the stack's patch, and the HashedStack.STREAM_CODEC bytes of
 *   HashedStack.create with the client's hash generator, the HashedPatchMap
 *   entries sorted by type id (the client writes them in identity hash
 *   order).
 * java_fp_vectors: Double.toString / Float.toString of values drawn with
 *   Random(26) (JDK code, not Mojang code).
 * HASH_PRIMITIVE_*: HashOps.CRC32C_INSTANCE primitives.
 *
 * Identity hash codes: item prototype maps of eight components or more and
 * ItemEnchantments iterate in the order of the identity hash codes of their
 * keys, and the main thread hands those codes out in sequence: they follow
 * everything it did before, from the classes the JVM loaded to verify this
 * one to the samples decoded so far. The committed order repeats only when
 * the same work runs in the same order, so the methods of this class and
 * the statements of main() up to the stacks keep the form of the run that
 * made the committed tables (string concatenations and lambdas included:
 * linking a new one can hash Class objects). New work goes into Region,
 * which the JVM loads only when main() reaches it.
 */

import com.google.common.cache.Cache;
import com.google.common.hash.HashCode;
import com.google.gson.JsonElement;
import com.mojang.serialization.DataResult;
import com.mojang.serialization.DynamicOps;
import com.mojang.serialization.JsonOps;
import io.netty.buffer.ByteBuf;
import io.netty.buffer.Unpooled;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Objects;
import java.util.Random;
import java.util.Set;
import java.util.TreeMap;
import java.util.TreeSet;
import net.minecraft.SharedConstants;
import net.minecraft.core.HolderLookup;
import net.minecraft.core.LayeredRegistryAccess;
import net.minecraft.core.Registry;
import net.minecraft.core.RegistryAccess;
import net.minecraft.core.component.DataComponentPatch;
import net.minecraft.core.component.DataComponentType;
import net.minecraft.core.component.TypedDataComponent;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.nbt.NbtOps;
import net.minecraft.nbt.Tag;
import net.minecraft.nbt.TagParser;
import net.minecraft.network.HashedPatchMap;
import net.minecraft.network.HashedStack;
import net.minecraft.network.RegistryFriendlyByteBuf;
import net.minecraft.network.codec.StreamCodec;
import net.minecraft.resources.Identifier;
import net.minecraft.resources.RegistryDataLoader;
import net.minecraft.resources.ResourceKey;
import net.minecraft.server.Bootstrap;
import net.minecraft.server.RegistryLayer;
import net.minecraft.server.packs.PackResources;
import net.minecraft.server.packs.PackType;
import net.minecraft.server.packs.VanillaPackResources;
import net.minecraft.server.packs.repository.ServerPacksSource;
import net.minecraft.server.packs.resources.MultiPackResourceManager;
import net.minecraft.server.packs.resources.ResourceManager;
import net.minecraft.tags.TagKey;
import net.minecraft.tags.TagLoader;
import net.minecraft.util.HashOps;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;

public class HashTables {
    /* distinct prototype values per component type, samples included */
    static final int PROTOTYPE_CAP = 12;

    static RegistryAccess.Frozen access;
    static DynamicOps<HashCode> hashOps;
    static DynamicOps<JsonElement> jsonOps;
    /* the table rows in a line form that Region turns into C:
     *   P <name> <int>                 HashOps primitive
     *   V <type> <hex> <hash|E|D>      component vector
     *   Q <type> <hex> <hex> <0|1>     Objects.equals
     *   S <item> <count> <patch hex|-> <HashedStack hex>
     *   F <d|f> <bits hex> <text>      Double / Float.toString
     *   T <registry> <tag>             tag name */
    static StringBuilder out = new StringBuilder();
    static Set<String> seen = new HashSet<>();
    static Map<Integer, Integer> perType = new HashMap<>();
    /* "K <registry> <id> <identifier>" */
    static Set<String> keyLines = new TreeSet<>();

    static String hex(ByteBuf buffer) {
        byte[] bytes = new byte[buffer.readableBytes()];
        buffer.getBytes(buffer.readerIndex(), bytes);
        StringBuilder text = new StringBuilder();
        for (byte b : bytes) text.append(String.format("%02x", b & 0xff));
        return text.toString();
    }

    static byte[] unhex(String text) {
        byte[] bytes = new byte[text.length() / 2];
        for (int i = 0; i < bytes.length; i++) bytes[i] = (byte) Integer.parseInt(text.substring(2 * i, 2 * i + 2), 16);
        return bytes;
    }

    static RegistryFriendlyByteBuf buffer() {
        return new RegistryFriendlyByteBuf(Unpooled.buffer(), access);
    }

    @SuppressWarnings("unchecked")
    static <T> String streamHex(DataComponentType<T> type, Object value) {
        RegistryFriendlyByteBuf buffer = buffer();
        ((StreamCodec<RegistryFriendlyByteBuf, T>) (StreamCodec<?, ?>) type.streamCodec()).encode(buffer, (T) value);
        return hex(buffer);
    }

    /* the value of the bytes; every byte must be read */
    @SuppressWarnings("unchecked")
    static <T> Object streamDecode(DataComponentType<T> type, String text) {
        RegistryFriendlyByteBuf buffer = new RegistryFriendlyByteBuf(Unpooled.wrappedBuffer(unhex(text)), access);
        T value = ((StreamCodec<RegistryFriendlyByteBuf, T>) (StreamCodec<?, ?>) type.streamCodec()).decode(buffer);
        if (buffer.readableBytes() != 0) throw new IllegalStateException("trailing bytes");
        return value;
    }

    static Cache<?, ?> encoderCache;

    /* DataComponents.ENCODER_CACHE remembers encoded values; emptied before
     * each hash so that the hash is what the Codec computes */
    static void clearEncoderCache() {
        try {
            if (encoderCache == null) {
                var cacheField = net.minecraft.core.component.DataComponents.class.getDeclaredField("ENCODER_CACHE");
                cacheField.setAccessible(true);
                Object holder = cacheField.get(null);
                var innerField = holder.getClass().getDeclaredField("cache");
                innerField.setAccessible(true);
                encoderCache = (Cache<?, ?>) innerField.get(holder);
            }
            encoderCache.invalidateAll();
        } catch (ReflectiveOperationException e) {
            throw new RuntimeException(e);
        }
    }

    @SuppressWarnings("unchecked")
    static <T> String hash(DataComponentType<T> type, Object value) {
        clearEncoderCache();
        try {
            DataResult<HashCode> result = new TypedDataComponent<>(type, (T) value).encodeValue(hashOps);
            return result.result().map(code -> Integer.toString(code.asInt())).orElse("E");
        } catch (RuntimeException e) {
            return "E";
        }
    }

    /* the identifiers the Codec (JSON) form of the value names */
    @SuppressWarnings("unchecked")
    static <T> void collectKeys(DataComponentType<T> type, Object value) {
        try {
            if (type.codec() == null) return;
            var json = type.codec().encodeStart(access.createSerializationContext(jsonOps), (T) value).result();
            json.ifPresent(HashTables::walk);
        } catch (RuntimeException e) {
            // a value the Codec cannot encode names no identifier
        }
    }

    static void walk(JsonElement element) {
        if (element.isJsonObject()) {
            for (var entry : element.getAsJsonObject().entrySet()) {
                key(entry.getKey());
                walk(entry.getValue());
            }
        } else if (element.isJsonArray()) {
            for (var item : element.getAsJsonArray()) walk(item);
        } else if (element.isJsonPrimitive() && element.getAsJsonPrimitive().isString()) {
            key(element.getAsString());
        }
    }

    /* the identifier (or #tag name) in every registry that holds it */
    static void key(String text) {
        if (text.startsWith("#")) text = text.substring(1);
        Identifier id = Identifier.tryParse(text);
        if (id == null) return;
        access.registries().forEach(entry -> {
            Registry<?> registry = entry.value();
            if (registry.containsKey(id)) {
                int n = idOf(registry, id);
                keyLines.add("K " + registry.key().identifier() + " " + n + " " + id);
            }
        });
    }

    static <T> int idOf(Registry<T> registry, Identifier id) {
        return registry.getId(registry.getValue(id));
    }

    static int typeId(DataComponentType<?> type) {
        return BuiltInRegistries.DATA_COMPONENT_TYPE.getId(type);
    }

    /* a value: its stream bytes, then (once per type and bytes, at most cap
     * per type) its hash and the identifiers it names */
    static void vector(DataComponentType<?> type, Object value, int cap) {
        int id = typeId(type);
        String bytes = streamHex(type, value);
        if (!seen.add(id + " " + bytes)) return;
        int n = perType.getOrDefault(id, 0);
        if (n >= cap) return;
        perType.put(id, n + 1);
        String result = hash(type, value);
        collectKeys(type, value);
        out.append("V ").append(id).append(' ').append(bytes).append(' ').append(result).append('\n');
    }

    /* stream bytes, once per type and bytes; "D" when the codec rejects them */
    static void hexVector(DataComponentType<?> type, String bytes) {
        int id = typeId(type);
        if (!seen.add(id + " " + bytes)) return;
        Object value;
        try {
            value = streamDecode(type, bytes);
        } catch (RuntimeException e) {
            out.append("V ").append(id).append(' ').append(bytes).append(" D\n");
            return;
        }
        String result = hash(type, value);
        collectKeys(type, value);
        out.append("V ").append(id).append(' ').append(bytes).append(' ').append(result).append('\n');
    }

    static String varint(int value) {
        RegistryFriendlyByteBuf buffer = buffer();
        buffer.writeVarInt(value);
        return hex(buffer);
    }

    /* one line of samples.txt */
    @SuppressWarnings("unchecked")
    static void sample(String line) throws Exception {
        line = line.trim();
        if (line.isEmpty() || line.startsWith("//")) return;
        if (line.startsWith("@hex ")) {
            String[] fields = line.split(" +");
            DataComponentType<?> type = BuiltInRegistries.DATA_COMPONENT_TYPE.getValue(Identifier.parse(fields[1]));
            if (type == null) throw new IllegalArgumentException("type " + fields[1]);
            hexVector(type, String.join("", Arrays.copyOfRange(fields, 2, fields.length)));
            return;
        }
        if (line.startsWith("@eq ")) {
            String[] fields = line.split(" +");
            DataComponentType<?> type = BuiltInRegistries.DATA_COMPONENT_TYPE.getValue(Identifier.parse(fields[1]));
            String[] halves = line.substring(line.indexOf(fields[1]) + fields[1].length()).trim().split(" \\| ");
            String left = halves[0].replace(" ", "");
            String right = halves[1].replace(" ", "");
            Object a = streamDecode(type, left);
            Object b = streamDecode(type, right);
            out.append("Q ").append(typeId(type)).append(' ').append(left).append(' ').append(right).append(' ')
                .append(Objects.equals(a, b) ? 1 : 0).append('\n');
            return;
        }
        int space = line.indexOf(' ');
        String name = line.substring(0, space);
        String snbt = line.substring(space + 1);
        DataComponentType<Object> type =
            (DataComponentType<Object>) BuiltInRegistries.DATA_COMPONENT_TYPE.getValue(Identifier.parse(name));
        if (type == null) throw new IllegalArgumentException("type " + name);
        Tag tag = TagParser.create(NbtOps.INSTANCE).parseFully(snbt);
        DataResult<Object> parsed = type.codec().parse(access.createSerializationContext(NbtOps.INSTANCE), tag);
        if (parsed.error().isPresent()) {
            System.out.println("SAMPLE FAIL " + line + " : " + parsed.error().get().message());
            return;
        }
        vector(type, parsed.result().get(), 1000);
    }

    @SuppressWarnings({"unchecked", "rawtypes", "deprecation"})
    public static void main(String[] args) throws Exception {
        if (args.length != 2) throw new IllegalArgumentException("usage: HashTables <data dir> <output file>");
        // the vanilla registries as a server holds them before loading a world:
        // the static ones with their tags, the data-driven ones from the vanilla
        // data pack, then the default components of every Item
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        VanillaPackResources vanilla = ServerPacksSource.createVanillaPackSource();
        ResourceManager resources =
            new MultiPackResourceManager(PackType.SERVER_DATA, List.<PackResources>of(vanilla.fullResources()));
        LayeredRegistryAccess<RegistryLayer> layers = RegistryLayer.createRegistryAccess();
        List<Registry.PendingTags<?>> staticTags =
            TagLoader.loadTagsForExistingRegistries(resources, layers.getLayer(RegistryLayer.STATIC));
        RegistryAccess.Frozen beforeWorld = layers.getAccessForLoading(RegistryLayer.WORLD);
        List<HolderLookup.RegistryLookup<?>> lookups = TagLoader.buildUpdatedLookups(beforeWorld, staticTags);
        RegistryAccess.Frozen world =
            RegistryDataLoader.load(resources, lookups, RegistryDataLoader.WORLD_REGISTRIES, Runnable::run).join();
        access = layers.replaceFrom(RegistryLayer.WORLD, world).compositeAccess();
        staticTags.forEach(Registry.PendingTags::apply);
        BuiltInRegistries.DATA_COMPONENT_INITIALIZERS.build(access).forEach(pending -> pending.apply());
        hashOps = access.createSerializationContext(HashOps.CRC32C_INSTANCE);
        jsonOps = JsonOps.INSTANCE;

        out.append("P int5 ").append(HashOps.CRC32C_INSTANCE.createInt(5).asInt()).append('\n');
        out.append("P empty ").append(HashOps.CRC32C_INSTANCE.empty().asInt()).append('\n');
        out.append("P str_ab ").append(HashOps.CRC32C_INSTANCE.createString("ab").asInt()).append('\n');

        // Codec defaults: optionalFieldOf compares the holder before encoding
        key("minecraft:entity.generic.eat");
        key("minecraft:item.armor.equip_generic");
        key("minecraft:item.shears.snip");

        // 1. samples
        for (String line : Files.readAllLines(Path.of(args[0], "samples.txt"))) {
            try {
                sample(line);
            } catch (Exception e) {
                System.out.println("SAMPLE FAIL " + line + " : " + e);
            }
        }

        // 2. item prototypes
        int cap = PROTOTYPE_CAP;
        for (Item item : BuiltInRegistries.ITEM) {
            for (TypedDataComponent<?> component : item.components()) {
                if (component.type().isTransient()) continue;
                vector(component.type(), component.value(), cap);
            }
        }

        // 3. every holder of the variant registries (ids past the end too)
        String[][] holders = {
            {"damage_type"}, {"villager/variant"}, {"wolf/variant"}, {"wolf/sound_variant"}, {"pig/variant"},
            {"pig/sound_variant"}, {"cow/variant"}, {"cow/sound_variant"}, {"chicken/variant"},
            {"chicken/sound_variant"}, {"zombie_nautilus/variant"}, {"frog/variant"}, {"painting/variant"},
            {"cat/variant"}, {"cat/sound_variant"}, {"provides_pottery_pattern"}, {"block_transformer"},
            {"instrument"}, {"provides_trim_material"}, {"jukebox_playable"}, {"break_sound"}
        };
        for (String[] holder : holders) {
            DataComponentType<?> type = BuiltInRegistries.DATA_COMPONENT_TYPE.getValue(Identifier.parse(holder[0]));
            for (int id = 0; id < 80; id++) {
                hexVector(type, varint(id));
            }
        }
        // enums: ids around the range and out of it
        String[] enums = {"rarity", "dye", "fox/variant", "salmon/size", "parrot/variant", "tropical_fish/pattern",
            "tropical_fish/base_color", "mooshroom/variant", "rabbit/variant", "horse/variant", "llama/variant",
            "axolotl/variant", "cat/collar", "sheep/color", "shulker/color", "wolf/collar", "base_color",
            "cushion/color", "tropical_fish/pattern_color"};
        int[] ids = {-1, -2, 0, 1, 2, 3, 4, 5, 6, 7, 8, 11, 12, 15, 16, 17, 99, 100, 256, 257, 258, 259, 260, 261,
            262, 1280, 1281, 1285, 1286};
        for (String name : enums) {
            DataComponentType<?> type = BuiltInRegistries.DATA_COMPONENT_TYPE.getValue(Identifier.parse(name));
            for (int id : ids) hexVector(type, varint(id));
        }

        // 4. Utf8String.read over malformed UTF-8 (block_state property names)
        // and modified UTF-8 in NBT strings (custom_name)
        Random random = new Random(777);
        DataComponentType<?> blockState =
            BuiltInRegistries.DATA_COMPONENT_TYPE.getValue(Identifier.parse("block_state"));
        DataComponentType<?> customName =
            BuiltInRegistries.DATA_COMPONENT_TYPE.getValue(Identifier.parse("custom_name"));
        int[] pool = {0x00, 0x41, 0x7f, 0x80, 0xbf, 0xc0, 0xc1, 0xc2, 0xc3, 0xdf, 0xe0, 0xe1, 0xed, 0xee, 0xef, 0xf0,
            0xf1, 0xf4, 0xf5, 0xf8, 0xff, 0xa0, 0x9f, 0x8f, 0x90, 0xbd};
        for (int n = 0; n < 160; n++) {
            int length = 1 + random.nextInt(9);
            StringBuilder text = new StringBuilder();
            for (int i = 0; i < length; i++) text.append(String.format("%02x", pool[random.nextInt(pool.length)]));
            hexVector(blockState, "01" + String.format("%02x", length) + text + "0161");
            hexVector(customName, "08" + String.format("%04x", length) + text);
        }

        // Double.toString / Float.toString over random values, powers of two,
        // subnormals and short decimals (NaN left out)
        Random fp = new Random(26);
        for (int n = 0; n < 400; n++) {
            long bits;
            switch (n % 4) {
                case 0 -> bits = fp.nextLong();
                case 1 -> bits = ((long) (fp.nextInt(2046) + 1)) << 52;
                case 2 -> bits = fp.nextLong() & 0x000fffffffffffffL;
                default -> bits =
                    Double.doubleToRawLongBits(Math.round(fp.nextDouble() * 1e6) / Math.pow(10, fp.nextInt(12)));
            }
            double d = Double.longBitsToDouble(bits);
            if (Double.isNaN(d)) continue;
            out.append("F d ").append(Long.toHexString(bits)).append(' ').append(Double.toString(d)).append('\n');
            int fbits;
            switch (n % 4) {
                case 0 -> fbits = fp.nextInt();
                case 1 -> fbits = (fp.nextInt(254) + 1) << 23;
                case 2 -> fbits = fp.nextInt() & 0x007fffff;
                default -> fbits =
                    Float.floatToRawIntBits((float) (Math.round(fp.nextDouble() * 1e5) / Math.pow(10, fp.nextInt(9))));
            }
            float f = Float.intBitsToFloat(fbits);
            if (Float.isNaN(f)) continue;
            out.append("F f ").append(Integer.toHexString(fbits)).append(' ').append(Float.toString(f)).append('\n');
        }

        // stacks: the patch bytes, then the HashedStack the client sends
        for (String line : Files.readAllLines(Path.of(args[0], "stacks.txt"))) {
            line = line.trim();
            if (line.isEmpty() || line.startsWith("//")) continue;
            String[] fields = line.split(" +");
            Item item = BuiltInRegistries.ITEM.getValue(Identifier.parse(fields[0]));
            int count = Integer.parseInt(fields[1]);
            DataComponentPatch patch = fields.length > 2
                ? DataComponentPatch.STREAM_CODEC.decode(new RegistryFriendlyByteBuf(
                    Unpooled.wrappedBuffer(unhex(String.join("", Arrays.copyOfRange(fields, 2, fields.length)))), access))
                : DataComponentPatch.EMPTY;
            ItemStack stack = new ItemStack(item.builtInRegistryHolder(), count, patch);
            RegistryFriendlyByteBuf patchBytes = buffer();
            DataComponentPatch.STREAM_CODEC.encode(patchBytes, stack.getComponentsPatch());
            RegistryFriendlyByteBuf stackBytes = buffer();
            HashedStack.STREAM_CODEC.encode(stackBytes, Region.sortedHashedStack(stack));
            out.append("S ").append(BuiltInRegistries.ITEM.getId(item)).append(' ').append(count).append(' ')
                .append(patchBytes.readableBytes() == 2 && patchBytes.getByte(0) == 0 && patchBytes.getByte(1) == 0
                    ? "-" : hex(patchBytes)).append(' ')
                .append(hex(stackBytes)).append('\n');
        }
        // the tags update_tags binds for the registries component holder sets name
        for (String r : new String[] {"block", "item", "entity_type", "damage_type", "banner_pattern", "mob_effect",
                "enchantment", "instrument", "potion", "trim_material", "trim_pattern", "jukebox_song", "villager_type",
                "attribute"}) {
            ResourceKey<? extends Registry<?>> registryKey = ResourceKey.createRegistryKey(Identifier.parse(r));
            access.lookupOrThrow((ResourceKey) registryKey).listTagIds()
                .map(t -> ((TagKey<?>) t).location().toString()).sorted()
                .forEach(t -> out.append("T minecraft:").append(r).append(' ').append(t).append('\n'));
        }

        // 5. mutated values, then the C text
        Region.write(Path.of(args[0]), Path.of(args[1]));
    }

    /* Everything added after the run that made the committed tables; loaded
     * only when main() first calls it, so it changes nothing before. */
    static final class Region {
        private Region() {
        }

        /* HashedStack.create with the client's hash generator
         * (ClientPacketListener.decoratedHashOpsGenerator), its HashedPatchMap
         * rebuilt in type id order: the client's IdentityHashMap and HashSet
         * iterate in identity hash order, and the test holds the bytes api.c
         * writes, sorted by type id */
        static HashedStack sortedHashedStack(ItemStack stack) {
            HashedStack hashed =
                HashedStack.create(stack, component -> component.encodeValue(hashOps).getOrThrow().asInt());
            if (!(hashed instanceof HashedStack.ActualItem actual)) return hashed;
            for (TypedDataComponent<?> component : stack.getComponentsPatch().split().added()) {
                collectKeys(component.type(), component.value());
            }
            Map<DataComponentType<?>, Integer> added = new java.util.LinkedHashMap<>();
            actual.components().addedComponents().entrySet().stream()
                .sorted(java.util.Comparator.comparingInt(entry -> typeId(entry.getKey())))
                .forEach(entry -> added.put(entry.getKey(), entry.getValue()));
            Set<DataComponentType<?>> removed = new java.util.LinkedHashSet<>();
            actual.components().removedComponents().stream()
                .sorted(java.util.Comparator.comparingInt(HashTables::typeId))
                .forEach(removed::add);
            return new HashedStack.ActualItem(actual.item(), actual.count(), new HashedPatchMap(added, removed));
        }

        static void write(Path data, Path output) throws IOException {
            List<String> mutatedRows = new ArrayList<>();
            for (String line : Files.readAllLines(data.resolve("mutated.txt"))) {
                line = line.trim();
                if (line.isEmpty() || line.startsWith("//")) continue;
                String[] fields = line.split(" +");
                mutatedRows.add(mutatedRow(fields[0], fields.length > 1 ? fields[1] : ""));
            }
            for (String line : Files.readAllLines(data.resolve("mutated_keys.txt"))) {
                line = line.trim();
                if (!line.isEmpty() && !line.startsWith("//")) key(line);
            }
            Files.writeString(output, text(mutatedRows));
            System.out.println("hash tables: " + mutatedRows.size() + " mutated values, " + keyLines.size()
                + " registry keys");
        }

        /* a mutated stream value run through the stream codec and the Codec */
        static String mutatedRow(String name, String bytes) {
            DataComponentType<?> type = BuiltInRegistries.DATA_COMPONENT_TYPE.getValue(Identifier.parse(name));
            if (type == null) throw new IllegalArgumentException("no component type " + name);
            String result;
            try {
                Object value = streamDecode(type, bytes);
                result = hash(type, value);
                collectKeys(type, value);
            } catch (RuntimeException e) {
                result = "D";
            }
            return "    { " + typeId(type) + ", " + quote(bytes) + ", " + quote(result) + " },";
        }

        static String text(List<String> mutatedRows) {
            Map<String, String> primitives = new HashMap<>();
            List<String> vectors = new ArrayList<>();
            List<String> equals = new ArrayList<>();
            List<String> stacks = new ArrayList<>();
            List<String> floats = new ArrayList<>();
            TreeMap<String, TreeSet<String>> tags = new TreeMap<>();
            for (String line : out.toString().split("\n")) {
                String[] f = line.split(" ", -1);
                switch (f[0]) {
                    case "P" -> primitives.put(f[1], f[2]);
                    case "V" -> vectors.add("    { " + f[1] + ", " + quote(f[2]) + ", " + quote(f[3]) + " },");
                    case "Q" -> equals.add("    { " + f[1] + ", " + quote(f[2]) + ", " + quote(f[3]) + ", "
                        + (f[4].equals("1") ? "true" : "false") + " },");
                    case "S" -> stacks.add("    { " + f[1] + ", " + f[2] + ", " + quote(f[3].equals("-") ? "" : f[3])
                        + ", " + quote(f[4]) + " },");
                    case "F" -> floats.add("    { " + (f[1].equals("f") ? "true" : "false") + ", 0x" + f[2] + "ULL, "
                        + quote(f[3]) + " },");
                    case "T" -> tags.computeIfAbsent(f[1], r -> new TreeSet<>()).add(f[2]);
                    default -> throw new IllegalStateException("table line " + line);
                }
            }
            TreeMap<String, TreeMap<Integer, String>> keys = new TreeMap<>();
            for (String line : keyLines) {
                String[] f = line.split(" ");
                keys.computeIfAbsent(f[1], r -> new TreeMap<>()).put(Integer.parseInt(f[2]), f[3]);
            }

            StringBuilder c = new StringBuilder();
            c.append("static const HashVector hash_vectors[] = {\n");
            vectors.forEach(row -> c.append(row).append('\n'));
            c.append("    /* mutated stream values (bytes changed, cut, inserted), each run through the 26.3"
                + " client */\n");
            mutatedRows.forEach(row -> c.append(row).append('\n'));
            c.append("};\n\nstatic const KeyVector key_vectors[] = {\n");
            keys.forEach((registry, byId) -> byId.forEach((id, name) -> c.append("    { ").append(quote(registry))
                .append(", ").append(id).append(", ").append(quote(name)).append(" },\n")));
            c.append("};\n\nstatic const TagVector tag_vectors[] = {\n");
            tags.forEach((registry, names) -> names.forEach(name -> c.append("    { ").append(quote(registry)).append(", ")
                .append(quote(name)).append(" },\n")));
            c.append("};\n\nstatic const EqualVector equal_vectors[] = {\n");
            equals.forEach(row -> c.append(row).append('\n'));
            c.append("};\n\nstatic const StackVector stack_vectors[] = {\n");
            stacks.forEach(row -> c.append(row).append('\n'));
            c.append("};\n\nstatic const struct { bool single; uint64_t bits; const char *text; }"
                + " java_fp_vectors[] = {\n");
            floats.forEach(row -> c.append(row).append('\n'));
            c.append("};\n\n");
            c.append("#define HASH_PRIMITIVE_INT5 (").append(primitives.get("int5")).append(")\n");
            c.append("#define HASH_PRIMITIVE_EMPTY (").append(primitives.get("empty")).append(")\n");
            c.append("#define HASH_PRIMITIVE_STR_AB (").append(primitives.get("str_ab")).append(")\n");
            return c.toString();
        }

        /* a C string of identifier, hex or number characters */
        static String quote(String text) {
            if (text.indexOf('"') >= 0 || text.indexOf('\\') >= 0) {
                throw new IllegalArgumentException("cannot quote " + text);
            }
            return "\"" + text + "\"";
        }
    }
}
