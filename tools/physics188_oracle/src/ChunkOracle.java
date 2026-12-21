import io.netty.buffer.ByteBuf;
import io.netty.buffer.Unpooled;
import java.io.PrintStream;
import java.lang.reflect.Field;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Random;
import java.util.TreeMap;
import net.minecraft.block.Block;
import net.minecraft.block.ITileEntityProvider;
import net.minecraft.block.state.IBlockState;
import net.minecraft.client.renderer.DestroyBlockProgress;
import net.minecraft.client.renderer.RenderGlobal;
import net.minecraft.nbt.NBTTagCompound;
import net.minecraft.network.PacketBuffer;
import net.minecraft.tileentity.TileEntity;
import net.minecraft.tileentity.TileEntitySign;
import net.minecraft.util.BlockPos;
import net.minecraft.util.ChatComponentText;
import net.minecraft.util.IChatComponent;
import net.minecraft.world.border.WorldBorder;
import net.minecraft.world.chunk.Chunk;
import net.minecraft.world.chunk.NibbleArray;
import net.minecraft.world.chunk.storage.ExtendedBlockStorage;

/**
 * Random chunk packets, block changes, explosions and world ticks on the
 * vanilla client's own WorldClient, with what it holds after each of them.
 *
 * Usage: java ChunkOracle FIRST_SEED COUNT STEPS [STEP CHUNK_X SECTION CHUNK_Z]
 * The last four print one section after one step (counted in "." lines) to
 * stderr, to look into a difference.
 *
 * mc188chunk 1
 * case SEED DIMENSION BASE_X BASE_Z      a new world; chunks BASE..BASE+4
 * k TIME                                 the clock of the border
 * p ID HEX                               a packet ("-" for an empty body)
 * t SEED X Y Z                           World.rand, the player, one tick
 * after each p and t, what changed:
 * d X SECTION Z HASH                     blocks and light of a section
 * b X Z HASH                             biomes of a chunk
 * e X Y Z VALUE                          what a packet gave a block entity, or
 *                                        "?" for one that is not the block's
 * i ...                                  time, weather, border, cracks
 * .                                      end of the step
 * end COUNT
 */
public final class ChunkOracle {
    private static final int SIZE = 5;
    private static final PrintStream OUT = new PrintStream(new java.io.BufferedOutputStream(
        new java.io.FileOutputStream(java.io.FileDescriptor.out), 1 << 16), false);
    private static final int[] STATES;
    private static final int[] TILES;
    private static final int[] NOTABLE;

    static {
        Client188.unsafe(); /* registers the blocks */
        List<Integer> states = new ArrayList<Integer>();
        List<Integer> tiles = new ArrayList<Integer>();
        List<Integer> notable = new ArrayList<Integer>();
        for (Object o : Block.BLOCK_STATE_IDS) {
            IBlockState state = (IBlockState) o;
            int raw = Block.BLOCK_STATE_IDS.get(state);
            Block block = state.getBlock();
            states.add(raw);
            if (block instanceof ITileEntityProvider) tiles.add(raw);
            int opacity = block.getLightOpacity();
            if (block.getLightValue() > 0 || opacity != 0 && opacity != 255) notable.add(raw);
        }
        STATES = array(states);
        TILES = array(tiles);
        NOTABLE = array(notable);
    }

    private final Random random;
    private final Client188 client;
    private final int dimension;
    private final int baseX;
    private final int baseZ;
    private final RenderGlobal cracks;
    private final Map<Integer, DestroyBlockProgress> damaged = new HashMap<Integer, DestroyBlockProgress>();
    private final int ground;
    private final int[] biomeValues;
    private final long[] sections = new long[SIZE * SIZE * 16];
    private final long[] biomes = new long[SIZE * SIZE];
    private final Map<BlockPos, String> tiles = new TreeMap<BlockPos, String>();
    private String info = "";
    private final int[] dump;
    private int printed;
    private long clock = 1000L;
    private long borderStart;
    private long borderEnd;
    private double playerX;
    private double playerY = 64.0;
    private double playerZ;

