/*
 * O1 oracle of the HIGH entity models (render.m, "ENTITY MODELS" region),
 * protocol 777 (Minecraft 26.3). Runs Mojang's 26.3 model classes and writes
 * tests/fixtures/entitymodel/entitymodel.trace, which tests/high_entity_test.c
 * replays against the C port. Only numbers are written; no Mojang code or
 * asset is stored.
 *
 *   geom   every layer of tools/entity_model_oracle/layers.txt, baked by
 *          LayerDefinition.bakeRoot(): per part (path, initial pose) the
 *          polygons of every cube (4 vertices x y z u v, normal)
 *   anim   per (model class, render state) the pose of every part after
 *          Model.setupAnim(state) for random render states: the state fields
 *          that were set are written (float bits / int / 0 1) so the C test
 *          sets the same ones
 *
 * Floats are written as 8 hex digits of Float.floatToRawIntBits.
 *
 * Usage: EntityModelOracle <layers.txt> <output.trace>
 */

import java.lang.reflect.Constructor;
import java.lang.reflect.Field;
import java.lang.reflect.Modifier;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import java.util.Random;
import java.util.TreeMap;
import net.minecraft.SharedConstants;
import net.minecraft.client.model.Model;
import net.minecraft.client.model.geom.LayerDefinitions;
import net.minecraft.client.model.geom.ModelLayerLocation;
import net.minecraft.client.model.geom.ModelPart;
import net.minecraft.client.model.geom.builders.LayerDefinition;
import net.minecraft.server.Bootstrap;

public final class EntityModelOracle {
    private final StringBuilder out = new StringBuilder();
    private final Map<String, LayerDefinition> layers = new TreeMap<>();

    private static String f(final float value) {
        return String.format("%08x", Float.floatToRawIntBits(value));
    }

    @SuppressWarnings("unchecked")
    private static TreeMap<String, ModelPart> children(final ModelPart p) throws Exception {
        Field fld = ModelPart.class.getDeclaredField("children");
        fld.setAccessible(true);
        return new TreeMap<>((Map<String, ModelPart>)fld.get(p));
    }

    /* ---------------------------------------------------------------- geometry */

    private void geomPart(final String path, final ModelPart p) throws Exception {
        out.append("part ").append(path.isEmpty() ? "-" : path).append(' ').append(f(p.x)).append(' ').append(f(p.y)).append(' ')
            .append(f(p.z)).append(' ').append(f(p.xRot)).append(' ').append(f(p.yRot)).append(' ').append(f(p.zRot)).append(' ')
            .append(f(p.xScale)).append(' ').append(f(p.yScale)).append(' ').append(f(p.zScale)).append('\n');
        Field cf = ModelPart.class.getDeclaredField("cubes");
        cf.setAccessible(true);
        List<?> cubes = (List<?>)cf.get(p);
        for (Object o : cubes) {
            ModelPart.Cube cube = (ModelPart.Cube)o;
            out.append("cube ").append(cube.polygons.length).append('\n');
            for (ModelPart.Polygon poly : cube.polygons) {
                out.append("poly");
                for (ModelPart.Vertex v : poly.vertices()) {
                    out.append(' ').append(f(v.x())).append(' ').append(f(v.y())).append(' ').append(f(v.z())).append(' ')
                        .append(f(v.u())).append(' ').append(f(v.v()));
                }
                out.append(' ').append(f(poly.normal().x())).append(' ').append(f(poly.normal().y())).append(' ')
                    .append(f(poly.normal().z())).append('\n');
            }
        }
        for (Map.Entry<String, ModelPart> e : children(p).entrySet()) {
            geomPart(path.isEmpty() ? e.getKey() : path + "/" + e.getKey(), e.getValue());
        }
    }

    private void geometry(final List<String> keys) throws Exception {
        out.append("# geom: layer <key>; part <path> pose x y z rx ry rz sx sy sz; cube <npoly>; poly 4 x (x y z u v) normal\n");
        for (String key : keys) {
            LayerDefinition def = layers.get(key);
            if (def == null) throw new IllegalStateException("no layer " + key);
            out.append("layer ").append(key).append('\n');
            geomPart("", def.bakeRoot());
        }
    }

    /* -------------------------------------------------------------------- anim */

    private static Field find(final Class<?> c, final String name) {
        for (Class<?> k = c; k != null; k = k.getSuperclass()) {
            try {
                Field fld = k.getDeclaredField(name);
                fld.setAccessible(true);
                return fld;
            } catch (NoSuchFieldException e) {
                // next
            }
        }
        return null;
    }

