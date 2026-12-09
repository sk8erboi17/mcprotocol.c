package mcprotocol.rcap;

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
import net.minecraft.core.BlockPos;
import net.minecraft.core.Direction;

/**
 * Line-delimited JSON control channel on 127.0.0.1. Every request gets one reply
 * line {"reply":op,...}; "shot" replies later, when the file is written.
 * Ops: ping, look {yaw,pitch}, swing, break {x,y,z,face}, stopbreak, inventory,
 * close, seq {prefix,count,yaw,pitch,dyaw,dpitch,dx,dz,hold,warm,width,height}, use_block {x,y,z}, disconnect, connect {host,port}, shot {path,after_ticks,width,height}, quit.
 */
public final class Control {
    private static PrintWriter out;

    private Control() {
    }

    static void start(int port) {
        Thread thread = new Thread(() -> serve(port), "rcap-control");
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
            System.err.println("[rcap] control socket failed: " + e);
        }
    }

    private static void handle(String line) {
        JsonObject reply = new JsonObject();
        boolean deferred = false;
        try {
            JsonObject request = JsonParser.parseString(line).getAsJsonObject();
            String op = request.get("op").getAsString();
            reply.addProperty("reply", op);
            Minecraft mc = Minecraft.getInstance();
            switch (op) {
                case "ping" -> {
                    JsonObject status = mc.submit(() -> RCap.status(mc)).join();
                    status.keySet().forEach(k -> reply.add(k, status.get(k)));
                }
                case "look" -> mc.submit(() -> RCap.look(request.get("yaw").getAsFloat(),
                    request.get("pitch").getAsFloat())).join();
                case "swing" -> mc.submit(RCap::swing).join();
                case "break" -> mc.submit(() -> RCap.startBreak(pos(request),
                    Direction.byName(request.has("face") ? request.get("face").getAsString() : "up"))).join();
                case "stopbreak" -> mc.submit(RCap::stopBreak).join();
                case "inventory" -> mc.submit(RCap::openInventory).join();
                case "close" -> mc.submit(RCap::closeScreen).join();
                case "use_block" -> mc.submit(() -> RCap.useBlock(pos(request))).join();
                case "shot" -> {
                    boolean ok = mc.submit(() -> RCap.requestShot(request.get("path").getAsString(),
                        request.has("after_ticks") ? request.get("after_ticks").getAsLong() : 0,
                        request.get("width").getAsInt(), request.get("height").getAsInt())).join();
                    if (ok) {
                        deferred = true;
                    } else {
                        reply.addProperty("error", "a shot is already pending");
                    }
                }
                case "seq" -> {
                    boolean ok = mc.submit(() -> RCap.requestSeq(request.get("prefix").getAsString(),
                        request.get("count").getAsInt(), request.get("yaw").getAsFloat(),
                        request.get("pitch").getAsFloat(),
                        request.has("dyaw") ? request.get("dyaw").getAsFloat() : 0f,
                        request.has("dpitch") ? request.get("dpitch").getAsFloat() : 0f,
                        request.has("dx") ? request.get("dx").getAsDouble() : 0.0,
                        request.has("dz") ? request.get("dz").getAsDouble() : 0.0,
                        request.has("hold") ? request.get("hold").getAsInt() : 3,
                        request.has("warm") ? request.get("warm").getAsInt() : 10,
                        request.get("width").getAsInt(), request.get("height").getAsInt())).join();
                    if (ok) {
                        deferred = true;
                    } else {
                        reply.addProperty("error", "a shot or sequence is already pending");
                    }
                }
                case "disconnect" -> mc.submit(RCap::disconnect).join();
                case "connect" -> mc.submit(() -> RCap.connect(request.get("host").getAsString(),
                    request.get("port").getAsInt())).join();
                case "quit" -> mc.execute(mc::stop);
                default -> reply.addProperty("error", "unknown op " + op);
            }
        } catch (RuntimeException e) {
            reply.addProperty("error", e.toString());
        }
        if (!deferred) {
            send(reply);
        }
    }

    private static BlockPos pos(JsonObject r) {
        return new BlockPos(r.get("x").getAsInt(), r.get("y").getAsInt(), r.get("z").getAsInt());
    }

    static void send(JsonObject message) {
        synchronized (Control.class) {
            if (out != null) {
                out.println(message.toString());
            }
        }
    }
}
