import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * One O1 scenario definition (tools/physics_oracle/scenarios/o1/<name>.scn).
 *
 * Grammar (one directive per line, '#' starts a comment):
 *   name <name>                                  must equal the file name
 *   ticks <n>                                    number of simulated ticks
 *   world <min_y> <height>                       optional, only -64 384 (overworld)
 *   fill <x1> <y1> <z1> <x2> <y2> <z2> <block_state>
 *   block <x> <y> <z> <block_state>              block_state as in /setblock, e.g. minecraft:oak_stairs[facing=east]
 *   border <center_x> <center_z> <size>
 *   gamemode survival|creative|adventure|spectator
 *   abilities <flags> <fly_speed> <walk_speed>   optional, after gamemode
 *   attribute <attribute_id> <base>
 *   effect <effect_id> <amplifier> <duration>
 *   equip <slot> <item_id>                       o1 extension, sent as container_set_slot
 *   fall_flying                                  o1 extension, sent as set_entity_data
 *   entity <entity_type> <x> <y> <z> <yaw>       o1 extension, sent as add_entity
 *   start <x> <y> <z> <mx> <my> <mz> <yaw> <pitch> <on_ground 0|1>
 *   input <first> <last> <xxa> <zza> <jump> <sprint> <shift> <yaw> <pitch>
 * Numbers are decimal; the inputs must cover ticks 1..n in order.
 */
final class Scenario {
    enum Kind { FILL, BLOCK, BORDER, GAMEMODE, ABILITIES, ATTRIBUTE, EFFECT, EQUIP, FALL_FLYING, ENTITY }

    static final class Directive {
        final Kind kind;
        final String[] args;
        final int line;

        Directive(final Kind kind, final String[] args, final int line) {
            this.kind = kind;
            this.args = args;
            this.line = line;
        }
    }

    static final class Input {
        final int first, last;
        final float xxa, zza, yaw, pitch;
        final boolean jump, sprint, shift;

        Input(final int first, final int last, final float xxa, final float zza, final boolean jump, final boolean sprint,
            final boolean shift, final float yaw, final float pitch) {
            this.first = first;
            this.last = last;
            this.xxa = xxa;
            this.zza = zza;
            this.jump = jump;
            this.sprint = sprint;
            this.shift = shift;
            this.yaw = yaw;
            this.pitch = pitch;
        }
    }

    String name;
    int ticks;
    int minY = -64;
    int height = 384;
    final List<Directive> directives = new ArrayList<>();
    double startX, startY, startZ, startMx, startMy, startMz;
    float startYaw, startPitch;
    boolean startOnGround;
    boolean hasStart;
    final List<Input> inputs = new ArrayList<>();

    static Scenario parse(final Path path) throws IOException {
        String file = path.getFileName().toString();
        if (!file.endsWith(".scn")) {
            throw new IllegalArgumentException(path + ": scenario files end in .scn");
        }
        Scenario scenario = new Scenario();
        List<String> lines = Files.readAllLines(path, StandardCharsets.UTF_8);
        for (int i = 0; i < lines.size(); i++) {
            String text = lines.get(i);
            int hash = text.indexOf('#');
            if (hash >= 0) {
                text = text.substring(0, hash);
            }
            text = text.strip();
            if (text.isEmpty()) {
                continue;
            }
            String[] tokens = text.split("\\s+");
            String word = tokens[0];
            String[] args = new String[tokens.length - 1];
            System.arraycopy(tokens, 1, args, 0, args.length);
            int line = i + 1;
            try {
                scenario.apply(word, args, line);
            } catch (RuntimeException e) {
                throw new IllegalArgumentException(path + ":" + line + ": " + e.getMessage(), e);
            }
        }
        String stem = file.substring(0, file.length() - 4);
        if (scenario.name == null || !scenario.name.equals(stem)) {
            throw new IllegalArgumentException(path + ": 'name' must be " + stem);
        }
        scenario.validate(path);
        return scenario;
    }

