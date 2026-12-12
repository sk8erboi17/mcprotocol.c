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
 *    flags 11 on the same client-side Level);
 *  - state sets: the block states a plant, carpet or pressure plate survives
 *    on, the states isExceptionForConnection names, and the states a fence,
 *    bars or wall block connects to besides a sturdy face;
 *  - what a wall reads of the block above it (WallBlock.updateShape).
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
        "look_opposite", "look", "fence", "bars", "wall", "on_support",
    };

    private static final int FAM_FENCE = 11;
    private static final int FAM_BARS = 12;
    private static final int FAM_WALL = 13;
    private static final int FAM_ON_SUPPORT = 14;

    /* canSurvive of these classes reads the block below and nothing else; supportSets() measures that
     * for every block and takes the family away from the ones where it does not hold */
    private static final String[] SUPPORT_CLASSES = {
        "VegetationBlock", "CarpetBlock", "BasePressurePlateBlock",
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
                /* FACING is BlockPlaceContext.getNearestLookingDirection, opposite (9) or as it is (10) */
                case "DispenserBlock", "PistonBaseBlock", "BarrelBlock", "CommandBlock" -> 9;
                case "ObserverBlock" -> 10;
                /* the four sides connect to the neighbours (and a wall reads the block above) */
                case "FenceBlock" -> FAM_FENCE;
                case "IronBarsBlock" -> FAM_BARS;
                case "WallBlock" -> FAM_WALL;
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
        } else if (family == 1 && Arrays.asList(SUPPORT_CLASSES).contains(survive)) {
            family = FAM_ON_SUPPORT;    /* the default state, where the block below supports it */
        } else if (!survive.equals(expected)) {
            family = 0;
        }
        /* PistonBaseBlock.setPlacedBy and CommandBlock.setPlacedBy only act on a server level */
        String placedBy = declaring(block.getClass(), "setPlacedBy");
        boolean clientPlacedBy = !placedBy.equals("-") && !placedBy.equals("PistonBaseBlock") && !placedBy.equals("CommandBlock");
        if (clientPlacedBy || declares(block.getClass(), "updateIndirectNeighbourShapes")) family = 0;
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
            blocks.add(new int[] {first, Block.getId(def), blockFlags(block), family(block), propFirst, list.size(), count, 0});
            blockCount++;
        }
        StringBuilder sets = new StringBuilder();
        this.stateSets(sets, blocks);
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
        sb.append("],\n  \"blocks_fields\": [\"first_state\", \"default_state\", \"flags\", \"family\", \"prop_first\", \"prop_count\", \"state_count\", \"aux\"],\n");
        sb.append("  \"blocks\": ");
        appendRows(sb, blocks);
        sb.append(",\n  \"props_fields\": [\"name\", \"value_count\", \"stride\", \"value_first\"],\n  \"props\": ");
        appendRows(sb, props);
        sb.append(",\n  \"prop_values\": ");
        appendInts(sb, propValues);
        sb.append(",\n  \"items_fields\": [\"block\", \"wall_block\", \"kind\"],\n  \"items\": ");
        appendRows(sb, items);
        sb.append(sets);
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

    /* ---- state sets ----
     *
     * A set of block states is written as the sorted state ids where membership toggles, starting
     * outside the set. */

    private static List<Integer> bounds(final boolean[] set) {
        List<Integer> out = new ArrayList<>();
        boolean in = false;
        for (int i = 0; i < set.length; i++) {
            if (set[i] != in) {
                out.add(i);
                in = set[i];
            }
        }
        return out;
    }

    /** FNV-1a over one byte per state: the C port checks its own answer for every state against it. */
    private static long fnv(final boolean[] set) {
        int h = 0x811c9dc5;
        for (boolean b : set) {
            h ^= b ? 1 : 0;
            h *= 0x01000193;
        }
        return Integer.toUnsignedLong(h);
    }

    @SuppressWarnings({"unchecked", "rawtypes"})
    private static BlockState setNamed(final BlockState state, final String name, final String value) {
        for (Property property : state.getProperties()) {
            if (!property.getName().equals(name)) continue;
            for (Object v : property.getPossibleValues()) {
                if (property.getName((Comparable)v).equals(value)) return state.setValue(property, (Comparable)v);
            }
        }
        return state;
    }

    @SuppressWarnings({"unchecked", "rawtypes"})
    private static String named(final BlockState state, final String name) {
        for (Property property : state.getProperties()) {
            if (property.getName().equals(name)) return property.getName((Comparable)state.getValue(property));
        }
        throw new IllegalStateException(state + " has no property " + name);
    }

    private static boolean connected(final BlockState state, final Direction side) {
        String value = named(state, side.getName());
        return !value.equals("false") && !value.equals("none");
    }

    private static void appendBounds(final StringBuilder sb, final List<Integer> list, final String indent) {
        sb.append('[');
        for (int i = 0; i < list.size(); i++) {
            if (i % 24 == 0) sb.append('\n').append(indent);
            else sb.append(' ');
            sb.append(list.get(i)).append(i + 1 < list.size() ? "," : "");
        }
        sb.append(']');
    }

    /* the sides in the order of their Direction ordinal: 2, 3, 4, 5 */
    private static final Direction[] SIDES = {Direction.NORTH, Direction.SOUTH, Direction.WEST, Direction.EAST};
    /* WallBlock.updateShape takes them as north, east, south, west: bits 0..3 of a connection mask */
    private static final String[] WALL_SIDES = {"north", "east", "south", "west"};

    private static int packWall(final BlockState state) {
        int packed = 0;
        for (int k = 0; k < 4; k++) {
            String value = named(state, WALL_SIDES[k]);
            packed |= (value.equals("none") ? 0 : value.equals("low") ? 1 : 2) << (2 * k);
        }
        return packed | (named(state, "up").equals("true") ? 256 : 0);
    }

    /**
     * The sets behind the on_support, fence, bars and wall families. Sets the aux column of the block
     * rows (the support set of an on_support block, the connection group of the others) and takes the
     * family away from a block whose canSurvive reads more than the block below.
     */
    private void stateSets(final StringBuilder sb, final List<int[]> blocks) throws Exception {
        final int n = EXPECTED_STATE_COUNT;
        final BlockPos pos = new BlockPos(8, 64, 8);
        final BlockState air = Blocks.AIR.defaultBlockState();
        final BlockState stone = Blocks.STONE.defaultBlockState();
        List<Block> all = new ArrayList<>();
        for (Block block : BuiltInRegistries.BLOCK) all.add(block);
        /* a chunk section that holds nothing but air answers AIR for cave air and void air: a stone
         * in each of the two sections used here keeps every state readable as it was put. The three
         * kinds of air are checked to be told apart by none of the tables. */
        this.level.putBlock(new BlockPos(1, 78, 1), stone);
        this.level.putBlock(new BlockPos(1, 50, 1), stone);
        final int[] airs = {Block.getId(air), Block.getId(Blocks.CAVE_AIR.defaultBlockState()), Block.getId(Blocks.VOID_AIR.defaultBlockState())};

        /* -- on_support: BlockState.canSurvive as a set of the states below -- */
        Map<String, Integer> supportIds = new LinkedHashMap<>();
        List<List<Integer>> supportSets = new ArrayList<>();
        for (int b = 0; b < all.size(); b++) {
            int[] row = blocks.get(b);
            if (row[3] != FAM_ON_SUPPORT) continue;
            BlockState placed = all.get(b).defaultBlockState();
            boolean[] set = new boolean[n];
            boolean pure = true;
            try {
                for (int i = 0; i < n; i++) {
                    this.level.putBlock(pos.below(), Block.stateById(i));
                    set[i] = placed.canSurvive(this.level, pos);
                }
                /* the same with water at the position and stone beside and above it */
                this.level.putBlock(pos, Blocks.WATER.defaultBlockState());
                this.level.putBlock(pos.above(), stone);
                for (Direction d : SIDES) this.level.putBlock(pos.relative(d), stone);
                for (int i = 0; i < n && pure; i++) {
                    this.level.putBlock(pos.below(), Block.stateById(i));
                    if (placed.canSurvive(this.level, pos) != set[i]) pure = false;
                }
            } catch (Throwable t) {
                pure = false;
            }
            this.level.putBlock(pos, air);
            this.level.putBlock(pos.above(), air);
            this.level.putBlock(pos.below(), air);
            for (Direction d : SIDES) this.level.putBlock(pos.relative(d), air);
            if (set[airs[0]] != set[airs[1]] || set[airs[0]] != set[airs[2]]) throw new IllegalStateException("a kind of air supports " + placed);
            if (!pure) {
                System.err.println("canSurvive reads more than the block below: " + BuiltInRegistries.BLOCK.getKey(all.get(b)));
                row[3] = 0;
                continue;
            }
            List<Integer> list = bounds(set);
            Integer id = supportIds.get(list.toString());
            if (id == null) {
                id = supportIds.size();
                supportIds.put(list.toString(), id);
                supportSets.add(list);
            }
            row[7] = id;
        }
        System.err.println("support sets: " + supportSets.size());

        /* -- fences, bars and walls: a side connects to a neighbour with a sturdy face that is not
         * isExceptionForConnection, and to the states of the group's own set (the same kind of
         * fence, bars, walls, a fence gate across). Measured on updateShape for every state. -- */
        boolean[] exception = new boolean[n];
        for (int i = 0; i < n; i++) exception[i] = Block.isExceptionForConnection(Block.stateById(i));
        Map<String, Integer> groupIds = new LinkedHashMap<>();
        List<List<List<Integer>>> groups = new ArrayList<>();
        List<long[]> hashes = new ArrayList<>();
        List<Block> walls = new ArrayList<>();
        for (int b = 0; b < all.size(); b++) {
            int[] row = blocks.get(b);
            if (row[3] != FAM_FENCE && row[3] != FAM_BARS && row[3] != FAM_WALL) continue;
            Block block = all.get(b);
            if (row[3] == FAM_WALL) walls.add(block);
            BlockState own = block.defaultBlockState();
            BlockState full = setNamed(own, "waterlogged", "true");
            for (String side : WALL_SIDES) full = setNamed(setNamed(full, side, "true"), side, "tall");
            List<List<Integer>> four = new ArrayList<>();
            long[] hash = new long[4];
            for (int k = 0; k < 4; k++) {
                Direction d = SIDES[k];
                BlockPos npos = pos.relative(d);
                boolean[] special = new boolean[n];
                boolean[] truth = new boolean[n];
                for (int i = 0; i < n; i++) {
                    BlockState x = Block.stateById(i);
                    this.level.putBlock(npos, x);
                    truth[i] = connected(own.updateShape(this.level, this.level, pos, d, npos, x, this.level.getRandom()), d);
                    boolean sturdy = x.isFaceSturdy(this.level, npos, d.getOpposite());
                    if (sturdy && !exception[i] && !truth[i]) {
                        throw new IllegalStateException(block + " does not connect to the sturdy face of " + x);
                    }
                    special[i] = truth[i] && !(sturdy && !exception[i]);
                }
                /* nothing else decides it: another state of the block, other neighbours */
                this.level.putBlock(pos.above(), stone);
                for (Direction other : SIDES) {
                    if (other != d) this.level.putBlock(pos.relative(other), stone);
                }
                for (int i = 0; i < n; i++) {
                    BlockState x = Block.stateById(i);
                    this.level.putBlock(npos, x);
                    if (connected(full.updateShape(this.level, this.level, pos, d, npos, x, this.level.getRandom()), d) != truth[i]) {
                        throw new IllegalStateException("the " + d + " side of " + block + " beside " + x + " depends on more than that neighbour");
                    }
                }
                this.level.putBlock(pos.above(), air);
                for (Direction other : SIDES) this.level.putBlock(pos.relative(other), air);
                if (truth[airs[0]] != truth[airs[1]] || truth[airs[0]] != truth[airs[2]]) throw new IllegalStateException(block + " tells the kinds of air apart");
                four.add(bounds(special));
                hash[k] = fnv(truth);
            }
            Integer id = groupIds.get(four.toString());
            if (id == null) {
                id = groupIds.size();
                groupIds.put(four.toString(), id);
                groups.add(four);
                hashes.add(hash);
            }
            row[7] = id;
        }
        System.err.println("connection groups: " + groups.size());

        /* -- what a wall reads of the block above it: WallBlock.updateShape(level, state, topPos,
         * topNeighbour, north, east, south, west) for the 16 connection masks. States that give the
         * same 16 walls are one class. -- */
        int[] aboveClass = new int[n];
        List<int[]> wallResults = new ArrayList<>();
        if (!walls.isEmpty()) {
            Map<String, Integer> classIds = new LinkedHashMap<>();
            BlockState[] masks = new BlockState[16];
            for (int mask = 0; mask < 16; mask++) {
                BlockState state = walls.get(0).defaultBlockState();
                for (int k = 0; k < 4; k++) state = setNamed(state, WALL_SIDES[k], (mask >> k & 1) != 0 ? "low" : "none");
                masks[mask] = state;
            }
            for (int i = 0; i < n; i++) {
                BlockState x = Block.stateById(i);
                this.level.putBlock(pos.above(), x);
                int[] result = new int[16];
                for (int mask = 0; mask < 16; mask++) {
                    result[mask] = packWall(masks[mask].updateShape(this.level, this.level, pos, Direction.UP, pos.above(), x, this.level.getRandom()));
                }
                Integer id = classIds.get(Arrays.toString(result));
                if (id == null) {
                    id = classIds.size();
                    classIds.put(Arrays.toString(result), id);
                    wallResults.add(result);
                }
                aboveClass[i] = id;
            }
            if (aboveClass[airs[0]] != aboveClass[airs[1]] || aboveClass[airs[0]] != aboveClass[airs[2]]) {
                throw new IllegalStateException("a wall tells the kinds of air above it apart");
            }
            /* every wall block runs the same code: the other blocks, the same masks from tall sides */
            for (Block wall : walls) {
                for (int mask = 0; mask < 16; mask++) {
                    BlockState state = setNamed(wall.defaultBlockState(), "waterlogged", "true");
                    for (int k = 0; k < 4; k++) state = setNamed(state, WALL_SIDES[k], (mask >> k & 1) != 0 ? "tall" : "none");
                    for (int i = 0; i < n; i++) {
                        BlockState x = Block.stateById(i);
                        this.level.putBlock(pos.above(), x);
                        BlockState after = state.updateShape(this.level, this.level, pos, Direction.UP, pos.above(), x, this.level.getRandom());
                        if (packWall(after) != wallResults.get(aboveClass[i])[mask] || !named(after, "waterlogged").equals("true")) {
                            throw new IllegalStateException(wall + " under " + x + " is not the wall of the table");
                        }
                    }
                }
            }
            this.level.putBlock(pos.above(), air);
        }
        this.level.putBlock(new BlockPos(1, 78, 1), air);
        this.level.putBlock(new BlockPos(1, 50, 1), air);
        System.err.println("wall classes of the block above: " + wallResults.size());

        sb.append(",\n  \"support_sets\": [");
        for (int i = 0; i < supportSets.size(); i++) {
            sb.append(i == 0 ? "\n    " : ",\n    ");
            appendBounds(sb, supportSets.get(i), "      ");
        }
        sb.append("\n  ],\n  \"connect_exception\": ");
        appendBounds(sb, bounds(exception), "    ");
        sb.append(",\n  \"connect_groups\": [");
        for (int g = 0; g < groups.size(); g++) {
            sb.append(g == 0 ? "\n    [" : ",\n    [");
            for (int k = 0; k < 4; k++) {
                sb.append(k == 0 ? "\n      " : ",\n      ");
                appendBounds(sb, groups.get(g).get(k), "        ");
            }
            sb.append("\n    ]");
        }
        sb.append("\n  ],\n  \"connect_hashes\": [");
        for (int g = 0; g < hashes.size(); g++) {
            long[] h = hashes.get(g);
            sb.append(g == 0 ? "\n    [" : ",\n    [").append(h[0]).append(',').append(h[1]).append(',').append(h[2]).append(',').append(h[3]).append(']');
        }
        sb.append("\n  ],\n  \"wall_above_runs\": ");
        rle(sb, aboveClass);
        sb.append(",\n  \"wall_results\": ");
        appendRows(sb, wallResults);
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

    /* InteractionResult.SwingSource of a Success: 0 NONE, 1 PREDICTED (the client swings), 2 SERVER_ONLY; 0 for anything else */
    private static int swingSource(final InteractionResult r) {
        if (!(r instanceof InteractionResult.Success success)) return 0;
        return switch (success.swingSource()) {
            case NONE -> 0;
            case PREDICTED -> 1;
            case SERVER_ONLY -> 2;
        };
    }

    /**
     * Per state code: bit 0-2 class of the useWithoutItem result with an empty hand (0 pass, 1 success, 2 consume, 3 fail, 4 try empty hand),
     * bit 3 that use changed the world, bits 4-6 the class of the useItemOn result with an empty hand,
     * bit 7 it changed the world, bit 8 the outcome depends on the held item (any probe differs from the empty hand),
     * bits 9-10 the swing source of the useWithoutItem Success and bits 11-12 that of the useItemOn Success.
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
                code = empty[0] | (empty[1] << 3) | (empty[2] << 4) | (empty[3] << 7) | (empty[4] << 9) | (empty[5] << 11);
                boolean sensitive = false;
                for (Item probe : probes) {
                    int[] other = this.useOutcome(state, pos, new ItemStack(probe), true);
                    if (!Arrays.equals(other, empty)) {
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

    /* {useWithoutItem class, changed, useItemOn class, changed, useWithoutItem swing, useItemOn swing} for a player holding the stack in the main hand */
    private int[] useOutcome(final BlockState state, final BlockPos pos, final ItemStack stack, final boolean main) throws Exception {
        int[] result = new int[6];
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
            result[4 + pass] = swingSource(r);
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
                            /* updateShape gets Level.getRandom (a growing plant's body turns into a
                             * head of a random age): the control and the measured placement draw
                             * the same numbers, so only N can make the two worlds differ and the
                             * table is the same on every run */
                            final long seed = 0x5eedL + id * 31L + bg * 7L + d * 3L + k;
                            /* the state the placement replaces: air, and stone for the air signature */
                            final BlockState replaced = reps.get(k).isAir() ? Blocks.STONE.defaultBlockState() : Blocks.AIR.defaultBlockState();
                            this.level.putBlock(q(0, 0, 0), Blocks.STONE.defaultBlockState());
                            this.level.putBlock(p, replaced);
                            this.level.getRandom().setSeed(seed);
                            this.level.setBlock(p, reps.get(k), 11);
                            int[] control = this.snapshot();
                            this.restore(base);
                            this.level.putBlock(p, replaced);
                            this.level.getRandom().setSeed(seed);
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
        /* plus what a bucket leaves at a position: the source it empties there and the air after
         * a pickup (measured as stone turning into air: the neighbours see only the new state);
         * and what PlaceOnWaterBlockItem.use places over water */
        for (BlockState s : List.of(Blocks.WATER.defaultBlockState(), Blocks.LAVA.defaultBlockState(), Blocks.AIR.defaultBlockState(),
            Blocks.LILY_PAD.defaultBlockState(), Blocks.FROGSPAWN.defaultBlockState())) {
            String key = signature(s);
            Integer id = sigIds.get(key);
            if (id == null) {
                id = sigIds.size() + 1;
                sigIds.put(key, id);
                reps.add(s);
            }
            sigOf[Block.getId(s)] = id;
        }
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
            List<BlockState> all = new ArrayList<>(block.getStateDefinition().getPossibleStates());
            for (BlockState s : sample(all)) pool.add(s);
            /* the C port computes what a fence, bars or wall block does beside a change: no row */
            if (row[3] == FAM_FENCE || row[3] == FAM_BARS || row[3] == FAM_WALL) continue;
            reactive.add(block);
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
        StringBuilder bitsetsOut = new StringBuilder();
        Map<String, Integer> bitsetIds = new LinkedHashMap<>();
        int rows = 0;
        for (int i = 0; i < reactive.size(); i++) {
            long[][] bits = futures.get(i).get();
            int blockId = BuiltInRegistries.BLOCK.getId(reactive.get(i));
            for (int d = 0; d < 6; d++) {
                boolean any = false;
                for (long w : bits[d]) any |= w != 0;
                if (!any) continue;
                /* many blocks share a row (every fence gate, every stair): each bitset is written once */
                Integer bitset = bitsetIds.get(Arrays.toString(bits[d]));
                if (bitset == null) {
                    bitset = bitsetIds.size();
                    bitsetIds.put(Arrays.toString(bits[d]), bitset);
                    bitsetsOut.append(bitset == 0 ? "\n    [" : ",\n    [");
                    for (int w = 0; w < bits[d].length; w++) bitsetsOut.append(w == 0 ? "" : ",").append(Long.toUnsignedString(bits[d][w]));
                    bitsetsOut.append(']');
                }
                rowsOut.append(rows++ == 0 ? "\n    [" : ",\n    [").append(blockId).append(',').append(d).append(',').append(bitset).append(']');
            }
            if (i % 100 == 0) System.err.println("measured neighbour block " + i + " of " + reactive.size());
        }
        executor.shutdown();
        System.err.println("reaction rows: " + rows + ", bitsets: " + bitsetIds.size());
        sb.append(",\n  \"reaction_signatures\": ").append(reps.size());
        sb.append(",\n  \"reaction_words\": ").append(words);
        sb.append(",\n  \"reaction_bitsets\": [").append(bitsetsOut).append("\n  ]");
        sb.append(",\n  \"reaction_rows_fields\": [\"block\", \"direction\", \"bitset\"],\n  \"reaction_rows\": [");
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
