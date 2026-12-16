import java.awt.image.BufferedImage;
import java.io.BufferedOutputStream;
import java.io.ByteArrayOutputStream;
import java.io.DataOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileNotFoundException;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.lang.reflect.Field;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Random;
import java.util.Set;
import java.util.UUID;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;
import com.mojang.authlib.GameProfile;
import net.minecraft.client.Minecraft;
import net.minecraft.client.entity.AbstractClientPlayer;
import net.minecraft.client.entity.EntityOtherPlayerMP;
import net.minecraft.client.gui.FontRenderer;
import net.minecraft.client.renderer.ItemRenderer;
import net.minecraft.client.renderer.OpenGlHelper;
import net.minecraft.client.renderer.RenderHelper;
import net.minecraft.client.renderer.entity.Render;
import net.minecraft.client.renderer.entity.RenderItem;
import net.minecraft.client.renderer.entity.RenderManager;
import net.minecraft.client.renderer.texture.ITextureObject;
import net.minecraft.client.renderer.texture.TextureManager;
import net.minecraft.client.renderer.texture.TextureMap;
import net.minecraft.client.resources.IResource;
import net.minecraft.client.resources.IResourceManager;
import net.minecraft.client.resources.SimpleResource;
import net.minecraft.client.resources.model.ModelManager;
import net.minecraft.client.settings.GameSettings;
import net.minecraft.entity.DataWatcher;
import net.minecraft.entity.Entity;
import net.minecraft.entity.EntityList;
import net.minecraft.entity.EntityLivingBase;
import net.minecraft.entity.player.EntityPlayer;
import net.minecraft.item.Item;
import net.minecraft.item.ItemArmor;
import net.minecraft.item.ItemStack;
import net.minecraft.util.ResourceLocation;
import net.minecraft.util.Rotations;
import org.lwjgl.opengl.GL11;

/**
 * Runs the entity renderers and ItemRenderer of the vanilla client on the recording GL of gl/ and writes every quad:
 * where it is, its texture coordinates, its colour with the light of RenderHelper. tests/high_188_frame_test.c draws
 * the same entities with render.m and compares.
 *
 *   FrameOracle188 ASSETS CLIENT.JAR OUT.bin SEED CASES
 */
public class FrameOracle188 {
    static File root;
    static ZipFile jar;
    static DataOutputStream out;
    static Client188 client;
    static Minecraft mc;
    static Random rnd;

    static class Files implements net.minecraft.client.resources.IReloadableResourceManager {
        public void reloadResources(List<net.minecraft.client.resources.IResourcePack> l) { }
        public void registerReloadListener(net.minecraft.client.resources.IResourceManagerReloadListener l) { }
        public Set<String> getResourceDomains() { return Collections.singleton("minecraft"); }
        public IResource getResource(ResourceLocation l) throws IOException {
            File f = new File(root, l.getResourceDomain() + "/" + l.getResourcePath());
            InputStream in;
            if (f.exists()) in = new FileInputStream(f);
            else {
                ZipEntry e = jar.getEntry("assets/" + l.getResourceDomain() + "/" + l.getResourcePath());
                if (e == null) throw new FileNotFoundException(l.toString());
                in = jar.getInputStream(e);
            }
            return new SimpleResource("1.8.8", l, in, null, null);
        }
        public List<IResource> getAllResources(ResourceLocation l) throws IOException { return Collections.singletonList(getResource(l)); }
    }

    static final List<String> names = new ArrayList<String>();

    /** Gives every texture a number and loads nothing. */
    static class Textures extends TextureManager {
        final Map<String, Integer> ids = new HashMap<String, Integer>();
        Textures() { super(new Files()); }
        int id(ResourceLocation l) {
            Integer n = ids.get(l.getResourcePath());
            if (n == null) { ids.put(l.getResourcePath(), n = names.size() + 1000); names.add(l.getResourcePath()); }
            return n;
        }
        /* the coat of a horse is made of layers: their names, one after the other */
        @Override public boolean loadTexture(ResourceLocation l, ITextureObject t) {
            if (t instanceof net.minecraft.client.renderer.texture.LayeredTexture) {
                String all = "";
                for (String s : ((net.minecraft.client.renderer.texture.LayeredTexture) t).layeredTextureNames) if (s != null) all += (all.isEmpty() ? "" : "+") + s.replace("textures/", "").replace(".png", "");
                ids.put(l.getResourcePath(), id(new ResourceLocation("textures/" + all + ".png")));
            }
            return true;
        }
        @Override public void bindTexture(ResourceLocation l) { net.minecraft.client.renderer.GlStateManager.bindTexture(id(l)); }
        @Override public ITextureObject getTexture(final ResourceLocation l) {
            return new ITextureObject() {
                public void setBlurMipmap(boolean a, boolean b) { }
                public void restoreLastBlurMipmap() { }
                public void loadTexture(IResourceManager m) { }
                public int getGlTextureId() { return id(l); }
            };
        }
    }

    static final List<GL11.Quad> quads = new ArrayList<GL11.Quad>();

    static float f(float lo, float hi) { return lo + rnd.nextFloat() * (hi - lo); }
    static boolean chance(int n) { return rnd.nextInt(n) == 0; }

    static void set(Class<?> c, Object o, String name, Object v) throws Exception { Client188.set(c, o, name, v); }

    static void stack(ItemStack s) throws IOException {
        out.writeInt(s == null ? -1 : Item.getIdFromItem(s.getItem()));
        out.writeInt(s == null ? 0 : s.stackSize);
        out.writeInt(s == null ? 0 : s.getMetadata());
        out.writeByte(s != null && s.hasEffect() ? 1 : 0);
        out.writeInt(s == null || !(s.getItem() instanceof ItemArmor) || !((ItemArmor) s.getItem()).hasColor(s) ? 0 : ((ItemArmor) s.getItem()).getColor(s));
    }

    static void flush() throws IOException {
        out.writeInt(quads.size());
        for (GL11.Quad q : quads) {
            out.writeInt(q.texture);
            out.writeShort((q.cull ? q.face == 1028 ? 512 : 256 : 0) | (q.blend ? 1 : 0) | (q.lightmap ? 2 : 0) | (q.overlay ? 4 : 0) | (q.depthMask ? 8 : 0) | (q.textured ? 16 : 0) | (q.colorMask ? 32 : 0) | (q.depthFunc == 514 ? 64 : 0) | (q.lights ? 128 : 0));
            out.writeInt(q.blendSrc);
            out.writeInt(q.blendDst);
            out.writeFloat(q.alpha);
            for (int k = 0; k < 4; k++) out.writeFloat(q.overlayColor[k]);
            for (int i = 0; i < 4; i++) {
                for (int k = 0; k < 3; k++) out.writeFloat(q.pos[i][k]);
                for (int k = 0; k < 2; k++) out.writeFloat(q.uv[i][k]);
                for (int k = 0; k < 4; k++) out.writeFloat(q.color[i][k]);
                for (int k = 0; k < 2; k++) out.writeFloat(q.light[i][k]);
            }
        }
        quads.clear();
    }

    static ItemStack item(int id, int damage, int count) {
        ItemStack s = new ItemStack(Item.getItemById(id), count, damage);
        if (chance(4)) s.addEnchantment(net.minecraft.enchantment.Enchantment.unbreaking, 1);
        return s;
    }

    static final int[][] HELD = {{276, 0}, {267, 0}, {261, 0}, {1, 0}, {4, 0}, {54, 0}, {50, 0}, {346, 0}, {280, 0}, {322, 0}, {373, 16421}, {278, 0}, {18, 1}, {20, 0}, {35, 14}, {85, 0}, {53, 0},
        {44, 3}, {102, 0}, {31, 1}, {69, 0}, {81, 0}, {145, 0}, {106, 0}, {351, 4}, {383, 50}, {298, 0}, {326, 0}, {355, 0}, {323, 0}, {170, 0}, {79, 0}, {95, 3}, {166, 0}, {130, 0}, {397, 1}, {397, 3}};

    static ItemStack held() { int[] h = HELD[rnd.nextInt(HELD.length)]; return item(h[0], h[1], 1 + rnd.nextInt(3)); }

    static void pose(EntityLivingBase e) {
        e.prevRenderYawOffset = f(-180, 180);
        e.renderYawOffset = e.prevRenderYawOffset + f(-40, 40);
        e.rotationYawHead = e.renderYawOffset + f(-75, 75);
        if (chance(6)) e.rotationYawHead += chance(2) ? 360 : -360;
        e.prevRotationYawHead = e.rotationYawHead + f(-20, 20);
        e.rotationPitch = f(-90, 90);
        e.prevRotationPitch = e.rotationPitch + f(-10, 10);
        e.rotationYaw = e.rotationYawHead;
        e.prevRotationYaw = e.prevRotationYawHead;
        e.limbSwing = f(0, 200);
        e.limbSwingAmount = chance(3) ? 0 : f(0, 1.3F);
        e.prevLimbSwingAmount = chance(3) ? 0 : f(0, 1.3F);
        if (chance(2)) { e.prevSwingProgress = f(0, 0.8F); e.swingProgress = e.prevSwingProgress + 1 / 6F; }
        else e.prevSwingProgress = e.swingProgress = 0;
        e.ticksExisted = rnd.nextInt(3000);
        e.hurtTime = chance(4) ? 1 + rnd.nextInt(9) : 0;
        e.deathTime = chance(8) ? 1 + rnd.nextInt(19) : 0;
    }

