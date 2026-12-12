/*
 * Shared environment of the MEDIUM inventory and light oracles (protocol
 * 777, Minecraft 26.3). Never committed with Mojang code: this file only
 * drives Mojang classes from the 26.3 classpath (see run.sh).
 *
 * Server side: the vanilla data pack is loaded through WorldLoader exactly as
 * a dedicated server loads it (registries, tags, recipes), so the setup
 * packets the traces carry (registry_data, update_tags,
 * update_enabled_features, update_recipes) are the ones a vanilla server
 * sends, built by the same Mojang code the server runs.
 *
 * Client side: a client Level (isClientSide() == true) built on those
 * registries, whose recipeAccess() is the ClientRecipeContainer the client
 * builds from update_recipes, and a Player subclass standing in for
 * LocalPlayer (game mode, drop throttler, creative drop path). Packets are
 * encoded and decoded with the real 26.3 protocol codecs (GameProtocols,
 * ConfigurationProtocols), so every byte a trace holds comes from Mojang
 * code.
 */

import com.mojang.authlib.GameProfile;
import com.mojang.serialization.Lifecycle;
import io.netty.buffer.ByteBuf;
import io.netty.buffer.Unpooled;
import java.util.ArrayList;
import java.util.Collection;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.UUID;
import java.util.function.BooleanSupplier;
import java.util.function.Consumer;
import net.minecraft.SharedConstants;
import net.minecraft.commands.Commands;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Holder;
import net.minecraft.core.LayeredRegistryAccess;
import net.minecraft.core.MappedRegistry;
import net.minecraft.core.Registry;
import net.minecraft.core.RegistryAccess;
import net.minecraft.core.RegistrySynchronization;
import net.minecraft.core.particles.ExplosionParticleInfo;
import net.minecraft.core.particles.ParticleOptions;
import net.minecraft.core.registries.Registries;
import net.minecraft.nbt.NbtOps;
import net.minecraft.nbt.Tag;
import net.minecraft.network.ProtocolInfo;
import net.minecraft.network.RegistryFriendlyByteBuf;
import net.minecraft.network.protocol.Packet;
import net.minecraft.network.protocol.common.ClientboundUpdateTagsPacket;
import net.minecraft.network.protocol.configuration.ClientConfigurationPacketListener;
import net.minecraft.network.protocol.configuration.ClientboundRegistryDataPacket;
import net.minecraft.network.protocol.configuration.ClientboundUpdateEnabledFeaturesPacket;
import net.minecraft.network.protocol.configuration.ConfigurationProtocols;
import net.minecraft.network.protocol.game.ClientGamePacketListener;
import net.minecraft.network.protocol.game.ClientboundUpdateRecipesPacket;
import net.minecraft.network.protocol.game.GameProtocols;
import net.minecraft.network.protocol.game.ServerGamePacketListener;
import net.minecraft.resources.ResourceKey;
import net.minecraft.server.Bootstrap;
import net.minecraft.server.RegistryLayer;
import net.minecraft.server.ReloadableServerResources;
import net.minecraft.server.WorldLoader;
import net.minecraft.server.packs.repository.KnownPack;
import net.minecraft.server.packs.repository.PackRepository;
import net.minecraft.server.packs.repository.ServerPacksSource;
import net.minecraft.server.packs.resources.CloseableResourceManager;
import net.minecraft.server.permissions.LevelBasedPermissionSet;
import net.minecraft.sounds.SoundEvent;
import net.minecraft.sounds.SoundSource;
import net.minecraft.tags.TagNetworkSerialization;
import net.minecraft.util.TickThrottler;
import net.minecraft.util.Util;
import net.minecraft.util.random.WeightedList;
import net.minecraft.world.Difficulty;
import net.minecraft.world.TickRateManager;
import net.minecraft.world.clock.ClockManager;
import net.minecraft.world.attribute.EnvironmentAttributeSystem;
import net.minecraft.world.damagesource.DamageSource;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.entity.boss.enderdragon.EnderDragonPart;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.flag.FeatureFlagSet;
import net.minecraft.world.flag.FeatureFlags;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.crafting.RecipePropertySet;
import net.minecraft.world.item.crafting.RecipeAccess;
import net.minecraft.world.level.ExplosionDamageCalculator;
import net.minecraft.world.level.GameType;
import net.minecraft.world.level.Level;
import net.minecraft.world.level.WorldDataConfiguration;
import net.minecraft.world.level.biome.Biome;
import net.minecraft.world.level.biome.Biomes;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.border.WorldBorder;
import net.minecraft.world.level.chunk.ChunkAccess;
import net.minecraft.world.level.chunk.ChunkSource;
import net.minecraft.world.level.chunk.LevelChunk;
import net.minecraft.world.level.chunk.status.ChunkStatus;
import net.minecraft.world.level.dimension.BuiltinDimensionTypes;
import net.minecraft.world.level.dimension.DimensionType;
import net.minecraft.world.level.dimension.LevelStem;
import net.minecraft.world.level.entity.LevelEntityGetter;
import net.minecraft.world.level.gameevent.GameEvent;
import net.minecraft.world.level.levelgen.WorldDimensions;
import net.minecraft.world.level.levelgen.presets.WorldPresets;
import net.minecraft.world.level.lighting.LevelLightEngine;
import net.minecraft.world.level.material.Fluid;
import net.minecraft.world.level.saveddata.maps.MapId;
import net.minecraft.world.level.saveddata.maps.MapItemSavedData;
import net.minecraft.world.level.storage.LevelData;
import net.minecraft.world.phys.Vec3;
import net.minecraft.world.scores.Scoreboard;
import net.minecraft.world.ticks.BlackholeTickAccess;
import net.minecraft.world.ticks.LevelTickAccess;
import net.minecraft.client.multiplayer.ClientLevel;
import net.minecraft.client.multiplayer.ClientRecipeContainer;

