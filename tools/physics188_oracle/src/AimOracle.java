import com.mojang.authlib.GameProfile;
import java.io.BufferedWriter;
import java.io.OutputStreamWriter;
import java.io.PrintWriter;
import java.lang.reflect.Field;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.Map;
import java.util.Random;
import java.util.UUID;
import net.minecraft.block.Block;
import net.minecraft.block.material.Material;
import net.minecraft.client.entity.EntityOtherPlayerMP;
import net.minecraft.client.entity.EntityPlayerSP;
import net.minecraft.client.network.NetHandlerPlayClient;
import net.minecraft.client.network.NetworkPlayerInfo;
import net.minecraft.entity.Entity;
import net.minecraft.entity.EntityLeashKnot;
import net.minecraft.entity.EntityList;
import net.minecraft.entity.item.EntityArmorStand;
import net.minecraft.entity.item.EntityBoat;
import net.minecraft.entity.item.EntityEnderCrystal;
import net.minecraft.entity.item.EntityFallingBlock;
import net.minecraft.entity.item.EntityItem;
import net.minecraft.entity.item.EntityItemFrame;
import net.minecraft.entity.item.EntityMinecart;
import net.minecraft.entity.item.EntityPainting;
import net.minecraft.entity.item.EntityTNTPrimed;
import net.minecraft.entity.item.EntityXPOrb;
import net.minecraft.entity.player.EntityPlayer;
import net.minecraft.entity.projectile.EntityArrow;
import net.minecraft.entity.projectile.EntityLargeFireball;
import net.minecraft.entity.projectile.EntitySmallFireball;
import net.minecraft.entity.projectile.EntitySnowball;
import net.minecraft.entity.projectile.EntityWitherSkull;
import net.minecraft.init.Blocks;
import net.minecraft.init.Items;
import net.minecraft.item.ItemStack;
import net.minecraft.network.play.server.S06PacketUpdateHealth;
import net.minecraft.network.play.server.S08PacketPlayerPosLook;
import net.minecraft.util.AxisAlignedBB;
import net.minecraft.util.BlockPos;
import net.minecraft.util.ClassInheritanceMultiMap;
import net.minecraft.util.EntitySelectors;
import net.minecraft.util.EnumFacing;
import net.minecraft.util.MovingObjectPosition;
import net.minecraft.util.Vec3;
import net.minecraft.world.WorldSettings;
import net.minecraft.world.chunk.Chunk;
import sun.misc.Unsafe;

/**
 * Rays and picks of the vanilla 1.8.8 client (Client188), written as a trace
 * tests/medium_188_aim_test.c replays:
 *
 *   AimOracle states|worlds|pick FIRST_SEED COUNT [STEP [ROUNDS]]
 *
 * One case per seed, STEP apart; ROUNDS is how long a case is. states: one registered block state per case (the seed picks it), with random
 * neighbours; worlds: long rays through random worlds; pick: the real player
 * ticks, then EntityRenderer.getMouseOver among real entities.
 *
 * Numbers are raw IEEE bits in hex. One line per record:
 *   case SEED                       a new client
 *   L cx cz loaded / W cx cz diameter
 *   F x y z state state ...         block states, going east
 *   H id id ...                     the blocks whose bounds the hashes cover
 *   R flags from(3) to(3) HIT hash  World.rayTraceBlocks; flag 1 liquid, 2 no
 *                                   box, 4 return the last uncollidable block
 *   O x y z hash minx .. maxz       Block.getSelectedBoundingBox, "-" for none
 *   T x y z                         Block.setBlockBoundsBasedOnState
 *   A hash                          the bounds of every block
 *   J x y z yaw                     the player joins
 *   gm mode / h health food / tp x y z yaw pitch flags (S08)
 *   I keys yaw pitch                one tick of input
 *   S x y z mx my mz                the player after it
 *   a yaw pitch                     Entity.setAngles ended at these angles
 *   E n {minx .. maxz}              boats, through mc188_world_set_solid_entities
 *   N n {id minx .. maxz border collides vehicle part cx cy cz order}
 *   K partial_tick HIT              EntityRenderer.getMouseOver
 * HIT is "-" for null, or: type x y z side hit(3) entity_id.
 */
public final class AimOracle {
    private static final java.io.PrintStream STDOUT = System.out;

    static { /* before any class of the game: its logger would write into the trace */
        System.setOut(System.err);
    }

