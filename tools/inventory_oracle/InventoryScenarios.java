/*
 * The INVENTORY/MENUS scenarios of the inventory oracle. Each scenario is a
 * short session a player could have on a vanilla server: the server's setup
 * packets, then the clicks, keys and screen buttons of the player. The
 * oracle (InventoryOracle) runs them through Mojang code and writes what
 * the client sends and holds after every action.
 *
 * Slot numbers are menu slot indices; t.menuSlot(i) gives the menu slot
 * that shows Inventory slot i (0-8 hotbar, 9-35 main, 40 offhand).
 */

import java.util.HashMap;
import java.util.Map;
import java.util.Optional;
import net.minecraft.core.Holder;
import net.minecraft.core.component.DataComponents;
import net.minecraft.core.registries.Registries;
import net.minecraft.network.chat.Component;
import net.minecraft.network.protocol.game.ClientboundMerchantOffersPacket;
import net.minecraft.network.protocol.game.ClientboundRemoveEntitiesPacket;
import net.minecraft.network.protocol.game.ClientboundSetExperiencePacket;
import net.minecraft.world.effect.MobEffects;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.entity.EntitySpawnReason;
import net.minecraft.world.entity.EntityType;
import net.minecraft.world.entity.EntityTypes;
import net.minecraft.world.entity.animal.equine.AbstractChestedHorse;
import net.minecraft.world.entity.animal.equine.AbstractHorse;
import net.minecraft.world.entity.animal.nautilus.AbstractNautilus;
import net.minecraft.world.inventory.ContainerInput;
import net.minecraft.world.inventory.MenuType;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.DyeColor;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.Items;
import net.minecraft.world.item.alchemy.PotionContents;
import net.minecraft.world.item.alchemy.Potions;
import net.minecraft.world.item.enchantment.Enchantment;
import net.minecraft.world.item.enchantment.Enchantments;
import net.minecraft.world.item.trading.ItemCost;
import net.minecraft.world.item.trading.MerchantOffer;
import net.minecraft.world.item.trading.MerchantOffers;
import net.minecraft.world.level.GameType;
import net.minecraft.world.level.saveddata.maps.MapId;
import net.minecraft.resources.ResourceKey;

final class InventoryScenarios {
    private InventoryScenarios() {
    }

    static ItemStack s(final Item item, final int count) {
        return new ItemStack(item, count);
    }

    static Map<Integer, ItemStack> slots(final Object... pairs) {
        Map<Integer, ItemStack> map = new HashMap<>();
        for (int i = 0; i < pairs.length; i += 2) {
            map.put((Integer) pairs[i], (ItemStack) pairs[i + 1]);
        }
        return map;
    }

    static Holder<Enchantment> enchantment(final InventoryOracle o, final ResourceKey<Enchantment> key) {
        return o.env.registries.lookupOrThrow(Registries.ENCHANTMENT).getOrThrow(key);
    }

    /* a sword enchantment and the curse of vanishing: the first of the
     * enchantments for which the client decodes the pair in wire order
     * (InventoryOracle.Trace.roundTrip); which two enchantments share a
     * bucket of the decoded map depends on the JVM's identity hash codes */
    @SafeVarargs
    static net.minecraft.world.item.enchantment.ItemEnchantments stableEnchantments(final InventoryOracle o, final InventoryOracle.Trace t,
        final ResourceKey<Enchantment>... candidates) {
        for (ResourceKey<Enchantment> candidate : candidates) {
            var enchantments = new net.minecraft.world.item.enchantment.ItemEnchantments.Mutable(
                net.minecraft.world.item.enchantment.ItemEnchantments.EMPTY);
            enchantments.set(enchantment(o, candidate), 3);
            enchantments.set(enchantment(o, Enchantments.VANISHING_CURSE), 1);
            var value = enchantments.toImmutable();
            if (t.decodesStably(DataComponents.ENCHANTMENTS, value)) {
                return value;
            }
        }
        throw new IllegalStateException(t.name + ": no enchantment pair decodes in its own order");
    }

    static void all(final InventoryOracle o) throws Exception {
        chestPickupPlace(o);
        chestRightClickSplit(o);
        chestShiftClick(o);
        chestDragLeft(o);
        chestDragRight(o);
        chestDragManySlots(o);
        chestDoubleClickCollect(o);
        hotbarNumberSwap(o);
        offhandSwapInMenu(o);
        offhandSwapKey(o);
        throwQ(o);
        throwCtrlQ(o);
        creativeClone(o);
        armorShiftEquip(o);
        shieldShiftToOffhand(o);
        dispenserShiftClick(o);
        dropperPlace(o);
        hopperShift(o);
        shulkerRejectsShulker(o);
        craftingTableGridPlace(o);
        furnaceShiftFuelVsSmeltable(o);
        smokerBlastFurnaceFilters(o);
        brewingStandSlots(o);
        beaconPayment(o);
        anvilPlace(o);
        enchantingLapisAndButton(o);
        grindstone(o);
        stonecutterButton(o);
        loomSlots(o);
        smithingTemplate(o);
        cartography(o);
        lecternButtons(o);
        merchantSelectTrade(o);
        maxStackSizeComponent(o);
        containerSetDataFurnaceProgress(o);
        hotbarSelectTick(o);
        dropKey(o);
        pickBlockPacket(o);
        creativeSetSlot(o);
        useItemHandOrder(o);
        releaseUseItem(o);
        respawnResetsInventory(o);
    }

    // ----------------------------------------------------------- chests