    private static List<Field> instanceFields(final Class<?> c) {
        List<Field> all = new ArrayList<>();
        for (Class<?> k = c; k != null && k != Object.class; k = k.getSuperclass()) {
            for (Field fld : k.getDeclaredFields()) {
                if (Modifier.isStatic(fld.getModifiers())) continue;
                if (Modifier.isFinal(fld.getModifiers()) && fld.getType() != float[].class && fld.getType() != net.minecraft.world.entity.AnimationState.class
                    && fld.getType() != net.minecraft.world.entity.boss.enderdragon.DragonFlightHistory.class) continue;
                fld.setAccessible(true);
                all.add(fld);
            }
        }
        return all;
    }

    /** Random value of a state field by name; NaN when the field keeps its default. */
    private static float floatFor(final String name, final Random r) {
        switch (name) {
            case "xRot": return (r.nextFloat() - 0.5F) * 150.0F;
            case "yRot": return (r.nextFloat() - 0.5F) * 120.0F;
            case "bodyRot": case "wornHeadAnimationPos": return Float.NaN;
            case "walkAnimationPos": return r.nextFloat() * 40.0F;
            case "partialTicks": return r.nextFloat();
            case "xHeadRots": return (r.nextFloat() - 0.5F) * 120.0F;
            case "yHeadRots": return (r.nextFloat() - 0.5F) * 360.0F;
            case "peekAmount": return r.nextFloat();
            case "flapTime": return r.nextFloat() * 6.0F;
            case "invulnerableTicks": return r.nextInt(3) == 0 ? 0.0F : r.nextFloat() * 220.0F;
            case "yHeadRot": case "yBodyRot": return (r.nextFloat() - 0.5F) * 360.0F;
            case "walkAnimationSpeed": return r.nextFloat();
            case "ageInTicks": return r.nextFloat() * 400.0F;
            case "scale": case "ageScale": return 0.6F + r.nextFloat();
            case "deathTime": case "boundingBoxWidth": case "boundingBoxHeight": case "eyeHeight": case "shadowRadius":
                return Float.NaN;
            case "x": case "y": case "z": case "distanceToCameraSq": return Float.NaN;
            default: return r.nextFloat() * 2.0F - 0.5F;
        }
    }

    private void anim(final String name, final String layerKey, final String modelClass, final String stateClass, final int cases) throws Exception {
        LayerDefinition def = layers.get(layerKey);
        if (def == null) throw new IllegalStateException("no layer " + layerKey);
        Class<?> mc = Class.forName(modelClass);
        Class<?> sc = Class.forName(stateClass);
        Constructor<?> ctor = null;
        for (Constructor<?> c : mc.getConstructors()) {
            if (c.getParameterCount() == 1 && c.getParameterTypes()[0] == ModelPart.class) ctor = c;
        }
        if (ctor == null) throw new IllegalStateException("no ModelPart constructor in " + modelClass);
        for (int n = 0; n < cases; n++) {
            Random r = new Random(1234L + 7919L * name.hashCode() + n);
            ModelPart root = def.bakeRoot();
            @SuppressWarnings("unchecked")
            Model<Object> model = (Model<Object>)ctor.newInstance(root);
            Object state = sc.getConstructor().newInstance();
            StringBuilder st = new StringBuilder();
            for (Field fld : instanceFields(sc)) {
                Class<?> t = fld.getType();
                if (t == float.class) {
                    float v = floatFor(fld.getName(), r);
                    if (Float.isNaN(v)) continue;
                    fld.setFloat(state, v);
                    st.append(' ').append(fld.getName()).append('=').append(f(v));
                } else if (t == boolean.class) {
                    boolean v = r.nextInt(3) == 0;
                    if (n == 0) v = false;
                    fld.setBoolean(state, v);
                    st.append(' ').append(fld.getName()).append('=').append(v ? 1 : 0);
                } else if (t == int.class) {
                    int v = r.nextInt(4);
                    fld.setInt(state, v);
                    st.append(' ').append(fld.getName()).append('=').append(v);
                } else if (t == double.class) {
                    double v = fld.getName().equals("distanceToEgg") ? r.nextDouble() * 900.0 : Double.NaN;
                    if (Double.isNaN(v)) continue;
                    fld.setDouble(state, v);
                    st.append(' ').append(fld.getName()).append('=').append(String.format("%016x", Double.doubleToRawLongBits(v)));
                } else if (t == float[].class) {
                    float[] arr = (float[])fld.get(state);
                    for (int i = 0; i < arr.length; i++) {
                        arr[i] = floatFor(fld.getName(), r);
                        st.append(' ').append(fld.getName()).append('_').append(i).append('=').append(f(arr[i]));
                    }
                } else if (t == net.minecraft.world.entity.AnimationState.class) {
                    /* a started animation: its start tick (-1 stays stopped); the C side starts the same keyframe clock */
                    net.minecraft.world.entity.AnimationState as = (net.minecraft.world.entity.AnimationState)fld.get(state);
                    int start = r.nextInt(3) == 0 && n > 0 ? r.nextInt(60) : -1;
                    if (start >= 0) as.start(start);
                    st.append(' ').append(fld.getName()).append('=').append(start);
                } else if (t == net.minecraft.world.entity.boss.enderdragon.DragonFlightHistory.class) {
                    net.minecraft.world.entity.boss.enderdragon.DragonFlightHistory h = (net.minecraft.world.entity.boss.enderdragon.DragonFlightHistory)fld.get(state);
                    int total = 64 + r.nextInt(40);
                    for (int i = 0; i < total; i++) h.record(64.0 + r.nextDouble() * 6.0 - i * 0.01, (r.nextFloat() - 0.5F) * 360.0F);
                    for (int d = 0; d < 64; d++) {
                        net.minecraft.world.entity.boss.enderdragon.DragonFlightHistory.Sample sm = h.get(d);
                        st.append(" hist_").append(d).append('=').append(String.format("%016x", Double.doubleToRawLongBits(sm.y()))).append(',').append(f(sm.yRot()));
                    }
                }
            }
            model.setupAnim(state);
            out.append("anim ").append(name).append(' ').append(layerKey).append('\n');
            out.append("state").append(st).append('\n');
            poses("", root);
        }
    }

