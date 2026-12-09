package mcprotocol.physrec;

import com.google.gson.JsonObject;
import com.mojang.blaze3d.platform.InputConstants;
import io.netty.buffer.ByteBuf;
import io.netty.buffer.Unpooled;
import io.netty.channel.Channel;
import java.io.IOException;
import java.lang.reflect.Field;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Collections;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import net.minecraft.client.KeyMapping;
import net.minecraft.client.Minecraft;
import net.minecraft.client.Options;
import net.minecraft.client.multiplayer.ClientLevel;
import net.minecraft.client.multiplayer.ClientPacketListener;
import net.minecraft.client.multiplayer.prediction.BlockStatePredictionHandler;
import net.minecraft.client.player.LocalPlayer;
import net.minecraft.core.Holder;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.network.Connection;
import net.minecraft.network.PacketEncoder;
import net.minecraft.network.PacketListener;
import net.minecraft.network.ProtocolInfo;
import net.minecraft.network.RegistryFriendlyByteBuf;
import net.minecraft.network.protocol.Packet;
import net.minecraft.network.protocol.PacketFlow;
import net.minecraft.network.protocol.game.ClientGamePacketListener;
import net.minecraft.network.protocol.game.ClientboundContainerSetContentPacket;
import net.minecraft.network.protocol.game.ClientboundForgetLevelChunkPacket;
import net.minecraft.network.protocol.game.GameProtocols;
import net.minecraft.network.protocol.game.ClientboundLevelChunkWithLightPacket;
import net.minecraft.world.effect.MobEffectInstance;
import net.minecraft.world.entity.EntityTypes;
import net.minecraft.world.entity.Pose;
import net.minecraft.world.entity.ai.attributes.Attribute;
import net.minecraft.world.entity.ai.attributes.AttributeInstance;
import net.minecraft.world.entity.ai.attributes.AttributeModifier;
import net.minecraft.world.entity.ai.attributes.AttributeSupplier;
import net.minecraft.world.entity.ai.attributes.DefaultAttributes;
import net.minecraft.world.entity.player.Abilities;
import net.minecraft.world.entity.player.Input;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.inventory.InventoryMenu;
import net.minecraft.world.entity.LivingEntity;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.border.WorldBorder;
import net.minecraft.world.phys.Vec3;

/**
 * Records one scenario as a physics trace (format v1, source o2).
 *
 * All recorder state is touched on the client main thread only, except the
 * decoded-bytes map (netty thread writes, main thread reads).
 *
 * Tick n is one Minecraft.tick() call: the scripted keys and rotation are
 * applied at its HEAD (as key events arriving just before the tick), the
 * player state is read at its TAIL, and every serverbound packet sent from
 * HEAD to TAIL is a "send n" line. Clientbound packets the main thread
 * handles between tick n-1 and tick n (PacketProcessor, before the tick
 * loop) become "server n" lines when physics-relevant; serverbound packets
 * sent while handling them are kept as "#@ between" comments.
 */
public final class Recorder {
    public static final Recorder INSTANCE = new Recorder();

    private enum Phase { IDLE, SETTLING, RUNNING }

    /** Clientbound PLAY packets kept as "server" lines (Mojang packet names). */
    private static final Set<String> SERVER_PACKETS = Set.of(
        "player_position", "player_rotation", "set_entity_motion", "update_attributes",
        "update_mob_effect", "remove_mob_effect", "player_abilities", "game_event",
        "set_entity_data", "explode", "block_update", "section_blocks_update",
        "level_chunk_with_light", "forget_level_chunk", "initialize_border",
        "set_border_center", "set_border_lerp_size", "set_border_size",
        "set_border_warning_delay", "set_border_warning_distance", "add_entity",
        "remove_entities", "move_entity_pos", "move_entity_pos_rot", "move_entity_rot",
        "teleport_entity", "entity_position_sync", "set_passengers", "set_entity_link",
        "respawn", "login", "set_health", "container_set_content", "container_set_slot",
        "set_player_inventory", "set_held_slot", "set_cursor_item", "set_equipment",
        "ticking_state", "ticking_step", "entity_event", "set_camera", "cooldown",
        "block_changed_ack", "add_transient_block", "rotate_head", "move_vehicle",
        "move_minecart_along_track", "player_look_at");