    static void chestPickupPlace(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("chest_pickup_place");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.STONE, 32));
        t.inv(9, s(Items.DIRT, 5));
        t.open(1, MenuType.GENERIC_9x3);
        t.content(1, slots(0, s(Items.DIRT, 16), 4, s(Items.OAK_PLANKS, 64)));
        t.begin();
        t.comment("left click picks the whole stack up, left click on an empty slot puts it down");
        t.pickup(0, 0);
        t.pickup(5, 0);
        t.comment("pick the stone up, swap it with the dirt");
        t.pickup(t.menuSlot(0), 0);
        t.pickup(5, 0);
        t.comment("dirt onto the 5 dirt of the main inventory: merges");
        t.pickup(t.menuSlot(9), 0);
        t.comment("pick the 21 dirt up and click the full planks: the stacks swap");
        t.pickup(t.menuSlot(9), 0);
        t.pickup(4, 0);
        t.comment("outside the window: right click drops one, left click drops the rest");
        t.pickup(-999, 1);
        t.pickup(-999, 0);
        t.finish();
    }

    static void chestRightClickSplit(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("chest_right_click_split");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.COBBLESTONE, 33));
        t.inv(1, s(Items.DIRT, 1));
        t.open(2, MenuType.GENERIC_9x1);
        t.content(5, slots(0, s(Items.COBBLESTONE, 10), 1, s(Items.SAND, 7)));
        t.begin();
        t.comment("right click on 33: carries the larger half (17)");
        t.pickup(t.menuSlot(0), 1);
        t.comment("right click on an empty slot and on the same item: one each");
        t.pickup(2, 1);
        t.pickup(2, 1);
        t.pickup(0, 1);
        t.comment("right click with cobblestone on sand: swap");
        t.pickup(1, 1);
        t.comment("right click on a single item takes it");
        t.pickup(t.menuSlot(1), 1);
        t.pickup(t.menuSlot(1), 0);
        t.pickup(t.menuSlot(1), 1);
        t.finish();
    }

    static void chestShiftClick(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("chest_shift_click");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.STONE, 40));
        t.inv(5, s(Items.STONE, 64));
        t.inv(10, s(Items.STONE, 60));
        t.inv(11, s(Items.GLASS, 3));
        t.open(1, MenuType.GENERIC_9x3);
        t.content(1, slots(0, s(Items.STONE, 30), 3, s(Items.GLASS, 64), 26, s(Items.IRON_INGOT, 12)));
        t.begin();
        t.comment("container to inventory: fills partial stone stacks backwards, then empty slots");
        t.quickMove(0);
        t.comment("inventory to container: merges into the chest stone, then the first empty slot");
        t.quickMove(t.menuSlot(0));
        t.quickMove(t.menuSlot(11));
        t.quickMove(26);
        t.comment("shift click on an empty slot does nothing");
        t.quickMove(8);
        t.finish();
    }

    static void chestDragLeft(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("chest_drag_left");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.STONE, 64));
        t.open(1, MenuType.GENERIC_9x3);
        t.content(1, slots(2, s(Items.STONE, 50), 3, s(Items.DIRT, 1)));
        t.begin();
        t.pickup(t.menuSlot(0), 0);
        t.comment("left drag of 64 stone over five slots: the dirt slot is skipped, 16 each, the slot with 50 takes 14");
        t.drag(0, 0, 1, 2, 3, 4);
        t.comment("left drag of the 2 left over two slots: one each");
        t.drag(0, 5, 6);
        t.pickup(t.menuSlot(0), 0);
        t.finish();
    }

    static void chestDragRight(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("chest_drag_right");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.OAK_LOG, 5));
        t.open(1, MenuType.GENERIC_9x3);
        t.content(1, slots(1, s(Items.OAK_LOG, 63)));
        t.begin();
        t.pickup(t.menuSlot(0), 0);
        t.comment("right drag: one log per slot, the slot with 63 fills up to 64");
        t.drag(1, 0, 1, 2, 9, 10);
        t.comment("a drag with nothing carried changes nothing");
        t.drag(1, 11, 12, 13);
        t.finish();
    }

    static void chestDragManySlots(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("chest_drag_many_slots");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.STONE, 64));
        t.inv(1, s(Items.STONE, 64));
        t.open(1, MenuType.GENERIC_9x6);
        t.content(1, slots());
        t.begin();
        t.pickup(t.menuSlot(0), 0);
        t.comment("left drag over 20 slots: 21 changed slots in one container_click (Int2ObjectOpenHashMap rehash)");
        t.drag(0, 0, 7, 13, 18, 22, 25, 31, 34, 40, 41, 42, 43, 44, 45, 46, 47, 50, 51, 52, 53);
        t.pickup(t.menuSlot(1), 0);
        t.comment("right drag of the 4 stone left over all 36 player inventory slots: one per slot until none is left");
        int[] player = new int[36];
        for (int i = 0; i < 36; i++) {
            player[i] = 54 + i;
        }
        t.drag(1, player);
        t.finish();
    }

    static void chestDoubleClickCollect(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("chest_double_click_collect");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.BONE, 3));
        t.inv(9, s(Items.BONE, 64));
        t.inv(20, s(Items.BONE, 10));
        t.open(1, MenuType.GENERIC_9x3);
        t.content(1, slots(0, s(Items.BONE, 5), 6, s(Items.BONE, 20), 7, s(Items.ARROW, 4)));
        t.begin();
        t.comment("double click: PICKUP takes the stack, PICKUP_ALL gathers partial stacks first, full stacks last");
        t.pickup(0, 0);
        t.click(1, 0, 0, ContainerInput.PICKUP_ALL);
        t.pickup(0, 0);
        t.comment("pick the 38 bones of the main inventory up, double click with button 1 (the backward pass)");
        t.pickup(t.menuSlot(9), 0);
        t.click(1, t.menuSlot(9), 1, ContainerInput.PICKUP_ALL);
        t.finish();
    }

    static void hotbarNumberSwap(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("hotbar_number_swap");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.STONE, 10));
        t.inv(3, s(Items.IRON_SWORD, 1));
        t.open(1, MenuType.GENERIC_9x3);
        t.content(1, slots(0, s(Items.DIRT, 20), 1, s(Items.GOLD_INGOT, 2)));
        t.begin();
        t.comment("number key 1 over the dirt: swap with hotbar 0");
        t.click(1, 0, 0, ContainerInput.SWAP);
        t.comment("number key 4 over an empty chest slot: the sword moves into it");
        t.click(1, 5, 3, ContainerInput.SWAP);
        t.comment("number key 9 over the gold: hotbar 8 is empty, the gold moves there");
        t.click(1, 1, 8, ContainerInput.SWAP);
        t.comment("number key 1 over hotbar slot 0 itself: nothing changes");
        t.click(1, t.menuSlot(0), 0, ContainerInput.SWAP);
        t.finish();
    }

    static void offhandSwapInMenu(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("offhand_swap_in_menu");
        t.gamemode(GameType.SURVIVAL);
        t.inv(40, s(Items.TORCH, 12));
        t.inv(9, s(Items.SHIELD, 1));
        t.open(1, MenuType.GENERIC_9x3);
        t.content(1, slots(0, s(Items.BREAD, 4)));
        t.begin();
        t.comment("offhand key (SWAP, button 40) over the bread in the chest");
        t.click(1, 0, 40, ContainerInput.SWAP);
        t.click(1, 3, 40, ContainerInput.SWAP);
        t.close();
        t.comment("in the inventory screen: SWAP 40 over the shield and over the offhand slot itself");
        t.click(0, 9, 40, ContainerInput.SWAP);
        t.click(0, 45, 40, ContainerInput.SWAP);
        t.click(0, 36, 40, ContainerInput.SWAP);
        t.finish();
    }

    static void offhandSwapKey(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("offhand_swap_key");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.SHIELD, 1));
        t.inv(40, s(Items.TORCH, 5));
        t.held(0);
        t.begin();
        t.comment("the swap key sends SWAP_ITEM_WITH_OFFHAND; the client changes nothing until the server answers");
        t.swapOffhand();
        t.packet(new net.minecraft.network.protocol.game.ClientboundContainerSetSlotPacket(0, 1, 36, s(Items.TORCH, 5)));
        t.packet(new net.minecraft.network.protocol.game.ClientboundContainerSetSlotPacket(0, 2, 45, s(Items.SHIELD, 1)));
        t.hotbar(2);
        t.swapOffhand();
        t.tick();
        t.finish();
    }

    static void throwQ(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("throw_q");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.EGG, 16));
        t.open(1, MenuType.GENERIC_9x3);
        t.content(1, slots(0, s(Items.APPLE, 3)));
        t.begin();
        t.comment("Q over a slot: THROW button 0 drops one");
        t.click(1, 0, 0, ContainerInput.THROW);
        t.click(1, t.menuSlot(0), 0, ContainerInput.THROW);
        t.comment("Q over an empty slot and with a carried stack: nothing");
        t.click(1, 5, 0, ContainerInput.THROW);
        t.pickup(0, 0);
        t.click(1, t.menuSlot(0), 0, ContainerInput.THROW);
        t.finish();
    }

    static void throwCtrlQ(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("throw_ctrl_q");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.ARROW, 40));
        t.inv(1, s(Items.DIAMOND_PICKAXE, 1));
        t.open(1, MenuType.GENERIC_9x3);
        t.content(1, slots(0, s(Items.COAL, 64)));
        t.begin();
        t.comment("ctrl+Q: THROW button 1 drops the whole stack");
        t.click(1, 0, 1, ContainerInput.THROW);
        t.click(1, t.menuSlot(0), 1, ContainerInput.THROW);
        t.click(1, t.menuSlot(1), 1, ContainerInput.THROW);
        t.finish();
    }

    static void creativeClone(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("creative_clone");
        t.gamemode(GameType.CREATIVE);
        t.inv(0, s(Items.DIAMOND_SWORD, 1));
        t.open(1, MenuType.GENERIC_9x3);
        t.content(1, slots(0, s(Items.ENDER_PEARL, 2), 1, s(Items.REDSTONE, 9)));
        t.begin();
        t.comment("middle click in creative: a full stack of the slot's item is carried");
        t.click(1, 0, 2, ContainerInput.CLONE);
        t.comment("with something carried the clone does nothing");
        t.click(1, 1, 2, ContainerInput.CLONE);
        t.pickup(9, 0);
        t.click(1, t.menuSlot(0), 2, ContainerInput.CLONE);
        t.pickup(10, 0);
        t.comment("Q in creative with a chest open: no creative drop packet");
        t.click(1, 1, 0, ContainerInput.THROW);
        t.finish();
    }

    // ------------------------------------------------ player inventory

    static void armorShiftEquip(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("armor_shift_equip");
        t.gamemode(GameType.SURVIVAL);
        t.inv(9, s(Items.DIAMOND_HELMET, 1));
        t.inv(10, s(Items.IRON_CHESTPLATE, 1));
        t.inv(11, s(Items.GOLDEN_BOOTS, 1));
        t.inv(12, s(Items.LEATHER_HELMET, 1));
        t.inv(0, s(Items.ELYTRA, 1));
        t.begin();
        t.comment("shift click armor from the main inventory: equips into the free armor slot");
        t.quickMove(9);
        t.quickMove(10);
        t.quickMove(11);
        t.comment("helmet slot already full: the leather helmet goes to the hotbar");
        t.quickMove(12);
        t.comment("elytra from the hotbar: chest slot is full, moves into the main inventory");
        t.quickMove(36);
        t.comment("shift click the helmet out of its armor slot");
        t.quickMove(5);
        t.comment("pick the chestplate up and put it on the head slot: refused");
        t.pickup(6, 0);
        t.pickup(5, 0);
        t.pickup(6, 0);
        t.finish();
    }

    static void shieldShiftToOffhand(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("shield_shift_to_offhand");
        t.gamemode(GameType.SURVIVAL);
        t.inv(9, s(Items.SHIELD, 1));
        t.inv(10, s(Items.TOTEM_OF_UNDYING, 1));
        t.inv(0, s(Items.STONE, 5));
        t.begin();
        t.comment("shift click a shield: equippable in the offhand, goes to slot 45");
        t.quickMove(9);
        t.comment("offhand full: the totem goes to the hotbar");
        t.quickMove(10);
        t.comment("shift click from the offhand back to the inventory");
        t.quickMove(45);
        t.comment("put stone in the offhand by hand");
        t.pickup(36, 0);
        t.pickup(45, 0);
        t.quickMove(45);
        t.finish();
    }

    // --------------------------------------------- dispenser, dropper, hopper, shulker

    static void dispenserShiftClick(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("dispenser_shift_click");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.ARROW, 64));
        t.inv(1, s(Items.ARROW, 20));
        t.inv(9, s(Items.FIRE_CHARGE, 5));
        t.open(3, MenuType.GENERIC_3x3);
        t.content(1, slots(4, s(Items.ARROW, 60), 8, s(Items.WATER_BUCKET, 1)));
        t.begin();
        t.comment("dispenser: shift click into the grid merges with slot 4, then empty slots from 0");
        t.quickMove(t.menuSlot(0));
        t.quickMove(t.menuSlot(1));
        t.quickMove(t.menuSlot(9));
        t.comment("out of the grid: to the inventory");
        t.quickMove(8);
        t.quickMove(4);
        t.finish();
    }

    static void dropperPlace(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("dropper_place");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.DIAMOND, 7));
        t.open(1, MenuType.GENERIC_3x3);
        t.content(3, slots());
        t.begin();
        t.comment("dropper (generic_3x3): left drag over the grid, then single right clicks");
        t.pickup(t.menuSlot(0), 0);
        t.drag(0, 0, 2, 6);
        t.pickup(4, 1);
        t.pickup(4, 1);
        t.pickup(8, 0);
        t.finish();
    }

    static void hopperShift(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("hopper_shift");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.IRON_NUGGET, 64));
        t.inv(1, s(Items.IRON_NUGGET, 64));
        t.inv(2, s(Items.IRON_NUGGET, 64));
        t.inv(3, s(Items.IRON_NUGGET, 64));
        t.inv(4, s(Items.IRON_NUGGET, 64));
        t.inv(5, s(Items.IRON_NUGGET, 64));
        t.open(1, MenuType.HOPPER);
        t.content(1, slots(0, s(Items.IRON_NUGGET, 10)));
        t.begin();
        t.comment("hopper: five slots fill up, the sixth stack stays");
        for (int i = 0; i < 6; i++) {
            t.quickMove(t.menuSlot(i));
        }
        t.comment("out of the hopper");
        t.quickMove(2);
        t.finish();
    }

    static void shulkerRejectsShulker(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("shulker_rejects_shulker");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.SHULKER_BOX, 1));
        t.inv(1, s(Items.DYED_SHULKER_BOX.pick(net.minecraft.world.item.DyeColor.RED), 1));
        t.inv(2, s(Items.STONE, 30));
        t.inv(3, s(Items.CHEST, 2));
        t.open(1, MenuType.SHULKER_BOX);
        t.content(1, slots());
        t.begin();
        t.comment("shulker boxes cannot go into a shulker box: shift click and pickup both refused");
        t.quickMove(t.menuSlot(0));
        t.pickup(t.menuSlot(1), 0);
        t.pickup(0, 0);
        t.click(1, 0, 0, ContainerInput.SWAP);
        t.pickup(t.menuSlot(1), 0);
        t.comment("other items, chests included, go in");
        t.quickMove(t.menuSlot(2));
        t.quickMove(t.menuSlot(3));
        t.finish();
    }

    // --------------------------------------------- crafting, furnaces, brewing

    static void craftingTableGridPlace(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("crafting_table_grid_place");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.OAK_PLANKS, 9));
        t.inv(1, s(Items.STICK, 4));
        t.open(1, MenuType.CRAFTING);
        t.content(1, slots());
        t.begin();
        t.comment("planks into the grid: the client computes no result (it comes from the server)");
        t.pickup(t.menuSlot(0), 0);
        t.drag(1, 1, 2, 4, 5);
        t.pickup(t.menuSlot(0), 0);
        t.comment("shift click from the inventory into the grid");
        t.quickMove(t.menuSlot(1));
        t.comment("the server sends the result");
        t.slot(1, 3, 0, s(Items.CRAFTING_TABLE, 1));
        t.comment("shift click out of the grid");
        t.quickMove(1);
        t.finish();
    }

    static void furnaceShiftFuelVsSmeltable(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("furnace_shift_fuel_vs_smeltable");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.RAW_IRON, 10));
        t.inv(1, s(Items.COAL, 8));
        t.inv(2, s(Items.OAK_LOG, 6));
        t.inv(3, s(Items.DIRT, 4));
        t.inv(9, s(Items.BUCKET, 2));
        t.inv(10, s(Items.LAVA_BUCKET, 1));
        t.open(1, MenuType.FURNACE);
        t.content(1, slots());
        t.begin();
        t.comment("smeltable goes to the input, fuel to the fuel slot");
        t.quickMove(t.menuSlot(0));
        t.quickMove(t.menuSlot(1));
        t.comment("logs smelt (charcoal) and burn: smeltables only try the input slot, which holds iron, so nothing moves");
        t.quickMove(t.menuSlot(2));
        t.comment("neither: hotbar to main inventory");
        t.quickMove(t.menuSlot(3));
        t.comment("take the coal out, shift click the lava bucket in as fuel; two empty buckets cannot swap with it (one bucket per fuel slot)");
        t.quickMove(1);
        t.quickMove(t.menuSlot(10));
        t.pickup(t.menuSlot(9), 0);
        t.pickup(1, 0);
        t.finish();
    }

    static void smokerBlastFurnaceFilters(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("smoker_blast_furnace_filters");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.BEEF, 5));
        t.inv(1, s(Items.RAW_IRON, 5));
        t.inv(2, s(Items.CHARCOAL, 3));
        t.inv(3, s(Items.RAW_GOLD, 4));
        t.inv(4, s(Items.PORKCHOP, 2));
        t.open(1, MenuType.SMOKER);
        t.content(1, slots());
        t.begin();
        t.comment("smoker: shift click puts beef in the input, raw iron moves within the inventory");
        t.quickMove(t.menuSlot(0));
        t.quickMove(t.menuSlot(1));
        t.comment("by hand any item goes into the input slot: the raw iron swaps with the beef");
        t.pickup(t.menuSlot(9), 0);
        t.pickup(0, 0);
        t.pickup(t.menuSlot(9), 0);
        t.close();
        t.comment("blast furnace: raw gold is an input, the porkchop is not, charcoal is fuel");
        t.open(2, MenuType.BLAST_FURNACE);
        t.content(1, slots());
        t.quickMove(t.menuSlot(3));
        t.quickMove(t.menuSlot(4));
        t.quickMove(t.menuSlot(2));
        t.finish();
    }

    static void brewingStandSlots(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("brewing_stand_slots");
        t.gamemode(GameType.SURVIVAL);
        ItemStack water = PotionContents.createItemStack(Items.POTION, Potions.WATER);
        t.inv(0, water.copy());
        t.inv(1, water.copy());
        t.inv(2, s(Items.NETHER_WART, 3));
        t.inv(3, s(Items.BLAZE_POWDER, 5));
        t.inv(4, s(Items.GLASS_BOTTLE, 4));
        t.inv(5, s(Items.DIRT, 1));
        t.open(1, MenuType.BREWING_STAND);
        t.content(1, slots());
        t.data(1, 1, 20);
        t.begin();
        t.comment("potions into the bottle slots, wart as ingredient, blaze powder as fuel");
        t.quickMove(t.menuSlot(0));
        t.quickMove(t.menuSlot(1));
        t.quickMove(t.menuSlot(2));
        t.quickMove(t.menuSlot(3));
        t.comment("glass bottles: potion inputs (stack size 1 in the potion slot)");
        t.quickMove(t.menuSlot(4));
        t.comment("dirt fits no slot of the stand: shift click moves it within the inventory, the ingredient slot refuses it");
        t.quickMove(t.menuSlot(5));
        t.pickup(t.menuSlot(9), 0);
        t.pickup(3, 0);
        t.pickup(t.menuSlot(9), 0);
        t.finish();
    }

    // ------------------------------------------------ beacon, anvil, enchanting

    static void beaconPayment(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("beacon_payment");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.IRON_INGOT, 1));
        t.inv(1, s(Items.STONE, 5));
        t.inv(2, s(Items.EMERALD, 4));
        t.open(1, MenuType.BEACON);
        t.content(1, slots());
        t.data(1, 0, 4);
        t.begin();
        t.comment("shift click moves a single payment item into the payment slot; a stack of 4 moves within the inventory");
        t.quickMove(t.menuSlot(0));
        t.quickMove(t.menuSlot(2));
        t.comment("stone is not a payment item: refused by hand");
        t.pickup(t.menuSlot(1), 0);
        t.pickup(0, 0);
        t.pickup(t.menuSlot(1), 0);
        t.comment("confirm: set_beacon, then the screen closes the container");
        t.beacon(MobEffects.SPEED, MobEffects.REGENERATION);
        t.finish();
    }

    static void anvilPlace(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("anvil_place");
        t.gamemode(GameType.SURVIVAL);
        ItemStack worn = s(Items.DIAMOND_SWORD, 1);
        worn.setDamageValue(1200);
        ItemStack worn2 = s(Items.DIAMOND_SWORD, 1);
        worn2.setDamageValue(800);
        t.inv(0, worn);
        t.inv(1, worn2);
        t.inv(2, s(Items.DIAMOND, 3));
        t.packet(new ClientboundSetExperiencePacket(0.0F, 1000, 30));
        t.open(1, MenuType.ANVIL);
        t.content(1, slots());
        t.begin();
        t.comment("first item in the left slot: the name box sends rename_item before the click");
        t.pickup(t.menuSlot(0), 0);
        t.pickup(0, 0);
        t.comment("second sword: the client computes the repaired result and its cost");
        t.quickMove(t.menuSlot(1));
        t.comment("typing a name renames the result");
        t.rename("Edge");
        t.rename("");
        t.comment("swap the addition for diamonds: unit repair");
        t.quickMove(1);
        t.quickMove(t.menuSlot(2));
        t.comment("take the repaired sword: the client pays the levels and uses up the inputs");
        t.quickMove(2);
        t.finish();
    }

    static void enchantingLapisAndButton(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("enchanting_lapis_and_button");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.IRON_PICKAXE, 1));
        t.inv(1, s(Items.LAPIS_LAZULI, 10));
        t.inv(2, s(Items.BOOK, 1));
        t.inv(3, s(Items.DIRT, 1));
        t.packet(new ClientboundSetExperiencePacket(0.5F, 1400, 30));
        t.open(1, MenuType.ENCHANTMENT);
        t.content(1, slots());
        t.begin();
        t.comment("lapis slot accepts only lapis; shift click routes lapis there");
        t.quickMove(t.menuSlot(1));
        t.pickup(t.menuSlot(3), 0);
        t.pickup(1, 0);
        t.pickup(t.menuSlot(3), 0);
        t.comment("the pickaxe goes into the item slot (one item)");
        t.quickMove(t.menuSlot(0));
        t.comment("the server sends costs, seed and clues");
        int efficiency = o.env.registries.lookupOrThrow(Registries.ENCHANTMENT).getId(enchantment(o, Enchantments.EFFICIENCY).value());
        t.data(1, 0, 5);
        t.data(1, 1, 14);
        t.data(1, 2, 30);
        t.data(1, 3, 12345);
        t.data(1, 4, efficiency);
        t.data(1, 5, efficiency);
        t.data(1, 6, efficiency);
        t.data(1, 7, 1);
        t.data(1, 8, 2);
        t.data(1, 9, 3);
        t.comment("the third button: clickMenuButton accepts (level 30, 10 lapis), container_button_click");
        t.button(1, 2);
        t.button(1, 0);
        t.finish();
    }

    static void grindstone(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("grindstone");
        t.gamemode(GameType.SURVIVAL);
        ItemStack sword = s(Items.IRON_SWORD, 1);
        sword.set(DataComponents.ENCHANTMENTS, stableEnchantments(o, t,
            Enchantments.SHARPNESS, Enchantments.SMITE, Enchantments.BANE_OF_ARTHROPODS, Enchantments.UNBREAKING,
            Enchantments.LOOTING, Enchantments.KNOCKBACK, Enchantments.FIRE_ASPECT));
        sword.setDamageValue(100);
        ItemStack sword2 = s(Items.IRON_SWORD, 1);
        sword2.setDamageValue(150);
        ItemStack book = s(Items.ENCHANTED_BOOK, 1);
        book.set(DataComponents.STORED_ENCHANTMENTS, net.minecraft.world.item.enchantment.ItemEnchantments.EMPTY);
        net.minecraft.world.item.enchantment.EnchantmentHelper.updateEnchantments(book, e -> e.set(enchantment(o, Enchantments.UNBREAKING), 2));
        t.inv(0, sword);
        t.inv(1, sword2);
        t.inv(2, book);
        t.open(1, MenuType.GRINDSTONE);
        t.content(1, slots());
        t.begin();
        t.comment("an enchanted sword: the result keeps only the curse");
        t.pickup(t.menuSlot(0), 0);
        t.pickup(0, 0);
        t.comment("a second sword of the same item: repair combine");
        t.pickup(t.menuSlot(1), 0);
        t.pickup(1, 0);
        t.comment("an enchanted book alone: a plain book, taken");
        t.quickMove(0);
        t.quickMove(1);
        t.quickMove(t.menuSlot(2));
        t.quickMove(2);
        t.finish();
    }

    static void stonecutterButton(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("stonecutter_button");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.STONE, 10));
        t.inv(1, s(Items.DIRT, 10));
        t.open(1, MenuType.STONECUTTER);
        t.content(1, slots());
        t.begin();
        t.comment("stone is a stonecutter input, dirt is not");
        t.quickMove(t.menuSlot(1));
        t.quickMove(t.menuSlot(0));
        t.comment("pick a recipe: the client selects it; the result comes from the server");
        t.button(1, 2);
        t.button(1, 0);
        t.slot(1, 3, 1, s(Items.STONE_SLAB, 2));
        t.comment("take the result");
        t.pickup(1, 0);
        t.finish();
    }

    static void loomSlots(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("loom_slots");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.BANNER.pick(net.minecraft.world.item.DyeColor.WHITE), 2));
        t.inv(1, s(Items.DYE.pick(net.minecraft.world.item.DyeColor.RED), 4));
        t.inv(2, s(Items.CREEPER_BANNER_PATTERN, 1));
        t.inv(3, s(Items.STONE, 1));
        t.open(1, MenuType.LOOM);
        t.content(1, slots());
        t.begin();
        t.comment("banner and dye slots by shift click; stone fits no slot and moves within the inventory");
        t.quickMove(t.menuSlot(0));
        t.quickMove(t.menuSlot(1));
        t.quickMove(t.menuSlot(3));
        t.comment("pick the first pattern: the client builds the result banner");
        t.button(1, 0);
        t.button(1, 3);
        t.comment("the pattern item narrows the list to its patterns");
        t.quickMove(t.menuSlot(2));
        t.button(1, 0);
        t.comment("take the result");
        t.quickMove(3);
        t.finish();
    }

    static void smithingTemplate(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("smithing_template");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.NETHERITE_UPGRADE_SMITHING_TEMPLATE, 2));
        t.inv(1, s(Items.DIAMOND_SWORD, 1));
        t.inv(2, s(Items.NETHERITE_INGOT, 3));
        t.inv(3, s(Items.STONE, 1));
        t.open(1, MenuType.SMITHING);
        t.content(1, slots());
        t.begin();
        t.comment("template, base and addition by shift click; the result is computed only by the server");
        t.quickMove(t.menuSlot(0));
        t.quickMove(t.menuSlot(1));
        t.quickMove(t.menuSlot(2));
        t.quickMove(t.menuSlot(3));
        t.slot(1, 4, 3, s(Items.NETHERITE_SWORD, 1));
        t.comment("take the result");
        t.quickMove(3);
        t.finish();
    }

    static void cartography(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("cartography");
        t.gamemode(GameType.SURVIVAL);
        ItemStack map = s(Items.FILLED_MAP, 1);
        map.set(DataComponents.MAP_ID, new MapId(7));
        t.inv(0, map);
        t.inv(1, s(Items.PAPER, 5));
        t.inv(2, s(Items.GLASS_PANE, 2));
        t.inv(3, s(Items.MAP, 3));
        t.inv(4, s(Items.STONE, 1));
        t.open(1, MenuType.CARTOGRAPHY_TABLE);
        t.content(1, slots());
        t.begin();
        t.comment("the map slot takes a filled map, the second slot paper, empty maps or glass panes");
        t.quickMove(t.menuSlot(0));
        t.quickMove(t.menuSlot(1));
        t.quickMove(t.menuSlot(4));
        t.pickup(t.menuSlot(2), 0);
        t.pickup(1, 0);
        t.pickup(t.menuSlot(2), 0);
        t.quickMove(1);
        t.quickMove(t.menuSlot(3));
        t.comment("the server sends the result (a copy of the map), shift click takes it and uses one of each input");
        t.slot(1, 3, 2, map.copyWithCount(2));
        t.quickMove(2);
        t.finish();
    }

    static void lecternButtons(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("lectern_buttons");
        t.gamemode(GameType.SURVIVAL);
        ItemStack book = s(Items.WRITTEN_BOOK, 1);
        book.set(DataComponents.WRITTEN_BOOK_CONTENT, new net.minecraft.world.item.component.WrittenBookContent(
            net.minecraft.server.network.Filterable.passThrough("Notes"), "oracle", 0,
            java.util.List.of(net.minecraft.server.network.Filterable.passThrough(Component.literal("one")),
                net.minecraft.server.network.Filterable.passThrough(Component.literal("two")),
                net.minecraft.server.network.Filterable.passThrough(Component.literal("three"))), true));
        t.inv(0, s(Items.STONE, 1));
        t.open(1, MenuType.LECTERN);
        t.content(1, slots(0, book));
        t.data(1, 0, 0);
        t.begin();
        t.comment("lectern buttons only send: next page, previous page, jump, take");
        t.button(1, 2);
        t.data(1, 0, 1);
        t.button(1, 1);
        t.button(1, 102);
        t.button(1, 3);
        t.finish();
    }

    static void merchantSelectTrade(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("merchant_select_trade");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.EMERALD, 20));
        t.inv(9, s(Items.EMERALD, 3));
        t.inv(1, s(Items.WHEAT, 40));
        t.inv(2, s(Items.BOOK, 2));
        t.open(1, MenuType.MERCHANT);
        t.content(1, slots());
        MerchantOffers offers = new MerchantOffers();
        offers.add(new MerchantOffer(new ItemCost(Items.WHEAT, 20), s(Items.EMERALD, 1), 16, 2, 0.05F));
        offers.add(new MerchantOffer(new ItemCost(Items.EMERALD, 5), Optional.of(new ItemCost(Items.BOOK, 1)), s(Items.BOOKSHELF, 1), 12, 5, 0.2F));
        offers.add(new MerchantOffer(new ItemCost(Items.EMERALD, 1), s(Items.BREAD, 6), 16, 1, 0.05F));
        t.packet(new ClientboundMerchantOffersPacket(1, offers, 2, 15, true, true));
        t.begin();
        t.comment("select the second trade: emeralds and a book move into the payment slots, the result appears");
        t.trade(1);
        t.comment("take the result");
        t.quickMove(2);
        t.comment("select the first trade: the payment slots are emptied back, wheat moves in");
        t.trade(0);
        t.pickup(2, 0);
        t.finish();
    }

    // ------------------------------------------------ components, data

    static void maxStackSizeComponent(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("max_stack_size_component");
        t.gamemode(GameType.SURVIVAL);
        ItemStack small = s(Items.STONE, 10);
        small.set(DataComponents.MAX_STACK_SIZE, 16);
        ItemStack small2 = small.copyWithCount(12);
        ItemStack big = s(Items.ENDER_PEARL, 30);
        big.set(DataComponents.MAX_STACK_SIZE, 64);
        t.inv(0, small);
        t.inv(1, small2);
        t.inv(2, s(Items.STONE, 10));
        t.inv(3, big);
        t.inv(4, s(Items.ENDER_PEARL, 16));
        t.open(1, MenuType.GENERIC_9x3);
        t.content(1, slots());
        t.begin();
        t.comment("stacks capped at 16 merge up to 16; plain stone does not merge with them");
        t.pickup(t.menuSlot(1), 0);
        t.pickup(t.menuSlot(0), 0);
        t.pickup(t.menuSlot(2), 0);
        t.pickup(0, 0);
        t.comment("ender pearls with max 64 do not merge with plain pearls (different components)");
        t.quickMove(t.menuSlot(3));
        t.quickMove(t.menuSlot(4));
        t.comment("right click split of the 16 capped stones, one half into the chest, then shift click: the halves merge to 16");
        t.pickup(t.menuSlot(0), 1);
        t.pickup(5, 0);
        t.quickMove(t.menuSlot(0));
        t.finish();
    }

    static void containerSetDataFurnaceProgress(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("container_set_data_furnace_progress");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.RAW_GOLD, 4));
        t.open(1, MenuType.FURNACE);
        t.content(1, slots(0, s(Items.RAW_GOLD, 3), 1, s(Items.COAL, 2)));
        t.comment("litTime, litDuration, cookingProgress, cookingTotalTime");
        t.data(1, 0, 1600);
        t.data(1, 1, 1600);
        t.data(1, 2, 0);
        t.data(1, 3, 200);
        t.begin();
        t.data(1, 2, 37);
        t.data(1, 0, 1563);
        t.comment("data for another container is ignored");
        t.data(2, 2, 99);
        t.quickMove(t.menuSlot(0));
        t.data(1, 2, 200);
        t.slot(1, 2, 2, s(Items.GOLD_INGOT, 1));
        t.slot(1, 3, 0, s(Items.RAW_GOLD, 6));
        t.data(1, 2, 0);
        t.quickMove(2);
        t.finish();
    }

    // ------------------------------------------------ hand keys, game mode

    static void hotbarSelectTick(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("hotbar_select_tick");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.STONE, 10));
        t.inv(3, s(Items.DIRT, 5));
        t.held(0);
        t.begin();
        t.comment("the hotbar key changes the selection; the next tick sends set_carried_item");
        t.tick();
        t.hotbar(3);
        t.tick();
        t.tick();
        t.comment("two keys in one tick: only the last slot is sent");
        t.hotbar(5);
        t.hotbar(6);
        t.tick();
        t.comment("the server moves the selection: the client sends it back on the next tick");
        t.held(2);
        t.tick();
        t.comment("back to the slot last sent: nothing to send");
        t.hotbar(6);
        t.hotbar(2);
        t.tick();
        t.finish();
    }

    static void dropKey(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("drop_key");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.STONE, 10));
        t.inv(1, s(Items.DIAMOND_SWORD, 1));
        t.inv(4, s(Items.ARROW, 64));
        t.held(0);
        t.begin();
        t.comment("Q drops one (DROP_ITEM), ctrl+Q the stack (DROP_ALL_ITEMS), predicted locally");
        t.drop(false);
        t.drop(true);
        t.comment("an empty hand still sends the action");
        t.drop(false);
        t.comment("after a hotbar key the drop sends set_carried_item first");
        t.hotbar(1);
        t.drop(false);
        t.hotbar(4);
        t.tick();
        t.drop(true);
        t.finish();
    }

    static void pickBlockPacket(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("pick_block_packet");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.DIRT, 3));
        t.inv(5, s(Items.STONE, 20));
        t.held(0);
        t.begin();
        t.comment("the pick key sends the position (and ctrl for block data); the server answers");
        t.pickBlock(new net.minecraft.core.BlockPos(10, 64, -5), false);
        t.held(5);
        t.pickBlock(new net.minecraft.core.BlockPos(-3, -60, 7), true);
        t.pickEntity(42, false);
        t.pickEntity(7, true);
        t.tick();
        t.finish();
    }

    static void creativeSetSlot(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("creative_set_slot");
        t.gamemode(GameType.CREATIVE);
        t.inv(0, s(Items.DIRT, 3));
        t.begin();
        t.comment("creative inventory screen: the InventoryMenu slot changes locally, then set_creative_mode_slot with its InventoryMenu slot id");
        t.creative(36, s(Items.STONE, 64));
        t.slot(0, 1, 36, s(Items.STONE, 64));
        ItemStack named = s(Items.DIAMOND_SWORD, 1);
        named.set(DataComponents.CUSTOM_NAME, Component.literal("Oracle"));
        named.enchant(enchantment(o, Enchantments.SHARPNESS), 5);
        t.creative(40, named);
        t.creative(5, s(Items.DIAMOND_HELMET, 1));
        t.creative(45, s(Items.SHIELD, 1));
        t.creative(37, ItemStack.EMPTY);
        t.comment("slot -1 drops the stack (no container screen open)");
        t.creative(-1, s(Items.APPLE, 5));
        t.finish();
    }

    static void useItemHandOrder(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("use_item_hand_order");
        t.playerAt(0.5, 64.0, 0.5, 30.0F, -15.5F);
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.STONE, 10));
        t.inv(1, s(Items.SNOWBALL, 16));
        t.inv(2, s(Items.DIAMOND_HELMET, 1));
        t.inv(3, s(Items.APPLE, 5));
        t.inv(4, s(Items.ENDER_PEARL, 4));
        t.inv(40, s(Items.SHIELD, 1));
        t.begin();
        t.comment("stone does nothing in the air (PASS): use_item MAIN_HAND, then the shield starts blocking: use_item OFF_HAND");
        t.comment("each use_item carries the next prediction sequence and the player's rotation");
        t.use();
        t.release();
        t.comment("a snowball is thrown and used up locally (SUCCESS): the offhand is not tried");
        t.hotbar(1);
        t.use();
        t.comment("a helmet swaps into the head slot; the hand is left empty");
        t.hotbar(2);
        t.use();
        t.comment("an apple with a full food bar fails (FAIL): the offhand is tried");
        t.hotbar(3);
        t.use();
        t.release();
        t.comment("an ender pearl is thrown and starts its cooldown; a second use while on cooldown passes to the offhand");
        t.hotbar(4);
        t.use();
        t.use();
        t.release();
        t.comment("an empty main hand is skipped without a packet");
        t.hotbar(2);
        t.use();
        t.release();
        t.finish();
    }

    static void releaseUseItem(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("release_use_item");
        t.playerAt(-3.25, 70.0, 12.75, -90.0F, 45.0F);
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.BOW, 1));
        t.inv(1, s(Items.POTION, 1));
        t.inv(9, s(Items.ARROW, 10));
        t.begin();
        t.comment("releasing the use key with nothing in use sends nothing");
        t.release();
        t.comment("the bow starts drawing (an arrow is in the inventory); the release sends RELEASE_USE_ITEM");
        t.comment("released at once the bow does not fire: the arrows stay");
        t.use();
        t.release();
        t.release();
        t.comment("drinking a potion after a hotbar key: set_carried_item goes before use_item");
        t.hotbar(1);
        t.use();
        t.release();
        t.comment("without arrows the bow fails and nothing is in use");
        t.hotbar(0);
        t.click(0, 9, 0, ContainerInput.THROW);
        t.click(0, 9, 1, ContainerInput.THROW);
        t.use();
        t.release();
        t.finish();
    }

    static void respawnResetsInventory(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("respawn_resets_inventory");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.STONE, 10));
        t.inv(5, s(Items.DIRT, 3));
        t.inv(39, s(Items.DIAMOND_HELMET, 1));
        t.inv(40, s(Items.SHIELD, 1));
        t.held(5);
        t.content(3, slots());
        t.begin();
        t.tick();
        t.comment("respawn (death, nothing kept): a new player with an empty inventory, slot 0 selected, a new InventoryMenu");
        t.respawn(GameType.SURVIVAL, (byte) 0);
        t.comment("MultiPlayerGameMode still holds slot 5 as sent: the next tick sends slot 0");
        t.tick();
        t.comment("the server's initInventoryMenu and held slot, then new items");
        t.content(1, slots());
        t.held(0);
        t.inv(0, s(Items.BREAD, 2));
        t.click(0, 36, 0, ContainerInput.PICKUP);
        t.click(0, 9, 0, ContainerInput.PICKUP);
        t.comment("respawn keeping all data, into creative mode");
        t.respawn(GameType.CREATIVE, (byte) 3);
        t.tick();
        t.creative(36, s(Items.STONE, 64));
        t.finish();
    }
    /* run after HashScenarios: the scenarios added later must not change
     * the identity hash codes the earlier traces were written with */
    static void late(final InventoryOracle o) throws Exception {
        genericRows(o, "generic_9x2_rows", MenuType.GENERIC_9x2, 2);
        genericRows(o, "generic_9x4_rows", MenuType.GENERIC_9x4, 4);
        genericRows(o, "generic_9x5_rows", MenuType.GENERIC_9x5, 5);
        crafterSlotState(o);
        horseMountMenu(o);
        donkeyChestMountMenu(o);
        llamaMountMenu(o);
        nautilusMountMenu(o);
    }

    // --------------------------------------------- the other generic rows

    /* a chest-like menu of rows * 9 slots (no vanilla block opens 9x2, 9x4
     * or 9x5; plugins and servers do): shift clicks both ways, drags over
     * several rows, number keys, Q and a double click */
    static void genericRows(final InventoryOracle o, final String name, final MenuType<?> type, final int rows) throws Exception {
        int size = rows * 9;
        int last = size - 1;
        int lastRow = size - 9;
        InventoryOracle.Trace t = o.trace(name);
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.STONE, 40));
        t.inv(4, s(Items.STONE, 64));
        t.inv(8, s(Items.GLASS, 3));
        t.inv(13, s(Items.BONE, 20));
        t.inv(35, s(Items.STONE, 1));
        t.open(1, type);
        t.content(1, slots(0, s(Items.STONE, 30), 9, s(Items.APPLE, 5), 10, s(Items.BONE, 7), lastRow + 2, s(Items.BONE, 30),
            last - 4, s(Items.GLASS, 64), last, s(Items.IRON_INGOT, 12)));
        t.begin();
        t.comment("container to inventory: the stone fills the partial stacks backwards");
        t.quickMove(0);
        t.comment("inventory to container: the full glass stack is skipped, the first empty slot takes the 3 glass");
        t.quickMove(t.menuSlot(8));
        t.comment("the last slot of the last row to the inventory");
        t.quickMove(last);
        t.comment("left drag of 64 stone over three rows, then a right drag of what is left");
        t.pickup(t.menuSlot(4), 0);
        t.drag(0, 1, 11, lastRow + 1, last);
        t.drag(1, 2, lastRow);
        t.pickup(t.menuSlot(4), 0);
        t.comment("number key 1 over the last row and number key 3 over the apples");
        t.click(1, lastRow + 3, 0, ContainerInput.SWAP);
        t.click(1, 9, 2, ContainerInput.SWAP);
        t.comment("Q and ctrl+Q over container slots");
        t.click(1, 1, 0, ContainerInput.THROW);
        t.click(1, last - 4, 1, ContainerInput.THROW);
        t.comment("double click with the bones of the main inventory gathers the container's bones");
        t.pickup(t.menuSlot(13), 0);
        t.click(1, t.menuSlot(13), 0, ContainerInput.PICKUP_ALL);
        t.pickup(-999, 0);
        t.close();
        t.finish();
    }

    // ------------------------------------------------------------ crafter

    /* CrafterScreen.slotClicked on an empty CrafterSlot: PICKUP on a disabled
     * slot enables it, PICKUP with nothing carried on an enabled one
     * disables it, SWAP with a hotbar item on a disabled one enables it;
     * each slot_state comes before the container_click of the same click */
    static void crafterSlotState(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("crafter_slot_state");
        t.gamemode(GameType.SURVIVAL);
        t.inv(0, s(Items.OAK_PLANKS, 10));
        t.inv(1, s(Items.STICK, 4));
        t.inv(2, s(Items.REDSTONE, 5));
        t.inv(9, s(Items.COBBLESTONE, 64));
        t.inv(10, s(Items.DIRT, 3));
        t.open(1, MenuType.CRAFTER_3x3);
        t.content(1, slots(0, s(Items.OAK_PLANKS, 2), 4, s(Items.IRON_INGOT, 1)));
        t.comment("AbstractContainerMenu.sendAllDataToRemote: the ten data slots (slot 2 and 6 disabled, not powered)");
        for (int i = 0; i < 10; i++) {
            t.data(1, i, i == 2 || i == 6 ? 1 : 0);
        }
        t.begin();
        t.comment("PICKUP with nothing carried on the empty enabled slot 3: disable it, then the click");
        t.slotState(3, false);
        t.pickup(3, 0);
        t.comment("shift click planks and cobblestone into the grid: merges into slot 0, then the first enabled empty slot");
        t.quickMove(t.menuSlot(0));
        t.quickMove(t.menuSlot(9));
        t.comment("pick the sticks up, PICKUP on the disabled slot 2: enable it, then the click places them");
        t.pickup(t.menuSlot(1), 0);
        t.slotState(2, true);
        t.pickup(2, 0);
        t.comment("number key 3 (redstone) over the disabled slot 3: enable it, then the swap");
        t.slotState(3, true);
        t.click(1, 3, 2, ContainerInput.SWAP);
        t.comment("number key 9 (empty hotbar slot) over the disabled slot 6: stays disabled, the swap does nothing");
        t.click(1, 6, 8, ContainerInput.SWAP);
        t.comment("the server sends a result: the NonInteractiveResultSlot takes no click");
        t.slot(1, 3, 45, s(Items.OAK_BUTTON, 1));
        t.pickup(45, 0);
        t.quickMove(45);
        t.click(1, 45, 0, ContainerInput.THROW);
        t.pickup(t.menuSlot(10), 0);
        t.pickup(45, 0);
        t.pickup(t.menuSlot(10), 0);
        t.comment("the server disables slot 7 and powers the crafter; a shift click skips the disabled slots");
        t.data(1, 7, 1);
        t.data(1, 9, 1);
        t.quickMove(t.menuSlot(10));
        t.comment("out of the grid: to the inventory, hotbar end first");
        t.quickMove(0);
        t.close();
        t.finish();
    }

    // ------------------------------------------------------------- mounts

    /* the server's mount entity: a fixed id and UUID; spawn() sends it with
     * its synched data, as ServerEntity.sendPairingData does */
    static <E extends Entity> E mountEntity(final InventoryOracle.Trace t, final EntityType<E> type, final int id) {
        E entity = type.create(t.level, EntitySpawnReason.COMMAND);
        if (entity == null) {
            throw new IllegalStateException(t.name + ": cannot create " + type);
        }
        entity.setId(id);
        entity.setUUID(new java.util.UUID(0x6d63696e76000000L, id));
        // some constructors pick a random rotation
        entity.snapTo(0.5, 64.0, 2.5, 0.0F, 0.0F);
        entity.setYHeadRot(0.0F);
        return entity;
    }

    /* the stacks the mount scenarios move: saddle, armor for every mount, carpet */
    static void mountItems(final InventoryOracle.Trace t) {
        t.inv(0, s(Items.SADDLE, 1));
        t.inv(1, s(Items.IRON_HORSE_ARMOR, 1));
        t.inv(2, s(Items.CARPET.pick(DyeColor.WHITE), 3));
        t.inv(3, s(Items.IRON_NAUTILUS_ARMOR, 1));
        t.inv(9, s(Items.DIAMOND_HORSE_ARMOR, 1));
        t.inv(10, s(Items.STONE, 20));
    }

    static void horseMountMenu(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("horse_mount_menu");
        t.tagRegistries.add(Registries.ENTITY_TYPE);
        t.gamemode(GameType.SURVIVAL);
        mountItems(t);
        AbstractHorse horse = mountEntity(t, EntityTypes.HORSE, 1000);
        horse.setTamed(true);
        t.spawn(horse);
        t.comment("AbstractHorse.openCustomInventoryScreen: mount_screen_open with 0 columns, then the content");
        t.mount(1, 0, 1000);
        t.content(1, slots());
        t.begin();
        t.comment("a carpet is llama armor: no slot takes it, it moves from the hotbar to the main inventory");
        t.quickMove(t.menuSlot(2));
        t.comment("horse armor to the body slot, the saddle to the saddle slot");
        t.quickMove(t.menuSlot(1));
        t.quickMove(t.menuSlot(0));
        t.comment("body slot taken: the diamond horse armor moves from the main inventory to the hotbar");
        t.quickMove(t.menuSlot(9));
        t.comment("nautilus armor onto the body slot by hand: refused");
        t.pickup(t.menuSlot(3), 0);
        t.pickup(1, 0);
        t.pickup(t.menuSlot(3), 0);
        t.comment("take the horse armor off, put it back with a right click");
        t.pickup(1, 0);
        t.pickup(1, 1);
        t.comment("the saddle back to the inventory");
        t.quickMove(0);
        t.close();
        t.comment("mount_screen_open for an entity the level does not hold: the client opens nothing");
        t.mount(5, 0, 4242);
        t.finish();
    }

    static void donkeyChestMountMenu(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("donkey_chest_mount_menu");
        t.tagRegistries.add(Registries.ENTITY_TYPE);
        t.gamemode(GameType.SURVIVAL);
        mountItems(t);
        AbstractChestedHorse donkey = mountEntity(t, EntityTypes.DONKEY, 1001);
        donkey.setTamed(true);
        donkey.setChest(true);
        t.spawn(donkey);
        t.comment("a donkey with a chest: 5 columns, 15 chest slots after the saddle and body slots");
        t.mount(2, 5, 1001);
        t.content(1, slots(2, s(Items.STONE, 10), 16, s(Items.BREAD, 3)));
        t.begin();
        t.comment("horse armor: only horses and zombie horses wear it, it goes into the chest");
        t.quickMove(t.menuSlot(1));
        t.comment("the saddle: a tamed adult donkey can use the saddle slot");
        t.quickMove(t.menuSlot(0));
        t.comment("chest to inventory, inventory to chest");
        t.quickMove(2);
        t.quickMove(t.menuSlot(10));
        t.comment("left drag of the bread over chest slots");
        t.pickup(16, 0);
        t.drag(0, 3, 4, 8);
        t.comment("the server removes the donkey: a removed AbstractChestedHorse cannot use the saddle slot");
        t.packet(new ClientboundRemoveEntitiesPacket(1001));
        t.pickup(0, 0);
        t.pickup(0, 0);
        t.quickMove(t.menuSlot(9));
        t.pickup(t.menuSlot(5), 0);
        t.close();
        t.finish();
    }

    static void llamaMountMenu(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("llama_mount_menu");
        t.tagRegistries.add(Registries.ENTITY_TYPE);
        t.gamemode(GameType.SURVIVAL);
        mountItems(t);
        AbstractChestedHorse llama = mountEntity(t, EntityTypes.LLAMA, 1002);
        llama.setTamed(true);
        llama.setChest(true);
        t.spawn(llama);
        t.comment("a llama with a chest: its strength (3 here) is the column count");
        t.mount(3, 3, 1002);
        t.content(1, slots());
        t.begin();
        t.comment("the carpet goes to the body slot, the saddle into the chest (llamas cannot equip saddles)");
        t.quickMove(t.menuSlot(2));
        t.quickMove(t.menuSlot(0));
        t.comment("horse armor into the chest as well");
        t.quickMove(t.menuSlot(1));
        t.comment("take the carpets off, put one back with a right click, shift click it out");
        t.pickup(1, 0);
        t.pickup(1, 1);
        t.quickMove(1);
        t.close();
        t.finish();
    }

    static void nautilusMountMenu(final InventoryOracle o) throws Exception {
        InventoryOracle.Trace t = o.trace("nautilus_mount_menu");
        t.tagRegistries.add(Registries.ENTITY_TYPE);
        t.gamemode(GameType.SURVIVAL);
        mountItems(t);
        AbstractNautilus nautilus = mountEntity(t, EntityTypes.NAUTILUS, 1003);
        nautilus.setTame(true, false);
        t.spawn(nautilus);
        t.comment("AbstractNautilus.openCustomInventoryScreen: a NautilusInventoryMenu, 0 columns");
        t.mount(4, 0, 1003);
        t.content(1, slots());
        t.begin();
        t.comment("horse armor: refused by the body slot, moves to the main inventory");
        t.quickMove(t.menuSlot(1));
        t.comment("nautilus armor to the body slot, the saddle to the saddle slot");
        t.quickMove(t.menuSlot(3));
        t.quickMove(t.menuSlot(0));
        t.comment("swap the saddle out with number key 3");
        t.click(4, 0, 2, ContainerInput.SWAP);
        t.click(4, 0, 0, ContainerInput.SWAP);
        t.quickMove(1);
        t.close();
        t.finish();
    }
}