    private ChunkOracle(long seed, int[] dump) throws Exception {
        this.dump = dump;
        random = new Random(seed * 7919L + 17L);
        int pick = random.nextInt(8);
        dimension = pick == 0 ? -1 : pick == 1 ? 1 : 0;
        client = new Client188(dimension);
        int[] bases = {0, 0, -3, -2, 7, -40, 1875000 - 3, -1875000 - 1};
        baseX = bases[random.nextInt(bases.length)];
        baseZ = bases[random.nextInt(bases.length)];
        ground = random.nextInt(6) == 0 ? 0 : 1 + random.nextInt(60);
        biomeValues = new int[] {random.nextInt(255), random.nextInt(40), dimension == 0 ? 7 : 255};
        cracks = (RenderGlobal) Client188.unsafe().allocateInstance(RenderGlobal.class);
        Client188.set(RenderGlobal.class, cracks, "damagedBlocks", damaged);
        playerX = (baseX + 2) * 16 + 8.5;
        playerZ = (baseZ + 2) * 16 + 8.5;
        client.join(playerX, playerY, playerZ);
    }

    private void run(long seed, int steps) throws Exception {
        OUT.println("case " + seed + " " + dimension + " " + baseX + " " + baseZ);
        OUT.println("k " + clock);
        List<int[]> columns = new ArrayList<int[]>();
        for (int x = 0; x < SIZE; x++) {
            for (int z = 0; z < SIZE; z++) {
                if (random.nextInt(12) != 0) columns.add(new int[] {baseX + x, baseZ + z});
            }
        }
        while (!columns.isEmpty()) {
            List<int[]> some = new ArrayList<int[]>();
            for (int i = 1 + random.nextInt(8); i > 0 && !columns.isEmpty(); i--) {
                some.add(columns.remove(random.nextInt(columns.size())));
            }
            bulk(some);
        }
        for (int step = 0; step < steps; step++) {
            if (random.nextInt(4) == 0) {
                clock += random.nextInt(400);
                OUT.println("k " + clock);
            }
            step();
            print();
        }
    }

    private void step() throws Exception {
        switch (random.nextInt(24)) {
            case 0:
                chunk(true, sectionMask());
                break;
            case 1:
                chunk(false, random.nextInt(65536) & random.nextInt(65536) & 4095);
                break;
            case 2:
                if (random.nextInt(3) == 0) chunk(true, 0);
                else chunk(false, random.nextInt(4) == 0 ? 0 : 1 << random.nextInt(6));
                break;
            case 3:
                List<int[]> some = new ArrayList<int[]>();
                for (int i = random.nextInt(3); i >= 0; i--) some.add(new int[] {chunkX(), chunkZ()});
                bulk(some);
                break;
            case 4:
            case 5:
                multiBlockChange();
                break;
            case 6:
                explosion();
                break;
            case 7:
                signOrTile();
                break;
            case 8:
                other();
                break;
            case 9:
                border();
                break;
            case 10:
            case 11:
            case 12:
            case 13:
            case 14:
            case 15:
                tick();
                break;
            default:
                int[] pos = position();
                PacketBuffer body = buffer();
                body.writeBlockPos(new BlockPos(pos[0], pos[1], pos[2]));
                body.writeVarIntToBuffer(state());
                send(0x23, body);
                break;
        }
    }

    private int chunkX() {
        return baseX + random.nextInt(SIZE);
    }

    private int chunkZ() {
        return baseZ + random.nextInt(SIZE);
    }

    private int sectionMask() {
        int mask = (1 << 1 + (ground >> 4)) - 1;
        if (random.nextInt(5) == 0) mask |= 1 << random.nextInt(16);
        if (random.nextInt(12) == 0) mask &= random.nextInt(65536);
        return mask;
    }