    static void watch(DataWatcher w, int index, Object value) { w.updateObject(index, value); }

    /** The DataWatcher values the renderer of this mob looks at. */
    static void mood(Entity e, int type) {
        DataWatcher w = e.getDataWatcher();
        boolean child = chance(3);
        switch (type) {
        case 51: watch(w, 13, (byte) rnd.nextInt(2)); break;
        case 54: watch(w, 12, (byte) (child ? 1 : 0)); watch(w, 13, (byte) rnd.nextInt(2)); break;
        case 57: watch(w, 12, (byte) (child ? 1 : 0)); break;
        case 55: case 62: watch(w, 16, (byte) (1 << rnd.nextInt(3))); break;
        case 53: break;
        case 56: watch(w, 16, (byte) rnd.nextInt(2)); break;
        case 58: watch(w, 16, (short) (chance(2) ? 0 : 2)); watch(w, 18, (byte) rnd.nextInt(2)); break;
        case 90: watch(w, 12, (byte) (child ? -1 : 0)); watch(w, 16, (byte) rnd.nextInt(2)); break;
        case 91: watch(w, 12, (byte) (child ? -1 : 0)); watch(w, 16, (byte) (rnd.nextInt(16) | rnd.nextInt(2) << 4)); break;
        case 92: case 93: case 96: watch(w, 12, (byte) (child ? -1 : 0)); break;
        case 95: watch(w, 12, (byte) (child ? -1 : 0)); watch(w, 16, (byte) new int[] {0, 1, 2, 4, 5}[rnd.nextInt(5)]); watch(w, 18, f(0.5F, 20)); watch(w, 20, (byte) rnd.nextInt(16)); break;
        case 98: watch(w, 12, (byte) (child ? -1 : 0)); if (chance(2)) watch(w, 0, (byte) (chance(2) ? 2 : 8)); watch(w, 16, (byte) new int[] {0, 1, 4, 5}[rnd.nextInt(4)]); watch(w, 18, (byte) rnd.nextInt(4)); break;
        case 100: watch(w, 12, (byte) (child ? -1 : 0)); watch(w, 16, rnd.nextInt(2) * 4 | rnd.nextInt(2) * 8); watch(w, 19, (byte) (chance(2) ? 0 : rnd.nextInt(5))); watch(w, 20, (chance(8) ? rnd.nextInt(9) : rnd.nextInt(7)) | (chance(8) ? rnd.nextInt(7) : rnd.nextInt(5)) << 8);
            if (((net.minecraft.entity.passive.EntityHorse) e).getHorseType() == 0) watch(w, 22, chance(8) ? rnd.nextInt(6) : rnd.nextInt(4));
            break;
        case 64: watch(w, 20, chance(2) ? 0 : rnd.nextInt(220)); break;
        case 65: watch(w, 16, (byte) rnd.nextInt(2)); break;
        case 68: watch(w, 16, chance(3) ? 4 : 0); break;
        case 101: watch(w, 12, (byte) (child ? -1 : 0)); watch(w, 18, (byte) (chance(7) ? 99 : rnd.nextInt(6))); break;
        case 120: watch(w, 12, (byte) (child ? -1 : 0)); watch(w, 16, rnd.nextInt(5)); break;
        default: break;
        }
    }

    /** What a mob animates by itself on the client: the table of Mc188EntityPose. */
    static double[] before = new double[4], now = new double[4];
    static int[] ticks = new int[2];
    static Entity target;

    static void both(Class<?> c, Object e, int i, String old, String cur, float lo, float hi) throws Exception {
        float a = f(lo, hi), b = f(lo, hi);
        set(c, e, old, a);
        set(c, e, cur, b);
        before[i] = a;
        now[i] = b;
    }

    static void drive(EntityLivingBase e, int type) throws Exception {
        DataWatcher w = e.getDataWatcher();

        before = new double[4];
        now = new double[4];
        ticks = new int[2];
        target = null;
        switch (type) {
        case 50: {
            int a = chance(3) ? 0 : rnd.nextInt(31), b = chance(3) ? 0 : rnd.nextInt(31);
            set(net.minecraft.entity.monster.EntityCreeper.class, e, "lastActiveTime", a);
            set(net.minecraft.entity.monster.EntityCreeper.class, e, "timeSinceIgnited", b);
            before[0] = a;
            now[0] = b;
            watch(w, 17, (byte) (chance(3) ? 1 : 0));
            break;
        }
        case 93: both(net.minecraft.entity.passive.EntityChicken.class, e, 0, "field_70888_h", "wingRotation", 0, 40); both(net.minecraft.entity.passive.EntityChicken.class, e, 1, "field_70884_g", "destPos", 0, 1); break;
        case 55: case 62: both(net.minecraft.entity.monster.EntitySlime.class, e, 0, "prevSquishFactor", "squishFactor", -0.5F, 1); break;
        case 95:
            both(net.minecraft.entity.passive.EntityWolf.class, e, 0, "headRotationCourseOld", "headRotationCourse", 0, 1);
            both(net.minecraft.entity.passive.EntityWolf.class, e, 1, "prevTimeWolfIsShaking", "timeWolfIsShaking", 0, chance(2) ? 2 : 0.0001F);
            set(net.minecraft.entity.passive.EntityWolf.class, e, "isWet", (ticks[0] = rnd.nextInt(2)) != 0);
            break;
        case 100:
            both(net.minecraft.entity.passive.EntityHorse.class, e, 0, "prevHeadLean", "headLean", 0, 1);
            both(net.minecraft.entity.passive.EntityHorse.class, e, 1, "prevRearingAmount", "rearingAmount", 0, 1);
            both(net.minecraft.entity.passive.EntityHorse.class, e, 2, "prevMouthOpenness", "mouthOpenness", 0, 1);
            if (chance(3)) { set(net.minecraft.entity.passive.EntityHorse.class, e, "prevHeadLean", 0F); before[0] = 0; }
            ((net.minecraft.entity.passive.EntityHorse) e).field_110278_bp = ticks[0] = chance(2) ? 0 : 1 + rnd.nextInt(8);
            break;
        case 94:
            both(net.minecraft.entity.passive.EntitySquid.class, e, 0, "prevSquidPitch", "squidPitch", -180, 180);
            both(net.minecraft.entity.passive.EntitySquid.class, e, 1, "prevSquidYaw", "squidYaw", -180, 180);
            both(net.minecraft.entity.passive.EntitySquid.class, e, 3, "lastTentacleAngle", "tentacleAngle", 0, 0.8F);
            break;
        case 68:
            both(net.minecraft.entity.monster.EntityGuardian.class, e, 0, "field_175484_c", "field_175482_b", 0, 6);
            both(net.minecraft.entity.monster.EntityGuardian.class, e, 1, "field_175486_bm", "field_175485_bl", 0, 1);
            if (chance(2)) { set(net.minecraft.entity.monster.EntityGuardian.class, e, "field_175479_bo", ticks[0] = rnd.nextInt(81)); break; }
            watch(w, 17, 424242);
            set(net.minecraft.entity.monster.EntityGuardian.class, e, "field_175479_bo", ticks[0] = rnd.nextInt(81));        /* the new target started it again */
            if (chance(4)) break;                /* it is not there */
            target = chance(2) ? new net.minecraft.entity.passive.EntityPig(client.world) : new net.minecraft.entity.passive.EntitySquid(client.world);
            set(net.minecraft.entity.monster.EntityGuardian.class, e, "targetedEntity", target);
            break;
        case 64: {
            float[] p = {f(-40, 40), f(-40, 40)}, y = {f(-400, 400), f(-400, 400)};
            set(net.minecraft.entity.boss.EntityWither.class, e, "field_82220_d", p);
            set(net.minecraft.entity.boss.EntityWither.class, e, "field_82221_e", y);
            for (int i = 0; i < 2; i++) { before[i] = now[i] = p[i]; before[2 + i] = now[2 + i] = y[i]; }
            if (chance(2)) e.setHealth(f(1, 300));
            break;
        }
        case 63: {
            net.minecraft.entity.boss.EntityDragon d = (net.minecraft.entity.boss.EntityDragon) e;
            float bend = chance(4) ? 0 : 12, climb = chance(4) ? 0 : 1.5F;
            double yaw = f(-180, 180), y = f(50, 80);

            both(net.minecraft.entity.boss.EntityDragon.class, e, 0, "prevAnimTime", "animTime", 0, 4);
            d.ringBufferIndex = rnd.nextInt(64);
            for (int i = 0; i < 64; i++) {
                double[] step = d.ringBuffer[d.ringBufferIndex - i & 63];
                step[0] = net.minecraft.util.MathHelper.wrapAngleTo180_double(yaw += f(-bend, bend));
                step[1] = y += f(-climb, climb);
            }
            d.hurtTime = chance(3) ? 1 + rnd.nextInt(9) : 0;
            d.deathTime = 0;
            if (chance(3)) { d.setHealth(0); d.deathTicks = 1 + rnd.nextInt(200); }
            if (chance(2)) {
                target = new net.minecraft.entity.item.EntityEnderCrystal(client.world);
                target.ticksExisted = rnd.nextInt(2000);
                ((net.minecraft.entity.item.EntityEnderCrystal) target).innerRotation = spin(target);
                d.healingEnderCrystal = (net.minecraft.entity.item.EntityEnderCrystal) target;
            }
            break;
        }
        case 91: set(net.minecraft.entity.passive.EntitySheep.class, e, "sheepTimer", ticks[0] = chance(2) ? 0 : rnd.nextInt(41)); if (chance(6)) e.setCustomNameTag("jeb_"); break;
        case 99:
            set(net.minecraft.entity.monster.EntityIronGolem.class, e, "attackTimer", ticks[0] = chance(2) ? 0 : 1 + rnd.nextInt(10));
            set(net.minecraft.entity.monster.EntityIronGolem.class, e, "holdRoseTick", ticks[1] = chance(2) ? 0 : 1 + rnd.nextInt(400));
            break;
        case 101:
            set(net.minecraft.entity.passive.EntityRabbit.class, e, "field_175535_bn", ticks[1] = chance(3) ? 0 : 10);
            set(net.minecraft.entity.passive.EntityRabbit.class, e, "field_175540_bm", ticks[0] = rnd.nextInt(ticks[1] + 1));
            if (chance(6)) e.setCustomNameTag(chance(2) ? "Toast" : "\u00a7cToast");
            break;
        default: break;
        }
    }

