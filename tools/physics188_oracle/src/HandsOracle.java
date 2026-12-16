import com.mojang.authlib.GameProfile;
import java.io.BufferedWriter;
import java.io.OutputStreamWriter;
import java.io.PrintWriter;
import java.lang.reflect.Field;
import java.util.ArrayList;
import java.util.List;
import java.util.Random;
import net.minecraft.potion.PotionEffect;
import net.minecraft.client.gui.inventory.GuiEditSign;
import net.minecraft.block.Block;
import net.minecraft.block.state.IBlockState;
import net.minecraft.client.Minecraft;
import net.minecraft.client.entity.EntityOtherPlayerMP;
import net.minecraft.client.gui.GuiGameOver;
import net.minecraft.client.gui.GuiScreen;
import net.minecraft.client.gui.inventory.GuiContainer;
import net.minecraft.client.multiplayer.PlayerControllerMP;
import net.minecraft.client.settings.KeyBinding;
import net.minecraft.enchantment.Enchantment;
import net.minecraft.entity.Entity;
import net.minecraft.entity.EntityAgeable;
import net.minecraft.entity.DataWatcher;
import net.minecraft.entity.EntityList;
import net.minecraft.entity.EntityLiving;
import net.minecraft.entity.EntityLivingBase;
import net.minecraft.entity.SharedMonsterAttributes;
import net.minecraft.entity.ai.attributes.AttributeModifier;
import net.minecraft.entity.ai.attributes.IAttributeInstance;
import net.minecraft.entity.item.EntityBoat;
import net.minecraft.entity.item.EntityFireworkRocket;
import net.minecraft.entity.item.EntityItemFrame;
import net.minecraft.entity.item.EntityMinecart;
import net.minecraft.entity.monster.EntityZombie;
import net.minecraft.entity.passive.EntityAnimal;
import net.minecraft.entity.passive.EntityHorse;
import net.minecraft.entity.passive.EntityPig;
import net.minecraft.entity.player.EntityPlayer;
import net.minecraft.init.Items;
import net.minecraft.item.Item;
import net.minecraft.item.ItemBucket;
import net.minecraft.item.ItemDoor;
import net.minecraft.item.ItemHangingEntity;
import net.minecraft.item.ItemHoe;
import net.minecraft.item.ItemMinecart;
import net.minecraft.item.ItemRecord;
import net.minecraft.item.ItemSeedFood;
import net.minecraft.item.ItemSeeds;
import net.minecraft.item.ItemSlab;
import net.minecraft.item.ItemSnow;
import net.minecraft.item.ItemStack;
import net.minecraft.item.ItemSword;
import net.minecraft.nbt.NBTTagCompound;
import net.minecraft.nbt.NBTTagList;
import net.minecraft.nbt.NBTTagString;
import net.minecraft.network.PacketBuffer;
import net.minecraft.network.play.server.S0CPacketSpawnPlayer;
import net.minecraft.network.play.server.S0FPacketSpawnMob;
import net.minecraft.network.play.server.S20PacketEntityProperties;
import net.minecraft.util.AxisAlignedBB;
import net.minecraft.util.BlockPos;
import net.minecraft.util.EnumFacing;
import net.minecraft.util.MovingObjectPosition.MovingObjectType;
import net.minecraft.util.MovingObjectPosition;
import net.minecraft.util.Rotations;
import net.minecraft.util.Vec3;
import net.minecraft.world.IWorldAccess;
import net.minecraft.world.chunk.storage.ExtendedBlockStorage;

/**
 * The hands of the vanilla 1.8.8 client: random ticks of the real
 * Minecraft.runTick (Input188) between random blocks.
 *
 *   HandsOracle FIRST_SEED COUNT TICKS [dig|use|touch|place]
 *
 * dig breaks blocks, use uses every item on every block, touch does it among
 * other entities, living ones too, and clicks, rides and leashes them. place is
 * use without what needs the light, the block entities, the dimension or the ray
 * of a bucket.
 *
 * The trace is InventoryOracle's with these records more; a float or a double
 * is written as the hex of its bits.
 *   J x y z                   the player's place
 *   L cx cz                   a loaded chunk
 *   d x y z state             a raw block
 *   B                         the bounds of a block type are shared (MC188_BOUNDS_SHARED)
 *   A yaw pitch               where the mouse turned the player before a packet
 *   u keys yaw pitch attack use attacks uses picks drops whole hotbar
 *     type x y z side hx hy hz entity        a tick, and its objectMouseOver
 *                             (type -1 for null)
 * Results:
 *   W x y z state             a block the client changed
 *   D progress stage x y z    curBlockDamageMP and the crack, stage -1 without
 *   U count                   the item in use, "-" without
 *   S x y z mx my mz flags food yaw pitch saturation health id:amplifier:duration...
 *                             the player: 1 on ground, 2 sprinting, 4 flying
 *   V ...                     what a renderer draws of the player: Mc188PlayerView in
 *                             its order, the item last
 *   Q kind                    the screen a click asked for: Mc188ScreenRequest
 *   X id...                   the other entities of the world
 *   E id x y z mx my mz yaw pitch hurt death dead vehicle rider leash
 *   M id {index:type:value}...    the metadata
 */
public final class HandsOracle extends InventoryOracle {
    private static final int SIZE = 16, FLOOR = 64;
    private static final List<Integer> STATES = new ArrayList<Integer>();
    private static final List<Integer> IDS = new ArrayList<Integer>();
    private static double[][] INITIAL;

    private static final Field RANDOM, NEXT_ID;
    private static final Random MATH;

    static {
        try {
            RANDOM = Client188.field(Entity.class, "rand");
            NEXT_ID = Client188.field(Entity.class, "nextEntityID");
            Math.random();
            MATH = (Random) Client188.field(Class.forName("java.lang.Math$RandomNumberGeneratorHolder"),
                "randomNumberGenerator").get(null);
        } catch (Exception e) {
            throw new ExceptionInInitializerError(e);
        }
    }

    private final int[] mirror = new int[SIZE * SIZE * SIZE];
    private final int[] crack = {-1, 0, 0, 0};
    private final String mode;
    private String breaking = "0 -1 0 0 0";
    private String using = "-";
    private String state = "";
    private boolean running; // a tick: what the world and the player became
    private BlockPos target;
    private EnumFacing targetSide = EnumFacing.UP;
    private Vec3 targetPoint;
    private int keys;

    private HandsOracle(long seed, PrintWriter out, String mode) throws Exception {
        super(seed, out);
        this.mode = mode;
    }

    @Override
    void reseed() throws Exception {
        super.reseed();
        MATH.setSeed(operation);
        Client188.MC.theWorld.rand.setSeed(operation);
        NEXT_ID.setInt(null, 0x40000000);
        for (Entity entity : Client188.MC.theWorld.loadedEntityList) {
            if (entity != player) {
                ((Random) RANDOM.get(entity)).setSeed(seedOf(entity));
            }
        }
    }

    private long seedOf(Entity entity) {
        return operation ^ (long) entity.getEntityId() * 0x9E3779B97F4A7C15L;
    }

    private static String bits(double value) {
        return Long.toHexString(Double.doubleToRawLongBits(value));
    }

    private static String bits(float value) {
        return Integer.toHexString(Float.floatToRawIntBits(value));
    }

    // ---- the world

    /** RenderGlobal.sendBlockBreakProgress, without the age of the crack. */
    private final class Cracks implements IWorldAccess {
        @Override
        public void sendBlockBreakProgress(int entity, BlockPos pos, int stage) {
            crack[0] = stage >= 0 && stage < 10 ? stage : -1;
            crack[1] = pos.getX();
            crack[2] = pos.getY();
            crack[3] = pos.getZ();
        }

        @Override
        public void markBlockForUpdate(BlockPos pos) {
        }

        @Override
        public void notifyLightSet(BlockPos pos) {
        }

        @Override
        public void markBlockRangeForRenderUpdate(int x1, int y1, int z1, int x2, int y2, int z2) {
        }

        @Override
        public void playSound(String name, double x, double y, double z, float volume, float pitch) {
        }

        @Override
        public void playSoundToNearExcept(EntityPlayer except, String name, double x, double y, double z,
            float volume, float pitch) {
        }

        @Override
        public void spawnParticle(int id, boolean far, double x, double y, double z, double dx, double dy, double dz,
            int... arguments) {
        }

        @Override
        public void onEntityAdded(Entity entity) {
        }

        @Override
        public void onEntityRemoved(Entity entity) {
        }

        @Override
        public void playRecord(String name, BlockPos pos) {
        }

        @Override
        public void broadcastSound(int id, BlockPos pos, int data) {
        }

        @Override
        public void playAuxSFX(EntityPlayer player, int id, BlockPos pos, int data) {
        }
    }

    private static int index(int x, int y, int z) {
        return (y - FLOOR + 4) * SIZE * SIZE + z * SIZE + x;
    }

    private void set(int x, int y, int z, int raw) throws Exception {
        if (x < 0 || x >= SIZE || z < 0 || z >= SIZE || y < FLOOR - 4 || y >= FLOOR - 4 + SIZE
            || Block.BLOCK_STATE_IDS.getByValue(raw) == null) {
            return;
        }
        int old = mirror[index(x, y, z)];
        if (old != raw && lit) {
            PacketBuffer body = buffer();
            body.writeBlockPos(new BlockPos(x, y, z));
            body.writeVarIntToBuffer(raw);
            mirror[index(x, y, z)] = raw;
            out.println("W " + x + " " + y + " " + z + " " + raw);
            packet(0x23, body);
        } else if (old != raw) {
            if (old >> 4 == raw >> 4 && client.world.getTileEntity(new BlockPos(x, y, z)) != null) {
                return; // it would keep what its block entity holds
            }
            client.world.getChunkFromChunkCoords(0, 0).getTileEntityMap().remove(new BlockPos(x, y, z));
            mirror[index(x, y, z)] = raw;
            client.setRaw(x, y, z, raw);
            out.println("d " + x + " " + y + " " + z + " " + raw);
        }
    }

