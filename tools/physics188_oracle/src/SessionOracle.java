import io.netty.buffer.ByteBuf;
import io.netty.buffer.Unpooled;
import io.netty.channel.Channel;
import io.netty.channel.ChannelHandlerContext;
import io.netty.channel.ChannelInboundHandlerAdapter;
import java.io.ByteArrayOutputStream;
import java.io.DataInputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.io.PrintStream;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.util.Arrays;
import java.util.Queue;
import java.util.Random;
import java.util.concurrent.FutureTask;
import java.util.concurrent.Semaphore;
import java.util.concurrent.TimeUnit;
import java.util.zip.Deflater;
import java.util.zip.Inflater;
import net.minecraft.client.Minecraft;
import net.minecraft.client.entity.EntityPlayerSP;
import net.minecraft.client.gui.GuiDownloadTerrain;
import net.minecraft.client.gui.GuiGameOver;
import net.minecraft.client.gui.GuiScreen;
import net.minecraft.client.multiplayer.ServerData;
import net.minecraft.client.network.NetHandlerLoginClient;
import net.minecraft.network.EnumConnectionState;
import net.minecraft.network.NetworkManager;
import net.minecraft.network.Packet;
import net.minecraft.network.PacketBuffer;
import net.minecraft.network.ThreadQuickExitException;
import net.minecraft.network.handshake.client.C00Handshake;
import net.minecraft.network.login.client.C00PacketLoginStart;
import net.minecraft.network.play.client.C17PacketCustomPayload;
import net.minecraft.network.play.server.S3FPacketCustomPayload;
import net.minecraft.util.Session;
import net.minecraft.world.World;

/**
 * The vanilla client on a scripted server of its own, 127.0.0.1 and a free port:
 * the login, the packets of PlayerPackets, keep-alives, compression, resource
 * packs, chunks that go and come back. Prints the bytes of both directions.
 *
 * Every batch ends with a plugin message "ORACLE" that tells the client how to
 * tick; after the ticks the client answers with one of its own.
 *
 * Usage: java SessionOracle FIRST_SEED COUNT BATCHES
 *
 * mc188session 1
 * case SEED PACKS NEW     PACKS: 1 takes resource packs, 2 declines them.
 *                         NEW 1: a new Minecraft, 0 another login of the last one
 * < HEX                   a frame from the client; the first has port 0
 * > HEX                   a batch to it
 * s ...                   its state, after the ticks of a batch
 * end COUNT
 *
 * ORACLE: ticks u8, then for each keys u8 (Client188.keys, 128: turn first), yaw
 * f32, pitch f32.
 */
public final class SessionOracle extends PlayerPackets {
    private static final PrintStream OUT = new PrintStream(new java.io.BufferedOutputStream(
        new java.io.FileOutputStream(java.io.FileDescriptor.out), 1 << 16), false);

    private final Game188 game;
    private final Semaphore arrived = new Semaphore(0);
    private final ByteArrayOutputStream batch = new ByteArrayOutputStream();
    private NetworkManager net;
    private Socket socket;
    private DataInputStream in;
    private OutputStream out;
    private int threshold = -1;
    private int worlds;
    private World world;
    private int held;
    private boolean first = true;
    private volatile RuntimeException failure;

    private SessionOracle(Game188 game, long seed) {
        super(new Random(seed * 0x9E3779B97F4A7C15L)); /* the first draws of near seeds are equal */
        this.game = game;
    }

    @Override
    EntityPlayerSP player() {
        return game.mc.thePlayer;
    }

    private static void varint(OutputStream out, int value) throws IOException {
        while ((value & -128) != 0) {
            out.write(value & 127 | 128);
            value >>>= 7;
        }
        out.write(value);
    }

    private static int varint(DataInputStream in, ByteArrayOutputStream copy) throws IOException {
        int value = 0;
        for (int shift = 0; ; shift += 7) {
            int b = in.readUnsignedByte();
            copy.write(b);
            value |= (b & 127) << shift;
            if (b < 128) {
                return value;
            }
        }
    }

    private static String hex(byte[] bytes) {
        char[] text = new char[bytes.length * 2];
        for (int i = 0; i < bytes.length; i++) {
            text[2 * i] = Character.forDigit(bytes[i] >> 4 & 15, 16);
            text[2 * i + 1] = Character.forDigit(bytes[i] & 15, 16);
        }
        return new String(text);
    }

    private static String hex(double value) {
        return Long.toHexString(Double.doubleToLongBits(value));
    }

    private static String hex(float value) {
        return Integer.toHexString(Float.floatToIntBits(value));
    }