    /** The client starts the turn of a crystal at random: render.m takes it from its number. */
    static int spin(Entity e) { return e.ticksExisted + (int) ((e.getEntityId() * 0x9E3779B1L & 0xFFFFFFFFL) % 100000); }

    static void player(net.minecraft.entity.player.EntityPlayer p) throws Exception {
        String[] axis = {"X", "Y", "Z"};
        double[] at = {p.posX, p.posY, p.posZ};

        before = new double[4];
        now = new double[4];
        ticks = new int[2];
        target = null;
        for (int i = 0; i < 3; i++) {
            before[i] = at[i] + f(-3, 3);
            now[i] = at[i] + f(-3, 3);
            set(net.minecraft.entity.player.EntityPlayer.class, p, "prevChasingPos" + axis[i], before[i]);
            set(net.minecraft.entity.player.EntityPlayer.class, p, "chasingPos" + axis[i], now[i]);
        }
    }

    /** What one player leaves in the model that all of them share, and the next would show: the place of the ears, the pose under a spectator. */
    static void forget() throws Exception {
        Field f = RenderManager.class.getDeclaredField("skinMap");

        f.setAccessible(true);
        for (Object o : ((Map<?, ?>) f.get(mc.getRenderManager())).values()) {
            net.minecraft.client.model.ModelPlayer m = ((net.minecraft.client.renderer.entity.RenderPlayer) o).getMainModel();
            Field ear = net.minecraft.client.model.ModelPlayer.class.getDeclaredField("bipedDeadmau5Head");

            ear.setAccessible(true);
            net.minecraft.client.model.ModelRenderer r = (net.minecraft.client.model.ModelRenderer) ear.get(m);
            r.rotateAngleX = r.rotateAngleY = r.rotateAngleZ = r.rotationPointX = r.rotationPointY = r.rotationPointZ = 0;
            m.isSneak = m.aimedBow = false;
            m.heldItemLeft = m.heldItemRight = 0;
        }
    }

    static String picture(ResourceLocation l) { return l == null ? "" : l.getResourcePath().replace("textures/", "").replace(".png", ""); }

    /** 1 + BlockBed.FACING of the bed the next entity sleeps in. */
    static int bed;

    static void entity(String label, int kind, int type, EntityLivingBase e, boolean slim, int use) throws Exception {
        double[] p = {f(-6, 6), f(-2, 2), f(-6, 6)}, q;
        float t = f(0, 1);
        int has = 0;

        if (inWorld) p = new double[] {f(4, 12), f(66, 74), f(4, 12)};
        q = new double[] {p[0] + f(-0.4F, 0.4F), p[1] + f(-0.4F, 0.4F), p[2] + f(-0.4F, 0.4F)};
        if (inWorld && e.ticksExisted == 0) q = p.clone();
        int[] meta = new int[24];
        Render<?> r = mc.getRenderManager().getEntityRenderObject(e);

        e.setPosition(p[0], p[1], p[2]);
        e.lastTickPosX = e.prevPosX = q[0]; e.lastTickPosY = e.prevPosY = q[1]; e.lastTickPosZ = e.prevPosZ = q[2];
        if (target != null) {
            double[] d = {p[0] + f(-12, 12), p[1] + f(-6, 6), p[2] + f(-12, 12)};
            target.setPosition(d[0], d[1], d[2]);
            target.lastTickPosX = target.prevPosX = d[0] + f(-0.4F, 0.4F); target.lastTickPosY = target.prevPosY = d[1] + f(-0.4F, 0.4F); target.lastTickPosZ = target.prevPosZ = d[2] + f(-0.4F, 0.4F);
        }
        if (kind == 0) { player((net.minecraft.entity.player.EntityPlayer) e); forget(); }
        Entity vehicle = bed > 0 || chance(4) == false ? null : chance(3) ? new net.minecraft.entity.item.EntityBoat(client.world) : new net.minecraft.entity.passive.EntityPig(client.world);
        if (vehicle instanceof EntityLivingBase) {
            ((EntityLivingBase) vehicle).prevRenderYawOffset = e.prevRotationYawHead + f(-150, 150);
            ((EntityLivingBase) vehicle).renderYawOffset = ((EntityLivingBase) vehicle).prevRenderYawOffset + f(-30, 30);
        }
        e.ridingEntity = vehicle;
        e.riddenByEntity = chance(4) ? new net.minecraft.entity.passive.EntityPig(client.world) : null;
        client.world.getWorldInfo().setWorldTotalTime(rnd.nextInt(chance(2) ? 1000 : 100000000));
        if (inWorld) place(e);
        boolean watcher = e instanceof AbstractClientPlayer && ((AbstractClientPlayer) e).isSpectator();
        String skin = e instanceof AbstractClientPlayer ? picture(((AbstractClientPlayer) e).getLocationSkin()) : "", cape = e instanceof AbstractClientPlayer ? picture(((AbstractClientPlayer) e).getLocationCape()) : "";
        boolean ears = e instanceof AbstractClientPlayer && e.getName().equals("deadmau5") && ((AbstractClientPlayer) e).hasSkin();
        out.writeInt(1);
        out.writeUTF(label);
        out.writeUTF(skin);
        out.writeUTF(cape);
        out.writeUTF(e.hasCustomName() ? e.getCustomNameTag() : "");
        for (double v : before) out.writeDouble(v);
        for (double v : now) out.writeDouble(v);
        for (int v : ticks) out.writeInt(v);
        float[] stride = new float[4];
        if (kind == 0 && chance(2)) {
            net.minecraft.entity.player.EntityPlayer who = (net.minecraft.entity.player.EntityPlayer) e;
            who.prevDistanceWalkedModified = stride[0] = f(0, 300);
            who.distanceWalkedModified = stride[1] = stride[0] + f(0, 0.3F);
            who.prevCameraYaw = stride[2] = f(0, 0.1F);
            who.cameraYaw = stride[3] = f(0, 0.1F);
        }
        for (float v : stride) out.writeFloat(v);
        out.writeFloat(e.getMaxHealth());
        out.writeFloat(type == 95 && kind == 1 ? e.getDataWatcher().getWatchableObjectFloat(18) : 0);
        out.writeLong(client.world.getTotalWorldTime());
        out.writeByte((target != null ? 1 : 0) | (vehicle != null ? 2 : 0) | (vehicle instanceof EntityLivingBase ? 4 : 0) | (watcher ? 8 : 0) | (ears ? 16 : 0) | (e.riddenByEntity != null ? 32 : 0));
        {
            Entity a = target != null ? target : e;
            EntityLivingBase v = vehicle instanceof EntityLivingBase ? (EntityLivingBase) vehicle : e;
            out.writeInt(a.getEntityId());
            for (double d : new double[] {a.posX, a.posY, a.posZ, a.prevPosX, a.prevPosY, a.prevPosZ}) out.writeDouble(d);
            out.writeFloat(a.height);
            out.writeFloat(a.getEyeHeight());
            out.writeInt(a.ticksExisted);
            out.writeFloat(v.prevRenderYawOffset);
            out.writeFloat(v.renderYawOffset);
            for (int i = 0; i < 32; i++) for (int k = 0; k < 2; k++)
                out.writeDouble(type == 63 && kind == 1 ? ((net.minecraft.entity.boss.EntityDragon) e).ringBuffer[((net.minecraft.entity.boss.EntityDragon) e).ringBufferIndex - i & 63][k] : 0);
        }
        out.writeInt(e.getEntityId());
        out.writeInt(kind);
        out.writeInt(type);
        for (double v : p) out.writeDouble(v);
        for (double v : q) out.writeDouble(v);
        for (float v : new float[] {e.rotationYaw, e.rotationPitch, e.prevRotationYaw, e.prevRotationPitch, e.rotationYawHead, e.prevRotationYawHead, e.renderYawOffset, e.prevRenderYawOffset,
            e.limbSwing, e.limbSwingAmount, e.prevLimbSwingAmount, e.swingProgress, e.prevSwingProgress, e.width, e.height, t}) out.writeFloat(v);
        out.writeByte(e.isSneaking() ? 1 : 0);
        out.writeByte(use);
        out.writeByte(slim ? 1 : 0);
        out.writeInt(e.ticksExisted);
        out.writeInt(e.hurtTime);
        out.writeInt(type == 63 && kind == 1 ? ((net.minecraft.entity.boss.EntityDragon) e).deathTicks : e.deathTime);
        out.writeInt(bed);
        out.writeFloat(e.getHealth());
        for (DataWatcher.WatchableObject o : e.getDataWatcher().getAllWatched()) {
            int i = o.getDataValueId();
            if (i >= 24) continue;
            has |= 1 << i;
            if (o.getObject() instanceof Number) meta[i] = ((Number) o.getObject()).intValue();
        }
        out.writeInt(has);
        for (int m : meta) out.writeInt(m);
        for (int i = 0; i < 6; i++) {
            Rotations a = null;
            if (type == 78 && kind == 2) a = e.getDataWatcher().getWatchableObjectRotations(11 + i);
            out.writeFloat(a == null ? 0 : a.getX());
            out.writeFloat(a == null ? 0 : a.getY());
            out.writeFloat(a == null ? 0 : a.getZ());
        }
        for (int i = 0; i < 5; i++) stack(e.getEquipmentInSlot(i));
        out.writeFloat(e.getBrightness(t));
        start();
        if (inWorld) mc.getRenderManager().renderEntityStatic(e, t, false);
        else ((Render<Entity>) (Render) r).doRender(e, q[0] + (p[0] - q[0]) * t, q[1] + (p[1] - q[1]) * t, q[2] + (p[2] - q[2]) * t, e.prevRotationYaw + (e.rotationYaw - e.prevRotationYaw) * t, t);
        flush();
    }

