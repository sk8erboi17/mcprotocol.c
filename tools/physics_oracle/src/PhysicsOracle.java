import com.mojang.brigadier.exceptions.CommandSyntaxException;
import io.netty.buffer.ByteBuf;
import io.netty.buffer.Unpooled;
import java.io.IOException;
import java.io.PrintStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.UUID;
import java.util.stream.Stream;
import net.minecraft.SharedConstants;
import net.minecraft.commands.Commands;
import net.minecraft.commands.arguments.blocks.BlockStateParser;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Holder;
import net.minecraft.core.LayeredRegistryAccess;
import net.minecraft.core.RegistryAccess;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.core.registries.Registries;
import net.minecraft.network.ProtocolInfo;
import net.minecraft.network.RegistryFriendlyByteBuf;
import net.minecraft.network.VarInt;
import net.minecraft.network.protocol.Packet;
import net.minecraft.network.protocol.game.ClientGamePacketListener;
import net.minecraft.network.protocol.game.ClientboundAddEntityPacket;
import net.minecraft.network.protocol.game.ClientboundContainerSetSlotPacket;
import net.minecraft.network.protocol.game.ClientboundSetEntityDataPacket;
import net.minecraft.network.protocol.game.GameProtocols;
import net.minecraft.network.syncher.SynchedEntityData;
import net.minecraft.resources.Identifier;
import net.minecraft.server.Bootstrap;
import net.minecraft.server.RegistryLayer;
import net.minecraft.server.WorldLoader;
import net.minecraft.server.packs.repository.PackRepository;
import net.minecraft.server.packs.repository.ServerPacksSource;
import net.minecraft.server.permissions.LevelBasedPermissionSet;
import net.minecraft.util.Util;
import net.minecraft.world.effect.MobEffect;
import net.minecraft.world.effect.MobEffectInstance;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.entity.EntitySpawnReason;
import net.minecraft.world.entity.EntitySpawnRequest;
import net.minecraft.world.entity.EntityType;
import net.minecraft.world.entity.ai.attributes.Attribute;
import net.minecraft.world.entity.ai.attributes.AttributeInstance;
import net.minecraft.world.entity.player.Abilities;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.level.GameType;
import net.minecraft.world.level.WorldDataConfiguration;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.dimension.BuiltinDimensionTypes;
import net.minecraft.world.level.dimension.DimensionType;
import net.minecraft.world.phys.Vec3;

/**
 * O1 physics oracle: runs Mojang's own Player/LivingEntity/Entity code on a
 * minimal client-side Level and writes trace format v1 (source o1).
 *
 * Usage: PhysicsOracle <scenario_dir> <output_dir> [scenario ...]
 *
 * Per scenario: a fresh OracleLevel (overworld dimension type) and
 * OraclePlayer; the setup is applied in the order it is written to the trace
 * (blocks, border, gamemode, abilities, attributes, effects, start), then
 * the o1 extension packets (server lines before tick 1), then for each tick
 * the input is applied and the player ticks as ClientLevel.tickNonPassenger
 * does (commonTick, then tick). The state after each tick is recorded.
 */
public final class PhysicsOracle {
    static final int PROTOCOL = 777;
    /** Entity ids given to entities added by 'entity' directives, in order. */
    static final int FIRST_EXTRA_ENTITY_ID = 100;

    private final RegistryAccess.Frozen registryAccess;
    private final Holder<DimensionType> overworld;
    private final ProtocolInfo<ClientGamePacketListener> clientbound;

    private PhysicsOracle(final RegistryAccess.Frozen registryAccess) {
        this.registryAccess = registryAccess;
        this.overworld = registryAccess.lookupOrThrow(Registries.DIMENSION_TYPE).getOrThrow(BuiltinDimensionTypes.OVERWORLD);
        this.clientbound = GameProtocols.CLIENTBOUND_TEMPLATE.bind(RegistryFriendlyByteBuf.decorator(registryAccess));
    }

