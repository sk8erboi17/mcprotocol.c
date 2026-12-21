import io.netty.buffer.Unpooled;
import java.io.BufferedWriter;
import java.io.OutputStreamWriter;
import java.io.PrintStream;
import java.io.PrintWriter;
import java.lang.reflect.Field;
import java.util.ArrayList;
import java.util.EnumSet;
import java.util.List;
import java.util.Random;
import net.minecraft.block.Block;
import net.minecraft.block.ITileEntityProvider;
import net.minecraft.block.state.IBlockState;
import net.minecraft.client.entity.EntityPlayerSP;
import net.minecraft.entity.Entity;
import net.minecraft.entity.player.PlayerCapabilities;
import net.minecraft.init.Blocks;
import net.minecraft.network.PacketBuffer;
import net.minecraft.network.play.server.S08PacketPlayerPosLook;
import net.minecraft.network.play.server.S12PacketEntityVelocity;
import net.minecraft.network.play.server.S23PacketBlockChange;
import net.minecraft.network.play.server.S24PacketBlockAction;
import net.minecraft.network.play.server.S39PacketPlayerAbilities;
import net.minecraft.tileentity.TileEntity;
import net.minecraft.tileentity.TileEntityPiston;
import net.minecraft.util.AxisAlignedBB;
import net.minecraft.util.BlockPos;
import net.minecraft.util.EnumFacing;
import net.minecraft.world.WorldSettings;

/**
 * Pistons played by the vanilla 1.8.8 client (Client188): S24 events, block
 * changes and chunk reloads around a player who stands in, on and beside them.
 * tests/medium_188_piston_test.c replays the trace:
 *
 *   PistonOracle FIRST_SEED COUNT TICKS [raw]
 *
 * raw also overwrites blocks as a partial S21 does, without block callbacks
 * (only a test built with the internals of api.c can replay that).
 *
 * The records of PhysicsOracle that occur here mean the same; numbers are raw
 * IEEE bits in hex. New ones:
 *   c x y z state                   S23
 *   R x y z state                   a raw write over a live chunk
 *   e x y z block data1 data2       S24
 *   M n {x y z state side extending head prev progress in_chunk valid}
 *                                   World.tickableTileEntities, the pistons
 *   X x y z {minx .. maxz}          getCollisionBoundingBox of a block 36, or
 *                                   only the position when it is null
 *   Y x y z {6 of block 36} {6 of the block it carries}
 *                                   the bounds setBlockBoundsBasedOnState sets
 *   D {x y z state}                 blocks that changed in the region
 *   H hash                          FNV-1a of the states in the region
 *   A x y z dx dy dz                the region: its low corner and its size
 */
public final class PistonOracle {
    private static final PrintStream STDOUT = System.out;

    static { /* before any class of the game: its logger would write into the trace */
        System.setOut(System.err);
    }

    private static final int SPAN = 21, HEIGHT = 14;
    private static final List<Integer> REGISTERED = new ArrayList<Integer>();
    private static final Field PROGRESS, LAST_PROGRESS, IN_WEB;
    private static final Field[] BOUNDS = new Field[6];

    static {
        try {
            PROGRESS = Client188.field(TileEntityPiston.class, "progress");
            LAST_PROGRESS = Client188.field(TileEntityPiston.class, "lastProgress");
            IN_WEB = Client188.field(Entity.class, "isInWeb");
            String[] names = {"minX", "minY", "minZ", "maxX", "maxY", "maxZ"};
            for (int i = 0; i < 6; i++) {
                BOUNDS[i] = Client188.field(Block.class, names[i]);
            }
        } catch (Exception e) {
            throw new ExceptionInInitializerError(e);
        }
    }

