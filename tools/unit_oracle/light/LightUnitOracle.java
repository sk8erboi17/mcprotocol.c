/*
 * Expected values of tests/medium_light_test.c (its GENERATED light region),
 * computed by Mojang's 26.3 light engine and by fastutil 8.5.18. Run by
 * tools/unit_oracle/light/run.sh; it only drives classes of the 26.3
 * classpath, no Mojang code is part of the repository.
 *
 * It writes, in order:
 * - lt_props: the light properties of the block states the scenarios use
 *   (BlockState.getLightEmission, getLightDampening, canOcclude,
 *   useShapeForLightOcclusion, propagatesSkylightDown) and, per Direction, an
 *   id for the shape getFaceOcclusionShape returns;
 * - lt_face_occludes: Shapes.faceShapeOccludes over those shape ids;
 * - LT_STATE_BEDROCK, the state id of Blocks.BEDROCK's default state;
 * - one lt_<scenario> op list per scenario: a LevelLightEngine driven the
 *   way the client drives it (block changes, ClientLevel light queue, light
 *   packets), with probes and region checksums of its light values, and
 *   the chunk and light packets a server-side LevelLightEngine produced;
 * - lt_set_orders and LT_SET_REUSE_FNV: iteration orders of
 *   LongOpenHashSet(512, 0.5F).
 *
 * Chunk columns are real ProtoChunks. A client column is past
 * INITIALIZE_LIGHT with the client engine attached, so its setBlockState
 * runs the light part of LevelChunk.setBlockState (section emptiness,
 * ChunkSkyLightSources, checkBlock). Server columns only hold blocks; their
 * light comes from a separate LevelLightEngine when a packet is built.
 *
 * Usage: java LightUnitOracle <output file>
 */

import io.netty.buffer.ByteBuf;
import io.netty.buffer.Unpooled;
import it.unimi.dsi.fastutil.longs.LongIterator;
import it.unimi.dsi.fastutil.longs.LongOpenHashSet;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.BitSet;
import java.util.Comparator;
import java.util.HashMap;
import java.util.Iterator;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Random;
import net.minecraft.SharedConstants;
import net.minecraft.commands.arguments.blocks.BlockStateParser;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Direction;
import net.minecraft.core.Holder;
import net.minecraft.core.IdMapper;
import net.minecraft.core.SectionPos;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.network.FriendlyByteBuf;
import net.minecraft.network.protocol.game.ClientboundForgetLevelChunkPacket;
import net.minecraft.network.protocol.game.ClientboundLightUpdatePacket;
import net.minecraft.network.protocol.game.ClientboundLightUpdatePacketData;
import net.minecraft.server.Bootstrap;
import net.minecraft.world.level.BlockGetter;
import net.minecraft.world.level.ChunkPos;
import net.minecraft.world.level.LevelHeightAccessor;
import net.minecraft.world.level.LightLayer;
import net.minecraft.world.level.biome.Biome;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.Blocks;
import net.minecraft.world.level.block.entity.BlockEntity;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.chunk.DataLayer;
import net.minecraft.world.level.chunk.LevelChunkSection;
import net.minecraft.world.level.chunk.LightChunk;
import net.minecraft.world.level.chunk.LightChunkGetter;
import net.minecraft.world.level.chunk.PalettedContainerFactory;
import net.minecraft.world.level.chunk.ProtoChunk;
import net.minecraft.world.level.chunk.Strategy;
import net.minecraft.world.level.chunk.UpgradeData;
import net.minecraft.world.level.chunk.status.ChunkStatus;
import net.minecraft.world.level.lighting.LevelLightEngine;
import net.minecraft.world.level.material.FluidState;
import net.minecraft.world.phys.shapes.BooleanOp;
import net.minecraft.world.phys.shapes.Shapes;
import net.minecraft.world.phys.shapes.VoxelShape;

public final class LightUnitOracle {
    /* the dimension of the current scenario */
    static int minY;
    static int height;
    static LevelHeightAccessor heightAccessor;
    static PalettedContainerFactory containers;

    /* the op lists, and the states they use (for lt_props), in first-use order */
    static final StringBuilder ops = new StringBuilder();
    static final Map<Integer, BlockState> usedStates = new LinkedHashMap<>();

    static BlockState state(final String text) throws Exception {
        BlockState state = BlockStateParser.parseForBlock(BuiltInRegistries.BLOCK, text, false).blockState();
        usedStates.put(Block.getId(state), state);
        return state;
    }

    // ------------------------------------------------------------ columns

    /* the level the engines read their height range from: every block air */
    static final BlockGetter AIR_LEVEL = new BlockGetter() {
        @Override
        public BlockEntity getBlockEntity(final BlockPos pos) {
            return null;
        }

        @Override
        public BlockState getBlockState(final BlockPos pos) {
            return Blocks.AIR.defaultBlockState();
        }

        @Override
        public FluidState getFluidState(final BlockPos pos) {
            return this.getBlockState(pos).getFluidState();
        }

        @Override
        public int getHeight() {
            return height;
        }

        @Override
        public int getMinY() {
            return minY;
        }
    };

    /* The chunk columns of one side. In an arena every column exists (made
     * when first asked for); otherwise only the columns put in. New client
     * columns get the client engine (see newColumn). */
    static final class Columns implements LightChunkGetter {
        final Map<Long, ProtoChunk> chunks = new HashMap<>();
        final boolean arena;
        LevelLightEngine engine;