    private void poses(final String path, final ModelPart p) throws Exception {
        out.append("pose ").append(path.isEmpty() ? "-" : path).append(' ').append(f(p.x)).append(' ').append(f(p.y)).append(' ')
            .append(f(p.z)).append(' ').append(f(p.xRot)).append(' ').append(f(p.yRot)).append(' ').append(f(p.zRot)).append(' ')
            .append(f(p.xScale)).append(' ').append(f(p.yScale)).append(' ').append(f(p.zScale)).append('\n');
        for (Map.Entry<String, ModelPart> e : children(p).entrySet()) {
            poses(path.isEmpty() ? e.getKey() : path + "/" + e.getKey(), e.getValue());
        }
    }

    /* ------------------------------------------------------------ synched data */

    private void meta(final String cls, final String field) throws Exception {
        Class<?> c = Class.forName("net.minecraft.world.entity." + cls);
        Field fld = c.getDeclaredField(field);
        fld.setAccessible(true);
        net.minecraft.network.syncher.EntityDataAccessor<?> acc = (net.minecraft.network.syncher.EntityDataAccessor<?>)fld.get(null);
        out.append("meta ").append(cls).append('.').append(field).append(' ').append(acc.id()).append('\n');
    }

    private void metas() throws Exception {
        out.append("# meta: <entity class>.<DATA accessor> <index in the entity's synched data>; regs: id order of builtin registries\n");
        String[][] list = {
            {"Entity", "DATA_SHARED_FLAGS_ID"}, {"Entity", "DATA_POSE"}, {"LivingEntity", "DATA_LIVING_ENTITY_FLAGS"},
            {"LivingEntity", "DATA_HEALTH_ID"}, {"Mob", "DATA_MOB_FLAGS_ID"}, {"AgeableMob", "DATA_BABY_ID"},
            {"animal.sheep.Sheep", "DATA_WOOL_ID"}, {"monster.Creeper", "DATA_SWELL_DIR"}, {"monster.Creeper", "DATA_IS_POWERED"},
            {"monster.Creeper", "DATA_IS_IGNITED"}, {"animal.pig.Pig", "DATA_VARIANT_ID"}, {"animal.cow.Cow", "DATA_VARIANT_ID"},
            {"animal.chicken.Chicken", "DATA_VARIANT_ID"}, {"animal.cow.MushroomCow", "DATA_TYPE"},
            {"npc.villager.AbstractVillager", "DATA_UNHAPPY_COUNTER"}, {"npc.villager.Villager", "DATA_VILLAGER_DATA"},
            {"monster.zombie.ZombieVillager", "DATA_VILLAGER_DATA"}, {"monster.zombie.Zombie", "DATA_BABY_ID"},
            {"monster.spider.Spider", "DATA_FLAGS_ID"}, {"monster.skeleton.Bogged", "DATA_SHEARED"},
            {"TamableAnimal", "DATA_FLAGS_ID"}, {"animal.wolf.Wolf", "DATA_VARIANT_ID"}, {"monster.Ghast", "DATA_IS_CHARGING"},
            {"monster.Phantom", "ID_SIZE"}, {"monster.cubemob.AbstractCubeMob", "ID_SIZE"}, {"monster.Enderman", "DATA_CREEPY"},
            {"animal.polarbear.PolarBear", "DATA_STANDING_ID"},
            {"boss.wither.WitherBoss", "DATA_TARGET_A"}, {"boss.wither.WitherBoss", "DATA_TARGET_B"}, {"boss.wither.WitherBoss", "DATA_TARGET_C"},
            {"boss.wither.WitherBoss", "DATA_ID_INV"}, {"monster.Guardian", "DATA_ID_MOVING"}, {"monster.Guardian", "DATA_ID_ATTACK_TARGET"},
            {"monster.Shulker", "DATA_ATTACH_FACE_ID"}, {"monster.Shulker", "DATA_PEEK_ID"}, {"monster.Shulker", "DATA_COLOR_ID"},
            {"boss.enderdragon.EnderDragon", "DATA_PHASE"}, {"monster.warden.Warden", "CLIENT_ANGER_LEVEL"},
            {"boss.enderdragon.EndCrystal", "DATA_BEAM_TARGET"}, {"boss.enderdragon.EndCrystal", "DATA_SHOW_BOTTOM"},
            {"projectile.hurtingprojectile.WitherSkull", "DATA_DANGEROUS"},
        };
        for (String[] m : list) meta(m[0], m[1]);
        for (net.minecraft.world.entity.npc.villager.VillagerProfession p : net.minecraft.core.registries.BuiltInRegistries.VILLAGER_PROFESSION) {
            out.append("reg villager_profession ").append(net.minecraft.core.registries.BuiltInRegistries.VILLAGER_PROFESSION.getId(p))
                .append(' ').append(net.minecraft.core.registries.BuiltInRegistries.VILLAGER_PROFESSION.getKey(p)).append('\n');
        }
        for (net.minecraft.world.entity.npc.villager.VillagerType t : net.minecraft.core.registries.BuiltInRegistries.VILLAGER_TYPE) {
            out.append("reg villager_type ").append(net.minecraft.core.registries.BuiltInRegistries.VILLAGER_TYPE.getId(t))
                .append(' ').append(net.minecraft.core.registries.BuiltInRegistries.VILLAGER_TYPE.getKey(t)).append('\n');
        }
    }

