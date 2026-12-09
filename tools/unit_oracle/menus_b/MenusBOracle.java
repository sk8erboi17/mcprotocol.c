/*
 * Expected values of tests/medium_menus_b_test.c (the MENUS-B workstation
 * menus), printed as C by running Mojang's 26.3 menu code headless with the
 * client constructors: ContainerLevelAccess.NULL, a ClientSideMerchant, and a
 * client Level (MenuLevel) whose recipe access holds the update_recipes sets
 * printed in the fixture. The Player stands in for LocalPlayer; its
 * experienceLevel is Integer.MAX_VALUE, as the C side assumes.
 *
 * Every case records the operations it performs (the OP_* rows), what each
 * returned, the serverbound payloads the client would send (encoded by the
 * packets' STREAM_CODECs) and the menu afterwards. The screens (AnvilScreen,
 * LoomScreen, StonecutterScreen, LecternScreen, MerchantScreen) need a
 * running client, so the few lines of theirs that decide what is sent are
 * restated below as stand-ins, each naming the client path it stands for.
 *
 * Two orders in Mojang's output follow identity hash codes and change from
 * run to run: the components of Item.components() and the entries of
 * ItemEnchantments. The generator prints both in a fixed order (protoTypes(),
 * ENCHANTMENT_ORDER), the one of the run that printed the committed tables,
 * so that the output is the same on every run.
 *
 * Never committed with Mojang code: this file only drives classes of the 26.3
 * classpath (see run.sh). Usage: java MenusBOracle <output file>
 */

import com.mojang.authlib.GameProfile;
import io.netty.buffer.ByteBuf;
import io.netty.buffer.Unpooled;
import it.unimi.dsi.fastutil.objects.Object2IntMap;
import java.io.ByteArrayOutputStream;
import java.io.FileOutputStream;
import java.io.PrintStream;
import java.lang.reflect.Field;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Optional;
import java.util.Set;
import java.util.UUID;
import net.minecraft.SharedConstants;
import net.minecraft.commands.Commands;
import net.minecraft.core.Holder;
import net.minecraft.core.HolderSet;
import net.minecraft.core.LayeredRegistryAccess;
import net.minecraft.core.Registry;
import net.minecraft.core.RegistryAccess;
import net.minecraft.core.component.DataComponentMap;
import net.minecraft.core.component.DataComponentPatch;
import net.minecraft.core.component.DataComponentType;
import net.minecraft.core.component.DataComponents;
import net.minecraft.core.component.TypedDataComponent;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.core.registries.Registries;
import net.minecraft.network.FriendlyByteBuf;
import net.minecraft.network.RegistryFriendlyByteBuf;
import net.minecraft.network.chat.Component;
import net.minecraft.network.codec.StreamCodec;
import net.minecraft.network.protocol.game.ServerboundContainerButtonClickPacket;
import net.minecraft.network.protocol.game.ServerboundRenameItemPacket;
import net.minecraft.network.protocol.game.ServerboundSelectTradePacket;
import net.minecraft.resources.ResourceKey;
import net.minecraft.server.Bootstrap;
import net.minecraft.server.RegistryLayer;
import net.minecraft.server.WorldLoader;
import net.minecraft.server.packs.repository.PackRepository;
import net.minecraft.server.packs.repository.ServerPacksSource;
import net.minecraft.server.permissions.LevelBasedPermissionSet;
import net.minecraft.tags.BannerPatternTags;
import net.minecraft.tags.EnchantmentTags;
import net.minecraft.tags.ItemTags;
import net.minecraft.tags.TagKey;
import net.minecraft.util.Util;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.inventory.AbstractContainerMenu;
import net.minecraft.world.inventory.AnvilMenu;
import net.minecraft.world.inventory.CartographyTableMenu;
import net.minecraft.world.inventory.ContainerListener;
import net.minecraft.world.inventory.DataSlot;
import net.minecraft.world.inventory.EnchantmentMenu;
import net.minecraft.world.inventory.GrindstoneMenu;
import net.minecraft.world.inventory.LecternMenu;
import net.minecraft.world.inventory.LoomMenu;
import net.minecraft.world.inventory.MerchantMenu;
import net.minecraft.world.inventory.SmithingMenu;
import net.minecraft.world.inventory.StonecutterMenu;
import net.minecraft.world.item.DyeColor;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.Items;
import net.minecraft.world.item.component.MapPostProcessing;
import net.minecraft.world.item.crafting.Ingredient;
import net.minecraft.world.item.crafting.RecipeAccess;
import net.minecraft.world.item.crafting.RecipePropertySet;
import net.minecraft.world.item.crafting.SelectableRecipe;
import net.minecraft.world.item.crafting.StonecutterRecipe;
import net.minecraft.world.item.crafting.display.SlotDisplay;
import net.minecraft.world.item.enchantment.Enchantment;
import net.minecraft.world.item.enchantment.Enchantments;
import net.minecraft.world.item.enchantment.ItemEnchantments;
import net.minecraft.world.item.enchantment.Repairable;
import net.minecraft.world.item.trading.ItemCost;
import net.minecraft.world.item.trading.MerchantOffer;
import net.minecraft.world.item.trading.MerchantOffers;
import net.minecraft.world.level.GameType;
import net.minecraft.world.level.Level;
import net.minecraft.world.level.WorldDataConfiguration;
import net.minecraft.world.level.block.entity.BannerPattern;
import net.minecraft.world.level.block.entity.BannerPatternLayers;
import net.minecraft.world.level.block.entity.BannerPatterns;
import net.minecraft.world.level.dimension.BuiltinDimensionTypes;
import net.minecraft.world.level.dimension.DimensionType;
import net.minecraft.world.level.saveddata.maps.MapId;

public final class MenusBOracle {
    /* the update_recipes data of the client: smithing property sets and stonecutter inputs */
    static final Map<ResourceKey<RecipePropertySet>, RecipePropertySet> SETS = new HashMap<>();
    static SelectableRecipe.SingleInputSet<StonecutterRecipe> STONECUTTER = SelectableRecipe.SingleInputSet.empty();
    static final RecipeAccess RECIPES = new RecipeAccess() {
        @Override
        public RecipePropertySet propertySet(final ResourceKey<RecipePropertySet> id) {
            return SETS.getOrDefault(id, RecipePropertySet.EMPTY);
        }

        @Override
        public SelectableRecipe.SingleInputSet<StonecutterRecipe> stonecutterRecipes() {
            return STONECUTTER;
        }
    };

    /* stands in for LocalPlayer: creative while instabuild is on */
    static final class MenuPlayer extends Player {
        MenuPlayer(final Level level) {
            super(level, new GameProfile(new UUID(1L, 2L), "MenuBot"));
            this.setId(1);
            /* the C side has no Player.experienceLevel yet and assumes enough levels */
            this.experienceLevel = Integer.MAX_VALUE;
        }

        @Override
        public GameType gameMode() {
            return this.getAbilities().instabuild ? GameType.CREATIVE : GameType.SURVIVAL;
        }
    }

    static PrintStream out;
    static RegistryAccess.Frozen reg;
    static MenuPlayer player;
    static final List<String> ops = new ArrayList<>();
    static final List<String> renames = new ArrayList<>();
    static final StringBuilder caseTable = new StringBuilder();

    public static void main(final String[] args) throws Exception {
        if (args.length != 1) {
            throw new IllegalArgumentException("usage: MenusBOracle <output file>");
        }
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        reg = loadRegistries();
        Holder<DimensionType> overworld = reg.lookupOrThrow(Registries.DIMENSION_TYPE).getOrThrow(BuiltinDimensionTypes.OVERWORLD);
        player = new MenuPlayer(new MenuLevel(reg, overworld, RECIPES));

        try (PrintStream file = new PrintStream(new FileOutputStream(args[0]), false, "UTF-8")) {
            out = file;
            out.println("/* Generated by MenusBOracle (Mojang 26.3 code); do not edit by hand. */");
            setupRecipes();
            printFixture();
            anvilCases();
            grindstoneCases();
            enchantmentCases();
            loomCases();
            merchantCases();
            stonecutterCases();
            smithingCases();
            cartographyCases();
            lecternCases();
            out.println("static const TCase CASES[] = {");
            out.print(caseTable);
            out.println("};");
            if (out.checkError()) {
                throw new IllegalStateException("cannot write " + args[0]);
            }
        }
        System.out.println("MenusBOracle: done");
    }

