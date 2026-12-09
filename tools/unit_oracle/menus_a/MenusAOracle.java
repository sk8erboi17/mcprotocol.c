/*
 * Expected values of tests/medium_menus_test.c (the MENUS-A menus), printed
 * as C by running the 26.3 client menu classes headless: the slot layouts
 * and data slot counts of every MENUS-A menu, the tags and recipe property
 * sets the menus test against, commons-lang3 Fraction arithmetic (the
 * BundleContents weights) and, for each click scenario, every non-empty
 * slot after AbstractContainerMenu.clicked (or CrafterMenu.setSlotState).
 *
 * The vanilla data pack is loaded through WorldLoader as a dedicated server
 * loads it; the menus are built the way the client builds them, on a client
 * Level (MenuLevel) and a Player standing in for LocalPlayer.
 *
 * Never committed with Mojang code: this file only drives classes of the 26.3
 * classpath (see run.sh). Usage: java MenusAOracle <output file>
 */

import com.mojang.authlib.GameProfile;
import io.netty.buffer.Unpooled;
import java.io.FileOutputStream;
import java.io.PrintStream;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.UUID;
import java.util.function.Function;
import net.minecraft.SharedConstants;
import net.minecraft.commands.Commands;
import net.minecraft.core.Holder;
import net.minecraft.core.LayeredRegistryAccess;
import net.minecraft.core.RegistryAccess;
import net.minecraft.core.component.DataComponentPatch;
import net.minecraft.core.component.DataComponents;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.core.registries.Registries;
import net.minecraft.network.RegistryFriendlyByteBuf;
import net.minecraft.resources.Identifier;
import net.minecraft.resources.ResourceKey;
import net.minecraft.server.Bootstrap;
import net.minecraft.server.RegistryLayer;
import net.minecraft.server.WorldLoader;
import net.minecraft.server.packs.repository.PackRepository;
import net.minecraft.server.packs.repository.ServerPacksSource;
import net.minecraft.server.permissions.LevelBasedPermissionSet;
import net.minecraft.tags.ItemTags;
import net.minecraft.tags.TagKey;
import net.minecraft.util.Util;
import net.minecraft.world.SimpleContainer;
import net.minecraft.world.entity.EntitySpawnReason;
import net.minecraft.world.entity.EntityTypes;
import net.minecraft.world.entity.animal.equine.AbstractHorse;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.inventory.AbstractContainerMenu;
import net.minecraft.world.inventory.ArmorSlot;
import net.minecraft.world.inventory.BeaconMenu;
import net.minecraft.world.inventory.BlastFurnaceMenu;
import net.minecraft.world.inventory.BrewingStandMenu;
import net.minecraft.world.inventory.ChestMenu;
import net.minecraft.world.inventory.ContainerInput;
import net.minecraft.world.inventory.CrafterMenu;
import net.minecraft.world.inventory.CrafterSlot;
import net.minecraft.world.inventory.CraftingMenu;
import net.minecraft.world.inventory.DispenserMenu;
import net.minecraft.world.inventory.FurnaceFuelSlot;
import net.minecraft.world.inventory.FurnaceMenu;
import net.minecraft.world.inventory.FurnaceResultSlot;
import net.minecraft.world.inventory.HopperMenu;
import net.minecraft.world.inventory.HorseInventoryMenu;
import net.minecraft.world.inventory.InventoryMenu;
import net.minecraft.world.inventory.NonInteractiveResultSlot;
import net.minecraft.world.inventory.ResultSlot;
import net.minecraft.world.inventory.ShulkerBoxMenu;
import net.minecraft.world.inventory.ShulkerBoxSlot;
import net.minecraft.world.inventory.Slot;
import net.minecraft.world.inventory.SmokerMenu;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.ItemStackTemplate;
import net.minecraft.world.item.Items;
import net.minecraft.world.item.component.BundleContents;
import net.minecraft.world.item.crafting.Ingredient;
import net.minecraft.world.item.crafting.RecipeAccess;
import net.minecraft.world.item.crafting.RecipePropertySet;
import net.minecraft.world.item.crafting.SelectableRecipe;
import net.minecraft.world.item.crafting.StonecutterRecipe;
import net.minecraft.world.item.enchantment.Enchantment;
import net.minecraft.world.item.enchantment.Enchantments;
import net.minecraft.world.level.GameType;
import net.minecraft.world.level.Level;
import net.minecraft.world.level.WorldDataConfiguration;
import net.minecraft.world.level.dimension.BuiltinDimensionTypes;
import net.minecraft.world.level.dimension.DimensionType;
import org.apache.commons.lang3.math.Fraction;

public final class MenusAOracle {
    /* the update_recipes property sets of the client (ClientRecipeContainer) */
    static final Map<ResourceKey<RecipePropertySet>, RecipePropertySet> SETS = new HashMap<>();
    static final RecipeAccess RECIPES = new RecipeAccess() {
        @Override
        public RecipePropertySet propertySet(final ResourceKey<RecipePropertySet> id) {
            return SETS.getOrDefault(id, RecipePropertySet.EMPTY);
        }

        @Override
        public SelectableRecipe.SingleInputSet<StonecutterRecipe> stonecutterRecipes() {
            return SelectableRecipe.SingleInputSet.empty();
        }
    };
    static RegistryAccess.Frozen REG;
    static MenuLevel LEVEL;

    /* stands in for LocalPlayer: the game mode comes from the scenario */
    static final class MenuPlayer extends Player {
        GameType gameType = GameType.SURVIVAL;

        MenuPlayer(final Level level) {
            super(level, new GameProfile(new UUID(1L, 2L), "MenuBot"));
            this.setId(1);
        }

        @Override
        public GameType gameMode() {
            return this.gameType;
        }
    }