    private static final List<Integer> REGISTERED = new ArrayList<Integer>();
    private static final Block[] BLOCKS = new Block[256];
    private static final long[] BOUNDS = new long[6];
    private static final Unsafe UNSAFE;

    static {
        try {
            Field unsafe = Unsafe.class.getDeclaredField("theUnsafe");
            unsafe.setAccessible(true);
            UNSAFE = (Unsafe) unsafe.get(null);
            String[] names = {"minX", "minY", "minZ", "maxX", "maxY", "maxZ"};
            for (int i = 0; i < 6; i++) {
                BOUNDS[i] = UNSAFE.objectFieldOffset(Block.class.getDeclaredField(names[i]));
            }
        } catch (Exception e) {
            throw new ExceptionInInitializerError(e);
        }
    }

    private final Random random;
    private final PrintWriter out;
    private final Client188 client;
    private final long seed;
    private int baseX, baseY, baseZ;
    private int[] hashed = new int[0];

    private AimOracle(long seed, PrintWriter out) throws Exception {
        this.seed = seed;
        this.random = new Random(seed * 0x9E3779B97F4A7C15L);
        this.out = out;
        this.client = new Client188();
        out.println("case " + seed);
        int[] far = {0, 0, 0, 0, 100, -100, 4096, -70000, 1234567, -8388608, 16777216, 29999960, -29999970};
        baseX = far[random.nextInt(far.length)] + random.nextInt(16);
        baseZ = far[random.nextInt(far.length)] + random.nextInt(16);
        int[] heights = {64, 64, 64, 5, 1, 0, 240, 250, 255, 100, 15};
        baseY = heights[random.nextInt(heights.length)];
    }

    /* ---- text ---- */

    private static String bits(double value) {
        return Long.toHexString(Double.doubleToRawLongBits(value));
    }

    private static String bits(float value) {
        return Integer.toHexString(Float.floatToRawIntBits(value));
    }

    private static String box(AxisAlignedBB b) {
        return bits(b.minX) + " " + bits(b.minY) + " " + bits(b.minZ) + " " + bits(b.maxX) + " " + bits(b.maxY) + " "
            + bits(b.maxZ);
    }

    private static long hash(long hash, Block block) {
        for (int i = 0; i < 6; i++) {
            hash = (hash ^ Double.doubleToRawLongBits(UNSAFE.getDouble(block, BOUNDS[i]))) * 0x100000001B3L;
        }
        return hash;
    }

    private String hash() {
        long hash = 0xCBF29CE484222325L;
        for (int id : hashed) {
            hash = hash(hash, BLOCKS[id]);
        }
        return Long.toHexString(hash);
    }

    private void recordAll() {
        long hash = 0xCBF29CE484222325L;
        for (Block block : BLOCKS) {
            if (block != null) {
                hash = hash(hash, block);
            }
        }
        out.println("A " + Long.toHexString(hash));
    }

    private String hit(MovingObjectPosition hit, boolean anonymous) {
        if (hit == null) {
            return "-";
        }
        BlockPos pos = hit.getBlockPos();
        int type = hit.typeOfHit.ordinal();
        return type + " " + (pos == null ? "0 0 0" : pos.getX() + " " + pos.getY() + " " + pos.getZ()) + " "
            + (hit.sideHit == null ? -1 : hit.sideHit.getIndex()) + " " + bits(hit.hitVec.xCoord) + " "
            + bits(hit.hitVec.yCoord) + " " + bits(hit.hitVec.zCoord) + " "
            + (hit.entityHit == null || anonymous ? -1 : hit.entityHit.getEntityId());
    }

    /* ---- blocks ---- */

    private boolean chance(double p) {
        return random.nextDouble() < p;
    }

    private double near(double range) {
        return (random.nextDouble() - 0.5) * 2.0 * range;
    }

    private <T> T any(List<T> list) {
        return list.get(random.nextInt(list.size()));
    }

    private void load(int blockX, int blockZ, int radius) {
        for (int cx = (blockX >> 4) - radius; cx <= (blockX >> 4) + radius; cx++) {
            for (int cz = (blockZ >> 4) - radius; cz <= (blockZ >> 4) + radius; cz++) {
                client.world.doPreChunk(cx, cz, true);
                out.println("L " + cx + " " + cz + " 1");
            }
        }
    }

    private static boolean valid(int x, int y, int z) {
        return y >= 0 && y < 256 && x >= -30000000 && x < 30000000 && z >= -30000000 && z < 30000000;
    }

