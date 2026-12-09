package mcprotocol.physrec;

import com.google.gson.JsonArray;
import com.google.gson.JsonElement;
import com.google.gson.JsonObject;
import com.mojang.blaze3d.platform.InputConstants;
import com.mojang.blaze3d.platform.Window;
import io.netty.buffer.ByteBuf;
import io.netty.buffer.Unpooled;
import io.netty.channel.Channel;
import java.io.IOException;
import java.lang.reflect.Method;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Deque;
import java.util.IdentityHashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import net.minecraft.client.KeyMapping;
import net.minecraft.client.Minecraft;
import net.minecraft.client.gui.components.AbstractWidget;
import net.minecraft.client.gui.components.events.GuiEventListener;
import net.minecraft.client.gui.screens.Screen;
import net.minecraft.client.gui.screens.inventory.AbstractContainerScreen;
import net.minecraft.client.gui.screens.inventory.CreativeModeInventoryScreen;
import net.minecraft.client.input.CharacterEvent;
import net.minecraft.client.input.KeyEvent;
import net.minecraft.client.input.MouseButtonInfo;
import net.minecraft.client.multiplayer.ClientLevel;
import net.minecraft.client.multiplayer.ClientPacketListener;
import net.minecraft.client.multiplayer.prediction.BlockStatePredictionHandler;
import net.minecraft.client.player.LocalPlayer;
import net.minecraft.commands.arguments.blocks.BlockStateParser;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Direction;
import net.minecraft.core.RegistryAccess;
import net.minecraft.core.SectionPos;
import net.minecraft.core.component.DataComponentPatch;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.network.ConnectionProtocol;
import net.minecraft.network.PacketDecoder;
import net.minecraft.network.PacketEncoder;
import net.minecraft.network.PacketListener;
import net.minecraft.network.ProtocolInfo;
import net.minecraft.network.RegistryFriendlyByteBuf;
import net.minecraft.network.chat.Component;
import net.minecraft.network.protocol.Packet;
import net.minecraft.network.protocol.PacketFlow;
import net.minecraft.network.protocol.common.ClientboundUpdateTagsPacket;
import net.minecraft.network.protocol.configuration.ClientboundRegistryDataPacket;
import net.minecraft.network.protocol.configuration.ClientboundUpdateEnabledFeaturesPacket;
import net.minecraft.network.protocol.game.ClientboundBlockUpdatePacket;
import net.minecraft.network.protocol.game.ClientGamePacketListener;
import net.minecraft.network.protocol.game.ClientboundAddEntityPacket;
import net.minecraft.network.protocol.game.ClientboundContainerSetContentPacket;
import net.minecraft.network.protocol.game.ClientboundOpenScreenPacket;
import net.minecraft.network.protocol.game.ClientboundRemoveEntitiesPacket;
import net.minecraft.network.protocol.game.ClientboundSetEntityDataPacket;
import net.minecraft.network.protocol.game.ClientboundForgetLevelChunkPacket;
import net.minecraft.network.protocol.game.ClientboundLevelChunkWithLightPacket;
import net.minecraft.network.protocol.game.ClientboundLightUpdatePacket;
import net.minecraft.network.protocol.game.ClientboundSectionBlocksUpdatePacket;
import net.minecraft.network.protocol.game.ClientboundSetExperiencePacket;
import net.minecraft.network.protocol.game.ClientboundUpdateRecipesPacket;
import net.minecraft.network.protocol.game.ServerboundContainerButtonClickPacket;
import net.minecraft.network.protocol.game.ServerboundContainerClosePacket;
import net.minecraft.network.protocol.game.ServerboundContainerSlotStateChangedPacket;
import net.minecraft.network.protocol.game.ServerboundPickItemFromBlockPacket;
import net.minecraft.network.protocol.game.ServerboundPickItemFromEntityPacket;
import net.minecraft.network.protocol.game.ServerboundPlayerActionPacket;
import net.minecraft.network.protocol.game.ServerboundRenameItemPacket;
import net.minecraft.network.protocol.game.ServerboundSelectTradePacket;
import net.minecraft.network.protocol.game.ServerboundSetBeaconPacket;
import net.minecraft.network.protocol.game.ServerboundSetCreativeModeSlotPacket;
import net.minecraft.network.protocol.game.ServerboundUseItemPacket;
import net.minecraft.resources.Identifier;
import net.minecraft.world.InteractionHand;
import net.minecraft.network.syncher.SynchedEntityData;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.entity.animal.equine.AbstractHorse;
import net.minecraft.world.entity.animal.nautilus.AbstractNautilus;
import net.minecraft.world.entity.player.Abilities;
import net.minecraft.world.inventory.AbstractContainerMenu;
import net.minecraft.world.inventory.DataSlot;
import net.minecraft.world.inventory.HorseInventoryMenu;
import net.minecraft.world.inventory.InventoryMenu;
import net.minecraft.world.inventory.MenuType;
import net.minecraft.world.inventory.Slot;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.level.LightLayer;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.phys.AABB;
import net.minecraft.world.phys.BlockHitResult;
import net.minecraft.world.phys.EntityHitResult;
import net.minecraft.world.phys.Vec3;

/**
 * Records inventory traces ("mcinv 1", source client) and light traces ("mclight 1", source client)
 * on the real 26.3 client. The trace formats are defined in
 * docs/superpowers/plans/2026-12-08-medium-inventory-light.md.
 *
 * Inventory: the scripted steps drive the real screens through MouseHandler.onButton/onMove and
 * KeyboardHandler.keyPress/charTyped (synthetic events; real input stays blocked), so every
 * container_click is built by the vanilla screen code paths. The trace actions come from hooks:
 * MultiPlayerGameMode.handleContainerInput (click), handleInventoryButtonClick (button),
 * handleSlotStateChanged (slot_state), tick (tick), LocalPlayer.closeContainer (close),
 * MerchantScreen.postButtonClick (trade), AnvilScreen.onNameChanged (rename), the in-world keys
 * handled in Minecraft.handleKeybinds (hotbar, swap_offhand, drop), BeaconScreen's confirm button
 * (beacon: set_beacon and the closeContainer it calls), and serverbound inventory packets sent
 * outside those (set_creative_mode_slot etc.). Every serverbound packet sent during an action is a
 * "send" line with the exact wire bytes; after each non-tick action the whole menu state is written
 * as expect_* lines; clientbound inventory packets are "packet" lines, followed by the changed
 * expectations at the next tick.
 *
 * Light: the region's blocks are written as fill/set lines, then "begin" and the light at the
 * probe positions. Client-side block changes (ClientLevel.setServerVerifiedBlockState, the path of
 * block_update) are "set"/"fill" lines; server block and light packets for the region are "packet"
 * lines; every ClientLevel.update call with pending light work is an "update" line; "expect" lines
 * read LightLayer.SKY and LightLayer.BLOCK from the ClientLevel.
 *
 * Main thread only, except decoded() (netty thread).
 */
public final class InvRecorder {
    public static final InvRecorder INSTANCE = new InvRecorder();

    /** True while the recorder injects an input event (the input mixins let it through). */
    public static volatile boolean synthetic;
    private static volatile boolean windowActive;
    /** Minecraft.hasControlDown reads the real keyboard; a ctrl key step sets this until handleKeybinds returns. */
    private static volatile boolean ctrlDown;

    private enum Phase { IDLE, SETTLING, RUNNING }