    /** Models keep angles from one entity to the next, so every mob gets new ones. */
    static void renderers(Textures textures, RenderItem items) throws Exception {
        RenderManager manager = new RenderManager(textures, items);

        set(Minecraft.class, mc, "renderManager", manager);
        manager.cacheActiveRenderInfo(client.world, mc.fontRendererObj, client.player, null, mc.gameSettings, 1.0F);
        set(net.minecraft.client.renderer.entity.RenderEnderman.class, manager.getEntityClassRenderObject(net.minecraft.entity.monster.EntityEnderman.class), "rnd", new Random() {
            @Override public double nextGaussian() { return 0; }       /* an angry enderman trembles */
        });
    }

    static void wear(EntityLivingBase e) {
        for (int s = 1; s <= 4; s++) e.setCurrentItemOrArmor(s, chance(2) ? null : item(298 + rnd.nextInt(5) * 4 + 4 - s, 0, 1));
        if (chance(6)) e.setCurrentItemOrArmor(4, item(new int[] {397, 86, 1, 397}[rnd.nextInt(4)], 0, 1));
        ItemStack hat = e.getEquipmentInSlot(4);
        if (hat != null && Item.getIdFromItem(hat.getItem()) == 397) hat.setItemDamage(rnd.nextInt(5));
        e.setCurrentItemOrArmor(0, chance(4) ? null : held());
        for (int s = 1; s <= 4; s++) {
            ItemStack a = e.getEquipmentInSlot(s);
            if (a != null && a.getItem() instanceof ItemArmor && ((ItemArmor) a.getItem()).getArmorMaterial() == ItemArmor.ArmorMaterial.LEATHER && chance(2))
                ((ItemArmor) a.getItem()).setColor(a, rnd.nextInt(0x1000000));
        }
    }

    /** What S0E, S10, S11 and the DataWatcher say of an object, and its renderer. */
    static void object(String label, int type, Entity e, int data, int age, ItemStack held, String title) throws Exception {
        Render<?> r = mc.getRenderManager().getEntityRenderObject(e);
        float t = f(0, 1);
        double[] p = {e.posX, e.posY, e.posZ}, q = {p[0] + f(-0.4F, 0.4F), p[1] + f(-0.4F, 0.4F), p[2] + f(-0.4F, 0.4F)};
        int has = 0;
        int[] meta = new int[24];

        if (type == 71 || type == -2 || type == 77) q = p.clone();
        e.lastTickPosX = e.prevPosX = q[0]; e.lastTickPosY = e.prevPosY = q[1]; e.lastTickPosZ = e.prevPosZ = q[2];
        if (inWorld && e.ticksExisted == 0) q = p.clone();
        e.lastTickPosX = e.prevPosX = q[0]; e.lastTickPosY = e.prevPosY = q[1]; e.lastTickPosZ = e.prevPosZ = q[2];
        if (inWorld) place(e);
        out.writeInt(3);
        out.writeUTF(label);
        out.writeInt(type);
        out.writeInt(e.getEntityId());
        for (double v : p) out.writeDouble(v);
        for (double v : q) out.writeDouble(v);
        for (float v : new float[] {e.rotationYaw, e.rotationPitch, e.prevRotationYaw, e.prevRotationPitch, t, mc.getRenderManager().playerViewY, mc.getRenderManager().playerViewX}) out.writeFloat(v);
        out.writeInt(data);
        out.writeInt(e.ticksExisted);
        out.writeInt(age);
        out.writeUTF(title);
        for (DataWatcher.WatchableObject o : e.getDataWatcher().getAllWatched()) {
            int i = o.getDataValueId();
            if (i >= 24) continue;
            has |= 1 << i;
            if (o.getObject() instanceof Number) meta[i] = ((Number) o.getObject()).intValue();
        }
        out.writeInt(has);
        for (int m : meta) out.writeInt(m);
        out.writeFloat(e instanceof net.minecraft.entity.item.EntityMinecart ? ((net.minecraft.entity.item.EntityMinecart) e).getDamage()
            : e instanceof net.minecraft.entity.item.EntityBoat ? ((net.minecraft.entity.item.EntityBoat) e).getDamageTaken() : 0);
        out.writeInt(e instanceof net.minecraft.entity.item.EntityTNTPrimed ? ((net.minecraft.entity.item.EntityTNTPrimed) e).fuse
            : e instanceof net.minecraft.entity.item.EntityMinecartTNT ? ((net.minecraft.entity.item.EntityMinecartTNT) e).getFuseTicks() : -1);
        stack(held);
        out.writeFloat(e.getBrightness(t));
        start();
        if (inWorld) mc.getRenderManager().renderEntityStatic(e, t, false);
        else ((Render<Entity>) (Render) r).doRender(e, q[0] + (p[0] - q[0]) * t, q[1] + (p[1] - q[1]) * t, q[2] + (p[2] - q[2]) * t, e.prevRotationYaw + (e.rotationYaw - e.prevRotationYaw) * t, t);
        flush();
    }

    static void start() {
        GL11.reset();
        net.minecraft.client.renderer.GlStateManager.shadeModel(7424);              /* GL_FLAT: renderWorldPass, after the sections */
        net.minecraft.client.renderer.GlStateManager.color(1, 1, 1, 1);
        RenderHelper.enableStandardItemLighting();
        quads.clear();
    }

    static net.minecraft.block.state.IBlockState block() {
        int[] ids = {1, 2, 4, 5, 12, 13, 46, 54, 58, 61, 145, 152, 154, 18, 35};
        int id = ids[rnd.nextInt(ids.length)];
        return net.minecraft.block.Block.getBlockById(id).getStateFromMeta(id == 5 || id == 18 || id == 35 ? rnd.nextInt(4) : id == 154 ? 0 : id == 61 || id == 54 ? 2 : 0);
    }