    private static final String[] SOLID = {"stone", "slime", "slime", "glass", "sand", "planks", "dirt", "wool",
        "gravel", "log", "ice", "redstone_ore", "tnt", "redstone_block"};
    private static final String[] SHAPED = {"oak_stairs", "stone_slab", "wooden_slab", "fence", "nether_brick_fence",
        "cobblestone_wall", "glass_pane", "iron_bars", "trapdoor", "fence_gate", "carpet", "farmland", "soul_sand",
        "cauldron", "rail", "golden_rail", "double_stone_slab", "stone_stairs", "iron_trapdoor"};
    private static final String[] BROKEN = {"yellow_flower", "tallgrass", "torch", "redstone_torch", "leaves", "web",
        "pumpkin", "melon_block", "redstone_wire", "ladder", "vine", "lever", "wooden_door", "iron_door", "bed",
        "cactus", "reeds", "waterlily", "snow_layer", "cake", "stone_button", "unpowered_repeater", "wooden_pressure_plate",
        "water", "flowing_water", "lava", "dragon_egg", "skull", "cocoa"};
    private static final String[] FIXED = {"obsidian", "chest", "bedrock", "anvil", "furnace", "ender_chest", "hopper",
        "noteblock", "mob_spawner", "beacon", "enchanting_table", "piston_head", "piston_extension", "dispenser",
        "end_portal_frame", "barrier", "jukebox", "wall_sign", "trapped_chest", "unpowered_comparator"};

    private final Random random;
    private final PrintWriter out;
    private final int ticks;
    private final boolean raw;
    private final Client188 client;
    private final int baseX, baseY, baseZ;
    private final int lowX, lowY, lowZ;
    private final char[] region = new char[SPAN * SPAN * HEIGHT];
    private final List<BlockPos> bases = new ArrayList<BlockPos>();
    private final List<int[]> queue = new ArrayList<int[]>(); /* tick x y z block data1 data2 */
    private final int wideness;
    private int tick;
    private float yaw, pitch;

    private PistonOracle(long seed, int ticks, boolean raw, PrintWriter out) throws Exception {
        this.random = new Random(seed * 0x9E3779B97F4A7C15L + 188);
        this.ticks = ticks;
        this.raw = raw;
        this.out = out;
        this.client = new Client188();
        out.println("case " + seed);
        int[] far = {0, 0, 0, 0, 8, 100, -100, 4096, -70000, 1234567, -8388608, 16777216, 29999960, -29999970};
        baseX = far[random.nextInt(far.length)] + random.nextInt(16);
        baseZ = far[random.nextInt(far.length)] + random.nextInt(16);
        int[] heights = {64, 64, 64, 64, 1, 2, 250, 246, 12, 14};
        baseY = heights[random.nextInt(heights.length)];
        wideness = 2 + random.nextInt(4);
        lowX = baseX - SPAN / 2;
        lowY = Math.max(0, Math.min(256 - HEIGHT, baseY - 4));
        lowZ = baseZ - SPAN / 2;
    }

    private static String bits(double value) {
        return Long.toHexString(Double.doubleToRawLongBits(value));
    }

    private static String bits(float value) {
        return Integer.toHexString(Float.floatToRawIntBits(value));
    }

    private boolean chance(double p) {
        return random.nextDouble() < p;
    }

    private double near(double range) {
        return (random.nextDouble() - 0.5) * 2.0 * range;
    }

    private static int id(String name) {
        return Block.getIdFromBlock(Block.getBlockFromName(name));
    }

    private static PacketBuffer buffer() {
        return new PacketBuffer(Unpooled.buffer());
    }

    /* ---- the world ---- */

    private boolean loaded(int x, int z) {
        return x >= -30000000 && x < 30000000 && z >= -30000000 && z < 30000000
            && !client.world.getChunkFromChunkCoords(x >> 4, z >> 4).isEmpty();
    }

    private void block(int x, int y, int z, int state) {
        if (y < 0 || y > 255 || !loaded(x, z)) {
            return;
        }
        client.setRaw(x, y, z, state);
        out.println("B " + x + " " + y + " " + z + " " + state);
    }

    private int state(String[] names) {
        int id = id(names[random.nextInt(names.length)]);
        int state;
        do {
            state = id << 4 | random.nextInt(16);
        } while (Client188.state(state) == null);
        return state;
    }

