/*
 * World-interaction data extractor for the MEDIUM level (protocol 777,
 * Minecraft 26.3), sub-project 4 phase 1 (aim and block breaking).
 *
 * Runs against the unobfuscated 26.3 client classpath (never committed; see
 * run.sh) and writes schema/derived/777-world.json:
 *
 *  - per block: destroySpeed (hardness), requiresCorrectToolForDrops and the
 *    class flags the client break path needs (game master block, a client side
 *    effect of attack/destroy/playerWillDestroy the C port does not model);
 *  - per block state: FluidState.createLegacyBlock (what MultiPlayerGameMode
 *    .destroyBlock leaves behind) and BlockState.getInteractionShape (the
 *    hit-face override of BlockGetter.clipWithInteractionOverride);
 *  - per block state: the neighbour update mask. The client breaks a block with
 *    Level.setBlock(pos, legacy fluid block, 11), which updates the shapes of
 *    the six neighbours (BlockState.updateShape, Block.updateOrDestroy) and
 *    calls neighborChanged on them. The C port does not model those, so it
 *    must know for which neighbour state, direction and replacing fluid they
 *    change something. The mask is measured by running Mojang's own
 *    Level.setBlock on a client-side Level (tools/physics_oracle OracleLevel)
 *    over several backgrounds; a state is marked when the world around it
 *    changes in any of them. Only the classes that override updateShape or
 *    neighborChanged are measured; every other class cannot change.
 *
 * Every value is read from Mojang code at run time; this file only decides
 * how to classify and serialise them. Output is deterministic.
 */

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Random;
import java.util.Set;
import net.minecraft.SharedConstants;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Direction;
import net.minecraft.core.Holder;
import net.minecraft.core.LayeredRegistryAccess;
import net.minecraft.core.RegistryAccess;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.core.registries.Registries;
import net.minecraft.commands.Commands;
import net.minecraft.server.Bootstrap;
import net.minecraft.server.RegistryLayer;
import net.minecraft.server.WorldLoader;
import net.minecraft.server.packs.repository.PackRepository;
import net.minecraft.server.packs.repository.ServerPacksSource;
import net.minecraft.server.permissions.LevelBasedPermissionSet;
import net.minecraft.util.Util;
import net.minecraft.world.level.EmptyBlockGetter;
import net.minecraft.world.level.WorldDataConfiguration;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.Blocks;
import net.minecraft.world.level.block.GameMasterBlock;
import net.minecraft.world.level.block.state.BlockBehaviour;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.dimension.BuiltinDimensionTypes;
import net.minecraft.world.level.dimension.DimensionType;
import net.minecraft.world.phys.AABB;
import net.minecraft.world.phys.shapes.VoxelShape;

public final class ExtractWorld {
    private static final int EXPECTED_STATE_COUNT = 35723;

    /* Blocks whose break on a client level changes another block in a way that is not
     * modelled in C: MovingPistonBlock.destroy removes the piston base.
     * The playerWillDestroy overrides of fire, hives, double plants, doors, shulker boxes,
     * tripwire and TNT act on the server only; a decorated pot is cracked and then replaced
     * like any block; a creaking heart's touches its protector entity, not a block. For all of
     * them MultiPlayerGameMode.destroyBlock on a client is the plain Level.setBlock
     * (tests/fixtures/world/break.trace runs it for each). */
    private static final String[] UNSAFE_CLASSES = {
        "MovingPistonBlock"
    };

    /* RedStoneOreBlock.attack lights the ore, on a client level too (flag 8) */
    private static final String[] ATTACK_LIGHTS_CLASSES = {
        "RedStoneOreBlock"
    };

    private static final int Q = 8;                  /* x and z of the measured state */
    private static final int QY = 64;
    private static final int RADIUS = 2;             /* the snapshot is (2R+1)^3 */
    private static final int SIDE = 2 * RADIUS + 1;
    private static final int[] WATER_LEVELS = {0, 1, 7, 8, 15};
    private static final int[] LAVA_LEVELS = {0, 1, 7, 8, 15};

    private final OracleLevel level;
    private final StringBuilder out = new StringBuilder(1 << 20);
    private int errors;

