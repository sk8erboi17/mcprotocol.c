/*
 * Entity data extractor for the MEDIUM level (protocol 777, Minecraft 26.3),
 * sub-project 4 phase 3 (entities, interaction and attacks).
 *
 * Runs against the unobfuscated 26.3 client classpath (never committed; see
 * run.sh) and writes schema/derived/777-entity.json. Every value is read from
 * Mojang code at run time: an instance of each EntityType is created on a
 * client-side Level (tools/physics_oracle OracleLevel) and asked:
 *
 *  - Entity.isPickable (what EntitySelector.CAN_BE_PICKED tests),
 *    Entity.getPickRadius, Entity.canBePickedFromInside, Entity.isPushable,
 *    Entity.isAttackable, Entity.getType().updateInterval();
 *  - whether the entity is a LivingEntity (stepped interpolation, pushes),
 *    a Mob, a Projectile or an ItemFrame-like HangingEntity;
 *  - Entity.getDimensions(pose) for every Pose, adult and baby, scale 1, where
 *    it differs from EntityType.getDimensions() (EntityDimensions of the
 *    pose, with Entity.SLEEPING_DIMENSIONS);
 *  - the synched data item that makes isBaby() true (index and serializer).
 *
 * This file only decides how to classify and serialise them. Output is
 * deterministic.
 */

import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;
import net.minecraft.world.InteractionHand;
import net.minecraft.world.InteractionResult;
import net.minecraft.world.entity.EquipmentSlot;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.phys.Vec3;
import net.minecraft.SharedConstants;
import net.minecraft.commands.Commands;
import net.minecraft.core.Holder;
import net.minecraft.core.LayeredRegistryAccess;
import net.minecraft.core.RegistryAccess;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.core.registries.Registries;
import net.minecraft.network.syncher.EntityDataSerializers;
import net.minecraft.network.syncher.SynchedEntityData;
import net.minecraft.server.Bootstrap;
import net.minecraft.server.RegistryLayer;
import net.minecraft.server.WorldLoader;
import net.minecraft.server.packs.repository.PackRepository;
import net.minecraft.server.packs.repository.ServerPacksSource;
import net.minecraft.server.permissions.LevelBasedPermissionSet;
import net.minecraft.util.Util;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.entity.EntityDimensions;
import net.minecraft.world.entity.EntitySpawnReason;
import net.minecraft.world.entity.EntityType;
import net.minecraft.world.entity.EntityTypes;
import net.minecraft.world.entity.LivingEntity;
import net.minecraft.world.entity.Mob;
import net.minecraft.world.entity.Pose;
import net.minecraft.world.entity.decoration.HangingEntity;
import net.minecraft.world.entity.projectile.Projectile;
import net.minecraft.world.level.WorldDataConfiguration;
import net.minecraft.world.level.dimension.BuiltinDimensionTypes;
import net.minecraft.world.level.dimension.DimensionType;

public final class ExtractEntity {
    static final int FLAG_LIVING = 1;
    static final int FLAG_MOB = 2;
    static final int FLAG_PICKABLE = 4;
    static final int FLAG_PICK_FROM_INSIDE = 8;
    static final int FLAG_PUSHABLE = 16;
    static final int FLAG_ATTACKABLE = 32;
    static final int FLAG_PROJECTILE = 64;
    static final int FLAG_HANGING = 128;
    static final int FLAG_CREATED = 256;
    static final int FLAG_PLAYER = 512;

    private final OracleLevel level;
    private final StringBuilder types = new StringBuilder();
    private final StringBuilder dims = new StringBuilder();
    private final StringBuilder babies = new StringBuilder();
    private final StringBuilder interact = new StringBuilder();
    private int interactRows;
    private final StringBuilder stateful = new StringBuilder();
    private int statefulRows;
    private int dimRows;
    private int babyRows;

    private ExtractEntity(final OracleLevel level) {
        this.level = level;
    }

    static String f(final float value) {
        return Float.toString(value);
    }

    static String q(final String text) {
        return "\"" + text + "\"";
    }

    private Entity create(final EntityType<?> type) {
        if (type == EntityTypes.PLAYER) {
            return new OraclePlayer(this.level);
        }
        try {
            return type.create(this.level, EntitySpawnReason.LOAD);
        } catch (RuntimeException | Error e) {
            System.err.println("cannot create " + type + ": " + e);
            return null;
        }
    }

