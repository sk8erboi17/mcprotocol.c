/*
 * Writes the GENERATED regions of tests/medium_inventory_test.c: every
 * expected value of that test that comes from Mojang code, computed by the
 * 26.3 classes run headless. run.sh compiles and runs it against the 26.3
 * classpath (never committed); the argument is the file the regions go to,
 * in the order they appear in the test (stdout is the game's log).
 *
 * Only classes of the external 26.3 classpath are driven here; no Mojang
 * code is copied. What needs a running Minecraft (the ClientPacketListener
 * and ClientConfigurationPacketListenerImpl handlers, MenuScreens,
 * LocalPlayer) is restated in a few lines by Client, each naming the
 * Mojang method it stands for.
 *
 * A test function of the C test starts from a new McInventory; each section
 * below starts from a new Client (a new Inventory, InventoryMenu and
 * ItemCooldowns, no tags, no recipes) and replays the steps of that function
 * that change the state, so the outcome of every packet (applied, ignored,
 * rejected by the codec, rejected by the handler) is the one Mojang's code
 * gives in that state. A packet maps to an McErrorCode as the C code reports
 * it: the codec throws or the handler throws -> MC_ERROR_INVALID_PACKET_BODY,
 * the codec leaves bytes unread -> MC_ERROR_TRAILING_BYTES (PacketDecoder),
 * otherwise MC_ERROR_NONE. The malformed bodies the test invents are
 * assembled here byte by byte, with the registry ids they need taken from
 * the registries.
 */

import io.netty.buffer.ByteBuf;
import io.netty.buffer.Unpooled;
import it.unimi.dsi.fastutil.ints.IntArrayList;
import it.unimi.dsi.fastutil.ints.IntList;
import it.unimi.dsi.fastutil.objects.Object2IntMap;
import java.lang.reflect.Constructor;
import java.lang.reflect.Field;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HexFormat;
import java.util.LinkedHashMap;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Map;
import java.util.Optional;
import java.util.Set;
import java.util.TreeMap;
import java.util.function.Consumer;
import net.minecraft.SharedConstants;
import net.minecraft.client.multiplayer.ClientRecipeContainer;
import net.minecraft.client.multiplayer.RegistryDataCollector;
import net.minecraft.core.Holder;
import net.minecraft.core.HolderLookup;
import net.minecraft.core.HolderSet;
import net.minecraft.core.MappedRegistry;
import net.minecraft.core.RegistrationInfo;
import net.minecraft.core.Registry;
import net.minecraft.core.RegistryAccess;
import net.minecraft.core.RegistrySynchronization;
import net.minecraft.core.component.DataComponentInitializers;
import net.minecraft.core.component.DataComponentMap;
import net.minecraft.core.component.DataComponentPatch;
import net.minecraft.core.component.DataComponents;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.core.registries.Registries;
import net.minecraft.data.registries.VanillaRegistries;
import net.minecraft.nbt.CompoundTag;
import net.minecraft.network.RegistryFriendlyByteBuf;
import net.minecraft.network.chat.Component;
import net.minecraft.network.codec.StreamCodec;
import net.minecraft.network.protocol.common.ClientboundUpdateTagsPacket;
import net.minecraft.network.protocol.configuration.ClientboundRegistryDataPacket;
import net.minecraft.network.protocol.configuration.ClientboundUpdateEnabledFeaturesPacket;
import net.minecraft.network.protocol.game.ClientboundContainerClosePacket;
import net.minecraft.network.protocol.game.ClientboundContainerSetContentPacket;
import net.minecraft.network.protocol.game.ClientboundContainerSetDataPacket;
import net.minecraft.network.protocol.game.ClientboundContainerSetSlotPacket;
import net.minecraft.network.protocol.game.ClientboundCooldownPacket;
import net.minecraft.network.protocol.game.ClientboundMerchantOffersPacket;
import net.minecraft.network.protocol.game.ClientboundOpenScreenPacket;
import net.minecraft.network.protocol.game.ClientboundSetCursorItemPacket;
import net.minecraft.network.protocol.game.ClientboundSetHeldSlotPacket;
import net.minecraft.network.protocol.game.ClientboundSetPlayerInventoryPacket;
import net.minecraft.network.protocol.game.ClientboundUpdateRecipesPacket;
import net.minecraft.resources.Identifier;
import net.minecraft.resources.ResourceKey;
import net.minecraft.server.Bootstrap;
import net.minecraft.tags.ItemTags;
import net.minecraft.tags.TagKey;
import net.minecraft.tags.TagLoader;
import net.minecraft.tags.TagNetworkSerialization;
import net.minecraft.util.RandomSource;
import net.minecraft.util.Unit;
import net.minecraft.world.Container;
import net.minecraft.world.SimpleContainer;
import net.minecraft.world.entity.EntityEquipment;
import net.minecraft.world.entity.EquipmentSlot;
import net.minecraft.world.entity.player.Inventory;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.flag.FeatureFlag;
import net.minecraft.world.flag.FeatureFlagSet;
import net.minecraft.world.flag.FeatureFlags;
import net.minecraft.world.inventory.AbstractContainerMenu;
import net.minecraft.world.inventory.DataSlot;
import net.minecraft.world.inventory.InventoryMenu;
import net.minecraft.world.inventory.MenuType;
import net.minecraft.world.inventory.MerchantMenu;
import net.minecraft.world.inventory.SimpleContainerData;
import net.minecraft.world.inventory.Slot;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemCooldowns;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.ItemStackTemplate;
import net.minecraft.world.item.Items;
import net.minecraft.world.item.component.UseCooldown;
import net.minecraft.world.item.component.UseEffects;
import net.minecraft.world.item.crafting.Ingredient;
import net.minecraft.world.item.crafting.RecipePropertySet;
import net.minecraft.world.item.crafting.SelectableRecipe;
import net.minecraft.world.item.crafting.StonecutterRecipe;
import net.minecraft.world.item.crafting.display.SlotDisplay;
import net.minecraft.world.item.enchantment.Enchantment;
import net.minecraft.world.item.enchantment.ItemEnchantments;
import net.minecraft.world.item.equipment.Equippable;
import net.minecraft.world.item.trading.ItemCost;
import net.minecraft.world.item.trading.MerchantOffer;
import net.minecraft.world.item.trading.MerchantOffers;
import org.apache.commons.lang3.mutable.MutableFloat;

// HolderSet.emptyNamed, Ingredient.items and Item.builtInRegistryHolder are
// marked deprecated for use outside registry code; this is such a use
@SuppressWarnings("deprecation")
public final class InventoryUnitOracle {
    static final String RUN_SH = "tools/unit_oracle/inventory/run.sh";
    static final int WIDTH = 100;     /* longest line written */
    static final int HEX_PIECE = 64;  /* hex digits per string literal piece */
    static final HexFormat HEX = HexFormat.of();
    static final StringBuilder OUT = new StringBuilder();

    /* the static registries (BuiltInRegistries): what the item stack and
     * packet codecs of a client read for items, components, menus */
    static RegistryAccess access;
    /* the vanilla world registries (enchantments) */
    static HolderLookup.Provider world;
    /* the item ids the test names, by id */
    static final Map<Integer, String> ITEM_NAMES = new TreeMap<>();

    public static void main(final String[] args) throws java.io.IOException {
        if (args.length != 1) {
            throw new IllegalArgumentException("usage: InventoryUnitOracle <output file>");
        }
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        world = VanillaRegistries.createWorldLookup();
        BuiltInRegistries.DATA_COMPONENT_INITIALIZERS.build(world).forEach(DataComponentInitializers.PendingComponents::apply);
        access = RegistryAccess.fromRegistryOfRegistries(BuiltInRegistries.REGISTRY);
        for (Item item : List.of(Items.AIR, Items.STONE, Items.GRANITE, Items.DIRT, Items.OAK_PLANKS, Items.OAK_LOG,
            Items.STONE_SLAB, Items.CARVED_PUMPKIN, Items.SADDLE, Items.ELYTRA, Items.WOLF_ARMOR, Items.EMERALD,
            Items.DIAMOND_SWORD, Items.BREAD, Items.NETHERITE_BOOTS, Items.ENDER_PEARL, Items.SHIELD, Items.TRIDENT)) {
            ITEM_NAMES.put(BuiltInRegistries.ITEM.getId(item), "ID_" + BuiltInRegistries.ITEM.getKey(item).getPath().toUpperCase());
        }

        ids();
        stackBasics();
        stackDecode();
        identifiers();
        inventory();
        cooldowns();
        playerPackets();
        merchantOffers();
        tagsAndRecipes();
        configuration();
        equipment();
        menuPaths();
        // a file: the game's logger writes to stdout
        java.nio.file.Files.writeString(java.nio.file.Path.of(args[0]), OUT, StandardCharsets.UTF_8);
    }

    // ------------------------------------------------------------ sections

    static void ids() {
        begin("ids");
        comment("26.3 item registry ids (BuiltInRegistries.ITEM.getId)");
        ITEM_NAMES.forEach((id, name) -> line("#define " + name + " " + id));
        InventoryMenu menu = new Client().inventoryMenu;
        comment("InventoryMenu: its containerId, slots.size() and number of DataSlots");
        define("INV_INVENTORY_MENU_ID", Integer.toString(menu.containerId), null);
        define("INV_INVENTORY_MENU_SLOTS", Integer.toString(menu.slots.size()), null);
        define("INV_INVENTORY_MENU_DATA_SLOTS", Integer.toString(dataSlots(menu)), null);
        end();
    }

