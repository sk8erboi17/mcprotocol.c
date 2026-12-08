/*
 * Prints the expected values of tests/medium_itemdata_test.c from Mojang
 * 26.3 code (run with tools/medium_extractor/run.sh --samples).
 *
 * The values are read from the game at run time, independently of
 * ExtractItemsLight.java and of the generated JSON: sampled items
 * (registry ids, Java classes, BlockItem blocks, prototype components
 * encoded with their stream codec), sampled block states (light
 * properties and Shapes.faceShapeOccludes over their face occlusion
 * shapes) and FNV-1a 64 digests over whole tables (every item prototype,
 * every block state light record, every static registry key, every
 * enchantment definition), so the C test checks the generated slots
 * entry by entry against Mojang code.
 *
 * The registries are built the way a vanilla 26.3 server builds them from
 * the vanilla data pack, and the item components are bound over them, as
 * a vanilla client connected to that server binds them.
 */

import io.netty.buffer.ByteBuf;
import io.netty.buffer.Unpooled;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import net.minecraft.SharedConstants;
import net.minecraft.core.Direction;
import net.minecraft.core.HolderLookup;
import net.minecraft.core.HolderSet;
import net.minecraft.core.LayeredRegistryAccess;
import net.minecraft.core.Registry;
import net.minecraft.core.RegistryAccess;
import net.minecraft.core.component.DataComponentInitializers;
import net.minecraft.core.component.DataComponentType;
import net.minecraft.core.component.DataComponents;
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
import net.minecraft.tags.TagLoader;
import net.minecraft.world.entity.EquipmentSlotGroup;
import net.minecraft.world.flag.FeatureFlag;
import net.minecraft.world.flag.FeatureFlagSet;
import net.minecraft.world.flag.FeatureFlags;
import net.minecraft.world.item.BlockItem;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.Items;
import net.minecraft.world.item.enchantment.Enchantment;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.Blocks;
import net.minecraft.world.level.block.LeavesBlock;
import net.minecraft.world.level.block.LiquidBlock;
import net.minecraft.world.level.block.RedstoneLampBlock;
import net.minecraft.world.level.block.SlabBlock;
import net.minecraft.world.level.block.SnowLayerBlock;
import net.minecraft.world.level.block.StairBlock;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.block.state.properties.Half;
import net.minecraft.world.level.block.state.properties.SlabType;
import net.minecraft.world.level.block.state.properties.StairsShape;
import net.minecraft.world.phys.shapes.Shapes;
import net.minecraft.world.phys.shapes.VoxelShape;

public final class PrintItemsLightSamples {
    /* stdout before Bootstrap wraps System.out into the game log */
    private static java.io.PrintStream OUT;
    private static RegistryAccess.Frozen access;
    /* MC777_FEATURE_* bit order */
    private static final FeatureFlag[] FEATURES = {
        FeatureFlags.VANILLA, FeatureFlags.TRADE_REBALANCE, FeatureFlags.REDSTONE_EXPERIMENTS, FeatureFlags.MINECART_IMPROVEMENTS
    };

    /* FNV-1a 64 */
    private static final class Digest {
        long hash = 0xcbf29ce484222325L;

        void b(final int value) {
            this.hash ^= value & 0xff;
            this.hash *= 0x100000001b3L;
        }

        void i32(final int value) {
            for (int shift = 0; shift < 32; shift += 8) {
                this.b(value >>> shift);
            }
        }

        void bytes(final byte[] data) {
            for (byte value : data) {
                this.b(value);
            }
        }

        void str(final String text) {
            this.bytes(text.getBytes(StandardCharsets.US_ASCII));
            this.b(0);
        }

        String c() {
            return String.format("0x%016XULL", this.hash);
        }
    }

