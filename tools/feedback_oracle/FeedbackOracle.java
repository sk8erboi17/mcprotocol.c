import com.mojang.blaze3d.vertex.PoseStack;
import com.mojang.math.Axis;
import java.io.PrintStream;
import net.minecraft.util.Mth;

/* Oracle of the HIGH damage feedback (tests/fixtures/feedback/bob.txt): GameRenderer.bobHurt (the same
 * PoseStack and Axis calls, damageTiltStrength 1) and Camera.modifyFovBasedOnDeathOrFluid's death divisor,
 * from the real 26.3 classes, over a grid of hurt times, directions and death times. */
public class FeedbackOracle {
    static String fmt(float v) { return String.format("%.9g", v); }

    public static void main(String[] args) throws Exception {
        try (PrintStream out = new PrintStream(args[0])) {
            out.println("# hurtTime hurtDuration hurtDir dying deathTime partial | m00 m01 m02 m10 m11 m12 m20 m21 m22 (row major, v' = M v) | fovDiv");
            float[] partials = {0.0f, 0.25f, 0.5f, 0.9f, 1.0f};
            float[] dirs = {0.0f, 37.5f, -90.0f, 180.0f};
            for (int hurtTime = 0; hurtTime <= 10; hurtTime++)
                for (float dir : dirs)
                    for (int dying = 0; dying <= 1; dying++)
                        for (int deathTime : new int[] {0, 7, 20, 31})
                            for (float partial : partials) {
                                if (dying == 0 && deathTime != 0) continue;
                                PoseStack ps = new PoseStack();
                                float hurt = hurtTime - partial;
                                float duration = Math.min(deathTime + partial, 20.0F);
                                if (dying == 1) ps.rotateDegrees(Axis.ZP, 40.0F - 8000.0F / (duration + 200.0F));
                                if (hurt >= 0.0F) {
                                    hurt /= 10;
                                    hurt = Mth.sin(hurt * hurt * hurt * hurt * (float) Math.PI);
                                    float rr = dir;
                                    ps.rotateDegrees(Axis.YP, -rr);
                                    ps.rotateDegrees(Axis.ZP, (float) (-hurt * 14.0 * 1.0));
                                    ps.rotateDegrees(Axis.YP, rr);
                                }
                                org.joml.Matrix4f m = ps.last().pose();
                                float div = dying == 1 ? (1.0F - 500.0F / (duration + 500.0F)) * 2.0F + 1.0F : 1.0f;
                                out.println(hurtTime + " 10 " + fmt(dir) + " " + dying + " " + deathTime + " " + fmt(partial) + " | "
                                    + fmt(m.m00()) + " " + fmt(m.m10()) + " " + fmt(m.m20()) + " "
                                    + fmt(m.m01()) + " " + fmt(m.m11()) + " " + fmt(m.m21()) + " "
                                    + fmt(m.m02()) + " " + fmt(m.m12()) + " " + fmt(m.m22()) + " | " + fmt(div));
                            }
        }
    }
}
