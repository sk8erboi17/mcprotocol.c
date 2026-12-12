import java.lang.reflect.Field;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Objects;
import java.util.Random;
import net.minecraft.SharedConstants;
import net.minecraft.commands.Commands;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Direction;
import net.minecraft.core.Holder;
import net.minecraft.core.LayeredRegistryAccess;
import net.minecraft.core.RegistryAccess;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.core.registries.Registries;
import net.minecraft.resources.Identifier;
import net.minecraft.server.Bootstrap;
import net.minecraft.server.RegistryLayer;
import net.minecraft.server.WorldLoader;
import net.minecraft.server.packs.repository.PackRepository;
import net.minecraft.server.packs.repository.ServerPacksSource;
import net.minecraft.server.permissions.LevelBasedPermissionSet;
import net.minecraft.util.Util;
import net.minecraft.world.InteractionHand;
import net.minecraft.world.InteractionResult;
import net.minecraft.world.item.BlockItem;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.context.UseOnContext;
import net.minecraft.world.level.GameType;
import net.minecraft.world.level.WorldDataConfiguration;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.Blocks;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.dimension.BuiltinDimensionTypes;
import net.minecraft.world.level.dimension.DimensionType;
import net.minecraft.world.phys.BlockHitResult;
import net.minecraft.world.phys.Vec3;

/**
 * O1 oracle of the MEDIUM block placement and use on a block: runs Mojang's
 * 26.3 client code (MultiPlayerGameMode.performUseItemOn: BlockState.useItemOn,
 * BlockState.useWithoutItem, ItemStack.useOn, BlockItem.place with
 * getStateForPlacement, canSurvive, isUnobstructed, Level.setBlock) on a
 * client-side Level over a matrix of block items, faces, hit locations, player
 * rotations, game modes and surroundings, and writes
 * tests/fixtures/world/place.trace ("mcworld 1", kind place).
 *
 * It also writes break.trace beside it ("mcworld 1", kind break): the client's
 * MultiPlayerGameMode.destroyBlock on the same kind of scenes, with the block
 * changes of Level.setBlock in the order the level makes them.
 *
 * Usage: PlaceOracle <output.trace> [cases per item] [item,item,...]
 */
public final class PlaceOracle {
    static final int CX = 8;
    static final int CY = 64;
    static final int CZ = 8;
    static final int R = 2;       /* the recorded cube is (2R+1)^3 around the placement position */

    /* the block items whose placement the C port models, sampled deeply (the other block items once) */
    static final String[] DEEP_ITEMS = {
        "stone", "dirt", "glass", "cobblestone", "oak_planks", "sand", "bookshelf", "netherrack", "obsidian",
        "oak_log", "hay_block", "basalt", "crimson_stem", "bone_block",
        "oak_slab", "stone_slab", "cut_copper_slab", "smooth_stone_slab", "purpur_slab",
        "oak_stairs", "stone_stairs", "cut_copper_stairs", "brick_stairs",
        "lever", "stone_button", "oak_button", "grindstone", "polished_blackstone_button",
        "furnace", "blast_furnace", "smoker", "loom", "stonecutter", "carved_pumpkin", "white_glazed_terracotta",
        "torch", "soul_torch", "copper_torch", "redstone_torch",
        "dispenser", "dropper", "piston", "sticky_piston", "barrel", "observer",
        "oak_fence", "nether_brick_fence", "iron_bars", "glass_pane", "cobblestone_wall", "mossy_stone_brick_wall",
        "oak_sapling", "poppy", "dead_bush", "white_carpet", "stone_pressure_plate", "oak_pressure_plate",
    };
    /* these get as many cases again in a scene crowded with fences, bars, walls, stairs, fence gates and
     * what they connect to or not: the placed block and the neighbours that change with it */
    static final String[] CONNECT_ITEMS = {
        "stone", "oak_slab", "glass", "oak_fence", "nether_brick_fence", "iron_bars", "glass_pane", "cobblestone_wall",
        "mossy_stone_brick_wall", "oak_stairs", "stone_stairs",
    };
    static final String[] CONNECT_BLOCKS = {
        "stone", "stone", "glass", "oak_fence", "oak_fence", "spruce_fence", "nether_brick_fence", "cobblestone_wall",
        "cobblestone_wall", "brick_wall", "iron_bars", "glass_pane", "red_stained_glass_pane", "oak_fence_gate", "oak_slab",
        "oak_stairs", "oak_leaves", "pumpkin", "barrier", "white_shulker_box", "water", "snow",
        "stone_stairs", "oak_stairs", "spruce_fence_gate",
    };
    /* items that are not block items: the useOn of the item must PASS or be refused */
    static final String[] EXTRA_ITEMS = {
        "stick", "snowball", "bone_meal", "iron_axe", "iron_hoe", "iron_shovel", "flint_and_steel", "water_bucket",
        "bucket", "glass_bottle", "lead", "name_tag", "apple", "ender_pearl", "oak_sign",
    };

