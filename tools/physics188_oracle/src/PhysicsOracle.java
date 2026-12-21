import com.google.common.collect.Lists;
import com.google.common.collect.Sets;
import com.mojang.authlib.GameProfile;
import io.netty.buffer.Unpooled;
import java.io.BufferedWriter;
import java.io.OutputStreamWriter;
import java.io.PrintWriter;
import java.util.ArrayList;
import java.util.Collections;
import java.util.EnumSet;
import java.util.List;
import java.util.Random;
import java.util.Set;
import java.util.UUID;
import net.minecraft.block.Block;
import net.minecraft.client.entity.EntityOtherPlayerMP;
import net.minecraft.enchantment.Enchantment;
import net.minecraft.entity.Entity;
import net.minecraft.entity.item.EntityBoat;
import net.minecraft.entity.monster.EntityZombie;
import net.minecraft.entity.player.PlayerCapabilities;
import net.minecraft.init.Items;
import net.minecraft.item.ItemStack;
import net.minecraft.network.PacketBuffer;
import net.minecraft.network.play.server.S06PacketUpdateHealth;
import net.minecraft.network.play.server.S08PacketPlayerPosLook;
import net.minecraft.network.play.server.S12PacketEntityVelocity;
import net.minecraft.network.play.server.S1CPacketEntityMetadata;
import net.minecraft.network.play.server.S1DPacketEntityEffect;
import net.minecraft.network.play.server.S1EPacketRemoveEntityEffect;
import net.minecraft.network.play.server.S20PacketEntityProperties;
import net.minecraft.network.play.server.S27PacketExplosion;
import net.minecraft.network.play.server.S39PacketPlayerAbilities;
import net.minecraft.network.play.server.S41PacketServerDifficulty;
import net.minecraft.potion.Potion;
import net.minecraft.potion.PotionEffect;
import net.minecraft.util.AxisAlignedBB;
import net.minecraft.util.BlockPos;
import net.minecraft.util.Vec3;
import net.minecraft.world.EnumDifficulty;
import net.minecraft.world.WorldSettings;

/**
 * Random worlds, keys and server events played by the vanilla 1.8.8 client
 * (Client188), written as a trace tests/medium_188_trace_test.c replays:
 *
 *   PhysicsOracle FIRST_SEED COUNT TICKS
 *
 * Numbers are raw IEEE bits in hex. One line per record:
 *   case SEED                       a new client
 *   L cx cz loaded                  chunk loading
 *   B x y z state                   block state (id << 4 | meta)
 *   J x y z                         the player joins at a position
 *   T x y z                         Block.setBlockBoundsBasedOnState
 *   W cx cz diameter                world border
 *   D difficulty                    S41
 *   E n {minx miny minz maxx maxy maxz}   boats
 *   tp x y z yaw pitch flags        S08
 *   v x y z / x x y z               S12 / S27
 *   ab flags fly walk               S39
 *   h health food                   S06
 *   ef jump blind                   S1D, S1E
 *   md flags                        S1C entity flags
 *   ds level / sp on                Depth Strider boots / spectator
 *   at base n {msb lsb amount op}   S20 generic.movementSpeed
 *   hit accepts knockback           attackTargetEntityWithCurrentItem
 *   I keys yaw pitch using          one tick of input
 *   S x y z mx my mz yaw pitch fall flags speed    the state after it
 *   P id:hex ...                    the packets sent since the last P
 */
public final class PhysicsOracle {
    private static final java.io.PrintStream STDOUT = System.out;

    static { /* before any class of the game: its logger would write into the trace */
        System.setOut(System.err);
    }

    private final Random random;
    private final PrintWriter out;
    private final int ticks;
    private final Client188 client;
    private final int baseX, baseY, baseZ;
    private final List<Integer> palette = new ArrayList<Integer>();
    private static final List<Integer> REGISTERED = new ArrayList<Integer>();
    private final ItemStack sword = new ItemStack(Items.diamond_sword);
    private int swordKnockback;

