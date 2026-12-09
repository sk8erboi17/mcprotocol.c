/*
 * O1 oracle of the HIGH player model (render.m, "PLAYER MODEL" region), protocol
 * 777 (Minecraft 26.3). Runs Mojang's 26.3 classes and writes
 * tests/fixtures/model/model.trace, which tests/high_model_test.c replays
 * against the C port. Only numbers are written; no Mojang code or asset is
 * stored.
 *
 *   geom    PlayerModel.createMesh cube list (wide and slim): every polygon
 *           vertex and UV of every part, part initial poses
 *   anim    a scripted remote player (RemotePlayer-like: position set in
 *           aiStep, then Player.tick and calculateEntityAnimation(false)) over
 *           many ticks; per tick the LivingEntityRenderer.extractRenderState
 *           values at three partial ticks and the PlayerModel.setupAnim result
 *   pose    PlayerModel.setupAnim for random AvatarRenderStates
 *   camera  Camera.alignWithEntity third-person (getMaxZoom with the 8 corner
 *           clips against a block world, mirrored view) from an eye position
 *   skin    DefaultPlayerSkin.get(uuid) index for random UUIDs
 *
 * Floats are written as 8 hex digits of Float.floatToRawIntBits, doubles as
 * 16 hex digits of Double.doubleToRawLongBits.
 *
 * Usage: ModelOracle <output.trace>
 */

import com.mojang.authlib.GameProfile;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;
import java.util.Random;
import java.util.UUID;
import net.minecraft.SharedConstants;
import net.minecraft.client.model.HumanoidModel;
import net.minecraft.client.model.geom.ModelPart;
import net.minecraft.client.model.geom.builders.CubeDeformation;
import net.minecraft.client.model.geom.builders.LayerDefinition;
import net.minecraft.client.model.player.PlayerModel;
import net.minecraft.client.renderer.entity.state.AvatarRenderState;
import net.minecraft.client.resources.DefaultPlayerSkin;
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
import net.minecraft.util.Mth;
import net.minecraft.util.Util;
import net.minecraft.world.InteractionHand;
import net.minecraft.world.entity.HumanoidArm;
import net.minecraft.world.entity.LivingEntity;
import net.minecraft.world.entity.Pose;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.item.SwingAnimationType;
import net.minecraft.world.item.component.SwingAnimation;
import net.minecraft.world.level.ClipContext;
import net.minecraft.world.level.Level;
import net.minecraft.world.level.GameType;
import net.minecraft.world.level.WorldDataConfiguration;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.Blocks;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.dimension.BuiltinDimensionTypes;
import net.minecraft.world.level.dimension.DimensionType;
import net.minecraft.world.phys.HitResult;
import net.minecraft.world.phys.Vec3;
import org.joml.Quaternionf;
import org.joml.Vector3f;

public final class ModelOracle {
    private final OracleLevel level;
    private final StringBuilder out = new StringBuilder();
    private int cases;

    private ModelOracle(final OracleLevel level) {
        this.level = level;
    }

    private static String d(final double value) {
        return String.format("%016x", Double.doubleToRawLongBits(value));
    }

    private static String f(final float value) {
        return String.format("%08x", Float.floatToRawIntBits(value));
    }

    /** A RemotePlayer without a connection: the script sets position and rotation in aiStep. */
    static final class ModelRemote extends Player {
        double nx, ny, nz;
        float nyRot, nxRot;
        boolean scripted;

        ModelRemote(final Level level) {
            super(level, new GameProfile(new UUID(0x6d6f64656c000000L, 1L), "ModelBot"));
            this.setId(2);
        }

        @Override
        public boolean isLocalPlayer() {
            return false;
        }

        @Override
        public GameType gameMode() {
            return GameType.SURVIVAL;
        }

        @Override
        public void aiStep() {
            if (this.scripted) {
                this.setPos(this.nx, this.ny, this.nz);
                this.setYRot(this.nyRot);
                this.setXRot(this.nxRot);
            }
            if (this.lerpHeadSteps > 0) {
                this.lerpHeadRotationStep(this.lerpHeadSteps, this.lerpYHeadRot);
                this.lerpHeadSteps--;
            }
        }

        @Override
        protected void updatePlayerPose() {
        }

