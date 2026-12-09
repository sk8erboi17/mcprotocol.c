import com.mojang.blaze3d.vertex.PoseStack;
import java.lang.reflect.InvocationHandler;
import java.lang.reflect.Proxy;
import java.io.PrintStream;
import net.minecraft.client.renderer.FirstPersonHandsAndItemsRenderer;
import net.minecraft.client.renderer.SubmitNodeCollector;
import net.minecraft.client.renderer.state.level.FirstPersonHandsAndItemsRenderState;
import net.minecraft.client.renderer.state.level.FirstPersonHandsAndItemsRenderState.HandRenderSelection;
import net.minecraft.client.renderer.state.level.PlayerRenderState;
import net.minecraft.client.renderer.entity.state.AvatarRenderState;
import net.minecraft.world.InteractionHand;
import net.minecraft.world.entity.HumanoidArm;
import net.minecraft.world.entity.LivingEntity;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.Items;
import net.minecraft.world.item.component.SwingAnimation;

/**
 * First person hand transforms of Mojang's 26.3 FirstPersonHandsAndItemsRenderer: the model
 * matrix at the point where the item (or the arm model) is submitted, for a table of
 * scenarios. The renderer itself is driven through submitHandsWithItems; a proxy
 * SubmitNodeCollector records the pose of submitItem, and the arm model path (which needs a
 * Minecraft instance) is read from the pose stack after its expected NullPointerException.
 * Output: one line per submitted hand: "name hand m00 .. m33" (Matrix4f, column major).
 */
public final class HandsOracle {
    static PrintStream out;
    static float[] captured;

    static String fmt(float[] m) {
        StringBuilder b = new StringBuilder();
        for (float v : m) b.append(' ').append(Float.floatToIntBits(v) == 0x80000000 ? 0.0f : v);
        return b.toString();
    }