    private static RegistryAccess.Frozen loadVanillaRegistries() {
        VanillaPackResources vanilla = ServerPacksSource.createVanillaPackSource();
        try (MultiPackResourceManager resources = new MultiPackResourceManager(PackType.SERVER_DATA, List.<PackResources>of(vanilla.fullResources()))) {
            LayeredRegistryAccess<RegistryLayer> layers = RegistryLayer.createRegistryAccess();
            List<Registry.PendingTags<?>> staticTags = TagLoader.loadTagsForExistingRegistries(resources, layers.getLayer(RegistryLayer.STATIC));
            List<HolderLookup.RegistryLookup<?>> worldLookups = TagLoader.buildUpdatedLookups(layers.getAccessForLoading(RegistryLayer.WORLD), staticTags);
            RegistryAccess.Frozen world = RegistryDataLoader.load(resources, worldLookups, RegistryDataLoader.WORLD_REGISTRIES, Runnable::run).join();
            staticTags.forEach(Registry.PendingTags::apply);
            return layers.replaceFrom(RegistryLayer.WORLD, world).compositeAccess();
        }
    }

    @SuppressWarnings("unchecked")
    private static <T> byte[] encode(final DataComponentType<T> type, final Object value) {
        ByteBuf raw = Unpooled.buffer();
        RegistryFriendlyByteBuf buf = new RegistryFriendlyByteBuf(raw, access);
        ((StreamCodec<? super RegistryFriendlyByteBuf, T>)type.streamCodec()).encode(buf, (T)value);
        byte[] bytes = new byte[buf.readableBytes()];
        buf.getBytes(0, bytes);
        return bytes;
    }

    private static String cBytes(final byte[] bytes) {
        StringBuilder sb = new StringBuilder("\"");
        for (byte b : bytes) {
            sb.append(String.format("\\x%02x", b & 0xff));
            /* a hex escape never runs into the next one */
        }
        return sb.append('"').toString();
    }

    private static String classMacro(final Class<?> cls) {
        String name = cls.getName().substring(cls.getName().lastIndexOf('.') + 1).replace('$', '_');
        String snake = name.replaceAll("(?<=[a-z0-9])(?=[A-Z])|(?<=[A-Z])(?=[A-Z][a-z])", "_");
        return "MC777_ITEM_CLASS_" + snake.toUpperCase();
    }

    // ------------------------------------------------------------------ items

    private static void printItems() {
        Item[] samples = {
            Items.AIR, Items.STONE, Items.DIAMOND_SWORD, Items.SHIELD, Items.ELYTRA, Items.POTION, Items.WRITTEN_BOOK,
            Items.SHULKER_BOX, Items.BUNDLE, Items.LAPIS_LAZULI, Items.BUCKET, Items.COAL, Items.BLAZE_POWDER,
            Items.BANNER.pick(net.minecraft.world.item.DyeColor.WHITE), Items.MUSIC_DISC_13, Items.WOODEN_SPEAR, Items.IRON_AXE, Items.TURTLE_HELMET,
            Items.GOAT_HORN, Items.SPLASH_POTION, Items.CROSSBOW, Items.ENCHANTED_BOOK, Items.TOTEM_OF_UNDYING
        };
        DataComponentType<?>[] types = {
            DataComponents.MAX_STACK_SIZE, DataComponents.MAX_DAMAGE, DataComponents.DAMAGE, DataComponents.EQUIPPABLE,
            DataComponents.COOKING_FUEL, DataComponents.BREWING_FUEL, DataComponents.ENCHANTABLE, DataComponents.REPAIRABLE,
            DataComponents.ITEM_NAME, DataComponents.ITEM_MODEL, DataComponents.GLIDER, DataComponents.DAMAGE_TYPE,
            DataComponents.JUKEBOX_PLAYABLE, DataComponents.PROVIDES_TRIM_MATERIAL, DataComponents.BLOCK_TRANSFORMER,
            DataComponents.POTION_CONTENTS, DataComponents.CONTAINER, DataComponents.BUNDLE_CONTENTS,
            DataComponents.WRITTEN_BOOK_CONTENT, DataComponents.BLOCKS_ATTACKS, DataComponents.INSTRUMENT,
            DataComponents.STORED_ENCHANTMENTS, DataComponents.DEATH_PROTECTION, DataComponents.CUSTOM_NAME
        };
        OUT.println("static const SampleItem sample_items[] = {");
        for (Item item : samples) {
            int id = BuiltInRegistries.ITEM.getId(item);
            int block = item instanceof BlockItem blockItem ? BuiltInRegistries.BLOCK.getId(blockItem.getBlock()) : -1;
            int features = 0;
            for (int bit = 0; bit < FEATURES.length; bit++) {
                if (FeatureFlagSet.of(FEATURES[bit]).isSubsetOf(item.requiredFeatures())) {
                    features |= 1 << bit;
                }
            }
            OUT.printf("    {\"%s\", %d, %s, %d, %d, 0x%XU},%n", BuiltInRegistries.ITEM.getKey(item), id, classMacro(item.getClass()),
                block, item.canFitInsideContainerItems() ? 1 : 0, features);
        }
        OUT.println("};");
        OUT.println();
        OUT.println("static const SampleComponent sample_components[] = {");
        for (Item item : samples) {
            for (DataComponentType<?> type : types) {
                Object value = item.components().get(type);
                String typeKey = BuiltInRegistries.DATA_COMPONENT_TYPE.getKey(type).toString();
                if (value == null) {
                    OUT.printf("    {\"%s\", %d, 0, 0, NULL}, /* %s absent */%n", BuiltInRegistries.ITEM.getKey(item),
                        BuiltInRegistries.DATA_COMPONENT_TYPE.getId(type), typeKey);
                } else {
                    byte[] bytes = encode(type, value);
                    OUT.printf("    {\"%s\", %d, 1, %d, %s}, /* %s */%n", BuiltInRegistries.ITEM.getKey(item),
                        BuiltInRegistries.DATA_COMPONENT_TYPE.getId(type), bytes.length, cBytes(bytes), typeKey);
                }
            }
        }
        OUT.println("};");
        OUT.println();
    }