    private final OracleLevel level;
    private final StringBuilder out = new StringBuilder(1 << 22);
    private final List<BlockState> pool = new ArrayList<>();
    private final List<Block> connectBlocks = new ArrayList<>();
    private boolean connectScene;
    private int cases;
    private int errors;
    private final Field entityListField;
    private final Object entityStore;

    private PlaceOracle(final OracleLevel level) throws Exception {
        this.level = level;
        Field entities = OracleLevel.class.getDeclaredField("entities");
        entities.setAccessible(true);
        this.entityStore = entities.get(level);
        this.entityListField = this.entityStore.getClass().getDeclaredField("list");
        this.entityListField.setAccessible(true);
        for (String name : new String[] {
            "stone", "stone", "stone", "dirt", "grass_block", "oak_planks", "water", "snow", "short_grass", "oak_fence",
            "oak_fence", "cobblestone_wall", "glass_pane", "iron_bars", "oak_stairs", "oak_slab", "chest", "torch", "ladder",
            "redstone_wire", "rail", "lever", "oak_door", "oak_trapdoor", "farmland", "sand", "lava", "cobweb", "vine",
            "oak_leaves", "tall_grass", "sugar_cane", "cactus", "oak_button", "repeater", "white_bed", "glass", "sea_pickle",
            "kelp", "oak_sign", "oak_fence_gate", "stone_slab", "bamboo", "scaffolding", "lantern", "campfire", "snow_block",
            "oak_log", "hopper", "water_cauldron", "composter", "powder_snow", "nether_portal", "fire"
        }) {
            Block block = BuiltInRegistries.BLOCK.getValue(Identifier.withDefaultNamespace(name));
            for (BlockState s : block.getStateDefinition().getPossibleStates()) {
                this.pool.add(s);
            }
        }
        for (String name : CONNECT_BLOCKS) {
            this.connectBlocks.add(BuiltInRegistries.BLOCK.getValue(Identifier.withDefaultNamespace(name)));
        }
    }

    /** a state for a scene: any state of the pool, or in a connect scene any state of one of its blocks */
    private BlockState sceneState(final Random random) {
        if (!this.connectScene) return this.pool.get(random.nextInt(this.pool.size()));
        List<BlockState> states = this.connectBlocks.get(random.nextInt(this.connectBlocks.size())).getStateDefinition().getPossibleStates();
        return states.get(random.nextInt(states.size()));
    }

    @SuppressWarnings("unchecked")
    private void clearEntities() throws Exception {
        ((List<Object>)this.entityListField.get(this.entityStore)).clear();
    }

    private static String hex(final double v) {
        return Double.toHexString(v);
    }

    private static String bits(final float v) {
        return String.format("%08x", Float.floatToRawIntBits(v));
    }

    private int[] snapshot(final BlockPos center) {
        int side = 2 * R + 1;
        int[] ids = new int[side * side * side];
        int n = 0;
        for (int y = -R; y <= R; y++) {
            for (int z = -R; z <= R; z++) {
                for (int x = -R; x <= R; x++) {
                    ids[n++] = Block.getId(this.level.getBlockState(center.offset(x, y, z)));
                }
            }
        }
        return ids;
    }

    /** MultiPlayerGameMode.performUseItemOn (the part after the spectator test). */
    private InteractionResult performUseItemOn(final OraclePlayer player, final InteractionHand hand, final BlockHitResult hit) {
        BlockPos pos = hit.getBlockPos();
        ItemStack itemStack = player.getItemInHand(hand);
        boolean haveSomethingInOurHands = !player.getMainHandItem().isEmpty() || !player.getOffhandItem().isEmpty();
        boolean suppressUsingBlock = player.isSecondaryUseActive() && haveSomethingInOurHands;
        if (!suppressUsingBlock) {
            BlockState blockState = this.level.getBlockState(pos);
            InteractionResult itemUse = blockState.useItemOn(player.getItemInHand(hand), this.level, player, hand, hit);
            if (itemUse.consumesAction()) {
                return itemUse;
            }
            if (itemUse instanceof InteractionResult.TryEmptyHandInteraction && hand == InteractionHand.MAIN_HAND) {
                InteractionResult use = blockState.useWithoutItem(this.level, player, hit);
                if (use.consumesAction()) {
                    return use;
                }
            }
        }
        if (!itemStack.isEmpty() && !player.getCooldowns().isOnCooldown(itemStack)) {
            UseOnContext context = new UseOnContext(player, hand, hit);
            InteractionResult result;
            if (player.hasInfiniteMaterials()) {
                int count = itemStack.getCount();
                result = itemStack.useOn(context);
                itemStack.setCount(count);
            } else {
                result = itemStack.useOn(context);
                if (result instanceof InteractionResult.Success success) {
                    ItemStack resultItemStack = Objects.requireNonNullElseGet(success.heldItemTransformedTo(), () -> player.getItemInHand(hand));
                    if (resultItemStack != itemStack) {
                        player.setItemInHand(hand, resultItemStack);
                    }
                }
            }
            return result;
        }
        return InteractionResult.PASS;
    }

