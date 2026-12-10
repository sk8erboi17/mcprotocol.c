import java.io.InputStream;
import java.io.PrintStream;
import java.lang.classfile.ClassFile;
import java.lang.classfile.ClassTransform;
import java.lang.classfile.CodeBuilder;
import java.lang.classfile.CodeElement;
import java.lang.classfile.CodeTransform;
import java.lang.classfile.Opcode;
import java.lang.classfile.instruction.InvokeInstruction;
import java.lang.constant.ClassDesc;
import java.lang.constant.MethodTypeDesc;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.atomic.AtomicLong;
import java.util.function.Function;
import net.minecraft.SharedConstants;
import net.minecraft.client.multiplayer.ClientLevel;
import net.minecraft.client.particle.*;
import net.minecraft.client.renderer.texture.TextureAtlasSprite;
import net.minecraft.core.BlockPos;
import net.minecraft.core.particles.*;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.server.Bootstrap;
import net.minecraft.util.RandomSource;
import net.minecraft.world.level.LightLayer;
import net.minecraft.world.level.block.Blocks;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.material.FluidState;
import net.minecraft.world.phys.AABB;
import net.minecraft.world.phys.shapes.CollisionContext;
import net.minecraft.world.phys.shapes.Shapes;
import net.minecraft.world.phys.shapes.VoxelShape;

/* The random source of each particle is seeded by the clock in vanilla (Particle.random = RandomSource.create()),
 * so the classes of net.minecraft.client.particle are loaded here by a loader that rewrites that one call to
 * nextRandom(): a fixed seed per creation index (4001 + 7919 k), which the C port uses as well.
 *
 * Oracle of the HIGH particle system (tests/fixtures/particle/particle.txt): the real 26.3 particle classes
 * (net.minecraft.client.particle, through the provider each type is registered with in ParticleResources)
 * run in a tiny stand-in for ParticleEngine over a flat world, from fixed seeds. Each scenario spawns one
 * particle and ticks the engine; the state of every live particle (position, velocity, age, colour, alpha,
 * the quad size, the sprite, the light) is written for a few ticks, and for each particle the 48 bit state of
 * its own random source right after the constructor (the C port derives the seed from it, so its draws are
 * checked too). A ClientLevel without constructor (Unsafe.allocateInstance) overrides what the particles read:
 * blocks, fluids, collisions, light, addParticle. Sprites are numbered stand-ins (three per set). */
public class ParticleOracle {
    static sun.misc.Unsafe U;
    static final int NSPR = 3;
    static TextureAtlasSprite[] SPR = new TextureAtlasSprite[NSPR];
    static final SpriteSet SET = new SpriteSet() {
        public TextureAtlasSprite get(final int index, final int max) { return SPR[index * (NSPR - 1) / max]; }
        public TextureAtlasSprite get(final RandomSource random) { return SPR[random.nextInt(NSPR)]; }
        public TextureAtlasSprite first() { return SPR[0]; }
    };
    static final Map<ParticleType<?>, Function<SpriteSet, ParticleProvider<?>>> PROV = new HashMap<>();
    static Lvl lvl;
    static RandomSource engRnd;
    static List<Particle> parts = new ArrayList<>();
    static List<Particle> pending = new ArrayList<>();
    static List<Particle> all = new ArrayList<>();      // creation order
    static PrintStream out;
    static long seedCtr;
    static int water;                                    // the world of the scenario: 0 floor only, 1 water above the floor

    public static RandomSource staticRandom() { return RandomSource.create(777L); }
    public static RandomSource nextRandom() { return RandomSource.create(4001L + 7919L * seedCtr++); }

    static class L extends ClassLoader {
        L(final ClassLoader parent) { super("oracle", parent); }

