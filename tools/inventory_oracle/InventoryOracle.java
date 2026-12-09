/*
 * Inventory oracle for the MEDIUM level (protocol 777, Minecraft 26.3):
 * writes the "mcinv 1" traces of tests/fixtures/inventory/oracle.
 *
 * Every scenario runs real Mojang menus on a client-side Player
 * (OracleEnv.LocalPlayerStandIn on a Level with isClientSide() == true):
 * - setup packets are built by the Mojang server code paths (registry_data,
 *   update_tags, update_enabled_features, update_recipes as a vanilla server
 *   sends them; slots and screens as Mojang packets), encoded and decoded
 *   with the 26.3 protocol codecs, then applied as the
 *   ClientPacketListener handlers apply them;
 * - actions follow the client code paths: MultiPlayerGameMode
 *   (handleContainerInput with its ItemStack copies, ItemStack.matches,
 *   Int2ObjectOpenHashMap and HashedStack.create over
 *   RegistryOps(HashOps.CRC32C_INSTANCE), ensureHasSentCarriedItem,
 *   dropItem, handleSlotStateChanged, handleInventoryButtonClick, creative
 *   add/drop, useItem and releaseUsingItem with the prediction sequence),
 *   LocalPlayer.closeContainer, Minecraft.handleKeybinds and startUseItem,
 *   ClientPacketListener.handleRespawn, and the screens whose code sends
 *   packets or changes the menu (AnvilScreen name
 *   box, MerchantScreen.postButtonClick, BeaconScreen confirm, CrafterScreen
 *   slot toggle, the button paths of the enchantment, stonecutter, loom
 *   and lectern screens);
 * - every serverbound packet is encoded with the 26.3 serverbound codec and
 *   written as "send" lines; after each action the trace states the open
 *   menu, every slot of it, the carried stack, the data slots and the
 *   inventory slots the menu does not show.
 *
 * HASH scenarios also list expect_hash lines: TypedDataComponent.encodeValue
 * over RegistryOps(HashOps.CRC32C_INSTANCE), as
 * ClientPacketListener.decoratedHashOpsGenerator.
 *
 * Output is deterministic for a given jar, JVM and machine; run.sh checks
 * it with two runs. Two things in Mojang's output follow the JVM's identity
 * hash codes and are fixed here: container_click lists the component hashes
 * of a HashedStack from an IdentityHashMap (the trace sorts them by type
 * id), and an ItemEnchantments map is written in the order of its hash
 * table (stacks in clientbound packets are given as the client re-encodes
 * them, and only stacks the client decodes back into the same order are
 * used; see Trace.roundTrip).
 */

import com.google.common.hash.HashCode;
import com.google.gson.JsonParser;
import com.mojang.serialization.JsonOps;
import io.netty.buffer.Unpooled;
import it.unimi.dsi.fastutil.ints.Int2ObjectMap;
import it.unimi.dsi.fastutil.ints.Int2ObjectOpenHashMap;
import java.io.IOException;
import java.lang.reflect.Field;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.HexFormat;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Map;
import java.util.Objects;
import java.util.Optional;
import java.util.Set;
import java.util.TreeMap;
import java.util.function.Consumer;
import java.util.stream.Stream;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Direction;
import net.minecraft.core.Holder;
import net.minecraft.core.NonNullList;
import net.minecraft.core.Registry;
import net.minecraft.core.RegistryAccess;
import net.minecraft.core.component.DataComponentPatch;
import net.minecraft.core.component.DataComponentType;
import net.minecraft.core.component.TypedDataComponent;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.core.registries.Registries;
import net.minecraft.network.HashedPatchMap;
import net.minecraft.network.HashedStack;
import net.minecraft.network.ProtocolInfo;
import net.minecraft.network.RegistryFriendlyByteBuf;
import net.minecraft.network.chat.Component;
import net.minecraft.network.protocol.Packet;
import net.minecraft.network.protocol.configuration.ClientboundRegistryDataPacket;
import net.minecraft.network.protocol.game.ClientGamePacketListener;
import net.minecraft.network.protocol.game.ClientboundContainerClosePacket;
import net.minecraft.network.protocol.game.ClientboundContainerSetContentPacket;
import net.minecraft.network.protocol.game.ClientboundContainerSetDataPacket;
import net.minecraft.network.protocol.game.ClientboundContainerSetSlotPacket;
import net.minecraft.network.protocol.game.ClientboundAddEntityPacket;
import net.minecraft.network.protocol.game.ClientboundMerchantOffersPacket;
import net.minecraft.network.protocol.game.ClientboundMountScreenOpenPacket;
import net.minecraft.network.protocol.game.ClientboundSetEntityDataPacket;
import net.minecraft.network.protocol.game.ClientboundOpenScreenPacket;
import net.minecraft.network.protocol.game.ClientboundRemoveEntitiesPacket;
import net.minecraft.network.protocol.game.ClientboundRespawnPacket;
import net.minecraft.network.protocol.game.ClientboundSetCursorItemPacket;
import net.minecraft.network.protocol.game.ClientboundSetExperiencePacket;
import net.minecraft.network.protocol.game.ClientboundSetHeldSlotPacket;
import net.minecraft.network.protocol.game.ClientboundSetPlayerInventoryPacket;
import net.minecraft.network.protocol.game.ClientboundUpdateRecipesPacket;
import net.minecraft.network.protocol.game.GameProtocols;
import net.minecraft.network.protocol.game.ServerGamePacketListener;
import net.minecraft.network.protocol.game.ServerboundContainerButtonClickPacket;
import net.minecraft.network.protocol.game.ServerboundContainerClickPacket;
import net.minecraft.network.protocol.game.ServerboundContainerClosePacket;
import net.minecraft.network.protocol.game.ServerboundContainerSlotStateChangedPacket;
import net.minecraft.network.protocol.game.ServerboundPickItemFromBlockPacket;
import net.minecraft.network.protocol.game.ServerboundPlayerActionPacket;
import net.minecraft.network.protocol.game.ServerboundRenameItemPacket;
import net.minecraft.network.protocol.game.ServerboundSelectTradePacket;
import net.minecraft.network.protocol.game.ServerboundSetBeaconPacket;
import net.minecraft.network.protocol.game.ServerboundSetCarriedItemPacket;
import net.minecraft.network.protocol.game.ServerboundSetCreativeModeSlotPacket;
import net.minecraft.network.protocol.game.ServerboundUseItemPacket;
import net.minecraft.resources.RegistryOps;
import net.minecraft.resources.ResourceKey;
import net.minecraft.resources.RegistryDataLoader;
import net.minecraft.util.HashOps;
import net.minecraft.world.effect.MobEffect;
import net.minecraft.world.InteractionHand;
import net.minecraft.world.InteractionResult;
import net.minecraft.world.entity.player.Inventory;
import net.minecraft.world.item.component.SwingAnimation;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.inventory.AbstractContainerMenu;
import net.minecraft.world.inventory.AnvilMenu;
import net.minecraft.world.inventory.ContainerInput;
import net.minecraft.world.inventory.ContainerListener;
import net.minecraft.world.inventory.AbstractMountInventoryMenu;
import net.minecraft.world.inventory.HorseInventoryMenu;
import net.minecraft.world.inventory.NautilusInventoryMenu;
import net.minecraft.world.SimpleContainer;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.entity.EntitySpawnReason;
import net.minecraft.world.entity.EntitySpawnRequest;
import net.minecraft.world.entity.animal.equine.AbstractHorse;
import net.minecraft.world.entity.animal.nautilus.AbstractNautilus;
import net.minecraft.world.inventory.CrafterMenu;
import net.minecraft.world.inventory.DataSlot;
import net.minecraft.world.inventory.InventoryMenu;
import net.minecraft.world.inventory.ItemCombinerMenu;
import net.minecraft.world.inventory.MenuType;
import net.minecraft.world.inventory.MerchantMenu;
import net.minecraft.world.inventory.Slot;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.trading.MerchantOffers;
import net.minecraft.world.level.GameType;
import net.minecraft.world.entity.player.Abilities;
import net.minecraft.core.component.DataComponents;
import net.minecraft.client.multiplayer.ClientRecipeContainer;