        Columns(final boolean arena) {
            this.arena = arena;
        }

        ProtoChunk get(final int x, final int z) {
            ProtoChunk chunk = this.chunks.get(ChunkPos.pack(x, z));
            if (chunk == null && this.arena) {
                chunk = this.newColumn(x, z);
                this.chunks.put(ChunkPos.pack(x, z), chunk);
            }
            return chunk;
        }

        ProtoChunk getOrCreate(final int x, final int z) {
            ProtoChunk chunk = this.chunks.get(ChunkPos.pack(x, z));
            if (chunk == null) {
                chunk = this.newColumn(x, z);
                this.chunks.put(ChunkPos.pack(x, z), chunk);
            }
            return chunk;
        }

        ProtoChunk newColumn(final int x, final int z) {
            ProtoChunk chunk = new ProtoChunk(new ChunkPos(x, z), UpgradeData.EMPTY, heightAccessor, containers, null);
            if (this.engine != null) {
                // a lit client column: setBlockState feeds the engine
                chunk.setPersistedStatus(ChunkStatus.INITIALIZE_LIGHT);
                chunk.setLightEngine(this.engine);
            }
            return chunk;
        }

        @Override
        public LightChunk getChunkForLighting(final int x, final int z) {
            return this.get(x, z);
        }

        @Override
        public BlockGetter getLevel() {
            return AIR_LEVEL;
        }
    }

    static Columns client;
    static Columns server;
    static LevelLightEngine engine;
    /* ClientLevel.lightUpdateQueue */
    static final ArrayDeque<Runnable> lightQueue = new ArrayDeque<>();

    /* a block change on the client (ClientLevel.setBlock: LevelChunk.setBlockState);
     * a change in a column the client does not have is dropped */
    static void clientSet(final int x, final int y, final int z, final BlockState state) {
        ProtoChunk chunk = client.get(x >> 4, z >> 4);
        if (chunk != null) {
            chunk.setBlockState(new BlockPos(x, y, z), state, Block.UPDATE_ALL);
        }
    }

    /* a block of the server's world, written straight into its section */
    static void serverSet(final int x, final int y, final int z, final BlockState state) {
        ProtoChunk chunk = server.getOrCreate(x >> 4, z >> 4);
        chunk.getSection(chunk.getSectionIndex(y)).setBlockState(x & 15, y & 15, z & 15, state);
    }

    /* The server's light at this point: a new LevelLightEngine over the
     * server columns (in ChunkPos.pack order), their sky light sources
     * initialized and their non-empty sections marked, then every column's
     * light sources propagated and all updates run. */
    static LevelLightEngine serverLight() {
        LevelLightEngine light = new LevelLightEngine(server, true, skyScenario);
        List<ProtoChunk> columns = new ArrayList<>(server.chunks.values());
        columns.sort(Comparator.comparingLong(chunk -> chunk.getPos().pack()));
        for (ProtoChunk chunk : columns) {
            chunk.initializeLightSources();
            LevelChunkSection[] sections = chunk.getSections();
            for (int i = 0; i < sections.length; i++) {
                if (!sections[i].hasOnlyAir()) {
                    light.updateSectionStatus(SectionPos.of(chunk.getPos(), chunk.getSectionYFromSectionIndex(i)), false);
                }
            }
        }
        for (ProtoChunk chunk : columns) {
            light.propagateLightSources(chunk.getPos());
        }
        while (light.hasLightWork()) {
            light.runLightUpdates();
        }
        return light;
    }

    // ------------------------------------------------- client light paths

    /* ClientPacketListener.applyLightData: queue each layer's sections, then enable the column */
    static void applyLightData(final int x, final int z, final ClientboundLightUpdatePacketData data) {
        queueLayer(x, z, LightLayer.SKY, data.skyYMask(), data.emptySkyYMask(), data.skyUpdates().iterator());
        queueLayer(x, z, LightLayer.BLOCK, data.blockYMask(), data.emptyBlockYMask(), data.blockUpdates().iterator());
        engine.setLightEnabled(new ChunkPos(x, z), true);
    }

    /* ClientPacketListener.readSectionList: each light section named by
     * either mask, lowest first, gets the next array when its data bit is
     * set and an all-zero layer otherwise */
    static void queueLayer(final int x, final int z, final LightLayer layer, final BitSet dataMask, final BitSet emptyMask,
        final Iterator<byte[]> arrays) {
        BitSet named = (BitSet) dataMask.clone();
        named.or(emptyMask);
        int count = engine.getLightSectionCount();
        for (int index = named.nextSetBit(0); index >= 0 && index < count; index = named.nextSetBit(index + 1)) {
            byte[] bytes = dataMask.get(index) ? arrays.next().clone() : null;
            engine.queueSectionData(layer, SectionPos.of(x, engine.getMinLightSection() + index, z),
                bytes == null ? new DataLayer() : new DataLayer(bytes));
        }
    }

    /* ClientPacketListener.enableChunkLight: every section's emptiness */
    static void enableChunkLight(final ProtoChunk chunk) {
        LevelChunkSection[] sections = chunk.getSections();
        for (int i = 0; i < sections.length; i++) {
            engine.updateSectionStatus(SectionPos.of(chunk.getPos(), chunk.getSectionYFromSectionIndex(i)), sections[i].hasOnlyAir());
        }
    }

