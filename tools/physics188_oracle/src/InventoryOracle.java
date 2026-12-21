import io.netty.buffer.ByteBuf;
import io.netty.buffer.Unpooled;
import java.io.BufferedWriter;
import java.io.OutputStreamWriter;
import java.io.PrintWriter;
import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Method;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.List;
import java.util.Random;
import net.minecraft.util.BlockPos;
import net.minecraft.util.EnumChatFormatting;
import net.minecraft.util.ChatComponentTranslation;
import net.minecraft.util.ChatComponentText;
import net.minecraft.util.IChatComponent;
import net.minecraft.tileentity.TileEntitySign;
import net.minecraft.client.gui.inventory.GuiEditSign;
import net.minecraft.client.entity.EntityPlayerSP;
import net.minecraft.client.gui.GuiButton;
import net.minecraft.client.gui.GuiDownloadTerrain;
import net.minecraft.client.gui.GuiMerchant;
import net.minecraft.client.gui.GuiRepair;
import net.minecraft.client.gui.GuiScreen;
import net.minecraft.client.gui.GuiTextField;
import net.minecraft.client.gui.inventory.GuiBeacon;
import net.minecraft.client.gui.inventory.GuiContainer;
import net.minecraft.client.gui.inventory.GuiContainerCreative;
import net.minecraft.client.gui.inventory.GuiInventory;
import net.minecraft.client.network.NetHandlerPlayClient;
import net.minecraft.creativetab.CreativeTabs;
import net.minecraft.enchantment.Enchantment;
import net.minecraft.entity.Entity;
import net.minecraft.entity.passive.EntityHorse;
import net.minecraft.init.Items;
import net.minecraft.inventory.Container;
import net.minecraft.inventory.ContainerBeacon;
import net.minecraft.inventory.ContainerBrewingStand;
import net.minecraft.inventory.ContainerEnchantment;
import net.minecraft.inventory.ContainerFurnace;
import net.minecraft.inventory.ContainerMerchant;
import net.minecraft.inventory.ContainerRepair;
import net.minecraft.inventory.IInventory;
import net.minecraft.inventory.Slot;
import net.minecraft.item.Item;
import net.minecraft.item.ItemStack;
import net.minecraft.item.crafting.CraftingManager;
import net.minecraft.item.crafting.IRecipe;
import net.minecraft.item.crafting.ShapedRecipes;
import net.minecraft.item.crafting.ShapelessRecipes;
import net.minecraft.nbt.NBTBase;
import net.minecraft.nbt.NBTTagByte;
import net.minecraft.nbt.NBTTagByteArray;
import net.minecraft.nbt.NBTTagCompound;
import net.minecraft.nbt.NBTTagDouble;
import net.minecraft.nbt.NBTTagFloat;
import net.minecraft.nbt.NBTTagInt;
import net.minecraft.nbt.NBTTagIntArray;
import net.minecraft.nbt.NBTTagList;
import net.minecraft.nbt.NBTTagLong;
import net.minecraft.nbt.NBTTagShort;
import net.minecraft.nbt.NBTTagString;
import net.minecraft.network.EnumConnectionState;
import net.minecraft.network.EnumPacketDirection;
import net.minecraft.network.Packet;
import net.minecraft.network.PacketBuffer;
import net.minecraft.network.play.client.C16PacketClientStatus;
import net.minecraft.network.play.server.S0FPacketSpawnMob;
import net.minecraft.tileentity.TileEntityBanner;

/**
 * Random windows, server packets and clicks played by the vanilla 1.8.8 client
 * (its containers, GUIs, NetHandlerPlayClient and PlayerControllerMP), written
 * as a trace tests/medium_188_inventory_test.c replays:
 *
 *   InventoryOracle FIRST_SEED COUNT STEPS
 *
 * A stack is "-" or id:count:damage:nbt, the tag as hex ("" without one). One
 * line per record:
 *   case SEED                 a new client
 *   p id hex                  a clientbound packet; the S01 a case starts with is
 *                             for the replay alone, Client188 has joined already
 *   g slot stack              InventoryPlayer.setInventorySlotContents
 *   k slot button mode        a click
 *   n hex                     text for the anvil's name field
 *   e option / t index / b primary secondary    the windows' buttons
 *   o / x                     the inventory key / EntityPlayerSP.closeScreen
 *   v button mode stack       a click on an item of a creative tab
 *   f screen                  a screen of the application's own, 0 when it goes or
 *                             the sign editor is done
 *   y line hex                the text a line of the sign editor has now
 * Every random number generator is reseeded with the number of the operation
 * before each one.
 * Then what changed, and "." where everything has to match:
 *   P id:hex ...              the packets sent
 *   w window slots            the open container
 *   s slot stack / i slot stack / c stack    its slots, the player's, carried
 *   q index value             its properties
 *   m slot ticks              ItemStack.animationsToGo of the player's slots
 *   z screen                  Mc188Screen
 *   G x y z line line line line    the sign editor, its lines as the hex of their
 *                             JSON, "-" without
 *   h slot                    the selected slot
 *   z screen                  Mc188Screen
 */
public class InventoryOracle {
    /** The trace. log4j, which the classes below start, writes to the System.out it finds. */
    static final java.io.PrintStream STDOUT = System.out;
    static final List<Item> ALL = new ArrayList<Item>();
    private static final Method CREATIVE_CLICK;
    private static final String[] KEYS = {"a", "b", "c", "id", "lvl", "Name", "Aa", "BB", "AaAa", "BBBB", "AaBB",
        "display", "ench", "x1", "zz", "RepairCost", "café", "中", "", "Explosion"};

    static {
        System.setOut(System.err);
        try {
            CREATIVE_CLICK = GuiContainerCreative.class.getDeclaredMethod("handleMouseClick", Slot.class, int.class,
                int.class, int.class);
            CREATIVE_CLICK.setAccessible(true);
        } catch (NoSuchMethodException e) {
            throw new ExceptionInInitializerError(e);
        }
    }

    final Random random;
    final PrintWriter out;
    final Client188 client;
    EntityPlayerSP player; // another one after S07
    private final List<ItemStack> palette = new ArrayList<ItemStack>();
    private final List<String> slots = new ArrayList<String>();
    private final String[] inventory = new String[40];
    private final int[] animations = new int[40];
    private final int[] properties = new int[16];
    private String carried = "-";
    private String window = "0 45";
    private int selected;
    int operation;
    private GuiScreen stale;

    InventoryOracle(long seed, PrintWriter out) throws Exception {
        this.random = new Random(seed * 0x9E3779B97F4A7C15L);
        this.out = out;
        Client188.set(GuiContainerCreative.class, null, "selectedTabIndex", CreativeTabs.tabInventory.getTabIndex());
        this.client = new Client188();
        this.client.join(0.5, 64.0, 0.5);
        Client188.set(NetHandlerPlayClient.class, client.net, "doneLoadingTerrain", false);
        this.player = client.player;
        Arrays.fill(inventory, "-");
        out.println("case " + seed);
        int n = 2 + random.nextInt(6);
        for (int i = 0; i < n; i++) {
            palette.add(randomStack());
        }
    }