        void headTo(final float yaw) {
            this.lerpHeadTo(yaw, 3);
        }
    }

    private static final String[] PARTS = {"head", "hat", "body", "right_arm", "left_arm", "right_leg", "left_leg",
        "right_sleeve", "left_sleeve", "right_pants", "left_pants", "jacket"};

    private static ModelPart part(final PlayerModel model, final String name) {
        return switch (name) {
            case "head" -> model.head;
            case "hat" -> model.hat;
            case "body" -> model.body;
            case "right_arm" -> model.rightArm;
            case "left_arm" -> model.leftArm;
            case "right_leg" -> model.rightLeg;
            case "left_leg" -> model.leftLeg;
            case "right_sleeve" -> model.rightSleeve;
            case "left_sleeve" -> model.leftSleeve;
            case "right_pants" -> model.rightPants;
            case "left_pants" -> model.leftPants;
            default -> model.jacket;
        };
    }

    private static PlayerModel bake(final boolean slim) {
        ModelPart root = LayerDefinition.create(PlayerModel.createMesh(CubeDeformation.NONE, slim), 64, 64).bakeRoot();
        return new PlayerModel(root, slim);
    }

    private void poseLine(final String tag, final PlayerModel model) {
        out.append(tag);
        for (int i = 0; i < 7; i++) {
            ModelPart p = part(model, PARTS[i]);
            out.append(' ').append(f(p.x)).append(' ').append(f(p.y)).append(' ').append(f(p.z)).append(' ')
                .append(f(p.xRot)).append(' ').append(f(p.yRot)).append(' ').append(f(p.zRot));
        }
        out.append('\n');
    }

    /* ---------------------------------------------------------------- geometry */

    private void geometry() {
        out.append("# geom: part <slim> <name> pose; cube <slim> <top part> <path> <index> <polygon count> then poly lines: 4 x (x y z u v) normal xyz float bits\n");
        for (int s = 0; s < 2; s++) {
            PlayerModel model = bake(s == 1);
            for (String name : PARTS) {
                ModelPart p = part(model, name);
                out.append("part ").append(s).append(' ').append(name).append(' ').append(f(p.x)).append(' ').append(f(p.y))
                    .append(' ').append(f(p.z)).append(' ').append(f(p.xRot)).append(' ').append(f(p.yRot)).append(' ')
                    .append(f(p.zRot)).append('\n');
            }
            final int slimFlag = s;
            for (String name : new String[] {"head", "body", "right_arm", "left_arm", "right_leg", "left_leg"}) {
                part(model, name).visit(new com.mojang.blaze3d.vertex.PoseStack(), (pose, path, index, cube) -> {
                    out.append("cube ").append(slimFlag).append(' ').append(name).append(' ').append(path.isEmpty() ? "-" : path)
                        .append(' ').append(index).append(' ').append(cube.polygons.length).append('\n');
                    for (ModelPart.Polygon poly : cube.polygons) {
                        out.append("poly");
                        for (ModelPart.Vertex v : poly.vertices()) {
                            out.append(' ').append(f(v.x())).append(' ').append(f(v.y())).append(' ').append(f(v.z())).append(' ')
                                .append(f(v.u())).append(' ').append(f(v.v()));
                        }
                        out.append(' ').append(f(poly.normal().x())).append(' ').append(f(poly.normal().y())).append(' ')
                            .append(f(poly.normal().z())).append('\n');
                    }
                    this.cases++;
                });
            }
        }
    }

    /* --------------------------------------------------------------- remote anim */

    private interface Script {
        /** Fills the entity for tick t (1-based); returns the head target or NaN. */
        void step(int t, ModelRemote e, double[] pos, float[] rot, ScriptOut o);
    }

    private static final class ScriptOut {
        float head = Float.NaN;
        boolean swing;
        int pose = Pose.STANDING.id();
    }