    private static void printItemDigests() {
        Digest prototypes = new Digest();
        Digest facts = new Digest();
        int count = BuiltInRegistries.ITEM.size();
        for (int id = 0; id < count; id++) {
            Item item = BuiltInRegistries.ITEM.byId(id);
            prototypes.str(BuiltInRegistries.ITEM.getKey(item).toString());
            for (int type = 0; type < BuiltInRegistries.DATA_COMPONENT_TYPE.size(); type++) {
                DataComponentType<?> componentType = BuiltInRegistries.DATA_COMPONENT_TYPE.byId(type);
                Object value = item.components().get(componentType);
                if (value != null) {
                    byte[] bytes = encode(componentType, value);
                    prototypes.i32(type);
                    prototypes.i32(bytes.length);
                    prototypes.bytes(bytes);
                }
            }
            facts.i32(item instanceof BlockItem blockItem ? BuiltInRegistries.BLOCK.getId(blockItem.getBlock()) : -1);
            facts.b(item.canFitInsideContainerItems() ? 1 : 0);
            facts.b(FeatureFlags.REGISTRY.toNames(item.requiredFeatures()).size());
        }
        Digest types = new Digest();
        for (int type = 0; type < BuiltInRegistries.DATA_COMPONENT_TYPE.size(); type++) {
            DataComponentType<?> componentType = BuiltInRegistries.DATA_COMPONENT_TYPE.byId(type);
            types.str(BuiltInRegistries.DATA_COMPONENT_TYPE.getKey(componentType).toString());
            types.b(componentType.isTransient() ? 1 : 0);
        }
        OUT.printf("#define SAMPLE_ITEM_COUNT %d%n", count);
        OUT.printf("#define SAMPLE_COMPONENT_TYPE_COUNT %d%n", BuiltInRegistries.DATA_COMPONENT_TYPE.size());
        OUT.printf("#define SAMPLE_DIGEST_ITEM_PROTOTYPES %s%n", prototypes.c());
        OUT.printf("#define SAMPLE_DIGEST_ITEM_FACTS %s /* block id, fits flag, feature count */%n", facts.c());
        OUT.printf("#define SAMPLE_DIGEST_COMPONENT_TYPES %s%n", types.c());
        OUT.println();
    }