public final class InventoryOracle {
    static final HexFormat HEX = HexFormat.of();

    final OracleEnv env;
    final Path outDir;
    final List<String> written = new ArrayList<>();

    InventoryOracle(final OracleEnv env, final Path outDir) {
        this.env = env;
        this.outDir = outDir;
    }

    // ------------------------------------------------------ registry probe

    /* RegistryAccess that records which registries the codecs look up, so a
     * trace carries registry_data for exactly the synchronized registries
     * its stacks and hashes reference. */
    static final class RecordingAccess implements RegistryAccess.Frozen {
        final RegistryAccess delegate;
        final Set<ResourceKey<? extends Registry<?>>> touched = new LinkedHashSet<>();

        RecordingAccess(final RegistryAccess delegate) {
            this.delegate = delegate;
        }

        @Override
        public <E> Optional<Registry<E>> lookup(final ResourceKey<? extends Registry<? extends E>> key) {
            this.touched.add(key);
            return this.delegate.lookup(key);
        }

        @Override
        public Stream<RegistryAccess.RegistryEntry<?>> registries() {
            return this.delegate.registries();
        }
    }

    // ----------------------------------------------------------- the trace

    enum Config {
        /* update_enabled_features + update_tags (item, enchantment, banner
         * pattern) + update_recipes: what the inventory code paths consult */
        MENUS,
        /* update_enabled_features only (hash traces) */
        FEATURES
    }

    final class Trace {
        final String name;
        final Config config;
        final StringBuilder setup = new StringBuilder();
        final StringBuilder steps = new StringBuilder();
        boolean begun;
        final RecordingAccess access;
        final ProtocolInfo<ClientGamePacketListener> clientbound;
        final RegistryOps<HashCode> hashOps;
        final HashedPatchMap.HashGenerator hasher;
        final Set<ResourceKey<? extends Registry<?>>> extraRegistries = new LinkedHashSet<>();
        // the registries whose tags update_tags carries (Config.MENUS)
        final List<ResourceKey<? extends Registry<?>>> tagRegistries = new ArrayList<>(
            List.of(Registries.ITEM, Registries.ENCHANTMENT, Registries.BANNER_PATTERN));

        // client state
        final OracleEnv.ClientWorld level;
        OracleEnv.LocalPlayerStandIn player;       // replaced on respawn, as ClientPacketListener.handleRespawn does
        int carriedIndex;                          // MultiPlayerGameMode.carriedIndex
        int predictionSequence;                    // BlockStatePredictionHandler.currentSequenceNr of the client level
        final List<OracleEnv.Encoded> sent = new ArrayList<>();
        boolean inAction;
        Object screen;                             // screen model of the open menu (AnvilScreenModel or a marker)
        AbstractContainerMenu screenMenu;          // menu of the open screen (InventoryMenu when the inventory screen is open)

        Trace(final String name, final Config config) {
            this.name = name;
            this.config = config;
            this.access = new RecordingAccess(InventoryOracle.this.env.registries);
            this.clientbound = GameProtocols.CLIENTBOUND_TEMPLATE.bind(RegistryFriendlyByteBuf.decorator(this.access));
            this.hashOps = this.access.createSerializationContext(HashOps.CRC32C_INSTANCE);
            // ClientPacketListener.decoratedHashOpsGenerator
            this.hasher = component -> ((HashCode) component.encodeValue(this.hashOps)
                .getOrThrow(msg -> new IllegalArgumentException("Failed to hash " + component + ": " + msg))).asInt();
            this.level = new OracleEnv.ClientWorld(InventoryOracle.this.env);
            this.player = new OracleEnv.LocalPlayerStandIn(this.level);
            // LocalPlayer.handleCreativeModeItemDrop -> MultiPlayerGameMode.handleCreativeModeItemDrop
            this.player.creativeDrop = this::handleCreativeModeItemDrop;
            this.screenMenu = this.player.inventoryMenu;
            if (config == Config.MENUS) {
                // the configuration phase sends the tags, PlayerList the recipes
                this.extraRegistries.add(Registries.ENCHANTMENT);
                this.extraRegistries.add(Registries.BANNER_PATTERN);
                this.packetSetup(InventoryOracle.this.env.recipesPacket());
            }
        }

        StringBuilder out() {
            return this.begun ? this.steps : this.setup;
        }

        void line(final String text) {
            this.out().append(text).append('\n');
        }

        void comment(final String text) {
            this.line("# " + text);
        }

        // ------------------------------------------------------- stacks

        byte[] patchBytes(final DataComponentPatch patch) {
            RegistryFriendlyByteBuf buf = new RegistryFriendlyByteBuf(Unpooled.buffer(), this.access);
            DataComponentPatch.STREAM_CODEC.encode(buf, patch);
            return OracleEnv.bytes(buf);
        }

        String stack(final ItemStack stack) {
            if (stack.isEmpty()) {
                return "0 0 -";
            }
            byte[] patch = this.patchBytes(stack.getComponentsPatch());
            String hex = patch.length == 2 && patch[0] == 0 && patch[1] == 0 ? "-" : HEX.formatHex(patch);
            return BuiltInRegistries.ITEM.getId(stack.getItem()) + " " + stack.getCount() + " " + hex;
        }

        // ---------------------------------------------------- clientbound

        @SuppressWarnings({"unchecked", "rawtypes"})
        byte[] encodeClientbound(final Packet<?> packet) {
            io.netty.buffer.ByteBuf buf = Unpooled.buffer();
            ((ProtocolInfo) this.clientbound).codec().encode(buf, packet);
            return OracleEnv.bytes(buf);
        }

        Packet<?> decodeClientbound(final byte[] all) {
            io.netty.buffer.ByteBuf in = Unpooled.wrappedBuffer(all);
            Packet<?> decoded = this.clientbound.codec().decode(in);
            if (in.isReadable()) {
                throw new IllegalStateException(this.name + ": clientbound packet not fully read");
            }
            return decoded;
        }

