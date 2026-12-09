import it.unimi.dsi.fastutil.objects.Object2IntMap;
import it.unimi.dsi.fastutil.objects.Object2IntOpenHashMap;
import java.time.Instant;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Map;
import java.util.Optional;
import java.util.Set;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import net.minecraft.advancements.Advancement;
import net.minecraft.advancements.AdvancementHolder;
import net.minecraft.advancements.AdvancementProgress;
import net.minecraft.advancements.AdvancementRequirements;
import net.minecraft.advancements.AdvancementRewards;
import net.minecraft.advancements.AdvancementType;
import net.minecraft.advancements.CriterionProgress;
import net.minecraft.advancements.DisplayInfo;
import net.minecraft.core.ClientAsset;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.network.chat.Component;
import net.minecraft.network.protocol.game.ClientboundAwardStatsPacket;
import net.minecraft.network.protocol.game.ClientboundMapItemDataPacket;
import net.minecraft.network.protocol.game.ClientboundRecipeBookAddPacket;
import net.minecraft.network.protocol.game.ClientboundRecipeBookRemovePacket;
import net.minecraft.network.protocol.game.ClientboundRecipeBookSettingsPacket;
import net.minecraft.network.protocol.game.ClientboundSelectAdvancementsTabPacket;
import net.minecraft.network.protocol.game.ClientboundUpdateAdvancementsPacket;
import net.minecraft.resources.Identifier;
import net.minecraft.stats.RecipeBookSettings;
import net.minecraft.stats.Stat;
import net.minecraft.stats.Stats;
import net.minecraft.world.entity.EntityType;
import net.minecraft.world.inventory.RecipeBookType;
import net.minecraft.world.item.Items;
import net.minecraft.world.item.ItemStackTemplate;
import net.minecraft.world.item.crafting.RecipeHolder;
import net.minecraft.world.item.crafting.display.RecipeDisplayEntry;
import net.minecraft.world.item.crafting.display.RecipeDisplayId;
import net.minecraft.world.level.block.Blocks;
import net.minecraft.world.level.saveddata.maps.MapDecoration;
import net.minecraft.world.level.saveddata.maps.MapDecorationTypes;
import net.minecraft.world.level.saveddata.maps.MapId;
import net.minecraft.world.level.saveddata.maps.MapItemSavedData;

/** advancement, recipe book, stats and map scenarios */
final class Scenarios2 {
    private Scenarios2() {
    }

    // ---------------------------------------------------------- advancements

    static AdvancementHolder adv(final String id, final String parent, final DisplayInfo display, final List<List<String>> reqs) {
        return new AdvancementHolder(Identifier.parse(id), new Advancement(Optional.ofNullable(parent).map(Identifier::parse), Optional.ofNullable(display),
            AdvancementRewards.EMPTY, Map.of(), new AdvancementRequirements(reqs), false));
    }

    static DisplayInfo display(final net.minecraft.world.item.Item icon, final String title, final String desc, final String background, final AdvancementType t,
                               final boolean toast, final boolean hidden) {
        return new DisplayInfo(new ItemStackTemplate(icon), StateOracle.lit(title), StateOracle.lit(desc),
            Optional.ofNullable(background).map(b -> new ClientAsset.ResourceTexture(Identifier.parse(b))), t, toast, false, hidden);
    }

    static AdvancementProgress progress(final AdvancementRequirements reqs, final String... obtained) {
        AdvancementProgress p = new AdvancementProgress();
        p.update(reqs);
        long t = 1700000000L;
        for (String name : obtained) {
            CriterionProgress c = p.getCriterion(name);
            StateOracle.set(c, CriterionProgress.class, "obtained", Instant.ofEpochSecond(t++));
        }
        return p;
    }

    static ClientboundUpdateAdvancementsPacket.PositionedAdvancement at(final AdvancementHolder h, final float x, final float y) {
        return new ClientboundUpdateAdvancementsPacket.PositionedAdvancement(h, x, y);
    }