    public static void main(final String[] args) throws Exception {
        // Bootstrap replaces System.out with a logger; keep the real stream for progress lines.
        PrintStream console = System.err;
        if (args.length < 2) {
            console.println("usage: PhysicsOracle <scenario_dir> <output_dir> [scenario ...]");
            System.exit(2);
        }
        Path scenarioDir = Path.of(args[0]);
        Path outputDir = Path.of(args[1]);
        List<Path> files = new ArrayList<>();
        if (args.length > 2) {
            for (int i = 2; i < args.length; i++) {
                files.add(scenarioDir.resolve(args[i] + ".scn"));
            }
        } else {
            try (Stream<Path> listing = Files.list(scenarioDir)) {
                listing.filter(p -> p.getFileName().toString().endsWith(".scn")).sorted().forEach(files::add);
            }
        }
        List<Scenario> scenarios = new ArrayList<>();
        for (Path file : files) {
            scenarios.add(Scenario.parse(file));
        }

        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        PhysicsOracle oracle = new PhysicsOracle(loadRegistries());
        if (Block.BLOCK_STATE_REGISTRY.size() != 35723) {
            throw new IllegalStateException("expected the 26.3 block state registry (35723 states), got " + Block.BLOCK_STATE_REGISTRY.size());
        }
        Files.createDirectories(outputDir);
        int failures = 0;
        for (Scenario scenario : scenarios) {
            try {
                String trace = oracle.run(scenario);
                Files.writeString(outputDir.resolve(scenario.name + ".trace"), trace, StandardCharsets.US_ASCII);
                console.println("wrote " + scenario.name + " (" + scenario.ticks + " ticks)");
            } catch (RuntimeException e) {
                failures++;
                console.println("FAIL " + scenario.name + ": " + e);
                e.printStackTrace(console);
            }
        }
        console.flush();
        System.exit(failures == 0 ? 0 : 1);
    }

    /** Loads the vanilla data pack the way a dedicated server does (registries, tags, components). */
    private static RegistryAccess.Frozen loadRegistries() throws Exception {
        PackRepository packs = ServerPacksSource.createVanillaTrustedRepository();
        WorldLoader.PackConfig packConfig = new WorldLoader.PackConfig(packs, WorldDataConfiguration.DEFAULT, false, true);
        WorldLoader.InitConfig init = new WorldLoader.InitConfig(packConfig, Commands.CommandSelection.DEDICATED, LevelBasedPermissionSet.OWNER);
        LayeredRegistryAccess<RegistryLayer> layers = Util.<LayeredRegistryAccess<RegistryLayer>>blockUntilDone(
            executor -> WorldLoader.load(
                init,
                context -> new WorldLoader.DataLoadOutput<>(Boolean.TRUE, context.datapackDimensions()),
                (resources, managers, registries, cookie) -> registries,
                Util.backgroundExecutor(),
                executor
            )
        ).get();
        return layers.compositeAccess();
    }