    /** Puts a frame in the batch, compressed as the connection asks. */
    @Override
    void send(int packet, PacketBuffer body, boolean compare) throws Exception {
        ByteArrayOutputStream data = new ByteArrayOutputStream();
        varint(data, packet);
        byte[] bytes = new byte[body.readableBytes()];
        body.readBytes(bytes);
        data.write(bytes);
        bytes = data.toByteArray();
        if (threshold >= 0) {
            ByteArrayOutputStream packed = new ByteArrayOutputStream();
            if (bytes.length < threshold) {
                packed.write(0);
                packed.write(bytes);
            } else {
                varint(packed, bytes.length);
                Deflater deflater = new Deflater();
                deflater.setInput(bytes);
                deflater.finish();
                byte[] buffer = new byte[8192];
                while (!deflater.finished()) {
                    packed.write(buffer, 0, deflater.deflate(buffer));
                }
                deflater.end();
            }
            bytes = packed.toByteArray();
        }
        varint(batch, bytes.length);
        batch.write(bytes);
    }

    private void flush() throws IOException {
        OUT.println("> " + hex(batch.toByteArray()));
        batch.writeTo(out);
        out.flush();
        batch.reset();
    }

    /** Prints a frame of the client. Returns what is in it. */
    private byte[] receive() throws Exception {
        ByteArrayOutputStream frame = new ByteArrayOutputStream();
        byte[] bytes = new byte[varint(in, frame)];
        in.readFully(bytes);
        frame.write(bytes);
        if (threshold >= 0) {
            ByteArrayOutputStream prefix = new ByteArrayOutputStream();
            DataInputStream reader = new DataInputStream(new java.io.ByteArrayInputStream(bytes));
            int size = varint(reader, prefix);
            bytes = Arrays.copyOfRange(bytes, prefix.size(), bytes.length);
            if (size != 0) {
                Inflater inflater = new Inflater();
                inflater.setInput(bytes);
                bytes = new byte[size];
                inflater.inflate(bytes);
                inflater.end();
            }
        }
        byte[] raw = frame.toByteArray();
        if (first) { /* the handshake: another run has another port */
            raw[raw.length - 3] = raw[raw.length - 2] = 0;
            first = false;
        }
        OUT.println("< " + hex(raw));
        return bytes;
    }

    /** Runs what the network thread left for the next frame: runGameLoop. */
    private void tasks() throws Exception {
        @SuppressWarnings("unchecked")
        Queue<FutureTask<?>> tasks = (Queue<FutureTask<?>>)
            Client188.field(Minecraft.class, "scheduledTasks").get(game.mc);
        synchronized (tasks) {
            while (!tasks.isEmpty()) {
                tasks.poll().run();
                if (game.mc.theWorld != world) {
                    world = game.mc.theWorld;
                    worlds++;
                }
            }
        }
    }

    private boolean covered; // a screen was up when the last tick ended

    /** Ends the batch, lets the client have it and tick, and takes its answers. */
    private void step(int ticks) throws Exception {
        int[] keys = new int[ticks];
        float[] yaw = new float[ticks];
        float[] pitch = new float[ticks];
        PacketBuffer marker = buffer();
        marker.writeString("ORACLE");
        marker.writeByte(ticks);
        for (int i = 0; i < ticks; i++) {
            if (chance(0.3)) {
                held = random.nextInt(128) & (chance(0.5) ? 127 : 1 | 64 | 16);
            }
            keys[i] = held | (chance(0.3) ? 128 : 0);
            yaw[i] = (float) (random.nextGaussian() * 200.0);
            pitch[i] = random.nextFloat() * 180.0F - 90.0F;
            marker.writeByte(keys[i]);
            marker.writeFloat(yaw[i]);
            marker.writeFloat(pitch[i]);
        }
        send(0x3F, marker);
        flush();
        if (!arrived.tryAcquire(60L, TimeUnit.SECONDS)) {
            throw new IllegalStateException("the client did not read a batch: "
                + (net.getExitMessage() == null ? "" : net.getExitMessage().getUnformattedText()));
        }
        if (failure != null) {
            throw new IllegalStateException("on the network thread", failure);
        }
        if (!net.isChannelOpen()) {
            throw new IllegalStateException("the client left: "
                + net.getExitMessage().getUnformattedText());
        }
        tasks();
        Minecraft mc = game.mc;
        for (int i = 0; i < ticks; i++) {
            if (mc.currentScreen instanceof GuiGameOver && mc.thePlayer.getHealth() > 0.0F) {
                mc.displayGuiScreen((GuiScreen) null); /* its button */
            }
            game.keys(mc.currentScreen == null ? keys[i] : 0);
            // the frames drawn since the last tick had the mouse if no screen was up; a new player has not seen them
            boolean up = mc.currentScreen != null || mc.thePlayer.getHealth() <= 0.0F || mc.thePlayer.isPlayerSleeping();
            boolean mouse = !(covered && up) && !(mc.currentScreen instanceof GuiDownloadTerrain);
            if (mouse && (keys[i] & 128) != 0) {
                mc.thePlayer.rotationYaw = yaw[i];
                mc.thePlayer.rotationPitch = pitch[i];
            }
            mc.runTick();
            covered = mc.currentScreen != null;
        }
        mc.getNetHandler().addToSendQueue(new C17PacketCustomPayload("ORACLE", buffer()));
        while (true) {
            byte[] body = receive();
            if (body[0] == 0x17 && body[1] == 6 && body[2] == 'O') {
                break;
            }
        }
        state();
    }