    /* ---------------------------------------------------------------- encoding */

    static RegistryFriendlyByteBuf buf() {
        return new RegistryFriendlyByteBuf(Unpooled.buffer(), reg);
    }

    static String hex(final ByteBuf b) {
        StringBuilder s = new StringBuilder();
        while (b.isReadable()) {
            s.append(String.format("%02x", b.readUnsignedByte()));
        }
        return s.toString();
    }

    /* the bytes of a serverbound packet as its STREAM_CODEC writes them */
    static <P> String packetHex(final StreamCodec<? super FriendlyByteBuf, P> codec, final P packet) {
        FriendlyByteBuf b = new FriendlyByteBuf(Unpooled.buffer());
        codec.encode(b, packet);
        return hex(b);
    }

    @SuppressWarnings({"unchecked", "rawtypes"})
    static String valueHex(final DataComponentType<?> type, final Object value) {
        RegistryFriendlyByteBuf b = buf();
        ((StreamCodec)type.streamCodec()).encode(b, value);
        return hex(b);
    }

    /* The order enchantment lists are printed in. ItemEnchantments keeps its
     * levels in an Object2IntOpenHashMap keyed by holders that hash by
     * identity, so the order its STREAM_CODEC writes changes from run to run
     * (every order decodes to the same ItemEnchantments). This is the order of
     * the run that printed the committed tables. */
    static final List<ResourceKey<Enchantment>> ENCHANTMENT_ORDER = List.of(
        Enchantments.SHARPNESS, Enchantments.MENDING, Enchantments.UNBREAKING, Enchantments.VANISHING_CURSE,
        Enchantments.SMITE, Enchantments.EFFICIENCY);

    static int enchantmentRank(final Holder<Enchantment> enchantment) {
        int rank = ENCHANTMENT_ORDER.indexOf(enchantment.unwrapKey().orElseThrow());
        if (rank < 0) {
            throw new IllegalStateException("no place in ENCHANTMENT_ORDER for " + enchantment);
        }
        return rank;
    }

    /* one patch entry holding an enchantment list: the component type, then
     * the list as ItemEnchantments.STREAM_CODEC writes it (a count, then
     * enchantment and level pairs), in hash order or in ENCHANTMENT_ORDER */
    static String enchantmentEntryHex(final DataComponentType<ItemEnchantments> type, final ItemEnchantments value, final boolean pinned) {
        RegistryFriendlyByteBuf b = buf();
        DataComponentType.STREAM_CODEC.encode(b, type);
        if (!pinned) {
            type.streamCodec().encode(b, value);
            return hex(b);
        }
        List<Object2IntMap.Entry<Holder<Enchantment>>> entries = new ArrayList<>(value.entrySet());
        entries.sort(Comparator.comparingInt(e -> enchantmentRank(e.getKey())));
        int start = b.writerIndex();
        b.writeVarInt(entries.size());
        for (Object2IntMap.Entry<Holder<Enchantment>> entry : entries) {
            Enchantment.STREAM_CODEC.encode(b, entry.getKey());
            b.writeVarInt(entry.getIntValue());
        }
        /* the reordered bytes must decode to the same list */
        RegistryFriendlyByteBuf check = buf();
        check.writeBytes(b, start, b.writerIndex() - start);
        if (!type.streamCodec().decode(check).equals(value) || check.isReadable()) {
            throw new IllegalStateException("reordered " + value + " does not decode to itself");
        }
        return hex(b);
    }

    /* DataComponentPatch.STREAM_CODEC bytes, every enchantment list in ENCHANTMENT_ORDER */
    static String patchHex(final DataComponentPatch patch) {
        RegistryFriendlyByteBuf b = buf();
        DataComponentPatch.STREAM_CODEC.encode(b, patch);
        String hex = hex(b);
        for (DataComponentType<ItemEnchantments> type : List.of(DataComponents.ENCHANTMENTS, DataComponents.STORED_ENCHANTMENTS)) {
            ItemEnchantments value = patch.get(DataComponentMap.EMPTY, type);
            if (value == null || value.size() < 2) continue;
            String written = enchantmentEntryHex(type, value, false);
            int at = hex.indexOf(written);
            if (at < 0 || at % 2 != 0 || hex.indexOf(written, at + 1) >= 0) {
                throw new IllegalStateException("cannot place " + value + " in patch " + hex);
            }
            hex = hex.substring(0, at) + enchantmentEntryHex(type, value, true) + hex.substring(at + written.length());
        }
        return hex;
    }

    static int itemId(final Item item) {
        return BuiltInRegistries.ITEM.getId(item);
    }

    static String st(final ItemStack s) {
        if (s.isEmpty()) {
            return "{0, 0, \"\"}";
        }
        String p = patchHex(s.getComponentsPatch());
        return String.format("{%d, %d, \"%s\"}", itemId(s.getItem()), s.getCount(), p.equals("0000") ? "" : p);
    }

    /* a C string literal of s in WTF-8 (a lone surrogate keeps its three-byte form) */
    static String cstr(final String s) {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        s.codePoints().forEach(cp -> {
            if (cp < 0x80) {
                bytes.write(cp);
            } else if (cp < 0x800) {
                bytes.write(0xc0 | cp >> 6);
                bytes.write(0x80 | cp & 0x3f);
            } else if (cp < 0x10000) {
                bytes.write(0xe0 | cp >> 12);
                bytes.write(0x80 | cp >> 6 & 0x3f);
                bytes.write(0x80 | cp & 0x3f);
            } else {
                bytes.write(0xf0 | cp >> 18);
                bytes.write(0x80 | cp >> 12 & 0x3f);
                bytes.write(0x80 | cp >> 6 & 0x3f);
                bytes.write(0x80 | cp & 0x3f);
            }
        });
        StringBuilder b = new StringBuilder("\"");
        for (byte c : bytes.toByteArray()) {
            int v = c & 0xff;
            if (v >= 32 && v < 127 && v != '"' && v != '\\') {
                b.append((char)v);
            } else {
                b.append(String.format("\\%03o", v));
            }
        }
        return b.append('"').toString();
    }

    static <T> int holderId(final ResourceKey<? extends Registry<T>> registry, final ResourceKey<T> key) {
        Registry<T> r = reg.lookupOrThrow(registry);
        return r.getId(r.getValueOrThrow(key));
    }

    static <T> String tagIds(final ResourceKey<? extends Registry<T>> registry, final TagKey<T> tag) {
        Registry<T> r = reg.lookupOrThrow(registry);
        StringBuilder s = new StringBuilder();
        Optional<HolderSet.Named<T>> set = r.get(tag);
        if (set.isEmpty()) {
            throw new IllegalStateException("no tag " + tag);
        }
        for (Holder<T> h : set.get()) {
            if (s.length() > 0) s.append(", ");
            s.append(r.getId(h.value()));
        }
        return s.toString();
    }

    /* ---------------------------------------------------------------- fixture */