    /* one click scenario: the stacks put in place, then the clicks */
    static final class Scenario {
        final String name;
        final String menuC;
        final Function<MenuPlayer, AbstractContainerMenu> factory;
        int columns = 0;
        boolean creative;
        final List<Object[]> setup = new ArrayList<>();
        final List<int[]> clicks = new ArrayList<>();

        Scenario(final String name, final String menuC, final Function<MenuPlayer, AbstractContainerMenu> factory) {
            this.name = name;
            this.menuC = menuC;
            this.factory = factory;
        }

        /* slot -1: the carried stack; 1000 + i: Inventory slot i; else a menu slot */
        Scenario put(final int slot, final ItemStack stack) {
            this.setup.add(new Object[]{slot, stack});
            return this;
        }

        Scenario put(final int slot, final Item item, final int count) {
            return this.put(slot, new ItemStack(item, count));
        }

        Scenario click(final int slot, final int button, final ContainerInput input) {
            this.clicks.add(new int[]{slot, button, input.id()});
            return this;
        }

        /* CrafterMenu.setSlotState, written as input -2 */
        Scenario state(final int slot, final boolean enabled) {
            this.clicks.add(new int[]{slot, enabled ? 1 : 0, -2});
            return this;
        }

        Scenario creative() {
            this.creative = true;
            return this;
        }
    }

    static final List<Scenario> SCENARIOS = new ArrayList<>();

    static Scenario add(final String name, final String menuC, final Function<MenuPlayer, AbstractContainerMenu> factory) {
        Scenario scenario = new Scenario(name, menuC, factory);
        SCENARIOS.add(scenario);
        return scenario;
    }

    static Scenario last() {
        return SCENARIOS.get(SCENARIOS.size() - 1);
    }

    static Item item(final String key) {
        return BuiltInRegistries.ITEM.getValue(Identifier.withDefaultNamespace(key));
    }

    static ContainerInput input(final int id) {
        for (ContainerInput input : ContainerInput.values()) {
            if (input.id() == id) return input;
        }
        throw new IllegalArgumentException("input " + id);
    }

    static int id(final Item item) {
        return BuiltInRegistries.ITEM.getId(item);
    }

    static String hex(final byte[] bytes) {
        StringBuilder sb = new StringBuilder();
        for (byte b : bytes) sb.append(String.format("%02x", b & 0xff));
        return sb.toString();
    }

    /* the DataComponentPatch stream bytes of a stack ("" when it has none) */
    static String patchHex(final ItemStack stack) {
        DataComponentPatch patch = stack.getComponentsPatch();
        if (patch.isEmpty()) return "";
        RegistryFriendlyByteBuf buf = new RegistryFriendlyByteBuf(Unpooled.buffer(), REG);
        DataComponentPatch.STREAM_CODEC.encode(buf, patch);
        byte[] bytes = new byte[buf.readableBytes()];
        buf.readBytes(bytes);
        return hex(bytes);
    }

    static ItemStack damaged(final Item item, final int damage) {
        ItemStack stack = new ItemStack(item);
        stack.setDamageValue(damage);
        return stack;
    }

    static ItemStack cursed(final Item item) {
        ItemStack stack = new ItemStack(item);
        Holder<Enchantment> curse = REG.lookupOrThrow(Registries.ENCHANTMENT).getOrThrow(Enchantments.BINDING_CURSE);
        stack.enchant(curse, 1);
        return stack;
    }

    /* a bundle holding (Item or ItemStack, count) pairs */
    static ItemStack bundle(final Object... contents) {
        ItemStack stack = new ItemStack(Items.BUNDLE);
        List<ItemStackTemplate> templates = new ArrayList<>();
        for (int i = 0; i < contents.length; i += 2) {
            Object what = contents[i];
            int count = (Integer)contents[i + 1];
            if (what instanceof Item item) {
                templates.add(new ItemStackTemplate(item.builtInRegistryHolder(), count, DataComponentPatch.EMPTY));
            } else {
                ItemStack nested = (ItemStack)what;
                templates.add(new ItemStackTemplate(nested.typeHolder(), count, nested.getComponentsPatch()));
            }
        }
        stack.set(DataComponents.BUNDLE_CONTENTS, new BundleContents(templates));
        return stack;
    }

    /* a tamed horse (no chest) or donkey (columns * 3 chest slots) and its menu */
    static AbstractContainerMenu horse(final MenuPlayer player, final int columns, final boolean donkey) {
        AbstractHorse mount = (AbstractHorse)(donkey ? EntityTypes.DONKEY : EntityTypes.HORSE).create(LEVEL, EntitySpawnReason.LOAD);
        mount.setTamed(true);
        return new HorseInventoryMenu(3, player.getInventory(), new SimpleContainer(columns * 3), mount, columns);
    }