    private static String kind(final InteractionResult r) {
        if (r instanceof InteractionResult.Success) return "success";
        if (r instanceof InteractionResult.Fail) return "fail";
        if (r instanceof InteractionResult.TryEmptyHandInteraction) return "try";
        if (r == InteractionResult.CONSUME) return "consume";
        if (r == InteractionResult.PASS) return "pass";
        return "other:" + r;
    }

    private void runCase(final Item item, final Random random, final int variant) throws Exception {
        String itemKey = BuiltInRegistries.ITEM.getKey(item).toString();
        Direction face = Direction.from3DDataValue(random.nextInt(6));
        BlockPos clicked = new BlockPos(CX, CY, CZ);
        BlockPos around = clicked.relative(face);
        for (int y = -R - 3; y <= R + 3; y++) {
            for (int z = -R - 3; z <= R + 3; z++) {
                for (int x = -R - 3; x <= R + 3; x++) {
                    this.level.putBlock(around.offset(x, y, z), Blocks.AIR.defaultBlockState());
                }
            }
        }
        this.clearEntities();
        int density = this.connectScene ? 40 : variant % 3 == 0 ? 0 : (variant % 3 == 1 ? 8 : 20);
        for (int y = -R; y <= R; y++) {
            for (int z = -R; z <= R; z++) {
                for (int x = -R; x <= R; x++) {
                    if (random.nextInt(100) < density) {
                        BlockState s = this.sceneState(random);
                        this.level.putBlock(around.offset(x, y, z), s);
                    }
                }
            }
        }
        BlockState clickedState;
        int pick = random.nextInt(10);
        if (pick < 6) {
            clickedState = Blocks.STONE.defaultBlockState();
        } else if (pick < 8) {
            clickedState = this.sceneState(random);
        } else {
            clickedState = item instanceof BlockItem bi ? bi.getBlock().defaultBlockState() : Blocks.STONE.defaultBlockState();
        }
        this.level.putBlock(clicked, clickedState);
        double ox = 0.05 + 0.9 * random.nextDouble();
        double oy = 0.05 + 0.9 * random.nextDouble();
        double oz = 0.05 + 0.9 * random.nextDouble();
        if (random.nextInt(4) == 0) {
            ox = random.nextInt(3) * 0.5;
            oy = random.nextInt(3) * 0.5;
            oz = random.nextInt(3) * 0.5;
        }
        switch (face) {
            case DOWN -> oy = 0.0;
            case UP -> oy = 1.0;
            case NORTH -> oz = 0.0;
            case SOUTH -> oz = 1.0;
            case WEST -> ox = 0.0;
            case EAST -> ox = 1.0;
        }
        Vec3 location = new Vec3(clicked.getX() + ox, clicked.getY() + oy, clicked.getZ() + oz);
        boolean inside = random.nextInt(8) == 0;
        BlockHitResult hit = new BlockHitResult(location, face, clicked, inside);
        double px, py, pz;
        BlockPos placePos = clicked.relative(face);
        if (random.nextInt(8) == 0) {
            px = placePos.getX() + 0.5 + (random.nextDouble() - 0.5) * 0.6;
            py = placePos.getY() + (random.nextInt(2) == 0 ? 0.0 : 0.5);
            pz = placePos.getZ() + 0.5 + (random.nextDouble() - 0.5) * 0.6;
        } else {
            double dist = 1.5 + 2.5 * random.nextDouble();
            double angle = random.nextDouble() * Math.PI * 2;
            px = location.x + Math.cos(angle) * dist;
            pz = location.z + Math.sin(angle) * dist;
            py = location.y - 1.62 + (random.nextDouble() - 0.5) * 3.0;
        }
        float yaw = (float)(random.nextDouble() * 720.0 - 360.0);
        float pitch = (float)(random.nextDouble() * 180.0 - 90.0);
        if (random.nextInt(5) == 0) {
            yaw = random.nextInt(8) * 45.0F - 180.0F;
            pitch = random.nextInt(5) * 45.0F - 90.0F;
        }
        int modeRoll = random.nextInt(10);
        GameType mode = modeRoll < 7 ? GameType.SURVIVAL : (modeRoll < 9 ? GameType.CREATIVE : GameType.ADVENTURE);
        boolean sneak = random.nextInt(4) == 0;
        int count = 1 + random.nextInt(3);
        boolean offhand = random.nextInt(10) == 0;

        OraclePlayer player = new OraclePlayer(this.level);
        player.setGameType(mode);
        player.getAbilities().instabuild = mode == GameType.CREATIVE;
        player.getAbilities().mayBuild = mode != GameType.ADVENTURE;
        player.setPos(px, py, pz);
        player.setYRot(yaw);
        // LocalPlayer.getViewYRot is the body yaw; LivingEntity's is yHeadRot, which its constructor draws at random
        player.setYHeadRot(yaw);
        player.setXRot(pitch);
        player.setShiftKeyDown(sneak);
        ItemStack stack = new ItemStack(item, count);
        InteractionHand hand = offhand ? InteractionHand.OFF_HAND : InteractionHand.MAIN_HAND;
        if (offhand) {
            player.setItemInHand(InteractionHand.OFF_HAND, stack);
        } else {
            player.getInventory().setItem(0, stack);
            player.getInventory().setSelectedSlot(0);
        }
        this.level.addEntity(player);

        int[] before = this.snapshot(placePos);
        InteractionResult result;
        String failure = null;
        /* every block change of the click, in the order the level makes them */
        StringBuilder changes = new StringBuilder("changes");
        this.level.blockUpdateHook = (pos, state) -> changes.append(' ').append(pos.getX()).append(',').append(pos.getY())
            .append(',').append(pos.getZ()).append(',').append(Block.getId(state));
        try {
            /* Minecraft.startUseItem: the main hand first, then the off hand, until a result is Success or Fail
             * (a PASS goes on to MultiPlayerGameMode.useItem, which is not part of this oracle) */
            result = InteractionResult.PASS;
            for (InteractionHand each : new InteractionHand[] {InteractionHand.MAIN_HAND, InteractionHand.OFF_HAND}) {
                result = this.performUseItemOn(player, each, hit);
                if (result instanceof InteractionResult.Success || result instanceof InteractionResult.Fail) break;
            }
        } catch (Throwable t) {
            this.errors++;
            result = InteractionResult.FAIL;
            failure = t.toString();
        }
        this.level.blockUpdateHook = null;
        int[] after = this.snapshot(placePos);
        ItemStack held = player.getItemInHand(hand);

        out.append("case ").append(this.cases).append(' ').append(itemKey).append(' ').append(count).append(' ')
            .append(mode.getId()).append(' ').append(sneak ? 1 : 0).append(' ').append(offhand ? 1 : 0).append('\n');
        out.append("player ").append(hex(player.getX())).append(' ').append(hex(player.getY())).append(' ')
            .append(hex(player.getZ())).append(' ').append(bits(yaw)).append(' ').append(bits(pitch)).append('\n');
        out.append("click ").append(clicked.getX()).append(' ').append(clicked.getY()).append(' ').append(clicked.getZ())
            .append(' ').append(face.get3DDataValue()).append(' ').append(hex(location.x)).append(' ')
            .append(hex(location.y)).append(' ').append(hex(location.z)).append(' ').append(inside ? 1 : 0).append('\n');
        out.append("before");
        int n = 0;
        for (int y = -R; y <= R; y++) {
            for (int z = -R; z <= R; z++) {
                for (int x = -R; x <= R; x++) {
                    if (before[n] != 0) {
                        out.append(' ').append(placePos.getX() + x).append(',').append(placePos.getY() + y).append(',')
                            .append(placePos.getZ() + z).append(',').append(before[n]);
                    }
                    n++;
                }
            }
        }
        out.append('\n');
        /* the swing of Minecraft.startUseItem: LocalPlayer.swing for a Success whose source is PREDICTED */
        boolean swings = result instanceof InteractionResult.Success success && success.swingSource() == InteractionResult.SwingSource.PREDICTED;
        out.append("result ").append(kind(result)).append(' ').append(held.isEmpty() ? 0 : held.getCount()).append(' ')
            .append(failure == null ? "-" : "exception").append(' ').append(swings ? 1 : 0).append('\n');
        out.append(changes).append('\n');
        out.append("after");
        n = 0;
        for (int y = -R; y <= R; y++) {
            for (int z = -R; z <= R; z++) {
                for (int x = -R; x <= R; x++) {
                    if (after[n] != before[n]) {
                        out.append(' ').append(placePos.getX() + x).append(',').append(placePos.getY() + y).append(',')
                            .append(placePos.getZ() + z).append(',').append(after[n]);
                    }
                    n++;
                }
            }
        }
        out.append('\n');
        this.cases++;
    }

