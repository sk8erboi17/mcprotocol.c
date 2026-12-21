import io.netty.buffer.Unpooled;
import java.util.Random;
import java.util.UUID;
import net.minecraft.client.entity.EntityPlayerSP;
import net.minecraft.item.Item;
import net.minecraft.item.ItemStack;
import net.minecraft.network.PacketBuffer;
import net.minecraft.util.BlockPos;

/** Random packets for the local player, and the terrain it stands in. */
abstract class PlayerPackets {
    static final UUID OWN = UUID.fromString("c0ffee00-1234-3abc-9def-00112233aabb");
    private static final int OTHER = 99;
    private static final String[] ATTRIBUTES = {
        "generic.maxHealth", "generic.movementSpeed", "generic.knockbackResistance",
        "generic.attackDamage", "Max Health", "MOVEMENT speed", "knockback resistance",
        "GENERIC.MAXHEALTH", "generic.followRange", "horse.jumpStrength", "x"
    };
    private static final UUID[] MODIFIERS = new UUID[12];
    /* air twice, stone, slabs, stairs, water, lava, web, ladder, fence, soul sand, ice */
    private static final int[] BLOCKS = {
        0, 0, 16, 704, 712, 848, 852, 144, 145, 160, 480, 1042, 1360, 1408, 1264
    };

    static {
        Random random = new Random(188L);
        MODIFIERS[0] = UUID.fromString("662A6B8D-DA3E-4C1C-8813-96EA6097278D"); /* sprinting */
        for (int i = 1; i < MODIFIERS.length; i++) {
            MODIFIERS[i] = new UUID(random.nextLong(), random.nextLong());
        }
    }

    final Random random;
    int id = 1;
    int dimension;

    PlayerPackets(Random random) {
        this.random = random;
    }

    /** With compare false another packet follows at once. */
    abstract void send(int packet, PacketBuffer body, boolean compare) throws Exception;

    abstract EntityPlayerSP player();

    /** Something of the oracle's own, now and then instead of a packet. */
    abstract void other() throws Exception;

    final void send(int packet, PacketBuffer body) throws Exception {
        send(packet, body, true);
    }

    static PacketBuffer buffer() {
        return new PacketBuffer(Unpooled.buffer());
    }

    boolean chance(double p) {
        return random.nextDouble() < p;
    }

    int pick(int... values) {
        return values[random.nextInt(values.length)];
    }

    float pick(float... values) {
        return values[random.nextInt(values.length)];
    }

    int target() {
        return chance(0.85) ? id : OTHER;
    }

    /**
     * loadWorld gives a player that exists already no new world: it stays in the
     * one it left, until a respawn. So a second join has one right behind it here,
     * as proxies send it.
     */
    void join(boolean first) throws Exception {
        id = 1 + random.nextInt(50);
        dimension = pick(0, 0, 0, -1, 1);
        PacketBuffer b = buffer();
        b.writeInt(id);
        b.writeByte(pick(0, 1, 2, 3, 8, 9, 7));
        b.writeByte(dimension);
        b.writeByte(random.nextInt(4));
        b.writeByte(20);
        b.writeString(chance(0.8) ? "default" : "flat");
        b.writeBoolean(random.nextBoolean());
        send(0x01, b, first);
        if (first) {
            chunks();
        } else {
            respawn();
        }
    }

    void respawn() throws Exception {
        boolean other = chance(0.5);
        if (other) {
            dimension = pick(0, -1, 1);
        }
        PacketBuffer b = buffer();
        b.writeInt(dimension);
        b.writeByte(random.nextInt(4));
        b.writeByte(pick(0, 1, 2, 3, 12));
        b.writeString("default");
        send(0x07, b);
        if (other || chance(0.2)) {
            chunks();
        }
    }

    /** The four chunks around the world's spawn, some of them missing. */
    void chunks() throws Exception {
        int floor = BLOCKS[2 + random.nextInt(BLOCKS.length - 2)];
        double density = random.nextDouble() * 0.5;
        for (int x = 0; x < 2; x++) {
            for (int z = 0; z < 2; z++) {
                if (chance(0.9)) {
                    chunk(x, z, floor, density);
                }
            }
        }
    }