    @SuppressWarnings("unchecked")
    private static void printRegistries() {
        List<ResourceKey<? extends Registry<?>>> keys = List.of(
            Registries.ATTRIBUTE, Registries.BLOCK, Registries.BLOCK_ENTITY_TYPE, Registries.CONSUME_EFFECT_TYPE,
            Registries.DATA_COMPONENT_PREDICATE_TYPE, Registries.DATA_COMPONENT_TYPE, Registries.ENTITY_TYPE, Registries.ITEM,
            Registries.MAP_DECORATION_TYPE, Registries.MOB_EFFECT, Registries.POTION, Registries.SOUND_EVENT,
            Registries.VILLAGER_PROFESSION, Registries.VILLAGER_TYPE
        );
        OUT.println("static const SampleRegistry sample_registries[] = {");
        for (ResourceKey<? extends Registry<?>> key : keys) {
            Registry<Object> registry = (Registry<Object>)BuiltInRegistries.REGISTRY.getValue(key.identifier());
            Digest digest = new Digest();
            for (int id = 0; id < registry.size(); id++) {
                digest.str(registry.getKey(registry.byId(id)).toString());
            }
            int last = registry.size() - 1;
            OUT.printf("    {\"%s\", %d, \"%s\", \"%s\", %s},%n", key.identifier(), registry.size(),
                registry.getKey(registry.byId(0)), registry.getKey(registry.byId(last)), digest.c());
        }
        OUT.println("};");
        OUT.println();
    }

    private static String tag(final HolderSet<?> set) {
        return set.unwrapKey().map(t -> "\"" + t.location() + "\"").orElse("NULL");
    }

    private static void printEnchantments() {
        Registry<Enchantment> registry = access.lookupOrThrow(Registries.ENCHANTMENT);
        Digest digest = new Digest();
        OUT.println("static const SampleEnchantment sample_enchantments[] = {");
        for (int id = 0; id < registry.size(); id++) {
            Enchantment enchantment = registry.byId(id);
            Enchantment.EnchantmentDefinition def = enchantment.definition();
            String key = registry.getKey(enchantment).toString();
            int slots = 0;
            for (EquipmentSlotGroup group : def.slots()) {
                slots |= 1 << group.ordinal();
            }
            String primary = def.primaryItems().map(PrintItemsLightSamples::tag).orElse("NULL");
            String exclusive = tag(enchantment.exclusiveSet());
            digest.str(key);
            digest.i32(def.maxLevel());
            digest.i32(def.anvilCost());
            digest.i32(def.weight());
            digest.str(def.supportedItems().unwrapKey().orElseThrow().location().toString());
            digest.str(primary.equals("NULL") ? "" : primary.substring(1, primary.length() - 1));
            digest.str(exclusive.equals("NULL") ? "" : exclusive.substring(1, exclusive.length() - 1));
            digest.i32(slots);
            if (key.equals("minecraft:sharpness") || key.equals("minecraft:mending") || key.equals("minecraft:binding_curse")
                || key.equals("minecraft:protection") || key.equals("minecraft:lunge") || key.equals("minecraft:density")) {
                OUT.printf("    {\"%s\", %d, %d, %d, %s, %s, %s, 0x%03XU},%n", key, def.maxLevel(), def.anvilCost(), def.weight(),
                    tag(def.supportedItems()), primary, exclusive, slots);
            }
        }
        OUT.println("};");
        OUT.printf("#define SAMPLE_ENCHANTMENT_COUNT %d%n", registry.size());
        OUT.printf("#define SAMPLE_DIGEST_ENCHANTMENTS %s%n", digest.c());
        OUT.println();
    }

    // ------------------------------------------------------------------ light

    /* 0: empty volume, 1: the full block volume, 2: a partial face */
    private static int faceClass(final VoxelShape face) {
        if (face.isEmpty()) {
            return 0;
        }
        return Shapes.faceShapeOccludes(face, Shapes.empty()) ? 1 : 2;
    }