    /** Clientbound PLAY packets an inventory trace keeps (Mojang packet names). */
    private static final Set<String> INV_PACKETS = Set.of(
        "open_screen", "container_set_content", "container_set_slot", "container_set_data",
        "container_close", "set_cursor_item", "set_player_inventory", "set_held_slot", "merchant_offers",
        "mount_screen_open", "cooldown", "update_recipes", "update_tags", "game_event", "login", "respawn",
        "player_abilities", "set_experience");
    /**
     * Entity packets kept in inventory traces for the mounts only (AbstractHorse, AbstractNautilus):
     * ClientPacketListener.handleMountScreenOpen opens the menu of the entity the level holds.
     */
    private static final Set<String> MOUNT_PACKETS = Set.of("add_entity", "set_entity_data", "remove_entities");
    private static final Set<String> MOUNT_TYPES = Set.of(
        "horse", "donkey", "mule", "skeleton_horse", "zombie_horse", "llama", "trader_llama", "camel",
        "camel_husk", "nautilus", "zombie_nautilus");
    /** Block packets kept in inventory traces when they touch the region. */
    private static final Set<String> BLOCK_PACKETS = Set.of("block_update", "section_blocks_update");
    /** Clientbound packets a light trace keeps when they touch the region. */
    private static final Set<String> LIGHT_PACKETS = Set.of(
        "block_update", "section_blocks_update", "light_update", "level_chunk_with_light", "forget_level_chunk");
    /** Serverbound packets of the movement/connection loop, never written. */
    private static final Set<String> QUIET_SENDS = Set.of(
        "move_player_pos", "move_player_pos_rot", "move_player_rot", "move_player_status_only",
        "client_tick_end", "player_input", "keep_alive", "chunk_batch_received", "pong", "player_loaded",
        "client_information", "accept_teleportation", "custom_payload", "chat_session_update",
        "player_command", "move_vehicle", "paddle_boat");

    private static final int DEFAULT_WAIT = 8;
    private static final long PRESS_SPACING_MS = 320L;

    // ---------------------------------------------------------------- netty-side capture

    private static final List<byte[]> CONFIG = Collections.synchronizedList(new ArrayList<>());
    private static volatile byte[] playRecipes;
    private static volatile byte[] playTags;
    private static final Map<Object, byte[]> DECODED = Collections.synchronizedMap(new IdentityHashMap<>());
    private static volatile boolean capturing;

    static boolean wantsBytes() {
        return true;
    }

    public static boolean forceWindowActive() {
        return windowActive;
    }

    public static boolean forceControlDown() {
        return ctrlDown;
    }

    /** PacketDecoder.decode TAIL (netty thread). */
    static void decoded(Object decoder, Object packet, byte[] bytes) {
        ConnectionProtocol protocol = protocolOf(decoder);
        if (protocol == ConnectionProtocol.CONFIGURATION) {
            if (packet instanceof ClientboundUpdateEnabledFeaturesPacket) {
                synchronized (CONFIG) {
                    CONFIG.clear();
                    CONFIG.add(bytes);
                }
            } else if (packet instanceof ClientboundRegistryDataPacket || packet instanceof ClientboundUpdateTagsPacket) {
                CONFIG.add(bytes);
            }
        } else if (protocol == ConnectionProtocol.PLAY) {
            if (packet instanceof ClientboundUpdateRecipesPacket) {
                playRecipes = bytes;
            } else if (packet instanceof ClientboundUpdateTagsPacket) {
                playTags = bytes;
            }
            if (capturing) {
                DECODED.put(packet, bytes);
            }
        }
    }

    private static ConnectionProtocol protocolOf(Object decoder) {
        if (!(decoder instanceof PacketDecoder<?>)) {
            return null;
        }
        ProtocolInfo<?> info = (ProtocolInfo<?>) Recorder.Reflect.get(decoder, PacketDecoder.class, "protocolInfo");
        return info.id();
    }

    // ---------------------------------------------------------------- state

    private volatile JsonObject pending;
    private volatile boolean abortRequested;
    private Phase phase = Phase.IDLE;
    private JsonObject sc;
    private boolean inventory;
    private String name;
    private String outPath;
    private int[] region;
    private final List<JsonObject> prep = new ArrayList<>();
    private final List<JsonObject> steps = new ArrayList<>();
    private final List<int[]> probes = new ArrayList<>();
    private final List<int[]> blocks = new ArrayList<>();
    private int minSettle;
    private int maxSettle;
    private int quiet;
    private int tail;
    private StringBuilder trace;
    private int settleTicks;
    private int quietTicks;
    private int prepIndex;
    private int stepIndex;
    private int sinceStep;
    private int tailTicks;
    private String lastSettleProblem = "";
    private final Set<Object> seenThisWindow = Collections.newSetFromMap(new IdentityHashMap<>());

    private int actionDepth;
    private boolean implicitOpen;
    /** BeaconScreen.BeaconConfirmButton.onPress is running, and the beacon action it opened. */
    private boolean beaconConfirm;
    private boolean beaconActionOpen;
    private boolean clientOp;
    private boolean renameOpen;
    private String pendingKeyAction;
    private boolean pendingKeyClientOp;
    private boolean keyActionOpen;
    private int packetsSinceSnapshot;
    private final Map<String, String> lastState = new LinkedHashMap<>();
    private boolean lightDirty;
    private long lastPressMillis;
    private int actions;

    private InvRecorder() {
    }

    // ---------------------------------------------------------------- control

    String phaseName() {
        return phase.name();
    }

    boolean submit(JsonObject scenario) {
        if (pending != null || phase != Phase.IDLE) {
            return false;
        }
        abortRequested = false;
        pending = scenario;
        return true;
    }

    void requestAbort() {
        abortRequested = true;
    }

    private void out(String line) {
        trace.append(line).append('\n');
    }

    // ---------------------------------------------------------------- tick hooks

    /** Minecraft.tick HEAD. */
    public void onTickHead(Minecraft mc) {
        if (phase == Phase.IDLE && pending != null) {
            begin(mc, pending);
            pending = null;
        }
        if (phase == Phase.IDLE) {
            return;
        }
        if (abortRequested) {
            fail("aborted by driver");
            return;
        }
        LocalPlayer player = mc.player;
        if (player == null || mc.level == null || mc.getConnection() == null) {
            fail("no player");
            return;
        }
        seenThisWindow.clear();
        try {
            if (phase == Phase.SETTLING) {
                if (settleTicks == 0 && inventory && player.getInventory().getSelectedSlot() != 0) {
                    player.getInventory().setSelectedSlot(0);
                }
                if (prepIndex < prep.size()) {
                    if (runDue(mc, prep, true)) {
                        prepIndex++;
                        sinceStep = 0;
                        quietTicks = 0;
                    }
                }
                return;
            }
            if (inventory && packetsSinceSnapshot > 0) {
                diffSnapshot(mc);
            }
            if (stepIndex < steps.size() && runDue(mc, steps, false)) {
                stepIndex++;
                sinceStep = 0;
            }
            closeImplicit(mc);
        } catch (RuntimeException e) {
            e.printStackTrace();
            fail("step failed: " + e);
        }
    }

    /** Minecraft.tick TAIL. */
    public void onTickTail(Minecraft mc) {
        if (phase == Phase.IDLE) {
            return;
        }
        LocalPlayer player = mc.player;
        if (player == null || mc.level == null) {
            fail("no player");
            return;
        }
        sinceStep++;
        if (phase == Phase.SETTLING) {
            settleTicks++;
            quietTicks++;
            String problem = prepIndex < prep.size() ? "prep steps running" : settleProblem(mc, player);
            if (problem == null) {
                try {
                    snapshot(mc, player);
                } catch (RuntimeException e) {
                    e.printStackTrace();
                    fail("snapshot failed: " + e);
                }
            } else {
                lastSettleProblem = problem;
                if (settleTicks > maxSettle) {
                    fail("could not settle: " + problem);
                }
            }
            return;
        }
        if (stepIndex >= steps.size()) {
            tailTicks++;
            if (tailTicks >= tail) {
                finish(mc);
            }
        }
    }

    /** Minecraft.handleKeybinds HEAD (only runs while no screen is open). */
    public void onKeybindsHead() {
        if (phase != Phase.RUNNING || pendingKeyAction == null) {
            return;
        }
        Minecraft mc = Minecraft.getInstance();
        if (pendingKeyClientOp) {
            out("#@ client " + pendingKeyAction);
            clientOp = true;
        } else {
            beginAction(pendingKeyAction);
            keyActionOpen = true;
        }
        pendingKeyAction = null;
    }

