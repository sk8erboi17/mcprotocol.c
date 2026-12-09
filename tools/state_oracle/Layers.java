import it.unimi.dsi.fastutil.objects.Object2IntMap;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Optional;
import java.util.Set;
import java.util.TreeMap;
import net.minecraft.advancements.AdvancementHolder;
import net.minecraft.advancements.AdvancementNode;
import net.minecraft.advancements.AdvancementProgress;
import net.minecraft.advancements.AdvancementTree;
import net.minecraft.advancements.DisplayInfo;
import net.minecraft.client.ClientRecipeBook;
import net.minecraft.core.Holder;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.network.protocol.Packet;
import net.minecraft.network.protocol.game.ClientboundAwardStatsPacket;
import net.minecraft.network.protocol.game.ClientboundMapItemDataPacket;
import net.minecraft.network.protocol.game.ClientboundRecipeBookAddPacket;
import net.minecraft.network.protocol.game.ClientboundRecipeBookRemovePacket;
import net.minecraft.network.protocol.game.ClientboundRecipeBookSettingsPacket;
import net.minecraft.network.protocol.game.ClientboundSelectAdvancementsTabPacket;
import net.minecraft.network.protocol.game.ClientboundUpdateAdvancementsPacket;
import net.minecraft.network.protocol.game.ClientboundUpdateRecipesPacket;
import net.minecraft.resources.Identifier;
import net.minecraft.resources.ResourceKey;
import net.minecraft.stats.Stat;
import net.minecraft.stats.StatsCounter;
import net.minecraft.world.inventory.RecipeBookType;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.crafting.RecipePropertySet;
import net.minecraft.world.item.crafting.SelectableRecipe;
import net.minecraft.world.item.crafting.StonecutterRecipe;
import net.minecraft.world.item.crafting.display.RecipeDisplayEntry;
import net.minecraft.world.item.crafting.display.RecipeDisplayId;
import net.minecraft.world.level.Level;
import net.minecraft.world.level.saveddata.maps.MapDecoration;
import net.minecraft.world.level.saveddata.maps.MapId;
import net.minecraft.world.level.saveddata.maps.MapItemSavedData;

/**
 * advancements, recipe book, stats and maps: the handlers of ClientPacketListener
 * run on the real Mojang objects (ClientAdvancements itself needs a Minecraft
 * instance, so its update() is repeated on the same AdvancementTree and
 * AdvancementProgress in the same order).
 */
final class Layers {
    final StateOracle.Client client;
    // advancements
    final AdvancementTree tree = new AdvancementTree();
    final Map<AdvancementHolder, AdvancementProgress> progress = new HashMap<>();
    AdvancementHolder selectedTab;
    // recipes
    final ClientRecipeBook book = new ClientRecipeBook();
    Map<ResourceKey<RecipePropertySet>, RecipePropertySet> itemSets = Map.of();
    SelectableRecipe.SingleInputSet<StonecutterRecipe> stonecutter = SelectableRecipe.SingleInputSet.empty();
    // stats
    final StatsCounter stats = new StatsCounter();
    // maps
    final Map<Integer, MapItemSavedData> maps = new TreeMap<>();

    Layers(final StateOracle.Client client) {
        this.client = client;
    }

