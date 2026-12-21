import com.mojang.authlib.GameProfile;
import io.netty.buffer.ByteBuf;
import io.netty.buffer.Unpooled;
import java.lang.reflect.Field;
import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import java.util.UUID;
import net.minecraft.block.Block;
import net.minecraft.block.BlockStairs;
import net.minecraft.block.state.IBlockState;
import net.minecraft.client.Minecraft;
import net.minecraft.client.audio.ISound;
import net.minecraft.client.audio.SoundHandler;
import net.minecraft.client.entity.EntityPlayerSP;
import net.minecraft.client.multiplayer.ChunkProviderClient;
import net.minecraft.client.gui.FontRenderer;
import net.minecraft.client.gui.GuiCommandBlock;
import net.minecraft.client.gui.GuiScreen;
import net.minecraft.client.gui.GuiScreenBook;
import net.minecraft.client.multiplayer.PlayerControllerMP;
import net.minecraft.client.multiplayer.WorldClient;
import net.minecraft.client.network.NetHandlerPlayClient;
import net.minecraft.client.network.NetworkPlayerInfo;
import net.minecraft.client.particle.EffectRenderer;
import net.minecraft.client.renderer.EntityRenderer;
import net.minecraft.client.settings.GameSettings;
import net.minecraft.client.settings.KeyBinding;
import net.minecraft.entity.Entity;
import net.minecraft.init.Bootstrap;
import net.minecraft.network.EnumConnectionState;
import net.minecraft.network.EnumPacketDirection;
import net.minecraft.network.NetworkManager;
import net.minecraft.network.Packet;
import net.minecraft.network.PacketBuffer;
import net.minecraft.profiler.Profiler;
import net.minecraft.stats.StatFileWriter;
import net.minecraft.util.BlockPos;
import net.minecraft.util.EnumFacing;
import net.minecraft.util.EnumParticleTypes;
import net.minecraft.util.MovingObjectPosition;
import net.minecraft.util.MovementInputFromOptions;
import net.minecraft.world.EnumDifficulty;
import net.minecraft.world.World;
import net.minecraft.world.WorldSettings;
import net.minecraft.world.WorldType;
import net.minecraft.world.chunk.Chunk;
import net.minecraft.world.chunk.IChunkProvider;
import net.minecraft.world.chunk.storage.ExtendedBlockStorage;
import sun.misc.Unsafe;

/**
 * A vanilla 1.8.8 client without a window: a real WorldClient, EntityPlayerSP,
 * NetHandlerPlayClient and PlayerControllerMP. Only Minecraft and GameSettings
 * are allocated without their constructors (those open the display), sounds are
 * dropped, and the network connection keeps the packets instead of sending.
 */
final class Client188 {
    static final int PLAYER_ID = 4711;

    /** Block.minX .. Block.maxZ, the mutable bounds shared by every position. */
    private static final Field[] BOUNDS = new Field[6];
    private static final double[][] INITIAL_BOUNDS = new double[256][];
    private static final Unsafe UNSAFE;
    static final Minecraft MC;
    private static final KeyBinding[] KEYS = new KeyBinding[7];

