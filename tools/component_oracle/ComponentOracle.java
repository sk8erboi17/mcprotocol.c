/*
 * Wire bytes of every item data component of Minecraft 26.3 (protocol 777),
 * for the regression test tests/item_component_test.c. Drives Mojang classes
 * from the 26.3 classpath (see run.sh); no Mojang code or jar is committed,
 * only the generated fixture.
 *
 * For every registered DataComponentType a sample value is taken from the
 * prototypes of the item registry (the values vanilla itself ships), or built
 * by hand (directly, or from JSON through the type's own persistent codec)
 * for types no item carries. Each sample becomes one stack (stone with that
 * single component set) written with the real ItemStack.OPTIONAL_STREAM_CODEC
 * inside a real clientbound set_equipment packet. Lines of the fixture:
 *   <typeId> <name> <status> <packetId>:<hex of the set_equipment payload>
 * status: ok | nosample (no value could be built; the test lists them).
 */

import com.google.gson.JsonParser;
import com.mojang.datafixers.util.Pair;
import com.mojang.serialization.Codec;
import com.mojang.serialization.DataResult;
import com.mojang.serialization.JsonOps;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HexFormat;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Map;
import net.minecraft.core.component.DataComponentType;
import net.minecraft.core.component.DataComponents;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.network.chat.Component;
import net.minecraft.network.protocol.game.ClientboundSetEquipmentPacket;
import net.minecraft.resources.Identifier;
import net.minecraft.resources.RegistryOps;
import net.minecraft.resources.ResourceKey;
import net.minecraft.util.Unit;
import net.minecraft.world.entity.EquipmentSlot;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.Items;
import net.minecraft.world.item.component.MapPostProcessing;
import net.minecraft.world.level.saveddata.maps.MapId;

public final class ComponentOracle {
    static final HexFormat HEX = HexFormat.of();

    private ComponentOracle() {
    }

    /* The id of the registry entry with network id 0: the one a plain VarInt
     * registry id and the inline-holder marker both write as 0. */
    @SuppressWarnings({"unchecked", "rawtypes"})
    static String first(final OracleEnv env, final String path) {
        ResourceKey key = ResourceKey.createRegistryKey(Identifier.withDefaultNamespace(path));
        net.minecraft.core.Registry registry = (net.minecraft.core.Registry) env.registries.lookupOrThrow(key);
        return registry.getKey(registry.byId(0)).toString();
    }

    static String registryOf(final String name) {
        return switch (name) {
            case "villager/variant" -> "villager_type";
            case "provides_pottery_pattern" -> "decorated_pot_pattern";
            default -> name.replace('/', '_');
        };
    }

    static String jsonFor(final OracleEnv env, final String name) {
        return switch (name) {
            case "horse/variant" -> "\"white\"";
            case "fox/variant" -> "\"red\"";
            case "parrot/variant" -> "\"red_blue\"";
            case "mooshroom/variant" -> "\"red\"";
            case "rabbit/variant" -> "\"brown\"";
            case "llama/variant" -> "\"creamy\"";
            case "axolotl/variant" -> "\"lucy\"";
            case "villager/variant", "wolf/variant", "wolf/sound_variant", "pig/variant", "pig/sound_variant",
                 "cow/variant", "cow/sound_variant", "chicken/variant", "chicken/sound_variant",
                 "zombie_nautilus/variant", "frog/variant", "painting/variant", "cat/variant", "cat/sound_variant",
                 "provides_pottery_pattern", "block_transformer" -> "\"" + first(env, registryOf(name)) + "\"";
            case "custom_data" -> "{a:1}";
            case "lore" -> "[\"line one\",\"line two\"]";
            case "enchantments" -> "{\"minecraft:sharpness\":3}";
            case "tooltip_display" -> "{hide_tooltip:true,hidden_components:[\"minecraft:enchantments\"]}";
            case "repair_cost" -> "5";
            case "interact_animation" -> "{type:\"stab\",duration:7}";
            case "can_place_on", "can_break" -> "{blocks:\"minecraft:stone\"}";
            case "custom_model_data" -> "{floats:[1.5],flags:[true],strings:[\"a\"],colors:[255]}";
            case "tooltip_style", "note_block_sound" -> "\"minecraft:harp\"";
            case "dyed_color" -> "16711680";
            case "written_book_content" -> "{title:{raw:\"t\"},author:\"a\",pages:[{raw:\"p\"}]}";
            case "trim" -> "{material:\"" + first(env, "trim_material") + "\",pattern:\"" + first(env, "trim_pattern") + "\"}";
            case "block_entity_data" -> "{id:\"minecraft:chest\"}";
            case "lodestone_tracker" -> "{target:{pos:[1,2,3],dimension:\"minecraft:overworld\"},tracked:true}";
            case "firework_explosion" -> "{shape:\"small_ball\",colors:[1],fade_colors:[2],has_trail:true}";
            case "profile" -> "\"Notch\"";
            case "base_color", "wolf/collar", "tropical_fish/base_color", "tropical_fish/pattern_color", "cat/collar",
                 "sheep/color", "shulker/color", "cushion/color" -> "\"red\"";
            case "tropical_fish/pattern" -> "\"kob\"";
            case "salmon/size" -> "\"small\"";
            case "sulfur_cube_content" -> "{id:\"minecraft:stone\"}";
            case "lock" -> "{}";
            case "container_loot" -> "{loot_table:\"minecraft:chests/simple_dungeon\",seed:5}";
            default -> null;
        };
    }