final class OracleEnv {
    static final int PROTOCOL = 777;

    final LayeredRegistryAccess<RegistryLayer> layers;
    final RegistryAccess.Frozen registries;
    final ReloadableServerResources resources;
    final FeatureFlagSet features;
    final List<KnownPack> knownPacks;
    final ProtocolInfo<ClientGamePacketListener> clientboundPlay;

    private record Loaded(CloseableResourceManager resources, ReloadableServerResources managers, LayeredRegistryAccess<RegistryLayer> layers) {
    }

    private OracleEnv(final Loaded loaded) {
        this.layers = loaded.layers();
        this.registries = loaded.layers().compositeAccess();
        this.resources = loaded.managers();
        this.features = WorldDataConfiguration.DEFAULT.enabledFeatures();
        this.knownPacks = loaded.resources().listPacks().flatMap(pack -> pack.location().knownPackInfo().stream()).toList();
        this.clientboundPlay = GameProtocols.CLIENTBOUND_TEMPLATE.bind(RegistryFriendlyByteBuf.decorator(this.registries));
        // MinecraftServer constructor: recipe property sets and stonecutter recipes
        this.resources.getRecipeManager().finalizeRecipeLoading(this.features);
    }

    /* Bootstraps the game and loads the vanilla data pack as a dedicated
     * server with the default world configuration does. */
    static OracleEnv load() throws Exception {
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        PackRepository repository = ServerPacksSource.createVanillaTrustedRepository();
        repository.reload();
        WorldLoader.PackConfig packConfig = new WorldLoader.PackConfig(repository, WorldDataConfiguration.DEFAULT, false, true);
        WorldLoader.InitConfig init = new WorldLoader.InitConfig(packConfig, Commands.CommandSelection.DEDICATED, LevelBasedPermissionSet.OWNER);
        // everything on this thread (no background executor): identity hash codes, which order the
        // identity-keyed maps written to the traces, then repeat from run to run
        Loaded loaded = Util.<Loaded>blockUntilDone(executor -> WorldLoader.load(init, context -> {
            Registry<LevelStem> noDatapackDimensions = new MappedRegistry<>(Registries.LEVEL_STEM, Lifecycle.stable()).freeze();
            WorldDimensions dimensions = context.datapackWorldRegistries()
                .lookupOrThrow(Registries.WORLD_PRESET)
                .getOrThrow(WorldPresets.NORMAL)
                .value()
                .createWorldDimensions();
            WorldDimensions.Complete complete = dimensions.bake(noDatapackDimensions);
            return new WorldLoader.DataLoadOutput<Void>(null, complete.dimensionsRegistryAccess());
        }, (resources, managers, layers, cookie) -> new Loaded(resources, managers, layers), Runnable::run, executor)).get();
        return new OracleEnv(loaded);
    }

