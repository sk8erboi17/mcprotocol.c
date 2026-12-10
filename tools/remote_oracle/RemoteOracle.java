/*
 * O1 oracle of the client side tick of remote entities (MEDIUM REMOTE-ENTITY,
 * protocol 777, Minecraft 26.3). Runs Mojang's 26.3 entity classes
 * (ItemEntity, AbstractArrow, ThrowableProjectile, AbstractHurtingProjectile,
 * PrimedTnt, FallingBlockEntity) on the client-side Level of
 * tools/physics_oracle (OracleLevel) exactly as ClientLevel.tickNonPassenger
 * does (commonTick, then tick) and writes tests/fixtures/world/remote.trace:
 *
 *   case <name>
 *   fill <x1 y1 z1 x2 y2 z2> <block state id>     blocks of the scene
 *   entity <type id> <id> <x y z bits> <dx dy dz bits> <yRot xRot float bits> <onGround>
 *   tick <x y z bits> <dx dy dz bits> <yRot xRot float bits> <onGround>   after each tick
 *   sync <x y z bits> <onGround>      a position packet: moveOrInterpolateTo(path) + setOnGround
 *   motion <dx dy dz bits>            a set_entity_motion packet: lerpMotion
 *   end
 *
 * The initial state of a dropped item is what the real LivingEntity.
 * createItemStackToDrop produces (the server side of Q: the client receives
 * it in the add_entity packet); thrown projectiles use Projectile.
 * shootFromRotation / shoot with no uncertainty. Doubles are 16 hex digits of
 * Double.doubleToRawLongBits, floats 8 hex digits of Float.floatToRawIntBits.
 *
 * Usage: RemoteOracle <output.trace>
 */

import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import net.minecraft.SharedConstants;
import net.minecraft.commands.Commands;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Holder;
import net.minecraft.core.LayeredRegistryAccess;
import net.minecraft.world.entity.PositionPath;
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
import net.minecraft.world.entity.EntitySpawnReason;
import net.minecraft.world.entity.EntityType;
import net.minecraft.world.entity.item.ItemEntity;
import net.minecraft.world.entity.projectile.Projectile;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.Items;
import net.minecraft.world.level.WorldDataConfiguration;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.Blocks;
import net.minecraft.world.level.block.LiquidBlock;
import net.minecraft.world.level.block.SlabBlock;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.dimension.BuiltinDimensionTypes;
import net.minecraft.world.level.dimension.DimensionType;
import net.minecraft.world.phys.Vec3;

public final class RemoteOracle {
    private static final int ENTITY_ID = 5;

    private final RegistryAccess.Frozen registries;
    private final Holder<DimensionType> dimension;
    private final StringBuilder out = new StringBuilder();
    private OracleLevel level;
    private int cases;
    private int ticks;

