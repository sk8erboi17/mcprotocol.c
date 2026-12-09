package mcprotocol.rcap;

import com.google.gson.JsonObject;
import com.mojang.blaze3d.pipeline.RenderTarget;
import com.mojang.blaze3d.platform.NativeImage;
import java.io.File;
import java.util.concurrent.atomic.AtomicInteger;
import net.fabricmc.api.ClientModInitializer;
import net.minecraft.client.Minecraft;
import net.minecraft.client.Screenshot;
import net.minecraft.client.gui.screens.ConnectScreen;
import net.minecraft.client.gui.screens.TitleScreen;
import net.minecraft.client.gui.screens.inventory.InventoryScreen;
import net.minecraft.client.multiplayer.ServerData;
import net.minecraft.client.multiplayer.resolver.ServerAddress;
import net.minecraft.client.player.LocalPlayer;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Direction;
import net.minecraft.network.chat.Component;
import net.minecraft.network.protocol.game.ServerboundPunchPacket;
import net.minecraft.world.InteractionHand;
import net.minecraft.world.phys.BlockHitResult;
import net.minecraft.world.phys.Vec3;

/**
 * Render-compare capture mod: holds the camera still, drives a few client actions
 * (swing, block breaking, screens) and saves the main framebuffer as a PNG, with
 * the HUD exactly as the client draws it. Everything runs on the main thread;
 * the Python driver talks to it through {@link Control}.
 */
public final class RCap implements ClientModInitializer {
    private static Float lockYaw;
    private static Float lockPitch;
    private static BlockPos breakPos;
    private static Direction breakFace = Direction.UP;
    private static boolean breakStarted;
    private static long ticks;
    private static long frames;

    private static final class Shot {
        String path;
        long afterTick;
        long afterFrame;
        int width;
        int height;
        boolean busy;
    }

    private static Shot shot;

    /** A numbered frame sequence on one camera path (flicker measurements). */
    private static final class Seq {
        String prefix;
        int count, idx, hold, waitLeft, width, height;
        float yaw, pitch, dyaw, dpitch;
        double x0, y0, z0, dx, dz;
        final AtomicInteger pending = new AtomicInteger();
        final AtomicInteger errors = new AtomicInteger();
    }

    private static Seq seq;
    private static boolean hudHiddenBySeq;

    @Override
    public void onInitializeClient() {
        int port = Integer.getInteger("rcap.port", 0);
        if (port > 0) {
            Control.start(port);
        }
    }

    // ---- requests, all called on the main thread ----

    static void look(float yaw, float pitch) {
        lockYaw = yaw;
        lockPitch = pitch;
        Minecraft mc = Minecraft.getInstance();
        if (mc.player != null) {
            applyLook(mc.player);
        }
    }

    private static void applyLook(LocalPlayer player) {
        if (lockYaw == null) {
            return;
        }
        player.setYRot(lockYaw);
        player.setXRot(lockPitch);
        player.yRotO = lockYaw;
        player.xRotO = lockPitch;
        player.yHeadRot = lockYaw;
        player.yHeadRotO = lockYaw;
        player.yBodyRot = lockYaw;
        player.yBodyRotO = lockYaw;
    }

    static void swing() {
        Minecraft mc = Minecraft.getInstance();
        if (mc.player != null) {
            mc.player.swing(InteractionHand.MAIN_HAND,
                mc.player.getItemInHand(InteractionHand.MAIN_HAND).getAttackAnimation(), false);
        }
    }

    static void startBreak(BlockPos pos, Direction face) {
        breakPos = pos;
        breakFace = face;
        breakStarted = false;
    }

    static void stopBreak() {
        Minecraft mc = Minecraft.getInstance();
        breakPos = null;
        if (mc.gameMode != null) {
            mc.gameMode.stopDestroyBlock();
        }
    }

    static void openInventory() {
        Minecraft mc = Minecraft.getInstance();
        mc.setScreenAndShow(new InventoryScreen(mc.player));
    }

    static void closeScreen() {
        Minecraft mc = Minecraft.getInstance();
        if (mc.player != null) {
            mc.player.closeContainer();
        }
    }

    static void useBlock(BlockPos pos) {
        Minecraft mc = Minecraft.getInstance();
        BlockHitResult hit = new BlockHitResult(Vec3.atCenterOf(pos), Direction.UP, pos, false);
        mc.gameMode.useItemOn(mc.player, InteractionHand.MAIN_HAND, hit);
    }