    static void stackBasics() {
        begin("ItemStack");
        ItemStack stone5 = new ItemStack(Items.STONE, 5);
        comment("ItemStack.OPTIONAL_STREAM_CODEC (ENC) and OPTIONAL_UNTRUSTED_STREAM_CODEC (_UNTRUSTED) as hex");
        define("INV_EMPTY_MAX_STACK_SIZE", Integer.toString(ItemStack.EMPTY.getMaxStackSize()), "ItemStack.EMPTY.getMaxStackSize()");
        defineHex("INV_ENC_EMPTY", enc(ItemStack.EMPTY), "ItemStack.EMPTY");
        defineHex("INV_ENC_EMPTY_UNTRUSTED", encUntrusted(ItemStack.EMPTY), null);
        defineHex("INV_ENC_STONE_X5", enc(stone5), "new ItemStack(STONE, 5)");
        defineHex("INV_ENC_STONE_X5_UNTRUSTED", encUntrusted(stone5), null);
        defineHex("INV_ENC_STONE_X127", enc(new ItemStack(Items.STONE, 127)), null);
        defineHex("INV_ENC_STONE_X300", enc(new ItemStack(Items.STONE, 300)), null);
        defineHex("INV_PATCH_EMPTY", patch(DataComponentPatch.EMPTY), "DataComponentPatch.STREAM_CODEC of EMPTY");
        comment("ItemStack.isEmpty()");
        define("INV_IS_EMPTY_AIR_X5", bool(new ItemStack(Items.AIR, 5).isEmpty()), null);
        define("INV_IS_EMPTY_STONE_X0", bool(new ItemStack(Items.STONE, 0).isEmpty()), null);
        define("INV_IS_EMPTY_STONE_X_MINUS_3", bool(new ItemStack(Items.STONE, -3).isEmpty()), null);

        comment("ItemStack.split(amount) of a stone stack: the count taken and the count left");
        line("static const struct {");
        line("    int32_t count, amount, taken, left;");
        line("} INV_SPLITS[] = {");
        int[][] splits = {{64, 10}, {5, 100}, {5, 0}, {5, -3}, {1, 1}, {0, 3}};
        List<String> rows = new ArrayList<>();
        for (int[] split : splits) {
            ItemStack stack = new ItemStack(Items.STONE, split[0]);
            ItemStack taken = stack.split(split[1]);
            rows.add("{ " + split[0] + ", " + split[1] + ", " + taken.getCount() + ", " + stack.getCount() + " }");
        }
        tableRows(rows, null);

        comment("ItemStack.copyWithCount of stone x5");
        define("INV_COPY_WITH_COUNT_0_IS_EMPTY", bool(stone5.copyWithCount(0).isEmpty()), null);
        ItemStack copy70 = stone5.copyWithCount(70);
        define("INV_COPY_WITH_COUNT_70_ITEM", itemRef(copy70), null);
        define("INV_COPY_WITH_COUNT_70_COUNT", Integer.toString(copy70.getCount()), null);

        ItemStack stone3 = new ItemStack(Items.STONE, 3);
        ItemStack dirt3 = new ItemStack(Items.DIRT, 3);
        ItemStack air4 = new ItemStack(Items.AIR, 4);
        comment("isSameItemSameComponents (SISC), matches, isSameItem; air x4 is item 0 with a count");
        define("INV_SISC_STONE3_STONE5", bool(ItemStack.isSameItemSameComponents(stone3, stone5)), null);
        define("INV_SISC_STONE3_DIRT3", bool(ItemStack.isSameItemSameComponents(stone3, dirt3)), null);
        define("INV_SISC_EMPTY_AIR4", bool(ItemStack.isSameItemSameComponents(ItemStack.EMPTY, air4)), null);
        define("INV_SISC_STONE3_EMPTY", bool(ItemStack.isSameItemSameComponents(stone3, ItemStack.EMPTY)), null);
        define("INV_MATCHES_STONE3_COPY", bool(ItemStack.matches(stone3, stone3.copy())), null);
        define("INV_MATCHES_STONE3_STONE5", bool(ItemStack.matches(stone3, stone5)), null);
        define("INV_SAME_ITEM_STONE3_STONE5", bool(ItemStack.isSameItem(stone3, stone5)), null);
        define("INV_SAME_ITEM_EMPTY_AIR4", bool(ItemStack.isSameItem(ItemStack.EMPTY, air4)), null);
        define("INV_AIR4_MAX_STACK_SIZE", Integer.toString(air4.getMaxStackSize()), null);

        comment("patched stacks: DataComponentPatch.STREAM_CODEC of the patch (PATCH), the stack encodings");
        ItemStack max99 = new ItemStack(Items.STONE, 70);
        max99.set(DataComponents.MAX_STACK_SIZE, 99);
        defineHex("INV_PATCH_MAX_STACK_99", patch(max99), "set(MAX_STACK_SIZE, 99)");
        defineHex("INV_ENC_STONE_X70_MAX_STACK_99", enc(max99), null);
        defineHex("INV_ENC_STONE_X70_MAX_STACK_99_UNTRUSTED", encUntrusted(max99), null);
        define("INV_MAX_STACK_STONE_X70_MAX_STACK_99", Integer.toString(max99.getMaxStackSize()), null);
        ItemStack named = new ItemStack(Items.STONE, 3);
        named.set(DataComponents.CUSTOM_NAME, Component.literal("x"));
        defineHex("INV_PATCH_NAMED_X", patch(named), "set(CUSTOM_NAME, Component.literal(\"x\"))");
        defineHex("INV_ENC_STONE_X3_NAMED_X", enc(named), null);
        defineHex("INV_ENC_STONE_X3_NAMED_X_UNTRUSTED", encUntrusted(named), null);
        define("INV_SISC_STONE3_NAMED", bool(ItemStack.isSameItemSameComponents(stone3, named)), null);
        ItemStack namedCopy = named.copy();
        define("INV_SISC_NAMED_COPY", bool(ItemStack.isSameItemSameComponents(named, namedCopy)), null);
        define("INV_MATCHES_NAMED_COPY", bool(ItemStack.matches(named, namedCopy)), null);
        ItemStack multi = swordMulti();
        defineHex("INV_PATCH_SWORD_MULTI", patch(multi), "damage 3, name \"x\", repair cost 5, !tool");
        defineHex("INV_ENC_SWORD_MULTI", enc(multi), null);
        defineHex("INV_ENC_SWORD_MULTI_UNTRUSTED", encUntrusted(multi), null);
        ItemStack noMaxDamage = new ItemStack(Items.DIAMOND_SWORD);
        noMaxDamage.remove(DataComponents.MAX_DAMAGE);
        defineHex("INV_PATCH_NO_MAX_DAMAGE", patch(noMaxDamage), "remove(MAX_DAMAGE)");
        defineHex("INV_ENC_SWORD_NO_MAX_DAMAGE", enc(noMaxDamage), null);
        defineHex("INV_ENC_SWORD_NO_MAX_DAMAGE_UNTRUSTED", encUntrusted(noMaxDamage), null);
        ItemStack noMaxStack = new ItemStack(Items.STONE);
        noMaxStack.remove(DataComponents.MAX_STACK_SIZE);
        defineHex("INV_PATCH_NO_MAX_STACK", patch(noMaxStack), "remove(MAX_STACK_SIZE)");
        define("INV_MAX_STACK_STONE_NO_MAX_STACK", Integer.toString(noMaxStack.getMaxStackSize()), null);
        define("INV_MAX_STACK_ENDER_PEARL_X16", Integer.toString(new ItemStack(Items.ENDER_PEARL, 16).getMaxStackSize()), null);
        end();
    }

    static void stackDecode() {
        begin("ItemStack decode");
        String sword = varint(itemId(Items.DIAMOND_SWORD)), stone = varint(itemId(Items.STONE));
        String damage = varint(typeId(DataComponents.DAMAGE)), repairCost = varint(typeId(DataComponents.REPAIR_COST));
        String tool = varint(typeId(DataComponents.TOOL)), maxStackSize = varint(typeId(DataComponents.MAX_STACK_SIZE));

        comment("ItemStack.OPTIONAL_STREAM_CODEC.decode, then OPTIONAL_STREAM_CODEC.encode of the result; out NULL: decode throws");
        line("static const struct {");
        line("    const char *in, *out;");
        line("} INV_DECODE_PLAIN[] = {");
        String[][] plain = {
            {enc(new ItemStack(Items.STONE, 5)), "stone x5"},
            {enc(ItemStack.EMPTY), "EMPTY"},
            {varint(-1), "count -1"},
            {"05" + varint(itemId(Items.AIR)) + "0000", "air x5"},
            {"05" + stone + "0001" + damage, "stone x5 removing DAMAGE, a type stone lacks"},
            {"01" + varint(BuiltInRegistries.ITEM.size()) + "0000", "item id past the item registry"},
            {"01" + stone + "0100" + varint(BuiltInRegistries.DATA_COMPONENT_TYPE.size()) + "00", "component type past the registry"},
            {"01" + sword + varint(Integer.MAX_VALUE) + "01" + damage, "2147483647 added + 1 removed wraps negative"},
        };
        List<String> rows = new ArrayList<>();
        List<String> notes = new ArrayList<>();
        for (String[] entry : plain) {
            Decoded<ItemStack> decoded = decode(access, ItemStack.OPTIONAL_STREAM_CODEC, entry[0]);
            String out;
            if (decoded.error() != null) {
                out = "NULL";
            } else {
                requireConsumed(decoded, entry[0]);
                out = quote(enc(decoded.value()));
            }
            rows.add("{ " + quote(entry[0]) + ", " + out + " }");
            notes.add(entry[1]);
        }
        tableRows(rows, notes);

        comment("decodes that normalize removals against the prototype");
        String negPos = "01" + sword + varint(-1) + "02" + damage + repairCost;
        defineHex("INV_DECODE_NEGPOS_IN", negPos, "-1 added + 2 removed");
        defineHex("INV_DECODE_NEGPOS_OUT", enc(decodeOk(negPos)), null);
        ItemStack noMaxStack = new ItemStack(Items.STONE);
        noMaxStack.remove(DataComponents.MAX_STACK_SIZE);
        String noMax = enc(noMaxStack);
        defineHex("INV_DECODE_NO_MAX_STACK_IN", noMax, "stone x1, remove(MAX_STACK_SIZE)");
        defineHex("INV_DECODE_NO_MAX_STACK_OUT", enc(decodeOk(noMax)), null);

        comment("decode, then OPTIONAL_STREAM_CODEC, OPTIONAL_UNTRUSTED_STREAM_CODEC and getMaxStackSize() of the result");
        ItemStack max99 = new ItemStack(Items.STONE, 70);
        max99.set(DataComponents.MAX_STACK_SIZE, 99);
        ItemStack noMaxDamage = new ItemStack(Items.DIAMOND_SWORD);
        noMaxDamage.remove(DataComponents.MAX_DAMAGE);
        String damage5Repair2 = "01" + sword + "0200" + damage + "05" + repairCost + "02";
        String[][] cases = {
            {"01" + sword + "0100" + maxStackSize + "01", "MAX_STACK_SIZE 1, the prototype value"},
            {"01" + sword + "0201" + damage + "0a" + damage + "05" + damage, "DAMAGE 10, DAMAGE 5, !DAMAGE"},
            {damage5Repair2, "DAMAGE 5, REPAIR_COST 2"},
            {"01" + sword + "02" + varint(-1) + damage + "05" + repairCost + "02", "2 added, -1 removed"},
            {enc(swordMulti()), "damage 3, name \"x\", repair cost 5, !tool"},
            {"01" + sword + "0302" + repairCost + "05" + damage + "03" + damage + "00" + tool + damage,
                "REPAIR_COST 5, DAMAGE 3, DAMAGE 0, !TOOL, !DAMAGE"},
            {enc(max99), "stone x70, MAX_STACK_SIZE 99"},
            {enc(new ItemStack(Items.ENDER_PEARL, 16)), "ender pearl x16"},
            {enc(noMaxDamage), "!MAX_DAMAGE"},
        };
        line("static const struct {");
        line("    const char *in, *out, *untrusted;");
        line("    int32_t max;");
        line("} INV_DECODE_CASES[] = {");
        rows = new ArrayList<>();
        notes = new ArrayList<>();
        for (String[] entry : cases) {
            ItemStack decoded = decodeOk(entry[0]);
            rows.add("{ " + quote(entry[0]) + ", " + quote(enc(decoded)) + ", " + quote(encUntrusted(decoded)) + ", "
                + decoded.getMaxStackSize() + " }");
            notes.add(entry[1]);
        }
        tableRows(rows, notes);

        comment("isSameItemSameComponents of two decoded stacks");
        ItemStack noDamage = new ItemStack(Items.DIAMOND_SWORD);
        noDamage.remove(DataComponents.DAMAGE);
        String[][] pairs = {
            {damage5Repair2, enc(swordMulti()), "sisc damage5+repair2 vs multi"},
            {"01" + sword + "0201" + damage + "0a" + damage + "05" + damage, enc(noDamage), "sisc of equal normalized patches"},
            {"01" + sword + "0100" + maxStackSize + "01", enc(noMaxDamage), "sisc maxdefault vs !max_damage"},
            {enc(new ItemStack(Items.STONE, 5)), enc(max99), "sisc plain vs max99"},
        };
        line("static const struct {");
        line("    const char *a, *b, *name;");
        line("    bool sisc;");
        line("} INV_DECODE_SISC[] = {");
        rows = new ArrayList<>();
        for (String[] pair : pairs) {
            boolean sisc = ItemStack.isSameItemSameComponents(decodeOk(pair[0]), decodeOk(pair[1]));
            rows.add("{ " + quote(pair[0]) + ", " + quote(pair[1]) + ", " + quote(pair[2]) + ", " + bool(sisc) + " }");
        }
        tableRows(rows, null);
        end();
    }

    static void identifiers() {
        begin("Identifier");
        comment("Identifier.parse(in).toString(); out NULL: parse throws");
        line("static const struct {");
        line("    const char *in, *out;");
        line("} INV_IDENTIFIERS[] = {");
        List<String> rows = new ArrayList<>();
        for (String in : List.of("ender_pearl", ":foo", "Foo", "a:b:c", "..:x", ".:x", "minecraft:", "my-ns.x_1:path/to.thing-2",
            "ns:pa th", "")) {
            String out;
            try {
                out = quote(Identifier.parse(in).toString());
            } catch (RuntimeException e) {
                out = "NULL";
            }
            rows.add("{ " + quote(in) + ", " + out + " }");
        }
        tableRows(rows, null);
        end();
    }