    /** Where handleJoinGame and the first S08 leave a client. */
    void begin() throws Exception {
        PacketBuffer body = buffer();
        body.writeInt(Client188.PLAYER_ID);
        body.writeByte(0);
        body.writeByte(0);
        body.writeByte(2);
        body.writeByte(20);
        body.writeString("default");
        body.writeBoolean(false);
        reseed();
        out.println("p 1 " + hex(body));
        client.MC.displayGuiScreen(new GuiDownloadTerrain(client.net));
        position();
    }

    boolean chance(double p) {
        return random.nextDouble() < p;
    }

    <T> T pick(List<T> list) {
        return list.get(random.nextInt(list.size()));
    }

    // ---- stacks

    private NBTBase junk(int depth) {
        switch (random.nextInt(depth > 2 ? 9 : 11)) {
            case 0: return new NBTTagByte((byte) random.nextInt(4));
            case 1: return new NBTTagShort((short) random.nextInt());
            case 2: return new NBTTagInt(random.nextInt(5));
            case 3: return new NBTTagLong(random.nextLong());
            case 4: return new NBTTagFloat(random.nextInt(9) - 4.5F);
            case 5: return new NBTTagDouble(random.nextGaussian());
            case 6: return new NBTTagString(text());
            case 7: return new NBTTagByteArray(new byte[random.nextInt(4)]);
            case 8: return new NBTTagIntArray(new int[] {random.nextInt(3), random.nextInt()});
            case 9: {
                NBTTagList list = new NBTTagList();
                NBTBase first = junk(depth + 1);
                list.appendTag(first);
                for (int i = random.nextInt(4); i > 0; i--) {
                    list.appendTag(chance(0.6) ? first.copy() : junk(depth + 1));
                }
                return chance(0.1) ? new NBTTagList() : list;
            }
            default: {
                NBTTagCompound tag = new NBTTagCompound();
                for (int i = random.nextInt(6); i > 0; i--) {
                    tag.setTag(key(), junk(depth + 1));
                }
                return tag;
            }
        }
    }

    private String key() {
        return chance(0.8) ? KEYS[random.nextInt(KEYS.length)] : Integer.toString(random.nextInt(1000), 36);
    }

    private String text() {
        String[] texts = {"", " ", "Sword", "Excalibur", "§cRed", "café 中文", "😀 smile",
            "a name that is longer than thirty characters", "012345678901234567890123456789", "　\t", " ",
            "\u0000nul", "01234567890123456789012345678😀", "\udc00", "x"};
        return chance(0.8) ? texts[random.nextInt(texts.length)] : Integer.toString(random.nextInt(100000), 36);
    }

    NBTTagList enchantments() {
        NBTTagList list = new NBTTagList();
        for (int i = chance(0.1) ? 0 : 1 + random.nextInt(4); i > 0; i--) {
            NBTTagCompound e = new NBTTagCompound();
            int id = chance(0.93) ? Enchantment.enchantmentsBookList[random.nextInt(
                Enchantment.enchantmentsBookList.length)].effectId : random.nextInt(300) - 20;
            e.setShort("id", (short) id);
            e.setShort("lvl", (short) (chance(0.95) ? 1 + random.nextInt(5) : random.nextInt(70) - 5));
            list.appendTag(e);
        }
        return list;
    }

    NBTTagCompound tag(Item item) {
        NBTTagCompound tag = new NBTTagCompound();
        if (chance(0.4)) {
            NBTTagCompound display = new NBTTagCompound();
            if (chance(0.7)) {
                display.setString("Name", text());
            }
            if (chance(0.3)) {
                display.setInteger("color", random.nextInt());
            }
            if (chance(0.2)) {
                display.setTag("Lore", junk(1));
            }
            tag.setTag("display", display);
        }
        if (chance(0.4)) {
            tag.setTag("ench", enchantments());
        }
        if (chance(0.3)) {
            tag.setInteger("RepairCost", chance(0.9) ? random.nextInt(50) : random.nextInt());
        }
        if (chance(0.05)) {
            tag.setBoolean("Unbreakable", true);
        }
        if (item == Items.enchanted_book || chance(0.03)) {
            tag.setTag("StoredEnchantments", enchantments());
        }
        if (item == Items.banner) {
            NBTTagCompound entity = new NBTTagCompound();
            NBTTagList patterns = new NBTTagList();
            for (int i = random.nextInt(8); i > 0; i--) {
                NBTTagCompound p = new NBTTagCompound();
                p.setString("Pattern", TileEntityBanner.EnumBannerPattern.values()[random.nextInt(39)].getPatternID());
                p.setInteger("Color", random.nextInt(16));
                patterns.appendTag(p);
            }
            if (chance(0.9)) {
                entity.setTag("Patterns", patterns);
            }
            if (chance(0.5)) {
                entity.setInteger("Base", random.nextInt(16));
            }
            tag.setTag("BlockEntityTag", entity);
        }
        if (item == Items.firework_charge) {
            NBTTagCompound explosion = new NBTTagCompound();
            explosion.setByte("Type", (byte) random.nextInt(5));
            explosion.setIntArray("Colors", new int[] {random.nextInt(1 << 24)});
            tag.setTag("Explosion", explosion);
        }
        if (item == Items.filled_map && chance(0.5)) {
            tag.setBoolean("map_is_scaling", true);
        }
        if (item == Items.written_book) {
            tag.setInteger("generation", random.nextInt(4));
            tag.setString("title", text());
        }
        if (chance(0.2)) {
            tag.setTag(key(), junk(0));
        }
        if (chance(0.04)) {
            for (int i = 0; i < 30; i++) {
                tag.setTag(Integer.toString(random.nextInt(3000), 36), junk(2));
            }
        }
        return tag;
    }

    Item randomItem() {
        Item[] useful = {Items.diamond_sword, Items.iron_pickaxe, Items.wooden_axe, Items.bow, Items.shears,
            Items.leather_helmet, Items.leather_chestplate, Items.iron_leggings, Items.diamond_boots, Items.skull,
            Items.bucket, Items.lava_bucket, Items.coal, Items.dye, Items.diamond, Items.emerald, Items.iron_ingot,
            Items.potionitem, Items.glass_bottle, Items.nether_wart, Items.blaze_powder, Items.enchanted_book,
            Items.book, Items.saddle, Items.iron_horse_armor, Items.filled_map, Items.map, Items.written_book,
            Items.writable_book, Items.banner, Items.firework_charge, Items.fireworks, Items.gunpowder, Items.paper,
            Items.stick, Items.leather, Items.golden_apple, Items.ender_pearl, Items.snowball, Items.blaze_rod,
            Items.milk_bucket, Items.mushroom_stew, Items.arrow, Items.flint, Items.gold_nugget};
        if (chance(0.5)) {
            return useful[random.nextInt(useful.length)];
        }
        return pick(ALL);
    }