    private PhysicsOracle(long seed, int ticks, PrintWriter out) throws Exception {
        this.random = new Random(seed * 0x9E3779B97F4A7C15L);
        this.ticks = ticks;
        this.out = out;
        this.client = new Client188();
        this.marathon = random.nextInt(100) == 0;
        out.println("case " + seed);
        int[] far = {0, 0, 0, 0, 100, -100, 4096, -70000, 1234567, -8388608, 16777216, 29999960, -29999970};
        baseX = far[random.nextInt(far.length)];
        baseZ = far[random.nextInt(far.length)];
        int[] heights = {64, 64, 64, 64, 5, 1, 240, 250, 100, 15};
        baseY = heights[random.nextInt(heights.length)];
    }

    private static String bits(double value) {
        return Long.toHexString(Double.doubleToRawLongBits(value));
    }

    private static String bits(float value) {
        return Integer.toHexString(Float.floatToRawIntBits(value));
    }

    private boolean chance(double p) {
        return random.nextDouble() < p;
    }

    private static int id(String name) {
        return Block.getIdFromBlock(Block.getBlockFromName(name));
    }

    private void block(int x, int y, int z, int state) {
        if (y < 0 || y > 255 || x < -30000000 || x >= 30000000 || z < -30000000 || z >= 30000000
            || !client.world.getChunkFromBlockCoords(new BlockPos(x, 0, z)).isLoaded()) {
            return;
        }
        client.setRaw(x, y, z, state);
        out.println("B " + x + " " + y + " " + z + " " + state);
    }

    private int randomState() {
        if (chance(0.01)) {
            return random.nextInt(4096 + 64);
        }
        return REGISTERED.get(random.nextInt(REGISTERED.size()));
    }

    private void add(String... names) {
        for (String name : names) {
            int id = id(name);
            for (int meta = 0; meta < 16; meta++) {
                if (REGISTERED.contains(id << 4 | meta)) {
                    palette.add(id << 4 | meta);
                }
            }
        }
    }

    private int pick() {
        return palette.isEmpty() || chance(0.05) ? randomState() : palette.get(random.nextInt(palette.size()));
    }

    private void choosePalette() {
        switch (random.nextInt(12)) {
            case 0: break; /* every registered state */
            case 1: add("oak_stairs", "stone_brick_stairs", "stone_slab", "wooden_slab", "stone"); break;
            case 2: add("fence", "nether_brick_fence", "spruce_fence", "fence_gate", "cobblestone_wall", "stone"); break;
            case 3: add("glass_pane", "iron_bars", "stained_glass_pane", "glass", "stained_glass", "stone", "leaves"); break;
            case 4: add("water", "flowing_water", "water", "flowing_water", "ice", "stone", "sand"); break;
            case 5: add("lava", "flowing_lava", "lava", "flowing_lava", "glass", "stone"); break;
            case 6: add("ladder", "vine", "stone", "web"); break;
            case 7: add("slime", "soul_sand", "ice", "packed_ice", "web", "redstone_ore"); break;
            case 8: add("chest", "trapped_chest", "anvil", "ender_chest", "enchanting_table", "bed"); break;
            case 9: add("piston", "sticky_piston", "piston_head", "piston_extension", "hopper", "cauldron",
                "brewing_stand", "end_portal_frame", "cake", "cactus", "farmland", "snow_layer", "carpet"); break;
            case 10: add("wooden_door", "iron_door", "trapdoor", "iron_trapdoor", "cocoa", "skull", "waterlily",
                "daylight_detector", "stone"); break;
            default: add("water", "flowing_water", "oak_stairs", "fence", "ladder", "slime", "stone", "web",
                "cobblestone_wall", "glass_pane", "soul_sand", "ice"); break;
        }
    }

    /** Sprints in circles on bare stone, until the 600 ticks of a sprint are over. */
    private final boolean marathon;