    static void defineScenarios() {
        final ContainerInput PICKUP = ContainerInput.PICKUP;
        final ContainerInput QUICK_MOVE = ContainerInput.QUICK_MOVE;
        final ContainerInput SWAP = ContainerInput.SWAP;
        final ContainerInput CLONE = ContainerInput.CLONE;
        final ContainerInput THROW = ContainerInput.THROW;
        final ContainerInput QUICK_CRAFT = ContainerInput.QUICK_CRAFT;
        final ContainerInput PICKUP_ALL = ContainerInput.PICKUP_ALL;
        Function<MenuPlayer, AbstractContainerMenu> chest = p -> ChestMenu.threeRows(1, p.getInventory());
        Function<MenuPlayer, AbstractContainerMenu> chest1 = p -> ChestMenu.oneRow(1, p.getInventory());
        Function<MenuPlayer, AbstractContainerMenu> chest6 = p -> ChestMenu.sixRows(1, p.getInventory());
        Function<MenuPlayer, AbstractContainerMenu> inventory = p -> p.inventoryMenu;

        /* PICKUP on a chest */
        add("chest pickup left", "MC_MENU_GENERIC_9X3", chest).put(0, Items.STONE, 10).click(0, 0, PICKUP);
        add("chest pickup right odd", "MC_MENU_GENERIC_9X3", chest).put(0, Items.STONE, 9).click(0, 1, PICKUP);
        add("chest place all", "MC_MENU_GENERIC_9X3", chest).put(-1, Items.STONE, 10).click(3, 0, PICKUP);
        add("chest place one", "MC_MENU_GENERIC_9X3", chest).put(-1, Items.STONE, 10).click(3, 1, PICKUP).click(3, 1, PICKUP);
        add("chest merge capped", "MC_MENU_GENERIC_9X3", chest).put(4, Items.STONE, 60).put(-1, Items.STONE, 10).click(4, 0, PICKUP);
        add("chest swap different", "MC_MENU_GENERIC_9X3", chest).put(5, Items.DIAMOND, 3).put(-1, Items.STONE, 10).click(5, 0, PICKUP);
        add("chest full same item", "MC_MENU_GENERIC_9X3", chest).put(5, Items.STONE, 64).put(-1, Items.STONE, 10).click(5, 1, PICKUP);
        add("chest swap over max", "MC_MENU_GENERIC_9X3", chest).put(6, Items.DIAMOND, 3).put(-1, new ItemStack(Items.ENDER_PEARL, 40))
            .click(6, 0, PICKUP);
        add("chest outside", "MC_MENU_GENERIC_9X3", chest).put(-1, Items.STONE, 10).click(-999, 1, PICKUP).click(-999, 1, PICKUP)
            .click(-999, 0, PICKUP);
        add("chest negative slot", "MC_MENU_GENERIC_9X3", chest).put(-1, Items.STONE, 10).put(0, Items.STONE, 1).click(-1, 0, PICKUP)
            .click(-1, 0, QUICK_MOVE);
        add("chest damaged sword", "MC_MENU_GENERIC_9X3", chest).put(0, damaged(Items.DIAMOND_SWORD, 5))
            .put(-1, new ItemStack(Items.DIAMOND_SWORD)).click(0, 0, PICKUP);
        /* QUICK_MOVE on chests */
        add("chest quick move to player", "MC_MENU_GENERIC_9X3", chest).put(0, Items.STONE, 30).put(54, Items.STONE, 50)
            .put(60, Items.STONE, 63).click(0, 0, QUICK_MOVE);
        add("chest quick move to chest", "MC_MENU_GENERIC_9X3", chest).put(30, Items.STONE, 70).put(2, Items.STONE, 40)
            .put(0, Items.DIRT, 5).click(30, 1, QUICK_MOVE);
        add("chest quick move full", "MC_MENU_GENERIC_9X1", chest1).put(9, Items.STONE, 10);
        for (int i = 0; i < 9; i++) last().put(i, Items.DIRT, 64);
        last().click(9, 0, QUICK_MOVE);
        add("chest6 quick move unstackable", "MC_MENU_GENERIC_9X6", chest6).put(53, Items.DIAMOND_SWORD, 1)
            .put(54, Items.DIAMOND_SWORD, 1).click(53, 0, QUICK_MOVE);
        /* SWAP */
        add("chest swap hotbar empty", "MC_MENU_GENERIC_9X3", chest).put(0, Items.STONE, 10).click(0, 2, SWAP);
        add("chest swap into empty", "MC_MENU_GENERIC_9X3", chest).put(1002, Items.STONE, 10).click(0, 2, SWAP);
        add("chest swap both", "MC_MENU_GENERIC_9X3", chest).put(1002, Items.STONE, 10).put(0, Items.DIAMOND, 2).click(0, 2, SWAP);
        add("chest swap offhand", "MC_MENU_GENERIC_9X3", chest).put(1040, Items.SHIELD, 1).put(0, Items.DIAMOND, 2).click(0, 40, SWAP);
        add("chest swap same slot", "MC_MENU_GENERIC_9X3", chest).put(1003, Items.STONE, 10).click(57, 3, SWAP);
        add("chest swap bad button", "MC_MENU_GENERIC_9X3", chest).put(1003, Items.STONE, 10).put(0, Items.DIRT, 1).click(0, 9, SWAP);
        /* CLONE, THROW, PICKUP_ALL */
        add("chest clone survival", "MC_MENU_GENERIC_9X3", chest).put(0, Items.STONE, 3).click(0, 2, CLONE);
        add("chest clone creative", "MC_MENU_GENERIC_9X3", chest).creative().put(0, Items.STONE, 3).click(0, 2, CLONE);
        add("chest throw one", "MC_MENU_GENERIC_9X3", chest).put(0, Items.STONE, 3).click(0, 0, THROW);
        add("chest throw all", "MC_MENU_GENERIC_9X3", chest).put(0, Items.STONE, 3).click(0, 1, THROW);
        add("chest throw carried", "MC_MENU_GENERIC_9X3", chest).put(0, Items.STONE, 3).put(-1, Items.DIRT, 1).click(0, 1, THROW);
        add("chest pickup all", "MC_MENU_GENERIC_9X3", chest).put(-1, Items.STONE, 5).put(0, Items.STONE, 10).put(1, Items.STONE, 64)
            .put(2, Items.DIRT, 5).put(40, Items.STONE, 30).put(50, Items.STONE, 30).click(5, 0, PICKUP_ALL);
        add("chest pickup all backwards", "MC_MENU_GENERIC_9X3", chest).put(-1, Items.STONE, 5).put(0, Items.STONE, 10)
            .put(1, Items.STONE, 64).put(40, Items.STONE, 30).put(50, Items.STONE, 30).click(5, 1, PICKUP_ALL);
        /* QUICK_CRAFT */
        add("chest drag even", "MC_MENU_GENERIC_9X3", chest).put(-1, Items.STONE, 10).put(1, Items.STONE, 2).click(-999, 0, QUICK_CRAFT)
            .click(0, 1, QUICK_CRAFT).click(1, 1, QUICK_CRAFT).click(2, 1, QUICK_CRAFT).click(-999, 2, QUICK_CRAFT);
        add("chest drag one each", "MC_MENU_GENERIC_9X3", chest).put(-1, Items.STONE, 10).click(-999, 4, QUICK_CRAFT)
            .click(0, 5, QUICK_CRAFT).click(1, 5, QUICK_CRAFT).click(2, 5, QUICK_CRAFT).click(-999, 6, QUICK_CRAFT);
        add("chest drag clone survival", "MC_MENU_GENERIC_9X3", chest).put(-1, Items.STONE, 10).click(-999, 8, QUICK_CRAFT)
            .click(0, 9, QUICK_CRAFT).click(1, 9, QUICK_CRAFT).click(-999, 10, QUICK_CRAFT);
        add("chest drag clone creative", "MC_MENU_GENERIC_9X3", chest).creative().put(-1, Items.STONE, 10).click(-999, 8, QUICK_CRAFT)
            .click(0, 9, QUICK_CRAFT).click(1, 9, QUICK_CRAFT).click(-999, 10, QUICK_CRAFT);
        add("chest drag single slot", "MC_MENU_GENERIC_9X3", chest).put(-1, Items.STONE, 10).click(-999, 0, QUICK_CRAFT)
            .click(4, 1, QUICK_CRAFT).click(-999, 2, QUICK_CRAFT);
        add("chest drag too few", "MC_MENU_GENERIC_9X3", chest).put(-1, Items.STONE, 2).click(-999, 0, QUICK_CRAFT)
            .click(0, 1, QUICK_CRAFT).click(1, 1, QUICK_CRAFT).click(2, 1, QUICK_CRAFT).click(-999, 2, QUICK_CRAFT);
        add("chest drag interrupted", "MC_MENU_GENERIC_9X3", chest).put(-1, Items.STONE, 10).put(7, Items.STONE, 1)
            .click(-999, 0, QUICK_CRAFT).click(0, 1, QUICK_CRAFT).click(7, 0, PICKUP).click(1, 1, QUICK_CRAFT).click(-999, 2, QUICK_CRAFT)
            .click(7, 0, PICKUP);
        /* InventoryMenu: armor, offhand, crafting grid */
        add("inventory quick move helmet", "MC_MENU_INVENTORY", inventory).put(20, Items.IRON_HELMET, 1).put(21, Items.IRON_BOOTS, 1)
            .put(22, Items.ELYTRA, 1).click(20, 0, QUICK_MOVE).click(21, 0, QUICK_MOVE).click(22, 0, QUICK_MOVE);
        add("inventory quick move occupied armor", "MC_MENU_INVENTORY", inventory).put(5, Items.DIAMOND_HELMET, 1)
            .put(20, Items.IRON_HELMET, 1).click(20, 0, QUICK_MOVE);
        add("inventory quick move shield", "MC_MENU_INVENTORY", inventory).put(37, Items.SHIELD, 1).put(38, Items.TOTEM_OF_UNDYING, 1)
            .click(37, 0, QUICK_MOVE).click(38, 0, QUICK_MOVE);
        add("inventory armor rejects", "MC_MENU_INVENTORY", inventory).put(-1, Items.STONE, 1).click(5, 0, PICKUP).click(45, 0, PICKUP);
        add("inventory armor wrong slot", "MC_MENU_INVENTORY", inventory).put(-1, Items.IRON_BOOTS, 1).click(5, 0, PICKUP)
            .click(8, 0, PICKUP);
        add("inventory binding curse survival", "MC_MENU_INVENTORY", inventory).put(5, cursed(Items.IRON_HELMET)).click(5, 0, PICKUP)
            .click(5, 0, QUICK_MOVE).click(5, 2, SWAP);
        add("inventory binding curse creative", "MC_MENU_INVENTORY", inventory).creative().put(5, cursed(Items.IRON_HELMET))
            .click(5, 0, PICKUP);
        add("inventory craft result", "MC_MENU_INVENTORY", inventory).put(1, Items.OAK_PLANKS, 2).put(2, Items.OAK_PLANKS, 1)
            .put(3, Items.OAK_PLANKS, 1).put(4, Items.OAK_PLANKS, 3).put(0, Items.CRAFTING_TABLE, 1).click(0, 0, PICKUP);
        add("inventory craft remainder", "MC_MENU_INVENTORY", inventory).put(2, Items.MILK_BUCKET, 1).put(4, Items.SUGAR, 1)
            .put(0, Items.CAKE, 1).click(0, 0, QUICK_MOVE);
        add("inventory craft remainder full", "MC_MENU_INVENTORY", inventory).put(2, Items.HONEY_BOTTLE, 2).put(0, Items.SUGAR, 3)
            .put(9, Items.GLASS_BOTTLE, 63).click(0, 0, PICKUP);
        add("inventory swap result", "MC_MENU_INVENTORY", inventory).put(1, Items.OAK_LOG, 1).put(0, Items.OAK_PLANKS, 4)
            .click(0, 4, SWAP);
        add("inventory pickup all skips result", "MC_MENU_INVENTORY", inventory).put(-1, Items.OAK_PLANKS, 4).put(0, Items.OAK_PLANKS, 4)
            .put(20, Items.OAK_PLANKS, 4).click(10, 0, PICKUP_ALL);
        add("inventory quick move hotbar", "MC_MENU_INVENTORY", inventory).put(36, Items.STONE, 20).put(10, Items.STONE, 60)
            .click(36, 0, QUICK_MOVE);
        /* dispenser / dropper, hopper, shulker box */
        add("dispenser quick move", "MC_MENU_GENERIC_3X3", p -> new DispenserMenu(2, p.getInventory())).put(4, Items.ARROW, 20)
            .put(30, Items.ARROW, 50).click(4, 0, QUICK_MOVE).click(30, 0, QUICK_MOVE);
        add("hopper quick move", "MC_MENU_HOPPER", p -> new HopperMenu(2, p.getInventory())).put(0, Items.STONE, 10)
            .put(20, Items.DIRT, 7).click(0, 0, QUICK_MOVE).click(20, 0, QUICK_MOVE);
        add("shulker rejects shulker", "MC_MENU_SHULKER_BOX", p -> new ShulkerBoxMenu(2, p.getInventory()))
            .put(-1, item("red_shulker_box"), 1).put(40, Items.SHULKER_BOX, 1).put(41, Items.STONE, 5).click(0, 0, PICKUP)
            .click(40, 0, QUICK_MOVE).click(41, 0, QUICK_MOVE);
        /* crafting table */
        add("crafting result positioned", "MC_MENU_CRAFTING", p -> new CraftingMenu(2, p.getInventory())).put(5, Items.WATER_BUCKET, 1)
            .put(6, Items.SUGAR, 2).put(8, Items.STONE, 1).put(9, Items.STONE, 1).put(0, Items.DIRT, 1).click(0, 1, PICKUP);
        add("crafting quick move result", "MC_MENU_CRAFTING", p -> new CraftingMenu(2, p.getInventory())).put(1, Items.OAK_LOG, 2)
            .put(0, Items.OAK_PLANKS, 4).put(40, Items.OAK_PLANKS, 62).click(0, 0, QUICK_MOVE);
        add("crafting quick move to grid", "MC_MENU_CRAFTING", p -> new CraftingMenu(2, p.getInventory())).put(20, Items.OAK_LOG, 5)
            .put(40, Items.STICK, 5).put(1, Items.STICK, 1).click(20, 0, QUICK_MOVE).click(40, 0, QUICK_MOVE);
        /* crafter */
        add("crafter disabled slot", "MC_MENU_CRAFTER_3X3", p -> new CrafterMenu(2, p.getInventory())).state(0, false).state(2, false)
            .state(2, true).put(-1, Items.STONE, 4).put(30, Items.DIRT, 3).click(0, 0, PICKUP).click(1, 0, PICKUP)
            .click(30, 0, QUICK_MOVE);
        add("crafter result", "MC_MENU_CRAFTER_3X3", p -> new CrafterMenu(2, p.getInventory())).put(45, Items.STONE, 1)
            .put(4, Items.DIRT, 64).click(45, 0, PICKUP).click(45, 0, QUICK_MOVE).click(4, 0, QUICK_MOVE);
        /* furnaces */
        add("furnace quick move", "MC_MENU_FURNACE", p -> new FurnaceMenu(2, p.getInventory())).put(10, Items.RAW_IRON, 5)
            .put(11, Items.COAL, 8).put(12, Items.STONE, 3).put(33, Items.DIRT, 2).click(10, 0, QUICK_MOVE).click(11, 0, QUICK_MOVE)
            .click(12, 0, QUICK_MOVE).click(33, 0, QUICK_MOVE);
        add("furnace buckets", "MC_MENU_FURNACE", p -> new FurnaceMenu(2, p.getInventory())).put(-1, Items.BUCKET, 5)
            .put(20, Items.BUCKET, 3).click(1, 0, PICKUP).click(20, 0, QUICK_MOVE).click(2, 0, PICKUP);
        add("furnace result", "MC_MENU_FURNACE", p -> new FurnaceMenu(2, p.getInventory())).put(2, Items.IRON_INGOT, 5)
            .put(3, Items.IRON_INGOT, 62).click(2, 0, QUICK_MOVE);
        add("blast furnace quick move", "MC_MENU_BLAST_FURNACE", p -> new BlastFurnaceMenu(2, p.getInventory()))
            .put(10, Items.RAW_IRON, 5).put(11, Items.BEEF, 2).click(10, 0, QUICK_MOVE).click(11, 0, QUICK_MOVE);
        add("smoker quick move", "MC_MENU_SMOKER", p -> new SmokerMenu(2, p.getInventory())).put(10, Items.RAW_IRON, 5)
            .put(11, Items.BEEF, 2).click(10, 0, QUICK_MOVE).click(11, 0, QUICK_MOVE);
        /* brewing stand */
        add("brewing quick move", "MC_MENU_BREWING_STAND", p -> new BrewingStandMenu(2, p.getInventory())).put(10, Items.POTION, 1)
            .put(11, Items.POTION, 1).put(12, Items.BLAZE_POWDER, 70).put(13, Items.NETHER_WART, 3).put(14, Items.GLASS_BOTTLE, 2)
            .click(10, 0, QUICK_MOVE).click(11, 0, QUICK_MOVE).click(12, 0, QUICK_MOVE).click(13, 0, QUICK_MOVE)
            .click(14, 0, QUICK_MOVE);
        add("brewing fuel then reagent", "MC_MENU_BREWING_STAND", p -> new BrewingStandMenu(2, p.getInventory()))
            .put(4, Items.BLAZE_POWDER, 64).put(10, Items.BLAZE_POWDER, 5).click(10, 0, QUICK_MOVE);
        add("brewing potion slots", "MC_MENU_BREWING_STAND", p -> new BrewingStandMenu(2, p.getInventory()))
            .put(-1, Items.GLASS_BOTTLE, 3).put(10, Items.POTION, 1).click(0, 0, PICKUP).click(10, 0, QUICK_MOVE).click(3, 0, PICKUP)
            .click(1, 1, PICKUP);
        /* beacon */
        add("beacon quick move", "MC_MENU_BEACON", p -> new BeaconMenu(2, p.getInventory())).put(10, Items.DIAMOND, 2)
            .put(11, Items.EMERALD, 1).put(12, Items.DIRT, 1).click(10, 0, QUICK_MOVE).click(11, 0, QUICK_MOVE)
            .click(12, 0, QUICK_MOVE).click(0, 0, QUICK_MOVE);
        add("beacon swap split", "MC_MENU_BEACON", p -> new BeaconMenu(2, p.getInventory())).put(1001, Items.DIAMOND, 5)
            .put(0, Items.IRON_INGOT, 1).click(0, 1, SWAP).click(0, 1, SWAP);
        add("beacon swap into empty", "MC_MENU_BEACON", p -> new BeaconMenu(2, p.getInventory())).put(1001, Items.GOLD_INGOT, 5)
            .click(0, 1, SWAP);
        /* mounts */
        add("horse quick move", "MC_MENU_HORSE", p -> horse(p, 0, false)).put(10, Items.SADDLE, 1)
            .put(11, Items.DIAMOND_HORSE_ARMOR, 1).put(12, Items.STONE, 1).click(10, 0, QUICK_MOVE).click(11, 0, QUICK_MOVE)
            .click(12, 0, QUICK_MOVE).click(0, 0, QUICK_MOVE);
        last().columns = 0;
        add("donkey quick move", "MC_MENU_HORSE", p -> horse(p, 5, true)).put(30, Items.SADDLE, 1).put(31, Items.STONE, 5)
            .put(50, Items.DIRT, 1).click(30, 0, QUICK_MOVE).click(31, 0, QUICK_MOVE).click(50, 0, QUICK_MOVE).click(2, 0, QUICK_MOVE);
        last().columns = 5;
        /* bundles */
        add("bundle carried takes", "MC_MENU_GENERIC_9X3", chest).put(-1, bundle()).put(0, Items.STONE, 10)
            .put(1, Items.ENDER_PEARL, 16).click(0, 0, PICKUP).click(1, 0, PICKUP);
        add("bundle carried full", "MC_MENU_GENERIC_9X3", chest).put(-1, bundle(Items.STONE, 60)).put(0, Items.DIRT, 64)
            .put(1, item("red_shulker_box"), 1).click(0, 0, PICKUP).click(1, 0, PICKUP);
        add("bundle carried gives", "MC_MENU_GENERIC_9X3", chest).put(-1, bundle(Items.STONE, 10, Items.DIRT, 5)).click(0, 1, PICKUP)
            .click(1, 1, PICKUP).click(2, 1, PICKUP);
        add("bundle clicked inserts", "MC_MENU_GENERIC_9X3", chest).put(0, bundle(Items.STONE, 10)).put(-1, Items.STONE, 70)
            .click(0, 0, PICKUP);
        add("bundle clicked removes", "MC_MENU_GENERIC_9X3", chest).put(0, bundle(Items.DIRT, 3, Items.STONE, 10)).click(0, 1, PICKUP);
        add("bundle clicked pickup", "MC_MENU_GENERIC_9X3", chest).put(0, bundle(Items.DIRT, 3)).click(0, 0, PICKUP);
        add("bundle nested", "MC_MENU_GENERIC_9X3", chest).put(-1, bundle(bundle(Items.STONE, 32), 1)).put(0, Items.STONE, 64)
            .put(1, bundle()).click(0, 0, PICKUP).click(1, 0, PICKUP);
        add("bundle result slot", "MC_MENU_CRAFTING", p -> new CraftingMenu(2, p.getInventory())).put(-1, bundle())
            .put(1, Items.OAK_LOG, 1).put(0, Items.OAK_PLANKS, 4).click(0, 0, PICKUP);
    }

