import it.unimi.dsi.fastutil.longs.Long2ObjectOpenHashMap;
import java.util.ArrayList;
import java.util.Collection;
import java.util.List;
import java.util.UUID;
import java.util.function.BooleanSupplier;
import java.util.function.Consumer;
import net.minecraft.client.multiplayer.ClientLevel;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Holder;
import net.minecraft.core.RegistryAccess;
import net.minecraft.core.particles.ExplosionParticleInfo;
import net.minecraft.core.particles.ParticleOptions;
import net.minecraft.core.registries.Registries;
import net.minecraft.sounds.SoundEvent;
import net.minecraft.sounds.SoundSource;
import net.minecraft.util.AbortableIterationConsumer;
import net.minecraft.util.random.WeightedList;
import net.minecraft.world.Difficulty;
import net.minecraft.world.TickRateManager;
import net.minecraft.world.attribute.EnvironmentAttributeSystem;
import net.minecraft.world.clock.ClockInstance;
import net.minecraft.world.clock.ClockManager;
import net.minecraft.world.clock.WorldClock;
import net.minecraft.world.damagesource.DamageSource;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.entity.boss.enderdragon.EnderDragonPart;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.flag.FeatureFlagSet;
import net.minecraft.world.flag.FeatureFlags;
import net.minecraft.world.item.crafting.RecipeAccess;
import net.minecraft.world.level.BlockGetter;
import net.minecraft.world.level.ChunkPos;
import net.minecraft.world.level.ExplosionDamageCalculator;
import net.minecraft.world.level.Level;
import net.minecraft.world.level.biome.Biome;
import net.minecraft.world.level.biome.Biomes;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.border.WorldBorder;
import net.minecraft.world.level.chunk.ChunkAccess;
import net.minecraft.world.level.chunk.ChunkSource;
import net.minecraft.world.level.chunk.LevelChunk;
import net.minecraft.world.level.chunk.status.ChunkStatus;
import net.minecraft.world.level.dimension.DimensionType;
import net.minecraft.world.level.entity.EntityTypeTest;
import net.minecraft.world.level.entity.LevelEntityGetter;
import net.minecraft.world.level.gameevent.GameEvent;
import net.minecraft.world.level.lighting.LevelLightEngine;
import net.minecraft.world.level.material.Fluid;
import net.minecraft.world.level.saveddata.maps.MapId;
import net.minecraft.world.level.saveddata.maps.MapItemSavedData;
import net.minecraft.world.level.storage.LevelData;
import net.minecraft.world.phys.AABB;
import net.minecraft.world.phys.Vec3;
import net.minecraft.world.scores.Scoreboard;
import net.minecraft.world.ticks.BlackholeTickAccess;
import net.minecraft.world.ticks.LevelTickAccess;
import org.jspecify.annotations.Nullable;

/**
 * Minimal client-side Level for the O1 oracle.
 *
 * isClientSide() is true, so Entity/LivingEntity/Player take the client
 * branches exactly as they do inside ClientLevel. Like the standalone
 * McWorld of mc_world_create, every chunk column is loaded and starts as
 * air; hasChunk() is always true (as ClientLevel.hasChunk). Blocks are
 * written straight into real LevelChunk sections, so every block, fluid and
 * collision query runs Mojang's own chunk code. Entities other than the
 * simulated player are static (never ticked) and only answer collision
 * queries, matching what mc_local_player_tick_move simulates.
 */
final class OracleLevel extends Level {
    private final OracleChunkSource chunkSource;
    private final WorldBorder worldBorder = new WorldBorder();
    private final TickRateManager tickRateManager = new TickRateManager();
    private final Scoreboard scoreboard = new Scoreboard();
    private final OracleEntities entities = new OracleEntities();
    private final Holder<Biome> plains;
    private final EnvironmentAttributeSystem environmentAttributes;
    private LevelData.RespawnData respawnData;

    OracleLevel(final RegistryAccess registryAccess, final Holder<DimensionType> dimensionType) {
        super(new ClientLevel.ClientLevelData(Difficulty.NORMAL, false, true), Level.OVERWORLD, registryAccess, dimensionType,
            true, false, 0L, 1000000);
        this.random.setSeed(0L);
        this.chunkSource = new OracleChunkSource(this);
        this.plains = registryAccess.lookupOrThrow(Registries.BIOME).getOrThrow(Biomes.PLAINS);
        this.respawnData = LevelData.RespawnData.of(Level.OVERWORLD, new BlockPos(8, 64, 8), 0.0F, 0.0F);
        this.environmentAttributes = EnvironmentAttributeSystem.builder().addDefaultLayers(this).build();
    }