    /* ClientLevel.update, light part: pollLightUpdates (at most
     * max(10, size / 10) tasks below 1000 queued, else all), then
     * runLightUpdates */
    static void update() {
        op("UPDATE", "0", null);
        int queued = lightQueue.size();
        int budget = queued >= 1000 ? queued : Math.max(10, queued / 10);
        for (int i = 0; i < budget && !lightQueue.isEmpty(); i++) {
            lightQueue.poll().run();
        }
        engine.runLightUpdates();
    }

    // ------------------------------------------------------------ packets

    /* A level_chunk_with_light body for a server column: x, z, no
     * heightmaps, the sections as LevelChunkSection.write writes them, no
     * block entities, then the server's light data
     * (ClientboundLightUpdatePacketData.STREAM_CODEC). The client side
     * follows ClientPacketListener.handleLevelChunkWithLight: the column is
     * replaced by one read from the section bytes (sky light sources
     * initialized, as LevelChunk.replaceWithPacketData does), and a light
     * task is queued that applies the light data, then the emptiness of the
     * column's sections. */
    static void chunkPacket(final int x, final int z) {
        LevelLightEngine light = serverLight();
        ProtoChunk serverColumn = server.getOrCreate(x, z);
        FriendlyByteBuf sectionBytes = new FriendlyByteBuf(Unpooled.buffer());
        for (LevelChunkSection section : serverColumn.getSections()) {
            section.write(sectionBytes);
        }
        byte[] sections = new byte[sectionBytes.readableBytes()];
        sectionBytes.readBytes(sections);

        FriendlyByteBuf body = new FriendlyByteBuf(Unpooled.buffer());
        body.writeInt(x);
        body.writeInt(z);
        body.writeVarInt(0);
        body.writeVarInt(sections.length);
        body.writeBytes(sections);
        body.writeVarInt(0);
        ClientboundLightUpdatePacketData lightData = new ClientboundLightUpdatePacketData(new ChunkPos(x, z), light, null, null);
        ClientboundLightUpdatePacketData.STREAM_CODEC.encode(body, lightData);
        op("CHUNK", x + ", " + z, hex(body));

        ProtoChunk column = client.newColumn(x, z);
        FriendlyByteBuf reader = new FriendlyByteBuf(Unpooled.wrappedBuffer(sections));
        for (LevelChunkSection section : column.getSections()) {
            section.read(reader);
        }
        column.initializeLightSources();
        client.chunks.put(ChunkPos.pack(x, z), column);
        FriendlyByteBuf lightBytes = new FriendlyByteBuf(Unpooled.buffer());
        ClientboundLightUpdatePacketData.STREAM_CODEC.encode(lightBytes, lightData);
        ClientboundLightUpdatePacketData received = ClientboundLightUpdatePacketData.STREAM_CODEC.decode(lightBytes);
        lightQueue.add(() -> {
            applyLightData(x, z, received);
            ProtoChunk loaded = client.chunks.get(ChunkPos.pack(x, z));
            if (loaded != null) {
                enableChunkLight(loaded);
            }
        });
    }

    /* light_update, encoded and decoded with its STREAM_CODEC; the client
     * queues applyLightData (ClientPacketListener.handleLightUpdatePacket) */
    static void lightPacket(final int x, final int z, final ClientboundLightUpdatePacketData data) {
        FriendlyByteBuf body = new FriendlyByteBuf(Unpooled.buffer());
        ClientboundLightUpdatePacket.STREAM_CODEC.encode(body, new ClientboundLightUpdatePacket(x, z, data));
        op("LIGHT", x + ", " + z, hex(body));
        ClientboundLightUpdatePacket received = ClientboundLightUpdatePacket.STREAM_CODEC.decode(body);
        lightQueue.add(() -> applyLightData(received.x(), received.z(), received.lightData()));
    }

    /* forget_level_chunk. The client drops the column, which turns its
     * light off at once (ClientChunkCache.drop, ClientLevel.unload), and
     * queues the light removal of ClientPacketListener.queueLightRemoval:
     * light off, every light section's data of both layers removed, every
     * section of the column marked empty. */
    static void forget(final int x, final int z) {
        ChunkPos pos = new ChunkPos(x, z);
        FriendlyByteBuf body = new FriendlyByteBuf(Unpooled.buffer());
        ClientboundForgetLevelChunkPacket.STREAM_CODEC.encode(body, new ClientboundForgetLevelChunkPacket(pos));
        op("FORGET", x + ", " + z, hex(body));
        if (client.chunks.remove(ChunkPos.pack(x, z)) != null) {
            engine.setLightEnabled(pos, false);
        }
        lightQueue.add(() -> {
            engine.setLightEnabled(pos, false);
            for (LightLayer layer : new LightLayer[] { LightLayer.BLOCK, LightLayer.SKY }) {
                for (int index = 0; index < engine.getLightSectionCount(); index++) {
                    engine.queueSectionData(layer, SectionPos.of(pos, engine.getMinLightSection() + index), null);
                }
            }
            for (int index = 0; index < heightAccessor.getSectionsCount(); index++) {
                engine.updateSectionStatus(SectionPos.of(pos, heightAccessor.getSectionYFromSectionIndex(index)), true);
            }
        });
    }

    // ------------------------------------------------------------ output