    static void inventory() {
        begin("Inventory");
        Client client = new Client();
        Inventory inventory = client.inventory;
        ItemStack shield = new ItemStack(Items.SHIELD);
        comment("Inventory.setItem / getItem; ACCEPTED: setItem does not throw");
        inventory.setItem(40, shield);
        define("INV_GET_ITEM_40_AFTER_SET_SHIELD", itemRef(inventory.getItem(40)), null);
        define("INV_SET_ITEM_43_ACCEPTED", bool(!throwsOn(() -> inventory.setItem(43, shield))), null);
        define("INV_SET_ITEM_MINUS_1_ACCEPTED", bool(!throwsOn(() -> inventory.setItem(-1, shield))), null);
        comment("Inventory.getSelectedSlot() after setSelectedSlot(n) (3, then 9 and -1, which throw)");
        throwsOn(() -> inventory.setSelectedSlot(3));
        define("INV_SELECTED_AFTER_SET_3", Integer.toString(inventory.getSelectedSlot()), null);
        throwsOn(() -> inventory.setSelectedSlot(9));
        define("INV_SELECTED_AFTER_SET_9", Integer.toString(inventory.getSelectedSlot()), null);
        throwsOn(() -> inventory.setSelectedSlot(-1));
        define("INV_SELECTED_AFTER_SET_MINUS_1", Integer.toString(inventory.getSelectedSlot()), null);
        comment("Inventory.removeFromSelected with stone x10 in the selected slot 3");
        inventory.setItem(3, new ItemStack(Items.STONE, 10));
        ItemStack one = inventory.removeFromSelected(false);
        define("INV_REMOVE_ONE_COUNT", Integer.toString(one.getCount()), "removeFromSelected(false)");
        define("INV_REMOVE_ONE_LEFT", Integer.toString(inventory.getItem(3).getCount()), null);
        ItemStack all = inventory.removeFromSelected(true);
        define("INV_REMOVE_ALL_COUNT", Integer.toString(all.getCount()), "removeFromSelected(true)");
        define("INV_REMOVE_ALL_LEAVES_EMPTY", bool(inventory.getItem(3).isEmpty()), null);
        define("INV_REMOVE_FROM_EMPTY_IS_EMPTY", bool(inventory.removeFromSelected(true).isEmpty()), "again: the slot is empty");
        end();
    }

    static void cooldowns() {
        begin("ItemCooldowns");
        Client client = new Client();
        ItemCooldowns cooldowns = client.cooldowns;
        Identifier pearl = Identifier.parse("ender_pearl");
        ItemStack pearlStack = new ItemStack(Items.ENDER_PEARL);
        comment("ItemCooldowns.getCooldownPercent(ender pearl, 0.0F) as float bits");
        comment("addCooldown(ender_pearl, 3), then the percent before each of five ticks");
        cooldowns.addCooldown(pearl, 3);
        List<String> percents = new ArrayList<>();
        for (int tick = 0; tick < 5; tick++) {
            percents.add(bits(client.cooldownPercent(pearlStack)));
            client.tick();
        }
        array("static const uint32_t INV_COOLDOWN_3_PERCENT_BITS[]", percents);
        define("INV_COOLDOWN_3_ENTRIES_AFTER_TICKS", unsigned(cooldownEntries(cooldowns)), "entries left");
        cooldowns.addCooldown(pearl, -2);
        define("INV_COOLDOWN_MINUS_2_PERCENT_BITS", bits(client.cooldownPercent(pearlStack)), "addCooldown(ender_pearl, -2)");
        client.tick();
        define("INV_COOLDOWN_MINUS_2_AFTER_TICK_PERCENT_BITS", bits(client.cooldownPercent(pearlStack)), "one tick later");
        client.tick();
        cooldowns.addCooldown(pearl, 7);
        client.tick();
        client.tick();
        define("INV_COOLDOWN_7_AFTER_2_TICKS_PERCENT_BITS", bits(client.cooldownPercent(pearlStack)), "one tick more, addCooldown 7, two ticks");
        cooldowns.removeCooldown(pearl);
        define("INV_COOLDOWN_REMOVED_PERCENT_BITS", bits(client.cooldownPercent(pearlStack)), "removeCooldown(ender_pearl)");

        comment("ClientboundCooldownPacket");
        String add3 = encode(ClientboundCooldownPacket.STREAM_CODEC, new ClientboundCooldownPacket(pearl, 3));
        packet("INV_PKT_COOLDOWN_PEARL_3", add3, client.cooldown(add3), "(ender_pearl, 3)");
        define("INV_AFTER_COOLDOWN_PEARL_3_ENTRIES", unsigned(cooldownEntries(cooldowns)), null);
        define("INV_AFTER_COOLDOWN_PEARL_3_PERCENT_BITS", bits(client.cooldownPercent(pearlStack)), null);
        String add0 = encode(ClientboundCooldownPacket.STREAM_CODEC, new ClientboundCooldownPacket(pearl, 0));
        packet("INV_PKT_COOLDOWN_PEARL_0", add0, client.cooldown(add0), "(ender_pearl, 0)");
        define("INV_AFTER_COOLDOWN_PEARL_0_ENTRIES", unsigned(cooldownEntries(cooldowns)), null);
        String invalid = string("Foo") + varint(3);
        packet("INV_PKT_COOLDOWN_INVALID_ID", invalid, client.cooldown(invalid), "group \"Foo\", duration 3");
        packet("INV_PKT_COOLDOWN_TRAILING", add3 + "00", client.cooldown(add3 + "00"), "(ender_pearl, 3) and a byte more");

        comment("getCooldownGroup and isOnCooldown of item stacks");
        define("INV_COOLDOWN_GROUP_ENDER_PEARL", quote(cooldowns.getCooldownGroup(pearlStack).toString()), null);
        cooldowns.addCooldown(pearl, 3);
        define("INV_ON_COOLDOWN_PEARL", bool(cooldowns.isOnCooldown(pearlStack)), "after addCooldown(ender_pearl, 3)");
        cooldowns.addCooldown(Identifier.parse("minecraft:air"), 5);
        define("INV_ON_COOLDOWN_EMPTY_AFTER_AIR_GROUP", bool(cooldowns.isOnCooldown(ItemStack.EMPTY)), "after addCooldown(minecraft:air, 5)");
        ItemStack grouped = new ItemStack(Items.ENDER_PEARL);
        grouped.set(DataComponents.USE_COOLDOWN, new UseCooldown(1.0F, Optional.of(Identifier.parse("test:group"))));
        defineHex("INV_ENC_PEARL_USE_COOLDOWN_TEST_GROUP", enc(grouped), "UseCooldown(1.0F, test:group)");
        define("INV_COOLDOWN_GROUP_USE_COOLDOWN", quote(cooldowns.getCooldownGroup(grouped).toString()), null);
        end();
    }

    static void playerPackets() {
        begin("player packets");
        Client client = new Client();
        comment("ClientboundSetPlayerInventoryPacket");
        String shield40 = encode(ClientboundSetPlayerInventoryPacket.STREAM_CODEC, new ClientboundSetPlayerInventoryPacket(40, new ItemStack(Items.SHIELD)));
        packet("INV_PKT_SET_PLAYER_INVENTORY_40_SHIELD", shield40, client.setPlayerInventory(shield40), "(40, shield)");
        define("INV_AFTER_SET_PLAYER_INVENTORY_40_ITEM", itemRef(client.inventory.getItem(40)), null);
        define("INV_AFTER_SET_PLAYER_INVENTORY_40_COUNT", Integer.toString(client.inventory.getItem(40).getCount()), null);
        String slot43 = encode(ClientboundSetPlayerInventoryPacket.STREAM_CODEC, new ClientboundSetPlayerInventoryPacket(43, new ItemStack(Items.STONE, 3)));
        packet("INV_PKT_SET_PLAYER_INVENTORY_43", slot43, client.setPlayerInventory(slot43), "(43, stone x3)");
        String slotMinus1 = encode(ClientboundSetPlayerInventoryPacket.STREAM_CODEC, new ClientboundSetPlayerInventoryPacket(-1, new ItemStack(Items.STONE, 3)));
        packet("INV_PKT_SET_PLAYER_INVENTORY_MINUS_1", slotMinus1, client.setPlayerInventory(slotMinus1), "(-1, stone x3)");
        String empty40 = encode(ClientboundSetPlayerInventoryPacket.STREAM_CODEC, new ClientboundSetPlayerInventoryPacket(40, ItemStack.EMPTY));
        packet("INV_PKT_SET_PLAYER_INVENTORY_TRAILING", empty40 + "00", client.setPlayerInventory(empty40 + "00"), "(40, EMPTY) and a byte more");
        String truncated = shield40.substring(0, 4);
        packet("INV_PKT_SET_PLAYER_INVENTORY_TRUNCATED", truncated, client.setPlayerInventory(truncated), "(40, shield) cut after the count");
        define("INV_AFTER_FAILED_PACKETS_40_ITEM", itemRef(client.inventory.getItem(40)), "slot 40 after the packets above");
        packet("INV_PKT_SET_PLAYER_INVENTORY_40_EMPTY", empty40, client.setPlayerInventory(empty40), "(40, EMPTY)");
        define("INV_AFTER_SET_PLAYER_INVENTORY_40_EMPTY_IS_EMPTY", bool(client.inventory.getItem(40).isEmpty()), null);

        comment("ClientboundSetHeldSlotPacket, then Inventory.getSelectedSlot()");
        for (int slot : new int[]{5, 9, -1}) {
            String body = encode(ClientboundSetHeldSlotPacket.STREAM_CODEC, new ClientboundSetHeldSlotPacket(slot));
            String name = slot < 0 ? "MINUS_" + -slot : Integer.toString(slot);
            packet("INV_PKT_SET_HELD_SLOT_" + name, body, client.setHeldSlot(body), null);
            define("INV_AFTER_SET_HELD_SLOT_" + name, Integer.toString(client.inventory.getSelectedSlot()), null);
        }

        comment("container packets while the InventoryMenu (container 0) is the open menu");
        String setSlot72 = setSlot(7, 3, 2, new ItemStack(Items.STONE, 2));
        packet("INV_PKT_SET_SLOT_7_2_CLOSED", setSlot72, client.containerSetSlot(setSlot72), "(7, state 3, slot 2, stone x2)");
        String content9 = encode(ClientboundContainerSetContentPacket.STREAM_CODEC,
            new ClientboundContainerSetContentPacket(9, 1, List.of(new ItemStack(Items.STONE)), ItemStack.EMPTY));
        packet("INV_PKT_SET_CONTENT_9_CLOSED", content9, client.containerSetContent(content9), "(9, state 1, [stone], EMPTY)");
        String data71 = setData(7, 1, -3);
        packet("INV_PKT_SET_DATA_7_1_CLOSED", data71, client.containerSetData(data71), "(7, 1, -3)");
        String data00 = setData(0, 0, 5);
        packet("INV_PKT_SET_DATA_0_0", data00, client.containerSetData(data00), "(0, 0, 5)");
        String slot046 = setSlot(0, 3, 46, new ItemStack(Items.STONE, 2));
        packet("INV_PKT_SET_SLOT_0_46", slot046, client.containerSetSlot(slot046), "(0, state 3, slot 46, stone x2)");
        String slot0Minus1 = setSlot(0, 3, -1, new ItemStack(Items.STONE, 2));
        packet("INV_PKT_SET_SLOT_0_MINUS_1", slot0Minus1, client.containerSetSlot(slot0Minus1), "(0, state 3, slot -1, stone x2)");
        String content47 = encode(ClientboundContainerSetContentPacket.STREAM_CODEC,
            new ClientboundContainerSetContentPacket(0, 9, Collections.nCopies(47, ItemStack.EMPTY), ItemStack.EMPTY));
        packet("INV_PKT_SET_CONTENT_0_47_ITEMS", content47, client.containerSetContent(content47), "(0, state 9, 47 x EMPTY, EMPTY)");
        String negative = "0009" + varint(-1) + "00";
        packet("INV_PKT_SET_CONTENT_NEGATIVE_COUNT", negative, client.containerSetContent(negative), "(0, state 9) with item count -1");
        String pastBody = "0009" + varint(5);
        packet("INV_PKT_SET_CONTENT_COUNT_PAST_BODY", pastBody, client.containerSetContent(pastBody), "(0, state 9), 5 items, the body ends");
        String title = encode(ClientboundOpenScreenPacket.STREAM_CODEC,
            new ClientboundOpenScreenPacket(7, MenuType.GENERIC_3x3, Component.literal("Dispenser"))).substring(4);
        String type25 = "07" + varint(BuiltInRegistries.MENU.size()) + title;
        packet("INV_PKT_OPEN_SCREEN_TYPE_PAST_REGISTRY", type25, client.openScreen(type25), "(7, menu type " + BuiltInRegistries.MENU.size() + ", \"Dispenser\")");
        String endTitle = "07" + varint(BuiltInRegistries.MENU.getId(MenuType.GENERIC_3x3)) + "00";
        packet("INV_PKT_OPEN_SCREEN_END_TITLE", endTitle, client.openScreen(endTitle), "(7, generic_3x3, an END tag title)");

        comment("with the menu the test opens: container 7, generic_3x3, 45 slots, 3 data slots");
        client.containerMenu = new TestMenu(MenuType.GENERIC_3x3, 7, 45, 3);
        packet("INV_PKT_SET_DATA_7_1_OPEN", data71, client.containerSetData(data71), "(7, 1, -3)");
        String data73 = setData(7, 3, 1);
        packet("INV_PKT_SET_DATA_7_3_OPEN", data73, client.containerSetData(data73), "(7, 3, 1)");
        String data83 = setData(8, 3, -3);
        packet("INV_PKT_SET_DATA_8_3_OPEN", data83, client.containerSetData(data83), "(8, 3, -3)");
        String slot799 = setSlot(7, 3, 99, new ItemStack(Items.STONE, 2));
        packet("INV_PKT_SET_SLOT_7_99_OPEN", slot799, client.containerSetSlot(slot799), "(7, state 3, slot 99, stone x2)");
        end();
    }