    static {
        try {
            Field unsafe = Unsafe.class.getDeclaredField("theUnsafe");
            unsafe.setAccessible(true);
            UNSAFE = (Unsafe) unsafe.get(null);
            Bootstrap.register();
            String[] names = {"minX", "minY", "minZ", "maxX", "maxY", "maxZ"};
            for (int i = 0; i < 6; i++) {
                BOUNDS[i] = field(Block.class, names[i]);
            }
            for (Block block : Block.blockRegistry) {
                double[] bounds = new double[6];
                for (int i = 0; i < 6; i++) {
                    bounds[i] = BOUNDS[i].getDouble(block);
                }
                INITIAL_BOUNDS[Block.getIdFromBlock(block)] = bounds;
            }
            MC = (Minecraft) UNSAFE.allocateInstance(Windowless.class);
            MC.displayWidth = 854;
            MC.displayHeight = 480;
            set(Minecraft.class, null, "theMinecraft", MC);
            set(Minecraft.class, MC, "mcThread", Thread.currentThread());
            GameSettings settings = (GameSettings) UNSAFE.allocateInstance(GameSettings.class);
            String[] binds = {"keyBindForward", "keyBindBack", "keyBindLeft", "keyBindRight",
                "keyBindJump", "keyBindSneak", "keyBindSprint"};
            for (int i = 0; i < binds.length; i++) {
                KEYS[i] = new KeyBinding("oracle." + binds[i], 200 + i, "oracle");
                set(GameSettings.class, settings, binds[i], KEYS[i]);
            }
            settings.renderDistanceChunks = 12;
            MC.gameSettings = settings;
            MC.fontRendererObj = (FontRenderer) UNSAFE.allocateInstance(NoFont.class);
            set(Minecraft.class, MC, "mcSoundHandler", UNSAFE.allocateInstance(Silence.class));
            MC.effectRenderer = (EffectRenderer) UNSAFE.allocateInstance(NoParticles.class);
            MC.entityRenderer = (EntityRenderer) UNSAFE.allocateInstance(EntityRenderer.class);
            set(EntityRenderer.class, MC.entityRenderer, "mc", MC);
            set(Minecraft.class, MC, "mcProfiler", new Profiler());
        } catch (Exception e) {
            throw new ExceptionInInitializerError(e);
        }
    }