    private static final String[] CONNECTING = {
        "fence", "nether_brick_fence", "spruce_fence", "fence_gate", "birch_fence_gate", "cobblestone_wall",
        "glass_pane", "iron_bars", "stained_glass_pane", "glass", "stained_glass", "barrier", "pumpkin",
        "lit_pumpkin", "melon_block", "oak_stairs", "stone_stairs", "quartz_stairs", "red_sandstone_stairs", "stone",
        "leaves", "chest", "trapped_chest", "ender_chest", "wooden_door", "iron_door", "stone_slab", "glowstone",
        "piston", "piston_head", "redstone_block", "vine", "web", "water", "lava", "fire", "ice"
    };
    private static final List<Integer> CONNECTORS = new ArrayList<Integer>();

    private static void addStates(List<Integer> list, int id) {
        for (int meta = 0; meta < 16; meta++) {
            if (Client188.state(id << 4 | meta) != null) {
                list.add(id << 4 | meta);
            }
        }
    }

    private static List<Integer> family(int id) {
        List<Integer> list = new ArrayList<Integer>();
        Class<?> type = BLOCKS[id].getClass();
        for (int other = 1; other < 256; other++) {
            if (BLOCKS[other] != null && (type == Block.class ? other == id : type.isInstance(BLOCKS[other]))) {
                addStates(list, other);
            }
        }
        return list;
    }

    private void hashBlocks(List<Integer> states) {
        List<Integer> ids = new ArrayList<Integer>();
        StringBuilder line = new StringBuilder("H");
        for (int state : states) {
            int id = state >> 4;
            if (state < 4096 && BLOCKS[id] != null && !ids.contains(id)) {
                ids.add(id);
                line.append(' ').append(id);
            }
        }
        hashed = new int[ids.size()];
        for (int i = 0; i < hashed.length; i++) {
            hashed[i] = ids.get(i);
        }
        out.println(line);
    }

    /* ---- rays ---- */

    private void ray(Vec3 from, Vec3 to, int flags) {
        MovingObjectPosition hit =
            client.world.rayTraceBlocks(from, to, (flags & 1) != 0, (flags & 2) != 0, (flags & 4) != 0);
        out.println("R " + flags + " " + bits(from.xCoord) + " " + bits(from.yCoord) + " " + bits(from.zCoord) + " "
            + bits(to.xCoord) + " " + bits(to.yCoord) + " " + bits(to.zCoord) + " " + hit(hit, false) + " " + hash());
        if (hit != null && chance(0.1)) {
            outline(hit.getBlockPos().getX(), hit.getBlockPos().getY(), hit.getBlockPos().getZ());
        }
    }

    /** RenderGlobal.drawSelectionBox without its OpenGL calls. */
    private void outline(int x, int y, int z) {
        BlockPos pos = new BlockPos(x, y, z);
        Block block = client.world.getBlockState(pos).getBlock();
        String result = "-";
        if (block.getMaterial() != Material.air && client.world.getWorldBorder().contains(pos)) {
            block.setBlockBoundsBasedOnState(client.world, pos);
            result = box(block.getSelectedBoundingBox(client.world, pos));
        }
        out.println("O " + x + " " + y + " " + z + " " + hash() + " " + result);
    }

    /** A coordinate in or around block 0, often one where the bounds lie. */
    private double coordinate(Block block, int axis) {
        switch (random.nextInt(7)) {
            case 0: return random.nextInt(17) / 16.0;
            case 1: return random.nextInt(3) / 2.0;
            case 2: {
                double edge = UNSAFE.getDouble(block, BOUNDS[axis + (chance(0.5) ? 3 : 0)]);
                return chance(0.5) ? edge : edge + near(1.0E-6);
            }
            case 3: return (float) random.nextDouble();
            default: return random.nextDouble();
        }
    }

    private Vec3 point(Block block, int x, int y, int z) {
        return new Vec3(x + coordinate(block, 0), y + coordinate(block, 1), z + coordinate(block, 2));
    }