    static void setupRecipes() {
        SETS.put(RecipePropertySet.SMITHING_TEMPLATE, RecipePropertySet.create(List.of(Ingredient.of(Items.NETHERITE_UPGRADE_SMITHING_TEMPLATE))));
        SETS.put(RecipePropertySet.SMITHING_BASE, RecipePropertySet.create(List.of(Ingredient.of(Items.DIAMOND_SWORD, Items.DIAMOND_CHESTPLATE))));
        SETS.put(RecipePropertySet.SMITHING_ADDITION, RecipePropertySet.create(List.of(Ingredient.of(Items.NETHERITE_INGOT))));
        HolderSet<Item> planks = BuiltInRegistries.ITEM.get(ItemTags.PLANKS).orElseThrow();
        List<SelectableRecipe.SingleInputEntry<StonecutterRecipe>> entries = new ArrayList<>();
        entries.add(entry(Ingredient.of(Items.STONE)));
        entries.add(entry(Ingredient.of(Items.COBBLESTONE)));
        entries.add(entry(Ingredient.of(Items.STONE, Items.ANDESITE)));
        entries.add(entry(Ingredient.of(planks)));
        entries.add(entry(Ingredient.of(Items.STONE)));
        STONECUTTER = new SelectableRecipe.SingleInputSet<>(entries);
    }

    static SelectableRecipe.SingleInputEntry<StonecutterRecipe> entry(final Ingredient ingredient) {
        return new SelectableRecipe.SingleInputEntry<>(ingredient, new SelectableRecipe<>(SlotDisplay.Empty.INSTANCE, Optional.empty()));
    }

    /* The component types the MENUS-B slot reads from item prototypes, in the
     * order PROTOS lists them. Item.components() iterates in the identity hash
     * order of the types, which changes from run to run; the first twelve are
     * in the order of the run that printed the committed table, the last four
     * are on none of the fixture items. (A method: DataComponents needs the
     * bootstrap first.) */
    static List<DataComponentType<?>> protoTypes() {
        return List.of(
            DataComponents.REPAIRABLE, DataComponents.MAX_STACK_SIZE, DataComponents.STORED_ENCHANTMENTS,
            DataComponents.PROVIDES_BANNER_PATTERNS, DataComponents.REPAIR_COST, DataComponents.ITEM_NAME, DataComponents.ENCHANTABLE,
            DataComponents.DYE, DataComponents.ENCHANTMENTS, DataComponents.BANNER_PATTERNS, DataComponents.DAMAGE, DataComponents.MAX_DAMAGE,
            DataComponents.UNBREAKABLE, DataComponents.CUSTOM_NAME, DataComponents.MAP_ID, DataComponents.WRITTEN_BOOK_CONTENT);
    }

    static Item[] items() {
        return new Item[] {
            Items.AIR, Items.STONE, Items.COBBLESTONE, Items.ANDESITE, Items.OAK_PLANKS, Items.STICK, Items.DIAMOND, Items.IRON_INGOT,
            Items.DIAMOND_SWORD, Items.IRON_SWORD, Items.DIAMOND_PICKAXE, Items.DIAMOND_CHESTPLATE, Items.ENCHANTED_BOOK, Items.BOOK,
            Items.LAPIS_LAZULI, Items.BANNER.pick(DyeColor.WHITE), Items.BANNER.pick(DyeColor.RED), Items.DYE.pick(DyeColor.RED),
            Items.DYE.pick(DyeColor.BLUE), Items.GLOBE_BANNER_PATTERN, Items.FLOWER_BANNER_PATTERN, Items.FILLED_MAP, Items.MAP, Items.PAPER,
            Items.GLASS_PANE, Items.NETHERITE_UPGRADE_SMITHING_TEMPLATE, Items.NETHERITE_INGOT, Items.EMERALD, Items.WHEAT, Items.BREAD,
            Items.WRITTEN_BOOK, Items.ELYTRA, Items.SHIELD, Items.DIRT, Items.NETHERITE_SWORD,
        };
    }

