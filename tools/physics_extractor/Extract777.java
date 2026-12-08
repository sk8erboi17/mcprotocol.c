/*
 * Block physics extractor for the MEDIUM level (protocol 777, Minecraft 26.3).
 *
 * Runs against the unobfuscated 26.3 client classpath (never committed; see
 * run.sh), bootstraps the registries, binds the vanilla data-pack tags and
 * writes schema/derived/777-block-physics.json: every value the MEDIUM
 * physics reads per block state (the C struct Mc777BlockPhys), the collision,
 * outline and entity-inside shapes in VoxelShape internal form
 * (CubeVoxelShape/ArrayVoxelShape coordinate lists + BitSetDiscreteVoxelShape
 * bits), item prototype components, entity type dimensions, attributes and
 * mob effects. tools/physics_gen.py turns the JSON into the GENERATED-777
 * slot of api.c.
 *
 * Every value is read from Mojang code at run time; this file only decides
 * how to classify and serialise them. Context- or position-dependent
 * collision shapes are detected by evaluating each state under a battery of
 * collision contexts, positions and neighbour worlds, and the run fails if a
 * state depends on them in a way the C contract (Mc777CollisionKind) does not
 * model. Output is deterministic: same jar, same bytes.
 */

import it.unimi.dsi.fastutil.doubles.DoubleList;
import java.io.IOException;
import java.io.Writer;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.lang.reflect.ParameterizedType;
import java.lang.reflect.Type;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.BitSet;
import java.util.HashMap;
import java.util.IdentityHashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Objects;
import java.util.TreeMap;
import net.minecraft.SharedConstants;
import net.minecraft.data.registries.VanillaRegistries;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Direction;
import net.minecraft.core.HolderLookup;
import net.minecraft.core.Registry;
import net.minecraft.core.RegistryAccess;
import net.minecraft.core.component.DataComponentInitializers;
import net.minecraft.core.component.DataComponentMap;
import net.minecraft.core.component.DataComponents;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.server.Bootstrap;
import net.minecraft.server.packs.PackResources;
import net.minecraft.server.packs.PackType;
import net.minecraft.server.packs.VanillaPackResources;
import net.minecraft.server.packs.repository.ServerPacksSource;
import net.minecraft.server.packs.resources.MultiPackResourceManager;
import net.minecraft.tags.BlockTags;
import net.minecraft.tags.TagKey;
import net.minecraft.tags.TagLoader;
import net.minecraft.world.effect.MobEffect;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.entity.EntityDimensions;
import net.minecraft.world.entity.EntityType;
import net.minecraft.world.entity.EntityTypes;
import net.minecraft.world.entity.InsideBlockEffectApplier;
import net.minecraft.world.entity.ai.attributes.Attribute;
import net.minecraft.world.entity.ai.attributes.RangedAttribute;
import net.minecraft.world.entity.animal.happyghast.HappyGhast;
import net.minecraft.world.entity.monster.Shulker;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.entity.projectile.FireworkRocketEntity;
import net.minecraft.world.entity.vehicle.boat.AbstractBoat;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.Items;
import net.minecraft.world.item.component.UseEffects;
import net.minecraft.world.item.equipment.Equippable;
import net.minecraft.world.level.BlockGetter;
import net.minecraft.world.level.EmptyBlockGetter;
import net.minecraft.world.level.Level;
import net.minecraft.world.level.block.AbstractBedBlock;
import net.minecraft.world.level.block.AbstractCauldronBlock;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.Blocks;
import net.minecraft.world.level.block.BubbleColumnBlock;
import net.minecraft.world.level.block.FenceGateBlock;
import net.minecraft.world.level.block.HoneyBlock;
import net.minecraft.world.level.block.IceBlock;
import net.minecraft.world.level.block.LiquidBlock;
import net.minecraft.world.level.block.PowderSnowBlock;
import net.minecraft.world.level.block.ScaffoldingBlock;
import net.minecraft.world.level.block.ShelfMushroomBlock;
import net.minecraft.world.level.block.ShulkerBoxBlock;
import net.minecraft.world.level.block.SlimeBlock;
import net.minecraft.world.level.block.SupportType;
import net.minecraft.world.level.block.SweetBerryBushBlock;
import net.minecraft.world.level.block.TrapDoorBlock;
import net.minecraft.world.level.block.WebBlock;
import net.minecraft.world.level.block.entity.BlockEntity;
import net.minecraft.world.level.block.entity.ShulkerBoxBlockEntity;
import net.minecraft.world.level.block.state.BlockBehaviour;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.block.state.properties.BlockStateProperties;
import net.minecraft.world.level.material.FlowingFluid;
import net.minecraft.world.level.material.FluidState;
import net.minecraft.world.phys.Vec3;
import net.minecraft.world.phys.shapes.ArrayVoxelShape;
import net.minecraft.world.phys.shapes.BitSetDiscreteVoxelShape;
import net.minecraft.world.phys.shapes.CollisionContext;
import net.minecraft.world.phys.shapes.CubePointRange;
import net.minecraft.world.phys.shapes.CubeVoxelShape;
import net.minecraft.world.phys.shapes.DiscreteVoxelShape;
import net.minecraft.world.phys.shapes.EntityCollisionContext;
import net.minecraft.world.phys.shapes.OffsetDoubleList;
import net.minecraft.world.phys.shapes.Shapes;
import net.minecraft.world.phys.shapes.VoxelShape;

public final class Extract777 {
    private static final int PROTOCOL = 777;
    private static final int EXPECTED_STATE_COUNT = 35723;

    /* Positions and neighbour worlds used to prove a shape is independent of them. */
    private static final BlockPos[] PROBE_POSITIONS = {
        BlockPos.ZERO,
        new BlockPos(1, 2, 3),
        new BlockPos(-17, 64, 1234567),
        new BlockPos(29999983, -64, -29999983),
        new BlockPos(-30000000, 319, 30000000),
        new BlockPos(7, -2048, -7),
    };

    private Extract777() {
    }

    // ------------------------------------------------------------------ reflection

    private static Field field(final Class<?> owner, final String name) {
        try {
            Field f = owner.getDeclaredField(name);
            f.setAccessible(true);
            return f;
        } catch (ReflectiveOperationException e) {
            throw new IllegalStateException("missing field " + owner.getName() + "." + name, e);
        }
    }

    private static Object get(final Field f, final Object target) {
        try {
            return f.get(target);
        } catch (ReflectiveOperationException e) {
            throw new IllegalStateException(e);
        }
    }

    private static Method findMethod(Class<?> type, final String name, final Class<?>... params) {
        for (; type != null; type = type.getSuperclass()) {
            try {
                Method m = type.getDeclaredMethod(name, params);
                m.setAccessible(true);
                return m;
            } catch (NoSuchMethodException ignored) {
                // keep walking up
            }
        }
        throw new IllegalStateException("missing method " + name);
    }

    private static Object invoke(final Method m, final Object target, final Object... args) {
        try {
            return m.invoke(target, args);
        } catch (ReflectiveOperationException e) {
            throw new IllegalStateException(e);
        }
    }

