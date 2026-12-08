/*
 * Light oracle for the MEDIUM level (protocol 777, Minecraft 26.3): writes
 * the "mclight 1" traces of tests/fixtures/light/oracle.
 *
 * The client world of a trace is an arena of real LevelChunks (chunk
 * columns ARENA_MIN..ARENA_MAX in x and z, overworld height) behind a
 * ChunkSource that hands them to Mojang's LevelLightEngine, as
 * ClientChunkCache does. The arena starts lit as an all-air world: every
 * column is initialized and lit as the server lights a chunk
 * (ThreadedLevelLightEngine.initializeLight: setLightEnabled, retainData;
 * lightChunk: propagateLightSources; then runLightUpdates). After that:
 * - "fill" and "set" change blocks through LevelChunk.setBlockState (which
 *   updates ChunkSkyLightSources, the section emptiness status and queues
 *   LevelLightEngine.checkBlock), fill in the order x fastest, then z, then
 *   y, as the C runner does;
 * - "packet" lines are clientbound PLAY packets (block_update,
 *   level_chunk_with_light, light_update) encoded and decoded with the
 *   26.3 codec and applied as ClientPacketListener applies them, light
 *   data through ClientLevel.queueLightUpdate;
 * - "begin" and "update" run the light part of ClientLevel.update:
 *   pollLightUpdates, then runLightUpdates;
 * - "expect" lines list getLayerListener(SKY/BLOCK).getLightValue for the
 *   boxes a scenario names, all at least two chunk columns inside the arena
 *   so that the arena edge cannot change them.
 *
 * Packets come from a second arena standing for the server: the same
 * initialization, its blocks set and lit with runLightUpdates, then
 * ClientboundLightUpdatePacket / ClientboundLevelChunkWithLightPacket built
 * from its chunks and light engine.
 */

import it.unimi.dsi.fastutil.longs.Long2ObjectLinkedOpenHashMap;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.BitSet;
import java.util.Deque;
import java.util.Iterator;
import java.util.List;
import java.util.function.BooleanSupplier;
import net.minecraft.core.BlockPos;
import net.minecraft.core.SectionPos;
import net.minecraft.network.protocol.Packet;
import net.minecraft.network.protocol.game.ClientGamePacketListener;
import net.minecraft.network.protocol.game.ClientboundBlockUpdatePacket;
import net.minecraft.network.protocol.game.ClientboundLevelChunkWithLightPacket;
import net.minecraft.network.protocol.game.ClientboundLightUpdatePacket;
import net.minecraft.network.protocol.game.ClientboundLightUpdatePacketData;
import net.minecraft.world.level.BlockGetter;
import net.minecraft.world.level.ChunkPos;
import net.minecraft.world.level.LightLayer;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.Blocks;
import net.minecraft.world.level.block.SlabBlock;
import net.minecraft.world.level.block.StairBlock;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.block.state.properties.Half;
import net.minecraft.world.level.block.state.properties.SlabType;
import net.minecraft.world.level.chunk.ChunkAccess;
import net.minecraft.world.level.chunk.ChunkSource;
import net.minecraft.world.level.chunk.DataLayer;
import net.minecraft.world.level.chunk.LevelChunk;
import net.minecraft.world.level.chunk.LevelChunkSection;
import net.minecraft.world.level.chunk.status.ChunkStatus;
import net.minecraft.world.level.lighting.LevelLightEngine;
import net.minecraft.world.level.material.Fluids;
import net.minecraft.world.level.block.LiquidBlock;

public final class LightOracle {
    /* arena chunk columns, inclusive */
    static final int ARENA_MIN = -4;
    static final int ARENA_MAX = 3;
    /* expectations stay within these chunk columns (two columns inside) */
    static final int SAFE_MIN_BLOCK = (ARENA_MIN + 2) * 16;
    static final int SAFE_MAX_BLOCK = (ARENA_MAX - 2) * 16 + 15;

    final OracleEnv env;
    final Path outDir;
    final List<String> written = new ArrayList<>();

    LightOracle(final OracleEnv env, final Path outDir) {
        this.env = env;
        this.outDir = outDir;
    }