    private ExtractWorld(final OracleLevel level) {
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

    private static boolean declares(final Class<?> start, final String... methods) {
        for (Class<?> k = start; k != null && k != Object.class && k != BlockBehaviour.class; k = k.getSuperclass()) {
            for (java.lang.reflect.Method m : k.getDeclaredMethods()) {
                for (String name : methods) {
                    if (m.getName().equals(name)) return true;
                }
            }
        }
        return false;
    }

    private static boolean inClassChain(final Class<?> start, final String... names) {
        for (Class<?> k = start; k != null && k != Object.class; k = k.getSuperclass()) {
            for (String name : names) {
                if (k.getSimpleName().equals(name)) return true;
            }
        }
        return false;
    }

    private static String num(final float value) {
        return Float.toString(value);
    }

    private BlockPos q(final int dx, final int dy, final int dz) {
        return new BlockPos(Q + dx, QY + dy, Q + dz);
    }

    private int[] snapshot() {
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

    private void restore(final int[] ids) {
        int n = 0;
        for (int y = -RADIUS; y <= RADIUS; y++) {
            for (int z = -RADIUS; z <= RADIUS; z++) {
                for (int x = -RADIUS; x <= RADIUS; x++) {
                    this.level.putBlock(q(x, y, z), Block.stateById(ids[n++]));
                }
            }
        }
    }

    private void fill(final BlockState state) {
        for (int y = -RADIUS; y <= RADIUS; y++) {
            for (int z = -RADIUS; z <= RADIUS; z++) {
                for (int x = -RADIUS; x <= RADIUS; x++) {
                    this.level.putBlock(q(x, y, z), state);
                }
            }
        }
    }

    private void fillRandom(final Random random, final List<BlockState> pool) {
        for (int y = -RADIUS; y <= RADIUS; y++) {
            for (int z = -RADIUS; z <= RADIUS; z++) {
                for (int x = -RADIUS; x <= RADIUS; x++) {
                    this.level.putBlock(q(x, y, z), pool.get(random.nextInt(pool.size())));
                }
            }
        }
    }

    /* bit (category * 6 + direction): replacing the block at Q + direction with
     * a legacy fluid block of the category changes the world around Q */
    private int measure(final BlockState state, final List<BlockState> replacements, final int[] categoryOf,
        final List<BlockState> randomPool, final Random random) {
        int mask = 0;
        final int backgrounds = 5;
        for (int bg = 0; bg < backgrounds; bg++) {
            switch (bg) {
                case 0 -> this.fill(Blocks.AIR.defaultBlockState());
                case 1 -> this.fill(Blocks.STONE.defaultBlockState());
                case 2 -> this.fill(state);
                default -> this.fillRandom(random, randomPool);
            }
            this.level.putBlock(q(0, 0, 0), state);
            int[] base = this.snapshot();
            for (int d = 0; d < 6; d++) {
                Direction direction = Direction.from3DDataValue(d);
                BlockPos p = q(direction.getStepX(), direction.getStepY(), direction.getStepZ());
                for (int r = 0; r < replacements.size(); r++) {
                    int bit = categoryOf[r] * 6 + d;
                    if ((mask & (1 << bit)) != 0) continue;
                    boolean changed = false;
                    try {
                        /* control: the same update with an inert stone at Q, so that
                         * the reaction of the background itself cancels out */
                        this.level.putBlock(q(0, 0, 0), Blocks.STONE.defaultBlockState());
                        this.level.putBlock(p, Blocks.STONE.defaultBlockState());
                        this.level.setBlock(p, replacements.get(r), 11);
                        int[] control = this.snapshot();
                        this.restore(base);
                        this.level.putBlock(p, Blocks.STONE.defaultBlockState());
                        this.level.setBlock(p, replacements.get(r), 11);
                        int[] after = this.snapshot();
                        int center = ((RADIUS) * SIDE + RADIUS) * SIDE + RADIUS;
                        if (after[center] != Block.getId(state)) changed = true;
                        for (int i = 0; i < after.length && !changed; i++) {
                            if (i != center && after[i] != control[i]) changed = true;
                        }
                    } catch (Throwable t) {
                        /* a block that throws on the client cannot be proven inert */
                        changed = true;
                        this.errors++;
                    }
                    if (changed) mask |= 1 << bit;
                    this.restore(base);
                }
            }
        }
        return mask;
    }

    private void run(final Path output) throws IOException {
        if (Block.BLOCK_STATE_REGISTRY.size() != EXPECTED_STATE_COUNT) {
            throw new IllegalStateException("expected 35723 block states");
        }
        /* replacing blocks: the legacy fluid blocks and air */
        List<BlockState> replacements = new ArrayList<>();
        List<Integer> categoryList = new ArrayList<>();
        replacements.add(Blocks.AIR.defaultBlockState());
        categoryList.add(0);
        for (int level : WATER_LEVELS) {
            replacements.add(Blocks.WATER.defaultBlockState().setValue(net.minecraft.world.level.block.LiquidBlock.LEVEL, level));
            categoryList.add(1);
        }
        for (int level : LAVA_LEVELS) {
            replacements.add(Blocks.LAVA.defaultBlockState().setValue(net.minecraft.world.level.block.LiquidBlock.LEVEL, level));
            categoryList.add(2);
        }
        int[] categoryOf = categoryList.stream().mapToInt(Integer::intValue).toArray();

        /* states of the classes that can react (updateShape / neighborChanged) */
        List<BlockState> randomPool = new ArrayList<>();
        Set<Integer> measured = new HashSet<>();
        for (Block block : BuiltInRegistries.BLOCK) {
            if (declares(block.getClass(), "updateShape", "neighborChanged")) {
                for (BlockState s : block.getStateDefinition().getPossibleStates()) {
                    measured.add(Block.getId(s));
                    randomPool.add(s);
                }
            }
        }
        randomPool.add(Blocks.AIR.defaultBlockState());
        randomPool.add(Blocks.STONE.defaultBlockState());
        randomPool.add(Blocks.WATER.defaultBlockState());

        int[] masks = new int[EXPECTED_STATE_COUNT];
        int[] legacy = new int[EXPECTED_STATE_COUNT];
        int[] interaction = new int[EXPECTED_STATE_COUNT];
        Map<String, Integer> shapeIds = new LinkedHashMap<>();
        shapeIds.put("", 0);

        int done = 0;
        for (int id = 0; id < EXPECTED_STATE_COUNT; id++) {
            BlockState state = Block.stateById(id);
            legacy[id] = Block.getId(state.getFluidState().createLegacyBlock());
            VoxelShape shape = state.getInteractionShape(EmptyBlockGetter.INSTANCE, BlockPos.ZERO);
            if (!shape.isEmpty()) {
                StringBuilder key = new StringBuilder();
                for (AABB box : shape.toAabbs()) {
                    key.append('[').append(box.minX).append(',').append(box.minY).append(',').append(box.minZ).append(',')
                        .append(box.maxX).append(',').append(box.maxY).append(',').append(box.maxZ).append(']');
                }
                interaction[id] = shapeIds.computeIfAbsent(key.toString(), k -> shapeIds.size());
            }
            if (measured.contains(id)) {
                Random random = new Random(0x5eedL + id);
                masks[id] = this.measure(state, replacements, categoryOf, randomPool, random);
                done++;
                if (done % 2000 == 0) System.err.println("measured " + done + " states (" + id + ")");
            }
        }
        System.err.println("measured " + done + " states, " + this.errors + " exceptions counted as changes");

        StringBuilder sb = this.out;
        sb.append("{\n");
        sb.append("  \"format\": \"mcprotocol.c world interaction\",\n");
        sb.append("  \"format_version\": 1,\n");
        sb.append("  \"protocol\": 777,\n");
        sb.append("  \"generator\": \"tools/world_extractor/ExtractWorld.java\",\n");
        sb.append("  \"block_state_count\": ").append(EXPECTED_STATE_COUNT).append(",\n");
        sb.append("  \"blocks_fields\": [\"hardness\", \"flags\"],\n");
        sb.append("  \"blocks\": [\n");
        boolean first = true;
        for (Block block : BuiltInRegistries.BLOCK) {
            BlockState def = block.defaultBlockState();
            float hardness = def.getDestroySpeed(EmptyBlockGetter.INSTANCE, BlockPos.ZERO);
            boolean requires = def.requiresCorrectToolForDrops();
            for (BlockState s : block.getStateDefinition().getPossibleStates()) {
                if (s.getDestroySpeed(EmptyBlockGetter.INSTANCE, BlockPos.ZERO) != hardness
                    || s.requiresCorrectToolForDrops() != requires) {
                    throw new IllegalStateException("hardness depends on the state of " + BuiltInRegistries.BLOCK.getKey(block));
                }
            }
            int flags = (requires ? 1 : 0)
                | (block instanceof GameMasterBlock ? 2 : 0)
                | (inClassChain(block.getClass(), UNSAFE_CLASSES) ? 4 : 0)
                | (inClassChain(block.getClass(), ATTACK_LIGHTS_CLASSES) ? 8 : 0);
            sb.append(first ? "    " : ",\n    ").append('[').append(num(hardness)).append(',').append(flags).append(']');
            first = false;
        }
        sb.append("\n  ],\n");
        sb.append("  \"water_first_state\": ").append(Block.getId(Blocks.WATER.defaultBlockState().setValue(net.minecraft.world.level.block.LiquidBlock.LEVEL, 0))).append(",\n");
        sb.append("  \"lava_first_state\": ").append(Block.getId(Blocks.LAVA.defaultBlockState().setValue(net.minecraft.world.level.block.LiquidBlock.LEVEL, 0))).append(",\n");
        sb.append("  \"legacy_fluid_runs\": ");
        rle(sb, legacy);
        sb.append(",\n  \"shape_update_mask_runs\": ");
        rle(sb, masks);
        sb.append(",\n  \"interaction_shapes\": [");
        first = true;
        for (String key : shapeIds.keySet()) {
            if (key.isEmpty()) continue;
            sb.append(first ? "\n    " : ",\n    ").append('"').append(key).append('"');
            first = false;
        }
        sb.append("\n  ],\n  \"interaction_runs\": ");
        rle(sb, interaction);
        sb.append("\n}\n");
        Files.writeString(output, sb.toString(), StandardCharsets.US_ASCII);
    }

    /* [[first_state, value], ...] where value changes */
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
            System.err.println("usage: ExtractWorld <output.json>");
            System.exit(2);
        }
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        RegistryAccess.Frozen registries = loadRegistries();
        Holder<DimensionType> overworld = registries.lookupOrThrow(Registries.DIMENSION_TYPE).getOrThrow(BuiltinDimensionTypes.OVERWORLD);
        new ExtractWorld(new OracleLevel(registries, overworld)).run(Path.of(args[0]));
        System.exit(0);
    }
}