    /** Minecraft.handleKeybinds RETURN. */
    public void onKeybindsReturn() {
        ctrlDown = false;
        if (phase != Phase.RUNNING) {
            return;
        }
        if (clientOp && pendingKeyClientOp) {
            clientOp = false;
            pendingKeyClientOp = false;
        }
        if (keyActionOpen) {
            keyActionOpen = false;
            endAction(true);
        }
    }

    /** ClientLevel.update HEAD (once per frame). */
    public void onLevelUpdate(ClientLevel level) {
        if (phase != Phase.RUNNING || inventory) {
            return;
        }
        if (lightDirty || lightQueueSize(level) > 0 || level.getChunkSource().getLightEngine().hasLightWork()) {
            out("update");
            lightDirty = false;
        }
    }

    // ---------------------------------------------------------------- actions

    /** Opens an action line (outermost only); nested ones are noted and share the sends. */
    public void beginAction(String line) {
        if (phase != Phase.RUNNING || !inventory) {
            return;
        }
        Minecraft mc = Minecraft.getInstance();
        if (actionDepth > 0 && !implicitOpen) {
            actionDepth++;
            out("#@ nested " + line);
            return;
        }
        closeImplicit(mc);
        if (packetsSinceSnapshot > 0) {
            diffSnapshot(mc);
        }
        actionDepth = 1;
        actions++;
        out(line);
    }

    /** Closes the action; the full state follows unless it was a tick. */
    public void endAction(boolean snapshot) {
        if (phase != Phase.RUNNING || !inventory || actionDepth == 0 || implicitOpen) {
            return;
        }
        if (--actionDepth > 0) {
            return;
        }
        if (snapshot) {
            fullSnapshot(Minecraft.getInstance());
        }
    }

    public void beginTickAction() {
        if (phase != Phase.RUNNING || !inventory) {
            return;
        }
        Minecraft mc = Minecraft.getInstance();
        closeImplicit(mc);
        if (actionDepth > 0) {
            out("#@ warning: gameMode.tick inside an action");
            actionDepth++;
            return;
        }
        actionDepth = 1;
        out("tick");
    }

    /** BeaconScreen.BeaconConfirmButton.onPress HEAD: its set_beacon opens the beacon action. */
    public void beginBeaconConfirm() {
        beaconConfirm = phase == Phase.RUNNING && inventory;
    }

    /**
     * BeaconConfirmButton.onPress RETURN: the beacon action ends here, so the closeContainer that
     * onPress calls after set_beacon (container_close, then the client-side close) is part of it, as
     * one press of the button is one action (mc_inventory_set_beacon).
     */
    public void endBeaconConfirm() {
        beaconConfirm = false;
        if (beaconActionOpen) {
            beaconActionOpen = false;
            endAction(true);
        }
    }

    public void markRenameOpen() {
        renameOpen = phase == Phase.RUNNING && inventory;
    }

    public void endRename() {
        if (renameOpen) {
            renameOpen = false;
            endAction(true);
        }
    }

    private void closeImplicit(Minecraft mc) {
        if (implicitOpen) {
            implicitOpen = false;
            actionDepth = 0;
            fullSnapshot(mc);
        }
    }

    /** Connection.send HEAD. */
    public void onSend(Channel channel, Packet<?> packet) {
        if (phase != Phase.RUNNING || !inventory) {
            return;
        }
        Minecraft mc = Minecraft.getInstance();
        if (!mc.isSameThread()) {
            return;
        }
        String packetName = packet.type().id().getPath();
        byte[] bytes = encode(channel, "encoder", packet);
        if (bytes == null) {
            fail("could not encode serverbound " + packetName);
            return;
        }
        Wire.Frame frame = Wire.split(bytes);
        String send = frame.id() + " " + frame.payloadHex() + "  # " + packetName;
        if (clientOp) {
            if (!QUIET_SENDS.contains(packetName)) {
                out("#@ client-send " + send);
            }
            return;
        }
        // An inventory packet sent outside the hooked actions starts an implicit action; a second one
        // right after it (the creative screen sends one set_creative_mode_slot per changed slot) starts
        // the next.
        String implicit = actionDepth == 0 || implicitOpen ? implicitAction(packet) : null;
        if (implicit == null && actionDepth > 0) {
            out((QUIET_SENDS.contains(packetName) ? "#@ client-send " : "send ") + send);
            return;
        }
        if (implicit != null) {
            closeImplicit(mc);
            if (packetsSinceSnapshot > 0) {
                diffSnapshot(mc);
            }
            out(implicit);
            actions++;
            if (beaconConfirm && !beaconActionOpen && packet instanceof ServerboundSetBeaconPacket) {
                // a hooked action until onPress returns: its closeContainer is nested
                beaconActionOpen = true;
            } else {
                implicitOpen = true;
            }
            actionDepth = 1;
            out("send " + send);
            return;
        }
        if (!QUIET_SENDS.contains(packetName)) {
            out("#@ client-send " + send);
        }
    }

    /** The trace action of an inventory packet sent outside the hooked actions. */
    private static String implicitAction(Packet<?> packet) {
        if (packet instanceof ServerboundSetBeaconPacket beacon) {
            return "beacon " + effectId(beacon.primary()) + " " + effectId(beacon.secondary());
        }
        if (packet instanceof ServerboundRenameItemPacket rename) {
            return "rename " + utf8Hex(rename.getName());
        }
        if (packet instanceof ServerboundSelectTradePacket trade) {
            return "trade " + trade.getItem();
        }
        if (packet instanceof ServerboundContainerButtonClickPacket button) {
            return "button " + button.containerId() + " " + button.buttonId();
        }
        if (packet instanceof ServerboundContainerSlotStateChangedPacket state) {
            return "slot_state " + state.slotId() + " " + (state.newState() ? 1 : 0);
        }
        if (packet instanceof ServerboundContainerClosePacket) {
            return "close";
        }
        if (packet instanceof ServerboundSetCreativeModeSlotPacket creative) {
            return "creative " + creative.slotNum() + " " + stack(creative.itemStack());
        }
        if (packet instanceof ServerboundPlayerActionPacket action) {
            return switch (action.getAction()) {
                case SWAP_ITEM_WITH_OFFHAND -> "swap_offhand";
                case DROP_ITEM -> "drop 0";
                case DROP_ALL_ITEMS -> "drop 1";
                case RELEASE_USE_ITEM -> "release";
                default -> null;
            };
        }
        if (packet instanceof ServerboundUseItemPacket) {
            return "use";
        }
        if (packet instanceof ServerboundPickItemFromBlockPacket pick) {
            return "pick_block " + pick.pos().getX() + " " + pick.pos().getY() + " " + pick.pos().getZ() + " "
                + (pick.includeData() ? 1 : 0);
        }
        if (packet instanceof ServerboundPickItemFromEntityPacket pick) {
            return "pick_entity " + pick.id() + " " + (pick.includeData() ? 1 : 0);
        }
        return null;
    }

    private static int effectId(java.util.Optional<? extends net.minecraft.core.Holder<?>> holder) {
        if (holder.isEmpty()) {
            return -1;
        }
        Object value = holder.get().value();
        return BuiltInRegistries.MOB_EFFECT.getId((net.minecraft.world.effect.MobEffect) value);
    }