    static void objects() throws Exception {
        net.minecraft.client.multiplayer.WorldClient w = client.world;
        double x = f(-6, 6), y = f(-2, 2), z = f(-6, 6);
        Entity e;
        if (inWorld) { x = f(4, 12); y = f(66, 74); z = f(4, 12); }
        ItemStack s = null;
        int data = 0, type, age = 0;
        String title = "";
        int[] types = {-1, -2, 1, 2, 2, 10, 50, 51, 60, 61, 62, 63, 64, 65, 66, 70, 71, 72, 73, 75, 76, 77};

        type = types[rnd.nextInt(types.length)];
        switch (type) {
        case -1: e = new net.minecraft.entity.item.EntityXPOrb(w, x, y, z, data = 1 + rnd.nextInt(chance(2) ? 40 : 3000)); age = rnd.nextInt(500); ((net.minecraft.entity.item.EntityXPOrb) e).xpColor = age; break;
        case -2: {
            net.minecraft.entity.item.EntityPainting.EnumArt[] art = net.minecraft.entity.item.EntityPainting.EnumArt.values();
            net.minecraft.entity.item.EntityPainting.EnumArt a = art[rnd.nextInt(art.length)];
            e = new net.minecraft.entity.item.EntityPainting(w, new net.minecraft.util.BlockPos(x, y, z), net.minecraft.util.EnumFacing.getHorizontal(data = rnd.nextInt(4)), a.title);
            title = a.title;
            break;
        }
        case 1: {
            net.minecraft.entity.item.EntityBoat boat = new net.minecraft.entity.item.EntityBoat(w);
            if (chance(2)) { boat.setTimeSinceHit(rnd.nextInt(11)); boat.setDamageTaken(f(0, 60)); boat.setForwardDirection(chance(2) ? 1 : -1); }
            e = boat;
            break;
        }
        case 2:
            e = new net.minecraft.entity.item.EntityItem(w, x, y, z, s = held());
            s.stackSize = 1 + rnd.nextInt(64);
            age = rnd.nextInt(500);
            set(net.minecraft.entity.item.EntityItem.class, e, "age", age);
            ((net.minecraft.entity.item.EntityItem) e).hoverStart = e.getEntityId() % 63 / 10.0F;
            break;
        case 10: e = net.minecraft.entity.item.EntityMinecart.func_180458_a(w, x, y, z, net.minecraft.entity.item.EntityMinecart.EnumMinecartType.byNetworkID(data = new int[] {0, 1, 2, 3, 5, 6}[rnd.nextInt(6)]));
            {
                net.minecraft.entity.item.EntityMinecart cart = (net.minecraft.entity.item.EntityMinecart) e;
                if (chance(2)) { cart.setRollingAmplitude(rnd.nextInt(11)); cart.setDamage(f(0, 60)); cart.setRollingDirection(chance(2) ? 1 : -1); }
                if (chance(3)) { cart.func_174899_a(block()); cart.setDisplayTileOffset(rnd.nextInt(17)); }
                if (data == 3 && !chance(3)) set(net.minecraft.entity.item.EntityMinecartTNT.class, e, "minecartTNTFuse", chance(2) ? rnd.nextInt(12) : rnd.nextInt(81));
            }
            break;
        case 50: e = new net.minecraft.entity.item.EntityTNTPrimed(w, x, y, z, null); age = rnd.nextInt(80); ((net.minecraft.entity.item.EntityTNTPrimed) e).fuse = 80 - age; break;
        case 51: e = new net.minecraft.entity.item.EntityEnderCrystal(w); age = rnd.nextInt(500); e.ticksExisted = age; ((net.minecraft.entity.item.EntityEnderCrystal) e).innerRotation = spin(e); break;
        case 60: e = new net.minecraft.entity.projectile.EntityArrow(w); break;
        case 61: e = new net.minecraft.entity.projectile.EntitySnowball(w); break;
        case 62: e = new net.minecraft.entity.projectile.EntityEgg(w); break;
        case 63: e = new net.minecraft.entity.projectile.EntityLargeFireball(w); break;
        case 64: e = new net.minecraft.entity.projectile.EntitySmallFireball(w); break;
        case 65: e = new net.minecraft.entity.item.EntityEnderPearl(w); break;
        case 66: e = new net.minecraft.entity.projectile.EntityWitherSkull(w); break;
        case 70: {
            net.minecraft.block.state.IBlockState st = block();
            e = new net.minecraft.entity.item.EntityFallingBlock(w, x, y + 100, z, st);
            data = net.minecraft.block.Block.getStateId(st);
            break;
        }
        case 71:
            e = new net.minecraft.entity.item.EntityItemFrame(w, new net.minecraft.util.BlockPos(x, y, z), net.minecraft.util.EnumFacing.getHorizontal(data = rnd.nextInt(4)));
            if (!chance(3)) { ((net.minecraft.entity.item.EntityItemFrame) e).setDisplayedItem(s = held()); ((net.minecraft.entity.item.EntityItemFrame) e).setItemRotation(rnd.nextInt(8)); s.stackSize = 1; }
            break;
        case 72: e = new net.minecraft.entity.item.EntityEnderEye(w); break;
        case 73: e = new net.minecraft.entity.projectile.EntityPotion(w, x, y, z, new ItemStack(net.minecraft.init.Items.potionitem, 1, data = new int[] {16388, 16421, 16385, 16393}[rnd.nextInt(4)])); break;
        case 75: e = new net.minecraft.entity.item.EntityExpBottle(w); break;
        case 76: e = new net.minecraft.entity.item.EntityFireworkRocket(w); break;
        default: e = new net.minecraft.entity.EntityLeashKnot(w, new net.minecraft.util.BlockPos(x, y, z)); break;
        }
        if (type != 71 && type != -2 && type != 77) {
            e.posX = x; e.posY = y; e.posZ = z;
            e.rotationYaw = f(-180, 180);
            e.prevRotationYaw = e.rotationYaw + f(-10, 10);
            e.rotationPitch = f(-90, 90);
            e.prevRotationPitch = e.rotationPitch + f(-10, 10);
        }
        e.ticksExisted = type == 50 || type == 51 || type == -1 ? age : rnd.nextInt(500);
        mc.getRenderManager().playerViewY = f(-180, 180);
        mc.getRenderManager().playerViewX = f(-90, 90);
        object(e.getClass().getSimpleName().replace("Entity", ""), type, e, data, age, s, title);
    }

    /** Chests, signs and heads: the renderers of TileEntityRendererDispatcher on a block alone in the world. */
    static void tiles() throws Exception {
        net.minecraft.util.BlockPos at = new net.minecraft.util.BlockPos(0, 64, 0);
        net.minecraft.tileentity.TileEntity t;
        int kind = rnd.nextInt(3), id, meta, extra = 0;
        float lid = chance(2) ? 0 : rnd.nextFloat();

        if (kind == 0) {
            id = new int[] {54, 130, 146}[rnd.nextInt(3)];
            meta = 2 + rnd.nextInt(4);
            if (id == 130) { t = new net.minecraft.tileentity.TileEntityEnderChest(); ((net.minecraft.tileentity.TileEntityEnderChest) t).lidAngle = ((net.minecraft.tileentity.TileEntityEnderChest) t).prevLidAngle = lid; }
            else {
                t = new net.minecraft.tileentity.TileEntityChest(id == 54 ? 0 : 1);
                ((net.minecraft.tileentity.TileEntityChest) t).lidAngle = ((net.minecraft.tileentity.TileEntityChest) t).prevLidAngle = lid;
                ((net.minecraft.tileentity.TileEntityChest) t).adjacentChestChecked = true;
                if (chance(2)) {
                    extra = 1;
                    net.minecraft.tileentity.TileEntityChest other = new net.minecraft.tileentity.TileEntityChest(id == 54 ? 0 : 1);
                    if (meta < 4) ((net.minecraft.tileentity.TileEntityChest) t).adjacentChestXPos = other;
                    else ((net.minecraft.tileentity.TileEntityChest) t).adjacentChestZPos = other;
                }
            }
        } else if (kind == 1) {
            id = chance(2) ? 63 : 68;
            meta = id == 63 ? rnd.nextInt(16) : 2 + rnd.nextInt(4);
            t = new net.minecraft.tileentity.TileEntitySign();
            for (int i = 0; i < 4; i++) ((net.minecraft.tileentity.TileEntitySign) t).signText[i] = null;
        } else {
            id = 144;
            meta = 1 + rnd.nextInt(5);
            t = new net.minecraft.tileentity.TileEntitySkull();
            ((net.minecraft.tileentity.TileEntitySkull) t).setType(rnd.nextInt(5));
            ((net.minecraft.tileentity.TileEntitySkull) t).setSkullRotation(rnd.nextInt(16));
            extra = ((net.minecraft.tileentity.TileEntitySkull) t).getSkullType() | ((net.minecraft.tileentity.TileEntitySkull) t).getSkullRotation() << 4;
        }
        t.setWorldObj(client.world);
        t.setPos(at);
        set(net.minecraft.tileentity.TileEntity.class, t, "blockType", net.minecraft.block.Block.getBlockById(id));
        set(net.minecraft.tileentity.TileEntity.class, t, "blockMetadata", meta);
        out.writeInt(4);
        out.writeUTF((kind == 0 ? "chest" : kind == 1 ? "sign" : "skull") + (extra == 1 && kind == 0 ? " pair" : ""));
        for (int v : new int[] {kind, id, meta, extra}) out.writeInt(v);
        out.writeFloat(lid);
        start();
        net.minecraft.client.renderer.tileentity.TileEntityRendererDispatcher.instance.getSpecialRenderer(t).renderTileEntityAt(t, 1.5, -0.5, 2.25, 0.5F, -1);
        flush();
    }