    /** A ray that has to do with the block at a position. */
    private void rayNear(Block block, int x, int y, int z) {
        double reach = chance(0.8) ? 2.5 : 6.0;
        Vec3 from = new Vec3(x + 0.5 + near(reach), y + 0.5 + near(reach), z + 0.5 + near(reach));
        Vec3 to = point(block, x, y, z);
        switch (random.nextInt(16)) {
            case 0: from = point(block, x, y, z); break; /* inside */
            case 1: from = new Vec3(to.xCoord, to.yCoord, from.zCoord); break; /* along an axis */
            case 2: from = new Vec3(to.xCoord, from.yCoord, to.zCoord); break;
            case 3: from = new Vec3(from.xCoord, to.yCoord, to.zCoord); break;
            case 4: from = new Vec3(from.xCoord, from.yCoord, to.zCoord); break; /* in a plane */
            case 5: from = new Vec3(to.xCoord, from.yCoord, from.zCoord); break;
            case 6: from = new Vec3(to.xCoord + near(4.0E-4), from.yCoord, to.zCoord + near(4.0E-4)); break;
            case 7: from = new Vec3(to.xCoord + near(1.0E-3), to.yCoord + near(1.0E-3), to.zCoord + near(1.0E-3)); break;
            case 8: from = new Vec3(Math.rint(from.xCoord), Math.rint(from.yCoord), Math.rint(from.zCoord)); break;
            case 9: to = new Vec3(x + random.nextInt(2), y + random.nextInt(2), z + random.nextInt(2)); break;
            default: break;
        }
        double k = chance(0.3) ? 1.0 : chance(0.15) ? random.nextDouble() : 1.0 + random.nextDouble() * 2.0;
        if (k != 1.0) {
            to = new Vec3(from.xCoord + (to.xCoord - from.xCoord) * k, from.yCoord + (to.yCoord - from.yCoord) * k,
                from.zCoord + (to.zCoord - from.zCoord) * k);
        }
        if (chance(0.004)) {
            double[] odd = {Double.NaN, Double.POSITIVE_INFINITY, Double.NEGATIVE_INFINITY, 1.0E10, -1.0E10, 3.0E7, -0.0};
            double value = odd[random.nextInt(odd.length)];
            int axis = random.nextInt(6);
            from = new Vec3(axis == 0 ? value : from.xCoord, axis == 1 ? value : from.yCoord, axis == 2 ? value : from.zCoord);
            to = new Vec3(axis == 3 ? value : to.xCoord, axis == 4 ? value : to.yCoord, axis == 5 ? value : to.zCoord);
        }
        ray(from, to, chance(0.3) ? 4 : random.nextInt(8));
    }

    /* ---- every state ---- */

    private void states(int rounds) {
        int state = REGISTERED.get((int) (seed % REGISTERED.size()));
        Block block = BLOCKS[state >> 4];
        List<Integer> family = family(state >> 4);
        load(baseX, baseZ, 1);
        for (int scene = 0; scene < rounds; scene++) {
            List<Integer> used = new ArrayList<Integer>();
            used.add(state);
            double air = random.nextDouble() * 0.7;
            for (int y = baseY - 1; y <= baseY + 1; y++) {
                for (int z = baseZ - 1; z <= baseZ + 1; z++) {
                    StringBuilder line = new StringBuilder("F " + (baseX - 1) + " " + y + " " + z);
                    for (int x = baseX - 1; x <= baseX + 1; x++) {
                        int other = state;
                        if (x != baseX || y != baseY || z != baseZ) {
                            other = chance(air) ? 0 : chance(0.4) ? any(family) : chance(0.6) ? any(CONNECTORS)
                                : chance(0.05) ? random.nextInt(4200) : any(REGISTERED);
                        }
                        used.add(other);
                        line.append(' ').append(other);
                        if (valid(x, y, z)) {
                            client.setRaw(x, y, z, other);
                        }
                    }
                    if (valid(baseX, y, baseZ)) {
                        out.println(line);
                    }
                }
            }
            hashBlocks(used);
            for (int i = 0; i < 25; i++) {
                rayNear(block, baseX, baseY, baseZ);
            }
            outline(baseX, baseY, baseZ);
            if (chance(0.3)) {
                touch(baseX + random.nextInt(3) - 1, baseY + random.nextInt(3) - 1, baseZ + random.nextInt(3) - 1);
            }
            recordAll();
        }
    }

    private void touch(int x, int y, int z) {
        out.println("T " + x + " " + y + " " + z);
        client.touchBounds(x, y, z);
    }

    /* ---- random worlds ---- */

    private final List<Integer> palette = new ArrayList<Integer>();

