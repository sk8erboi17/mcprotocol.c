/*
 * O1 oracle of riding (MEDIUM VEHICLE, protocol 777, Minecraft 26.3). Runs
 * Mojang's 26.3 classes (AbstractBoat and its subclasses, Entity.rideTick,
 * Entity.positionRider, Entity.startRiding / stopRiding) on the client-side
 * Level of tools/physics_oracle (OracleLevel) in the order a ClientLevel ticks
 * a vehicle and its rider (tickNonPassenger: commonTick + tick of the vehicle,
 * then tickPassenger: commonTick + rideTick of the rider) and writes
 * tests/fixtures/world/vehicle.trace:
 *
 *   head <id> <yHeadRot bits> <xRot bits>   a living vehicle's head yaw (yHeadRot and yHeadRotO) and pitch
 *   ftick V ... P ...                  like tick, for a player on foot: the vehicle ticks, then the player
 *   attach <type id> <name> <height bits> <count> <x y z bits>...
 *                                  EntityAttachment.PASSENGER points of every entity type
 *   case <name>
 *   fill <x1 y1 z1 x2 y2 z2> <block state id>
 *   vehicle <type id> <id> <x y z bits> <yRot bits>
 *   other <type id> <id> <x y z bits> <yRot bits>     a second entity, never ticked
 *   player <x y z bits> <yRot xRot bits>              the local player (entity id 1)
 *   mount <vehicle id> <count> <ids...>               a set_passengers packet
 *   look <yRot xRot bits>          the camera rotation applied before the next tick (Entity.turn)
 *   keys <left right up down>      the movement keys held from the next tick on
 *   tick V <x y z> <dx dy dz> <yRot> <onGround> <status> <paddleL paddleR>
 *        P <x y z> <dx dy dz> <yRot> <xRot> <onGround> <yBodyRot> <yHeadRot>
 *   remove <id>                    a remove_entities packet (the vehicle)
 *   ptick <x y z> <dx dy dz> <yRot> <xRot> <onGround>   a tick of the player on its own
 *   end
 *
 * The rider is tools/physics_oracle's OraclePlayer: a Player that is the local
 * player of the level (isLocalPlayer), so the vehicle it controls is locally
 * authoritative. The LocalPlayer part of the tick is applied by hand as
 * LocalPlayer.rideTick does: after rideTick the held keys go to
 * AbstractBoat.setInput when the player controls the boat. `status` is the
 * ordinal of AbstractBoat.Status (-1 for a vehicle that is not a boat), read
 * through reflection; the paddle flags are what ServerboundPaddleBoatPacket
 * carries (AbstractBoat.getPaddleState).
 *
 * Usage: VehicleOracle <output.trace>
 */

import java.lang.reflect.Field;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;
import net.minecraft.SharedConstants;
import net.minecraft.commands.Commands;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Holder;
import net.minecraft.core.LayeredRegistryAccess;
import net.minecraft.core.RegistryAccess;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.core.registries.Registries;
import net.minecraft.resources.Identifier;
import net.minecraft.server.Bootstrap;
import net.minecraft.server.RegistryLayer;
import net.minecraft.server.WorldLoader;
import net.minecraft.server.packs.repository.PackRepository;
import net.minecraft.server.packs.repository.ServerPacksSource;
import net.minecraft.server.permissions.LevelBasedPermissionSet;
import net.minecraft.util.Util;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.entity.LivingEntity;
import net.minecraft.world.entity.EntityAttachment;
import net.minecraft.world.entity.EntityAttachments;
import net.minecraft.world.entity.EntitySpawnReason;
import net.minecraft.world.entity.EntityType;
import net.minecraft.world.entity.vehicle.boat.AbstractBoat;
import net.minecraft.world.level.WorldDataConfiguration;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.Blocks;
import net.minecraft.world.level.block.LiquidBlock;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.dimension.BuiltinDimensionTypes;
import net.minecraft.world.level.dimension.DimensionType;
import net.minecraft.world.phys.Vec3;

public final class VehicleOracle {
    private static final int VEHICLE_ID = 5;
    private static final int OTHER_ID = 6;

    private final RegistryAccess.Frozen registries;
    private final Holder<DimensionType> dimension;
    private final StringBuilder out = new StringBuilder();
    private final Field statusField;
    private OracleLevel level;
    private Entity vehicle;
    private OraclePlayer player;
    private boolean left, right, up, down;
    private int cases;
    private int ticks;

