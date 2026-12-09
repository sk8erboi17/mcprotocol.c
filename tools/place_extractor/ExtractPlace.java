/*
 * Block placement data extractor for the MEDIUM level (protocol 777,
 * Minecraft 26.3), sub-project 4 phase 2.
 *
 * Runs against the unobfuscated 26.3 client classpath (never committed; see
 * run.sh) and writes schema/derived/777-place.json:
 *
 *  - the block state layout (the properties of every block, their value names
 *    and strides in the block state id), so that the C placement code can set
 *    a property of a state id without the Java StateDefinition;
 *  - per block: which BlockBehaviour hooks the class declares (canSurvive,
 *    updateShape, neighborChanged, setPlacedBy, canBeReplaced with a
 *    context, useItemOn, useWithoutItem), whether it is waterloggable or has
 *    a block entity, and the placement family (the class that declares
 *    getStateForPlacement);
 *  - per BlockItem: the block, the wall block of a StandingAndWallBlockItem
 *    and the item class;
 *  - the client side result of BlockState.useWithoutItem and useItemOn for
 *    every state (what the player's right click does on a block before the
 *    held item is used), measured by running Mojang's code on a client-side
 *    Level (tools/physics_oracle OracleLevel);
 *  - the placement reaction table: which neighbour blocks change when a
 *    block of a given signature is placed next to them (Level.setBlock with
 *    flags 11 on the same client-side Level).
 *
 * Every value is read from Mojang code at run time; this file only decides
 * how to classify and serialise them. Output is deterministic.
 */

import java.io.IOException;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import net.minecraft.SharedConstants;
import net.minecraft.commands.Commands;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Direction;
import net.minecraft.core.Holder;
import net.minecraft.core.LayeredRegistryAccess;
import net.minecraft.core.RegistryAccess;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.core.registries.Registries;
import net.minecraft.server.Bootstrap;
import net.minecraft.server.RegistryLayer;
import net.minecraft.server.WorldLoader;
import net.minecraft.server.packs.repository.PackRepository;
import net.minecraft.server.packs.repository.ServerPacksSource;
import net.minecraft.server.permissions.LevelBasedPermissionSet;
import net.minecraft.util.Util;
import net.minecraft.world.InteractionHand;
import net.minecraft.world.InteractionResult;
import net.minecraft.world.flag.FeatureFlags;
import net.minecraft.world.item.BlockItem;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.Items;
import net.minecraft.world.level.GameType;
import net.minecraft.world.level.WorldDataConfiguration;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.Blocks;
import net.minecraft.world.level.block.EntityBlock;
import net.minecraft.world.level.block.SimpleWaterloggedBlock;
import net.minecraft.world.level.block.state.BlockBehaviour;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.block.state.properties.Property;
import net.minecraft.world.level.dimension.BuiltinDimensionTypes;
import net.minecraft.world.level.dimension.DimensionType;
import net.minecraft.world.phys.BlockHitResult;
import net.minecraft.world.phys.Vec3;

public final class ExtractPlace {
    private static final int EXPECTED_STATE_COUNT = 35723;

    /* block flag bits (mirrored by MC777_PL_BF_* in api.c) */
    private static final int BF_CAN_SURVIVE = 1;
    private static final int BF_UPDATE_SHAPE = 2;
    private static final int BF_NEIGHBOR_CHANGED = 4;
    private static final int BF_SET_PLACED_BY = 8;
    private static final int BF_REPLACE_CONTEXT = 16;
    private static final int BF_USE_ITEM_ON = 32;
    private static final int BF_USE_WITHOUT_ITEM = 64;
    private static final int BF_BLOCK_ENTITY = 128;
    private static final int BF_WATERLOGGABLE = 256;
    private static final int BF_INDIRECT = 512;
    private static final int BF_NOT_VANILLA = 1024;
    private static final int BF_ON_PLACE = 2048;
    private static final int BF_STAIRS = 4096;
    private static final int BF_TOGGLE_OPEN = 8192;

    /* placement families: the class that declares getStateForPlacement */
    private static final String[] FAMILIES = {
        "unsupported", "plain", "pillar", "slab", "stairs", "face_attached", "hfacing", "wall_torch", "standing_torch",
    };