    static void printFixture() {
        out.println("/* item registry ids */");
        for (Item item : items()) {
            String key = BuiltInRegistries.ITEM.getKey(item).getPath().toUpperCase();
            out.printf("#define I_%s %d%n", key, itemId(item));
        }
        out.println("/* Item.components() prototypes of those items (777 stream values of the types the slot reads) */");
        out.println("static const TProto PROTOS[] = {");
        List<DataComponentType<?>> protoTypes = protoTypes();
        for (Item item : items()) {
            List<TypedDataComponent<?>> read = new ArrayList<>();
            for (TypedDataComponent<?> c : item.components()) {
                DataComponentType<?> type = c.type();
                if (type.isTransient() || type.streamCodec() == null || !protoTypes.contains(type)) continue;
                read.add(c);
            }
            read.sort(Comparator.comparingInt(c -> protoTypes.indexOf(c.type())));
            for (TypedDataComponent<?> c : read) {
                out.printf("    {%d, %d, \"%s\"}, /* %s %s */%n", itemId(item), BuiltInRegistries.DATA_COMPONENT_TYPE.getId(c.type()),
                    valueHex(c.type(), c.value()), BuiltInRegistries.ITEM.getKey(item).getPath(),
                    BuiltInRegistries.DATA_COMPONENT_TYPE.getKey(c.type()).getPath());
            }
        }
        out.println("};");

        Registry<Enchantment> ench = reg.lookupOrThrow(Registries.ENCHANTMENT);
        out.println("static const char *const ENCHANTMENT_KEYS[] = {");
        for (int i = 0; i < ench.size(); i++) {
            out.printf("    \"%s\",%n", ench.getKey(ench.byId(i)));
        }
        out.println("};");
        Registry<BannerPattern> pat = reg.lookupOrThrow(Registries.BANNER_PATTERN);
        out.println("static const char *const BANNER_PATTERN_KEYS[] = {");
        for (int i = 0; i < pat.size(); i++) {
            out.printf("    \"%s\",%n", pat.getKey(pat.byId(i)));
        }
        out.println("};");
        out.printf("#define E_SHARPNESS %d%n", holderId(Registries.ENCHANTMENT, Enchantments.SHARPNESS));
        out.printf("#define E_SMITE %d%n", holderId(Registries.ENCHANTMENT, Enchantments.SMITE));
        out.printf("#define E_UNBREAKING %d%n", holderId(Registries.ENCHANTMENT, Enchantments.UNBREAKING));
        out.printf("#define E_MENDING %d%n", holderId(Registries.ENCHANTMENT, Enchantments.MENDING));
        out.printf("#define E_VANISHING_CURSE %d%n", holderId(Registries.ENCHANTMENT, Enchantments.VANISHING_CURSE));
        out.printf("#define E_EFFICIENCY %d%n", holderId(Registries.ENCHANTMENT, Enchantments.EFFICIENCY));

        String[][] itemTags = {
            {"minecraft:enchantable/sharp_weapon", tagIds(Registries.ITEM, ItemTags.SHARP_WEAPON_ENCHANTABLE)},
            {"minecraft:enchantable/weapon", tagIds(Registries.ITEM, ItemTags.WEAPON_ENCHANTABLE)},
            {"minecraft:enchantable/melee_weapon", tagIds(Registries.ITEM, ItemTags.MELEE_WEAPON_ENCHANTABLE)},
            {"minecraft:enchantable/durability", tagIds(Registries.ITEM, ItemTags.DURABILITY_ENCHANTABLE)},
            {"minecraft:enchantable/vanishing", tagIds(Registries.ITEM, ItemTags.VANISHING_ENCHANTABLE)},
            {"minecraft:enchantable/mining", tagIds(Registries.ITEM, ItemTags.MINING_ENCHANTABLE)},
            {"minecraft:loom_dyes", tagIds(Registries.ITEM, ItemTags.LOOM_DYES)},
            {"minecraft:loom_patterns", tagIds(Registries.ITEM, ItemTags.LOOM_PATTERNS)},
            {"minecraft:planks", tagIds(Registries.ITEM, ItemTags.PLANKS)},
            {"minecraft:diamond_tool_materials", tagIds(Registries.ITEM, ItemTags.DIAMOND_TOOL_MATERIALS)},
        };
        String[][] enchTags = {
            {"minecraft:curse", tagIds(Registries.ENCHANTMENT, EnchantmentTags.CURSE)},
            {"minecraft:exclusive_set/damage", tagIds(Registries.ENCHANTMENT, EnchantmentTags.DAMAGE_EXCLUSIVE)},
            {"minecraft:exclusive_set/mining", tagIds(Registries.ENCHANTMENT, EnchantmentTags.MINING_EXCLUSIVE)},
        };
        String[][] patTags = {
            {"minecraft:no_item_required", tagIds(Registries.BANNER_PATTERN, BannerPatternTags.NO_ITEM_REQUIRED)},
            {"minecraft:pattern_item/globe", tagIds(Registries.BANNER_PATTERN, BannerPatternTags.PATTERN_ITEM_GLOBE)},
            {"minecraft:pattern_item/flower", tagIds(Registries.BANNER_PATTERN, BannerPatternTags.PATTERN_ITEM_FLOWER)},
        };
        /* every tag a fixture item's REPAIRABLE names (Repairable.isValidRepairItem) */
        List<String[]> allItemTags = new ArrayList<>(List.of(itemTags));
        Set<String> listed = new HashSet<>();
        for (String[] t : itemTags) listed.add(t[0]);
        for (Item item : items()) {
            Repairable repairable = item.components().get(DataComponents.REPAIRABLE);
            if (repairable == null) continue;
            Optional<TagKey<Item>> key = repairable.items().unwrapKey();
            if (key.isEmpty()) continue;
            String name = key.get().location().toString();
            if (listed.add(name)) allItemTags.add(new String[] {name, tagIds(Registries.ITEM, key.get())});
        }
        printTags("ITEM_TAGS", allItemTags.toArray(new String[0][]));
        printTags("ENCHANTMENT_TAGS", enchTags);
        printTags("BANNER_PATTERN_TAGS", patTags);

        out.println("/* vanilla Enchantment.Definition of the enchantments the cases use */");
        out.println("static const Mc777EnchantmentDef ENCHANTMENT_DEFS[] = {");
        for (ResourceKey<Enchantment> k : List.of(Enchantments.SHARPNESS, Enchantments.SMITE, Enchantments.UNBREAKING, Enchantments.MENDING,
                Enchantments.VANISHING_CURSE, Enchantments.EFFICIENCY)) {
            Enchantment e = ench.getValueOrThrow(k);
            Enchantment.EnchantmentDefinition d = e.definition();
            String supported = ((HolderSet.Named<Item>)d.supportedItems()).key().location().toString();
            String exclusive = e.exclusiveSet().unwrapKey().map(t -> "\"" + t.location() + "\"").orElse("NULL");
            out.printf("    {\"%s\", %d, %d, %d, \"%s\", NULL, %s, 0U},%n", k.identifier(), d.maxLevel(), d.anvilCost(), d.weight(), supported,
                exclusive);
        }
        out.println("};");

        out.println("/* update_recipes: smithing property sets and stonecutter inputs */");
        out.printf("static const int32_t SET_TEMPLATE[] = {%d};%n", itemId(Items.NETHERITE_UPGRADE_SMITHING_TEMPLATE));
        out.printf("static const int32_t SET_BASE[] = {%d, %d};%n", itemId(Items.DIAMOND_SWORD), itemId(Items.DIAMOND_CHESTPLATE));
        out.printf("static const int32_t SET_ADDITION[] = {%d};%n", itemId(Items.NETHERITE_INGOT));
        out.printf("static const int32_t SC_STONE[] = {%d};%n", itemId(Items.STONE));
        out.printf("static const int32_t SC_COBBLE[] = {%d};%n", itemId(Items.COBBLESTONE));
        out.printf("static const int32_t SC_STONE_ANDESITE[] = {%d, %d};%n", itemId(Items.STONE), itemId(Items.ANDESITE));

        /* component encodings used by hand-written checks */
        out.printf("#define V_CUSTOM_NAME_WAND \"%s\"%n", valueHex(DataComponents.CUSTOM_NAME, Component.literal("Wand")));
        out.printf("#define V_CUSTOM_NAME_EXCALIBUR \"%s\"%n", valueHex(DataComponents.CUSTOM_NAME, Component.literal("Excalibur")));
        out.printf("#define V_CUSTOM_NAME_ACCENT \"%s\"%n", valueHex(DataComponents.CUSTOM_NAME, Component.literal("épée 🗡")));
    }

    static void printTags(final String name, final String[][] tags) {
        int i = 0;
        for (String[] t : tags) {
            out.printf("static const int32_t %s_%d[] = {%s};%n", name, i++, t[1]);
        }
        out.printf("static const TTag %s[] = {%n", name);
        i = 0;
        for (String[] t : tags) {
            out.printf("    {\"%s\", %s_%d, sizeof(%s_%d) / sizeof(int32_t)},%n", t[0], name, i, name, i);
            i++;
        }
        out.println("};");
    }

    /* ---------------------------------------------------------------- stacks */

    static ItemStack stack(final Item item, final int count) {
        return new ItemStack(item, count);
    }

    static Holder<Enchantment> ench(final ResourceKey<Enchantment> key) {
        return reg.lookupOrThrow(Registries.ENCHANTMENT).getOrThrow(key);
    }

    /* an item with damage and (enchantment, level) pairs; stored enchantments on a book */
    static ItemStack enchanted(final Item item, final int damage, final Object... enchantments) {
        ItemStack s = new ItemStack(item);
        if (damage > 0) s.setDamageValue(damage);
        ItemEnchantments.Mutable m = new ItemEnchantments.Mutable(ItemEnchantments.EMPTY);
        for (int i = 0; i < enchantments.length; i += 2) {
            @SuppressWarnings("unchecked")
            ResourceKey<Enchantment> k = (ResourceKey<Enchantment>)enchantments[i];
            m.set(ench(k), (Integer)enchantments[i + 1]);
        }
        if (item == Items.ENCHANTED_BOOK) {
            s.set(DataComponents.STORED_ENCHANTMENTS, m.toImmutable());
        } else if (enchantments.length > 0) {
            s.set(DataComponents.ENCHANTMENTS, m.toImmutable());
        }
        return s;
    }

    /* ---------------------------------------------------------------- case recording */

    static String caseName;
    static AbstractContainerMenu menu;

    static void begin(final String name, final AbstractContainerMenu m, final int menuType) {
        caseName = name;
        menu = m;
        ops.clear();
        renames.clear();
        player.getAbilities().instabuild = false;
        player.getAbilities().mayBuild = true;
        player.getInventory().clearContent();
        ops.add(String.format("    {OP_OPEN, %d, 0, {0, 0, \"\"}, NULL, 0},", menuType));
    }

    static void set(final int slot, final ItemStack s) {
        ops.add(String.format("    {OP_SET, %d, 0, %s, NULL, 0},", slot, st(s)));
        menu.getSlot(slot).set(s.copy());
    }

    static void data(final int id, final int value) {
        ops.add(String.format("    {OP_DATA, %d, %d, {0, 0, \"\"}, NULL, 0},", id, value));
        menu.setData(id, value);
    }

    static void creative(final boolean on) {
        ops.add(String.format("    {OP_CREATIVE, %d, 0, {0, 0, \"\"}, NULL, 0},", on ? 1 : 0));
        player.getAbilities().instabuild = on;
    }

    static void mayBuild(final boolean on) {
        ops.add(String.format("    {OP_MAY_BUILD, %d, 0, {0, 0, \"\"}, NULL, 0},", on ? 1 : 0));
        player.getAbilities().mayBuild = on;
    }

    static void quick(final int slot) {
        ItemStack r = menu.quickMoveStack(player, slot);
        ops.add(String.format("    {OP_QUICK, %d, 0, %s, NULL, 0},", slot, st(r)));
    }