    private int randomState() {
        if (chance(0.5)) {
            return pick(STATES);
        }
        int id = pick(IDS);
        int raw;
        do {
            raw = id << 4 | random.nextInt(16);
        } while (Block.BLOCK_STATE_IDS.getByValue(raw) == null);
        return raw;
    }

    private void build() throws Exception {
        for (int cx = -1; cx <= 1; cx++) {
            for (int cz = -1; cz <= 1; cz++) {
                client.world.doPreChunk(cx, cz, true);
                out.println("L " + cx + " " + cz);
            }
        }
        int ground = chance(0.6) ? 16 : randomState();
        double density = random.nextDouble() * 0.4;
        int water = chance(0.25) ? random.nextInt(4) : 0;
        int fluid = chance(0.9) ? 8 << 4 : 10 << 4;
        for (int y = FLOOR - 2; y < FLOOR + 6; y++) {
            for (int z = 2; z < 14; z++) {
                for (int x = 2; x < 14; x++) {
                    if (y < FLOOR) {
                        set(x, y, z, y < FLOOR - 1 ? 16 : ground);
                    } else if (chance(density)) {
                        set(x, y, z, randomState());
                    } else if (y < FLOOR + water) {
                        set(x, y, z, fluid + (chance(0.3) ? random.nextInt(16) : 0));
                    }
                }
            }
        }
    }

    // ---- results

    @Override
    void resultOfHands() throws Crash {
        if (!running) {
            return;
        }
        running = false;
        ExtendedBlockStorage[] sections = client.world.getChunkFromChunkCoords(0, 0).getBlockStorageArray();
        for (int y = FLOOR - 4; y < FLOOR - 4 + SIZE; y++) {
            for (int z = 0; z < SIZE; z++) {
                for (int x = 0; x < SIZE; x++) {
                    int raw = sections[y >> 4] == null ? 0
                        : sections[y >> 4].getData()[(y & 15) << 8 | z << 4 | x];
                    if (raw != mirror[index(x, y, z)]) {
                        mirror[index(x, y, z)] = raw;
                        out.println("W " + x + " " + y + " " + z + " " + raw);
                    }
                }
            }
        }
        float progress;
        try {
            progress = Client188.field(PlayerControllerMP.class, "curBlockDamageMP")
                .getFloat(Client188.MC.playerController);
        } catch (Exception e) {
            throw new IllegalStateException(e);
        }
        String now = bits(progress) + " " + crack[0] + " " + (crack[0] < 0 ? "0 0 0"
            : crack[1] + " " + crack[2] + " " + crack[3]);
        if (!now.equals(breaking)) {
            breaking = now;
            out.println("D " + now);
        }
        now = player.isUsingItem() ? "" + player.getItemInUseCount() : "-";
        if (!now.equals(using)) {
            using = now;
            out.println("U " + now);
        }
        now = bits(player.posX) + " " + bits(player.posY) + " " + bits(player.posZ) + " " + bits(player.motionX) + " "
            + bits(player.motionY) + " " + bits(player.motionZ) + " " + ((player.onGround ? 1 : 0)
            | (player.isSprinting() ? 2 : 0) | (player.capabilities.isFlying ? 4 : 0)) + " "
            + player.getFoodStats().getFoodLevel() + " " + bits(player.rotationYaw) + " " + bits(player.rotationPitch) + " "
            + bits(player.getFoodStats().getSaturationLevel()) + " " + bits(player.getHealth());
        for (PotionEffect effect : player.getActivePotionEffects()) {
            now += " " + effect.getPotionID() + ":" + effect.getAmplifier() + ":" + effect.getDuration();
        }
        if (!now.equals(state)) {
            state = now;
            out.println("S " + now);
        }
        try {
            now = view();
        } catch (Exception e) {
            throw new IllegalStateException(e);
        }
        if (!now.equals(figure)) {
            figure = now;
            out.println("V " + now);
        }
        GuiScreen screen = Client188.MC.currentScreen;
        int wanted = screen instanceof Client188.OtherScreen ? ((Client188.OtherScreen) screen).kind : 0;
        if (wanted % Client188.OtherScreen.CHAT != 0 && wanted < Client188.OtherScreen.CHAT) {
            out.println("Q " + wanted);
        }
        describe();
    }

    private String figure = "";

    private String view() throws Exception {
        float[] floats = {player.swingProgress, player.prevSwingProgress, player.renderYawOffset, player.prevRenderYawOffset,
            player.rotationYawHead, player.prevRotationYawHead, player.limbSwing, player.limbSwingAmount,
            player.prevLimbSwingAmount, player.distanceWalkedModified, player.prevDistanceWalkedModified, player.cameraYaw,
            player.prevCameraYaw, player.cameraPitch, player.prevCameraPitch, player.renderArmYaw, player.prevRenderArmYaw,
            player.renderArmPitch, player.prevRenderArmPitch, player.timeInPortal, player.prevTimeInPortal};
        double[] doubles = {player.chasingPosX, player.chasingPosY, player.chasingPosZ, player.prevChasingPosX,
            player.prevChasingPosY, player.prevChasingPosZ};
        StringBuilder text = new StringBuilder();
        for (float value : floats) {
            text.append(bits(value)).append(' ');
        }
        for (double value : doubles) {
            text.append(bits(value)).append(' ');
        }
        return text.append(Input188.zoom()).append(' ').append(write(Input188.drawn())).toString();
    }

    private final java.util.Map<Integer, String> states = new java.util.HashMap<Integer, String>();
    private final java.util.Map<Integer, String> watched = new java.util.HashMap<Integer, String>();
    private String present = "X";

    /** What changed of the other entities. */
    private void describe() {
        StringBuilder all = new StringBuilder("X");
        for (Entity e : client.world.loadedEntityList) {
            if (e == player) {
                continue;
            }
            int id = e.getEntityId();
            all.append(' ').append(id);
            EntityLivingBase living = e instanceof EntityLivingBase ? (EntityLivingBase) e : null;
            String now = "E " + id + " " + bits(e.posX) + " " + bits(e.posY) + " " + bits(e.posZ) + " " + bits(e.motionX)
                + " " + bits(e.motionY) + " " + bits(e.motionZ) + " " + bits(e.rotationYaw) + " " + bits(e.rotationPitch)
                + " " + (living == null ? 0 : living.hurtTime) + " " + (living == null ? 0 : living.deathTime) + " "
                + (e.isDead ? 1 : 0) + " " + (e.ridingEntity == null ? -1 : e.ridingEntity.getEntityId()) + " "
                + (e.riddenByEntity == null ? -1 : e.riddenByEntity.getEntityId()) + " " + leash(e);
            if (!now.equals(states.put(id, now))) {
                out.println(now);
            }
            now = metadata(e);
            if (!now.equals(watched.put(id, now))) {
                out.println(now);
            }
        }
        if (!all.toString().equals(present)) {
            present = all.toString();
            out.println(present);
        }
    }

    private static int leash(Entity e) {
        Entity holder = e instanceof EntityLiving && ((EntityLiving) e).getLeashed() ? ((EntityLiving) e).getLeashedToEntity()
            : null;
        return holder == null ? -1 : holder.getEntityId();
    }

    private static String metadata(Entity e) {
        StringBuilder s = new StringBuilder("M ").append(e.getEntityId());
        DataWatcher.WatchableObject[] all = new DataWatcher.WatchableObject[32];
        for (DataWatcher.WatchableObject w : e.getDataWatcher().getAllWatched()) {
            all[w.getDataValueId()] = w;
        }
        for (DataWatcher.WatchableObject w : all) {
            if (w == null) {
                continue;
            }
            s.append(' ').append(w.getDataValueId()).append(':').append(w.getObjectType()).append(':');
            Object o = w.getObject();
            if (o instanceof Float) {
                s.append(bits((Float) o));
            } else if (o instanceof Number) {
                s.append(((Number) o).intValue());
            } else if (o instanceof ItemStack) {
                ItemStack stack = (ItemStack) o;
                s.append(Item.getIdFromItem(stack.getItem())).append(',').append(stack.stackSize).append(',')
                    .append(stack.getMetadata());
            } else if (o instanceof Rotations) {
                Rotations r = (Rotations) o;
                s.append(bits(r.getX())).append(',').append(bits(r.getY())).append(',').append(bits(r.getZ()));
            } else if (o == null) {
                s.append("-1");
            } else {
                s.append(o instanceof String ? o : "?");
            }
        }
        return s.toString();
    }

    // ---- operations

    /** S38: adds a player to the tab list. */
    private void list(java.util.UUID uuid, String name, int type) throws Exception {
        PacketBuffer body = buffer();
        body.writeVarIntToBuffer(0);
        body.writeVarIntToBuffer(1);
        body.writeUuid(uuid);
        body.writeString(name);
        body.writeVarIntToBuffer(0);
        body.writeVarIntToBuffer(type);
        body.writeVarIntToBuffer(20);
        body.writeBoolean(false);
        packet(0x38, body);
    }

    private void mode(int type) throws Exception {
        PacketBuffer body = buffer();
        body.writeVarIntToBuffer(1);
        body.writeVarIntToBuffer(1);
        body.writeUuid(player.getUniqueID());
        body.writeVarIntToBuffer(type);
        packet(0x38, body);
        gameMode(type);
    }

    private void effect(int id, int amplifier) throws Exception {
        effect(Client188.PLAYER_ID, id, amplifier);
    }

    private void effect(int entity, int id, int amplifier) throws Exception {
        PacketBuffer body = buffer();
        body.writeVarIntToBuffer(entity);
        body.writeByte(id);
        if (amplifier == Integer.MIN_VALUE) {
            packet(0x1E, body);
            return;
        }
        body.writeByte(amplifier);
        body.writeVarIntToBuffer(1000);
        body.writeByte(0);
        packet(0x1D, body);
    }