    int damage(Item item) {
        if (item.getMaxDamage() > 0) {
            return chance(0.3) ? 0 : chance(0.97) ? random.nextInt(item.getMaxDamage() + 1) : random.nextInt(32768);
        }
        if (item == Items.potionitem) {
            return random.nextInt(32768);
        }
        if (item == Items.filled_map) {
            return random.nextInt(3);
        }
        return chance(0.5) ? 0 : chance(0.97) ? random.nextInt(16) : random.nextInt(32768);
    }

    ItemStack randomStack() {
        Item item = randomItem();
        int max = item.getItemStackLimit();
        int count = chance(0.3) ? 1 : chance(0.3) ? max : 1 + random.nextInt(max);
        if (chance(0.02)) {
            count = random.nextInt(256) - 128;
        }
        ItemStack stack = new ItemStack(item, count, damage(item));
        double tagged = item == Items.written_book ? 1.0 : item == Items.enchanted_book || item == Items.firework_charge
            || item == Items.banner ? 0.8 : 0.25;
        if (chance(tagged)) {
            stack.setTagCompound(tag(item));
        }
        return stack;
    }

    /** Mostly stacks that can merge with each other; null now and then. */
    private ItemStack stack(double empty) {
        if (chance(empty)) {
            return null;
        }
        if (chance(0.2)) {
            return randomStack();
        }
        ItemStack stack = pick(palette).copy();
        if (chance(0.7)) {
            stack.stackSize = 1 + random.nextInt(Math.max(1, stack.getMaxStackSize()));
        }
        return stack;
    }

    static String write(ItemStack stack) {
        if (stack == null) {
            return "-";
        }
        StringBuilder text = new StringBuilder();
        text.append(Item.getIdFromItem(stack.getItem())).append(':').append(stack.stackSize).append(':')
            .append(stack.getMetadata()).append(':');
        if (stack.hasTagCompound()) {
            PacketBuffer body = new PacketBuffer(Unpooled.buffer());
            body.writeNBTTagCompoundToBuffer(stack.getTagCompound());
            text.append(hex(body));
        }
        return text.toString();
    }

    static String hex(ByteBuf body) {
        StringBuilder text = new StringBuilder();
        while (body.isReadable()) {
            int b = body.readUnsignedByte();
            text.append(Character.forDigit(b >> 4, 16)).append(Character.forDigit(b & 15, 16));
        }
        return text.toString();
    }

    // ---- operations

    static final class Crash extends Exception {
        Crash(Throwable cause) {
            super(cause);
        }
    }

    void reseed() throws Exception {
        ((Random) Client188.field(Entity.class, "rand").get(player)).setSeed(++operation);
    }

    /** Minecraft logs what a packet's task throws and goes on. */
    @SuppressWarnings({"rawtypes", "unchecked"})
    void packet(int id, PacketBuffer body) throws Exception {
        reseed();
        Packet packet = EnumConnectionState.PLAY.getPacket(EnumPacketDirection.CLIENTBOUND, id);
        ByteBuf copy = body.copy();
        out.println("p " + Integer.toHexString(id) + " " + hex(copy));
        packet.readPacketData(body);
        GuiScreen before = client.MC.currentScreen;
        try {
            packet.processPacket(client.net);
        } catch (RuntimeException e) {
            // Util.runTask logs it. Only these two leave a state worth comparing:
            // a slot the container does not have, and what the windowless client
            // lacks after S34's map data and at the end of S01 (the settings).
            if (!(e instanceof IndexOutOfBoundsException) && id != 0x34 && id != 1) {
                throw new Crash(e);
            }
        }
        if (id == 7 && client.MC.currentScreen == before) {
            stale = before;
        }
        if (player != client.MC.thePlayer) {
            player = client.MC.thePlayer;
            player.rotationYawHead = 0.0F; // Math.random until the first tick
        }
        result();
    }

    static PacketBuffer buffer() {
        return new PacketBuffer(Unpooled.buffer());
    }

    void setSlot(int windowId, int slot, ItemStack stack) throws Exception {
        PacketBuffer body = buffer();
        body.writeByte(windowId);
        body.writeShort(slot);
        body.writeItemStackToBuffer(stack);
        packet(0x2F, body);
    }

    private void windowItems(int windowId, List<ItemStack> stacks) throws Exception {
        PacketBuffer body = buffer();
        body.writeByte(windowId);
        body.writeShort(stacks.size());
        for (ItemStack stack : stacks) {
            body.writeItemStackToBuffer(stack);
        }
        packet(0x30, body);
    }

    void gameMode(int mode) throws Exception {
        PacketBuffer body = buffer();
        body.writeByte(3);
        body.writeFloat(mode);
        packet(0x2B, body);
    }

    private void level(int level) throws Exception {
        PacketBuffer body = buffer();
        body.writeFloat(0.5F);
        body.writeVarIntToBuffer(level);
        body.writeVarIntToBuffer(0);
        packet(0x1F, body);
    }

    private void joinGame() throws Exception {
        PacketBuffer body = buffer();
        body.writeInt(Client188.PLAYER_ID);
        body.writeByte(random.nextInt(4) | (chance(0.2) ? 8 : 0));
        int dimension = random.nextInt(3) - 1;
        body.writeByte(dimension);
        body.writeByte(2);
        body.writeByte(20);
        body.writeString("default");
        body.writeBoolean(false);
        packet(1, body);
        // Its player still lives in the old world: proxies always follow up with
        // a S07 to another dimension.
        respawn(dimension == 0 ? -1 : 0);
    }

    void respawn(int dimension) throws Exception {
        PacketBuffer body = buffer();
        body.writeInt(dimension);
        body.writeByte(2);
        body.writeByte(random.nextInt(4));
        body.writeString("default");
        packet(7, body);
    }

    private void position() throws Exception {
        PacketBuffer body = buffer();
        body.writeDouble(0.5);
        body.writeDouble(64.0);
        body.writeDouble(0.5);
        body.writeFloat(0.0F);
        body.writeFloat(0.0F);
        body.writeByte(0);
        packet(8, body);
    }

    private void spawnHorse(int entityId) throws Exception {
        EntityHorse horse = new EntityHorse(client.MC.theWorld);
        horse.setEntityId(entityId);
        horse.setPosition(2.5, 64.0, 2.5);
        horse.rotationYaw = horse.rotationYawHead = 0.0F; // Math.random until here
        horse.setHorseType(random.nextInt(5));
        horse.setChested(chance(0.5));
        PacketBuffer body = buffer();
        new S0FPacketSpawnMob(horse).writePacketData(body);
        packet(0x0F, body);
    }