    // ------------------------------------------------------------ packets

    record Encoded(int id, byte[] payload) {
    }

    private static Encoded split(final ByteBuf buf) {
        int id = readVarInt(buf);
        byte[] payload = new byte[buf.readableBytes()];
        buf.readBytes(payload);
        return new Encoded(id, payload);
    }

    static int readVarInt(final ByteBuf buf) {
        int value = 0;
        for (int shift = 0; shift < 35; shift += 7) {
            byte b = buf.readByte();
            value |= (b & 0x7F) << shift;
            if ((b & 0x80) == 0) {
                return value;
            }
        }
        throw new IllegalStateException("varint too long");
    }

    @SuppressWarnings({"unchecked", "rawtypes"})
    Encoded encodeClientboundPlay(final Packet<? super ClientGamePacketListener> packet) {
        ByteBuf buf = Unpooled.buffer();
        ((ProtocolInfo) this.clientboundPlay).codec().encode(buf, packet);
        return split(buf);
    }

    /* decodes id + payload with the clientbound PLAY codec, as the client's
     * PacketDecoder does; the whole payload must be consumed */
    Packet<? super ClientGamePacketListener> decodeClientboundPlay(final Encoded encoded) {
        ByteBuf buf = Unpooled.buffer();
        writeVarInt(buf, encoded.id());
        buf.writeBytes(encoded.payload());
        Packet<? super ClientGamePacketListener> packet = this.clientboundPlay.codec().decode(buf);
        if (buf.isReadable()) {
            throw new IllegalStateException("clientbound packet " + encoded.id() + " not fully read");
        }
        return packet;
    }

    @SuppressWarnings({"unchecked", "rawtypes"})
    static Encoded encodeClientboundConfiguration(final Packet<? super ClientConfigurationPacketListener> packet) {
        ByteBuf buf = Unpooled.buffer();
        ((ProtocolInfo) ConfigurationProtocols.CLIENTBOUND).codec().encode(buf, packet);
        return split(buf);
    }

    @SuppressWarnings({"unchecked", "rawtypes"})
    Encoded encodeServerboundPlay(final Packet<? super ServerGamePacketListener> packet, final boolean hasInfiniteMaterials) {
        ProtocolInfo<ServerGamePacketListener> info = GameProtocols.SERVERBOUND_TEMPLATE.bind(RegistryFriendlyByteBuf.decorator(this.registries), new GameProtocols.Context() {
            @Override
            public boolean hasInfiniteMaterials() {
                return hasInfiniteMaterials;
            }

            @Override
            public boolean canUseCommandBlocks() {
                return false;
            }
        });
        ByteBuf buf = Unpooled.buffer();
        ((ProtocolInfo) info).codec().encode(buf, packet);
        return split(buf);
    }

    static void writeVarInt(final ByteBuf buf, int value) {
        while ((value & ~0x7F) != 0) {
            buf.writeByte((value & 0x7F) | 0x80);
            value >>>= 7;
        }
        buf.writeByte(value);
    }

    RegistryFriendlyByteBuf buffer(final RegistryAccess access) {
        return new RegistryFriendlyByteBuf(Unpooled.buffer(), access);
    }

    static byte[] bytes(final ByteBuf buf) {
        byte[] out = new byte[buf.readableBytes()];
        buf.getBytes(buf.readerIndex(), out);
        return out;
    }

    // ------------------------------------------------- server setup packets

    /* SynchronizeRegistriesTask.sendRegistries with the vanilla known pack
     * accepted: one registry_data per synchronized registry, entries in
     * registry order without data. */
    void registryDataPackets(final Consumer<ClientboundRegistryDataPacket> out) {
        var ops = this.registries.createSerializationContext(NbtOps.INSTANCE);
        RegistrySynchronization.packRegistries(ops, this.layers.getAccessFrom(RegistryLayer.WORLD), Set.copyOf(this.knownPacks),
            (key, entries) -> out.accept(new ClientboundRegistryDataPacket(key, entries)));
    }