    static void disconnect() {
        Minecraft mc = Minecraft.getInstance();
        breakPos = null;
        mc.disconnectFromWorld(Component.literal("rcap"));
    }

    static void connect(String host, int port) {
        Minecraft mc = Minecraft.getInstance();
        ServerData data = new ServerData("rcap", host + ":" + port, ServerData.Type.OTHER);
        ConnectScreen.startConnecting(new TitleScreen(), mc, new ServerAddress(host, port), data, false, null);
    }

    static boolean requestShot(String path, long afterTicks, int width, int height) {
        if (shot != null) {
            return false;
        }
        Shot s = new Shot();
        s.path = path;
        s.afterTick = ticks + afterTicks;
        s.afterFrame = frames + 3;   // two fully rendered frames show the latest state
        s.width = width;
        s.height = height;
        shot = s;
        return true;
    }

    /** Frame i is rendered at yaw + i*dyaw, pitch + i*dpitch, position + i*(dx,dz), each view held
     *  for {@code hold} frames before the framebuffer is read, so it is exactly that view. */
    static boolean requestSeq(String prefix, int count, float yaw, float pitch, float dyaw, float dpitch,
                              double dx, double dz, int hold, int warm, int width, int height) {
        Minecraft mc = Minecraft.getInstance();
        if (seq != null || shot != null || mc.player == null) {
            return false;
        }
        if (!mc.gui.hud.isHidden()) {
            mc.gui.hud.toggle();   // F1: no HUD, no hand
            hudHiddenBySeq = true;
        }
        Seq q = new Seq();
        q.prefix = prefix;
        q.count = count;
        q.yaw = yaw;
        q.pitch = pitch;
        q.dyaw = dyaw;
        q.dpitch = dpitch;
        q.dx = dx;
        q.dz = dz;
        q.hold = hold;
        q.width = width;
        q.height = height;
        q.x0 = mc.player.getX();
        q.y0 = mc.player.getY();
        q.z0 = mc.player.getZ();
        q.waitLeft = warm;
        seq = q;
        applySeqView(mc, q);
        return true;
    }

    private static void applySeqView(Minecraft mc, Seq q) {
        look(q.yaw + q.idx * q.dyaw, q.pitch + q.idx * q.dpitch);
        if (q.dx != 0 || q.dz != 0) {
            LocalPlayer p = mc.player;
            p.setPos(q.x0 + q.dx * q.idx, q.y0, q.z0 + q.dz * q.idx);
            p.setOldPosAndRot();
        }
    }

    static boolean seqDone() {
        Seq q = seq;
        return q != null && q.idx >= q.count && q.pending.get() == 0;
    }

    static JsonObject status(Minecraft mc) {
        JsonObject s = new JsonObject();
        LocalPlayer p = mc.player;
        s.addProperty("inGame", p != null && mc.level != null);
        s.addProperty("loaded", mc.getConnection() != null && mc.getConnection().hasClientLoaded());
        s.addProperty("screen", mc.gui.screen() == null ? "" : mc.gui.screen().getClass().getSimpleName());
        s.addProperty("ticks", ticks);
        s.addProperty("frames", frames);
        s.addProperty("fbWidth", mc.getWindow().getWidth());
        s.addProperty("fbHeight", mc.getWindow().getHeight());
        s.addProperty("guiScale", mc.getWindow().getGuiScale());
        s.addProperty("fov", mc.options.fov().get());
        s.addProperty("renderDistance", mc.options.getEffectiveRenderDistance());
        s.addProperty("graphicsPreset", mc.options.graphicsPreset().get().toString());
        s.addProperty("textureFiltering", mc.options.textureFiltering().get().name());
        s.addProperty("mipmapLevels", mc.options.mipmapLevels().get());
        s.addProperty("maxAnisotropy", mc.options.maxAnisotropyValue());
        s.addProperty("cutoutLeaves", mc.options.cutoutLeaves().get());
        s.addProperty("improvedTransparency", mc.options.improvedTransparency().get());
        if (p != null) {
            s.addProperty("x", p.getX());
            s.addProperty("y", p.getY());
            s.addProperty("z", p.getZ());
            s.addProperty("yaw", p.getYRot());
            s.addProperty("pitch", p.getXRot());
            s.addProperty("name", p.getGameProfile().name());
            s.addProperty("health", p.getHealth());
        }
        return s;
    }