    private static final String[] TYPES = {"minecraft:container", "minecraft:chest", "minecraft:hopper",
        "minecraft:furnace", "minecraft:brewing_stand", "minecraft:beacon", "minecraft:dispenser",
        "minecraft:dropper", "minecraft:crafting_table", "minecraft:enchanting_table", "minecraft:anvil",
        "minecraft:villager", "EntityHorse", "minecraft:unknown"};

    String openWindow() throws Exception {
        String type = TYPES[random.nextInt(TYPES.length)];
        int size;
        int horse = 100 + random.nextInt(1000);
        if (type.equals("minecraft:hopper")) {
            size = 5;
        } else if (type.equals("minecraft:furnace")) {
            size = 3;
        } else if (type.equals("minecraft:brewing_stand")) {
            size = 4;
        } else if (type.equals("minecraft:beacon")) {
            size = 1;
        } else if (type.equals("minecraft:dispenser") || type.equals("minecraft:dropper")) {
            size = 9;
        } else if (type.equals("minecraft:crafting_table") || type.equals("minecraft:enchanting_table")
            || type.equals("minecraft:anvil")) {
            size = chance(0.98) ? 0 : 9;
        } else if (type.equals("minecraft:villager")) {
            size = 3;
        } else if (type.equals("EntityHorse")) {
            size = 17;
        } else {
            size = chance(0.9) ? 9 * (1 + random.nextInt(6)) : random.nextInt(256);
        }
        if (type.equals("EntityHorse") && chance(0.95)) {
            spawnHorse(horse);
            Entity entity = client.MC.theWorld.getEntityByID(horse);
            size = entity instanceof EntityHorse && ((EntityHorse) entity).isChested() ? 17 : 2;
        }
        PacketBuffer body = buffer();
        int id = 1 + random.nextInt(100);
        body.writeByte(id);
        body.writeString(type);
        body.writeString("{\"text\":\"" + type + "\"}");
        body.writeByte(size);
        if (type.equals("EntityHorse")) {
            body.writeInt(horse);
        }
        packet(0x2D, body);
        return type;
    }

    private int size() {
        return player.openContainer.inventorySlots.size();
    }

    private List<ItemStack> contents(int count, double empty) {
        List<ItemStack> stacks = new ArrayList<ItemStack>();
        for (int i = 0; i < count; i++) {
            stacks.add(stack(empty));
        }
        return stacks;
    }

    private Container container() {
        boolean creative = player.openContainer.getClass().getEnclosingClass() == GuiContainerCreative.class;
        return creative ? player.inventoryContainer : player.openContainer;
    }

    /** A screen that shows the container of this player: neither one that
     * closed and left its container open nor one from before a S07. */
    private GuiScreen screen() {
        GuiScreen screen = client.MC.currentScreen;
        return screen instanceof GuiContainer && screen != stale ? screen : null;
    }

    private void click(int slot, int button, int mode) throws Exception {
        if (screen() == null && (client.MC.currentScreen != null || container() != player.openContainer)) {
            return;
        }
        reseed();
        String line = "k " + slot + " " + button + " " + mode;
        GuiScreen screen = screen();
        try {
            if (screen instanceof GuiContainerCreative) {
                Container creative = ((GuiContainerCreative) screen).inventorySlots;
                CREATIVE_CLICK.invoke(screen, slot < 0 ? null : creative.getSlot(slot), slot, button, mode);
            } else {
                client.MC.playerController.windowClick(player.openContainer.windowId, slot, button, mode, player);
            }
        } catch (InvocationTargetException e) {
            throw new Crash(e.getCause());
        } catch (RuntimeException e) {
            throw new Crash(e);
        }
        out.println(line);
        result();
    }

    private void randomClick() throws Exception {
        int count = container().inventorySlots.size();
        boolean creative = screen() instanceof GuiContainerCreative;
        int slot = random.nextInt(count);
        if (chance(0.45)) {
            slot = random.nextInt(Math.max(1, count - 36)); // the container's own
        }
        int mode = random.nextInt(8);
        if (creative && chance(0.05)) {
            click(45, random.nextInt(2), random.nextInt(2));
            return;
        }
        switch (mode) {
            case 0:
            case 7:
                click(chance(0.06) ? -999 : slot, chance(0.98) ? random.nextInt(2) : 2, 0);
                break;
            case 1:
                click(chance(0.02) ? -999 : slot, random.nextInt(2), 1);
                break;
            case 2:
                click(slot, random.nextInt(9), 2);
                break;
            case 3:
                click(chance(0.05) ? -999 : slot, 2, 3);
                break;
            case 4:
                click(chance(0.1) ? -999 : slot, random.nextInt(2), 4);
                break;
            case 5: {
                int kind = random.nextInt(creative ? 3 : 2);
                if (chance(0.05)) {
                    kind = 2;
                }
                if (container().inventorySlots.size() > 0 && player.inventory.getItemStack() == null && chance(0.8)) {
                    click(slot, 0, 0);
                }
                if (chance(0.97)) {
                    click(-999, kind << 2, 5);
                }
                for (int i = random.nextInt(8); i > 0; i--) {
                    click(random.nextInt(count), chance(0.98) ? kind << 2 | 1 : random.nextInt(12) & ~3 | 1, 5);
                }
                if (chance(0.95)) {
                    click(-999, chance(0.97) ? kind << 2 | 2 : kind << 2 | 3, 5);
                }
                break;
            }
            default:
                if (player.inventory.getItemStack() == null && chance(0.6)) {
                    click(slot, 0, 0);
                }
                click(chance(0.02) ? -999 : slot, random.nextInt(2), 6);
                break;
        }
    }

    // ---- crafting

    private ItemStack ingredient(ItemStack wanted) {
        if (wanted == null) {
            return null;
        }
        int damage = wanted.getMetadata() == 32767 ? random.nextInt(4) : wanted.getMetadata();
        int max = Math.max(1, wanted.getMaxStackSize());
        return new ItemStack(wanted.getItem(), chance(0.5) ? 1 : 1 + random.nextInt(max), damage);
    }

    private ItemStack of(Item item, int damage) {
        ItemStack stack = new ItemStack(item, 1 + random.nextInt(Math.max(1, item.getItemStackLimit())), damage);
        if (item == Items.banner || item == Items.firework_charge || item == Items.written_book) {
            if (chance(0.7) || item == Items.written_book) {
                stack.setTagCompound(tag(item));
            }
        } else if (chance(0.15)) {
            stack.setTagCompound(tag(item));
        }
        return stack;
    }