    /* update_tags as SynchronizeRegistriesTask / PlayerList send it, limited
     * to the given registries (all when null) */
    ClientboundUpdateTagsPacket tagsPacket(final Collection<ResourceKey<? extends Registry<?>>> only) {
        Map<ResourceKey<? extends Registry<?>>, TagNetworkSerialization.NetworkPayload> all = TagNetworkSerialization.serializeTagsToNetwork(this.layers);
        if (only == null) {
            return new ClientboundUpdateTagsPacket(all);
        }
        // the tags of a registry come from a hash-ordered map that changes
        // from run to run: sent sorted by tag id
        Map<ResourceKey<? extends Registry<?>>, TagNetworkSerialization.NetworkPayload> subset = new java.util.LinkedHashMap<>();
        for (ResourceKey<? extends Registry<?>> key : only) {
            TagNetworkSerialization.NetworkPayload payload = all.get(key);
            if (payload == null) {
                throw new IllegalArgumentException("no tags for " + key);
            }
            Map<net.minecraft.resources.Identifier, it.unimi.dsi.fastutil.ints.IntList> tags = new java.util.LinkedHashMap<>();
            payload.tags().entrySet().stream()
                .sorted(Map.Entry.comparingByKey(java.util.Comparator.comparing(net.minecraft.resources.Identifier::toString)))
                .forEach(entry -> tags.put(entry.getKey(), entry.getValue()));
            subset.put(key, new TagNetworkSerialization.NetworkPayload(tags));
        }
        return new ClientboundUpdateTagsPacket(subset);
    }

    ClientboundUpdateEnabledFeaturesPacket enabledFeaturesPacket() {
        return new ClientboundUpdateEnabledFeaturesPacket(FeatureFlags.REGISTRY.toNames(this.features));
    }

    /* PlayerList.placeNewPlayer: update_recipes */
    ClientboundUpdateRecipesPacket recipesPacket() {
        var manager = this.resources.getRecipeManager();
        // The server writes the property sets from hash-ordered maps and sets
        // (identity hashes, Set.copyOf), so their order changes from run to
        // run; the oracle sends them sorted: sets by key, items by id.
        Map<ResourceKey<RecipePropertySet>, RecipePropertySet> sorted = new java.util.LinkedHashMap<>();
        manager.getSynchronizedItemProperties().entrySet().stream()
            .sorted(Map.Entry.comparingByKey(java.util.Comparator.comparing(key -> key.identifier().toString())))
            .forEach(entry -> sorted.put(entry.getKey(), sortedPropertySet(entry.getValue())));
        return new ClientboundUpdateRecipesPacket(sorted, manager.getSynchronizedStonecutterRecipes());
    }

    /* the same RecipePropertySet with its items in item id order */
    @SuppressWarnings("unchecked")
    private static RecipePropertySet sortedPropertySet(final RecipePropertySet set) {
        try {
            java.lang.reflect.Field field = RecipePropertySet.class.getDeclaredField("items");
            field.setAccessible(true);
            java.util.Set<net.minecraft.core.Holder<net.minecraft.world.item.Item>> items =
                (java.util.Set<net.minecraft.core.Holder<net.minecraft.world.item.Item>>) field.get(set);
            java.util.Set<net.minecraft.core.Holder<net.minecraft.world.item.Item>> ordered = new java.util.LinkedHashSet<>();
            items.stream()
                .sorted(java.util.Comparator.comparingInt(holder -> net.minecraft.core.registries.BuiltInRegistries.ITEM.getId(holder.value())))
                .forEach(ordered::add);
            java.lang.reflect.Constructor<RecipePropertySet> constructor = RecipePropertySet.class.getDeclaredConstructor(java.util.Set.class);
            constructor.setAccessible(true);
            return constructor.newInstance(java.util.Collections.unmodifiableSet(ordered));
        } catch (ReflectiveOperationException e) {
            throw new IllegalStateException(e);
        }
    }