    private static final ThreadLocal<byte[]> DECODING = new ThreadLocal<>();
    private static final Map<Object, byte[]> DECODED = Collections.synchronizedMap(new IdentityHashMap<>());
    private static volatile boolean capturing;

    private volatile Scenario pending;
    private volatile boolean abortRequested;
    private Phase phase = Phase.IDLE;
    private Scenario scenario;
    private int settleTicks;
    private int quietTicks;
    private int tick;
    private boolean inTick;
    private StringBuilder trace;
    private final List<String> pendingLines = new ArrayList<>();
    private final List<String> tickSends = new ArrayList<>();
    private final boolean[] physical = new boolean[Scenario.KEY_COUNT];
    private final Set<Object> seenThisWindow = Collections.newSetFromMap(new IdentityHashMap<>());
    private String lastSettleProblem = "";

    private Recorder() {
    }

    // ---------------------------------------------------------------- control

    String phaseName() {
        return phase.name();
    }

    boolean submit(Scenario s) {
        if (pending != null || phase != Phase.IDLE) {
            return false;
        }
        abortRequested = false;
        pending = s;
        return true;
    }

    void requestAbort() {
        abortRequested = true;
    }

    // ---------------------------------------------------------------- decoder

    /** PacketDecoder.decode HEAD (netty thread): one whole frame, id included. */
    public static void decodeHead(ByteBuf input) {
        if (!capturing && !InvRecorder.wantsBytes()) {
            return;
        }
        byte[] bytes = new byte[input.readableBytes()];
        input.getBytes(input.readerIndex(), bytes);
        DECODING.set(bytes);
    }

    /** PacketDecoder.decode TAIL (netty thread); the inventory/light recorder gets every frame too. */
    public static void decodeTail(Object decoder, List<Object> out) {
        byte[] bytes = DECODING.get();
        DECODING.remove();
        if (bytes != null && !out.isEmpty()) {
            Object packet = out.get(out.size() - 1);
            if (capturing) {
                DECODED.put(packet, bytes);
            }
            InvRecorder.decoded(decoder, packet, bytes);
        }
    }

    // ---------------------------------------------------------------- hooks

    /** Minecraft.tick HEAD. */
    public void onTickHead(Minecraft mc) {
        if (phase == Phase.IDLE && pending != null) {
            scenario = pending;
            pending = null;
            beginSettle(mc);
        }
        if (phase == Phase.IDLE) {
            return;
        }
        if (abortRequested) {
            fail("aborted by driver");
            return;
        }
        LocalPlayer player = mc.player;
        if (player == null || mc.level == null) {
            fail("no player");
            return;
        }
        seenThisWindow.clear();
        if (phase == Phase.SETTLING) {
            releaseAll(mc);
            player.setYRot(scenario.startYaw);
            player.setXRot(scenario.startPitch);
            if (player.getInventory().getSelectedSlot() != scenario.slot) {
                player.getInventory().setSelectedSlot(scenario.slot);
            }
            return;
        }
        tick++;
        Scenario.TickInput input = scenario.ticks.get(tick - 1);
        for (String line : pendingLines) {
            trace.append(line).append('\n');
        }
        pendingLines.clear();
        applyInput(mc, player, input);
        trace.append("tick ").append(tick).append(" keys ").append(input.keyString()).append(' ')
            .append(hex(input.yaw())).append(' ').append(hex(input.pitch())).append('\n');
        if (input.use()) {
            trace.append("#@ use ").append(tick).append(" 1\n");
        }
        tickSends.clear();
        inTick = true;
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
        if (phase == Phase.SETTLING) {
            settleTicks++;
            quietTicks++;
            String problem = settleProblem(mc, player);
            if (problem == null) {
                snapshot(mc, player);
            } else {
                lastSettleProblem = problem;
                if (settleTicks > scenario.maxSettle) {
                    fail("could not reach the canonical start state: " + problem);
                }
            }
            return;
        }
        inTick = false;
        trace.append("state ").append(tick).append(' ').append(stateFields(player)).append('\n');
        for (String line : tickSends) {
            trace.append(line).append('\n');
        }
        tickSends.clear();
        if (scenario.notify.contains(tick)) {
            JsonObject fields = new JsonObject();
            fields.addProperty("n", tick);
            Control.event("tick", fields);
        }
        if (tick == scenario.ticks.size()) {
            finish(mc);
        }
    }