    private static final String[] HFACING_CLASSES = {
        "AbstractFurnaceBlock", "CarvedPumpkinBlock", "GlazedTerracottaBlock", "LoomBlock", "StonecutterBlock",
    };

    private final OracleLevel level;
    private final StringBuilder out = new StringBuilder(1 << 20);

    private ExtractPlace(final OracleLevel level) {
        this.level = level;
    }

    private static RegistryAccess.Frozen loadRegistries() throws Exception {
        PackRepository packs = ServerPacksSource.createVanillaTrustedRepository();
        WorldLoader.PackConfig packConfig = new WorldLoader.PackConfig(packs, WorldDataConfiguration.DEFAULT, false, true);
        WorldLoader.InitConfig init = new WorldLoader.InitConfig(packConfig, Commands.CommandSelection.DEDICATED, LevelBasedPermissionSet.OWNER);
        LayeredRegistryAccess<RegistryLayer> layers = Util.<LayeredRegistryAccess<RegistryLayer>>blockUntilDone(
            executor -> WorldLoader.load(
                init,
                context -> new WorldLoader.DataLoadOutput<>(Boolean.TRUE, context.datapackDimensions()),
                (resources, managers, registries, cookie) -> registries,
                Util.backgroundExecutor(),
                executor
            )
        ).get();
        return layers.compositeAccess();
    }

    /** The simple name of the class that declares the method (not BlockBehaviour itself), or "-". */
    private static String declaring(final Class<?> start, final String name, final Class<?>... parameters) {
        for (Class<?> k = start; k != null && k != Object.class && k != BlockBehaviour.class && k != Block.class; k = k.getSuperclass()) {
            for (Method m : k.getDeclaredMethods()) {
                if (m.isSynthetic() || !m.getName().equals(name)) continue;
                if (parameters.length == 0 || Arrays.equals(m.getParameterTypes(), parameters)) return k.getSimpleName();
            }
        }
        return "-";
    }

    private static boolean declares(final Class<?> start, final String name, final Class<?>... parameters) {
        return !declaring(start, name, parameters).equals("-");
    }

    private static boolean inChain(final Class<?> start, final String... names) {
        for (Class<?> k = start; k != null && k != Object.class; k = k.getSuperclass()) {
            for (String name : names) {
                if (k.getSimpleName().equals(name)) return true;
            }
        }
        return false;
    }

    private static int family(final Block block) {
        String decl = declaring(block.getClass(), "getStateForPlacement");
        int family;
        if (decl.equals("-")) {
            family = 1;
        } else {
            family = switch (decl) {
                case "RotatedPillarBlock" -> 2;
                case "SlabBlock" -> 3;
                case "StairBlock" -> 4;
                case "FaceAttachedHorizontalDirectionalBlock" -> 5;
                case "WallTorchBlock" -> 7;
                default -> Arrays.asList(HFACING_CLASSES).contains(decl) ? 6 : 0;
            };
        }
        /* the client side effects of a placement that the C port models are the family's own: another
         * canSurvive, setPlacedBy or indirect shape update makes the block unsupported */
        String survive = declaring(block.getClass(), "canSurvive");
        String expected = switch (family) {
            case 5 -> "FaceAttachedHorizontalDirectionalBlock";
            case 7 -> "WallTorchBlock";
            default -> "-";
        };
        if (family == 1 && survive.equals("BaseTorchBlock")) {
            family = 8;      /* a standing torch (placed through StandingAndWallBlockItem) */
        } else if (!survive.equals(expected)) {
            family = 0;
        }
        if (declares(block.getClass(), "setPlacedBy") || declares(block.getClass(), "updateIndirectNeighbourShapes")) family = 0;
        if (!block.isEnabled(FeatureFlags.DEFAULT_FLAGS)) family = 0;
        return family;
    }