        static CodeTransform replaceCreate(final String method) {
            return (CodeBuilder b, CodeElement e) -> {
                if (e instanceof InvokeInstruction i && i.opcode() == Opcode.INVOKESTATIC
                    && i.owner().asInternalName().equals("net/minecraft/util/RandomSource") && i.name().equalsString("create")
                    && i.typeSymbol().parameterCount() == 0) {
                    b.invokestatic(ClassDesc.of("ParticleOracle"), method, MethodTypeDesc.of(ClassDesc.of("net.minecraft.util.RandomSource")));
                } else {
                    b.with(e);
                }
            };
        }

        /* the static initializers (SpellParticle.RANDOM) get one fixed seed, every other call the next creation seed */
        static byte[] patch(final byte[] in) {
            ClassFile cf = ClassFile.of();
            byte[] once = cf.transformClass(cf.parse(in),
                ClassTransform.transformingMethodBodies(mm -> mm.methodName().equalsString("<clinit>"), replaceCreate("staticRandom")));
            return cf.transformClass(cf.parse(once),
                ClassTransform.transformingMethodBodies(mm -> !mm.methodName().equalsString("<clinit>"), replaceCreate("nextRandom")));
        }

        @Override protected Class<?> loadClass(final String n, final boolean resolve) throws ClassNotFoundException {
            synchronized (getClassLoadingLock(n)) {
                Class<?> c = findLoadedClass(n);
                if (c == null && ((n.startsWith("net.minecraft.client.particle.") && !n.contains("ParticleEngine") && !n.contains("ParticleResources")) || n.equals("ParticleOracle") || n.startsWith("ParticleOracle$"))) {
                    try (InputStream is = getParent().getResourceAsStream(n.replace('.', '/') + ".class")) {
                        if (is != null) {
                            byte[] b = is.readAllBytes();
                            if (n.startsWith("net.minecraft")) b = patch(b);
                            c = defineClass(n, b, 0, b.length);
                        }
                    } catch (java.io.IOException ex) { throw new ClassNotFoundException(n, ex); }
                }
                return c != null ? c : super.loadClass(n, resolve);
            }
        }
    }

    @SuppressWarnings({"unchecked", "rawtypes"})
    static void reg(final ParticleType type, final Function<SpriteSet, ParticleProvider<?>> f) { PROV.put(type, f); }