    void chunk(int x, int z, int floor, double density) throws Exception {
        boolean sky = dimension == 0;
        PacketBuffer data = buffer();
        for (int y = 48; y < 80; y++) {
            for (int i = 0; i < 256; i++) {
                int state = y < 60 ? 16 : y == 60 ? floor : 0;
                if (y > 60 && chance(density)) {
                    state = pick(BLOCKS);
                }
                data.writeByte(state & 255);
                data.writeByte(state >> 8);
            }
        }
        data.writeBytes(new byte[2 * 2048 * (sky ? 2 : 1)]);
        data.writeBytes(new byte[256]);
        PacketBuffer b = buffer();
        b.writeInt(x);
        b.writeInt(z);
        b.writeBoolean(true);
        b.writeShort(3 << 3);
        b.writeVarIntToBuffer(data.readableBytes());
        b.writeBytes(data);
        send(0x21, b);
    }

    void unload() throws Exception {
        PacketBuffer b = buffer();
        b.writeInt(random.nextInt(2));
        b.writeInt(random.nextInt(2));
        b.writeBoolean(true);
        b.writeShort(0);
        b.writeVarIntToBuffer(0);
        send(0x21, b);
    }

    void teleport() throws Exception {
        int flags = chance(0.7) ? 0 : random.nextInt(32);
        PacketBuffer b = buffer();
        for (int i = 0; i < 3; i++) {
            boolean relative = (flags >> i & 1) != 0;
            double value = random.nextDouble() * (i == 1 ? 20.0 : 32.0);
            b.writeDouble(relative ? random.nextGaussian() : i == 1 ? 60.0 + value : value);
        }
        b.writeFloat((float) (random.nextGaussian() * 400.0));
        b.writeFloat((float) (random.nextGaussian() * 60.0));
        b.writeByte(flags);
        send(0x08, b);
    }

    void effect() throws Exception {
        PacketBuffer b = buffer();
        b.writeVarIntToBuffer(target());
        int effect = chance(0.4) ? pick(8, 15, 13, 3, 4) : 1 + random.nextInt(23);
        if (chance(0.75)) {
            b.writeByte(effect);
            b.writeByte(chance(0.85) ? random.nextInt(5) : random.nextInt(256));
            b.writeVarIntToBuffer(pick(0, 1, 5, 100, 600, 1200, 32767, -3));
            b.writeByte(random.nextInt(2));
            send(0x1D, b);
        } else {
            b.writeByte(effect);
            send(0x1E, b);
        }
    }

    void attributes() throws Exception {
        PacketBuffer b = buffer();
        b.writeVarIntToBuffer(target());
        int count = 1 + random.nextInt(4);
        b.writeInt(count);
        for (int i = 0; i < count; i++) {
            String name = chance(0.85) ? ATTRIBUTES[random.nextInt(8)]
                : ATTRIBUTES[random.nextInt(ATTRIBUTES.length)];
            b.writeString(name);
            b.writeDouble(pick(0.0F, -0.0F, 0.1F, 0.7F, 1.0F, 4.0F, 10.0F, 20.0F, 40.0F, 2000.0F, -5.0F)
                * (chance(0.5) ? 1.0 : random.nextDouble()));
            int modifiers = chance(0.4) ? 0 : 1 + random.nextInt(chance(0.1) ? 12 : 4);
            b.writeVarIntToBuffer(modifiers);
            int first = random.nextInt(MODIFIERS.length);
            for (int j = 0; j < modifiers; j++) {
                b.writeUuid(MODIFIERS[chance(0.97) ? (first + j) % MODIFIERS.length : first]);
                b.writeDouble(random.nextGaussian() * 0.5);
                b.writeByte(random.nextInt(3));
            }
        }
        send(0x20, b);
    }