    /* true when some class between type (inclusive) and stop (exclusive) declares the method */
    private static boolean overrides(final Class<?> type, final Class<?> stop, final String name, final Class<?>... params) {
        for (Class<?> c = type; c != null && c != stop; c = c.getSuperclass()) {
            try {
                c.getDeclaredMethod(name, params);
                return true;
            } catch (NoSuchMethodException ignored) {
                // keep walking up
            }
        }
        return false;
    }

    private static final Field VOXEL_SHAPE_SHAPE = field(VoxelShape.class, "shape");
    private static final Field CUBE_POINT_RANGE_PARTS = field(CubePointRange.class, "parts");
    private static final Field OFFSET_DELEGATE = field(OffsetDoubleList.class, "delegate");
    private static final Field OFFSET_OFFSET = field(OffsetDoubleList.class, "offset");
    private static final Field BITSET_STORAGE = field(BitSetDiscreteVoxelShape.class, "storage");
    private static final Field[] BITSET_BOUNDS = {
        field(BitSetDiscreteVoxelShape.class, "xMin"),
        field(BitSetDiscreteVoxelShape.class, "yMin"),
        field(BitSetDiscreteVoxelShape.class, "zMin"),
        field(BitSetDiscreteVoxelShape.class, "xMax"),
        field(BitSetDiscreteVoxelShape.class, "yMax"),
        field(BitSetDiscreteVoxelShape.class, "zMax"),
    };
    private static final Field[] DISCRETE_SIZES = {
        field(DiscreteVoxelShape.class, "xSize"),
        field(DiscreteVoxelShape.class, "ySize"),
        field(DiscreteVoxelShape.class, "zSize"),
    };
    private static final Field HAS_COLLISION = field(BlockBehaviour.class, "hasCollision");
    private static final Method MAX_HORIZONTAL_OFFSET = findMethod(Block.class, "getMaxHorizontalOffset");
    private static final Method MAX_VERTICAL_OFFSET = findMethod(Block.class, "getMaxVerticalOffset");

    // ------------------------------------------------------------------ JSON text

    /* Java's Double.toString/Float.toString give the shortest decimal that
     * parses back to the same value; C compilers parse literals with correct
     * rounding, so the text is an exact transport. */
    private static String d(final double value) {
        if (!Double.isFinite(value)) {
            throw new IllegalStateException("non-finite double " + value);
        }
        return Double.toString(value);
    }

    private static String f(final float value) {
        if (!Float.isFinite(value)) {
            throw new IllegalStateException("non-finite float " + value);
        }
        return Float.toString(value);
    }

    private static String q(final String text) {
        StringBuilder sb = new StringBuilder("\"");
        for (char c : text.toCharArray()) {
            if (c == '"' || c == '\\') {
                sb.append('\\');
            }
            if (c < 0x20 || c > 0x7e) {
                throw new IllegalStateException("unexpected character in " + text);
            }
            sb.append(c);
        }
        return sb.append('"').toString();
    }

    // ------------------------------------------------------------------ shapes

    /* One VoxelShape in internal form plus the identity it must keep. */
    private static final class ShapeDesc {
        final String identity;      /* "empty" (Shapes.empty()), "block" (Shapes.block()) or "none" */
        final String kind;          /* "cube" (CubeVoxelShape) or "array" (ArrayVoxelShape) */
        final String[] axes = new String[3];
        final int[] size = new int[3];
        final int[] bounds = new int[6];
        final long[] words;

        ShapeDesc(final String identity, final String kind, final DoubleList[] coords, final DiscreteVoxelShape discrete) {
            this.identity = identity;
            this.kind = kind;
            if (!(discrete instanceof BitSetDiscreteVoxelShape)) {
                throw new IllegalStateException("unsupported discrete shape " + discrete.getClass());
            }
            for (int axis = 0; axis < 3; axis++) {
                this.size[axis] = (Integer)get(DISCRETE_SIZES[axis], discrete);
            }
            for (int i = 0; i < 6; i++) {
                this.bounds[i] = (Integer)get(BITSET_BOUNDS[i], discrete);
            }
            for (int axis = 0; axis < 3; axis++) {
                DoubleList list = coords[axis];
                if (list.size() != this.size[axis] + 1) {
                    throw new IllegalStateException("coordinate count does not match the discrete size");
                }
                if (list instanceof CubePointRange) {
                    int parts = (Integer)get(CUBE_POINT_RANGE_PARTS, list);
                    if (parts != this.size[axis]) {
                        throw new IllegalStateException("CubePointRange parts differ from the discrete size");
                    }
                    this.axes[axis] = "{\"parts\":" + parts + "}";
                } else {
                    /* DoubleArrayList, OffsetDoubleList, merger views: getDouble(i)
                     * is the value Java computes on every access. */
                    StringBuilder sb = new StringBuilder("{\"values\":[");
                    for (int i = 0; i < list.size(); i++) {
                        if (i > 0) {
                            sb.append(',');
                        }
                        sb.append(d(list.getDouble(i)));
                    }
                    this.axes[axis] = sb.append("]}").toString();
                }
            }
            int cells = this.size[0] * this.size[1] * this.size[2];
            long[] raw = ((BitSet)get(BITSET_STORAGE, discrete)).toLongArray();
            this.words = new long[(cells + 63) / 64];
            if (raw.length > this.words.length) {
                throw new IllegalStateException("bit set larger than the shape");
            }
            System.arraycopy(raw, 0, this.words, 0, raw.length);
        }

        String json() {
            StringBuilder sb = new StringBuilder();
            sb.append("{\"identity\":").append(q(this.identity));
            sb.append(",\"kind\":").append(q(this.kind));
            sb.append(",\"x\":").append(this.axes[0]);
            sb.append(",\"y\":").append(this.axes[1]);
            sb.append(",\"z\":").append(this.axes[2]);
            sb.append(",\"size\":[").append(this.size[0]).append(',').append(this.size[1]).append(',').append(this.size[2]).append(']');
            sb.append(",\"min\":[").append(this.bounds[0]).append(',').append(this.bounds[1]).append(',').append(this.bounds[2]).append(']');
            sb.append(",\"max\":[").append(this.bounds[3]).append(',').append(this.bounds[4]).append(',').append(this.bounds[5]).append(']');
            sb.append(",\"bits\":[");
            for (int i = 0; i < this.words.length; i++) {
                if (i > 0) {
                    sb.append(',');
                }
                sb.append(q(String.format("%016x", this.words[i])));
            }
            return sb.append("]}").toString();
        }
    }

    private static String identityOf(final VoxelShape shape) {
        if (shape == Shapes.block()) {
            return "block";
        }
        if (shape == Shapes.empty()) {
            return "empty";
        }
        return "none";
    }

    private static DoubleList[] coordsOf(final VoxelShape shape) {
        return new DoubleList[] {
            shape.getCoords(Direction.Axis.X), shape.getCoords(Direction.Axis.Y), shape.getCoords(Direction.Axis.Z)
        };
    }