    @SuppressWarnings("unchecked")
    private ItemStack[] grid(int width) throws Exception {
        ItemStack[] grid = new ItemStack[width * width];
        List<ItemStack> loose = new ArrayList<ItemStack>();
        Item dye = Items.dye;
        switch (random.nextInt(12)) {
            case 0: {
                Item[] leather = {Items.leather_boots, Items.leather_leggings, Items.leather_chestplate,
                    Items.leather_helmet, Items.iron_boots};
                loose.add(of(leather[random.nextInt(chance(0.95) ? 4 : 5)], 0));
                for (int i = 1 + random.nextInt(grid.length - 1); i > 0; i--) {
                    loose.add(of(dye, chance(0.97) ? random.nextInt(16) : random.nextInt(40)));
                }
                break;
            }
            case 1: {
                loose.add(of(Items.gunpowder, 0));
                Item[] more = {Items.gunpowder, Items.paper, dye, dye, dye, Items.firework_charge, Items.glowstone_dust,
                    Items.diamond, Items.fire_charge, Items.feather, Items.gold_nugget, Items.skull};
                for (int i = random.nextInt(grid.length); i > 0; i--) {
                    loose.add(of(more[random.nextInt(more.length)], random.nextInt(5)));
                }
                break;
            }
            case 2: {
                loose.add(of(Items.paper, 0));
                for (int i = 1 + random.nextInt(3); i > 0; i--) {
                    loose.add(of(Items.gunpowder, 0));
                }
                for (int i = random.nextInt(5); i > 0; i--) {
                    loose.add(of(Items.firework_charge, 0));
                }
                break;
            }
            case 3: {
                loose.add(of(Items.firework_charge, 0));
                for (int i = 1 + random.nextInt(3); i > 0; i--) {
                    loose.add(of(dye, random.nextInt(16)));
                }
                break;
            }
            case 4: {
                loose.add(of(Items.written_book, 0));
                for (int i = random.nextInt(4); i > 0; i--) {
                    loose.add(of(Items.writable_book, 0));
                }
                break;
            }
            case 5: {
                loose.add(of(Items.filled_map, random.nextInt(3)));
                for (int i = random.nextInt(8); i > 0; i--) {
                    loose.add(of(chance(0.5) ? Items.map : Items.paper, 0));
                }
                if (chance(0.5) && width == 3) {
                    for (int i = 0; i < 9; i++) {
                        grid[i] = of(Items.paper, 0);
                    }
                    grid[4] = of(Items.filled_map, random.nextInt(3));
                    return grid;
                }
                break;
            }
            case 6: {
                Item item = randomItem();
                loose.add(new ItemStack(item, chance(0.9) ? 1 : 2, damage(item)));
                loose.add(new ItemStack(item, 1, damage(item)));
                break;
            }
            case 7: {
                int base = random.nextInt(16);
                loose.add(of(Items.banner, base));
                loose.add(of(Items.banner, chance(0.8) ? base : random.nextInt(16)));
                if (chance(0.05)) {
                    loose.add(of(Items.banner, base));
                }
                break;
            }
            case 8: {
                TileEntityBanner.EnumBannerPattern pattern =
                    TileEntityBanner.EnumBannerPattern.values()[random.nextInt(39)];
                if (pattern.hasCraftingStack()) {
                    loose.add(pattern.getCraftingStack().copy());
                    loose.add(of(Items.banner, random.nextInt(16)));
                    if (chance(0.7)) {
                        loose.add(of(dye, random.nextInt(16)));
                    }
                } else if (pattern.hasValidCrafting() && width == 3) {
                    int color = random.nextInt(16);
                    boolean banner = false;
                    String rows = pattern.getCraftingLayers()[0] + pattern.getCraftingLayers()[1]
                        + pattern.getCraftingLayers()[2];
                    for (int i = 0; i < 9; i++) {
                        if (rows.charAt(i) != ' ') {
                            grid[i] = of(dye, chance(0.97) ? color : random.nextInt(16));
                        } else if (!banner && chance(0.4)) {
                            grid[i] = of(Items.banner, random.nextInt(16));
                            banner = true;
                        }
                    }
                    for (int i = 0; i < 9 && !banner; i++) {
                        if (grid[i] == null) {
                            grid[i] = of(Items.banner, random.nextInt(16));
                            banner = true;
                        }
                    }
                    return grid;
                }
                break;
            }
            default: {
                IRecipe recipe = pick(CraftingManager.getInstance().getRecipeList());
                if (recipe instanceof ShapedRecipes) {
                    int w = Client188.field(ShapedRecipes.class, "recipeWidth").getInt(recipe);
                    int h = Client188.field(ShapedRecipes.class, "recipeHeight").getInt(recipe);
                    ItemStack[] in = (ItemStack[]) Client188.field(ShapedRecipes.class, "recipeItems").get(recipe);
                    if (w > width || h > width) {
                        return grid;
                    }
                    int left = random.nextInt(width - w + 1);
                    int top = random.nextInt(width - h + 1);
                    boolean mirrored = chance(0.4);
                    for (int x = 0; x < w; x++) {
                        for (int y = 0; y < h; y++) {
                            grid[left + x + (top + y) * width] = ingredient(in[(mirrored ? w - x - 1 : x) + y * w]);
                        }
                    }
                } else if (recipe instanceof ShapelessRecipes) {
                    for (Object o : (List<Object>) Client188.field(ShapelessRecipes.class, "recipeItems").get(recipe)) {
                        loose.add(ingredient((ItemStack) o));
                    }
                }
                break;
            }
        }
        if (chance(0.05)) {
            loose.add(randomStack());
        }
        List<Integer> cells = new ArrayList<Integer>();
        for (int i = 0; i < grid.length; i++) {
            cells.add(i);
        }
        Collections.shuffle(cells, random);
        for (int i = 0; i < loose.size() && i < cells.size(); i++) {
            grid[cells.get(i)] = loose.get(i);
        }
        return grid;
    }

    private void craft(int windowId, int width) throws Exception {
        ItemStack[] grid = grid(width);
        for (int i = 0; i < grid.length; i++) {
            if (grid[i] != null || chance(0.95)) {
                setSlot(windowId, 1 + i, grid[i]);
            }
        }
        for (int i = 1 + random.nextInt(3); i > 0; i--) {
            click(0, random.nextInt(2), chance(0.5) ? 0 : 1);
        }
    }

    private void repair(int windowId) throws Exception {
        ItemStack first = randomStack();
        ItemStack second = null;
        switch (random.nextInt(5)) {
            case 0: second = new ItemStack(first.getItem(), 1, damage(first.getItem())); break;
            case 1: second = of(Items.enchanted_book, 0); break;
            case 2: {
                Item[] materials = {Items.diamond, Items.iron_ingot, Items.gold_ingot, Items.leather,
                    Item.getItemById(5), Item.getItemById(4)};
                second = of(materials[random.nextInt(materials.length)], 0);
                break;
            }
            case 3: second = randomStack(); break;
            default: break;
        }
        if (second != null && second.getItem() == first.getItem() && chance(0.6)) {
            second.setTagCompound(tag(second.getItem()));
        }
        if (chance(0.5)) {
            first.stackSize = 1;
        }
        if (longName(first)) {
            return;
        }
        setSlot(windowId, 0, first);
        setSlot(windowId, 1, second);
        if (chance(0.5)) {
            rename(text());
        }
        for (int i = 1 + random.nextInt(2); i > 0; i--) {
            click(2, random.nextInt(2), chance(0.5) ? 0 : 1);
        }
    }