    private VehicleOracle(final RegistryAccess.Frozen registries, final Holder<DimensionType> dimension) throws Exception {
        this.registries = registries;
        this.dimension = dimension;
        this.statusField = AbstractBoat.class.getDeclaredField("status");
        this.statusField.setAccessible(true);
    }

    private static String d(final double value) {
        return String.format("%016x", Double.doubleToRawLongBits(value));
    }

    private static String f(final float value) {
        return String.format("%08x", Float.floatToRawIntBits(value));
    }

    private static String v(final Vec3 vec) {
        return d(vec.x) + " " + d(vec.y) + " " + d(vec.z);
    }

    private EntityType<?> type(final String name) {
        return BuiltInRegistries.ENTITY_TYPE.getValue(Identifier.withDefaultNamespace(name));
    }

    private void begin(final String name) {
        this.level = new OracleLevel(this.registries, this.dimension);
        this.vehicle = null;
        this.player = null;
        this.left = this.right = this.up = this.down = false;
        out.append("case ").append(name).append('\n');
    }

    private void fill(final int x1, final int y1, final int z1, final int x2, final int y2, final int z2, final BlockState state) {
        for (int x = x1; x <= x2; x++) {
            for (int y = y1; y <= y2; y++) {
                for (int z = z1; z <= z2; z++) {
                    this.level.putBlock(new BlockPos(x, y, z), state);
                }
            }
        }
        out.append("fill ").append(x1).append(' ').append(y1).append(' ').append(z1).append(' ').append(x2).append(' ')
            .append(y2).append(' ').append(z2).append(' ').append(Block.getId(state)).append('\n');
    }

    private void floor(final BlockState state) {
        this.fill(-24, 63, -24, 24, 63, 24, state);
    }

    private Entity spawn(final String word, final String name, final int id, final double x, final double y, final double z, final float yRot) {
        Entity entity = this.type(name).create(this.level, EntitySpawnReason.LOAD);
        entity.setId(id);
        // ClientPacketListener.handleAddEntity: recreateFromPacket (syncPacketPositionCodec, snapTo)
        entity.snapTo(x, y, z, yRot, 0.0F);
        entity.setOldPosAndRot();
        this.level.addEntity(entity);
        out.append(word).append(' ').append(BuiltInRegistries.ENTITY_TYPE.getId(entity.getType())).append(' ').append(id).append(' ')
            .append(d(x)).append(' ').append(d(y)).append(' ').append(d(z)).append(' ').append(f(yRot)).append('\n');
        if (entity instanceof LivingEntity living) {
            // LivingEntity.recreateFromPacket: the head yaw of the packet, and a pitch of its own
            float headYRot = yRot - 28.0F;
            float xRot = 6.0F;
            living.yBodyRot = living.yHeadRot = headYRot;
            living.yBodyRotO = living.yHeadRotO = headYRot;
            living.setXRot(xRot);
            living.xRotO = xRot;
            out.append("head ").append(id).append(' ').append(f(headYRot)).append(' ').append(f(xRot)).append('\n');
        }
        return entity;
    }

    private void vehicle(final String name, final double x, final double y, final double z, final float yRot) {
        this.vehicle = this.spawn("vehicle", name, VEHICLE_ID, x, y, z, yRot);
    }

    private Entity other(final String name, final double x, final double y, final double z, final float yRot) {
        return this.spawn("other", name, OTHER_ID, x, y, z, yRot);
    }

    private void player(final double x, final double y, final double z, final float yRot, final float xRot) {
        this.player = new OraclePlayer(this.level);
        this.player.setPos(x, y, z);
        this.player.setYRot(yRot);
        this.player.setXRot(xRot);
        this.player.setOldPosAndRot();
        this.player.getRandom().setSeed(12345L);
        this.level.addEntity(this.player);
        out.append("player ").append(d(x)).append(' ').append(d(y)).append(' ').append(d(z)).append(' ').append(f(yRot)).append(' ')
            .append(f(xRot)).append('\n');
    }