    private static String kindOf(final VoxelShape shape) {
        if (shape instanceof CubeVoxelShape) {
            return "cube";
        }
        if (shape instanceof ArrayVoxelShape) {
            return "array";
        }
        throw new IllegalStateException("unsupported VoxelShape class " + shape.getClass());
    }

    private static ShapeDesc describe(final VoxelShape shape) {
        return new ShapeDesc(identityOf(shape), kindOf(shape), coordsOf(shape), (DiscreteVoxelShape)get(VOXEL_SHAPE_SHAPE, shape));
    }

    /* A moved shape (VoxelShape.move) is an ArrayVoxelShape whose three lists
     * are OffsetDoubleList over the unmoved shape's lists. Returns the unmoved
     * descriptor and stores the offsets, or null when the shape is not moved. */
    private static ShapeDesc unmove(final VoxelShape shape, final double[] offsetOut) {
        if (!(shape instanceof ArrayVoxelShape)) {
            return null;
        }
        DoubleList[] coords = coordsOf(shape);
        DoubleList[] base = new DoubleList[3];
        boolean allCube = true;
        for (int axis = 0; axis < 3; axis++) {
            if (!(coords[axis] instanceof OffsetDoubleList)) {
                return null;
            }
            base[axis] = (DoubleList)get(OFFSET_DELEGATE, coords[axis]);
            offsetOut[axis] = (Double)get(OFFSET_OFFSET, coords[axis]);
            if (base[axis] instanceof OffsetDoubleList) {
                throw new IllegalStateException("nested offsets in a block shape");
            }
            allCube &= base[axis] instanceof CubePointRange;
        }
        /* VoxelShape.move wraps getCoords(); a CubeVoxelShape answers with
         * CubePointRange lists. The unmoved kind only matters for findIndex on
         * the unmoved shape, which the C side never queries for offset blocks
         * (they are always moved first). */
        return new ShapeDesc("none", allCube ? "cube" : "array", base, (DiscreteVoxelShape)get(VOXEL_SHAPE_SHAPE, shape));
    }

    private final Map<String, Integer> shapeIds = new HashMap<>();
    private final List<String> shapeJson = new ArrayList<>();
    private final IdentityHashMap<VoxelShape, Integer> shapeCache = new IdentityHashMap<>();

    private int intern(final ShapeDesc desc) {
        String key = desc.json();
        Integer id = this.shapeIds.get(key);
        if (id == null) {
            id = this.shapeJson.size();
            if (id == 0 && !desc.identity.equals("empty") || id == 1 && !desc.identity.equals("block")) {
                throw new IllegalStateException("shape ids 0 and 1 are reserved for Shapes.empty() and Shapes.block()");
            }
            this.shapeIds.put(key, id);
            this.shapeJson.add(key);
        }
        return id;
    }

    private int shapeId(final VoxelShape shape) {
        Integer cached = this.shapeCache.get(shape);
        if (cached != null) {
            return cached;
        }
        int id = this.intern(describe(shape));
        this.shapeCache.put(shape, id);
        return id;
    }

    /* content (and identity) equality of two shapes */
    private static boolean same(final VoxelShape a, final VoxelShape b) {
        return a == b || describe(a).json().equals(describe(b).json());
    }

    // ------------------------------------------------------------------ probe worlds and contexts

    /* A world where every position holds the same state (and no block entity). */
    private static BlockGetter uniformWorld(final BlockState fill) {
        return new BlockGetter() {
            @Override
            public BlockEntity getBlockEntity(final BlockPos pos) {
                return null;
            }

            @Override
            public BlockState getBlockState(final BlockPos pos) {
                return fill;
            }

            @Override
            public FluidState getFluidState(final BlockPos pos) {
                return fill.getFluidState();
            }

            @Override
            public int getHeight() {
                return 4064;
            }

            @Override
            public int getMinY() {
                return -2032;
            }
        };
    }

    /* EntityCollisionContext without an entity, with every input chosen by the probe. */
    private static final class ProbeContext extends EntityCollisionContext {
        ProbeContext(final boolean descending, final boolean placement, final double entityBottom, final ItemStack held, final boolean alwaysCollideWithFluid) {
            super(descending, placement, entityBottom, held, alwaysCollideWithFluid, null);
        }
    }

    private static List<CollisionContext> probeContexts() {
        List<CollisionContext> contexts = new ArrayList<>();
        contexts.add(CollisionContext.empty());
        contexts.add(CollisionContext.emptyWithFluidCollisions());
        contexts.add(CollisionContext.placementContext(null));
        double[] bottoms = { -Double.MAX_VALUE, -1.0E9, -1.0, 0.0, 0.25, 0.5, 0.99, 1.0, 1.5, 2.0, 1.0E9 };
        ItemStack[] held = { ItemStack.EMPTY, new ItemStack(Items.SCAFFOLDING), new ItemStack(Items.LIGHT) };
        for (double bottom : bottoms) {
            contexts.add(CollisionContext.positionContext(bottom));
            for (boolean descending : new boolean[] { false, true }) {
                for (boolean placement : new boolean[] { false, true }) {
                    for (boolean fluid : new boolean[] { false, true }) {
                        for (ItemStack stack : held) {
                            contexts.add(new ProbeContext(descending, placement, bottom, stack, fluid));
                        }
                    }
                }
            }
        }
        return contexts;
    }

    // ------------------------------------------------------------------ per-state physics

    /* Mc777BlockPhys field order without block_id (the block comes from the
     * state range in "blocks"). */
    private static final String[] PHYSICS_FIELDS = {
        "kind", "collision_kind", "collision_shape", "collision_shape_alt", "collision_shape_alt2",
        "outline_shape", "entity_inside_shape", "entity_inside_kind", "offset_type", "max_horizontal_offset",
        "max_vertical_offset", "flags", "face_sturdy_full", "face_sturdy_center", "face_sturdy_rigid", "facing",
        "friction", "speed_factor", "jump_factor", "bounce_restitution", "fall_distance_reduction", "fluid",
        "fluid_amount", "fluid_own_height",
    };

    private final List<BlockGetter> worlds = List.of(
        EmptyBlockGetter.INSTANCE, uniformWorld(Blocks.STONE.defaultBlockState()), uniformWorld(Blocks.WATER.defaultBlockState()),
        uniformWorld(Blocks.LAVA.defaultBlockState()), uniformWorld(Blocks.SCAFFOLDING.defaultBlockState())
    );
    private final List<CollisionContext> contexts = probeContexts();
    private final Map<String, Integer> recordIds = new HashMap<>();
    private final List<String> recordJson = new ArrayList<>();
    private final Map<String, List<String>> overrideReport = new TreeMap<>();