    /** The name field cuts a translated name at 30 characters and then takes it for a custom one. */
    private static boolean longName(ItemStack stack) {
        return stack != null && stack.getItem() != Items.written_book && !stack.hasDisplayName() && stack.getDisplayName().length() > 30;
    }

    private void rename(String name) throws Exception {
        GuiScreen screen = screen();
        if (!(screen instanceof GuiRepair) || !player.openContainer.getSlot(0).getHasStack()) {
            return;
        }
        if (name.equals(player.openContainer.getSlot(0).getStack().getDisplayName())
            && !player.openContainer.getSlot(0).getStack().hasDisplayName()) {
            return;
        }
        reseed();
        NBTTagCompound holder = new NBTTagCompound();
        holder.setString("t", name);
        PacketBuffer body = buffer();
        body.writeNBTTagCompoundToBuffer(holder);
        String all = hex(body); // ... 08 0001 74 LENGTH TEXT 00
        out.println("n " + all.substring(2 * 9, all.length() - 2));
        ((GuiTextField) Client188.field(GuiRepair.class, "nameField").get(screen)).setText(name);
        Method rename = GuiRepair.class.getDeclaredMethod("renameItem");
        rename.setAccessible(true);
        try {
            rename.invoke(screen);
        } catch (InvocationTargetException e) {
            throw new Crash(e.getCause());
        }
        result();
    }

    private void trades(int windowId) throws Exception {
        PacketBuffer body = buffer();
        body.writeString("MC|TrList");
        body.writeInt(chance(0.97) ? windowId : windowId + 1);
        int count = random.nextInt(6);
        body.writeByte(count);
        for (int i = 0; i < count; i++) {
            ItemStack buy = stack(0.0);
            buy.stackSize = 1 + random.nextInt(4);
            body.writeItemStackToBuffer(buy);
            body.writeItemStackToBuffer(stack(0.02));
            boolean second = chance(0.4);
            body.writeBoolean(second);
            if (second) {
                ItemStack more = stack(0.0);
                more.stackSize = 1 + random.nextInt(4);
                body.writeItemStackToBuffer(more);
            }
            body.writeBoolean(chance(0.1));
            body.writeInt(random.nextInt(8));
            body.writeInt(1 + random.nextInt(12));
        }
        packet(0x3F, body);
    }

    private void trade(int index) throws Exception {
        GuiScreen screen = screen();
        if (!(screen instanceof GuiMerchant)) {
            return;
        }
        Object recipes = ((GuiMerchant) screen).getMerchant().getRecipes(player);
        if (recipes == null || index >= ((List<?>) recipes).size()) {
            return;
        }
        reseed();
        out.println("t " + index);
        boolean next = index > 0;
        Client188.set(GuiMerchant.class, screen, "selectedMerchantRecipe", next ? index - 1 : 1);
        press(screen, GuiMerchant.class, Client188.field(GuiMerchant.class, next ? "nextButton" : "previousButton")
            .get(screen));
        result();
    }

    private static void press(GuiScreen screen, Class<?> owner, Object button) throws Exception {
        Method action = owner.getDeclaredMethod("actionPerformed", GuiButton.class);
        action.setAccessible(true);
        try {
            action.invoke(screen, button);
        } catch (InvocationTargetException e) {
            throw new Crash(e.getCause());
        }
    }

    private void enchant(int option) throws Exception {
        if (!(player.openContainer instanceof ContainerEnchantment)) {
            return;
        }
        reseed();
        out.println("e " + option);
        if (((ContainerEnchantment) player.openContainer).enchantItem(player, option)) {
            client.MC.playerController.sendEnchantPacket(player.openContainer.windowId, option);
        }
        result();
    }

    private void beacon(int primary, int secondary) throws Exception {
        GuiScreen screen = screen();
        if (!(screen instanceof GuiBeacon)) {
            return;
        }
        reseed();
        out.println("b " + primary + " " + secondary);
        IInventory beacon = ((ContainerBeacon) player.openContainer).func_180611_e();
        beacon.setField(1, primary);
        beacon.setField(2, secondary);
        press(screen, GuiBeacon.class, Client188.field(GuiBeacon.class, "beaconConfirmButton").get(screen));
        result();
    }

    void openInventory() throws Exception {
        if (client.MC.currentScreen != null) {
            return;
        }
        reseed();
        out.println("o");
        // the inventory key of Minecraft.runTick
        if (client.MC.playerController.isRidingHorse()) {
            player.sendHorseInventory();
        } else {
            client.net.addToSendQueue(new C16PacketClientStatus(C16PacketClientStatus.EnumState.OPEN_INVENTORY_ACHIEVEMENT));
            client.MC.displayGuiScreen(new GuiInventory(player));
        }
        result();
    }

    void close() throws Exception {
        reseed();
        out.println("x");
        player.closeScreen();
        result();
    }

    private void creativeItem(ItemStack stack, int button, int mode) throws Exception {
        GuiScreen screen = screen();
        if (!(screen instanceof GuiContainerCreative)) {
            return;
        }
        reseed();
        // an item tab: its 45 slots show field_147060_v
        int tab = ((GuiContainerCreative) screen).getSelectedTabIndex();
        Client188.set(GuiContainerCreative.class, null, "selectedTabIndex", CreativeTabs.tabBlock.getTabIndex());
        IInventory items = (IInventory) Client188.field(GuiContainerCreative.class, "field_147060_v").get(null);
        items.setInventorySlotContents(0, stack);
        out.println("v " + button + " " + mode + " " + write(stack));
        CREATIVE_CLICK.invoke(screen, new Slot(items, 0, 0, 0), 0, button, mode);
        Client188.set(GuiContainerCreative.class, null, "selectedTabIndex", tab);
        result();
    }

    void give(int slot, ItemStack stack) throws Exception {
        reseed();
        out.println("g " + slot + " " + write(stack));
        player.inventory.setInventorySlotContents(slot, stack);
        result();
    }

    // ---- results

    private int property(int index) {
        Container c = container();
        if (c instanceof ContainerEnchantment) {
            ContainerEnchantment e = (ContainerEnchantment) c;
            return index < 3 ? e.enchantLevels[index] : index == 3 ? e.xpSeed : index < 7 ? e.field_178151_h[index - 4] : 0;
        }
        if (c instanceof ContainerRepair) {
            return index == 0 ? ((ContainerRepair) c).maximumCost : 0;
        }
        if (c instanceof ContainerFurnace || c instanceof ContainerBrewingStand || c instanceof ContainerBeacon) {
            return c.getSlot(0).inventory.getField(index);
        }
        return 0;
    }