    boolean onPacket(final Packet<?> p) {
        if (p instanceof ClientboundUpdateAdvancementsPacket x) {
            updateAdvancements(x);
        } else if (p instanceof ClientboundSelectAdvancementsTabPacket x) {
            Identifier id = x.getTab();
            if (id == null) {
                selectedTab = null;
            } else {
                AdvancementNode node = tree.get(id);
                selectedTab = node != null ? node.holder() : null;
            }
        } else if (p instanceof ClientboundRecipeBookAddPacket x) {
            if (x.replace()) {
                book.clear();
            }
            for (ClientboundRecipeBookAddPacket.Entry e : x.entries()) {
                book.add(e.contents());
                if (e.highlight()) {
                    book.addHighlight(e.contents().id());
                }
            }
        } else if (p instanceof ClientboundRecipeBookRemovePacket x) {
            for (RecipeDisplayId id : x.recipes()) {
                book.remove(id);
            }
        } else if (p instanceof ClientboundRecipeBookSettingsPacket x) {
            book.setBookSettings(x.bookSettings());
        } else if (p instanceof ClientboundUpdateRecipesPacket x) {
            itemSets = x.itemSets();
            stonecutter = x.stonecutterRecipes();
        } else if (p instanceof ClientboundAwardStatsPacket x) {
            for (Object2IntMap.Entry<Stat<?>> e : x.stats().object2IntEntrySet()) {
                stats.setValue(null, e.getKey(), e.getIntValue());
            }
        } else if (p instanceof ClientboundMapItemDataPacket x) {
            MapId id = x.mapId();
            MapItemSavedData data = maps.get(id.id());
            if (data == null) {
                data = MapItemSavedData.createForClient(x.scale(), x.locked(), Level.OVERWORLD);
                maps.put(id.id(), data);
            }
            x.applyToMap(data);
        } else {
            return false;
        }
        return true;
    }

    void updateAdvancements(final ClientboundUpdateAdvancementsPacket packet) {
        if (packet.shouldReset()) {
            tree.clear();
            progress.clear();
        }
        tree.remove(packet.removed());
        tree.addAll(packet.added().stream().map(ClientboundUpdateAdvancementsPacket.PositionedAdvancement::advancement).toList());
        for (ClientboundUpdateAdvancementsPacket.PositionedAdvancement pa : packet.added()) {
            AdvancementNode node = tree.get(pa.advancement());
            if (node != null) {
                node.setLocation(pa.x(), pa.y());
            }
        }
        for (Map.Entry<Identifier, AdvancementProgress> e : packet.progress().entrySet()) {
            AdvancementNode node = tree.get(e.getKey());
            if (node != null) {
                AdvancementProgress ap = e.getValue();
                ap.update(node.advancement().requirements());
                progress.put(node.holder(), ap);
            }
        }
    }

    static String fnv(final byte[] b) {
        int h = 0x811c9dc5;
        for (byte x : b) {
            h ^= x & 0xff;
            h *= 0x01000193;
        }
        return String.format("%08x", h);
    }