        /* encodes a clientbound PLAY packet and decodes it again as the client
         * would; the decoded packet is what the handlers see.
         *
         * Stacks hold hash-ordered maps (ItemEnchantments is an
         * Object2IntOpenHashMap keyed by identity-hashed holders): the server
         * writes them in its map's order, the client keeps them in the order
         * of the map it decodes into. A packet with stacks is therefore given
         * as the bytes of the decoded packet, which decode to themselves (the
         * order the client holds is the order on the wire); a packet that does
         * not (two entries in one bucket swap on every decode) stops the
         * oracle. */
        Packet<?> roundTrip(final Packet<? super ClientGamePacketListener> packet, final Consumer<OracleEnv.Encoded> encodedOut) {
            boolean stacks = packet instanceof ClientboundContainerSetContentPacket || packet instanceof ClientboundContainerSetSlotPacket
                || packet instanceof ClientboundSetPlayerInventoryPacket || packet instanceof ClientboundSetCursorItemPacket
                || packet instanceof ClientboundMerchantOffersPacket;
            byte[] all = this.encodeClientbound(packet);
            if (stacks) {
                all = this.encodeClientbound(this.decodeClientbound(all));
            }
            Packet<?> decoded = this.decodeClientbound(all);
            if (stacks && !java.util.Arrays.equals(all, this.encodeClientbound(decoded))) {
                throw new IllegalStateException(this.name + ": " + packet + " changes on every decode (hash-ordered map entries in one bucket); change the scenario");
            }
            io.netty.buffer.ByteBuf copy = Unpooled.wrappedBuffer(all);
            int id = OracleEnv.readVarInt(copy);
            byte[] payload = new byte[copy.readableBytes()];
            copy.readBytes(payload);
            encodedOut.accept(new OracleEnv.Encoded(id, payload));
            return decoded;
        }

        void noSendsOutsideActions(final String what) {
            if (!this.inAction && !this.sent.isEmpty()) {
                throw new IllegalStateException(this.name + ": " + what + " made the client send packets outside an action");
            }
        }

        /* after a clientbound line: no packet may have been sent; in the
         * steps the state is stated again */
        void serverDone(final String what) {
            this.noSendsOutsideActions(what);
            if (this.begun) {
                this.expectState();
            }
        }

        /* a PLAY packet given as raw bytes in the trace */
        void packet(final Packet<? super ClientGamePacketListener> packet) {
            this.packetSetup(packet);
        }

        /* the menu slot index that shows Inventory slot invSlot */
        int menuSlot(final int invSlot) {
            AbstractContainerMenu menu = this.player.containerMenu;
            for (int i = 0; i < menu.slots.size(); i++) {
                Slot slot = menu.slots.get(i);
                if (slot.container == this.player.getInventory() && slot.getContainerSlot() == invSlot) {
                    return i;
                }
            }
            throw new IllegalArgumentException(this.name + ": inventory slot " + invSlot + " not in the menu");
        }

        /* a PLAY packet given as raw bytes in the trace */
        void packetSetup(final Packet<? super ClientGamePacketListener> packet) {
            Packet<?> decoded = this.roundTrip(packet, encoded -> this.line("packet " + encoded.id() + " " + hexOrDash(encoded.payload())));
            this.handle(decoded);
            this.serverDone("packet");
        }

        void inv(final int slot, final ItemStack stack) {
            Packet<?> decoded = this.roundTrip(new ClientboundSetPlayerInventoryPacket(slot, stack), encoded -> {
            });
            ClientboundSetPlayerInventoryPacket p = (ClientboundSetPlayerInventoryPacket) decoded;
            this.line("inv " + slot + " " + this.stack(p.contents()));
            this.handle(decoded);
            this.serverDone("inv");
        }

        void open(final int containerId, final MenuType<?> type) {
            Packet<?> decoded = this.roundTrip(new ClientboundOpenScreenPacket(containerId, type, Component.empty()), encoded -> {
            });
            this.line("open " + containerId + " " + BuiltInRegistries.MENU.getId(type));
            this.handle(decoded);
            this.serverDone("open");
        }

        void slot(final int containerId, final int stateId, final int slot, final ItemStack stack) {
            Packet<?> decoded = this.roundTrip(new ClientboundContainerSetSlotPacket(containerId, stateId, slot, stack), encoded -> {
            });
            ClientboundContainerSetSlotPacket p = (ClientboundContainerSetSlotPacket) decoded;
            this.line("slot " + containerId + " " + stateId + " " + slot + " " + this.stack(p.getItem()));
            this.handle(decoded);
            this.serverDone("slot");
        }

        void cursor(final ItemStack stack) {
            Packet<?> decoded = this.roundTrip(new ClientboundSetCursorItemPacket(stack), encoded -> {
            });
            this.line("cursor " + this.stack(((ClientboundSetCursorItemPacket) decoded).contents()));
            this.handle(decoded);
            this.serverDone("cursor");
        }

        void data(final int containerId, final int index, final int value) {
            Packet<?> decoded = this.roundTrip(new ClientboundContainerSetDataPacket(containerId, index, value), encoded -> {
            });
            this.line("data " + containerId + " " + index + " " + value);
            this.handle(decoded);
            this.serverDone("data");
        }

        void held(final int slot) {
            Packet<?> decoded = this.roundTrip(new ClientboundSetHeldSlotPacket(slot), encoded -> {
            });
            this.line("held " + slot);
            this.handle(decoded);
            this.serverDone("held");
        }

        /* container_set_content as the server sends it after open_screen:
         * every slot of the open menu (container slots from the map, player
         * slots as the client already holds them) and the carried stack */
        void content(final int stateId, final Map<Integer, ItemStack> containerSlots) {
            AbstractContainerMenu menu = this.player.containerMenu;
            NonNullList<ItemStack> items = NonNullList.withSize(menu.slots.size(), ItemStack.EMPTY);
            for (int i = 0; i < menu.slots.size(); i++) {
                Slot slot = menu.slots.get(i);
                if (slot.container == this.player.getInventory()) {
                    items.set(i, slot.getItem().copy());
                }
            }
            containerSlots.forEach((index, stack) -> items.set(index, stack));
            this.packetSetup(new ClientboundContainerSetContentPacket(menu.containerId, stateId, items, menu.getCarried().copy()));
        }

        /* the server pairing a mount with the client (ServerEntity.sendPairingData):
         * add_entity, then set_entity_data with the entity's non-default
         * synched data (tamed, chest); the client creates its own entity */
        void spawn(final Entity serverEntity) {
            this.packetSetup(new ClientboundAddEntityPacket(serverEntity, 0, serverEntity.blockPosition()));
            List<net.minecraft.network.syncher.SynchedEntityData.DataValue<?>> values = serverEntity.getEntityData().getNonDefaultValues();
            if (values != null) {
                this.packetSetup(new ClientboundSetEntityDataPacket(serverEntity.getId(), values));
            }
        }

        /* ServerPlayer.openHorseInventory / openNautilusInventory: mount_screen_open */
        void mount(final int containerId, final int columns, final int entityId) {
            this.packetSetup(new ClientboundMountScreenOpenPacket(containerId, columns, entityId));
        }

        /* mc_local_player_reset: position and rotation of the standing player */
        void playerAt(final double x, final double y, final double z, final float yaw, final float pitch) {
            if (this.begun) {
                throw new IllegalStateException(this.name + ": player is a setup line");
            }
            this.player.setPos(x, y, z);
            this.player.setYRot(yaw);
            this.player.setXRot(pitch);
            this.line(String.format("player %016x %016x %016x %08x %08x", Double.doubleToRawLongBits(x), Double.doubleToRawLongBits(y),
                Double.doubleToRawLongBits(z), Float.floatToRawIntBits(yaw), Float.floatToRawIntBits(pitch)));
        }