    static void registerAll() {
        reg(ParticleTypes.ANGRY_VILLAGER, HeartParticle.AngryVillagerProvider::new);
        reg(ParticleTypes.BUBBLE, BubbleParticle.Provider::new);
        reg(ParticleTypes.BUBBLE_COLUMN_UP, BubbleColumnUpParticle.Provider::new);
        reg(ParticleTypes.BUBBLE_POP, BubblePopParticle.Provider::new);
        reg(ParticleTypes.SULFUR_BUBBLES, SulfurBubbleParticle.Provider::new);
        reg(ParticleTypes.NOXIOUS_GAS, NoxiousGasParticle.Provider::new);
        reg(ParticleTypes.GEYSER_BASE, GeyserBaseParticle.Provider::new);
        reg(ParticleTypes.GEYSER_POOF, GeyserBaseParticle.Provider::new);
        reg(ParticleTypes.GEYSER_PLUME, GeyserPlumeParticle.Provider::new);
        reg(ParticleTypes.CAMPFIRE_COSY_SMOKE, CampfireSmokeParticle.CosyProvider::new);
        reg(ParticleTypes.CAMPFIRE_SIGNAL_SMOKE, CampfireSmokeParticle.SignalProvider::new);
        reg(ParticleTypes.CLOUD, PlayerCloudParticle.Provider::new);
        reg(ParticleTypes.COMPOSTER, SuspendedTownParticle.ComposterFillProvider::new);
        reg(ParticleTypes.COPPER_FIRE_FLAME, FlameParticle.Provider::new);
        reg(ParticleTypes.CRIT, CritParticle.Provider::new);
        reg(ParticleTypes.CURRENT_DOWN, WaterCurrentDownParticle.Provider::new);
        reg(ParticleTypes.DAMAGE_INDICATOR, CritParticle.DamageIndicatorProvider::new);
        reg(ParticleTypes.DRAGON_BREATH, DragonBreathParticle.Provider::new);
        reg(ParticleTypes.DOLPHIN, SuspendedTownParticle.DolphinSpeedProvider::new);
        reg(ParticleTypes.DRIPPING_LAVA, DripParticle.LavaHangProvider::new);
        reg(ParticleTypes.FALLING_LAVA, DripParticle.LavaFallProvider::new);
        reg(ParticleTypes.LANDING_LAVA, DripParticle.LavaLandProvider::new);
        reg(ParticleTypes.DRIPPING_WATER, DripParticle.WaterHangProvider::new);
        reg(ParticleTypes.FALLING_WATER, DripParticle.WaterFallProvider::new);
        reg(ParticleTypes.DUST, DustParticle.Provider::new);
        reg(ParticleTypes.DUST_COLOR_TRANSITION, DustColorTransitionParticle.Provider::new);
        reg(ParticleTypes.EFFECT, SpellParticle.InstantProvider::new);
        reg(ParticleTypes.ENCHANTED_HIT, CritParticle.MagicProvider::new);
        reg(ParticleTypes.ENCHANT, FlyTowardsPositionParticle.EnchantProvider::new);
        reg(ParticleTypes.END_ROD, EndRodParticle.Provider::new);
        reg(ParticleTypes.ENTITY_EFFECT, SpellParticle.MobEffectProvider::new);
        reg(ParticleTypes.EXPLOSION, HugeExplosionParticle.Provider::new);
        reg(ParticleTypes.SONIC_BOOM, SonicBoomParticle.Provider::new);
        reg(ParticleTypes.FALLING_DUST, FallingDustParticle.Provider::new);
        reg(ParticleTypes.GUST, GustParticle.Provider::new);
        reg(ParticleTypes.SMALL_GUST, GustParticle.SmallProvider::new);
        reg(ParticleTypes.FIREWORK, FireworkParticles.SparkProvider::new);
        reg(ParticleTypes.FISHING, WakeParticle.Provider::new);
        reg(ParticleTypes.FLAME, FlameParticle.Provider::new);
        reg(ParticleTypes.INFESTED, SpellParticle.Provider::new);
        reg(ParticleTypes.SCULK_SOUL, EmissiveRisingParticle.EmissiveProvider::new);
        reg(ParticleTypes.SCULK_CHARGE, SculkChargeParticle.Provider::new);
        reg(ParticleTypes.SCULK_CHARGE_POP, SculkChargePopParticle.Provider::new);
        reg(ParticleTypes.SOUL, EmissiveRisingParticle.Provider::new);
        reg(ParticleTypes.SOUL_FIRE_FLAME, FlameParticle.Provider::new);
        reg(ParticleTypes.FLASH, FireworkParticles.FlashProvider::new);
        reg(ParticleTypes.HAPPY_VILLAGER, SuspendedTownParticle.HappyVillagerProvider::new);
        reg(ParticleTypes.HEART, HeartParticle.Provider::new);
        reg(ParticleTypes.INSTANT_EFFECT, SpellParticle.InstantProvider::new);
        reg(ParticleTypes.LARGE_SMOKE, LargeSmokeParticle.Provider::new);
        reg(ParticleTypes.LAVA, LavaParticle.Provider::new);
        reg(ParticleTypes.MYCELIUM, SuspendedTownParticle.Provider::new);
        reg(ParticleTypes.NAUTILUS, FlyTowardsPositionParticle.NautilusProvider::new);
        reg(ParticleTypes.NOTE, NoteParticle.Provider::new);
        reg(ParticleTypes.POOF, ExplodeParticle.Provider::new);
        reg(ParticleTypes.PORTAL, PortalParticle.Provider::new);
        reg(ParticleTypes.RAIN, WaterDropParticle.Provider::new);
        reg(ParticleTypes.SMOKE, SmokeParticle.Provider::new);
        reg(ParticleTypes.WHITE_SMOKE, WhiteSmokeParticle.Provider::new);
        reg(ParticleTypes.SNEEZE, PlayerCloudParticle.SneezeProvider::new);
        reg(ParticleTypes.SNOWFLAKE, SnowflakeParticle.Provider::new);
        reg(ParticleTypes.SPIT, SpitParticle.Provider::new);
        reg(ParticleTypes.SWEEP_ATTACK, AttackSweepParticle.Provider::new);
        reg(ParticleTypes.TOTEM_OF_UNDYING, TotemParticle.Provider::new);
        reg(ParticleTypes.SQUID_INK, SquidInkParticle.Provider::new);
        reg(ParticleTypes.UNDERWATER, SuspendedParticle.UnderwaterProvider::new);
        reg(ParticleTypes.SPLASH, SplashParticle.Provider::new);
        reg(ParticleTypes.WITCH, SpellParticle.WitchProvider::new);
        reg(ParticleTypes.DRIPPING_HONEY, DripParticle.HoneyHangProvider::new);
        reg(ParticleTypes.FALLING_HONEY, DripParticle.HoneyFallProvider::new);
        reg(ParticleTypes.LANDING_HONEY, DripParticle.HoneyLandProvider::new);
        reg(ParticleTypes.FALLING_NECTAR, DripParticle.NectarFallProvider::new);
        reg(ParticleTypes.FALLING_SPORE_BLOSSOM, DripParticle.SporeBlossomFallProvider::new);
        reg(ParticleTypes.SPORE_BLOSSOM_AIR, SuspendedParticle.SporeBlossomAirProvider::new);
        reg(ParticleTypes.ASH, AshParticle.Provider::new);
        reg(ParticleTypes.CRIMSON_SPORE, SuspendedParticle.CrimsonSporeProvider::new);
        reg(ParticleTypes.WARPED_SPORE, SuspendedParticle.WarpedSporeProvider::new);
        reg(ParticleTypes.DRIPPING_OBSIDIAN_TEAR, DripParticle.ObsidianTearHangProvider::new);
        reg(ParticleTypes.FALLING_OBSIDIAN_TEAR, DripParticle.ObsidianTearFallProvider::new);
        reg(ParticleTypes.LANDING_OBSIDIAN_TEAR, DripParticle.ObsidianTearLandProvider::new);
        reg(ParticleTypes.REVERSE_PORTAL, ReversePortalParticle.ReversePortalProvider::new);
        reg(ParticleTypes.WHITE_ASH, WhiteAshParticle.Provider::new);
        reg(ParticleTypes.SMALL_FLAME, FlameParticle.SmallFlameProvider::new);
        reg(ParticleTypes.DRIPPING_DRIPSTONE_WATER, DripParticle.DripstoneWaterHangProvider::new);
        reg(ParticleTypes.FALLING_DRIPSTONE_WATER, DripParticle.DripstoneWaterFallProvider::new);
        reg(ParticleTypes.CHERRY_LEAVES, FallingLeavesParticle.CherryProvider::new);
        reg(ParticleTypes.PALE_OAK_LEAVES, FallingLeavesParticle.PaleOakProvider::new);
        reg(ParticleTypes.RED_POPLAR_LEAVES, FallingLeavesParticle.PoplarProvider::new);
        reg(ParticleTypes.ORANGE_POPLAR_LEAVES, FallingLeavesParticle.PoplarProvider::new);
        reg(ParticleTypes.YELLOW_POPLAR_LEAVES, FallingLeavesParticle.PoplarProvider::new);
        reg(ParticleTypes.TINTED_LEAVES, FallingLeavesParticle.TintedLeavesProvider::new);
        reg(ParticleTypes.DRIPPING_DRIPSTONE_LAVA, DripParticle.DripstoneLavaHangProvider::new);
        reg(ParticleTypes.FALLING_DRIPSTONE_LAVA, DripParticle.DripstoneLavaFallProvider::new);
        reg(ParticleTypes.VIBRATION, VibrationSignalParticle.Provider::new);
        reg(ParticleTypes.TRAIL, TrailParticle.Provider::new);
        reg(ParticleTypes.PAUSE_MOB_GROWTH, SimpleVerticalParticle.PauseMobGrowthProvider::new);
        reg(ParticleTypes.RESET_MOB_GROWTH, SimpleVerticalParticle.ResetMobGrowthProvider::new);
        reg(ParticleTypes.GLOW_SQUID_INK, SquidInkParticle.GlowInkProvider::new);
        reg(ParticleTypes.GLOW, GlowParticle.GlowSquidProvider::new);
        reg(ParticleTypes.WAX_ON, GlowParticle.WaxOnProvider::new);
        reg(ParticleTypes.WAX_OFF, GlowParticle.WaxOffProvider::new);
        reg(ParticleTypes.ELECTRIC_SPARK, GlowParticle.ElectricSparkProvider::new);
        reg(ParticleTypes.SCRAPE, GlowParticle.ScrapeProvider::new);
        reg(ParticleTypes.SHRIEK, ShriekParticle.Provider::new);
        reg(ParticleTypes.EGG_CRACK, SuspendedTownParticle.EggCrackProvider::new);
        reg(ParticleTypes.DUST_PLUME, DustPlumeParticle.Provider::new);
        reg(ParticleTypes.TRIAL_SPAWNER_DETECTED_PLAYER, TrialSpawnerDetectionParticle.Provider::new);
        reg(ParticleTypes.TRIAL_SPAWNER_DETECTED_PLAYER_OMINOUS, TrialSpawnerDetectionParticle.Provider::new);
        reg(ParticleTypes.VAULT_CONNECTION, FlyTowardsPositionParticle.VaultConnectionProvider::new);
        reg(ParticleTypes.RAID_OMEN, SpellParticle.Provider::new);
        reg(ParticleTypes.TRIAL_OMEN, SpellParticle.Provider::new);
        reg(ParticleTypes.OMINOUS_SPAWNING, FlyStraightTowardsParticle.OminousSpawnProvider::new);
        reg(ParticleTypes.FIREFLY, FireflyParticle.FireflyProvider::new);
        reg(ParticleTypes.SULFUR_CUBE_GOO, BreakingItemParticle.SulfurCubeProvider::new);
        reg(ParticleTypes.EXPLOSION_EMITTER, s -> new HugeExplosionSeedParticle.Provider());
        reg(ParticleTypes.GUST_EMITTER_LARGE, s -> new GustSeedParticle.Provider(3.0, 7, 0));
        reg(ParticleTypes.GUST_EMITTER_SMALL, s -> new GustSeedParticle.Provider(1.0, 3, 2));
    }