    /* what the player holds when it breaks a block: nothing, a tool, a sword (Item.canDestroyBlock is
     * false for it in creative), a block */
    static final int BREAK_CASES = 1500;
    static final String[] BREAK_ITEMS = { "-", "-", "iron_pickaxe", "iron_sword", "stone", "stick", "shears", "trident" };

    /** MultiPlayerGameMode.destroyBlock on the oracle's level, localPlayerMode = mode */
    private boolean destroyBlock(final OraclePlayer player, final GameType mode, final BlockPos pos) {
        if (player.blockActionRestricted(this.level, pos, mode)) {
            return false;
        } else {
            net.minecraft.world.level.Level level = this.level;
            BlockState oldState = level.getBlockState(pos);
            if (!player.getMainHandItem().canDestroyBlock(oldState, level, pos, player)) {
                return false;
            } else {
                Block oldBlock = oldState.getBlock();
                if (oldBlock instanceof net.minecraft.world.level.block.GameMasterBlock && !player.canUseGameMasterBlocks()) {
                    return false;
                } else if (oldState.isAir()) {
                    return false;
                } else {
                    oldBlock.playerWillDestroy(level, pos, oldState, player);
                    net.minecraft.world.level.material.FluidState fluidState = level.getFluidState(pos);
                    boolean changed = level.setBlock(pos, fluidState.createLegacyBlock(), 11);
                    if (changed) {
                        oldBlock.destroy(level, pos, oldState);
                    }
                    return changed;
                }
            }
        }
    }