    private String run(final Scenario scenario) {
        if (scenario.minY != -64 || scenario.height != 384) {
            throw new IllegalArgumentException("only the overworld dimension type (world -64 384) is supported");
        }
        OracleLevel level = new OracleLevel(this.registryAccess, this.overworld);
        DimensionType dimension = this.overworld.value();
        if (dimension.minY() != scenario.minY || dimension.height() != scenario.height) {
            throw new IllegalStateException("overworld dimension type is not -64 384");
        }
        OraclePlayer player = new OraclePlayer(level);
        Trace trace = new Trace();
        trace.line("mcphys 1");
        trace.line("scenario " + scenario.name);
        trace.line("source o1");
        trace.line("protocol " + PROTOCOL);
        trace.line("world " + scenario.minY + " " + scenario.height);

        // Blocks, in file order.
        for (Scenario.Directive d : scenario.directives) {
            if (d.kind == Scenario.Kind.FILL) {
                int[] c = ints(d.args, 6);
                BlockState state = blockState(d.args[6]);
                for (int y = Math.min(c[1], c[4]); y <= Math.max(c[1], c[4]); y++) {
                    for (int z = Math.min(c[2], c[5]); z <= Math.max(c[2], c[5]); z++) {
                        for (int x = Math.min(c[0], c[3]); x <= Math.max(c[0], c[3]); x++) {
                            level.putBlock(new BlockPos(x, y, z), state);
                        }
                    }
                }
                trace.line("fill " + c[0] + " " + c[1] + " " + c[2] + " " + c[3] + " " + c[4] + " " + c[5] + " " + Block.getId(state));
            } else if (d.kind == Scenario.Kind.BLOCK) {
                int[] c = ints(d.args, 3);
                BlockState state = blockState(d.args[3]);
                level.putBlock(new BlockPos(c[0], c[1], c[2]), state);
                trace.line("block " + c[0] + " " + c[1] + " " + c[2] + " " + Block.getId(state));
            }
        }
        // ClientPacketListener.handleInitializeBorder without lerp: setCenter, then setSize.
        for (Scenario.Directive d : only(scenario, Scenario.Kind.BORDER)) {
            double centerX = Double.parseDouble(d.args[0]);
            double centerZ = Double.parseDouble(d.args[1]);
            double size = Double.parseDouble(d.args[2]);
            level.getWorldBorder().setCenter(centerX, centerZ);
            level.getWorldBorder().setSize(size);
            trace.line("border " + Trace.d(centerX) + " " + Trace.d(centerZ) + " " + Trace.d(size));
        }
        // MultiPlayerGameMode.setLocalMode -> GameType.updatePlayerAbilities.
        GameType gameType = GameType.SURVIVAL;
        for (Scenario.Directive d : only(scenario, Scenario.Kind.GAMEMODE)) {
            gameType = GameType.byName(d.args[0], null);
            if (gameType == null) {
                throw new IllegalArgumentException("unknown game mode " + d.args[0]);
            }
        }
        player.setGameType(gameType);
        gameType.updatePlayerAbilities(player.getAbilities());
        trace.line("gamemode " + gameType.getId());
        // ClientPacketListener.handlePlayerAbilities; when the scenario gives no abilities, the
        // abilities the game mode produced are sent back unchanged so the trace states them.
        Abilities abilities = player.getAbilities();
        int flags = abilityFlags(abilities);
        float flySpeed = abilities.getFlyingSpeed();
        float walkSpeed = abilities.getWalkingSpeed();
        for (Scenario.Directive d : only(scenario, Scenario.Kind.ABILITIES)) {
            flags = Integer.decode(d.args[0]);
            flySpeed = Float.parseFloat(d.args[1]);
            walkSpeed = Float.parseFloat(d.args[2]);
        }
        abilities.flying = (flags & 0x02) != 0;
        abilities.instabuild = (flags & 0x08) != 0;
        abilities.invulnerable = (flags & 0x01) != 0;
        abilities.mayfly = (flags & 0x04) != 0;
        abilities.setFlyingSpeed(flySpeed);
        abilities.setWalkingSpeed(walkSpeed);
        trace.line(String.format(Locale.ROOT, "abilities 0x%02x %s %s", flags, Trace.f(flySpeed), Trace.f(walkSpeed)));
        // AttributeInstance.setBaseValue.
        for (Scenario.Directive d : only(scenario, Scenario.Kind.ATTRIBUTE)) {
            Identifier id = Identifier.parse(d.args[0]);
            Holder<Attribute> attribute = BuiltInRegistries.ATTRIBUTE.get(id)
                .orElseThrow(() -> new IllegalArgumentException("unknown attribute " + id));
            AttributeInstance instance = player.getAttribute(attribute);
            if (instance == null) {
                throw new IllegalArgumentException("player has no attribute " + id);
            }
            double base = Double.parseDouble(d.args[1]);
            instance.setBaseValue(base);
            trace.line("attribute " + id + " " + Trace.d(base));
        }
        // ClientPacketListener.handleUpdateMobEffect: forceAddEffect, ambient false, visible and icon true.
        // On a client level this adds no attribute modifiers (LivingEntity.onEffectAdded is server only).
        for (Scenario.Directive d : only(scenario, Scenario.Kind.EFFECT)) {
            Identifier id = Identifier.parse(d.args[0]);
            Holder<MobEffect> effect = BuiltInRegistries.MOB_EFFECT.get(id)
                .orElseThrow(() -> new IllegalArgumentException("unknown effect " + id));
            int amplifier = Integer.parseInt(d.args[1]);
            int duration = Integer.parseInt(d.args[2]);
            player.forceAddEffect(new MobEffectInstance(effect, duration, amplifier, false, true, true, null), null);
            trace.line("effect " + id + " " + amplifier + " " + duration);
        }
        // mc_local_player_reset: Entity.snapTo, then the motion, then onGround.
        player.snapTo(scenario.startX, scenario.startY, scenario.startZ, scenario.startYaw, scenario.startPitch);
        player.setDeltaMovement(scenario.startMx, scenario.startMy, scenario.startMz);
        player.setOnGround(scenario.startOnGround);
        trace.line("start " + Trace.d(scenario.startX) + " " + Trace.d(scenario.startY) + " " + Trace.d(scenario.startZ) + " "
            + Trace.d(scenario.startMx) + " " + Trace.d(scenario.startMy) + " " + Trace.d(scenario.startMz) + " "
            + Trace.f(scenario.startYaw) + " " + Trace.f(scenario.startPitch) + " " + (scenario.startOnGround ? 1 : 0));

        // o1 extension: clientbound packets before tick 1, applied as ClientPacketListener does.
        int nextEntityId = FIRST_EXTRA_ENTITY_ID;
        for (Scenario.Directive d : scenario.directives) {
            Packet<ClientGamePacketListener> packet;
            switch (d.kind) {
                case EQUIP -> {
                    int slot = inventoryMenuSlot(d.args[0]);
                    Identifier id = Identifier.parse(d.args[1]);
                    Holder<Item> item = BuiltInRegistries.ITEM.get(id).orElseThrow(() -> new IllegalArgumentException("unknown item " + id));
                    packet = new ClientboundContainerSetSlotPacket(0, 0, slot, new ItemStack(item));
                }
                case FALL_FLYING -> {
                    byte sharedFlags = (byte)(OraclePlayer.sharedFlags(player) | 0x80);
                    packet = new ClientboundSetEntityDataPacket(player.getId(),
                        List.of(SynchedEntityData.DataValue.create(OraclePlayer.sharedFlagsAccessor(), sharedFlags)));
                }
                case ENTITY -> {
                    Identifier id = Identifier.parse(d.args[0]);
                    EntityType<?> type = BuiltInRegistries.ENTITY_TYPE.getOptional(id)
                        .orElseThrow(() -> new IllegalArgumentException("unknown entity type " + id));
                    int entityId = nextEntityId++;
                    UUID uuid = new UUID(0x6d63706879730000L, entityId);
                    float yaw = Float.parseFloat(d.args[4]);
                    packet = new ClientboundAddEntityPacket(entityId, uuid, Double.parseDouble(d.args[1]), Double.parseDouble(d.args[2]),
                        Double.parseDouble(d.args[3]), 0.0F, yaw, type, 0, Vec3.ZERO, yaw);
                }
                default -> {
                    continue;
                }
            }
            this.sendToClient(packet, level, player, trace);
        }

        for (int tick = 1; tick <= scenario.ticks; tick++) {
            Scenario.Input input = scenario.inputAt(tick);
            trace.line("tick " + tick + " move " + Trace.f(input.xxa) + " " + Trace.f(input.zza) + " " + (input.jump ? 1 : 0) + " "
                + (input.sprint ? 1 : 0) + " " + (input.shift ? 1 : 0) + " " + Trace.f(input.yaw) + " " + Trace.f(input.pitch));
            OraclePlayer.applyInput(player, input);
            // ClientLevel.tickNonPassenger.
            player.commonTick();
            player.tick();
            trace.state(tick, player);
        }
        trace.line("end");
        return trace.toString();
    }