    // ------------------------------------------------------------- arena

    /* the chunk source of an arena: ClientChunkCache's role for lighting */
    static final class Arena extends ChunkSource {
        final OracleEnv.ClientWorld level;
        final Long2ObjectLinkedOpenHashMap<LevelChunk> chunks = new Long2ObjectLinkedOpenHashMap<>();
        final LevelLightEngine light;
        /* ClientLevel.lightUpdateQueue */
        final Deque<Runnable> lightUpdateQueue = new ArrayDeque<>();

        Arena(final OracleEnv env) {
            this.level = new OracleEnv.ClientWorld(env);
            this.level.chunkSource = this;
            for (int x = ARENA_MIN; x <= ARENA_MAX; x++) {
                for (int z = ARENA_MIN; z <= ARENA_MAX; z++) {
                    LevelChunk chunk = new LevelChunk(this.level, new ChunkPos(x, z));
                    chunk.initializeLightSources();
                    this.chunks.put(ChunkPos.pack(x, z), chunk);
                }
            }
            // ClientChunkCache: new LevelLightEngine(this, true, dimensionType().hasSkyLight())
            this.light = new LevelLightEngine(this, true, this.level.dimensionType().hasSkyLight());
            // ThreadedLevelLightEngine.initializeLight for every column (all sections empty)
            for (LevelChunk chunk : this.chunks.values()) {
                LevelChunkSection[] sections = chunk.getSections();
                for (int i = 0; i < sections.length; i++) {
                    if (!sections[i].hasOnlyAir()) {
                        this.light.updateSectionStatus(SectionPos.of(chunk.getPos(), this.level.getSectionYFromSectionIndex(i)), false);
                    }
                }
                this.light.setLightEnabled(chunk.getPos(), true);
                this.light.retainData(chunk.getPos(), false);
            }
            // ThreadedLevelLightEngine.lightChunk for every column
            for (LevelChunk chunk : this.chunks.values()) {
                this.light.propagateLightSources(chunk.getPos());
            }
            this.light.runLightUpdates();
        }

        LevelChunk chunk(final int x, final int z) {
            LevelChunk chunk = this.chunks.get(ChunkPos.pack(x, z));
            if (chunk == null) {
                throw new IllegalArgumentException("chunk " + x + " " + z + " outside the arena");
            }
            return chunk;
        }

        /* the light part of ClientLevel.setBlock: LevelChunk.setBlockState */
        void setBlock(final BlockPos pos, final BlockState state) {
            this.chunk(SectionPos.blockToSectionCoord(pos.getX()), SectionPos.blockToSectionCoord(pos.getZ())).setBlockState(pos, state, 19);
        }

        /* ClientLevel.pollLightUpdates */
        void pollLightUpdates() {
            int size = this.lightUpdateQueue.size();
            int lightUpdatesPerFrame = size < 1000 ? Math.max(10, size / 10) : size;
            for (int i = 0; i < lightUpdatesPerFrame; i++) {
                Runnable update = this.lightUpdateQueue.poll();
                if (update == null) {
                    break;
                }
                update.run();
            }
        }

        /* ClientLevel.update, light part */
        void update() {
            this.pollLightUpdates();
            this.light.runLightUpdates();
        }

        int sky(final BlockPos pos) {
            return this.light.getLayerListener(LightLayer.SKY).getLightValue(pos);
        }

        int block(final BlockPos pos) {
            return this.light.getLayerListener(LightLayer.BLOCK).getLightValue(pos);
        }

        // ClientPacketListener light paths

        /* ClientPacketListener.handleLightUpdatePacket */
        void handleLightUpdate(final ClientboundLightUpdatePacket packet) {
            int x = packet.x();
            int z = packet.z();
            ClientboundLightUpdatePacketData data = packet.lightData();
            this.lightUpdateQueue.add(() -> this.applyLightData(x, z, data));
        }