    private static String kindName(final BlockState state) {
        Block b = state.getBlock();
        if (state.isAir()) {
            return "air";
        } else if (b == Blocks.WATER) {
            return "water";
        } else if (b == Blocks.LAVA) {
            return "lava";
        } else if (b == Blocks.BUBBLE_COLUMN) {
            return "bubble_column";
        } else if (b == Blocks.LADDER) {
            return "ladder";
        } else if (b instanceof TrapDoorBlock) {
            return "trapdoor";
        } else if (b == Blocks.SCAFFOLDING) {
            return "scaffolding";
        } else if (b == Blocks.POWDER_SNOW) {
            return "powder_snow";
        } else if (b instanceof WebBlock) {
            return "cobweb";
        } else if (b instanceof SweetBerryBushBlock) {
            return "sweet_berry_bush";
        } else if (b instanceof HoneyBlock) {
            return "honey";
        } else if (b instanceof SlimeBlock) {
            return "slime";
        } else if (b instanceof AbstractBedBlock) {
            return "bed";
        } else if (b instanceof ShelfMushroomBlock) {
            return "shelf_mushroom";
        } else if (b instanceof FenceGateBlock) {
            return "fence_gate";
        } else if (b instanceof IceBlock) {
            return "ice";
        } else if (b == Blocks.MOVING_PISTON) {
            return "moving_piston";
        } else if (b == Blocks.NETHER_PORTAL) {
            return "nether_portal";
        } else if (b == Blocks.END_PORTAL) {
            return "end_portal";
        } else if (b == Blocks.END_GATEWAY) {
            return "end_gateway";
        } else if (b instanceof ShulkerBoxBlock) {
            return "shulker_box";
        } else if (b instanceof AbstractCauldronBlock) {
            return "cauldron";
        }
        return "default";
    }

    private static String directionName(final Direction direction) {
        return direction.getSerializedName();
    }

    /* Properties.offsetType formulas, recomputed here so the extraction fails
     * if a block uses any other offset function. */
    private static String offsetType(final BlockState state) {
        if (!state.hasOffsetFunction()) {
            return "none";
        }
        boolean vertical = false;
        for (int x = -40; x <= 40; x += 3) {
            for (int z = -40; z <= 40; z += 7) {
                vertical |= state.getOffset(new BlockPos(x, 0, z)).y != 0.0;
            }
        }
        String type = vertical ? "xyz" : "xz";
        /* Both OffsetTypes ignore the block's y and stay within the block's
         * maximum offsets; anything else is an offset function this table
         * cannot describe. */
        float maxHorizontal = (Float)invoke(MAX_HORIZONTAL_OFFSET, state.getBlock());
        float maxVertical = (Float)invoke(MAX_VERTICAL_OFFSET, state.getBlock());
        for (int x = -40; x <= 40; x += 3) {
            for (int z = -40; z <= 40; z += 7) {
                Vec3 offset = state.getOffset(new BlockPos(x, 0, z));
                boolean bounded = Math.abs(offset.x) <= maxHorizontal && Math.abs(offset.z) <= maxHorizontal
                    && offset.y <= 0.0 && offset.y >= -maxVertical;
                if (!bounded) {
                    throw new IllegalStateException(state + " offset " + offset + " exceeds its maximum offsets");
                }
                for (int y = -64; y <= 320; y += 96) {
                    if (!state.getOffset(new BlockPos(x, y, z)).equals(offset)) {
                        throw new IllegalStateException(state + " offset depends on the block's y");
                    }
                }
            }
        }
        return type;
    }

    /* Shape of an offset block at pos, checked to be base.move(state.getOffset(pos)). */
    private String checkOffsetShape(final BlockState state, final VoxelShape shape, final BlockPos pos, final String what, final String baseKey) {
        if (shape.isEmpty()) {
            return null;
        }
        double[] offset = new double[3];
        ShapeDesc base = unmove(shape, offset);
        if (base == null) {
            throw new IllegalStateException(state + " " + what + " at " + pos + " is not an offset shape");
        }
        Vec3 expected = state.getOffset(pos);
        if (offset[0] != expected.x || offset[1] != expected.y || offset[2] != expected.z) {
            throw new IllegalStateException(state + " " + what + " offset differs from state.getOffset(pos)");
        }
        String key = base.json();
        if (baseKey != null && !baseKey.equals(key)) {
            throw new IllegalStateException(state + " " + what + " base shape depends on the position");
        }
        return key;
    }

    private int offsetBaseShape(final BlockState state, final java.util.function.BiFunction<BlockGetter, BlockPos, VoxelShape> shapeAt, final String what) {
        String key = null;
        ShapeDesc first = null;
        for (BlockGetter world : this.worlds) {
            for (BlockPos pos : PROBE_POSITIONS) {
                VoxelShape shape = shapeAt.apply(world, pos);
                if (shape.isEmpty()) {
                    throw new IllegalStateException(state + " " + what + " is empty at some positions only");
                }
                double[] offset = new double[3];
                ShapeDesc base = unmove(shape, offset);
                if (base == null) {
                    throw new IllegalStateException(state + " " + what + " is not moved by the offset");
                }
                key = this.checkOffsetShape(state, shape, pos, what, key);
                if (first == null) {
                    first = base;
                }
            }
        }
        return this.intern(first);
    }

    /* true when the shape is not the same at every probe world and position */
    private boolean varies(final BlockState state, final java.util.function.BiFunction<BlockGetter, BlockPos, VoxelShape> shapeAt) {
        VoxelShape reference = shapeAt.apply(EmptyBlockGetter.INSTANCE, BlockPos.ZERO);
        for (BlockGetter world : this.worlds) {
            for (BlockPos pos : PROBE_POSITIONS) {
                if (!same(reference, shapeAt.apply(world, pos))) {
                    return true;
                }
            }
        }
        return false;
    }

    private int staticShape(final BlockState state, final VoxelShape reference, final java.util.function.BiFunction<BlockGetter, BlockPos, VoxelShape> shapeAt, final String what) {
        for (BlockGetter world : this.worlds) {
            for (BlockPos pos : PROBE_POSITIONS) {
                VoxelShape shape = shapeAt.apply(world, pos);
                if (!same(reference, shape)) {
                    throw new IllegalStateException(state + " " + what + " depends on the world or position");
                }
            }
        }
        return this.shapeId(reference);
    }

    /* States whose CENTER/RIGID support depends on the position (dynamic
     * shapes moved by an offset); the mask then holds the BlockPos.ZERO value. */
    private final java.util.TreeSet<String> positionDependentSupport = new java.util.TreeSet<>();

    /* Bit Direction.ordinal() set when isFaceSturdy holds. Non-dynamic states
     * answer from BlockStateBase.Cache, computed at BlockPos.ZERO in an empty
     * world, which is what this evaluates. Dynamic states are evaluated at
     * the real position by Mojang, so they are probed for independence. */
    private int faceMask(final BlockState state, final SupportType type) {
        int mask = 0;
        for (Direction direction : Direction.values()) {
            boolean sturdy = state.isFaceSturdy(EmptyBlockGetter.INSTANCE, BlockPos.ZERO, direction, type);
            for (BlockGetter world : this.worlds) {
                for (BlockPos pos : PROBE_POSITIONS) {
                    if (state.isFaceSturdy(world, pos, direction, type) != sturdy) {
                        if (type == SupportType.FULL || !state.getBlock().hasDynamicShape()) {
                            /* FULL feeds FlowingFluid.canPassThroughWall: must be exact */
                            throw new IllegalStateException(state + " " + type + " face sturdiness depends on the position");
                        }
                        this.positionDependentSupport.add(BuiltInRegistries.BLOCK.getKey(state.getBlock()) + " " + type);
                    }
                }
            }
            if (sturdy) {
                mask |= 1 << direction.ordinal();
            }
        }
        return mask;
    }