    private int pick() {
        double r = random.nextDouble();
        return r < 0.45 ? state(SOLID) : r < 0.7 ? state(SHAPED) : r < 0.84 ? state(BROKEN) : r < 0.93 ? state(FIXED)
            : r < 0.97 ? REGISTERED.get(random.nextInt(REGISTERED.size())) : 16;
    }

    private int slimy() {
        return chance(0.5) ? 165 << 4 : pick();
    }

    /** Two blocks in line: slime reaches the front one first and, around a bend, the one behind it, whose
     * line then meets a block that already moves (func_177255_a). */
    private void bend(BlockPos first, EnumFacing direction) {
        EnumFacing u, v;
        do {
            u = EnumFacing.getFront(random.nextInt(6));
            v = EnumFacing.getFront(random.nextInt(6));
        } while (u.getAxis() == v.getAxis() || u.getAxis() == direction.getAxis() || v.getAxis() == direction.getAxis());
        EnumFacing back = direction.getOpposite();
        BlockPos[] slime = {first, first.offset(v), first.offset(v).offset(back), first.offset(u).offset(v).offset(back)};
        for (BlockPos pos : slime) {
            block(pos.getX(), pos.getY(), pos.getZ(), 165 << 4);
        }
        BlockPos front = first.offset(u), rear = front.offset(back);
        block(front.getX(), front.getY(), front.getZ(), chance(0.7) ? state(SOLID) : pick());
        block(rear.getX(), rear.getY(), rear.getZ(), chance(0.7) ? state(SOLID) : pick());
    }

    private void piston(int x, int y, int z) {
        int block = chance(0.6) ? 29 : 33, facing = random.nextInt(6);
        EnumFacing f = EnumFacing.getFront(facing);
        boolean extended = chance(0.3);
        int length = chance(0.25) ? random.nextInt(14) : random.nextInt(5);
        boolean slime = chance(0.5);
        if (chance(0.15)) { /* slime all around, also behind the piston */
            double density = 0.2 + random.nextDouble() * 0.5;
            for (int i = 0; i < 125; i++) {
                if (chance(density)) {
                    block(x + i % 5 - 2, y + i / 5 % 5 - 2, z + i / 25 - 2, chance(0.75) ? 165 << 4 : pick());
                }
            }
            length = 0;
        } else if (chance(0.25)) { /* a crooked path of slime: its lines run into blocks that already move */
            for (int i = 0; i < 343; i++) {
                block(x + i % 7 - 3, y + i / 7 % 7 - 3, z + i / 49 - 3, 0);
            }
            BlockPos at = new BlockPos(x, y, z).offset(f, extended ? 2 : 1);
            if (chance(0.5)) {
                bend(at, extended ? f.getOpposite() : f);
            }
            for (int i = chance(0.5) ? 0 : 4 + random.nextInt(9); i > 0; i--) {
                block(at.getX(), at.getY(), at.getZ(), chance(0.8) ? 165 << 4 : chance(0.7) ? 16 : pick());
                BlockPos next;
                do {
                    next = at.offset(EnumFacing.getFront(random.nextInt(6)));
                } while (next.getX() == x && next.getY() == y && next.getZ() == z);
                at = next;
            }
            length = 0;
        }
        for (int i = extended ? 2 : 1; i <= length; i++) {
            int bx = x + f.getFrontOffsetX() * i, by = y + f.getFrontOffsetY() * i, bz = z + f.getFrontOffsetZ() * i;
            block(bx, by, bz, slime ? slimy() : pick());
            if (slime && chance(0.4)) {
                EnumFacing side = EnumFacing.getFront(random.nextInt(6));
                for (int j = 1; j <= 1 + random.nextInt(3); j++) {
                    block(bx + side.getFrontOffsetX() * j, by + side.getFrontOffsetY() * j,
                        bz + side.getFrontOffsetZ() * j, slimy());
                }
            }
        }
        if (extended && chance(0.95)) {
            block(x + f.getFrontOffsetX(), y + f.getFrontOffsetY(), z + f.getFrontOffsetZ(),
                34 << 4 | facing | (block == 29 ? 8 : 0));
        }
        block(x, y, z, block << 4 | facing | (extended ? 8 : 0));
        bases.add(new BlockPos(x, y, z));
    }