    /* the Mc777SlotKind of a Slot, from its class */
    static String kindOf(final Slot slot) {
        Class<?> c = slot.getClass();
        String n = c.getName();
        if (c == Slot.class) return "PLAIN";
        if (slot instanceof ArmorSlot) return "ARMOR";
        if (slot instanceof ResultSlot) return "RESULT";
        if (slot instanceof FurnaceFuelSlot) return "FURNACE_FUEL";
        if (slot instanceof FurnaceResultSlot) return "FURNACE_RESULT";
        if (slot instanceof ShulkerBoxSlot) return "SHULKER_BOX";
        if (slot instanceof CrafterSlot) return "CRAFTER";
        if (slot instanceof NonInteractiveResultSlot) return "NON_INTERACTIVE_RESULT";
        if (n.endsWith("BeaconMenu$PaymentSlot")) return "BEACON_PAYMENT";
        if (n.endsWith("BrewingStandMenu$PotionSlot")) return "BREWING_POTION";
        if (n.endsWith("BrewingStandMenu$IngredientsSlot")) return "BREWING_INGREDIENT";
        if (n.endsWith("BrewingStandMenu$FuelSlot")) return "BREWING_FUEL";
        if (c.getEnclosingClass() == InventoryMenu.class) return "OFFHAND";
        throw new IllegalStateException("slot class " + n);
    }

