import com.google.common.util.concurrent.ListenableFuture;
import com.google.common.util.concurrent.SettableFuture;
import io.netty.buffer.ByteBuf;
import io.netty.buffer.Unpooled;
import java.io.File;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.List;
import net.minecraft.client.Minecraft;
import net.minecraft.client.audio.ISound;
import net.minecraft.client.audio.MusicTicker;
import net.minecraft.client.audio.SoundHandler;
import net.minecraft.client.gui.GuiIngame;
import net.minecraft.client.multiplayer.PlayerControllerMP;
import net.minecraft.client.multiplayer.WorldClient;
import net.minecraft.client.network.NetHandlerPlayClient;
import net.minecraft.client.particle.EffectRenderer;
import net.minecraft.client.renderer.EntityRenderer;
import net.minecraft.client.renderer.RenderGlobal;
import net.minecraft.client.renderer.texture.TextureManager;
import net.minecraft.client.resources.I18n;
import net.minecraft.client.resources.LanguageManager;
import net.minecraft.client.resources.Locale;
import net.minecraft.client.resources.ResourcePackRepository;
import net.minecraft.client.settings.GameSettings;
import net.minecraft.client.settings.KeyBinding;
import net.minecraft.entity.Entity;
import net.minecraft.network.EnumConnectionState;
import net.minecraft.network.EnumPacketDirection;
import net.minecraft.network.NetworkManager;
import net.minecraft.network.Packet;
import net.minecraft.network.PacketBuffer;
import net.minecraft.profiler.Profiler;
import net.minecraft.util.MouseHelper;
import net.minecraft.util.Session;
import net.minecraft.world.World;

/**
 * The whole 1.8.8 client without a window: Minecraft.runTick, loadWorld and the
 * screens are the real ones. What draws or plays is replaced by subclasses that
 * do nothing, all allocated without their constructors, and LWJGL's input and
 * display by the classes in ../lwjgl, which have to come first in the class path.
 * Client188 is the smaller one, with a world and a player from the start.
 */
final class Game188 {
    static final String NAME = "oracle";

    final Minecraft mc;
    private final KeyBinding[] keys;
    /** The last exception of a packet handler. */
    RuntimeException failure;
    private final List<String> sent = new ArrayList<String>();

    private static final class Silence extends SoundHandler {
        private Silence() {
            super(null, null);
        }

        @Override
        public void playSound(ISound sound) {
        }

        @Override
        public void playDelayedSound(ISound sound, int delay) {
        }

        @Override
        public void stopSounds() {
        }

        @Override
        public void resumeSounds() {
        }

        @Override
        public void pauseSounds() {
        }

        @Override
        public void update() {
        }
    }

    private static final class NoParticles extends EffectRenderer {
        private NoParticles() {
            super(null, null);
        }

        @Override
        public void emitParticleAtEntity(Entity entity, net.minecraft.util.EnumParticleTypes type) {
        }

        @Override
        public void clearEffects(World world) {
        }

        @Override
        public void updateEffects() {
        }

        @Override
        public void addBlockHitEffects(net.minecraft.util.BlockPos pos, net.minecraft.util.EnumFacing side) {
        }
    }

    /** getMouseOver stays the real one. */
    private static final class NoView extends EntityRenderer {
        private NoView() {
            super(null, null);
        }

        @Override
        public void loadEntityShader(Entity entity) {
        }

        @Override
        public void updateRenderer() {
        }

        @Override
        public boolean isShaderActive() {
            return false;
        }
    }

    private static final class NoLevel extends RenderGlobal {
        private NoLevel() {
            super(null);
        }

        @Override
        public void setWorldAndLoadRenderers(WorldClient world) {
        }

        @Override
        public void updateClouds() {
        }
    }

    private static final class NoOverlay extends GuiIngame {
        private NoOverlay() {
            super(null);
        }

        @Override
        public void updateTick() {
        }
    }

    private static final class NoTextures extends TextureManager {
        private NoTextures() {
            super(null);
        }

        @Override
        public void tick() {
        }
    }

    private static final class NoMusic extends MusicTicker {
        private NoMusic() {
            super(null);
        }

        @Override
        public void update() {
        }
    }

    /** Every download succeeds at once. */
    private static final class NoDownloads extends ResourcePackRepository {
        private NoDownloads() {
            super(null, null, null, null, null);
        }

        @Override
        public ListenableFuture<Object> downloadResourcePack(String url, String hash) {
            SettableFuture<Object> done = SettableFuture.create();
            done.set(null);
            return done;
        }
    }

    /** Keeps the packets instead of sending them. */
    private final class Connection extends NetworkManager {
        Connection() {
            super(EnumPacketDirection.CLIENTBOUND);
        }

