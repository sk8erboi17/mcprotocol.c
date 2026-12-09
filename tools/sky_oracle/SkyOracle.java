import java.io.PrintStream;
import java.util.Map;
import net.minecraft.client.ClientClockManager;
import net.minecraft.core.Holder;
import net.minecraft.core.registries.Registries;
import net.minecraft.world.attribute.EnvironmentAttributeSystem;
import net.minecraft.world.attribute.EnvironmentAttributes;
import net.minecraft.world.attribute.WeatherAttributes;
import net.minecraft.world.clock.ClockNetworkState;
import net.minecraft.world.clock.WorldClock;
import net.minecraft.world.clock.WorldClocks;
import net.minecraft.world.level.dimension.BuiltinDimensionTypes;
import net.minecraft.world.level.dimension.DimensionType;
import net.minecraft.world.phys.Vec3;
import net.minecraft.world.timeline.Timeline;
import org.joml.Vector3fc;
import org.joml.Vector4fc;

/* Oracle of the HIGH sky (tests/fixtures/sky/sky.txt): the environment attributes of the overworld
 * (dimension layer, the day and moon timelines, the rain and thunder layers) from the real 26.3
 * classes, for a grid of day times and weather levels. The biome layer is left out (plains). */
public class SkyOracle {
    static String join(float... a) {
        StringBuilder b = new StringBuilder();
        for (float x : a) b.append(' ').append(String.format("%.9g", x));
        return b.toString();
    }

    static float[] f(Vector3fc v) { return new float[] {v.x(), v.y(), v.z()}; }
    static float[] f(Vector4fc v) { return new float[] {v.x(), v.y(), v.z(), v.w()}; }

    static float[] cat(float[]... parts) {
        int n = 0;
        for (float[] p : parts) n += p.length;
        float[] r = new float[n];
        int i = 0;
        for (float[] p : parts) for (float x : p) r[i++] = x;
        return r;
    }

    public static void main(final String[] args) throws Exception {
        OracleEnv env = OracleEnv.load();
        PrintStream out = new PrintStream(args[0], "UTF-8");
        out.println("# tools/sky_oracle: overworld attributes at dayTime rain thunderEffective (the biome layer is left out)");
        out.println("# t rain thunder | sunAngle moonAngle starAngle moonPhase starBrightness | sky(3) fog(3) cloud(4) sunrise(4) skyLightColor(3) skyLightFactor skyLightLevel ambient(3) cloudHeight");
        Holder<WorldClock> clockHolder = env.registries.lookupOrThrow(Registries.WORLD_CLOCK).getOrThrow(WorldClocks.OVERWORLD);
        DimensionType dim = env.registries.lookupOrThrow(Registries.DIMENSION_TYPE).getOrThrow(BuiltinDimensionTypes.OVERWORLD).value();
        long[] times = {0, 1, 71, 133, 300, 730, 1000, 3000, 6000, 9000, 11000, 11270, 11397, 11600, 11867, 12000, 12243, 12500, 12800, 13000,
            13140, 13500, 13670, 14000, 15000, 18000, 21000, 21807, 22000, 22330, 22500, 22860, 23000, 23300, 23500, 23757, 23900, 23999,
            24000, 30000, 48000 + 18000, 24000 * 3 + 12345, 24000 * 8 + 6000, 192000 + 6000};
        float[][] weather = {{0, 0}, {1, 0}, {1, 1}, {0.5f, 0}, {0.6f, 0.3f}, {0.25f, 0}};
        Vec3 pos = new Vec3(0, 64, 0);
        for (float[] w : weather) {
            final float rain = w[0], thunder = w[1];
            ClientClockManager clocks = new ClientClockManager();
            EnvironmentAttributeSystem.Builder b = EnvironmentAttributeSystem.builder();
            b.addConstantLayer(dim.attributes());
            dim.timelines().forEach(t -> b.addTimelineLayer((Holder<Timeline>) t, clocks));
            WeatherAttributes.addBuiltinLayers(b, new WeatherAttributes.WeatherAccess() {
                public float rainLevel() { return rain; }
                public float thunderLevel() { return thunder; }
            });
            EnvironmentAttributeSystem sys = b.build();
            for (long t : times) {
                clocks.handleUpdates(0L, Map.of(clockHolder, new ClockNetworkState(t, 0.0f, 1.0f)));
                sys.invalidateTickCache();
                float[] row = cat(
                    new float[] {t, rain, thunder},
                    new float[] {sys.getValue(EnvironmentAttributes.SUN_ANGLE, pos, null), sys.getValue(EnvironmentAttributes.MOON_ANGLE, pos, null),
                        sys.getValue(EnvironmentAttributes.STAR_ANGLE, pos, null), sys.getValue(EnvironmentAttributes.MOON_PHASE, pos, null).index(),
                        sys.getValue(EnvironmentAttributes.STAR_BRIGHTNESS, pos, null)},
                    f(sys.getValue(EnvironmentAttributes.SKY_COLOR, pos, null)),
                    f(sys.getValue(EnvironmentAttributes.FOG_COLOR, pos, null)),
                    f(sys.getValue(EnvironmentAttributes.CLOUD_COLOR, pos, null)),
                    f(sys.getValue(EnvironmentAttributes.SUNRISE_SUNSET_COLOR, pos, null)),
                    f(sys.getValue(EnvironmentAttributes.SKY_LIGHT_COLOR, pos, null)),
                    new float[] {sys.getValue(EnvironmentAttributes.SKY_LIGHT_FACTOR, pos, null), sys.getValue(EnvironmentAttributes.SKY_LIGHT_LEVEL, pos, null)},
                    f(sys.getValue(EnvironmentAttributes.AMBIENT_LIGHT_COLOR, pos, null)),
                    new float[] {sys.getValue(EnvironmentAttributes.CLOUD_HEIGHT, pos, null)});
                out.println(join(row).trim());
            }
        }
        out.close();
    }
}