        /* ClientPacketListener.handleLevelChunkWithLight (the arena holds
         * every column: ClientChunkCache.replaceWithPacketData on the
         * existing chunk) */
        void handleLevelChunkWithLight(final ClientboundLevelChunkWithLightPacket packet) {
            int x = packet.x();
            int z = packet.z();
            this.chunk(x, z).replaceWithPacketData(x, z, packet.chunkData());
            ClientboundLightUpdatePacketData data = packet.lightData();
            this.lightUpdateQueue.add(() -> {
                this.applyLightData(x, z, data);
                LevelChunk chunk = this.chunks.get(ChunkPos.pack(x, z));
                if (chunk != null) {
                    this.enableChunkLight(chunk);
                }
            });
        }

        /* ClientPacketListener.applyLightData */
        void applyLightData(final int x, final int z, final ClientboundLightUpdatePacketData data) {
            this.readSectionList(x, z, LightLayer.SKY, data.skyYMask(), data.emptySkyYMask(), data.skyUpdates().iterator());
            this.readSectionList(x, z, LightLayer.BLOCK, data.blockYMask(), data.emptyBlockYMask(), data.blockUpdates().iterator());
            this.light.setLightEnabled(new ChunkPos(x, z), true);
        }

        /* ClientPacketListener.readSectionList */
        void readSectionList(final int chunkX, final int chunkZ, final LightLayer layer, final BitSet yMask, final BitSet emptyYMask,
            final Iterator<byte[]> updates) {
            for (int sectionIndex = 0; sectionIndex < this.light.getLightSectionCount(); sectionIndex++) {
                int sectionY = this.light.getMinLightSection() + sectionIndex;
                boolean haveData = yMask.get(sectionIndex);
                boolean haveEmpty = emptyYMask.get(sectionIndex);
                if (haveData || haveEmpty) {
                    this.light.queueSectionData(layer, SectionPos.of(chunkX, sectionY, chunkZ),
                        haveData ? new DataLayer(updates.next().clone()) : new DataLayer());
                }
            }
        }

        /* ClientPacketListener.enableChunkLight */
        void enableChunkLight(final LevelChunk chunk) {
            LevelChunkSection[] sections = chunk.getSections();
            for (int i = 0; i < sections.length; i++) {
                this.light.updateSectionStatus(SectionPos.of(chunk.getPos(), this.level.getSectionYFromSectionIndex(i)), sections[i].hasOnlyAir());
            }
        }

        // ChunkSource

        @Override
        public ChunkAccess getChunk(final int x, final int z, final ChunkStatus targetStatus, final boolean loadOrGenerate) {
            return this.chunks.get(ChunkPos.pack(x, z));
        }

        @Override
        public void tick(final BooleanSupplier haveTime, final boolean tickChunks) {
        }

        @Override
        public String gatherStats() {
            return "";
        }

        @Override
        public int getLoadedChunksCount() {
            return this.chunks.size();
        }

        @Override
        public LevelLightEngine getLightEngine() {
            return this.light;
        }

        @Override
        public BlockGetter getLevel() {
            return this.level;
        }
    }

    // ------------------------------------------------------------- trace

    final class Trace {
        final String name;
        final StringBuilder out = new StringBuilder();
        final Arena client;
        boolean begun;

        Trace(final String name) {
            this.name = name;
            this.client = new Arena(LightOracle.this.env);
            this.out.append("mclight 1\n");
            this.out.append("scenario ").append(name).append('\n');
            this.out.append("source oracle\n");
            this.out.append("# generated by tools/inventory_oracle (Mojang 26.3 LevelLightEngine run headless); do not edit\n");
            this.out.append("world ").append(this.client.level.getMinY()).append(' ').append(this.client.level.getHeight()).append(" 1\n");
        }

        void comment(final String text) {
            this.out.append("# ").append(text).append('\n');
        }

        void fill(final int x0, final int y0, final int z0, final int x1, final int y1, final int z1, final BlockState state) {
            this.out.append("fill ").append(x0).append(' ').append(y0).append(' ').append(z0).append(' ').append(x1).append(' ').append(y1)
                .append(' ').append(z1).append(' ').append(Block.getId(state)).append('\n');
            BlockPos.MutableBlockPos pos = new BlockPos.MutableBlockPos();
            for (int y = y0; y <= y1; y++) {
                for (int z = z0; z <= z1; z++) {
                    for (int x = x0; x <= x1; x++) {
                        this.client.setBlock(pos.set(x, y, z), state);
                    }
                }
            }
        }

