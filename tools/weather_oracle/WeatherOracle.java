import com.mojang.blaze3d.vertex.PoseStack;
import com.mojang.blaze3d.vertex.VertexConsumer;
import java.io.PrintStream;
import java.lang.reflect.Constructor;
import java.lang.reflect.Field;
import java.lang.reflect.InvocationHandler;
import java.lang.reflect.Method;
import java.lang.reflect.Proxy;
import java.util.ArrayList;
import java.util.List;
import net.minecraft.client.renderer.SubmitNodeCollector;
import net.minecraft.client.renderer.entity.state.LightningBoltRenderState;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Holder;
import net.minecraft.core.Registry;
import net.minecraft.core.registries.Registries;
import net.minecraft.util.Mth;
import net.minecraft.util.RandomSource;
import net.minecraft.world.level.biome.Biome;
import net.minecraft.world.phys.Vec3;

/* Oracle of the HIGH weather (tests/fixtures/weather/weather.txt): the real 26.3 classes for what
 * the C port computes with numbers only:
 *   B  the climate of every biome (has_precipitation, temperature, temperature modifier)
 *   P  Biome.getPrecipitationAt and the height adjusted temperature at a position
 *   R  WeatherEffectRenderer.createRainColumnInstance / createSnowColumnInstance and prepareInstances
 *      (the four vertices of a column: position, uv, colour, light)
 *   L  LightningBoltRenderer.submit (the quads of a bolt for a seed)
 * The renderer and the entity classes are allocated without their constructors (they need a
 * running Minecraft); the column tables of the constructor are filled with its own loop. */
public class WeatherOracle {
    static final class Rec implements VertexConsumer {
        final List<float[]> out = new ArrayList<>();
        float[] cur;

        public VertexConsumer addVertex(float x, float y, float z) {
            cur = new float[] {x, y, z, 0, 0, 0, 0};
            out.add(cur);
            return this;
        }
        public VertexConsumer setColor(int r, int g, int b, int a) { cur[3] = r; cur[4] = g; cur[5] = b; cur[6] = a; return this; }
        public VertexConsumer setColor(int c) { cur[3] = c; return this; }
        public VertexConsumer setUv(float u, float v) { cur[4] = u; cur[5] = v; return this; }
        public VertexConsumer setUv1(int u, int v) { return this; }
        public VertexConsumer setUv2(int u, int v) { cur[6] = (u & 65535) | (v << 16); return this; }
        public VertexConsumer setUv3(float u, float v) { return this; }
        public VertexConsumer setNormal(float x, float y, float z) { return this; }
        public VertexConsumer setLineWidth(float w) { return this; }
    }

    static long lcg = 12345;

    static int next(int bound) {
        lcg = (lcg * 6364136223846793005L + 1442695040888963407L);
        return (int) ((lcg >>> 33) % bound);
    }