    private void health(float health, int food) throws Exception {
        PacketBuffer body = buffer();
        body.writeFloat(health);
        body.writeVarIntToBuffer(food);
        body.writeFloat(5.0F);
        packet(6, body);
        if (health > 0.0F && Client188.MC.currentScreen instanceof GuiGameOver) {
            Client188.MC.displayGuiScreen(null);
        }
    }

    /** S19PacketEntityStatus for the player */
    private void status(int status) throws Exception {
        PacketBuffer body = buffer();
        body.writeInt(Client188.PLAYER_ID);
        body.writeByte(status);
        out.println("A " + bits(player.rotationYaw) + " " + bits(player.rotationPitch)); // a death looks at it
        packet(0x1A, body);
    }

    private void teleport(double x, double y, double z) throws Exception {
        PacketBuffer body = buffer();
        body.writeDouble(x).writeDouble(y).writeDouble(z);
        body.writeFloat(0.0F).writeFloat(0.0F);
        body.writeByte(0);
        packet(8, body);
    }

    private void food(int level) throws Exception {
        health(player.getHealth() > 0.0F ? player.getHealth() : 20.0F, level);
    }

    private NBTTagList blockNames() {
        NBTTagList list = new NBTTagList();
        for (int i = random.nextInt(5); i > 0; i--) {
            Block block = Block.getBlockById(target != null && chance(0.4) ? client.getRaw(target.getX(),
                target.getY(), target.getZ()) >> 4 : pick(IDS));
            String name = Block.blockRegistry.getNameForObject(block).toString();
            String path = name.substring(10);
            String[] forms = {name, name, path, "MINECRAFT:" + path, "m:" + path, ":" + path, "other:" + path,
                "" + Block.getIdFromBlock(block), "+" + Block.getIdFromBlock(block), path + " ", "", "-", "9999999999",
                "250", "minecraft:" + path.toUpperCase(), "-1", path + ":" + path};
            list.appendTag(new NBTTagString(forms[random.nextInt(forms.length)]));
        }
        return list;
    }

    private ItemStack tool() {
        Item[] tools = {Items.wooden_pickaxe, Items.stone_pickaxe, Items.iron_pickaxe, Items.golden_pickaxe,
            Items.diamond_pickaxe, Items.wooden_axe, Items.iron_axe, Items.diamond_axe, Items.golden_axe,
            Items.wooden_shovel, Items.iron_shovel, Items.diamond_shovel, Items.golden_shovel, Items.stone_sword,
            Items.diamond_sword, Items.golden_sword, Items.shears, Items.iron_hoe, Items.bow, Items.fishing_rod};
        Item item = chance(0.85) ? tools[random.nextInt(tools.length)] : pick(ALL);
        ItemStack stack = new ItemStack(item, 1 + (chance(0.8) ? 0 : random.nextInt(item.getItemStackLimit())),
            item.getMaxDamage() > 0 ? chance(0.4) ? item.getMaxDamage() - random.nextInt(4)
                : random.nextInt(item.getMaxDamage() + 1) : 0);
        if (chance(0.5)) {
            int[] ids = {32, 32, 34, 33, 19, 16, 51};
            for (int i = 1 + random.nextInt(3); i > 0; i--) {
                stack.addEnchantment(Enchantment.getEnchantmentById(ids[random.nextInt(ids.length)]),
                    chance(0.95) ? 1 + random.nextInt(5) : random.nextInt(120) - 10);
            }
        }
        if (chance(0.05)) {
            stack.setTagInfo("Unbreakable", new net.minecraft.nbt.NBTTagByte((byte) 1));
        }
        if (chance(0.5)) {
            stack.setTagInfo("CanDestroy", blockNames());
        }
        if (chance(0.5)) {
            stack.setTagInfo("CanPlaceOn", blockNames());
        }
        return stack;
    }

    private ItemStack armor() {
        Item[] armor = {Items.diamond_helmet, Items.iron_boots, Items.golden_chestplate};
        ItemStack stack = new ItemStack(armor[random.nextInt(armor.length)]);
        int[] ids = {6, 8, 5, 0};
        for (int i = random.nextInt(3); i > 0; i--) {
            stack.addEnchantment(Enchantment.getEnchantmentById(ids[random.nextInt(ids.length)]), random.nextInt(4));
        }
        return stack;
    }

    private void newTarget() {
        int reach = chance(0.8) ? 2 : 5;
        int x = Math.max(0, Math.min(15, (int) Math.floor(player.posX) + random.nextInt(2 * reach + 1) - reach));
        int z = Math.max(0, Math.min(15, (int) Math.floor(player.posZ) + random.nextInt(2 * reach + 1) - reach));
        int y = Math.max(FLOOR - 3, Math.min(FLOOR + 8, (int) Math.floor(player.posY) + random.nextInt(5) - 1));
        target = new BlockPos(x, y, z);
        targetSide = EnumFacing.getFront(random.nextInt(6));
        double[] in = new double[3];
        for (int i = 0; i < 3; i++) {
            in[i] = chance(0.1) ? random.nextInt(2) : chance(0.1) ? 0.5 : random.nextDouble();
        }
        targetPoint = new Vec3(x + in[0], y + in[1], z + in[2]);
    }

    /** Turns the player to the target. */
    private void look() {
        double dx = targetPoint.xCoord - player.posX;
        double dy = targetPoint.yCoord - player.posY - player.getEyeHeight();
        double dz = targetPoint.zCoord - player.posZ;
        player.rotationYaw = (float) (Math.atan2(dz, dx) * 180.0 / Math.PI) - 90.0F;
        player.rotationPitch = (float) -(Math.atan2(dy, Math.sqrt(dx * dx + dz * dz)) * 180.0 / Math.PI);
    }

    private static int presses(int button, List<Integer> events) {
        int count = 0;
        for (int event : events) {
            count += event == button ? 1 : 0;
        }
        return count;
    }

    /** One tick. A press is a button that goes down, and it may stay down. */
    private void tick(int[] presses, boolean attack, boolean use, int hotbar, boolean whole) throws Exception {
        reseed();
        Minecraft mc = Client188.MC;
        boolean open = mc.currentScreen == null;
        int[] buttons = {Input188.ATTACK, Input188.USE, Input188.PICK, Input188.DROP};
        KeyBinding[] binds = {mc.gameSettings.keyBindAttack, mc.gameSettings.keyBindUseItem};
        boolean[] held = {attack, use};
        for (int i = 0; i < 4 && open; i++) {
            boolean down = i < 2 && binds[i].isKeyDown();
            if (down && (presses[i] > 0 || !held[i])) {
                Input188.event(buttons[i], false);
            }
            if (i < 2 && !down && held[i] && presses[i] == 0) {
                held[i] = false; // a button that is down without having been pressed
            }
            for (int n = 0; n < presses[i]; n++) {
                Input188.event(buttons[i], true);
                if (n + 1 < presses[i] || i >= 2 || !held[i]) {
                    Input188.event(buttons[i], false);
                }
            }
        }
        if (hotbar >= 0 && open) {
            Input188.event(Input188.HOTBAR + hotbar, true);
            Input188.event(Input188.HOTBAR + hotbar, false);
        }
        Input188.ctrl(whole);
        client.keys(open ? keys : 0);
        float yaw = player.rotationYaw, pitch = player.rotationPitch;
        try {
            Input188.tick();
        } catch (RuntimeException e) {
            throw new Crash(e);
        }
        Input188.ctrl(false);
        MovingObjectPosition hit = mc.objectMouseOver;
        // a screen that opens releases the keys before the player moves
        StringBuilder line = new StringBuilder("u ").append(open && mc.currentScreen == null ? keys : 0).append(' ').append(bits(yaw)).append(' ')
            .append(bits(pitch));
        line.append(open && held[0] ? " 1" : " 0").append(open && held[1] ? " 1" : " 0");
        for (int i = 0; i < 4; i++) {
            line.append(' ').append(open ? presses[i] : 0);
        }
        line.append(whole ? " 1 " : " 0 ").append(open ? hotbar : -1);
        if (hit == null) {
            line.append(" -1 0 0 0 0 0 0 0 0");
        } else {
            BlockPos pos = hit.getBlockPos() == null ? BlockPos.ORIGIN : hit.getBlockPos();
            line.append(' ').append(hit.typeOfHit == MovingObjectType.MISS ? 0
                : hit.typeOfHit == MovingObjectType.BLOCK ? 1 : 2);
            line.append(' ').append(pos.getX()).append(' ').append(pos.getY()).append(' ').append(pos.getZ());
            line.append(' ').append(hit.sideHit == null ? -1 : hit.sideHit.getIndex());
            line.append(' ').append(bits(hit.hitVec.xCoord)).append(' ').append(bits(hit.hitVec.yCoord)).append(' ')
                .append(bits(hit.hitVec.zCoord));
            line.append(' ').append(hit.entityHit == null ? -1 : hit.entityHit.getEntityId());
        }
        out.println(line);
        running = true;
        result();
        if (mc.currentScreen instanceof Client188.OtherScreen
            && ((Client188.OtherScreen) mc.currentScreen).kind < Client188.OtherScreen.CHAT) {
            mc.displayGuiScreen(null);
        }
    }

