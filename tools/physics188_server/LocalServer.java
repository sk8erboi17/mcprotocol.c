import java.io.BufferedReader;
import java.io.File;
import java.io.IOException;
import java.io.InputStreamReader;
import java.net.InetAddress;
import java.net.Proxy;

import net.minecraft.init.Bootstrap;
import net.minecraft.server.MinecraftServer;
import net.minecraft.server.management.ServerConfigurationManager;
import net.minecraft.util.CryptManager;
import net.minecraft.world.EnumDifficulty;
import net.minecraft.world.WorldSettings;
import net.minecraft.world.WorldType;

/**
 * The server inside the vanilla 1.8.8 client (what "Open to LAN" runs), without
 * the client: offline mode, on 127.0.0.1 only. Commands come from standard
 * input, as the server console's.
 *
 *   LocalServer DIRECTORY PORT [flat|default [SEED [survival|creative]]]
 */
public final class LocalServer extends MinecraftServer {
    private final int port;
    private final WorldType type;
    private final long seed;
    private final WorldSettings.GameType mode;

    private LocalServer(File directory, int port, WorldType type, long seed, WorldSettings.GameType mode) {
        super(directory, Proxy.NO_PROXY, new File(directory, "usercache.json"));
        this.port = port;
        this.type = type;
        this.seed = seed;
        this.mode = mode;
    }

    @Override
    protected boolean startServer() throws IOException {
        setOnlineMode(false);
        setCanSpawnAnimals(true);
        setCanSpawnNPCs(true);
        setAllowPvp(true);
        setAllowFlight(true);
        setBuildLimit(256);
        setKeyPair(CryptManager.generateKeyPair());
        ServerConfigurationManager players = new ServerConfigurationManager(this) { };
        players.setViewDistance(10);
        setConfigManager(players);
        setMOTD("1.8.8 test server");
        loadAllWorlds("world", "world", seed, type, "");
        getNetworkSystem().addLanEndpoint(InetAddress.getByName("127.0.0.1"), port);
        System.out.println("READY 127.0.0.1:" + port);
        return true;
    }

    @Override public boolean canStructuresSpawn() { return true; }
    @Override public WorldSettings.GameType getGameType() { return mode; }
    @Override public EnumDifficulty getDifficulty() { return EnumDifficulty.NORMAL; }
    @Override public boolean isHardcore() { return false; }
    @Override public int getOpPermissionLevel() { return 4; }
    @Override public boolean shouldBroadcastRconToOps() { return true; }
    @Override public boolean shouldBroadcastConsoleToOps() { return true; }
    @Override public boolean isDedicatedServer() { return false; }
    @Override public boolean shouldUseNativeTransport() { return false; }
    @Override public boolean isCommandBlockEnabled() { return true; }
    @Override public String shareToLAN(WorldSettings.GameType type, boolean cheats) { return null; }

    public static void main(String[] args) throws Exception {
        File directory = new File(args[0]).getAbsoluteFile();
        WorldType type = args.length > 2 && args[2].equals("default") ? WorldType.DEFAULT : WorldType.FLAT;
        long seed = args.length > 3 ? Long.parseLong(args[3]) : 1L;
        WorldSettings.GameType mode = args.length > 4 && args[4].equals("creative")
            ? WorldSettings.GameType.CREATIVE : WorldSettings.GameType.SURVIVAL;
        Bootstrap.register();
        final LocalServer server = new LocalServer(directory, Integer.parseInt(args[1]), type, seed, mode);
        server.startServerThread();
        BufferedReader in = new BufferedReader(new InputStreamReader(System.in, "UTF-8"));
        for (String line; (line = in.readLine()) != null;) {
            final String command = line.trim();
            if (command.isEmpty()) continue;
            if (command.equals("stop")) break;
            server.addScheduledTask(new Runnable() {
                @Override public void run() {
                    server.getCommandManager().executeCommand(server, command);
                }
            });
        }
        server.initiateShutdown();
    }
}