    /** Near the surface, and mostly in the middle: light needs 17 loaded blocks around. */
    private int[] position() {
        int margin = random.nextInt(4) == 0 ? 0 : 18;
        int x = baseX * 16 + margin + random.nextInt(80 - 2 * margin);
        int z = baseZ * 16 + margin + random.nextInt(80 - 2 * margin);
        int y = ground + random.nextInt(12) - 6;
        int pick = random.nextInt(24);
        if (pick == 0) y = random.nextInt(256);
        else if (pick == 1) y = 250 + random.nextInt(8);
        else if (pick == 2) y = random.nextInt(4) - 1;
        else if (pick < 6) y = ground + random.nextInt(40);
        return new int[] {x, y, z};
    }

    private int state() {
        switch (random.nextInt(10)) {
            case 0:
            case 1:
            case 2:
                return 0;
            case 3:
            case 4:
                return NOTABLE[random.nextInt(NOTABLE.length)];
            case 5:
                return TILES[random.nextInt(TILES.length)];
            case 6:
                return random.nextInt(8) == 0 ? random.nextInt(70000) - 100 : 1 << 4;
            case 7:
                return 1 << 4;
            default:
                return STATES[random.nextInt(STATES.length)];
        }
    }

    /** The arrays of a column, in the order of S21. */
    private void column(ByteBuf out, int mask, boolean sky, boolean full) {
        int kind = random.nextInt(8);
        int count = Integer.bitCount(mask);
        byte[] states = new byte[count * 8192];
        byte[] block = new byte[count * 2048];
        byte[] above = new byte[count * 2048];
        int filler = random.nextInt(3) == 0 ? STATES[random.nextInt(STATES.length)] : 16;
        int density = random.nextInt(4) == 0 ? 2 : 60;
        int[] heights = new int[256];
        for (int i = 0; i < 256; i++) heights[i] = ground + random.nextInt(3) - random.nextInt(3);
        int at = 0;
        for (int section = 0; section < 16; section++) {
            if ((mask >> section & 1) == 0) continue;
            for (int i = 0; i < 4096; i++) {
                int y = section * 16 + (i >> 8);
                int value = y < heights[i & 255] ? filler : 0;
                if (kind == 0) value = random.nextInt(4) == 0 ? random.nextInt(65536) : state();
                else if (kind != 1 && random.nextInt(density) == 0) value = state();
                states[at * 8192 + i * 2] = (byte) value;
                states[at * 8192 + i * 2 + 1] = (byte) (value >> 8);
            }
            at++;
        }
        if (kind <= 2) {
            random.nextBytes(block);
        }
        if (kind == 0 || kind == 3) {
            random.nextBytes(above);
        } else {
            at = 0;
            for (int section = 0; section < 16; section++) {
                if ((mask >> section & 1) == 0) continue;
                for (int i = 0; i < 4096; i++) {
                    if (section * 16 + (i >> 8) >= heights[i & 255]) {
                        above[at * 2048 + (i >> 1)] |= (byte) (15 << (i & 1) * 4);
                    }
                }
                at++;
            }
        }
        out.writeBytes(states);
        out.writeBytes(block);
        if (sky) out.writeBytes(above);
        if (full) {
            byte[] ids = new byte[256];
            int other = random.nextInt(3) == 0 ? 8 : 1000;
            for (int i = 0; i < 256; i++) {
                ids[i] = (byte) biomeValues[random.nextInt(other) == 0 ? random.nextInt(3) : 0];
            }
            out.writeBytes(ids);
        }
    }

    private boolean packetSky() {
        return (dimension == 0) != (random.nextInt(30) == 0);
    }

