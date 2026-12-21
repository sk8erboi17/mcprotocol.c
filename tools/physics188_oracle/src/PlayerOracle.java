import io.netty.buffer.Unpooled;
import java.io.PrintStream;
import java.util.Random;
import java.util.UUID;
import net.minecraft.client.entity.EntityPlayerSP;
import net.minecraft.client.network.NetHandlerPlayClient;
import net.minecraft.entity.Entity;
import net.minecraft.entity.SharedMonsterAttributes;
import net.minecraft.entity.ai.attributes.IAttribute;
import net.minecraft.item.Item;
import net.minecraft.item.ItemStack;
import net.minecraft.network.PacketBuffer;
import net.minecraft.potion.PotionEffect;
import net.minecraft.util.AxisAlignedBB;
import net.minecraft.util.BlockPos;
import net.minecraft.util.Session;

/**
 * Random sequences of the packets that change the local player, between ticks,
 * on the vanilla client's own handlers: joins, respawns, teleports, health,
 * effects, attributes, metadata, abilities, game modes.
 *
 * Usage: java PlayerOracle FIRST_SEED COUNT STEPS
 *
 * mc188player 1
 * case SEED UUID
 * p ID HEX               a packet, q ID HEX one with nothing after it
 * v SLOT ID              an item put in InventoryPlayer, -1 for none
 * t KEYS YAW PITCH       one tick (Client188.keys)
 * after each of the others:
 * o ID HEX               every packet the client sent
 * s ...                  the player, a ...  its attributes, f ...  its effects
 * .
 * end COUNT
 */
public final class PlayerOracle extends PlayerPackets {
    private static final PrintStream OUT = new PrintStream(new java.io.BufferedOutputStream(
        new java.io.FileOutputStream(java.io.FileDescriptor.out), 1 << 16), false);
    private final Game188 game;
    private final NetHandlerPlayClient net;

    private PlayerOracle(Game188 game, long seed) throws Exception {
        super(new Random(seed * 0x9E3779B97F4A7C15L)); /* the first draws of near seeds are equal */
        this.game = game;
        net = game.connect();
        game.keys(0);
        OUT.println("case " + seed + " " + OWN.toString().replace("-", ""));
    }

    @Override
    EntityPlayerSP player() {
        return game.mc.thePlayer;
    }

    @Override
    void send(int packet, PacketBuffer body, boolean compare) throws Exception {
        byte[] bytes = new byte[body.readableBytes()];
        body.readBytes(bytes);
        StringBuilder hex = new StringBuilder();
        for (byte b : bytes) {
            hex.append(String.format("%02x", b));
        }
        OUT.println((compare ? "p " : "q ") + Integer.toHexString(packet) + " " + (bytes.length == 0 ? "-" : hex));
        game.failure = null;
        game.receive(net, packet, bytes);
        if (game.failure != null && packet != 0x20) {
            throw new IllegalStateException("packet " + packet, game.failure);
        }
        if (compare) {
            print();
        }
    }

    private void item() throws Exception {
        int slot = chance(0.8) ? 36 + random.nextInt(4) : random.nextInt(36);
        int item = chance(0.8) ? 298 + random.nextInt(20) : pick(-1, 397, 276);
        OUT.println("v " + slot + " " + item);
        game.mc.thePlayer.inventory.setInventorySlotContents(slot,
            item < 0 ? null : new ItemStack(Item.getItemById(item)));
        print();
    }

    private int held;

    private void tick() throws Exception {
        EntityPlayerSP player = game.mc.thePlayer;
        if (chance(0.3)) {
            held = random.nextInt(128) & (chance(0.5) ? 127 : 1 | 64 | 16);
        }
        float yaw = player.rotationYaw;
        float pitch = player.rotationPitch;
        if (chance(0.3)) {
            yaw += (float) (random.nextGaussian() * 30.0);
            pitch = Math.max(-90.0F, Math.min(90.0F, pitch + (float) (random.nextGaussian() * 10.0)));
        }
        OUT.println("t " + held + " " + hex(yaw) + " " + hex(pitch));
        game.keys(held);
        player.rotationYaw = yaw;
        player.rotationPitch = pitch;
        game.mc.theWorld.updateEntities();
        game.mc.theWorld.tick();
        print();
    }

    @Override
    void other() throws Exception {
        item();
    }

    private void run(int steps) throws Exception {
        join(true);
        for (int i = 0; i < steps; i++) {
            int ticks = random.nextInt(4) * random.nextInt(3) + (chance(0.02) ? 30 : 0);
            for (int j = 0; j < ticks; j++) {
                tick();
            }
            packet();
        }
    }