    static void merchantOffers() {
        begin("merchant offers");
        Client client = new Client();
        MerchantOffers offers = new MerchantOffers();
        offers.add(new MerchantOffer(new ItemCost(Items.EMERALD, 3), Optional.of(new ItemCost(Items.DIRT, 2)), new ItemStack(Items.BREAD, 6), 2, 12, 5, 0.05F));
        MerchantOffer exhausted = new MerchantOffer(new ItemCost(Items.EMERALD, 1), new ItemStack(Items.STONE, 1), 4, 1, 0.2F);
        exhausted.setToOutOfStock();
        exhausted.setSpecialPriceDiff(-2);
        offers.add(exhausted);
        String body = encode(ClientboundMerchantOffersPacket.STREAM_CODEC, new ClientboundMerchantOffersPacket(5, offers, 3, 70, true, false));
        comment("ClientboundMerchantOffersPacket(5, [emerald x3 + dirt x2 -> bread x6, emerald x1 -> stone out of stock], level 3, xp 70, progress, no restock)");
        defineHex("INV_MERCHANT_OFFERS_BODY", body, null);
        comment("APPLIED: MerchantMenu.getOffers() holds the offers after the packet");
        packetOf("INV_PKT_MERCHANT_OFFERS_NO_MENU", "INV_MERCHANT_OFFERS_BODY", client.merchantOffers(body), "the InventoryMenu is open");
        define("INV_MERCHANT_OFFERS_APPLIED_NO_MENU", bool(client.offersApplied()), null);
        client.containerMenu = MenuType.GENERIC_3x3.create(5, client.inventory);
        packetOf("INV_PKT_MERCHANT_OFFERS_GENERIC_3X3", "INV_MERCHANT_OFFERS_BODY", client.merchantOffers(body), "container 5 is a generic_3x3");
        define("INV_MERCHANT_OFFERS_APPLIED_GENERIC_3X3", bool(client.offersApplied()), null);
        client.containerMenu = MenuType.MERCHANT.create(5, client.inventory);
        packetOf("INV_PKT_MERCHANT_OFFERS_MERCHANT", "INV_MERCHANT_OFFERS_BODY", client.merchantOffers(body), "container 5 is a merchant");
        MerchantMenu merchant = (MerchantMenu) client.containerMenu;

        comment("MerchantMenu.getOffers() after it (price multiplier as float bits)");
        line("static const InvOffer INV_MERCHANT_OFFERS[] = {");
        List<String> rows = new ArrayList<>();
        for (MerchantOffer offer : merchant.getOffers()) {
            rows.add(offerRow(offer));
        }
        tableRows(rows, null);
        comment("MerchantMenu.getTraderLevel, getTraderXp, showProgressBar, canRestock");
        define("INV_MERCHANT_LEVEL", Integer.toString(merchant.getTraderLevel()), null);
        define("INV_MERCHANT_XP", Integer.toString(merchant.getTraderXp()), null);
        define("INV_MERCHANT_SHOW_PROGRESS", bool(merchant.showProgressBar()), null);
        define("INV_MERCHANT_CAN_RESTOCK", bool(merchant.canRestock()), null);

        comment("one offer, uses 1 of 4, demand 7, sent with the out-of-stock flag set");
        String costA = encode(ItemCost.STREAM_CODEC, new ItemCost(Items.EMERALD, 1));
        String stone1 = encode(ItemStack.STREAM_CODEC, new ItemStack(Items.STONE, 1));
        String noCostB = encode(ItemCost.OPTIONAL_STREAM_CODEC, Optional.empty());
        String tail = int32(4) + int32(1) + int32(-2) + float32(0.2F) + int32(7) + varint(3) + varint(70) + "0100";
        String flagged = "05" + varint(1) + costA + stone1 + noCostB + "01" + int32(1) + tail;
        packet("INV_PKT_MERCHANT_EXHAUSTED", flagged, client.merchantOffers(flagged), null);
        MerchantOffer first = merchant.getOffers().get(0);
        define("INV_EXHAUSTED_OFFER_COUNT", unsigned(merchant.getOffers().size()), null);
        define("INV_EXHAUSTED_OFFER_USES", Integer.toString(first.getUses()), null);
        define("INV_EXHAUSTED_OFFER_MAX_USES", Integer.toString(first.getMaxUses()), null);
        define("INV_EXHAUSTED_OFFER_DEMAND", Integer.toString(first.getDemand()), null);
        define("INV_EXHAUSTED_OFFER_OUT_OF_STOCK", bool(first.isOutOfStock()), null);
        // ItemStack.STREAM_CODEC refuses the EMPTY result before anything after it is read
        String emptyResult = "05" + varint(1) + costA + enc(ItemStack.EMPTY) + noCostB + int32(1) + tail;
        packet("INV_PKT_MERCHANT_EMPTY_RESULT", emptyResult, client.merchantOffers(emptyResult),
            "an offer with an EMPTY result, then no cost B and the numbers above");
        define("INV_AFTER_EMPTY_RESULT_OFFER_COUNT", unsigned(merchant.getOffers().size()), null);
        String negative = "05" + varint(-1) + varint(3) + varint(70) + "0100";
        packet("INV_PKT_MERCHANT_NEGATIVE_COUNT", negative, client.merchantOffers(negative), "offer count -1");
        end();
    }

    static void tagsAndRecipes() {
        begin("tags and recipes");
        Client client = new Client();

        Map<ResourceKey<RecipePropertySet>, RecipePropertySet> sets = new LinkedHashMap<>();
        sets.put(RecipePropertySet.FURNACE_INPUT, propertySet(Items.OAK_LOG, Items.STONE));
        sets.put(RecipePropertySet.BREWING_REAGENTS, propertySet(Items.DIRT));
        HolderSet<Item> planks = HolderSet.emptyNamed(BuiltInRegistries.ITEM, ItemTags.PLANKS);
        List<SelectableRecipe.SingleInputEntry<StonecutterRecipe>> entries = new ArrayList<>();
        entries.add(new SelectableRecipe.SingleInputEntry<>(Ingredient.of(Items.STONE, Items.GRANITE),
            new SelectableRecipe<>(new SlotDisplay.ItemSlotDisplay(Items.STONE_SLAB), Optional.empty())));
        entries.add(new SelectableRecipe.SingleInputEntry<>(Ingredient.of(planks), new SelectableRecipe<>(new SlotDisplay.Composite(List.of(
            SlotDisplay.Empty.INSTANCE,
            SlotDisplay.AnyFuel.INSTANCE,
            new SlotDisplay.WithRemainder(new SlotDisplay.ItemSlotDisplay(Items.STONE), new SlotDisplay.TagSlotDisplay(planks)),
            new SlotDisplay.ItemStackSlotDisplay(new ItemStackTemplate(Items.DIRT, 3)),
            new SlotDisplay.OnlyWithComponent(new SlotDisplay.WithAnyPotion(SlotDisplay.Empty.INSTANCE), DataComponents.DAMAGE),
            new SlotDisplay.DyedSlotDemo(SlotDisplay.Empty.INSTANCE, SlotDisplay.Empty.INSTANCE))), Optional.empty())));
        String recipes = encode(ClientboundUpdateRecipesPacket.STREAM_CODEC,
            new ClientboundUpdateRecipesPacket(sets, new SelectableRecipe.SingleInputSet<>(entries)));
        comment("ClientboundUpdateRecipesPacket: furnace_input {oak_log, stone}, brewing_reagent {dirt}; stonecutter inputs"
            + " [stone, granite] -> stone_slab and #minecraft:planks -> a composite of every display kind");
        defineHex("INV_UPDATE_RECIPES_BODY", recipes, null);
        packetOf("INV_PKT_UPDATE_RECIPES_BEFORE_TAGS", "INV_UPDATE_RECIPES_BODY", client.updateRecipes(recipes), "no item tag synced yet");

        Map<ResourceKey<? extends Registry<?>>, TagNetworkSerialization.NetworkPayload> tags = new LinkedHashMap<>();
        Map<Identifier, IntList> itemTags = new LinkedHashMap<>();
        itemTags.put(Identifier.parse("minecraft:planks"), new IntArrayList(new int[]{itemId(Items.OAK_PLANKS), 5000}));
        itemTags.put(Identifier.parse("test:stones"), new IntArrayList(new int[]{itemId(Items.STONE), itemId(Items.GRANITE)}));
        tags.put(Registries.ITEM, new TagNetworkSerialization.NetworkPayload(itemTags));
        Map<Identifier, IntList> blockTags = new LinkedHashMap<>();
        blockTags.put(Identifier.parse("minecraft:logs"), new IntArrayList(new int[]{46}));
        tags.put(Registries.BLOCK, new TagNetworkSerialization.NetworkPayload(blockTags));
        String updateTags = encode(ClientboundUpdateTagsPacket.STREAM_CODEC, new ClientboundUpdateTagsPacket(tags));
        comment("ClientboundUpdateTagsPacket: item #minecraft:planks [oak_planks, 5000], #test:stones [stone, granite];"
            + " block #minecraft:logs [46]");
        packet("INV_PKT_UPDATE_TAGS", updateTags, client.updateTags(updateTags), null);
        comment("Holder.is(TagKey) after it (registry and tag go through Identifier.parse)");
        tagQueries("INV_TAGS_AFTER_UPDATE", List.of(
            new TagQuery("minecraft:item", "minecraft:planks", itemId(Items.OAK_PLANKS)),
            new TagQuery("minecraft:item", "minecraft:planks", 64),
            new TagQuery("minecraft:item", "test:stones", itemId(Items.GRANITE)),
            new TagQuery("item", "planks", itemId(Items.OAK_PLANKS)),
            new TagQuery("minecraft:block", "minecraft:logs", 46)));

        packetOf("INV_PKT_UPDATE_RECIPES", "INV_UPDATE_RECIPES_BODY", client.updateRecipes(recipes), "after the tags");
        comment("the ClientRecipeContainer of it: property sets present and RecipePropertySet.test");
        define("INV_FURNACE_INPUT_PRESENT", bool(client.recipeSets.containsKey(RecipePropertySet.FURNACE_INPUT)), null);
        define("INV_FURNACE_INPUT_HAS_OAK_LOG", bool(client.propertySetTest(RecipePropertySet.FURNACE_INPUT, Items.OAK_LOG)), null);
        define("INV_FURNACE_INPUT_HAS_STONE", bool(client.propertySetTest(RecipePropertySet.FURNACE_INPUT, Items.STONE)), null);
        define("INV_FURNACE_INPUT_HAS_DIRT", bool(client.propertySetTest(RecipePropertySet.FURNACE_INPUT, Items.DIRT)), null);
        define("INV_BREWING_REAGENT_HAS_DIRT", bool(client.propertySetTest(RecipePropertySet.BREWING_REAGENTS, Items.DIRT)), null);
        define("INV_SMOKER_INPUT_PRESENT", bool(client.recipeSets.containsKey(RecipePropertySet.SMOKER_INPUT)), null);
        comment("its stonecutter inputs: count, a tag or the items, Ingredient.test");
        List<SelectableRecipe.SingleInputEntry<StonecutterRecipe>> received = client.recipes.stonecutterRecipes().entries();
        define("INV_STONECUTTER_COUNT", unsigned(received.size()), null);
        Ingredient first = received.get(0).input(), second = received.get(1).input();
        define("INV_STONECUTTER0_IS_TAG", bool(ingredientTag(first) != null), null);
        array("static const int32_t INV_STONECUTTER0_ITEMS[]",
            first.items().map(holder -> itemRef(BuiltInRegistries.ITEM.getId(holder.value()))).toList());
        define("INV_STONECUTTER1_TAG", quote(ingredientTag(second)), null);
        define("INV_STONE_MATCHES_STONECUTTER0", bool(first.test(new ItemStack(Items.STONE))), null);
        define("INV_STONE_MATCHES_STONECUTTER1", bool(second.test(new ItemStack(Items.STONE))), null);
        define("INV_OAK_PLANKS_MATCHES_STONECUTTER1", bool(second.test(new ItemStack(Items.OAK_PLANKS))), null);
        define("INV_EMPTY_MATCHES_STONECUTTER1", bool(second.test(ItemStack.EMPTY)), null);

        comment("malformed update_recipes bodies: no property set, one stonecutter entry");
        String stone = varint(itemId(Items.STONE));
        String oneStone = "02" + stone;
        packet("INV_PKT_RECIPES_EMPTY_INGREDIENT", "0001" + "01" + "00", client.updateRecipes("0001" + "01" + "00"), "an ingredient of no item");
        define("INV_AFTER_REJECTED_RECIPES_STONECUTTER_COUNT", unsigned(client.recipes.stonecutterRecipes().entries().size()), null);
        String air = "0001" + "02" + varint(itemId(Items.AIR)) + "00";
        packet("INV_PKT_RECIPES_AIR_INGREDIENT", air, client.updateRecipes(air), "an ingredient [air]");
        String truncated = "0001" + oneStone + slotDisplayType(SlotDisplay.ItemSlotDisplay.TYPE);
        packet("INV_PKT_RECIPES_TRUNCATED_DISPLAY", truncated, client.updateRecipes(truncated), "[stone], an item display without its item");
        String pastRegistry = "0001" + oneStone + varint(BuiltInRegistries.SLOT_DISPLAY.size());
        packet("INV_PKT_RECIPES_DISPLAY_TYPE_PAST_REGISTRY", pastRegistry, client.updateRecipes(pastRegistry),
            "[stone], display type " + BuiltInRegistries.SLOT_DISPLAY.size());
        String trim = "0001" + oneStone + slotDisplayType(SlotDisplay.SmithingTrimDemoSlotDisplay.TYPE)
            + slotDisplayType(SlotDisplay.Empty.TYPE) + slotDisplayType(SlotDisplay.Empty.TYPE) + varint(0 + 1);
        packet("INV_PKT_RECIPES_TRIM_PATTERN", trim, client.updateRecipes(trim), "[stone], smithing_trim display naming trim pattern 0");
        String none = encode(ClientboundUpdateRecipesPacket.STREAM_CODEC,
            new ClientboundUpdateRecipesPacket(Map.of(), SelectableRecipe.SingleInputSet.empty()));
        packet("INV_PKT_RECIPES_EMPTY", none, client.updateRecipes(none), "no property set, no stonecutter entry");
        define("INV_AFTER_EMPTY_RECIPES_STONECUTTER_COUNT", unsigned(client.recipes.stonecutterRecipes().entries().size()), null);
        define("INV_AFTER_EMPTY_RECIPES_FURNACE_INPUT_PRESENT", bool(client.recipeSets.containsKey(RecipePropertySet.FURNACE_INPUT)), null);

        comment("PLAY update_tags: item #minecraft:logs [oak_log] only");
        Map<ResourceKey<? extends Registry<?>>, TagNetworkSerialization.NetworkPayload> logs = new LinkedHashMap<>();
        Map<Identifier, IntList> logTags = new LinkedHashMap<>();
        logTags.put(Identifier.parse("minecraft:logs"), new IntArrayList(new int[]{itemId(Items.OAK_LOG)}));
        logs.put(Registries.ITEM, new TagNetworkSerialization.NetworkPayload(logTags));
        String itemLogs = encode(ClientboundUpdateTagsPacket.STREAM_CODEC, new ClientboundUpdateTagsPacket(logs));
        packet("INV_PKT_UPDATE_TAGS_ITEM_LOGS", itemLogs, client.updateTags(itemLogs), null);
        tagQueries("INV_TAGS_AFTER_ITEM_LOGS", List.of(
            new TagQuery("minecraft:item", "minecraft:planks", itemId(Items.OAK_PLANKS)),
            new TagQuery("minecraft:item", "minecraft:logs", itemId(Items.OAK_LOG)),
            new TagQuery("minecraft:block", "minecraft:logs", 46)));
        String cut = varint(1) + encode(Identifier.STREAM_CODEC, Identifier.parse("minecraft:item")) + varint(1);
        packet("INV_PKT_UPDATE_TAGS_TRUNCATED", cut, client.updateTags(cut), "the item registry with one tag, cut there");
        tagQueries("INV_TAGS_AFTER_TRUNCATED", List.of(new TagQuery("minecraft:item", "minecraft:logs", itemId(Items.OAK_LOG))));
        end();
    }