    /* hex where a run of four or more equal bytes is written (HHxN) */
    static String hex(final ByteBuf buf) {
        byte[] bytes = new byte[buf.readableBytes()];
        buf.getBytes(buf.readerIndex(), bytes);
        StringBuilder text = new StringBuilder();
        int i = 0;
        while (i < bytes.length) {
            int end = i;
            while (end < bytes.length && bytes[end] == bytes[i]) {
                end++;
            }
            if (end - i >= 4) {
                text.append(String.format("(%02xx%d)", bytes[i] & 255, end - i));
                i = end;
            } else {
                text.append(String.format("%02x", bytes[i] & 255));
                i++;
            }
        }
        return text.toString();
    }

    /* One op line. A hex longer than 1500 characters is split into LT_HEX
     * lines that each end outside a run token and after a whole byte. */
    static void op(final String kind, final String args, String hex) {
        while (hex != null && hex.length() > 1500) {
            int cut = 1500;
            if (hex.lastIndexOf('(', cut) > hex.lastIndexOf(')', cut)) {
                cut = hex.lastIndexOf('(', cut);
            }
            if (cut % 2 != 0 && hex.lastIndexOf(')', cut) < cut - 1) {
                cut--;
            }
            int plainStart = Math.max(hex.lastIndexOf(')', cut - 1) + 1, 0);
            if (((cut - plainStart) & 1) != 0) {
                cut--;
            }
            ops.append("    { LT_HEX, {0}, \"").append(hex, 0, cut).append("\" },\n");
            hex = hex.substring(cut);
        }
        ops.append("    { LT_").append(kind).append(", {").append(args).append("}, ")
            .append(hex == null ? "NULL" : "\"" + hex + "\"").append(" },\n");
    }

    static void probe(final int x, final int y, final int z) {
        op("PROBE", x + ", " + y + ", " + z + ", " + sky(x, y, z) + ", " + block(x, y, z), null);
    }

    static int sky(final int x, final int y, final int z) {
        return engine.getLayerListener(LightLayer.SKY).getLightValue(new BlockPos(x, y, z));
    }

    static int block(final int x, final int y, final int z) {
        return engine.getLayerListener(LightLayer.BLOCK).getLightValue(new BlockPos(x, y, z));
    }

    /* FNV-1a 64 of sky * 16 + block over a box, y then z then x */
    static void sum(final int x0, final int y0, final int z0, final int x1, final int y1, final int z1) {
        long hash = 0xcbf29ce484222325L;
        for (int y = y0; y <= y1; y++) {
            for (int z = z0; z <= z1; z++) {
                for (int x = x0; x <= x1; x++) {
                    hash ^= sky(x, y, z) * 16 + block(x, y, z);
                    hash *= 0x100000001b3L;
                }
            }
        }
        op("SUM", x0 + ", " + y0 + ", " + z0 + ", " + x1 + ", " + y1 + ", " + z1 + ", 0, 0x" + Long.toHexString(hash >>> 32)
            + ", 0x" + Long.toHexString(hash & 0xffffffffL), null);
    }

    // ---------------------------------------------------------- scenarios

    static boolean skyScenario;

    /* A new scenario: client columns (an arena of columns, light enabled in
     * chunks -6..6, or only what packets bring), a client engine
     * (ClientChunkCache: new LevelLightEngine(this, true, hasSkyLight)) and
     * an empty server world. */
    static void begin(final String name, final boolean arena, final int bottom, final int size, final boolean sky) {
        minY = bottom;
        height = size;
        skyScenario = sky;
        heightAccessor = LevelHeightAccessor.create(bottom, size);
        client = new Columns(arena);
        server = new Columns(false);
        engine = new LevelLightEngine(client, true, sky);
        client.engine = engine;
        lightQueue.clear();
        ops.append("static const LtOp lt_").append(name).append("[] = {\n");
        op("MODE", (arena ? 1 : 0) + ", " + bottom + ", " + size + ", " + (sky ? 1 : 0), null);
        if (arena) {
            for (int x = -6; x <= 6; x++) {
                for (int z = -6; z <= 6; z++) {
                    engine.setLightEnabled(new ChunkPos(x, z), true);
                }
            }
        }
    }

    static void end() {
        op("END", "0", null);
        ops.append("};\n\n");
    }

    /* a box of block changes, x fastest, then z, then y: on the client
     * (FILL), on the server only (SFILL: the client learns them from the
     * packets that follow), or on both (FILL) */
    static void fill(final int x0, final int y0, final int z0, final int x1, final int y1, final int z1, final BlockState state,
        final boolean onClient, final boolean onServer) {
        op(onClient ? "FILL" : "SFILL", x0 + ", " + y0 + ", " + z0 + ", " + x1 + ", " + y1 + ", " + z1 + ", " + Block.getId(state), null);
        for (int y = y0; y <= y1; y++) {
            for (int z = z0; z <= z1; z++) {
                for (int x = x0; x <= x1; x++) {
                    if (onServer) {
                        serverSet(x, y, z, state);
                    }
                    if (onClient) {
                        clientSet(x, y, z, state);
                    }
                }
            }
        }
    }