    private void anim(final String name, final int ticks, final Script script) {
        ModelRemote e = new ModelRemote(this.level);
        e.scripted = true;
        PlayerModel model = bake(false);
        double[] pos = {0.0, 64.0, 0.0};
        float[] rot = {0.0F, 0.0F};
        // initial snap: the spawn packet (recreateFromPacket) sets the head and body rotation to the packet's head yaw
        e.setPos(pos[0], pos[1], pos[2]);
        out.append("anim ").append(name).append(' ').append(ticks).append('\n');
        ScriptOut so = new ScriptOut();
        script.step(0, e, pos, rot, so);
        e.nx = pos[0]; e.ny = pos[1]; e.nz = pos[2]; e.nyRot = rot[0]; e.nxRot = rot[1];
        e.setPos(pos[0], pos[1], pos[2]);
        e.setYRot(rot[0]);
        e.setXRot(rot[1]);
        e.yRotO = rot[0];
        e.xRotO = rot[1];
        e.setYHeadRot(rot[0]);
        e.setYBodyRot(rot[0]);
        e.yHeadRotO = rot[0];
        e.yBodyRotO = rot[0];
        e.setOldPosAndRot();
        out.append("init ").append(d(pos[0])).append(' ').append(d(pos[1])).append(' ').append(d(pos[2])).append(' ')
            .append(f(rot[0])).append(' ').append(f(rot[1])).append(' ').append(f(rot[0])).append('\n');
        for (int t = 1; t <= ticks; t++) {
            so = new ScriptOut();
            script.step(t, e, pos, rot, so);
            e.nx = pos[0]; e.ny = pos[1]; e.nz = pos[2]; e.nyRot = rot[0]; e.nxRot = rot[1];
            e.setPose(Pose.values()[so.pose]);
            if (!Float.isNaN(so.head)) e.headTo(so.head);
            if (so.swing) e.swing(InteractionHand.MAIN_HAND, SwingAnimation.DEFAULT, false);
            e.commonTick(); // ClientLevel.tickNonPassenger: setOldPosAndRot and tickCount++ before tick()
            e.tick();
            e.calculateEntityAnimation(false);
            out.append("in ").append(t).append(' ').append(d(pos[0])).append(' ').append(d(pos[1])).append(' ').append(d(pos[2]))
                .append(' ').append(f(rot[0])).append(' ').append(f(rot[1])).append(' ')
                .append(Float.isNaN(so.head) ? "none" : f(so.head)).append(' ').append(so.swing ? 1 : 0).append(' ')
                .append(so.pose).append('\n');
            for (float partial : new float[] {0.0F, 0.37F, 1.0F}) {
                float headRot = Mth.rotLerp(partial, e.yHeadRotO, e.yHeadRot);
                float bodyRot = Mth.rotLerp(partial, e.yBodyRotO, e.yBodyRot);
                float yRot = Mth.wrapDegrees(headRot - bodyRot);
                float xRot = e.getXRot(partial);
                float walkPos = e.walkAnimation.position(partial);
                float walkSpeed = e.walkAnimation.speed(partial);
                float swim = e.getSwimAmount(partial);
                float swing = e.getSwingAnimation(partial);
                AvatarRenderState st = new AvatarRenderState();
                st.bodyRot = bodyRot;
                st.yRot = yRot;
                st.xRot = xRot;
                st.walkAnimationPos = walkPos;
                st.walkAnimationSpeed = walkSpeed;
                st.swimAmount = swim;
                st.isCrouching = e.isCrouching();
                st.isVisuallySwimming = e.isVisuallySwimming();
                st.ageInTicks = e.tickCount + partial;
                st.currentSwing = e.getCurrentSwing();
                st.swingAnimation = swing;
                st.pose = e.getPose();
                model.setupAnim(st);
                out.append("out ").append(t).append(' ').append(f(partial)).append(' ').append(f(bodyRot)).append(' ')
                    .append(f(yRot)).append(' ').append(f(xRot)).append(' ').append(f(walkPos)).append(' ')
                    .append(f(walkSpeed)).append(' ').append(f(swim)).append(' ').append(f(swing)).append(' ')
                    .append(f(st.ageInTicks)).append('\n');
                this.poseLine("apose", model);
                this.cases++;
            }
        }
        out.append("endanim\n");
    }