    /** Connection.send HEAD (any thread). */
    public void onSend(Connection connection, Channel channel, Packet<?> packet) {
        if (phase != Phase.RUNNING) {
            return;
        }
        Minecraft mc = Minecraft.getInstance();
        if (!mc.isSameThread()) {
            return;
        }
        byte[] bytes = encode(channel, packet);
        String name = packet.type().id().getPath();
        if (bytes == null) {
            fail("could not encode serverbound " + name);
            return;
        }
        Wire.Frame frame = Wire.split(bytes);
        if (inTick) {
            tickSends.add("send " + tick + " " + frame.id() + " " + frame.payloadHex() + "  # " + name);
        } else {
            pendingLines.add("#@ between " + (tick + 1) + " send " + frame.id() + " " + frame.payloadHex()
                + "  # " + name);
        }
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
        String name = packet.type().id().getPath();
        if (!SERVER_PACKETS.contains(name)) {
            return;
        }
        if (phase == Phase.SETTLING) {
            if (!"set_time".equals(name)) {
                quietTicks = 0;
            }
            return;
        }
        if (inTick) {
            fail("clientbound " + name + " handled inside a tick");
            return;
        }
        String outside = chunkOutsideRegion(packet);
        if (outside != null) {
            // Chunks streamed in or out at the view-distance edge never touch
            // the player; only chunk columns inside the region are recorded.
            pendingLines.add("#@ skipped " + (tick + 1) + " " + name + " " + outside);
            return;
        }
        if (bytes == null) {
            pendingLines.add("#@ unmatched " + (tick + 1) + " " + name);
            return;
        }
        Wire.Frame frame = Wire.split(bytes);
        pendingLines.add("server " + (tick + 1) + " " + frame.id() + " " + frame.payloadHex() + "  # " + name);
    }

    private String chunkOutsideRegion(Packet<?> packet) {
        int cx;
        int cz;
        if (packet instanceof ClientboundLevelChunkWithLightPacket chunk) {
            cx = chunk.x();
            cz = chunk.z();
        } else if (packet instanceof ClientboundForgetLevelChunkPacket forget) {
            cx = forget.pos().x();
            cz = forget.pos().z();
        } else {
            return null;
        }
        int[] r = scenario.region;
        if (cx >= Math.min(r[0], r[3]) >> 4 && cx <= Math.max(r[0], r[3]) >> 4
                && cz >= Math.min(r[2], r[5]) >> 4 && cz <= Math.max(r[2], r[5]) >> 4) {
            return null;
        }
        return "chunk " + cx + " " + cz + " (outside the region)";
    }

    // ---------------------------------------------------------------- phases

    private void beginSettle(Minecraft mc) {
        Options options = mc.options;
        for (Map.Entry<String, String> e : scenario.options.entrySet()) {
            switch (e.getKey()) {
                case "autoJump" -> options.autoJump().set(Boolean.parseBoolean(e.getValue()));
                case "toggleCrouch" -> options.toggleCrouch().set(Boolean.parseBoolean(e.getValue()));
                case "toggleSprint" -> options.toggleSprint().set(Boolean.parseBoolean(e.getValue()));
                case "sprintWindow" -> options.sprintWindow().set(Integer.parseInt(e.getValue()));
                default -> {
                    fail("unknown option " + e.getKey());
                    return;
                }
            }
        }
        phase = Phase.SETTLING;
        settleTicks = 0;
        quietTicks = 0;
        tick = 0;
        inTick = false;
        trace = new StringBuilder(1 << 16);
        pendingLines.clear();
        tickSends.clear();
        DECODED.clear();
        capturing = true;
        lastSettleProblem = "";
    }