    private void choosePalette() {
        int kinds = random.nextInt(4) == 0 ? 0 : 1 + random.nextInt(8);
        for (int i = 0; i < kinds; i++) {
            List<Integer> family = chance(0.4) ? CONNECTORS : family(any(REGISTERED) >> 4);
            for (int j = 0; j < 12; j++) {
                palette.add(any(family));
            }
        }
        if (kinds == 0) {
            for (int j = 0; j < 60; j++) {
                palette.add(any(REGISTERED));
            }
        }
        hashBlocks(palette);
    }

    private void fill(int radius, int below, int above, double density) {
        for (int y = baseY - below; y <= baseY + above; y++) {
            for (int z = baseZ - radius; z <= baseZ + radius; z++) {
                StringBuilder line = new StringBuilder("F " + (baseX - radius) + " " + y + " " + z);
                for (int x = baseX - radius; x <= baseX + radius; x++) {
                    int state = chance(density) ? any(palette) : 0;
                    line.append(' ').append(state);
                    if (valid(x, y, z)) {
                        client.setRaw(x, y, z, state);
                    }
                }
                if (y >= 0 && y < 256) {
                    out.println(line);
                }
            }
        }
    }

    private void border() {
        double x = baseX + near(8.0), z = baseZ + near(8.0), size = 2.0 + random.nextDouble() * 16.0;
        out.println("W " + bits(x) + " " + bits(z) + " " + bits(size));
        client.world.getWorldBorder().setCenter(x, z);
        client.world.getWorldBorder().setTransition(size);
    }

    private void worlds(int rounds) {
        load(baseX, baseZ, 1);
        choosePalette();
        fill(10, 10, 10, random.nextDouble() * random.nextDouble() * 0.5);
        if (chance(0.3)) {
            border();
        }
        for (int i = 0; i < rounds; i++) {
            Vec3 to = new Vec3(baseX + near(11.0), baseY + near(11.0), baseZ + near(11.0));
            double length = chance(0.6) ? random.nextDouble() * 30.0 : 60.0 + random.nextDouble() * 240.0;
            Vec3 way = new Vec3(random.nextGaussian(), random.nextGaussian(), random.nextGaussian()).normalize();
            if (chance(0.1)) {
                way = new Vec3(Math.rint(way.xCoord), Math.rint(way.yCoord), Math.rint(way.zCoord));
                to = new Vec3(Math.rint(to.xCoord), Math.rint(to.yCoord), Math.rint(to.zCoord));
            }
            Vec3 from = to.addVector(way.xCoord * length, way.yCoord * length, way.zCoord * length);
            if (chance(0.5)) { /* through the region instead of into it */
                to = to.addVector(way.xCoord * -20.0, way.yCoord * -20.0, way.zCoord * -20.0);
            }
            if (chance(0.2)) {
                Vec3 swap = from;
                from = to;
                to = swap;
            }
            ray(from, to, random.nextInt(8));
        }
        recordAll();
    }

    /* ---- picks ---- */

    private final List<Entity> entities = new ArrayList<Entity>();
    private int nextEntity = 1000000;

    @SuppressWarnings("unchecked")
    private EntityPlayer otherPlayer() throws Exception {
        GameProfile profile = new GameProfile(new UUID(random.nextLong(), random.nextLong()), "other");
        Map<UUID, NetworkPlayerInfo> infos = (Map<UUID, NetworkPlayerInfo>)
            Client188.field(NetHandlerPlayClient.class, "playerInfoMap").get(client.net);
        NetworkPlayerInfo info = new NetworkPlayerInfo(profile);
        Client188.set(NetworkPlayerInfo.class, info, "gameType",
            chance(0.3) ? WorldSettings.GameType.SPECTATOR : WorldSettings.GameType.SURVIVAL);
        infos.put(profile.getId(), info);
        return new EntityOtherPlayerMP(client.world, profile);
    }

    private static final int[] MOBS = {50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68,
        90, 91, 92, 93, 94, 95, 96, 97, 98, 99, 100, 101, 120};