    private void buildWorld() {
        boolean holes = chance(0.15);
        for (int cx = (baseX >> 4) - 2; cx <= (baseX >> 4) + 2; cx++) {
            for (int cz = (baseZ >> 4) - 2; cz <= (baseZ >> 4) + 2; cz++) {
                boolean load = !holes || chance(0.7);
                if (load) {
                    client.world.doPreChunk(cx, cz, true);
                }
                out.println("L " + cx + " " + cz + " " + (load ? 1 : 0));
            }
        }
        if (chance(0.08)) {
            border();
        }
        int floor = chance(0.8) ? 16 : pick();
        double density = chance(0.4) ? 0.0 : random.nextDouble() * random.nextDouble() * 0.6;
        for (int x = baseX - 9; x <= baseX + 9; x++) {
            for (int z = baseZ - 9; z <= baseZ + 9; z++) {
                block(x, baseY - 1, z, floor);
                for (int y = baseY; y < baseY + 5; y++) {
                    if (chance(density)) {
                        block(x, y, z, pick());
                    }
                }
            }
        }
        for (int i = 1 + random.nextInt(10); i >= 0; i--) {
            piston(baseX + random.nextInt(2 * wideness + 1) - wideness, baseY - 1 + random.nextInt(5),
                baseZ + random.nextInt(2 * wideness + 1) - wideness);
        }
    }

    private void border() {
        double x = baseX + near(6.0), z = baseZ + near(6.0), size = chance(0.4) ? 6.0E7 : 3.0 + random.nextDouble() * 14.0;
        out.println("W " + bits(x) + " " + bits(z) + " " + bits(size));
        client.world.getWorldBorder().setCenter(x, z);
        client.world.getWorldBorder().setTransition(size);
    }

    /* ---- events ---- */

    private BlockPos somewhere() {
        return new BlockPos(baseX + random.nextInt(2 * wideness + 5) - wideness - 2,
            Math.max(0, Math.min(255, baseY + random.nextInt(8) - 2)),
            baseZ + random.nextInt(2 * wideness + 5) - wideness - 2);
    }

    /** A moving block, or null. */
    private BlockPos moving() {
        List<BlockPos> found = new ArrayList<BlockPos>();
        for (TileEntity t : client.world.tickableTileEntities) {
            if (t instanceof TileEntityPiston && t.hasWorldObj()) {
                found.add(t.getPos());
            }
        }
        return found.isEmpty() ? null : found.get(random.nextInt(found.size()));
    }

    private void send(int x, int y, int z, int block, int data1, int data2) throws Exception {
        out.println("e " + x + " " + y + " " + z + " " + block + " " + data1 + " " + data2);
        PacketBuffer data = buffer();
        data.writeBlockPos(new BlockPos(x, y, z));
        data.writeByte(data1);
        data.writeByte(data2);
        data.writeVarIntToBuffer(block);
        S24PacketBlockAction packet = new S24PacketBlockAction();
        packet.readPacketData(data);
        try {
            client.net.handleBlockAction(packet);
        } catch (IllegalArgumentException e) {
            /* Util.runTask logs it and the client goes on */
        }
    }