    /** PacketUtils.ensureRunningOnSameThread HEAD on the main thread. */
    public void onClientbound(Packet<?> packet, PacketListener listener) {
        byte[] bytes = DECODED.remove(packet);
        if (phase == Phase.IDLE || listener.flow() != PacketFlow.CLIENTBOUND) {
            return;
        }
        if (!seenThisWindow.add(packet)) {
            return;
        }
        String packetName = packet.type().id().getPath();
        boolean keep;
        if (inventory) {
            keep = INV_PACKETS.contains(packetName) || (BLOCK_PACKETS.contains(packetName) && touchesRegion(packet))
                || (MOUNT_PACKETS.contains(packetName) && touchesMount(packet));
        } else {
            keep = LIGHT_PACKETS.contains(packetName) && touchesRegion(packet);
        }
        if (!keep) {
            return;
        }
        if (phase == Phase.SETTLING) {
            quietTicks = 0;
            return;
        }
        Minecraft mc = Minecraft.getInstance();
        closeImplicit(mc);
        if (actionDepth > 0) {
            out("#@ warning: clientbound " + packetName + " handled inside an action");
        }
        if (bytes == null) {
            out("#@ unmatched " + packetName);
            return;
        }
        Wire.Frame frame = Wire.split(bytes);
        out("packet " + frame.id() + " " + frame.payloadHex() + "  # " + packetName);
        if (inventory) {
            packetsSinceSnapshot++;
        } else {
            lightDirty = true;
        }
    }

    /** add_entity of a mount type, or set_entity_data / remove_entities of a mount the level holds. */
    private static boolean touchesMount(Packet<?> packet) {
        ClientLevel level = Minecraft.getInstance().level;
        if (packet instanceof ClientboundAddEntityPacket add) {
            return MOUNT_TYPES.contains(BuiltInRegistries.ENTITY_TYPE.getKey(add.getType()).getPath());
        } else if (packet instanceof ClientboundSetEntityDataPacket data) {
            return isMount(level.getEntity(data.id()));
        } else if (packet instanceof ClientboundRemoveEntitiesPacket remove) {
            for (int id : remove.entityIds()) {
                if (isMount(level.getEntity(id))) {
                    return true;
                }
            }
        }
        return false;
    }

    private static boolean isMount(Entity entity) {
        return entity instanceof AbstractHorse || entity instanceof AbstractNautilus;
    }

    private boolean touchesRegion(Packet<?> packet) {
        int cx;
        int cz;
        if (packet instanceof ClientboundBlockUpdatePacket block) {
            BlockPos pos = block.getPos();
            return pos.getX() >= region[0] && pos.getX() <= region[3] && pos.getZ() >= region[2]
                && pos.getZ() <= region[5];
        } else if (packet instanceof ClientboundSectionBlocksUpdatePacket section) {
            SectionPos pos = (SectionPos) Recorder.Reflect.get(section, ClientboundSectionBlocksUpdatePacket.class,
                "sectionPos");
            cx = pos.x();
            cz = pos.z();
        } else if (packet instanceof ClientboundLightUpdatePacket light) {
            cx = light.x();
            cz = light.z();
        } else if (packet instanceof ClientboundLevelChunkWithLightPacket chunk) {
            cx = chunk.x();
            cz = chunk.z();
        } else if (packet instanceof ClientboundForgetLevelChunkPacket forget) {
            cx = forget.pos().x();
            cz = forget.pos().z();
        } else {
            return false;
        }
        return cx >= region[0] >> 4 && cx <= region[3] >> 4 && cz >= region[2] >> 4 && cz <= region[5] >> 4;
    }

    // ---------------------------------------------------------------- phases

    private void begin(Minecraft mc, JsonObject s) {
        sc = s;
        inventory = "inv".equals(s.get("kind").getAsString());
        name = s.get("name").getAsString();
        outPath = s.get("out").getAsString();
        JsonArray r = s.getAsJsonArray("region");
        region = new int[6];
        for (int i = 0; i < 6; i++) {
            region[i] = r.get(i).getAsInt();
        }
        prep.clear();
        steps.clear();
        probes.clear();
        blocks.clear();
        if (s.has("prep")) {
            for (JsonElement e : s.getAsJsonArray("prep")) {
                prep.add(e.getAsJsonObject());
            }
        }
        for (JsonElement e : s.getAsJsonArray("steps")) {
            steps.add(e.getAsJsonObject());
        }
        if (s.has("probes")) {
            for (JsonElement e : s.getAsJsonArray("probes")) {
                probes.add(ints(e.getAsJsonArray()));
            }
        }
        if (s.has("blocks")) {
            for (JsonElement e : s.getAsJsonArray("blocks")) {
                blocks.add(ints(e.getAsJsonArray()));
            }
        }
        minSettle = s.has("min_settle") ? s.get("min_settle").getAsInt() : 20;
        maxSettle = s.has("max_settle") ? s.get("max_settle").getAsInt() : 1200;
        quiet = s.has("quiet") ? s.get("quiet").getAsInt() : 10;
        tail = s.has("tail") ? s.get("tail").getAsInt() : 20;
        phase = Phase.SETTLING;
        settleTicks = 0;
        quietTicks = 0;
        prepIndex = 0;
        stepIndex = 0;
        sinceStep = 0;
        tailTicks = 0;
        actionDepth = 0;
        implicitOpen = false;
        beaconConfirm = false;
        beaconActionOpen = false;
        clientOp = false;
        renameOpen = false;
        pendingKeyAction = null;
        pendingKeyClientOp = false;
        keyActionOpen = false;
        packetsSinceSnapshot = 0;
        lastState.clear();
        lightDirty = false;
        actions = 0;
        trace = new StringBuilder(1 << 16);
        DECODED.clear();
        capturing = true;
        windowActive = true;
        lastSettleProblem = "";
    }

    private static int[] ints(JsonArray a) {
        int[] v = new int[a.size()];
        for (int i = 0; i < v.length; i++) {
            v[i] = a.get(i).getAsInt();
        }
        return v;
    }

    private String settleProblem(Minecraft mc, LocalPlayer player) {
        if (settleTicks < minSettle) {
            return "min settle";
        }
        if (quietTicks < quiet) {
            return "server packets still arriving";
        }
        if (!mc.getConnection().hasClientLoaded()) {
            return "client not loaded";
        }
        for (int cx = region[0] >> 4; cx <= region[3] >> 4; cx++) {
            for (int cz = region[2] >> 4; cz <= region[5] >> 4; cz++) {
                if (!mc.level.getChunkSource().hasChunk(cx, cz)) {
                    return "chunk " + cx + "," + cz + " not loaded";
                }
            }
        }
        if (inventory) {
            if (mc.gui.screen() != null) {
                return "a screen is open: " + mc.gui.screen().getClass().getSimpleName();
            }
            if (player.containerMenu != player.inventoryMenu) {
                return "a menu is open";
            }
            if (!player.inventoryMenu.getCarried().isEmpty()) {
                return "carrying an item";
            }
            Vec3 motion = player.getDeltaMovement();
            if (!player.onGround() || motion.x != 0.0 || motion.z != 0.0) {
                return "player not at rest";
            }
        } else {
            ClientLevel level = mc.level;
            if (lightQueueSize(level) > 0 || level.getChunkSource().getLightEngine().hasLightWork()) {
                return "light work pending";
            }
        }
        return null;
    }

    private void snapshot(Minecraft mc, LocalPlayer player) {
        ClientLevel level = mc.level;
        StringBuilder t = trace;
        t.append(inventory ? "mcinv 1\n" : "mclight 1\n");
        t.append("# Recorded by tools/physics_recorder (Fabric client mod) on the real 26.3 client.\n");
        t.append("# Lines starting with #@ are recorder annotations the parser ignores.\n");
        if (sc.has("comments")) {
            for (JsonElement e : sc.getAsJsonArray("comments")) {
                t.append("# ").append(e.getAsString()).append('\n');
            }
        }
        t.append("scenario ").append(name).append('\n');
        t.append("source client\n");
        if (inventory) {
            inventorySetup(mc, player, level, t);
        } else {
            lightSetup(level, t);
        }
        phase = Phase.RUNNING;
        sinceStep = 0;
        JsonObject fields = new JsonObject();
        fields.addProperty("settle_ticks", settleTicks);
        Control.event("settled", fields);
    }