    /* a screen button: when the screen accepts it, MultiPlayerGameMode.handleInventoryButtonClick
     * sends container_button_click (container 1) */
    static void button(final int b, final boolean accepted) {
        String packet = accepted
            ? "\"" + packetHex(ServerboundContainerButtonClickPacket.STREAM_CODEC, new ServerboundContainerButtonClickPacket(1, b)) + "\""
            : "NULL";
        ops.add(String.format("    {OP_BUTTON, %d, 0, {0, 0, \"\"}, %s, %d},", b, packet, accepted ? 1 : 0));
    }

    static void mayPlace(final int slot, final ItemStack s) {
        boolean r = menu.getSlot(slot).mayPlace(s);
        int max = menu.getSlot(slot).getMaxStackSize(s);
        ops.add(String.format("    {OP_MAY_PLACE, %d, %d, %s, NULL, %d},", slot, max, st(s), r ? 1 : 0));
    }

    static void mayPickup(final int slot) {
        boolean r = menu.getSlot(slot).mayPickup(player);
        ops.add(String.format("    {OP_MAY_PICKUP, %d, 0, {0, 0, \"\"}, NULL, %d},", slot, r ? 1 : 0));
    }

    static void take(final int slot, final int amount) {
        ItemStack r = menu.getSlot(slot).safeTake(amount, Integer.MAX_VALUE, player);
        ops.add(String.format("    {OP_TAKE, %d, %d, %s, NULL, 0},", slot, amount, st(r)));
    }

    /* prints the case: its operations, the non-empty slots, the data slots, the rename payloads */
    static void end() {
        String n = "C_" + caseName.toUpperCase();
        out.printf("/* %s */%n", caseName);
        out.printf("static const TOp %s_OPS[] = {%n", n);
        for (String o : ops) out.println(o);
        out.println("};");
        out.printf("static const TSlot %s_SLOTS[] = {%n", n);
        int filled = 0;
        for (int i = 0; i < menu.slots.size(); i++) {
            ItemStack item = menu.getSlot(i).getItem();
            if (item.isEmpty()) continue;
            out.printf("    {%d, %s},%n", i, st(item));
            filled++;
        }
        if (filled == 0) out.println("    {-1, {0, 0, \"\"}},");
        out.println("};");
        List<DataSlot> slots = dataSlots(menu);
        out.printf("static const int32_t %s_DATA[] = {", n);
        if (slots.isEmpty()) {
            out.print("0");
        }
        for (int i = 0; i < slots.size(); i++) {
            out.print((i == 0 ? "" : ", ") + slots.get(i).get());
        }
        out.println("};");
        out.printf("static const char *const %s_RENAMES[] = {", n);
        for (String r : renames) out.print("\"" + r + "\", ");
        out.println("NULL};");
        String extra = "NULL, 0, 0, 0";
        if (menu instanceof MerchantMenu mm) {
            out.printf("static const int32_t %s_USES[] = {", n);
            MerchantOffers offers = mm.getOffers();
            for (int i = 0; i < offers.size(); i++) out.print((i == 0 ? "" : ", ") + offers.get(i).getUses());
            out.println("};");
            extra = String.format("%s_USES, %d, %d, %d", n, offers.size(), mm.getTraderXp(), mm.getFutureTraderXp());
        }
        caseTable.append(String.format("    {\"%s\", %s_OPS, sizeof(%s_OPS) / sizeof(TOp), %d, %s_SLOTS, %d, %s_DATA, %d, %s_RENAMES, %s},%n",
            caseName, n, n, menu.slots.size(), n, filled, n, slots.size(), n, extra));
    }

    @SuppressWarnings("unchecked")
    static List<DataSlot> dataSlots(final AbstractContainerMenu m) {
        try {
            Field f = AbstractContainerMenu.class.getDeclaredField("dataSlots");
            f.setAccessible(true);
            return (List<DataSlot>)f.get(m);
        } catch (ReflectiveOperationException e) {
            throw new IllegalStateException(e);
        }
    }

    /* ---------------------------------------------------------------- anvil */

    /* stands in for AnvilScreen.slotChanged: a new item in slot 0 puts its
     * hover name in the name box, whose responder is onNameChanged */
    static void anvilScreen(final AnvilMenu m) {
        m.addSlotListener(new ContainerListener() {
            @Override
            public void slotChanged(final AbstractContainerMenu container, final int slotIndex, final ItemStack itemStack) {
                if (slotIndex == 0) {
                    typedName(m, itemStack.isEmpty() ? "" : itemStack.getHoverName().getString());
                }
            }

            @Override
            public void dataChanged(final AbstractContainerMenu container, final int id, final int value) {
            }
        });
    }

    /* stands in for AnvilScreen.onNameChanged: nothing without an input item;
     * text equal to the item's own name (no custom_name) goes to the menu as
     * the empty name, and rename_item is sent (kept in renames) only when
     * AnvilMenu.setItemName accepts it */
    static void typedName(final AnvilMenu m, final String text) {
        ItemStack input = m.getSlot(0).getItem();
        if (input.isEmpty()) {
            return;
        }
        boolean ownName = !input.has(DataComponents.CUSTOM_NAME) && text.equals(input.getHoverName().getString());
        String name = ownName ? "" : text;
        if (m.setItemName(name)) {
            renames.add(packetHex(ServerboundRenameItemPacket.STREAM_CODEC, new ServerboundRenameItemPacket(name)));
        }
    }

    static void screenName(final String name) {
        int before = renames.size();
        typedName((AnvilMenu)menu, name);
        ops.add(String.format("    {OP_SCREEN_NAME, 0, 0, {0, 0, \"\"}, %s, %d},", cstr(name), renames.size() - before));
    }

    static void itemName(final String name) {
        boolean changed = ((AnvilMenu)menu).setItemName(name);
        ops.add(String.format("    {OP_NAME, 0, 0, {0, 0, \"\"}, %s, %d},", cstr(name), changed ? 1 : 0));
    }

    static AnvilMenu anvil(final String name) {
        AnvilMenu m = new AnvilMenu(1, player.getInventory());
        begin(name, m, 8);
        anvilScreen(m);
        return m;
    }