    private void blockEvent() throws Exception {
        BlockPos pos = bases.isEmpty() || chance(0.03) ? somewhere() : bases.get(random.nextInt(bases.size()));
        if (chance(0.08) && moving() != null) {
            pos = moving();
        }
        int state = client.getRaw(pos.getX(), pos.getY(), pos.getZ());
        int block = state >> 4, facing = state & 7;
        if (block != 29 && block != 33 || chance(0.04)) {
            block = chance(0.5) ? 29 : 33;
        }
        if (chance(0.02)) {
            int[] others = {25, 54, 130, 52, 138, 149, 1, 0, 36, 4000, 4096 + 29, 4096 + 33};
            block = others[random.nextInt(others.length)];
        }
        int type = (state & 8) != 0 ? 1 : 0;
        if (chance(0.1)) {
            type = random.nextInt(chance(0.1) ? 256 : 2);
        }
        int data2 = chance(0.9) ? facing : chance(0.5) ? facing | 8 : random.nextInt(256);
        send(pos.getX(), pos.getY(), pos.getZ(), block, type, data2);
        /* what a clock or a flying machine goes on with */
        int later = tick;
        while (chance(0.6)) {
            type ^= 1;
            later += chance(0.2) ? 0 : 1 + random.nextInt(4);
            queue.add(new int[] {later, pos.getX(), pos.getY(), pos.getZ(), block, type, data2});
        }
    }

    private void change() throws Exception {
        BlockPos pos = chance(0.4) && moving() != null ? moving() : somewhere();
        if (chance(0.3)) {
            pos = pos.offset(EnumFacing.getFront(random.nextInt(6)));
        }
        if (pos.getY() < 0 || pos.getY() > 255 || !loaded(pos.getX(), pos.getZ())) {
            return;
        }
        int old = client.getRaw(pos.getX(), pos.getY(), pos.getZ());
        int state = chance(0.3) ? 0 : chance(0.3) ? 36 << 4 | random.nextInt(6) : chance(0.2)
            ? (chance(0.5) ? 29 : 33) << 4 | random.nextInt(6) : pick();
        if (raw && chance(0.4) && (old >> 4 == 36 || !(Client188.state(old).getBlock() instanceof ITileEntityProvider))) {
            out.println("R " + pos.getX() + " " + pos.getY() + " " + pos.getZ() + " " + state);
            client.setRaw(pos.getX(), pos.getY(), pos.getZ(), state);
            return;
        }
        out.println("c " + pos.getX() + " " + pos.getY() + " " + pos.getZ() + " " + state);
        PacketBuffer data = buffer();
        data.writeBlockPos(pos);
        data.writeVarIntToBuffer(state);
        S23PacketBlockChange packet = new S23PacketBlockChange();
        packet.readPacketData(data);
        client.net.handleBlockChange(packet);
    }

    private void chunk() {
        int cx = baseX >> 4, cz = baseZ >> 4;
        if (chance(0.5)) {
            cx += random.nextInt(3) - 1;
            cz += random.nextInt(3) - 1;
        }
        boolean load = chance(0.5);
        for (int i = chance(0.6) ? 2 : 1; i > 0; i--, load = true) {
            client.world.doPreChunk(cx, cz, load);
            out.println("L " + cx + " " + cz + " " + (load ? 1 : 0));
        }
        if (!loaded(cx << 4, cz << 4)) {
            return;
        }
        for (int i = 0; i < 256; i++) {
            block(cx << 4 | i & 15, baseY - 1, cz << 4 | i >> 4, 16);
        }
        for (int i = random.nextInt(6); i > 0; i--) {
            int x = cx << 4 | random.nextInt(16), y = baseY + random.nextInt(4), z = cz << 4 | random.nextInt(16);
            int block = chance(0.6) ? 29 : 33, facing = random.nextInt(6);
            block(x, y, z, block << 4 | facing);
            bases.add(new BlockPos(x, y, z));
        }
        for (int i = random.nextInt(60); i > 0; i--) {
            block(cx << 4 | random.nextInt(16), baseY + random.nextInt(4), cz << 4 | random.nextInt(16), slimy());
        }
    }