    static void configuration() {
        begin("configuration");
        Client client = new Client();
        comment("the enabled features as MC777_FEATURE_* bits: FeatureFlags.DEFAULT_FLAGS, then"
            + " FeatureFlags.REGISTRY.fromNames of each ClientboundUpdateEnabledFeaturesPacket");
        define("INV_FEATURES_DEFAULT", features(client.enabledFeatures), null);
        Set<Identifier> names = new LinkedHashSet<>(List.of(Identifier.parse("minecraft:vanilla"), Identifier.parse("minecraft:trade_rebalance"),
            Identifier.parse("test:unknown")));
        String enabled = encode(ClientboundUpdateEnabledFeaturesPacket.STREAM_CODEC, new ClientboundUpdateEnabledFeaturesPacket(names));
        packet("INV_PKT_ENABLED_FEATURES", enabled, client.enabledFeatures(enabled), "vanilla, trade_rebalance, test:unknown");
        define("INV_FEATURES_AFTER_UPDATE", features(client.enabledFeatures), null);
        String noFeatures = encode(ClientboundUpdateEnabledFeaturesPacket.STREAM_CODEC, new ClientboundUpdateEnabledFeaturesPacket(Set.of()));
        packet("INV_PKT_ENABLED_FEATURES_NONE", noFeatures, client.enabledFeatures(noFeatures), null);
        define("INV_FEATURES_AFTER_NONE", features(client.enabledFeatures), null);
        define("INV_AIR_ENABLED_WITHOUT_FEATURES", bool(new ItemStack(Items.AIR).isItemEnabled(client.enabledFeatures)),
            "ItemStack.isItemEnabled");

        comment("ClientboundRegistryDataPacket(enchantment, [sharpness, riptide, test:custom {}]); the keys"
            + " RegistryDataCollector holds after it, in order, and their number after the packet twice");
        String registryData = encode(ClientboundRegistryDataPacket.STREAM_CODEC, new ClientboundRegistryDataPacket(Registries.ENCHANTMENT, List.of(
            new RegistrySynchronization.PackedRegistryEntry(Identifier.parse("minecraft:sharpness"), Optional.empty()),
            new RegistrySynchronization.PackedRegistryEntry(Identifier.parse("minecraft:riptide"), Optional.empty()),
            new RegistrySynchronization.PackedRegistryEntry(Identifier.parse("test:custom"), Optional.of(new CompoundTag())))));
        defineHex("INV_REGISTRY_DATA_BODY", registryData, null);
        packetOf("INV_PKT_REGISTRY_DATA", "INV_REGISTRY_DATA_BODY", client.registryData(registryData), null);
        List<Identifier> keys = client.collectedKeys(Registries.ENCHANTMENT);
        array("static const char *const INV_REGISTRY_DATA_KEYS[]", keys.stream().map(key -> quote(key.toString())).toList());
        define("INV_REGISTRY_DATA_KEY_COUNT", Integer.toString(keys.size()), null);
        // the client's enchantment ids: the order of the entries received
        RegistryAccess enchantments = enchantmentAccess(keys);
        packetOf("INV_PKT_REGISTRY_DATA_AGAIN", "INV_REGISTRY_DATA_BODY", client.registryData(registryData), "the same packet again");
        define("INV_REGISTRY_DATA_SIZE_AFTER_TWO", unsigned(client.collectedKeys(Registries.ENCHANTMENT).size()), null);
        String endTag = encode(Identifier.STREAM_CODEC, Identifier.parse("minecraft:enchantment")) + varint(1)
            + encode(Identifier.STREAM_CODEC, Identifier.parse("minecraft:sharpness")) + "01" + "00";
        packet("INV_PKT_REGISTRY_DATA_END_TAG", endTag, client.registryData(endTag), "sharpness with data: an END tag");

        Map<ResourceKey<? extends Registry<?>>, TagNetworkSerialization.NetworkPayload> tags = new LinkedHashMap<>();
        Map<Identifier, IntList> itemTags = new LinkedHashMap<>();
        itemTags.put(Identifier.parse("minecraft:planks"), new IntArrayList(new int[]{itemId(Items.OAK_PLANKS)}));
        tags.put(Registries.ITEM, new TagNetworkSerialization.NetworkPayload(itemTags));
        String configTags = encode(ClientboundUpdateTagsPacket.STREAM_CODEC, new ClientboundUpdateTagsPacket(tags));
        comment("configuration update_tags: item #minecraft:planks [oak_planks], bound as RegistryDataCollector"
            + " binds the collected tags when the configuration ends");
        packet("INV_PKT_CONFIG_UPDATE_TAGS", configTags, client.configurationTags(configTags), null);
        tagQueries("INV_TAGS_AFTER_CONFIG_UPDATE", List.of(new TagQuery("minecraft:item", "minecraft:planks", itemId(Items.OAK_PLANKS))));

        comment("riptide spin attack strength (Enchantment.modifyTridentSpinAttackStrength of each enchantment of the"
            + " trident) as float bits; the patch is DataComponentPatch.STREAM_CODEC with the enchantment ids received");
        line("static const struct {");
        line("    const char *patch;");
        line("    uint32_t bits;");
        line("} INV_SPINS[] = {");
        List<String> rows = new ArrayList<>();
        List<String> notes = new ArrayList<>();
        Object[][] spins = {{"minecraft:riptide", 3}, {"minecraft:riptide", 1}, {"minecraft:riptide", 2}, {"minecraft:riptide", 255},
            {"minecraft:sharpness", 3}};
        Registry<Enchantment> received = enchantments.lookupOrThrow(Registries.ENCHANTMENT);
        for (Object[] spin : spins) {
            Holder<Enchantment> holder = received.getOrThrow(ResourceKey.create(Registries.ENCHANTMENT, Identifier.parse((String) spin[0])));
            ItemEnchantments.Mutable mutable = new ItemEnchantments.Mutable(ItemEnchantments.EMPTY);
            mutable.set(holder, (Integer) spin[1]);
            ItemStack trident = new ItemStack(Items.TRIDENT);
            trident.set(DataComponents.ENCHANTMENTS, mutable.toImmutable());
            rows.add("{ " + quote(encode(enchantments, DataComponentPatch.STREAM_CODEC, trident.getComponentsPatch())) + ", "
                + bits(spinAttackStrength(trident)) + " }");
            notes.add(Identifier.parse((String) spin[0]).getPath() + " " + spin[1]);
        }
        tableRows(rows, notes);

        comment("a new configuration phase: a new RegistryDataCollector; the tags stay bound");
        client.collector = new RegistryDataCollector();
        define("INV_AFTER_CONFIGURATION_START_REGISTRY_SIZE", unsigned(client.collectedKeys(Registries.ENCHANTMENT).size()), null);
        tagQueries("INV_TAGS_AFTER_CONFIGURATION_START", List.of(new TagQuery("minecraft:item", "minecraft:planks", itemId(Items.OAK_PLANKS))));
        end();
    }