    static void hand(ItemRenderer r) throws Exception {
        EntityPlayer p = client.player;
        ItemStack s = chance(8) ? null : held();
        float prev = chance(2) ? 1 : f(0, 1), equip = chance(2) ? 1 : f(0, 1), t = f(0, 1);
        int use = s != null && s.getMaxItemUseDuration() > 0 && chance(2) ? 1 + rnd.nextInt(Math.min(s.getMaxItemUseDuration(), 60)) : 0;

        if (use > 40) use = s.getMaxItemUseDuration() - (use - 40);
        pose(p);
        p.hurtTime = p.deathTime = 0;
        p.prevRotationYaw = p.rotationYaw;       /* the mouse turns both (Entity.setAngles) */
        p.prevRotationPitch = p.rotationPitch;
        p.getDataWatcher().updateObject(10, (byte) 127);
        p.inventory.mainInventory[p.inventory.currentItem] = s;
        p.clearItemInUse();
        if (use > 0) p.setItemInUse(s, use);
        client.player.prevRenderArmYaw = p.rotationYaw + f(-60, 60);
        client.player.renderArmYaw = client.player.prevRenderArmYaw + f(-20, 20);
        client.player.prevRenderArmPitch = p.rotationPitch + f(-60, 60);
        client.player.renderArmPitch = client.player.prevRenderArmPitch + f(-20, 20);
        set(ItemRenderer.class, r, "itemToRender", s);
        set(ItemRenderer.class, r, "prevEquippedProgress", prev);
        set(ItemRenderer.class, r, "equippedProgress", equip);
        out.writeInt(2);
        out.writeUTF("hand " + (s == null ? "empty" : s.getItem().getUnlocalizedName() + (use > 0 ? " " + s.getItemUseAction() : "")));
        stack(s);
        for (float v : new float[] {prev, equip, p.getSwingProgress(t), p.prevRotationYaw + (p.rotationYaw - p.prevRotationYaw) * t, p.prevRotationPitch + (p.rotationPitch - p.prevRotationPitch) * t,
            client.player.prevRenderArmYaw + (client.player.renderArmYaw - client.player.prevRenderArmYaw) * t, client.player.prevRenderArmPitch + (client.player.renderArmPitch - client.player.prevRenderArmPitch) * t, t})
            out.writeFloat(v);
        out.writeInt(use);
        out.writeInt(s == null ? 0 : s.getMaxItemUseDuration());
        GL11.reset();
        net.minecraft.client.renderer.GlStateManager.color(1, 1, 1, 1);
        quads.clear();
        r.renderItemInFirstPerson(t);
        flush();
    }

    static final List<net.minecraft.block.state.IBlockState> around = new ArrayList<net.minecraft.block.state.IBlockState>();
    static final List<net.minecraft.block.state.IBlockState> falls = new ArrayList<net.minecraft.block.state.IBlockState>();
    static final List<net.minecraft.block.state.IBlockState> pushed = new ArrayList<net.minecraft.block.state.IBlockState>();
    static net.minecraft.client.renderer.tileentity.TileEntityPistonRenderer pistons;

    /** A block on the move among random ones: the seven of every side around it go to the file too. */
    static void piston() throws Exception {
        net.minecraft.util.EnumFacing facing = net.minecraft.util.EnumFacing.getFront(rnd.nextInt(6));
        net.minecraft.util.BlockPos at = new net.minecraft.util.BlockPos(3 + rnd.nextInt(10), 67 + rnd.nextInt(10), 3 + rnd.nextInt(10));
        net.minecraft.world.chunk.Chunk chunk = client.world.getChunkFromBlockCoords(at);
        net.minecraft.world.chunk.storage.ExtendedBlockStorage cells = new net.minecraft.world.chunk.storage.ExtendedBlockStorage(64, true);
        net.minecraft.block.state.IBlockState state;
        int kind = rnd.nextInt(6), density = rnd.nextInt(10);
        boolean sticky = chance(2), extending = kind == 0 || kind > 1 && chance(2), falling = kind == 4;
        double x = f(-20, 20), y = f(-20, 20), z = f(-20, 20);
        float partial = rnd.nextFloat(), last = rnd.nextInt(3) / 2F, progress = Math.min(1, last + 0.5F);

        if (chance(20)) last = progress;
        if (kind == 0) state = net.minecraft.init.Blocks.piston_head.getStateFromMeta(facing.getIndex() | (sticky ? 8 : 0));
        else if (kind == 1) state = (sticky ? net.minecraft.init.Blocks.sticky_piston : net.minecraft.init.Blocks.piston).getStateFromMeta(facing.getIndex());
        else if (falling) state = falls.get(rnd.nextInt(falls.size()));
        else state = pushed.get(rnd.nextInt(pushed.size()));
        chunk.getBlockStorageArray()[4] = cells;
        for (int i = 0; i < 256; i++) chunk.getBiomeArray()[i] = (byte) pickBiome();
        for (int dy = -3; dy <= 3; dy++) for (int dz = -3; dz <= 3; dz++) for (int dx = -3; dx <= 3; dx++) {
            net.minecraft.util.BlockPos p = at.add(dx, dy, dz);
            cells.set(p.getX(), p.getY() & 15, p.getZ(), rnd.nextInt(10) >= density ? net.minecraft.init.Blocks.air.getDefaultState() : around.get(rnd.nextInt(around.size())));
            cells.setExtSkylightValue(p.getX(), p.getY() & 15, p.getZ(), chance(3) ? 0 : rnd.nextInt(16));
            cells.setExtBlocklightValue(p.getX(), p.getY() & 15, p.getZ(), chance(3) ? 0 : rnd.nextInt(16));
        }
        if (!falling) cells.set(at.getX(), at.getY() & 15, at.getZ(), net.minecraft.init.Blocks.piston_extension.getStateFromMeta(facing.getIndex() | (sticky ? 8 : 0)));
        net.minecraft.tileentity.TileEntityPiston t = new net.minecraft.tileentity.TileEntityPiston(state, facing, extending, kind == 1);
        t.setWorldObj(client.world);
        t.setPos(at);
        set(net.minecraft.tileentity.TileEntityPiston.class, t, "lastProgress", last);
        set(net.minecraft.tileentity.TileEntityPiston.class, t, "progress", progress);
        out.writeInt(5);
        out.writeUTF(kind == 0 ? "piston head" : kind == 1 ? "piston pulling back" : falling ? "falling block" : "pushed block");
        for (int v : new int[] {at.getX(), at.getY(), at.getZ(), net.minecraft.block.Block.BLOCK_STATE_IDS.get(state), facing.getIndex(), extending ? 1 : 0, kind == 1 ? 1 : falling ? 2 : 0}) out.writeInt(v);
        for (float v : new float[] {last, progress, partial}) out.writeFloat(v);
        for (double v : new double[] {x, y, z}) out.writeDouble(v);
        for (int dy = -3; dy <= 3; dy++) for (int dz = -3; dz <= 3; dz++) for (int dx = -3; dx <= 3; dx++) {
            net.minecraft.util.BlockPos p = at.add(dx, dy, dz);
            out.writeShort(net.minecraft.block.Block.BLOCK_STATE_IDS.get(client.world.getBlockState(p)));
            out.writeByte(cells.getExtSkylightValue(p.getX(), p.getY() & 15, p.getZ()));
            out.writeByte(cells.getExtBlocklightValue(p.getX(), p.getY() & 15, p.getZ()));
        }
        for (int dz = -3; dz <= 3; dz++) for (int dx = -3; dx <= 3; dx++) out.writeByte(chunk.getBiomeArray()[(at.getZ() + dz) << 4 | at.getX() + dx]);
        start();
        if (falling) {
            net.minecraft.entity.item.EntityFallingBlock e = new net.minecraft.entity.item.EntityFallingBlock(client.world, at.getX() + rnd.nextDouble(), at.getY() + rnd.nextDouble(), at.getZ() + rnd.nextDouble(), state);
            mc.getRenderManager().getEntityRenderObject(e).doRender(e, x, y, z, 0, partial);
        } else pistons.renderTileEntityAt(t, x, y, z, partial, -1);
        flush();
    }

    static boolean inWorld;