    private final StringBuilder breaks = new StringBuilder(1 << 20);
    private int breakCases;

    private void runBreakCase(final Random random, final int variant) throws Exception {
        BlockPos target = new BlockPos(CX, CY, CZ);
        for (int y = -R - 3; y <= R + 3; y++) {
            for (int z = -R - 3; z <= R + 3; z++) {
                for (int x = -R - 3; x <= R + 3; x++) {
                    this.level.putBlock(target.offset(x, y, z), Blocks.AIR.defaultBlockState());
                }
            }
        }
        this.clearEntities();
        this.connectScene = variant % 2 == 0;
        int density = this.connectScene ? 40 : 20;
        for (int y = -R; y <= R; y++) {
            for (int z = -R; z <= R; z++) {
                for (int x = -R; x <= R; x++) {
                    if (random.nextInt(100) < density) {
                        this.level.putBlock(target.offset(x, y, z), this.sceneState(random));
                    }
                }
            }
        }
        /* the block that is broken: stone, a block of the scene's kind, or air (nothing to break) */
        int pick = random.nextInt(10);
        BlockState targetState = pick < 3 ? Blocks.STONE.defaultBlockState()
            : pick < 9 ? this.sceneState(random) : Blocks.AIR.defaultBlockState();
        this.level.putBlock(target, targetState);
        this.connectScene = false;
        int modeRoll = random.nextInt(10);
        GameType mode = modeRoll < 5 ? GameType.CREATIVE : (modeRoll < 9 ? GameType.SURVIVAL : GameType.ADVENTURE);
        String held = BREAK_ITEMS[random.nextInt(BREAK_ITEMS.length)];
        this.recordBreak(target, mode, held, false);
    }

    static final int STRUCTURE_CASES = 1400;
    static final String[] STRUCTURES = {
        "door", "plant", "bed", "fire", "tnt", "tripwire", "hive", "pot", "shulker", "ore", "heart", "egg", "note", "stone"
    };

    private static Block named(final String name) {
        Block block = BuiltInRegistries.BLOCK.getValue(Identifier.withDefaultNamespace(name));
        if (block == Blocks.AIR) throw new IllegalStateException("no block " + name);
        return block;
    }

    private BlockState anyState(final Random random, final Block... blocks) {
        List<BlockState> states = blocks[random.nextInt(blocks.length)].getStateDefinition().getPossibleStates();
        return states.get(random.nextInt(states.size()));
    }