    /* A value for a type no item prototype carries: built straight, or parsed
     * from JSON with the type's persistent codec. */
    @SuppressWarnings({"unchecked", "rawtypes"})
    static Object handMade(final OracleEnv env, final DataComponentType<?> type, final String name) {
        switch (name) {
            case "unbreakable", "creative_slot_lock", "intangible_projectile", "waxed":
                return Unit.INSTANCE;
            case "additional_trade_cost":
                return 5;
            case "map_id":
                return new MapId(7);
            case "map_post_processing":
                return MapPostProcessing.LOCK;
            case "custom_name":
                return Component.literal("named");
            default:
                break;
        }
        return fromJson(env, type, name, jsonFor(env, name));
    }

    static List<String> extras(final String name) {
        return switch (name) {
            case "break_sound" -> List.of("{sound_id:\"minecraft:custom.break\"}");
            case "instrument" -> List.of("{sound_event:\"minecraft:item.goat_horn.sound.0\",use_duration:7.0,range:256.0,description:\"d\"}");
            case "provides_trim_material" -> List.of("{asset_name:\"x\",description:\"d\"}");
            case "painting/variant" -> List.of("{asset_id:\"minecraft:kebab\",width:1,height:1}");
            case "damage_resistant" -> List.of("{types:[\"minecraft:in_fire\",\"minecraft:lava\"]}");
            case "provides_banner_patterns" -> List.of("[\"minecraft:base\",\"minecraft:border\"]");
            default -> List.of();
        };
    }

    @SuppressWarnings({"unchecked", "rawtypes"})
    static Object fromJson(final OracleEnv env, final DataComponentType<?> type, final String name, final String json) {
        if (json == null || type.codec() == null) {
            return null;
        }
        RegistryOps<com.google.gson.JsonElement> ops = RegistryOps.create(JsonOps.INSTANCE, env.registries);
        DataResult<Object> result = ((Codec) type.codec()).parse(ops, JsonParser.parseString(json));
        if (result.result().isEmpty()) {
            System.err.println("cannot build " + name + " from " + json + ": "
                + result.error().map(e -> e.message()).orElse("?"));
            return null;
        }
        return result.result().get();
    }

    static String line(final OracleEnv env, final String name, final int entityId,
        final List<Pair<EquipmentSlot, ItemStack>> slots) {
        OracleEnv.Encoded enc = env.encodeClientboundPlay(new ClientboundSetEquipmentPacket(entityId, slots));
        return name + " " + enc.id() + ":" + HEX.formatHex(enc.payload()) + "\n";
    }