    static void scenarios() throws Exception {
        BlockState air = state("minecraft:air");
        BlockState stone = state("minecraft:stone");
        BlockState torch = state("minecraft:torch");
        BlockState glowstone = state("minecraft:glowstone");
        BlockState glass = state("minecraft:glass");
        BlockState leaves = state("minecraft:oak_leaves[distance=7,persistent=true,waterlogged=false]");
        BlockState water = state("minecraft:water[level=0]");
        BlockState lava = state("minecraft:lava[level=0]");
        BlockState slabBottom = state("minecraft:oak_slab[type=bottom,waterlogged=false]");
        BlockState slabTop = state("minecraft:oak_slab[type=top,waterlogged=false]");
        BlockState slabDouble = state("minecraft:oak_slab[type=double,waterlogged=false]");
        BlockState stairs = state("minecraft:oak_stairs[facing=north,half=bottom,shape=straight,waterlogged=false]");
        BlockState stairsTop = state("minecraft:oak_stairs[facing=east,half=top,shape=straight,waterlogged=false]");
        BlockState snow = state("minecraft:snow[layers=8]");
        state("minecraft:bedrock");
        BlockState seaLantern = state("minecraft:sea_lantern");

        // a torch placed on a floor, then removed
        begin("torch_place_remove", true, -64, 384, true);
        fill(-8, 63, -8, 23, 63, 23, stone, true, false);
        update();
        fill(8, 64, 8, 8, 64, 8, torch, true, false);
        update();
        probe(8, 64, 8);
        probe(9, 64, 8);
        probe(8, 65, 8);
        probe(8, 63, 8);
        probe(8, 64, 22);
        probe(16, 64, 8);
        sum(-8, 56, -8, 23, 80, 23);
        fill(8, 64, 8, 8, 64, 8, air, true, false);
        update();
        probe(8, 64, 8);
        probe(9, 64, 8);
        sum(-8, 56, -8, 23, 80, 23);
        end();

        // a hole in a roof: opened, glazed, closed
        begin("roof_open_close", true, -64, 384, true);
        fill(-16, 63, -16, 31, 63, 31, stone, true, false);
        fill(-8, 72, -8, 23, 72, 23, stone, true, false);
        update();
        probe(8, 64, 8);
        probe(8, 71, 8);
        probe(8, 73, 8);
        probe(-8, 64, -8);
        probe(-9, 64, 8);
        sum(-12, 60, -12, 27, 76, 27);
        fill(8, 72, 8, 8, 72, 8, air, true, false);
        update();
        probe(8, 71, 8);
        probe(8, 64, 8);
        probe(9, 64, 8);
        probe(12, 64, 8);
        sum(-12, 60, -12, 27, 76, 27);
        fill(8, 72, 8, 8, 72, 8, glass, true, false);
        update();
        probe(8, 64, 8);
        sum(-12, 60, -12, 27, 76, 27);
        fill(8, 72, 8, 8, 72, 8, stone, true, false);
        update();
        probe(8, 64, 8);
        sum(-12, 60, -12, 27, 76, 27);
        end();

        // occlusion by slabs and stairs
        begin("slab_stairs_occlusion", true, -64, 384, true);
        fill(-8, 63, -8, 23, 63, 23, stone, true, false);
        fill(0, 70, 0, 15, 70, 15, slabBottom, true, false);
        fill(0, 68, 0, 15, 68, 15, slabTop, true, false);
        fill(4, 64, 4, 4, 64, 4, glowstone, true, false);
        fill(5, 64, 4, 5, 64, 4, slabBottom, true, false);
        fill(3, 64, 4, 3, 64, 4, slabTop, true, false);
        fill(4, 64, 5, 4, 64, 5, stairs, true, false);
        fill(4, 64, 3, 4, 64, 3, stairsTop, true, false);
        fill(4, 65, 4, 4, 65, 4, slabDouble, true, false);
        update();
        probe(8, 69, 8);
        probe(8, 71, 8);
        probe(8, 66, 8);
        probe(6, 64, 4);
        probe(2, 64, 4);
        probe(4, 64, 6);
        probe(4, 64, 2);
        sum(-4, 60, -4, 19, 74, 19);
        fill(8, 70, 8, 8, 70, 8, air, true, false);
        update();
        sum(-4, 60, -4, 19, 74, 19);
        end();

        // attenuation in water and leaves; lava and a sea lantern
        begin("water_leaves_lava", true, -64, 384, true);
        fill(-8, 40, -8, 23, 40, 23, stone, true, false);
        fill(0, 41, 0, 7, 60, 7, water, true, false);
        fill(8, 50, 0, 15, 55, 7, leaves, true, false);
        fill(0, 41, 8, 3, 41, 11, lava, true, false);
        fill(10, 41, 10, 10, 41, 10, seaLantern, true, false);
        fill(-8, 62, -8, 23, 62, 23, glass, true, false);
        update();
        probe(4, 45, 4);
        probe(4, 41, 4);
        probe(12, 49, 4);
        probe(2, 42, 9);
        probe(10, 42, 10);
        sum(-4, 38, -4, 19, 64, 19);
        fill(0, 60, 0, 7, 60, 7, air, true, false);
        fill(0, 41, 8, 0, 41, 8, air, true, false);
        update();
        sum(-4, 38, -4, 19, 64, 19);
        end();

        // changes across a chunk border
        begin("cross_chunk_update", true, -64, 384, true);
        fill(-24, 63, -24, 39, 63, 39, stone, true, false);
        fill(-8, 70, -8, 23, 70, 23, stone, true, false);
        fill(15, 64, 15, 15, 64, 15, torch, true, false);
        fill(16, 64, 0, 16, 69, 0, glowstone, true, false);
        update();
        probe(16, 64, 15);
        probe(15, 64, 16);
        probe(16, 64, 16);
        probe(15, 65, 15);
        probe(17, 64, 0);
        sum(-12, 60, -12, 27, 74, 27);
        fill(15, 70, 15, 16, 70, 16, air, true, false);
        fill(16, 64, 0, 16, 69, 0, stone, true, false);
        update();
        sum(-12, 60, -12, 27, 74, 27);
        end();

        // sections turning empty and non-empty
        begin("section_emptiness", true, -64, 384, true);
        fill(4, 200, 4, 4, 200, 4, stone, true, false);
        update();
        probe(4, 199, 4);
        probe(4, 201, 4);
        probe(4, 180, 4);
        sum(-12, 175, -12, 27, 215, 27);
        fill(4, 200, 4, 4, 200, 4, air, true, false);
        update();
        sum(-12, 175, -12, 27, 215, 27);
        fill(4, 192, 4, 4, 192, 4, glowstone, true, false);
        fill(20, 175, 20, 20, 175, 20, stone, true, false);
        update();
        sum(-12, 170, -12, 27, 215, 27);
        fill(4, 192, 4, 4, 192, 4, air, true, false);
        update();
        sum(-12, 170, -12, 27, 215, 27);
        end();

        // a dimension without sky light
        begin("no_sky_torch", true, 0, 256, false);
        fill(-8, 63, -8, 23, 63, 23, stone, true, false);
        fill(8, 64, 8, 8, 64, 8, torch, true, false);
        update();
        probe(8, 64, 8);
        probe(8, 70, 8);
        sum(-8, 56, -8, 23, 80, 23);
        end();

        // chunk packets, block changes, a light_update, a forgotten chunk
        begin("session_chunks", false, -64, 384, true);
        fill(-16, -64, -16, 31, 60, 31, stone, false, true);
        fill(0, 50, 0, 10, 55, 10, air, false, true);
        fill(5, 50, 5, 5, 50, 5, torch, false, true);
        fill(-16, 61, -16, 31, 61, 31, snow, false, true);
        fill(20, 62, 20, 20, 62, 20, glowstone, false, true);
        for (int x = -1; x <= 1; x++) {
            for (int z = -1; z <= 1; z++) {
                chunkPacket(x, z);
            }
        }
        update();
        probe(5, 51, 5);
        probe(5, 62, 5);
        probe(20, 63, 20);
        probe(3, 52, 3);
        sum(-8, 45, -8, 23, 70, 23);
        fill(5, 56, 5, 5, 61, 5, air, true, true);
        update();
        probe(5, 52, 5);
        sum(-8, 45, -8, 23, 70, 23);
        lightPacket(0, 0, new ClientboundLightUpdatePacketData(new ChunkPos(0, 0), serverLight(), null, null));
        update();
        sum(-8, 45, -8, 23, 70, 23);
        forget(1, 1);
        update();
        probe(20, 63, 20);
        probe(14, 63, 14);
        sum(-8, 45, -8, 23, 70, 23);
        end();

        // the light queue drained over several updates (pollLightUpdates)
        begin("session_batching", false, 0, 64, true);
        fill(-48, 0, -48, 31, 14, 31, stone, false, true);
        for (int i = 0; i < 25; i++) {
            int x = -40 + 16 * (i % 5) + i % 7;
            int z = -40 + 16 * (i / 5) + i % 3;
            fill(x, 15, z, x, 15, z, glowstone, false, true);
        }
        for (int x = -3; x <= 1; x++) {
            for (int z = -3; z <= 1; z++) {
                chunkPacket(x, z);
            }
        }
        for (int i = 0; i < 4; i++) {
            update();
            sum(-48, 10, -48, 31, 20, 31);
        }
        end();

        // a crafted light_update over computed light
        begin("light_update_packet_apply", true, -64, 384, true);
        fill(-8, 63, -8, 23, 63, 23, stone, true, false);
        fill(4, 64, 4, 4, 64, 4, glowstone, true, false);
        update();
        {
            int bottomSection = -64 / 16 - 1;
            BitSet skyMask = new BitSet();
            BitSet blockMask = new BitSet();
            BitSet emptySkyMask = new BitSet();
            BitSet emptyBlockMask = new BitSet();
            List<byte[]> skyArrays = new ArrayList<>();
            List<byte[]> blockArrays = new ArrayList<>();
            byte[] pattern = new byte[2048];
            for (int i = 0; i < pattern.length; i++) {
                pattern[i] = (byte) (i * 7 + (i >> 5));
            }
            byte[] full = new byte[2048];
            Arrays.fill(full, (byte) 0x9c);
            skyMask.set(4 - bottomSection);
            skyArrays.add(pattern);
            blockMask.set(3 - bottomSection);
            blockArrays.add(full);
            emptyBlockMask.set(4 - bottomSection);
            emptySkyMask.set(2 - bottomSection);
            skyMask.set(40);
            skyArrays.add(new byte[2048]);
            lightPacket(0, 0, new ClientboundLightUpdatePacketData(skyMask, blockMask, emptySkyMask, emptyBlockMask, skyArrays, blockArrays));
        }
        update();
        probe(4, 64, 5);
        probe(4, 50, 4);
        probe(4, 70, 4);
        sum(-4, 30, -4, 19, 80, 19);
        fill(6, 64, 6, 6, 64, 6, torch, true, false);
        update();
        sum(-4, 30, -4, 19, 80, 19);
        end();

        // sky light past the empty sections below a column edge
        begin("sky_empty_sections_below", true, -64, 384, true);
        fill(56, 165, 8, 56, 165, 8, stone, true, false);
        update();
        fill(32, 210, 0, 47, 210, 15, stone, true, false);
        update();
        probe(32, 192, 8);
        probe(32, 180, 8);
        probe(32, 165, 8);
        probe(33, 150, 8);
        probe(40, 170, 8);
        sum(26, 140, 0, 50, 215, 15);
        fill(32, 210, 4, 33, 210, 6, air, true, false);
        update();
        sum(26, 140, 0, 50, 215, 15);
        fill(32, 210, 0, 47, 210, 15, air, true, false);
        update();
        sum(26, 140, 0, 50, 215, 15);
        end();

        // light enabled over sections a neighbour initialised
        begin("session_enable_fill", false, -64, 384, true);
        fill(0, -64, -16, 31, 60, 15, stone, false, true);
        fill(8, 61, 8, 8, 200, 8, stone, false, true);
        chunkPacket(0, 0);
        update();
        fill(8, 61, 8, 8, 200, 8, air, false, true);
        chunkPacket(1, 0);
        update();
        probe(20, 190, 8);
        probe(20, 220, 8);
        probe(16, 180, 0);
        probe(8, 150, 8);
        sum(0, 55, 0, 31, 230, 15);
        fill(20, 61, 8, 20, 61, 8, glowstone, true, true);
        update();
        sum(0, 55, 0, 31, 230, 15);
        end();

        // many changes in one update
        begin("random_mass_changes", true, -64, 384, true);
        fill(-8, 55, -8, 39, 55, 39, stone, true, false);
        update();
        {
            BlockState[] palette = { air, air, air, stone, glass, glowstone, torch, leaves, water, slabBottom, slabTop, stairs, stairsTop, snow,
                seaLantern, lava };
            Random random = new Random(42);
            for (int round = 0; round < 4; round++) {
                for (int i = 0; i < 500; i++) {
                    int x = random.nextInt(32);
                    int y = 56 + random.nextInt(30);
                    int z = random.nextInt(32);
                    BlockState state = palette[random.nextInt(palette.length)];
                    fill(x, y, z, x, y, z, state, true, false);
                }
                if (round == 1) {
                    fill(0, 86, 0, 31, 86, 31, stone, true, false);
                    fill(9, 86, 9, 22, 86, 22, air, true, false);
                }
                update();
                sum(-4, 52, -4, 35, 90, 35);
            }
            probe(16, 70, 16);
            probe(0, 60, 31);
            probe(31, 85, 0);
        }
        end();

        // chunk packets resent, forgotten and reloaded; a light_update for a chunk the client dropped
        begin("session_reload", false, -64, 384, true);
        fill(-16, -64, -16, 31, 62, 31, stone, false, true);
        fill(4, 63, 4, 4, 63, 4, glowstone, false, true);
        fill(20, 40, 20, 26, 58, 26, air, false, true);
        fill(23, 40, 23, 23, 40, 23, torch, false, true);
        for (int x = 0; x <= 1; x++) {
            for (int z = 0; z <= 1; z++) {
                chunkPacket(x, z);
            }
        }
        chunkPacket(0, 0);
        update();
        sum(-2, 35, -2, 33, 70, 33);
        forget(1, 1);
        fill(20, 63, 20, 20, 63, 20, glowstone, true, true);
        lightPacket(1, 1, new ClientboundLightUpdatePacketData(new ChunkPos(1, 1), serverLight(), null, null));
        update();
        probe(23, 45, 23);
        probe(14, 63, 14);
        probe(16, 63, 16);
        sum(-2, 35, -2, 33, 70, 33);
        chunkPacket(1, 1);
        forget(0, 1);
        update();
        sum(-2, 35, -2, 33, 70, 33);
        chunkPacket(0, 1);
        update();
        sum(-2, 35, -2, 33, 70, 33);
        end();
    }