    private Entity create(double x, double y, double z) throws Exception {
        net.minecraft.world.World world = client.world;
        BlockPos pos = new BlockPos(x, y, z);
        EnumFacing side = EnumFacing.getHorizontal(random.nextInt(4));
        switch (random.nextInt(22)) {
            case 0:
            case 1:
            case 2: return otherPlayer();
            case 3: return new EntityItem(world, x, y, z, new ItemStack(Items.apple));
            case 4: return new EntityXPOrb(world, x, y, z, 5);
            case 5: return new EntityArrow(world, x, y, z);
            case 6: return new EntityBoat(world, x, y, z);
            case 7: return EntityMinecart.func_180458_a(world, x, y, z,
                EntityMinecart.EnumMinecartType.byNetworkID(random.nextInt(7)));
            case 8: return new EntityItemFrame(world, pos, side);
            case 9: {
                EntityPainting painting = new EntityPainting(world, pos, side);
                EntityPainting.EnumArt[] arts = EntityPainting.EnumArt.values();
                return new EntityPainting(world, pos, side, arts[random.nextInt(arts.length)].title);
            }
            case 10: return new EntityTNTPrimed(world, x, y, z, null);
            case 11: return new EntityFallingBlock(world, x, y, z, Blocks.sand.getDefaultState());
            case 12: return new EntityEnderCrystal(world, x, y, z);
            case 13: return new EntityLargeFireball(world, x, y, z, 0.1, 0.0, 0.0);
            case 14: return chance(0.5) ? new EntitySmallFireball(world, x, y, z, 0.1, 0.0, 0.0)
                : new EntityWitherSkull(world, x, y, z, 0.1, 0.0, 0.0);
            case 15: return chance(0.5) ? new EntitySnowball(world, x, y, z) : new EntityLeashKnot(world, pos);
            case 16: {
                EntityArmorStand stand = new EntityArmorStand(world, x, y, z);
                stand.getDataWatcher().updateObject(10, (byte) random.nextInt(32)); /* 16 is a marker */
                return stand;
            }
            default: return EntityList.createEntityByID(MOBS[random.nextInt(MOBS.length)], world);
        }
    }

    private static final int[] BIG = {53, 53, 56, 56, 63}; /* giant, ghast, dragon */

    private Chunk chunkOf(Entity e) {
        return client.world.getChunkFromChunkCoords(e.chunkCoordX, e.chunkCoordZ);
    }

    /** Entities that look for a place among the blocks leave other bounds behind. */
    private void spawnAside(Vec3 eyes, Vec3 look, boolean boats) throws Exception {
        double[] saved = new double[256 * 6];
        for (int i = 0; i < saved.length; i++) {
            saved[i] = BLOCKS[i / 6] == null ? 0.0 : UNSAFE.getDouble(BLOCKS[i / 6], BOUNDS[i % 6]);
        }
        spawn(eyes, look, boats);
        for (int i = 0; i < saved.length; i++) {
            if (BLOCKS[i / 6] != null) {
                UNSAFE.putDouble(BLOCKS[i / 6], BOUNDS[i % 6], saved[i]);
            }
        }
    }

    private void spawn(Vec3 eyes, Vec3 look, boolean boats) throws Exception {
        for (int i = random.nextInt(chance(0.1) ? 30 : 7); i > 0; i--) {
            double d = chance(0.2) ? 0.0 : random.nextDouble() * (chance(0.5) ? 4.0 : 8.0);
            double spread = chance(0.7) ? 0.4 : 4.0;
            double x = eyes.xCoord + look.xCoord * d + near(spread), y = eyes.yCoord + look.yCoord * d + near(spread) - 0.5;
            double z = eyes.zCoord + look.zCoord * d + near(spread);
            Entity e;
            if (!boats && chance(0.15)) { /* wide or tall, in a chunk the search just reaches, or not */
                e = EntityList.createEntityByID(BIG[random.nextInt(BIG.length)], client.world);
                x = eyes.xCoord + near(11.0);
                y = eyes.yCoord + near(14.0);
                z = eyes.zCoord + near(11.0);
            } else {
                e = boats ? new EntityBoat(client.world, x, y, z) : create(x, y, z);
            }
            if (!(e instanceof net.minecraft.entity.EntityHanging)) {
                e.setPosition(x, y, z);
            }
            if (!client.world.getChunkFromBlockCoords(new BlockPos(e.posX, 0.0, e.posZ)).isLoaded()) {
                continue;
            }
            client.world.addEntityToWorld(nextEntity, e);
            nextEntity += 20;
            if (e.getParts() != null) { /* as handleSpawnMob numbers them */
                int id = e.getEntityId();
                for (Entity part : e.getParts()) {
                    part.setEntityId(++id);
                    part.setPosition(x + near(6.0), y + near(3.0), z + near(6.0));
                }
            }
            if (!boats && chance(0.1) && !(e instanceof net.minecraft.entity.EntityHanging)) { /* to the end of another list */
                e.setPosition(e.posX + near(3.0), e.posY + near(3.0), e.posZ + near(3.0));
                client.world.updateEntityWithOptionalForce(e, false);
            }
            if (!boats && chance(0.05)) {
                e.isDead = true;
            }
            entities.add(e);
        }
    }