    /** Encodes a packet with the 26.3 PLAY clientbound codec, decodes it back and applies the decoded copy. */
    @SuppressWarnings("unchecked")
    private void sendToClient(final Packet<ClientGamePacketListener> packet, final OracleLevel level, final OraclePlayer player,
        final Trace trace) {
        ByteBuf buffer = Unpooled.buffer();
        this.clientbound.codec().encode(buffer, packet);
        byte[] bytes = new byte[buffer.readableBytes()];
        buffer.getBytes(buffer.readerIndex(), bytes);
        Packet<? super ClientGamePacketListener> decoded = this.clientbound.codec().decode(Unpooled.wrappedBuffer(bytes));
        ByteBuf header = Unpooled.wrappedBuffer(bytes);
        int packetId = VarInt.read(header);
        byte[] payload = new byte[header.readableBytes()];
        header.readBytes(payload);
        trace.line("server 1 " + packetId + " " + Trace.hex(payload));
        if (decoded instanceof ClientboundContainerSetSlotPacket p) {
            if (p.getContainerId() != 0) {
                throw new IllegalStateException("only the player inventory menu is supported");
            }
            player.inventoryMenu.setItem(p.getSlot(), p.getStateId(), p.getItem());
        } else if (decoded instanceof ClientboundSetEntityDataPacket p) {
            if (p.id() != player.getId()) {
                throw new IllegalStateException("set_entity_data must address the player");
            }
            player.getEntityData().assignValues(p.packedItems());
        } else if (decoded instanceof ClientboundAddEntityPacket p) {
            Entity entity = p.getType().create(level, new EntitySpawnRequest(EntitySpawnReason.LOAD, true));
            if (entity == null) {
                throw new IllegalStateException("cannot create " + p.getType());
            }
            entity.recreateFromPacket(p);
            level.addEntity(entity);
        } else {
            throw new IllegalStateException("unsupported packet " + decoded);
        }
    }