    /** ClientPacketListener.handleSetEntityPassengersPacket */
    private void mount(final Entity target, final Entity... passengers) {
        boolean wasPlayerMounted = target.hasIndirectPassenger(this.player);
        target.ejectPassengers();
        out.append("mount ").append(target.getId()).append(' ').append(passengers.length);
        for (Entity passenger : passengers) {
            out.append(' ').append(passenger.getId());
            passenger.startRiding(target, true, false);
            if (passenger == this.player && !wasPlayerMounted && target instanceof AbstractBoat) {
                this.player.yRotO = target.getYRot();
                this.player.setYRot(target.getYRot());
                this.player.setYHeadRot(target.getYRot());
            }
        }
        out.append('\n');
    }

    /** Entity.turn as an absolute camera rotation: the rotation, then Entity.onPassengerTurned of the vehicle */
    private void look(final float yRot, final float xRot) {
        this.player.setYRot(yRot);
        this.player.setXRot(xRot);
        if (this.player.getVehicle() != null) {
            this.player.getVehicle().onPassengerTurned(this.player);
        }
        out.append("look ").append(f(yRot)).append(' ').append(f(xRot)).append('\n');
    }

    private void keys(final boolean left, final boolean right, final boolean up, final boolean down) {
        this.left = left;
        this.right = right;
        this.up = up;
        this.down = down;
        out.append("keys ").append(left ? 1 : 0).append(' ').append(right ? 1 : 0).append(' ').append(up ? 1 : 0).append(' ')
            .append(down ? 1 : 0).append('\n');
    }

    private int status() throws Exception {
        if (!(this.vehicle instanceof AbstractBoat)) {
            return -1;
        }
        Object status = this.statusField.get(this.vehicle);
        return status == null ? -1 : ((Enum<?>)status).ordinal();
    }

    /** ClientLevel.tickNonPassenger(vehicle), tickPassenger(vehicle, player), then the tail of LocalPlayer.rideTick */
    private void run(final int count) throws Exception {
        for (int i = 0; i < count; i++) {
            this.vehicle.commonTick();
            this.vehicle.tick();
            if (this.player.getVehicle() == this.vehicle) {
                this.player.commonTick();
                this.player.rideTick();
                if (this.player.getControlledVehicle() instanceof AbstractBoat boat) {
                    boat.setInput(this.left, this.right, this.up, this.down);
                }
            }
            boolean paddleLeft = this.vehicle instanceof AbstractBoat boat && boat.getPaddleState(0);
            boolean paddleRight = this.vehicle instanceof AbstractBoat boat2 && boat2.getPaddleState(1);
            out.append("tick V ").append(v(this.vehicle.position())).append(' ').append(v(this.vehicle.getDeltaMovement())).append(' ')
                .append(f(this.vehicle.getYRot())).append(' ').append(this.vehicle.onGround() ? 1 : 0).append(' ').append(this.status())
                .append(' ').append(paddleLeft ? 1 : 0).append(' ').append(paddleRight ? 1 : 0)
                .append(" P ").append(v(this.player.position())).append(' ').append(v(this.player.getDeltaMovement())).append(' ')
                .append(f(this.player.getYRot())).append(' ').append(f(this.player.getXRot())).append(' ')
                .append(this.player.onGround() ? 1 : 0).append(' ').append(f(this.player.yBodyRot)).append(' ')
                .append(f(this.player.getYHeadRot())).append('\n');
            this.ticks++;
        }
    }

    /** ClientLevel.tickNonPassenger of the vehicle, then of the player on foot beside it */
    private void runOnFoot(final int count) throws Exception {
        for (int i = 0; i < count; i++) {
            this.vehicle.commonTick();
            this.vehicle.tick();
            this.player.commonTick();
            this.player.tick();
            out.append("ftick V ").append(v(this.vehicle.position())).append(' ').append(v(this.vehicle.getDeltaMovement())).append(' ')
                .append(f(this.vehicle.getYRot())).append(' ').append(this.vehicle.onGround() ? 1 : 0).append(' ').append(this.status())
                .append(" 0 0")
                .append(" P ").append(v(this.player.position())).append(' ').append(v(this.player.getDeltaMovement())).append(' ')
                .append(f(this.player.getYRot())).append(' ').append(f(this.player.getXRot())).append(' ')
                .append(this.player.onGround() ? 1 : 0).append(' ').append(f(this.player.yBodyRot)).append(' ')
                .append(f(this.player.getYHeadRot())).append('\n');
            this.ticks++;
        }
    }