    private void buildWorld() {
        boolean holes = !marathon && chance(0.12);
        for (int cx = (baseX >> 4) - 2; cx <= (baseX >> 4) + 2; cx++) {
            for (int cz = (baseZ >> 4) - 2; cz <= (baseZ >> 4) + 2; cz++) {
                boolean loaded = !holes || chance(0.6);
                if (loaded) {
                    client.world.doPreChunk(cx, cz, true);
                }
                out.println("L " + cx + " " + cz + " " + (loaded ? 1 : 0));
            }
        }
        choosePalette();
        int floor = chance(0.5) ? 16 : pick();
        double mixed = chance(0.5) ? 0.0 : random.nextDouble() * 0.6;
        double density = random.nextDouble() * random.nextDouble() * 0.5;
        int layers = 2 + random.nextInt(5);
        if (marathon) {
            floor = 16;
            mixed = density = 0.0;
        }
        for (int x = baseX - 14; x <= baseX + 14; x++) {
            for (int z = baseZ - 14; z <= baseZ + 14; z++) {
                block(x, baseY - 1, z, chance(mixed) ? pick() : floor);
                for (int y = baseY; y < baseY + layers; y++) {
                    if (chance(density)) {
                        block(x, y, z, pick());
                    }
                }
            }
        }
        if (marathon) {
            return;
        }
        if (chance(0.35)) { /* a pool with a slope, so the liquid flows */
            int liquid = chance(0.7) ? 8 : 10;
            int depth = 1 + random.nextInt(3);
            int slopeX = random.nextInt(3) - 1, slopeZ = random.nextInt(3) - 1;
            for (int x = -9; x <= 9; x++) {
                for (int z = -9; z <= 9; z++) {
                    for (int y = 0; y < depth; y++) {
                        int level = y == depth - 1 ? (x * slopeX + z * slopeZ) & 7 : random.nextInt(10) == 0 ? 8 : 0;
                        if (chance(0.9)) {
                            block(baseX + x, baseY + y, baseZ + z, liquid + random.nextInt(2) << 4 | level);
                        }
                    }
                }
            }
        }
        if (chance(0.3)) { /* a wall with ladders or vines */
            int climb = chance(0.6) ? id("ladder") : id("vine");
            int dx = 2 + random.nextInt(4);
            for (int z = -6; z <= 6; z++) {
                for (int y = 0; y < 8; y++) {
                    block(baseX + dx + 1, baseY + y, baseZ + z, 16);
                    if (chance(0.85)) {
                        block(baseX + dx, baseY + y, baseZ + z, climb << 4 | (climb == 106 ? 8 : 4));
                    }
                }
            }
        }
        if (chance(0.2)) { /* a low ceiling */
            int height = 2 + random.nextInt(2);
            for (int x = -10; x <= 10; x++) {
                for (int z = -10; z <= 10; z++) {
                    block(baseX + x, baseY + height, baseZ + z, chance(0.1) ? pick() : 16);
                }
            }
        }
    }

    private double near(double range) {
        return (random.nextDouble() - 0.5) * 2.0 * range;
    }

    private <T extends net.minecraft.network.Packet<?>> T read(T packet, PacketBuffer data) throws Exception {
        packet.readPacketData(data);
        return packet;
    }

    private static PacketBuffer buffer() {
        return new PacketBuffer(Unpooled.buffer());
    }