    void metadata() throws Exception {
        PacketBuffer b = buffer();
        b.writeVarIntToBuffer(target());
        int count = random.nextInt(4);
        for (int i = 0; i < count; i++) {
            switch (random.nextInt(14)) {
            case 0: case 1:
                b.writeByte(0);
                b.writeByte(chance(0.5) ? pick(0, 8, 2, 1, 32) : random.nextInt(256));
                break;
            case 2:
                b.writeByte(1 << 5 | 1);
                b.writeShort(pick(300, 10, 0, -19, -19, -19, -20, -25));
                break;
            case 3:
                b.writeByte(4 << 5 | 2);
                b.writeString("a name");
                break;
            case 4:
                b.writeByte(pick(3, 4));
                b.writeByte(random.nextInt(2));
                break;
            case 5:
                b.writeByte(3 << 5 | 6);
                b.writeFloat(pick(0.0F, 1.0F, 5.5F, 20.0F, 30.0F, -1.0F));
                break;
            case 6:
                b.writeByte(2 << 5 | 7);
                b.writeInt(chance(0.3) ? 0 : random.nextInt());
                break;
            case 7:
                b.writeByte(8);
                b.writeByte(random.nextInt(2));
                break;
            case 8:
                b.writeByte(9);
                b.writeByte(random.nextInt(256));
                break;
            case 9:
                b.writeByte(10);
                b.writeByte(random.nextInt(128));
                break;
            case 10:
                b.writeByte(3 << 5 | 17);
                b.writeFloat(random.nextInt(20));
                break;
            case 11:
                b.writeByte(2 << 5 | 18);
                b.writeInt(random.nextInt(1000));
                break;
            case 12: /* an index the player lacks */
                b.writeByte(5 << 5 | 21);
                b.writeItemStackToBuffer(chance(0.5) ? null : new ItemStack(Item.getItemById(276)));
                break;
            default: /* and the two types it never has */
                b.writeByte(6 << 5 | 20);
                b.writeInt(1);
                b.writeInt(2);
                b.writeInt(3);
                b.writeByte(7 << 5 | 22);
                b.writeFloat(1.0F);
                b.writeFloat(2.0F);
                b.writeFloat(3.0F);
                break;
            }
        }
        b.writeByte(127);
        send(0x1C, b);
    }

    void health() throws Exception {
        PacketBuffer b = buffer();
        b.writeFloat(chance(0.85) ? random.nextInt(41) * 0.5F : pick(0.0F, -2.0F, 25.0F, 60.0F));
        b.writeVarIntToBuffer(chance(0.5) ? 20 : random.nextInt(25) - 2);
        b.writeFloat(random.nextFloat() * 5.0F);
        send(0x06, b);
    }

    void experience() throws Exception {
        PacketBuffer b = buffer();
        b.writeFloat(random.nextFloat());
        b.writeVarIntToBuffer(random.nextInt(60) - 1);
        b.writeVarIntToBuffer(random.nextInt());
        send(0x1F, b);
    }

    void abilities() throws Exception {
        PacketBuffer b = buffer();
        b.writeByte(chance(0.8) ? random.nextInt(16) : random.nextInt(256));
        b.writeFloat(pick(0.05F, 0.1F, 0.0F, 1.0F));
        b.writeFloat(pick(0.1F, 0.2F));
        send(0x39, b);
    }

    void status() throws Exception {
        PacketBuffer b = buffer();
        b.writeInt(target());
        b.writeByte(pick(2, 2, 2, 3, 9, 22, 23, 0, 6, 35, -1));
        send(0x1A, b);
    }

    void gameState() throws Exception {
        PacketBuffer b = buffer();
        int reason = pick(3, 3, 3, 3, 1, 2, 6, 7, 8, 9, 11, 255);
        b.writeByte(reason);
        b.writeFloat(reason == 3 && chance(0.7) ? random.nextInt(4)
            : pick(-0.6F, 0.5F, 1.4F, 2.6F, 3.49F, 3.5F, -1.0F, 1.0E10F, Float.NaN));
        send(0x2B, b);
    }