    /** ClientLevel.removeEntity of the vehicle: Entity.setRemoved makes every passenger stop riding */
    private void remove() {
        out.append("remove ").append(this.vehicle.getId()).append('\n');
        this.vehicle.setRemoved(Entity.RemovalReason.DISCARDED);
    }

    private void playerTicks(final int count) {
        for (int i = 0; i < count; i++) {
            this.player.commonTick();
            this.player.tick();
            out.append("ptick ").append(v(this.player.position())).append(' ').append(v(this.player.getDeltaMovement())).append(' ')
                .append(f(this.player.getYRot())).append(' ').append(f(this.player.getXRot())).append(' ')
                .append(this.player.onGround() ? 1 : 0).append('\n');
            this.ticks++;
        }
    }

    private void end() {
        out.append("end\n");
        this.cases++;
    }

    private void attachments() {
        for (EntityType<?> type : BuiltInRegistries.ENTITY_TYPE) {
            EntityAttachments attachments = type.getDimensions().attachments();
            int count = 0;
            StringBuilder points = new StringBuilder();
            // EntityAttachments.getClamped clamps the index: the list ends where get() returns null
            for (int i = 0; i < 16; i++) {
                Vec3 point = attachments.getNullable(EntityAttachment.PASSENGER, i, 0.0F);
                if (point == null) {
                    break;
                }
                points.append(' ').append(v(point));
                count++;
            }
            out.append("attach ").append(BuiltInRegistries.ENTITY_TYPE.getId(type)).append(' ')
                .append(BuiltInRegistries.ENTITY_TYPE.getKey(type).getPath()).append(' ').append(f(type.getDimensions().height())).append(' ')
                .append(count).append(points).append('\n');
        }
    }

    /** a boat with the player aboard, dropped from `y` onto `floor` and driven by a key script */
    private void drive(final String name, final String boat, final BlockState floor, final double y, final float yRot,
        final Object... script) throws Exception {
        this.begin(name);
        this.floor(floor);
        this.vehicle(boat, 0.5, y, 0.5, yRot);
        this.player(3.5, 64.0, 3.5, 33.0F, 10.0F);
        this.mount(this.vehicle, this.player);
        this.script(script);
        this.end();
    }

    /** a script is a list of "lrud" key strings and tick counts */
    private void script(final Object... script) throws Exception {
        for (Object step : script) {
            if (step instanceof String keys) {
                this.keys(keys.indexOf('l') >= 0, keys.indexOf('r') >= 0, keys.indexOf('u') >= 0, keys.indexOf('d') >= 0);
            } else {
                this.run((Integer)step);
            }
        }
    }

    private void pool(final int depth) {
        // a stone basin holding `depth` layers of still water with the surface at y 64
        this.fill(-24, 63 - depth, -24, 24, 63 - depth, 24, Blocks.STONE.defaultBlockState());
        this.fill(-24, 64 - depth, -24, 24, 63, 24, Blocks.WATER.defaultBlockState());
    }