    /* Whole set_equipment packets of what a player really holds: a filled
     * map (map_id, and with the post-processing flag), a map in each hand
     * next to a damaged enchanted sword, and a chestplate with a custom name. */
    static String equipmentScenarios(final OracleEnv env) {
        StringBuilder out = new StringBuilder();
        out.append("# set_equipment packets (tools/component_oracle/run.sh): name packetId:hex, entity id 5\n");
        ItemStack map = new ItemStack(Items.FILLED_MAP);
        map.set(DataComponents.MAP_ID, new MapId(7));
        out.append(line(env, "filled_map_mainhand", 5, List.of(Pair.of(EquipmentSlot.MAINHAND, map))));
        ItemStack locked = new ItemStack(Items.FILLED_MAP);
        locked.set(DataComponents.MAP_ID, new MapId(300));
        locked.set(DataComponents.MAP_POST_PROCESSING, MapPostProcessing.LOCK);
        ItemStack sword = new ItemStack(Items.DIAMOND_SWORD);
        sword.set(DataComponents.DAMAGE, 12);
        sword.set(DataComponents.CUSTOM_NAME, Component.literal("Blade"));
        ItemStack chest = new ItemStack(Items.IRON_CHESTPLATE);
        chest.set(DataComponents.DAMAGE, 3);
        out.append(line(env, "map_offhand_sword_mainhand_chest", 5, List.of(
            Pair.of(EquipmentSlot.MAINHAND, sword), Pair.of(EquipmentSlot.OFFHAND, locked),
            Pair.of(EquipmentSlot.CHEST, chest))));
        return out.toString();
    }

    @SuppressWarnings({"unchecked", "rawtypes"})
    public static void main(final String[] args) throws Exception {
        OracleEnv env = OracleEnv.load();
        Map<DataComponentType<?>, List<Object>> samples = new IdentityHashMap<>();
        for (Item item : BuiltInRegistries.ITEM) {
            for (var typed : item.components()) {
                List<Object> list = samples.computeIfAbsent(typed.type(), t -> new java.util.ArrayList<>());
                if (!list.contains(typed.value())) {
                    list.add(typed.value());
                }
            }
        }
        StringBuilder out = new StringBuilder();
        out.append("# 26.3 item component wire fixture (tools/component_oracle/run.sh)\n");
        out.append("# typeId name status packetId:set_equipment-payload-hex\n");
        int ok = 0;
        for (DataComponentType<?> type : BuiltInRegistries.DATA_COMPONENT_TYPE) {
            int id = BuiltInRegistries.DATA_COMPONENT_TYPE.getId(type);
            String name = BuiltInRegistries.DATA_COMPONENT_TYPE.getKey(type).getPath();
            // The patch is written on an item whose prototype lacks the type,
            // or else with a value other than the prototype's: a value equal
            // to the item's own default is merged away and never sent.
            Item base = null;
            for (Item candidate : BuiltInRegistries.ITEM) {
                if (candidate != Items.AIR && !candidate.components().has(type)) {
                    base = candidate;
                    break;
                }
            }
            List<Object> known = samples.getOrDefault(type, List.of());
            List<Object> values = new java.util.ArrayList<>();
            if (base != null) {
                if (known.isEmpty()) {
                    Object made = handMade(env, type, name);
                    if (made != null) {
                        values.add(made);
                    }
                } else {
                    values.addAll(known.subList(0, Math.min(known.size(), 3)));
                }
            } else {
                base = Items.STONE;
                Object own = base.components().get(type);
                for (Object candidate : known) {
                    if (!candidate.equals(own) && values.size() < 3) {
                        values.add(candidate);
                    }
                }
                if (values.isEmpty()) {
                    Object made = handMade(env, type, name);
                    if (made != null) {
                        values.add(made);
                    }
                }
            }
            // direct (inline) registry entries and tag/list holder sets, the
            // wire forms a data pack or /give with inline values take
            for (String extra : extras(name)) {
                Object made = fromJson(env, type, name, extra);
                if (made != null) {
                    values.add(made);
                }
            }
            if (values.isEmpty()) {
                out.append(id + " " + name + " nosample -\n");
                continue;
            }
            for (Object value : values) {
                ItemStack stack = new ItemStack(base.builtInRegistryHolder(), 1,
                    net.minecraft.core.component.DataComponentPatch.builder().set((DataComponentType) type, value).build());
                var packet = new ClientboundSetEquipmentPacket(5, List.of(Pair.of(EquipmentSlot.MAINHAND, stack)));
                OracleEnv.Encoded enc = env.encodeClientboundPlay(packet);
                out.append(id + " " + name + " ok " + enc.id() + ":" + HEX.formatHex(enc.payload()) + "\n");
                ok++;
            }
        }
        Files.writeString(Path.of(args[0]), out.toString());
        if (args.length > 1) {
            Files.writeString(Path.of(args[1]), equipmentScenarios(env));
        }
        System.out.println("component oracle: " + ok + " components");
    }
}