    private static boolean has(final BlockState state, final TagKey<Block> tag) {
        return state.is(tag);
    }

    private String record(final BlockState state) {
        Block block = state.getBlock();
        String kind = kindName(state);
        String offsetType = offsetType(state);
        BlockGetter empty = EmptyBlockGetter.INSTANCE;
        BlockPos zero = BlockPos.ZERO;

        /* ---- collision ---- */
        String collisionKind;
        int collision;
        int collisionAlt = 0;
        int collisionAlt2 = 0;
        VoxelShape baseCollision = state.getCollisionShape(empty, zero, CollisionContext.empty());
        if (block instanceof ScaffoldingBlock) {
            collisionKind = "scaffolding";
            collision = this.shapeId((VoxelShape)get(field(ScaffoldingBlock.class, "SHAPE_STABLE"), null));
            collisionAlt = this.shapeId((VoxelShape)get(field(ScaffoldingBlock.class, "SHAPE_UNSTABLE_BOTTOM"), null));
            collisionAlt2 = this.shapeId((VoxelShape)get(field(ScaffoldingBlock.class, "SHAPE_BELOW_BLOCK"), null));
        } else if (block instanceof PowderSnowBlock) {
            collisionKind = "powder_snow";
            /* super.getCollisionShape: hasCollision ? state.getShape(level, pos) : Shapes.empty() */
            VoxelShape walkable = (Boolean)get(HAS_COLLISION, block) ? state.getShape(empty, zero) : Shapes.empty();
            collision = this.staticShape(state, walkable, (w, p) -> (Boolean)get(HAS_COLLISION, block) ? state.getShape(w, p) : Shapes.empty(), "walkable collision");
            collisionAlt = this.shapeId((VoxelShape)get(field(PowderSnowBlock.class, "FALLING_COLLISION_SHAPE"), null));
            if (!baseCollision.isEmpty()) {
                throw new IllegalStateException("powder snow collides with an empty context");
            }
        } else if (block instanceof LiquidBlock) {
            collisionKind = "liquid";
            for (BlockGetter world : this.worlds) {
                for (BlockPos pos : PROBE_POSITIONS) {
                    if (state.getCollisionShape(world, pos, CollisionContext.emptyWithFluidCollisions()) != Shapes.block()
                        || !state.getCollisionShape(world, pos, CollisionContext.empty()).isEmpty()) {
                        throw new IllegalStateException(state + " liquid collision differs from the contract");
                    }
                }
            }
            collision = this.shapeId(Shapes.empty());
            collisionAlt = this.shapeId(Shapes.block());
        } else if (block == Blocks.MOVING_PISTON) {
            collisionKind = "moving_piston";
            collision = this.staticShape(state, baseCollision, (w, p) -> state.getCollisionShape(w, p, CollisionContext.empty()), "collision");
        } else if (block instanceof ShulkerBoxBlock) {
            collisionKind = "block_entity";
            /* the closed lid, as with a freshly loaded block entity */
            ShulkerBoxBlockEntity entity = new ShulkerBoxBlockEntity(zero, state);
            BlockGetter withEntity = new BlockGetter() {
                @Override
                public BlockEntity getBlockEntity(final BlockPos pos) {
                    return entity;
                }

                @Override
                public BlockState getBlockState(final BlockPos pos) {
                    return state;
                }

                @Override
                public FluidState getFluidState(final BlockPos pos) {
                    return state.getFluidState();
                }

                @Override
                public int getHeight() {
                    return 384;
                }

                @Override
                public int getMinY() {
                    return -64;
                }
            };
            VoxelShape closed = state.getCollisionShape(withEntity, zero, CollisionContext.empty());
            if (!entity.isClosed() || !same(closed, baseCollision)) {
                throw new IllegalStateException(state + " closed shulker shape differs from the shape without a block entity");
            }
            collision = this.shapeId(closed);
        } else if (state.hasOffsetFunction() && !baseCollision.isEmpty()) {
            collisionKind = "offset";
            for (CollisionContext context : this.contexts) {
                for (BlockPos pos : PROBE_POSITIONS) {
                    this.checkOffsetShape(state, state.getCollisionShape(empty, pos, context), pos, "collision", null);
                }
            }
            collision = this.offsetBaseShape(state, (w, p) -> state.getCollisionShape(w, p, CollisionContext.empty()), "collision");
        } else {
            collisionKind = "static";
            for (CollisionContext context : this.contexts) {
                for (BlockGetter world : this.worlds) {
                    for (BlockPos pos : PROBE_POSITIONS) {
                        if (!same(baseCollision, state.getCollisionShape(world, pos, context))) {
                            throw new IllegalStateException(state + " collision depends on the context, world or position (" + block.getClass().getSimpleName() + ")");
                        }
                    }
                }
            }
            collision = this.shapeId(baseCollision);
        }
        if (collisionKind.equals("static") && state.getBlock().hasDynamicShape() && !baseCollision.isEmpty()) {
            throw new IllegalStateException(state + " has a dynamic shape but was classified static");
        }

        /* ---- outline (getShape with CollisionContext.empty()) ---- */
        int outline;
        boolean outlineOffset = false;
        VoxelShape baseOutline = state.getShape(empty, zero, CollisionContext.empty());
        if (block instanceof ShulkerBoxBlock) {
            outline = collision;
        } else if (!offsetType.equals("none") && !baseOutline.isEmpty() && this.varies(state, (w, p) -> state.getShape(w, p, CollisionContext.empty()))) {
            /* FlowerBlock-style getShape: SHAPE.move(state.getOffset(pos)).
             * Other offset blocks (TallGrassBlock, ...) keep an unmoved outline. */
            outlineOffset = true;
            outline = this.offsetBaseShape(state, (w, p) -> state.getShape(w, p, CollisionContext.empty()), "outline");
        } else {
            outline = this.staticShape(state, baseOutline, (w, p) -> state.getShape(w, p, CollisionContext.empty()), "outline");
        }

        /* ---- entity inside ---- */
        String insideKind;
        int inside;
        if (block instanceof PowderSnowBlock) {
            insideKind = "collision_or_block";
            inside = this.shapeId(Shapes.block());
        } else {
            VoxelShape insideShape = state.getEntityInsideCollisionShape(empty, zero, null);
            if (insideShape == Shapes.block()) {
                insideKind = "block";
                inside = this.shapeId(insideShape);
            } else {
                insideKind = "shape";
                if (!offsetType.equals("none")) {
                    throw new IllegalStateException(state + " has an entity-inside shape and an offset");
                }
                inside = this.staticShape(state, insideShape, (w, p) -> state.getEntityInsideCollisionShape(w, p, null), "entity inside shape");
            }
        }

        /* ---- flags ---- */
        List<String> flags = new ArrayList<>();
        FluidState fluid = state.getFluidState();
        if (state.isAir()) {
            flags.add("air");
        }
        if (state.liquid()) {
            flags.add("liquid");
        }
        if (state.hasLargeCollisionShape()) {
            flags.add("large_collision");
        }
        boolean fullBlock = state.isCollisionShapeFullBlock(empty, zero);
        boolean suffocating = state.isSuffocating(empty, zero);
        for (BlockPos pos : PROBE_POSITIONS) {
            if (state.isCollisionShapeFullBlock(empty, pos) != fullBlock || state.isSuffocating(empty, pos) != suffocating) {
                throw new IllegalStateException(state + " full-block or suffocation predicate depends on the position");
            }
        }
        if (fullBlock) {
            flags.add("collision_full_block");
        }
        if (suffocating) {
            flags.add("suffocating");
        }
        /* BlockStateBase.blocksMotion does not exist in 26.3: never set. */
        if (state.isSolid()) {
            flags.add("solid");
        }
        if (block.hasDynamicShape()) {
            flags.add("dynamic_shape");
        }
        if (has(state, BlockTags.CLIMBABLE)) {
            flags.add("tag_climbable");
        }
        if (has(state, BlockTags.CAN_GLIDE_THROUGH)) {
            flags.add("tag_can_glide_through");
        }
        if (has(state, BlockTags.FENCES)) {
            flags.add("tag_fences");
        }
        if (has(state, BlockTags.WALLS)) {
            flags.add("tag_walls");
        }
        if (has(state, BlockTags.SUPPRESSES_BOUNCE)) {
            flags.add("tag_suppresses_bounce");
        }
        if (has(state, BlockTags.FALL_DAMAGE_RESETTING)) {
            flags.add("tag_fall_damage_resetting");
        }
        if (has(state, BlockTags.BLOCKS_FLUID_FLOW)) {
            flags.add("tag_blocks_fluid_flow");
        }
        if (has(state, BlockTags.PORTALS)) {
            flags.add("tag_portals");
        }
        if (fluid.isSource()) {
            flags.add("fluid_source");
        }
        if (fluid.hasProperty(FlowingFluid.FALLING) && fluid.getValue(FlowingFluid.FALLING)) {
            flags.add("fluid_falling");
        }
        if (state.hasProperty(BlockStateProperties.OPEN) && state.getValue(BlockStateProperties.OPEN)) {
            flags.add("open");
        }
        if (block instanceof BubbleColumnBlock && state.getValue(BubbleColumnBlock.DRAG_DOWN)) {
            flags.add("drag_down");
        }
        if (block instanceof ScaffoldingBlock && state.getValue(ScaffoldingBlock.DISTANCE) != 0 && state.getValue(ScaffoldingBlock.BOTTOM)) {
            flags.add("scaffold_unstable_bottom");
        }
        if (state.hasProperty(BlockStateProperties.WATERLOGGED) && state.getValue(BlockStateProperties.WATERLOGGED)) {
            flags.add("waterlogged");
        }
        Class<?> type = block.getClass();
        boolean entityInside = overrides(type, BlockBehaviour.class, "entityInside", BlockState.class, Level.class, BlockPos.class, Entity.class,
            InsideBlockEffectApplier.class, boolean.class);
        boolean stepOn = overrides(type, Block.class, "stepOn", Level.class, BlockPos.class, BlockState.class, Entity.class);
        boolean fallOn = overrides(type, Block.class, "fallOn", Level.class, BlockState.class, BlockPos.class, Entity.class, double.class);
        if (entityInside) {
            flags.add("entity_inside");
            this.overrideReport.computeIfAbsent("entity_inside", k -> new ArrayList<>()).add(type.getSimpleName());
        }
        if (stepOn) {
            flags.add("step_on");
            this.overrideReport.computeIfAbsent("step_on", k -> new ArrayList<>()).add(type.getSimpleName());
        }
        if (fallOn) {
            flags.add("fall_on");
            this.overrideReport.computeIfAbsent("fall_on", k -> new ArrayList<>()).add(type.getSimpleName());
        }
        if (state.canBeReplaced()) {
            flags.add("replaceable");
        }
        if (outlineOffset) {
            flags.add("outline_offset");
        }

        /* ---- facing ---- */
        String facing = "null";
        if (state.hasProperty(BlockStateProperties.FACING)) {
            facing = q(directionName(state.getValue(BlockStateProperties.FACING)));
        } else if (state.hasProperty(BlockStateProperties.HORIZONTAL_FACING)) {
            facing = q(directionName(state.getValue(BlockStateProperties.HORIZONTAL_FACING)));
        }

        /* ---- fluid ---- */
        int fluidId = BuiltInRegistries.FLUID.getId(fluid.getType());
        String fluidName = BuiltInRegistries.FLUID.getKey(fluid.getType()).getPath();

        StringBuilder sb = new StringBuilder("[");
        sb.append(q(kind));
        sb.append(',').append(q(collisionKind));
        sb.append(',').append(collision);
        sb.append(',').append(collisionAlt);
        sb.append(',').append(collisionAlt2);
        sb.append(',').append(outline);
        sb.append(',').append(inside);
        sb.append(',').append(q(insideKind));
        sb.append(',').append(q(offsetType));
        sb.append(',').append(f((Float)invoke(MAX_HORIZONTAL_OFFSET, block)));
        sb.append(',').append(f((Float)invoke(MAX_VERTICAL_OFFSET, block)));
        sb.append(",[");
        for (int i = 0; i < flags.size(); i++) {
            if (i > 0) {
                sb.append(',');
            }
            sb.append(q(flags.get(i)));
        }
        sb.append(']');
        sb.append(',').append(this.faceMask(state, SupportType.FULL));
        sb.append(',').append(this.faceMask(state, SupportType.CENTER));
        sb.append(',').append(this.faceMask(state, SupportType.RIGID));
        sb.append(',').append(facing);
        sb.append(',').append(f(block.getFriction()));
        sb.append(',').append(f(block.getSpeedFactor()));
        sb.append(',').append(f(block.getJumpFactor()));
        sb.append(',').append(f(block.getBounceRestitution()));
        sb.append(',').append(f(block.getFallDistanceReduction()));
        sb.append(',').append(q(fluidName));
        sb.append(',').append(fluid.getAmount());
        sb.append(',').append(f(fluid.getOwnHeight()));
        sb.append(']');
        if (fluidId < 0 || fluidId > 4) {
            throw new IllegalStateException("unexpected fluid id " + fluidId);
        }
        return sb.toString();
    }

