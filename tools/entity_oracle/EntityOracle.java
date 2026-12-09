/*
 * O1 oracle of the MEDIUM entity layer (protocol 777, Minecraft 26.3),
 * sub-project 4 phase 3. Runs Mojang's 26.3 code on the client-side Level of
 * tools/physics_oracle (OracleLevel) and writes
 * tests/fixtures/world/entity.trace in the "mcworld 1" format:
 *
 *  hit       ProjectileUtil.getEntityHitResult(player, from, to, box,
 *            EntitySelector.CAN_BE_PICKED, maxValue) over one entity
 *  lerp      Entity.moveOrInterpolateTo + Entity.commonTick of a LivingEntity
 *            (SteppedInterpolationHandler), the state after every tick
 *  strength  Player.getAttackStrengthScale for an ATTACK_SPEED and a ticker
 *  push      Entity.push(Entity) between the local player and one entity
 *  team      EntitySelector.pushableBy(entity).test(player) for the team
 *            collision rules
 *  interact  Player.interactOn on a client level for (type, baby, sneak, item)
 *
 * Doubles are written as 16 hex digits of Double.doubleToRawLongBits, floats
 * as 8 hex digits of Float.floatToRawIntBits.
 *
 * Usage: EntityOracle <output.trace>
 */

import java.lang.reflect.Field;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;
import net.minecraft.SharedConstants;
import net.minecraft.commands.Commands;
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
import net.minecraft.world.InteractionHand;
import net.minecraft.world.InteractionResult;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.entity.EntitySelector;
import net.minecraft.world.entity.EntitySpawnReason;
import net.minecraft.world.entity.EntityType;
import net.minecraft.world.entity.Mob;
import net.minecraft.world.entity.PositionPath;
import net.minecraft.world.entity.PositionStep;
import net.minecraft.world.entity.ai.attributes.Attributes;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.entity.projectile.ProjectileUtil;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.level.WorldDataConfiguration;
import net.minecraft.world.level.dimension.BuiltinDimensionTypes;
import net.minecraft.world.level.dimension.DimensionType;
import net.minecraft.world.phys.AABB;
import net.minecraft.world.phys.EntityHitResult;
import net.minecraft.world.phys.Vec3;
import net.minecraft.world.scores.PlayerTeam;
import net.minecraft.world.scores.Scoreboard;
import net.minecraft.world.scores.Team;

public final class EntityOracle {
    private static final String[] HIT_TYPES = {"pig", "villager", "boat", "item", "armor_stand", "end_crystal", "creeper"};
    /** from, to (6 numbers) relative to an entity standing at (0, 64, 0) */
    private static final double[][] RAYS = {
        {-3.0, 64.5, 0.0, 3.0, 64.5, 0.0},
        {-3.0, 64.5, 0.3, 3.0, 64.5, 0.3},
        {-3.0, 64.5, 0.9, 3.0, 64.5, 0.9},
        {0.0, 70.0, 0.0, 0.0, 60.0, 0.0},
        {-0.1, 64.5, 0.0, 3.0, 64.5, 0.0},
        {0.0, 64.5, -3.0, 0.0, 65.8, 3.0},
        {-2.0, 64.01, -2.0, 2.0, 64.01, 2.0},
        {-5.0, 64.5, 0.0, -1.0, 64.5, 0.0},
    };
    private static final double[] ATTACK_SPEEDS = {4.0, 1.6, 1.2, 0.8, 100.0, 0.1};
    private static final int[] TICKERS = {0, 1, 5, 12, 19, 20, 100};
    private static final float[] PARTIALS = {0.0F, 0.5F, 1.0F};
    private static final double[][] PUSH_OFFSETS = {
        {0.5, 0.0}, {-0.5, 0.2}, {0.0, 0.009}, {0.005, 0.005}, {2.0, 2.0}, {-0.3, -0.9}, {0.01, 0.0}, {0.0, -0.011},
    };
    private static final String[] INTERACT_TYPES = {
        "pig", "cow", "sheep", "villager", "chicken", "cat", "horse", "armor_stand", "boat", "zombie", "item_frame",
    };
    private static final String[] INTERACT_ITEMS = {
        "air", "wheat", "carrot", "bucket", "shears", "lead", "saddle", "name_tag", "stick", "diamond_sword", "apple", "bone",
    };

    private final OracleLevel level;
    private final StringBuilder out = new StringBuilder();
    private int cases;

    private EntityOracle(final OracleLevel level) {
        this.level = level;
    }

    private static String d(final double value) {
        return String.format("%016x", Double.doubleToRawLongBits(value));
    }

    private static String f(final float value) {
        return String.format("%08x", Float.floatToRawIntBits(value));
    }