    static void equipment() {
        begin("equipment");
        Client client = new Client();
        Object[][] fill = {{2, Items.DIAMOND_SWORD}, {EquipmentSlot.FEET, Items.NETHERITE_BOOTS}, {EquipmentSlot.CHEST, Items.ELYTRA},
            {EquipmentSlot.HEAD, Items.CARVED_PUMPKIN}, {EquipmentSlot.OFFHAND, Items.SHIELD}, {EquipmentSlot.BODY, Items.WOLF_ARMOR},
            {EquipmentSlot.SADDLE, Items.SADDLE}};
        comment("inputs: one item in each of these Inventory slots, hotbar slot 2 selected");
        line("static const struct {");
        line("    int32_t slot, item;");
        line("} INV_EQUIPMENT_FILL[] = {");
        List<String> rows = new ArrayList<>();
        for (Object[] entry : fill) {
            String slot;
            int index;
            if (entry[0] instanceof EquipmentSlot equipmentSlot) {
                index = inventorySlot(equipmentSlot);
                slot = "MC777_INV_SLOT_" + equipmentSlot.name();
            } else {
                index = (Integer) entry[0];
                slot = Integer.toString(index);
            }
            client.inventory.setItem(index, new ItemStack((Item) entry[1]));
            rows.add("{ " + slot + ", " + itemRef(BuiltInRegistries.ITEM.getId((Item) entry[1])) + " }");
        }
        tableRows(rows, null);
        client.inventory.setSelectedSlot(2);
        define("INV_EQUIPMENT_SELECTED", Integer.toString(client.inventory.getSelectedSlot()), null);
        comment("the stack of each EquipmentSlot (the selected one for MAINHAND): item, count, getDamageValue,"
            + " getMaxDamage, EQUIPPABLE slot (-1: none), GLIDER, UNBREAKABLE, USE_EFFECTS speedMultiplier"
            + " (UseEffects.DEFAULT when absent) and the spin attack strength, both as float bits");
        line("static const struct {");
        line("    int slot;");
        line("    int32_t item, count, damage, max_damage;");
        line("    int8_t equippable;");
        line("    bool glider, unbreakable;");
        line("    uint32_t use_speed_multiplier_bits, spin_attack_strength_bits;");
        line("} INV_EQUIPMENT[] = {");
        rows = new ArrayList<>();
        for (EquipmentSlot slot : EquipmentSlot.values()) {
            ItemStack stack = client.equipmentStack(slot);
            rows.add("{ MC777_SLOT_" + slot.name() + ", " + itemRef(stack) + ", " + stack.getCount() + ", " + stack.getDamageValue() + ", "
                + stack.getMaxDamage() + ", " + equippable(stack) + ", " + bool(stack.has(DataComponents.GLIDER)) + ", "
                + bool(stack.has(DataComponents.UNBREAKABLE)) + ", "
                + bits(stack.getOrDefault(DataComponents.USE_EFFECTS, UseEffects.DEFAULT).speedMultiplier()) + ", "
                + bits(spinAttackStrength(stack)) + " }");
        }
        tableRows(rows, null);
        client.inventory.setSelectedSlot(0);
        ItemStack mainHand = client.equipmentStack(EquipmentSlot.MAINHAND);
        comment("the main hand with hotbar slot 0 selected");
        define("INV_EQUIPMENT_EMPTY_MAINHAND_ITEM", itemRef(mainHand), null);
        define("INV_EQUIPMENT_EMPTY_MAINHAND_EQUIPPABLE", equippable(mainHand), null);

        comment("patched equipment: elytra with damage 431 and !glider, carved pumpkin made unbreakable");
        ItemStack elytra = new ItemStack(Items.ELYTRA);
        elytra.setDamageValue(431);
        elytra.remove(DataComponents.GLIDER);
        defineHex("INV_PATCH_ELYTRA_DAMAGE_431_NO_GLIDER", patch(elytra), null);
        define("INV_PATCHED_ELYTRA_DAMAGE", Integer.toString(elytra.getDamageValue()), null);
        define("INV_PATCHED_ELYTRA_GLIDER", bool(elytra.has(DataComponents.GLIDER)), null);
        ItemStack pumpkin = new ItemStack(Items.CARVED_PUMPKIN);
        pumpkin.set(DataComponents.UNBREAKABLE, Unit.INSTANCE);
        defineHex("INV_PATCH_UNBREAKABLE", patch(pumpkin), null);
        define("INV_PATCHED_PUMPKIN_UNBREAKABLE", bool(pumpkin.has(DataComponents.UNBREAKABLE)), null);
        end();
    }

    static void menuPaths() {
        begin("menu paths");
        Client client = new Client();
        List<ItemStack> content = new ArrayList<>();
        for (int i = 0; i < 46; i++) {
            content.add(i == 36 ? new ItemStack(Items.DIAMOND_SWORD) : i == 45 ? new ItemStack(Items.SHIELD) : ItemStack.EMPTY);
        }
        String setContent = encode(ClientboundContainerSetContentPacket.STREAM_CODEC,
            new ClientboundContainerSetContentPacket(0, 9, content, new ItemStack(Items.DIRT)));
        comment("ClientboundContainerSetContentPacket(0, state 9, sword in menu slot 36, shield in 45, carried dirt)");
        packet("INV_PKT_SET_CONTENT_INVENTORY", setContent, client.containerSetContent(setContent), null);
        comment("Inventory.getItem(0) and getItem(40), the InventoryMenu's carried item after it");
        define("INV_AFTER_SET_CONTENT_HOTBAR0_ITEM", itemRef(client.inventory.getItem(0)), null);
        define("INV_AFTER_SET_CONTENT_OFFHAND_ITEM", itemRef(client.inventory.getItem(40)), null);
        define("INV_AFTER_SET_CONTENT_CARRIED_ITEM", itemRef(client.containerMenu.getCarried()), null);
        String setSlot = setSlot(0, 3, 36, new ItemStack(Items.STONE, 2));
        packet("INV_PKT_SET_SLOT_0_36", setSlot, client.containerSetSlot(setSlot), "(0, state 3, slot 36, stone x2)");
        define("INV_AFTER_SET_SLOT_HOTBAR0_ITEM", itemRef(client.inventory.getItem(0)), null);
        define("INV_AFTER_SET_SLOT_HOTBAR0_COUNT", Integer.toString(client.inventory.getItem(0).getCount()), null);
        String cursor = encode(ClientboundSetCursorItemPacket.STREAM_CODEC, new ClientboundSetCursorItemPacket(new ItemStack(Items.DIRT, 7)));
        packet("INV_PKT_SET_CURSOR_ITEM", cursor, client.setCursorItem(cursor), "dirt x7");
        define("INV_AFTER_SET_CURSOR_CARRIED_COUNT", Integer.toString(client.containerMenu.getCarried().getCount()), null);
        String open = encode(ClientboundOpenScreenPacket.STREAM_CODEC,
            new ClientboundOpenScreenPacket(7, MenuType.GENERIC_3x3, Component.literal("Dispenser")));
        packet("INV_PKT_OPEN_SCREEN_DISPENSER", open, client.openScreen(open), "(7, generic_3x3, \"Dispenser\")");
        comment("the open menu after it: open (not the InventoryMenu), containerId, menu type (MC_MENU_<key>)");
        define("INV_AFTER_OPEN_SCREEN_MENU_OPEN", bool(client.containerMenu != client.inventoryMenu), null);
        define("INV_AFTER_OPEN_SCREEN_CONTAINER_ID", Integer.toString(client.containerMenu.containerId), null);
        define("INV_AFTER_OPEN_SCREEN_MENU_TYPE", "MC_MENU_" + BuiltInRegistries.MENU.getKey(client.containerMenu.getType()).getPath().toUpperCase(), null);
        String dispenserSlot = setSlot(7, 3, 2, new ItemStack(Items.STONE, 2));
        packet("INV_PKT_SET_SLOT_7_2_OPEN", dispenserSlot, client.containerSetSlot(dispenserSlot), "(7, state 3, slot 2, stone x2)");
        String close = encode(ClientboundContainerClosePacket.STREAM_CODEC, new ClientboundContainerClosePacket(7));
        packet("INV_PKT_CONTAINER_CLOSE_7", close, client.containerClose(close), null);
        define("INV_AFTER_CONTAINER_CLOSE_MENU_OPEN", bool(client.containerMenu != client.inventoryMenu), null);
        end();
    }

    // ------------------------------------------------------- client stand-in

    enum Outcome {
        NONE("MC_ERROR_NONE"),
        INVALID("MC_ERROR_INVALID_PACKET_BODY"),
        TRAILING("MC_ERROR_TRAILING_BYTES");

        final String c;

        Outcome(final String c) {
            this.c = c;
        }
    }

    /* The client state of one McInventory: LocalPlayer's Inventory (no
     * Player needed for what is asked of it), its InventoryMenu, the open
     * menu, ItemCooldowns, the received recipes, the configuration phase's
     * RegistryDataCollector and enabled features. */
    static final class Client {
        final EntityEquipment equipment = new EntityEquipment();
        final Inventory inventory = new Inventory(null, this.equipment);
        final InventoryMenu inventoryMenu = new InventoryMenu(this.inventory, true, null) {
            /* InventoryMenu.slotsChanged: crafts only on a ServerLevel; a
             * client player's level is a ClientLevel, so nothing happens */
            @Override
            public void slotsChanged(final Container container) {
            }
        };
        AbstractContainerMenu containerMenu = this.inventoryMenu;
        final ItemCooldowns cooldowns = new ItemCooldowns();
        ClientRecipeContainer recipes = new ClientRecipeContainer(Map.of(), SelectableRecipe.SingleInputSet.empty());
        Map<ResourceKey<RecipePropertySet>, RecipePropertySet> recipeSets = Map.of();
        RegistryDataCollector collector = new RegistryDataCollector();
        FeatureFlagSet enabledFeatures = FeatureFlags.DEFAULT_FLAGS;

        Client() {
            forgetTags();
        }

        /* decodes the body with the packet's codec (PacketDecoder: a body
         * not read to its end is refused), then runs the handler */
        <P> Outcome apply(final StreamCodec<? super RegistryFriendlyByteBuf, P> codec, final String hex, final Consumer<P> handler) {
            Decoded<P> decoded = decode(access, codec, hex);
            if (decoded.error() != null) {
                return Outcome.INVALID;
            }
            if (decoded.left() != 0) {
                return Outcome.TRAILING;
            }
            try {
                handler.accept(decoded.value());
            } catch (RuntimeException e) {
                return Outcome.INVALID;
            }
            return Outcome.NONE;
        }

        /* Player.tick: the cooldowns tick */
        void tick() {
            this.cooldowns.tick();
        }

        float cooldownPercent(final ItemStack stack) {
            return this.cooldowns.getCooldownPercent(stack, 0.0F);
        }

        /* ClientPacketListener.handleItemCooldown */
        Outcome cooldown(final String hex) {
            return this.apply(ClientboundCooldownPacket.STREAM_CODEC, hex, packet -> {
                if (packet.duration() == 0) {
                    this.cooldowns.removeCooldown(packet.cooldownGroup());
                } else {
                    this.cooldowns.addCooldown(packet.cooldownGroup(), packet.duration());
                }
            });
        }

        /* ClientPacketListener.handleSetPlayerInventory */
        Outcome setPlayerInventory(final String hex) {
            return this.apply(ClientboundSetPlayerInventoryPacket.STREAM_CODEC, hex,
                packet -> this.inventory.setItem(packet.slot(), packet.contents()));
        }

        /* ClientPacketListener.handleSetHeldSlot */
        Outcome setHeldSlot(final String hex) {
            return this.apply(ClientboundSetHeldSlotPacket.STREAM_CODEC, hex, packet -> {
                if (Inventory.isHotbarSlot(packet.slot())) {
                    this.inventory.setSelectedSlot(packet.slot());
                }
            });
        }

        /* ClientPacketListener.handleContainerSetSlot (not in a creative
         * screen; the hotbar pop animation left out) */
        Outcome containerSetSlot(final String hex) {
            return this.apply(ClientboundContainerSetSlotPacket.STREAM_CODEC, hex, packet -> {
                if (packet.getContainerId() == 0) {
                    this.inventoryMenu.setItem(packet.getSlot(), packet.getStateId(), packet.getItem());
                } else if (packet.getContainerId() == this.containerMenu.containerId) {
                    this.containerMenu.setItem(packet.getSlot(), packet.getStateId(), packet.getItem());
                }
            });
        }

        /* ClientPacketListener.handleContainerContent */
        Outcome containerSetContent(final String hex) {
            return this.apply(ClientboundContainerSetContentPacket.STREAM_CODEC, hex, packet -> {
                if (packet.containerId() == 0) {
                    this.inventoryMenu.initializeContents(packet.stateId(), packet.items(), packet.carriedItem());
                } else if (packet.containerId() == this.containerMenu.containerId) {
                    this.containerMenu.initializeContents(packet.stateId(), packet.items(), packet.carriedItem());
                }
            });
        }

        /* ClientPacketListener.handleContainerSetData */
        Outcome containerSetData(final String hex) {
            return this.apply(ClientboundContainerSetDataPacket.STREAM_CODEC, hex, packet -> {
                if (this.containerMenu.containerId == packet.getContainerId()) {
                    this.containerMenu.setData(packet.getId(), packet.getValue());
                }
            });
        }

        /* ClientPacketListener.handleOpenScreen -> MenuScreens.create: the
         * menu of the type becomes Player.containerMenu */
        Outcome openScreen(final String hex) {
            return this.apply(ClientboundOpenScreenPacket.STREAM_CODEC, hex,
                packet -> this.containerMenu = packet.getType().create(packet.getContainerId(), this.inventory));
        }

        /* ClientPacketListener.handleSetCursorItem (not in a creative screen) */
        Outcome setCursorItem(final String hex) {
            return this.apply(ClientboundSetCursorItemPacket.STREAM_CODEC, hex, packet -> this.containerMenu.setCarried(packet.contents()));
        }