    private void chunk(boolean full, int mask) throws Exception {
        ByteBuf data = Unpooled.buffer();
        column(data, mask, packetSky(), full);
        if (random.nextInt(40) == 0) data.writerIndex(random.nextInt(data.writerIndex() + 1));
        PacketBuffer body = buffer();
        body.writeInt(chunkX());
        body.writeInt(chunkZ());
        body.writeBoolean(full);
        body.writeShort(mask);
        body.writeVarIntToBuffer(data.readableBytes());
        body.writeBytes(data);
        send(0x21, body);
    }

    private void bulk(List<int[]> columns) throws Exception {
        boolean sky = packetSky();
        PacketBuffer body = buffer();
        body.writeBoolean(sky);
        body.writeVarIntToBuffer(columns.size());
        ByteBuf data = Unpooled.buffer();
        for (int[] at : columns) {
            int mask = sectionMask();
            body.writeInt(at[0]);
            body.writeInt(at[1]);
            body.writeShort(mask);
            column(data, mask, sky, true);
        }
        body.writeBytes(data);
        send(0x26, body);
    }

    private void multiBlockChange() throws Exception {
        PacketBuffer body = buffer();
        body.writeInt(chunkX());
        body.writeInt(chunkZ());
        int count = random.nextInt(3) == 0 ? random.nextInt(40) : random.nextInt(6);
        body.writeVarIntToBuffer(count);
        for (int i = 0; i < count; i++) {
            int y = Math.max(0, position()[1]) & 255;
            body.writeShort(random.nextInt(16) << 12 | random.nextInt(16) << 8 | y);
            body.writeVarIntToBuffer(state());
        }
        send(0x22, body);
    }

    private void explosion() throws Exception {
        PacketBuffer body = buffer();
        int[] center = position();
        for (int i = 0; i < 3; i++) body.writeFloat(center[i] + random.nextFloat());
        body.writeFloat(random.nextFloat() * 5.0F);
        int count = random.nextInt(4) == 0 ? random.nextInt(100) : random.nextInt(12);
        body.writeInt(count);
        for (int i = 0; i < count * 3; i++) body.writeByte(random.nextInt(9) - 4);
        for (int i = 0; i < 3; i++) body.writeFloat(0.0F);
        send(0x27, body);
    }

    private void signOrTile() throws Exception {
        int[] at = position();
        BlockPos pos = new BlockPos(at[0], Math.max(0, Math.min(255, at[1])), at[2]);
        if (!tiles.isEmpty() && random.nextInt(3) == 0) {
            pos = new ArrayList<BlockPos>(tiles.keySet()).get(random.nextInt(tiles.size()));
        }
        int type = random.nextInt(9);
        int[] blocks = {63, 52, 137, 138, 144, 140, 176};
        if (random.nextInt(4) != 0) {
            PacketBuffer change = buffer();
            change.writeBlockPos(pos);
            int block = type < 7 ? blocks[type] : 68;
            int meta = block == 68 ? 2 + random.nextInt(4) : block == 144 ? 1 : 0;
            change.writeVarIntToBuffer(block << 4 | meta);
            send(0x23, change);
            print();
        }
        tiles.put(pos, tiles.containsKey(pos) ? tiles.get(pos) : "0");
        PacketBuffer body = buffer();
        body.writeBlockPos(pos);
        if (type == 0 || type > 6) {
            if (random.nextInt(3) == 0) comparator(pos);
            String[] words = {"", "a", "b \\" + "\"c\\" + "\"", "è €", "😀!"};
            for (int i = 0; i < 4; i++) {
                body.writeChatComponent(new ChatComponentText(words[random.nextInt(words.length)]));
            }
            send(0x33, body);
            return;
        }
        NBTTagCompound nbt = new NBTTagCompound();
        int value = 1 + random.nextInt(15);
        if (type == 1) { /* Delay would count down, and nothing is kept without a mob */
            nbt.setString("EntityId", "Zombie");
            nbt.setShort("SpawnRange", (short) (value == 4 ? 20 : value));
        }
        if (type == 2) nbt.setInteger("SuccessCount", value);
        if (type == 3) nbt.setInteger("Levels", value % 5);
        if (type == 4) nbt.setByte("Rot", (byte) value);
        if (type == 5) nbt.setInteger("Data", 16 + value); /* more than a pot's own */
        if (type == 6) nbt.setInteger("Base", value);
        body.writeByte(random.nextInt(10) == 0 ? random.nextInt(9) : type);
        body.writeNBTTagCompoundToBuffer(random.nextInt(20) == 0 ? null : nbt);
        send(0x35, body);
    }