    static Object field(Object o, String name) throws Exception {
        for (Class<?> c = o.getClass(); c != null; c = c.getSuperclass()) {
            try {
                Field f = c.getDeclaredField(name);
                f.setAccessible(true);
                return f.get(o);
            } catch (NoSuchFieldException e) { }
        }
        throw new NoSuchFieldException(name);
    }

    static void setField(Object o, Class<?> c, String name, Object v) throws Exception {
        Field f = c.getDeclaredField(name);
        f.setAccessible(true);
        f.set(o, v);
    }

    /* the floor is a stone slab up to y = 64; water (source blocks) fills 64..72 in the water world */
    static BlockState stateAt(int x, int y, int z) {
        if (y < 64) return Blocks.STONE.defaultBlockState();
        if (water == 1 && y < 72) return Blocks.WATER.defaultBlockState();
        return Blocks.AIR.defaultBlockState();
    }

    static class Lvl extends ClientLevel {
        Lvl() { super(null, null, null, null, 0, 0, null, false, 0L, 0); }
        @Override public BlockState getBlockState(final BlockPos p) { return stateAt(p.getX(), p.getY(), p.getZ()); }
        @Override public FluidState getFluidState(final BlockPos p) {
            return stateAt(p.getX(), p.getY(), p.getZ()).getFluidState();
        }
        @Override public boolean hasChunkAt(final BlockPos p) { return true; }
        @Override public void playLocalSound(final double x, final double y, final double z, final net.minecraft.sounds.SoundEvent s,
            final net.minecraft.sounds.SoundSource src, final float v, final float p, final boolean delay) { this.random.nextLong(); }
        @Override public int getBrightness(final LightLayer l, final BlockPos p) { return l == LightLayer.SKY ? 10 : 3; }
        @Override public List<net.minecraft.client.player.AbstractClientPlayer> players() { return List.of(); }
        @Override public Iterable<VoxelShape> getBlockCollisionsFromContext(final CollisionContext c, final AABB box) {
            List<VoxelShape> r = new ArrayList<>();
            int x0 = (int) Math.floor(box.minX), x1 = (int) Math.floor(box.maxX);
            int z0 = (int) Math.floor(box.minZ), z1 = (int) Math.floor(box.maxZ);
            int y0 = (int) Math.floor(box.minY), y1 = (int) Math.floor(box.maxY);
            for (int x = x0; x <= x1; x++) for (int y = y0; y <= y1; y++) for (int z = z0; z <= z1; z++)
                if (y < 64) r.add(Shapes.block().move(x, y, z));
            return r;
        }
        @Override public void addParticle(final ParticleOptions o, final double x, final double y, final double z, final double xa, final double ya, final double za) {
            spawn(o, x, y, z, xa, ya, za);
        }
        @Override public void addParticle(final ParticleOptions o, final boolean ol, final boolean as, final double x, final double y, final double z, final double xa, final double ya, final double za) {
            spawn(o, x, y, z, xa, ya, za);
        }
        @Override public void addAlwaysVisibleParticle(final ParticleOptions o, final double x, final double y, final double z, final double xa, final double ya, final double za) {
            spawn(o, x, y, z, xa, ya, za);
        }
        @Override public void addAlwaysVisibleParticle(final ParticleOptions o, final boolean ol, final double x, final double y, final double z, final double xa, final double ya, final double za) {
            spawn(o, x, y, z, xa, ya, za);
        }
    }