    /** InventoryMenu slot of an armor piece (container_set_slot with container id 0). */
    private static int inventoryMenuSlot(final String slot) {
        return switch (slot) {
            case "head" -> 5;
            case "chest" -> 6;
            case "legs" -> 7;
            case "feet" -> 8;
            default -> throw new IllegalArgumentException("unknown equipment slot " + slot);
        };
    }

    private static int abilityFlags(final Abilities abilities) {
        return (abilities.invulnerable ? 0x01 : 0) | (abilities.flying ? 0x02 : 0) | (abilities.mayfly ? 0x04 : 0)
            | (abilities.instabuild ? 0x08 : 0);
    }

    private static List<Scenario.Directive> only(final Scenario scenario, final Scenario.Kind kind) {
        List<Scenario.Directive> result = new ArrayList<>();
        for (Scenario.Directive d : scenario.directives) {
            if (d.kind == kind) {
                result.add(d);
            }
        }
        return result;
    }

    private static int[] ints(final String[] args, final int count) {
        int[] result = new int[count];
        for (int i = 0; i < count; i++) {
            result[i] = Integer.parseInt(args[i]);
        }
        return result;
    }

    private static BlockState blockState(final String text) {
        try {
            return BlockStateParser.parseForBlock(BuiltInRegistries.BLOCK, text, false).blockState();
        } catch (CommandSyntaxException e) {
            throw new IllegalArgumentException("bad block state " + text + ": " + e.getMessage(), e);
        }
    }
}