    private void event() throws Exception {
        switch (random.nextInt(19)) {
            case 0: {
                int flags = chance(0.5) ? 0 : random.nextInt(32);
                double x = (flags & 1) != 0 ? near(2.0) : baseX + near(8.0);
                double y = (flags & 2) != 0 ? near(1.0) : baseY + random.nextDouble() * 5.0;
                double z = (flags & 4) != 0 ? near(2.0) : baseZ + near(8.0);
                float yaw = (float) near(720.0), pitch = (float) near(90.0);
                Set<S08PacketPlayerPosLook.EnumFlags> set = EnumSet.noneOf(S08PacketPlayerPosLook.EnumFlags.class);
                if ((flags & 1) != 0) set.add(S08PacketPlayerPosLook.EnumFlags.X);
                if ((flags & 2) != 0) set.add(S08PacketPlayerPosLook.EnumFlags.Y);
                if ((flags & 4) != 0) set.add(S08PacketPlayerPosLook.EnumFlags.Z);
                if ((flags & 8) != 0) set.add(S08PacketPlayerPosLook.EnumFlags.Y_ROT);
                if ((flags & 16) != 0) set.add(S08PacketPlayerPosLook.EnumFlags.X_ROT);
                out.println("tp " + bits(x) + " " + bits(y) + " " + bits(z) + " " + bits(yaw) + " " + bits(pitch)
                    + " " + flags);
                client.net.handlePlayerPosLook(new S08PacketPlayerPosLook(x, y, z, yaw, pitch, set));
                this.yaw = client.player.rotationYaw;
                this.pitch = client.player.rotationPitch;
                break;
            }
            case 1:
            case 2: {
                short x = (short) (near(1.0) * 12000), y = (short) (near(1.0) * 8000), z = (short) (near(1.0) * 12000);
                out.println("v " + x + " " + y + " " + z);
                PacketBuffer data = buffer();
                data.writeVarIntToBuffer(Client188.PLAYER_ID);
                data.writeShort(x);
                data.writeShort(y);
                data.writeShort(z);
                client.net.handleEntityVelocity(read(new S12PacketEntityVelocity(), data));
                break;
            }
            case 3: {
                float x = (float) near(1.5), y = (float) near(1.0), z = (float) near(1.5);
                out.println("x " + bits(x) + " " + bits(y) + " " + bits(z));
                client.net.handleExplosion(new S27PacketExplosion(baseX, 300.0, baseZ, 4.0F,
                    Collections.<BlockPos>emptyList(), new Vec3(x, y, z)));
                break;
            }
            case 4: {
                int flags = random.nextInt(16);
                if (chance(0.5)) {
                    flags |= 4;
                }
                float fly = chance(0.5) ? 0.05F : random.nextFloat() * 0.3F, walk = 0.1F;
                out.println("ab " + flags + " " + bits(fly) + " " + bits(walk));
                PlayerCapabilities c = new PlayerCapabilities();
                c.disableDamage = (flags & 1) != 0;
                c.isFlying = (flags & 2) != 0;
                c.allowFlying = (flags & 4) != 0;
                c.isCreativeMode = (flags & 8) != 0;
                c.setFlySpeed(fly);
                c.setPlayerWalkSpeed(walk);
                client.net.handlePlayerAbilities(new S39PacketPlayerAbilities(c));
                break;
            }
            case 5: {
                float health = chance(0.15) ? 0.0F : 1.0F + random.nextInt(20);
                int food = random.nextInt(21);
                out.println("h " + bits(health) + " " + food);
                client.net.handleUpdateHealth(new S06PacketUpdateHealth(health, food, 0.0F));
                break;
            }
            case 6: {
                int jump = chance(0.4) ? -1 : random.nextInt(6);
                boolean blind = chance(0.3);
                out.println("ef " + jump + " " + (blind ? 1 : 0));
                effect(Potion.jump, jump);
                effect(Potion.blindness, blind ? 0 : -1);
                break;
            }
            case 7: {
                int flags = chance(0.5) ? 8 : 0;
                out.println("md " + flags);
                PacketBuffer data = buffer();
                data.writeVarIntToBuffer(Client188.PLAYER_ID);
                data.writeByte(0);
                data.writeByte(flags);
                data.writeByte(127);
                client.net.handleEntityMetadata(read(new S1CPacketEntityMetadata(), data));
                break;
            }
            case 8: {
                int level = chance(0.3) ? 0 : 1 + random.nextInt(4);
                out.println("ds " + level);
                ItemStack boots = new ItemStack(Items.diamond_boots);
                if (level > 0) {
                    boots.addEnchantment(Enchantment.depthStrider, level);
                }
                client.player.inventory.armorInventory[0] = boots;
                break;
            }
            case 9: {
                boolean on = chance(0.4);
                out.println("sp " + (on ? 1 : 0));
                client.setGameType(on ? WorldSettings.GameType.SPECTATOR : WorldSettings.GameType.SURVIVAL);
                break;
            }
            case 10: attribute(); break;
            case 11:
            case 12: attack(); break;
            case 13: boats(); break;
            case 14: {
                double x = baseX + near(6.0), z = baseZ + near(6.0), size = chance(0.5) ? 6.0E7 : 4.0 + random.nextDouble() * 16.0;
                out.println("W " + bits(x) + " " + bits(z) + " " + bits(size));
                client.world.getWorldBorder().setCenter(x, z);
                client.world.getWorldBorder().setTransition(size);
                break;
            }
            case 15: {
                for (int i = random.nextInt(12); i >= 0; i--) {
                    int x = baseX + random.nextInt(21) - 10, y = baseY + random.nextInt(6) - 1, z = baseZ + random.nextInt(21) - 10;
                    out.println("T " + x + " " + y + " " + z);
                    client.touchBounds(x, y, z);
                }
                break;
            }
            case 16: {
                int difficulty = random.nextInt(4) == 0 ? 1 + random.nextInt(3) : 0;
                out.println("D " + difficulty);
                client.net.handleServerDifficulty(new S41PacketServerDifficulty(
                    EnumDifficulty.getDifficultyEnum(difficulty), false));
                break;
            }
            case 17: chunk(); break;
            default: {
                AxisAlignedBB box = client.player.getEntityBoundingBox();
                block((int) Math.floor(client.player.posX) + random.nextInt(5) - 2, (int) box.minY + random.nextInt(4) - 1,
                    (int) Math.floor(client.player.posZ) + random.nextInt(5) - 2, pick());
                break;
            }
        }
    }