    // ---------------------------------------------------- light properties

    /* lt_props, lt_face_occludes and LT_STATE_BEDROCK. Face shapes get ids
     * in order of first appearance, 0 for Shapes.empty() and 1 for
     * Shapes.block(); another shape reuses an id when it covers the same
     * space as the shape that took it (neither being the full block). */
    static String properties() {
        List<VoxelShape> shapes = new ArrayList<>();
        shapes.add(Shapes.empty());
        shapes.add(Shapes.block());
        StringBuilder text = new StringBuilder("static const LtProps lt_props[] = {\n");
        for (Map.Entry<Integer, BlockState> entry : usedStates.entrySet()) {
            BlockState state = entry.getValue();
            List<String> faces = new ArrayList<>();
            for (Direction direction : Direction.values()) {
                faces.add(Integer.toString(shapeId(shapes, state.getFaceOcclusionShape(direction))));
            }
            text.append("    { ").append(entry.getKey()).append(", ").append(state.getLightEmission()).append(", ")
                .append(state.getLightDampening()).append(", ").append(flag(state.canOcclude())).append(", ")
                .append(flag(state.useShapeForLightOcclusion())).append(", ").append(flag(state.propagatesSkylightDown()))
                .append(", { ").append(String.join(", ", faces)).append(" } }, /* ").append(state).append(" */\n");
        }
        text.append("};\n\n");
        text.append("static const uint8_t lt_face_occludes[").append(shapes.size()).append("][").append(shapes.size()).append("] = {\n");
        for (VoxelShape a : shapes) {
            List<String> row = new ArrayList<>();
            for (VoxelShape b : shapes) {
                row.add(flag(Shapes.faceShapeOccludes(a, b)));
            }
            text.append("    { ").append(String.join(", ", row)).append(" },\n");
        }
        text.append("};\n\n");
        text.append("#define LT_STATE_BEDROCK ").append(Block.getId(Blocks.BEDROCK.defaultBlockState())).append("\n\n");
        return text.toString();
    }