    private void start() throws Exception {
        Input188.reset();
        Client188.bounds(INITIAL);
        out.println("B");
        begin();
        list(player.getUniqueID(), "oracle", 0);
        if (!mode.equals("dig") && !mode.equals("place") && chance(0.2)) {
            respawn(chance(0.6) ? -1 : 1);
            client.world = Client188.MC.theWorld;
        }
        client.world.addWorldAccess(new Cracks());
        build();
        lit = !mode.equals("dig") && !mode.equals("place") && chance(0.15);
        if (lit) {
            light(true);
            if (chance(0.5)) {
                light(false); // it starts the light checks of the chunk over
            }
        }
        teleport(8.5, FLOOR, 8.5);
        double x = 4.5 + random.nextInt(8) + (chance(0.5) ? 0.0 : random.nextDouble() - 0.5);
        double z = 4.5 + random.nextInt(8) + (chance(0.5) ? 0.0 : random.nextDouble() - 0.5);
        double y = FLOOR + (chance(0.8) ? 0.0 : random.nextDouble() * 4.0);
        for (int dy = 0; dy < 2 && chance(0.95); dy++) { // seldom inside a block
            for (int dx = -1; dx <= 1; dx++) {
                for (int dz = -1; dz <= 1; dz++) {
                    int bx = (int) Math.floor(x + dx * 0.3), bz = (int) Math.floor(z + dz * 0.3);
                    if (mirror[index(bx, (int) y + dy, bz)] >> 5 != 4 && mirror[index(bx, (int) y + dy, bz)] >> 5 != 5) {
                        set(bx, (int) y + dy, bz, 0);
                    }
                }
            }
        }
        player.setPosition(x, y, z);
        player.motionX = player.motionY = player.motionZ = 0.0;
        player.onGround = false;
        player.rotationYawHead = player.rotationYaw; // Math.random until the first tick, and the aim uses it
        client.world.getChunkFromBlockCoords(new BlockPos(x, y, z)).addEntity(player); // it joined before the chunks
        out.println("J " + bits(x) + " " + bits(y) + " " + bits(z));
        if (chance(0.35)) {
            mode(random.nextInt(4));
        }
    }

    // ---- digging

    private void dig(int ticks) throws Exception {
        for (int i = 0; i < 9; i++) {
            if (chance(0.7)) {
                give(i, tool());
            }
        }
        for (int i = 36; i < 40; i++) {
            if (chance(0.3)) {
                give(i, armor());
            }
        }
        boolean quick = chance(0.5);
        if (quick) {
            effect(3, random.nextInt(60));
        }
        food(chance(0.3) ? 20 : random.nextInt(21));
        newTarget();
        boolean attack = false;
        boolean aim = chance(0.6);
        double busy = random.nextDouble() * 0.3;
        for (int i = 0; i < ticks; i++) {
            if (chance(0.08)) {
                newTarget();
            }
            if (chance(0.02)) {
                aim = !aim;
            }
            if (chance(0.03)) {
                effect(chance(0.5) ? 3 : 4, chance(0.25) ? Integer.MIN_VALUE : random.nextInt(6) - 1);
            }
            if (chance(0.01)) {
                mode(random.nextInt(4));
            }
            if (chance(0.02)) {
                give(random.nextInt(9), chance(0.2) ? null : tool());
            }
            if (chance(0.02)) {
                food(random.nextInt(21));
            }
            if (chance(0.002)) {
                health(chance(0.5) ? 0.0F : 1.0F, 10);
            }
            if (chance(0.03)) {
                keys = chance(0.5) ? 0 : random.nextInt(128);
            }
            if (chance(0.03)) {
                set(target.getX(), target.getY(), target.getZ(), randomState());
            }
            if (chance(0.01) && player.getHealth() > 0.0F) {
                if (client.MC.currentScreen == null) {
                    openInventory();
                } else if (client.MC.currentScreen instanceof GuiContainer) {
                    close();
                }
            }
            look();
            Input188.forced = aim ? null : chance(0.005) ? null : new MovingObjectPosition(MovingObjectType.BLOCK,
                targetPoint, targetSide, target);
            int[] presses = {chance(0.1) ? 1 + random.nextInt(2) : 0, 0, 0, chance(busy * 0.1) ? 1 + random.nextInt(3) : 0};
            if (!attack && chance(0.5)) {
                attack = true;
                presses[0] = 1;
            } else if (chance(0.06)) {
                attack = false;
            }
            tick(presses, attack, false, chance(busy * 0.3) ? random.nextInt(9) : -1, chance(0.3));
        }
    }

    // ---- using

    private static final int[] ACTIVE = {25, 26, 54, 58, 61, 62, 63, 64, 68, 69, 71, 77, 84, 85, 92, 93, 94, 96, 107, 113,
        116, 117, 118, 120, 122, 130, 137, 138, 140, 140, 143, 145, 146, 149, 150, 151, 154, 167, 178, 183, 184, 187,
        188, 193, 196, 46, 73, 74, 23, 158, 36};
    private static final int[] POWER = {55, 55, 55, 75, 76, 93, 94, 149, 150, 69, 77, 143, 70, 72, 147, 148, 28, 131, 151,
        178, 152, 1, 1, 92, 118, 120, 84, 54, 146, 137, 61, 23, 0};
    private static final int[] FLOORS = {16, 16, 32, 48, 49, 50, 12 << 4, 12 << 4 | 1, 60 << 4, 88 << 4, 110 << 4, 172 << 4,
        159 << 4, 85 << 4, 20 << 4, 95 << 4, 44 << 4, 44 << 4 | 8, 53 << 4, 53 << 4 | 4, 18 << 4, 78 << 4 | 6, 78 << 4 | 7,
        79 << 4, 174 << 4, 154 << 4, 139 << 4, 89 << 4, 81 << 4, 83 << 4, 9 << 4, 165 << 4, 138 << 4, 152 << 4, 0};
    private static final int[] SPACES = {0, 0, 0, 0, 31 << 4 | 1, 32 << 4, 78 << 4, 78 << 4 | 3, 9 << 4, 8 << 4 | 3, 51 << 4,
        106 << 4 | 1, 175 << 4 | 2, 175 << 4 | 10, 55 << 4, 59 << 4, 16};

    private static int pick(Random random, int[] list) {
        return list[random.nextInt(list.length)];
    }

    private int anyMeta(int id) {
        int raw;
        do {
            raw = id << 4 | random.nextInt(16);
        } while (Block.BLOCK_STATE_IDS.getByValue(raw) == null);
        return raw;
    }

    private void set(BlockPos pos, int raw) throws Exception {
        set(pos.getX(), pos.getY(), pos.getZ(), raw);
    }

    /** Mushrooms ask for the light, the others look along a ray of their own. */
    private boolean needsMore(Item item) {
        return !lit && (item == Item.getItemById(39) || item == Item.getItemById(40)) || mode.equals("place")
            && (item instanceof ItemBucket || item == Items.glass_bottle || item == Items.boat || item == Items.ender_eye
                || item == Item.getItemById(111));
    }

    private ItemStack thing() {
        Item[] used = {Items.wheat_seeds, Items.nether_wart, Items.carrot, Items.potato, Items.dye, Items.dye,
            Items.oak_door, Items.iron_door, Items.birch_door, Items.sign, Items.bed, Items.banner, Items.skull,
            Items.redstone, Items.repeater, Items.comparator, Items.reeds, Items.cake, Items.cauldron,
            Items.brewing_stand, Items.flower_pot, Items.string, Items.bucket, Items.water_bucket, Items.lava_bucket,
            Items.milk_bucket, Items.flint_and_steel, Items.fire_charge, Items.boat, Items.minecart, Items.tnt_minecart,
            Items.glass_bottle, Items.potionitem, Items.potionitem, Items.bow, Items.bow, Items.diamond_sword,
            Items.apple, Items.golden_apple, Items.fish, Items.mushroom_stew, Items.rabbit_stew, Items.bread, Items.egg,
            Items.snowball, Items.ender_pearl, Items.ender_eye, Items.experience_bottle, Items.fishing_rod, Items.map,
            Items.painting, Items.item_frame, Items.armor_stand, Items.lead, Items.name_tag, Items.saddle,
            Items.spawn_egg, Items.writable_book, Items.written_book, Items.iron_hoe, Items.golden_hoe,
            Items.record_13, Items.diamond_helmet, Items.leather_boots, Items.iron_chestplate, Items.shears,
            Items.carrot_on_a_stick, Items.firework_charge, Items.fireworks, Items.iron_horse_armor, Items.wheat,
            Items.sugar, Items.golden_carrot, Items.bone, Items.beef, Items.bowl, Items.coal};
        int[] blocks = {44, 126, 182, 78, 131, 54, 146, 106, 111, 69, 77, 50, 76, 65, 96, 175, 39, 6, 37, 81, 32, 31, 145, 171, 46, 170};
        Item item = lit && chance(0.3) ? Item.getItemById(39 + random.nextInt(2)) : chance(0.35) ? used[random.nextInt(used.length)] : chance(0.25)
            ? Item.getItemById(pick(random, blocks)) : chance(0.85) ? pick(ALL) : tool().getItem();
        if (needsMore(item)) {
            item = Items.comparator;
        }
        int damage = item.getMaxDamage() > 0 ? chance(0.4) ? item.getMaxDamage() - random.nextInt(3)
            : random.nextInt(item.getMaxDamage() + 1) : 0;
        if (item.getHasSubtypes()) {
            List<ItemStack> kinds = new ArrayList<ItemStack>();
            item.getSubItems(item, net.minecraft.creativetab.CreativeTabs.tabMisc, kinds);
            damage = kinds.isEmpty() ? random.nextInt(4) : pick(kinds).getMetadata();
        }
        if (item == Items.potionitem && chance(0.4)) {
            damage = random.nextInt(32768);
        } else if (chance(0.03)) {
            damage = random.nextInt(chance(0.8) ? 16 : 32768);
        }
        int max = item.getItemStackLimit();
        ItemStack stack = new ItemStack(item, chance(0.4) ? 1 : chance(0.1) ? max : 1 + random.nextInt(Math.min(4, max)), damage);
        if (chance(0.005)) {
            stack.stackSize = random.nextInt(3) - 2;
        }
        if (item == Items.name_tag ? chance(0.7) : chance(0.03)) {
            stack.setStackDisplayName(chance(0.9) ? "Bob" : "");
        }
        if (item == Items.bow ? chance(0.4) : item.getMaxDamage() > 0 && chance(0.2)) {
            int[] ids = {51, 34, 19, 20, 16};
            for (int i = 1 + random.nextInt(2); i > 0; i--) {
                stack.addEnchantment(Enchantment.getEnchantmentById(pick(random, ids)), 1 + random.nextInt(3));
            }
        }
        if (chance(0.35)) {
            stack.setTagInfo("CanPlaceOn", blockNames());
        }
        return stack;
    }