    /** the blocks whose playerWillDestroy, destroy or attack is overridden, each as it stands in a world:
     *  both halves of a door, a double plant or a bed, fire on its fuel, and neighbours that connect */
    private void runStructureCase(final Random random, final int variant) throws Exception {
        BlockPos target = new BlockPos(CX, CY, CZ);
        for (int y = -R - 3; y <= R + 3; y++) {
            for (int z = -R - 3; z <= R + 3; z++) {
                for (int x = -R - 3; x <= R + 3; x++) {
                    this.level.putBlock(target.offset(x, y, z), Blocks.AIR.defaultBlockState());
                }
            }
        }
        this.clearEntities();
        String kind = STRUCTURES[variant % STRUCTURES.length];
        List<BlockPos> taken = new ArrayList<>();
        taken.add(target);
        boolean second = random.nextBoolean();          /* the broken block is the upper half, or the head */
        Direction facing = Direction.from2DDataValue(random.nextInt(4));
        BlockState floor = Blocks.STONE.defaultBlockState();
        BlockPos base = target;
        switch (kind) {
            case "door": {
                Block block = random.nextBoolean() ? Blocks.OAK_DOOR : Blocks.IRON_DOOR;
                BlockState lower = block.defaultBlockState()
                    .setValue(net.minecraft.world.level.block.DoorBlock.FACING, facing)
                    .setValue(net.minecraft.world.level.block.DoorBlock.OPEN, random.nextBoolean())
                    .setValue(net.minecraft.world.level.block.DoorBlock.HALF, net.minecraft.world.level.block.state.properties.DoubleBlockHalf.LOWER);
                base = second ? target.below() : target;
                this.level.putBlock(base, lower);
                this.level.putBlock(base.above(), lower.setValue(net.minecraft.world.level.block.DoorBlock.HALF,
                    net.minecraft.world.level.block.state.properties.DoubleBlockHalf.UPPER));
                taken.add(base);
                taken.add(base.above());
                break;
            }
            case "plant": {
                Block[] plants = { Blocks.TALL_GRASS, Blocks.SUNFLOWER, Blocks.ROSE_BUSH, Blocks.LARGE_FERN };
                BlockState lower = plants[random.nextInt(plants.length)].defaultBlockState()
                    .setValue(net.minecraft.world.level.block.DoublePlantBlock.HALF, net.minecraft.world.level.block.state.properties.DoubleBlockHalf.LOWER);
                base = second ? target.below() : target;
                floor = Blocks.GRASS_BLOCK.defaultBlockState();
                this.level.putBlock(base, lower);
                this.level.putBlock(base.above(), lower.setValue(net.minecraft.world.level.block.DoublePlantBlock.HALF,
                    net.minecraft.world.level.block.state.properties.DoubleBlockHalf.UPPER));
                taken.add(base);
                taken.add(base.above());
                break;
            }
            case "bed": {
                Block block = named(random.nextBoolean() ? "white_bed" : "red_bed");
                BlockState foot = block.defaultBlockState()
                    .setValue(net.minecraft.world.level.block.BedBlock.FACING, facing)
                    .setValue(net.minecraft.world.level.block.BedBlock.PART, net.minecraft.world.level.block.state.properties.BedPart.FOOT);
                BlockPos footPos = second ? target.relative(facing.getOpposite()) : target;
                this.level.putBlock(footPos, foot);
                this.level.putBlock(footPos.relative(facing), foot.setValue(net.minecraft.world.level.block.BedBlock.PART,
                    net.minecraft.world.level.block.state.properties.BedPart.HEAD));
                this.level.putBlock(footPos.below(), floor);
                this.level.putBlock(footPos.relative(facing).below(), floor);
                taken.add(footPos);
                taken.add(footPos.relative(facing));
                break;
            }
            case "fire": {
                floor = second ? Blocks.SOUL_SOIL.defaultBlockState() : Blocks.NETHERRACK.defaultBlockState();
                this.level.putBlock(target.below(), floor);
                this.level.putBlock(target, net.minecraft.world.level.block.BaseFireBlock.getState(this.level, target));
                break;
            }
            case "tnt": this.level.putBlock(target, this.anyState(random, Blocks.TNT)); break;
            case "tripwire": {
                this.level.putBlock(target, this.anyState(random, Blocks.TRIPWIRE));
                this.level.putBlock(target.relative(facing), this.anyState(random, Blocks.TRIPWIRE));
                this.level.putBlock(target.relative(facing.getOpposite()), this.anyState(random, Blocks.TRIPWIRE_HOOK));
                taken.add(target.relative(facing));
                taken.add(target.relative(facing.getOpposite()));
                break;
            }
            case "hive": this.level.putBlock(target, this.anyState(random, Blocks.BEEHIVE, Blocks.BEE_NEST)); break;
            case "pot": this.level.putBlock(target, this.anyState(random, Blocks.DECORATED_POT)); break;
            case "shulker": this.level.putBlock(target, this.anyState(random, Blocks.SHULKER_BOX, named("white_shulker_box"))); break;
            case "ore":
                this.level.putBlock(target, (second ? Blocks.REDSTONE_ORE : Blocks.DEEPSLATE_REDSTONE_ORE).defaultBlockState()
                    .setValue(net.minecraft.world.level.block.RedStoneOreBlock.LIT, random.nextInt(4) == 0));
                break;
            case "heart": this.level.putBlock(target, this.anyState(random, Blocks.CREAKING_HEART)); break;
            case "egg": this.level.putBlock(target, Blocks.DRAGON_EGG.defaultBlockState()); break;
            case "note": this.level.putBlock(target, this.anyState(random, Blocks.NOTE_BLOCK)); break;
            default: this.level.putBlock(target, Blocks.STONE.defaultBlockState()); break;
        }
        this.level.putBlock(base.below(), floor);
        taken.add(base.below());
        /* what stands around it: the connecting blocks on even variants, anything on the others */
        this.connectScene = (variant / STRUCTURES.length) % 2 == 0;
        for (int y = -1; y <= 2; y++) {
            for (int z = -2; z <= 2; z++) {
                for (int x = -2; x <= 2; x++) {
                    BlockPos pos = target.offset(x, y, z);
                    if (!taken.contains(pos) && this.level.getBlockState(pos).isAir() && random.nextInt(100) < 22) {
                        this.level.putBlock(pos, this.sceneState(random));
                    }
                }
            }
        }
        this.connectScene = false;
        int modeRoll = random.nextInt(20);
        GameType mode = modeRoll < 9 ? GameType.CREATIVE : (modeRoll < 18 ? GameType.SURVIVAL : GameType.ADVENTURE);
        String held = BREAK_ITEMS[random.nextInt(BREAK_ITEMS.length)];
        boolean attackKind = kind.equals("ore") || kind.equals("egg") || kind.equals("note");
        this.recordBreak(target, mode, held, random.nextInt(100) < (attackKind ? 50 : 12));
    }