    private void boats() throws Exception {
        BlockState stone = Blocks.STONE.defaultBlockState();
        this.drive("boat_fall_land", "oak_boat", stone, 70.0, 0.0F, "", 45);
        this.drive("boat_land_drive", "oak_boat", stone, 64.0, 0.0F, "", 3, "u", 25, "l", 12, "ru", 12, "d", 10, "lr", 6, "", 12);
        this.drive("boat_land_yaw", "birch_boat", stone, 64.0, 137.5F, "u", 20, "lu", 30, "r", 30, "", 10);
        this.drive("boat_ice", "oak_boat", Blocks.ICE.defaultBlockState(), 64.0, -45.0F, "u", 40, "l", 20, "", 20);
        this.drive("boat_blue_ice", "spruce_boat", Blocks.BLUE_ICE.defaultBlockState(), 64.0, 90.0F, "u", 40, "ru", 25, "d", 15);
        this.drive("boat_slime", "oak_boat", Blocks.SLIME_BLOCK.defaultBlockState(), 68.0, 0.0F, "", 40, "u", 20);
        this.drive("boat_honey", "oak_boat", Blocks.HONEY_BLOCK.defaultBlockState(), 66.0, 0.0F, "", 25, "u", 25);
        this.drive("boat_soul_sand", "oak_boat", Blocks.SOUL_SAND.defaultBlockState(), 66.0, 0.0F, "", 25, "u", 25);
        this.drive("raft_land", "bamboo_raft", stone, 65.0, 20.0F, "", 15, "u", 20, "l", 10);
        this.drive("chest_boat_land", "oak_chest_boat", stone, 65.0, -160.0F, "", 15, "u", 20, "r", 10);
        this.drive("chest_raft_land", "bamboo_chest_raft", stone, 65.0, 75.0F, "", 15, "lu", 20);

        // water: dropped from above (IN_AIR -> IN_WATER snaps to the surface), then driven
        this.begin("boat_water_drop");
        this.pool(3);
        this.vehicle("oak_boat", 0.5, 66.0, 0.5, 0.0F);
        this.player(3.5, 64.0, 3.5, 0.0F, 0.0F);
        this.mount(this.vehicle, this.player);
        this.script("", 30, "u", 40, "l", 15, "ru", 20, "d", 10, "", 20);
        this.end();

        this.begin("boat_water_shallow");
        this.pool(1);
        this.vehicle("dark_oak_boat", 0.5, 64.2, 0.5, 200.0F);
        this.player(3.5, 64.0, 3.5, 0.0F, 0.0F);
        this.mount(this.vehicle, this.player);
        this.script("", 20, "u", 30, "r", 20);
        this.end();

        // spawned below the surface: UNDER_WATER (buoyancy 0.01, friction 0.45)
        this.begin("boat_under_water");
        this.pool(6);
        this.vehicle("oak_boat", 0.5, 59.0, 0.5, 30.0F);
        this.player(3.5, 64.0, 3.5, 0.0F, 0.0F);
        this.mount(this.vehicle, this.player);
        this.script("", 20, "u", 40);
        this.end();

        // a stream: water levels falling along +x, the current pushes the boat
        this.begin("boat_stream");
        this.fill(-24, 62, -24, 24, 62, 24, stone);
        this.fill(-8, 63, -3, -8, 63, 3, Blocks.WATER.defaultBlockState());
        for (int level = 1; level <= 7; level++) {
            this.fill(-8 + level, 63, -3, -8 + level, 63, 3, Blocks.WATER.defaultBlockState().setValue(LiquidBlock.LEVEL, level));
        }
        this.fill(-9, 63, -4, 0, 63, -4, stone);
        this.fill(-9, 63, 4, 0, 63, 4, stone);
        this.fill(-9, 63, -4, -9, 63, 4, stone);
        this.vehicle("oak_boat", -6.5, 64.5, 0.5, -90.0F);
        this.player(3.5, 64.0, 3.5, 0.0F, 0.0F);
        this.mount(this.vehicle, this.player);
        this.script("", 60, "u", 30);
        this.end();

        // from land into water and out again over a slab shore
        this.begin("boat_shore");
        this.fill(-24, 62, -24, 24, 62, 24, stone);
        this.fill(-24, 63, -24, 24, 63, 2, stone);
        this.fill(-24, 63, 3, 24, 63, 12, Blocks.WATER.defaultBlockState());
        this.fill(-24, 63, 13, 24, 63, 24, stone);
        this.vehicle("oak_boat", 0.5, 64.0, 0.5, 0.0F);
        this.player(3.5, 64.0, 3.5, 0.0F, 0.0F);
        this.mount(this.vehicle, this.player);
        this.script("u", 140);
        this.end();

        // walls, a step up and a ceiling
        this.begin("boat_wall");
        this.floor(stone);
        this.fill(-3, 64, 5, 3, 66, 5, stone);
        this.vehicle("oak_boat", 0.5, 64.0, 0.5, 15.0F);
        this.player(3.5, 64.0, 3.5, 0.0F, 0.0F);
        this.mount(this.vehicle, this.player);
        this.script("u", 60, "lu", 30, "d", 20);
        this.end();

        this.begin("boat_step_slab");
        this.floor(stone);
        this.fill(-3, 64, 4, 3, 64, 9, Blocks.STONE_SLAB.defaultBlockState());
        this.vehicle("oak_boat", 0.5, 64.0, 0.5, 0.0F);
        this.player(3.5, 64.0, 3.5, 0.0F, 0.0F);
        this.mount(this.vehicle, this.player);
        this.script("u", 80);
        this.end();

        this.begin("boat_edge_fall");
        this.fill(-24, 60, -24, 24, 60, 24, stone);
        this.fill(-3, 61, -3, 3, 63, 3, stone);
        this.vehicle("oak_boat", 0.5, 64.0, 0.5, 0.0F);
        this.player(3.5, 64.0, 3.5, 0.0F, 0.0F);
        this.mount(this.vehicle, this.player);
        this.script("u", 90);
        this.end();

        // a pushable entity in the way: canVehicleCollide makes it a collision box for the boat
        this.begin("boat_obstacle_pig");
        this.floor(stone);
        this.vehicle("oak_boat", 0.5, 64.0, 0.5, 0.0F);
        this.other("pig", 0.5, 64.0, 4.5, 0.0F);
        this.player(3.5, 64.0, 3.5, 0.0F, 0.0F);
        this.mount(this.vehicle, this.player);
        this.script("u", 60, "lu", 20);
        this.end();

        this.begin("boat_obstacle_boat");
        this.floor(stone);
        this.vehicle("oak_boat", 0.5, 64.0, 0.5, 0.0F);
        this.other("oak_boat", 1.0, 64.0, 5.0, 45.0F);
        this.player(3.5, 64.0, 3.5, 0.0F, 0.0F);
        this.mount(this.vehicle, this.player);
        this.script("u", 60, "ru", 20);
        this.end();
    }

