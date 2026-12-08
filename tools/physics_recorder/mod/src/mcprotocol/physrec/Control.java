package mcprotocol.physrec;

import com.google.gson.JsonObject;
import com.google.gson.JsonParser;
import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStreamWriter;
import java.io.PrintWriter;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import net.minecraft.client.Minecraft;
import net.minecraft.client.player.LocalPlayer;

/**
 * Line-delimited JSON control channel on 127.0.0.1 for the Python driver.
 *
 * Requests: {"op":"ping"}, {"op":"run","scenario":{...}} (physics),
 * {"op":"inv","scenario":{...}} (inventory or light), {"op":"abort"},
 * {"op":"quit"}. Each request gets one reply line; the recorders also push
 * event lines ({"event":"settled"|"tick"|"server"|"done"|"error",...}).
 */
public final class Control {
    private static PrintWriter out;

    private Control() {
    }

    static void start(int port) {
        Thread thread = new Thread(() -> serve(port), "physrec-control");
        thread.setDaemon(true);
        thread.start();
    }

    private static void serve(int port) {
        try (ServerSocket server = new ServerSocket(port, 1, InetAddress.getLoopbackAddress())) {
            while (true) {
                try (Socket socket = server.accept()) {
                    socket.setTcpNoDelay(true);
                    BufferedReader in = new BufferedReader(
                        new InputStreamReader(socket.getInputStream(), StandardCharsets.UTF_8));
                    synchronized (Control.class) {
                        out = new PrintWriter(new OutputStreamWriter(
                            socket.getOutputStream(), StandardCharsets.UTF_8), true);
                    }
                    String line;
                    while ((line = in.readLine()) != null) {
                        if (!line.isBlank()) {
                            handle(line);
                        }
                    }
                } catch (IOException ignored) {
                    // driver went away; wait for the next one
                } finally {
                    synchronized (Control.class) {
                        out = null;
                    }
                }
            }
        } catch (IOException e) {
            System.err.println("[physrec] control socket failed: " + e);
        }
    }

    private static void handle(String line) {
        JsonObject reply = new JsonObject();
        try {
            JsonObject request = JsonParser.parseString(line).getAsJsonObject();
            String op = request.get("op").getAsString();
            reply.addProperty("reply", op);
            Minecraft mc = Minecraft.getInstance();
            switch (op) {
                case "ping" -> {
                    JsonObject status = mc.submit(() -> {
                        JsonObject s = new JsonObject();
                        LocalPlayer player = mc.player;
                        s.addProperty("inGame", player != null && mc.level != null);
                        s.addProperty("loaded", mc.getConnection() != null
                            && mc.getConnection().hasClientLoaded());
                        s.addProperty("phase", Recorder.INSTANCE.phaseName());
                        s.addProperty("invPhase", InvRecorder.INSTANCE.phaseName());
                        s.addProperty("screen", mc.gui.screen() == null ? "" : mc.gui.screen().getClass().getSimpleName());
                        if (player != null) {
                            s.addProperty("x", player.getX());
                            s.addProperty("y", player.getY());
                            s.addProperty("z", player.getZ());
                            s.addProperty("name", player.getGameProfile().name());
                        }
                        return s;
                    }).join();
                    for (String key : status.keySet()) {
                        reply.add(key, status.get(key));
                    }
                }
                case "run" -> {
                    Scenario scenario = Scenario.parse(request.getAsJsonObject("scenario"));
                    reply.addProperty("accepted", Recorder.INSTANCE.submit(scenario));
                }
                case "inv" -> reply.addProperty("accepted", InvRecorder.INSTANCE.submit(request.getAsJsonObject("scenario")));
                case "abort" -> {
                    Recorder.INSTANCE.requestAbort();
                    InvRecorder.INSTANCE.requestAbort();
                }
                case "quit" -> mc.execute(mc::stop);
                default -> reply.addProperty("error", "unknown op " + op);
            }
        } catch (RuntimeException e) {
            reply.addProperty("error", e.toString());
        }
        send(reply);
    }

    static void send(JsonObject message) {
        synchronized (Control.class) {
            if (out != null) {
                out.println(message.toString());
            }
        }
    }

    static void event(String name, JsonObject fields) {
        JsonObject message = fields == null ? new JsonObject() : fields;
        message.addProperty("event", name);
        send(message);
    }
}