    /** one record: MultiPlayerGameMode.destroyBlock, or BlockState.attack alone (startDestroyBlock's first step) */
    private void recordBreak(final BlockPos target, final GameType mode, final String held, final boolean attackOnly) throws Exception {
        OraclePlayer player = new OraclePlayer(this.level);
        player.setGameType(mode);
        player.getAbilities().instabuild = mode == GameType.CREATIVE;
        player.getAbilities().mayBuild = mode != GameType.ADVENTURE;
        player.setPos(target.getX() + 0.5, target.getY() + 3.0, target.getZ() + 3.5);
        player.setYRot(180.0F);
        player.setYHeadRot(180.0F);
        player.setXRot(45.0F);
        if (!held.equals("-")) {
            player.getInventory().setItem(0, new ItemStack(BuiltInRegistries.ITEM.getValue(Identifier.withDefaultNamespace(held))));
        }
        player.getInventory().setSelectedSlot(0);
        this.level.addEntity(player);

        int[] before = this.snapshot(target);
        boolean changed = false;
        String failure = null;
        StringBuilder changes = new StringBuilder("changes");
        this.level.blockUpdateHook = (pos, state) -> changes.append(' ').append(pos.getX()).append(',').append(pos.getY())
            .append(',').append(pos.getZ()).append(',').append(Block.getId(state));
        try {
            if (attackOnly) {
                this.level.getBlockState(target).attack(this.level, target, player);
            } else {
                changed = this.destroyBlock(player, mode, target);
            }
        } catch (Throwable t) {
            this.errors++;
            failure = t.toString();
        }
        this.level.blockUpdateHook = null;
        int[] after = this.snapshot(target);

        StringBuilder out = this.breaks;
        out.append(attackOnly ? "attack " : "break ").append(this.breakCases).append(' ').append(mode.getId()).append(' ')
            .append(held.equals("-") ? "-" : "minecraft:" + held).append('\n');
        out.append("target ").append(target.getX()).append(' ').append(target.getY()).append(' ').append(target.getZ()).append('\n');
        out.append("before");
        int n = 0;
        for (int y = -R; y <= R; y++) {
            for (int z = -R; z <= R; z++) {
                for (int x = -R; x <= R; x++) {
                    if (before[n] != 0) {
                        out.append(' ').append(target.getX() + x).append(',').append(target.getY() + y).append(',')
                            .append(target.getZ() + z).append(',').append(before[n]);
                    }
                    n++;
                }
            }
        }
        out.append('\n');
        out.append("result ").append(changed ? 1 : 0).append(' ').append(failure == null ? "-" : "exception").append('\n');
        out.append(changes).append('\n');
        out.append("after");
        n = 0;
        for (int y = -R; y <= R; y++) {
            for (int z = -R; z <= R; z++) {
                for (int x = -R; x <= R; x++) {
                    if (after[n] != before[n]) {
                        out.append(' ').append(target.getX() + x).append(',').append(target.getY() + y).append(',')
                            .append(target.getZ() + z).append(',').append(after[n]);
                    }
                    n++;
                }
            }
        }
        out.append('\n');
        this.breakCases++;
    }

