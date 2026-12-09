import com.mojang.blaze3d.vertex.PoseStack;
import com.mojang.math.Axis;
import java.io.PrintStream;
import java.lang.reflect.InvocationHandler;
import java.lang.reflect.Proxy;
import java.util.ArrayList;
import java.util.List;
import net.minecraft.client.renderer.SubmitNodeCollector;
import net.minecraft.client.renderer.entity.ItemEntityRenderer;
import net.minecraft.client.renderer.entity.state.ItemClusterRenderState;
import net.minecraft.client.renderer.item.ItemStackRenderState;
import net.minecraft.client.resources.model.cuboid.ItemTransform;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.util.Mth;
import net.minecraft.util.RandomSource;
import net.minecraft.world.entity.item.ItemEntity;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.Items;
import net.minecraft.world.phys.AABB;
import org.joml.Vector3f;
import org.joml.Vector3fc;

/**
 * Dropped item rendering of Mojang's 26.3 ItemEntityRenderer: the rendered amount of a stack
 * (ItemClusterRenderState.getRenderedAmount), the item id seed, Mth.sin, the bob and the spin,
 * the model bounding box of a flat and of a block model under the "ground" display transform,
 * and the pose of every copy ItemEntityRenderer.submitMultipleFromCount submits (a proxy
 * SubmitNodeCollector records the pose of submitItem). Output is plain numbers.
 */
public final class ItemOracle {
    static PrintStream out;
    static List<float[]> poses;

    static String fmt(float v) {
        return Float.floatToIntBits(v) == 0x80000000 ? "0.0" : Float.toString(v);
    }

    static SubmitNodeCollector collector() {
        InvocationHandler h = (proxy, method, args) -> {
            if (method.getName().equals("submitItem")) {
                float[] m = new float[16];
                ((PoseStack) args[0]).last().pose().get(m);
                poses.add(m);
            }
            Class<?> r = method.getReturnType();
            if (r == boolean.class) return false;
            if (r == int.class) return 0;
            if (r == float.class) return 0f;
            return null;
        };
        return (SubmitNodeCollector) Proxy.newProxyInstance(SubmitNodeCollector.class.getClassLoader(),
            new Class<?>[] {SubmitNodeCollector.class}, h);
    }

    /** a model: a box of extents under an ItemTransform (rot, translation in blocks, scale) */
    static ItemClusterRenderState model(float[] min, float[] max, float[] rot, float[] tr, float[] sc) {
        ItemClusterRenderState s = new ItemClusterRenderState();
        ItemStackRenderState.LayerRenderState layer = s.item.newLayer();
        Vector3fc[] ext = new Vector3fc[8];
        for (int i = 0; i < 8; i++) {
            ext[i] = new Vector3f((i & 1) != 0 ? max[0] : min[0], (i & 2) != 0 ? max[1] : min[1],
                (i & 4) != 0 ? max[2] : min[2]);
        }
        layer.setExtents(() -> ext);
        layer.setItemTransform(new ItemTransform(new Vector3f(rot[0], rot[1], rot[2]),
            new Vector3f(tr[0], tr[1], tr[2]), new Vector3f(sc[0], sc[1], sc[2])));
        return s;
    }

    static void scenario(String name, ItemClusterRenderState s, int count, int seed, float age, float bobOffs) {
        s.count = ItemClusterRenderState.getRenderedAmount(count);
        s.seed = seed;
        AABB bb = s.item.getModelBoundingBox();
        float minOffsetY = -((float) bb.minY) + 0.0625F;
        float bob = Mth.sin(age / 10.0F + bobOffs) * 0.1F + 0.1F;
        float spin = ItemEntity.getSpin(age, bobOffs);
        PoseStack ps = new PoseStack();
        poses = new ArrayList<>();
        ps.pushPose();
        ps.translate(0.0F, bob + minOffsetY, 0.0F);
        ps.rotate(Axis.YP, spin);
        ItemEntityRenderer.submitMultipleFromCount(ps, collector(), 0, s, RandomSource.create(), bb);
        ps.popPose();
        out.println("cluster " + name + " " + count + " " + seed + " " + fmt(age) + " " + fmt(bobOffs) + " "
            + s.count + " " + fmt((float) bb.minY) + " " + fmt((float) bb.getZsize()) + " " + fmt(minOffsetY)
            + " " + fmt(bob) + " " + fmt(spin));
        for (int i = 0; i < poses.size(); i++) {
            StringBuilder b = new StringBuilder("copy " + i);
            for (float v : poses.get(i)) b.append(' ').append(fmt(v));
            out.println(b);
        }
    }

    public static void main(String[] args) throws Exception {
        OracleEnv.load();
        out = args.length > 0 ? new PrintStream(args[0]) : System.out;
        out.println("# dropped item rendering of Mojang 26.3 ItemEntityRenderer / ItemClusterRenderState");
        int[] counts = {0, 1, 2, 15, 16, 17, 31, 32, 33, 47, 48, 49, 64, 99};
        for (int c : counts) out.println("amount " + c + " " + ItemClusterRenderState.getRenderedAmount(c));
        Item[] items = {Items.STONE, Items.OAK_LOG, Items.DIAMOND, Items.STICK, Items.APPLE};
        for (Item it : items) out.println("itemid " + BuiltInRegistries.ITEM.getKey(it) + " " + Item.getId(it));
        double[] xs = {0.0, 0.1, 0.5, 1.0, 1.5707963267948966, 3.14159, 4.2, 6.2831855, 12.5, 100.25, 1234.567, -0.3, -7.7};
        for (double x : xs) out.println("sin " + x + " " + fmt(Mth.sin(x)));
        float[] ages = {0.0f, 0.5f, 1.0f, 17.25f, 100.75f, 6000.5f};
        float[] bobs = {0.0f, 1.0f, 3.1f, 6.2831855f};
        for (float a : ages) for (float b : bobs) {
            out.println("bobspin " + fmt(a) + " " + fmt(b) + " " + fmt(Mth.sin(a / 10.0F + b) * 0.1F + 0.1F) + " "
                + fmt(ItemEntity.getSpin(a, b)));
        }
        for (int seed : new int[] {187, 1, 25, 800, 1200}) {
            RandomSource r = RandomSource.create();
            r.setSeed(seed);
            StringBuilder b = new StringBuilder("rand " + seed);
            for (int i = 0; i < 8; i++) b.append(' ').append(fmt(r.nextFloat()));
            out.println(b);
        }
        // flat item (item/generated ground: translation 0 2 0, scale 0.5), a 16x16 sprite 1/16 thick
        float[] fmin = {0, 0, 7.5f / 16}, fmax = {1, 1, 8.5f / 16};
        // block item (block/block ground: translation 0 3 0, scale 0.25), a full cube
        float[] bmin = {0, 0, 0}, bmax = {1, 1, 1};
        int[] cs = {1, 2, 16, 17, 32, 33, 48, 49, 64};
        float[][] times = {{0.0f, 0.0f}, {37.5f, 2.2f}, {211.25f, 5.9f}};
        for (float[] t : times) for (int c : cs) {
            scenario("flat", model(fmin, fmax, new float[3], new float[] {0, 2 / 16.0f, 0}, new float[] {0.5f, 0.5f, 0.5f}),
                c, Item.getId(Items.DIAMOND), t[0], t[1]);
            scenario("block", model(bmin, bmax, new float[3], new float[] {0, 3 / 16.0f, 0}, new float[] {0.25f, 0.25f, 0.25f}),
                c, Item.getId(Items.OAK_LOG), t[0], t[1]);
        }
        out.flush();
    }
}