    private void snapshot(Minecraft mc, LocalPlayer player) {
        ClientLevel level = mc.level;
        StringBuilder t = trace;
        t.append("mcphys 1\n");
        t.append("# Recorded by tools/physics_recorder (Fabric client mod) on the real 26.3 client.\n");
        t.append("# Lines starting with #@ are recorder annotations the v1 parser ignores.\n");
        for (String comment : scenario.comments) {
            t.append("# ").append(comment).append('\n');
        }
        t.append("scenario ").append(scenario.name).append('\n');
        t.append("source o2\n");
        t.append("protocol 777\n");
        t.append("world ").append(level.getMinY()).append(' ').append(level.getHeight()).append('\n');
        int[] r = scenario.region;
        t.append("#@ region ").append(r[0]).append(' ').append(r[1]).append(' ').append(r[2]).append(' ')
            .append(r[3]).append(' ').append(r[4]).append(' ').append(r[5]).append('\n');
        appendRegion(t, level, r);
        t.append("gamemode ").append(mc.gameMode.getPlayerMode().getId()).append('\n');
        Abilities abilities = player.getAbilities();
        int flags = (abilities.invulnerable ? 1 : 0) | (abilities.flying ? 2 : 0)
            | (abilities.mayfly ? 4 : 0) | (abilities.instabuild ? 8 : 0);
        t.append(String.format(Locale.ROOT, "abilities 0x%02x %s %s%n", flags,
            hex(abilities.getFlyingSpeed()), hex(abilities.getWalkingSpeed())));
        appendAttributes(t, player);
        for (MobEffectInstance effect : player.getActiveEffects()) {
            t.append("effect ").append(effect.getEffect().unwrapKey().orElseThrow().identifier())
                .append(' ').append(effect.getAmplifier()).append(' ').append(effect.getDuration()).append('\n');
        }
        Options options = mc.options;
        t.append("option autoJump ").append(options.autoJump().get()).append('\n');
        t.append("option toggleCrouch ").append(options.toggleCrouch().get()).append('\n');
        t.append("option toggleSprint ").append(options.toggleSprint().get()).append('\n');
        t.append("option sprintWindow ").append(options.sprintWindow().get()).append('\n');
        WorldBorder border = level.getWorldBorder();
        t.append("border ").append(hex(border.getCenterX())).append(' ').append(hex(border.getCenterZ()))
            .append(' ').append(hex(border.getSize())).append('\n');
        t.append("#@ hidden ").append(hiddenState(player)).append('\n');
        t.append("#@ inventory selected=").append(player.getInventory().getSelectedSlot())
            .append(" mainhand=").append(player.getMainHandItem())
            .append(" chest=").append(player.getItemBySlot(net.minecraft.world.entity.EquipmentSlot.CHEST))
            .append(" food=").append(player.getFoodData().getFoodLevel()).append('\n');
        BlockStatePredictionHandler prediction = (BlockStatePredictionHandler) Reflect.get(level,
            ClientLevel.class, "blockStatePredictionHandler");
        t.append("#@ prediction-sequence ").append(prediction.currentSequence()).append('\n');
        String inventory = inventoryContent(mc, player);
        if (inventory == null) {
            fail("could not encode the inventory");
            return;
        }
        t.append("#@ setup-packet ").append(inventory).append("  # container_set_content\n");
        Vec3 motion = player.getDeltaMovement();
        t.append("start ").append(hex(player.getX())).append(' ').append(hex(player.getY())).append(' ')
            .append(hex(player.getZ())).append(' ').append(hex(motion.x)).append(' ').append(hex(motion.y))
            .append(' ').append(hex(motion.z)).append(' ').append(hex(player.getYRot())).append(' ')
            .append(hex(player.getXRot())).append(' ').append(player.onGround() ? 1 : 0).append('\n');
        t.append("#@ start-state ").append(stateFields(player)).append('\n');
        phase = Phase.RUNNING;
        tick = 0;
        JsonObject fields = new JsonObject();
        fields.addProperty("settle_ticks", settleTicks);
        Control.event("settled", fields);
    }

    private void finish(Minecraft mc) {
        trace.append("end\n");
        String text = trace.toString();
        String name = scenario.name;
        String out = scenario.out;
        reset(mc);
        JsonObject fields = new JsonObject();
        fields.addProperty("name", name);
        try {
            Path path = Path.of(out);
            Files.createDirectories(path.toAbsolutePath().getParent());
            Files.writeString(path, text, StandardCharsets.UTF_8);
            fields.addProperty("path", out);
            fields.addProperty("bytes", text.length());
            Control.event("done", fields);
        } catch (IOException e) {
            fields.addProperty("message", "write failed: " + e);
            Control.event("error", fields);
        }
    }