    /** Writes a block state without neighbour or shape updates (the C world stores raw ids). */
    void putBlock(final BlockPos pos, final BlockState state) {
        this.setBlock(pos, state, Block.UPDATE_KNOWN_SHAPE, 0);
        BlockState stored = this.getBlockState(pos);
        if (stored != state) {
            throw new IllegalStateException("block at " + pos + " is " + stored + ", expected " + state);
        }
    }

    void addEntity(final Entity entity) {
        this.entities.add(entity);
    }

    /**
     * ClientLevel.sendPacketToServer hands the packet to the connection; Level's own throws. A
     * client-side entity that reports to the server while it ticks (AbstractBoat.tick sends its
     * paddle state) needs it; the oracles read the state the packet carries from the entity.
     */
    @Override
    public void sendPacketToServer(final net.minecraft.network.protocol.Packet<?> packet) {
    }

    void clearEntities() {
        this.entities.clear();
    }

    @Override
    public WorldBorder getWorldBorder() {
        return this.worldBorder;
    }

    @Override
    public List<Entity> getPushableEntities(final Entity pusher, final AABB boundingBox) {
        // ClientLevel.getPushableEntities: only the local player can be pushed, never by itself.
        return List.of();
    }

    @Override
    public boolean hasChunk(final int chunkX, final int chunkZ) {
        return true;
    }

    @Override
    public OracleChunkSource getChunkSource() {
        return this.chunkSource;
    }

    /** called for every block change of the level, in the order Level.setBlock starts them (the
     *  place oracle records the order). Every successful setBlock counts, whatever its flags: a
     *  client level's prediction handler retains the old state of each one, also of those that
     *  send no update to the renderer (UPDATE_INVISIBLE, or no UPDATE_CLIENTS). */
    public java.util.function.BiConsumer<BlockPos, BlockState> blockUpdateHook;

    @Override
    public boolean setBlock(final BlockPos pos, final BlockState state, final int updateFlags, final int updateLimit) {
        if (this.blockUpdateHook != null && !this.isOutsideBuildHeight(pos) && this.getBlockState(pos) != state) {
            this.blockUpdateHook.accept(pos.immutable(), state);
        }
        return super.setBlock(pos, state, updateFlags, updateLimit);
    }

    @Override
    public void sendBlockUpdated(final BlockPos pos, final BlockState old, final BlockState current, final int updateFlags) {
    }

    @Override
    public void playSeededSound(final @Nullable Entity except, final double x, final double y, final double z,
        final Holder<SoundEvent> sound, final SoundSource source, final float volume, final float pitch, final long seed) {
    }

    @Override
    public void playSeededSound(final @Nullable Entity except, final Entity sourceEntity, final Holder<SoundEvent> sound,
        final SoundSource source, final float volume, final float pitch, final long seed) {
    }

    @Override
    public void explode(final @Nullable Entity source, final @Nullable DamageSource damageSource,
        final @Nullable ExplosionDamageCalculator damageCalculator, final double x, final double y, final double z, final float r,
        final boolean fire, final Level.ExplosionInteraction interactionType, final ParticleOptions smallExplosionParticles,
        final ParticleOptions largeExplosionParticles, final WeightedList<ExplosionParticleInfo> secondaryParticles,
        final Holder<SoundEvent> explosionSound) {
    }

    @Override
    public String gatherChunkSourceStats() {
        return "oracle";
    }

    @Override
    public void setRespawnData(final LevelData.RespawnData respawnData) {
        this.respawnData = respawnData;
    }

    @Override
    public LevelData.RespawnData getRespawnData() {
        return this.respawnData;
    }

    @Override
    public @Nullable Entity getEntity(final int id) {
        return this.entities.get(id);
    }

    @Override
    public Collection<EnderDragonPart> dragonParts() {
        return List.of();
    }

    @Override
    public TickRateManager tickRateManager() {
        return this.tickRateManager;
    }

    @Override
    public @Nullable MapItemSavedData getMapData(final MapId id) {
        return null;
    }

    @Override
    public void destroyBlockProgress(final int id, final BlockPos blockPos, final int progress) {
    }

    @Override
    public Scoreboard getScoreboard() {
        return this.scoreboard;
    }

    @Override
    public RecipeAccess recipeAccess() {
        throw new UnsupportedOperationException("recipes are not part of the physics oracle");
    }

    @Override
    protected LevelEntityGetter<Entity> getEntities() {
        return this.entities;
    }