    private double[] besidePiston() {
        BlockPos pos = bases.isEmpty() || chance(0.2) ? somewhere() : bases.get(random.nextInt(bases.size()));
        int state = client.getRaw(pos.getX(), pos.getY(), pos.getZ());
        EnumFacing f = EnumFacing.getFront(chance(0.7) ? (state & 7) % 6 : random.nextInt(6));
        pos = pos.offset(f, random.nextInt(4));
        double y = chance(0.5) ? pos.getY() : pos.getY() + near(2.0);
        return new double[] {pos.getX() + 0.5 + (chance(0.4) ? 0.0 : near(0.8)), Math.max(y, -3.0),
            pos.getZ() + 0.5 + (chance(0.4) ? 0.0 : near(0.8))};
    }

    private void playerEvent() throws Exception {
        switch (random.nextInt(8)) {
            case 0:
            case 1: {
                double[] to = besidePiston();
                yaw = (float) near(180.0);
                pitch = (float) near(90.0);
                out.println("tp " + bits(to[0]) + " " + bits(to[1]) + " " + bits(to[2]) + " " + bits(yaw) + " "
                    + bits(pitch) + " 0");
                client.net.handlePlayerPosLook(new S08PacketPlayerPosLook(to[0], to[1], to[2], yaw, pitch,
                    EnumSet.noneOf(S08PacketPlayerPosLook.EnumFlags.class)));
                break;
            }
            case 2: {
                short x = (short) (near(1.0) * 12000), y = (short) (near(1.0) * 8000), z = (short) (near(1.0) * 12000);
                out.println("v " + x + " " + y + " " + z);
                PacketBuffer data = buffer();
                data.writeVarIntToBuffer(Client188.PLAYER_ID);
                data.writeShort(x);
                data.writeShort(y);
                data.writeShort(z);
                S12PacketEntityVelocity packet = new S12PacketEntityVelocity();
                packet.readPacketData(data);
                client.net.handleEntityVelocity(packet);
                break;
            }
            case 3: {
                int flags = chance(0.5) ? 0 : 4 | (chance(0.6) ? 2 : 0);
                out.println("ab " + flags + " " + bits(0.05F) + " " + bits(0.1F));
                PlayerCapabilities c = new PlayerCapabilities();
                c.isFlying = (flags & 2) != 0;
                c.allowFlying = (flags & 4) != 0;
                c.setFlySpeed(0.05F);
                c.setPlayerWalkSpeed(0.1F);
                client.net.handlePlayerAbilities(new S39PacketPlayerAbilities(c));
                break;
            }
            case 4: {
                boolean on = chance(0.3);
                out.println("sp " + (on ? 1 : 0));
                client.setGameType(on ? WorldSettings.GameType.SPECTATOR : WorldSettings.GameType.SURVIVAL);
                break;
            }
            case 5: {
                if (chance(0.5)) {
                    border();
                } else {
                    chunk();
                }
                break;
            }
            default: {
                for (int i = random.nextInt(8); i >= 0; i--) {
                    BlockPos pos = chance(0.5) && moving() != null ? moving() : somewhere();
                    out.println("T " + pos.getX() + " " + pos.getY() + " " + pos.getZ());
                    client.touchBounds(pos.getX(), pos.getY(), pos.getZ());
                }
                break;
            }
        }
    }

    /* ---- records ---- */

    private void recordPlayer() throws Exception {
        EntityPlayerSP p = client.player;
        int flags = (p.onGround ? 1 : 0) | (p.isSprinting() ? 2 : 0) | (p.isSneaking() ? 4 : 0)
            | (p.capabilities.isFlying ? 8 : 0) | (p.isCollidedHorizontally ? 16 : 0)
            | (p.isCollidedVertically ? 32 : 0) | (p.isInWater() ? 64 : 0) | (IN_WEB.getBoolean(p) ? 128 : 0);
        out.println("S " + bits(p.posX) + " " + bits(p.posY) + " " + bits(p.posZ) + " " + bits(p.motionX) + " "
            + bits(p.motionY) + " " + bits(p.motionZ) + " " + bits(p.rotationYaw) + " " + bits(p.rotationPitch) + " "
            + bits(p.fallDistance) + " " + flags + " " + box(p.getEntityBoundingBox()));
        StringBuilder line = new StringBuilder("P");
        for (String packet : client.drain()) {
            line.append(' ').append(packet);
        }
        out.println(line);
    }