    private void fail(String message) {
        String name = scenario == null ? "" : scenario.name;
        reset(Minecraft.getInstance());
        JsonObject fields = new JsonObject();
        fields.addProperty("name", name);
        fields.addProperty("message", message);
        Control.event("error", fields);
    }

    private void reset(Minecraft mc) {
        capturing = false;
        DECODED.clear();
        phase = Phase.IDLE;
        scenario = null;
        inTick = false;
        trace = null;
        pendingLines.clear();
        tickSends.clear();
        if (mc.player != null) {
            releaseAll(mc);
        }
    }

    // ---------------------------------------------------------------- input

    private static KeyMapping[] mappings(Options o) {
        return new KeyMapping[] {
            o.keyUp, o.keyDown, o.keyLeft, o.keyRight, o.keyJump, o.keyShift, o.keySprint, o.keyUse
        };
    }

    /** Mirrors KeyboardHandler.keyPress / MouseHandler.onButton for one press or release event. */
    private static void keyEvent(KeyMapping mapping, boolean down) {
        InputConstants.Key key = (InputConstants.Key) Reflect.get(mapping, KeyMapping.class, "key");
        KeyMapping.set(key, down);
        if (down) {
            KeyMapping.click(key);
        }
    }

    private void applyInput(Minecraft mc, LocalPlayer player, Scenario.TickInput input) {
        KeyMapping[] maps = mappings(mc.options);
        for (int i = 0; i < Scenario.KEY_COUNT; i++) {
            boolean down = input.keys()[i];
            if (down != physical[i]) {
                physical[i] = down;
                keyEvent(maps[i], down);
            }
        }
        player.setYRot(input.yaw());
        player.setXRot(input.pitch());
    }

    private void releaseAll(Minecraft mc) {
        KeyMapping[] maps = mappings(mc.options);
        for (int i = 0; i < Scenario.KEY_COUNT; i++) {
            physical[i] = false;
            if (maps[i].isDown()) {
                keyEvent(maps[i], false);
            }
        }
        KeyMapping.resetToggleKeys();
        while (mc.options.keyUse.consumeClick()) {
            // drop queued clicks
        }
    }

    // ---------------------------------------------------------------- settle

    /** Returns null when the player is in the canonical start state. */
    private String settleProblem(Minecraft mc, LocalPlayer player) {
        if (settleTicks < scenario.minSettle) {
            return "min settle";
        }
        if (quietTicks < scenario.quiet) {
            return "server packets still arriving";
        }
        if (mc.getConnection() == null || !mc.getConnection().hasClientLoaded()) {
            return "client not loaded";
        }
        int[] r = scenario.region;
        for (int cx = r[0] >> 4; cx <= r[3] >> 4; cx++) {
            for (int cz = r[2] >> 4; cz <= r[5] >> 4; cz++) {
                if (!mc.level.getChunkSource().hasChunk(cx, cz)) {
                    return "chunk " + cx + "," + cz + " not loaded";
                }
            }
        }
        Vec3 motion = player.getDeltaMovement();
        if (scenario.requireOnGround && !player.onGround()) {
            return "not on ground";
        }
        if (motion.x != 0.0 || motion.z != 0.0 || (!player.onGround() && motion.y != 0.0)) {
            return "still moving " + motion;
        }
        if (player.isSprinting() || player.isCrouching() || player.isSwimming() || player.isFallFlying()
            || player.isInWater() || player.isInLava() || player.isUsingItem()) {
            return "transient flags set";
        }
        if (player.getPose() != Pose.STANDING) {
            return "pose " + player.getPose();
        }
        if (player.fallDistance != 0.0) {
            return "fall distance " + player.fallDistance;
        }
        if (player.horizontalCollision || player.minorHorizontalCollision) {
            return "horizontal collision";
        }
        Object lastSentInput = Reflect.get(player, LocalPlayer.class, "lastSentInput");
        boolean canonical = Reflect.getInt(player, LocalPlayer.class, "positionReminder") == 0
            && Reflect.getDouble(player, LocalPlayer.class, "xLast") == player.getX()
            && Reflect.getDouble(player, LocalPlayer.class, "yLast") == player.getY()
            && Reflect.getDouble(player, LocalPlayer.class, "zLast") == player.getZ()
            && Reflect.getFloat(player, LocalPlayer.class, "yRotLast") == player.getYRot()
            && Reflect.getFloat(player, LocalPlayer.class, "xRotLast") == player.getXRot()
            && Reflect.getBoolean(player, LocalPlayer.class, "lastOnGround") == player.onGround()
            && !Reflect.getBoolean(player, LocalPlayer.class, "lastHorizontalCollision")
            && !Reflect.getBoolean(player, LocalPlayer.class, "wasSprinting")
            && Input.EMPTY.equals(lastSentInput)
            && Input.EMPTY.equals(player.input.keyPresses)
            && Reflect.getInt(player, LocalPlayer.class, "sprintTriggerTime") == 0
            && Reflect.getInt(player, LocalPlayer.class, "autoJumpTime") == 0
            && Reflect.getInt(player, Player.class, "jumpTriggerTime") == 0
            && Reflect.getInt(player, LivingEntity.class, "noJumpDelay") == 0;
        if (!canonical) {
            return "hidden state not canonical: " + hiddenState(player);
        }
        return null;
    }