    /** Where the item is likely to do something. */
    private void prepare(ItemStack stack) throws Exception {
        newTarget();
        if (stack == null || chance(0.25)) {
            if (chance(0.6)) {
                activate(chance(0.9) ? pick(random, ACTIVE) : pick(IDS));
            }
            return;
        }
        Item item = stack.getItem();
        int id = Item.getIdFromItem(item);
        BlockPos up = target.up();
        if (chance(0.75)) { // clicked from where there is room
            targetSide = chance(0.6) ? EnumFacing.UP : targetSide;
            set(target, chance(0.7) ? pick(random, FLOORS) : randomState());
            set(target.offset(targetSide), pick(random, SPACES));
            if (chance(0.5)) {
                set(target.offset(targetSide).up(), pick(random, SPACES));
            }
        }
        BlockPos next = target.offset(targetSide);
        if (item instanceof ItemSeeds || item instanceof ItemSeedFood) {
            set(target, item == Items.nether_wart ? 88 << 4 : 60 << 4 | random.nextInt(8));
            set(up, chance(0.9) ? 0 : 59 << 4);
            targetSide = EnumFacing.UP;
        } else if (item == Items.dye && stack.getMetadata() == 15) {
            int[] plants = {6, 59, 141, 142, 104, 105, 31, 2, 39, 40, 83, 81, 127, 175, 175, 32, 37, 115, 106};
            set(target, anyMeta(pick(random, plants)));
            if (target.getY() > FLOOR - 4 && mirror[index(target.getX(), target.getY() - 1, target.getZ())] >> 4 != 175
                && chance(0.8)) {
                set(target.down(), 175 << 4 | random.nextInt(6));
            }
        } else if (item == Items.dye) {
            if (stack.getMetadata() != 3 && chance(0.8) && stack == player.inventory.getCurrentItem()) {
                give(player.inventory.currentItem, new ItemStack(item, stack.stackSize, 3));
            }
            set(target, 17 << 4 | (chance(0.8) ? 3 | random.nextInt(4) << 2 : random.nextInt(16)));
            targetSide = chance(0.9) ? EnumFacing.getHorizontal(random.nextInt(4)) : targetSide;
            set(target.offset(targetSide), chance(0.8) ? 0 : 16);
        } else if (item instanceof ItemDoor) {
            int door = Block.getIdFromBlock(Block.getBlockFromName(Item.itemRegistry.getNameForObject(item).toString()
                .replace("wooden", "oak")) == null ? Block.getBlockById(64)
                : Block.getBlockFromName(Item.itemRegistry.getNameForObject(item).toString()));
            for (EnumFacing side : EnumFacing.Plane.HORIZONTAL) {
                for (int dy = 1; dy < 3 && chance(0.5); dy++) {
                    set(target.offset(side).up(dy), chance(0.4) ? anyMeta(door) : chance(0.6) ? 16 : randomState());
                }
            }
        } else if (item instanceof ItemSlab) {
            int same = id << 4 | stack.getMetadata() & 7 | (chance(0.5) ? 8 : 0);
            if (chance(0.5)) {
                set(target, same);
                targetSide = chance(0.6) ? (same & 8) != 0 ? EnumFacing.DOWN : EnumFacing.UP : targetSide;
            } else {
                set(next, chance(0.8) ? same : same ^ 1);
            }
        } else if (item instanceof ItemSnow) {
            set(chance(0.6) ? target : next, 78 << 4 | random.nextInt(8));
        } else if (item instanceof ItemHoe) {
            set(target, pick(random, new int[] {32, 48, 49, 50, 60 << 4, 110 << 4}));
            set(up, chance(0.9) ? 0 : 31 << 4);
        } else if (item instanceof ItemMinecart) {
            set(target, anyMeta(pick(random, new int[] {27, 28, 66, 157, 1})));
        } else if (item == Items.ender_eye) {
            set(target, 120 << 4 | random.nextInt(8));
        } else if (item instanceof ItemRecord) {
            set(target, 84 << 4 | random.nextInt(2));
        } else if (item == Items.lead) {
            set(target, pick(random, new int[] {85, 113, 188, 139, 107}) << 4);
        } else if (item == Items.flint_and_steel || item == Items.fire_charge) {
            if (chance(0.4)) {
                set(target, 46 << 4);
            }
        } else if (item instanceof ItemBucket || item == Items.glass_bottle || id == 111 || item == Items.boat) {
            boolean bottom = chance(0.7);
            set(target, bottom ? (chance(0.8) ? 9 : pick(random, new int[] {8, 10, 11, 78, 111, 1})) << 4 : anyMeta(9));
            set(up, chance(0.85) ? 0 : pick(random, new int[] {111 << 4, 31 << 4 | 1, 16}));
            for (int i = random.nextInt(4); i > 0; i--) {
                BlockPos beside = target.add(random.nextInt(3) - 1, 0, random.nextInt(3) - 1);
                set(beside, 9 << 4);
                set(beside.up(), pick(random, new int[] {111 << 4, 0, 0, 78 << 4, 16}));
            }
        } else if (item == Items.reeds) {
            set(target, pick(random, new int[] {32, 48, 12 << 4, 83 << 4, 16}));
            set(target.offset(EnumFacing.getHorizontal(random.nextInt(4))), chance(0.8) ? 9 << 4 : 16);
            targetSide = EnumFacing.UP;
            set(up, 0);
        } else if (id == 54 || id == 146) {
            for (int i = random.nextInt(3); i > 0; i--) {
                EnumFacing side = EnumFacing.getHorizontal(random.nextInt(4));
                set(next.offset(side), (chance(0.9) ? id : 200 - id) << 4 | 2 + random.nextInt(4));
                if (chance(0.15)) {
                    set(next.offset(side, 2), id << 4 | 3);
                }
            }
        } else if (id == 131) {
            hooks();
        } else if (item == Items.skull || item == Items.sign || item == Items.banner || item instanceof ItemHangingEntity
            || id == 65 || id == 69 || id == 77 || id == 143 || id == 96 || id == 167 || id == 106 || id == 50) {
            targetSide = chance(0.7) ? EnumFacing.getHorizontal(random.nextInt(4)) : targetSide;
            set(target, chance(0.7) ? 16 : pick(random, FLOORS));
            set(target.offset(targetSide), chance(0.8) ? 0 : pick(random, SPACES));
            if (item instanceof ItemHangingEntity && chance(0.3)) {
                set(target, pick(random, new int[] {93, 94, 149, 150, 55, 107}) << 4);
            }
        } else if (id == 175 || (id == 6 || id == 31 || id == 37 || id == 38) && chance(0.5)) {
            set(target, pick(random, new int[] {32, 48, 49, 50, 60 << 4, 12 << 4}));
            targetSide = chance(0.9) ? EnumFacing.UP : targetSide;
            set(target.offset(targetSide), chance(0.8) ? 0 : 31 << 4 | 1);
            set(up.up(), chance(0.8) ? 0 : 16);
        } else if ((id == 6 || id == 31 || id == 32 || id >= 37 && id <= 40 || id == 81) && chance(0.4)) {
            activate(140);
        }
        if (id == 39 || id == 40) {
            set(target, pick(random, new int[] {110 << 4, 50, 48, 32, 16, 5 << 4, 20 << 4}));
        }
    }

    /** A block with something to do on a click, or with a block entity. */
    private void activate(int id) throws Exception {
        set(target, anyMeta(id));
        if (id == 64 || id == 71 || id == 193 || id == 196) {
            boolean top = chance(0.5);
            set(target, id << 4 | (top ? 8 | random.nextInt(2) : random.nextInt(8)));
            set(top ? target.down() : target.up(), chance(0.9) ? id << 4 | (top ? random.nextInt(8) : 8) : 16);
        }
        if (id == 149 || id == 150) {
            for (int dx = -2; dx <= 2; dx++) {
                for (int dz = -2; dz <= 2; dz++) {
                    if ((dx != 0 || dz != 0) && chance(0.6)) {
                        set(target.add(dx, 0, dz), anyMeta(pick(random, POWER)));
                        if (chance(0.3)) {
                            set(target.add(dx, chance(0.5) ? 1 : -1, dz), anyMeta(pick(random, POWER)));
                        }
                    }
                }
            }
        }
        if (mode.equals("place")) {
            return;
        }
        if (id == 140 && chance(0.6) || id == 144 || id == 137) {
            blockEntity(target);
        } else if (id == 149 || id == 150) {
            for (EnumFacing side : EnumFacing.Plane.HORIZONTAL) {
                for (int i = 1; i < 3; i++) {
                    BlockPos pos = target.offset(side, i);
                    if (client.world.getBlockState(pos).getBlock() == Block.getBlockById(137)) {
                        blockEntity(pos);
                    }
                }
            }
        }
    }