    private int recordId(final String record) {
        Integer id = this.recordIds.get(record);
        if (id == null) {
            id = this.recordJson.size();
            this.recordIds.put(record, id);
            this.recordJson.add(record);
        }
        return id;
    }

    // ------------------------------------------------------------------ other registries

    private static String entityKind(final EntityType<?> type) {
        Class<?> entityClass = null;
        for (Field field : EntityTypes.class.getDeclaredFields()) {
            if (!Modifier.isStatic(field.getModifiers()) || field.getType() != EntityType.class) {
                continue;
            }
            if (get(field, null) == type) {
                Type generic = field.getGenericType();
                if (generic instanceof ParameterizedType parameterized && parameterized.getActualTypeArguments()[0] instanceof Class<?> c) {
                    entityClass = c;
                }
            }
        }
        if (entityClass == null) {
            throw new IllegalStateException("no EntityType constant for " + BuiltInRegistries.ENTITY_TYPE.getKey(type));
        }
        if (AbstractBoat.class.isAssignableFrom(entityClass)) {
            return "boat";
        } else if (Shulker.class.isAssignableFrom(entityClass)) {
            return "shulker";
        } else if (HappyGhast.class.isAssignableFrom(entityClass)) {
            return "happy_ghast";
        } else if (FireworkRocketEntity.class.isAssignableFrom(entityClass)) {
            return "firework_rocket";
        } else if (Player.class.isAssignableFrom(entityClass)) {
            return "player";
        }
        return "other";
    }