    @Override
    public ClockManager clockManager() {
        // A frozen clock at tick 0: the physics oracle never reads it, entities that ask (Villager
        // schedules) get a stopped, unscaled day.
        return definition -> new ClockInstance() {
            @Override
            public long totalTicks() {
                return 0L;
            }

            @Override
            public float partialTick() {
                return 0.0F;
            }

            @Override
            public float rate() {
                return 1.0F;
            }

            @Override
            public boolean isPaused() {
                return true;
            }
        };
    }

    @Override
    public EnvironmentAttributeSystem environmentAttributes() {
        return this.environmentAttributes;
    }

    @Override
    public LevelTickAccess<Block> getBlockTicks() {
        return BlackholeTickAccess.emptyLevelList();
    }

    @Override
    public LevelTickAccess<Fluid> getFluidTicks() {
        return BlackholeTickAccess.emptyLevelList();
    }

    @Override
    public void levelEvent(final @Nullable Entity source, final int type, final BlockPos pos, final int data) {
    }

    @Override
    public void gameEvent(final Holder<GameEvent> gameEvent, final Vec3 position, final GameEvent.Context context) {
    }

    @Override
    public List<? extends Player> players() {
        return List.of();
    }

    @Override
    public Holder<Biome> getUncachedNoiseBiome(final int quartX, final int quartY, final int quartZ) {
        return this.plains;
    }

    @Override
    public FeatureFlagSet enabledFeatures() {
        return FeatureFlags.DEFAULT_FLAGS;
    }

    @Override
    public int getSeaLevel() {
        return 63;
    }

    @Override
    public void addParticle(final ParticleOptions particle, final double x, final double y, final double z, final double xd,
        final double yd, final double zd) {
    }

    /** Every column is loaded: chunks are created on first access, filled with air. */
    static final class OracleChunkSource extends ChunkSource {
        private final OracleLevel level;
        private final Long2ObjectOpenHashMap<LevelChunk> chunks = new Long2ObjectOpenHashMap<>();
        private final LevelLightEngine lightEngine;

        OracleChunkSource(final OracleLevel level) {
            this.level = level;
            this.lightEngine = new LevelLightEngine(this, false, false);
        }

        LevelChunk chunk(final int x, final int z) {
            return this.chunks.computeIfAbsent(ChunkPos.pack(x, z), key -> new LevelChunk(this.level, new ChunkPos(x, z)));
        }

        @Override
        public ChunkAccess getChunk(final int x, final int z, final ChunkStatus targetStatus, final boolean loadOrGenerate) {
            return this.chunk(x, z);
        }

        @Override
        public void tick(final BooleanSupplier haveTime, final boolean tickChunks) {
        }

        @Override
        public String gatherStats() {
            return "oracle chunks: " + this.chunks.size();
        }

        @Override
        public int getLoadedChunksCount() {
            return this.chunks.size();
        }

        @Override
        public LevelLightEngine getLightEngine() {
            return this.lightEngine;
        }

        @Override
        public BlockGetter getLevel() {
            return this.level;
        }
    }

    /** Static entities (boats, ...) the player can collide with. */
    static final class OracleEntities implements LevelEntityGetter<Entity> {
        private final List<Entity> list = new ArrayList<>();

        void add(final Entity entity) {
            this.list.add(entity);
        }

        void clear() {
            this.list.clear();
        }

        @Override
        public @Nullable Entity get(final int id) {
            for (Entity entity : this.list) {
                if (entity.getId() == id) {
                    return entity;
                }
            }
            return null;
        }

        @Override
        public @Nullable Entity get(final UUID id) {
            for (Entity entity : this.list) {
                if (entity.getUUID().equals(id)) {
                    return entity;
                }
            }
            return null;
        }

        @Override
        public Iterable<Entity> getAll() {
            return this.list;
        }

        @Override
        public <U extends Entity> void get(final EntityTypeTest<Entity, U> type, final AbortableIterationConsumer<U> consumer) {
            for (Entity entity : this.list) {
                U cast = type.tryCast(entity);
                if (cast != null && consumer.accept(cast).shouldAbort()) {
                    return;
                }
            }
        }

        @Override
        public void get(final AABB bb, final Consumer<Entity> output) {
            for (Entity entity : this.list) {
                if (entity.getBoundingBox().intersects(bb)) {
                    output.accept(entity);
                }
            }
        }

        @Override
        public <U extends Entity> void get(final EntityTypeTest<Entity, U> type, final AABB bb, final AbortableIterationConsumer<U> consumer) {
            for (Entity entity : this.list) {
                if (entity.getBoundingBox().intersects(bb)) {
                    U cast = type.tryCast(entity);
                    if (cast != null && consumer.accept(cast).shouldAbort()) {
                        return;
                    }
                }
            }
        }
    }
}