    /** S35 for a flower pot, a skull or a command block */
    private void blockEntity(BlockPos pos) throws Exception {
        int id = Block.getIdFromBlock(client.world.getBlockState(pos).getBlock());
        NBTTagCompound tag = new NBTTagCompound();
        if (id == 140) {
            Item item = chance(0.8) ? Item.getItemById(pick(random, new int[] {6, 31, 32, 37, 38, 39, 81})) : pick(ALL);
            if (chance(0.8)) {
                tag.setString("Item", chance(0.1) ? "" : Item.itemRegistry.getNameForObject(item).toString());
            } else {
                tag.setInteger("Item", Item.getIdFromItem(item));
            }
            tag.setInteger("Data", random.nextInt(4));
            if (chance(0.5)) { // it tells a comparator when it is planted
                tag.setString("Item", "");
                give(player.inventory.currentItem, new ItemStack(Item.getItemById(pick(random, new int[] {6, 32, 37, 38, 39, 81})), 1 + random.nextInt(3)));
                EnumFacing side = EnumFacing.getHorizontal(random.nextInt(4));
                BlockPos at = pos.offset(side);
                if (chance(0.3)) {
                    set(at, chance(0.5) ? 16 : random.nextInt(2400));
                    at = at.offset(side);
                }
                set(at, (149 + random.nextInt(2)) << 4 | random.nextInt(16));
                if (chance(0.6)) set(at.down(), chance(0.5) ? 0 : 16);
            }
        } else if (id == 144) {
            tag.setByte("SkullType", (byte) random.nextInt(3));
        } else if (id == 137) {
            tag.setInteger("SuccessCount", random.nextInt(20));
        } else {
            return;
        }
        if (chance(0.7)) { // as TileEntity.writeToNBT does; without them it thinks it is at 0 0 0
            tag.setInteger("x", pos.getX());
            tag.setInteger("y", pos.getY());
            tag.setInteger("z", pos.getZ());
        }
        PacketBuffer body = buffer();
        body.writeBlockPos(pos);
        body.writeByte(id == 140 ? 5 : id == 144 ? 4 : 2);
        body.writeNBTTagCompoundToBuffer(tag);
        packet(0x35, body);
    }

    /** A sign, mostly, and a comparator that hears of it */
    private BlockPos signPlace() throws Exception {
        BlockPos at = new BlockPos(2 + random.nextInt(SIZE - 4), FLOOR - 2 + random.nextInt(SIZE - 6), 2 + random.nextInt(SIZE - 4));
        if (chance(0.85)) {
            set(at, chance(0.5) ? 63 << 4 | random.nextInt(16) : 68 << 4 | 2 + random.nextInt(4));
            if (chance(0.5)) {
                EnumFacing side = EnumFacing.getHorizontal(random.nextInt(4));
                BlockPos beside = at.offset(side);
                if (chance(0.3)) {
                    set(beside, 16);
                    beside = beside.offset(side);
                }
                set(beside, (149 + random.nextInt(2)) << 4 | random.nextInt(16));
                set(beside.down(), chance(0.7) ? 0 : 16);
            }
        }
        return at;
    }

    /** The other end of a tripwire */
    private void hooks() throws Exception {
        targetSide = EnumFacing.getHorizontal(random.nextInt(4));
        set(target, 16);
        BlockPos at = target.offset(targetSide);
        set(at, 0);
        boolean hangs = chance(0.5);
        set(at.down(), hangs ? 0 : 16);
        int length = random.nextInt(9);
        for (int i = 0; i < length; i++) {
            at = at.offset(targetSide);
            set(at, chance(0.97) ? 132 << 4 | (chance(0.97) == hangs ? 2 : 0) | (chance(0.1) ? 1 : 0) | (chance(0.1) ? 8 : 0)
                : 0);
        }
        int meta = chance(0.9) ? targetSide.getOpposite().getHorizontalIndex() : random.nextInt(4);
        set(at.offset(targetSide), chance(0.95) ? 131 << 4 | meta | random.nextInt(4) << 2 : 16);
    }

    // ---- the light and the other entities


    /** Few cases: the client mends such a light as it ticks, slowly. */
    private boolean lit;

    private void light(boolean whole) throws Exception {
        byte[][] light = new byte[4][2048];
        for (int i = 0; i < 4; i++) {
            int level = random.nextInt(16);
            for (int j = 0; j < 2048; j++) {
                light[i][j] = (byte) (chance(0.8) ? level * 17 : random.nextInt(256));
            }
        }
        boolean sky = !client.world.provider.getHasNoSky();
        PacketBuffer body = buffer();
        body.writeInt(0).writeInt(0);
        body.writeBoolean(whole);
        body.writeShort(3 << 3);
        body.writeVarIntToBuffer(2 * (8192 + 2048 + (sky ? 2048 : 0)) + (whole ? 256 : 0));
        for (int y = 48; y < 80; y++) {
            for (int z = 0; z < 16; z++) {
                for (int x = 0; x < 16; x++) {
                    int raw = client.getRaw(x, y, z);
                    body.writeByte(raw & 255).writeByte(raw >> 8);
                }
            }
        }
        body.writeBytes(light[0]).writeBytes(light[2]);
        if (sky) {
            body.writeBytes(light[1]).writeBytes(light[3]);
        }
        if (whole) {
            body.writeBytes(new byte[256]);
            // the blocks so far came without their light: a replaced chunk would go on with it
            PacketBuffer gone = buffer();
            gone.writeInt(0).writeInt(0);
            gone.writeBoolean(true);
            gone.writeShort(0);
            gone.writeVarIntToBuffer(0);
            packet(0x21, gone);
        }
        packet(0x21, body);
    }

    private final List<Entity> others = new ArrayList<Entity>();
    private final java.util.Map<Entity, int[]> kinds = new java.util.IdentityHashMap<Entity, int[]>();
    private int nextId = 100;

    private void watch(Entity entity, int index, Object value) {
        entity.getDataWatcher().updateObject(index, value);
    }

    private String owner() {
        String[] owners = {"", "", new java.util.UUID(1L, 2L).toString(), "1-0-0-0-2", "00000000-0000-0001-0000-000000000002",
            new java.util.UUID(1L, 3L).toString(), "x"};
        return owners[random.nextInt(owners.length)];
    }

    /** An item that does something to the entity */
    private ItemStack suit(Entity entity) {
        Item[] any = {Items.lead, Items.name_tag, Items.spawn_egg, Items.shears, Items.flint_and_steel, null};
        Item[] of = any;
        switch (kinds.get(entity)[0] == 1 ? kinds.get(entity)[1] : kinds.get(entity)[0] == 2 ? 1000 + kinds.get(entity)[1] : 0) {
        case 50: of = new Item[] {Items.flint_and_steel}; break;
        case 54: of = new Item[] {Items.golden_apple}; break;
        case 90: of = new Item[] {Items.carrot, Items.saddle, Items.carrot_on_a_stick}; break;
        case 91: of = new Item[] {Items.shears, Items.dye, Items.dye, Items.wheat}; break;
        case 92: of = new Item[] {Items.bucket, Items.wheat}; break;
        case 93: of = new Item[] {Items.wheat_seeds}; break;
        case 95: of = new Item[] {Items.bone, Items.beef, Items.porkchop, Items.rotten_flesh, Items.dye, Items.lead, null}; break;
        case 96: of = new Item[] {Items.bowl, Items.bowl, Items.shears, Items.shears, Items.bucket, Items.wheat}; break;
        case 98: of = new Item[] {Items.fish, Items.lead, null}; break;
        case 100: of = new Item[] {Items.apple, Items.sugar, Items.wheat, Items.bread, Items.golden_carrot, Items.golden_apple,
            Item.getItemById(170), Items.saddle, Items.iron_horse_armor, Item.getItemById(54), Items.lead, null}; break;
        case 101: of = new Item[] {Items.carrot, Items.golden_carrot, Item.getItemById(37)}; break;
        case 1071: of = new Item[] {Items.diamond_sword, Items.map, null}; break;
        default: of = new Item[] {Items.diamond_sword, Items.iron_axe, Items.iron_shovel, Items.lead, null}; break;
        }
        Item item = of[random.nextInt(of.length)];
        if (item == null || chance(0.15)) {
            item = any[random.nextInt(any.length)];
        }
        if (item == null) {
            return null;
        }
        int damage = item == Items.dye ? random.nextInt(16) : item == Items.golden_apple ? random.nextInt(2)
            : item == Items.spawn_egg ? kinds.get(entity)[1] : item.getMaxDamage() > 0 && chance(0.5)
            ? item.getMaxDamage() - random.nextInt(3) : 0;
        ItemStack stack = new ItemStack(item, Math.min(item.getItemStackLimit(), 1 + random.nextInt(3)), damage);
        if (item == Items.name_tag && chance(0.8)) {
            stack.setStackDisplayName("Bob");
        }
        if (item instanceof ItemSword && chance(0.7)) {
            stack.addEnchantment(Enchantment.knockback, 1 + random.nextInt(2));
        }
        return stack;
    }

    /** What the clicked block has in front of it, or the frame a comparator reads */
    private void front() throws Exception {
        IBlockState state = client.world.getBlockState(target);
        int id = Block.getIdFromBlock(state.getBlock());
        if (id == 149 || id == 150) {
            EnumFacing facing = EnumFacing.getHorizontal(state.getBlock().getMetaFromState(state) & 3);
            if (chance(0.85)) {
                set(target.offset(facing), 16);
            }
            set(target.offset(facing, 2), 0);
            hang(71, target.offset(facing, 2), chance(0.9) ? facing : EnumFacing.getHorizontal(random.nextInt(4)));
            if (chance(0.15)) {
                hang(71, target.offset(facing, 2), facing);
            }
        } else if (targetSide.getAxis() != EnumFacing.Axis.Y) {
            hang(chance(0.6) ? 71 : 10000, target.offset(targetSide), targetSide);
        }
    }

    private void hang(int type, BlockPos pos, EnumFacing side) throws Exception {
        int[] at = {pos.getX(), pos.getY(), pos.getZ(), side.getHorizontalIndex()};
        spawn(type, at);
    }

    private void spawn() throws Exception {
        spawn(-1, null);
    }