    static long stateOf(RandomSource r) throws Exception {
        return ((AtomicLong) field(r, "seed")).get();
    }

    @SuppressWarnings({"unchecked", "rawtypes"})
    static Particle spawn(final ParticleOptions o, double x, double y, double z, double xa, double ya, double za) {
        try {
            ParticleProvider p = PROV.get(o.getType()).apply(SET);
            Particle q = p.createParticle(o, lvl, x, y, z, xa, ya, za, engRnd);
            if (q != null) {
                pending.add(q);
                all.add(q);
                String name = BuiltInRegistries.PARTICLE_TYPE.getKey(o.getType()).getPath();
                out.println("K " + (all.size() - 1) + " " + name + " " + stateOf((RandomSource) field(q, "random")));
            }
            return q;
        } catch (Exception e) { throw new RuntimeException(e); }
    }

    static String f(float v) { return Float.toString(v); }
    static String d(double v) { return Double.toString(v); }

    static void dump(final int t) throws Exception {
        Method light = Particle.class.getDeclaredMethod("getLightCoords", float.class);
        light.setAccessible(true);
        for (int i = 0; i < parts.size(); i++) {
            Particle q = parts.get(i);
            float r = 0, g = 0, b = 0, a = 0, q0 = 0, q5 = 0, roll = 0;
            int spr = -1;
            if (q instanceof SingleQuadParticle s) {
                r = (float) field(s, "rCol"); g = (float) field(s, "gCol"); b = (float) field(s, "bCol");
                a = (float) field(s, "alpha"); roll = (float) field(s, "roll");
                q0 = s.getQuadSize(0.0f); q5 = s.getQuadSize(0.5f);
                spr = (int) ((TextureAtlasSprite) field(s, "sprite")).getU0();
            }
            int lc = (int) light.invoke(q, 0.5f);
            out.println("P " + t + " " + all.indexOf(q) + " " + d((double) field(q, "x")) + " " + d((double) field(q, "y")) + " "
                + d((double) field(q, "z")) + " " + d((double) field(q, "xd")) + " " + d((double) field(q, "yd")) + " "
                + d((double) field(q, "zd")) + " " + field(q, "age") + " " + field(q, "lifetime") + " " + f(a) + " " + f(r) + " "
                + f(g) + " " + f(b) + " " + f(q0) + " " + f(q5) + " " + spr + " " + (lc & 0xFF) + " " + ((lc >> 16) & 0xFF) + " "
                + f(roll) + " " + ((boolean) field(q, "onGround") ? 1 : 0));
        }
    }