    private void apply(final String word, final String[] args, final int line) {
        switch (word) {
            case "name" -> {
                need(args, 1);
                this.name = args[0];
            }
            case "ticks" -> {
                need(args, 1);
                this.ticks = Integer.parseInt(args[0]);
            }
            case "world" -> {
                need(args, 2);
                this.minY = Integer.parseInt(args[0]);
                this.height = Integer.parseInt(args[1]);
            }
            case "fill" -> this.add(Kind.FILL, args, 7, line);
            case "block" -> this.add(Kind.BLOCK, args, 4, line);
            case "border" -> this.add(Kind.BORDER, args, 3, line);
            case "gamemode" -> this.add(Kind.GAMEMODE, args, 1, line);
            case "abilities" -> this.add(Kind.ABILITIES, args, 3, line);
            case "attribute" -> this.add(Kind.ATTRIBUTE, args, 2, line);
            case "effect" -> this.add(Kind.EFFECT, args, 3, line);
            case "equip" -> this.add(Kind.EQUIP, args, 2, line);
            case "fall_flying" -> this.add(Kind.FALL_FLYING, args, 0, line);
            case "entity" -> this.add(Kind.ENTITY, args, 5, line);
            case "start" -> {
                need(args, 9);
                if (this.hasStart) {
                    throw new IllegalArgumentException("duplicate start");
                }
                this.startX = Double.parseDouble(args[0]);
                this.startY = Double.parseDouble(args[1]);
                this.startZ = Double.parseDouble(args[2]);
                this.startMx = Double.parseDouble(args[3]);
                this.startMy = Double.parseDouble(args[4]);
                this.startMz = Double.parseDouble(args[5]);
                this.startYaw = Float.parseFloat(args[6]);
                this.startPitch = Float.parseFloat(args[7]);
                this.startOnGround = bool(args[8]);
                this.hasStart = true;
            }
            case "input" -> {
                need(args, 9);
                this.inputs.add(new Input(Integer.parseInt(args[0]), Integer.parseInt(args[1]), Float.parseFloat(args[2]),
                    Float.parseFloat(args[3]), bool(args[4]), bool(args[5]), bool(args[6]), Float.parseFloat(args[7]),
                    Float.parseFloat(args[8])));
            }
            default -> throw new IllegalArgumentException("unknown directive '" + word + "'");
        }
    }

    private void add(final Kind kind, final String[] args, final int count, final int line) {
        need(args, count);
        this.directives.add(new Directive(kind, args, line));
    }

    private static void need(final String[] args, final int count) {
        if (args.length != count) {
            throw new IllegalArgumentException("expected " + count + " arguments, got " + args.length);
        }
    }

    private static boolean bool(final String text) {
        return switch (text.toLowerCase(Locale.ROOT)) {
            case "1", "true" -> true;
            case "0", "false" -> false;
            default -> throw new IllegalArgumentException("expected 0 or 1, got " + text);
        };
    }

    private void validate(final Path path) {
        if (this.ticks < 40) {
            throw new IllegalArgumentException(path + ": scenarios run at least 40 ticks");
        }
        if (!this.hasStart) {
            throw new IllegalArgumentException(path + ": missing start");
        }
        int next = 1;
        for (Input input : this.inputs) {
            if (input.first != next || input.last < input.first) {
                throw new IllegalArgumentException(path + ": input ranges must cover ticks 1.." + this.ticks + " in order (at " + input.first + ")");
            }
            next = input.last + 1;
        }
        if (next != this.ticks + 1) {
            throw new IllegalArgumentException(path + ": inputs end at tick " + (next - 1) + ", ticks is " + this.ticks);
        }
    }

    Input inputAt(final int tick) {
        for (Input input : this.inputs) {
            if (tick >= input.first && tick <= input.last) {
                return input;
            }
        }
        throw new IllegalStateException("no input for tick " + tick);
    }
}