        /* PlayerList / ServerPlayer game mode change: game_event, then
         * player_abilities (GameType.updatePlayerAbilities) */
        void gamemode(final GameType type) {
            this.player.gameType = type;
            Abilities abilities = this.player.getAbilities();
            type.updatePlayerAbilities(abilities);
            int flags = (abilities.invulnerable ? 1 : 0) | (abilities.flying ? 2 : 0) | (abilities.mayfly ? 4 : 0) | (abilities.instabuild ? 8 : 0);
            this.line("gamemode " + type.getId());
            this.line(String.format("abilities 0x%02x %08x %08x", flags, Float.floatToRawIntBits(abilities.getFlyingSpeed()),
                Float.floatToRawIntBits(abilities.getWalkingSpeed())));
        }

        /* the ClientPacketListener handlers of the packets the oracle sends */
        void handle(final Packet<?> packet) {
            Player p = this.player;
            switch (packet) {
                case ClientboundSetPlayerInventoryPacket q -> p.getInventory().setItem(q.slot(), q.contents());
                case ClientboundOpenScreenPacket q -> this.openScreen(q.getType(), q.getContainerId());
                case ClientboundContainerSetSlotPacket q -> {
                    ItemStack itemStack = q.getItem();
                    int slot = q.getSlot();
                    if (q.getContainerId() == 0) {
                        if (InventoryMenu.isHotbarSlot(slot) && !itemStack.isEmpty()) {
                            ItemStack last = p.inventoryMenu.getSlot(slot).getItem();
                            if (last.isEmpty() || last.getCount() < itemStack.getCount()) {
                                itemStack.setPopTime(5);
                            }
                        }
                        p.inventoryMenu.setItem(slot, q.getStateId(), itemStack);
                    } else if (q.getContainerId() == p.containerMenu.containerId) {
                        p.containerMenu.setItem(slot, q.getStateId(), itemStack);
                    }
                }
                case ClientboundSetCursorItemPacket q -> p.containerMenu.setCarried(q.contents());
                case ClientboundContainerSetDataPacket q -> {
                    if (p.containerMenu.containerId == q.getContainerId()) {
                        p.containerMenu.setData(q.getId(), q.getValue());
                    }
                }
                case ClientboundSetHeldSlotPacket q -> {
                    if (Inventory.isHotbarSlot(q.slot())) {
                        p.getInventory().setSelectedSlot(q.slot());
                    }
                }
                case ClientboundContainerSetContentPacket q -> {
                    if (q.containerId() == 0) {
                        p.inventoryMenu.initializeContents(q.stateId(), q.items(), q.carriedItem());
                    } else if (q.containerId() == p.containerMenu.containerId) {
                        p.containerMenu.initializeContents(q.stateId(), q.items(), q.carriedItem());
                    }
                }
                case ClientboundMerchantOffersPacket q -> {
                    AbstractContainerMenu menu = p.containerMenu;
                    if (q.getContainerId() == menu.containerId && menu instanceof MerchantMenu merchantMenu) {
                        merchantMenu.setOffers(q.getOffers());
                        merchantMenu.setXp(q.getVillagerXp());
                        merchantMenu.setMerchantLevel(q.getVillagerLevel());
                        merchantMenu.setShowProgressBar(q.showProgress());
                        merchantMenu.setCanRestock(q.canRestock());
                    }
                }
                case ClientboundUpdateRecipesPacket q -> this.level.recipes = new ClientRecipeContainer(q.itemSets(), q.stonecutterRecipes());
                case ClientboundSetExperiencePacket q -> {
                    // LocalPlayer.setExperienceValues
                    p.experienceProgress = q.getExperienceProgress();
                    p.totalExperience = q.getTotalExperience();
                    p.experienceLevel = q.getExperienceLevel();
                }
                case ClientboundContainerClosePacket q -> this.clientSideCloseContainer();
                case ClientboundRespawnPacket q -> this.handleRespawn(q);
                case ClientboundAddEntityPacket q -> {
                    // ClientPacketListener.handleAddEntity: EntityType.create, recreateFromPacket, ClientLevel.addEntity
                    Entity entity = q.getType().create(this.level, new EntitySpawnRequest(EntitySpawnReason.LOAD, true));
                    if (entity == null) {
                        throw new IllegalArgumentException(this.name + ": cannot create " + q.getType());
                    }
                    entity.recreateFromPacket(q);
                    // ClientLevel.addEntity: the entity with the same id is removed first
                    Entity previous = this.level.entities.put(entity.getId(), entity);
                    if (previous != null) {
                        previous.setRemoved(Entity.RemovalReason.DISCARDED);
                    }
                }
                case ClientboundSetEntityDataPacket q -> {
                    // ClientPacketListener.handleSetEntityData
                    Entity entity = this.level.getEntity(q.id());
                    if (entity != null) {
                        entity.getEntityData().assignValues(q.packedItems());
                    }
                }
                case ClientboundRemoveEntitiesPacket q -> q.entityIds().forEach(id -> {
                    // ClientPacketListener.handleRemoveEntities -> ClientLevel.removeEntity(id, DISCARDED)
                    Entity entity = this.level.entities.remove(id);
                    if (entity != null) {
                        entity.setRemoved(Entity.RemovalReason.DISCARDED);
                    }
                });
                case ClientboundMountScreenOpenPacket q -> this.openMountScreen(q);
                default -> throw new IllegalArgumentException("no handler for " + packet);
            }
        }

        /* ClientPacketListener.handleRespawn in the same dimension: a new
         * LocalPlayer (new Inventory and InventoryMenu, nothing carried,
         * selected slot 0); MultiPlayerGameMode keeps its
         * carriedIndex; setLocalMode sets the abilities of the new player */
        void handleRespawn(final ClientboundRespawnPacket packet) {
            var spawnInfo = packet.commonPlayerSpawnInfo();
            if (spawnInfo.dimension() != this.level.dimension()) {
                throw new IllegalArgumentException(this.name + ": respawn into another dimension");
            }
            OracleEnv.LocalPlayerStandIn oldPlayer = this.player;
            if (oldPlayer.hasContainerOpen()) {
                // LocalPlayer.closeContainer would send container_close, which a packet line cannot carry
                throw new IllegalStateException(this.name + ": respawn with a container open");
            }
            OracleEnv.LocalPlayerStandIn newPlayer = new OracleEnv.LocalPlayerStandIn(this.level);
            newPlayer.creativeDrop = this::handleCreativeModeItemDrop;
            if (packet.shouldKeep(ClientboundRespawnPacket.KEEP_ENTITY_DATA)) {
                newPlayer.setYRot(oldPlayer.getYRot());
                newPlayer.setXRot(oldPlayer.getXRot());
            } else {
                newPlayer.setYRot(-180.0F);
            }
            newPlayer.gameType = spawnInfo.gameType();
            spawnInfo.gameType().updatePlayerAbilities(newPlayer.getAbilities());
            this.player = newPlayer;
            // the death screen closes; the trace goes on as at its start
            this.screen = null;
            this.screenMenu = newPlayer.inventoryMenu;
        }

        // ------------------------------------------------------ screens

        /* MenuScreens.create: the menu from MenuType.create, the screen,
         * Player.containerMenu, Minecraft.setScreen (old screen removed, new
         * screen init) */
        void openScreen(final MenuType<?> type, final int containerId) {
            AbstractContainerMenu menu = type.create(containerId, this.player.getInventory());
            this.player.containerMenu = menu;
            this.setScreen(menu);
        }