    private void inventorySetup(Minecraft mc, LocalPlayer player, ClientLevel level, StringBuilder t) {
        t.append("world ").append(level.getMinY()).append(' ').append(level.getHeight()).append('\n');
        t.append("player ").append(Recorder.hex(player.getX())).append(' ').append(Recorder.hex(player.getY()))
            .append(' ').append(Recorder.hex(player.getZ())).append(' ').append(Recorder.hex(player.getYRot()))
            .append(' ').append(Recorder.hex(player.getXRot())).append('\n');
        t.append("gamemode ").append(mc.gameMode.getPlayerMode().getId()).append('\n');
        Abilities abilities = player.getAbilities();
        int flags = (abilities.invulnerable ? 1 : 0) | (abilities.flying ? 2 : 0)
            | (abilities.mayfly ? 4 : 0) | (abilities.instabuild ? 8 : 0);
        t.append(String.format(Locale.ROOT, "abilities 0x%02x %s %s%n", flags,
            Recorder.hex(abilities.getFlyingSpeed()), Recorder.hex(abilities.getWalkingSpeed())));
        t.append("# synced data the client received at login: enabled features, registries, tags (configuration)\n");
        List<byte[]> config;
        synchronized (CONFIG) {
            config = new ArrayList<>(CONFIG);
        }
        for (byte[] bytes : config) {
            Wire.Frame frame = Wire.split(bytes);
            t.append("cpacket ").append(frame.id()).append(' ').append(frame.payloadHex()).append('\n');
        }
        byte[] recipes = playRecipes;
        if (recipes != null) {
            Wire.Frame frame = Wire.split(recipes);
            t.append("packet ").append(frame.id()).append(' ').append(frame.payloadHex())
                .append("  # update_recipes (latest received)\n");
        }
        byte[] tags = playTags;
        if (tags != null) {
            Wire.Frame frame = Wire.split(tags);
            t.append("packet ").append(frame.id()).append(' ').append(frame.payloadHex())
                .append("  # update_tags (latest received in PLAY)\n");
        }
        Channel channel = channel(mc);
        t.append("# the client's state at the start, as packets built from it (not received like this)\n");
        writeSynthetic(t, channel, new ClientboundSetExperiencePacket(player.experienceProgress,
            player.totalExperience, player.experienceLevel));
        InventoryMenu menu = player.inventoryMenu;
        List<ItemStack> items = new ArrayList<>();
        for (Slot slot : menu.slots) {
            items.add(slot.getItem().copy());
        }
        writeSynthetic(t, channel, new ClientboundContainerSetContentPacket(menu.containerId, menu.getStateId(),
            items, menu.getCarried().copy()));
        // the mounts the level holds near the scenario (their add_entity arrived while settling)
        for (Entity entity : level.entitiesForRendering()) {
            BlockPos at = entity.blockPosition();
            if (!isMount(entity) || at.getX() < region[0] || at.getX() > region[3] || at.getZ() < region[2]
                || at.getZ() > region[5]) {
                continue;
            }
            writeSynthetic(t, channel, new ClientboundAddEntityPacket(entity, 0, at));
            List<SynchedEntityData.DataValue<?>> values = entity.getEntityData().getNonDefaultValues();
            if (values != null) {
                writeSynthetic(t, channel, new ClientboundSetEntityDataPacket(entity.getId(), values));
            }
        }
        BlockStatePredictionHandler prediction = (BlockStatePredictionHandler) Recorder.Reflect.get(level,
            ClientLevel.class, "blockStatePredictionHandler");
        t.append("#@ prediction-sequence ").append(prediction.currentSequence()).append('\n');
        t.append("held ").append(player.getInventory().getSelectedSlot()).append('\n');
        for (int[] b : blocks) {
            BlockState state = level.getBlockState(new BlockPos(b[0], b[1], b[2]));
            t.append("block ").append(b[0]).append(' ').append(b[1]).append(' ').append(b[2]).append(' ')
                .append(Block.getId(state)).append("  # ").append(Recorder.BlockStateName.of(state)).append('\n');
        }
        t.append("begin\n");
        fullSnapshot(mc);
    }

    /** A packet built from client state; decoded enchantments in wire order, as in stack(). */
    private void writeSynthetic(StringBuilder t, Channel channel, Packet<?> packet) {
        byte[] bytes = WireOrderMap.wireOrder(() -> encode(channel, "decoder", packet));
        if (bytes == null) {
            throw new IllegalStateException("could not encode " + packet.type().id());
        }
        Wire.Frame frame = Wire.split(bytes);
        t.append("packet ").append(frame.id()).append(' ').append(frame.payloadHex()).append("  # ")
            .append(packet.type().id().getPath()).append('\n');
    }

    private void lightSetup(ClientLevel level, StringBuilder t) {
        t.append("world ").append(level.getMinY()).append(' ').append(level.getHeight()).append(' ')
            .append(level.dimensionType().hasSkyLight() ? 1 : 0).append('\n');
        t.append(String.format(Locale.ROOT, "#@ region %d %d %d %d %d %d%n", region[0], region[1], region[2],
            region[3], region[4], region[5]));
        Recorder.appendRegion(t, level, region, "set", false);
        t.append("begin\n");
        writeProbes(level, "initial light (from the server's chunk data)");
    }

    private void writeProbes(ClientLevel level, String note) {
        out("# " + note);
        BlockPos.MutableBlockPos pos = new BlockPos.MutableBlockPos();
        for (int[] p : probes) {
            pos.set(p[0], p[1], p[2]);
            out("expect " + p[0] + " " + p[1] + " " + p[2] + " " + level.getBrightness(LightLayer.SKY, pos) + " "
                + level.getBrightness(LightLayer.BLOCK, pos));
        }
    }

    private void finish(Minecraft mc) {
        if (inventory) {
            closeImplicit(mc);
            if (packetsSinceSnapshot > 0) {
                diffSnapshot(mc);
            }
            out("# final state");
            fullSnapshot(mc);
        }
        out("end");
        String text = trace.toString();
        String doneName = name;
        String path = outPath;
        int actionCount = actions;
        reset(mc);
        JsonObject fields = new JsonObject();
        fields.addProperty("name", doneName);
        try {
            Path file = Path.of(path);
            Files.createDirectories(file.toAbsolutePath().getParent());
            Files.writeString(file, text, StandardCharsets.UTF_8);
            fields.addProperty("path", path);
            fields.addProperty("bytes", text.length());
            fields.addProperty("actions", actionCount);
            Control.event("done", fields);
        } catch (IOException e) {
            fields.addProperty("message", "write failed: " + e);
            Control.event("error", fields);
        }
    }

    private void fail(String message) {
        String failed = name == null ? "" : name;
        reset(Minecraft.getInstance());
        JsonObject fields = new JsonObject();
        fields.addProperty("name", failed);
        fields.addProperty("message", message);
        Control.event("error", fields);
    }

    private void reset(Minecraft mc) {
        capturing = false;
        DECODED.clear();
        phase = Phase.IDLE;
        sc = null;
        trace = null;
        actionDepth = 0;
        implicitOpen = false;
        beaconConfirm = false;
        beaconActionOpen = false;
        clientOp = false;
        renameOpen = false;
        pendingKeyAction = null;
        keyActionOpen = false;
        windowActive = false;
        LocalPlayer player = mc.player;
        if (player != null && mc.gui.screen() instanceof AbstractContainerScreen<?>) {
            player.closeContainer();
        }
    }

    // ---------------------------------------------------------------- snapshots