    private static int flags(final BlockState state) {
        return (state.canOcclude() ? 1 : 0) | (state.useShapeForLightOcclusion() ? 2 : 0) | (state.propagatesSkylightDown() ? 4 : 0);
    }

    private static String describe(final BlockState state) {
        return state.toString().replace("Block{", "").replace("}", "");
    }

    private static void printLight() {
        BlockState bottomSlab = Blocks.STONE_SLAB.defaultBlockState().setValue(SlabBlock.TYPE, SlabType.BOTTOM);
        BlockState topSlab = Blocks.STONE_SLAB.defaultBlockState().setValue(SlabBlock.TYPE, SlabType.TOP);
        BlockState doubleSlab = Blocks.STONE_SLAB.defaultBlockState().setValue(SlabBlock.TYPE, SlabType.DOUBLE);
        BlockState stairs = Blocks.OAK_STAIRS.defaultBlockState();
        BlockState stairsTopOuter = Blocks.OAK_STAIRS.defaultBlockState().setValue(StairBlock.HALF, Half.TOP)
            .setValue(StairBlock.SHAPE, StairsShape.OUTER_LEFT).setValue(StairBlock.FACING, Direction.EAST);
        BlockState snow1 = Blocks.SNOW.defaultBlockState().setValue(SnowLayerBlock.LAYERS, 1);
        BlockState snow8 = Blocks.SNOW.defaultBlockState().setValue(SnowLayerBlock.LAYERS, 8);
        BlockState[] states = {
            Blocks.AIR.defaultBlockState(), Blocks.CAVE_AIR.defaultBlockState(), Blocks.STONE.defaultBlockState(),
            Blocks.TORCH.defaultBlockState(), Blocks.WALL_TORCH.defaultBlockState(), Blocks.GLOWSTONE.defaultBlockState(),
            Blocks.WATER.defaultBlockState(), Blocks.WATER.defaultBlockState().setValue(LiquidBlock.LEVEL, 7),
            Blocks.LAVA.defaultBlockState(), Blocks.LAVA.defaultBlockState().setValue(LiquidBlock.LEVEL, 3),
            Blocks.OAK_LEAVES.defaultBlockState(), Blocks.OAK_LEAVES.defaultBlockState().setValue(LeavesBlock.PERSISTENT, true),
            Blocks.GLASS.defaultBlockState(), Blocks.TINTED_GLASS.defaultBlockState(), Blocks.ICE.defaultBlockState(),
            bottomSlab, topSlab, doubleSlab, stairs, stairsTopOuter, snow1, snow8, Blocks.DIRT_PATH.defaultBlockState(),
            Blocks.FARMLAND.defaultBlockState(), Blocks.SEA_LANTERN.defaultBlockState(), Blocks.JACK_O_LANTERN.defaultBlockState(),
            Blocks.REDSTONE_LAMP.defaultBlockState().setValue(RedstoneLampBlock.LIT, true), Blocks.REDSTONE_LAMP.defaultBlockState(),
            Blocks.BEACON.defaultBlockState(), Blocks.SOUL_SAND.defaultBlockState(), Blocks.COBWEB.defaultBlockState(),
            Blocks.SLIME_BLOCK.defaultBlockState(), Blocks.BARRIER.defaultBlockState(), Blocks.HONEY_BLOCK.defaultBlockState()
        };
        OUT.println("static const SampleLight sample_light[] = {");
        for (BlockState state : states) {
            StringBuilder faces = new StringBuilder();
            for (Direction direction : Direction.values()) {
                faces.append(direction.ordinal() > 0 ? "," : "").append(faceClass(state.getFaceOcclusionShape(direction)));
            }
            OUT.printf("    {%d, %d, %d, %d, {%s}}, /* %s */%n", Block.getId(state), state.getLightEmission(), state.getLightDampening(),
                flags(state), faces, describe(state));
        }
        OUT.println("};");
        OUT.println();

        Object[][] pairs = {
            {bottomSlab, Direction.NORTH, topSlab, Direction.SOUTH},
            {bottomSlab, Direction.NORTH, bottomSlab, Direction.SOUTH},
            {topSlab, Direction.EAST, topSlab, Direction.WEST},
            {bottomSlab, Direction.UP, topSlab, Direction.DOWN},
            {bottomSlab, Direction.DOWN, Blocks.AIR.defaultBlockState(), Direction.UP},
            {stairs, Direction.NORTH, Blocks.AIR.defaultBlockState(), Direction.SOUTH},
            {stairs, Direction.SOUTH, Blocks.AIR.defaultBlockState(), Direction.NORTH},
            {stairs, Direction.EAST, stairs, Direction.WEST},
            {stairs, Direction.EAST, topSlab, Direction.WEST},
            {stairsTopOuter, Direction.DOWN, Blocks.AIR.defaultBlockState(), Direction.UP},
            {stairsTopOuter, Direction.NORTH, bottomSlab, Direction.SOUTH},
            {stairsTopOuter, Direction.UP, stairs, Direction.DOWN},
            {snow1, Direction.DOWN, Blocks.AIR.defaultBlockState(), Direction.UP},
            {snow1, Direction.NORTH, topSlab, Direction.SOUTH},
            {snow8, Direction.UP, Blocks.AIR.defaultBlockState(), Direction.DOWN},
            {Blocks.DIRT_PATH.defaultBlockState(), Direction.UP, Blocks.AIR.defaultBlockState(), Direction.DOWN},
            {Blocks.DIRT_PATH.defaultBlockState(), Direction.NORTH, topSlab, Direction.SOUTH},
            {Blocks.STONE.defaultBlockState(), Direction.UP, Blocks.AIR.defaultBlockState(), Direction.DOWN},
            {Blocks.AIR.defaultBlockState(), Direction.UP, Blocks.AIR.defaultBlockState(), Direction.DOWN},
            {Blocks.SOUL_SAND.defaultBlockState(), Direction.UP, Blocks.AIR.defaultBlockState(), Direction.DOWN}
        };
        OUT.println("static const SampleOcclusion sample_occlusion[] = {");
        for (Object[] pair : pairs) {
            BlockState a = (BlockState)pair[0];
            Direction da = (Direction)pair[1];
            BlockState b = (BlockState)pair[2];
            Direction db = (Direction)pair[3];
            boolean result = Shapes.faceShapeOccludes(a.getFaceOcclusionShape(da), b.getFaceOcclusionShape(db));
            OUT.printf("    {%d, %d, %d, %d, %d}, /* %s %s | %s %s */%n", Block.getId(a), da.ordinal(), Block.getId(b), db.ordinal(),
                result ? 1 : 0, describe(a), da.getSerializedName(), describe(b), db.getSerializedName());
        }
        OUT.println("};");
        OUT.println();

        Digest digest = new Digest();
        for (int id = 0; id < Block.BLOCK_STATE_REGISTRY.size(); id++) {
            BlockState state = Block.BLOCK_STATE_REGISTRY.byId(id);
            digest.b(state.getLightEmission());
            digest.b(state.getLightDampening());
            digest.b(flags(state));
            for (Direction direction : Direction.values()) {
                digest.b(faceClass(state.getFaceOcclusionShape(direction)));
            }
        }
        OUT.printf("#define SAMPLE_STATE_COUNT %d%n", Block.BLOCK_STATE_REGISTRY.size());
        OUT.printf("#define SAMPLE_DIGEST_LIGHT %s /* emission, dampening, flags, 6 face classes per state */%n", digest.c());
    }

    public static void main(final String[] args) {
        OUT = System.out;
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        access = loadVanillaRegistries();
        BuiltInRegistries.DATA_COMPONENT_INITIALIZERS.build(access).forEach(DataComponentInitializers.PendingComponents::apply);
        OUT.println("/* ---- BEGIN SAMPLES: printed by tools/medium_extractor/run.sh --samples (Mojang 26.3 code) ---- */");
        printItems();
        printItemDigests();
        printRegistries();
        printEnchantments();
        printLight();
        OUT.println("/* ---- END SAMPLES ---- */");
    }
}