        /* ClientPacketListener.handleMountScreenOpen: the menu of the mount
         * entity the client knows, on a SimpleContainer of columns * 3 slots;
         * nothing for any other entity */
        void openMountScreen(final ClientboundMountScreenOpenPacket packet) {
            Entity entity = this.level.getEntity(packet.getEntityId());
            int columns = packet.getInventoryColumns();
            SimpleContainer container = new SimpleContainer(AbstractMountInventoryMenu.getInventorySize(columns));
            AbstractContainerMenu menu;
            if (entity instanceof AbstractHorse horse) {
                menu = new HorseInventoryMenu(packet.getContainerId(), this.player.getInventory(), container, horse, columns);
            } else if (entity instanceof AbstractNautilus nautilus) {
                menu = new NautilusInventoryMenu(packet.getContainerId(), this.player.getInventory(), container, nautilus, columns);
            } else {
                return;
            }
            this.player.containerMenu = menu;
            // HorseInventoryScreen / NautilusInventoryScreen add no listener
            this.setScreen(menu);
        }

        void setScreen(final AbstractContainerMenu menu) {
            this.screenRemoved();
            this.screenMenu = menu;
            this.screen = null;
            if (menu == null) {
                return;
            }
            if (menu instanceof AnvilMenu anvil) {
                AnvilScreenModel model = new AnvilScreenModel(anvil);
                this.screen = model;
                model.init();
            } else if (menu instanceof ItemCombinerMenu combiner) {
                // ItemCombinerScreen.init (SmithingScreen): listener only
                ScreenListener listener = new ScreenListener();
                this.screen = listener;
                combiner.addSlotListener(listener);
            } else if (menu instanceof AbstractMountInventoryMenu) {
                // HorseInventoryScreen / NautilusInventoryScreen: no listener (and no MenuType)
                return;
            } else if (menu.getType() == MenuType.BEACON || menu.getType() == MenuType.LECTERN) {
                // BeaconScreen constructor / LecternScreen.init add listeners that only redraw
                ScreenListener listener = new ScreenListener();
                this.screen = listener;
                menu.addSlotListener(listener);
            }
        }

        /* Screen.removed of the open container screen */
        void screenRemoved() {
            AbstractContainerMenu old = this.screenMenu;
            if (old == null) {
                return;
            }
            // AbstractContainerScreen.removed
            old.removed(this.player);
            if (this.screen instanceof ContainerListener listener) {
                // ItemCombinerScreen.removed
                old.removeSlotListener(listener);
            }
            this.screen = null;
            this.screenMenu = null;
        }

        /* LocalPlayer.clientSideCloseContainer: Player.closeContainer, then
         * Minecraft.setScreen(null) */
        void clientSideCloseContainer() {
            this.player.clientSideCloseContainer();
            this.screenRemoved();
        }

        final class ScreenListener implements ContainerListener {
            @Override
            public void slotChanged(final AbstractContainerMenu container, final int slotIndex, final ItemStack itemStack) {
            }

            @Override
            public void dataChanged(final AbstractContainerMenu container, final int id, final int value) {
            }
        }

        /* AnvilScreen: the name EditBox (setValue passes the untruncated value
         * to the responder), onNameChanged and slotChanged */
        final class AnvilScreenModel implements ContainerListener {
            final AnvilMenu menu;
            String value = "";

            AnvilScreenModel(final AnvilMenu menu) {
                this.menu = menu;
            }

            void init() {
                // AnvilScreen.subInit, then ItemCombinerScreen.init adds the listener
                this.setValue("");
                this.menu.addSlotListener(this);
            }

            void setValue(final String text) {
                this.value = text.length() > 50 ? text.substring(0, 50) : text;
                this.onNameChanged(text);
            }

            void onNameChanged(final String name) {
                Slot slot = this.menu.getSlot(0);
                if (slot.hasItem()) {
                    String newName = name;
                    if (!slot.getItem().has(DataComponents.CUSTOM_NAME) && name.equals(slot.getItem().getHoverName().getString())) {
                        newName = "";
                    }
                    if (this.menu.setItemName(newName)) {
                        Trace.this.send(new ServerboundRenameItemPacket(newName));
                    }
                }
            }

            @Override
            public void slotChanged(final AbstractContainerMenu container, final int slotIndex, final ItemStack itemStack) {
                if (slotIndex == 0) {
                    this.setValue(itemStack.isEmpty() ? "" : itemStack.getHoverName().getString());
                }
            }

            @Override
            public void dataChanged(final AbstractContainerMenu container, final int id, final int value) {
            }
        }

        // ------------------------------------------------------ serverbound

        void send(final Packet<? super ServerGamePacketListener> packet) {
            OracleEnv.Encoded encoded = this.encodeServerbound(packet);
            if (encoded != null) {
                this.sent.add(encoded);
            }
        }

        /* Connection.send through the serverbound PLAY codec; a packet the
         * codec refuses (SkipPacketEncoderException) is not sent */
        @SuppressWarnings({"unchecked", "rawtypes"})
        OracleEnv.Encoded encodeServerbound(final Packet<? super ServerGamePacketListener> packet) {
            boolean infinite = this.player.hasInfiniteMaterials();
            ProtocolInfo<ServerGamePacketListener> info = GameProtocols.SERVERBOUND_TEMPLATE.bind(RegistryFriendlyByteBuf.decorator(this.access),
                new GameProtocols.Context() {
                    @Override
                    public boolean hasInfiniteMaterials() {
                        return infinite;
                    }

                    @Override
                    public boolean canUseCommandBlocks() {
                        return false;
                    }
                });
            io.netty.buffer.ByteBuf buf = Unpooled.buffer();
            try {
                ((ProtocolInfo) info).codec().encode(buf, packet);
            } catch (net.minecraft.network.SkipPacketEncoderException e) {
                return null;
            } catch (io.netty.handler.codec.EncoderException e) {
                if (e.getCause() instanceof net.minecraft.network.SkipPacketEncoderException) {
                    return null;
                }
                throw e;
            }
            int id = OracleEnv.readVarInt(buf);
            byte[] payload = new byte[buf.readableBytes()];
            buf.readBytes(payload);
            return new OracleEnv.Encoded(id, payload);
        }

        // ------------------------------------------------------- actions

        void begin() {
            this.line("begin");
            this.begun = true;
        }

        void action(final String line, final Runnable body) {
            this.line(line);
            this.sent.clear();
            this.inAction = true;
            body.run();
            this.inAction = false;
            for (OracleEnv.Encoded e : this.sent) {
                this.line("send " + e.id() + " " + hexOrDash(e.payload()));
            }
            this.sent.clear();
            this.expectState();
        }

        /* MultiPlayerGameMode.handleContainerInput */
        void click(final int containerId, final int slotNum, final int buttonNum, final ContainerInput input) {
            this.action("click " + containerId + " " + slotNum + " " + buttonNum + " " + input.id(), () -> {
                AbstractContainerMenu containerMenu = this.player.containerMenu;
                if (containerId != containerMenu.containerId) {
                    return;
                }
                if (this.screenMenu == null) {
                    // a click in container 0 comes from the InventoryScreen
                    this.screenMenu = containerMenu;
                }
                NonNullList<Slot> slots = containerMenu.slots;
                int slotCount = slots.size();
                List<ItemStack> before = new ArrayList<>(slotCount);
                for (Slot slot : slots) {
                    before.add(slot.getItem().copy());
                }
                containerMenu.clicked(slotNum, buttonNum, input, this.player);
                Int2ObjectMap<HashedStack> changedSlots = new Int2ObjectOpenHashMap<>();
                for (int i = 0; i < slotCount; i++) {
                    ItemStack after = slots.get(i).getItem();
                    if (!ItemStack.matches(before.get(i), after)) {
                        changedSlots.put(i, HashedStack.create(after, this.hasher));
                    }
                }
                HashedStack carried = HashedStack.create(containerMenu.getCarried(), this.hasher);
                changedSlots.replaceAll((slot, hashed) -> sortedHashedStack(hashed));
                this.send(new ServerboundContainerClickPacket(containerId, containerMenu.getStateId(), (short) slotNum, (byte) buttonNum, input,
                    changedSlots, sortedHashedStack(carried)));
            });
        }