    private static String hiddenState(LocalPlayer p) {
        return "positionReminder=" + Reflect.getInt(p, LocalPlayer.class, "positionReminder")
            + " xLast=" + hex(Reflect.getDouble(p, LocalPlayer.class, "xLast"))
            + " yLast=" + hex(Reflect.getDouble(p, LocalPlayer.class, "yLast"))
            + " zLast=" + hex(Reflect.getDouble(p, LocalPlayer.class, "zLast"))
            + " yRotLast=" + hex(Reflect.getFloat(p, LocalPlayer.class, "yRotLast"))
            + " xRotLast=" + hex(Reflect.getFloat(p, LocalPlayer.class, "xRotLast"))
            + " lastOnGround=" + Reflect.getBoolean(p, LocalPlayer.class, "lastOnGround")
            + " lastHorizontalCollision=" + Reflect.getBoolean(p, LocalPlayer.class, "lastHorizontalCollision")
            + " wasSprinting=" + Reflect.getBoolean(p, LocalPlayer.class, "wasSprinting")
            + " lastSentInput=" + Reflect.get(p, LocalPlayer.class, "lastSentInput")
            + " sprintTriggerTime=" + Reflect.getInt(p, LocalPlayer.class, "sprintTriggerTime")
            + " autoJumpTime=" + Reflect.getInt(p, LocalPlayer.class, "autoJumpTime")
            + " jumpTriggerTime=" + Reflect.getInt(p, Player.class, "jumpTriggerTime")
            + " noJumpDelay=" + Reflect.getInt(p, LivingEntity.class, "noJumpDelay")
            + " wasTouchingWater=" + Reflect.getBoolean(p, Entity.class, "wasTouchingWater")
            + " wasEyeInWater=" + Reflect.getBoolean(p, Entity.class, "wasEyeInWater")
            + " food=" + p.getFoodData().getFoodLevel();
    }

    // ---------------------------------------------------------------- output

    private static String stateFields(LocalPlayer p) {
        Vec3 m = p.getDeltaMovement();
        int flags = 0;
        if (p.onGround()) flags |= 1;
        if (p.horizontalCollision) flags |= 1 << 1;
        if (p.verticalCollision) flags |= 1 << 2;
        if (p.minorHorizontalCollision) flags |= 1 << 3;
        if (p.isSprinting()) flags |= 1 << 4;
        if (p.isCrouching()) flags |= 1 << 5;
        if (p.isSwimming()) flags |= 1 << 6;
        if (p.isFallFlying()) flags |= 1 << 7;
        if (p.isInWater()) flags |= 1 << 8;
        if (p.isInLava()) flags |= 1 << 9;
        if (p.isUnderWater()) flags |= 1 << 10;
        if (p.getAbilities().flying) flags |= 1 << 11;
        return hex(p.getX()) + ' ' + hex(p.getY()) + ' ' + hex(p.getZ()) + ' ' + hex(m.x) + ' ' + hex(m.y)
            + ' ' + hex(m.z) + ' ' + hex(p.getYRot()) + ' ' + hex(p.getXRot()) + ' ' + hex(p.fallDistance)
            + ' ' + p.getPose().ordinal() + ' ' + Integer.toHexString(flags);
    }

