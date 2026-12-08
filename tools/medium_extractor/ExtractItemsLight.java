/*
 * Item and light data extractor for the MEDIUM level (protocol 777,
 * Minecraft 26.3): inventories, containers, offhand and the client light
 * engine.
 *
 * Runs against the unobfuscated 26.3 client classpath (never committed; see
 * run.sh) and writes schema/derived/777-items-light.json:
 *
 * - feature flags in FeatureFlagRegistry bit order;
 * - BuiltInRegistries.DATA_COMPONENT_TYPE keys and isTransient;
 * - every Item: key, Java class (with its superclass chain, for the
 *   instanceof checks of the menus and the game mode), requiredFeatures,
 *   canFitInsideContainerItems, BlockItem.getBlock and the prototype
 *   components (Item.components()) encoded with each type's 777 PLAY stream
 *   codec, deduplicated;
 * - the keys of the static (built-in) registries component stream codecs
 *   reference by id;
 * - the enchantment definitions of the vanilla known pack;
 * - per block state: getLightEmission, getLightDampening, canOcclude,
 *   useShapeForLightOcclusion, propagatesSkylightDown and
 *   getFaceOcclusionShape(Direction) deduplicated into face shape ids, with
 *   Shapes.faceShapeOccludes over every pair of ids.
 *
 * The registries are built the way a vanilla 26.3 server builds them from
 * the vanilla data pack (RegistryLayer + TagLoader + RegistryDataLoader, as
 * WorldLoader.load does) and the item components are bound over them the
 * way RegistryDataCollector.updateComponents binds them on a client that
 * received those registries: dynamic registry ids (damage_type,
 * trim_material, jukebox_song, ...) are therefore the ids a vanilla client
 * gets from a vanilla server (entries sorted by key).
 *
 * Every value is read from Mojang code at run time; this file only decides
 * how to serialise them. Output is deterministic: same jar, same bytes.
 * tools/inventory_gen.py turns the JSON into the GENERATED-777-ITEMS and
 * GENERATED-777-LIGHT slots of api.c.
 */

import io.netty.buffer.ByteBuf;
import io.netty.buffer.Unpooled;
import java.io.IOException;
import java.io.Writer;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.IdentityHashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Objects;
import java.util.Optional;
import java.util.TreeMap;
import net.minecraft.SharedConstants;
import net.minecraft.core.Direction;
import net.minecraft.core.HolderLookup;
import net.minecraft.core.HolderSet;
import net.minecraft.core.LayeredRegistryAccess;
import net.minecraft.core.Registry;
import net.minecraft.core.RegistryAccess;
import net.minecraft.core.component.DataComponentInitializers;
import net.minecraft.core.component.DataComponentMap;
import net.minecraft.core.component.DataComponentType;
import net.minecraft.core.component.TypedDataComponent;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.core.registries.Registries;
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
import net.minecraft.tags.BlockTags;
import net.minecraft.tags.TagKey;
import net.minecraft.tags.TagLoader;
import net.minecraft.world.entity.EquipmentSlotGroup;
import net.minecraft.world.flag.FeatureFlag;
import net.minecraft.world.flag.FeatureFlagSet;
import net.minecraft.world.flag.FeatureFlags;
import net.minecraft.world.item.BlockItem;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.enchantment.Enchantment;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.Blocks;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.phys.AABB;
import net.minecraft.world.phys.shapes.BooleanOp;
import net.minecraft.world.phys.shapes.Shapes;
import net.minecraft.world.phys.shapes.VoxelShape;

public final class ExtractItemsLight {
    private static final int PROTOCOL = 777;
    private static final int EXPECTED_STATE_COUNT = 35723;
    private static final int EXPECTED_ITEM_COUNT = 1658;
    private static final int EXPECTED_COMPONENT_TYPE_COUNT = 122;

    /* Feature flags in the order FeatureFlags registers them (bit = index). */
    private static final FeatureFlag[] FEATURE_FLAGS = {
        FeatureFlags.VANILLA, FeatureFlags.TRADE_REBALANCE, FeatureFlags.REDSTONE_EXPERIMENTS, FeatureFlags.MINECART_IMPROVEMENTS
    };