    // ------------------------------------------------------- client level

    /* The parts of ClientLevel the menus and the light engine read: client
     * side, the received registries, the ClientRecipeContainer of
     * update_recipes, the enabled features, the entities add_entity created
     * (getEntity, for mount_screen_open); chunks come from an
     * OracleChunkSource (light oracle) or none (inventory oracle). */
    static final class ClientWorld extends Level {
        private final OracleEnv env;
        RecipeAccess recipes = new ClientRecipeContainer(Map.of(), net.minecraft.world.item.crafting.SelectableRecipe.SingleInputSet.empty());
        ChunkSource chunkSource;
        private final WorldBorder border = new WorldBorder();
        private final Scoreboard scoreboard = new Scoreboard();
        private final TickRateManager tickRateManager = new TickRateManager();
        // ClientLevel's entity storage, only for getEntity: the entities add_entity created (mount menus)
        final Map<Integer, Entity> entities = new java.util.HashMap<>();

        ClientWorld(final OracleEnv env, final ResourceKey<DimensionType> dimensionType) {
            super(
                new ClientLevel.ClientLevelData(Difficulty.NORMAL, false, false),
                Level.OVERWORLD,
                env.registries,
                env.registries.lookupOrThrow(Registries.DIMENSION_TYPE).getOrThrow(dimensionType),
                true,
                false,
                0L,
                1000000
            );
            this.env = env;
        }

        ClientWorld(final OracleEnv env) {
            this(env, BuiltinDimensionTypes.OVERWORLD);
        }

        @Override
        public RecipeAccess recipeAccess() {
            return this.recipes;
        }

        @Override
        public FeatureFlagSet enabledFeatures() {
            return this.env.features;
        }

        @Override
        public ChunkSource getChunkSource() {
            if (this.chunkSource == null) {
                throw new UnsupportedOperationException("no chunk source");
            }
            return this.chunkSource;
        }

        // ClientLevel.getEntities for the oracles that need an entity search; null: unsupported
        LevelEntityGetter<Entity> entityGetter;

        @Override
        protected LevelEntityGetter<Entity> getEntities() {
            if (this.entityGetter == null) {
                throw new UnsupportedOperationException("getEntities");
            }
            return this.entityGetter;
        }

        @Override
        public int getSeaLevel() {
            return 63;
        }