    private static String box(AxisAlignedBB b) {
        return bits(b.minX) + " " + bits(b.minY) + " " + bits(b.minZ) + " " + bits(b.maxX) + " " + bits(b.maxY) + " "
            + bits(b.maxZ);
    }

    /** World.getTileEntity without its side effect: that one creates what a block should have. */
    private TileEntity mapped(BlockPos pos) {
        TileEntity te = client.world.getChunkFromBlockCoords(pos).getTileEntityMap().get(pos);
        return te == null || te.isInvalid() ? null : te;
    }

    private int recordMoving() throws Exception {
        StringBuilder line = new StringBuilder();
        int count = 0;
        for (TileEntity te : client.world.tickableTileEntities) {
            if (!(te instanceof TileEntityPiston) || !te.hasWorldObj()) {
                continue; /* one put in an unloaded chunk has no world */
            }
            TileEntityPiston t = (TileEntityPiston) te;
            BlockPos pos = t.getPos();
            count++;
            line.append(' ').append(pos.getX()).append(' ').append(pos.getY()).append(' ').append(pos.getZ())
                .append(' ').append(raw(t.getPistonState())).append(' ').append(t.getFacing().getIndex())
                .append(' ').append(t.isExtending() ? 1 : 0).append(' ').append(t.shouldPistonHeadBeRendered() ? 1 : 0)
                .append(' ').append(bits(LAST_PROGRESS.getFloat(t))).append(' ').append(bits(PROGRESS.getFloat(t)))
                .append(' ').append(mapped(pos) == t ? 1 : 0).append(' ').append(t.isInvalid() ? 0 : 1);
        }
        out.println("M " + count + line);
        return count;
    }

    private static int raw(IBlockState state) {
        return Block.getIdFromBlock(state.getBlock()) << 4 | state.getBlock().getMetaFromState(state);
    }

    private static double[] bounds(Block block) throws Exception {
        double[] bounds = new double[6];
        for (int i = 0; i < 6; i++) {
            bounds[i] = BOUNDS[i].getDouble(block);
        }
        return bounds;
    }

    private static void restore(Block block, double[] bounds) throws Exception {
        for (int i = 0; i < 6; i++) {
            BOUNDS[i].setDouble(block, bounds[i]);
        }
    }

    /** What a block 36 answers; the shared bounds stay as they were. */
    private void recordBoxes(BlockPos pos) throws Exception {
        TileEntity te = mapped(pos);
        Block carried = te instanceof TileEntityPiston ? ((TileEntityPiston) te).getPistonState().getBlock() : Blocks.stone;
        double[] before = bounds(carried), own = bounds(Blocks.piston_extension);
        AxisAlignedBB b = Blocks.piston_extension.getCollisionBoundingBox(client.world, pos, client.world.getBlockState(pos));
        out.println("X " + pos.getX() + " " + pos.getY() + " " + pos.getZ() + (b == null ? "" : " " + box(b)));
        restore(carried, before);
        Blocks.piston_extension.setBlockBoundsBasedOnState(client.world, pos);
        StringBuilder line = new StringBuilder("Y " + pos.getX() + " " + pos.getY() + " " + pos.getZ());
        for (double[] values : new double[][] {bounds(Blocks.piston_extension), bounds(carried)}) {
            for (double value : values) {
                line.append(' ').append(bits(value));
            }
        }
        out.println(line);
        restore(carried, before);
        restore(Blocks.piston_extension, own);
    }