    /** A comparator that the sign next to it updates, on what may not carry it. */
    private void comparator(BlockPos sign) throws Exception {
        if (sign.getY() == 0) return;
        int[][] sides = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
        int[] side = sides[random.nextInt(4)];
        int distance = 1 + random.nextInt(2);
        int[] supports = {1, 20, 44, 44, 78, 78, 126, 154, 182, 53, 80, 0};
        int support = supports[random.nextInt(supports.length)];
        BlockPos at = sign.add(side[0] * distance, 0, side[1] * distance);
        change(at.down(), random.nextInt(4) == 0 ? state() : support << 4 | random.nextInt(16));
        if (distance == 2) {
            change(sign.add(side[0], 0, side[1]), random.nextInt(4) == 0 ? state() : 1 << 4);
        }
        change(at, (149 + random.nextInt(2)) << 4 | random.nextInt(16));
    }

    private void change(BlockPos pos, int state) throws Exception {
        PacketBuffer body = buffer();
        body.writeBlockPos(pos);
        body.writeVarIntToBuffer(state);
        send(0x23, body);
        print();
    }

    private void other() throws Exception {
        PacketBuffer body = buffer();
        switch (random.nextInt(5)) {
            case 0:
                body.writeLong(random.nextInt(100000));
                body.writeLong(random.nextInt(48000) - 24000);
                send(0x03, body);
                break;
            case 1:
                body.writeBlockPos(new BlockPos(position()[0], 70, position()[2]));
                send(0x05, body);
                break;
            case 2:
                body.writeByte(new int[] {1, 2, 7, 8, 6}[random.nextInt(5)]);
                body.writeFloat(random.nextFloat());
                send(0x2B, body);
                break;
            case 3:
                body.writeByte(random.nextInt(6));
                send(0x41, body);
                break;
            default:
                int[] pos = position();
                body.writeVarIntToBuffer(random.nextInt(4) - 1);
                body.writeBlockPos(new BlockPos(pos[0], pos[1], pos[2]));
                body.writeByte(random.nextInt(4) == 0 ? 10 + random.nextInt(246) : random.nextInt(10));
                send(0x25, body);
                break;
        }
    }

    private void border() throws Exception {
        PacketBuffer body = buffer();
        int action = random.nextInt(6);
        int time = random.nextInt(8) == 0 ? -5 : random.nextInt(4) * random.nextInt(2000);
        body.writeVarIntToBuffer(action);
        if (action == 2 || action == 3) {
            body.writeDouble(random.nextInt(200) - 100.5);
            body.writeDouble(random.nextGaussian() * 1.0E7);
        }
        if (action == 1 || action == 3) body.writeDouble(random.nextInt(3) == 0 ? 6.0E7 : random.nextInt(500));
        if (action == 0 || action == 1 || action == 3) body.writeDouble(random.nextInt(500) + random.nextDouble());
        if (action == 1 || action == 3) body.writeVarLong(time);
        if (action == 3) body.writeVarIntToBuffer(random.nextInt(2) == 0 ? 29999984 : random.nextInt(1000));
        if (action == 3 || action == 5) body.writeVarIntToBuffer(random.nextInt(50));
        if (action == 3 || action == 4) body.writeVarIntToBuffer(random.nextInt(50));
        send(0x44, body);
        if (action == 1 || action == 3) {
            borderStart = clock;
            borderEnd = clock + time;
        }
    }