    private RemoteOracle(final RegistryAccess.Frozen registries, final Holder<DimensionType> dimension) {
        this.registries = registries;
        this.dimension = dimension;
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

    private void begin(final String name) {
        this.level = new OracleLevel(this.registries, this.dimension);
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

    private void floor() {
        this.fill(-12, 63, -12, 12, 63, 12, Blocks.STONE.defaultBlockState());
    }

    private EntityType<?> type(final String name) {
        return BuiltInRegistries.ENTITY_TYPE.getValue(Identifier.withDefaultNamespace(name));
    }

    private OraclePlayer player(final double x, final double y, final double z, final float yRot, final float xRot) {
        OraclePlayer player = new OraclePlayer(this.level);
        player.setPos(x, y, z);
        player.setYRot(yRot);
        player.setXRot(xRot);
        player.getRandom().setSeed(12345L);
        return player;
    }

    private void emitEntity(final Entity entity) {
        out.append("entity ").append(BuiltInRegistries.ENTITY_TYPE.getId(entity.getType())).append(' ').append(ENTITY_ID).append(' ')
            .append(v(entity.position())).append(' ').append(v(entity.getDeltaMovement())).append(' ')
            .append(f(entity.getYRot())).append(' ').append(f(entity.getXRot())).append(' ').append(entity.onGround() ? 1 : 0).append('\n');
    }

    private void run(final Entity entity, final int count) {
        for (int i = 0; i < count; i++) {
            entity.commonTick();
            entity.tick();
            out.append("tick ").append(v(entity.position())).append(' ').append(v(entity.getDeltaMovement())).append(' ')
                .append(f(entity.getYRot())).append(' ').append(f(entity.getXRot())).append(' ').append(entity.onGround() ? 1 : 0).append('\n');
            this.ticks++;
        }
    }

    private void sync(final Entity entity, final double x, final double y, final double z, final boolean onGround) {
        entity.moveOrInterpolateTo(PositionPath.of(new Vec3(x, y, z)));
        entity.setOnGround(onGround);
        out.append("sync ").append(d(x)).append(' ').append(d(y)).append(' ').append(d(z)).append(' ').append(onGround ? 1 : 0).append('\n');
    }

    private void motion(final Entity entity, final double x, final double y, final double z) {
        entity.lerpMotion(new Vec3(x, y, z));
        out.append("motion ").append(d(x)).append(' ').append(d(y)).append(' ').append(d(z)).append('\n');
    }

    private void end() {
        out.append("end\n");
        this.cases++;
    }

    /** an item thrown by a player with Q: LivingEntity.createItemStackToDrop (the server side of the drop) */
    private ItemEntity drop(final double x, final double y, final double z, final float yRot, final float xRot, final long seed) {
        OraclePlayer player = this.player(x, y, z, yRot, xRot);
        player.getRandom().setSeed(seed);
        ItemEntity item = player.createItemStackToDrop(new ItemStack(Items.STONE), false, true);
        item.setId(ENTITY_ID);
        // the ItemEntity constructor draws a random yaw from an unseeded Random: pin it
        item.setYRot((float)(seed * 37L % 360L));
        this.emitEntity(item);
        return item;
    }

    private void itemCase(final String name, final BlockState floor, final double y, final float yRot, final float xRot, final int count) {
        this.begin(name);
        this.fill(-12, 63, -12, 12, 63, 12, floor);
        ItemEntity item = this.drop(0.5, y, 0.5, yRot, xRot, 7L);
        this.run(item, count);
        this.end();
    }

    private void items() {
        itemCase("item_flat", Blocks.STONE.defaultBlockState(), 64.0, 30.0F, 10.0F, 80);
        itemCase("item_flat_up", Blocks.STONE.defaultBlockState(), 64.0, 200.0F, -45.0F, 90);
        itemCase("item_flat_down", Blocks.STONE.defaultBlockState(), 66.0, 90.0F, 80.0F, 80);
        itemCase("item_ice", Blocks.ICE.defaultBlockState(), 64.0, 45.0F, 5.0F, 120);
        itemCase("item_blue_ice", Blocks.BLUE_ICE.defaultBlockState(), 64.0, 135.0F, 5.0F, 120);
        itemCase("item_soul_sand", Blocks.SOUL_SAND.defaultBlockState(), 64.0, 270.0F, 5.0F, 80);
        itemCase("item_honey", Blocks.HONEY_BLOCK.defaultBlockState(), 64.0, 10.0F, 5.0F, 80);
        itemCase("item_slime", Blocks.SLIME_BLOCK.defaultBlockState(), 66.0, 10.0F, 60.0F, 80);
        itemCase("item_mud", Blocks.MUD.defaultBlockState(), 64.0, 10.0F, 5.0F, 60);
        itemCase("item_farmland", Blocks.FARMLAND.defaultBlockState(), 64.0, 10.0F, 5.0F, 60);
        // a bottom slab: the floor top is 0.5 lower
        this.begin("item_slab");
        this.fill(-12, 63, -12, 12, 63, 12, Blocks.OAK_SLAB.defaultBlockState().setValue(SlabBlock.TYPE, net.minecraft.world.level.block.state.properties.SlabType.BOTTOM));
        this.run(this.drop(0.5, 64.0, 0.5, 60.0F, 5.0F, 3L), 80);
        this.end();
        // a wall: the item hits it
        this.begin("item_wall");
        this.floor();
        this.fill(3, 64, -12, 3, 66, 12, Blocks.STONE.defaultBlockState());
        this.run(this.drop(0.5, 64.0, 0.5, 270.0F, 0.0F, 5L), 60);
        this.end();
        // a ceiling above
        this.begin("item_ceiling");
        this.floor();
        this.fill(-12, 66, -12, 12, 66, 12, Blocks.STONE.defaultBlockState());
        this.run(this.drop(0.5, 64.0, 0.5, 0.0F, -80.0F, 9L), 60);
        this.end();
        // a cobweb floor over the ground
        this.begin("item_cobweb");
        this.floor();
        this.fill(-12, 64, -12, 12, 66, 12, Blocks.COBWEB.defaultBlockState());
        this.run(this.drop(0.5, 64.0, 0.5, 0.0F, 0.0F, 9L), 40);
        this.end();
        // a pool: 5 deep water on a stone bed
        for (String fluid : new String[] {"water", "lava"}) {
            BlockState state = fluid.equals("water") ? Blocks.WATER.defaultBlockState() : Blocks.LAVA.defaultBlockState();
            this.begin("item_" + fluid);
            this.fill(-12, 58, -12, 12, 58, 12, Blocks.STONE.defaultBlockState());
            this.fill(-12, 59, -12, 12, 63, 12, state);
            this.run(this.drop(0.5, 65.0, 0.5, 120.0F, 20.0F, 11L), 120);
            this.end();
            // shallow: a single layer
            this.begin("item_" + fluid + "_shallow");
            this.fill(-12, 62, -12, 12, 62, 12, Blocks.STONE.defaultBlockState());
            this.fill(-12, 63, -12, 12, 63, 12, state);
            this.run(this.drop(0.5, 65.0, 0.5, 300.0F, 5.0F, 13L), 100);
            this.end();
        }
        // flowing water: a river of falling levels on a stone floor
        this.begin("item_river");
        this.floor();
        for (int x = -6; x <= 6; x++) {
            int level = x < 0 ? 0 : Math.min(7, x);
            this.fill(x, 64, -1, x, 64, 1, Blocks.WATER.defaultBlockState().setValue(LiquidBlock.LEVEL, x <= -6 ? 0 : Math.min(7, x + 6)));
        }
        this.run(this.drop(-5.5, 66.0, 0.5, 0.0F, 90.0F, 17L), 100);
        this.end();
        // server packets: a sync with onGround and a motion packet during the flight
        this.begin("item_packets");
        this.floor();
        ItemEntity item = this.drop(0.5, 64.0, 0.5, 30.0F, 10.0F, 21L);
        this.run(item, 6);
        this.sync(item, item.getX() + 0.01, item.getY() - 0.02, item.getZ() - 0.01, false);
        this.run(item, 5);
        this.motion(item, 0.15, 0.25, -0.05);
        this.run(item, 30);
        this.sync(item, item.getX(), 64.0, item.getZ(), true);
        this.run(item, 20);
        this.end();
    }

    private Projectile shoot(final String name, final double x, final double y, final double z, final float yRot, final float xRot,
        final float power) {
        OraclePlayer player = this.player(x, y - 1.62, z, yRot, xRot);
        Projectile projectile = (Projectile)this.type(name).create(this.level, EntitySpawnReason.LOAD);
        projectile.setId(ENTITY_ID);
        projectile.setPos(x, y - 0.1F, z);
        projectile.shootFromRotation(player, xRot, yRot, 0.0F, power, 0.0F);
        this.emitEntity(projectile);
        return projectile;
    }

    private void projectiles() {
        String[] thrown = {"snowball", "egg", "ender_pearl", "splash_potion", "lingering_potion", "experience_bottle"};
        for (String name : thrown) {
            this.begin(name + "_air");
            this.floor();
            this.run(this.shoot(name, 0.5, 65.62, 0.5, 40.0F, -15.0F, 1.5F), 50);
            this.end();
        }
        this.begin("snowball_down");
        this.floor();
        this.run(this.shoot("snowball", 0.5, 65.62, 0.5, 100.0F, 60.0F, 1.5F), 20);
        this.end();
        this.begin("snowball_wall");
        this.floor();
        this.fill(5, 64, -12, 5, 70, 12, Blocks.STONE.defaultBlockState());
        this.run(this.shoot("snowball", 0.5, 65.62, 0.5, 270.0F, -2.0F, 1.5F), 12);
        this.end();
        this.begin("snowball_water");
        this.fill(-12, 58, -12, 12, 58, 12, Blocks.STONE.defaultBlockState());
        this.fill(-12, 59, -12, 12, 63, 12, Blocks.WATER.defaultBlockState());
        this.run(this.shoot("snowball", 0.5, 65.62, 0.5, 40.0F, -5.0F, 1.5F), 40);
        this.end();
        this.begin("ender_pearl_water");
        this.fill(-12, 58, -12, 12, 58, 12, Blocks.STONE.defaultBlockState());
        this.fill(-12, 59, -12, 12, 63, 12, Blocks.WATER.defaultBlockState());
        this.run(this.shoot("ender_pearl", 0.5, 65.62, 0.5, 40.0F, 10.0F, 1.5F), 40);
        this.end();
        for (String name : new String[] {"arrow", "spectral_arrow", "trident"}) {
            this.begin(name + "_air");
            this.floor();
            this.run(this.shoot(name, 0.5, 65.62, 0.5, 70.0F, -20.0F, 3.0F), 60);
            this.end();
        }
        this.begin("arrow_wall");
        this.floor();
        this.fill(8, 64, -12, 8, 80, 12, Blocks.STONE.defaultBlockState());
        this.run(this.shoot("arrow", 0.5, 65.62, 0.5, 270.0F, -10.0F, 3.0F), 30);
        this.end();
        this.begin("arrow_water");
        this.fill(-12, 58, -12, 12, 58, 12, Blocks.STONE.defaultBlockState());
        this.fill(-12, 59, -12, 12, 63, 12, Blocks.WATER.defaultBlockState());
        this.run(this.shoot("arrow", 0.5, 65.62, 0.5, 40.0F, -5.0F, 3.0F), 40);
        this.end();
        this.begin("arrow_motion_leaves_ground");
        this.floor();
        Projectile arrow = this.shoot("arrow", 0.5, 65.62, 0.5, 0.0F, 45.0F, 3.0F);
        this.run(arrow, 14);
        this.motion(arrow, 0.0, 0.3, 0.0);
        this.run(arrow, 20);
        this.end();
        // hurting projectiles: initial movement as the server sends it
        String[][] hurting = {{"fireball", "0.5", "-0.2", "0.3"}, {"small_fireball", "0.2", "-0.1", "-0.4"},
            {"wither_skull", "-0.3", "0.05", "0.4"}, {"dragon_fireball", "0.1", "-0.3", "0.1"},
            {"wind_charge", "0.4", "0.1", "-0.3"}, {"breeze_wind_charge", "0.3", "-0.1", "0.2"}};
        for (String[] spec : hurting) {
            this.begin(spec[0] + "_air");
            this.floor();
            Entity entity = this.type(spec[0]).create(this.level, EntitySpawnReason.LOAD);
            entity.setId(ENTITY_ID);
            entity.setPos(0.5, 66.0, 0.5);
            entity.setDeltaMovement(Double.parseDouble(spec[1]), Double.parseDouble(spec[2]), Double.parseDouble(spec[3]));
            this.emitEntity(entity);
            this.run(entity, 40);
            this.end();
        }
        this.begin("fireball_water");
        this.fill(-12, 58, -12, 12, 58, 12, Blocks.STONE.defaultBlockState());
        this.fill(-12, 59, -12, 12, 63, 12, Blocks.WATER.defaultBlockState());
        Entity fireball = this.type("small_fireball").create(this.level, EntitySpawnReason.LOAD);
        fireball.setId(ENTITY_ID);
        fireball.setPos(0.5, 65.0, 0.5);
        fireball.setDeltaMovement(0.3, -0.25, 0.1);
        this.emitEntity(fireball);
        this.run(fireball, 30);
        this.end();
        // PrimedTnt and FallingBlockEntity
        this.begin("tnt_flat");
        this.floor();
        Entity tnt = this.type("tnt").create(this.level, EntitySpawnReason.LOAD);
        tnt.setId(ENTITY_ID);
        tnt.setPos(0.5, 66.0, 0.5);
        tnt.setDeltaMovement(0.12, 0.2, -0.05);
        this.emitEntity(tnt);
        this.run(tnt, 60);
        this.end();
        this.begin("tnt_water");
        this.fill(-12, 58, -12, 12, 58, 12, Blocks.STONE.defaultBlockState());
        this.fill(-12, 59, -12, 12, 63, 12, Blocks.WATER.defaultBlockState());
        Entity tnt2 = this.type("tnt").create(this.level, EntitySpawnReason.LOAD);
        tnt2.setId(ENTITY_ID);
        tnt2.setPos(0.5, 65.0, 0.5);
        tnt2.setDeltaMovement(0.1, 0.0, 0.1);
        this.emitEntity(tnt2);
        this.run(tnt2, 60);
        this.end();
        this.begin("falling_block_flat");
        this.floor();
        Entity falling = this.type("falling_block").create(this.level, EntitySpawnReason.LOAD);
        falling.setId(ENTITY_ID);
        falling.setPos(0.5, 70.0, 0.5);
        falling.setDeltaMovement(0.0, 0.0, 0.0);
        this.emitEntity(falling);
        this.run(falling, 40);
        this.end();
        // a falling block pushed sideways against a pillar: the collision with its side, then its top
        this.begin("falling_block_pillar");
        this.floor();
        this.fill(2, 64, -1, 3, 65, 1, Blocks.STONE.defaultBlockState());
        Entity falling2 = this.type("falling_block").create(this.level, EntitySpawnReason.LOAD);
        falling2.setId(ENTITY_ID);
        falling2.setPos(0.5, 68.0, 0.5);
        falling2.setDeltaMovement(0.25, 0.0, 0.05);
        this.emitEntity(falling2);
        this.run(falling2, 40);
        this.end();
        // a falling block into water: the fluid pushes and the block keeps its air drag
        this.begin("falling_block_water");
        this.fill(-12, 58, -12, 12, 58, 12, Blocks.STONE.defaultBlockState());
        this.fill(-12, 59, -12, 12, 63, 12, Blocks.WATER.defaultBlockState());
        Entity falling3 = this.type("falling_block").create(this.level, EntitySpawnReason.LOAD);
        falling3.setId(ENTITY_ID);
        falling3.setPos(0.5, 66.0, 0.5);
        falling3.setDeltaMovement(0.05, 0.0, 0.1);
        this.emitEntity(falling3);
        this.run(falling3, 40);
        this.end();
    }

    private void run(final Path output) throws Exception {
        out.append("mcworld 1\n");
        out.append("kind remote\n");
        out.append("protocol 777\n");
        this.items();
        this.projectiles();
        Files.writeString(output, out.toString(), StandardCharsets.US_ASCII);
        System.err.println("wrote " + this.cases + " remote entity cases, " + this.ticks + " ticks");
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
            System.err.println("usage: RemoteOracle <output.trace>");
            System.exit(2);
        }
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        RegistryAccess.Frozen registries = loadRegistries();
        Holder<DimensionType> overworld = registries.lookupOrThrow(Registries.DIMENSION_TYPE).getOrThrow(BuiltinDimensionTypes.OVERWORLD);
        new RemoteOracle(registries, overworld).run(Path.of(args[0]));
        System.exit(0);
    }
}