    private EntityType<?> type(final String name) {
        return BuiltInRegistries.ENTITY_TYPE.getValue(Identifier.withDefaultNamespace(name));
    }

    private Entity create(final String name) {
        return this.type(name).create(this.level, EntitySpawnReason.LOAD);
    }

    private void hits() {
        out.append("# hit <type id> <baby> <ray: from xyz, to xyz as double bits> <hovered> <location xyz double bits>\n");
        for (String name : HIT_TYPES) {
            EntityType<?> type = this.type(name);
            int typeId = BuiltInRegistries.ENTITY_TYPE.getId(type);
            for (int baby = 0; baby < 2; baby++) {
                for (double[] ray : RAYS) {
                    OraclePlayer player = new OraclePlayer(this.level);
                    player.setPos(100.0, 64.0, 100.0);
                    Entity entity = this.create(name);
                    if (entity == null) continue;
                    if (baby == 1) {
                        if (!(entity instanceof Mob mob)) continue;
                        mob.setBaby(true);
                        if (!mob.isBaby()) continue;
                    }
                    entity.setId(7);
                    entity.setPos(0.0, 64.0, 0.0);
                    OracleLevel scratch = this.level;
                    scratch.clearEntities();
                    scratch.addEntity(entity);
                    Vec3 from = new Vec3(ray[0], ray[1], ray[2]);
                    Vec3 to = new Vec3(ray[3], ray[4], ray[5]);
                    AABB box = new AABB(from, to).inflate(1.0);
                    EntityHitResult hit = ProjectileUtil.getEntityHitResult(player, from, to, box, EntitySelector.CAN_BE_PICKED,
                        from.distanceToSqr(to));
                    out.append("hit ").append(typeId).append(' ').append(baby);
                    for (double v : ray) out.append(' ').append(d(v));
                    if (hit == null) {
                        out.append(" 0 ").append(d(0)).append(' ').append(d(0)).append(' ').append(d(0)).append('\n');
                    } else {
                        Vec3 at = hit.getLocation();
                        out.append(" 1 ").append(d(at.x)).append(' ').append(d(at.y)).append(' ').append(d(at.z)).append('\n');
                    }
                    this.cases++;
                }
            }
        }
    }

    private void emitState(final String tag, final Entity entity) {
        out.append(tag).append(' ').append(d(entity.getX())).append(' ').append(d(entity.getY())).append(' ')
            .append(d(entity.getZ())).append(' ').append(f(entity.getYRot())).append(' ').append(f(entity.getXRot())).append('\n');
    }

    /** one script: each step is a move, a steps or a tick(n) */
    private void lerp(final String name, final String script, final Object[] steps) {
        EntityType<?> type = this.type(name);
        Entity entity = type.create(this.level, EntitySpawnReason.LOAD);
        this.level.clearEntities();
        entity.setId(7);
        entity.snapTo(0.0, 64.0, 0.0, 0.0F, 0.0F);
        this.level.addEntity(entity);
        out.append("lerp ").append(BuiltInRegistries.ENTITY_TYPE.getId(type)).append(' ').append(script).append('\n');
        for (Object step : steps) {
            if (step instanceof Integer ticks) {
                for (int i = 0; i < ticks; i++) {
                    entity.commonTick();
                    this.emitState("tick", entity);
                    this.cases++;
                }
            } else if (step instanceof double[] move) {
                // {x, y, z, yRot, xRot, hasRotation}
                entity.moveOrInterpolateTo(PositionPath.of(new Vec3(move[0], move[1], move[2])), (float)move[3], (float)move[4], move[5] != 0.0);
                out.append("move ").append(d(move[0])).append(' ').append(d(move[1])).append(' ').append(d(move[2])).append(' ')
                    .append(f((float)move[3])).append(' ').append(f((float)move[4])).append(' ').append((int)move[5]).append('\n');
            } else if (step instanceof Object[] path) {
                // {double[] rot{yRot, xRot}, double[][] positions {x,y,z,ticks}}
                double[] rot = (double[])path[0];
                double[][] positions = (double[][])path[1];
                List<PositionStep> list = new ArrayList<>();
                for (double[] p : positions) list.add(new PositionStep(new Vec3(p[0], p[1], p[2]), (int)p[3]));
                entity.moveOrInterpolateTo(PositionPath.stepped(list), (float)rot[0], (float)rot[1], true);
                out.append("steps ").append(f((float)rot[0])).append(' ').append(f((float)rot[1])).append(' ').append(positions.length);
                for (double[] p : positions) {
                    out.append(' ').append(d(p[0])).append(' ').append(d(p[1])).append(' ').append(d(p[2])).append(' ').append((int)p[3]);
                }
                out.append('\n');
            }
        }
        out.append("end\n");
    }