    void tabList() throws Exception {
        PacketBuffer b = buffer();
        int action = pick(0, 0, 1, 1, 1, 2, 3, 4);
        int count = random.nextInt(4);
        b.writeVarIntToBuffer(action);
        b.writeVarIntToBuffer(count);
        for (int i = 0; i < count; i++) {
            b.writeUuid(chance(0.6) ? OWN : MODIFIERS[random.nextInt(3)]);
            if (action == 0) {
                b.writeString(chance(0.5) ? "oracle" : "§a§b§cnine€");
                int properties = random.nextInt(2);
                b.writeVarIntToBuffer(properties);
                for (int j = 0; j < properties; j++) {
                    b.writeString("textures");
                    b.writeString("dmFsdWU=");
                    b.writeBoolean(j == 0);
                    if (j == 0) {
                        b.writeString("c2lnbg==");
                    }
                }
            }
            if (action < 2) {
                b.writeVarIntToBuffer(pick(3, 3, 0, 1, 2, -1, 9));
            }
            if (action == 0 || action == 2) {
                b.writeVarIntToBuffer(random.nextInt(500) - 20);
            }
            if (action == 0 || action == 3) {
                boolean named = random.nextBoolean();
                b.writeBoolean(named);
                if (named) {
                    b.writeString("{\"text\":\"x\"}");
                }
            }
        }
        send(0x38, b);
    }

    void velocity() throws Exception {
        PacketBuffer b = buffer();
        b.writeVarIntToBuffer(target());
        for (int i = 0; i < 3; i++) {
            b.writeShort((int) (random.nextGaussian() * 3000.0));
        }
        send(0x12, b);
    }

    void explosion() throws Exception {
        PacketBuffer b = buffer();
        b.writeFloat((float) player().posX);
        b.writeFloat((float) player().posY);
        b.writeFloat((float) player().posZ);
        b.writeFloat(3.0F);
        int blocks = random.nextInt(4);
        b.writeInt(blocks);
        for (int i = 0; i < blocks * 3; i++) {
            b.writeByte(random.nextInt(5) - 2);
        }
        for (int i = 0; i < 3; i++) {
            b.writeFloat((float) random.nextGaussian());
        }
        send(0x27, b);
    }

    /** Moves the border over the spawn, so that the player starts somewhere else. */
    void border() throws Exception {
        PacketBuffer b = buffer();
        if (chance(0.5)) {
            b.writeVarIntToBuffer(0);
            b.writeDouble(pick(5.0F, 14.0F, 40.0F, 6.0E7F));
        } else {
            b.writeVarIntToBuffer(2);
            b.writeDouble(pick(0.0F, 8.5F, 24.0F, 160.0F, -20.0F, 3.1E7F));
            b.writeDouble(pick(0.0F, 8.5F, 24.0F, 160.0F));
        }
        send(0x44, b);
    }

    void spawnOrDifficulty() throws Exception {
        PacketBuffer b = buffer();
        if (chance(0.5)) {
            b.writeBlockPos(new BlockPos(random.nextInt(32), 60 + random.nextInt(10), random.nextInt(32)));
            send(0x05, b);
        } else {
            b.writeByte(random.nextInt(4));
            send(0x41, b);
        }
    }

    void camera() throws Exception {
        PacketBuffer b = buffer();
        b.writeVarIntToBuffer(target());
        send(0x43, b);
    }

    /** One of all of them. */
    void packet() throws Exception {
        switch (random.nextInt(40)) {
        case 0: if (chance(0.2)) join(false); else respawn(); break;
        case 1: case 2: respawn(); break;
        case 3: case 4: case 5: case 6: teleport(); break;
        case 7: case 8: case 9: case 10: effect(); break;
        case 11: case 12: case 13: case 14: attributes(); break;
        case 15: case 16: case 17: case 18: metadata(); break;
        case 19: case 20: case 21: health(); break;
        case 22: experience(); break;
        case 23: case 24: abilities(); break;
        case 25: case 26: status(); break;
        case 27: case 28: gameState(); break;
        case 29: case 30: case 31: tabList(); break;
        case 32: case 33: velocity(); break;
        case 34: explosion(); break;
        case 35: border(); break;
        case 36: spawnOrDifficulty(); break;
        case 37: camera(); break;
        case 38: other(); break;
        default: if (chance(0.4)) unload(); else chunks(); break;
        }
    }
}