    private void spawn(int wanted, int[] at) throws Exception {
        if (others.size() >= 8) {
            remove(pick(others));
        }
        int id = nextId++;
        double x = Math.max(1.0, Math.min(15.0, target.getX() + random.nextDouble() * 4.0 - 1.5));
        double z = Math.max(1.0, Math.min(15.0, target.getZ() + random.nextDouble() * 4.0 - 1.5));
        double y = target.getY() + random.nextInt(4) * 0.5 - 0.5;
        x = Math.floor(x * 32.0) / 32.0;
        z = Math.floor(z * 32.0) / 32.0;
        int[] kind;
        PacketBuffer body = buffer();
        int packet;
        int choice = wanted < 0 ? random.nextInt(20) : wanted == 10000 ? 14 : 19;
        if (choice < 12) {
            int[] mobs = {50, 51, 54, 54, 55, 57, 65, 90, 90, 91, 91, 91, 92, 92, 93, 94, 95, 95, 95, 95, 96, 96, 97, 98, 98, 99,
                100, 100, 100, 100, 100, 100, 101, 120, 120, 30, 63, 63, 63};
            int type = pick(random, mobs);
            if (type == 63) {
                nextId += 8; // its parts have the ids after it
            }
            EntityLivingBase mob = (EntityLivingBase) EntityList.createEntityByID(type, client.world);
            mob.setEntityId(id);
            mob.setPositionAndRotation(x, y, z, random.nextInt(360), random.nextInt(90) - 45);
            if (mob instanceof EntityAgeable) {
                watch(mob, 12, (byte) pick(random, new int[] {0, 0, 0, -1, 1}));
            }
            if (type == 90) {
                watch(mob, 16, (byte) random.nextInt(2));
            } else if (type == 91) {
                watch(mob, 16, (byte) random.nextInt(32));
            } else if (type == 95 || type == 98) {
                watch(mob, 16, (byte) random.nextInt(8));
                watch(mob, 17, owner());
                if (type == 95) {
                    watch(mob, 18, chance(0.5) ? 20.0F : 8.0F);
                    watch(mob, 20, (byte) random.nextInt(16));
                }
            } else if (type == 100) {
                watch(mob, 16, random.nextInt(8) * 2);
                watch(mob, 19, (byte) pick(random, new int[] {0, 0, 1, 2, 3, 4}));
                watch(mob, 6, chance(0.5) ? 53.0F : random.nextInt(50));
            } else if (type == 54) {
                watch(mob, 13, (byte) random.nextInt(2));
            } else if (type == 120) {
                watch(mob, 6, chance(0.8) ? 20.0F : 0.0F);
            } else if (type == 30) {
                watch(mob, 10, (byte) random.nextInt(32));
            }
            mob.rotationYaw = mob.rotationYawHead = 0.0F; // Math.random until here
            new S0FPacketSpawnMob(mob).writePacketData(body);
            packet = 0x0F;
            kind = new int[] {1, type, 0};
        } else if (choice < 14) {
            GameProfile profile = new GameProfile(new java.util.UUID(5L, id), "other" + id);
            list(profile.getId(), profile.getName(), chance(0.2) ? 3 : 0);
            EntityPlayer other = new EntityOtherPlayerMP(client.world, profile);
            other.setEntityId(id);
            other.setPosition(x, y, z);
            new S0CPacketSpawnPlayer(other).writePacketData(body);
            packet = 0x0C;
            kind = new int[] {0, 0, 0};
        } else if (choice < 15) {
            body.writeVarIntToBuffer(id);
            body.writeString("Kebab");
            body.writeBlockPos(at == null ? target.offset(targetSide) : new BlockPos(at[0], at[1], at[2]));
            int side = at == null ? random.nextInt(4) : at[3];
            body.writeByte(side);
            packet = 0x10;
            kind = new int[] {4, 0, side};
        } else {
            int[] objects = {1, 1, 10, 10, 10, 10, 2, 50, 51, 60, 61, 63, 63, 64, 66, 70, 71, 71, 72, 76, 77, 78, 78, 78};
            int type = wanted < 0 ? pick(random, objects) : wanted;
            if (at != null) {
                x = at[0];
                y = at[1];
                z = at[2];
            }
            int data = at != null ? at[3] : type == 10 ? random.nextInt(8) : type == 71 ? random.nextInt(4) : type == 70 ? 12 : 0;
            body.writeVarIntToBuffer(id);
            body.writeByte(type);
            body.writeInt((int) (x * 32.0)).writeInt((int) (y * 32.0)).writeInt((int) (z * 32.0));
            body.writeByte(0).writeByte(random.nextInt(256)).writeInt(data);
            if (data > 0) {
                body.writeShort(0).writeShort(0).writeShort(0);
            }
            packet = 0x0E;
            kind = new int[] {2, type, data};
        }
        packet(packet, body);
        Entity entity = client.world.getEntityByID(id);
        if (entity == null) {
            return;
        }
        if (entity instanceof EntityFireworkRocket) { // its Random had the clock's seed
            Random own = (Random) RANDOM.get(entity);
            own.setSeed(seedOf(entity));
            entity.motionX = own.nextGaussian() * 0.001;
            entity.motionZ = own.nextGaussian() * 0.001;
        }
        others.add(entity);
        kinds.put(entity, kind);
        if (entity instanceof EntityHorse && chance(0.6)) {
            ((EntityHorse) entity).getEntityAttribute(SharedMonsterAttributes.maxHealth).setBaseValue(15 + random.nextInt(16));
            for (int i = random.nextInt(4); i > 0; i--) {
                ((EntityHorse) entity).getEntityAttribute(SharedMonsterAttributes.maxHealth).applyModifier(new AttributeModifier(
                    new java.util.UUID(6L, i), "oracle", random.nextInt(3) == 0 ? 1.0 : random.nextDouble() * 2.0 - 0.5, random.nextInt(3)));
            }
            List<IAttributeInstance> all = new ArrayList<IAttributeInstance>();
            all.add(((EntityHorse) entity).getEntityAttribute(SharedMonsterAttributes.maxHealth));
            all.add(((EntityHorse) entity).getEntityAttribute(SharedMonsterAttributes.movementSpeed));
            body = buffer();
            new S20PacketEntityProperties(id, all).writePacketData(body);
            packet(0x20, body);
        }
        if (entity instanceof EntityZombie && chance(0.6)) {
            effect(id, 18, 0);
        }
        if (entity instanceof EntityItemFrame && chance(0.7)) {
            body = buffer();
            body.writeVarIntToBuffer(id);
            body.writeByte(5 << 5 | 8);
            body.writeItemStackToBuffer(thing());
            body.writeByte(9);
            body.writeByte(random.nextInt(8));
            body.writeByte(127);
            packet(0x1C, body);
        }
        if (entity instanceof EntityLiving && chance(0.25)) {
            attach(id, chance(0.6) ? Client188.PLAYER_ID : chance(0.5) ? pick(others).getEntityId() : 99999, 1);
        }
        if ((entity instanceof EntityHorse || entity instanceof EntityMinecart) && others.size() > 1 && chance(0.4)) {
            Entity rider = pick(others);
            if (rider != entity && rider.ridingEntity == null && rider.riddenByEntity == null) {
                attach(rider.getEntityId(), id, 0);
            }
        }
    }

    private void attach(int entity, int vehicle, int leash) throws Exception {
        PacketBuffer body = buffer();
        body.writeInt(entity).writeInt(vehicle);
        body.writeByte(leash);
        packet(0x1B, body);
    }

    private void remove(Entity entity) throws Exception {
        others.remove(entity);
        PacketBuffer body = buffer();
        body.writeVarIntToBuffer(1);
        body.writeVarIntToBuffer(entity.getEntityId());
        packet(0x13, body);
    }

    /** What the server and the time do to the other entities */
    private void meanwhile() throws Exception {
        if (chance(0.06)) {
            spawn();
        }
        for (Entity entity : new ArrayList<Entity>(others)) {
            if (entity.isDead || !client.world.loadedEntityList.contains(entity)) {
                others.remove(entity);
            }
        }
        if (!others.isEmpty()) {
            change();
        }
        if (player.ridingEntity != null ? chance(0.04) : chance(0.01) && !others.isEmpty()) {
            Entity vehicle = player.ridingEntity != null ? null : pick(others);
            if (vehicle == null || vehicle.riddenByEntity == null && (vehicle instanceof EntityHorse
                || vehicle instanceof EntityPig || vehicle instanceof EntityBoat || vehicle instanceof EntityMinecart)) {
                attach(Client188.PLAYER_ID, vehicle == null ? -1 : vehicle.getEntityId(), 0);
            }
        }
        for (Entity entity : others) { // long enough for a love to end
            if (entity instanceof EntityAnimal && ((EntityAnimal) entity).isInLove() && chance(0.004)) {
                int held = keys;
                keys = 0;
                for (int i = 500 + random.nextInt(200); i > 0 && Client188.MC.currentScreen == null; i--) {
                    tick(new int[4], false, false, -1, false);
                }
                keys = held;
                break;
            }
        }
    }

    /** What only the drawing shows: the arm, the portal's colour, the zoom. */
    private void appearance() throws Exception {
        PacketBuffer body = buffer();
        Entity viewed = Client188.MC.getRenderViewEntity();
        if (viewed != player && viewed instanceof EntityPlayer && !viewed.isDead && chance(0.3)) {
            body.writeVarIntToBuffer(viewed.getEntityId());
            int what = random.nextInt(4);
            if (what == 0) {
                body.writeShort(0);
                body.writeItemStackToBuffer(chance(0.2) ? null : new ItemStack(chance(0.8) ? Items.bow : Items.bread));
                packet(4, body);
            } else if (what < 3) { // it draws its bow
                body.writeByte(0).writeByte(chance(0.7) ? 16 : 0).writeByte(127);
                packet(0x1C, body);
            } else {
                body.writeInt(1);
                body.writeString("generic.movementSpeed");
                body.writeDouble(0.10000000149011612);
                body.writeVarIntToBuffer(1);
                body.writeUuid(new java.util.UUID(7L, 1L));
                body.writeDouble(random.nextInt(8) * 0.2 - 0.4);
                body.writeByte(2);
                packet(0x20, body);
            }
        } else if (chance(0.02)) {
            body.writeVarIntToBuffer(Client188.PLAYER_ID);
            body.writeByte(chance(0.7) ? 0 : 1);
            packet(0x0B, body);
        } else if (chance(0.01)) { // nausea, shorter than it shows too
            body.writeVarIntToBuffer(Client188.PLAYER_ID);
            body.writeByte(9).writeByte(0);
            body.writeVarIntToBuffer(40 + random.nextInt(80));
            body.writeByte(0);
            packet(0x1D, body);
        } else if (chance(0.01)) {
            effect(3 + random.nextInt(2), chance(0.3) ? Integer.MIN_VALUE : random.nextInt(8) - 1);
        } else if (chance(0.01)) {
            body.writeByte(chance(0.8) ? random.nextInt(16) & ~2 : random.nextInt(16));
            body.writeFloat(0.05F);
            body.writeFloat(chance(0.1) ? 0.0F : chance(0.5) ? 0.1F : random.nextFloat());
            packet(0x39, body);
        } else if (chance(0.01)) {
            player.getEntityAttribute(SharedMonsterAttributes.movementSpeed);
            body.writeVarIntToBuffer(Client188.PLAYER_ID);
            body.writeInt(1);
            body.writeString("generic.movementSpeed");
            body.writeDouble(chance(0.5) ? 0.10000000149011612 : random.nextDouble() * 0.4);
            body.writeVarIntToBuffer(0);
            packet(0x20, body);
        } else if (chance(Client188.MC.getRenderViewEntity() == player ? 0.003 : 0.1)) {
            Entity eyes = others.isEmpty() || chance(0.7) ? player : pick(others);
            for (Entity entity : others) {
                eyes = entity instanceof EntityPlayer && chance(0.5) ? entity : eyes;
            }
            body.writeVarIntToBuffer(eyes.getEntityId());
            packet(0x43, body);
        }
    }