    WorldClient world; // another one after a S07 to another dimension
    final EntityPlayerSP player;
    final NetHandlerPlayClient net;
    private final NetworkPlayerInfo info;
    /** The last exception of a packet handler. */
    RuntimeException failure;
    /** Packets sent since the last drain, as "id:hex". */
    private final List<String> sent = new ArrayList<String>();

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
                StringBuilder hex = new StringBuilder(Integer.toHexString(id)).append(':');
                while (body.isReadable()) {
                    hex.append(String.format("%02x", body.readUnsignedByte()));
                }
                sent.add(hex.toString());
            } catch (java.io.IOException e) {
                throw new IllegalStateException(e);
            }
        }
    }

    private static final class Silence extends SoundHandler {
        private Silence() {
            super(null, null);
        }

        @Override
        public void playSound(ISound sound) {
        }

        @Override
        public void resumeSounds() {
        }

        @Override
        public void stopSounds() {
        }

        @Override
        public void update() {
        }
    }

    /** Its screens open and close as ever; only the display is not there. */
    private static final class Windowless extends Minecraft {
        private Windowless() {
            super(null);
        }

        @Override
        public void setIngameFocus() {
            if (this.mouseHelper != null && !this.inGameHasFocus) { // Input188 is installed
                this.inGameHasFocus = true;
                this.displayGuiScreen(null);
                Input188.focused();
            }
        }

        @Override
        public boolean isUnicode() {
            return false;
        }

        /** The screens of books and command blocks need more than a font. */
        @Override
        public void displayGuiScreen(GuiScreen screen) {
            super.displayGuiScreen(screen instanceof GuiScreenBook ? new OtherScreen(OtherScreen.BOOK)
                : screen instanceof GuiCommandBlock ? new OtherScreen(OtherScreen.COMMAND_BLOCK) : screen);
        }
    }

    static final class OtherScreen extends GuiScreen {
        static final int BOOK = 1, COMMAND_BLOCK = 2, CHAT = 3, MENU = 4;
        final int kind;

        OtherScreen(int kind) {
            this.kind = kind;
        }

        @Override
        public boolean doesGuiPauseGame() {
            return this.kind != CHAT;
        }
    }

    private static final class NoFont extends FontRenderer {
        private NoFont() {
            super(null, null, null, false);
        }

        @Override
        public int getStringWidth(String text) {
            return 6 * text.length();
        }

        @Override
        public String trimStringToWidth(String text, int width) {
            return text;
        }

        @Override
        public String trimStringToWidth(String text, int width, boolean reverse) {
            return text;
        }
    }

    private static final class NoParticles extends EffectRenderer {
        private NoParticles() {
            super(null, null);
        }

        @Override
        public void updateEffects() {
        }

        @Override
        public void addBlockHitEffects(BlockPos pos, EnumFacing side) {
        }

        @Override
        public void addBlockDestroyEffects(BlockPos pos, IBlockState state) {
        }

        @Override
        public void emitParticleAtEntity(Entity entity, EnumParticleTypes type) {
        }

        @Override
        public void addEffect(net.minecraft.client.particle.EntityFX effect) {
        }

        @Override
        public void clearEffects(World world) {
        }
    }

    /** The client's chunk provider, without the 5 ms a tick may spend on light. */
    private static final class PatientProvider extends ChunkProviderClient {
        private final List<Chunk> listing;

        @SuppressWarnings("unchecked")
        PatientProvider(World world) {
            super(world);
            try {
                listing = (List<Chunk>) field(ChunkProviderClient.class, "chunkListing").get(this);
            } catch (Exception e) {
                throw new IllegalStateException(e);
            }
        }

        @Override
        public boolean unloadQueuedChunks() {
            for (Chunk chunk : listing) {
                chunk.func_150804_b(false);
            }
            return false;
        }
    }

    /** Of the next Client188: 0, or 1 for the End. */
    static int dimension;

    private static final class QuietWorld extends WorldClient {
        QuietWorld(NetHandlerPlayClient net, int dimension) {
            super(net, new WorldSettings(0L, WorldSettings.GameType.SURVIVAL, false, false, WorldType.DEFAULT),
                dimension, EnumDifficulty.NORMAL, new Profiler());
        }

        @Override
        protected IChunkProvider createChunkProvider() {
            ChunkProviderClient provider = new PatientProvider(this);
            try {
                set(WorldClient.class, this, "clientChunkProvider", provider);
            } catch (Exception e) {
                throw new IllegalStateException(e);
            }
            return provider;
        }

        @Override
        public void playSound(double x, double y, double z, String name, float volume, float pitch, boolean delay) {
        }
    }

    Client188() throws Exception {
        this(Client188.dimension);
    }

    Client188(int dimension) throws Exception {
        for (Block block : Block.blockRegistry) {
            double[] bounds = INITIAL_BOUNDS[Block.getIdFromBlock(block)];
            for (int i = 0; i < 6; i++) {
                BOUNDS[i].setDouble(block, bounds[i]);
            }
            if (block instanceof BlockStairs) { /* set by the first ray trace, for good */
                set(BlockStairs.class, block, "hasRaytraced", false);
                set(BlockStairs.class, block, "rayTracePass", 0);
            }
        }
        GameProfile profile = new GameProfile(new UUID(1L, 2L), "oracle");
        net = new NetHandlerPlayClient(MC, null, new Connection(), profile);
        MC.playerController = new PlayerControllerMP(MC, net);
        world = new QuietWorld(net, dimension);
        set(NetHandlerPlayClient.class, net, "clientWorldController", world);
        set(NetHandlerPlayClient.class, net, "doneLoadingTerrain", true);
        info = new NetworkPlayerInfo(profile);
        @SuppressWarnings("unchecked")
        Map<UUID, NetworkPlayerInfo> players =
            (Map<UUID, NetworkPlayerInfo>) field(NetHandlerPlayClient.class, "playerInfoMap").get(net);
        players.put(profile.getId(), info);
        MC.theWorld = world;
        player = new EntityPlayerSP(MC, world, net, new StatFileWriter());
        MC.thePlayer = player;
        MC.currentScreen = null;
        set(net.minecraft.client.resources.I18n.class, null, "i18nLocale", new net.minecraft.client.resources.Locale());
        set(Minecraft.class, MC, "renderViewEntity", player);
        player.movementInput = new MovementInputFromOptions(MC.gameSettings);
        setGameType(WorldSettings.GameType.SURVIVAL);
        keys(0);
    }

    void join(double x, double y, double z) {
        player.setPosition(x, y, z);
        world.spawnEntityInWorld(player);
        player.setEntityId(PLAYER_ID);
    }

    /** Bit 0 forward, 1 back, 2 left, 3 right, 4 jump, 5 sneak, 6 sprint. */
    void keys(int mask) {
        for (int i = 0; i < KEYS.length; i++) {
            KeyBinding.setKeyBindState(200 + i, (mask >> i & 1) != 0);
        }
    }

    void setGameType(WorldSettings.GameType type) throws Exception {
        set(NetworkPlayerInfo.class, info, "gameType", type);
        set(PlayerControllerMP.class, MC.playerController, "currentGameType", type);
    }

    /** Writes the raw state as chunk data does, without any block callback. */
    void setRaw(int x, int y, int z, int state) {
        Chunk chunk = world.getChunkFromChunkCoords(x >> 4, z >> 4);
        ExtendedBlockStorage[] sections = chunk.getBlockStorageArray();
        if (sections[y >> 4] == null) {
            sections[y >> 4] = new ExtendedBlockStorage(y >> 4 << 4, true);
        }
        sections[y >> 4].getData()[(y & 15) << 8 | (z & 15) << 4 | (x & 15)] = (char) state;
    }

    int getRaw(int x, int y, int z) {
        return Block.BLOCK_STATE_IDS.get(world.getBlockState(new BlockPos(x, y, z)));
    }

    /** The bounds of every type and what BlockStairs remembers of its rays. */
    static double[][] bounds() throws Exception {
        double[][] all = new double[256][];
        for (Block block : Block.blockRegistry) {
            double[] bounds = new double[7];
            for (int i = 0; i < 6; i++) {
                bounds[i] = BOUNDS[i].getDouble(block);
            }
            bounds[6] = block instanceof BlockStairs
                && field(BlockStairs.class, "hasRaytraced").getBoolean(block) ? 1.0 : 0.0;
            all[Block.getIdFromBlock(block)] = bounds;
        }
        return all;
    }

    static void bounds(double[][] all) throws Exception {
        for (Block block : Block.blockRegistry) {
            double[] bounds = all[Block.getIdFromBlock(block)];
            for (int i = 0; i < 6; i++) {
                BOUNDS[i].setDouble(block, bounds[i]);
            }
            if (block instanceof BlockStairs) {
                field(BlockStairs.class, "hasRaytraced").setBoolean(block, bounds[6] != 0.0);
            }
        }
    }

    void touchBounds(int x, int y, int z) {
        BlockPos pos = new BlockPos(x, y, z);
        world.getBlockState(pos).getBlock().setBlockBoundsBasedOnState(world, pos);
    }


    /** The two calls of Minecraft.runTick that move the player. */
    void tick() {
        world.updateEntities();
        world.tick();
    }

    /** Minecraft.objectMouseOver after EntityRenderer.getMouseOver. */
    MovingObjectPosition pick(float partialTicks) {
        MC.entityRenderer.getMouseOver(partialTicks);
        return MC.objectMouseOver;
    }

    /** Feeds a clientbound packet. A handler's exception ends it, as in Util.runTask. */
    void receive(int id, byte[] body) throws Exception {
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

    static IBlockState state(int raw) {
        return Block.BLOCK_STATE_IDS.getByValue(raw);
    }

    static Unsafe unsafe() {
        return UNSAFE;
    }

    /** An object whose constructor never ran. */
    static <T> T allocate(Class<T> type) throws Exception {
        return type.cast(UNSAFE.allocateInstance(type));
    }

    static Field field(Class<?> owner, String name) throws Exception {
        Field f = owner.getDeclaredField(name);
        f.setAccessible(true);
        return f;
    }

    static void set(Class<?> owner, Object target, String name, Object value) throws Exception {
        field(owner, name).set(target, value);
    }
}
