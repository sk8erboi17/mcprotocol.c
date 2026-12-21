import com.google.common.collect.Lists;
import io.netty.buffer.Unpooled;
import java.io.BufferedWriter;
import java.io.OutputStreamWriter;
import java.io.PrintWriter;
import java.lang.reflect.Field;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Map;
import java.util.Random;
import java.util.TreeMap;
import java.util.UUID;
import net.minecraft.block.Block;
import net.minecraft.block.BlockAnvil;
import net.minecraft.block.BlockChest;
import net.minecraft.block.BlockEndPortal;
import net.minecraft.block.BlockEnderChest;
import net.minecraft.block.BlockPistonExtension;
import net.minecraft.block.BlockStairs;
import net.minecraft.client.entity.EntityOtherPlayerMP;
import net.minecraft.client.entity.EntityPlayerSP;
import net.minecraft.entity.DataWatcher;
import net.minecraft.entity.Entity;
import net.minecraft.entity.EntityHanging;
import net.minecraft.entity.EntityLivingBase;
import net.minecraft.entity.boss.EntityDragon;
import net.minecraft.entity.boss.EntityWither;
import net.minecraft.entity.effect.EntityLightningBolt;
import net.minecraft.entity.item.EntityEnderCrystal;
import net.minecraft.entity.item.EntityFireworkRocket;
import net.minecraft.entity.item.EntityMinecartTNT;
import net.minecraft.entity.item.EntityTNTPrimed;
import net.minecraft.entity.monster.EntityCreeper;
import net.minecraft.entity.monster.EntityGuardian;
import net.minecraft.entity.monster.EntityIronGolem;
import net.minecraft.entity.monster.EntitySlime;
import net.minecraft.entity.passive.EntityChicken;
import net.minecraft.entity.passive.EntityHorse;
import net.minecraft.entity.passive.EntityRabbit;
import net.minecraft.entity.passive.EntitySheep;
import net.minecraft.entity.passive.EntitySquid;
import net.minecraft.entity.passive.EntityWolf;
import net.minecraft.entity.player.EntityPlayer;
import net.minecraft.entity.projectile.EntityFishHook;
import net.minecraft.init.Blocks;
import net.minecraft.init.Items;
import net.minecraft.item.Item;
import net.minecraft.item.ItemStack;
import net.minecraft.network.EnumConnectionState;
import net.minecraft.network.EnumPacketDirection;
import net.minecraft.network.Packet;
import net.minecraft.network.PacketBuffer;
import net.minecraft.network.play.client.C0BPacketEntityAction;
import net.minecraft.network.play.server.S06PacketUpdateHealth;
import net.minecraft.network.play.server.S08PacketPlayerPosLook;
import net.minecraft.tileentity.TileEntity;
import net.minecraft.tileentity.TileEntityPiston;
import net.minecraft.util.AxisAlignedBB;
import net.minecraft.util.BlockPos;
import net.minecraft.util.EnumFacing;
import net.minecraft.util.MovingObjectPosition;
import net.minecraft.util.ReportedException;
import net.minecraft.util.Rotations;
import net.minecraft.world.WorldSettings;
import net.minecraft.world.chunk.Chunk;

/**
 * Entities, riding and beds of the vanilla 1.8.8 client: random clientbound
 * packets go through the real NetHandlerPlayClient of Client188, and every
 * entity is recorded after every tick. tests/medium_188_entity_test.c replays
 * the trace:
 *
 *   EntityOracle FIRST_SEED COUNT TICKS
 *
 * Numbers are raw IEEE bits in hex. One line per record:
 *   case SEED                    a new client
 *   L cx cz loaded               chunk loading
 *   B x y z state                block state (id << 4 | meta)
 *   J x y z                      the player joins at a position
 *   A seed                       restarts every random number generator
 *   N id:hex                     a clientbound packet
 *   tp x y z yaw pitch flags     S08
 *   h health food                S06
 *   ab flags / sp on             flying and allowed to / spectator
 *   lb                           the "Leave Bed" button
 *   I keys yaw pitch using       one tick of input
 *   S ...                        the player after it, as in PhysicsOracle
 *   R vehicle bar power sleeping ticks x y z   what it rides or sleeps in
 *   P id:hex ...                 the packets sent since the last P
 *   X count                      then one e line per entity, in list order
 *   m id {index type value}...   the metadata and equipment of one entity
 *   Q box ids...                 World.getEntitiesWithinAABBExcludingEntity
 *   G x y z states...            blocks at the end
 */
public final class EntityOracle {
    /** The trace. log4j, which the classes below start, writes to the System.out it finds. */
    private static final java.io.PrintStream STDOUT = System.out;

    static {
        System.setOut(System.err);
    }

    private final Random random;
    private final PrintWriter out;
    private final int ticks;
    private final Client188 client;
    private final int baseX, baseY, baseZ;
    private final int theme;
    /** Where it can rain, or -1: the plains no packet named. */
    private final int biome;
    private final Map<Entity, long[]> born = new IdentityHashMap<Entity, long[]>();
    private final Map<Entity, UUID> uuids = new IdentityHashMap<Entity, UUID>();
    private final Map<Entity, String> titles = new IdentityHashMap<Entity, String>();
    private final List<Integer> ids = new ArrayList<Integer>();
    private final List<UUID> listed = new ArrayList<UUID>();
    private int nextId = 100;
    private int nextGhost = 0x40000000;

    private static final Field RANDOM, NEXT_ID, BOAT_EMPTY, SLEEP_TIMER, IN_WEB, BOLT_STATE, BOLT_TIME;
    private static final Field SQUID_SPEED;
    private static final Field[] CHICKEN, SLIME, CREEPER, WOLF, HORSE, SQUID, GUARDIAN, WITHER, SHEEP, GOLEM, RABBIT;
    private static final Random MATH;
    private static final Map<String, Integer> THROWN = new TreeMap<String, Integer>();

    static {
        try {
            RANDOM = Client188.field(Entity.class, "rand");
            NEXT_ID = Client188.field(Entity.class, "nextEntityID");
            BOAT_EMPTY = Client188.field(net.minecraft.entity.item.EntityBoat.class, "isBoatEmpty");
            SLEEP_TIMER = Client188.field(EntityPlayer.class, "sleepTimer");
            IN_WEB = Client188.field(Entity.class, "isInWeb");
            BOLT_STATE = Client188.field(EntityLightningBolt.class, "lightningState");
            BOLT_TIME = Client188.field(EntityLightningBolt.class, "boltLivingTime");
            SQUID_SPEED = Client188.field(EntitySquid.class, "rotationVelocity");
            CHICKEN = fields(EntityChicken.class, "field_70888_h", "field_70884_g", "wingRotation", "destPos");
            SLIME = fields(EntitySlime.class, "prevSquishFactor", "squishFactor");
            CREEPER = fields(EntityCreeper.class, "lastActiveTime", "timeSinceIgnited");
            WOLF = fields(EntityWolf.class, "headRotationCourseOld", "prevTimeWolfIsShaking", "headRotationCourse",
                "timeWolfIsShaking", "isWet");
            HORSE = fields(EntityHorse.class, "prevHeadLean", "prevRearingAmount", "prevMouthOpenness", "headLean",
                "rearingAmount", "mouthOpenness", "field_110278_bp");
            SQUID = fields(EntitySquid.class, "prevSquidPitch", "prevSquidYaw", "prevSquidRotation", "lastTentacleAngle",
                "squidPitch", "squidYaw", "squidRotation", "tentacleAngle");
            GUARDIAN = fields(EntityGuardian.class, "field_175484_c", "field_175486_bm", "field_175482_b", "field_175485_bl",
                "field_175479_bo", "targetedEntity");
            WITHER = fields(EntityWither.class, "field_82217_f", "field_82218_g", "field_82220_d", "field_82221_e");
            SHEEP = fields(EntitySheep.class, "sheepTimer");
            GOLEM = fields(EntityIronGolem.class, "attackTimer", "holdRoseTick");
            RABBIT = fields(EntityRabbit.class, "field_175540_bm", "field_175535_bn");
            Math.random();
            MATH = (Random) Client188.field(Class.forName("java.lang.Math$RandomNumberGeneratorHolder"),
                "randomNumberGenerator").get(null);
        } catch (Exception e) {
            throw new ExceptionInInitializerError(e);
        }
    }