    private void riders() throws Exception {
        BlockState stone = Blocks.STONE.defaultBlockState();

        // a boat nobody steers pushes the local player who stands beside it (the push loop of
        // AbstractBoat.tick, AbstractBoat.push): level with its keel, inside its box grown by 0.2
        this.begin("boat_pushes_player");
        this.floor(stone);
        this.vehicle("oak_boat", 0.5, 64.0, 0.5, 0.0F);
        this.player(1.55, 64.0, 0.8, 20.0F, 0.0F);
        this.runOnFoot(14);
        this.end();

        // ... and leaves alone a player whose feet are above its keel, until the player has landed
        this.begin("boat_under_falling_player");
        this.floor(stone);
        this.vehicle("oak_boat", 0.5, 64.0, 0.5, 30.0F);
        this.player(1.5, 65.2, -0.4, -70.0F, 0.0F);
        this.runOnFoot(16);
        this.end();

        // a raft pushes too; the player overlaps its box from the start
        this.begin("raft_pushes_player");
        this.floor(stone);
        this.vehicle("bamboo_raft", 0.5, 64.0, 0.5, 0.0F);
        this.player(0.9, 64.0, 1.3, 0.0F, 0.0F);
        this.runOnFoot(14);
        this.end();

        // the camera: clamped to 105 degrees around the boat, turned with the boat
        this.begin("boat_look_clamp");
        this.floor(stone);
        this.vehicle("oak_boat", 0.5, 64.0, 0.5, 40.0F);
        this.player(3.5, 64.0, 3.5, -170.0F, 20.0F);
        this.mount(this.vehicle, this.player);
        this.run(3);
        float[] yaws = {40.0F, 100.0F, 144.9F, 145.1F, 200.0F, 390.0F, -64.9F, -65.1F, -300.0F, 1000.0F, -1000.0F, 40.0F};
        for (float yaw : yaws) {
            this.look(yaw, -30.0F);
            this.run(2);
        }
        this.keys(true, false, false, false);
        this.run(20);
        this.look(170.0F, 60.0F);
        this.keys(false, true, true, false);
        this.run(20);
        this.end();

        // two passengers: seat offsets 0.2 and -0.6; the player first (it controls the boat)
        this.begin("boat_two_player_first");
        this.floor(stone);
        this.vehicle("oak_boat", 0.5, 64.0, 0.5, 60.0F);
        Entity pig = this.other("pig", 8.5, 64.0, 8.5, 0.0F);
        this.player(3.5, 64.0, 3.5, 0.0F, 0.0F);
        this.mount(this.vehicle, this.player, pig);
        this.script("", 5, "u", 25, "l", 15);
        this.end();

        // the player second: the boat is not controlled by it (the pig is no Player): it stays put
        this.begin("boat_two_player_second");
        this.floor(stone);
        this.vehicle("oak_boat", 0.5, 66.0, 0.5, -100.0F);
        Entity pig2 = this.other("pig", 8.5, 64.0, 8.5, 0.0F);
        this.player(3.5, 64.0, 3.5, 0.0F, 0.0F);
        this.mount(this.vehicle, pig2, this.player);
        this.script("", 5, "u", 15);
        this.look(100.0F, 0.0F);
        this.run(5);
        this.end();

        // a second set_passengers packet for the same boat: the seats change, the camera is left alone
        this.begin("boat_reseat");
        this.floor(stone);
        this.vehicle("oak_boat", 0.5, 64.0, 0.5, 10.0F);
        Entity pig3 = this.other("pig", 8.5, 64.0, 8.5, 0.0F);
        this.player(3.5, 64.0, 3.5, 0.0F, 0.0F);
        this.mount(this.vehicle, this.player);
        this.script("u", 10);
        this.look(80.0F, 5.0F);
        this.mount(this.vehicle, this.player, pig3);
        this.run(10);
        this.mount(this.vehicle, pig3, this.player);
        this.run(10);
        this.mount(this.vehicle, this.player);
        this.run(10);
        this.end();

        // the vehicle is removed in the air: the rider keeps its place and falls from rest
        this.begin("boat_removed_in_air");
        this.floor(stone);
        this.vehicle("oak_boat", 0.5, 80.0, 0.5, 0.0F);
        this.player(3.5, 64.0, 3.5, 0.0F, 0.0F);
        this.mount(this.vehicle, this.player);
        this.run(12);
        this.remove();
        this.playerTicks(30);
        this.end();

        this.begin("boat_removed_on_land");
        this.floor(stone);
        this.vehicle("oak_boat", 0.5, 64.0, 0.5, 0.0F);
        this.player(3.5, 64.0, 3.5, 0.0F, 0.0F);
        this.mount(this.vehicle, this.player);
        this.script("u", 15);
        this.remove();
        this.playerTicks(15);
        this.end();

        // vehicles the client does not simulate: the rider follows the attachment point
        String[][] passive = {
            {"minecart_ride", "minecart"}, {"pig_ride", "pig"}, {"horse_ride", "horse"}, {"strider_ride", "strider"},
            {"chest_minecart_ride", "chest_minecart"}, {"donkey_ride", "donkey"}, {"armor_stand_ride", "armor_stand"}
        };
        for (String[] spec : passive) {
            this.begin(spec[0]);
            this.floor(stone);
            this.vehicle(spec[1], 0.5, 64.0, 0.5, 77.0F);
            this.player(3.5, 64.0, 3.5, 12.0F, -8.0F);
            this.mount(this.vehicle, this.player);
            this.passive(4);
            this.look(-140.0F, 30.0F);
            this.passive(3);
            this.remove();
            this.playerTicks(8);
            this.end();
        }
    }