    private void lerps() {
        out.append("# lerp <type id> <script>, then move/steps/tick lines; tick: position bits and yRot/xRot float bits\n");
        out.append("# move <x y z bits> <yRot xRot float bits> <hasRotation>; steps <yRot xRot> <n> then n of x y z ticks\n");
        for (String name : new String[] {"pig", "villager", "zombie", "bat"}) {
            this.lerp(name, "linear", new Object[] {
                new double[] {1.0, 64.0, 0.5, 20.0, 5.0, 1.0}, 12,
                new double[] {1.5, 64.0, 0.75, 0.0, 0.0, 0.0}, 3,
                new double[] {1.5, 64.0, 0.75, 350.0, -10.0, 1.0}, 8});
            this.lerp(name, "stepped", new Object[] {
                new Object[] {new double[] {10.0, 2.0}, new double[][] {{0.2, 64.0, 0.1, 1}, {0.5, 64.0, 0.3, 2}, {0.9, 64.5, 0.3, 1}}}, 6,
                new Object[] {new double[] {10.0, 2.0}, new double[][] {{1.2, 64.5, 0.3, 2}, {1.4, 64.5, 0.5, 2}}}, 9,
                new Object[] {new double[] {170.0, -4.0}, new double[][] {{1.6, 64.5, 0.9, 1}, {1.9, 65.0, 1.2, 3}}}, 12});
            this.lerp(name, "retarget", new Object[] {
                new double[] {2.0, 64.0, 0.0, 90.0, 0.0, 1.0}, 1,
                new double[] {2.0, 64.0, 0.0, 90.0, 0.0, 1.0}, 1,
                new double[] {-2.0, 64.0, 3.0, -90.0, 15.0, 1.0}, 2,
                new double[] {-2.0, 64.0, 3.0, -90.0, 15.0, 1.0}, 12});
        }
    }

    private void strengths() throws Exception {
        out.append("# strength <attack speed bits> <ticker> <partial float bits> <scale float bits> <delay float bits>\n");
        Field ticker = net.minecraft.world.entity.LivingEntity.class.getDeclaredField("attackStrengthTicker");
        ticker.setAccessible(true);
        for (double speed : ATTACK_SPEEDS) {
            for (int t : TICKERS) {
                for (float partial : PARTIALS) {
                    OraclePlayer player = new OraclePlayer(this.level);
                    player.getAttribute(Attributes.ATTACK_SPEED).setBaseValue(speed);
                    ticker.setInt(player, t);
                    out.append("strength ").append(d(speed)).append(' ').append(t).append(' ').append(f(partial)).append(' ')
                        .append(f(player.getAttackStrengthScale(partial))).append(' ')
                        .append(f(player.getCurrentItemAttackStrengthDelay())).append('\n');
                    this.cases++;
                }
            }
        }
    }

    private void pushes() {
        out.append("# push <type id> <offset x z bits> <player delta x z bits> <entity delta x z bits> (Entity.push(Entity) of the player)\n");
        for (String name : new String[] {"pig", "villager", "zombie"}) {
            for (double[] offset : PUSH_OFFSETS) {
                OraclePlayer player = new OraclePlayer(this.level);
                player.setPos(0.0, 64.0, 0.0);
                Entity entity = this.create(name);
                entity.setPos(offset[0], 64.0, offset[1]);
                player.push(entity);
                Vec3 pd = player.getDeltaMovement();
                Vec3 ed = entity.getDeltaMovement();
                out.append("push ").append(BuiltInRegistries.ENTITY_TYPE.getId(entity.getType())).append(' ')
                    .append(d(offset[0])).append(' ').append(d(offset[1])).append(' ')
                    .append(d(pd.x)).append(' ').append(d(pd.z)).append(' ').append(d(ed.x)).append(' ').append(d(ed.z)).append('\n');
                this.cases++;
            }
        }
    }