    static int shapeId(final List<VoxelShape> shapes, final VoxelShape shape) {
        for (int id = 0; id < shapes.size(); id++) {
            VoxelShape known = shapes.get(id);
            if (known == shape) {
                return id;
            }
            boolean eitherFull = known == Shapes.block() || shape == Shapes.block();
            if (!eitherFull && known.isEmpty() == shape.isEmpty() && !Shapes.joinIsNotEmpty(known, shape, BooleanOp.NOT_SAME)) {
                return id;
            }
        }
        shapes.add(shape);
        return shapes.size() - 1;
    }

    static String flag(final boolean value) {
        return value ? "1" : "0";
    }

    // ------------------------------------------------------------ fastutil

    /* lt_set_orders: a LongOpenHashSet(512, 0.5F), cleared and trimmed to
     * 512 before each case, then the first <inserts> keys added; its
     * iteration order as FNV-1a 64 over the keys' little-endian bytes, and
     * the first four keys. The keys: BlockPos.asLong of three
     * nextInt(64) - 32 of java.util.Random(1234), key 5 replaced by 0. */
    static String fastutil() {
        long[] keys = new long[2100];
        Random random = new Random(1234);
        for (int i = 0; i < keys.length; i++) {
            keys[i] = BlockPos.asLong(random.nextInt(64) - 32, random.nextInt(64) - 32, random.nextInt(64) - 32);
        }
        keys[5] = 0L;
        LongOpenHashSet set = new LongOpenHashSet(512, 0.5F);
        StringBuilder text = new StringBuilder();
        text.append("\n/* LongOpenHashSet(512, 0.5F) iteration orders, from fastutil 8.5.18 */\n");
        text.append("typedef struct {\n    uint32_t inserts, size;\n    uint64_t fnv;\n    uint64_t first[4];\n} LtSetOrder;\n\n");
        text.append("static const LtSetOrder lt_set_orders[] = {\n");
        for (int inserts : new int[] { 0, 1, 7, 200, 513, 2100 }) {
            set.clear();
            set.trim(512);
            for (int i = 0; i < inserts; i++) {
                set.add(keys[i]);
            }
            long[] first = new long[4];
            int[] size = new int[1];
            long fnv = iterationHash(set, first, size);
            text.append("    { ").append(inserts).append("U, ").append(size[0]).append("U, 0x").append(Long.toHexString(fnv)).append("ULL,");
            List<String> words = new ArrayList<>();
            for (int i = 0; i < first.length; i++) {
                words.add(i < size[0] ? "0x" + Long.toHexString(first[i]) + "ULL" : "0U");
            }
            // a case with four keys takes a second line
            text.append(size[0] < first.length ? " { " : "\n        { ").append(String.join(", ", words)).append(" } },\n");
        }
        text.append("};\n");
        set.clear();
        set.trim(512);
        for (int i = 0; i < 300; i++) {
            set.add(keys[i + 1000]);
        }
        long fnv = iterationHash(set, new long[4], new int[1]);
        text.append("/* after growing to 2100 keys: clear, trim(512), then the 300 keys from index 1000 */\n");
        text.append("#define LT_SET_REUSE_FNV 0x").append(Long.toHexString(fnv)).append("ULL\n");
        return text.toString();
    }