    private static int blockFlags(final Block block) {
        Class<?> c = block.getClass();
        int flags = 0;
        if (declares(c, "canSurvive")) flags |= BF_CAN_SURVIVE;
        if (declares(c, "updateShape")) flags |= BF_UPDATE_SHAPE;
        if (declares(c, "neighborChanged")) flags |= BF_NEIGHBOR_CHANGED;
        if (declares(c, "setPlacedBy")) flags |= BF_SET_PLACED_BY;
        if (declares(c, "canBeReplaced", BlockState.class, net.minecraft.world.item.context.BlockPlaceContext.class)) flags |= BF_REPLACE_CONTEXT;
        if (declares(c, "useItemOn")) flags |= BF_USE_ITEM_ON;
        if (declares(c, "useWithoutItem")) flags |= BF_USE_WITHOUT_ITEM;
        if (block instanceof EntityBlock) flags |= BF_BLOCK_ENTITY;
        if (block instanceof SimpleWaterloggedBlock) flags |= BF_WATERLOGGABLE;
        if (declares(c, "updateIndirectNeighbourShapes")) flags |= BF_INDIRECT;
        if (!block.isEnabled(FeatureFlags.DEFAULT_FLAGS)) flags |= BF_NOT_VANILLA;
        if (declares(c, "onPlace")) flags |= BF_ON_PLACE;
        if (block instanceof net.minecraft.world.level.block.StairBlock) flags |= BF_STAIRS;
        if (block instanceof net.minecraft.world.level.block.DoorBlock || block instanceof net.minecraft.world.level.block.TrapDoorBlock) flags |= BF_TOGGLE_OPEN;
        return flags;
    }

    private static int itemKind(final Item item) {
        if (!(item instanceof BlockItem)) return declaresUseOn(item.getClass()) ? 6 : 0;
        return switch (item.getClass().getSimpleName()) {
            case "BlockItem" -> 1;
            case "StandingAndWallBlockItem" -> 2;
            case "DoubleHighBlockItem" -> 3;
            case "GameMasterBlockItem" -> 5;
            default -> 4;
        };
    }

    /** Item subclasses (below Item) that override useOn: they act on the clicked block. */
    private static boolean declaresUseOn(final Class<?> start) {
        for (Class<?> k = start; k != null && k != Object.class && k != Item.class; k = k.getSuperclass()) {
            for (Method m : k.getDeclaredMethods()) {
                if (!m.isSynthetic() && m.getName().equals("useOn")) return true;
            }
        }
        return false;
    }

    private static Block wallBlock(final Item item) throws Exception {
        for (Class<?> k = item.getClass(); k != null; k = k.getSuperclass()) {
            if (k.getSimpleName().equals("StandingAndWallBlockItem")) {
                Field f = k.getDeclaredField("wallBlock");
                f.setAccessible(true);
                return (Block)f.get(item);
            }
        }
        return null;
    }

    private static String quote(final String s) {
        return "\"" + s.replace("\\", "\\\\").replace("\"", "\\\"") + "\"";
    }