    public static void main(final String[] args) throws Exception {
        OracleEnv env = OracleEnv.load();
        PrintStream out = new PrintStream(args[0], "UTF-8");
        out.println("# tools/weather_oracle: the 26.3 climate, precipitation, weather column and lightning geometry numbers");
        out.println("# B name hasPrecipitation temperature modifier");
        out.println("# P name x y z seaLevel precipitation(0 none 1 rain 2 snow) heightAdjustedTemperature");
        out.println("# R kind(rain|snow) x z bottomY topY gameTime partial lightCoords camX camY camZ radius intensity | 4 vertices: x y z u v argb light");
        out.println("# Z zoomSeed x y z biomeIndex (BiomeManager.getBiome over the resolver index = floorMod(qx*73856093 ^ qy*19349663 ^ qz*83492791, biomeCount) in name order)");
        out.println("# L seed | quads: 4 vertices x y z r g b a");

        Registry<Biome> reg = env.registries.lookupOrThrow(Registries.BIOME);
        List<String> names = new ArrayList<>();
        List<Biome> biomes = new ArrayList<>();
        reg.listElements().sorted((a, b) -> a.key().identifier().toString().compareTo(b.key().identifier().toString())).forEach(h -> {
            names.add(h.key().identifier().toString());
            biomes.add(h.value());
        });
        Field cs = Biome.class.getDeclaredField("climateSettings");
        cs.setAccessible(true);
        Method adj = Biome.class.getDeclaredMethod("getHeightAdjustedTemperature", BlockPos.class, int.class);
        adj.setAccessible(true);
        for (int i = 0; i < names.size(); i++) {
            Biome b = biomes.get(i);
            Object settings = cs.get(b);
            Method mod = settings.getClass().getDeclaredMethod("temperatureModifier");
            mod.setAccessible(true);
            Object m = mod.invoke(settings);
            String modName = ((net.minecraft.util.StringRepresentable) m).getSerializedName();
            out.println("B " + names.get(i) + " " + (b.hasPrecipitation() ? 1 : 0) + " " + String.format("%.9g", b.getBaseTemperature()) + " " + modName);
        }
        int[] seaLevels = {63, 63, 63, 0, 62};
        int[] ys = {-60, 0, 40, 63, 64, 80, 81, 90, 100, 120, 150, 200, 250, 300, 319};
        for (int i = 0; i < names.size(); i++) {
            Biome b = biomes.get(i);
            for (int k = 0; k < 24; k++) {
                int x = next(4001) - 2000, z = next(4001) - 2000;
                if (k % 7 == 0) { x = next(2000001) - 1000000; z = next(2000001) - 1000000; }
                int y = ys[next(ys.length)];
                int sea = seaLevels[next(seaLevels.length)];
                BlockPos pos = new BlockPos(x, y, z);
                Biome.Precipitation p = b.getPrecipitationAt(pos, sea);
                float t = (Float) adj.invoke(b, pos, sea);
                out.println("P " + names.get(i) + " " + x + " " + y + " " + z + " " + sea + " " + p.ordinal() + " " + String.format("%.9g", t));
            }
        }

        /* BiomeManager.getBiome with a resolver that hashes the quart position to a biome of the registry */
        final int nb = biomes.size();
        long[] zoomSeeds = {0L, 1L, -7046029254386353131L, 123456789L};
        for (long zs : zoomSeeds) {
            net.minecraft.world.level.biome.BiomeManager bm = new net.minecraft.world.level.biome.BiomeManager(
                (qx, qy, qz) -> Holder.direct(biomes.get(Math.floorMod(qx * 73856093 ^ qy * 19349663 ^ qz * 83492791, nb))), zs);
            for (int k = 0; k < 40; k++) {
                int x = next(2001) - 1000, y = next(400) - 64, z = next(2001) - 1000;
                if (k % 9 == 0) { x = next(20000001) - 10000000; z = next(20000001) - 10000000; }
                Biome got = bm.getBiome(x, y, z).value();
                out.println("Z " + zs + " " + x + " " + y + " " + z + " " + biomes.indexOf(got));
            }
        }

        /* the weather column vertices */
        sun.misc.Unsafe unsafe;
        Field uf = sun.misc.Unsafe.class.getDeclaredField("theUnsafe");
        uf.setAccessible(true);
        unsafe = (sun.misc.Unsafe) uf.get(null);
        Class<?> wc = Class.forName("net.minecraft.client.renderer.WeatherEffectRenderer");
        Object renderer = unsafe.allocateInstance(wc);
        float[] sx = new float[1024], sz = new float[1024];
        for (int z = 0; z < 32; z++) {
            for (int x = 0; x < 32; x++) {
                float dx = x - 16, dz = z - 16;
                float d = Mth.length(dx, dz);
                sx[z * 32 + x] = -dz / d;
                sz[z * 32 + x] = dx / d;
            }
        }
        Field fx = wc.getDeclaredField("columnSizeX");
        fx.setAccessible(true);
        fx.set(renderer, sx);
        Field fz = wc.getDeclaredField("columnSizeZ");
        fz.setAccessible(true);
        fz.set(renderer, sz);
        Method mkRain = wc.getDeclaredMethod("createRainColumnInstance", RandomSource.class, long.class, int.class, int.class, int.class, int.class, int.class, float.class);
        Method mkSnow = wc.getDeclaredMethod("createSnowColumnInstance", RandomSource.class, long.class, int.class, int.class, int.class, int.class, int.class, float.class);
        Method prep = wc.getDeclaredMethod("prepareInstances", VertexConsumer.class, List.class, Vec3.class, float.class, int.class, float.class);
        mkRain.setAccessible(true);
        mkSnow.setAccessible(true);
        prep.setAccessible(true);
        long[] times = {0L, 1L, 77L, 131071L, 131072L, 5000000000L, 24000L * 400L + 13L};
        float[] partials = {0.0f, 0.3f, 0.99f};
        int[][] cols = {{0, 0}, {1, 0}, {0, 1}, {-1, -1}, {5, -3}, {-7, 9}, {10, 10}, {-10, 10}, {123, -456}, {-30001, 7919}, {100000, -100000},
            {17, 4}, {-3, 2}, {8, 8}, {-9, -9}, {1000, 1000}, {65535, 3}, {-65536, 3}, {46341, 46341}, {2, 33}};
        int[] lights = {0, 15728880, 3 << 20 | 5 << 4, 15 << 20, 9 << 4};
        for (int kind = 0; kind < 2; kind++) {
            for (int ti = 0; ti < times.length; ti++) {
                for (int ci = 0; ci < cols.length; ci++) {
                    int x = cols[ci][0], z = cols[ci][1];
                    float partial = partials[(ti + ci) % partials.length];
                    int bottom = 40 + (ci * 7) % 50, top = bottom + 3 + (ci * 5) % 20;
                    int light = lights[(ti + ci) % lights.length];
                    int seed = x * x * 3121 + x * 45238971 ^ z * z * 418711 + z * 13761;
                    RandomSource random = RandomSource.createThreadLocalInstance(seed);
                    Object inst = (kind == 0 ? mkRain : mkSnow).invoke(renderer, random, times[ti], x, bottom, top, z, light, partial);
                    double cx = x + (ci % 5) - 2 + 0.37, cy = 64.5 + ci, cz = z + (ti % 4) - 1.5 + 0.11;
                    int radius = (ci % 3 == 0) ? 10 : 5;
                    float intensity = (ti % 3 == 0) ? 1.0f : 0.43f;
                    Rec rec = new Rec();
                    List<Object> list = new ArrayList<>();
                    list.add(inst);
                    prep.invoke(renderer, rec, list, new Vec3(cx, cy, cz), kind == 0 ? 1.0f : 0.8f, radius, intensity);
                    out.println("R " + (kind == 0 ? "rain" : "snow") + " " + x + " " + z + " " + bottom + " " + top + " " + times[ti] + " "
                        + String.format("%.9g", partial) + " " + light + " " + String.format("%.17g", cx) + " " + String.format("%.17g", cy) + " "
                        + String.format("%.17g", cz) + " " + radius + " " + String.format("%.9g", intensity));
                    for (float[] v : rec.out) {
                        out.println("  " + String.format("%.9g %.9g %.9g %.9g %.9g %d %d", v[0], v[1], v[2], v[4], v[5], (int) v[3], (int) v[6]));
                    }
                }
            }
        }

        /* the lightning bolt quads */
        Class<?> lc = Class.forName("net.minecraft.client.renderer.entity.LightningBoltRenderer");
        Object lr = unsafe.allocateInstance(lc);
        Method submit = lc.getDeclaredMethod("submit", LightningBoltRenderState.class, PoseStack.class, SubmitNodeCollector.class,
            net.minecraft.client.renderer.state.level.CameraRenderState.class);
        long[] seeds = {0L, 1L, -1L, 123456789012345L, Long.MIN_VALUE, 0x5DEECE66DL};
        for (long seed : seeds) {
            LightningBoltRenderState st = new LightningBoltRenderState();
            st.seed = seed;
            Rec rec = new Rec();
            InvocationHandler h = (proxy, method, a) -> {
                if (method.getName().equals("submitCustomGeometry")) {
                    PoseStack ps = (PoseStack) a[0];
                    ((SubmitNodeCollector.CustomGeometryRenderer) a[2]).render(ps.last(), rec);
                }
                return null;
            };
            SubmitNodeCollector coll = (SubmitNodeCollector) Proxy.newProxyInstance(WeatherOracle.class.getClassLoader(), new Class<?>[] {SubmitNodeCollector.class}, h);
            submit.setAccessible(true);
            submit.invoke(lr, st, new PoseStack(), coll, null);
            out.println("L " + seed + " " + rec.out.size() / 4);
            for (float[] v : rec.out) {
                out.println("  " + String.format("%.9g %.9g %.9g %d %d %d %d", v[0], v[1], v[2], (int) v[3], (int) v[4], (int) v[5], (int) v[6]));
            }
        }
        out.close();
    }
}