    private Map<String, String> state(Minecraft mc) {
        LocalPlayer player = mc.player;
        AbstractContainerMenu menu = player.containerMenu;
        boolean creativeScreen = menu instanceof CreativeModeInventoryScreen.ItemPickerMenu;
        if (creativeScreen) {
            // the creative screen's client-only menu (id 0) shows the item list over the player
            // inventory; the InventoryMenu is the state the server knows. Its carried stack is the
            // screen's own (picked from the list, no packet), so it is only an annotation.
            menu = player.inventoryMenu;
        }
        Map<String, String> s = new LinkedHashMap<>();
        int id = menu.containerId;
        s.put("menu", "expect_menu " + id + " " + menuType(menu) + " " + menu.getStateId());
        for (int i = 0; i < menu.slots.size(); i++) {
            s.put("slot " + id + " " + i, "expect_slot " + id + " " + i + " " + stackNamed(menu.slots.get(i).getItem()));
        }
        s.put("carried", (creativeScreen ? "#@ creative screen carried " : "expect_carried ")
            + stackNamed(menu.getCarried()));
        s.put("selected", "expect_selected " + player.getInventory().getSelectedSlot());
        @SuppressWarnings("unchecked")
        List<DataSlot> data = (List<DataSlot>) Recorder.Reflect.get(menu, AbstractContainerMenu.class, "dataSlots");
        for (int i = 0; i < data.size(); i++) {
            s.put("data " + id + " " + i, "expect_data " + i + " " + data.get(i).get());
        }
        for (int i = 36; i < 43; i++) {
            s.put("item " + i, "expect_item " + i + " " + stackNamed(player.getInventory().getItem(i)));
        }
        return s;
    }

    private void fullSnapshot(Minecraft mc) {
        Map<String, String> now = state(mc);
        for (String line : now.values()) {
            out(line);
        }
        lastState.clear();
        lastState.putAll(now);
        packetsSinceSnapshot = 0;
    }

    private void diffSnapshot(Minecraft mc) {
        Map<String, String> now = state(mc);
        for (Map.Entry<String, String> e : now.entrySet()) {
            String key = e.getKey();
            if ("menu".equals(key) || "carried".equals(key) || !e.getValue().equals(lastState.get(key))) {
                out(e.getValue());
            }
        }
        lastState.clear();
        lastState.putAll(now);
        packetsSinceSnapshot = 0;
    }

    static int menuType(AbstractContainerMenu menu) {
        if (menu instanceof InventoryMenu) {
            return -1;
        }
        if (menu instanceof HorseInventoryMenu) {
            return -2;
        }
        if (menu.getClass().getSimpleName().contains("Nautilus")) {
            return -3;
        }
        try {
            return BuiltInRegistries.MENU.getId(menu.getType());
        } catch (UnsupportedOperationException e) {
            return -99;
        }
    }

    /** item count patch; decoded enchantments in wire order (WireOrderMap). */
    static String stack(ItemStack s) {
        if (s.isEmpty()) {
            return "0 0 -";
        }
        RegistryAccess access = Minecraft.getInstance().getConnection().registryAccess();
        ByteBuf raw = Unpooled.buffer();
        try {
            RegistryFriendlyByteBuf buf = new RegistryFriendlyByteBuf(raw, access);
            WireOrderMap.wireOrder(() -> {
                DataComponentPatch.STREAM_CODEC.encode(buf, s.getComponentsPatch());
                return null;
            });
            byte[] bytes = new byte[raw.readableBytes()];
            raw.getBytes(raw.readerIndex(), bytes);
            String patch = bytes.length == 2 && bytes[0] == 0 && bytes[1] == 0 ? "-" : hex(bytes);
            return BuiltInRegistries.ITEM.getId(s.getItem()) + " " + s.getCount() + " " + patch;
        } finally {
            raw.release();
        }
    }

    private static String stackNamed(ItemStack s) {
        String text = stack(s);
        return s.isEmpty() ? text : text + "  # " + BuiltInRegistries.ITEM.getKey(s.getItem()).getPath();
    }

    // ---------------------------------------------------------------- steps

    /** Runs the next step of the list when its wait has elapsed; true when it ran. */
    private boolean runDue(Minecraft mc, List<JsonObject> list, boolean isPrep) {
        int index = isPrep ? prepIndex : stepIndex;
        JsonObject step = list.get(index);
        int wait = step.has("wait") ? step.get("wait").getAsInt() : DEFAULT_WAIT;
        if (sinceStep < wait) {
            return false;
        }
        String op = step.get("do").getAsString();
        boolean presses = Set.of("click", "outside", "drag", "at", "widget").contains(op);
        if (presses && System.currentTimeMillis() - lastPressMillis < PRESS_SPACING_MS) {
            return false;
        }
        if (!isPrep && trace != null) {
            out("#@ step " + (index + 1) + " " + step);
        }
        execute(mc, step, isPrep);
        return true;
    }

    private void execute(Minecraft mc, JsonObject step, boolean isPrep) {
        String op = step.get("do").getAsString();
        LocalPlayer player = mc.player;
        switch (op) {
            case "wait" -> {
            }
            case "server" -> {
                JsonObject fields = new JsonObject();
                fields.addProperty("cmd", step.get("cmd").getAsString());
                Control.event("server", fields);
            }
            case "click" -> {
                double[] c = slotCenter(mc, step.get("slot").getAsInt());
                press(mc, c[0], c[1], button(step), mods(step));
            }
            case "double" -> {
                double[] c = slotCenter(mc, step.get("slot").getAsInt());
                moveTo(mc, c[0], c[1]);
                int mods = mods(step);
                buttonEvent(mc, InputConstants.MOUSE_BUTTON_LEFT, mods, true);
                buttonEvent(mc, InputConstants.MOUSE_BUTTON_LEFT, mods, false);
                buttonEvent(mc, InputConstants.MOUSE_BUTTON_LEFT, mods, true);
                buttonEvent(mc, InputConstants.MOUSE_BUTTON_LEFT, mods, false);
                lastPressMillis = System.currentTimeMillis();
            }
            case "outside" -> {
                AbstractContainerScreen<?> screen = containerScreen(mc);
                int left = Recorder.Reflect.getInt(screen, AbstractContainerScreen.class, "leftPos");
                int top = Recorder.Reflect.getInt(screen, AbstractContainerScreen.class, "topPos");
                press(mc, left - 20.5, top + 40.5, button(step), mods(step));
            }
            case "drag" -> {
                JsonArray slots = step.getAsJsonArray("slots");
                int button = button(step);
                double[] first = slotCenter(mc, slots.get(0).getAsInt());
                moveTo(mc, first[0], first[1]);
                buttonEvent(mc, button, 0, true);
                moveTo(mc, first[0] + 1.0, first[1]);
                for (int i = 1; i < slots.size(); i++) {
                    double[] c = slotCenter(mc, slots.get(i).getAsInt());
                    moveTo(mc, c[0], c[1]);
                }
                buttonEvent(mc, button, 0, false);
                lastPressMillis = System.currentTimeMillis();
            }
            case "hover" -> {
                double[] c = slotCenter(mc, step.get("slot").getAsInt());
                moveTo(mc, c[0], c[1]);
            }
            case "at" -> {
                AbstractContainerScreen<?> screen = containerScreen(mc);
                int left = Recorder.Reflect.getInt(screen, AbstractContainerScreen.class, "leftPos");
                int top = Recorder.Reflect.getInt(screen, AbstractContainerScreen.class, "topPos");
                press(mc, left + step.get("x").getAsDouble(), top + step.get("y").getAsDouble(), button(step),
                    mods(step));
            }
            case "widget" -> {
                AbstractWidget widget = findWidget(mc, step.get("cls").getAsString(),
                    step.has("index") ? step.get("index").getAsInt() : 0);
                press(mc, widget.getX() + widget.getWidth() / 2.0 + 0.25,
                    widget.getY() + widget.getHeight() / 2.0 + 0.25, button(step), 0);
            }
            case "key" -> key(mc, step);
            case "type" -> {
                String text = step.get("text").getAsString();
                text.codePoints().forEach(cp -> {
                    synthetic = true;
                    try {
                        mc.keyboardHandler.charTyped(mc.getWindow().handle(), new CharacterEvent(cp));
                    } finally {
                        synthetic = false;
                    }
                });
            }
            case "escape" -> {
                KeyEvent event = new KeyEvent(41, 27, 0);
                synthetic = true;
                try {
                    mc.keyboardHandler.keyPress(mc.getWindow().handle(), 1, event);
                    mc.keyboardHandler.keyPress(mc.getWindow().handle(), 0, event);
                } finally {
                    synthetic = false;
                }
            }
            case "use_block" -> {
                int[] p = ints(step.getAsJsonArray("pos"));
                Direction face = Direction.byName(step.has("face") ? step.get("face").getAsString() : "up");
                BlockPos pos = new BlockPos(p[0], p[1], p[2]);
                Vec3 hit = Vec3.atCenterOf(pos).add(face.getStepX() * 0.5, face.getStepY() * 0.5,
                    face.getStepZ() * 0.5);
                mc.hitResult = new BlockHitResult(hit, face, pos, false);
                startUseItem(mc, "use_block " + p[0] + " " + p[1] + " " + p[2] + " " + face.getName(), isPrep);
            }
            case "use_entity" -> {
                String type = step.get("type").getAsString();
                AABB box = player.getBoundingBox().inflate(6.0);
                Entity target = null;
                double best = Double.MAX_VALUE;
                for (Entity entity : mc.level.getEntities(player, box)) {
                    String key = BuiltInRegistries.ENTITY_TYPE.getKey(entity.getType()).getPath();
                    double d = entity.distanceToSqr(player);
                    if (key.equals(type) && d < best) {
                        best = d;
                        target = entity;
                    }
                }
                if (target == null) {
                    throw new IllegalStateException("no " + type + " near the player");
                }
                mc.hitResult = new EntityHitResult(target, target.position().add(0.0, target.getBbHeight() / 2.0, 0.0));
                startUseItem(mc, "use_entity " + type + " id=" + target.getId(), isPrep);
            }
            case "use_item" -> {
                mc.hitResult = BlockHitResult.miss(player.getEyePosition(), Direction.UP, player.blockPosition());
                startUseItem(mc, "use_item", isPrep);
            }
            case "inject" -> inject(mc, step);
            case "set", "fill" -> setBlocks(mc, step, op);
            case "expect" -> writeProbes(mc.level, step.has("note") ? step.get("note").getAsString() : "light");
            default -> throw new IllegalArgumentException("unknown step " + op);
        }
    }