    /* Static registries whose ids appear in component values on the wire
     * (ByteBufCodecs.registry/holderRegistry/holder/holderSet over them in
     * the stream codecs of the 26.3 data component types and of the values
     * they nest: ItemStack, MobEffectInstance, ConsumeEffect, BlockPredicate,
     * TypedEntityData, VillagerData, ...). The run fails if one of them is
     * not a built-in registry. Dynamic registries come from registry_data. */
    private static final List<ResourceKey<? extends Registry<?>>> STATIC_REGISTRIES = List.of(
        Registries.ATTRIBUTE,
        Registries.BLOCK,
        Registries.BLOCK_ENTITY_TYPE,
        Registries.CONSUME_EFFECT_TYPE,
        Registries.DATA_COMPONENT_PREDICATE_TYPE,
        Registries.DATA_COMPONENT_TYPE,
        Registries.ENTITY_TYPE,
        Registries.ITEM,
        Registries.MAP_DECORATION_TYPE,
        Registries.MOB_EFFECT,
        Registries.POTION,
        Registries.SOUND_EVENT,
        Registries.VILLAGER_PROFESSION,
        Registries.VILLAGER_TYPE
    );

    private final RegistryAccess.Frozen access;
    private final List<String> values = new ArrayList<>();
    private final Map<String, Integer> valueIds = new HashMap<>();
    private final List<Class<?>> itemClasses = new ArrayList<>();
    private final Map<Class<?>, Integer> itemClassIds = new HashMap<>();

    private ExtractItemsLight(final RegistryAccess.Frozen access) {
        this.access = access;
    }

    // ------------------------------------------------------------------ text helpers