    private void teams() {
        out.append("# team <entity rule or -> <player rule or -> <same team> <pushableBy result> (rules: 0 always, 1 never, 2 push other, 3 push own)\n");
        Team.CollisionRule[] rules = Team.CollisionRule.values();
        // CollisionRule ids: ALWAYS 0, NEVER 1, PUSH_OTHER_TEAMS 2, PUSH_OWN_TEAM 3
        for (int own = -1; own < 4; own++) {
            for (int theirs = -1; theirs < 4; theirs++) {
                for (int same = 0; same < 2; same++) {
                    if (same == 1 && (own < 0 || theirs < 0 || own != theirs)) continue;
                    Scoreboard scoreboard = this.level.getScoreboard();
                    OraclePlayer player = new OraclePlayer(this.level);
                    Entity entity = this.create("pig");
                    List<String> names = new ArrayList<>();
                    PlayerTeam teamA = null;
                    PlayerTeam teamB = null;
                    if (own >= 0) {
                        teamA = scoreboard.addPlayerTeam("oracleA");
                        teamA.setCollisionRule(rules[own]);
                        scoreboard.addPlayerToTeam(entity.getScoreboardName(), teamA);
                    }
                    if (theirs >= 0) {
                        if (same == 1) {
                            teamB = teamA;
                        } else {
                            teamB = scoreboard.addPlayerTeam("oracleB");
                            teamB.setCollisionRule(rules[theirs]);
                        }
                        scoreboard.addPlayerToTeam(player.getScoreboardName(), teamB);
                    }
                    boolean result = EntitySelector.pushableBy(entity).test(player);
                    out.append("team ").append(own < 0 ? "-" : String.valueOf(rules[own].id)).append(' ')
                        .append(theirs < 0 ? "-" : String.valueOf(rules[theirs].id)).append(' ').append(same).append(' ')
                        .append(result ? 1 : 0).append('\n');
                    this.cases++;
                    if (teamA != null) scoreboard.removePlayerTeam(teamA);
                    if (teamB != null && teamB != teamA) scoreboard.removePlayerTeam(teamB);
                }
            }
        }
    }

    private static int resultCode(final InteractionResult result) {
        if (result instanceof InteractionResult.Success success) {
            return switch (success.swingSource()) {
                case PREDICTED -> 2;
                case SERVER_ONLY -> 3;
                case NONE -> 4;
            };
        }
        return 0;
    }

    private void interacts() {
        out.append("# interact <type id> <baby> <sneak> <item id> <code: result 0/2/3/4, +8 the stack shrank by one>\n");
        for (String name : INTERACT_TYPES) {
            for (int baby = 0; baby < 2; baby++) {
                for (int sneak = 0; sneak < 2; sneak++) {
                    for (String itemName : INTERACT_ITEMS) {
                        Entity entity = this.create(name);
                        if (entity == null) continue;
                        if (baby == 1) {
                            if (!(entity instanceof Mob mob)) continue;
                            mob.setBaby(true);
                            if (!mob.isBaby()) continue;
                        }
                        entity.setId(2);
                        entity.setPos(0.0, 64.0, 0.0);
                        Item item = BuiltInRegistries.ITEM.getValue(Identifier.withDefaultNamespace(itemName));
                        OraclePlayer player = new OraclePlayer(this.level);
                        player.setPos(0.0, 64.0, 1.0);
                        player.setShiftKeyDown(sneak == 1);
                        ItemStack stack = new ItemStack(item);
                        player.setItemInHand(InteractionHand.MAIN_HAND, stack);
                        int before = stack.getCount();
                        int code;
                        try {
                            InteractionResult result = player.interactOn(entity, InteractionHand.MAIN_HAND, new Vec3(0.0, 0.5, 0.0));
                            code = resultCode(result);
                            ItemStack after = player.getItemInHand(InteractionHand.MAIN_HAND);
                            if (before == 1 ? after.isEmpty() : after.getCount() == before - 1) {
                                if (itemName.equals("air") == false) code |= 8;
                            }
                        } catch (RuntimeException | Error e) {
                            continue;
                        }
                        out.append("interact ").append(BuiltInRegistries.ENTITY_TYPE.getId(entity.getType())).append(' ').append(baby)
                            .append(' ').append(sneak).append(' ').append(BuiltInRegistries.ITEM.getId(item)).append(' ')
                            .append(code).append('\n');
                        this.cases++;
                    }
                }
            }
        }
    }

    private void run(final Path output) throws Exception {
        out.append("mcworld 1\n");
        out.append("kind entity\n");
        out.append("protocol 777\n");
        this.hits();
        this.lerps();
        this.strengths();
        this.pushes();
        this.teams();
        this.interacts();
        Files.writeString(output, out.toString(), StandardCharsets.US_ASCII);
        System.err.println("wrote " + this.cases + " entity cases");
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
            System.err.println("usage: EntityOracle <output.trace>");
            System.exit(2);
        }
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        RegistryAccess.Frozen registries = loadRegistries();
        Holder<DimensionType> overworld = registries.lookupOrThrow(Registries.DIMENSION_TYPE).getOrThrow(BuiltinDimensionTypes.OVERWORLD);
        new EntityOracle(new OracleLevel(registries, overworld)).run(Path.of(args[0]));
        System.exit(0);
    }
}