    private static String hex(double value) {
        return Long.toHexString(Double.doubleToLongBits(value));
    }

    private static String hex(float value) {
        return Integer.toHexString(Float.floatToIntBits(value));
    }

    private static int bit(boolean value) {
        return value ? 1 : 0;
    }

    private static boolean flag(String name, Object target) throws Exception {
        return Client188.field(Entity.class, name).getBoolean(target);
    }

    private void print() throws Exception {
        for (String packet : game.drain()) {
            if (!packet.startsWith("15 ") && !packet.startsWith("17 ")) { /* the session's */
                OUT.println("o " + packet);
            }
        }
        EntityPlayerSP p = game.mc.thePlayer;
        AxisAlignedBB box = p.getEntityBoundingBox();
        OUT.println("s " + hex(p.posX) + " " + hex(p.posY) + " " + hex(p.posZ) + " " + hex(p.motionX)
            + " " + hex(p.motionY) + " " + hex(p.motionZ) + " " + hex(box.minX) + " " + hex(box.minY)
            + " " + hex(box.minZ) + " " + hex(box.maxX) + " " + hex(box.maxY) + " " + hex(box.maxZ)
            + " " + hex(p.rotationYaw) + " " + hex(p.rotationPitch) + " " + hex(p.fallDistance)
            + " " + bit(p.onGround) + bit(p.isCollidedHorizontally) + bit(p.isCollidedVertically)
            + bit(p.isSprinting()) + bit(p.movementInput.sneak) + bit(p.capabilities.isFlying)
            + bit(flag("inWater", p)) + bit(flag("isInWeb", p))
            + " " + p.getEntityId() + " " + game.mc.playerController.getCurrentGameType().getID()
            + " " + bit(p.isSpectator()) + bit(p.capabilities.disableDamage)
            + bit(p.capabilities.allowFlying) + bit(p.capabilities.isCreativeMode)
            + " " + hex(p.capabilities.getFlySpeed()) + " " + hex(p.capabilities.getWalkSpeed())
            + " " + hex(p.getHealth()) + " " + hex(p.getMaxHealth()) + " " + hex(p.getAbsorptionAmount())
            + " " + p.getFoodStats().getFoodLevel() + " " + hex(p.getFoodStats().getSaturationLevel())
            + " " + p.getTotalArmorValue() + " " + p.getAir()
            + " " + hex(p.experience) + " " + p.experienceLevel + " " + p.experienceTotal
            + " " + p.hurtTime + " " + p.hurtResistantTime + " " + p.deathTime
            + " " + (p.getDataWatcher().getWatchableObjectByte(0) & 255)
            + " " + (p.getDataWatcher().getWatchableObjectByte(10) & 255)
            + " " + p.getArrowCountInEntity() + " " + p.getScore()
            + " " + p.getDataWatcher().getWatchableObjectInt(7)
            + " " + bit(p.getDataWatcher().getWatchableObjectByte(8) > 0) + bit(p.hasReducedDebug())
            + " " + game.mc.getRenderViewEntity().getEntityId());
        IAttribute[] attributes = {SharedMonsterAttributes.maxHealth,
            SharedMonsterAttributes.knockbackResistance, SharedMonsterAttributes.movementSpeed,
            SharedMonsterAttributes.attackDamage};
        StringBuilder line = new StringBuilder("a");
        for (IAttribute attribute : attributes) {
            line.append(' ').append(hex(p.getEntityAttribute(attribute).getAttributeValue()));
        }
        OUT.println(line);
        line = new StringBuilder("f");
        for (Object value : p.getActivePotionEffects()) {
            PotionEffect effect = (PotionEffect) value;
            line.append(' ').append(effect.getPotionID()).append(',').append(effect.getAmplifier())
                .append(',').append(effect.getDuration()).append(',')
                .append(bit(effect.getIsShowParticles())).append(bit(effect.getIsPotionDurationMax()));
        }
        OUT.println(line);
        OUT.println(".");
    }

    public static void main(String[] args) throws Exception {
        long first = Long.parseLong(args[0]);
        int count = Integer.parseInt(args[1]);
        int steps = Integer.parseInt(args[2]);
        Game188 game = new Game188(new Session(Game188.NAME, OWN.toString(), "-", "legacy"));
        OUT.println("mc188player 1");
        for (int i = 0; i < count; i++) {
            new PlayerOracle(game, first + i).run(steps);
        }
        OUT.println("end " + count);
        OUT.flush();
        if (OUT.checkError()) {
            System.exit(1);
        }
        System.exit(0);
    }
}