    /** What an entity stands in: the blocks and the light of a chunk section, a viewer, fire, a name, a leash. */
    static void place(Entity e) throws Exception {
        RenderManager manager = mc.getRenderManager();
        net.minecraft.world.chunk.Chunk chunk = client.world.getChunkFromChunkCoords(0, 0);
        net.minecraft.world.chunk.storage.ExtendedBlockStorage cells = new net.minecraft.world.chunk.storage.ExtendedBlockStorage(64, true);
        int density = rnd.nextInt(6), floor = net.minecraft.util.MathHelper.floor_double(e.posY) - 1;
        double[] cam = {e.posX + f(-8, 8), e.posY + f(-4, 4), e.posZ + f(-8, 8)}, me = {cam[0] + f(-0.5F, 0.5F), cam[1] + f(-0.5F, 0.5F), cam[2] + f(-0.5F, 0.5F)};
        EntityLivingBase living = e instanceof EntityLivingBase ? (EntityLivingBase) e : null;
        net.minecraft.entity.EntityLiving mob = e instanceof net.minecraft.entity.EntityLiving ? (net.minecraft.entity.EntityLiving) e : null;
        Entity holder = null;
        boolean tagged = living != null, named = chance(2), always = chance(2), pointed = chance(2), gui = !chance(8), spectator = chance(6);
        int flags = e.getDataWatcher().getWatchableObjectByte(0) & ~33;

        if (!(e instanceof net.minecraft.entity.EntityHanging)) e.setPosition(e.posX, e.posY, e.posZ);
        if (chance(10)) cam = new double[] {cam[0] + f(-30, 30), cam[1], cam[2] + f(-30, 30)};
        chunk.getBlockStorageArray()[4] = cells;
        java.util.Arrays.fill(chunk.getBiomeArray(), (byte) pickBiome());
        out.writeInt(6);
        out.writeByte(chunk.getBiomeArray()[0]);
        for (int y = 0; y < 16; y++) for (int z = 0; z < 16; z++) for (int x = 0; x < 16; x++) {
            if (bed > 0 && x == 4 && y == 6 && z == 4) cells.set(x, y, z, (chance(4) ? net.minecraft.init.Blocks.air : net.minecraft.init.Blocks.bed).getStateFromMeta(8 | bed - 1));
            else cells.set(x, y, z, y + 64 == floor && !chance(4) ? net.minecraft.init.Blocks.stone.getDefaultState() : rnd.nextInt(10) >= density ? net.minecraft.init.Blocks.air.getDefaultState() : around.get(rnd.nextInt(around.size())));
            if (e instanceof net.minecraft.entity.item.EntityMinecart && chance(2) && Math.abs(x + 0.5 - e.posX) < 2 && Math.abs(z + 0.5 - e.posZ) < 2 && Math.abs(y + 64 - e.posY) < 2.5) {
                net.minecraft.block.Block track = new net.minecraft.block.Block[] {net.minecraft.init.Blocks.rail, net.minecraft.init.Blocks.golden_rail, net.minecraft.init.Blocks.detector_rail,
                    net.minecraft.init.Blocks.activator_rail}[rnd.nextInt(4)];
                cells.set(x, y, z, track.getStateFromMeta(track == net.minecraft.init.Blocks.rail ? rnd.nextInt(10) : rnd.nextInt(6) | rnd.nextInt(2) << 3));
            }
            cells.setExtSkylightValue(x, y, z, chance(3) ? 0 : rnd.nextInt(16));
            cells.setExtBlocklightValue(x, y, z, chance(3) ? 0 : rnd.nextInt(16));
            out.writeShort(net.minecraft.block.Block.BLOCK_STATE_IDS.get(cells.get(x, y, z)));
            out.writeByte(cells.getExtSkylightValue(x, y, z));
            out.writeByte(cells.getExtBlocklightValue(x, y, z));
        }
        if (chance(3) && !(e instanceof net.minecraft.entity.EntityHanging)) flags |= 1;
        if (living != null && chance(8)) flags |= 32;
        watch(e.getDataWatcher(), 0, (byte) flags);
        if (mob != null) {
            if (named) e.setCustomNameTag(NAMES[rnd.nextInt(NAMES.length)]);
            named = e.hasCustomName();
            e.setAlwaysRenderNameTag(always);
            tagged = named;
            if (chance(2)) {
                holder = chance(3) ? client.player : chance(2) ? new net.minecraft.entity.passive.EntityPig(client.world)
                    : new net.minecraft.entity.EntityLeashKnot(client.world, new net.minecraft.util.BlockPos(e.posX + f(-5, 5), e.posY + f(-3, 3), e.posZ + f(-5, 5)));
                if (!(holder instanceof net.minecraft.entity.EntityLeashKnot)) holder.setPosition(e.posX + f(-5, 5), e.posY + f(-3, 3), e.posZ + f(-5, 5));
                holder.prevPosX = holder.posX + f(-0.4F, 0.4F); holder.prevPosY = holder.posY + f(-0.4F, 0.4F); holder.prevPosZ = holder.posZ + f(-0.4F, 0.4F);
                holder.rotationYaw = f(-180, 180); holder.prevRotationYaw = holder.rotationYaw + f(-20, 20);
                holder.rotationPitch = f(-90, 90); holder.prevRotationPitch = holder.rotationPitch + f(-20, 20);
                if (holder == client.player) me = new double[] {holder.posX, holder.posY, holder.posZ};
            }
            mob.setLeashedToEntity(holder, false);
        } else if (!(e instanceof net.minecraft.entity.player.EntityPlayer) && !(e instanceof net.minecraft.entity.EntityHanging)) {
            if (named) e.setCustomNameTag(NAMES[rnd.nextInt(NAMES.length)]);
            e.setAlwaysRenderNameTag(always);
            tagged = always && (named || living != null);
        }
        mc.gameSettings.hideGUI = !gui;
        manager.pointedEntity = pointed ? e : null;
        set(net.minecraft.client.network.NetworkPlayerInfo.class, client.net.getPlayerInfo(client.player.getUniqueID()), "gameType",
            spectator ? net.minecraft.world.WorldSettings.GameType.SPECTATOR : net.minecraft.world.WorldSettings.GameType.SURVIVAL);
        client.player.posX = me[0]; client.player.posY = me[1]; client.player.posZ = me[2];
        client.player.prevPosX = me[0] + f(-0.3F, 0.3F); client.player.prevPosY = me[1] + f(-0.3F, 0.3F); client.player.prevPosZ = me[2] + f(-0.3F, 0.3F);
        manager.livingPlayer = client.player;
        manager.setRenderPosition(cam[0], cam[1], cam[2]);
        manager.viewerPosX = cam[0]; manager.viewerPosY = cam[1]; manager.viewerPosZ = cam[2];
        manager.playerViewY = f(-180, 180);
        manager.playerViewX = f(-90, 90);
        for (double v : cam) out.writeDouble(v);
        for (double v : me) out.writeDouble(v);
        for (double v : new double[] {client.player.prevPosX, client.player.prevPosY, client.player.prevPosZ}) out.writeDouble(v);
        out.writeFloat(manager.playerViewY);
        out.writeFloat(manager.playerViewX);
        out.writeInt((e.isBurning() ? 1 : 0) | (e.isInvisible() ? 2 : 0) | (tagged ? 4 : 0) | (holder != null ? 8 : 0) | (holder instanceof net.minecraft.entity.EntityHanging ? 16 : 0)
            | (pointed ? 32 : 0) | (gui ? 0 : 64) | (spectator ? 128 : 0));
        out.writeFloat(e.getEyeHeight());
        out.writeFloat(e.width);
        out.writeFloat(e.height);
        out.writeUTF(living == null && !tagged ? "" : e.getDisplayName().getFormattedText());
        out.writeFloat(living == null ? 0 : living.getMaxHealth());
        if (holder != null) {
            for (double v : new double[] {holder.posX, holder.posY, holder.posZ, holder.prevPosX, holder.prevPosY, holder.prevPosZ}) out.writeDouble(v);
            for (float v : new float[] {holder.rotationYaw, holder.rotationPitch, holder.prevRotationYaw, holder.prevRotationPitch, holder.getEyeHeight()}) out.writeFloat(v);
        }
    }

    static final String[] NAMES = {"Dinnerbone", "Bob", "\u00a7cRed \u00a7lbold", "x", "a longer name 123"};

    static int pickBiome() {
        int b = rnd.nextInt(40);
        return net.minecraft.world.biome.BiomeGenBase.getBiome(b) == null ? 1 : net.minecraft.world.biome.BiomeGenBase.getBiome(b).biomeID;
    }

    static void pistons() throws Exception {
        for (net.minecraft.block.state.IBlockState s : net.minecraft.block.Block.BLOCK_STATE_IDS) {
            net.minecraft.block.Block b = s.getBlock();
            if (b.hasTileEntity()) continue;
            around.add(s);
            if (b.getRenderType() == 3) falls.add(s);
            if (b.getRenderType() == 3 && b.getMobilityFlag() == 0) pushed.add(s);
        }
        ((net.minecraft.block.BlockLeaves) net.minecraft.init.Blocks.leaves).setGraphicsLevel(true);
        ((net.minecraft.block.BlockLeaves) net.minecraft.init.Blocks.leaves2).setGraphicsLevel(true);
        net.minecraft.client.renderer.tileentity.TileEntityRendererDispatcher d = net.minecraft.client.renderer.tileentity.TileEntityRendererDispatcher.instance;
        d.setWorld(client.world);
        client.world.doPreChunk(0, 0, true);
        pistons = new net.minecraft.client.renderer.tileentity.TileEntityPistonRenderer();
        pistons.setRendererDispatcher(d);
    }