    /**
     * Opens a menu no vanilla block or entity opens (generic_9x1, _9x2, _9x4, _9x5): builds the
     * open_screen and container_set_content a server would send, encodes them with the client's own
     * PLAY codec and hands them to the ClientPacketListener on the main thread, so they take the
     * normal client path and are written as packet lines. The server never opened that menu: it
     * keeps its InventoryMenu (container id 0) and ignores the container_click and container_close
     * the client sends for this id (ServerGamePacketListenerImpl.handleContainerClick compares the
     * container id first), so everything after the injection is the client's own prediction.
     */
    private void inject(Minecraft mc, JsonObject step) {
        String menuName = step.get("menu").getAsString();
        MenuType<?> type = BuiltInRegistries.MENU.getValue(Identifier.withDefaultNamespace(menuName));
        if (type == null) {
            throw new IllegalArgumentException("unknown menu type " + menuName);
        }
        int containerId = step.get("id").getAsInt();
        out("#@ client inject " + menuName + " " + containerId
            + " (open_screen and container_set_content built by the recorder, not sent by the server)");
        ClientPacketListener listener = mc.getConnection();
        Channel channel = channel(mc);
        handleInjected(channel, listener, new ClientboundOpenScreenPacket(containerId, type,
            Component.literal(step.has("title") ? step.get("title").getAsString() : menuName)));
        AbstractContainerMenu menu = mc.player.containerMenu;
        if (menu.containerId != containerId) {
            throw new IllegalStateException("injected " + menuName + " did not open");
        }
        JsonObject contents = step.has("items") ? step.getAsJsonObject("items") : new JsonObject();
        List<ItemStack> items = new ArrayList<>();
        for (int i = 0; i < menu.slots.size(); i++) {
            Slot slot = menu.slots.get(i);
            if (slot.container == mc.player.getInventory()) {
                items.add(slot.getItem().copy());
            } else if (contents.has(Integer.toString(i))) {
                String[] spec = contents.get(Integer.toString(i)).getAsString().split(" ");
                Item item = BuiltInRegistries.ITEM.getValue(Identifier.withDefaultNamespace(spec[0]));
                items.add(new ItemStack(item, spec.length > 1 ? Integer.parseInt(spec[1]) : 1));
            } else {
                items.add(ItemStack.EMPTY);
            }
        }
        // AbstractContainerMenu.sendAllDataToRemote after ServerPlayer.initMenu: the first state id is 1
        handleInjected(channel, listener, new ClientboundContainerSetContentPacket(containerId, 1, items,
            ItemStack.EMPTY));
    }

    private static void handleInjected(Channel channel, ClientPacketListener listener,
        Packet<ClientGamePacketListener> packet) {
        byte[] bytes = WireOrderMap.wireOrder(() -> encode(channel, "decoder", packet));
        if (bytes == null) {
            throw new IllegalStateException("could not encode " + packet.type().id());
        }
        DECODED.put(packet, bytes);
        packet.handle(listener);
    }

    private void startUseItem(Minecraft mc, String what, boolean isPrep) {
        if (!isPrep && trace != null) {
            out("#@ client " + what + " (Minecraft.startUseItem, not an inventory action)");
        }
        boolean old = clientOp;
        clientOp = true;
        try {
            Method m = Minecraft.class.getDeclaredMethod("startUseItem");
            m.setAccessible(true);
            m.invoke(mc);
        } catch (ReflectiveOperationException e) {
            throw new IllegalStateException(e);
        } finally {
            clientOp = old;
        }
    }

    private void setBlocks(Minecraft mc, JsonObject step, String op) {
        BlockState state;
        try {
            state = BlockStateParser.parseForBlock(BuiltInRegistries.BLOCK, step.get("block").getAsString(), false)
                .blockState();
        } catch (com.mojang.brigadier.exceptions.CommandSyntaxException e) {
            throw new IllegalArgumentException(e);
        }
        int[] a = ints(step.getAsJsonArray("pos"));
        int[] b = step.has("to") ? ints(step.getAsJsonArray("to")) : a;
        int id = Block.getId(state);
        if ("set".equals(op)) {
            out("set " + a[0] + " " + a[1] + " " + a[2] + " " + id + "  # " + Recorder.BlockStateName.of(state));
        } else {
            out("fill " + a[0] + " " + a[1] + " " + a[2] + " " + b[0] + " " + b[1] + " " + b[2] + " " + id + "  # "
                + Recorder.BlockStateName.of(state));
        }
        // The client applies a server block_update the same way (ClientPacketListener.handleBlockUpdate).
        for (int y = a[1]; y <= b[1]; y++) {
            for (int z = a[2]; z <= b[2]; z++) {
                for (int x = a[0]; x <= b[0]; x++) {
                    mc.level.setServerVerifiedBlockState(new BlockPos(x, y, z), state, 19);
                }
            }
        }
        lightDirty = true;
    }