    /** a vehicle the client does not tick here (its position comes from the server): only the rider ticks */
    private void passive(final int count) throws Exception {
        for (int i = 0; i < count; i++) {
            this.player.commonTick();
            this.player.rideTick();
            out.append("rtick ").append(v(this.player.position())).append(' ').append(v(this.player.getDeltaMovement())).append(' ')
                .append(f(this.player.getYRot())).append(' ').append(f(this.player.getXRot())).append(' ')
                .append(this.player.onGround() ? 1 : 0).append(' ').append(f(this.player.yBodyRot)).append(' ')
                .append(f(this.player.getYHeadRot())).append('\n');
            this.ticks++;
        }
    }

    private void run(final Path output) throws Exception {
        out.append("mcworld 1\n");
        out.append("kind vehicle\n");
        out.append("protocol 777\n");
        this.attachments();
        this.boats();
        this.riders();
        Files.writeString(output, out.toString(), StandardCharsets.US_ASCII);
        System.err.println("wrote " + this.cases + " vehicle cases, " + this.ticks + " ticks");
    }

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

    public static void main(final String[] args) throws Exception {
        if (args.length != 1) {
            System.err.println("usage: VehicleOracle <output.trace>");
            System.exit(2);
        }
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        RegistryAccess.Frozen registries = loadRegistries();
        Holder<DimensionType> overworld = registries.lookupOrThrow(Registries.DIMENSION_TYPE).getOrThrow(BuiltinDimensionTypes.OVERWORLD);
        new VehicleOracle(registries, overworld).run(Path.of(args[0]));
        System.exit(0);
    }
}