    private void run(final Path output) throws Exception {
        if (Block.BLOCK_STATE_REGISTRY.size() != EXPECTED_STATE_COUNT) {
            throw new IllegalStateException("expected 35723 block states");
        }
        Map<String, Integer> names = new LinkedHashMap<>();
        Map<String, Integer> values = new LinkedHashMap<>();
        List<int[]> props = new ArrayList<>();
        List<Integer> propValues = new ArrayList<>();
        List<int[]> blocks = new ArrayList<>();
        int blockCount = 0;
        for (Block block : BuiltInRegistries.BLOCK) {
            int first = Integer.MAX_VALUE;
            int count = 0;
            for (BlockState s : block.getStateDefinition().getPossibleStates()) {
                first = Math.min(first, Block.getId(s));
                count++;
            }
            BlockState def = block.defaultBlockState();
            int propFirst = props.size();
            int stride = 1;
            List<Property<?>> list = new ArrayList<>(block.getStateDefinition().getProperties());
            /* the id layout: find the stride of every property from the state ids */
            int[] strides = new int[list.size()];
            for (int p = 0; p < list.size(); p++) {
                Property<?> property = list.get(p);
                List<?> possible = new ArrayList<>(property.getPossibleValues());
                BlockState a = withValue(def, property, possible.get(0));
                BlockState b = possible.size() > 1 ? withValue(def, property, possible.get(1)) : a;
                strides[p] = possible.size() > 1 ? Block.getId(b) - Block.getId(a) : 0;
            }
            for (int p = 0; p < list.size(); p++) {
                Property<?> property = list.get(p);
                List<?> possible = new ArrayList<>(property.getPossibleValues());
                int nameIndex = names.computeIfAbsent(property.getName(), k -> names.size());
                int valueFirst = propValues.size();
                for (Object v : possible) {
                    String valueName = valueName(property, v);
                    propValues.add(values.computeIfAbsent(valueName, k -> values.size()));
                }
                props.add(new int[] {nameIndex, possible.size(), strides[p], valueFirst});
            }
            /* verify the layout: id = first + sum(index * stride) for every state */
            for (BlockState s : block.getStateDefinition().getPossibleStates()) {
                int expected = first;
                for (int p = 0; p < list.size(); p++) {
                    Property<?> property = list.get(p);
                    List<?> possible = new ArrayList<>(property.getPossibleValues());
                    expected += possible.indexOf(s.getValue(property)) * strides[p];
                }
                if (expected != Block.getId(s)) {
                    throw new IllegalStateException("state id layout of " + BuiltInRegistries.BLOCK.getKey(block) + " is not strided");
                }
            }
            blocks.add(new int[] {first, Block.getId(def), blockFlags(block), family(block), propFirst, list.size(), count});
            blockCount++;
        }
        /* items */
        List<int[]> items = new ArrayList<>();
        for (Item item : BuiltInRegistries.ITEM) {
            int kind = itemKind(item);
            int blockId = -1;
            int wallId = -1;
            if (item instanceof BlockItem bi) {
                blockId = BuiltInRegistries.BLOCK.getId(bi.getBlock());
                Block wall = wallBlock(item);
                if (wall != null) wallId = BuiltInRegistries.BLOCK.getId(wall);
            }
            items.add(new int[] {blockId, wallId, kind});
        }

        StringBuilder sb = this.out;
        sb.append("{\n  \"format\": \"mcprotocol.c block placement\",\n  \"format_version\": 1,\n  \"protocol\": 777,\n");
        sb.append("  \"generator\": \"tools/place_extractor/ExtractPlace.java\",\n");
        sb.append("  \"block_state_count\": ").append(EXPECTED_STATE_COUNT).append(",\n");
        sb.append("  \"families\": [");
        for (int i = 0; i < FAMILIES.length; i++) sb.append(i == 0 ? "" : ", ").append(quote(FAMILIES[i]));
        sb.append("],\n  \"property_names\": [");
        appendNames(sb, names);
        sb.append("],\n  \"value_names\": [");
        appendNames(sb, values);
        sb.append("],\n  \"blocks_fields\": [\"first_state\", \"default_state\", \"flags\", \"family\", \"prop_first\", \"prop_count\", \"state_count\"],\n");
        sb.append("  \"blocks\": ");
        appendRows(sb, blocks);
        sb.append(",\n  \"props_fields\": [\"name\", \"value_count\", \"stride\", \"value_first\"],\n  \"props\": ");
        appendRows(sb, props);
        sb.append(",\n  \"prop_values\": ");
        appendInts(sb, propValues);
        sb.append(",\n  \"items_fields\": [\"block\", \"wall_block\", \"kind\"],\n  \"items\": ");
        appendRows(sb, items);
        this.useTable(sb);
        this.reactions(sb, blocks);
        sb.append("\n}\n");
        Files.writeString(output, sb.toString(), StandardCharsets.US_ASCII);
        System.err.println("wrote " + blockCount + " blocks, " + props.size() + " properties, " + items.size() + " items");
    }

    @SuppressWarnings({"unchecked", "rawtypes"})
    private static BlockState withValue(final BlockState state, final Property property, final Object value) {
        return state.setValue(property, (Comparable)value);
    }

    @SuppressWarnings({"unchecked", "rawtypes"})
    private static String valueName(final Property property, final Object value) {
        return property.getName((Comparable)value);
    }

    private static void appendNames(final StringBuilder sb, final Map<String, Integer> names) {
        boolean first = true;
        for (String name : names.keySet()) {
            sb.append(first ? "" : ", ").append(quote(name));
            first = false;
        }
    }

    private static void appendInts(final StringBuilder sb, final List<Integer> ints) {
        sb.append('[');
        for (int i = 0; i < ints.size(); i++) {
            if (i % 24 == 0) sb.append("\n    ");
            else sb.append(' ');
            sb.append(ints.get(i)).append(i + 1 < ints.size() ? "," : "");
        }
        sb.append("\n  ]");
    }