    private void tick() throws Exception {
        if (random.nextInt(6) == 0) {
            playerX += random.nextInt(64) - 32;
            playerZ += random.nextInt(64) - 32;
            playerY = ground + random.nextInt(20) - 5;
        }
        /* the last lets cracks run out */
        int repeat = random.nextInt(8) == 0 ? 20 : random.nextInt(150) == 0 ? 450 : 1;
        while (repeat-- > 0) {
            long seed = random.nextLong();
            client.player.setPosition(playerX, playerY, playerZ);
            client.world.rand.setSeed(seed);
            OUT.println("t " + seed + " " + playerX + " " + playerY + " " + playerZ);
            cracks.updateClouds();
            client.world.tick();
            if (repeat > 0) print();
        }
    }

    private static PacketBuffer buffer() {
        return new PacketBuffer(Unpooled.buffer());
    }

    private void send(int id, PacketBuffer body) throws Exception {
        byte[] bytes = new byte[body.readableBytes()];
        body.readBytes(bytes);
        StringBuilder line = new StringBuilder(bytes.length * 2 + 16).append("p ").append(id).append(' ');
        if (bytes.length == 0) line.append('-');
        for (byte b : bytes) {
            line.append(Character.forDigit(b >> 4 & 15, 16)).append(Character.forDigit(b & 15, 16));
        }
        OUT.println(line);
        if (id == 0x25) {
            PacketBuffer copy = new PacketBuffer(Unpooled.wrappedBuffer(bytes));
            int breaker = copy.readVarIntFromBuffer();
            cracks.sendBlockBreakProgress(breaker, copy.readBlockPos(), copy.readUnsignedByte());
        }
        client.receive(id, bytes);
    }

    /* ---- what the client holds ---- */

    private static long mix(long hash, long value) {
        return (hash ^ value) * 0x100000001B3L;
    }

    private long section(Chunk chunk, int index, boolean valid) {
        ExtendedBlockStorage storage = chunk.getBlockStorageArray()[index];
        int[] heights = chunk.getHeightMap();
        NibbleArray block = storage == null ? null : storage.getBlocklightArray();
        NibbleArray sky = storage == null ? null : storage.getSkylightArray();
        long hash = 0xCBF29CE484222325L;
        for (int i = 0; i < 4096; i++) {
            int state = 0;
            if (storage != null && valid) {
                IBlockState value = Block.BLOCK_STATE_IDS.getByValue(storage.getData()[i]);
                state = value == null ? 0 : storage.getData()[i];
            }
            int blockLight = 0;
            int skyLight = 15;
            if (!chunk.isEmpty() && valid) {
                if (storage == null) {
                    skyLight = index * 16 + (i >> 8) >= heights[i & 255] ? 15 : 0;
                } else {
                    blockLight = block.get(i & 15, i >> 8, i >> 4 & 15);
                    skyLight = dimension != 0 ? 0 : sky.get(i & 15, i >> 8, i >> 4 & 15);
                }
            }
            hash = mix(hash, state << 8 | blockLight << 4 | skyLight);
        }
        return hash;
    }