        void pickup(final int slot, final int button) {
            this.click(this.player.containerMenu.containerId, slot, button, ContainerInput.PICKUP);
        }

        void quickMove(final int slot) {
            this.click(this.player.containerMenu.containerId, slot, 0, ContainerInput.QUICK_MOVE);
        }

        /* AbstractContainerScreen drag release: start, one click per slot, end */
        void drag(final int type, final int... slots) {
            int id = this.player.containerMenu.containerId;
            this.click(id, -999, AbstractContainerMenu.getQuickcraftMask(0, type), ContainerInput.QUICK_CRAFT);
            for (int slot : slots) {
                this.click(id, slot, AbstractContainerMenu.getQuickcraftMask(1, type), ContainerInput.QUICK_CRAFT);
            }
            this.click(id, -999, AbstractContainerMenu.getQuickcraftMask(2, type), ContainerInput.QUICK_CRAFT);
        }

        /* HashedPatchMap.create keeps the component hashes in an
         * IdentityHashMap, so the client writes them in an order that changes
         * from run to run; the trace holds them sorted by component type id
         * (the trace runner compares container_click with them sorted) */
        HashedStack sortedHashedStack(final HashedStack stack) {
            if (!(stack instanceof HashedStack.ActualItem item)) {
                return stack;
            }
            java.util.Comparator<DataComponentType<?>> byId = java.util.Comparator.comparingInt(BuiltInRegistries.DATA_COMPONENT_TYPE::getId);
            Map<DataComponentType<?>, Integer> added = new java.util.LinkedHashMap<>();
            item.components().addedComponents().entrySet().stream()
                .sorted(Map.Entry.comparingByKey(byId))
                .forEach(entry -> added.put(entry.getKey(), entry.getValue()));
            Set<DataComponentType<?>> removed = new LinkedHashSet<>();
            item.components().removedComponents().stream().sorted(byId).forEach(removed::add);
            return new HashedStack.ActualItem(item.item(), item.count(), new HashedPatchMap(added, removed));
        }

        /* MultiPlayerGameMode.ensureHasSentCarriedItem */
        void ensureHasSentCarriedItem() {
            int index = this.player.getInventory().getSelectedSlot();
            if (index != this.carriedIndex) {
                this.carriedIndex = index;
                this.send(new ServerboundSetCarriedItemPacket(this.carriedIndex));
            }
        }

        /* MultiPlayerGameMode.tick */
        void tick() {
            this.action("tick", this::ensureHasSentCarriedItem);
        }

        /* Minecraft.handleKeybinds hotbar keys */
        void hotbar(final int slot) {
            this.action("hotbar " + slot, () -> {
                if (!this.player.isSpectator()) {
                    this.player.getInventory().setSelectedSlot(slot);
                }
            });
        }

        /* Minecraft.handleKeybinds keySwapOffhand */
        void swapOffhand() {
            this.action("swap_offhand", () -> {
                if (!this.player.isSpectator()) {
                    this.send(new ServerboundPlayerActionPacket(ServerboundPlayerActionPacket.Action.SWAP_ITEM_WITH_OFFHAND, BlockPos.ZERO, Direction.DOWN));
                }
            });
        }

        /* Minecraft.handleKeybinds keyDrop -> MultiPlayerGameMode.dropItem */
        void drop(final boolean all) {
            this.action("drop " + (all ? 1 : 0), () -> {
                if (!this.player.isSpectator()) {
                    ServerboundPlayerActionPacket.Action action = all ? ServerboundPlayerActionPacket.Action.DROP_ALL_ITEMS
                        : ServerboundPlayerActionPacket.Action.DROP_ITEM;
                    ItemStack prediction = this.player.getInventory().removeFromSelected(all);
                    this.ensureHasSentCarriedItem();
                    this.send(new ServerboundPlayerActionPacket(action, BlockPos.ZERO, Direction.DOWN));
                    if (!prediction.isEmpty()) {
                        this.player.swing(net.minecraft.world.InteractionHand.MAIN_HAND, net.minecraft.world.item.component.SwingAnimation.DEFAULT, false);
                    }
                }
            });
        }

        /* Minecraft.startUseItem with nothing targeted (a MISS hit result):
         * MAIN_HAND, then OFF_HAND, until MultiPlayerGameMode.useItem
         * succeeds */
        void use() {
            this.action("use", () -> {
                for (InteractionHand hand : InteractionHand.values()) {
                    ItemStack heldItem = this.player.getItemInHand(hand);
                    if (!heldItem.isItemEnabled(this.level.enabledFeatures())) {
                        return;
                    }
                    SwingAnimation swingAnimation = heldItem.getInteractAnimation();
                    if (!heldItem.isEmpty() && this.useItem(hand) instanceof InteractionResult.Success success) {
                        if (success.swingSource() == InteractionResult.SwingSource.PREDICTED) {
                            this.player.swing(hand, swingAnimation, false);
                        }
                        return;
                    }
                }
            });
        }

        /* MultiPlayerGameMode.useItem (startPrediction: the sequence counts up
         * before the packet is built) */
        InteractionResult useItem(final InteractionHand hand) {
            if (this.player.gameType == GameType.SPECTATOR) {
                return InteractionResult.PASS;
            }
            this.ensureHasSentCarriedItem();
            int sequence = ++this.predictionSequence;
            ServerboundUseItemPacket packet = new ServerboundUseItemPacket(hand, sequence, this.player.getYRot(), this.player.getXRot());
            ItemStack itemStack = this.player.getItemInHand(hand);
            InteractionResult result;
            if (this.player.getCooldowns().isOnCooldown(itemStack)) {
                result = InteractionResult.PASS;
            } else {
                result = itemStack.use(this.level, this.player, hand);
                ItemStack held = result instanceof InteractionResult.Success success
                    ? Objects.requireNonNullElseGet(success.heldItemTransformedTo(), () -> this.player.getItemInHand(hand))
                    : this.player.getItemInHand(hand);
                if (held != itemStack) {
                    this.player.setItemInHand(hand, held);
                }
            }
            this.send(packet);
            return result;
        }

        /* Minecraft.handleKeybinds: the use key released while an item is in
         * use -> MultiPlayerGameMode.releaseUsingItem; nothing otherwise */
        void release() {
            this.action("release", () -> {
                if (this.player.isUsingItem()) {
                    this.ensureHasSentCarriedItem();
                    this.send(new ServerboundPlayerActionPacket(ServerboundPlayerActionPacket.Action.RELEASE_USE_ITEM, BlockPos.ZERO, Direction.DOWN));
                    this.player.releaseUsingItem();
                }
            });
        }