    private static void appendRows(final StringBuilder sb, final List<int[]> rows) {
        sb.append('[');
        for (int i = 0; i < rows.size(); i++) {
            sb.append(i == 0 ? "\n    [" : ",\n    [");
            int[] row = rows.get(i);
            for (int j = 0; j < row.length; j++) sb.append(j == 0 ? "" : ",").append(row[j]);
            sb.append(']');
        }
        sb.append("\n  ]");
    }

    /* ---- the right click on a block: BlockState.useItemOn / useWithoutItem ---- */

    /* result classes: 0 pass, 1 success, 2 consume, 3 fail, 4 TryEmptyHandInteraction */
    private static int resultClass(final InteractionResult r) {
        if (r instanceof InteractionResult.Success) return 1;
        if (r instanceof InteractionResult.Fail) return 3;
        if (r == InteractionResult.CONSUME) return 2;
        if (r instanceof InteractionResult.TryEmptyHandInteraction) return 4;
        return 0;
    }

    private static final String[] PROBE_ITEMS = {
        "stone", "stick", "water_bucket", "bone_meal", "flint_and_steel", "shears", "glass_bottle", "bucket", "iron_axe",
        "iron_shovel", "iron_hoe", "wheat_seeds", "apple", "name_tag", "lead", "honeycomb", "oak_sign", "compass", "paper",
    };

    /**
     * Per state code: bit 0-2 class of the useWithoutItem result with an empty hand (0 pass, 1 success, 2 consume, 3 fail, 4 try empty hand),
     * bit 3 that use changed the world, bits 4-6 the class of the useItemOn result with an empty hand,
     * bit 7 it changed the world, bit 8 the outcome depends on the held item (any probe differs from the empty hand).
     * States of blocks that declare neither hook are 0 and take Mojang's defaults in C (useItemOn: try empty hand,
     * useWithoutItem: pass).
     */
    private void useTable(final StringBuilder sb) throws Exception {
        List<Item> probes = new ArrayList<>();
        for (String name : PROBE_ITEMS) {
            probes.add(BuiltInRegistries.ITEM.getValue(net.minecraft.resources.Identifier.withDefaultNamespace(name)));
        }
        BlockPos pos = new BlockPos(8, 64, 8);
        int[] codes = new int[EXPECTED_STATE_COUNT];
        int errors = 0;
        for (int id = 0; id < EXPECTED_STATE_COUNT; id++) {
            BlockState state = Block.stateById(id);
            Block block = state.getBlock();
            boolean declaresUse = declares(block.getClass(), "useItemOn") || declares(block.getClass(), "useWithoutItem");
            if (!declaresUse) continue;
            int code = 0;
            try {
                int[] empty = this.useOutcome(state, pos, ItemStack.EMPTY, true);
                code = empty[0] | (empty[1] << 3) | (empty[2] << 4) | (empty[3] << 7);
                boolean sensitive = false;
                for (Item probe : probes) {
                    int[] other = this.useOutcome(state, pos, new ItemStack(probe), true);
                    if (other[0] != empty[0] || other[1] != empty[1] || other[2] != empty[2] || other[3] != empty[3]) {
                        sensitive = true;
                        break;
                    }
                }
                if (sensitive) code |= 256;
            } catch (Throwable t) {
                errors++;
                code = 256 | 8 | 128;
            }
            codes[id] = code;
        }
        System.err.println("use table: " + errors + " states threw");
        sb.append(",\n  \"use_runs\": ");
        rle(sb, codes);
    }