    private String strength(String name) throws Exception {
        return hex(Client188.field(World.class, name).getFloat(game.mc.theWorld));
    }

    private void state() throws Exception {
        Minecraft mc = game.mc;
        EntityPlayerSP p = mc.thePlayer;
        OUT.println("s " + hex(p.posX) + " " + hex(p.posY) + " " + hex(p.posZ) + " " + hex(p.motionX)
            + " " + hex(p.motionY) + " " + hex(p.motionZ) + " " + hex(p.rotationYaw) + " "
            + hex(p.rotationPitch) + " " + p.getEntityId() + " "
            + mc.playerController.getCurrentGameType().getID() + " "
            + mc.theWorld.provider.getDimensionId() + " "
            + mc.theWorld.getDifficulty().getDifficultyId() + " "
            + (mc.theWorld.getWorldInfo().isHardcoreModeEnabled() ? 1 : 0) + " "
            + mc.theWorld.getTotalWorldTime() + " " + mc.theWorld.getWorldTime() + " "
            + strength("rainingStrength") + " " + strength("prevRainingStrength") + " "
            + strength("thunderingStrength") + " " + strength("prevThunderingStrength") + " "
            + mc.theWorld.getSpawnPoint().getX() + " " + mc.theWorld.getSpawnPoint().getY() + " "
            + mc.theWorld.getSpawnPoint().getZ() + " " + hex(p.getHealth()) + " "
            + hex(p.getMaxHealth()) + " " + hex(p.getAbsorptionAmount()) + " "
            + p.getFoodStats().getFoodLevel() + " " + hex(p.getFoodStats().getSaturationLevel())
            + " " + p.getTotalArmorValue() + " " + p.getAir() + " " + hex(p.experience) + " "
            + p.experienceLevel + " " + p.experienceTotal + " " + worlds + " "
            + (mc.currentScreen instanceof GuiDownloadTerrain ? 1 : 0));
    }

    /** NetworkManager.channelRead0, for the stack trace of what goes wrong. */
    @SuppressWarnings({"rawtypes", "unchecked"})
    private void process(Packet packet) {
        try {
            packet.processPacket(net.getNetHandler());
        } catch (ThreadQuickExitException e) {
            /* it is in the queue of the main thread */
        } catch (RuntimeException e) {
            failure = e;
        }
    }

    private Channel channel() throws Exception {
        return (Channel) Client188.field(NetworkManager.class, "channel").get(net);
    }

    /** GuiConnecting.connect, then the login. */
    private void login(ServerSocket server, long seed, boolean fresh, int packs) throws Exception {
        final Minecraft mc = game.mc;
        OUT.println("case " + seed + " " + packs + " " + (fresh ? 1 : 0));
        mc.thePlayer = null;
        mc.theWorld = null;
        mc.currentScreen = null;
        covered = false;
        if (fresh) {
            Client188.set(Minecraft.class, mc, "joinPlayerCounter", 0);
        }
        ServerData data = new ServerData("oracle", "127.0.0.1", false);
        data.setResourceMode(packs == 1 ? ServerData.ServerResourceMode.ENABLED
            : ServerData.ServerResourceMode.DISABLED);
        mc.setServerData(data);
        game.keys(0);
        net = NetworkManager.func_181124_a(InetAddress.getByName("127.0.0.1"), server.getLocalPort(),
            false);
        Channel channel = channel();
        while (channel == null
            || channel.attr(NetworkManager.attrKeyConnectionState).get() == null) {
            Thread.sleep(1L); /* channelActive runs on the network thread */
            channel = channel();
        }
        channel.pipeline().addBefore("packet_handler", "oracle", new ChannelInboundHandlerAdapter() {
            @Override
            public void channelRead(ChannelHandlerContext context, Object packet) {
                if (packet instanceof S3FPacketCustomPayload
                    && ((S3FPacketCustomPayload) packet).getChannelName().equals("ORACLE")) {
                    arrived.release(); /* all before it are handled or queued */
                } else {
                    process((Packet<?>) packet);
                }
            }
        });
        net.setNetHandler(new NetHandlerLoginClient(net, mc, null));
        net.sendPacket(new C00Handshake(47, "127.0.0.1", server.getLocalPort(),
            EnumConnectionState.LOGIN));
        net.sendPacket(new C00PacketLoginStart(mc.getSession().getProfile()));
        socket = server.accept();
        socket.setTcpNoDelay(true);
        socket.setSoTimeout(60000);
        in = new DataInputStream(new java.io.BufferedInputStream(socket.getInputStream()));
        out = socket.getOutputStream();
        receive();
        receive();
        if (chance(0.7)) {
            compression(0x03);
        }
        PacketBuffer b = buffer();
        b.writeString(OWN.toString());
        b.writeString(Game188.NAME);
        send(0x02, b);
    }