        void set(final int x, final int y, final int z, final BlockState state) {
            this.out.append("set ").append(x).append(' ').append(y).append(' ').append(z).append(' ').append(Block.getId(state)).append('\n');
            this.client.setBlock(new BlockPos(x, y, z), state);
        }

        /* a clientbound PLAY world packet: encoded, decoded, applied. The
         * line holds the decoded packet encoded again: the server writes
         * the chunk heightmaps from a hash map whose order changes from run
         * to run, the decoded packet holds them in an EnumMap. */
        @SuppressWarnings("unchecked")
        void packet(final Packet<? super ClientGamePacketListener> packet) {
            OracleEnv env = LightOracle.this.env;
            Packet<?> decoded = env.decodeClientboundPlay(env.encodeClientboundPlay(packet));
            OracleEnv.Encoded encoded = env.encodeClientboundPlay((Packet<? super ClientGamePacketListener>) decoded);
            this.out.append("packet ").append(encoded.id()).append(' ').append(InventoryOracle.hexOrDash(encoded.payload())).append('\n');
            switch (decoded) {
                case ClientboundBlockUpdatePacket p -> this.client.setBlock(p.getPos(), p.getBlockState());
                case ClientboundLightUpdatePacket p -> this.client.handleLightUpdate(p);
                case ClientboundLevelChunkWithLightPacket p -> this.client.handleLevelChunkWithLight(p);
                default -> throw new IllegalArgumentException("no handler for " + decoded);
            }
        }

        void begin() {
            this.out.append("begin\n");
            this.begun = true;
            this.client.update();
        }

        void update() {
            this.out.append("update\n");
            this.client.update();
        }

        /* expect lines for every position of a box (x fastest, then z, then y) */
        void expect(final int x0, final int y0, final int z0, final int x1, final int y1, final int z1) {
            if (!this.begun) {
                throw new IllegalStateException("expect before begin");
            }
            if (x0 < SAFE_MIN_BLOCK || z0 < SAFE_MIN_BLOCK || x1 > SAFE_MAX_BLOCK || z1 > SAFE_MAX_BLOCK) {
                throw new IllegalArgumentException(this.name + ": expectation box too close to the arena edge");
            }
            BlockPos.MutableBlockPos pos = new BlockPos.MutableBlockPos();
            for (int y = y0; y <= y1; y++) {
                for (int z = z0; z <= z1; z++) {
                    for (int x = x0; x <= x1; x++) {
                        pos.set(x, y, z);
                        this.out.append("expect ").append(x).append(' ').append(y).append(' ').append(z).append(' ')
                            .append(this.client.sky(pos)).append(' ').append(this.client.block(pos)).append('\n');
                    }
                }
            }
        }

        void finish() throws IOException {
            if (!this.client.lightUpdateQueue.isEmpty()) {
                throw new IllegalStateException(this.name + ": light updates still queued at the end");
            }
            this.out.append("end\n");
            Files.createDirectories(LightOracle.this.outDir);
            Files.writeString(LightOracle.this.outDir.resolve(this.name + ".trace"), this.out.toString(), StandardCharsets.UTF_8);
            LightOracle.this.written.add(this.name);
        }
    }

    // --------------------------------------------------------- scenarios

    final BlockState AIR = Blocks.AIR.defaultBlockState();
    final BlockState STONE = Blocks.STONE.defaultBlockState();
    final BlockState TORCH = Blocks.TORCH.defaultBlockState();
    final BlockState GLOWSTONE = Blocks.GLOWSTONE.defaultBlockState();
    final BlockState GLASS = Blocks.GLASS.defaultBlockState();
    final BlockState OAK_LEAVES = Blocks.OAK_LEAVES.defaultBlockState();
    final BlockState WATER = Blocks.WATER.defaultBlockState();
    final BlockState LAVA = Blocks.LAVA.defaultBlockState();