    /** A chunk goes away, comes, or comes again, with some blocks in it. */
    private void chunk() {
        int cx = (int) Math.floor(client.player.posX) >> 4, cz = (int) Math.floor(client.player.posZ) >> 4;
        if (chance(0.5)) {
            cx += random.nextInt(3) - 1;
            cz += random.nextInt(3) - 1;
        }
        if (!boats.isEmpty() || !sinking.isEmpty()) {
            return; /* their chunk lists would go with the chunk */
        }
        boolean load = chance(0.5);
        for (int i = chance(0.5) ? 2 : 1; i > 0; i--, load = true) {
            client.world.doPreChunk(cx, cz, load);
            out.println("L " + cx + " " + cz + " " + (load ? 1 : 0));
        }
        if (client.world.getChunkFromChunkCoords(cx, cz).isLoaded()) {
            for (int i = 0; i < 256; i++) {
                block(cx << 4 | i & 15, baseY - 1, cz << 4 | i >> 4, 16);
            }
            for (int i = 0; i < 30; i++) {
                block(cx << 4 | random.nextInt(16), baseY + random.nextInt(3), cz << 4 | random.nextInt(16), pick());
            }
        }
    }

    private void effect(Potion potion, int amplifier) {
        PotionEffect effect = new PotionEffect(potion.id, 30000, Math.max(amplifier, 0));
        client.net.handleRemoveEntityEffect(new S1EPacketRemoveEntityEffect(Client188.PLAYER_ID, effect));
        if (amplifier >= 0) {
            client.net.handleEntityEffect(new S1DPacketEntityEffect(Client188.PLAYER_ID, effect));
        }
    }

    private static final UUID SPRINT = UUID.fromString("662A6B8D-DA3E-4C1C-8813-96EA6097278D");

    private void attribute() throws Exception {
        double base = chance(0.6) ? 0.10000000149011612 : random.nextDouble() * 0.4;
        int count = chance(0.1) ? 10 + random.nextInt(8) : random.nextInt(5);
        Set<UUID> ids = Sets.newLinkedHashSet();
        if (chance(0.4)) {
            ids.add(SPRINT);
        }
        while (ids.size() < count) { /* some share a hash bucket */
            ids.add(chance(0.3) ? new UUID(random.nextInt(64), random.nextInt(4)) : new UUID(random.nextLong(), random.nextLong()));
        }
        List<UUID> order = Lists.newArrayList(ids);
        Collections.shuffle(order, random);
        StringBuilder line = new StringBuilder("at " + bits(base) + " " + order.size());
        PacketBuffer data = buffer();
        data.writeVarIntToBuffer(Client188.PLAYER_ID);
        data.writeInt(1);
        data.writeString("generic.movementSpeed");
        data.writeDouble(base);
        data.writeVarIntToBuffer(order.size());
        for (UUID id : order) {
            double amount = id.equals(SPRINT) ? 0.30000001192092896 : near(0.25);
            int operation = id.equals(SPRINT) ? 2 : random.nextInt(3);
            line.append(' ').append(Long.toHexString(id.getMostSignificantBits())).append(' ')
                .append(Long.toHexString(id.getLeastSignificantBits())).append(' ').append(bits(amount))
                .append(' ').append(operation);
            data.writeUuid(id);
            data.writeDouble(amount);
            data.writeByte(operation);
        }
        out.println(line);
        client.net.handleEntityProperties(read(new S20PacketEntityProperties(), data));
    }