    /* every MENUS-A menu type: its slots (kind, container slot, player container) and data slot count */
    static void printLayouts(final PrintStream out) throws Exception {
        String[] names = {"MC_MENU_GENERIC_9X1", "MC_MENU_GENERIC_9X2", "MC_MENU_GENERIC_9X3", "MC_MENU_GENERIC_9X4", "MC_MENU_GENERIC_9X5",
            "MC_MENU_GENERIC_9X6", "MC_MENU_GENERIC_3X3", "MC_MENU_CRAFTER_3X3", "MC_MENU_HOPPER", "MC_MENU_SHULKER_BOX", "MC_MENU_CRAFTING",
            "MC_MENU_FURNACE", "MC_MENU_BLAST_FURNACE", "MC_MENU_SMOKER", "MC_MENU_BREWING_STAND", "MC_MENU_BEACON", "MC_MENU_INVENTORY",
            "MC_MENU_HORSE", "MC_MENU_HORSE"};
        StringBuilder table = new StringBuilder("static const MenusALayout menus_a_layouts[] = {\n");
        java.lang.reflect.Field dataSlots = AbstractContainerMenu.class.getDeclaredField("dataSlots");
        dataSlots.setAccessible(true);
        for (int m = 0; m < names.length; m++) {
            MenuPlayer player = new MenuPlayer(LEVEL);
            AbstractContainerMenu menu = switch (m) {
                case 0 -> ChestMenu.oneRow(1, player.getInventory());
                case 1 -> ChestMenu.twoRows(1, player.getInventory());
                case 2 -> ChestMenu.threeRows(1, player.getInventory());
                case 3 -> ChestMenu.fourRows(1, player.getInventory());
                case 4 -> ChestMenu.fiveRows(1, player.getInventory());
                case 5 -> ChestMenu.sixRows(1, player.getInventory());
                case 6 -> new DispenserMenu(1, player.getInventory());
                case 7 -> new CrafterMenu(1, player.getInventory());
                case 8 -> new HopperMenu(1, player.getInventory());
                case 9 -> new ShulkerBoxMenu(1, player.getInventory());
                case 10 -> new CraftingMenu(1, player.getInventory());
                case 11 -> new FurnaceMenu(1, player.getInventory());
                case 12 -> new BlastFurnaceMenu(1, player.getInventory());
                case 13 -> new SmokerMenu(1, player.getInventory());
                case 14 -> new BrewingStandMenu(1, player.getInventory());
                case 15 -> new BeaconMenu(1, player.getInventory());
                case 16 -> player.inventoryMenu;
                case 17 -> horse(player, 0, false);
                default -> horse(player, 5, true);
            };
            int columns = m == 18 ? 5 : 0;
            String base = "menus_a_layout" + m;
            out.println("static const MenusALayoutSlot " + base + "[] = {");
            for (int i = 0; i < menu.slots.size(); i++) {
                Slot slot = menu.getSlot(i);
                boolean playerSlot = slot.container == player.getInventory();
                out.println("    {MC777_SLOT_KIND_" + kindOf(slot) + ", " + slot.getContainerSlot() + ", " + playerSlot + "},");
            }
            out.println("};");
            table.append("    {").append(names[m]).append(", ").append(columns).append(", ").append(((List<?>)dataSlots.get(menu)).size())
                .append(", ").append(base).append(", ").append(menu.slots.size()).append("},\n");
        }
        out.print(table.append("};\n"));
    }