    private void run(final Path output) throws Exception {
        int count = BuiltInRegistries.ENTITY_TYPE.size();
        for (int id = 0; id < count; id++) {
            EntityType<?> type = BuiltInRegistries.ENTITY_TYPE.byId(id);
            String key = BuiltInRegistries.ENTITY_TYPE.getKey(type).toString();
            Entity entity = this.create(type);
            int flags = 0;
            String cls = "-";
            float pickRadius = 0.0F;
            if (entity != null) {
                flags |= FLAG_CREATED;
                cls = entity.getClass().getSimpleName();
                if (entity instanceof LivingEntity) flags |= FLAG_LIVING;
                if (entity instanceof Mob) flags |= FLAG_MOB;
                if (entity instanceof Projectile) flags |= FLAG_PROJECTILE;
                if (entity instanceof HangingEntity) flags |= FLAG_HANGING;
                if (type == EntityTypes.PLAYER) flags |= FLAG_PLAYER;
                if (entity.isPickable()) flags |= FLAG_PICKABLE;
                if (entity.canBePickedFromInside()) flags |= FLAG_PICK_FROM_INSIDE;
                if (entity.isPushable()) flags |= FLAG_PUSHABLE;
                if (entity.isAttackable()) flags |= FLAG_ATTACKABLE;
                pickRadius = entity.getPickRadius();
            }
            if (id > 0) this.types.append(",\n");
            this.types.append("    [").append(q(key)).append(',').append(q(cls)).append(',')
                .append(flags).append(',').append(f(pickRadius)).append(',').append(type.updateInterval()).append(']');
            if (entity != null) {
                this.extractDimensions(id, type, entity);
                this.extractInteract(id, type);
            }
        }
        StringBuilder out = new StringBuilder();
        out.append("{\n");
        out.append("  \"protocol\": 777,\n");
        out.append("  \"types_fields\": [\"key\", \"class\", \"flags\", \"pick_radius\", \"update_interval\"],\n");
        out.append("  \"types\": [\n").append(this.types).append("\n  ],\n");
        out.append("  \"dimensions_fields\": [\"type\", \"baby\", \"pose\", \"width\", \"height\", \"eye_height\", \"fixed\"],\n");
        out.append("  \"dimensions\": [\n").append(this.dims).append("\n  ],\n");
        out.append("  \"baby_fields\": [\"type\", \"data_index\", \"serializer\"],\n");
        out.append("  \"baby\": [\n").append(this.babies).append("\n  ],\n");
        out.append("  \"interact_fields\": [\"type\", \"baby\", \"sneak\", \"default\", \"exceptions\"],\n");
        out.append("  \"interact\": [\n").append(this.interact).append("\n  ],\n");
        out.append("  \"interact_stateful\": [\n").append(this.stateful).append("\n  ]\n");
        out.append("}\n");
        Files.writeString(output, out.toString(), StandardCharsets.US_ASCII);
        System.err.println("wrote " + count + " entity types, " + this.dimRows + " dimension rows, "
            + this.babyRows + " baby rows");
    }

    private void addDim(final int id, final int baby, final int pose, final EntityDimensions dim) {
        if (this.dimRows++ > 0) this.dims.append(",\n");
        this.dims.append("    [").append(id).append(',').append(baby).append(',').append(pose).append(',')
            .append(f(dim.width())).append(',').append(f(dim.height())).append(',').append(f(dim.eyeHeight()))
            .append(',').append(dim.fixed() ? 1 : 0).append(']');
    }

    /** Rows of one (type, baby) variant: pose -1 is the default (always written for a baby, for an
     * adult only when it differs from EntityType.getDimensions()), then one row per pose that
     * differs from that default. */
    private void variantRows(final int id, final int baby, final EntityType<?> type, final Entity entity) {
        EntityDimensions base = type.getDimensions();
        EntityDimensions standing = entity.getDimensions(Pose.STANDING);
        EntityDimensions fallback = baby == 1 ? standing : base;
        if (baby == 1 || !same(standing, base)) this.addDim(id, baby, -1, standing);
        if (baby == 0 && !same(standing, base)) fallback = standing;
        for (Pose pose : Pose.values()) {
            EntityDimensions dim = entity.getDimensions(pose);
            if (!same(dim, fallback)) this.addDim(id, baby, pose.id(), dim);
        }
    }

    private void extractDimensions(final int id, final EntityType<?> type, final Entity entity) {
        this.variantRows(id, 0, type, entity);
        if (!(entity instanceof Mob mob) || entity instanceof net.minecraft.world.entity.player.Player) return;
        // baby: the synched data item that makes isBaby() true
        try {
            mob.setBaby(true);
        } catch (RuntimeException e) {
            return;
        }
        if (!mob.isBaby()) return;
        List<SynchedEntityData.DataValue<?>> dirty = mob.getEntityData().packDirty();
        if (dirty == null) return;
        int index = -1;
        for (SynchedEntityData.DataValue<?> value : dirty) {
            // the baby item is the boolean item that setBaby(true) changed to true
            if (value.serializer() == EntityDataSerializers.BOOLEAN && Boolean.TRUE.equals(value.value())) {
                index = value.id();
            }
        }
        if (index < 0) {
            System.err.println("baby without a boolean item: " + type);
            return;
        }
        if (this.babyRows++ > 0) this.babies.append(",\n");
        this.babies.append("    [").append(id).append(',').append(index).append(',').append(q("boolean")).append(']');
        this.variantRows(id, 1, type, mob);
    }