    private static String q(final String s) {
        StringBuilder sb = new StringBuilder("\"");
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c == '"' || c == '\\') {
                sb.append('\\').append(c);
            } else if (c < 0x20 || c > 0x7e) {
                sb.append(String.format("\\u%04x", (int)c));
            } else {
                sb.append(c);
            }
        }
        return sb.append('"').toString();
    }

    private static String hex(final byte[] bytes) {
        StringBuilder sb = new StringBuilder(bytes.length * 2);
        for (byte b : bytes) {
            sb.append(Character.forDigit((b >> 4) & 15, 16)).append(Character.forDigit(b & 15, 16));
        }
        return sb.toString();
    }

    private static String strings(final List<String> list) {
        StringBuilder sb = new StringBuilder("[");
        for (int i = 0; i < list.size(); i++) {
            sb.append(i > 0 ? "," : "").append(q(list.get(i)));
        }
        return sb.append(']').toString();
    }

    // ------------------------------------------------------------------ registries

    /* WorldLoader.load, without the dimension and reloadable layers: the
     * static layer with the vanilla data-pack tags, then the world registries
     * of the vanilla pack. */
    private static RegistryAccess.Frozen loadVanillaRegistries() {
        VanillaPackResources vanilla = ServerPacksSource.createVanillaPackSource();
        try (MultiPackResourceManager resources = new MultiPackResourceManager(PackType.SERVER_DATA, List.<PackResources>of(vanilla.fullResources()))) {
            LayeredRegistryAccess<RegistryLayer> layers = RegistryLayer.createRegistryAccess();
            List<Registry.PendingTags<?>> staticTags = TagLoader.loadTagsForExistingRegistries(resources, layers.getLayer(RegistryLayer.STATIC));
            RegistryAccess.Frozen worldContext = layers.getAccessForLoading(RegistryLayer.WORLD);
            List<HolderLookup.RegistryLookup<?>> worldLookups = TagLoader.buildUpdatedLookups(worldContext, staticTags);
            RegistryAccess.Frozen world = RegistryDataLoader.load(resources, worldLookups, RegistryDataLoader.WORLD_REGISTRIES, Runnable::run).join();
            staticTags.forEach(Registry.PendingTags::apply);
            RegistryAccess.Frozen full = layers.replaceFrom(RegistryLayer.WORLD, world).compositeAccess();
            if (!Blocks.LADDER.defaultBlockState().is(BlockTags.CLIMBABLE)) {
                throw new IllegalStateException("vanilla block tags are not bound");
            }
            return full;
        }
    }

    /* RegistryDataCollector.updateComponents over the loaded registries. */
    private static void bindComponents(final RegistryAccess.Frozen access) {
        BuiltInRegistries.DATA_COMPONENT_INITIALIZERS.build(access).forEach(DataComponentInitializers.PendingComponents::apply);
    }

    // ------------------------------------------------------------------ items

    @SuppressWarnings("unchecked")
    private static <T> byte[] encode(final RegistryAccess access, final DataComponentType<T> type, final Object value) {
        ByteBuf raw = Unpooled.buffer();
        RegistryFriendlyByteBuf buf = new RegistryFriendlyByteBuf(raw, access);
        StreamCodec<? super RegistryFriendlyByteBuf, T> codec = type.streamCodec();
        codec.encode(buf, (T)value);
        byte[] bytes = new byte[buf.readableBytes()];
        buf.getBytes(buf.readerIndex(), bytes);
        /* Round trip: the bytes decode to an equal value and nothing is left. */
        RegistryFriendlyByteBuf in = new RegistryFriendlyByteBuf(Unpooled.wrappedBuffer(bytes), access);
        T decoded = codec.decode(in);
        if (in.readableBytes() != 0 || !Objects.equals(decoded, value)) {
            throw new IllegalStateException("component " + BuiltInRegistries.DATA_COMPONENT_TYPE.getKey(type) + " does not round-trip: " + value);
        }
        return bytes;
    }

    private int valueId(final byte[] bytes) {
        String h = hex(bytes);
        Integer id = this.valueIds.get(h);
        if (id == null) {
            id = this.values.size();
            this.values.add(h);
            this.valueIds.put(h, id);
        }
        return id;
    }

    private int classId(final Class<?> cls) {
        Integer id = this.itemClassIds.get(cls);
        if (id != null) {
            return id;
        }
        int parent = cls == Item.class ? -1 : this.classId(cls.getSuperclass());
        id = this.itemClasses.size();
        this.itemClasses.add(cls);
        this.itemClassIds.put(cls, id);
        if (parent >= id) {
            throw new IllegalStateException("class order");
        }
        return id;
    }

    private static String className(final Class<?> cls) {
        String name = cls.getName();
        int dot = name.lastIndexOf('.');
        return dot < 0 ? name : name.substring(dot + 1);
    }

    private static List<String> featureNames(final FeatureFlagSet set) {
        List<String> names = new ArrayList<>();
        FeatureFlagSet seen = FeatureFlagSet.of();
        for (FeatureFlag flag : FEATURE_FLAGS) {
            FeatureFlagSet single = FeatureFlagSet.of(flag);
            if (single.isSubsetOf(set)) {
                names.add(FeatureFlags.REGISTRY.toNames(single).iterator().next().toString());
                seen = seen.join(single);
            }
        }
        if (!set.isSubsetOf(seen)) {
            throw new IllegalStateException("unknown feature flag in " + FeatureFlags.REGISTRY.toNames(set));
        }
        return names;
    }

    private String items() {
        StringBuilder sb = new StringBuilder("[\n");
        int count = BuiltInRegistries.ITEM.size();
        if (count != EXPECTED_ITEM_COUNT) {
            throw new IllegalStateException("expected " + EXPECTED_ITEM_COUNT + " items, found " + count);
        }
        this.classId(Item.class);
        for (int id = 0; id < count; id++) {
            Item item = BuiltInRegistries.ITEM.byId(id);
            if (BuiltInRegistries.ITEM.getId(item) != id) {
                throw new IllegalStateException("item ids are not dense at " + id);
            }
            DataComponentMap components = item.components();
            List<String> flags = new ArrayList<>();
            if (item.canFitInsideContainerItems()) {
                flags.add("fits_inside_container_items");
            }
            String block = item instanceof BlockItem blockItem ? BuiltInRegistries.BLOCK.getKey(blockItem.getBlock()).toString() : null;
            /* Components in registry id order of their types. */
            TreeMap<Integer, Integer> encoded = new TreeMap<>();
            for (TypedDataComponent<?> component : components) {
                DataComponentType<?> type = component.type();
                int typeId = BuiltInRegistries.DATA_COMPONENT_TYPE.getId(type);
                if (type.isTransient()) {
                    throw new IllegalStateException("transient prototype component " + BuiltInRegistries.DATA_COMPONENT_TYPE.getKey(type) + " on " + BuiltInRegistries.ITEM.getKey(item));
                }
                encoded.put(typeId, this.valueId(encode(this.access, type, component.value())));
            }
            sb.append("    [").append(q(BuiltInRegistries.ITEM.getKey(item).toString()));
            sb.append(',').append(this.classId(item.getClass()));
            sb.append(',').append(strings(featureNames(item.requiredFeatures())));
            sb.append(',').append(strings(flags));
            sb.append(',').append(block == null ? "null" : q(block));
            sb.append(",[");
            int i = 0;
            for (Map.Entry<Integer, Integer> e : encoded.entrySet()) {
                sb.append(i++ > 0 ? "," : "").append('[').append(e.getKey()).append(',').append(e.getValue()).append(']');
            }
            sb.append("]]").append(id + 1 < count ? ",\n" : "\n");
        }
        return sb.append("  ]").toString();
    }

    private String itemClasses() {
        StringBuilder sb = new StringBuilder("[\n");
        for (int i = 0; i < this.itemClasses.size(); i++) {
            Class<?> cls = this.itemClasses.get(i);
            int parent = cls == Item.class ? -1 : this.itemClassIds.get(cls.getSuperclass());
            sb.append("    [").append(q(className(cls))).append(',').append(parent).append(']');
            sb.append(i + 1 < this.itemClasses.size() ? ",\n" : "\n");
        }
        return sb.append("  ]").toString();
    }

    private String componentValues() {
        StringBuilder sb = new StringBuilder("[\n");
        for (int i = 0; i < this.values.size(); i++) {
            sb.append("    ").append(q(this.values.get(i))).append(i + 1 < this.values.size() ? ",\n" : "\n");
        }
        return sb.append("  ]").toString();
    }

    private static String componentTypes() {
        StringBuilder sb = new StringBuilder("[\n");
        int count = BuiltInRegistries.DATA_COMPONENT_TYPE.size();
        if (count != EXPECTED_COMPONENT_TYPE_COUNT) {
            throw new IllegalStateException("expected " + EXPECTED_COMPONENT_TYPE_COUNT + " component types, found " + count);
        }
        for (int id = 0; id < count; id++) {
            DataComponentType<?> type = BuiltInRegistries.DATA_COMPONENT_TYPE.byId(id);
            sb.append("    [").append(q(BuiltInRegistries.DATA_COMPONENT_TYPE.getKey(type).toString()));
            sb.append(',').append(type.isTransient()).append(']');
            sb.append(id + 1 < count ? ",\n" : "\n");
        }
        return sb.append("  ]").toString();
    }

    private static String staticRegistries() {
        StringBuilder sb = new StringBuilder("{\n");
        List<ResourceKey<? extends Registry<?>>> sorted = new ArrayList<>(STATIC_REGISTRIES);
        sorted.sort((a, b) -> a.identifier().toString().compareTo(b.identifier().toString()));
        for (int r = 0; r < sorted.size(); r++) {
            ResourceKey<? extends Registry<?>> key = sorted.get(r);
            Registry<?> registry = BuiltInRegistries.REGISTRY.getValue(key.identifier());
            if (registry == null) {
                throw new IllegalStateException("not a built-in registry: " + key.identifier());
            }
            sb.append("    ").append(q(key.identifier().toString())).append(": [");
            for (int id = 0; id < registry.size(); id++) {
                Object value = registry.byId(id);
                Identifier entry = ((Registry<Object>)registry).getKey(value);
                if (value == null || entry == null || ((Registry<Object>)registry).getId(value) != id) {
                    throw new IllegalStateException("registry " + key.identifier() + " is not dense at " + id);
                }
                sb.append(id % 8 == 0 ? "\n      " : " ").append(q(entry.toString())).append(id + 1 < registry.size() ? "," : "");
            }
            sb.append("\n    ]").append(r + 1 < sorted.size() ? ",\n" : "\n");
        }
        return sb.append("  }").toString();
    }

    private static <T> String holderSetTag(final HolderSet<T> set, final boolean allowEmpty, final String what) {
        Optional<TagKey<T>> tag = set.unwrapKey();
        if (tag.isPresent()) {
            return q(tag.get().location().toString());
        }
        if (allowEmpty && set.size() == 0) {
            return "null";
        }
        throw new IllegalStateException(what + " is not a tag: " + set);
    }

    private String enchantments() {
        Registry<Enchantment> registry = this.access.lookupOrThrow(Registries.ENCHANTMENT);
        StringBuilder sb = new StringBuilder("[\n");
        String previous = null;
        for (int id = 0; id < registry.size(); id++) {
            Enchantment enchantment = registry.byId(id);
            String key = registry.getKey(enchantment).toString();
            if (previous != null && previous.compareTo(key) >= 0) {
                throw new IllegalStateException("enchantment ids are not in key order at " + key);
            }
            previous = key;
            Enchantment.EnchantmentDefinition def = enchantment.definition();
            sb.append("    [").append(q(key));
            sb.append(',').append(def.maxLevel());
            sb.append(',').append(def.anvilCost());
            sb.append(',').append(def.weight());
            sb.append(',').append(holderSetTag(def.supportedItems(), false, key + " supported_items"));
            sb.append(',').append(def.primaryItems().isPresent() ? holderSetTag(def.primaryItems().get(), false, key + " primary_items") : "null");
            sb.append(',').append(holderSetTag(enchantment.exclusiveSet(), true, key + " exclusive_set"));
            List<String> slots = new ArrayList<>();
            for (EquipmentSlotGroup group : def.slots()) {
                slots.add(group.getSerializedName());
            }
            sb.append(',').append(strings(slots));
            sb.append(']').append(id + 1 < registry.size() ? ",\n" : "\n");
        }
        return sb.append("  ]").toString();
    }

    // ------------------------------------------------------------------ light

    private static String d(final double value) {
        return Double.toString(value);
    }

    private final class Light {
        final List<VoxelShape> faces = new ArrayList<>();
        final IdentityHashMap<VoxelShape, Integer> faceIds = new IdentityHashMap<>();
        final List<String> records = new ArrayList<>();
        final Map<String, Integer> recordIds = new HashMap<>();
        final int[] states;

        Light() {
            this.faces.add(Shapes.empty());
            this.faceIds.put(Shapes.empty(), 0);
            this.faces.add(Shapes.block());
            this.faceIds.put(Shapes.block(), 1);
            int stateCount = Block.BLOCK_STATE_REGISTRY.size();
            if (stateCount != EXPECTED_STATE_COUNT) {
                throw new IllegalStateException("expected " + EXPECTED_STATE_COUNT + " block states, found " + stateCount);
            }
            if (Block.BLOCK_STATE_REGISTRY.byId(0) != Blocks.AIR.defaultBlockState()) {
                throw new IllegalStateException("block state 0 is not minecraft:air");
            }
            this.states = new int[stateCount];
            for (int id = 0; id < stateCount; id++) {
                BlockState state = Block.BLOCK_STATE_REGISTRY.byId(id);
                if (state == null || Block.getId(state) != id) {
                    throw new IllegalStateException("block state ids are not dense at " + id);
                }
                this.states[id] = this.recordId(state);
            }
        }

        /* Geometric deduplication: Shapes.faceShapeOccludes depends on the
         * covered volume only (its identity test against Shapes.block() gives
         * the same answer as the volume test), and the matrix is checked
         * against every distinct shape object below. */
        int faceId(final VoxelShape shape) {
            Integer id = this.faceIds.get(shape);
            if (id != null) {
                return id;
            }
            for (int i = 0; i < this.faces.size(); i++) {
                if (!Shapes.joinIsNotEmpty(shape, this.faces.get(i), BooleanOp.NOT_SAME)) {
                    this.faceIds.put(shape, i);
                    return i;
                }
            }
            id = this.faces.size();
            this.faces.add(shape);
            this.faceIds.put(shape, id);
            return id;
        }

        int recordId(final BlockState state) {
            List<String> flags = new ArrayList<>();
            if (state.canOcclude()) {
                flags.add("can_occlude");
            }
            if (state.useShapeForLightOcclusion()) {
                flags.add("use_shape");
            }
            if (state.propagatesSkylightDown()) {
                flags.add("skylight_down");
            }
            int emission = state.getLightEmission();
            int dampening = state.getLightDampening();
            if (emission < 0 || emission > 15 || dampening < 0 || dampening > 15) {
                throw new IllegalStateException("light value out of range: " + state);
            }
            StringBuilder sb = new StringBuilder("[").append(emission).append(',').append(dampening).append(',').append(strings(flags)).append(",[");
            for (Direction direction : Direction.values()) {
                if (direction.ordinal() > 0) {
                    sb.append(',');
                }
                sb.append(this.faceId(state.getFaceOcclusionShape(direction)));
            }
            String record = sb.append("]]").toString();
            Integer id = this.recordIds.get(record);
            if (id == null) {
                id = this.records.size();
                this.records.add(record);
                this.recordIds.put(record, id);
            }
            return id;
        }

        String json() {
            int n = this.faces.size();
            boolean[][] occludes = new boolean[n][n];
            for (int a = 0; a < n; a++) {
                for (int b = 0; b < n; b++) {
                    occludes[a][b] = Shapes.faceShapeOccludes(this.faces.get(a), this.faces.get(b));
                }
            }
            /* Every distinct face object agrees with its id's row and column. */
            for (Map.Entry<VoxelShape, Integer> e : this.faceIds.entrySet()) {
                int a = e.getValue();
                for (int b = 0; b < n; b++) {
                    if (Shapes.faceShapeOccludes(e.getKey(), this.faces.get(b)) != occludes[a][b]
                        || Shapes.faceShapeOccludes(this.faces.get(b), e.getKey()) != occludes[b][a]) {
                        throw new IllegalStateException("face shape id " + a + " is not uniform");
                    }
                }
            }
            StringBuilder sb = new StringBuilder("{\n");
            sb.append("    \"block_state_count\": ").append(this.states.length).append(",\n");
            sb.append("    \"directions\": [");
            for (Direction direction : Direction.values()) {
                sb.append(direction.ordinal() > 0 ? ", " : "").append(q(direction.getSerializedName()));
            }
            sb.append("],\n");
            sb.append("    \"face_shapes\": [\n");
            for (int i = 0; i < n; i++) {
                sb.append("      [");
                List<AABB> boxes = this.faces.get(i).toAabbs();
                for (int j = 0; j < boxes.size(); j++) {
                    AABB box = boxes.get(j);
                    sb.append(j > 0 ? "," : "").append('[').append(d(box.minX)).append(',').append(d(box.minY)).append(',').append(d(box.minZ));
                    sb.append(',').append(d(box.maxX)).append(',').append(d(box.maxY)).append(',').append(d(box.maxZ)).append(']');
                }
                sb.append(']').append(i + 1 < n ? ",\n" : "\n");
            }
            sb.append("    ],\n");
            sb.append("    \"face_occludes\": [\n");
            for (int a = 0; a < n; a++) {
                StringBuilder row = new StringBuilder();
                for (int b = 0; b < n; b++) {
                    row.append(occludes[a][b] ? '1' : '0');
                }
                sb.append("      ").append(q(row.toString())).append(a + 1 < n ? ",\n" : "\n");
            }
            sb.append("    ],\n");
            sb.append("    \"records_fields\": [\"emission\", \"dampening\", \"flags\", \"face_shapes\"],\n");
            sb.append("    \"records\": [\n");
            for (int i = 0; i < this.records.size(); i++) {
                sb.append("      ").append(this.records.get(i)).append(i + 1 < this.records.size() ? ",\n" : "\n");
            }
            sb.append("    ],\n");
            sb.append("    \"states\": [\n");
            for (int i = 0; i < this.states.length; i += 32) {
                sb.append("      ");
                for (int j = i; j < Math.min(this.states.length, i + 32); j++) {
                    sb.append(this.states[j]);
                    if (j + 1 < this.states.length) {
                        sb.append(j + 1 < i + 32 ? "," : ",\n");
                    }
                }
            }
            sb.append("\n    ]\n");
            return sb.append("  }").toString();
        }
    }

    // ------------------------------------------------------------------ main

    private void run(final Path output) throws IOException {
        String items = this.items();
        String light = new Light().json();
        StringBuilder out = new StringBuilder();
        out.append("{\n");
        out.append("  \"format\": \"mcprotocol.c items and light\",\n");
        out.append("  \"format_version\": 1,\n");
        out.append("  \"protocol\": ").append(PROTOCOL).append(",\n");
        out.append("  \"game_version\": ").append(q(SharedConstants.getCurrentVersion().name())).append(",\n");
        out.append("  \"generator\": \"tools/medium_extractor/ExtractItemsLight.java\",\n");
        out.append("  \"notes\": [\n");
        out.append("    \"Generated from Mojang code at run time; regenerate with tools/medium_extractor/run.sh.\",\n");
        out.append("    \"feature_flags: FeatureFlagRegistry names, index = bit of FeatureFlagSet (MC777_FEATURE_*).\",\n");
        out.append("    \"items[id] = [key, item_classes index of item.getClass(), requiredFeatures, flags, BlockItem.getBlock key or null, [[component type id, component_values index], ...]].\",\n");
        out.append("    \"Item components are Item.components() bound over the vanilla data-pack registries, encoded with DataComponentType.streamCodec() (PLAY), in type id order.\",\n");
        out.append("    \"component_values are hex, deduplicated; each one decodes back to an equal value with nothing left over.\",\n");
        out.append("    \"item_classes: Java class (binary name without package) and the index of its superclass, -1 for Item.\",\n");
        out.append("    \"static_registries: keys in id order of the built-in registries component stream codecs reference by id.\",\n");
        out.append("    \"equipment_slot_groups: EquipmentSlotGroup names in ordinal order (Mc777EnchantmentDef.slots bits).\",\n");
        out.append("    \"enchantments: registry id order (= key order) of the vanilla pack: [key, max_level, anvil_cost, weight, supported_items tag, primary_items tag or null, exclusive_set tag or null, slots].\",\n");
        out.append("    \"light.states[state_id] indexes light.records; face_shapes ids: 0 = Shapes.empty(), 1 = Shapes.block(), others deduplicated by volume (AABBs of toAabbs()).\",\n");
        out.append("    \"light.face_occludes[a][b] = Shapes.faceShapeOccludes(face a, face b).\"\n");
        out.append("  ],\n");
        List<String> flagNames = new ArrayList<>();
        for (FeatureFlag flag : FEATURE_FLAGS) {
            flagNames.add(FeatureFlags.REGISTRY.toNames(FeatureFlagSet.of(flag)).iterator().next().toString());
        }
        if (!FeatureFlags.REGISTRY.allFlags().isSubsetOf(FeatureFlagSet.of(FEATURE_FLAGS[0], FEATURE_FLAGS[1], FEATURE_FLAGS[2], FEATURE_FLAGS[3]))) {
            throw new IllegalStateException("feature flags changed: " + FeatureFlags.REGISTRY.toNames(FeatureFlags.REGISTRY.allFlags()));
        }
        out.append("  \"feature_flags\": ").append(strings(flagNames)).append(",\n");
        List<String> groups = new ArrayList<>();
        for (EquipmentSlotGroup group : EquipmentSlotGroup.values()) {
            groups.add(group.getSerializedName());
        }
        out.append("  \"equipment_slot_groups\": ").append(strings(groups)).append(",\n");
        out.append("  \"component_types_fields\": [\"key\", \"transient\"],\n");
        out.append("  \"component_types\": ").append(componentTypes()).append(",\n");
        out.append("  \"item_classes_fields\": [\"name\", \"parent\"],\n");
        out.append("  \"item_classes\": ").append(this.itemClasses()).append(",\n");
        out.append("  \"items_fields\": [\"key\", \"class\", \"features\", \"flags\", \"block\", \"components\"],\n");
        out.append("  \"items\": ").append(items).append(",\n");
        out.append("  \"component_values\": ").append(this.componentValues()).append(",\n");
        out.append("  \"static_registries\": ").append(staticRegistries()).append(",\n");
        out.append("  \"enchantments_fields\": [\"key\", \"max_level\", \"anvil_cost\", \"weight\", \"supported_items\", \"primary_items\", \"exclusive_set\", \"slots\"],\n");
        out.append("  \"enchantments\": ").append(this.enchantments()).append(",\n");
        out.append("  \"light\": ").append(light).append("\n");
        out.append("}\n");

        Files.createDirectories(output.toAbsolutePath().getParent());
        try (Writer writer = Files.newBufferedWriter(output, StandardCharsets.UTF_8)) {
            writer.write(out.toString());
        }
        System.err.printf("items=%d classes=%d values=%d%n", BuiltInRegistries.ITEM.size(), this.itemClasses.size(), this.values.size());
    }

    public static void main(final String[] args) throws IOException {
        if (args.length != 1) {
            System.err.println("usage: ExtractItemsLight <output.json>");
            System.exit(2);
        }
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        RegistryAccess.Frozen access = loadVanillaRegistries();
        bindComponents(access);
        new ExtractItemsLight(access).run(Path.of(args[0]));
    }
}
