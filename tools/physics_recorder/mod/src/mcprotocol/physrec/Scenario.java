package mcprotocol.physrec;

import com.google.gson.JsonArray;
import com.google.gson.JsonElement;
import com.google.gson.JsonObject;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

/** One scripted run, as sent by the driver. Floats travel as IEEE bit strings. */
final class Scenario {
    /** Keys in trace order: forward, backward, left, right, jump, shift, sprint; then use. */
    static final int KEY_COUNT = 8;

    record TickInput(boolean[] keys, float yaw, float pitch) {
        String keyString() {
            StringBuilder s = new StringBuilder(7);
            for (int i = 0; i < 7; i++) {
                s.append(keys[i] ? '1' : '0');
            }
            return s.toString();
        }

        boolean use() {
            return keys[7];
        }
    }

    String name;
    String out;
    float startYaw;
    float startPitch;
    int slot;
    int[] region;
    int minSettle;
    int maxSettle;
    int quiet;
    boolean requireOnGround;
    final Map<String, String> options = new LinkedHashMap<>();
    final List<TickInput> ticks = new ArrayList<>();
    final Set<Integer> notify = new HashSet<>();
    final List<String> comments = new ArrayList<>();

    static float floatBits(JsonElement element) {
        return Float.intBitsToFloat((int) Long.parseLong(element.getAsString(), 16));
    }

    static Scenario parse(JsonObject json) {
        Scenario s = new Scenario();
        s.name = json.get("name").getAsString();
        s.out = json.get("out").getAsString();
        s.startYaw = floatBits(json.get("start_yaw"));
        s.startPitch = floatBits(json.get("start_pitch"));
        s.slot = json.has("slot") ? json.get("slot").getAsInt() : 0;
        JsonArray region = json.getAsJsonArray("region");
        s.region = new int[6];
        for (int i = 0; i < 6; i++) {
            s.region[i] = region.get(i).getAsInt();
        }
        s.minSettle = json.has("min_settle") ? json.get("min_settle").getAsInt() : 30;
        s.maxSettle = json.has("max_settle") ? json.get("max_settle").getAsInt() : 1200;
        s.quiet = json.has("quiet") ? json.get("quiet").getAsInt() : 10;
        s.requireOnGround = !json.has("require_on_ground") || json.get("require_on_ground").getAsBoolean();
        if (json.has("options")) {
            for (Map.Entry<String, JsonElement> e : json.getAsJsonObject("options").entrySet()) {
                s.options.put(e.getKey(), e.getValue().getAsString());
            }
        }
        for (JsonElement element : json.getAsJsonArray("ticks")) {
            JsonObject t = element.getAsJsonObject();
            String keys = t.get("keys").getAsString();
            if (keys.length() != KEY_COUNT) {
                throw new IllegalArgumentException("keys must have 8 characters (FBLRJSP + use)");
            }
            boolean[] down = new boolean[KEY_COUNT];
            for (int i = 0; i < KEY_COUNT; i++) {
                down[i] = keys.charAt(i) == '1';
            }
            s.ticks.add(new TickInput(down, floatBits(t.get("yaw")), floatBits(t.get("pitch"))));
        }
        if (json.has("notify")) {
            for (JsonElement element : json.getAsJsonArray("notify")) {
                s.notify.add(element.getAsInt());
            }
        }
        if (json.has("comments")) {
            for (JsonElement element : json.getAsJsonArray("comments")) {
                s.comments.add(element.getAsString());
            }
        }
        if (s.ticks.isEmpty()) {
            throw new IllegalArgumentException("scenario without ticks");
        }
        return s;
    }
}