    private void attack() {
        int kind = random.nextInt(3);
        swordKnockback = chance(0.5) ? 0 : 1 + random.nextInt(2);
        ItemStack weapon = new ItemStack(Items.diamond_sword);
        if (swordKnockback > 0) {
            weapon.addEnchantment(Enchantment.knockback, swordKnockback);
        }
        Entity target = kind == 0 ? new EntityZombie(client.world) : kind == 1 ? new EntityBoat(client.world)
            : new EntityOtherPlayerMP(client.world, new GameProfile(new UUID(3L, 4L), "target"));
        ItemStack held = client.player.inventory.mainInventory[client.player.inventory.currentItem];
        client.player.inventory.mainInventory[client.player.inventory.currentItem] = weapon;
        out.println("hit " + (kind == 0 ? 0 : 1) + " " + swordKnockback);
        client.player.attackTargetEntityWithCurrentItem(target);
        client.player.inventory.mainInventory[client.player.inventory.currentItem] = held;
    }

    /** A boat that stays where the trace says it is. */
    private static final class StillBoat extends EntityBoat {
        StillBoat(net.minecraft.world.World world) {
            super(world);
        }

        @Override
        public void onUpdate() {
        }
    }

    private final List<Entity> boats = new ArrayList<Entity>();

    /** Destroyed by S13, but in the chunks until the end of the next tick. */
    private final List<Entity> sinking = new ArrayList<Entity>();

    private int nextBoat = 1000000; /* entities are equal when their ids are */

    private void boats() {
        sink();
        int count = random.nextInt(4);
        for (int i = 0; i < count; i++) {
            double x = client.player.posX + near(3.0), y = client.player.posY + near(1.5), z = client.player.posZ + near(3.0);
            if (!client.world.getChunkFromBlockCoords(new BlockPos(x, 0, z)).isLoaded()) {
                continue;
            }
            EntityBoat boat = new StillBoat(client.world);
            boat.setPosition(x, y, z);
            client.world.addEntityToWorld(nextBoat++, boat);
            boats.add(boat);
        }
        recordBoats();
    }

    private void sink() {
        for (Entity boat : boats) {
            client.world.removeEntityFromWorld(boat.getEntityId());
        }
        sinking.addAll(boats);
        boats.clear();
    }

    private void recordBoats() {
        StringBuilder line = new StringBuilder("E " + (sinking.size() + boats.size()));
        for (List<Entity> list : java.util.Arrays.asList(sinking, boats)) {
            for (Entity boat : list) {
                AxisAlignedBB b = boat.getEntityBoundingBox();
                line.append(' ').append(bits(b.minX)).append(' ').append(bits(b.minY)).append(' ').append(bits(b.minZ))
                    .append(' ').append(bits(b.maxX)).append(' ').append(bits(b.maxY)).append(' ').append(bits(b.maxZ));
            }
        }
        out.println(line);
    }

    private float yaw, pitch;