    static void run(String label, ParticleOptions o, int world, double x, double y, double z, double xa, double ya, double za,
        int ticks) throws Exception {
        parts.clear(); pending.clear(); all.clear();
        water = world;
        seedCtr = 0;
        for (Class<?> c : new Class<?>[] {SpellParticle.class}) {                  // the static RandomSource of SpellParticle
            Field rf = c.getDeclaredField("RANDOM");
            rf.setAccessible(true);
            ((AtomicLong) field(rf.get(null), "seed")).set((777L ^ 0x5DEECE66DL) & ((1L << 48) - 1L));
        }
        engRnd = RandomSource.create(5L);
        setField(lvl, net.minecraft.world.level.Level.class, "random", RandomSource.create(22L));
        out.println("C " + label + " " + world + " " + d(x) + " " + d(y) + " " + d(z) + " " + d(xa) + " " + d(ya) + " " + d(za) + " " + ticks);
        spawn(o, x, y, z, xa, ya, za);
        for (int t = 1; t <= ticks; t++) {
            for (Particle q : parts) q.tick();
            parts.removeIf(q -> !q.isAlive());
            parts.addAll(pending);
            pending.clear();
            if (t <= 10 || t % 5 == 0 || t == ticks) { out.println("T " + t + " " + parts.size()); dump(t); }
            if (parts.isEmpty()) { out.println("E " + t); break; }
        }
        out.println("Z");
    }

