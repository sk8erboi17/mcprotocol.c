/*
 * The client Level of the menu oracle: isClientSide() is true, so Player,
 * InventoryMenu and every other menu take the client branches they take
 * inside ClientLevel. Nothing ticks and no block is ever placed; the level
 * only exists so that a Player, the menus and the mount entities can be
 * built. recipeAccess() answers with the property sets the oracle chose,
 * standing in for the ClientRecipeContainer a client builds from
 * update_recipes.
 *
 * Never committed with Mojang code: this file only extends classes of the
 * 26.3 classpath (see run.sh).
 */

import it.unimi.dsi.fastutil.longs.Long2ObjectOpenHashMap;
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
import net.minecraft.world.clock.ClockManager;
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

final class MenuLevel extends Level {
    private final RecipeAccess recipes;
    private final AirChunks chunks = new AirChunks(this);
    private final WorldBorder worldBorder = new WorldBorder();
    private final TickRateManager tickRateManager = new TickRateManager();
    private final Scoreboard scoreboard = new Scoreboard();
    private final Holder<Biome> plains;
    private final EnvironmentAttributeSystem environmentAttributes;
    private LevelData.RespawnData respawnData = LevelData.RespawnData.of(Level.OVERWORLD, BlockPos.ZERO, 0.0F, 0.0F);

    MenuLevel(final RegistryAccess registries, final Holder<DimensionType> dimensionType, final RecipeAccess recipes) {
        super(new ClientLevel.ClientLevelData(Difficulty.NORMAL, false, true), Level.OVERWORLD, registries, dimensionType,
            true, false, 0L, 1000000);
        this.recipes = recipes;
        this.random.setSeed(0L);
        this.plains = registries.lookupOrThrow(Registries.BIOME).getOrThrow(Biomes.PLAINS);
        this.environmentAttributes = EnvironmentAttributeSystem.builder().addDefaultLayers(this).build();
    }

    @Override
    public RecipeAccess recipeAccess() {
        return this.recipes;
    }

    @Override
    public ChunkSource getChunkSource() {
        return this.chunks;
    }

    @Override
    public boolean hasChunk(final int chunkX, final int chunkZ) {
        return true;
    }

    @Override
    public WorldBorder getWorldBorder() {
        return this.worldBorder;
    }

    @Override
    public TickRateManager tickRateManager() {
        return this.tickRateManager;
    }

    @Override
    public Scoreboard getScoreboard() {
        return this.scoreboard;
    }

    @Override
    public EnvironmentAttributeSystem environmentAttributes() {
        return this.environmentAttributes;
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
    public void setRespawnData(final LevelData.RespawnData respawnData) {
        this.respawnData = respawnData;
    }

    @Override
    public LevelData.RespawnData getRespawnData() {
        return this.respawnData;
    }

    @Override
    public ClockManager clockManager() {
        return definition -> {
            throw new UnsupportedOperationException("world clocks are not part of the menu oracle");
        };
    }

    /* no entity is ever added to this level */

    @Override
    protected LevelEntityGetter<Entity> getEntities() {
        return NO_ENTITIES;
    }

    @Override
    public @Nullable Entity getEntity(final int id) {
        return null;
    }

    @Override
    public Collection<EnderDragonPart> dragonParts() {
        return List.of();
    }

    @Override
    public List<? extends Player> players() {
        return List.of();
    }

    @Override
    public @Nullable MapItemSavedData getMapData(final MapId id) {
        return null;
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
    public String gatherChunkSourceStats() {
        return "menu oracle";
    }

    /* effects a client would draw or play: dropped */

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
    public void destroyBlockProgress(final int id, final BlockPos blockPos, final int progress) {
    }

    @Override
    public void levelEvent(final @Nullable Entity source, final int type, final BlockPos pos, final int data) {
    }

    @Override
    public void gameEvent(final Holder<GameEvent> gameEvent, final Vec3 position, final GameEvent.Context context) {
    }

    @Override
    public void addParticle(final ParticleOptions particle, final double x, final double y, final double z, final double xd,
        final double yd, final double zd) {
    }

    /** Every column is loaded and made of air, created when first asked for. */
    static final class AirChunks extends ChunkSource {
        private final MenuLevel level;
        private final Long2ObjectOpenHashMap<LevelChunk> chunks = new Long2ObjectOpenHashMap<>();
        private final LevelLightEngine lightEngine = new LevelLightEngine(this, false, false);

        AirChunks(final MenuLevel level) {
            this.level = level;
        }

        @Override
        public ChunkAccess getChunk(final int x, final int z, final ChunkStatus targetStatus, final boolean loadOrGenerate) {
            return this.chunks.computeIfAbsent(ChunkPos.pack(x, z), key -> new LevelChunk(this.level, new ChunkPos(x, z)));
        }

        @Override
        public void tick(final BooleanSupplier haveTime, final boolean tickChunks) {
        }

        @Override
        public String gatherStats() {
            return "menu oracle chunks: " + this.chunks.size();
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

    private static final LevelEntityGetter<Entity> NO_ENTITIES = new LevelEntityGetter<>() {
        @Override
        public @Nullable Entity get(final int id) {
            return null;
        }

        @Override
        public @Nullable Entity get(final UUID id) {
            return null;
        }

        @Override
        public Iterable<Entity> getAll() {
            return List.of();
        }

        @Override
        public <U extends Entity> void get(final EntityTypeTest<Entity, U> type, final AbortableIterationConsumer<U> consumer) {
        }

        @Override
        public void get(final AABB bb, final Consumer<Entity> output) {
        }

        @Override
        public <U extends Entity> void get(final EntityTypeTest<Entity, U> type, final AABB bb,
            final AbortableIterationConsumer<U> consumer) {
        }
    };
}