    private static int placeInChunk(Chunk chunk, Entity e) {
        ClassInheritanceMultiMap<Entity> list = chunk.getEntityLists()[e.chunkCoordY];
        int i = 0;
        for (Entity other : list) {
            if (other == e) {
                return i;
            }
            i++;
        }
        throw new IllegalStateException("not in its chunk: " + e);
    }

    private static boolean collides(Entity e) {
        return EntitySelectors.NOT_SPECTATING.apply(e) && e.canBeCollidedWith();
    }

    private void recordEntities(boolean boats) {
        Collections.shuffle(entities, random);
        StringBuilder line = new StringBuilder();
        int count = 0;
        if (boats) { /* the same order as their chunks' */
            final List<Entity> sorted = new ArrayList<Entity>(entities);
            Collections.sort(sorted, new java.util.Comparator<Entity>() {
                @Override
                public int compare(Entity a, Entity b) {
                    return a.getEntityId() - b.getEntityId();
                }
            });
            for (Entity e : sorted) {
                line.append(' ').append(box(e.getEntityBoundingBox()));
                count++;
            }
            out.println("E " + count + line);
            return;
        }
        for (Entity e : entities) {
            int order = placeInChunk(chunkOf(e), e);
            Entity[] parts = e.getParts();
            for (int part = 0; part <= (parts == null ? 0 : parts.length); part++) {
                Entity p = part == 0 ? e : parts[part - 1];
                line.append(' ').append(p.getEntityId()).append(' ').append(box(p.getEntityBoundingBox())).append(' ')
                    .append(bits(p.getCollisionBorderSize())).append(' ').append(collides(p) ? 1 : 0).append(' ')
                    .append(p == client.player.ridingEntity ? 1 : 0).append(' ').append(part).append(' ')
                    .append(e.chunkCoordX).append(' ').append(e.chunkCoordY).append(' ').append(e.chunkCoordZ).append(' ')
                    .append(order);
                count++;
            }
        }
        out.println("N " + count + line);
    }

    /** Gone at once, so that the next tick is the player's alone. */
    private void despawn() {
        client.player.ridingEntity = null;
        for (Entity e : entities) {
            chunkOf(e).removeEntity(e);
            client.world.removeEntityFromWorld(e.getEntityId());
            client.world.loadedEntityList.remove(e);
            client.world.playerEntities.remove(e);
        }
        entities.clear();
    }

    private void angles(float yaw, float pitch) {
        client.player.setAngles(yaw, pitch);
        out.println("a " + bits(client.player.rotationYaw) + " " + bits(client.player.rotationPitch));
    }

    private void pick(boolean boats) {
        float partial = chance(0.25) ? 1.0F : chance(0.1) ? 0.0F : random.nextFloat();
        out.println("K " + bits(partial) + " " + hit(client.pick(partial), boats) + " " + hash());
    }