    private void recordRegion(boolean first) throws Exception {
        StringBuilder changes = new StringBuilder("D");
        long hash = 0xcbf29ce484222325L;
        bases.clear();
        List<BlockPos> moving = new ArrayList<BlockPos>();
        int i = 0;
        BlockPos.MutableBlockPos pos = new BlockPos.MutableBlockPos();
        for (int y = lowY; y < lowY + HEIGHT; y++) {
            for (int z = lowZ; z < lowZ + SPAN; z++) {
                for (int x = lowX; x < lowX + SPAN; x++, i++) {
                    int state = Block.BLOCK_STATE_IDS.get(client.world.getBlockState(pos.set(x, y, z)));
                    hash = (hash ^ state) * 0x100000001b3L;
                    if (state != region[i]) {
                        region[i] = (char) state;
                        if (!first) {
                            changes.append(' ').append(x).append(' ').append(y).append(' ').append(z).append(' ').append(state);
                        }
                    }
                    if (state >> 4 == 29 || state >> 4 == 33) {
                        bases.add(new BlockPos(x, y, z));
                    } else if (state >> 4 == 36) {
                        moving.add(new BlockPos(x, y, z));
                    }
                }
            }
        }
        out.println(changes);
        out.println("H " + Long.toHexString(hash));
        for (BlockPos p : moving) {
            recordBoxes(p);
        }
    }

    private void run() throws Exception {
        out.println("A " + lowX + " " + lowY + " " + lowZ + " " + SPAN + " " + HEIGHT + " " + SPAN);
        buildWorld();
        double[] at = besidePiston();
        client.join(at[0], at[1], at[2]);
        out.println("J " + bits(at[0]) + " " + bits(at[1]) + " " + bits(at[2]));
        recordRegion(true);
        yaw = (float) near(180.0);
        boolean still = chance(0.35);
        double events = 0.04 + random.nextDouble() * 0.4;
        double changes = chance(0.5) ? 0.0 : random.nextDouble() * 0.15;
        double others = chance(0.3) ? 0.0 : random.nextDouble() * 0.08;
        int keys = 0, active = 0;
        for (tick = 0; tick < ticks; tick++) {
            boolean busy = active > 0;
            for (int i = 0; i < queue.size(); i++) {
                int[] e = queue.get(i);
                if (e[0] <= tick) {
                    queue.remove(i--);
                    send(e[1], e[2], e[3], e[4], e[5], e[6]);
                    busy = true;
                }
            }
            while (chance(events)) {
                blockEvent();
                busy = true;
            }
            while (chance(changes)) {
                change();
                busy = true;
            }
            if (chance(others)) {
                playerEvent();
                busy = true;
            }
            if (busy && chance(0.3)) { /* between the packets and the tick */
                recordMoving();
                recordRegion(false);
            }
            if (!still) {
                for (int i = 0; i < 7; i++) {
                    if (chance(i == 4 ? 0.2 : i == 5 ? 0.06 : 0.1)) {
                        keys ^= 1 << i;
                    }
                }
                if (chance(0.5)) {
                    yaw += (float) (random.nextGaussian() * 20.0);
                }
            }
            client.keys(keys);
            client.player.rotationYaw = yaw;
            client.player.rotationPitch = pitch;
            out.println("I " + keys + " " + bits(yaw) + " " + bits(pitch) + " 0");
            client.tick();
            recordPlayer();
            if (busy) {
                active = recordMoving();
                recordRegion(false);
            }
        }
    }

    public static void main(String[] args) throws Exception {
        long first = Long.parseLong(args[0]);
        int count = Integer.parseInt(args[1]);
        int ticks = Integer.parseInt(args[2]);
        boolean raw = args.length > 3 && args[3].equals("raw");
        PrintWriter out = new PrintWriter(new BufferedWriter(new OutputStreamWriter(STDOUT, "US-ASCII"), 1 << 16));
        new Client188();
        for (int state = 1; state < 4096; state++) {
            if (Client188.state(state) != null) {
                REGISTERED.add(state);
            }
        }
        out.println("mc188piston 1");
        for (long seed = first; seed < first + count; seed++) {
            new PistonOracle(seed, ticks, raw, out).run();
        }
        out.println("end");
        out.flush();
    }
}