        /* ClientboundRespawnPacket as PlayerList.respawn sends it, in the
         * overworld (the trace's dimension) */
        void respawn(final GameType gameType, final byte dataToKeep) {
            var spawnInfo = new net.minecraft.network.protocol.game.CommonPlayerSpawnInfo(
                this.level.dimensionTypeRegistration(), this.level.dimension(), 0L, gameType, Optional.of(this.player.gameType), false, false,
                Optional.empty(), 0, this.level.getSeaLevel());
            this.packet(new ClientboundRespawnPacket(spawnInfo, dataToKeep));
        }

        /* MultiPlayerGameMode.handlePickItemFromBlock */
        void pickBlock(final BlockPos pos, final boolean includeData) {
            this.action("pick_block " + pos.getX() + " " + pos.getY() + " " + pos.getZ() + " " + (includeData ? 1 : 0),
                () -> this.send(new ServerboundPickItemFromBlockPacket(pos, includeData)));
        }

        /* MultiPlayerGameMode.handlePickItemFromEntity */
        void pickEntity(final int entityId, final boolean includeData) {
            this.action("pick_entity " + entityId + " " + (includeData ? 1 : 0),
                () -> this.send(new net.minecraft.network.protocol.game.ServerboundPickItemFromEntityPacket(entityId, includeData)));
        }

        /* LocalPlayer.closeContainer */
        void close() {
            this.action("close", () -> {
                this.send(new ServerboundContainerClosePacket(this.player.containerMenu.containerId));
                this.clientSideCloseContainer();
            });
        }

        /* the screen button paths: EnchantmentScreen, StonecutterScreen and
         * LoomScreen call clickMenuButton and send when it accepts;
         * LecternScreen.sendButtonClick only sends */
        void button(final int containerId, final int buttonId) {
            this.action("button " + containerId + " " + buttonId, () -> {
                AbstractContainerMenu menu = this.player.containerMenu;
                if (menu.containerId != containerId) {
                    throw new IllegalStateException("button on a closed container");
                }
                MenuType<?> type = menu.getType();
                if (type == MenuType.LECTERN) {
                    this.send(new ServerboundContainerButtonClickPacket(containerId, buttonId));
                } else if (type == MenuType.ENCHANTMENT || type == MenuType.STONECUTTER || type == MenuType.LOOM) {
                    if (menu.clickMenuButton(this.player, buttonId)) {
                        this.send(new ServerboundContainerButtonClickPacket(containerId, buttonId));
                    } else {
                        throw new IllegalStateException(this.name + ": button " + buttonId + " refused (scenario must not depend on it)");
                    }
                } else {
                    throw new IllegalStateException("no button path for " + BuiltInRegistries.MENU.getKey(type));
                }
            });
        }

        /* MerchantScreen.postButtonClick */
        void trade(final int index) {
            this.action("trade " + index, () -> {
                MerchantMenu menu = (MerchantMenu) this.player.containerMenu;
                menu.setSelectionHint(index);
                menu.tryMoveItems(index);
                this.send(new ServerboundSelectTradePacket(index));
            });
        }

        /* AnvilScreen.onNameChanged with the text the name box holds */
        void rename(final String name) {
            this.action("rename " + (name.isEmpty() ? "-" : HEX.formatHex(name.getBytes(StandardCharsets.UTF_8))), () -> {
                AnvilScreenModel model = (AnvilScreenModel) this.screen;
                model.value = name;
                model.onNameChanged(name);
            });
        }

        /* BeaconScreen.BeaconConfirmButton.onPress */
        void beacon(final Holder<MobEffect> primary, final Holder<MobEffect> secondary) {
            int primaryId = primary == null ? -1 : BuiltInRegistries.MOB_EFFECT.getId(primary.value());
            int secondaryId = secondary == null ? -1 : BuiltInRegistries.MOB_EFFECT.getId(secondary.value());
            this.action("beacon " + primaryId + " " + secondaryId, () -> {
                this.send(new ServerboundSetBeaconPacket(Optional.ofNullable(primary), Optional.ofNullable(secondary)));
                this.send(new ServerboundContainerClosePacket(this.player.containerMenu.containerId));
                this.clientSideCloseContainer();
            });
        }

        /* CrafterScreen.updateSlotState */
        void slotState(final int slotId, final boolean enabled) {
            this.action("slot_state " + slotId + " " + (enabled ? 1 : 0), () -> {
                CrafterMenu menu = (CrafterMenu) this.player.containerMenu;
                menu.setSlotState(slotId, enabled);
                this.send(new ServerboundContainerSlotStateChangedPacket(slotId, menu.containerId, enabled));
            });
        }

        /* The creative inventory screen setting an InventoryMenu slot (slot
         * >= 0): every CreativeModeInventoryScreen path that calls
         * MultiPlayerGameMode.handleCreativeModeItemAdd changes the slot
         * locally first (inventoryMenu.getSlot(i).set as its destroy-item
         * path does, or inventoryMenu.clicked + broadcastChanges through
         * CreativeInventoryListener), and the server does not echo it
         * (setRemoteSlot); then handleCreativeModeItemAdd. Slot -1 is
         * handleCreativeModeItemDrop. */
        void creative(final int slot, final ItemStack clicked) {
            this.action("creative " + slot + " " + this.stack(clicked), () -> {
                if (slot >= 0) {
                    this.player.inventoryMenu.getSlot(slot).set(clicked.copy());
                    if (this.player.hasInfiniteMaterials() && clicked.getItem().requiredFeatures().isSubsetOf(this.level.enabledFeatures())) {
                        this.send(new ServerboundSetCreativeModeSlotPacket(slot, clicked));
                    }
                } else {
                    this.handleCreativeModeItemDropNoScreen(clicked);
                }
            });
        }

        /* MultiPlayerGameMode.handleCreativeModeItemDrop: only without another
         * container screen open */
        void handleCreativeModeItemDrop(final ItemStack clicked) {
            boolean hasOtherInventoryOpen = this.screenMenu != null;
            if (this.player.hasInfiniteMaterials() && !hasOtherInventoryOpen && !clicked.isEmpty()
                && clicked.getItem().requiredFeatures().isSubsetOf(this.level.enabledFeatures())) {
                this.send(new ServerboundSetCreativeModeSlotPacket(-1, clicked));
                this.player.dropSpamThrottler.increment();
            }
        }

        void handleCreativeModeItemDropNoScreen(final ItemStack clicked) {
            if (this.player.hasInfiniteMaterials() && !clicked.isEmpty()
                && clicked.getItem().requiredFeatures().isSubsetOf(this.level.enabledFeatures())) {
                this.send(new ServerboundSetCreativeModeSlotPacket(-1, clicked));
                this.player.dropSpamThrottler.increment();
            }
        }

        // -------------------------------------------------- expectations

        @SuppressWarnings("unchecked")
        List<DataSlot> dataSlots(final AbstractContainerMenu menu) {
            try {
                Field field = AbstractContainerMenu.class.getDeclaredField("dataSlots");
                field.setAccessible(true);
                return (List<DataSlot>) field.get(menu);
            } catch (ReflectiveOperationException e) {
                throw new IllegalStateException(e);
            }
        }

        /* MenuType registry id; the menus without a MenuType get the
         * MC_MENU_* values of api.h: InventoryMenu -1, HorseInventoryMenu -2,
         * NautilusInventoryMenu -3 */
        int menuTypeId(final AbstractContainerMenu menu) {
            if (menu instanceof InventoryMenu) {
                return -1;
            }
            if (menu instanceof HorseInventoryMenu) {
                return -2;
            }
            if (menu instanceof NautilusInventoryMenu) {
                return -3;
            }
            return BuiltInRegistries.MENU.getId(menu.getType());
        }