    void result() throws Crash {
        if (player.openContainer instanceof ContainerRepair && longName(player.openContainer.getSlot(0).getStack())) {
            throw new Crash(null);
        }
        List<String> packets = client.drain();
        if (!packets.isEmpty()) {
            StringBuilder line = new StringBuilder("P");
            for (String packet : packets) {
                line.append(' ').append(packet);
            }
            out.println(line);
        }
        Container c = container();
        String now = player.openContainer.windowId + " " + c.inventorySlots.size();
        if (!now.equals(window)) {
            window = now;
            out.println("w " + now);
        }
        while (slots.size() > c.inventorySlots.size()) {
            slots.remove(slots.size() - 1);
        }
        for (int i = 0; i < c.inventorySlots.size(); i++) {
            String text = write(c.getSlot(i).getStack());
            if (i >= slots.size()) {
                slots.add("-");
            }
            if (!text.equals(slots.get(i))) {
                slots.set(i, text);
                out.println("s " + i + " " + text);
            }
        }
        for (int i = 0; i < 40; i++) {
            String text = write(player.inventory.getStackInSlot(i));
            if (!text.equals(inventory[i])) {
                inventory[i] = text;
                out.println("i " + i + " " + text);
            }
            ItemStack stack = player.inventory.getStackInSlot(i);
            int animation = stack == null ? 0 : stack.animationsToGo;
            if (animation != animations[i]) {
                animations[i] = animation;
                out.println("m " + i + " " + animation);
            }
        }
        String held = write(player.inventory.getItemStack());
        if (!held.equals(carried)) {
            carried = held;
            out.println("c " + held);
        }
        for (int i = 0; i < 16; i++) {
            int value = property(i);
            if (value != properties[i]) {
                properties[i] = value;
                out.println("q " + i + " " + value);
            }
        }
        if (player.inventory.currentItem != selected) {
            selected = player.inventory.currentItem;
            out.println("h " + selected);
        }
        int kind = screenKind();
        if (kind != shown) {
            shown = kind;
            out.println("z " + kind);
        }
        String lines = signLines();
        if (!lines.equals(signText)) {
            signText = lines;
            out.println("G " + lines);
        }
        resultOfHands();
        out.println(".");
    }

    private String signText = "-";

    // ---- GuiEditSign

    private static String hex(String text) {
        StringBuilder line = new StringBuilder();
        for (byte b : text.getBytes(java.nio.charset.StandardCharsets.UTF_8)) {
            line.append(String.format("%02x", b));
        }
        return line.length() == 0 ? "-" : line.toString();
    }

    private static TileEntitySign editing() throws Crash {
        try {
            GuiScreen screen = Client188.MC.currentScreen;
            return screen instanceof GuiEditSign ? (TileEntitySign) Client188.field(GuiEditSign.class, "tileSign").get(screen) : null;
        } catch (Exception e) {
            throw new Crash(e);
        }
    }

    private static String signLines() throws Crash {
        TileEntitySign sign = editing();
        if (sign == null) {
            return "-";
        }
        StringBuilder line = new StringBuilder(sign.getPos().getX() + " " + sign.getPos().getY() + " " + sign.getPos().getZ());
        for (IChatComponent text : sign.signText) {
            line.append(' ').append(hex(IChatComponent.Serializer.componentToJson(text)));
        }
        return line.toString();
    }

    private IChatComponent signComponent(int depth) {
        IChatComponent component = chance(0.85) ? new ChatComponentText(chance(0.2) ? "" : signWord(8))
            : new ChatComponentTranslation("gui.done", chance(0.5) ? new Object[0] : new Object[] {signWord(3), new ChatComponentText(signWord(2))});
        if (chance(0.3)) {
            component.getChatStyle().setColor(EnumChatFormatting.values()[random.nextInt(16)]);
        }
        if (chance(0.2)) {
            component.getChatStyle().setBold(chance(0.5));
        }
        if (depth < 2 && chance(0.2)) {
            component.appendSibling(signComponent(depth + 1));
        }
        return component;
    }

    private static final String SIGN_CHARS = "aZ09 <>&='\"\\/\u00e8\u20ac\u2028\u2029\ud83d\ude00\u007e";

    private String signWord(int most) {
        StringBuilder text = new StringBuilder();
        for (int i = random.nextInt(most + 1); i > 0; i--) {
            int at = random.nextInt(SIGN_CHARS.length());
            if (Character.isLowSurrogate(SIGN_CHARS.charAt(at))) {
                at--;
            }
            text.append(SIGN_CHARS.charAt(at));
            if (Character.isHighSurrogate(SIGN_CHARS.charAt(at))) {
                text.append(SIGN_CHARS.charAt(at + 1));
            }
        }
        return text.toString();
    }

    /** S36 and S33 for the place, or what the screen does when it is up */
    void sign(BlockPos at) throws Exception {
        GuiScreen screen = Client188.MC.currentScreen;
        if (screen instanceof GuiEditSign && chance(0.85)) {
            Method type = GuiEditSign.class.getDeclaredMethod("keyTyped", char.class, int.class);
            type.setAccessible(true);
            reseed();
            if (chance(0.15)) {
                out.println("f 0");
                if (chance(0.5)) {
                    type.invoke(screen, '\033', 1);
                } else {
                    Method action = GuiEditSign.class.getDeclaredMethod("actionPerformed", GuiButton.class);
                    action.setAccessible(true);
                    action.invoke(screen, Client188.field(GuiEditSign.class, "doneBtn").get(screen));
                }
                result();
                return;
            }
            if (chance(0.3)) {
                type.invoke(screen, '\0', chance(0.5) ? 200 : 208);
            } else if (chance(0.2)) {
                type.invoke(screen, '\b', 14);
            } else {
                for (char c : signWord(3).toCharArray()) {
                    type.invoke(screen, c, 30);
                }
            }
            // every key makes a plain text of the line it ends on, and the arrows leave one behind
            int line = Client188.field(GuiEditSign.class, "editLine").getInt(screen);
            out.println("y " + line + " " + hex(editing().signText[line].getUnformattedText()));
            result();
            return;
        }
        PacketBuffer body = buffer();
        TileEntitySign open = editing();
        if (open != null && chance(0.5)) {
            at = open.getPos();
        }
        if (client.world.getTileEntity(at) instanceof TileEntitySign && chance(0.5)) {
            body.writeBlockPos(at);
            for (int i = 0; i < 4; i++) {
                body.writeChatComponent(signComponent(0));
            }
            packet(0x33, body);
            return;
        }
        if (client.world.getTileEntity(at) instanceof TileEntitySign) {
            client.world.getTileEntity(at).getBlockType(); // its renderer asked long ago
        }
        body.writeBlockPos(at);
        packet(0x36, body);
    }

    private int shown;