    /* the commons-lang3 Fraction operations BundleContents relies on */
    static void printFractions(final PrintStream out) {
        Fraction f64 = Fraction.getFraction(1, 64);
        Fraction f16 = Fraction.getFraction(1, 16);
        Fraction f99 = Fraction.getFraction(1, 99);
        Fraction[] values = {
            Fraction.ZERO.add(f64),
            f64.multiplyBy(Fraction.getFraction(10, 1)),
            f64.add(f16),
            f64.add(f99),
            Fraction.ONE.subtract(f64.multiplyBy(Fraction.getFraction(60, 1))),
            Fraction.ONE.subtract(f16).divideBy(f64),
            Fraction.getFraction(1, 6).add(Fraction.getFraction(1, 10)),
            Fraction.getFraction(3, 4).subtract(Fraction.getFraction(1, 4)),
            Fraction.getFraction(1, 3).divideBy(Fraction.getFraction(2, 7)),
        };
        StringBuilder sb = new StringBuilder("static const int32_t menus_a_fractions[][2] = {");
        for (int i = 0; i < values.length; i++) {
            sb.append(i == 0 ? "" : ", ").append("{").append(values[i].getNumerator()).append(", ").append(values[i].getDenominator())
                .append("}");
        }
        out.println(sb.append("};"));
        boolean overflow = false;
        try {
            Fraction.getFraction(1, 65536).multiplyBy(Fraction.getFraction(1, 65537));
        } catch (ArithmeticException e) {
            overflow = true;
        }
        out.println("#define MENUS_A_FRACTION_OVERFLOWS " + (overflow ? 1 : 0));
    }