    /* {useWithoutItem class, changed, useItemOn class, changed} for a player holding the stack in the main hand */
    private int[] useOutcome(final BlockState state, final BlockPos pos, final ItemStack stack, final boolean main) throws Exception {
        int[] result = new int[4];
        BlockHitResult hit = new BlockHitResult(new Vec3(pos.getX() + 0.5, pos.getY() + 1.0, pos.getZ() + 0.5), Direction.UP, pos, false);
        for (int pass = 0; pass < 2; pass++) {
            this.level.putBlock(pos, state);
            OraclePlayer player = new OraclePlayer(this.level);
            player.setGameType(GameType.SURVIVAL);
            player.setPos(pos.getX() + 0.5, pos.getY() + 2.0, pos.getZ() + 2.5);
            player.getInventory().setItem(0, stack.copy());
            player.getInventory().setSelectedSlot(0);
            int before = Block.getId(this.level.getBlockState(pos));
            int[] around = snapshot(pos);
            InteractionResult r = pass == 0
                ? this.level.getBlockState(pos).useWithoutItem(this.level, player, hit)
                : this.level.getBlockState(pos).useItemOn(player.getItemInHand(InteractionHand.MAIN_HAND), this.level, player, InteractionHand.MAIN_HAND, hit);
            boolean changed = !Arrays.equals(around, snapshot(pos));
            result[pass * 2] = resultClass(r);
            result[pass * 2 + 1] = changed ? 1 : 0;
            this.level.putBlock(pos, Blocks.AIR.defaultBlockState());
            for (int dy = -2; dy <= 2; dy++) {
                for (int dz = -2; dz <= 2; dz++) {
                    for (int dx = -2; dx <= 2; dx++) {
                        this.level.putBlock(pos.offset(dx, dy, dz), Blocks.AIR.defaultBlockState());
                    }
                }
            }
        }
        return result;
    }

    /* ---- the neighbour reaction of a placement ----
     *
     * Placing a block runs Level.setBlock(pos, state, 11): the six neighbours get updateShape and
     * neighborChanged, and some of them change (a fence connects, a torch pops off, snowy grass,
     * leaves distance, stairs shape). The C port does not model those, so it must know for which
     * neighbour block, direction and placed state they change something. The placed state is
     * reduced to a signature of everything a neighbour can observe of it (class, collision shape,
     * face support, occlusion, redstone conduction and signal, fluid, air, tags); every supported
     * signature is measured against a sample of the states of every block that declares updateShape
     * or neighborChanged, over several backgrounds, on Mojang's own Level.setBlock. */

    private static final int RADIUS = 2;
    private static final int SIDE = 2 * RADIUS + 1;
    private static final int SAMPLE_STATES = 5;

    private static String signature(final BlockState s) {
        Block b = s.getBlock();
        StringBuilder k = new StringBuilder();
        for (net.minecraft.world.phys.AABB box : s.getCollisionShape(net.minecraft.world.level.EmptyBlockGetter.INSTANCE, BlockPos.ZERO).toAabbs()) {
            k.append(box);
        }
        for (Direction d : Direction.values()) {
            for (net.minecraft.world.level.block.SupportType st : net.minecraft.world.level.block.SupportType.values()) {
                k.append(s.isFaceSturdy(net.minecraft.world.level.EmptyBlockGetter.INSTANCE, BlockPos.ZERO, d, st) ? '1' : '0');
            }
        }
        k.append(s.canOcclude()).append(s.isRedstoneConductor(net.minecraft.world.level.EmptyBlockGetter.INSTANCE, BlockPos.ZERO))
            .append(s.isSignalSource()).append(s.getFluidState()).append(s.isAir());
        List<String> tags = new ArrayList<>();
        b.builtInRegistryHolder().tags().forEach(t -> tags.add(t.location().toString()));
        java.util.Collections.sort(tags);
        k.append(tags).append(b.getClass().getSimpleName());
        return k.toString();
    }

    private static final class Measurer {
        final OracleLevel level;
        final List<BlockState> pool;

        Measurer(final OracleLevel level, final List<BlockState> pool) {
            this.level = level;
            this.pool = pool;
        }

        BlockPos q(final int dx, final int dy, final int dz) {
            return new BlockPos(8 + dx, 64 + dy, 8 + dz);
        }

        int[] snapshot() {
            int[] ids = new int[SIDE * SIDE * SIDE];
            int n = 0;
            for (int y = -RADIUS; y <= RADIUS; y++) {
                for (int z = -RADIUS; z <= RADIUS; z++) {
                    for (int x = -RADIUS; x <= RADIUS; x++) {
                        ids[n++] = Block.getId(this.level.getBlockState(q(x, y, z)));
                    }
                }
            }
            return ids;
        }

        void restore(final int[] ids) {
            int n = 0;
            for (int y = -RADIUS; y <= RADIUS; y++) {
                for (int z = -RADIUS; z <= RADIUS; z++) {
                    for (int x = -RADIUS; x <= RADIUS; x++) {
                        this.level.putBlock(q(x, y, z), Block.stateById(ids[n++]));
                    }
                }
            }
        }