    /** Mc188Screen */
    private int screenKind() {
        GuiScreen screen = client.MC.currentScreen;
        if (screen instanceof Client188.OtherScreen && ((Client188.OtherScreen) screen).kind >= Client188.OtherScreen.CHAT) {
            return ((Client188.OtherScreen) screen).kind == Client188.OtherScreen.CHAT ? 5 : 6;
        }
        return screen instanceof GuiEditSign ? 9 : screen instanceof GuiDownloadTerrain ? 1
            : screen instanceof GuiContainer ? screen == stale ? 2 : screen instanceof GuiContainerCreative ? 4
                : screen instanceof GuiInventory ? 3 : 2
            : player.getHealth() <= 0.0F ? 7 : player.isPlayerSleeping() ? 8 : 0;
    }

    /** A screen of the application's, or none again */
    void show(int kind) throws Exception {
        GuiScreen screen = client.MC.currentScreen;
        if (screen instanceof Client188.OtherScreen ? false : kind == 0 || screenKind() != 0 || screen != null) {
            return;
        }
        reseed();
        out.println("f " + (kind == 0 ? 0 : kind == Client188.OtherScreen.CHAT ? 5 : 6));
        client.MC.displayGuiScreen(kind == 0 ? null : new Client188.OtherScreen(kind));
        result();
    }

    /** What HandsOracle adds to the result. */
    void resultOfHands() throws Crash {
    }

    // ---- a case

    private void step() throws Exception {
        int windowId = player.openContainer.windowId;
        GuiScreen screen = screen();
        if (chance(0.006)) {
            joinGame();
        } else if (chance(0.01)) {
            respawn(random.nextInt(3) - 1);
        } else if (chance(0.01)) {
            position();
        }
        switch (random.nextInt(40)) {
            case 0:
            case 1: {
                openWindow();
                windowItems(player.openContainer.windowId, contents(size() + (chance(0.03) ? 1 : 0), 0.4));
                break;
            }
            case 2:
                close();
                if (chance(0.5)) {
                    openInventory();
                }
                break;
            case 3:
                openInventory();
                break;
            case 4:
                setSlot(chance(0.9) ? windowId : random.nextInt(256) - 128,
                    chance(0.98) ? random.nextInt(size()) : random.nextInt(400) - 100, stack(0.2));
                break;
            case 5:
                setSlot(0, chance(0.5) ? 36 + random.nextInt(9) : random.nextInt(45), stack(0.2));
                break;
            case 6:
                setSlot(-1, random.nextInt(10) - 5, stack(0.3));
                break;
            case 7:
                windowItems(0, contents(45, 0.5));
                break;
            case 8: {
                PacketBuffer body = buffer();
                body.writeByte(chance(0.9) ? windowId : random.nextInt(256));
                body.writeShort(chance(0.9) ? random.nextInt(8) : random.nextInt(16));
                body.writeShort(chance(0.7) ? random.nextInt(40) : random.nextInt());
                packet(0x31, body);
                break;
            }
            case 9: {
                PacketBuffer body = buffer();
                body.writeByte(chance(0.7) ? windowId : chance(0.5) ? 0 : random.nextInt(256));
                body.writeShort(random.nextInt());
                body.writeBoolean(chance(0.3));
                packet(0x32, body);
                break;
            }
            case 10: {
                PacketBuffer body = buffer();
                body.writeByte(random.nextInt(12) - 1);
                packet(0x09, body);
                break;
            }
            case 11:
                if (chance(0.3)) {
                    PacketBuffer body = buffer();
                    body.writeByte(random.nextInt(256));
                    packet(0x2E, body);
                } else {
                    give(random.nextInt(40), stack(0.2));
                }
                break;
            case 12:
                if (chance(0.5)) {
                    gameMode(random.nextInt(4));
                } else {
                    level(random.nextInt(60));
                }
                break;
            case 13:
            case 14:
                craft(0, 2);
                break;
            case 15:
            case 16:
            case 17:
            case 18:
            case 19:
                if (screen instanceof GuiRepair) {
                    repair(windowId);
                } else if (screen instanceof GuiMerchant) {
                    trades(windowId);
                    trade(random.nextInt(6));
                } else if (player.openContainer instanceof ContainerEnchantment) {
                    for (int i = 0; i < 3; i++) {
                        PacketBuffer body = buffer();
                        body.writeByte(windowId);
                        body.writeShort(i);
                        body.writeShort(random.nextInt(31));
                        packet(0x31, body);
                    }
                    enchant(random.nextInt(3));
                } else if (screen instanceof GuiContainerCreative) {
                    creativeItem(stack(0.1), chance(0.5) ? random.nextInt(2) : random.nextInt(9), random.nextInt(5));
                } else if (screen instanceof GuiBeacon && chance(0.2)) {
                    beacon(random.nextInt(24), random.nextInt(24));
                } else if (size() == 46) {
                    craft(windowId, 3);
                } else {
                    randomClick();
                }
                break;
            case 20: {
                PacketBuffer body = buffer();
                body.writeVarIntToBuffer(random.nextInt(4));
                body.writeByte(random.nextInt(6));
                body.writeVarIntToBuffer(0);
                body.writeByte(0);
                packet(0x34, body);
                break;
            }
            case 22:
                sign(new BlockPos(random.nextInt(16), 60 + random.nextInt(8), random.nextInt(16)));
                break;
            case 21:
                trade(random.nextInt(6));
                rename(text());
                enchant(random.nextInt(3));
                break;
            default:
                randomClick();
                break;
        }
    }

    private void run(int steps) throws Exception {
        try {
            begin();
            windowItems(0, contents(45, 0.5));
            level(random.nextInt(60));
            if (chance(0.3)) {
                gameMode(1);
            }
            if (chance(0.7)) {
                openWindow();
                windowItems(player.openContainer.windowId, contents(size(), 0.4));
            }
            for (int i = 0; i < steps; i++) {
                step();
            }
        } catch (Crash e) {
            // the real client ends here too, unless the case stops for a long name
            crashes++;
            if (System.getenv("ORACLE_CRASHES") != null && e.getCause() != null) {
                e.getCause().printStackTrace();
            }
        }
    }

    static int crashes;

    public static void main(String[] args) throws Exception {
        long first = Long.parseLong(args[0]);
        int count = Integer.parseInt(args[1]);
        int steps = Integer.parseInt(args[2]);
        PrintWriter out = new PrintWriter(new BufferedWriter(new OutputStreamWriter(STDOUT, "US-ASCII"), 1 << 16));
        out.println("mc188inventory 1");
        new Client188();
        for (Item item : Item.itemRegistry) {
            ALL.add(item);
        }
        for (int i = 0; i < count; i++) {
            new InventoryOracle(first + i, out).run(steps);
        }
        out.println("end");
        out.flush();
        System.err.println(crashes + " cases ended in a crash of the client");
    }
}