    static void advancements(final StateOracle.S s) {
        s.time(9000);
        AdvancementHolder root = adv("minecraft:story/root", null,
            display(Items.GRASS_BLOCK, "Minecraft", "The heart and story of the game", "minecraft:gui/advancements/backgrounds/stone", AdvancementType.TASK, false, false),
            List.of(List.of("crafting_table")));
        AdvancementHolder stone = adv("minecraft:story/mine_stone", "minecraft:story/root",
            display(Items.WOODEN_PICKAXE, "Stone Age", "Mine stone with your new pickaxe", null, AdvancementType.TASK, true, false),
            List.of(List.of("get_stone"), List.of("get_cobble")));
        AdvancementHolder dia = adv("minecraft:story/mine_diamond", "minecraft:story/mine_stone",
            display(Items.DIAMOND, "Diamonds!", "Acquire diamonds", null, AdvancementType.GOAL, true, false), List.of(List.of("diamond", "diamond_block")));
        AdvancementHolder secret = adv("minecraft:story/secret", "minecraft:story/mine_diamond",
            display(Items.NETHERITE_INGOT, "Secret \"quoted\"", "Hidden challenge", null, AdvancementType.CHALLENGE, false, true), List.of(List.of("x")));
        AdvancementHolder nether = adv("minecraft:nether/root", null,
            display(Items.NETHERRACK, "Nether", "Bring summer clothes", "minecraft:gui/advancements/backgrounds/nether", AdvancementType.TASK, false, false),
            List.of(List.of("entered_nether")));
        AdvancementHolder plain = adv("minecraft:recipes/misc", null, null, List.of(List.of("has_it")));
        s.comment("reset + add a tree: roots with background, children, a hidden challenge, a display-less advancement");
        Map<Identifier, AdvancementProgress> prog = new HashMap<>();
        prog.put(root.id(), progress(root.value().requirements(), "crafting_table"));
        prog.put(stone.id(), progress(stone.value().requirements(), "get_cobble"));
        prog.put(dia.id(), progress(dia.value().requirements()));
        s.recv(new ClientboundUpdateAdvancementsPacket(true,
            List.of(at(root, 0, 0), at(stone, 1, 0), at(dia, 2, 0.5F), at(secret, 3, -1.25F), at(nether, 0, 0), at(plain, 0, 0)),
            Set.of(), prog, false));
        s.dump("advancements");
        s.comment("update: progress only (showAdvancements), a second criterion completes mine_stone, progress for an unknown advancement is ignored");
        Map<Identifier, AdvancementProgress> prog2 = new HashMap<>();
        prog2.put(stone.id(), progress(stone.value().requirements(), "get_cobble", "get_stone"));
        prog2.put(dia.id(), progress(dia.value().requirements(), "diamond_block"));
        prog2.put(Identifier.parse("minecraft:unknown/thing"), progress(new AdvancementRequirements(List.of(List.of("a"))), "a"));
        s.recv(new ClientboundUpdateAdvancementsPacket(false, List.of(), Set.of(), prog2, true));
        s.dump("advancements");
        s.comment("add a late child and move a node; removing a parent removes its children");
        AdvancementHolder late = adv("minecraft:story/late", "minecraft:story/mine_stone",
            display(Items.EMERALD, "Late", "Added later", null, AdvancementType.TASK, true, false), List.of(List.of("z1"), List.of("z2"), List.of("z3")));
        s.recv(new ClientboundUpdateAdvancementsPacket(false, List.of(at(late, 1.5F, 2), at(stone, 1, 1)), Set.of(), Map.of(), false));
        s.dump("advancements");
        s.recv(new ClientboundUpdateAdvancementsPacket(false, List.of(), new LinkedHashSet<>(List.of(dia.id(), Identifier.parse("minecraft:never/seen"))), Map.of(), false));
        s.dump("advancements");
        s.comment("select tab (known, unknown, none), and the client telling the server it opened a tab");
        s.recv(new ClientboundSelectAdvancementsTabPacket(Identifier.parse("minecraft:story/root")));
        s.dump("advancements");
        s.recv(new ClientboundSelectAdvancementsTabPacket(Identifier.parse("minecraft:nope/nope")));
        s.dump("advancements");
        s.recv(new ClientboundSelectAdvancementsTabPacket(Identifier.parse("minecraft:nether/root")));
        s.openTab("minecraft:nether/root");
        s.openTab(null);
        s.recv(new ClientboundSelectAdvancementsTabPacket(null));
        s.comment("a reset clears everything");
        s.recv(new ClientboundUpdateAdvancementsPacket(true, List.of(at(plain, 0, 0)), Set.of(), Map.of(), false));
        s.dump("advancements");
    }