    static final int FLOOR = 63;

    void all() throws Exception {
        this.torchPlaceRemove();
        this.glowstoneCluster();
        this.roofOpenClose();
        this.caveSkyDark();
        this.waterAttenuation();
        this.leavesGlass();
        this.slabStairsOcclusion();
        this.lavaLight();
        this.crossChunkUpdate();
        this.lightUpdatePacketApply();
    }

    /* a stone floor at y FLOOR under the middle of the arena */
    void floor(final Trace t) {
        t.fill(-24, FLOOR, -24, 23, FLOOR, 23, STONE);
    }

    void torchPlaceRemove() throws Exception {
        Trace t = new Trace("torch_place_remove");
        this.floor(t);
        t.begin();
        t.comment("the lit floor: sky 15 above it, 0 inside and just under it");
        t.expect(-2, FLOOR - 2, -2, 2, FLOOR + 1, 2);
        t.comment("a torch (block light 14) on the floor");
        t.set(0, FLOOR + 1, 0, TORCH);
        t.update();
        t.expect(-15, FLOOR + 1, -15, 15, FLOOR + 1, 15);
        t.expect(0, FLOOR - 1, 0, 0, FLOOR + 16, 0);
        t.comment("the torch removed");
        t.set(0, FLOOR + 1, 0, AIR);
        t.update();
        t.expect(-15, FLOOR + 1, 0, 15, FLOOR + 2, 0);
        t.finish();
    }

    void glowstoneCluster() throws Exception {
        Trace t = new Trace("glowstone_cluster");
        this.floor(t);
        t.set(0, FLOOR + 1, 0, GLOWSTONE);
        t.set(1, FLOOR + 1, 0, GLOWSTONE);
        t.set(0, FLOOR + 2, 0, GLOWSTONE);
        t.set(5, FLOOR + 1, 4, GLOWSTONE);
        t.set(-6, FLOOR + 3, -3, GLOWSTONE);
        t.begin();
        t.comment("overlapping light of five glowstone blocks (15 each)");
        t.expect(-16, FLOOR + 1, -16, 16, FLOOR + 1, 16);
        t.expect(-16, FLOOR + 3, 0, 16, FLOOR + 3, 0);
        t.comment("one removed from the middle of the cluster, one added under the floor");
        t.set(1, FLOOR + 1, 0, AIR);
        t.set(3, FLOOR - 1, 3, GLOWSTONE);
        t.update();
        t.expect(-16, FLOOR + 1, -16, 16, FLOOR + 1, 16);
        t.expect(-4, FLOOR - 2, -4, 8, FLOOR, 8);
        t.finish();
    }

    void roofOpenClose() throws Exception {
        Trace t = new Trace("roof_open_close");
        this.floor(t);
        t.comment("a closed stone room: walls x/z -6..6, roof at FLOOR+6");
        t.fill(-6, FLOOR + 1, -6, 6, FLOOR + 5, -6, STONE);
        t.fill(-6, FLOOR + 1, 6, 6, FLOOR + 5, 6, STONE);
        t.fill(-6, FLOOR + 1, -5, -6, FLOOR + 5, 5, STONE);
        t.fill(6, FLOOR + 1, -5, 6, FLOOR + 5, 5, STONE);
        t.fill(-6, FLOOR + 6, -6, 6, FLOOR + 6, 6, STONE);
        t.begin();
        t.comment("inside: no sky light");
        t.expect(-7, FLOOR + 1, 0, 7, FLOOR + 7, 0);
        t.comment("a hole in the roof: sky light 15 down the hole, spreading inside");
        t.set(0, FLOOR + 6, 0, AIR);
        t.update();
        t.expect(-7, FLOOR + 1, -7, 7, FLOOR + 1, 7);
        t.expect(-7, FLOOR + 1, 0, 7, FLOOR + 7, 0);
        t.comment("a second hole, then both closed again");
        t.set(3, FLOOR + 6, -2, AIR);
        t.update();
        t.expect(-7, FLOOR + 3, -7, 7, FLOOR + 3, 7);
        t.set(0, FLOOR + 6, 0, STONE);
        t.set(3, FLOOR + 6, -2, STONE);
        t.update();
        t.expect(-7, FLOOR + 1, 0, 7, FLOOR + 7, 0);
        t.expect(-7, FLOOR + 3, -7, 7, FLOOR + 3, 7);
        t.finish();
    }