        /* ClientPacketListener.handleContainerClose -> LocalPlayer.clientSideCloseContainer
         * -> Player.closeContainer */
        Outcome containerClose(final String hex) {
            return this.apply(ClientboundContainerClosePacket.STREAM_CODEC, hex, packet -> this.containerMenu = this.inventoryMenu);
        }

        /* ClientPacketListener.handleMerchantOffers */
        Outcome merchantOffers(final String hex) {
            return this.apply(ClientboundMerchantOffersPacket.STREAM_CODEC, hex, packet -> {
                if (packet.getContainerId() == this.containerMenu.containerId && this.containerMenu instanceof MerchantMenu merchant) {
                    merchant.setOffers(packet.getOffers());
                    merchant.setXp(packet.getVillagerXp());
                    merchant.setMerchantLevel(packet.getVillagerLevel());
                    merchant.setShowProgressBar(packet.showProgress());
                    merchant.setCanRestock(packet.canRestock());
                }
            });
        }

        boolean offersApplied() {
            return this.containerMenu instanceof MerchantMenu merchant && !merchant.getOffers().isEmpty();
        }

        /* ClientPacketListener.handleUpdateRecipes */
        Outcome updateRecipes(final String hex) {
            return this.apply(ClientboundUpdateRecipesPacket.STREAM_CODEC, hex, packet -> {
                this.recipes = new ClientRecipeContainer(packet.itemSets(), packet.stonecutterRecipes());
                this.recipeSets = packet.itemSets();
            });
        }

        boolean propertySetTest(final ResourceKey<RecipePropertySet> key, final Item item) {
            return this.recipes.propertySet(key).test(new ItemStack(item));
        }

        /* ClientPacketListener.handleUpdateTags (a remote connection) */
        Outcome updateTags(final String hex) {
            return this.apply(ClientboundUpdateTagsPacket.STREAM_CODEC, hex, packet -> bindTags(packet.tags()));
        }

        /* ClientConfigurationPacketListenerImpl.handleUpdateTags
         * (RegistryDataCollector.appendTags), bound as the collector binds
         * them when the configuration ends */
        Outcome configurationTags(final String hex) {
            return this.apply(ClientboundUpdateTagsPacket.STREAM_CODEC, hex, packet -> bindTags(packet.tags()));
        }

        /* ClientConfigurationPacketListenerImpl.handleRegistryData */
        Outcome registryData(final String hex) {
            return this.apply(ClientboundRegistryDataPacket.STREAM_CODEC, hex,
                packet -> this.collector.appendContents(packet.registry(), packet.entries()));
        }

        /* ClientConfigurationPacketListenerImpl.handleEnabledFeatures */
        Outcome enabledFeatures(final String hex) {
            return this.apply(ClientboundUpdateEnabledFeaturesPacket.STREAM_CODEC, hex,
                packet -> this.enabledFeatures = FeatureFlags.REGISTRY.fromNames(packet.features()));
        }

        /* the entry ids RegistryDataCollector collected for a registry */
        @SuppressWarnings("unchecked")
        List<Identifier> collectedKeys(final ResourceKey<? extends Registry<?>> registry) {
            Object contents = field(this.collector, "contentsCollector");
            if (contents == null) {
                return List.of();
            }
            Map<ResourceKey<? extends Registry<?>>, List<RegistrySynchronization.PackedRegistryEntry>> elements =
                (Map<ResourceKey<? extends Registry<?>>, List<RegistrySynchronization.PackedRegistryEntry>>) field(contents, "elements");
            return elements.getOrDefault(registry, List.of()).stream().map(RegistrySynchronization.PackedRegistryEntry::id).toList();
        }

        /* a new client has no tags yet (the registries are shared by the
         * sections: the tags a section bound go) */
        void forgetTags() {
            for (Registry<?> registry : List.of(BuiltInRegistries.ITEM, BuiltInRegistries.BLOCK)) {
                forget(registry);
            }
        }

        /* the stack LivingEntity.getItemBySlot gives for a player: the
         * selected hotbar stack for MAINHAND (PlayerEquipment), the
         * EntityEquipment stack otherwise */
        ItemStack equipmentStack(final EquipmentSlot slot) {
            return slot == EquipmentSlot.MAINHAND ? this.inventory.getSelectedItem() : this.equipment.get(slot);
        }
    }

    /* not a Mojang class: the open menu the C test builds by hand (type,
     * container id, slot and data slot counts), as an AbstractContainerMenu */
    static final class TestMenu extends AbstractContainerMenu {
        TestMenu(final MenuType<?> type, final int containerId, final int slots, final int dataSlots) {
            super(type, containerId);
            SimpleContainer container = new SimpleContainer(slots);
            for (int i = 0; i < slots; i++) {
                this.addSlot(new Slot(container, i, 0, 0));
            }
            this.addDataSlots(new SimpleContainerData(dataSlots));
        }

        @Override
        public ItemStack quickMoveStack(final Player player, final int slotIndex) {
            return ItemStack.EMPTY;
        }

        @Override
        public boolean stillValid(final Player player) {
            return true;
        }
    }

    /* Registry.prepareTagReload(...).apply() of no tag: the registry as a
     * client has it before any update_tags */
    static <T> void forget(final Registry<T> registry) {
        registry.prepareTagReload(new TagLoader.LoadResult<>(registry.key(), Map.of())).apply();
    }

    /* ClientPacketListener.handleUpdateTags / updateTags on a remote
     * connection (RegistryDataCollector does the same for the tags of the
     * configuration): Registry.prepareTagReload(NetworkPayload.resolve) of
     * each registry named, then apply, so it holds exactly the received tags */
    @SuppressWarnings({"unchecked", "rawtypes"})
    static void bindTags(final Map<ResourceKey<? extends Registry<?>>, TagNetworkSerialization.NetworkPayload> tags) {
        List<Registry.PendingTags<?>> pending = new ArrayList<>();
        tags.forEach((key, payload) -> {
            Registry registry = access.lookupOrThrow((ResourceKey) key);
            pending.add(registry.prepareTagReload(payload.resolve(registry)));
        });
        pending.forEach(Registry.PendingTags::apply);
    }

    record TagQuery(String registry, String tag, int id) {
        /* Registry.get(TagKey) of the client's registry, then
         * HolderSet.contains of the holder with that id */
        @SuppressWarnings({"unchecked", "rawtypes"})
        boolean contains() {
            ResourceKey registryKey = ResourceKey.createRegistryKey(Identifier.parse(this.registry));
            Registry registry = access.lookupOrThrow(registryKey);
            Optional<HolderSet.Named> set = registry.get(TagKey.create(registryKey, Identifier.parse(this.tag)));
            Optional<Holder.Reference> holder = registry.get(this.id);
            return set.isPresent() && holder.isPresent() && set.get().contains(holder.get());
        }
    }

    static void tagQueries(final String name, final List<TagQuery> queries) {
        line("static const InvTagQuery " + name + "[] = {");
        List<String> rows = new ArrayList<>();
        for (TagQuery query : queries) {
            rows.add("{ " + quote(query.registry()) + ", " + quote(query.tag()) + ", " + itemRefOrId(query) + ", " + bool(query.contains()) + " }");
        }
        tableRows(rows, null);
    }

    static String itemRefOrId(final TagQuery query) {
        return query.registry().endsWith("item") ? itemRef(query.id()) : Integer.toString(query.id());
    }

    /* EnchantmentHelper.getTridentSpinAttackStrength without the holder,
     * which it only asks for a RandomSource */
    static float spinAttackStrength(final ItemStack stack) {
        MutableFloat strength = new MutableFloat(0.0F);
        ItemEnchantments enchantments = stack.getOrDefault(DataComponents.ENCHANTMENTS, ItemEnchantments.EMPTY);
        for (Object2IntMap.Entry<Holder<Enchantment>> entry : enchantments.entrySet()) {
            entry.getKey().value().modifyTridentSpinAttackStrength(RandomSource.create(0L), entry.getIntValue(), strength);
        }
        return strength.floatValue();
    }

    /* the static registries and an enchantment registry with the given
     * keys in that order, each the vanilla enchantment (a placeholder for a
     * key the vanilla data lacks, never looked up) */
    static RegistryAccess enchantmentAccess(final List<Identifier> keys) {
        HolderLookup.RegistryLookup<Enchantment> vanilla = world.lookupOrThrow(Registries.ENCHANTMENT);
        MappedRegistry<Enchantment> registry = new MappedRegistry<>(Registries.ENCHANTMENT, com.mojang.serialization.Lifecycle.stable());
        Enchantment.EnchantmentDefinition anyDefinition = vanilla.listElements().findFirst().orElseThrow().value().definition();
        for (Identifier key : keys) {
            ResourceKey<Enchantment> resourceKey = ResourceKey.create(Registries.ENCHANTMENT, key);
            Enchantment value = vanilla.get(resourceKey).map(Holder::value)
                .orElseGet(() -> new Enchantment(Component.literal(key.toString()), anyDefinition, HolderSet.empty(), DataComponentMap.EMPTY));
            registry.register(resourceKey, value, RegistrationInfo.BUILT_IN);
        }
        registry.freeze();
        List<Registry<?>> registries = new ArrayList<>();
        BuiltInRegistries.REGISTRY.forEach(registries::add);
        registries.add(registry);
        return new RegistryAccess.ImmutableRegistryAccess(registries).freeze();
    }

    /* RecipePropertySet of the items in this order (RecipePropertySet.create
     * keeps them in a hash-ordered set) */
    static RecipePropertySet propertySet(final Item... items) {
        Set<Holder<Item>> holders = new LinkedHashSet<>();
        for (Item item : items) {
            holders.add(item.builtInRegistryHolder());
        }
        try {
            Constructor<RecipePropertySet> constructor = RecipePropertySet.class.getDeclaredConstructor(Set.class);
            constructor.setAccessible(true);
            return constructor.newInstance(Collections.unmodifiableSet(holders));
        } catch (ReflectiveOperationException e) {
            throw new IllegalStateException(e);
        }
    }

    static String ingredientTag(final Ingredient ingredient) {
        if (ingredient.display() instanceof SlotDisplay.TagSlotDisplay display) {
            return display.tag().unwrapKey().map(key -> key.location().toString()).orElse(null);
        }
        return null;
    }

    static String offerRow(final MerchantOffer offer) {
        ItemCost costA = offer.getItemCostA();
        Optional<ItemCost> costB = offer.getItemCostB();
        return "{ " + itemRef(BuiltInRegistries.ITEM.getId(costA.item().value())) + ", " + costA.count() + ", "
            + bool(costB.isPresent()) + ", " + costB.map(cost -> itemRef(BuiltInRegistries.ITEM.getId(cost.item().value()))).orElse("0") + ", "
            + costB.map(ItemCost::count).orElse(0) + ", " + quote(enc(offer.getResult())) + ", "
            + offer.getUses() + ", " + offer.getMaxUses() + ", " + offer.getXp() + ", " + offer.getSpecialPriceDiff() + ", "
            + offer.getDemand() + ", " + bits(offer.getPriceMultiplier()) + ", " + bool(offer.isOutOfStock()) + " }";
    }

    static String features(final FeatureFlagSet set) {
        List<String> names = new ArrayList<>();
        for (FeatureFlag flag : List.of(FeatureFlags.VANILLA, FeatureFlags.TRADE_REBALANCE, FeatureFlags.REDSTONE_EXPERIMENTS,
            FeatureFlags.MINECART_IMPROVEMENTS)) {
            if (set.contains(flag)) {
                Identifier name = FeatureFlags.REGISTRY.toNames(FeatureFlagSet.of(flag)).iterator().next();
                names.add("MC777_FEATURE_" + name.getPath().toUpperCase());
            }
        }
        if (names.isEmpty()) {
            return "0U";
        }
        return names.size() == 1 ? names.get(0) : "(" + String.join(" | ", names) + ")";
    }

    static String equippable(final ItemStack stack) {
        Equippable equippable = stack.get(DataComponents.EQUIPPABLE);
        return equippable == null ? "-1" : "MC777_SLOT_" + equippable.slot().name();
    }

    static int inventorySlot(final EquipmentSlot slot) {
        for (var entry : Inventory.EQUIPMENT_SLOT_MAPPING.int2ObjectEntrySet()) {
            if (entry.getValue() == slot) {
                return entry.getIntKey();
            }
        }
        throw new IllegalArgumentException("no inventory slot for " + slot);
    }