    static void anvilCases() {
        anvil("anvil_layout");
        mayPlace(0, stack(Items.STONE, 1));
        mayPlace(2, stack(Items.STONE, 1));
        mayPickup(2);
        end();

        anvil("anvil_repair_material");
        set(0, enchanted(Items.DIAMOND_SWORD, 1200));
        set(1, stack(Items.DIAMOND, 5));
        mayPickup(2);
        end();

        anvil("anvil_repair_take");
        set(0, enchanted(Items.DIAMOND_SWORD, 1200));
        set(1, stack(Items.DIAMOND, 5));
        take(2, 1);
        end();

        anvil("anvil_book_merge");
        set(0, enchanted(Items.DIAMOND_SWORD, 0, Enchantments.SHARPNESS, 3));
        set(1, enchanted(Items.ENCHANTED_BOOK, 0, Enchantments.SHARPNESS, 3, Enchantments.UNBREAKING, 2));
        end();

        anvil("anvil_incompatible");
        set(0, enchanted(Items.DIAMOND_SWORD, 0, Enchantments.SHARPNESS, 2));
        set(1, enchanted(Items.ENCHANTED_BOOK, 0, Enchantments.SMITE, 3));
        end();

        anvil("anvil_incompatible_creative");
        creative(true);
        set(0, enchanted(Items.DIAMOND_SWORD, 0, Enchantments.SHARPNESS, 2));
        set(1, enchanted(Items.ENCHANTED_BOOK, 0, Enchantments.SMITE, 3));
        end();

        anvil("anvil_unsupported_book");
        set(0, stack(Items.DIAMOND_PICKAXE, 1));
        set(1, enchanted(Items.ENCHANTED_BOOK, 0, Enchantments.SHARPNESS, 1));
        end();

        anvil("anvil_two_swords");
        set(0, enchanted(Items.DIAMOND_SWORD, 1500, Enchantments.SHARPNESS, 1));
        ItemStack other = enchanted(Items.DIAMOND_SWORD, 1000, Enchantments.SHARPNESS, 1, Enchantments.MENDING, 1);
        other.set(DataComponents.REPAIR_COST, 3);
        set(1, other);
        end();

        anvil("anvil_rename");
        set(0, enchanted(Items.IRON_SWORD, 10));
        screenName("Excalibur");
        mayPickup(2);
        take(2, 1);
        end();

        anvil("anvil_rename_then_remove_name");
        ItemStack named = stack(Items.STICK, 1);
        named.set(DataComponents.CUSTOM_NAME, Component.literal("Wand"));
        named.set(DataComponents.REPAIR_COST, 1);
        set(0, named);
        screenName("");
        screenName("  ");
        screenName("Wand");
        end();

        anvil("anvil_name_validation");
        set(0, stack(Items.STICK, 2));
        itemName("a§b\u0007c");
        itemName("x".repeat(51));
        itemName("épée 🗡");
        itemName("épée 🗡");
        end();

        anvil("anvil_name_surrogates");
        set(0, stack(Items.STICK, 1));
        screenName("a\uD800b");
        screenName("\uDC00x");
        screenName("z\uD83D");
        screenName("ok🗡");
        screenName("\uD83D\uD83Dq");
        end();

        anvil("anvil_too_expensive");
        ItemStack costly = enchanted(Items.DIAMOND_SWORD, 0, Enchantments.SHARPNESS, 4);
        costly.set(DataComponents.REPAIR_COST, 39);
        set(0, costly);
        set(1, enchanted(Items.ENCHANTED_BOOK, 0, Enchantments.SHARPNESS, 4));
        mayPickup(2);
        end();

        anvil("anvil_too_expensive_rename");
        ItemStack costly2 = stack(Items.IRON_SWORD, 1);
        costly2.set(DataComponents.REPAIR_COST, 63);
        set(0, costly2);
        screenName("Old");
        mayPickup(2);
        end();

        anvil("anvil_quick_moves");
        set(3, stack(Items.DIAMOND_SWORD, 1));
        set(30, stack(Items.DIAMOND, 3));
        quick(3);
        quick(30);
        quick(0);
        set(4, stack(Items.STONE, 10));
        quick(4);
        quick(31);
        end();

        anvil("anvil_quick_result");
        set(0, enchanted(Items.IRON_SWORD, 200));
        set(1, stack(Items.IRON_INGOT, 4));
        quick(2);
        end();

        anvil("anvil_damaged_no_repair_needed");
        set(0, stack(Items.IRON_SWORD, 1));
        set(1, stack(Items.IRON_INGOT, 1));
        end();
    }

    /* ---------------------------------------------------------------- grindstone */

    static void grindstoneCases() {
        begin("grindstone_disenchant", new GrindstoneMenu(1, player.getInventory()), 15);
        mayPlace(0, stack(Items.STONE, 1));
        mayPlace(0, stack(Items.DIAMOND_SWORD, 1));
        mayPlace(1, enchanted(Items.ENCHANTED_BOOK, 0, Enchantments.SHARPNESS, 1));
        mayPlace(2, stack(Items.DIAMOND_SWORD, 1));
        set(0, enchanted(Items.DIAMOND_SWORD, 30, Enchantments.SHARPNESS, 3, Enchantments.VANISHING_CURSE, 1));
        take(2, 1);
        end();

        begin("grindstone_book", new GrindstoneMenu(1, player.getInventory()), 15);
        set(1, enchanted(Items.ENCHANTED_BOOK, 0, Enchantments.SHARPNESS, 3));
        end();

        begin("grindstone_book_curse", new GrindstoneMenu(1, player.getInventory()), 15);
        set(0, enchanted(Items.ENCHANTED_BOOK, 0, Enchantments.SHARPNESS, 3, Enchantments.VANISHING_CURSE, 1));
        end();

        begin("grindstone_merge", new GrindstoneMenu(1, player.getInventory()), 15);
        set(0, enchanted(Items.DIAMOND_SWORD, 1000, Enchantments.SHARPNESS, 2));
        set(1, enchanted(Items.DIAMOND_SWORD, 800, Enchantments.VANISHING_CURSE, 1, Enchantments.UNBREAKING, 3));
        end();

        begin("grindstone_mismatch", new GrindstoneMenu(1, player.getInventory()), 15);
        set(0, enchanted(Items.DIAMOND_SWORD, 10));
        set(1, enchanted(Items.IRON_SWORD, 10));
        end();

        begin("grindstone_plain_damaged", new GrindstoneMenu(1, player.getInventory()), 15);
        set(0, enchanted(Items.DIAMOND_SWORD, 10));
        end();

        begin("grindstone_books_pair", new GrindstoneMenu(1, player.getInventory()), 15);
        set(0, enchanted(Items.ENCHANTED_BOOK, 0, Enchantments.SHARPNESS, 3));
        set(1, enchanted(Items.ENCHANTED_BOOK, 0, Enchantments.SHARPNESS, 3));
        end();

        begin("grindstone_quick", new GrindstoneMenu(1, player.getInventory()), 15);
        set(3, enchanted(Items.DIAMOND_SWORD, 5, Enchantments.SHARPNESS, 1));
        set(4, enchanted(Items.IRON_SWORD, 5));
        set(5, stack(Items.STONE, 3));
        quick(3);
        quick(4);
        quick(5);
        quick(32);
        quick(2);
        end();
    }

    /* ---------------------------------------------------------------- enchantment */

    static void enchantmentCases() {
        begin("enchantment_layout", new EnchantmentMenu(1, player.getInventory()), 13);
        mayPlace(0, stack(Items.STONE, 5));
        mayPlace(1, stack(Items.STONE, 5));
        mayPlace(1, stack(Items.LAPIS_LAZULI, 5));
        set(0, stack(Items.DIAMOND_SWORD, 1));
        data(0, 5);
        data(1, 12);
        data(2, 30);
        data(3, 123456);
        data(4, 7);
        data(7, 2);
        set(0, stack(Items.STONE, 1));
        end();

        begin("enchantment_buttons", new EnchantmentMenu(1, player.getInventory()), 13);
        set(0, stack(Items.DIAMOND_SWORD, 1));
        data(0, 5);
        data(1, 0);
        data(2, 30);
        enchButton(0);
        set(1, stack(Items.LAPIS_LAZULI, 2));
        enchButton(0);
        enchButton(1);
        enchButton(2);
        enchButton(3);
        enchButton(-1);
        creative(true);
        enchButton(2);
        end();

        begin("enchantment_quick", new EnchantmentMenu(1, player.getInventory()), 13);
        set(2, stack(Items.LAPIS_LAZULI, 70));
        set(3, stack(Items.BOOK, 3));
        set(4, stack(Items.DIAMOND_SWORD, 1));
        quick(2);
        quick(3);
        quick(4);
        quick(1);
        quick(0);
        end();
    }

    /* EnchantmentScreen: a click on a row sends its index when clickMenuButton accepts it */
    static void enchButton(final int b) {
        button(b, menu.clickMenuButton(player, b));
    }

    /* ---------------------------------------------------------------- loom */

    static ItemStack banner(final Item item, final int layers) {
        ItemStack s = new ItemStack(item);
        if (layers > 0) {
            BannerPatternLayers.Builder b = new BannerPatternLayers.Builder();
            Holder<BannerPattern> stripe = reg.lookupOrThrow(Registries.BANNER_PATTERN).getOrThrow(BannerPatterns.STRIPE_BOTTOM);
            for (int i = 0; i < layers; i++) b.add(stripe, DyeColor.BLUE);
            s.set(DataComponents.BANNER_PATTERNS, b.build());
        }
        return s;
    }