    private void print() throws Exception {
        for (int i = 0; i < SIZE * SIZE; i++) {
            int x = baseX + i % SIZE;
            int z = baseZ + i / SIZE;
            Chunk chunk = client.world.getChunkFromChunkCoords(x, z);
            for (int index = 0; index < 16; index++) {
                long hash = section(chunk, index, inside(x * 16, z * 16));
                if (hash != sections[i * 16 + index]) {
                    sections[i * 16 + index] = hash;
                    OUT.println("d " + x + " " + index + " " + z + " " + Long.toHexString(hash));
                }
            }
            long hash = 0xCBF29CE484222325L;
            for (int cell = 0; cell < 256; cell++) {
                hash = mix(hash, biome(chunk, x * 16 + (cell & 15), z * 16 + (cell >> 4)));
            }
            if (hash != biomes[i]) {
                biomes[i] = hash;
                OUT.println("b " + x + " " + z + " " + Long.toHexString(hash));
            }
        }
        for (Map.Entry<BlockPos, String> entry : tiles.entrySet()) {
            BlockPos pos = entry.getKey();
            String value = tile(client.world.getChunkFromBlockCoords(pos), pos);
            if (!value.equals(entry.getValue())) {
                entry.setValue(value);
                OUT.println("e " + pos.getX() + " " + pos.getY() + " " + pos.getZ() + " " + value);
            }
        }
        String now = info();
        if (!now.equals(info)) {
            info = now;
            OUT.println("i " + now);
        }
        OUT.println(".");
        if (dump != null && dump[0] == printed) dump(dump[1], dump[2], dump[3]);
        printed++;
    }

    /** The overworld's own generator, with seed 0, is not ported: plains. */
    private int biome(Chunk chunk, int x, int z) {
        if (dimension == 0 && (chunk.getBiomeArray()[(z & 15) << 4 | x & 15] == -1 || !inside(x, z))) {
            return 1;
        }
        return client.world.getBiomeGenForCoords(new BlockPos(x, 64, z)).biomeID;
    }

    /** World.isValid, but for the height. */
    private static boolean inside(int x, int z) {
        return x >= -30000000 && z >= -30000000 && x < 30000000 && z < 30000000;
    }

    /** "?" for what another block left: the replay finds the key by the block. */
    private static String tile(Chunk chunk, BlockPos pos) {
        TileEntity tile = chunk.getTileEntityMap().get(pos);
        if (tile == null) return "0";
        IBlockState state = chunk.getBlockState(pos);
        TileEntity own = state.getBlock() instanceof ITileEntityProvider
            ? ((ITileEntityProvider) state.getBlock()).createNewTileEntity(chunk.getWorld(),
                state.getBlock().getMetaFromState(state)) : null;
        if (own == null || own.getClass() != tile.getClass()) return "?";
        NBTTagCompound nbt = new NBTTagCompound();
        if (tile instanceof TileEntitySign) {
            StringBuilder text = new StringBuilder();
            for (IChatComponent line : ((TileEntitySign) tile).signText) {
                if (line == null) return "0";
                String json = IChatComponent.Serializer.componentToJson(line);
                for (int i = 0; i < json.length(); i++) text.append(Integer.toHexString(json.charAt(i))).append('.');
                text.append('/');
            }
            return text.toString().equals("22.22./22.22./22.22./22.22./") ? "0" : text.toString();
        }
        tile.writeToNBT(nbt);
        String name = tile.getClass().getSimpleName().substring(10);
        String[] keys = {"MobSpawner", "SpawnRange", "CommandBlock", "SuccessCount", "Beacon", "Levels",
            "Skull", "Rot", "FlowerPot", "Data", "Banner", "Base"};
        for (int i = 0; i < keys.length; i += 2) {
            if (!name.equals(keys[i])) continue;
            int value = nbt.getInteger(keys[i + 1]);
            /* a pot without a packet holds what its block's metadata says */
            if (name.equals("FlowerPot") && value > 0 && value < 16) return "?";
            return i == 0 && value == 4 || value <= 0 ? "0" : keys[i + 1] + "=" + value;
        }
        return "0";
    }

    private static String hex(double value) {
        return Long.toHexString(Double.doubleToLongBits(value));
    }