    static void dumpStacks(final PrintStream out, final String name, final List<Object[]> stacks) {
        if (stacks.isEmpty()) return;
        out.println("static const MenusAStack " + name + "[] = {");
        for (Object[] entry : stacks) {
            ItemStack stack = (ItemStack)entry[1];
            out.println("    {" + entry[0] + ", " + id(stack.getItem()) + ", " + stack.getCount() + ", \"" + patchHex(stack) + "\"}, /* "
                + BuiltInRegistries.ITEM.getKey(stack.getItem()) + " */");
        }
        out.println("};");
    }

    static String ref(final String name, final int count) {
        return count == 0 ? "NULL, 0" : name + ", " + count;
    }

    static int[] ids(final TagKey<Item> tag) {
        List<Integer> ids = new ArrayList<>();
        for (Holder<Item> holder : BuiltInRegistries.ITEM.getTagOrEmpty(tag)) ids.add(id(holder.value()));
        return ids.stream().mapToInt(Integer::intValue).toArray();
    }

    static void printIds(final PrintStream out, final String name, final int[] ids) {
        StringBuilder sb = new StringBuilder("static const int32_t " + name + "[] = {");
        for (int i = 0; i < ids.length; i++) sb.append(i == 0 ? "" : ", ").append(ids[i]);
        out.println(sb.append("};"));
    }

    static RecipePropertySet set(final Item... items) {
        List<Ingredient> ingredients = new ArrayList<>();
        for (Item item : items) ingredients.add(Ingredient.of(item));
        return RecipePropertySet.create(ingredients);
    }