    /* stands in for LoomScreen.mouseClicked: the pattern buttons are only
     * there while the screen shows patterns (a banner with fewer than six
     * layers, a dye, something selectable); a shown button is sent when
     * clickMenuButton accepts it */
    static void loomButton(final int b) {
        LoomMenu m = (LoomMenu)menu;
        ItemStack banner = m.getBannerSlot().getItem();
        int layers = banner.getOrDefault(DataComponents.BANNER_PATTERNS, BannerPatternLayers.EMPTY).layers().size();
        boolean shown = !banner.isEmpty() && layers < 6 && !m.getDyeSlot().getItem().isEmpty() && !m.getSelectablePatterns().isEmpty();
        button(b, shown && m.clickMenuButton(player, b));
    }

    static void loomCases() {
        begin("loom_layout", new LoomMenu(1, player.getInventory()), 18);
        mayPlace(0, stack(Items.BANNER.pick(DyeColor.WHITE), 1));
        mayPlace(0, stack(Items.DYE.pick(DyeColor.RED), 1));
        mayPlace(1, stack(Items.DYE.pick(DyeColor.RED), 1));
        mayPlace(1, stack(Items.BANNER.pick(DyeColor.WHITE), 1));
        mayPlace(2, stack(Items.GLOBE_BANNER_PATTERN, 1));
        mayPlace(2, stack(Items.PAPER, 1));
        mayPlace(3, stack(Items.BANNER.pick(DyeColor.WHITE), 1));
        end();

        begin("loom_no_item_patterns", new LoomMenu(1, player.getInventory()), 18);
        set(0, stack(Items.BANNER.pick(DyeColor.WHITE), 2));
        set(1, stack(Items.DYE.pick(DyeColor.RED), 3));
        loomButton(3);
        loomButton(3);
        loomButton(1000);
        take(3, 1);
        end();

        begin("loom_pattern_item", new LoomMenu(1, player.getInventory()), 18);
        set(0, banner(Items.BANNER.pick(DyeColor.RED), 2));
        set(1, stack(Items.DYE.pick(DyeColor.BLUE), 1));
        set(2, stack(Items.GLOBE_BANNER_PATTERN, 1));
        loomButton(0);
        loomButton(1);
        take(3, 1);
        end();

        begin("loom_reselect", new LoomMenu(1, player.getInventory()), 18);
        set(0, stack(Items.BANNER.pick(DyeColor.WHITE), 1));
        set(1, stack(Items.DYE.pick(DyeColor.RED), 1));
        loomButton(5);
        set(2, stack(Items.FLOWER_BANNER_PATTERN, 1));
        set(2, ItemStack.EMPTY);
        end();

        begin("loom_max_layers", new LoomMenu(1, player.getInventory()), 18);
        set(0, banner(Items.BANNER.pick(DyeColor.WHITE), 6));
        set(1, stack(Items.DYE.pick(DyeColor.RED), 1));
        set(2, stack(Items.GLOBE_BANNER_PATTERN, 1));
        loomButton(0);
        end();

        begin("loom_quick", new LoomMenu(1, player.getInventory()), 18);
        set(4, stack(Items.BANNER.pick(DyeColor.WHITE), 3));
        set(5, stack(Items.DYE.pick(DyeColor.RED), 10));
        set(6, stack(Items.FLOWER_BANNER_PATTERN, 1));
        set(7, stack(Items.STONE, 4));
        quick(4);
        quick(5);
        quick(6);
        quick(7);
        loomButton(2);
        quick(3);
        quick(0);
        end();
    }

    /* ---------------------------------------------------------------- merchant */

    static MerchantOffers offers() {
        MerchantOffers o = new MerchantOffers();
        o.add(new MerchantOffer(new ItemCost(Items.WHEAT, 20), Optional.empty(), stack(Items.EMERALD, 1), 0, 16, 2, 0.05F, 0));
        MerchantOffer book = new MerchantOffer(new ItemCost(Items.EMERALD, 3), Optional.of(new ItemCost(Items.BOOK, 1)),
            enchanted(Items.ENCHANTED_BOOK, 0, Enchantments.SHARPNESS, 1), 0, 12, 5, 0.2F, 10);
        book.setSpecialPriceDiff(-1);
        o.add(book);
        o.add(new MerchantOffer(new ItemCost(Items.EMERALD, 5), Optional.empty(), stack(Items.IRON_SWORD, 1), 3, 3, 1, 0.05F, 0));
        o.add(new MerchantOffer(new ItemCost(Items.WHEAT, 20), Optional.empty(), stack(Items.BREAD, 6), 0, 16, 2, 0.05F, 0));
        ItemCost wand = new ItemCost(Items.STICK, 1).withComponents(b -> b.expect(DataComponents.CUSTOM_NAME, Component.literal("Wand")));
        o.add(new MerchantOffer(wand, Optional.empty(), stack(Items.DIAMOND, 2), 0, 4, 10, 0.05F, 0));
        o.add(new MerchantOffer(new ItemCost(Items.EMERALD, 60), Optional.empty(), stack(Items.ELYTRA, 1), 0, 2, 30, 0.5F, 7));
        return o;
    }

    static void printOffers(final MerchantOffers o) {
        out.println("static const TOffer OFFERS[] = {");
        for (MerchantOffer f : o) {
            ItemCost a = f.getItemCostA();
            String b = f.getItemCostB().map(c -> String.format("{%d, %d, \"%s\"}", itemId(c.item().value()), c.count(),
                predHex(c))).orElse("{0, 0, \"\"}");
            out.printf("    {{%d, %d, \"%s\"}, %s, %s, %s, %d, %d, %d, %d, %d, %sF},%n", itemId(a.item().value()), a.count(), predHex(a), b,
                st(f.getResult()), f.isOutOfStock() ? "true" : "false", f.getUses(), f.getMaxUses(), f.getXp(), f.getSpecialPriceDiff(),
                f.getDemand(), Float.toString(f.getPriceMultiplier()));
        }
        out.println("};");
        out.println("/* MerchantOffer.getCostA counts (getModifiedCostCount) */");
        out.print("static const int32_t OFFER_COST_A[] = {");
        for (int i = 0; i < o.size(); i++) out.print((i == 0 ? "" : ", ") + o.get(i).getCostA().getCount());
        out.println("};");
    }

    /* the components an ItemCost expects, as patch bytes ("" for none) */
    static String predHex(final ItemCost c) {
        String p = patchHex(c.components().asPatch());
        return p.equals("0000") ? "" : p;
    }

    static MerchantMenu merchant(final String name) {
        MerchantMenu m = new MerchantMenu(1, player.getInventory());
        m.setOffers(offers());
        m.setXp(100);
        begin(name, m, 19);
        return m;
    }

    /* stands in for MerchantScreen.postButtonClick: select the offer, move the
     * payment in, send select_trade */
    static void trade(final int index) {
        MerchantMenu m = (MerchantMenu)menu;
        m.setSelectionHint(index);
        m.tryMoveItems(index);
        String packet = packetHex(ServerboundSelectTradePacket.STREAM_CODEC, new ServerboundSelectTradePacket(index));
        ops.add(String.format("    {OP_TRADE, %d, 0, {0, 0, \"\"}, \"%s\", 0},", index, packet));
    }