    private static void appendAttributes(StringBuilder t, LocalPlayer player) {
        AttributeSupplier defaults = DefaultAttributes.getSupplier(EntityTypes.PLAYER);
        BuiltInRegistries.ATTRIBUTE.listElements().forEach(holder -> {
            AttributeInstance instance = player.getAttribute(holder);
            if (instance == null) {
                return;
            }
            String id = holder.key().identifier().toString();
            double base = instance.getBaseValue();
            Double standard = defaults.hasAttribute(holder) ? defaults.getBaseValue(holder) : null;
            if (standard == null || Double.doubleToRawLongBits(standard) != Double.doubleToRawLongBits(base)) {
                t.append("attribute ").append(id).append(' ').append(hex(base)).append('\n');
            }
            for (AttributeModifier modifier : instance.getModifiers()) {
                t.append("#@ modifier ").append(id).append(' ').append(modifier.id()).append(' ')
                    .append(hex(modifier.amount())).append(' ').append(modifier.operation().getSerializedName())
                    .append('\n');
            }
        });
    }

    /** Non-air blocks of the region as fill/block lines (greedy box merge, x then z then y). */
    private static void appendRegion(StringBuilder t, ClientLevel level, int[] r) {
        appendRegion(t, level, r, "block", true);
    }

    /** Same, with the keyword used for single blocks ("block" in mcphys/mcinv, "set" in mclight). */
    static void appendRegion(StringBuilder t, ClientLevel level, int[] r, String single, boolean countLine) {
        int x0 = r[0], y0 = Math.max(r[1], level.getMinY()), z0 = r[2];
        int x1 = r[3], y1 = Math.min(r[4], level.getMaxY()), z1 = r[5];
        int sx = x1 - x0 + 1, sy = y1 - y0 + 1, sz = z1 - z0 + 1;
        int[] ids = new int[sx * sy * sz];
        net.minecraft.core.BlockPos.MutableBlockPos pos = new net.minecraft.core.BlockPos.MutableBlockPos();
        for (int y = 0; y < sy; y++) {
            for (int z = 0; z < sz; z++) {
                for (int x = 0; x < sx; x++) {
                    BlockState state = level.getBlockState(pos.set(x0 + x, y0 + y, z0 + z));
                    ids[(y * sz + z) * sx + x] = state.isAir() ? 0 : Block.getId(state);
                }
            }
        }
        boolean[] done = new boolean[ids.length];
        int lines = 0;
        for (int y = 0; y < sy; y++) {
            for (int z = 0; z < sz; z++) {
                for (int x = 0; x < sx; x++) {
                    int index = (y * sz + z) * sx + x;
                    int id = ids[index];
                    if (id == 0 || done[index]) {
                        continue;
                    }
                    int ex = x;
                    while (ex + 1 < sx && same(ids, done, id, ((y * sz + z) * sx) + ex + 1)) {
                        ex++;
                    }
                    int ez = z;
                    while (ez + 1 < sz && rowSame(ids, done, id, sx, sz, y, ez + 1, x, ex)) {
                        ez++;
                    }
                    int ey = y;
                    while (ey + 1 < sy && layerSame(ids, done, id, sx, sz, ey + 1, z, ez, x, ex)) {
                        ey++;
                    }
                    for (int yy = y; yy <= ey; yy++) {
                        for (int zz = z; zz <= ez; zz++) {
                            for (int xx = x; xx <= ex; xx++) {
                                done[(yy * sz + zz) * sx + xx] = true;
                            }
                        }
                    }
                    if (x == ex && y == ey && z == ez) {
                        t.append(single).append(' ').append(x0 + x).append(' ').append(y0 + y).append(' ').append(z0 + z)
                            .append(' ').append(id);
                    } else {
                        t.append("fill ").append(x0 + x).append(' ').append(y0 + y).append(' ').append(z0 + z)
                            .append(' ').append(x0 + ex).append(' ').append(y0 + ey).append(' ').append(z0 + ez)
                            .append(' ').append(id);
                    }
                    t.append("  # ").append(BlockStateName.of(Block.stateById(id))).append('\n');
                    lines++;
                }
            }
        }
        if (countLine) {
            t.append("#@ region-lines ").append(lines).append('\n');
        }
    }