    void caveSkyDark() throws Exception {
        Trace t = new Trace("cave_sky_dark");
        t.comment("a stone layer FLOOR-20..FLOOR with a cave carved inside");
        t.fill(-24, FLOOR - 20, -24, 23, FLOOR, 23, STONE);
        t.fill(-8, FLOOR - 12, -3, 8, FLOOR - 9, 3, AIR);
        t.begin();
        t.comment("the cave is dark: sky 0, block 0");
        t.expect(-9, FLOOR - 13, 0, 9, FLOOR - 8, 0);
        t.comment("a torch in the cave");
        t.set(-4, FLOOR - 12, 0, TORCH);
        t.update();
        t.expect(-9, FLOOR - 12, -4, 9, FLOOR - 12, 4);
        t.comment("a shaft dug from the surface into the cave: sky light comes down");
        t.fill(5, FLOOR - 8, 0, 5, FLOOR, 0, AIR);
        t.update();
        t.expect(-9, FLOOR - 12, -4, 9, FLOOR - 9, 4);
        t.expect(5, FLOOR - 12, 0, 5, FLOOR + 1, 0);
        t.finish();
    }

    void waterAttenuation() throws Exception {
        Trace t = new Trace("water_attenuation");
        this.floor(t);
        t.comment("a pool: stone basin, water FLOOR+1..FLOOR+8");
        t.fill(-8, FLOOR + 1, -8, 8, FLOOR + 8, 8, STONE);
        t.fill(-7, FLOOR + 1, -7, 7, FLOOR + 8, 7, WATER);
        t.begin();
        t.comment("sky light loses one per water block");
        t.expect(0, FLOOR, 0, 0, FLOOR + 10, 0);
        t.expect(-9, FLOOR + 4, 0, 9, FLOOR + 4, 0);
        t.comment("glowstone at the bottom of the pool");
        t.set(0, FLOOR + 1, 0, GLOWSTONE);
        t.update();
        t.expect(-8, FLOOR + 1, -8, 8, FLOOR + 1, 8);
        t.expect(0, FLOOR + 1, 0, 0, FLOOR + 10, 0);
        t.comment("the water drained above the glowstone");
        t.fill(-1, FLOOR + 2, -1, 1, FLOOR + 8, 1, AIR);
        t.update();
        t.expect(-8, FLOOR + 2, 0, 8, FLOOR + 9, 0);
        t.finish();
    }

    void leavesGlass() throws Exception {
        Trace t = new Trace("leaves_glass");
        this.floor(t);
        t.comment("a glass roof (west) and a leaves roof (east) over closed rooms");
        t.fill(-12, FLOOR + 1, -4, -1, FLOOR + 4, 4, STONE);
        t.fill(-11, FLOOR + 1, -3, -2, FLOOR + 3, 3, AIR);
        t.fill(-11, FLOOR + 4, -3, -2, FLOOR + 4, 3, GLASS);
        t.fill(1, FLOOR + 1, -4, 12, FLOOR + 4, 4, STONE);
        t.fill(2, FLOOR + 1, -3, 11, FLOOR + 3, 3, AIR);
        t.fill(2, FLOOR + 4, -3, 11, FLOOR + 4, 3, OAK_LEAVES);
        t.begin();
        t.comment("glass lets sky light through, leaves take one off");
        t.expect(-13, FLOOR + 1, 0, 13, FLOOR + 5, 0);
        t.comment("a second leaves layer and a torch under the glass");
        t.fill(2, FLOOR + 3, -3, 11, FLOOR + 3, 3, OAK_LEAVES);
        t.set(-6, FLOOR + 1, 0, TORCH);
        t.update();
        t.expect(-13, FLOOR + 1, 0, 13, FLOOR + 5, 0);
        t.expect(-13, FLOOR + 2, -5, 13, FLOOR + 2, 5);
        t.finish();
    }