    private static final String M = "net.minecraft.client.model.";
    private static final String S = "net.minecraft.client.renderer.entity.state.";

    private void allAnims() throws Exception {
        out.append("# anim: anim <case> <layer>; state name=value ...; pose <path> x y z rx ry rz sx sy sz (every part, children sorted)\n");
        List<String[]> specs = new ArrayList<>();
        Path list = Path.of(System.getProperty("entity.anims", "tools/entity_model_oracle/anims.txt"));
        for (String line : Files.readAllLines(list, StandardCharsets.UTF_8)) {
            line = line.trim();
            if (line.isEmpty() || line.startsWith("#")) continue;
            specs.add(line.split("\\s+"));
        }
        for (String[] s : specs) {
            // case layer modelClass stateClass
            anim(s[0], s[1], s[2].startsWith("net.") ? s[2] : M + s[2], s[3].startsWith("net.") ? s[3] : S + s[3], 6);
        }
    }

    public static void main(final String[] args) throws Exception {
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        EntityModelOracle o = new EntityModelOracle();
        for (Map.Entry<ModelLayerLocation, LayerDefinition> e : LayerDefinitions.createRoots().entrySet()) {
            o.layers.put(e.getKey().toString(), e.getValue());
        }
        List<String> keys = new ArrayList<>();
        for (String line : Files.readAllLines(Path.of(args[0]), StandardCharsets.UTF_8)) {
            line = line.trim();
            if (line.isEmpty() || line.startsWith("#")) continue;
            keys.add(line.split("\\s+")[0]);
        }
        o.out.append("mcentitymodel 1\nkind entitymodel\nprotocol 777\n");
        o.geometry(keys);
        o.metas();
        o.allAnims();
        Files.writeString(Path.of(args[1]), o.out.toString(), StandardCharsets.UTF_8);
        System.out.println("entity model oracle: " + keys.size() + " layers");
    }
}