    private static boolean same(int[] ids, boolean[] done, int id, int index) {
        return ids[index] == id && !done[index];
    }

    private static boolean rowSame(int[] ids, boolean[] done, int id, int sx, int sz, int y, int z, int x, int ex) {
        for (int xx = x; xx <= ex; xx++) {
            if (!same(ids, done, id, (y * sz + z) * sx + xx)) {
                return false;
            }
        }
        return true;
    }

    private static boolean layerSame(int[] ids, boolean[] done, int id, int sx, int sz, int y, int z, int ez,
        int x, int ex) {
        for (int zz = z; zz <= ez; zz++) {
            if (!rowSame(ids, done, id, sx, sz, y, zz, x, ex)) {
                return false;
            }
        }
        return true;
    }

    // ---------------------------------------------------------------- wire

    @SuppressWarnings({"unchecked", "rawtypes"})
    /** The player's inventory menu as the server's container_set_content: "<id> <hex>". */
    private static String inventoryContent(Minecraft mc, LocalPlayer player) {
        ClientPacketListener connection = mc.getConnection();
        if (connection == null) {
            return null;
        }
        InventoryMenu menu = player.inventoryMenu;
        Packet<ClientGamePacketListener> packet = new ClientboundContainerSetContentPacket(menu.containerId,
            menu.getStateId(), menu.getItems(), menu.getCarried());
        ProtocolInfo<ClientGamePacketListener> info = GameProtocols.CLIENTBOUND_TEMPLATE.bind(
            RegistryFriendlyByteBuf.decorator(connection.registryAccess()));
        ByteBuf buffer = Unpooled.buffer();
        try {
            info.codec().encode(buffer, packet);
            byte[] bytes = new byte[buffer.readableBytes()];
            buffer.getBytes(buffer.readerIndex(), bytes);
            Wire.Frame frame = Wire.split(bytes);
            return frame.id() + " " + frame.payloadHex();
        } finally {
            buffer.release();
        }
    }

    private static byte[] encode(Channel channel, Packet<?> packet) {
        if (channel == null) {
            return null;
        }
        Object handler = channel.pipeline().get("encoder");
        if (!(handler instanceof PacketEncoder<?> encoder)) {
            return null;
        }
        ProtocolInfo info = (ProtocolInfo) Reflect.get(encoder, PacketEncoder.class, "protocolInfo");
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

    static String hex(double value) {
        return String.format(Locale.ROOT, "%016x", Double.doubleToRawLongBits(value));
    }

    static String hex(float value) {
        return String.format(Locale.ROOT, "%08x", Float.floatToRawIntBits(value));
    }

    /** Field access by real (unobfuscated) name. */
    static final class Reflect {
        private static final Map<String, Field> FIELDS = new java.util.concurrent.ConcurrentHashMap<>();

        private Reflect() {
        }

        static Field field(Class<?> owner, String name) {
            return FIELDS.computeIfAbsent(owner.getName() + "#" + name, k -> {
                try {
                    Field f = owner.getDeclaredField(name);
                    f.setAccessible(true);
                    return f;
                } catch (NoSuchFieldException e) {
                    throw new IllegalStateException("missing field " + k, e);
                }
            });
        }

        static Object get(Object target, Class<?> owner, String name) {
            try {
                return field(owner, name).get(target);
            } catch (IllegalAccessException e) {
                throw new IllegalStateException(e);
            }
        }

        static int getInt(Object target, Class<?> owner, String name) {
            return (Integer) get(target, owner, name);
        }

        static double getDouble(Object target, Class<?> owner, String name) {
            return (Double) get(target, owner, name);
        }

        static float getFloat(Object target, Class<?> owner, String name) {
            return (Float) get(target, owner, name);
        }

        static boolean getBoolean(Object target, Class<?> owner, String name) {
            return (Boolean) get(target, owner, name);
        }
    }

    /** Short "minecraft:oak_stairs[facing=east,...]" form for trace comments. */
    static final class BlockStateName {
        private BlockStateName() {
        }

        static String of(BlockState state) {
            return state.toString().replace("Block{", "").replace("}", "").replace(' ', '_');
        }
    }

    @SuppressWarnings("unused")
    private static Holder<Attribute> unused() {
        return null;
    }
}