    static int dataSlots(final AbstractContainerMenu menu) {
        return ((List<?>) fieldOf(AbstractContainerMenu.class, menu, "dataSlots")).size();
    }

    static int cooldownEntries(final ItemCooldowns cooldowns) {
        return ((Map<?, ?>) field(cooldowns, "cooldowns")).size();
    }

    static ItemStack swordMulti() {
        ItemStack sword = new ItemStack(Items.DIAMOND_SWORD);
        sword.setDamageValue(3);
        sword.set(DataComponents.CUSTOM_NAME, Component.literal("x"));
        sword.remove(DataComponents.TOOL);
        sword.set(DataComponents.REPAIR_COST, 5);
        return sword;
    }

    // ------------------------------------------------------------- codecs

    record Decoded<V>(V value, RuntimeException error, int left) {
    }

    static RegistryFriendlyByteBuf buffer(final RegistryAccess registries, final String hex) {
        RegistryFriendlyByteBuf buf = new RegistryFriendlyByteBuf(Unpooled.buffer(), registries);
        buf.writeBytes(HEX.parseHex(hex));
        return buf;
    }

    static String hex(final ByteBuf buf) {
        byte[] bytes = new byte[buf.readableBytes()];
        buf.getBytes(buf.readerIndex(), bytes);
        return HEX.formatHex(bytes);
    }

    static <V> String encode(final StreamCodec<? super RegistryFriendlyByteBuf, V> codec, final V value) {
        return encode(access, codec, value);
    }

    static <V> String encode(final RegistryAccess registries, final StreamCodec<? super RegistryFriendlyByteBuf, V> codec, final V value) {
        RegistryFriendlyByteBuf buf = buffer(registries, "");
        codec.encode(buf, value);
        return hex(buf);
    }

    static <V> Decoded<V> decode(final RegistryAccess registries, final StreamCodec<? super RegistryFriendlyByteBuf, V> codec, final String hex) {
        RegistryFriendlyByteBuf buf = buffer(registries, hex);
        try {
            V value = codec.decode(buf);
            return new Decoded<>(value, null, buf.readableBytes());
        } catch (RuntimeException e) {
            return new Decoded<>(null, e, buf.readableBytes());
        }
    }

    static ItemStack decodeOk(final String hex) {
        Decoded<ItemStack> decoded = decode(access, ItemStack.OPTIONAL_STREAM_CODEC, hex);
        if (decoded.error() != null) {
            throw new IllegalStateException("decode of " + hex + " throws", decoded.error());
        }
        requireConsumed(decoded, hex);
        return decoded.value();
    }

    static void requireConsumed(final Decoded<?> decoded, final String hex) {
        if (decoded.left() != 0) {
            throw new IllegalStateException("decode of " + hex + " leaves " + decoded.left() + " bytes");
        }
    }

    static String enc(final ItemStack stack) {
        return encode(ItemStack.OPTIONAL_STREAM_CODEC, stack);
    }

    static String encUntrusted(final ItemStack stack) {
        return encode(ItemStack.OPTIONAL_UNTRUSTED_STREAM_CODEC, stack);
    }

    static String patch(final ItemStack stack) {
        return patch(stack.getComponentsPatch());
    }

    static String patch(final DataComponentPatch patch) {
        return encode(DataComponentPatch.STREAM_CODEC, patch);
    }

    static String setSlot(final int containerId, final int stateId, final int slot, final ItemStack stack) {
        return encode(ClientboundContainerSetSlotPacket.STREAM_CODEC, new ClientboundContainerSetSlotPacket(containerId, stateId, slot, stack));
    }

    static String setData(final int containerId, final int id, final int value) {
        return encode(ClientboundContainerSetDataPacket.STREAM_CODEC, new ClientboundContainerSetDataPacket(containerId, id, value));
    }

    static String slotDisplayType(final SlotDisplay.Type<?> type) {
        return varint(BuiltInRegistries.SLOT_DISPLAY.getId(type));
    }

    /* the protocol's VarInt, Int, Float and String layouts, for bodies
     * Mojang's codecs cannot write */
    static String varint(final int value) {
        StringBuilder out = new StringBuilder();
        int rest = value;
        do {
            int b = rest & 0x7F;
            rest >>>= 7;
            out.append(String.format("%02x", rest != 0 ? b | 0x80 : b));
        } while (rest != 0);
        return out.toString();
    }

    static String int32(final int value) {
        return String.format("%08x", value);
    }

    static String float32(final float value) {
        return int32(Float.floatToIntBits(value));
    }

    static String string(final String text) {
        byte[] bytes = text.getBytes(StandardCharsets.UTF_8);
        return varint(bytes.length) + HEX.formatHex(bytes);
    }

    static int itemId(final Item item) {
        return BuiltInRegistries.ITEM.getId(item);
    }

    static int typeId(final net.minecraft.core.component.DataComponentType<?> type) {
        return BuiltInRegistries.DATA_COMPONENT_TYPE.getId(type);
    }

    static boolean throwsOn(final Runnable action) {
        try {
            action.run();
            return false;
        } catch (RuntimeException e) {
            return true;
        }
    }

    static Object field(final Object owner, final String name) {
        return fieldOf(owner.getClass(), owner, name);
    }

    static Object fieldOf(final Class<?> type, final Object owner, final String name) {
        try {
            Field field = type.getDeclaredField(name);
            field.setAccessible(true);
            return field.get(owner);
        } catch (ReflectiveOperationException e) {
            throw new IllegalStateException(e);
        }
    }

    // ------------------------------------------------------------- output

    static void line(final String text) {
        OUT.append(text).append('\n');
    }

    static void begin(final String section) {
        line("/* ---- BEGIN GENERATED expected: " + RUN_SH + " [" + section + "] ---- */");
    }

    static void end() {
        line("/* ---- END GENERATED expected ---- */");
    }

    /* a C comment, wrapped at WIDTH */
    static void comment(final String text) {
        List<String> lines = wrap(text, WIDTH - 6);
        if (lines.size() == 1) {
            line("/* " + lines.get(0) + " */");
            return;
        }
        for (int i = 0; i < lines.size(); i++) {
            line((i == 0 ? "/* " : " * ") + lines.get(i) + (i == lines.size() - 1 ? " */" : ""));
        }
    }

    static List<String> wrap(final String text, final int width) {
        List<String> lines = new ArrayList<>();
        StringBuilder current = new StringBuilder();
        for (String word : text.split(" ")) {
            if (current.length() > 0 && current.length() + 1 + word.length() > width) {
                lines.add(current.toString());
                current.setLength(0);
            }
            if (current.length() > 0) {
                current.append(' ');
            }
            current.append(word);
        }
        lines.add(current.toString());
        return lines;
    }

    /* text, then what as a trailing comment, or as a comment line above
     * when the two do not fit in WIDTH */
    static void withNote(final String text, final String what) {
        if (what == null) {
            line(text);
        } else if (text.length() + what.length() + 7 <= WIDTH) {
            line(text + " /* " + what + " */");
        } else {
            comment(what);
            line(text);
        }
    }

    static void define(final String name, final String value, final String what) {
        withNote("#define " + name + " " + value, what);
    }

    static void defineHex(final String name, final String hex, final String what) {
        String text = "#define " + name + " " + quote(hex);
        if (text.length() <= WIDTH && hex.length() <= HEX_PIECE) {
            withNote(text, what);
            return;
        }
        if (what != null) {
            comment(what);
        }
        line("#define " + name + " \\");
        List<String> pieces = pieces(hex);
        for (int i = 0; i < pieces.size(); i++) {
            line("    " + quote(pieces.get(i)) + (i == pieces.size() - 1 ? "" : " \\"));
        }
    }

    static void packet(final String name, final String hex, final Outcome outcome, final String what) {
        packetLines(name, quote(hex), pieces(hex).stream().map(InventoryUnitOracle::quote).toList(), outcome, what);
    }

    /* an InvPacket whose body is a #define written before */
    static void packetOf(final String name, final String body, final Outcome outcome, final String what) {
        packetLines(name, body, List.of(body), outcome, what);
    }

    /* on one line when it fits, else the body pieces and the outcome on lines of their own */
    static void packetLines(final String name, final String body, final List<String> pieces, final Outcome outcome, final String what) {
        String head = "static const InvPacket " + name + " = {";
        String text = head + " " + body + ", " + outcome.c + " };";
        if (pieces.size() == 1 && text.length() <= WIDTH) {
            withNote(text, what);
            return;
        }
        if (what != null) {
            comment(what);
        }
        line(head);
        for (int i = 0; i < pieces.size(); i++) {
            line("    " + pieces.get(i) + (i == pieces.size() - 1 ? "," : ""));
        }
        line("    " + outcome.c);
        line("};");
    }

    /* an array initializer on one line when it fits, else wrapped */
    static void array(final String declaration, final List<String> elements) {
        String text = declaration + " = { " + String.join(", ", elements) + " };";
        if (text.length() <= WIDTH) {
            line(text);
            return;
        }
        line(declaration + " = {");
        StringBuilder current = new StringBuilder("   ");
        for (int i = 0; i < elements.size(); i++) {
            String piece = elements.get(i) + (i == elements.size() - 1 ? "" : ",");
            if (current.length() > 3 && current.length() + 1 + piece.length() > WIDTH) {
                line(current.toString());
                current = new StringBuilder("   ");
            }
            current.append(' ').append(piece);
        }
        line(current.toString());
        line("};");
    }

    /* the rows of a table ("{ a, b, ... }"), each with its note; a row too
     * long for WIDTH is wrapped between its elements */
    static void tableRows(final List<String> rows, final List<String> notes) {
        for (int i = 0; i < rows.size(); i++) {
            String last = i == rows.size() - 1 ? "" : ",";
            String text = "    " + rows.get(i) + last;
            String note = notes == null ? null : notes.get(i);
            if (text.length() <= WIDTH) {
                withRowNote(text, note);
                continue;
            }
            if (note != null) {
                line("    /* " + note + " */");
            }
            List<String> elements = rowElements(rows.get(i));
            StringBuilder current = new StringBuilder("    {");
            for (int j = 0; j < elements.size(); j++) {
                String piece = elements.get(j) + (j == elements.size() - 1 ? " }" + last : ",");
                if (current.length() > 6 && current.length() + 1 + piece.length() > WIDTH) {
                    line(current.toString());
                    current = new StringBuilder("     ");
                }
                current.append(' ').append(piece);
            }
            line(current.toString());
        }
        line("};");
    }

    static void withRowNote(final String text, final String note) {
        if (note == null) {
            line(text);
        } else if (text.length() + note.length() + 7 <= WIDTH) {
            line(text + " /* " + note + " */");
        } else {
            line("    /* " + note + " */");
            line(text);
        }
    }

    /* the elements of "{ a, b, ... }", split at the commas outside string literals */
    static List<String> rowElements(final String row) {
        String inner = row.substring(2, row.length() - 2);
        List<String> elements = new ArrayList<>();
        StringBuilder current = new StringBuilder();
        boolean quoted = false;
        for (int i = 0; i < inner.length(); i++) {
            char c = inner.charAt(i);
            if (c == '\\' && quoted) {
                current.append(c).append(inner.charAt(++i));
                continue;
            }
            if (c == '"') {
                quoted = !quoted;
            }
            if (c == ',' && !quoted) {
                elements.add(current.toString().trim());
                current.setLength(0);
                continue;
            }
            current.append(c);
        }
        elements.add(current.toString().trim());
        return elements;
    }

    static List<String> pieces(final String hex) {
        List<String> pieces = new ArrayList<>();
        for (int i = 0; i < hex.length(); i += HEX_PIECE) {
            pieces.add(hex.substring(i, Math.min(hex.length(), i + HEX_PIECE)));
        }
        return pieces;
    }

    static String quote(final String text) {
        if (text == null) {
            return "NULL";
        }
        StringBuilder out = new StringBuilder("\"");
        for (char c : text.toCharArray()) {
            if (c == '"' || c == '\\') {
                out.append('\\');
            }
            out.append(c);
        }
        return out.append('"').toString();
    }

    static String bool(final boolean value) {
        return value ? "true" : "false";
    }

    static String bits(final float value) {
        return Integer.toUnsignedString(Float.floatToIntBits(value)) + "U";
    }

    static String unsigned(final int value) {
        return value + "U";
    }

    static String itemRef(final ItemStack stack) {
        return itemRef(stack.isEmpty() ? 0 : BuiltInRegistries.ITEM.getId(stack.getItem()));
    }

    static String itemRef(final int id) {
        return ITEM_NAMES.getOrDefault(id, Integer.toString(id));
    }
}