    static long iterationHash(final LongOpenHashSet set, final long[] first, final int[] size) {
        long hash = 0xcbf29ce484222325L;
        int count = 0;
        for (LongIterator it = set.iterator(); it.hasNext();) {
            long key = it.nextLong();
            if (count < first.length) {
                first[count] = key;
            }
            count++;
            for (int b = 0; b < 8; b++) {
                hash ^= (key >>> (8 * b)) & 255;
                hash *= 0x100000001b3L;
            }
        }
        size[0] = count;
        return hash;
    }

    // ---------------------------------------------------------------- main

    public static void main(final String[] args) throws Exception {
        if (args.length != 1) {
            throw new IllegalArgumentException("usage: LightUnitOracle <output file>");
        }
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        // chunk sections need a biome palette: one biome, palette id 0
        IdMapper<Holder<Biome>> biomes = new IdMapper<>();
        Holder<Biome> biome = Holder.direct(null);
        biomes.add(biome);
        containers = new PalettedContainerFactory(Strategy.createForBlockStates(Block.BLOCK_STATE_REGISTRY), Blocks.AIR.defaultBlockState(), null,
            Strategy.createForBiomes(biomes), biome, null);
        scenarios();
        String region = "/* ---- BEGIN GENERATED light: tools/unit_oracle/light/run.sh (Mojang 26.3 classes) ---- */\n"
            + properties() + ops + fastutil()
            + "/* ---- END GENERATED light ---- */\n";
        Files.writeString(Path.of(args[0]), region, StandardCharsets.UTF_8);
    }
}