    private void run() throws Exception {
        buildWorld();
        double x = baseX + near(6.0), y = baseY + random.nextDouble() * 4.0, z = baseZ + near(6.0);
        if (chance(0.5)) {
            y = baseY + random.nextInt(3);
        }
        client.join(x, y, z);
        out.println("J " + bits(x) + " " + bits(y) + " " + bits(z));
        yaw = (float) near(180.0);
        boolean lively = chance(0.75);
        double events = chance(0.4) ? 0.0 : 0.02 + random.nextDouble() * 0.1;
        double turn = chance(0.3) ? 0.0 : random.nextDouble() * 25.0;
        int keys = 0;
        boolean using = false;
        for (int tick = 0; tick < (marathon ? 700 : ticks); tick++) {
            for (int i = 0; i < 7; i++) {
                double flip = i == 4 ? 0.25 : i == 0 ? 0.12 : i == 5 ? 0.06 : 0.08;
                if (chance(flip)) {
                    keys ^= 1 << i;
                }
            }
            if (lively && chance(0.5)) {
                keys = keys & ~2 | 1;
            }
            if (chance(0.03)) {
                using = !using;
            }
            if (chance(0.7)) {
                yaw += (float) (random.nextGaussian() * turn);
                pitch = Math.max(-90.0F, Math.min(90.0F, pitch + (float) (random.nextGaussian() * turn * 0.5)));
            }
            if (marathon) {
                keys = 65;
                using = false;
                yaw += 6.0F;
            }
            if (chance(events)) {
                event();
            }
            client.keys(keys);
            client.player.rotationYaw = yaw;
            client.player.rotationPitch = pitch;
            client.player.inventory.mainInventory[client.player.inventory.currentItem] = sword;
            if (using) {
                client.player.setItemInUse(sword, 72000);
            } else {
                client.player.clearItemInUse();
            }
            out.println("I " + keys + " " + bits(yaw) + " " + bits(pitch) + " " + (using ? 1 : 0));
            client.tick();
            record();
            if (!sinking.isEmpty()) {
                sinking.clear();
                recordBoats();
            }
        }
        List<Integer> changed = new ArrayList<Integer>();
        for (int bx = baseX - 3; bx <= baseX + 3; bx++) {
            for (int bz = baseZ - 3; bz <= baseZ + 3; bz++) {
                changed.add(client.getRaw(bx, baseY - 1, bz));
            }
        }
        StringBuilder line = new StringBuilder("G " + (baseX - 3) + " " + (baseY - 1) + " " + (baseZ - 3));
        for (int state : changed) {
            line.append(' ').append(state);
        }
        out.println(line);
    }

    private static final java.lang.reflect.Field IN_WEB;

    static {
        try {
            IN_WEB = Client188.field(Entity.class, "isInWeb");
        } catch (Exception e) {
            throw new ExceptionInInitializerError(e);
        }
    }

    private void record() throws Exception {
        net.minecraft.client.entity.EntityPlayerSP p = client.player;
        int flags = (p.onGround ? 1 : 0) | (p.isSprinting() ? 2 : 0) | (p.isSneaking() ? 4 : 0)
            | (p.capabilities.isFlying ? 8 : 0) | (p.isCollidedHorizontally ? 16 : 0)
            | (p.isCollidedVertically ? 32 : 0) | (p.isInWater() ? 64 : 0) | (IN_WEB.getBoolean(p) ? 128 : 0);
        AxisAlignedBB b = p.getEntityBoundingBox();
        out.println("S " + bits(p.posX) + " " + bits(p.posY) + " " + bits(p.posZ) + " " + bits(p.motionX) + " "
            + bits(p.motionY) + " " + bits(p.motionZ) + " " + bits(p.rotationYaw) + " " + bits(p.rotationPitch) + " "
            + bits(p.fallDistance) + " " + flags + " " + bits(b.minX) + " " + bits(b.minY) + " " + bits(b.minZ) + " "
            + bits(b.maxX) + " " + bits(b.maxY) + " " + bits(b.maxZ));
        StringBuilder line = new StringBuilder("P");
        for (String packet : client.drain()) {
            line.append(' ').append(packet);
        }
        out.println(line);
    }

    public static void main(String[] args) throws Exception {
        long first = Long.parseLong(args[0]);
        int count = Integer.parseInt(args[1]);
        int ticks = Integer.parseInt(args[2]);
        PrintWriter out = new PrintWriter(new BufferedWriter(new OutputStreamWriter(STDOUT, "US-ASCII"), 1 << 16));
        new Client188();
        for (int state = 1; state < 4096; state++) {
            if (Client188.state(state) != null) {
                REGISTERED.add(state);
            }
        }
        out.println("mc188trace 1");
        for (long seed = first; seed < first + count; seed++) {
            new PhysicsOracle(seed, ticks, out).run();
        }
        out.println("end");
        out.flush();
    }
}