        void fill(final int mode, final BlockState state, final java.util.Random random) {
            for (int y = -RADIUS; y <= RADIUS; y++) {
                for (int z = -RADIUS; z <= RADIUS; z++) {
                    for (int x = -RADIUS; x <= RADIUS; x++) {
                        BlockState s = switch (mode) {
                            case 0 -> Blocks.AIR.defaultBlockState();
                            case 1 -> Blocks.STONE.defaultBlockState();
                            case 2 -> state;
                            default -> this.pool.get(random.nextInt(this.pool.size()));
                        };
                        this.level.putBlock(q(x, y, z), s);
                    }
                }
            }
        }

        /** bits d * words + k: placing the signature representative k at N + d changes the world around N. */
        void measure(final BlockState n, final List<BlockState> reps, final long[][] bits, final int id) {
            final int center = ((RADIUS) * SIDE + RADIUS) * SIDE + RADIUS;
            for (int bg = 0; bg < 4; bg++) {
                java.util.Random random = new java.util.Random(0x5eedL + id * 7L + bg);
                this.fill(bg, n, random);
                this.level.putBlock(q(0, 0, 0), n);
                int[] base = this.snapshot();
                for (int d = 0; d < 6; d++) {
                    Direction direction = Direction.from3DDataValue(d);
                    BlockPos p = q(direction.getStepX(), direction.getStepY(), direction.getStepZ());
                    for (int k = 0; k < reps.size(); k++) {
                        if ((bits[d][k >> 6] & (1L << (k & 63))) != 0) continue;
                        boolean changed = false;
                        try {
                            this.level.putBlock(q(0, 0, 0), Blocks.STONE.defaultBlockState());
                            this.level.putBlock(p, Blocks.AIR.defaultBlockState());
                            this.level.setBlock(p, reps.get(k), 11);
                            int[] control = this.snapshot();
                            this.restore(base);
                            this.level.putBlock(p, Blocks.AIR.defaultBlockState());
                            this.level.setBlock(p, reps.get(k), 11);
                            int[] after = this.snapshot();
                            if (after[center] != Block.getId(n)) changed = true;
                            for (int i = 0; i < after.length && !changed; i++) {
                                if (i != center && after[i] != control[i]) changed = true;
                            }
                        } catch (Throwable t) {
                            changed = true;
                        }
                        if (changed) bits[d][k >> 6] |= 1L << (k & 63);
                        this.restore(base);
                    }
                }
            }
        }
    }