    private void change() throws Exception {
        Entity entity = pick(others);
        if (chance(0.01)) {
            remove(entity);
        } else if (chance(0.03) && entity instanceof EntityAgeable) {
            PacketBuffer body = buffer();
            body.writeVarIntToBuffer(entity.getEntityId());
            if (chance(0.5)) {
                body.writeByte(12);
                body.writeByte(random.nextInt(3) - 1);
            } else {
                body.writeByte(3 << 5 | 6);
                body.writeFloat(1 + random.nextInt(30));
            }
            body.writeByte(127);
            packet(0x1C, body);
        } else if (chance(0.02) && entity instanceof EntityLiving) {
            attach(entity.getEntityId(), chance(0.5) ? Client188.PLAYER_ID : -1, 1);
        } else if (chance(0.02) && entity instanceof EntityZombie) {
            effect(entity.getEntityId(), 18, chance(0.5) ? 0 : Integer.MIN_VALUE);
        }
    }

    private void use(int ticks) throws Exception {
        boolean touch = mode.equals("touch");
        for (int i = 0; i < 36; i++) {
            if (chance(i < 9 ? 0.9 : 0.25)) {
                give(i, thing());
            }
        }
        for (int i = 36; i < 40; i++) {
            if (chance(0.2)) {
                give(i, armor());
            }
        }
        if (chance(0.6)) {
            give(9 + random.nextInt(27), new ItemStack(Items.arrow, 1 + random.nextInt(8)));
        }
        food(chance(0.3) ? 20 : random.nextInt(20));
        newTarget();
        for (int i = random.nextInt(5); i > 0 && touch; i--) {
            spawn();
        }
        boolean use = false, attack = false, looking = true, pressing = false;
        Entity aimed = null;
        int round = 0;
        for (int i = 0; i < ticks; i++) {
            if (player.getHealth() <= 0.0F) { // S07 to the same world
                for (int n = random.nextInt(8); n > 0; n--) {
                    tick(new int[4], false, false, -1, false);
                }
                respawn(client.world.provider.getDimensionId());
                teleport(4.5 + random.nextInt(8), FLOOR + 1, 4.5 + random.nextInt(8));
                use = attack = false;
                round = 0;
            }
            GuiScreen screen = Client188.MC.currentScreen;
            if (screen instanceof GuiContainer) {
                close();
            } else if (screen != null && !(screen instanceof GuiEditSign) && !(screen instanceof Client188.OtherScreen)) {
                break;
            }
            int hotbar = -1;
            if (round-- <= 0) {
                round = 1 + random.nextInt(player.isUsingItem() ? 40 : 6);
                if (chance(0.5)) {
                    give(player.inventory.currentItem, chance(0.05) ? null : thing());
                } else if (chance(0.5)) {
                    hotbar = random.nextInt(9);
                }
                prepare(player.inventory.getStackInSlot(hotbar < 0 ? player.inventory.currentItem : hotbar));
                ItemStack held = player.inventory.getStackInSlot(hotbar < 0 ? player.inventory.currentItem : hotbar);
                looking = chance(0.5);
                aimed = null;
                Input188.forced = new MovingObjectPosition(MovingObjectType.BLOCK, targetPoint, targetSide, target);
                if (held != null && (held.getItem() instanceof ItemBucket || held.getItem() == Items.glass_bottle
                    || held.getItem() == Items.boat || Item.getIdFromItem(held.getItem()) == 111)) {
                    looking = true;
                    if (chance(0.8)) {
                        Input188.forced = new MovingObjectPosition(MovingObjectType.MISS, targetPoint, null, null);
                    }
                } else if (chance(0.1)) {
                    Input188.forced = null;
                } else if (chance(0.05)) {
                    Input188.forced = new MovingObjectPosition(MovingObjectType.MISS, targetPoint, targetSide, target);
                }
                if (touch && chance(0.2)) {
                    front();
                }
                if (touch && !others.isEmpty() && chance(0.6)) {
                    Entity entity = aimed = pick(others);
                    if (entity.getParts() != null) {
                        entity = entity.getParts()[random.nextInt(entity.getParts().length)];
                    }
                    if (chance(0.6)) {
                        give(hotbar < 0 ? player.inventory.currentItem : hotbar, suit(aimed));
                    }
                    AxisAlignedBB box = entity.getEntityBoundingBox();
                    Input188.forced = new MovingObjectPosition(entity, new Vec3(
                        box.minX + random.nextDouble() * (box.maxX - box.minX), box.minY + random.nextDouble()
                        * (box.maxY - box.minY), box.minZ + random.nextDouble() * (box.maxZ - box.minZ)));
                }
                if (!looking) {
                    player.rotationYaw = chance(0.1) ? 45.0F * random.nextInt(16) - 360.0F : random.nextFloat() * 1440.0F - 720.0F;
                    player.rotationPitch = random.nextFloat() * 180.0F - 90.0F;
                }
                use = chance(0.6);
                pressing = true;
            }
            if (looking) {
                look();
            }
            if (touch) {
                meanwhile();
            }
            appearance();
            if (Client188.MC.currentScreen instanceof Client188.OtherScreen ? chance(0.15) : chance(player.isUsingItem() ? 0.02 : 0.004)) {
                show(Client188.MC.currentScreen != null && chance(0.8) ? 0 : 3 + random.nextInt(2));
            }
            if (Client188.MC.currentScreen instanceof GuiEditSign ? chance(0.6) : chance(0.015)) {
                sign(signPlace());
            }
            if (aimed != null && !others.contains(aimed)) {
                Input188.forced = null;
                aimed = null;
            }
            if (chance(0.01)) {
                mode(random.nextInt(4));
            }
            if (chance(0.02)) {
                food(random.nextInt(21));
            }
            if (chance(0.003)) {
                status(chance(0.8) ? 2 : 3);
            }
            if (chance(0.05)) {
                keys = chance(0.5) ? 0 : chance(0.5) ? 32 : random.nextInt(128);
            }
            if (player.isUsingItem() ? chance(0.04) : chance(0.002)) {
                PacketBuffer body = buffer();
                body.writeInt(Client188.PLAYER_ID);
                body.writeByte(9);
                packet(0x1A, body);
            }
            if (player.isUsingItem() && chance(0.01)) {
                give(player.inventory.currentItem, chance(0.5) ? null : thing());
            }
            if (player.isUsingItem() ? chance(0.03) : chance(0.2)) {
                use = !use;
            }
            for (int slot = 0; slot < 9; slot++) {
                ItemStack stack = player.inventory.getStackInSlot(slot);
                if (stack != null && needsMore(stack.getItem())) {
                    give(slot, null); // picked with the middle button, or emptied
                }
            }
            attack = chance(touch ? 0.1 : 0.03);
            int[] presses = {attack ? 1 : 0, pressing || chance(0.1) ? 1 + random.nextInt(10) / 9 : 0,
                chance(0.06) ? 1 : 0, chance(0.01) ? 1 : 0};
            pressing = false;
            tick(presses, attack && chance(0.3), use, hotbar, presses[2] == 0 && chance(0.3));
        }
    }

    private void play(int ticks) throws Exception {
        try {
            start();
            if (mode.equals("dig")) {
                dig(ticks);
            } else {
                use(ticks);
            }
        } catch (Crash e) {
            crashes++;
            if (System.getenv("ORACLE_CRASHES") != null && e.getCause() != null) {
                e.getCause().printStackTrace();
            }
        }
    }

    public static void main(String[] args) throws Exception {
        long first = Long.parseLong(args[0]);
        int count = Integer.parseInt(args[1]);
        int ticks = Integer.parseInt(args[2]);
        String mode = args.length > 3 ? args[3] : "dig";
        PrintWriter out = new PrintWriter(new BufferedWriter(new OutputStreamWriter(STDOUT, "US-ASCII"), 1 << 16));
        out.println("mc188inventory 1");
        new Client188();
        INITIAL = Client188.bounds();
        Input188.install();
        for (Item item : Item.itemRegistry) {
            ALL.add(item);
        }
        for (Block block : Block.blockRegistry) {
            int id = Block.getIdFromBlock(block);
            IDS.add(id);
            for (int meta = 0; meta < 16; meta++) {
                if (Block.BLOCK_STATE_IDS.getByValue(id << 4 | meta) != null) {
                    STATES.add(id << 4 | meta);
                }
            }
        }
        for (int i = 0; i < count; i++) {
            new HandsOracle(first + i, out, mode).play(ticks);
        }
        out.println("end");
        out.flush();
        System.err.println(crashes + " cases ended in a crash of the client");
    }
}