        @Override
        @SuppressWarnings({"rawtypes", "unchecked"})
        public void sendPacket(Packet packet) {
            try {
                Integer id = EnumConnectionState.PLAY.getPacketId(EnumPacketDirection.SERVERBOUND, packet);
                ByteBuf body = Unpooled.buffer();
                packet.writePacketData(new PacketBuffer(body));
                StringBuilder hex = new StringBuilder(Integer.toHexString(id)).append(' ');
                if (!body.isReadable()) {
                    hex.append('-');
                }
                while (body.isReadable()) {
                    hex.append(String.format("%02x", body.readUnsignedByte()));
                }
                sent.add(hex.toString());
            } catch (java.io.IOException e) {
                throw new IllegalStateException(e);
            }
        }
    }

    private static Object make(Class<?> type) throws Exception {
        return Client188.unsafe().allocateInstance(type);
    }

    private static void set(Class<?> owner, Object target, String name, Object value) throws Exception {
        Client188.set(owner, target, name, value);
    }

    Game188(Session session) throws Exception {
        mc = (Minecraft) make(Minecraft.class);
        set(Minecraft.class, null, "theMinecraft", mc);
        set(Minecraft.class, mc, "mcThread", Thread.currentThread());
        set(Minecraft.class, mc, "scheduledTasks", new ArrayDeque<Object>());
        set(Minecraft.class, mc, "mcProfiler", new Profiler());
        set(Minecraft.class, mc, "session", session);
        set(Minecraft.class, mc, "mcSoundHandler", make(Silence.class));
        set(Minecraft.class, mc, "mcMusicTicker", make(NoMusic.class));
        set(Minecraft.class, mc, "renderEngine", make(NoTextures.class));
        set(Minecraft.class, mc, "mcResourcePackRepository", make(NoDownloads.class));
        set(Minecraft.class, mc, "mcDataDir", new File("/nonexistent"));
        set(Minecraft.class, mc, "mcLanguageManager", new LanguageManager(null, "en_US"));
        mc.effectRenderer = (EffectRenderer) make(NoParticles.class);
        mc.entityRenderer = (EntityRenderer) make(NoView.class);
        set(EntityRenderer.class, mc.entityRenderer, "mc", mc);
        mc.renderGlobal = (RenderGlobal) make(NoLevel.class);
        mc.ingameGUI = (GuiIngame) make(NoOverlay.class);
        mc.mouseHelper = new MouseHelper();
        mc.displayWidth = 854;
        mc.displayHeight = 480;
        mc.inGameHasFocus = true;
        Client188.field(I18n.class, "i18nLocale").set(null, new Locale());
        GameSettings settings = new GameSettings(); /* the defaults of a new installation */
        set(GameSettings.class, settings, "mc", mc);
        settings.renderDistanceChunks = 12; /* what the other constructor chooses */
        mc.gameSettings = settings;
        keys = new KeyBinding[] {settings.keyBindForward, settings.keyBindBack, settings.keyBindLeft,
            settings.keyBindRight, settings.keyBindJump, settings.keyBindSneak, settings.keyBindSprint};
    }

    /** A play connection of its own, that keeps what the client sends. */
    NetHandlerPlayClient connect() throws Exception {
        mc.thePlayer = null;
        mc.theWorld = null;
        mc.currentScreen = null;
        failure = null;
        sent.clear();
        NetHandlerPlayClient net = new NetHandlerPlayClient(mc, null, new Connection(),
            mc.getSession().getProfile());
        mc.playerController = new PlayerControllerMP(mc, net);
        return net;
    }

    /** Bit 0 forward, 1 back, 2 left, 3 right, 4 jump, 5 sneak, 6 sprint. */
    void keys(int mask) {
        for (int i = 0; i < keys.length; i++) {
            KeyBinding.setKeyBindState(keys[i].getKeyCode(), (mask >> i & 1) != 0);
        }
    }

    /** Feeds a clientbound packet. A handler's exception ends it, as in Util.runTask. */
    void receive(NetHandlerPlayClient net, int id, byte[] body) throws Exception {
        @SuppressWarnings("unchecked")
        Packet<NetHandlerPlayClient> packet = (Packet<NetHandlerPlayClient>)
            EnumConnectionState.PLAY.getPacket(EnumPacketDirection.CLIENTBOUND, id);
        PacketBuffer buffer = new PacketBuffer(Unpooled.wrappedBuffer(body));
        packet.readPacketData(buffer);
        if (buffer.isReadable()) {
            throw new IllegalStateException("packet " + id + " has trailing bytes");
        }
        try {
            packet.processPacket(net);
        } catch (RuntimeException e) {
            failure = e;
        }
    }

    List<String> drain() {
        List<String> copy = new ArrayList<String>(sent);
        sent.clear();
        return copy;
    }
}