    // --------------------------------------------------------------- recipes

    static void recipes(final StateOracle.S s) {
        s.time(10000);
        var manager = StateOracle.env.resources.getRecipeManager();
        List<RecipeHolder<?>> holders = new ArrayList<>(manager.getRecipes());
        holders.sort(Comparator.comparing(h -> h.id().identifier().toString()));
        // first display of each distinct (display kind + slot display kinds) shape, in recipe id order
        Pattern kinds = Pattern.compile("[A-Z][A-Za-z]*(Display|Remainder|Composite)");
        Map<String, RecipeDisplayEntry> picked = new LinkedHashMap<>();
        for (RecipeHolder<?> h : holders) {
            manager.listDisplaysForRecipe(h.id(), e -> {
                Matcher m = kinds.matcher(e.display().toString());
                Set<String> set = new java.util.TreeSet<>();
                while (m.find()) {
                    set.add(m.group());
                }
                picked.putIfAbsent(set + "/cat" + BuiltInRegistries.RECIPE_BOOK_CATEGORY.getId(e.category()) + "/group" + e.group().isPresent(), e);
            });
        }
        List<RecipeDisplayEntry> entries = new ArrayList<>(picked.values());
        // synthetic displays for the slot display kinds the vanilla recipes never use (built with the real classes and codecs)
        net.minecraft.world.item.crafting.display.SlotDisplay planks = new net.minecraft.world.item.crafting.display.SlotDisplay.TagSlotDisplay(
            BuiltInRegistries.ITEM.getOrThrow(net.minecraft.tags.ItemTags.PLANKS));
        net.minecraft.world.item.crafting.display.SlotDisplay stick = new net.minecraft.world.item.crafting.display.SlotDisplay.ItemSlotDisplay(Items.STICK.builtInRegistryHolder());
        net.minecraft.world.item.crafting.display.SlotDisplay milk = new net.minecraft.world.item.crafting.display.SlotDisplay.ItemSlotDisplay(Items.MILK_BUCKET.builtInRegistryHolder());
        net.minecraft.world.item.crafting.display.SlotDisplay bucket = new net.minecraft.world.item.crafting.display.SlotDisplay.ItemSlotDisplay(Items.BUCKET.builtInRegistryHolder());
        net.minecraft.world.item.crafting.display.SlotDisplay cake = new net.minecraft.world.item.crafting.display.SlotDisplay.ItemStackSlotDisplay(new ItemStackTemplate(Items.CAKE, 1));
        net.minecraft.world.item.crafting.display.SlotDisplay table = new net.minecraft.world.item.crafting.display.SlotDisplay.ItemSlotDisplay(Items.CRAFTING_TABLE.builtInRegistryHolder());
        entries.add(new RecipeDisplayEntry(new RecipeDisplayId(5001), new net.minecraft.world.item.crafting.display.ShapelessCraftingRecipeDisplay(List.of(
            new net.minecraft.world.item.crafting.display.SlotDisplay.Composite(List.of(stick, planks)),
            new net.minecraft.world.item.crafting.display.SlotDisplay.WithRemainder(milk, bucket),
            net.minecraft.world.item.crafting.display.SlotDisplay.Empty.INSTANCE,
            net.minecraft.world.item.crafting.display.SlotDisplay.AnyFuel.INSTANCE), cake, table),
            java.util.OptionalInt.of(7), net.minecraft.world.item.crafting.RecipeBookCategories.CRAFTING_MISC, Optional.empty()));
        entries.add(new RecipeDisplayEntry(new RecipeDisplayId(5002), new net.minecraft.world.item.crafting.display.FurnaceRecipeDisplay(
            stick, net.minecraft.world.item.crafting.display.SlotDisplay.AnyFuel.INSTANCE, cake, table, 200, 0.7F),
            java.util.OptionalInt.empty(), net.minecraft.world.item.crafting.RecipeBookCategories.FURNACE_MISC, Optional.empty()));
        entries.add(new RecipeDisplayEntry(new RecipeDisplayId(5003), new net.minecraft.world.item.crafting.display.ShapedCraftingRecipeDisplay(2, 1, List.of(
            new net.minecraft.world.item.crafting.display.SlotDisplay.DyedSlotDemo(milk, bucket), net.minecraft.world.item.crafting.display.SlotDisplay.Empty.INSTANCE), cake, table),
            java.util.OptionalInt.empty(), net.minecraft.world.item.crafting.RecipeBookCategories.CRAFTING_EQUIPMENT, Optional.empty()));
        s.comment("the last three displays are synthetic (composite / with_remainder / empty / any_fuel / dyed demo slot displays)");
        s.comment("picked " + entries.size() + " real recipe displays covering distinct display / slot display / category shapes");
        for (Map.Entry<String, RecipeDisplayEntry> pe : picked.entrySet()) {
            s.comment("display " + pe.getValue().id().index() + " " + pe.getKey());
        }
        List<RecipeDisplayEntry> first = entries.subList(0, Math.min(6, entries.size()));
        List<ClientboundRecipeBookAddPacket.Entry> adds = new ArrayList<>();
        for (int i = 0; i < first.size(); i++) {
            adds.add(new ClientboundRecipeBookAddPacket.Entry(first.get(i), i % 3 == 0, i % 2 == 0));
        }
        s.recv(new ClientboundRecipeBookAddPacket(adds, false));
        s.dump("recipes");
        s.comment("re-adding known ids keeps one entry (new highlight flags), more entries, then remove two");
        List<ClientboundRecipeBookAddPacket.Entry> more = new ArrayList<>();
        more.add(new ClientboundRecipeBookAddPacket.Entry(first.get(1), false, true));
        for (int i = 6; i < entries.size(); i++) {
            more.add(new ClientboundRecipeBookAddPacket.Entry(entries.get(i), false, false));
        }
        s.recv(new ClientboundRecipeBookAddPacket(more, false));
        s.dump("recipes");
        s.recv(new ClientboundRecipeBookRemovePacket(List.of(first.get(0).id(), first.get(3).id(), new RecipeDisplayId(987654))));
        s.dump("recipes");
        s.comment("replace=true clears known recipes and highlights first");
        s.recv(new ClientboundRecipeBookAddPacket(List.of(new ClientboundRecipeBookAddPacket.Entry(first.get(2), true, true)), true));
        s.dump("recipes");
        s.comment("book settings from the server, then the client changing them");
        RecipeBookSettings settings = new RecipeBookSettings();
        settings.setOpen(RecipeBookType.CRAFTING, true);
        settings.setFiltering(RecipeBookType.FURNACE, true);
        settings.setOpen(RecipeBookType.SMOKER, true);
        settings.setFiltering(RecipeBookType.SMOKER, true);
        s.recv(new ClientboundRecipeBookSettingsPacket(settings));
        s.dump("recipes");
        s.recipeSettings(RecipeBookType.BLAST_FURNACE.ordinal(), true, false);
        s.recipeSettings(RecipeBookType.CRAFTING.ordinal(), false, true);
        s.recipeSeen(first.get(2).id().index());
        s.dump("recipes");
        s.comment("update_recipes: the real property sets and stonecutter entries of the vanilla data pack");
        s.recv(StateOracle.env.recipesPacket());
        s.dump("recipes");
    }