    private EntityOracle(long seed, int ticks, PrintWriter out) throws Exception {
        this.random = new Random(seed * 0x9E3779B97F4A7C15L ^ 0x5DEECE66DL);
        this.ticks = ticks;
        this.out = out;
        Client188.dimension = random.nextInt(8) == 0 ? 1 : 0;
        this.client = new Client188();
        this.theme = random.nextInt(10);
        this.pistons = chance(0.25);
        this.oriented = pistons || chance(0.15);
        out.println("case " + seed);
        int[] far = {0, 0, 0, 0, 100, -100, 4096, -70000, 1234567, -8388608};
        baseX = far[random.nextInt(far.length)];
        baseZ = far[random.nextInt(far.length)];
        int[] heights = {64, 64, 64, 64, 5, 1, 240, 250, 93, 15}; /* about 94 the rain of the hills turns to snow */
        baseY = heights[random.nextInt(heights.length)];
        int[] biomes = {1, 1, 4, 3, 3, 5, 5, 32, 34, 2, 12, 30, 9, 14};
        this.biome = chance(0.4) ? biomes[random.nextInt(biomes.length)] : -1;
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

    /* ---- world ---- */

    private static final List<Integer> REGISTERED = new ArrayList<Integer>();
    private final List<Integer> palette = new ArrayList<Integer>();

    private void add(String... names) {
        for (String name : names) {
            int id = id(name);
            for (int meta = 0; meta < 16; meta++) {
                if (REGISTERED.contains(id << 4 | meta)) {
                    palette.add(id << 4 | meta);
                }
            }
        }
    }

    /**
     * Anvils and chests collide with the bounds that a ray left on their type,
     * and stairs, end portals and piston heads push items out according to them.
     * The trace has no record of the rays, so a world has these blocks or
     * projectiles.
     */
    private final boolean oriented;

    /** A world with pistons that S24 moves: they push whatever stands there. */
    private final boolean pistons;
    private final List<BlockPos> engines = new ArrayList<BlockPos>();
    private static int pushes, pushed, launched;

    private void engine() {
        BlockPos at = new BlockPos(baseX + random.nextInt(11) - 5, baseY - 1 + random.nextInt(4), baseZ + random.nextInt(11) - 5);
        EnumFacing f = EnumFacing.getFront(chance(0.4) ? 1 : random.nextInt(6));
        int length = random.nextInt(5);
        for (int i = 1; i <= 3; i++) {
            BlockPos p = at.offset(f, i);
            block(p.getX(), p.getY(), p.getZ(), i > length ? 0 : chance(0.5) ? id("slime") << 4 : chance(0.7) ? 16 : pick());
        }
        block(at.getX(), at.getY(), at.getZ(), (chance(0.6) ? 29 : 33) << 4 | f.getIndex());
        engines.add(at);
    }

    private void pistonEvent() throws Exception {
        BlockPos at = engines.get(random.nextInt(engines.size()));
        int state = client.getRaw(at.getX(), at.getY(), at.getZ());
        EnumFacing f = EnumFacing.getFront((state & 7) % 6);
        if (state >> 4 != 29 && state >> 4 != 33) {
            if (chance(0.3)) {
                engine();
            }
            return;
        }
        if (chance(0.5)) { /* somebody stands before it */
            PacketBuffer data = buffer();
            BlockPos to = at.offset(f, 1 + random.nextInt(3));
            data.writeVarIntToBuffer(anyId());
            data.writeInt((int) Math.floor((to.getX() + random.nextDouble()) * 32.0));
            data.writeInt((int) Math.floor((to.getY() + (chance(0.5) ? 0.0 : near(1.0))) * 32.0));
            data.writeInt((int) Math.floor((to.getZ() + random.nextDouble()) * 32.0));
            data.writeByte(random.nextInt(256));
            data.writeByte(random.nextInt(256));
            data.writeBoolean(chance(0.5));
            send(0x18, data);
        }
        PacketBuffer data = buffer();
        data.writeBlockPos(at);
        data.writeByte((state & 8) != 0 ? 1 : 0);
        data.writeByte(f.getIndex());
        data.writeVarIntToBuffer(state >> 4);
        send(0x24, data);
        pushes++;
    }

    /** How much of the pushing the cases reach, told on stderr. */
    private void countPushed() {
        for (TileEntity t : client.world.tickableTileEntities) {
            if (!(t instanceof TileEntityPiston) || !t.hasWorldObj() || t.isInvalid()) {
                continue;
            }
            TileEntityPiston p = (TileEntityPiston) t;
            BlockPos at = p.getPos(); /* not the box of the block: asking for it can change the bounds of its type */
            AxisAlignedBB box = new AxisAlignedBB(at.getX(), at.getY(), at.getZ(), at.getX() + 1, at.getY() + 1, at.getZ() + 1);
            int there = client.world.getEntitiesWithinAABBExcludingEntity(client.player, box).size();
            if (p.getPistonState().getBlock() == Blocks.slime_block && p.isExtending()) {
                launched += there;
            } else {
                pushed += there;
            }
        }
    }

    private static boolean remembersRays(int state) {
        Block block = Block.getBlockById(state >> 4);
        return block instanceof BlockStairs || block instanceof BlockChest || block instanceof BlockEnderChest
            || block instanceof BlockAnvil || block instanceof BlockEndPortal || block instanceof BlockPistonExtension;
    }

    private int pick() {
        int state;
        do {
            state = palette.isEmpty() || chance(0.03) ? REGISTERED.get(random.nextInt(REGISTERED.size()))
                : palette.get(random.nextInt(palette.size()));
        } while (!oriented && remembersRays(state));
        return state;
    }

    private void block(int x, int y, int z, int state) {
        if (y < 0 || y > 255 || !client.world.getChunkFromBlockCoords(new BlockPos(x, 0, z)).isLoaded()) {
            return;
        }
        if (pistons && client.getRaw(x, y, z) >> 4 == 36) {
            return; /* a raw write would leave the moving block behind; PistonOracle has those */
        }
        client.setRaw(x, y, z, state);
        out.println("B " + x + " " + y + " " + z + " " + state);
    }

    /** What S21 says of a new chunk: its biomes. */
    private void climate(int cx, int cz) {
        Chunk chunk = client.world.getChunkFromChunkCoords(cx, cz);
        if (biome < 0 || !chunk.isLoaded() || chunk.isEmpty()) {
            return;
        }
        byte[] biomes = new byte[256];
        Arrays.fill(biomes, (byte) biome);
        chunk.setBiomeArray(biomes);
        out.println("W " + cx + " " + cz + " " + biome);
    }

    /** S2B: the rain begins, ends, or gets stronger. */
    private void weather() throws Exception {
        PacketBuffer data = buffer();
        int reason = new int[] {1, 2, 7, 7}[random.nextInt(4)];
        data.writeByte(reason);
        data.writeFloat(reason == 7 ? random.nextFloat() : 0.0F);
        send(0x2B, data);
    }

    private void buildWorld() {
        boolean holes = chance(0.15);
        for (int cx = (baseX >> 4) - 2; cx <= (baseX >> 4) + 2; cx++) {
            for (int cz = (baseZ >> 4) - 2; cz <= (baseZ >> 4) + 2; cz++) {
                boolean loaded = !holes || chance(0.7);
                if (loaded) {
                    client.world.doPreChunk(cx, cz, true);
                }
                out.println("L " + cx + " " + cz + " " + (loaded ? 1 : 0));
                climate(cx, cz);
            }
        }
        switch (random.nextInt(8)) {
            case 0: break; /* every registered state */
            case 1: add("water", "flowing_water", "water", "waterlily", "ice", "stone", "snow_layer"); break;
            case 2: add("lava", "flowing_lava", "fire", "cactus", "stone"); break;
            case 3: add("slime", "soul_sand", "ice", "web", "redstone_ore", "ladder"); break;
            case 4: add("rail", "golden_rail", "stone", "stone_slab", "snow_layer", "leaves"); break;
            case 5: add("fence", "cobblestone_wall", "oak_stairs", "fence_gate", "glass_pane"); break;
            case 6: add("sand", "gravel", "stone", "hopper", "snow_layer", "leaves", "leaves2"); break;
            default: add("water", "lava", "stone", "waterlily", "slime", "soul_sand", "web", "fence", "cactus",
                "snow_layer", "sand", "ladder", "redstone_ore", "fire"); break;
        }
        int floor = chance(0.6) ? 16 : pick();
        double mixed = chance(0.5) ? 0.0 : random.nextDouble() * 0.4;
        double density = random.nextDouble() * random.nextDouble() * 0.3;
        int layers = 1 + random.nextInt(4);
        for (int x = baseX - 14; x <= baseX + 14; x++) {
            for (int z = baseZ - 14; z <= baseZ + 14; z++) {
                block(x, baseY - 1, z, chance(mixed) ? pick() : floor);
                for (int y = baseY; y < baseY + layers; y++) {
                    if (chance(density)) {
                        block(x, y, z, pick());
                    }
                }
            }
        }
        if (chance(0.5)) { /* a pool, with a slope so that it flows */
            int liquid = chance(0.85) ? 8 : 10;
            int depth = 1 + random.nextInt(3);
            int slopeX = random.nextInt(3) - 1, slopeZ = random.nextInt(3) - 1;
            for (int x = -9; x <= 9; x++) {
                for (int z = -9; z <= 9; z++) {
                    for (int y = 0; y < depth; y++) {
                        int level = y == depth - 1 ? (x * slopeX + z * slopeZ) & 7 : 0;
                        if (chance(0.95)) {
                            block(baseX + x, baseY + y, baseZ + z, liquid + random.nextInt(2) << 4 | level);
                        } else if (y == depth - 1 && chance(0.6)) {
                            block(baseX + x, baseY + y + 1, baseZ + z, id("waterlily") << 4);
                        }
                    }
                }
            }
        }
        for (int i = random.nextInt(theme == 1 ? 12 : 3); i > 0; i--) {
            bed();
        }
        for (int i = pistons ? 2 + random.nextInt(8) : 0; i > 0; i--) {
            engine();
        }
    }

    private final List<BlockPos> beds = new ArrayList<BlockPos>();

    private void bed() {
        int x = baseX + random.nextInt(13) - 6, y = baseY + random.nextInt(2), z = baseZ + random.nextInt(13) - 6;
        int facing = random.nextInt(4), occupied = random.nextInt(2) << 2;
        int[][] step = {{0, 1}, {-1, 0}, {0, -1}, {1, 0}};
        block(x, y, z, id("bed") << 4 | facing | 8 | occupied);
        block(x - step[facing][0], y, z - step[facing][1], id("bed") << 4 | facing);
        beds.add(new BlockPos(x, y, z));
    }

    /* ---- packets ---- */

    private static PacketBuffer buffer() {
        return new PacketBuffer(Unpooled.buffer());
    }

    /** Restarts Math.random and every entity's Random, on both sides. */
    private void reseed() throws Exception {
        long seed = random.nextLong();
        out.println("A " + seed);
        MATH.setSeed(seed);
        for (Entity e : everything()) {
            ((Random) RANDOM.get(e)).setSeed(entitySeed(seed, e.getEntityId()));
        }
        this.seed = seed;
        NEXT_ID.setInt(null, nextGhost);
    }

    private long seed;

    private static long entitySeed(long seed, int id) {
        return seed ^ (long) id * 0x9E3779B97F4A7C15L;
    }

    private List<Entity> everything() {
        List<Entity> all = new ArrayList<Entity>(born.keySet());
        for (Entity e : client.world.loadedEntityList) {
            if (!born.containsKey(e)) {
                all.add(e);
            }
        }
        return all;
    }

    @SuppressWarnings({"rawtypes", "unchecked"})
    private void record(int packetId, PacketBuffer data) throws Exception {
        reseed();
        StringBuilder hex = new StringBuilder("N " + Integer.toHexString(packetId) + ":");
        for (int i = 0; i < data.writerIndex(); i++) {
            hex.append(String.format("%02x", data.getByte(i)));
        }
        out.println(hex);
    }

    private void send(int packetId, PacketBuffer data) throws Exception {
        record(packetId, data);
        Packet packet = EnumConnectionState.PLAY.getPacket(EnumPacketDirection.CLIENTBOUND, packetId);
        packet.readPacketData(data);
        if (data.isReadable()) {
            throw new IllegalStateException("packet " + packetId + " is too long");
        }
        try { /* Minecraft.runTick runs it in a FutureTask, which keeps what it throws */
            packet.processPacket(client.net);
        } catch (RuntimeException e) {
            String key = Integer.toHexString(packetId) + " " + e.getClass().getSimpleName() + " "
                + (e.getStackTrace().length == 0 ? "" : e.getStackTrace()[0].toString());
            Integer old = THROWN.get(key);
            THROWN.put(key, old == null ? 1 : old + 1);
        }
        for (Entity e : client.world.loadedEntityList) {
            if (e.getEntityId() >= nextGhost) {
                nextGhost = e.getEntityId() + 1;
                born.put(e, new long[] {2, 2, 0});
            }
        }
    }

    private Entity entity(int id) {
        return client.world.getEntityByID(id);
    }

    private void wirePosition(PacketBuffer data, double range) {
        data.writeInt((int) Math.floor((client.player.posX + near(range)) * 32.0));
        data.writeInt((int) Math.floor((baseY + random.nextDouble() * 6.0 - 0.5) * 32.0));
        data.writeInt((int) Math.floor((client.player.posZ + near(range)) * 32.0));
    }

    private void spawned(int id, int kind, int type, int data) throws Exception {
        Entity e = entity(id);
        if (kind == 5) {
            List<Entity> weather = client.world.weatherEffects;
            e = weather.get(weather.size() - 1);
        }
        if (e == null || born.containsKey(e)) {
            return;
        }
        born.put(e, new long[] {kind, type, data});
        ids.add(id);
        /* The constructor drew from a Random seeded by the clock. */
        Random own = (Random) RANDOM.get(e);
        own.setSeed(entitySeed(seed, id));
        if (e instanceof EntityFireworkRocket && data <= 0) {
            e.motionX = own.nextGaussian() * 0.001;
            e.motionZ = own.nextGaussian() * 0.001;
        } else if (e instanceof EntityLightningBolt) {
            own.nextLong();
            BOLT_TIME.setInt(e, own.nextInt(3) + 1);
        } else if (e instanceof EntitySquid) {
            SQUID_SPEED.setFloat(e, 1.0F / (own.nextFloat() + 1.0F) * 0.2F);
        } else if (e instanceof EntityGuardian) {
            float tail = own.nextFloat();
            GUARDIAN[0].setFloat(e, tail);
            GUARDIAN[2].setFloat(e, tail);
        }
    }

    private int newId() {
        if (!ids.isEmpty() && chance(0.03)) {
            return ids.get(random.nextInt(ids.size())); /* takes the place of another */
        }
        int id = chance(0.1) ? nextId += 1 + random.nextInt(70000) : nextId++;
        while (id == Client188.PLAYER_ID) {
            id = nextId += 1;
        }
        return id;
    }

    private void short3(PacketBuffer data, double scale) {
        for (int i = 0; i < 3; i++) {
            data.writeShort(chance(0.2) ? 0 : (int) (near(1.0) * scale));
        }
    }

    private static final int[] OBJECTS = {10, 10, 90, 60, 60, 61, 71, 77, 65, 72, 76, 63, 64, 66, 62, 73, 75, 1, 1, 50,
        78, 51, 2, 2, 70};
    private static final int[] MOBS = {50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 90,
        91, 92, 93, 94, 95, 96, 97, 98, 99, 100, 101, 120, 30};
    private static final String[] TITLES = {"Kebab", "Aztec", "Alban", "Aztec2", "Bomb", "Plant", "Wasteland", "Pool",
        "Courbet", "Sea", "Sunset", "Creebet", "Wanderer", "Graham", "Match", "Bust", "Stage", "Void", "SkullAndRoses",
        "Wither", "Fighters", "Pointer", "Pigscene", "BurningSkull", "Skeleton", "DonkeyKong"};

    private void spawnObject(int type) throws Exception {
        if (oriented && (type >= 60 && type <= 66 || type == 73 || type == 75 || type == 90)) {
            type = 50;
        }
        int id = newId();
        PacketBuffer data = buffer();
        data.writeVarIntToBuffer(id);
        data.writeByte(type);
        wirePosition(data, 6.0);
        data.writeByte(chance(0.3) ? 0 : random.nextInt(256));
        data.writeByte(chance(0.3) ? 0 : random.nextInt(256));
        int value = chance(0.3) ? 0 : random.nextInt(7);
        if (type == 60 || type == 90) {
            value = chance(0.8) && !ids.isEmpty() ? ids.get(random.nextInt(ids.size())) : Client188.PLAYER_ID;
            for (int i = 0; type == 90 && i < 8 && !(entity(value) instanceof EntityPlayer) && !ids.isEmpty(); i++) {
                value = chance(0.3) ? Client188.PLAYER_ID : ids.get(random.nextInt(ids.size()));
            }
        } else if (type == 70) {
            int state = pick();
            value = state >> 4 | (state & 15) << 12;
        } else if (type != 71 && type != 10 && chance(0.3)) {
            value = 1;
        }
        data.writeInt(value);
        if (value > 0) {
            short3(data, chance(0.5) ? 3000 : 16000);
        }
        send(0x0E, data);
        spawned(id, 2, type, value);
    }

    private void spawnMob(int type) throws Exception {
        int id = newId();
        PacketBuffer data = buffer();
        data.writeVarIntToBuffer(id);
        data.writeByte(type);
        wirePosition(data, type == 63 ? 12.0 : 6.0);
        for (int i = 0; i < 3; i++) {
            data.writeByte(chance(0.2) ? 0 : random.nextInt(256));
        }
        short3(data, 4000);
        boolean child = chance(0.15);
        if (child && type != 63 && type != 30) {
            data.writeByte(12); /* where most classes keep the age or the size of a baby */
            data.writeByte(type == 54 || type == 57 ? 1 : type >= 90 && type != 94 && type != 97 && type != 99 ? -1 : 0);
        }
        data.writeByte(127);
        send(0x0F, data);
        spawned(id, 1, type, 0);
    }

    private void spawnPlayer() throws Exception {
        if (listed.isEmpty() || chance(0.3)) {
            listPlayer();
        }
        UUID uuid = chance(0.03) ? new UUID(9L, 9L) : listed.get(random.nextInt(listed.size()));
        int id = newId();
        PacketBuffer data = buffer();
        data.writeVarIntToBuffer(id);
        data.writeUuid(uuid);
        wirePosition(data, 6.0);
        data.writeByte(random.nextInt(256));
        data.writeByte(random.nextInt(256));
        data.writeShort(chance(0.4) ? 0 : chance(0.5) ? 276 : 260);
        data.writeByte(6 | 3 << 5);
        data.writeFloat(chance(0.9) ? 20.0F : 5.0F);
        data.writeByte(127);
        send(0x0C, data);
        Entity e = entity(id);
        if (e instanceof EntityOtherPlayerMP && !born.containsKey(e)) {
            uuids.put(e, uuid);
        }
        spawned(id, 0, 0, 0);
    }

    private void listPlayer() throws Exception {
        UUID uuid = listed.isEmpty() || chance(0.7) ? new UUID(random.nextInt(50), 77L) : listed.get(random.nextInt(listed.size()));
        PacketBuffer data = buffer();
        int action = listed.isEmpty() ? 0 : random.nextInt(8);
        if (action >= 5) {
            action = 0;
        }
        data.writeVarIntToBuffer(action);
        data.writeVarIntToBuffer(1);
        data.writeUuid(uuid);
        if (action == 0) {
            data.writeString(chance(0.2) ? "Notch" : "name" + random.nextInt(100));
            data.writeVarIntToBuffer(chance(0.5) ? 0 : 1);
            if (data.getByte(data.writerIndex() - 1) == 1) {
                data.writeString("textures");
                data.writeString("value");
                data.writeBoolean(true);
                data.writeString("signature");
            }
            data.writeVarIntToBuffer(chance(0.15) ? 3 : 0);
            data.writeVarIntToBuffer(20);
            data.writeBoolean(false);
            listed.add(uuid);
        } else if (action == 1) {
            data.writeVarIntToBuffer(chance(0.4) ? 3 : random.nextInt(4));
        } else if (action == 2) {
            data.writeVarIntToBuffer(random.nextInt(500));
        } else if (action == 3) {
            data.writeBoolean(true);
            data.writeString("\"shown\"");
        }
        send(0x38, data);
    }

    private void spawnPainting() throws Exception {
        int id = newId();
        PacketBuffer data = buffer();
        String title = TITLES[random.nextInt(TITLES.length)];
        int side = random.nextInt(4);
        data.writeVarIntToBuffer(id);
        data.writeString(title);
        data.writeBlockPos(new BlockPos(baseX + random.nextInt(13) - 6, baseY + random.nextInt(4), baseZ + random.nextInt(13) - 6));
        data.writeByte(side);
        send(0x10, data);
        Entity e = entity(id);
        if (e != null && !born.containsKey(e)) {
            titles.put(e, title);
        }
        spawned(id, 4, 0, side);
    }

    private void spawnOrb() throws Exception {
        int id = newId(), value = random.nextInt(3000);
        PacketBuffer data = buffer();
        data.writeVarIntToBuffer(id);
        wirePosition(data, 9.0);
        data.writeShort(value);
        send(0x11, data);
        spawned(id, 3, 0, value);
    }

    private void spawnLightning() throws Exception {
        int id = newId();
        PacketBuffer data = buffer();
        data.writeVarIntToBuffer(id);
        data.writeByte(1);
        wirePosition(data, 9.0);
        send(0x2C, data);
        spawned(id, 5, 0, 0);
    }

    private static final int[] RIDEABLE = {-1, -10, 100, 100, 90};

    private void spawn() throws Exception {
        switch (theme) {
            case 0: /* vehicles */
                if (chance(0.7)) {
                    int type = RIDEABLE[random.nextInt(RIDEABLE.length)];
                    if (type < 0) {
                        spawnObject(-type);
                    } else {
                        spawnMob(type);
                    }
                    return;
                }
                break;
            case 1: /* beds */
            case 2:
                if (chance(0.5)) {
                    spawnPlayer();
                    return;
                }
                break;
            case 3:
                if (chance(0.8)) {
                    spawnObject(OBJECTS[random.nextInt(OBJECTS.length)]);
                    return;
                }
                break;
            case 4:
                if (chance(0.8)) {
                    spawnMob(MOBS[random.nextInt(MOBS.length)]);
                    return;
                }
                break;
            default: break;
        }
        int kind = random.nextInt(20);
        if (kind < 7) {
            spawnMob(MOBS[random.nextInt(MOBS.length)]);
        } else if (kind < 14) {
            spawnObject(OBJECTS[random.nextInt(OBJECTS.length)]);
        } else if (kind < 16) {
            spawnPlayer();
        } else if (kind < 17) {
            spawnPainting();
        } else if (kind < 19) {
            spawnOrb();
        } else {
            spawnLightning();
        }
    }

    private int anyId() {
        if (ids.isEmpty()) {
            return 1;
        }
        if (chance(0.02)) {
            return 99999999; /* nobody */
        }
        for (int i = 0; i < 4; i++) {
            int id = ids.get(chance(0.6) ? ids.size() - 1 - random.nextInt(Math.min(5, ids.size())) : random.nextInt(ids.size()));
            if (entity(id) != null) {
                return id;
            }
        }
        return ids.get(random.nextInt(ids.size()));
    }

    private void move() throws Exception {
        int id = anyId(), kind = random.nextInt(10);
        PacketBuffer data = buffer();
        data.writeVarIntToBuffer(id);
        int packet;
        if (kind == 0) {
            packet = 0x14;
        } else if (kind < 8) {
            packet = 0x15 + random.nextInt(3);
            int size = chance(0.8) ? 12 : 256;
            for (int i = 0; packet != 0x16 && i < 3; i++) {
                data.writeByte(random.nextInt(size) - size / 2);
            }
            for (int i = 0; packet != 0x15 && i < 2; i++) {
                data.writeByte(random.nextInt(256));
            }
            data.writeBoolean(chance(0.5));
        } else {
            packet = 0x18;
            Entity e = entity(id);
            if (e != null && chance(0.4)) { /* so near that it stays */
                data.writeInt((int) Math.floor(e.posX * 32.0) + random.nextInt(2));
                data.writeInt((int) Math.floor(e.posY * 32.0) + random.nextInt(2));
                data.writeInt((int) Math.floor(e.posZ * 32.0) + random.nextInt(2));
            } else {
                wirePosition(data, 8.0);
            }
            data.writeByte(random.nextInt(256));
            data.writeByte(random.nextInt(256));
            data.writeBoolean(chance(0.5));
        }
        send(packet, data);
    }

    private ItemStack stack() {
        int[] items = {1, 260, 282, 335, 373, 322, 276, 298, 299, 300, 301, 397, 264, 261, 367};
        ItemStack stack = new ItemStack(Item.getItemById(items[random.nextInt(items.length)]), 1 + random.nextInt(3), random.nextInt(3));
        if (chance(0.1)) {
            stack.setStackDisplayName("named");
        }
        return stack;
    }

    /** New values for entries the entity has, of their own type. */
    private void metadata(int id, int only) throws Exception {
        Entity e = entity(id);
        if (e == null || e == client.player) {
            return;
        }
        PacketBuffer data = buffer();
        data.writeVarIntToBuffer(id);
        List<DataWatcher.WatchableObject> all = Lists.newArrayList(e.getDataWatcher().getAllWatched());
        int sent = 0;
        for (DataWatcher.WatchableObject w : all) {
            int index = w.getDataValueId();
            if (only >= 0 ? index != only : sent > 0 && !chance(0.3) || !chance(0.5)) {
                continue;
            }
            sent++;
            data.writeByte(w.getObjectType() << 5 | index);
            switch (w.getObjectType()) {
                case 0: {
                    int value = chance(0.3) ? 0 : chance(0.5) ? 1 << random.nextInt(8) : random.nextInt(256);
                    if (e instanceof EntitySlime && index == 16) {
                        value = random.nextInt(8);
                    } else if (e instanceof EntityWolf && index == 19 || e instanceof EntityCreeper && index == 16 && chance(0.5)) {
                        value = random.nextInt(2);
                    }
                    data.writeByte(value);
                    break;
                }
                case 1: data.writeShort(chance(0.5) ? random.nextInt(300) - 25 : 300); break;
                case 2: {
                    int value = chance(0.3) ? 0 : chance(0.5) ? 1 << random.nextInt(8) : random.nextInt(100);
                    if (e instanceof net.minecraft.entity.monster.EntityGuardian && index == 17 && chance(0.8)) {
                        value = chance(0.3) ? Client188.PLAYER_ID : anyId();
                    } else if (e instanceof EntityWither && index != 20 && chance(0.8)) {
                        value = chance(0.3) ? Client188.PLAYER_ID : anyId();
                    } else if (e instanceof EntityHorse && index == 16) {
                        value = random.nextInt(256) & ~4 | (chance(0.8) ? 4 : 0);
                    }
                    data.writeInt(value);
                    break;
                }
                case 3: data.writeFloat(chance(0.15) ? 0.0F : random.nextInt(40) * 0.5F); break;
                case 4: data.writeString(chance(0.5) ? "" : "text" + random.nextInt(10)); break;
                case 5: data.writeItemStackToBuffer(chance(0.2) ? null : stack()); break;
                case 6: data.writeInt(random.nextInt()); data.writeInt(random.nextInt()); data.writeInt(random.nextInt()); break;
                default:
                    for (int i = 0; i < 3; i++) {
                        data.writeFloat((float) near(180.0));
                    }
                    break;
            }
        }
        data.writeByte(127);
        send(0x1C, data);
    }

    private static boolean rings(Entity e) {
        int steps = 0;
        for (Entity v = e; v != null; v = v.ridingEntity) {
            if (++steps > 200) {
                return true;
            }
        }
        return false;
    }

    private void attach(int id, int vehicle, int leash) throws Exception {
        if (vehicle != -1 && entity(vehicle) != null && rings(entity(vehicle))) {
            return; /* the client would never come back */
        }
        if (id == vehicle) {
            return;
        }
        PacketBuffer data = buffer();
        data.writeInt(id);
        data.writeInt(vehicle);
        data.writeByte(leash);
        send(0x1B, data);
    }

    private void one(int packet, int id, int value) throws Exception {
        PacketBuffer data = buffer();
        if (packet == 0x1A) {
            data.writeInt(id);
        } else {
            data.writeVarIntToBuffer(id);
        }
        data.writeByte(value);
        send(packet, data);
    }

    private void sleep(int id) throws Exception {
        PacketBuffer data = buffer();
        data.writeVarIntToBuffer(id);
        BlockPos pos = beds.isEmpty() || chance(0.1)
            ? new BlockPos(baseX + random.nextInt(9) - 4, baseY + random.nextInt(3) - 1, baseZ + random.nextInt(9) - 4)
            : beds.get(random.nextInt(beds.size()));
        int state = client.getRaw(pos.getX(), pos.getY(), pos.getZ());
        if (state >> 4 != id("bed") && client.world.getBlockState(pos).getProperties()
            .containsKey(net.minecraft.block.BlockDirectional.FACING)) {
            return; /* reported as not covered: a facing that is not a bed's */
        }
        data.writeBlockPos(chance(0.02) ? new BlockPos(pos.getX(), 300, pos.getZ()) : pos);
        send(0x0A, data);
    }

    private static final int[] STATUSES = {2, 2, 2, 3, 3, 9, 9, 1, 4, 6, 7, 8, 10, 11, 12, 14, 15, 16, 17, 18, 19, 20, 21, 22};

    /** One that its class answers to. */
    private int ownStatus(Entity e, int other) {
        if (e instanceof EntityWolf) {
            return 8;
        } else if (e instanceof EntitySquid) {
            return 19;
        } else if (e instanceof EntitySheep) {
            return 10;
        } else if (e instanceof EntityIronGolem) {
            return chance(0.6) ? 4 : 11;
        } else if (e instanceof EntityRabbit) {
            return 1;
        }
        return other;
    }

    /** Another player begins to eat, or finishes: S04 and S1C, or status 9. */
    private void eat() throws Exception {
        for (Entity e : client.world.loadedEntityList) {
            if (!(e instanceof EntityOtherPlayerMP) || entity(e.getEntityId()) != e || chance(0.3)) {
                continue;
            }
            if (((EntityOtherPlayerMP) e).getItemInUse() != null) {
                one(0x1A, e.getEntityId(), 9);
                return;
            }
            int[] food = {260, 282, 335, 373, 322, 413, 364, 1};
            PacketBuffer data = buffer();
            data.writeVarIntToBuffer(e.getEntityId());
            data.writeShort(0);
            data.writeItemStackToBuffer(new ItemStack(Item.getItemById(food[random.nextInt(food.length)]),
                random.nextInt(3) + 1, 0));
            send(0x04, data);
            data = buffer();
            data.writeVarIntToBuffer(e.getEntityId());
            data.writeByte(0);
            data.writeByte(16);
            data.writeByte(127);
            send(0x1C, data);
            return;
        }
    }

    /** S1D, S1E */
    private void effect(int id, int effect) throws Exception {
        PacketBuffer data = buffer();
        data.writeVarIntToBuffer(id);
        data.writeByte(effect);
        if (chance(0.8)) {
            data.writeByte(random.nextInt(4));
            data.writeVarIntToBuffer(random.nextInt(chance(0.5) ? 400 : 20));
            data.writeByte(0);
            send(0x1D, data);
        } else {
            send(0x1E, data);
        }
    }

    /** The world's part of S07 in the same dimension: Minecraft.setDimensionAndSpawnPlayer up to the new player. */
    private void respawn() throws Exception {
        PacketBuffer data = buffer();
        data.writeInt(Client188.dimension);
        data.writeByte(2);
        data.writeByte(0);
        data.writeString("default");
        record(7, data);
        client.world.removeAllEntities();
        if (client.player.riddenByEntity != null) {
            client.player.riddenByEntity.mountEntity(null);
        }
        client.player.mountEntity(null);
    }

    private void event() throws Exception {
        int me = Client188.PLAYER_ID;
        boolean riding = theme == 0 || theme == 5 && chance(0.3);
        if (riding && chance(0.5)) {
            switch (random.nextInt(6)) {
                case 0: attach(me, -1, 0); return;
                case 1: attach(me, anyId(), 0); return;
                case 2: attach(anyId(), me, 0); return;
                case 3: attach(anyId(), chance(0.3) ? -1 : anyId(), 0); return;
                case 4: {
                    Entity v = client.player.ridingEntity;
                    if (v instanceof EntityHorse) {
                        metadata(v.getEntityId(), 16);
                    } else {
                        move();
                    }
                    return;
                }
                default: {
                    Entity v = client.player.ridingEntity;
                    if (v != null && chance(0.3)) {
                        PacketBuffer data = buffer();
                        data.writeVarIntToBuffer(1);
                        data.writeVarIntToBuffer(v.getEntityId());
                        send(0x13, data);
                    }
                    return;
                }
            }
        }
        if (client.player.isPlayerSleeping() && chance(0.1)) { /* the button of GuiSleepMP */
            out.println("lb");
            client.net.addToSendQueue(new C0BPacketEntityAction(client.player,
                C0BPacketEntityAction.Action.STOP_SLEEPING));
            return;
        }
        if (theme == 1 && chance(0.4)) {
            int who = chance(0.5) ? me : anyId();
            if (chance(0.5)) {
                sleep(who);
            } else {
                one(0x0B, who, 2);
            }
            return;
        }
        if (chance(0.01)) {
            respawn();
            return;
        }
        int id = anyId();
        switch (random.nextInt(27)) {
            case 26: eat(); break;
            case 0: case 1: case 2: case 3: case 4: case 5: move(); break;
            case 6: case 7: case 8: metadata(id, -1); break;
            case 9: metadata(id, chance(0.5) ? 0 : 6); break;
            case 10: { /* S12 */
                PacketBuffer data = buffer();
                data.writeVarIntToBuffer(id);
                short3(data, chance(0.7) ? 4000 : 32000);
                send(0x12, data);
                break;
            }
            case 11: { /* S13 */
                PacketBuffer data = buffer();
                int count = random.nextInt(3) + 1;
                data.writeVarIntToBuffer(count);
                for (int i = 0; i < count; i++) {
                    data.writeVarIntToBuffer(anyId());
                }
                send(0x13, data);
                break;
            }
            case 12:
                if (biome >= 0 && chance(0.5)) {
                    weather();
                } else {
                    one(0x19, id, random.nextInt(256));
                }
                break;
            case 13: case 14: { /* S19 status */
                int status = STATUSES[random.nextInt(STATUSES.length)];
                one(0x1A, id, chance(0.6) ? ownStatus(entity(id), status) : status);
                break;
            }
            case 15: case 16: { /* S04 */
                PacketBuffer data = buffer();
                data.writeVarIntToBuffer(id);
                data.writeShort(chance(0.4) ? 0 : random.nextInt(5));
                data.writeItemStackToBuffer(chance(0.25) ? null : stack());
                send(0x04, data);
                break;
            }
            case 17: case 18: one(0x0B, id, chance(0.6) ? 0 : random.nextInt(6)); break;
            case 19: { /* S1D, S1E */
                if (chance(0.1)) { /* enough of them for the map to grow */
                    for (int i = 1; i < 24; i++) {
                        effect(id, random.nextInt(23) + 1);
                    }
                    break;
                }
                effect(id, new int[] {3, 4, 13, 6, 7, 10, 10, 19, 20, random.nextInt(23) + 1}[random.nextInt(10)]);
                break;
            }
            case 20: { /* S0D */
                PacketBuffer data = buffer();
                data.writeVarIntToBuffer(id);
                data.writeVarIntToBuffer(chance(0.4) ? Client188.PLAYER_ID : anyId());
                send(0x0D, data);
                break;
            }
            case 21: { /* S20 */
                PacketBuffer data = buffer();
                data.writeVarIntToBuffer(id);
                data.writeInt(1);
                data.writeString(chance(0.7) ? "generic.maxHealth" : "generic.movementSpeed");
                data.writeDouble(random.nextInt(60));
                int count = random.nextInt(3);
                data.writeVarIntToBuffer(count);
                for (int i = 0; i < count; i++) {
                    data.writeUuid(new UUID(i, 5L));
                    data.writeDouble(random.nextInt(8) * 0.25);
                    data.writeByte(random.nextInt(3));
                }
                send(0x20, data);
                break;
            }
            case 22: attach(id, chance(0.2) ? -1 : anyId(), chance(0.15) ? 1 : 0); break;
            case 23: listPlayer(); break;
            case 24:
                if (chance(0.4)) {
                    chunk();
                } else {
                    block(baseX + random.nextInt(13) - 6, baseY + random.nextInt(4) - 1, baseZ + random.nextInt(13) - 6,
                        chance(0.4) ? 0 : pick());
                }
                break;
            default: player(); break;
        }
    }

    /** What the server does to the local player itself. */
    private void player() throws Exception {
        switch (random.nextInt(8)) {
            case 0: {
                float health = chance(0.3) ? 0.0F : 1.0F + random.nextInt(20);
                out.println("h " + bits(health) + " 20");
                client.net.handleUpdateHealth(new S06PacketUpdateHealth(health, 20, 0.0F));
                break;
            }
            case 1: {
                boolean on = chance(0.4);
                out.println("sp " + (on ? 1 : 0));
                client.setGameType(on ? WorldSettings.GameType.SPECTATOR : WorldSettings.GameType.SURVIVAL);
                break;
            }
            case 2: {
                int flags = random.nextInt(4) << 1;
                out.println("ab " + flags);
                client.player.capabilities.isFlying = (flags & 2) != 0;
                client.player.capabilities.allowFlying = (flags & 4) != 0;
                break;
            }
            default: {
                double x = baseX + near(8.0), y = baseY + random.nextDouble() * 4.0, z = baseZ + near(8.0);
                yaw = (float) near(400.0);
                pitch = (float) near(90.0);
                out.println("tp " + bits(x) + " " + bits(y) + " " + bits(z) + " " + bits(yaw) + " " + bits(pitch) + " 0");
                client.net.handlePlayerPosLook(new S08PacketPlayerPosLook(x, y, z, yaw, pitch,
                    java.util.EnumSet.noneOf(S08PacketPlayerPosLook.EnumFlags.class)));
                yaw = client.player.rotationYaw;
                pitch = client.player.rotationPitch;
                break;
            }
        }
    }

    private void chunk() {
        int cx = (int) Math.floor(client.player.posX) >> 4, cz = (int) Math.floor(client.player.posZ) >> 4;
        cx += random.nextInt(3) - 1;
        cz += random.nextInt(3) - 1;
        boolean load = chance(0.4);
        for (int i = chance(0.7) ? 2 : 1; i > 0; i--, load = true) {
            client.world.doPreChunk(cx, cz, load);
            out.println("L " + cx + " " + cz + " " + (load ? 1 : 0));
        }
        climate(cx, cz);
        if (client.world.getChunkFromChunkCoords(cx, cz).isLoaded()) {
            for (int i = 0; i < 256; i++) {
                block(cx << 4 | i & 15, baseY - 1, cz << 4 | i >> 4, 16);
            }
        }
    }

    /* ---- records ---- */

    private void recordPlayer() throws Exception {
        EntityPlayerSP p = client.player;
        int flags = (p.onGround ? 1 : 0) | (p.isSprinting() ? 2 : 0) | (p.isSneaking() ? 4 : 0)
            | (p.capabilities.isFlying ? 8 : 0) | (p.isCollidedHorizontally ? 16 : 0)
            | (p.isCollidedVertically ? 32 : 0) | (p.isInWater() ? 64 : 0) | (IN_WEB.getBoolean(p) ? 128 : 0);
        AxisAlignedBB b = p.getEntityBoundingBox();
        out.println("S " + bits(p.posX) + " " + bits(p.posY) + " " + bits(p.posZ) + " " + bits(p.motionX) + " "
            + bits(p.motionY) + " " + bits(p.motionZ) + " " + bits(p.rotationYaw) + " " + bits(p.rotationPitch) + " "
            + bits(p.fallDistance) + " " + flags + " " + box(b));
        BlockPos bed = p.playerLocation == null ? new BlockPos(0, 0, 0) : p.playerLocation;
        out.println("R " + (p.ridingEntity == null ? -1 : p.ridingEntity.getEntityId()) + " " + (p.isRidingHorse() ? 1 : 0)
            + " " + bits(p.getHorseJumpPower()) + " " + (p.isPlayerSleeping() ? 1 : 0) + " " + SLEEP_TIMER.getInt(p)
            + " " + bed.getX() + " " + bed.getY() + " " + bed.getZ());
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

    private static boolean inLists(Entity e, Chunk chunk) {
        for (Iterable<Entity> list : chunk.getEntityLists()) {
            for (Entity other : list) {
                if (other == e) {
                    return true;
                }
            }
        }
        return false;
    }

    private void recordEntity(Entity e) throws Exception {
        long[] from = born.get(e);
        if (from == null) {
            throw new IllegalStateException("unknown entity " + e);
        }
        EntityLivingBase l = e instanceof EntityLivingBase ? (EntityLivingBase) e : null;
        boolean using = e instanceof EntityPlayer ? ((EntityPlayer) e).isUsingItem() : e.isEating();
        boolean sleeping = e instanceof EntityPlayer && ((EntityPlayer) e).isPlayerSleeping();
        int flags = (e.onGround ? 1 : 0) | (e.isBurning() ? 2 : 0) | (e.isSneaking() ? 4 : 0) | (e.isSprinting() ? 8 : 0)
            | (using ? 16 : 0) | (e.isInvisible() ? 32 : 0) | (e.isDead ? 64 : 0) | (sleeping ? 128 : 0);
        boolean fresh = e.ticksExisted == 0;
        StringBuilder s = new StringBuilder("e ");
        s.append(e.getEntityId()).append(' ').append(from[0]).append(' ').append(from[1]).append(' ').append(from[2]);
        double[] doubles = {e.posX, e.posY, e.posZ, fresh ? e.posX : e.lastTickPosX, fresh ? e.posY : e.lastTickPosY,
            fresh ? e.posZ : e.lastTickPosZ, e.motionX, e.motionY, e.motionZ};
        for (double value : doubles) {
            s.append(' ').append(bits(value));
        }
        float[] floats = {e.rotationYaw, e.rotationPitch, e.prevRotationYaw, e.prevRotationPitch,
            l == null ? 0.0F : l.rotationYawHead, l == null ? 0.0F : l.prevRotationYawHead,
            l == null ? 0.0F : l.renderYawOffset, l == null ? 0.0F : l.prevRenderYawOffset,
            l == null ? 0.0F : l.limbSwing, l == null ? 0.0F : l.limbSwingAmount, l == null ? 0.0F : l.prevLimbSwingAmount,
            l == null ? 0.0F : l.swingProgress, l == null ? 0.0F : l.prevSwingProgress, e.width, e.height, e.getEyeHeight()};
        for (float value : floats) {
            s.append(' ').append(bits(value));
        }
        s.append(' ').append(flags).append(' ').append(e.ticksExisted).append(' ').append(l == null ? 0 : l.hurtTime)
            .append(' ').append(e instanceof EntityDragon ? ((EntityDragon) e).deathTicks : l == null ? 0 : l.deathTime)
            .append(' ').append(bits(l == null ? 0.0F : l.getMaxHealth()))
            .append(' ').append(e.ridingEntity == null ? -1 : e.ridingEntity.getEntityId())
            .append(' ').append(e.riddenByEntity == null ? -1 : e.riddenByEntity.getEntityId())
            .append(' ').append(e instanceof EntityTNTPrimed ? ((EntityTNTPrimed) e).fuse
                : e instanceof EntityMinecartTNT ? ((EntityMinecartTNT) e).getFuseTicks() : -1);
        /* what aiming reads */
        boolean in = e.addedToChunk && from[0] != 5
            && inLists(e, client.world.getChunkFromChunkCoords(e.chunkCoordX, e.chunkCoordZ));
        s.append(' ').append(box(e.getEntityBoundingBox())).append(' ').append(e.canBeCollidedWith() ? 1 : 0)
            .append(' ').append(bits(e.getCollisionBorderSize())).append(' ').append(in ? 1 : 0);
        s.append(' ').append(in ? e.chunkCoordX + " " + e.chunkCoordY + " " + e.chunkCoordZ : "0 0 0");
        UUID uuid = uuids.get(e);
        s.append(' ').append(uuid == null ? "0 0" : Long.toHexString(uuid.getMostSignificantBits()) + " "
            + Long.toHexString(uuid.getLeastSignificantBits()));
        s.append(' ').append(titles.containsKey(e) ? titles.get(e) : "-");
        out.println(s);
    }

    private static Field[] fields(Class<?> of, String... names) throws Exception {
        Field[] all = new Field[names.length];
        for (int i = 0; i < names.length; i++) {
            all[i] = Client188.field(of, names[i]);
        }
        return all;
    }

    /** The first half of the fields goes before the tick, the other after it. */
    private static void read(Entity e, double[] pose, int each, Field[] from) throws Exception {
        for (int i = 0; i < 2 * each; i++) {
            pose[i < each ? i : 4 + i - each] = ((Number) from[i].get(e)).doubleValue();
        }
    }

    /**
     * "p id" with Mc188EntityPose (before, now, ticks), the target (-1 for none) and the sum over the trail of a
     * dragon: what the client animates by itself.
     */
    private void recordPose(Entity e) throws Exception {
        double[] pose = new double[8];
        int[] ticks = new int[2];
        Entity target = null;
        long trail = 0L;
        if (e instanceof EntityPlayer) {
            EntityPlayer p = (EntityPlayer) e;
            pose = new double[] {p.prevChasingPosX, p.prevChasingPosY, p.prevChasingPosZ, 0.0,
                p.chasingPosX, p.chasingPosY, p.chasingPosZ, 0.0};
        } else if (e instanceof EntityChicken) {
            read(e, pose, 2, CHICKEN);
        } else if (e instanceof EntitySlime) {
            read(e, pose, 1, SLIME);
        } else if (e instanceof EntityCreeper) {
            read(e, pose, 1, CREEPER);
        } else if (e instanceof EntityWolf) {
            read(e, pose, 2, WOLF);
            ticks[0] = WOLF[4].getBoolean(e) ? 1 : 0;
        } else if (e instanceof EntityHorse) {
            read(e, pose, 3, HORSE);
            ticks[0] = HORSE[6].getInt(e);
        } else if (e instanceof EntitySquid) {
            read(e, pose, 4, SQUID);
        } else if (e instanceof EntityGuardian) {
            read(e, pose, 2, GUARDIAN);
            ticks[0] = GUARDIAN[4].getInt(e);
            target = (Entity) GUARDIAN[5].get(e);
            int id = e.getDataWatcher().getWatchableObjectInt(17);
            if (id == 0) {
                target = null;
            } else if (target == null && client.world.getEntityByID(id) instanceof EntityLivingBase) {
                target = client.world.getEntityByID(id);
            }
        } else if (e instanceof EntityWither) {
            for (int i = 0; i < 4; i++) {
                float[] heads = (float[]) WITHER[i].get(e);
                for (int k = 0; k < 2; k++) {
                    pose[2 * i + k] = heads[k];
                }
            }
        } else if (e instanceof EntityDragon) {
            EntityDragon d = (EntityDragon) e;
            pose[0] = d.prevAnimTime;
            pose[4] = d.animTime;
            target = d.healingEnderCrystal;
            for (int i = 0; i < 32; i++) {
                double[] at = d.ringBuffer[d.ringBufferIndex - i & 63];
                trail = (trail * 31L + Double.doubleToRawLongBits(at[0])) * 31L + Double.doubleToRawLongBits(at[1]);
            }
        } else if (e instanceof EntitySheep) {
            ticks[0] = SHEEP[0].getInt(e);
        } else if (e instanceof EntityIronGolem) {
            ticks[0] = GOLEM[0].getInt(e);
            ticks[1] = GOLEM[1].getInt(e);
        } else if (e instanceof EntityRabbit) {
            ticks[0] = RABBIT[0].getInt(e);
            ticks[1] = RABBIT[1].getInt(e);
        } else if (e instanceof EntityFishHook) {
            target = ((EntityFishHook) e).angler;
        } else {
            return;
        }
        StringBuilder s = new StringBuilder("p ").append(e.getEntityId());
        for (double value : pose) {
            s.append(' ').append(value == 0.0 && 1.0 / value > 0.0 ? "0" : bits(value));
        }
        s.append(' ').append(ticks[0]).append(' ').append(ticks[1]);
        s.append(' ').append(target == null ? -1 : target.getEntityId()).append(' ').append(Long.toHexString(trail));
        out.println(s);
    }

    private static String item(ItemStack stack) {
        if (stack == null) {
            return "-1";
        }
        return Item.getIdFromItem(stack.getItem()) + "," + stack.stackSize + "," + stack.getMetadata();
    }

    private void recordMetadata(Entity e) {
        StringBuilder s = new StringBuilder("m ").append(e.getEntityId());
        DataWatcher.WatchableObject[] all = new DataWatcher.WatchableObject[32];
        for (DataWatcher.WatchableObject w : e.getDataWatcher().getAllWatched()) {
            all[w.getDataValueId()] = w;
        }
        for (DataWatcher.WatchableObject w : all) {
            if (w == null) {
                continue;
            }
            s.append(' ').append(w.getDataValueId()).append(':').append(w.getObjectType()).append(':');
            Object o = w.getObject();
            if (w.getObjectType() <= 2) {
                s.append(((Number) o).intValue());
            } else if (w.getObjectType() == 3) {
                s.append(bits((Float) o));
            } else if (w.getObjectType() == 4) {
                s.append(o);
            } else if (w.getObjectType() == 5) {
                s.append(item((ItemStack) o));
            } else if (w.getObjectType() == 6) {
                BlockPos p = (BlockPos) o;
                s.append(p.getX()).append(',').append(p.getY()).append(',').append(p.getZ());
            } else {
                Rotations r = (Rotations) o;
                s.append(bits(r.getX())).append(',').append(bits(r.getY())).append(',').append(bits(r.getZ()));
            }
        }
        s.append(" /");
        for (int i = 0; i < 5; i++) {
            ItemStack stack = e instanceof EntityPlayer && i > 0 ? ((EntityPlayer) e).inventory.armorInventory[i - 1]
                : e instanceof EntityLivingBase ? ((EntityLivingBase) e).getEquipmentInSlot(i) : null;
            s.append(' ').append(item(stack));
        }
        if (e instanceof EntityPlayer && ((EntityPlayer) e).isPlayerSleeping()) {
            BlockPos p = ((EntityPlayer) e).playerLocation;
            s.append(" bed ").append(p.getX()).append(',').append(p.getY()).append(',').append(p.getZ());
        }
        out.println(s);
    }

    private void recordWorld(boolean all) throws Exception {
        List<Entity> list = new ArrayList<Entity>();
        for (Entity e : client.world.loadedEntityList) {
            if (e != client.player) {
                list.add(e);
            }
        }
        list.addAll(client.world.weatherEffects);
        out.println("X " + list.size());
        for (Entity e : list) {
            recordEntity(e);
        }
        for (Entity e : list) {
            boolean hidden = false; /* a lightning bolt that has the id of another entity */
            for (Entity other : list) {
                hidden |= e instanceof EntityLightningBolt && other != e && other.getEntityId() == e.getEntityId();
            }
            if ((all || random.nextInt(list.size()) == 0) && !hidden) {
                recordMetadata(e);
            }
            if ((all || chance(0.3)) && !hidden) {
                recordPose(e);
            }
        }
        double size = chance(0.8) ? 3.0 : 40.0;
        double x = client.player.posX + near(8.0), y = client.player.posY + near(4.0), z = client.player.posZ + near(8.0);
        AxisAlignedBB box = new AxisAlignedBB(x - size, y - size, z - size, x + size, y + size, z + size);
        StringBuilder s = new StringBuilder("Q ").append(box(box));
        for (Entity e : client.world.getEntitiesWithinAABBExcludingEntity(client.player, box)) {
            s.append(' ').append(e instanceof net.minecraft.entity.boss.EntityDragonPart ? -2 : e.getEntityId());
        }
        out.println(s);
    }

    /** What the crosshair is on: EntityRenderer.getMouseOver, often turned to an entity first. */
    private void recordPick() {
        EntityPlayerSP p = client.player;
        List<Entity> list = client.world.loadedEntityList;
        Entity e = list.isEmpty() ? p : list.get(random.nextInt(list.size()));
        if (e != p && chance(0.8)) {
            double x = e.posX + near(0.4) - p.posX, z = e.posZ + near(0.4) - p.posZ;
            double y = e.posY + random.nextDouble() * e.height - p.posY - p.getEyeHeight();
            float turned = (float) (Math.atan2(z, x) * 180.0 / Math.PI) - 90.0F;
            float down = (float) -(Math.atan2(y, Math.sqrt(x * x + z * z)) * 180.0 / Math.PI);
            p.setAngles((turned - p.rotationYaw) / 0.15F, (p.rotationPitch - down) / 0.15F);
            out.println("a " + bits(p.rotationYaw) + " " + bits(p.rotationPitch));
            yaw = p.rotationYaw;
            pitch = p.rotationPitch;
        }
        float partial = chance(0.5) ? 1.0F : random.nextFloat();
        MovingObjectPosition hit = client.pick(partial);
        StringBuilder s = new StringBuilder("K ").append(bits(partial));
        if (hit == null) {
            s.append(" -");
        } else {
            BlockPos pos = hit.getBlockPos();
            s.append(' ').append(hit.typeOfHit.ordinal()).append(' ').append(pos == null ? "0 0 0"
                : pos.getX() + " " + pos.getY() + " " + pos.getZ());
            s.append(' ').append(hit.sideHit == null ? -1 : hit.sideHit.getIndex());
            s.append(' ').append(bits(hit.hitVec.xCoord)).append(' ').append(bits(hit.hitVec.yCoord));
            s.append(' ').append(bits(hit.hitVec.zCoord));
            s.append(' ').append(hit.entityHit == null ? -1 : hit.entityHit.getEntityId());
        }
        out.println(s);
    }

    private float yaw, pitch;

    private void run() throws Exception {
        if (Client188.dimension != 0) { /* what handleJoinGame tells the world, which starts empty */
            PacketBuffer data = buffer();
            data.writeInt(Client188.PLAYER_ID);
            data.writeByte(0);
            data.writeByte(Client188.dimension);
            data.writeByte(2);
            data.writeByte(20);
            data.writeString("default");
            data.writeBoolean(false);
            record(1, data);
        }
        buildWorld();
        double x = baseX + near(6.0), y = baseY + random.nextInt(3), z = baseZ + near(6.0);
        client.join(x, y, z);
        client.player.rotationYawHead = client.player.prevRotationYawHead = 0.0F; /* Math.random() in its constructor */
        client.player.prevPosX = x; /* as mc188_player_reset does */
        client.player.prevPosY = y;
        client.player.prevPosZ = z;
        out.println("J " + bits(x) + " " + bits(y) + " " + bits(z));
        yaw = (float) near(180.0);
        double events = 0.1 + random.nextDouble() * 1.5, spawns = 0.03 + random.nextDouble() * 0.15;
        double turn = random.nextDouble() * 20.0;
        int keys = 0;
        boolean using = false;
        for (int i = 2 + random.nextInt(5); i > 0; i--) {
            spawn();
        }
        for (int tick = 0; tick < ticks; tick++) {
            for (int i = 0; i < 7; i++) {
                if (chance(i == 4 ? 0.15 : 0.08)) {
                    keys ^= 1 << i;
                }
            }
            if (chance(0.03)) {
                using = !using;
            }
            if (chance(0.7)) {
                yaw += (float) (random.nextGaussian() * turn);
                pitch = Math.max(-90.0F, Math.min(90.0F, pitch + (float) (random.nextGaussian() * turn * 0.5)));
            }
            if (chance(spawns) && client.world.loadedEntityList.size() < 40) {
                spawn();
            }
            for (double left = events; left > 0.0; left -= 1.0) {
                if (chance(left)) {
                    event();
                }
            }
            for (Entity e : new ArrayList<Entity>(client.world.loadedEntityList)) {
                /* A rocket gets 15% faster each tick until the server ends it. In
                 * the End a crystal sets fire to its block: in an unloaded chunk
                 * that is the one empty chunk all the others share. */
                boolean rocket = e instanceof EntityFireworkRocket && e.ticksExisted > 30;
                boolean crystal = e instanceof EntityEnderCrystal && Client188.dimension != 0
                    && (e.ridingEntity != null || !client.world.getChunkFromBlockCoords(new BlockPos(e)).isLoaded());
                if ((rocket || crystal) && entity(e.getEntityId()) == e) {
                    PacketBuffer data = buffer();
                    data.writeVarIntToBuffer(1);
                    data.writeVarIntToBuffer(e.getEntityId());
                    send(0x13, data);
                }
            }
            Entity vehicle = client.player.ridingEntity;
            for (int i = 0; vehicle != null && i < 50; i++, vehicle = vehicle.ridingEntity) {
                if (vehicle.getDistanceSqToEntity(client.player) > 1.0E6) {
                    /* The client would search every chunk between the two for items. */
                    attach(Client188.PLAYER_ID, -1, 0);
                    break;
                }
            }
            client.keys(keys);
            /* Entity.setAngles turns the previous angles as much, which shows in a chunk that does not tick. */
            client.player.prevRotationYaw += yaw - client.player.rotationYaw;
            client.player.prevRotationPitch += pitch - client.player.rotationPitch;
            client.player.rotationYaw = yaw;
            client.player.rotationPitch = pitch;
            client.player.inventory.mainInventory[client.player.inventory.currentItem] = SWORD;
            if (using) {
                client.player.setItemInUse(SWORD, 72000);
            } else {
                client.player.clearItemInUse();
            }
            if (pistons) {
                for (double left = events * 0.6; left > 0.0; left -= 1.0) {
                    if (chance(left)) {
                        pistonEvent();
                    }
                }
                countPushed();
            }
            reseed();
            out.println("I " + keys + " " + bits(yaw) + " " + bits(pitch) + " " + (using ? 1 : 0));
            try {
                client.tick();
            } catch (ReportedException e) {
                if (!(e.getCause() instanceof StackOverflowError)) {
                    throw e;
                }
                /* Entity.fall of two that ride each other: the case ends here. */
                THROWN.put("riders of each other fell", 1);
                return;
            }
            yaw = client.player.rotationYaw;
            pitch = client.player.rotationPitch;
            recordPlayer();
            recordWorld(tick == ticks - 1);
            if (chance(0.5)) {
                recordPick();
            }
        }
        StringBuilder line = new StringBuilder("G " + (baseX - 8) + " " + Math.max(baseY - 1, 0) + " " + (baseZ - 8));
        for (int by = Math.max(baseY - 1, 0); by < Math.max(baseY - 1, 0) + 4; by++) {
            for (int bx = baseX - 8; bx <= baseX + 8; bx++) {
                for (int bz = baseZ - 8; bz <= baseZ + 8; bz++) {
                    line.append(' ').append(client.getRaw(bx, by, bz));
                }
            }
        }
        out.println(line);
    }

    private static final ItemStack SWORD = new ItemStack(Items.diamond_sword);

    public static void main(String[] args) throws Exception {
        long first = Long.parseLong(args[0]);
        int count = Integer.parseInt(args[1]);
        int ticks = Integer.parseInt(args[2]);
        PrintWriter out = new PrintWriter(new BufferedWriter(new OutputStreamWriter(STDOUT, "US-ASCII"), 1 << 16));
        new Client188();
        for (int state = 1; state < 4096; state++) {
            if (Client188.state(state) != null) {
                REGISTERED.add(state);
            }
        }
        out.println("mc188entities 1");
        for (long seed = first; seed < first + count; seed++) {
            new EntityOracle(seed, ticks, out).run();
        }
        out.println("end");
        out.flush();
        System.err.println("pistons " + pushes + ", entities before a moving block " + pushed + ", before slime " + launched);
        for (Map.Entry<String, Integer> e : THROWN.entrySet()) {
            System.err.println("thrown " + e.getValue() + " " + e.getKey());
        }
    }
}