    // ---- hooks ----

    public static void onTickHead(Minecraft mc) {
        ticks++;
        LocalPlayer player = mc.player;
        if (player == null) {
            return;
        }
        applyLook(player);
        if (shot != null) {
            mc.gui.hud.getChat().clearMessages(false);   // join and command messages are not part of the scene
        }
        if (breakPos != null && mc.gameMode != null && mc.gui.screen() == null) {
            boolean hit;
            if (!breakStarted) {
                hit = mc.gameMode.startDestroyBlock(breakPos, breakFace);
                breakStarted = true;
            } else {
                hit = mc.gameMode.continueDestroyBlock(breakPos, breakFace);
            }
            if (hit) {
                player.swing(InteractionHand.MAIN_HAND,
                    player.getItemInHand(InteractionHand.MAIN_HAND).getAttackAnimation(), false);
                player.connection.send(ServerboundPunchPacket.INSTANCE);
            }
        }
    }

    private static void seqFrame(Minecraft mc, Seq q) {
        if (q.waitLeft > 0) {
            q.waitLeft--;
            if (q.idx < q.count) {
                applySeqView(mc, q);   // keep the view pinned while waiting (a tick may have moved it)
            }
            return;
        }
        if (q.idx >= q.count) {
            if (q.pending.get() == 0) {
                JsonObject reply = new JsonObject();
                reply.addProperty("reply", "seq");
                reply.addProperty("frames", q.count);
                reply.addProperty("errors", q.errors.get());
                seq = null;
                Control.send(reply);
            }
            return;
        }
        RenderTarget target = mc.gameRenderer.mainRenderTarget();
        int factor = 1;
        if (target.width != q.width && target.width % q.width == 0) {
            factor = target.width / q.width;
        }
        String path = String.format("%s%03d.png", q.prefix, q.idx);
        q.pending.incrementAndGet();
        try {
            Screenshot.takeScreenshot(target, factor, image -> {
                try (NativeImage img = image) {
                    img.writeToFile(new File(path));
                } catch (Exception e) {
                    q.errors.incrementAndGet();
                }
                q.pending.decrementAndGet();
            });
        } catch (RuntimeException e) {
            q.errors.incrementAndGet();
            q.pending.decrementAndGet();
        }
        q.idx++;
        q.waitLeft = q.hold;
        if (q.idx < q.count) {
            applySeqView(mc, q);
        }
    }

    public static void onFrameDone(Minecraft mc) {
        frames++;
        if (seq != null && mc.player != null) {
            seqFrame(mc, seq);
        } else if (seq == null && mc.gui.hud.isHidden() && hudHiddenBySeq) {
            hudHiddenBySeq = false;
            mc.gui.hud.toggle();
        }
        Shot s = shot;
        if (s == null || s.busy || ticks < s.afterTick || frames < s.afterFrame) {
            return;
        }
        s.busy = true;
        RenderTarget target = mc.gameRenderer.mainRenderTarget();
        int factor = 1;
        if (target.width != s.width || target.height != s.height) {
            if (target.width % s.width == 0 && target.height % s.height == 0
                && target.width / s.width == target.height / s.height) {
                factor = target.width / s.width;
            }
        }
        final int downscale = factor;
        try {
            Screenshot.takeScreenshot(target, downscale, image -> {
                JsonObject reply = new JsonObject();
                reply.addProperty("reply", "shot");
                try (NativeImage img = image) {
                    img.writeToFile(new File(s.path));
                    reply.addProperty("path", s.path);
                    reply.addProperty("width", img.getWidth());
                    reply.addProperty("height", img.getHeight());
                    reply.addProperty("fbWidth", target.width);
                    reply.addProperty("fbHeight", target.height);
                    reply.addProperty("downscale", downscale);
                } catch (Exception e) {
                    reply.addProperty("error", e.toString());
                }
                shot = null;
                Control.send(reply);
            });
        } catch (RuntimeException e) {
            JsonObject reply = new JsonObject();
            reply.addProperty("reply", "shot");
            reply.addProperty("error", e.toString());
            shot = null;
            Control.send(reply);
        }
    }
}