    private void reactions(final StringBuilder sb, final List<int[]> blocks) throws Exception {
        /* signatures of every state of a supported block; 0 means not measured */
        Map<String, Integer> sigIds = new LinkedHashMap<>();
        List<BlockState> reps = new ArrayList<>();
        int[] sigOf = new int[EXPECTED_STATE_COUNT];
        int blockIndex = 0;
        for (Block block : BuiltInRegistries.BLOCK) {
            int[] row = blocks.get(blockIndex++);
            if (row[3] == 0 && (row[2] & BF_TOGGLE_OPEN) == 0) continue;
            for (BlockState s : block.getStateDefinition().getPossibleStates()) {
                String key = signature(s);
                Integer id = sigIds.get(key);
                if (id == null) {
                    id = sigIds.size() + 1;
                    sigIds.put(key, id);
                    reps.add(s);
                }
                sigOf[Block.getId(s)] = id;
            }
        }
        /* representatives of the signatures plus the fluids a bucket places */
        int words = (reps.size() + 63) >> 6;
        System.err.println("reaction signatures: " + reps.size());
        /* the neighbours: sample states of every block that declares updateShape or neighborChanged */
        List<Block> reactive = new ArrayList<>();
        List<BlockState> pool = new ArrayList<>();
        pool.add(Blocks.AIR.defaultBlockState());
        pool.add(Blocks.STONE.defaultBlockState());
        pool.add(Blocks.WATER.defaultBlockState());
        blockIndex = 0;
        for (Block block : BuiltInRegistries.BLOCK) {
            int[] row = blocks.get(blockIndex++);
            if ((row[2] & (BF_UPDATE_SHAPE | BF_NEIGHBOR_CHANGED)) == 0) continue;
            reactive.add(block);
            List<BlockState> all = new ArrayList<>(block.getStateDefinition().getPossibleStates());
            for (BlockState s : sample(all)) pool.add(s);
        }
        int threads = Math.max(1, Math.min(10, Runtime.getRuntime().availableProcessors() - 2));
        java.util.concurrent.ExecutorService executor = java.util.concurrent.Executors.newFixedThreadPool(threads);
        List<java.util.concurrent.Future<long[][]>> futures = new ArrayList<>();
        final RegistryAccess registries = this.level.registryAccess();
        final Holder<DimensionType> dimension = this.level.dimensionTypeRegistration();
        ThreadLocal<Measurer> measurers = ThreadLocal.withInitial(() -> new Measurer(new OracleLevel(registries, dimension), pool));
        for (Block block : reactive) {
            final Block target = block;
            futures.add(executor.submit(() -> {
                Measurer measurer = measurers.get();
                long[][] bits = new long[6][words];
                int id = BuiltInRegistries.BLOCK.getId(target);
                for (BlockState n : sample(new ArrayList<>(target.getStateDefinition().getPossibleStates()))) {
                    measurer.measure(n, reps, bits, id);
                }
                return bits;
            }));
        }
        StringBuilder rowsOut = new StringBuilder();
        int rows = 0;
        for (int i = 0; i < reactive.size(); i++) {
            long[][] bits = futures.get(i).get();
            int blockId = BuiltInRegistries.BLOCK.getId(reactive.get(i));
            for (int d = 0; d < 6; d++) {
                boolean any = false;
                for (long w : bits[d]) any |= w != 0;
                if (!any) continue;
                rowsOut.append(rows++ == 0 ? "\n    [" : ",\n    [").append(blockId).append(',').append(d);
                for (long w : bits[d]) rowsOut.append(',').append(Long.toUnsignedString(w));
                rowsOut.append(']');
            }
            if (i % 100 == 0) System.err.println("measured neighbour block " + i + " of " + reactive.size());
        }
        executor.shutdown();
        sb.append(",\n  \"reaction_signatures\": ").append(reps.size());
        sb.append(",\n  \"reaction_words\": ").append(words);
        sb.append(",\n  \"reaction_rows_fields\": [\"block\", \"direction\", \"bitset words\"],\n  \"reaction_rows\": [");
        sb.append(rowsOut).append("\n  ],\n  \"signature_runs\": ");
        rle(sb, sigOf);
    }

    /** up to SAMPLE_STATES states, evenly spread over the list, first and last included */
    private static List<BlockState> sample(final List<BlockState> all) {
        if (all.size() <= SAMPLE_STATES) return all;
        List<BlockState> picked = new ArrayList<>();
        for (int i = 0; i < SAMPLE_STATES; i++) {
            picked.add(all.get((int)((long)i * (all.size() - 1) / (SAMPLE_STATES - 1))));
        }
        return picked;
    }

    private int[] snapshot(final BlockPos center) {
        int[] ids = new int[125];
        int n = 0;
        for (int dy = -2; dy <= 2; dy++) {
            for (int dz = -2; dz <= 2; dz++) {
                for (int dx = -2; dx <= 2; dx++) {
                    ids[n++] = Block.getId(this.level.getBlockState(center.offset(dx, dy, dz)));
                }
            }
        }
        return ids;
    }

    private static void rle(final StringBuilder sb, final int[] values) {
        sb.append('[');
        int previous = Integer.MIN_VALUE;
        boolean first = true;
        int runs = 0;
        for (int i = 0; i < values.length; i++) {
            if (values[i] != previous) {
                if (!first) sb.append(',');
                if (runs % 8 == 0) sb.append("\n    ");
                sb.append('[').append(i).append(',').append(values[i]).append(']');
                previous = values[i];
                first = false;
                runs++;
            }
        }
        sb.append("\n  ]");
    }

    public static void main(final String[] args) throws Exception {
        if (args.length != 1) {
            System.err.println("usage: ExtractPlace <output.json>");
            System.exit(2);
        }
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        RegistryAccess.Frozen registries = loadRegistries();
        Holder<DimensionType> overworld = registries.lookupOrThrow(Registries.DIMENSION_TYPE).getOrThrow(BuiltinDimensionTypes.OVERWORLD);
        new ExtractPlace(new OracleLevel(registries, overworld)).run(Path.of(args[0]));
        System.exit(0);
    }
}