    private void anims() {
        out.append("# anim <name> <ticks>; init x y z yRot xRot yHead; per tick: in <t> x y z yRot xRot head|none swing pose; "
            + "out <t> partial body yRot xRot walkPos walkSpeed swim swing age; apose = 7 parts x xyz+rot\n");
        this.anim("walk", 50, (t, e, pos, rot, o) -> {
            double v = t >= 1 && t <= 30 ? 0.2158 : 0.0;
            pos[0] = 0.0; pos[1] = 64.0;
            pos[2] = t == 0 ? 0.0 : (t <= 30 ? v * t : v * 30);
            rot[0] = 0.0F; rot[1] = 10.0F;
        });
        this.anim("sprint_turn", 60, (t, e, pos, rot, o) -> {
            pos[0] = 0.28 * Math.min(t, 40);
            pos[1] = 64.0; pos[2] = 0.0;
            rot[0] = Math.min(t, 30) * 4.0F;
            rot[1] = -20.0F;
        });
        this.anim("backpedal", 40, (t, e, pos, rot, o) -> {
            pos[0] = 0.0; pos[1] = 64.0;
            pos[2] = 0.215 * Math.min(t, 25);
            rot[0] = 180.0F; rot[1] = 0.0F;
        });
        this.anim("swing", 40, (t, e, pos, rot, o) -> {
            pos[0] = 3.0; pos[1] = 64.0; pos[2] = -2.0;
            rot[0] = 33.0F; rot[1] = 5.0F;
            o.swing = t == 3 || t == 12 || t == 20;
        });
        this.anim("headturn", 50, (t, e, pos, rot, o) -> {
            pos[0] = -1.0; pos[1] = 64.0; pos[2] = 1.0;
            rot[0] = 0.0F; rot[1] = 0.0F;
            if (t == 2) o.head = 90.0F;
            if (t == 12) o.head = -170.0F;
            if (t == 25) o.head = 30.0F;
        });
        this.anim("swim", 60, (t, e, pos, rot, o) -> {
            pos[0] = 0.0; pos[1] = 64.0; pos[2] = 0.12 * t;
            rot[0] = 0.0F; rot[1] = 30.0F;
            o.pose = t >= 5 && t <= 30 ? Pose.SWIMMING.id() : Pose.STANDING.id();
        });
        this.anim("sneak", 40, (t, e, pos, rot, o) -> {
            pos[0] = 0.0; pos[1] = 64.0; pos[2] = 0.065 * t;
            rot[0] = 90.0F; rot[1] = 45.0F;
            o.pose = t >= 3 ? Pose.CROUCHING.id() : Pose.STANDING.id();
        });
    }

    /* ----------------------------------------------------------- random poses */

    private static final HumanoidModel.ArmPose[] ARM_POSES = {
        HumanoidModel.ArmPose.EMPTY, HumanoidModel.ArmPose.ITEM, HumanoidModel.ArmPose.BLOCK, HumanoidModel.ArmPose.BOW_AND_ARROW,
        HumanoidModel.ArmPose.THROW_TRIDENT, HumanoidModel.ArmPose.CROSSBOW_CHARGE, HumanoidModel.ArmPose.CROSSBOW_HOLD,
        HumanoidModel.ArmPose.SPYGLASS, HumanoidModel.ArmPose.TOOT_HORN, HumanoidModel.ArmPose.BRUSH};