    @SuppressWarnings("unchecked")
    public static void main(final String[] args) throws Exception {
        if (!"oracle".equals(ParticleOracle.class.getClassLoader().getName())) {
            L l = new L(ParticleOracle.class.getClassLoader());
            try { l.loadClass("ParticleOracle").getMethod("main", String[].class).invoke(null, (Object) args); }
            catch (java.lang.reflect.InvocationTargetException e) { throw new RuntimeException(e.getCause()); }
            return;
        }
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        java.lang.reflect.Field uf = sun.misc.Unsafe.class.getDeclaredField("theUnsafe");
        uf.setAccessible(true);
        U = (sun.misc.Unsafe) uf.get(null);
        for (int i = 0; i < NSPR; i++) {
            SPR[i] = (TextureAtlasSprite) U.allocateInstance(TextureAtlasSprite.class);
            setField(SPR[i], TextureAtlasSprite.class, "u0", (float) i);
        }
        lvl = (Lvl) U.allocateInstance(Lvl.class);
        Field mi = net.minecraft.client.Minecraft.class.getDeclaredField("instance");   // Minecraft.getInstance(): no player
        mi.setAccessible(true);
        mi.set(null, U.allocateInstance(net.minecraft.client.Minecraft.class));
        registerAll();
        // the water tag the bubble classes test (tags are bound by the data pack in the game, not by the bootstrap)
        for (net.minecraft.world.level.material.Fluid fl : new net.minecraft.world.level.material.Fluid[] {
            net.minecraft.world.level.material.Fluids.WATER, net.minecraft.world.level.material.Fluids.FLOWING_WATER}) {
            Method bt = net.minecraft.core.Holder.Reference.class.getDeclaredMethod("bindTags", java.util.Collection.class);
            bt.setAccessible(true);
            bt.invoke(fl.builtInRegistryHolder(), java.util.List.of(net.minecraft.tags.FluidTags.WATER));
        }
        out = new PrintStream(args[0], "UTF-8");
        out.println("# tools/particle_oracle: one particle of each class ticked by the real 26.3 classes over a flat world (stone below y 64)");
        out.println("# C label world x y z xa ya za ticks | K seq type randomState | T tick count | P tick seq x y z xd yd zd age lifetime alpha r g b quad0 quad.5 sprite blk sky roll onGround");
        double[][] vel = {{0, 0, 0}, {0.03, 0.12, -0.02}};
        for (ParticleType<?> t : BuiltInRegistries.PARTICLE_TYPE) {
            if (!PROV.containsKey(t) || t == ParticleTypes.SULFUR_CUBE_GOO) continue;   // the item sprite of the goo needs the model manager
            String name = BuiltInRegistries.PARTICLE_TYPE.getKey(t).getPath();
            ParticleOptions[] opts;
            String[] lab;
            if (t == ParticleTypes.DUST) {
                opts = new ParticleOptions[] {new DustParticleOptions(0xFF8040, 1.5f), new DustParticleOptions(0x20E0A0, 0.4f)};
                lab = new String[] {"dust:ff8040:1.5", "dust:20e0a0:0.4"};
            } else if (t == ParticleTypes.DUST_COLOR_TRANSITION) {
                opts = new ParticleOptions[] {new DustColorTransitionOptions(0xFF0000, 0x0000FF, 1.0f)};
                lab = new String[] {"dust_color_transition:ff0000:0000ff:1"};
            } else if (t == ParticleTypes.EFFECT || t == ParticleTypes.INSTANT_EFFECT) {
                opts = new ParticleOptions[] {SpellParticleOption.create((ParticleType<SpellParticleOption>) t, 0xCC3399, 1.0f),
                    SpellParticleOption.create((ParticleType<SpellParticleOption>) t, 0x33AAFF, 0.5f)};
                lab = new String[] {name + ":cc3399:1", name + ":33aaff:0.5"};
            } else if (t == ParticleTypes.ENTITY_EFFECT || t == ParticleTypes.FLASH || t == ParticleTypes.TINTED_LEAVES) {
                opts = new ParticleOptions[] {ColorParticleOption.create((ParticleType<ColorParticleOption>) t, 0xB0F08040)};
                lab = new String[] {name + ":b0f08040"};
            } else if (t == ParticleTypes.DRAGON_BREATH) {
                opts = new ParticleOptions[] {PowerParticleOption.create((ParticleType<PowerParticleOption>) t, 1.0f),
                    PowerParticleOption.create((ParticleType<PowerParticleOption>) t, 0.5f)};
                lab = new String[] {name + ":1", name + ":0.5"};
            } else if (t == ParticleTypes.SCULK_CHARGE) {
                opts = new ParticleOptions[] {new SculkChargeParticleOptions(0.7f)};
                lab = new String[] {name + ":0.7"};
            } else if (t == ParticleTypes.SHRIEK) {
                opts = new ParticleOptions[] {new ShriekParticleOption(5)};
                lab = new String[] {name + ":5"};
            } else if (t instanceof SimpleParticleType s) {
                opts = new ParticleOptions[] {s};
                lab = new String[] {name};
            } else continue;
            for (int k = 0; k < opts.length; k++) {
                for (int v = 0; v < vel.length; v++) {
                    run(lab[k] + (v == 0 ? "" : "+v"), opts[k], 0, 0.5, 66.0, 0.25, vel[v][0], vel[v][1], vel[v][2], 60);
                }
            }
            // the water world: the particles that live in or feel the fluid
            if (name.contains("bubble") || name.contains("water") || name.equals("underwater") || name.equals("current_down")
                || name.equals("fishing") || name.equals("splash") || name.equals("rain") || name.equals("squid_ink") || name.equals("nautilus")) {
                run(name + "@water", opts[0], 1, 0.5, 66.0, 0.25, 0.01, 0.05, -0.01, 60);
            }
        }
        // a drip hanging, then falling from high up to the floor
        run("dripping_lava+high", ParticleTypes.DRIPPING_LAVA, 0, 0.5, 70.0, 0.5, 0, 0, 0, 120);
        out.close();
    }
}