    String dump(final String section) {
        StringBuilder sb = new StringBuilder();
        switch (section) {
            case "advancements" -> {
                List<AdvancementNode> nodes = new ArrayList<>(tree.nodes());
                nodes.sort(Comparator.comparing(n -> n.holder().id().toString()));
                for (AdvancementNode n : nodes) {
                    AdvancementHolder h = n.holder();
                    Optional<DisplayInfo> d = n.advancement().display();
                    AdvancementProgress ap = progress.get(h);
                    int total = n.advancement().requirements().names().size();
                    int done = 0;
                    if (ap != null) {
                        for (String c : n.advancement().requirements().names()) {
                            if (ap.getCriterion(c) != null && ap.getCriterion(c).isDone()) {
                                done++;
                            }
                        }
                    }
                    sb.append("adv ").append(h.id()).append(" parent=").append(n.advancement().parent().map(Identifier::toString).orElse("none"))
                        .append(" title=").append(StateOracle.qn(d.map(DisplayInfo::title).orElse(null)))
                        .append(" desc=").append(StateOracle.qn(d.map(DisplayInfo::description).orElse(null)))
                        .append(" frame=").append(d.map(i -> i.type().ordinal()).orElse(0))
                        .append(" icon=").append(d.map(i -> BuiltInRegistries.ITEM.getId(i.icon().item().value())).orElse(-1))
                        .append(" x=").append(StateOracle.fbits(n.x())).append(" y=").append(StateOracle.fbits(n.y()))
                        .append(" toast=").append(d.map(DisplayInfo::showToast).orElse(false) ? 1 : 0)
                        .append(" hidden=").append(d.map(DisplayInfo::hidden).orElse(false) ? 1 : 0)
                        .append(" done=").append(ap != null && ap.isDone() ? 1 : 0)
                        .append(" criteria=").append(done).append('/').append(total).append('\n');
                }
                sb.append("tab ").append(selectedTab == null ? "none" : selectedTab.id().toString()).append('\n');
            }
            case "recipes" -> {
                Map<RecipeDisplayId, RecipeDisplayEntry> known = StateOracle.get(book, ClientRecipeBook.class, "known");
                List<RecipeDisplayEntry> es = new ArrayList<>(known.values());
                es.sort(Comparator.comparingInt(e -> e.id().index()));
                for (RecipeDisplayEntry e : es) {
                    sb.append("recipe ").append(e.id().index()).append(" category=").append(BuiltInRegistries.RECIPE_BOOK_CATEGORY.getId(e.category()))
                        .append(" group=").append(e.group().isPresent() ? e.group().getAsInt() : -1)
                        .append(" highlight=").append(book.willHighlight(e.id()) ? 1 : 0).append('\n');
                }
                for (RecipeBookType t : RecipeBookType.values()) {
                    sb.append("settings ").append(t.ordinal()).append(" open=").append(book.isOpen(t) ? 1 : 0)
                        .append(" filtering=").append(book.isFiltering(t) ? 1 : 0).append('\n');
                }
                List<Map.Entry<ResourceKey<RecipePropertySet>, RecipePropertySet>> sets = new ArrayList<>(itemSets.entrySet());
                sets.sort(Comparator.comparing(e -> e.getKey().identifier().toString()));
                for (Map.Entry<ResourceKey<RecipePropertySet>, RecipePropertySet> e : sets) {
                    Set<Holder<Item>> items = StateOracle.get(e.getValue(), RecipePropertySet.class, "items");
                    List<Integer> ids = new ArrayList<>();
                    for (Holder<Item> h : items) {
                        ids.add(BuiltInRegistries.ITEM.getId(h.value()));
                    }
                    java.util.Collections.sort(ids);
                    sb.append("propset ").append(e.getKey().identifier()).append(' ');
                    StringBuilder l = new StringBuilder();
                    for (int id : ids) {
                        l.append(l.length() > 0 ? "," : "").append(id);
                    }
                    sb.append(l.length() == 0 ? "-" : l).append('\n');
                }
                sb.append("stonecutter ").append(stonecutter.size()).append('\n');
            }
            case "stats" -> {
                Object2IntMap<Stat<?>> m = StateOracle.get(stats, StatsCounter.class, "stats");
                List<String[]> rows = new ArrayList<>();
                for (Object2IntMap.Entry<Stat<?>> e : m.object2IntEntrySet()) {
                    Stat<?> s = e.getKey();
                    int type = BuiltInRegistries.STAT_TYPE.getId(s.getType());
                    @SuppressWarnings({"unchecked", "rawtypes"})
                    int value = ((net.minecraft.core.Registry)s.getType().getRegistry()).getId(s.getValue());
                    rows.add(new String[] {String.format("%03d %09d", type, value), "stat " + type + " " + value + " " + e.getIntValue()});
                }
                rows.sort(Comparator.comparing(r -> r[0]));
                for (String[] r : rows) {
                    sb.append(r[1]).append('\n');
                }
            }
            case "maps" -> {
                for (Map.Entry<Integer, MapItemSavedData> e : maps.entrySet()) {
                    MapItemSavedData d = e.getValue();
                    int n = 0;
                    for (MapDecoration ignored : d.getDecorations()) {
                        n++;
                    }
                    sb.append("map ").append(e.getKey()).append(" scale=").append(d.scale).append(" locked=").append(d.locked ? 1 : 0)
                        .append(" decorations=").append(n).append(" colors=").append(fnv(d.colors)).append('\n');
                }
                for (Map.Entry<Integer, MapItemSavedData> e : maps.entrySet()) {
                    int i = 0;
                    for (MapDecoration d : e.getValue().getDecorations()) {
                        sb.append("deco ").append(e.getKey()).append(' ').append(i++).append(" type=").append(BuiltInRegistries.MAP_DECORATION_TYPE.getId(d.type().value()))
                            .append(" x=").append(d.x()).append(" y=").append(d.y()).append(" rot=").append(d.rot())
                            .append(" name=").append(StateOracle.qn(d.name().orElse(null))).append('\n');
                    }
                }
            }
            default -> throw new IllegalArgumentException(section);
        }
        return sb.toString();
    }
}