    private void poses() {
        out.append("# pose <seed idx> <slim> then inputs: swim xRot yRot fallFlying walkPos walkSpeed speedValue passenger usingItem useHand(0 main 1 off) "
            + "mainArm(0 right 1 left) rightPose leftPose maxCharge ticksUsing crouching age swingAnimation swingKind(0 none 1 main-whack 2 off-whack) ageScale; "
            + "followed by the 7 part poses\n");
        Random rnd = new Random(0x5eedL);
        PlayerModel wide = bake(false);
        PlayerModel slim = bake(true);
        for (int i = 0; i < 1500; i++) {
            boolean s = rnd.nextInt(4) == 0;
            PlayerModel model = s ? slim : wide;
            AvatarRenderState st = new AvatarRenderState();
            int swimKind = rnd.nextInt(3);
            st.swimAmount = swimKind == 0 ? 0.0F : (swimKind == 1 ? 1.0F : rnd.nextFloat());
            st.xRot = rnd.nextBoolean() ? 0.0F : (rnd.nextFloat() * 180.0F - 90.0F);
            st.yRot = rnd.nextBoolean() ? 0.0F : (rnd.nextFloat() * 100.0F - 50.0F);
            st.isFallFlying = rnd.nextInt(8) == 0;
            st.walkAnimationPos = rnd.nextInt(3) == 0 ? 0.0F : rnd.nextFloat() * 40.0F;
            st.walkAnimationSpeed = rnd.nextInt(3) == 0 ? 0.0F : rnd.nextFloat();
            st.speedValue = st.isFallFlying ? 1.0F + rnd.nextFloat() * 4.0F : 1.0F;
            st.isPassenger = rnd.nextInt(6) == 0;
            st.isUsingItem = rnd.nextInt(3) == 0;
            st.useItemHand = rnd.nextBoolean() ? InteractionHand.MAIN_HAND : InteractionHand.OFF_HAND;
            st.mainArm = rnd.nextInt(4) == 0 ? HumanoidArm.LEFT : HumanoidArm.RIGHT;
            st.rightArmPose = ARM_POSES[rnd.nextInt(ARM_POSES.length)];
            st.leftArmPose = ARM_POSES[rnd.nextInt(ARM_POSES.length)];
            st.maxCrossbowChargeDuration = 25.0F;
            st.ticksUsingItem = rnd.nextFloat() * 30.0F;
            st.isCrouching = rnd.nextInt(3) == 0;
            st.ageInTicks = rnd.nextFloat() * 1000.0F;
            int swingKind = rnd.nextInt(3);
            st.swingAnimation = swingKind == 0 ? 0.0F : rnd.nextFloat();
            st.currentSwing = swingKind == 0 ? null : new LivingEntity.SwingDescription(
                swingKind == 1 ? InteractionHand.MAIN_HAND : InteractionHand.OFF_HAND, SwingAnimation.DEFAULT, 6);
            st.ageScale = 1.0F;
            model.setupAnim(st);
            out.append("pose ").append(s ? 1 : 0).append(' ').append(f(st.swimAmount)).append(' ').append(f(st.xRot)).append(' ')
                .append(f(st.yRot)).append(' ').append(st.isFallFlying ? 1 : 0).append(' ').append(f(st.walkAnimationPos)).append(' ')
                .append(f(st.walkAnimationSpeed)).append(' ').append(f(st.speedValue)).append(' ').append(st.isPassenger ? 1 : 0)
                .append(' ').append(st.isUsingItem ? 1 : 0).append(' ').append(st.useItemHand == InteractionHand.MAIN_HAND ? 0 : 1)
                .append(' ').append(st.mainArm == HumanoidArm.RIGHT ? 0 : 1).append(' ').append(st.rightArmPose.ordinal()).append(' ')
                .append(st.leftArmPose.ordinal()).append(' ').append(f(st.maxCrossbowChargeDuration)).append(' ')
                .append(f(st.ticksUsingItem)).append(' ').append(st.isCrouching ? 1 : 0).append(' ').append(f(st.ageInTicks))
                .append(' ').append(f(st.swingAnimation)).append(' ').append(swingKind).append(' ').append(f(st.ageScale)).append(" |");
            for (int p = 0; p < 7; p++) {
                ModelPart pp = part(model, PARTS[p]);
                out.append(' ').append(f(pp.x)).append(' ').append(f(pp.y)).append(' ').append(f(pp.z)).append(' ')
                    .append(f(pp.xRot)).append(' ').append(f(pp.yRot)).append(' ').append(f(pp.zRot));
            }
            out.append('\n');
            this.cases++;
        }
    }

    /* ------------------------------------------------------------------ camera */

    private static final Vector3f FORWARDS = new Vector3f(0.0F, 0.0F, -1.0F);

    private static final int[][] CAMERA_BLOCKS = {
        // x y z kind: 0 stone 1 glass 2 oak slab (bottom) 3 oak stairs 4 water 5 oak fence 6 snow layer
    };

    private void put(final int x, final int y, final int z, final BlockState state) {
        this.level.putBlock(new BlockPos(x, y, z), state);
        out.append("block ").append(x).append(' ').append(y).append(' ').append(z).append(' ').append(Block.getId(state)).append('\n');
    }