    private static String items() {
        StringBuilder sb = new StringBuilder("[\n");
        int count = BuiltInRegistries.ITEM.size();
        for (int id = 0; id < count; id++) {
            Item item = BuiltInRegistries.ITEM.byId(id);
            DataComponentMap components = item.components();
            List<String> flags = new ArrayList<>();
            if (components.has(DataComponents.GLIDER)) {
                flags.add("glider");
            }
            if (item == Items.LEATHER_BOOTS) {
                flags.add("leather_boots");
            }
            if (item == Items.TRIDENT) {
                flags.add("trident");
            }
            if (item == Items.FIREWORK_ROCKET) {
                flags.add("firework_rocket");
            }
            if (components.has(DataComponents.UNBREAKABLE)) {
                flags.add("unbreakable");
            }
            if (components.has(DataComponents.BLOCKS_ATTACKS)) {
                flags.add("blocks_attacks");
            }
            if (components.has(DataComponents.KINETIC_WEAPON)) {
                flags.add("kinetic_weapon");
            }
            Equippable equippable = components.get(DataComponents.EQUIPPABLE);
            UseEffects useEffects = components.getOrDefault(DataComponents.USE_EFFECTS, UseEffects.DEFAULT);
            sb.append("    [").append(q(BuiltInRegistries.ITEM.getKey(item).toString()));
            sb.append(",[");
            for (int i = 0; i < flags.size(); i++) {
                if (i > 0) {
                    sb.append(',');
                }
                sb.append(q(flags.get(i)));
            }
            sb.append("],").append(components.getOrDefault(DataComponents.MAX_DAMAGE, 0));
            sb.append(',').append(equippable == null ? "null" : q(equippable.slot().getSerializedName()));
            sb.append(',').append(f(useEffects.speedMultiplier()));
            sb.append(',').append(useEffects.canSprint());
            sb.append(']').append(id + 1 < count ? ",\n" : "\n");
        }
        return sb.append("  ]").toString();
    }

    private static String entityTypes() {
        StringBuilder sb = new StringBuilder("[\n");
        int count = BuiltInRegistries.ENTITY_TYPE.size();
        for (int id = 0; id < count; id++) {
            EntityType<?> type = BuiltInRegistries.ENTITY_TYPE.byId(id);
            EntityDimensions dims = type.getDimensions();
            sb.append("    [").append(q(BuiltInRegistries.ENTITY_TYPE.getKey(type).toString()));
            sb.append(',').append(q(entityKind(type)));
            sb.append(',').append(f(dims.width()));
            sb.append(',').append(f(dims.height()));
            sb.append(',').append(f(dims.eyeHeight()));
            sb.append(',').append(dims.fixed());
            sb.append(']').append(id + 1 < count ? ",\n" : "\n");
        }
        return sb.append("  ]").toString();
    }

    private static String attributes() {
        StringBuilder sb = new StringBuilder("[\n");
        int count = BuiltInRegistries.ATTRIBUTE.size();
        for (int id = 0; id < count; id++) {
            Attribute attribute = BuiltInRegistries.ATTRIBUTE.byId(id);
            if (!(attribute instanceof RangedAttribute ranged)) {
                throw new IllegalStateException("attribute is not ranged: " + BuiltInRegistries.ATTRIBUTE.getKey(attribute));
            }
            sb.append("    [").append(q(BuiltInRegistries.ATTRIBUTE.getKey(attribute).toString()));
            sb.append(',').append(d(attribute.getDefaultValue()));
            sb.append(',').append(d(ranged.getMinValue()));
            sb.append(',').append(d(ranged.getMaxValue()));
            sb.append(']').append(id + 1 < count ? ",\n" : "\n");
        }
        return sb.append("  ]").toString();
    }

    private static String effects() {
        StringBuilder sb = new StringBuilder("[\n");
        int count = BuiltInRegistries.MOB_EFFECT.size();
        for (int id = 0; id < count; id++) {
            MobEffect effect = BuiltInRegistries.MOB_EFFECT.byId(id);
            sb.append("    [").append(q(BuiltInRegistries.MOB_EFFECT.getKey(effect).toString())).append(']');
            sb.append(id + 1 < count ? ",\n" : "\n");
        }
        return sb.append("  ]").toString();
    }

    // ------------------------------------------------------------------ main

    private static void bindVanillaTags() {
        VanillaPackResources vanilla = ServerPacksSource.createVanillaPackSource();
        try (MultiPackResourceManager resources = new MultiPackResourceManager(PackType.SERVER_DATA, List.<PackResources>of(vanilla.fullResources()))) {
            List<Registry.PendingTags<?>> tags = TagLoader.loadTagsForExistingRegistries(
                resources, RegistryAccess.fromRegistryOfRegistries(BuiltInRegistries.REGISTRY)
            );
            tags.forEach(Registry.PendingTags::apply);
        }
        if (!Blocks.LADDER.defaultBlockState().is(BlockTags.CLIMBABLE)) {
            throw new IllegalStateException("vanilla block tags are not bound");
        }
    }

    /* Item prototype components are bound once the registries exist, as
     * RegistryComponentsReport (data generator) and the client do. */
    private static void bindItemComponents() {
        HolderLookup.Provider registries = VanillaRegistries.createWorldLookup();
        BuiltInRegistries.DATA_COMPONENT_INITIALIZERS.build(registries).forEach(DataComponentInitializers.PendingComponents::apply);
    }