    static final int IR_NOT_SUCCESS = 0;
    static final int IR_SUCCESS = 2;           /* Success, SwingSource.PREDICTED */
    static final int IR_SUCCESS_SERVER = 3;    /* Success, SwingSource.SERVER_ONLY */
    static final int IR_CONSUME = 4;           /* Success, SwingSource.NONE */
    static final int IR_SHRINK = 8;            /* the held stack lost one item locally */
    static final int IR_REFUSE = 16;           /* the client changes state the C port does not track */
    static final int IR_ERROR = 32;            /* the interaction needs more than the oracle level */

    private static int resultCode(final InteractionResult result) {
        if (result instanceof InteractionResult.Success success) {
            return switch (success.swingSource()) {
                case PREDICTED -> IR_SUCCESS;
                case SERVER_ONLY -> IR_SUCCESS_SERVER;
                case NONE -> IR_CONSUME;
            };
        }
        return IR_NOT_SUCCESS;
    }

    /** The state of the entity and the player that a client side interaction could change and the
     * C port would have to reproduce (the held item is compared separately). */
    private static String snapshot(final Entity entity, final Player player) {
        StringBuilder sb = new StringBuilder();
        sb.append(entity.getEntityData().getNonDefaultValues());
        sb.append(';').append(entity.getPassengers().size()).append(';').append(player.isPassenger());
        sb.append(';').append(entity.getPose()).append(';').append(entity.isInvisible());
        if (entity instanceof LivingEntity living) {
            for (EquipmentSlot slot : EquipmentSlot.VALUES) sb.append(';').append(living.getItemBySlot(slot));
            sb.append(';').append(living.getHealth());
        }
        sb.append(';').append(entity.position()).append(';').append(player.position());
        sb.append(';').append(player.getDeltaMovement()).append(';').append(entity.getDeltaMovement());
        return sb.toString();
    }

    private static final int VARIANTS = 5;

    /** A state the client tracks only partly or not at all, applied through the setters the class
     * declares. Returns false when the entity has no such state. */
    private static boolean applyVariant(final Entity entity, final int variant) {
        try {
            switch (variant) {
                case 1 -> {
                    return invoke(entity, "setSheared", new Class<?>[] {boolean.class}, true);
                }
                case 2 -> {
                    return invoke(entity, "setTame", new Class<?>[] {boolean.class, boolean.class}, true, false)
                        || invoke(entity, "setTamed", new Class<?>[] {boolean.class}, true);
                }
                case 3 -> {
                    if (!(entity instanceof LivingEntity living) || !living.canUseSlot(EquipmentSlot.SADDLE)) return false;
                    living.setItemSlot(EquipmentSlot.SADDLE, new ItemStack(net.minecraft.world.item.Items.SADDLE));
                    return true;
                }
                case 4 -> {
                    if (!(entity instanceof LivingEntity)) return false;
                    entity.setPose(Pose.SLEEPING);
                    return true;
                }
                default -> {
                    return false;
                }
            }
        } catch (RuntimeException | Error e) {
            return false;
        }
    }

    private static boolean invoke(final Entity entity, final String name, final Class<?>[] types, final Object... args) {
        for (Class<?> k = entity.getClass(); k != null && k != Object.class; k = k.getSuperclass()) {
            try {
                java.lang.reflect.Method m = k.getDeclaredMethod(name, types);
                m.setAccessible(true);
                m.invoke(entity, args);
                return true;
            } catch (NoSuchMethodException e) {
                // keep walking up
            } catch (ReflectiveOperationException e) {
                return false;
            }
        }
        return false;
    }

    private Entity freshEntity(final EntityType<?> type, final int baby, final int variant) {
        Entity entity = this.create(type);
        if (entity == null) return null;
        if (baby == 1) {
            if (!(entity instanceof Mob mob) || entity instanceof Player) return null;
            mob.setBaby(true);
            if (!mob.isBaby()) return null;
        }
        entity.setPos(0.0, 64.0, 0.0);
        entity.setId(2);
        if (variant != 0 && !applyVariant(entity, variant)) return null;
        return entity;
    }