        @Override
        public String gatherChunkSourceStats() {
            return "";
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
        public Holder<Biome> getUncachedNoiseBiome(final int quartX, final int quartY, final int quartZ) {
            return this.registryAccess().lookupOrThrow(Registries.BIOME).getOrThrow(Biomes.PLAINS);
        }

        @Override
        public TickRateManager tickRateManager() {
            return this.tickRateManager;
        }

        @Override
        public ClockManager clockManager() {
            throw new UnsupportedOperationException("clockManager");
        }

        private EnvironmentAttributeSystem attributes;

        /* ClientLevel's dimension and biome layers (addStaticLayers). Its
         * clock and weather layers are left out: they need a ClockManager,
         * and no attribute the oracles read (gameplay/water_evaporates) is
         * on a vanilla timeline or in WeatherAttributes. */
        @Override
        public EnvironmentAttributeSystem environmentAttributes() {
            if (this.attributes == null) {
                this.attributes = EnvironmentAttributeSystem.builder().addStaticLayers(this).build();
            }
            return this.attributes;
        }

        @Override
        public Entity getEntity(final int id) {
            return this.entities.get(id);
        }

        @Override
        public WorldBorder getWorldBorder() {
            return this.border;
        }

        @Override
        public MapItemSavedData getMapData(final MapId id) {
            return null;
        }

        @Override
        public LevelData.RespawnData getRespawnData() {
            return this.levelData.getRespawnData();
        }

        @Override
        public void setRespawnData(final LevelData.RespawnData respawnData) {
        }

        @Override
        public Scoreboard getScoreboard() {
            return this.scoreboard;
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
        public void destroyBlockProgress(final int id, final BlockPos blockPos, final int progress) {
        }

        @Override
        public void explode(final Entity source, final DamageSource damageSource, final ExplosionDamageCalculator damageCalculator, final double x, final double y,
            final double z, final float r, final boolean fire, final Level.ExplosionInteraction interactionType, final ParticleOptions smallExplosionParticles,
            final ParticleOptions largeExplosionParticles, final WeightedList<ExplosionParticleInfo> blockParticles, final Holder<SoundEvent> explosionSound) {
        }

        @Override
        public void playSeededSound(final Entity except, final double x, final double y, final double z, final Holder<SoundEvent> sound, final SoundSource source,
            final float volume, final float pitch, final long seed) {
        }

        @Override
        public void playSeededSound(final Entity except, final Entity sourceEntity, final Holder<SoundEvent> sound, final SoundSource source, final float volume,
            final float pitch, final long seed) {
        }

        @Override
        public void sendBlockUpdated(final BlockPos pos, final BlockState old, final BlockState current, final int updateFlags) {
        }

        @Override
        public void gameEvent(final Holder<GameEvent> gameEvent, final Vec3 position, final GameEvent.Context context) {
        }

        @Override
        public void levelEvent(final Entity source, final int type, final BlockPos pos, final int data) {
        }
    }

    // -------------------------------------------------------- local player

    /* Player as LocalPlayer behaves for the inventory: the game mode the
     * server set (AbstractClientPlayer.gameMode reads PlayerInfo),
     * LocalPlayer.canDropItems (drop spam throttler),
     * LocalPlayer.handleCreativeModeItemDrop (MultiPlayerGameMode) and the
     * LocalPlayer using-item state. */
    static final class LocalPlayerStandIn extends Player {
        GameType gameType = GameType.SURVIVAL;
        final TickThrottler dropSpamThrottler = new TickThrottler(20, 1280);
        Consumer<ItemStack> creativeDrop = stack -> {
        };

        LocalPlayerStandIn(final Level level) {
            super(level, new GameProfile(new UUID(0x6d6370726f746f63L, 0x6f6c2e6f7261636cL), "oracle"));
        }

        @Override
        public GameType gameMode() {
            return this.gameType;
        }

        @Override
        public boolean canDropItems() {
            return this.dropSpamThrottler.isUnderThreshold();
        }

        @Override
        public void handleCreativeModeItemDrop(final ItemStack stack) {
            this.creativeDrop.accept(stack);
        }

        void clientSideCloseContainer() {
            this.closeContainer();
        }

        /* LocalPlayer.getViewYRot: the body yaw. LivingEntity's is yHeadRot,
         * which its constructor draws at random. */
        @Override
        public float getViewYRot(final float a) {
            return this.getYRot(a);
        }

        // LocalPlayer.permissions: what entity events 24 to 28 set
        net.minecraft.server.permissions.PermissionSet permissions = net.minecraft.server.permissions.PermissionSet.NO_PERMISSIONS;

        @Override
        public net.minecraft.server.permissions.PermissionSet permissions() {
            return this.permissions;
        }

        // LocalPlayer keeps its own using-item state (the entity flags are server data)
        private boolean startedUsingItem;
        private net.minecraft.world.InteractionHand usingItemHand;

        /* LocalPlayer.startUsingItem */
        @Override
        public void startUsingItem(final net.minecraft.world.InteractionHand hand) {
            ItemStack itemStack = this.getItemInHand(hand);
            if (!itemStack.isEmpty() && !this.isUsingItem()) {
                super.startUsingItem(hand);
                this.startedUsingItem = true;
                this.usingItemHand = hand;
            }
        }

        /* LocalPlayer.isUsingItem */
        @Override
        public boolean isUsingItem() {
            return this.startedUsingItem;
        }

        /* LocalPlayer.stopUsingItem */
        @Override
        public void stopUsingItem() {
            super.stopUsingItem();
            this.startedUsingItem = false;
        }

        /* LocalPlayer.getUsedItemHand */
        @Override
        public net.minecraft.world.InteractionHand getUsedItemHand() {
            return java.util.Objects.requireNonNullElse(this.usingItemHand, net.minecraft.world.InteractionHand.MAIN_HAND);
        }
    }
}