    private void runBreaks(final Path output, final int count) throws Exception {
        this.breaks.append("mcworld 1\nkind break\nprotocol 777\n");
        this.breaks.append("# break <n> <game mode> <item in the main hand or ->: MultiPlayerGameMode.destroyBlock\n");
        this.breaks.append("# attack <n> <game mode> <item>: BlockState.attack alone, the first step of startDestroyBlock\n");
        this.breaks.append("# target <x> <y> <z>\n");
        this.breaks.append("# before/after: x,y,z,state of the cube around the target\n");
        this.breaks.append("# result <MultiPlayerGameMode.destroyBlock> <exception or ->\n");
        this.breaks.append("# changes: x,y,z,state of every block change, in the order the level makes them\n");
        Random random = new Random(0x627265616bL);
        for (int variant = 0; variant < count; variant++) {
            this.runBreakCase(random, variant);
        }
        for (int variant = 0; variant < STRUCTURE_CASES; variant++) {
            this.runStructureCase(random, variant);
        }
        Files.writeString(output, this.breaks.toString(), StandardCharsets.US_ASCII);
        System.err.println("wrote " + this.breakCases + " break cases");
    }

    private void run(final Path output, final int perItem, final String only) throws Exception {
        out.append("mcworld 1\nkind place\nprotocol 777\n");
        out.append("# case <n> <item> <count> <game mode> <sneak> <offhand>\n# player <x> <y> <z> <yaw bits> <pitch bits>\n");
        out.append("# click <x> <y> <z> <face> <hit x> <hit y> <hit z> <inside>\n# before/after: x,y,z,state of the cube around the placement position\n");
        out.append("# changes: x,y,z,state of every block change of the click, in the order the level makes them\n");
        out.append("# result <success|consume|fail|pass|try> <count left in hand> <exception or ->\n");
        List<String> deep = Arrays.asList(DEEP_ITEMS);
        List<String> extras = Arrays.asList(EXTRA_ITEMS);
        for (Item item : BuiltInRegistries.ITEM) {
            String key = BuiltInRegistries.ITEM.getKey(item).getPath();
            boolean isDeep = deep.contains(key);
            if (!(item instanceof BlockItem) && !extras.contains(key)) continue;
            if (only != null && !Arrays.asList(only.split(",")).contains(key)) continue;
            Random random = new Random(0x706c6163L * 31 + BuiltInRegistries.ITEM.getId(item));
            int count = isDeep || only != null ? perItem : (extras.contains(key) ? 6 : 1);
            for (int variant = 0; variant < count; variant++) {
                this.runCase(item, random, variant);
            }
            if (Arrays.asList(CONNECT_ITEMS).contains(key) && only == null) {
                this.connectScene = true;
                for (int variant = 0; variant < perItem; variant++) {
                    this.runCase(item, random, variant);
                }
                this.connectScene = false;
            }
        }
        Files.writeString(output, out.toString(), StandardCharsets.US_ASCII);
        System.err.println("wrote " + this.cases + " place cases, " + this.errors + " exceptions");
        if (only == null) {
            this.errors = 0;
            this.runBreaks(output.resolveSibling("break.trace"), BREAK_CASES);
            System.err.println(this.errors + " exceptions in the break cases");
        }
    }

    public static void main(final String[] args) throws Exception {
        if (args.length < 1) {
            System.err.println("usage: PlaceOracle <output.trace> [cases per item] [item,item,...]");
            System.exit(2);
        }
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        RegistryAccess.Frozen registries = loadRegistries();
        Holder<DimensionType> overworld = registries.lookupOrThrow(Registries.DIMENSION_TYPE).getOrThrow(BuiltinDimensionTypes.OVERWORLD);
        OracleLevel level = new OracleLevel(registries, overworld);
        int perItem = args.length > 1 ? Integer.parseInt(args[1]) : 40;
        new PlaceOracle(level).run(Path.of(args[0]), perItem, args.length > 2 ? args[2] : null);
        System.exit(0);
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
}