    // ----------------------------------------------------------------- stats

    static void stats(final StateOracle.S s) {
        s.time(11000);
        s.requestStats();
        Object2IntMap<Stat<?>> m = new Object2IntOpenHashMap<>();
        m.put(Stats.BLOCK_MINED.get(Blocks.STONE), 120);
        m.put(Stats.BLOCK_MINED.get(Blocks.OAK_LOG), 7);
        m.put(Stats.ITEM_CRAFTED.get(Items.STICK), 64);
        m.put(Stats.ITEM_USED.get(Items.DIAMOND_PICKAXE), 3);
        m.put(Stats.ITEM_BROKEN.get(Items.WOODEN_PICKAXE), 1);
        m.put(Stats.ITEM_PICKED_UP.get(Items.COBBLESTONE), 200);
        m.put(Stats.ITEM_DROPPED.get(Items.DIRT), 5);
        m.put(Stats.ENTITY_KILLED.get(net.minecraft.world.entity.EntityTypes.ZOMBIE), 9);
        m.put(Stats.ENTITY_KILLED_BY.get(net.minecraft.world.entity.EntityTypes.CREEPER), 2);
        m.put(Stats.CUSTOM.get(Stats.PLAY_TIME), 123456);
        m.put(Stats.CUSTOM.get(Stats.WALK_ONE_CM), 98765);
        m.put(Stats.CUSTOM.get(Stats.LEAVE_GAME), 4);
        s.recv(new ClientboundAwardStatsPacket(m));
        s.dump("stats");
        s.comment("a later packet overwrites values (set, not add), adds new ones, and can carry large values / zero");
        Object2IntMap<Stat<?>> m2 = new Object2IntOpenHashMap<>();
        m2.put(Stats.BLOCK_MINED.get(Blocks.STONE), 121);
        m2.put(Stats.CUSTOM.get(Stats.PLAY_TIME), 2147483647);
        m2.put(Stats.ITEM_CRAFTED.get(Items.STICK), 0);
        m2.put(Stats.ITEM_USED.get(Items.WATER_BUCKET), 11);
        s.recv(new ClientboundAwardStatsPacket(m2));
        s.dump("stats");
    }