    private void key(Minecraft mc, JsonObject step) {
        String keyName = step.get("key").getAsString();
        KeyMapping mapping;
        String action = null;
        boolean clientKey = false;
        var options = mc.options;
        if (keyName.startsWith("hotbar")) {
            int n = Integer.parseInt(keyName.substring(6));
            mapping = options.keyHotbarSlots[n - 1];
            action = "hotbar " + (n - 1);
        } else {
            switch (keyName) {
                case "swapOffhand" -> {
                    mapping = options.keySwapOffhand;
                    action = "swap_offhand";
                }
                case "drop" -> {
                    mapping = options.keyDrop;
                    action = step.has("ctrl") && step.get("ctrl").getAsBoolean() ? "drop 1" : "drop 0";
                }
                case "use" -> {
                    mapping = options.keyUse;
                    action = "up".equals(press(step)) ? "release" : "use";
                }
                case "pickItem" -> {
                    // pick_item_from_block/entity: written from the packet (implicit action)
                    mapping = options.keyPickItem;
                }
                case "sneak" -> {
                    // held for the interact's usingSecondaryAction (a mount's inventory); a screen that
                    // opens releases it (Minecraft.setScreen: KeyMapping.releaseAll)
                    mapping = options.keyShift;
                    if (trace != null) {
                        out("#@ client sneak " + press(step));
                    }
                }
                case "inventory" -> {
                    // opening the screen sends nothing itself; what the creative screen sends when it
                    // opens (set_creative_mode_slot) becomes implicit creative actions
                    mapping = options.keyInventory;
                    if (trace != null) {
                        out("#@ client inventory key (opens the inventory screen)");
                    }
                }
                default -> throw new IllegalArgumentException("unknown key " + keyName);
            }
        }
        InputConstants.Key key = (InputConstants.Key) Recorder.Reflect.get(mapping, KeyMapping.class, "key");
        String press = press(step);
        boolean inWorld = mc.gui.screen() == null;
        if (inWorld) {
            // handled by Minecraft.handleKeybinds later in this tick
            pendingKeyAction = action;
            pendingKeyClientOp = clientKey;
            ctrlDown = step.has("ctrl") && step.get("ctrl").getAsBoolean();
        }
        if (key.getType() == InputConstants.Type.MOUSE) {
            // what MouseHandler.onButton does for a bound mouse button with no screen open
            if (!inWorld) {
                throw new IllegalStateException("mouse-bound key " + keyName + " with a screen open");
            }
            if (!"up".equals(press)) {
                KeyMapping.set(key, true);
                KeyMapping.click(key);
            }
            if (!"down".equals(press)) {
                KeyMapping.set(key, false);
            }
            return;
        }
        KeyEvent event = new KeyEvent(key.getValue(), 0, mods(step));
        synthetic = true;
        try {
            if (!"up".equals(press)) {
                mc.keyboardHandler.keyPress(mc.getWindow().handle(), 1, event);
            }
            if (!"down".equals(press)) {
                mc.keyboardHandler.keyPress(mc.getWindow().handle(), 0, event);
            }
        } finally {
            synthetic = false;
        }
    }

    private static String press(JsonObject step) {
        return step.has("press") ? step.get("press").getAsString() : "both";
    }

    private static int button(JsonObject step) {
        String b = step.has("button") ? step.get("button").getAsString() : "left";
        return switch (b) {
            case "left" -> InputConstants.MOUSE_BUTTON_LEFT;
            case "right" -> InputConstants.MOUSE_BUTTON_RIGHT;
            case "middle" -> InputConstants.MOUSE_BUTTON_MIDDLE;
            default -> throw new IllegalArgumentException("button " + b);
        };
    }

    private static int mods(JsonObject step) {
        int mods = 0;
        if (step.has("shift") && step.get("shift").getAsBoolean()) {
            mods |= 0x0001;
        }
        if (step.has("ctrl") && step.get("ctrl").getAsBoolean()) {
            mods |= 0x0040;
        }
        return mods;
    }

    private static AbstractContainerScreen<?> containerScreen(Minecraft mc) {
        if (mc.gui.screen() instanceof AbstractContainerScreen<?> screen) {
            return screen;
        }
        throw new IllegalStateException("no container screen open (" + mc.gui.screen() + ")");
    }

    private static double[] slotCenter(Minecraft mc, int slotIndex) {
        AbstractContainerScreen<?> screen = containerScreen(mc);
        Slot slot = screen.getMenu().slots.get(slotIndex);
        int left = Recorder.Reflect.getInt(screen, AbstractContainerScreen.class, "leftPos");
        int top = Recorder.Reflect.getInt(screen, AbstractContainerScreen.class, "topPos");
        return new double[] {left + slot.x + 8.25, top + slot.y + 8.25};
    }

    private static int imageWidth(Screen screen) {
        if (screen instanceof AbstractContainerScreen<?>) {
            return Recorder.Reflect.getInt(screen, AbstractContainerScreen.class, "imageWidth");
        }
        return 0;
    }

    private static int imageHeight(Screen screen) {
        if (screen instanceof AbstractContainerScreen<?>) {
            return Recorder.Reflect.getInt(screen, AbstractContainerScreen.class, "imageHeight");
        }
        return 0;
    }

    private static AbstractWidget findWidget(Minecraft mc, String cls, int index) {
        Screen screen = mc.gui.screen();
        if (screen == null) {
            throw new IllegalStateException("no screen open");
        }
        int seen = 0;
        for (GuiEventListener child : screen.children()) {
            if (child instanceof AbstractWidget widget && child.getClass().getName().contains(cls)) {
                if (seen++ == index) {
                    return widget;
                }
            }
        }
        throw new IllegalStateException("no widget " + cls + "#" + index + " on " + screen.getClass().getName());
    }

    private void press(Minecraft mc, double gx, double gy, int button, int mods) {
        moveTo(mc, gx, gy);
        buttonEvent(mc, button, mods, true);
        buttonEvent(mc, button, mods, false);
        lastPressMillis = System.currentTimeMillis();
    }

    /** MouseHandler.onMove to GUI coordinates, then handleAccumulatedMovement (mouseMoved/mouseDragged). */
    private static void moveTo(Minecraft mc, double gx, double gy) {
        Window window = mc.getWindow();
        double x = gx * window.getScreenWidth() / window.getGuiScaledWidth();
        double y = gy * window.getScreenHeight() / window.getGuiScaledHeight();
        synthetic = true;
        try {
            mc.mouseHandler.onMove(window.handle(), x, y, 0.0, 0.0);
            mc.mouseHandler.handleAccumulatedMovement();
        } finally {
            synthetic = false;
        }
    }

    private static void buttonEvent(Minecraft mc, int button, int mods, boolean press) {
        synthetic = true;
        try {
            mc.mouseHandler.onButton(mc.getWindow().handle(), new MouseButtonInfo(button, mods), press ? 1 : 0);
        } finally {
            synthetic = false;
        }
    }

    // ---------------------------------------------------------------- helpers

    @SuppressWarnings("unchecked")
    private static int lightQueueSize(ClientLevel level) {
        Deque<Runnable> queue = (Deque<Runnable>) Recorder.Reflect.get(level, ClientLevel.class, "lightUpdateQueue");
        return queue.size();
    }

    private static Channel channel(Minecraft mc) {
        return (Channel) Recorder.Reflect.get(mc.getConnection().getConnection(), net.minecraft.network.Connection.class,
            "channel");
    }

    /** Frame bytes (VarInt id + body) of a packet, with the PLAY codec of the named pipeline handler. */
    @SuppressWarnings({"unchecked", "rawtypes"})
    private static byte[] encode(Channel channel, String handlerName, Packet<?> packet) {
        if (channel == null) {
            return null;
        }
        Object handler = channel.pipeline().get(handlerName);
        ProtocolInfo info;
        if (handler instanceof PacketEncoder<?> encoder) {
            info = (ProtocolInfo) Recorder.Reflect.get(encoder, PacketEncoder.class, "protocolInfo");
        } else if (handler instanceof PacketDecoder<?> decoder) {
            info = (ProtocolInfo) Recorder.Reflect.get(decoder, PacketDecoder.class, "protocolInfo");
        } else {
            return null;
        }
        ByteBuf buffer = Unpooled.buffer();
        try {
            info.codec().encode(buffer, packet);
            byte[] bytes = new byte[buffer.readableBytes()];
            buffer.getBytes(buffer.readerIndex(), bytes);
            return bytes;
        } finally {
            buffer.release();
        }
    }

    static String hex(byte[] bytes) {
        StringBuilder s = new StringBuilder(bytes.length * 2);
        for (byte b : bytes) {
            s.append(Character.forDigit((b >> 4) & 0xF, 16));
            s.append(Character.forDigit(b & 0xF, 16));
        }
        return s.toString();
    }

    /** The rename operand: UTF-8 hex, or "-" for the empty name. */
    public static String utf8Hex(String text) {
        return text.isEmpty() ? "-" : hex(text.getBytes(StandardCharsets.UTF_8));
    }

    @SuppressWarnings("unused")
    private static InteractionHand unusedHand() {
        return InteractionHand.MAIN_HAND;
    }
}