    private void picks(int rounds) throws Exception {
        EntityPlayerSP p = client.player;
        baseY = Math.max(2, Math.min(baseY, 252));
        load(baseX, baseZ, 2);
        choosePalette();
        double density = random.nextDouble() * random.nextDouble() * 0.5;
        fill(9, 1, 5, density);
        for (int z = baseZ - 9; z <= baseZ + 9; z++) { /* a floor, mostly */
            StringBuilder line = new StringBuilder("F " + (baseX - 9) + " " + (baseY - 2) + " " + z);
            for (int x = baseX - 9; x <= baseX + 9; x++) {
                line.append(" 16");
                if (valid(x, baseY - 2, z)) {
                    client.setRaw(x, baseY - 2, z, 16);
                }
            }
            out.println(line);
        }
        double x = baseX + near(4.0), y = baseY + random.nextDouble() * 4.0, z = baseZ + near(4.0);
        client.join(x, y, z);
        p.rotationYawHead = p.prevRotationYawHead = p.rotationYaw; /* Math.random() in its constructor */
        out.println("J " + bits(x) + " " + bits(y) + " " + bits(z));
        float yaw = (float) near(180.0), pitch = (float) near(60.0);
        int keys = 0;
        for (int round = 0; round < rounds; round++) {
            if (chance(0.1)) {
                WorldSettings.GameType[] types = {WorldSettings.GameType.SURVIVAL, WorldSettings.GameType.CREATIVE,
                    WorldSettings.GameType.ADVENTURE, WorldSettings.GameType.SPECTATOR};
                int mode = random.nextInt(4);
                client.setGameType(types[mode]);
                out.println("gm " + mode);
            }
            if (chance(0.01)) {
                out.println("h " + bits(0.0F) + " 20");
                client.net.handleUpdateHealth(new S06PacketUpdateHealth(0.0F, 20, 0.0F));
            }
            for (int tick = 1 + random.nextInt(3); tick > 0; tick--) {
                for (int i = 0; i < 7; i++) {
                    if (chance(0.15)) {
                        keys ^= 1 << i;
                    }
                }
                yaw = p.rotationYaw + (chance(0.5) ? (float) near(60.0) : 0.0F);
                pitch = Math.max(-90.0F, Math.min(90.0F, p.rotationPitch + (chance(0.5) ? (float) near(30.0) : 0.0F)));
                if (chance(0.01)) {
                    yaw = (float) near(100000.0);
                }
                client.keys(keys);
                p.prevRotationPitch += pitch - p.rotationPitch; /* as Entity.setAngles */
                p.rotationYaw = yaw;
                p.rotationPitch = pitch;
                out.println("I " + keys + " " + bits(yaw) + " " + bits(pitch));
                client.tick();
                client.drain();
                out.println("S " + bits(p.posX) + " " + bits(p.posY) + " " + bits(p.posZ) + " " + bits(p.motionX) + " "
                    + bits(p.motionY) + " " + bits(p.motionZ));
            }
            if (chance(0.05)) {
                double tx = baseX + near(6.0), ty = baseY + random.nextDouble() * 5.0, tz = baseZ + near(6.0);
                float tyaw = (float) near(720.0), tpitch = (float) near(90.0);
                out.println("tp " + bits(tx) + " " + bits(ty) + " " + bits(tz) + " " + bits(tyaw) + " " + bits(tpitch) + " 0");
                client.net.handlePlayerPosLook(new S08PacketPlayerPosLook(tx, ty, tz, tyaw, tpitch,
                    Collections.<S08PacketPlayerPosLook.EnumFlags>emptySet()));
                client.drain();
            }
            boolean boats = chance(0.1);
            spawnAside(p.getPositionEyes(1.0F), p.getLook(1.0F), boats);
            if (!boats && !entities.isEmpty() && chance(0.3)) {
                p.ridingEntity = any(entities);
            }
            recordEntities(boats);
            for (int i = 1 + random.nextInt(8); i > 0; i--) {
                if (chance(0.5)) {
                    angles((float) near(200.0), (float) near(200.0));
                }
                pick(boats);
                if (chance(0.1)) {
                    BlockPos at = new BlockPos(p.posX + near(4.0), p.posY + near(4.0), p.posZ + near(4.0));
                    outline(at.getX(), at.getY(), at.getZ());
                }
            }
            despawn();
            out.println(boats ? "E 0" : "N 0");
        }
        recordAll();
    }

    public static void main(String[] args) throws Exception {
        String mode = args[0];
        long first = Long.parseLong(args[1]);
        int count = Integer.parseInt(args[2]);
        int step = args.length > 3 ? Integer.parseInt(args[3]) : 1;
        int rounds = args.length > 4 ? Integer.parseInt(args[4]) : mode.equals("states") ? 12 : mode.equals("worlds") ? 500 : 25;
        PrintWriter out = new PrintWriter(new BufferedWriter(new OutputStreamWriter(STDOUT, "US-ASCII"), 1 << 16));
        new Client188();
        for (Block block : Block.blockRegistry) {
            BLOCKS[Block.getIdFromBlock(block)] = block;
        }
        for (int state = 1; state < 4096; state++) {
            if (Client188.state(state) != null) {
                REGISTERED.add(state);
            }
        }
        for (String name : CONNECTING) {
            addStates(CONNECTORS, Block.getIdFromBlock(Block.getBlockFromName(name)));
        }
        out.println("mc188aim 1");
        for (int i = 0; i < count; i++) {
            AimOracle oracle = new AimOracle(first + (long) i * step, out);
            if (mode.equals("states")) {
                oracle.states(rounds);
            } else if (mode.equals("worlds")) {
                oracle.worlds(rounds);
            } else if (mode.equals("pick")) {
                oracle.picks(rounds);
            } else {
                throw new IllegalArgumentException(mode);
            }
        }
        out.println("end");
        out.flush();
    }
}