    // ------------------------------------------------------------------ maps

    static byte[] patch(final int w, final int h, final int seed) {
        byte[] b = new byte[w * h];
        for (int i = 0; i < b.length; i++) {
            b[i] = (byte)((i * 7 + seed * 13 + (i >> 5)) & 0x7f);
        }
        return b;
    }

    static void maps(final StateOracle.S s) {
        s.time(12000);
        s.comment("full 128x128 patch with decorations, scale 2");
        List<MapDecoration> decos = List.of(
            new MapDecoration(MapDecorationTypes.PLAYER, (byte)10, (byte)-20, (byte)8, Optional.empty()),
            new MapDecoration(MapDecorationTypes.RED_X, (byte)-128, (byte)127, (byte)0, Optional.of(StateOracle.lit("Treasure"))),
            new MapDecoration(MapDecorationTypes.WHITE_BANNER, (byte)0, (byte)0, (byte)15, Optional.of(StateOracle.lit("Home").withStyle(net.minecraft.ChatFormatting.RED))));
        s.recv(new ClientboundMapItemDataPacket(new MapId(1), (byte)2, false, decos, new MapItemSavedData.MapPatch(0, 0, 128, 128, patch(128, 128, 1))));
        s.dump("maps");
        s.comment("partial patch inside the map, decorations unchanged when absent");
        s.recv(new ClientboundMapItemDataPacket(new MapId(1), (byte)2, false, (List<MapDecoration>)null, new MapItemSavedData.MapPatch(10, 20, 30, 5, patch(30, 5, 2))));
        s.dump("maps");
        s.comment("decorations only (an empty list clears them)");
        s.recv(new ClientboundMapItemDataPacket(new MapId(1), (byte)2, false, List.of(decos.get(2)), null));
        s.dump("maps");
        s.recv(new ClientboundMapItemDataPacket(new MapId(1), (byte)2, false, List.<MapDecoration>of(), null));
        s.dump("maps");
        s.comment("scale / locked quirk: later packets of an existing map do not change scale or locked");
        s.recv(new ClientboundMapItemDataPacket(new MapId(1), (byte)0, true, (List<MapDecoration>)null, new MapItemSavedData.MapPatch(0, 0, 1, 1, new byte[] {42})));
        s.dump("maps");
        s.comment("a patch on an unknown map creates it from this packet's scale and locked");
        s.recv(new ClientboundMapItemDataPacket(new MapId(7), (byte)4, true, (List<MapDecoration>)null, new MapItemSavedData.MapPatch(100, 100, 28, 28, patch(28, 28, 3))));
        s.dump("maps");
        s.comment("a decoration-only packet creates an empty map too; a bottom-right 1x1 patch");
        s.recv(new ClientboundMapItemDataPacket(new MapId(300), (byte)1, false, List.of(decos.get(0)), new MapItemSavedData.MapPatch(127, 127, 1, 1, new byte[] {-1})));
        s.dump("maps");
    }
}