        /* the state after an action: menu, slots, carried, data, the
         * inventory slots the menu does not show, the selected slot */
        void expectState() {
            AbstractContainerMenu menu = this.player.containerMenu;
            this.line("expect_menu " + menu.containerId + " " + this.menuTypeId(menu) + " " + menu.getStateId());
            boolean[] shown = new boolean[Inventory.INVENTORY_SIZE + 7];
            for (int i = 0; i < menu.slots.size(); i++) {
                Slot slot = menu.slots.get(i);
                this.line("expect_slot " + menu.containerId + " " + i + " " + this.stack(slot.getItem()));
                if (slot.container == this.player.getInventory() && slot.getContainerSlot() < shown.length) {
                    shown[slot.getContainerSlot()] = true;
                }
            }
            this.line("expect_carried " + this.stack(menu.getCarried()));
            List<DataSlot> data = this.dataSlots(menu);
            for (int i = 0; i < data.size(); i++) {
                this.line("expect_data " + i + " " + data.get(i).get());
            }
            Inventory inventory = this.player.getInventory();
            for (int i = 0; i < inventory.getContainerSize(); i++) {
                if (i >= shown.length || !shown[i]) {
                    this.line("expect_item " + i + " " + this.stack(inventory.getItem(i)));
                }
            }
            this.line("expect_selected " + inventory.getSelectedSlot());
        }

        // -------------------------------------------------------- hashes

        /* expect_hash for one component value: its stream codec bytes and
         * TypedDataComponent.encodeValue(RegistryOps(HashOps.CRC32C)) */
        <T> void expectHash(final DataComponentType<T> type, final T value) {
            TypedDataComponent<T> typed = new TypedDataComponent<>(type, value);
            // as for stacks in packets: the bytes of the decoded value, which decode to themselves
            if (!this.decodesStably(type, value)) {
                throw new IllegalStateException(this.name + ": " + type + " value changes on every decode; change the scenario");
            }
            byte[] bytes = this.valueBytes(type, this.decodeValue(type, this.valueBytes(type, value)));
            int hash = this.hasher.apply(typed);
            this.line("expect_hash " + BuiltInRegistries.DATA_COMPONENT_TYPE.getId(type) + " " + hexOrDash(bytes) + " " + hash);
        }

        /* true when the client decodes the value (as the stream codec writes
         * it after one decode) into the order of those bytes: no two entries of
         * a hash-ordered map share a bucket (see roundTrip) */
        <T> boolean decodesStably(final DataComponentType<T> type, final T value) {
            byte[] once = this.valueBytes(type, this.decodeValue(type, this.valueBytes(type, value)));
            return java.util.Arrays.equals(once, this.valueBytes(type, this.decodeValue(type, once)));
        }

        <T> byte[] valueBytes(final DataComponentType<T> type, final T value) {
            RegistryFriendlyByteBuf buf = new RegistryFriendlyByteBuf(Unpooled.buffer(), this.access);
            type.streamCodec().encode(buf, value);
            return OracleEnv.bytes(buf);
        }

        <T> T decodeValue(final DataComponentType<T> type, final byte[] bytes) {
            RegistryFriendlyByteBuf buf = new RegistryFriendlyByteBuf(Unpooled.wrappedBuffer(bytes), this.access);
            T value = type.streamCodec().decode(buf);
            if (buf.isReadable()) {
                throw new IllegalStateException(this.name + ": " + type + " value not fully read");
            }
            return value;
        }

        // ---------------------------------------------------------- output

        void finish() throws IOException {
            this.line("end");
            StringBuilder head = new StringBuilder();
            head.append("mcinv 1\n");
            head.append("scenario ").append(this.name).append('\n');
            head.append("source oracle\n");
            head.append("# generated by tools/inventory_oracle (Mojang 26.3 code run headless); do not edit\n");
            // configuration phase, in the order a vanilla server sends it
            head.append("cpacket ").append(lineOf(OracleEnv.encodeClientboundConfiguration(InventoryOracle.this.env.enabledFeaturesPacket()))).append('\n');
            Set<ResourceKey<? extends Registry<?>>> needed = new LinkedHashSet<>(this.access.touched);
            needed.addAll(this.extraRegistries);
            List<String> registryLines = new ArrayList<>();
            InventoryOracle.this.env.registryDataPackets(packet -> {
                if (needed.contains(packet.registry())) {
                    registryLines.add("cpacket " + lineOf(OracleEnv.encodeClientboundConfiguration(packet)));
                }
            });
            registryLines.forEach(l -> head.append(l).append('\n'));
            if (this.config == Config.MENUS) {
                head.append("cpacket ").append(lineOf(OracleEnv.encodeClientboundConfiguration(InventoryOracle.this.env.tagsPacket(
                    this.tagRegistries)))).append('\n');
            }
            String text = head.toString() + this.setup + this.steps;
            Files.createDirectories(InventoryOracle.this.outDir);
            Files.writeString(InventoryOracle.this.outDir.resolve(this.name + ".trace"), text, StandardCharsets.UTF_8);
            InventoryOracle.this.written.add(this.name);
        }
    }

    static String hexOrDash(final byte[] bytes) {
        return bytes.length == 0 ? "-" : HEX.formatHex(bytes);
    }

    static String lineOf(final OracleEnv.Encoded encoded) {
        return encoded.id() + " " + hexOrDash(encoded.payload());
    }

    Trace trace(final String name) {
        return new Trace(name, Config.MENUS);
    }

    // ------------------------------------------------------------ helpers

    static ItemStack stack(final Item item, final int count) {
        return new ItemStack(item, count);
    }

    /* a component value from its persistent form written as SNBT (JSON
     * objects, lists and strings are valid SNBT) */
    <T> T parse(final DataComponentType<T> type, final String snbt) {
        try {
            net.minecraft.nbt.Tag tag = net.minecraft.nbt.TagParser.create(net.minecraft.nbt.NbtOps.INSTANCE).parseFully(snbt);
            RegistryOps<net.minecraft.nbt.Tag> ops = this.env.registries.createSerializationContext(net.minecraft.nbt.NbtOps.INSTANCE);
            return type.codecOrThrow().parse(ops, tag).getOrThrow(msg -> new IllegalArgumentException(type + ": " + msg + " in " + snbt));
        } catch (com.mojang.brigadier.exceptions.CommandSyntaxException e) {
            throw new IllegalArgumentException(type + ": " + e.getMessage() + " in " + snbt, e);
        }
    }

    // ---------------------------------------------------------------- main

    public static void main(final String[] args) throws Exception {
        if (args.length != 1) {
            System.err.println("usage: InventoryOracle <fixtures/inventory/oracle dir>");
            System.exit(2);
        }
        OracleEnv env = OracleEnv.load();
        InventoryOracle oracle = new InventoryOracle(env, Path.of(args[0]));
        InventoryScenarios.all(oracle);
        HashScenarios.all(oracle);
        // last, so the identity hash codes the earlier traces depend on stay the same
        InventoryScenarios.late(oracle);
        System.err.println("inventory oracle: " + oracle.written.size() + " traces");
        System.exit(0);
    }
}