    /** Mobs, players and armour stands. */
    static void living(Textures textures, RenderItem items, int[] mobs, int cases) throws Exception {
        for (int type : mobs) for (int i = 0; i < cases; i++) {
            EntityLivingBase e = (EntityLivingBase) EntityList.createEntityByID(type, client.world);
            e.setEntityId(1000 + rnd.nextInt(100000));
            renderers(textures, items);
            pose(e);
            mood(e, type);
            drive(e, type);
            if (type == 51 || type == 54 || type == 57) wear(e);
            if (type == 54 && chance(4)) watch(e.getDataWatcher(), 14, (byte) 1);
            if (type == 66 && chance(2)) e.setCurrentItemOrArmor(0, item(chance(2) ? 373 : 331, 0, 1));
            try { entity(EntityList.getEntityString(e), 1, type, e, false, 0); }
            catch (Throwable t) { throw new IllegalStateException("mob " + type, t); }
        }
        for (int i = 0; i < cases * 8; i++) {
            UUID id = new UUID(rnd.nextLong(), rnd.nextLong());
            GameProfile who = new GameProfile(id, chance(6) ? "deadmau5" : "p" + i);
            EntityOtherPlayerMP p = new EntityOtherPlayerMP(client.world, who);
            int use = 0;

            if (chance(2)) {
                /* in the list of the players: a skin, a cape, a game mode */
                net.minecraft.client.network.NetworkPlayerInfo info = new net.minecraft.client.network.NetworkPlayerInfo(who);
                set(net.minecraft.client.network.NetworkPlayerInfo.class, info, "playerTexturesLoaded", true);
                if (chance(2)) set(net.minecraft.client.network.NetworkPlayerInfo.class, info, "locationSkin", new ResourceLocation("textures/entity/zombie/zombie.png"));
                if (chance(2)) set(net.minecraft.client.network.NetworkPlayerInfo.class, info, "locationCape", new ResourceLocation("textures/entity/creeper/creeper.png"));
                set(net.minecraft.client.network.NetworkPlayerInfo.class, info, "gameType", chance(6) ? net.minecraft.world.WorldSettings.GameType.SPECTATOR : net.minecraft.world.WorldSettings.GameType.SURVIVAL);
                Field f = net.minecraft.client.network.NetHandlerPlayClient.class.getDeclaredField("playerInfoMap");
                f.setAccessible(true);
                @SuppressWarnings("unchecked") Map<UUID, net.minecraft.client.network.NetworkPlayerInfo> all = (Map<UUID, net.minecraft.client.network.NetworkPlayerInfo>) f.get(client.net);
                all.put(id, info);
            }
            p.setEntityId(1000 + rnd.nextInt(100000));
            if (chance(5)) p.getDataWatcher().updateObject(9, (byte) (1 + rnd.nextInt(5)));

            pose(p);
            wear(p);
            p.getDataWatcher().updateObject(10, (byte) (chance(2) ? 127 : rnd.nextInt(128)));
            if (chance(3)) p.setSneaking(true);
            if (p.getHeldItem() != null && p.getHeldItem().getMaxItemUseDuration() > 0 && chance(2)) { use = 1 + rnd.nextInt(30); p.setItemInUse(p.getHeldItem(), use); }
            bed = chance(3) ? 1 + rnd.nextInt(4) : 0;
            if (bed > 0) {
                net.minecraft.util.BlockPos head = new net.minecraft.util.BlockPos(4, 70, 4);
                client.world.setBlockState(head, net.minecraft.init.Blocks.bed.getStateFromMeta(8 | bed - 1), 2);
                p.trySleep(head);
                if (!p.isPlayerSleeping() || client.world.getBlockState(head).getBlock() != net.minecraft.init.Blocks.bed) throw new IllegalStateException("the player did not go to bed");
                if (chance(6)) p.setHealth(0);
                if (chance(6)) p.ticksExisted = 0;
                p.renderOffsetY = p.ticksExisted == 0 ? 0.25F : 0;     /* EntityOtherPlayerMP.onUpdate */
            }
            entity((bed > 0 ? "Player asleep" : "Player") + (use > 0 ? " " + p.getHeldItem().getItemUseAction() : ""), 0, 0, p, p.getSkinType().equals("slim"), use);
            bed = 0;
        }
        for (int i = 0; i < cases * 2; i++) {
            net.minecraft.entity.item.EntityArmorStand a = new net.minecraft.entity.item.EntityArmorStand(client.world);

            pose(a);
            drive(a, -1);
            a.hurtTime = a.deathTime = 0;
            wear(a);
            a.getDataWatcher().updateObject(10, (byte) (rnd.nextInt(16) & ~2));
            a.setHeadRotation(new Rotations(f(-90, 90), f(-90, 90), f(-90, 90)));
            a.setBodyRotation(new Rotations(f(-90, 90), f(-90, 90), f(-90, 90)));
            a.setLeftArmRotation(new Rotations(f(-90, 90), f(-90, 90), f(-90, 90)));
            a.setRightArmRotation(new Rotations(f(-90, 90), f(-90, 90), f(-90, 90)));
            a.setLeftLegRotation(new Rotations(f(-90, 90), f(-90, 90), f(-90, 90)));
            a.setRightLegRotation(new Rotations(f(-90, 90), f(-90, 90), f(-90, 90)));
            entity("ArmorStand", 2, 78, a, false, 0);
        }
    }

    public static void main(String[] args) throws Exception {
        int cases = Integer.parseInt(args[4]);
        ByteArrayOutputStream skipped = new ByteArrayOutputStream();
        Field f;

        root = new File(args[0]);
        Oracle188.root = root;
        jar = new ZipFile(args[1]);
        rnd = new Random(Long.parseLong(args[3]));
        client = new Client188();
        mc = Minecraft.getMinecraft();
        OpenGlHelper.defaultTexUnit = 33984;
        OpenGlHelper.lightmapTexUnit = 33985;
        OpenGlHelper.GL_TEXTURE2 = 33986;
        GameSettings gs = mc.gameSettings;
        gs.ambientOcclusion = 2;
        gs.fancyGraphics = true;
        gs.allowBlockAlternatives = true;
        gs.hideGUI = true;
        gs.entityShadows = true;
        Textures textures = new Textures();
        Oracle188.Atlas atlas = new Oracle188.Atlas();
        ModelManager models = new ModelManager(atlas);
        models.onResourceManagerReload(new Files());
        set(Minecraft.class, mc, "renderEngine", textures);
        set(Minecraft.class, mc, "textureMapBlocks", atlas);
        set(Minecraft.class, mc, "mcResourceManager", new Files());
        set(Minecraft.class, mc, "modelManager", models);
        mc.fontRendererObj = new FontRenderer(gs, new ResourceLocation("textures/font/ascii.png"), textures, false);
        mc.fontRendererObj.onResourceManagerReload(mc.getResourceManager());
        RenderItem items = new RenderItem(textures, models);
        items.getItemModelMesher().rebuildCache();
        set(Minecraft.class, mc, "renderItem", items);
        client.join(0.5, 70, 0.5);
        renderers(textures, items);
        ItemRenderer hand = new ItemRenderer(mc);
        set(Minecraft.class, mc, "itemRenderer", hand);
        set(Minecraft.class, mc, "blockRenderDispatcher", new net.minecraft.client.renderer.BlockRendererDispatcher(models.getBlockModelShapes(), gs));
        new net.minecraft.client.resources.GrassColorReloadListener().onResourceManagerReload(new Files());
        new net.minecraft.client.resources.FoliageColorReloadListener().onResourceManagerReload(new Files());
        net.minecraft.client.renderer.tileentity.TileEntityRendererDispatcher.instance.renderEngine = textures;
        org.lwjgl.Sys.time = 12345;
        set(net.minecraft.client.network.NetworkPlayerInfo.class, client.net.getPlayerInfo(client.player.getUniqueID()), "playerTexturesLoaded", true);
        set(Minecraft.class, mc, "renderViewEntity", client.player);
        client.player.prevPosX = client.player.posX;
        client.player.prevPosY = client.player.posY;
        client.player.prevPosZ = client.player.posZ;
        GL11.listener = new GL11.Listener() { public void quad(GL11.Quad q) { quads.add(q); } };

        out = new DataOutputStream(new BufferedOutputStream(new FileOutputStream(args[2]), 1 << 20));
        out.writeInt(0x46313838);
        int[] mobs = {50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99, 100, 101, 120};
        living(textures, items, mobs, cases);
        for (int i = 0; i < cases * 16; i++) hand(hand);
        for (int i = 0; i < cases * 40; i++) objects();
        for (int i = 0; i < cases * 16; i++) tiles();
        pistons();
        for (int i = 0; i < cases * 40; i++) piston();
        inWorld = true;
        gs.hideGUI = false;
        living(textures, items, mobs, (cases + 1) / 2);
        for (int i = 0; i < cases * 20; i++) objects();
        out.writeInt(0);
        out.writeInt(atlas.order.size());
        for (Oracle188.Sprite sp : atlas.order) out.writeUTF(sp.getIconName());
        out.writeInt(names.size());
        for (String n : names) out.writeUTF(n);
        out.close();
        System.err.println("frame oracle: " + mobs.length * cases + " mobs, " + cases * 8 + " players, " + cases * 2 + " armour stands, " + cases * 16 + " hands, " + cases * 40 + " objects, " + cases * 16 + " block entities, " + cases * 40 + " moving blocks");
    }
}