    private void run(final Path output) throws IOException {
        int stateCount = Block.BLOCK_STATE_REGISTRY.size();
        if (stateCount != EXPECTED_STATE_COUNT) {
            throw new IllegalStateException("expected " + EXPECTED_STATE_COUNT + " block states, found " + stateCount);
        }
        if (this.shapeId(Shapes.empty()) != 0 || this.shapeId(Shapes.block()) != 1) {
            throw new IllegalStateException("reserved shape ids");
        }

        int[] stateRecords = new int[stateCount];
        for (int id = 0; id < stateCount; id++) {
            BlockState state = Block.BLOCK_STATE_REGISTRY.byId(id);
            if (state == null || Block.getId(state) != id) {
                throw new IllegalStateException("block state ids are not dense at " + id);
            }
            stateRecords[id] = this.recordId(this.record(state));
        }

        StringBuilder blocks = new StringBuilder("[\n");
        int blockCount = BuiltInRegistries.BLOCK.size();
        for (int id = 0; id < blockCount; id++) {
            Block block = BuiltInRegistries.BLOCK.byId(id);
            List<BlockState> states = block.getStateDefinition().getPossibleStates();
            int first = Block.getId(states.get(0));
            for (int i = 0; i < states.size(); i++) {
                if (Block.getId(states.get(i)) != first + i) {
                    throw new IllegalStateException("states of " + block + " are not contiguous");
                }
            }
            if (Block.getId(block.defaultBlockState()) < first || Block.getId(block.defaultBlockState()) >= first + states.size()) {
                throw new IllegalStateException("default state outside the block range");
            }
            blocks.append("    [").append(q(BuiltInRegistries.BLOCK.getKey(block).toString()));
            blocks.append(',').append(first).append(',').append(states.size());
            blocks.append(',').append(Block.getId(block.defaultBlockState()));
            blocks.append(']').append(id + 1 < blockCount ? ",\n" : "\n");
        }
        blocks.append("  ]");

        StringBuilder out = new StringBuilder();
        out.append("{\n");
        out.append("  \"format\": \"mcprotocol.c block physics\",\n");
        out.append("  \"format_version\": 1,\n");
        out.append("  \"protocol\": ").append(PROTOCOL).append(",\n");
        out.append("  \"game_version\": ").append(q(SharedConstants.getCurrentVersion().name())).append(",\n");
        out.append("  \"generator\": \"tools/physics_extractor/Extract777.java\",\n");
        out.append("  \"notes\": [\n");
        out.append("    \"Generated from Mojang code at run time; regenerate with tools/physics_extractor/run.sh.\",\n");
        out.append("    \"Floats and doubles are Java Float.toString/Double.toString text (shortest round-trip decimal).\",\n");
        out.append("    \"shapes[0] is Shapes.empty() and shapes[1] is Shapes.block(); identity marks the singletons.\",\n");
        out.append("    \"Shape axes: parts = CubePointRange, values = getDouble(i) of the DoubleList (offsets resolved).\",\n");
        out.append("    \"Shape bits: BitSetDiscreteVoxelShape storage words (bit (x*ysize+y)*zsize+z), hex, little word first.\",\n");
        out.append("    \"Offset blocks store unmoved shapes; Java moves them by state.getOffset(pos) (offset_type).\",\n");
        out.append("    \"Face masks: bit Direction.ordinal() set when isFaceSturdy holds for that SupportType.\",\n");
        out.append("    \"entity_inside/step_on/fall_on flags: the block class overrides entityInside/stepOn/fallOn.\",\n");
        out.append("    \"blocks_motion is never set: BlockStateBase.blocksMotion does not exist in 26.3.\",\n");
        out.append("    \"outline_offset flag: getShape is SHAPE.move(state.getOffset(pos)); other outlines are not moved.\",\n");
        out.append("    \"states[state_id] indexes physics (deduplicated); the block is the blocks entry whose range holds state_id.\"\n");
        out.append("  ],\n");
        out.append("  \"position_dependent_support\": [");
        int dependentIndex = 0;
        for (String entry : this.positionDependentSupport) {
            out.append(dependentIndex++ > 0 ? ", " : "").append(q(entry));
        }
        out.append("],\n");
        out.append("  \"block_state_count\": ").append(stateCount).append(",\n");
        out.append("  \"blocks_fields\": [\"name\", \"first_state\", \"state_count\", \"default_state\"],\n");
        out.append("  \"blocks\": ").append(blocks).append(",\n");
        out.append("  \"physics_fields\": [");
        for (int i = 0; i < PHYSICS_FIELDS.length; i++) {
            out.append(i > 0 ? ", " : "").append(q(PHYSICS_FIELDS[i]));
        }
        out.append("],\n");
        out.append("  \"physics\": [\n");
        for (int i = 0; i < this.recordJson.size(); i++) {
            out.append("    ").append(this.recordJson.get(i)).append(i + 1 < this.recordJson.size() ? ",\n" : "\n");
        }
        out.append("  ],\n");
        out.append("  \"states\": [\n");
        for (int i = 0; i < stateCount; i += 32) {
            out.append("    ");
            for (int j = i; j < Math.min(stateCount, i + 32); j++) {
                out.append(stateRecords[j]);
                if (j + 1 < stateCount) {
                    out.append(j + 1 < i + 32 ? "," : ",\n");
                }
            }
        }
        out.append("\n  ],\n");
        out.append("  \"shapes\": [\n");
        for (int i = 0; i < this.shapeJson.size(); i++) {
            out.append("    ").append(this.shapeJson.get(i)).append(i + 1 < this.shapeJson.size() ? ",\n" : "\n");
        }
        out.append("  ],\n");
        out.append("  \"items_fields\": [\"name\", \"flags\", \"max_damage\", \"equippable_slot\", \"use_speed_multiplier\", \"use_can_sprint\"],\n");
        out.append("  \"items\": ").append(items()).append(",\n");
        out.append("  \"entity_types_fields\": [\"name\", \"kind\", \"width\", \"height\", \"eye_height\", \"fixed\"],\n");
        out.append("  \"entity_types\": ").append(entityTypes()).append(",\n");
        out.append("  \"attributes_fields\": [\"name\", \"default\", \"min\", \"max\"],\n");
        out.append("  \"attributes\": ").append(attributes()).append(",\n");
        out.append("  \"effects_fields\": [\"name\"],\n");
        out.append("  \"effects\": ").append(effects()).append("\n");
        out.append("}\n");

        Files.createDirectories(output.toAbsolutePath().getParent());
        try (Writer writer = Files.newBufferedWriter(output, StandardCharsets.UTF_8)) {
            writer.write(out.toString());
        }
        System.err.printf("states=%d physics=%d shapes=%d blocks=%d%n", stateCount, this.recordJson.size(), this.shapeJson.size(), blockCount);
        for (Map.Entry<String, List<String>> e : this.overrideReport.entrySet()) {
            System.err.println(e.getKey() + ": " + new java.util.TreeSet<>(e.getValue()));
        }
    }

    public static void main(final String[] args) throws IOException {
        if (args.length != 1) {
            System.err.println("usage: Extract777 <output.json>");
            System.exit(2);
        }
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        bindVanillaTags();
        bindItemComponents();
        new Extract777().run(Path.of(args[0]));
    }
}