    void slabStairsOcclusion() throws Exception {
        Trace t = new Trace("slab_stairs_occlusion");
        this.floor(t);
        BlockState bottomSlab = Blocks.STONE_SLAB.defaultBlockState().setValue(SlabBlock.TYPE, SlabType.BOTTOM);
        BlockState topSlab = Blocks.STONE_SLAB.defaultBlockState().setValue(SlabBlock.TYPE, SlabType.TOP);
        BlockState stairs = Blocks.STONE_STAIRS.defaultBlockState().setValue(StairBlock.HALF, Half.BOTTOM);
        BlockState upsideDown = Blocks.STONE_STAIRS.defaultBlockState().setValue(StairBlock.HALF, Half.TOP);
        t.comment("a closed room x -8..8, z -3..3 with a roof of slabs and stairs");
        t.fill(-8, FLOOR + 1, -4, 8, FLOOR + 4, 4, STONE);
        t.fill(-7, FLOOR + 1, -3, 7, FLOOR + 3, 3, AIR);
        t.fill(-7, FLOOR + 4, -3, -4, FLOOR + 4, 3, bottomSlab);
        t.fill(-3, FLOOR + 4, -3, 0, FLOOR + 4, 3, topSlab);
        t.fill(1, FLOOR + 4, -3, 4, FLOOR + 4, 3, stairs);
        t.fill(5, FLOOR + 4, -3, 7, FLOOR + 4, 3, upsideDown);
        t.begin();
        t.comment("slabs and stairs block sky light from above through their full faces only");
        t.expect(-9, FLOOR + 1, 0, 9, FLOOR + 5, 0);
        t.comment("a torch inside, next to a bottom slab wall piece");
        t.set(0, FLOOR + 1, 0, TORCH);
        t.set(1, FLOOR + 1, 0, bottomSlab);
        t.set(-1, FLOOR + 1, 0, stairs);
        t.update();
        t.expect(-9, FLOOR + 1, -4, 9, FLOOR + 2, 4);
        t.comment("the slab replaced by a double slab");
        t.set(1, FLOOR + 1, 0, Blocks.STONE_SLAB.defaultBlockState().setValue(SlabBlock.TYPE, SlabType.DOUBLE));
        t.update();
        t.expect(-9, FLOOR + 1, -4, 9, FLOOR + 1, 4);
        t.finish();
    }

    void lavaLight() throws Exception {
        Trace t = new Trace("lava_light");
        this.floor(t);
        t.comment("a lava source, a flowing lava block and a covered lava pool");
        t.set(-6, FLOOR + 1, 0, LAVA);
        t.set(-4, FLOOR + 1, 0, LAVA.setValue(LiquidBlock.LEVEL, 3));
        t.fill(3, FLOOR + 1, -3, 9, FLOOR + 3, 3, STONE);
        t.fill(4, FLOOR + 1, -2, 8, FLOOR + 1, 2, LAVA);
        t.fill(4, FLOOR + 2, -2, 8, FLOOR + 2, 2, AIR);
        t.begin();
        t.expect(-12, FLOOR + 1, -4, 12, FLOOR + 2, 4);
        t.comment("the source removed");
        t.set(-6, FLOOR + 1, 0, AIR);
        t.update();
        t.expect(-12, FLOOR + 1, 0, 12, FLOOR + 2, 0);
        t.finish();
    }