    private void cameras() {
        out.append("# camera: block <x y z state id> lines build the world, then cam <ex ey ez doubles> <yRot xRot floats> "
            + "<mirrored> <distance float> -> <forwards xyz float> <dist float> <camera xyz doubles>\n");
        // floor and a few obstacles around (0, 64, 0); the eye is at y 65.62
        this.put(0, 62, 0, Blocks.STONE.defaultBlockState());
        this.put(0, 64, -3, Blocks.STONE.defaultBlockState());
        this.put(0, 65, -3, Blocks.STONE.defaultBlockState());
        this.put(0, 66, -3, Blocks.STONE.defaultBlockState());
        this.put(2, 64, 3, Blocks.GLASS.defaultBlockState());
        this.put(2, 65, 3, Blocks.GLASS.defaultBlockState());
        this.put(2, 66, 3, Blocks.GLASS.defaultBlockState());
        this.put(-3, 65, 0, Blocks.OAK_SLAB.defaultBlockState());
        this.put(-3, 66, 0, Blocks.OAK_STAIRS.defaultBlockState());
        this.put(5, 64, 0, Blocks.OAK_FENCE.defaultBlockState());
        this.put(5, 65, 0, Blocks.OAK_FENCE.defaultBlockState());
        this.put(5, 66, 0, Blocks.OAK_FENCE.defaultBlockState());
        this.put(0, 68, 0, Blocks.STONE.defaultBlockState());
        this.put(0, 69, 1, Blocks.STONE.defaultBlockState());
        this.put(1, 64, 1, Blocks.SNOW.defaultBlockState());
        this.put(0, 64, 5, Blocks.WATER.defaultBlockState());
        this.put(0, 65, 5, Blocks.WATER.defaultBlockState());
        this.put(0, 66, 5, Blocks.WATER.defaultBlockState());
        this.put(-5, 65, -5, Blocks.OAK_TRAPDOOR.defaultBlockState());
        this.put(-5, 66, -5, Blocks.OAK_TRAPDOOR.defaultBlockState());
        this.put(-5, 64, -5, Blocks.OAK_TRAPDOOR.defaultBlockState());
        OraclePlayer player = new OraclePlayer(this.level);
        Random rnd = new Random(77L);
        double[][] eyes = {{0.5, 65.62, 0.5}, {0.5, 65.62, 0.5}, {0.5, 65.62, 0.5}, {0.5, 65.62, 0.5}, {2.5, 65.0, 0.5}, {0.5, 65.62, 0.5},
            {1.2, 65.62, 0.7}, {-0.3, 65.62, 0.5}, {0.5, 65.62, 2.9}, {0.5, 66.9, 0.5}, {0.5, 65.62, -0.2}, {0.0, 65.62, 0.0}};
        float[][] looks = {{0.0F, 0.0F}, {180.0F, 0.0F}, {0.0F, -60.0F}, {90.0F, 20.0F}, {270.0F, 10.0F}, {45.0F, 30.0F},
            {200.0F, -10.0F}, {-90.0F, 0.0F}, {0.0F, 85.0F}, {135.0F, -45.0F}, {0.0F, 0.0F}, {10.0F, 5.0F}};
        List<double[]> eyeList = new ArrayList<>();
        List<float[]> lookList = new ArrayList<>();
        for (int i = 0; i < eyes.length; i++) {
            eyeList.add(eyes[i]);
            lookList.add(looks[i]);
        }
        for (int i = 0; i < 160; i++) {
            eyeList.add(new double[] {rnd.nextDouble() * 12.0 - 6.0, 64.5 + rnd.nextDouble() * 4.0, rnd.nextDouble() * 12.0 - 6.0});
            lookList.add(new float[] {rnd.nextFloat() * 720.0F - 360.0F, rnd.nextFloat() * 180.0F - 90.0F});
        }
        for (int i = 0; i < eyeList.size(); i++) {
            double[] eye = eyeList.get(i);
            float[] look = lookList.get(i);
            for (int mirrored = 0; mirrored < 2; mirrored++) {
                float yRot = look[0];
                float xRot = look[1];
                if (mirrored == 1) {
                    yRot = yRot + 180.0F;
                    xRot = -xRot;
                }
                Quaternionf rotation = new Quaternionf().rotationYXZ((float) Math.PI - yRot * (float) (Math.PI / 180.0),
                    -xRot * (float) (Math.PI / 180.0), 0.0F);
                Vector3f forwards = FORWARDS.rotate(rotation, new Vector3f());
                float cameraDist = 4.0F;
                Vec3 position = new Vec3(eye[0], eye[1], eye[2]);
                float zoom = cameraDist;
                for (int c = 0; c < 8; c++) {
                    float offsetX = (c & 1) * 2 - 1;
                    float offsetY = (c >> 1 & 1) * 2 - 1;
                    float offsetZ = (c >> 2 & 1) * 2 - 1;
                    Vec3 from = position.add(offsetX * 0.1F, offsetY * 0.1F, offsetZ * 0.1F);
                    Vec3 to = from.add(new Vec3(forwards).scale(-zoom));
                    HitResult hit = this.level.clip(new ClipContext(from, to, ClipContext.Block.VISUAL, ClipContext.Fluid.NONE, player));
                    if (hit.getType() != HitResult.Type.MISS) {
                        float distSq = (float) hit.getLocation().distanceToSqr(position);
                        if (distSq < Mth.square(zoom)) {
                            zoom = Mth.sqrt(distSq);
                        }
                    }
                }
                Vector3f offset = new Vector3f(0.0F, 0.0F, -(-zoom)).rotate(rotation);
                out.append("cam ").append(d(eye[0])).append(' ').append(d(eye[1])).append(' ').append(d(eye[2])).append(' ')
                    .append(f(look[0])).append(' ').append(f(look[1])).append(' ').append(mirrored).append(' ').append(f(cameraDist))
                    .append(" -> ").append(f(forwards.x)).append(' ').append(f(forwards.y)).append(' ').append(f(forwards.z)).append(' ')
                    .append(f(zoom)).append(' ').append(d(position.x + offset.x)).append(' ').append(d(position.y + offset.y)).append(' ')
                    .append(d(position.z + offset.z)).append('\n');
                this.cases++;
            }
        }
    }

