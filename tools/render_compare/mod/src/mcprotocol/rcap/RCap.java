package mcprotocol.rcap;

import com.google.gson.JsonObject;
import com.mojang.blaze3d.pipeline.RenderTarget;
import com.mojang.blaze3d.platform.NativeImage;
import java.io.File;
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

    public static void onFrameDone(Minecraft mc) {
        frames++;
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