    /** Player.interactOn on a client level for every item: the result code of each item. */
    private int[] interactCodes(final EntityType<?> type, final int baby, final int sneak, final int variant) {
        int items = BuiltInRegistries.ITEM.size();
        Entity entity = this.freshEntity(type, baby, variant);
        if (entity == null) return null;
        OraclePlayer player = new OraclePlayer(this.level);
        player.setPos(0.0, 64.0, 1.0);
        player.setShiftKeyDown(sneak == 1);
        int[] codes = new int[items];
        for (int item = 0; item < items; item++) {
            ItemStack stack = new ItemStack(BuiltInRegistries.ITEM.byId(item));
            int code;
            try {
                player.setItemInHand(InteractionHand.MAIN_HAND, stack);
                ItemStack before = stack.copy();
                String stateBefore = snapshot(entity, player);
                InteractionResult result = player.interactOn(entity, InteractionHand.MAIN_HAND, new Vec3(0.0, 0.5, 0.0));
                code = resultCode(result);
                ItemStack after = player.getItemInHand(InteractionHand.MAIN_HAND);
                boolean shrink = after.getCount() == before.getCount() - 1
                    && ItemStack.isSameItemSameComponents(after.isEmpty() ? before : after, before);
                if (shrink) {
                    code |= IR_SHRINK;
                } else if (!ItemStack.matches(before, after)) {
                    code |= IR_REFUSE;
                }
                if (!stateBefore.equals(snapshot(entity, player))) code |= IR_REFUSE;
            } catch (RuntimeException | Error e) {
                code = IR_ERROR;
            }
            codes[item] = code;
            if (entity.isRemoved() || (code & (IR_REFUSE | IR_ERROR)) != 0) {
                // the entity may be in an unknown state now: start over from a fresh one
                entity = this.freshEntity(type, baby, variant);
                player = new OraclePlayer(this.level);
                player.setPos(0.0, 64.0, 1.0);
                player.setShiftKeyDown(sneak == 1);
            }
        }
        return codes;
    }

    /** The interaction table per (type, baby, sneak): the result class most items share (default)
     * and the items that differ. A type whose table changes with a state the client does not track
     * (sheared, tamed, saddled, sleeping) is listed in interact_stateful: the C port refuses it.
     * Anything the C port cannot reproduce (the client changed the entity's synched data, equipment,
     * passengers or the player's vehicle, damaged the held item, or threw) is IR_REFUSE or IR_ERROR. */
    private void extractInteract(final int id, final EntityType<?> type) {
        int items = BuiltInRegistries.ITEM.size();
        for (int baby = 0; baby < 2; baby++) {
            for (int sneak = 0; sneak < 2; sneak++) {
                int[] codes = this.interactCodes(type, baby, sneak, 0);
                if (codes == null) break;
                if (baby == 0 && sneak == 0) {
                    for (int variant = 1; variant < VARIANTS; variant++) {
                        int[] other = this.interactCodes(type, baby, sneak, variant);
                        if (other != null && !java.util.Arrays.equals(codes, other)) {
                            if (this.statefulRows++ > 0) this.stateful.append(",\n");
                            this.stateful.append("    [").append(id).append(',').append(variant).append(']');
                        }
                    }
                }
                int[] histogram = new int[64];
                for (int code : codes) histogram[code]++;
                int def = 0;
                for (int c = 1; c < 64; c++) if (histogram[c] > histogram[def]) def = c;
                if (this.interactRows++ > 0) this.interact.append(",\n");
                this.interact.append("    [").append(id).append(',').append(baby).append(',').append(sneak)
                    .append(',').append(def).append(",[");
                boolean first = true;
                for (int item = 0; item < items; item++) {
                    if (codes[item] == def) continue;
                    if (!first) this.interact.append(',');
                    first = false;
                    this.interact.append('[').append(item).append(',').append(codes[item]).append(']');
                }
                this.interact.append("]]");
            }
        }
    }

    private static boolean same(final EntityDimensions a, final EntityDimensions b) {
        return Float.floatToRawIntBits(a.width()) == Float.floatToRawIntBits(b.width())
            && Float.floatToRawIntBits(a.height()) == Float.floatToRawIntBits(b.height())
            && Float.floatToRawIntBits(a.eyeHeight()) == Float.floatToRawIntBits(b.eyeHeight())
            && a.fixed() == b.fixed();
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
            System.err.println("usage: ExtractEntity <output.json>");
            System.exit(2);
        }
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        RegistryAccess.Frozen registries = loadRegistries();
        Holder<DimensionType> overworld = registries.lookupOrThrow(Registries.DIMENSION_TYPE).getOrThrow(BuiltinDimensionTypes.OVERWORLD);
        new ExtractEntity(new OracleLevel(registries, overworld)).run(Path.of(args[0]));
        System.exit(0);
    }
}