    /* runs one scenario and prints its setup, clicks and resulting slots; returns its table row */
    static String runScenario(final PrintStream out, final Scenario scenario, final int index) {
        MenuPlayer player = new MenuPlayer(LEVEL);
        if (scenario.creative) {
            player.gameType = GameType.CREATIVE;
            player.getAbilities().instabuild = true;
        }
        AbstractContainerMenu menu = scenario.factory.apply(player);
        player.containerMenu = menu;
        List<Object[]> setup = new ArrayList<>();
        for (Object[] put : scenario.setup) {
            int slot = (Integer)put[0];
            ItemStack stack = ((ItemStack)put[1]).copy();
            setup.add(new Object[]{slot, stack.copy()});
            if (slot == -1) {
                menu.setCarried(stack);
            } else if (slot >= 1000) {
                player.getInventory().setItem(slot - 1000, stack);
            } else {
                menu.getSlot(slot).set(stack);
            }
        }
        for (int[] click : scenario.clicks) {
            if (click[2] == -2) {
                ((CrafterMenu)menu).setSlotState(click[0], click[1] != 0);
            } else {
                menu.clicked(click[0], click[1], input(click[2]), player);
            }
        }
        List<Object[]> expected = new ArrayList<>();
        for (int i = 0; i < menu.slots.size(); i++) {
            ItemStack stack = menu.getSlot(i).getItem();
            if (!stack.isEmpty()) expected.add(new Object[]{i, stack});
        }
        if (!menu.getCarried().isEmpty()) expected.add(new Object[]{-1, menu.getCarried()});
        for (int i = 0; i < player.getInventory().getContainerSize(); i++) {
            ItemStack stack = player.getInventory().getItem(i);
            if (!stack.isEmpty()) expected.add(new Object[]{1000 + i, stack});
        }

        String base = "menus_a_s" + index;
        out.println("/* " + scenario.name + " */");
        dumpStacks(out, base + "_setup", setup);
        if (!scenario.clicks.isEmpty()) {
            out.println("static const MenusAClick " + base + "_clicks[] = {");
            StringBuilder sb = new StringBuilder("   ");
            for (int[] step : scenario.clicks) {
                sb.append(" {").append(step[0]).append(", ").append(step[1]).append(", ").append(step[2]).append("},");
            }
            out.println(sb);
            out.println("};");
        }
        dumpStacks(out, base + "_expected", expected);
        return "    {\"" + scenario.name + "\", " + scenario.menuC + ", " + scenario.columns + ", " + scenario.creative + ",\n        "
            + ref(base + "_setup", setup.size()) + ", " + ref(base + "_clicks", scenario.clicks.size()) + ", "
            + ref(base + "_expected", expected.size()) + "},\n";
    }

    public static void main(final String[] args) throws Exception {
        if (args.length != 1) {
            throw new IllegalArgumentException("usage: MenusAOracle <output file>");
        }
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        REG = loadRegistries();
        Holder<DimensionType> overworld = REG.lookupOrThrow(Registries.DIMENSION_TYPE).getOrThrow(BuiltinDimensionTypes.OVERWORLD);
        LEVEL = new MenuLevel(REG, overworld, RECIPES);
        Item[][] sets = {
            {Items.RAW_IRON, Items.IRON_ORE}, {Items.RAW_IRON}, {Items.BEEF}, {Items.POTION}, {Items.NETHER_WART, Items.BLAZE_POWDER, Items.REDSTONE}
        };
        SETS.put(RecipePropertySet.FURNACE_INPUT, set(sets[0]));
        SETS.put(RecipePropertySet.BLAST_FURNACE_INPUT, set(sets[1]));
        SETS.put(RecipePropertySet.SMOKER_INPUT, set(sets[2]));
        SETS.put(RecipePropertySet.BREWING_INPUTS, set(sets[3]));
        SETS.put(RecipePropertySet.BREWING_REAGENTS, set(sets[4]));
        defineScenarios();

        try (PrintStream out = new PrintStream(new FileOutputStream(args[0]), false, "UTF-8")) {
            out.println("#define MENUS_A_BINDING_CURSE_ID " + REG.lookupOrThrow(Registries.ENCHANTMENT).getId(
                REG.lookupOrThrow(Registries.ENCHANTMENT).getValueOrThrow(Enchantments.BINDING_CURSE)));
            printIds(out, "menus_a_tag_beacon_payment_items", ids(ItemTags.BEACON_PAYMENT_ITEMS));
            printIds(out, "menus_a_tag_brewing_potion_inputs", ids(ItemTags.BREWING_POTION_INPUTS));
            String[] setNames = {"furnace", "blast_furnace", "smoker", "brewing_input", "brewing_reagent"};
            for (int i = 0; i < sets.length; i++) {
                int[] ids = new int[sets[i].length];
                for (int j = 0; j < ids.length; j++) ids[j] = id(sets[i][j]);
                printIds(out, "menus_a_set_" + setNames[i], ids);
            }
            printLayouts(out);
            printFractions(out);
            StringBuilder table = new StringBuilder("static const MenusAScenario menus_a_scenarios[] = {\n");
            for (int i = 0; i < SCENARIOS.size(); i++) {
                table.append(runScenario(out, SCENARIOS.get(i), i));
            }
            out.print(table.append("};\n"));
            if (out.checkError()) {
                throw new IllegalStateException("cannot write " + args[0]);
            }
        }
        System.out.println("MenusAOracle: " + SCENARIOS.size() + " scenarios");
    }

    /* the vanilla data pack, loaded through WorldLoader as a dedicated server loads it */
    static RegistryAccess.Frozen loadRegistries() throws Exception {
        PackRepository packs = ServerPacksSource.createVanillaTrustedRepository();
        WorldLoader.PackConfig packConfig = new WorldLoader.PackConfig(packs, WorldDataConfiguration.DEFAULT, false, true);
        WorldLoader.InitConfig init = new WorldLoader.InitConfig(packConfig, Commands.CommandSelection.DEDICATED, LevelBasedPermissionSet.OWNER);
        LayeredRegistryAccess<RegistryLayer> layers = Util.<LayeredRegistryAccess<RegistryLayer>>blockUntilDone(
            executor -> WorldLoader.load(
                init,
                context -> new WorldLoader.DataLoadOutput<>(Boolean.TRUE, context.datapackDimensions()),
                (resources, managers, registries, cookie) -> {
                    managers.updateComponentsAndStaticRegistryTags();
                    return registries;
                },
                Util.backgroundExecutor(),
                executor
            )
        ).get();
        return layers.compositeAccess();
    }
}