    static void merchantCases() {
        printOffers(offers());
        merchant("merchant_scan");
        mayPlace(0, stack(Items.STONE, 1));
        mayPlace(2, stack(Items.STONE, 1));
        mayPickup(2);
        set(0, stack(Items.WHEAT, 32));
        mayPickup(2);
        end();

        merchant("merchant_hint");
        trade(3);
        set(0, stack(Items.WHEAT, 32));
        trade(0);
        end();

        merchant("merchant_hint_zero_scans");
        set(3, stack(Items.WHEAT, 64));
        trade(3);
        trade(0);
        end();

        merchant("merchant_try_move");
        set(0, stack(Items.WHEAT, 5));
        set(3, stack(Items.EMERALD, 5));
        set(4, stack(Items.EMERALD, 64));
        set(30, stack(Items.BOOK, 2));
        set(31, stack(Items.WHEAT, 60));
        trade(1);
        take(2, 1);
        end();

        merchant("merchant_swapped_payments");
        set(0, stack(Items.BOOK, 1));
        set(1, stack(Items.EMERALD, 10));
        mayPickup(2);
        take(2, 1);
        end();

        merchant("merchant_out_of_stock");
        set(0, stack(Items.EMERALD, 10));
        trade(2);
        mayPickup(2);
        end();

        merchant("merchant_predicate");
        set(0, stack(Items.STICK, 1));
        ItemStack wand = stack(Items.STICK, 1);
        wand.set(DataComponents.CUSTOM_NAME, Component.literal("Wand"));
        set(1, wand);
        set(0, ItemStack.EMPTY);
        take(2, 1);
        end();

        merchant("merchant_quick");
        set(0, stack(Items.WHEAT, 64));
        set(5, stack(Items.WHEAT, 10));
        quick(2);
        quick(0);
        quick(5);
        quick(33);
        end();

        merchant("merchant_demand_price");
        trade(5);
        set(0, stack(Items.EMERALD, 64));
        mayPickup(2);
        end();
    }

    /* ---------------------------------------------------------------- stonecutter */

    /* stands in for StonecutterScreen.mouseClicked: with an input item, the
     * grid shows at least twelve cells (whole rows of four); a click on a cell
     * is sent when clickMenuButton accepts it */
    static void stoneButton(final int b) {
        StonecutterMenu m = (StonecutterMenu)menu;
        int rows = (m.getNumberOfVisibleRecipes() + 3) / 4;
        int cells = Math.max(12, rows * 4);
        button(b, m.hasInputItem() && b >= 0 && b < cells && m.clickMenuButton(player, b));
    }

    static void stonecutterCases() {
        begin("stonecutter_select", new StonecutterMenu(1, player.getInventory()), 24);
        mayPlace(0, stack(Items.DIRT, 1));
        mayPlace(1, stack(Items.STONE, 1));
        stoneButton(0);
        set(0, stack(Items.STONE, 10));
        stoneButton(1);
        stoneButton(1);
        stoneButton(2);
        stoneButton(11);
        stoneButton(12);
        set(0, stack(Items.STONE, 3));
        set(0, stack(Items.ANDESITE, 3));
        set(0, stack(Items.OAK_PLANKS, 3));
        set(0, ItemStack.EMPTY);
        stoneButton(0);
        end();

        begin("stonecutter_quick", new StonecutterMenu(1, player.getInventory()), 24);
        set(2, stack(Items.COBBLESTONE, 64));
        set(3, stack(Items.DIRT, 5));
        set(30, stack(Items.OAK_PLANKS, 5));
        quick(2);
        quick(3);
        quick(30);
        quick(0);
        set(1, stack(Items.STONE, 2));
        set(0, stack(Items.COBBLESTONE, 2));
        set(1, stack(Items.COBBLESTONE, 2));
        quick(1);
        end();

        begin("stonecutter_take", new StonecutterMenu(1, player.getInventory()), 24);
        set(0, stack(Items.STONE, 2));
        stoneButton(1);
        set(1, stack(Items.STONE, 1));
        take(1, 1);
        set(1, stack(Items.STONE, 1));
        take(1, 1);
        end();
    }

    /* ---------------------------------------------------------------- smithing */

    static void smithingCases() {
        begin("smithing_slots", new SmithingMenu(1, player.getInventory()), 21);
        mayPlace(0, stack(Items.NETHERITE_UPGRADE_SMITHING_TEMPLATE, 1));
        mayPlace(0, stack(Items.DIAMOND_SWORD, 1));
        mayPlace(1, stack(Items.DIAMOND_SWORD, 1));
        mayPlace(1, stack(Items.IRON_SWORD, 1));
        mayPlace(2, stack(Items.NETHERITE_INGOT, 1));
        mayPlace(3, stack(Items.NETHERITE_INGOT, 1));
        mayPickup(3);
        set(4, stack(Items.NETHERITE_UPGRADE_SMITHING_TEMPLATE, 2));
        set(5, stack(Items.DIAMOND_SWORD, 1));
        set(6, stack(Items.NETHERITE_INGOT, 3));
        set(7, stack(Items.STONE, 3));
        set(31, stack(Items.IRON_SWORD, 1));
        quick(4);
        quick(4);
        quick(5);
        quick(6);
        quick(7);
        quick(31);
        quick(0);
        end();

        begin("smithing_take", new SmithingMenu(1, player.getInventory()), 21);
        set(0, stack(Items.NETHERITE_UPGRADE_SMITHING_TEMPLATE, 2));
        set(1, stack(Items.DIAMOND_SWORD, 1));
        set(2, stack(Items.NETHERITE_INGOT, 3));
        set(3, stack(Items.NETHERITE_SWORD, 1));
        take(3, 1);
        set(3, stack(Items.NETHERITE_SWORD, 1));
        quick(3);
        end();
    }

    /* ---------------------------------------------------------------- cartography */

    static ItemStack map(final int id, final boolean scale) {
        ItemStack s = new ItemStack(Items.FILLED_MAP);
        s.set(DataComponents.MAP_ID, new MapId(id));
        if (scale) s.set(DataComponents.MAP_POST_PROCESSING, MapPostProcessing.SCALE);
        return s;
    }

    static void cartographyCases() {
        begin("cartography_slots", new CartographyTableMenu(1, player.getInventory()), 23);
        mayPlace(0, map(3, false));
        mayPlace(0, stack(Items.MAP, 1));
        mayPlace(1, stack(Items.PAPER, 1));
        mayPlace(1, stack(Items.GLASS_PANE, 1));
        mayPlace(1, stack(Items.MAP, 1));
        mayPlace(1, stack(Items.STONE, 1));
        mayPlace(2, stack(Items.PAPER, 1));
        set(2, map(3, true));
        set(0, map(3, false));
        set(1, stack(Items.PAPER, 2));
        set(1, ItemStack.EMPTY);
        end();

        begin("cartography_take", new CartographyTableMenu(1, player.getInventory()), 23);
        set(0, map(3, false));
        set(1, stack(Items.PAPER, 2));
        set(2, map(3, true));
        take(2, 1);
        set(2, map(3, true));
        quick(2);
        end();

        begin("cartography_quick", new CartographyTableMenu(1, player.getInventory()), 23);
        set(3, map(4, false));
        set(4, stack(Items.GLASS_PANE, 5));
        set(5, stack(Items.STONE, 5));
        set(31, stack(Items.STONE, 5));
        quick(3);
        quick(4);
        quick(5);
        quick(31);
        quick(0);
        end();
    }

    /* ---------------------------------------------------------------- lectern */

    /* stands in for LecternScreen: 1 and 2 (page keys) are always sent, 3
     * only with the take button (mayBuild), 100 + page when the page is not
     * already the menu's page */
    static void lecternButton(final int b) {
        LecternMenu m = (LecternMenu)menu;
        boolean sent;
        if (b == 1 || b == 2) sent = true;
        else if (b == 3) sent = player.mayBuild();
        else if (b >= 100) sent = b - 100 != m.getPage();
        else sent = false;
        button(b, sent);
    }

    static void lecternCases() {
        begin("lectern_buttons", new LecternMenu(1), 17);
        set(0, stack(Items.WRITTEN_BOOK, 1));
        data(0, 2);
        lecternButton(1);
        lecternButton(2);
        lecternButton(3);
        lecternButton(4);
        lecternButton(102);
        lecternButton(103);
        mayBuild(false);
        lecternButton(3);
        quick(0);
        end();
    }

    /* ---------------------------------------------------------------- registries */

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