    /* -------------------------------------------------------------------- skin */

    private void skins() {
        out.append("playertype ").append(BuiltInRegistries.ENTITY_TYPE.getId(BuiltInRegistries.ENTITY_TYPE.getValue(Identifier.withDefaultNamespace("player")))).append('\n');
        out.append("# skin <uuid most> <uuid least> <index into DefaultPlayerSkin> <slim 0|1>\n");
        Random rnd = new Random(99L);
        for (int i = 0; i < 64; i++) {
            long msb = rnd.nextLong();
            long lsb = rnd.nextLong();
            if (i < 4) {
                msb = i;
                lsb = i * 7L;
            }
            var skin = DefaultPlayerSkin.get(new UUID(msb, lsb));
            String path = skin.body().texturePath().getPath();
            out.append("skin ").append(String.format("%016x %016x", msb, lsb)).append(' ').append(path).append(' ')
                .append(path.contains("/slim/") ? 1 : 0).append('\n');
            this.cases++;
        }
        // an offline UUID, as the server of a --online-mode=false login derives it
        UUID offline = UUID.nameUUIDFromBytes("OfflinePlayer:Bot".getBytes(StandardCharsets.UTF_8));
        var skin = DefaultPlayerSkin.get(offline);
        out.append("skin ").append(String.format("%016x %016x", offline.getMostSignificantBits(), offline.getLeastSignificantBits()))
            .append(' ').append(skin.body().texturePath().getPath()).append(' ')
            .append(skin.body().texturePath().getPath().contains("/slim/") ? 1 : 0).append('\n');
    }

    private void run(final Path output) throws Exception {
        out.append("mcmodel 1\n");
        out.append("kind model\n");
        out.append("protocol 777\n");
        this.geometry();
        this.anims();
        this.poses();
        this.cameras();
        this.skins();
        Files.writeString(output, out.toString(), StandardCharsets.US_ASCII);
        System.err.println("wrote " + this.cases + " model cases");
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
            System.err.println("usage: ModelOracle <output.trace>");
            System.exit(2);
        }
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        RegistryAccess.Frozen registries = loadRegistries();
        Holder<DimensionType> overworld = registries.lookupOrThrow(Registries.DIMENSION_TYPE).getOrThrow(BuiltinDimensionTypes.OVERWORLD);
        new ModelOracle(new OracleLevel(registries, overworld)).run(Path.of(args[0]));
        System.exit(0);
    }
}