    /** The border at the case's clock: its two times are moved onto the real one. */
    private String borderNow() throws Exception {
        WorldBorder border = client.world.getWorldBorder();
        Field start = Client188.field(WorldBorder.class, "startTime");
        Field end = Client188.field(WorldBorder.class, "endTime");
        Field from = Client188.field(WorldBorder.class, "startDiameter");
        while (true) {
            double diameter = from.getDouble(border);
            long now = System.currentTimeMillis();
            start.setLong(border, now - (clock - borderStart));
            end.setLong(border, now - (clock - borderEnd));
            String sides = hex(border.minX()) + " " + hex(border.minZ()) + " " + hex(border.maxX()) + " "
                + hex(border.maxZ()) + " " + hex(border.getDiameter()) + " " + hex(border.getTargetSize())
                + " " + border.getTimeUntilTarget();
            if (System.currentTimeMillis() == now) {
                return sides + " " + border.getWarningTime() + " " + border.getWarningDistance();
            }
            from.setDouble(border, diameter);
        }
    }

    private String info() throws Exception {
        StringBuilder sb = new StringBuilder();
        sb.append(client.world.getTotalWorldTime()).append(' ').append(client.world.getWorldTime()).append(' ');
        sb.append(client.world.getGameRules().getBoolean("doDaylightCycle") ? 1 : 0).append(' ');
        sb.append(Integer.toHexString(Float.floatToIntBits(client.world.getRainStrength(1.0F)))).append(' ');
        float thunder = Client188.field(net.minecraft.world.World.class, "thunderingStrength").getFloat(client.world);
        sb.append(Integer.toHexString(Float.floatToIntBits(thunder))).append(' ');
        BlockPos spawn = new BlockPos(client.world.getWorldInfo().getSpawnX(),
            client.world.getWorldInfo().getSpawnY(), client.world.getWorldInfo().getSpawnZ());
        sb.append(spawn.getX()).append(' ').append(spawn.getY()).append(' ').append(spawn.getZ()).append(' ');
        sb.append(client.world.getDifficulty().getDifficultyId()).append(' ').append(borderNow());
        for (Map.Entry<Integer, DestroyBlockProgress> entry : new TreeMap<Integer, DestroyBlockProgress>(damaged).entrySet()) {
            BlockPos pos = entry.getValue().getPosition();
            sb.append(' ').append(entry.getKey()).append(',').append(pos.getX()).append(',').append(pos.getY());
            sb.append(',').append(pos.getZ()).append(',').append(entry.getValue().getPartialBlockDamage());
        }
        return sb.toString();
    }

    private void dump(int x, int index, int z) {
        Chunk chunk = client.world.getChunkFromChunkCoords(x, z);
        ExtendedBlockStorage storage = chunk.getBlockStorageArray()[index];
        for (int i = 0; i < 4096; i++) {
            BlockPos pos = new BlockPos(x * 16 + (i & 15), index * 16 + (i >> 8), z * 16 + (i >> 4 & 15));
            System.err.println(pos.getX() + " " + pos.getY() + " " + pos.getZ() + " "
                + client.getRaw(pos.getX(), pos.getY(), pos.getZ()) + " "
                + client.world.getLightFor(net.minecraft.world.EnumSkyBlock.BLOCK, pos) + " "
                + client.world.getLightFor(net.minecraft.world.EnumSkyBlock.SKY, pos));
        }
        System.err.println("storage " + (storage != null) + " empty " + chunk.isEmpty());
    }

    private static int[] array(List<Integer> list) {
        int[] values = new int[list.size()];
        for (int i = 0; i < values.length; i++) values[i] = list.get(i);
        return values;
    }

    public static void main(String[] args) throws Exception {
        long first = Long.parseLong(args[0]);
        int count = Integer.parseInt(args[1]);
        int steps = Integer.parseInt(args[2]);
        int[] dump = null;
        if (args.length == 7) {
            dump = new int[4];
            for (int i = 0; i < 4; i++) dump[i] = Integer.parseInt(args[3 + i]);
        }
        OUT.println("mc188chunk 1");
        for (int i = 0; i < count; i++) new ChunkOracle(first + i, dump).run(first + i, steps);
        OUT.println("end " + count);
        OUT.flush();
        if (OUT.checkError()) System.exit(1);
    }
}