    /** On or off: setCompressionTreshold throws when it has one already. */
    private void compression(int packet) throws Exception {
        int value = threshold >= 0 ? -1 : pick(0, 1, 16, 64, 256, 256);
        PacketBuffer b = buffer();
        b.writeVarIntToBuffer(value);
        send(packet, b);
        threshold = value;
    }

    /** What the network thread answers itself comes first, for one order. */
    private void urgent() throws Exception {
        PacketBuffer b = buffer();
        switch (random.nextInt(8)) {
        case 0: case 1: case 2:
            b.writeVarIntToBuffer(random.nextInt());
            send(0x00, b);
            break;
        case 3:
            b.writeString(chance(0.8) ? "http://127.0.0.1/p.zip" : "level://nowhere");
            b.writeString(chance(0.5) ? "" : "0123456789abcdef0123456789abcdef01234567");
            send(0x48, b);
            break;
        case 4:
            compression(0x46);
            break;
        default:
            break;
        }
    }

    /** Packets that the session leaves to the application, and the clock's. */
    @Override
    void other() throws Exception {
        PacketBuffer b = buffer();
        switch (random.nextInt(6)) {
        case 0:
            b.writeString("MC|Brand");
            b.writeString("oracle");
            send(0x3F, b);
            break;
        case 1:
            b.writeString("{\"text\":\"hello\"}");
            b.writeByte(random.nextInt(3));
            send(0x02, b);
            break;
        case 2:
            b.writeLong(random.nextInt(1000000));
            b.writeLong(random.nextInt(48000) - 24000);
            send(0x03, b);
            break;
        case 3:
            b.writeString("random.click");
            for (int i = 0; i < 3; i++) {
                b.writeInt(random.nextInt(256));
            }
            b.writeFloat(1.0F);
            b.writeByte(63);
            send(0x29, b);
            break;
        case 4:
            b.writeByte(pick(1, 2, 7, 8));
            b.writeFloat(random.nextFloat());
            send(0x2B, b);
            break;
        default:
            b.writeVarIntToBuffer(0);
            send(0x42, b);
            break;
        }
    }

    private void run(ServerSocket server, long seed, boolean fresh, int batches) throws Exception {
        worlds = 0;
        login(server, seed, fresh, 1 + random.nextInt(2));
        join(true);
        step(random.nextInt(25));
        for (int i = 0; i < batches; i++) {
            urgent();
            for (int j = random.nextInt(5); j > 0; j--) {
                packet();
            }
            step(chance(0.05) ? 45 : random.nextInt(6));
        }
        socket.close();
        channel().close().syncUninterruptibly();
    }

    public static void main(String[] args) {
        try {
            run(args);
        } catch (Throwable e) {
            e.printStackTrace();
            System.exit(1); /* the network threads would stay */
        }
    }

    private static void run(String[] args) throws Exception {
        long first = Long.parseLong(args[0]);
        int count = Integer.parseInt(args[1]);
        int batches = Integer.parseInt(args[2]);
        Game188 game = new Game188(new Session(Game188.NAME, OWN.toString(), "-", "legacy"));
        ServerSocket server = new ServerSocket(0, 1, InetAddress.getByName("127.0.0.1"));
        OUT.println("mc188session 1");
        for (int i = 0; i < count; i++) {
            long seed = first + i;
            new SessionOracle(game, seed).run(server, seed, i == 0 || seed % 3 != 0, batches);
        }
        OUT.println("end " + count);
        OUT.flush();
        server.close();
        System.exit(OUT.checkError() ? 1 : 0);
    }
}