    static SubmitNodeCollector collector() {
        InvocationHandler h = (proxy, method, args) -> {
            if (method.getName().equals("submitItem")) {
                captured = new float[16];
                ((PoseStack) args[0]).last().pose().get(captured);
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

    static final class Sc {
        String name;
        Item main = null, off = null;
        HumanoidArm mainArm = HumanoidArm.RIGHT;
        float partial = 0.0f, attack = 0.0f;
        InteractionHand attackHand = InteractionHand.MAIN_HAND;
        float mh = 1, omh = 1, oh = 1, ooh = 1;
        float vx = 0, vy = 0, bx = 0, by = 0;
        boolean using = false;
        InteractionHand useHand = InteractionHand.MAIN_HAND;
        int remaining = 0, mainDur = 0, offDur = 0, mainCharge = 0, offCharge = 0;
        boolean spin = false;
        float swapScale = 1.0f;
        HandRenderSelection sel = HandRenderSelection.RENDER_BOTH_HANDS;
    }

    static void run(Sc s) throws Exception {
        FirstPersonHandsAndItemsRenderer r = new FirstPersonHandsAndItemsRenderer(null);
        PlayerRenderState ps = new PlayerRenderState();
        AvatarRenderState av = new AvatarRenderState();
        ps.avatarRenderState = av;
        av.mainArm = s.mainArm;
        av.swingAnimation = s.attack;
        av.isUsingItem = s.using;
        av.useItemHand = s.useHand;
        av.isAutoSpinAttack = s.spin;
        av.xRot = 0.0f;
        av.currentSwing = new LivingEntity.SwingDescription(s.attackHand, SwingAnimation.DEFAULT, 6);
        FirstPersonHandsAndItemsRenderState st = ps.firstPersonHandsAndItems;
        st.attackHand = s.attackHand;
        st.viewXRot = s.vx; st.viewYRot = s.vy; st.xBob = s.bx; st.yBob = s.by;
        st.useItemRemainingTicks = s.remaining;
        st.mainHandItem = s.main == null ? ItemStack.EMPTY : new ItemStack(s.main);
        st.offHandItem = s.off == null ? ItemStack.EMPTY : new ItemStack(s.off);
        st.mainHandHeight = s.mh; st.oldMainHandHeight = s.omh;
        st.offHandHeight = s.oh; st.oldOffHandHeight = s.ooh;
        st.mainHandUseDuration = s.mainDur; st.offHandUseDuration = s.offDur;
        st.mainHandChargeDuration = s.mainCharge; st.offHandChargeDuration = s.offCharge;
        st.mainHandSwapScale = s.swapScale; st.offHandSwapScale = s.swapScale;
        if (s.main != null) st.mainHandRenderState.newLayer();
        if (s.off != null) st.offHandRenderState.newLayer();
        // the arm path throws; run each hand alone so that the pose of the one that threw is known
        for (int hand = 0; hand < 2; hand++) {
            boolean isMain = hand == 0;
            Item item = isMain ? s.main : s.off;
            if (!isMain && item == null) continue;     // an empty off hand draws nothing
            HandRenderSelection only = isMain ? HandRenderSelection.RENDER_MAIN_HAND_ONLY : HandRenderSelection.RENDER_OFF_HAND_ONLY;
            if (s.sel != HandRenderSelection.RENDER_BOTH_HANDS && s.sel != only) continue;
            st.handRenderSelection = only;
            PoseStack stack = new PoseStack();
            captured = null;
            try {
                r.submitHandsWithItems(s.partial, stack, collector(), ps, st);
            } catch (NullPointerException e) {
                captured = new float[16];
                stack.last().pose().get(captured);
            }
            if (captured == null) throw new IllegalStateException(s.name + ": no capture");
            out.println(s.name + " " + (isMain ? "main" : "off") + fmt(captured));
        }
    }

    public static void main(String[] args) throws Exception {
        OracleEnv.load();   // bootstraps and binds the item components
        out = args.length > 0 ? new PrintStream(args[0]) : System.out;
        out.println("# first person hand transforms of Mojang 26.3 FirstPersonHandsAndItemsRenderer");
        Sc s;
        for (float a : new float[] {0.0f, 0.3f, 0.7f}) for (float h : new float[] {0.0f, 0.5f}) {
            s = new Sc(); s.name = "arm_a" + a + "_h" + (1 - h); s.attack = a; s.mh = s.omh = h; s.partial = 0.5f; run(s);
        }
        for (float a : new float[] {0.0f, 0.25f, 0.6f, 0.95f}) {
            s = new Sc(); s.name = "sword_a" + a; s.main = Items.DIAMOND_SWORD; s.attack = a; run(s);
        }
        s = new Sc(); s.name = "sword_equip"; s.main = Items.DIAMOND_SWORD; s.mh = 0.6f; s.omh = 0.2f; s.partial = 0.5f; run(s);
        s = new Sc(); s.name = "sword_offshield"; s.main = Items.DIAMOND_SWORD; s.off = Items.SHIELD; s.oh = 0.75f; s.ooh = 0.5f; s.partial = 0.25f; run(s);
        s = new Sc(); s.name = "sword_left"; s.main = Items.DIAMOND_SWORD; s.mainArm = HumanoidArm.LEFT; s.attack = 0.4f; run(s);
        s = new Sc(); s.name = "swing_off"; s.main = Items.DIAMOND_SWORD; s.off = Items.TORCH; s.attackHand = InteractionHand.OFF_HAND; s.attack = 0.4f; run(s);
        s = new Sc(); s.name = "bob"; s.main = Items.APPLE; s.vx = 30; s.vy = -50; s.bx = 25; s.by = -40; run(s);
        for (int rem : new int[] {30, 20, 8, 2}) {
            s = new Sc(); s.name = "eat_r" + rem; s.main = Items.APPLE; s.using = true; s.remaining = rem; s.mainDur = 32; s.partial = 0.3f; run(s);
        }
        s = new Sc(); s.name = "drink_left"; s.main = Items.POTION; s.mainArm = HumanoidArm.LEFT; s.using = true; s.remaining = 10; s.mainDur = 32; s.partial = 0.6f; run(s);
        s = new Sc(); s.name = "eat_off"; s.main = Items.STONE; s.off = Items.BREAD; s.using = true; s.useHand = InteractionHand.OFF_HAND; s.remaining = 15; s.offDur = 32; s.partial = 0.1f; run(s);
        for (int rem : new int[] {71990, 71980, 71960, 71930}) {
            s = new Sc(); s.name = "bow_r" + rem; s.main = Items.BOW; s.using = true; s.remaining = rem; s.mainDur = 72000; s.partial = 0.4f; s.sel = HandRenderSelection.RENDER_MAIN_HAND_ONLY; run(s);
        }
        s = new Sc(); s.name = "bow_idle"; s.main = Items.BOW; run(s);
        s = new Sc(); s.name = "shield_block"; s.main = Items.SHIELD; s.using = true; s.remaining = 72000; s.mainDur = 72000; run(s);
        s = new Sc(); s.name = "trident_r"; s.main = Items.TRIDENT; s.using = true; s.remaining = 71985; s.mainDur = 72000; s.partial = 0.5f; run(s);
        for (int rem : new int[] {200, 195, 191}) {
            s = new Sc(); s.name = "brush_r" + rem; s.main = Items.BRUSH; s.using = true; s.remaining = rem; s.mainDur = 200; s.partial = 0.5f; run(s);
        }
        s = new Sc(); s.name = "brush_left"; s.main = Items.BRUSH; s.mainArm = HumanoidArm.LEFT; s.using = true; s.remaining = 195; s.mainDur = 200; s.partial = 0.5f; run(s);
        s = new Sc(); s.name = "bundle_use"; s.main = Items.BUNDLE; s.using = true; s.remaining = 5; s.mainDur = 200; s.attack = 0.3f; run(s);
        s = new Sc(); s.name = "crossbow_idle"; s.main = Items.CROSSBOW; run(s);
        s = new Sc(); s.name = "crossbow_swing"; s.main = Items.CROSSBOW; s.attack = 0.5f; run(s);
        for (int rem : new int[] {24, 15, 5}) {
            s = new Sc(); s.name = "crossbow_load_r" + rem; s.main = Items.CROSSBOW; s.using = true; s.remaining = rem; s.mainDur = 25; s.mainCharge = 25; s.partial = 0.5f; s.sel = HandRenderSelection.RENDER_MAIN_HAND_ONLY; run(s);
        }
        s = new Sc(); s.name = "spin"; s.main = Items.TRIDENT; s.spin = true; run(s);
        out.flush();
    }
}