    void crossChunkUpdate() throws Exception {
        Trace t = new Trace("cross_chunk_update");
        this.floor(t);
        t.comment("a torch on the chunk border x=15|16, and a wall along x=0 between chunks -1 and 0");
        t.fill(0, FLOOR + 1, -8, 0, FLOOR + 6, 8, STONE);
        t.begin();
        t.set(15, FLOOR + 1, 15, TORCH);
        t.update();
        t.expect(1, FLOOR + 1, 1, 31, FLOOR + 1, 31);
        t.comment("glowstone against the wall, on both sides of the chunk border");
        t.set(-1, FLOOR + 3, 0, GLOWSTONE);
        t.set(1, FLOOR + 3, 2, GLOWSTONE);
        t.update();
        t.expect(-16, FLOOR + 3, -8, 16, FLOOR + 3, 8);
        t.comment("the wall opened at the border, the torch removed");
        t.set(0, FLOOR + 3, 0, AIR);
        t.set(15, FLOOR + 1, 15, AIR);
        t.update();
        t.expect(-16, FLOOR + 3, -8, 16, FLOOR + 3, 8);
        t.expect(1, FLOOR + 1, 1, 31, FLOOR + 1, 31);
        t.finish();
    }

    void lightUpdatePacketApply() throws Exception {
        Trace t = new Trace("light_update_packet_apply");
        // the server's world: a closed glowstone room in chunk (0, 0), a pillar with a torch in chunk (1, 0)
        Arena server = new Arena(this.env);
        BlockPos.MutableBlockPos pos = new BlockPos.MutableBlockPos();
        for (int y = FLOOR; y <= FLOOR + 6; y++) {
            for (int z = 2; z <= 12; z++) {
                for (int x = 2; x <= 12; x++) {
                    boolean shell = y == FLOOR || y == FLOOR + 6 || z == 2 || z == 12 || x == 2 || x == 12;
                    server.setBlock(pos.set(x, y, z), shell ? STONE : AIR);
                }
            }
        }
        server.setBlock(new BlockPos(7, FLOOR + 3, 7), GLOWSTONE);
        for (int y = FLOOR; y <= FLOOR + 8; y++) {
            server.setBlock(new BlockPos(24, y, 8), STONE);
        }
        server.setBlock(new BlockPos(24, FLOOR + 9, 8), TORCH);
        server.light.runLightUpdates();
        t.begin();
        t.comment("light_update for chunk 0 0 alone: the client takes the server's sections");
        t.packet(new ClientboundLightUpdatePacket(new ChunkPos(0, 0), server.light, null, null));
        t.update();
        t.expect(0, FLOOR + 3, 0, 15, FLOOR + 3, 15);
        t.expect(-4, FLOOR - 1, 7, 18, FLOOR + 8, 7);
        t.comment("the room's blocks arrive as block updates");
        for (int y = FLOOR; y <= FLOOR + 6; y += 6) {
            t.packet(new ClientboundBlockUpdatePacket(new BlockPos(7, y, 7), STONE));
        }
        t.packet(new ClientboundBlockUpdatePacket(new BlockPos(7, FLOOR + 3, 7), GLOWSTONE));
        t.update();
        t.expect(-4, FLOOR - 1, 7, 18, FLOOR + 8, 7);
        t.comment("level_chunk_with_light for chunk 1 0 with its blocks and light");
        t.packet(new ClientboundLevelChunkWithLightPacket(server.chunk(1, 0), server.light, null, null));
        t.update();
        t.expect(16, FLOOR, 8, 31, FLOOR + 12, 8);
        t.expect(16, FLOOR + 9, 0, 31, FLOOR + 9, 15);
        t.comment("the chunk 0 0 sent whole, then a light_update for chunk 1 0 again");
        t.packet(new ClientboundLevelChunkWithLightPacket(server.chunk(0, 0), server.light, null, null));
        t.packet(new ClientboundLightUpdatePacket(new ChunkPos(1, 0), server.light, null, null));
        t.update();
        t.expect(0, FLOOR + 3, 0, 15, FLOOR + 3, 15);
        t.expect(-4, FLOOR - 1, 7, 31, FLOOR + 10, 7);
        t.finish();
    }

    // -------------------------------------------------------------- main

    public static void main(final String[] args) throws Exception {
        if (args.length != 1) {
            System.err.println("usage: LightOracle <fixtures/light/oracle dir>");
            System.exit(2);
        }
        OracleEnv env = OracleEnv.load();
        LightOracle oracle = new LightOracle(env, Path.of(args[0]));
        oracle.all();
        System.err.println("light oracle: " + oracle.written.size() + " traces");
        System.exit(0);
    }
}
