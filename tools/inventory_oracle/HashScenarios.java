/*
 * The HASH scenarios of the inventory oracle: component values hashed as
 * the 26.3 client hashes them for container_click
 * (TypedDataComponent.encodeValue over RegistryOps(HashOps.CRC32C_INSTANCE),
 * ClientPacketListener.decoratedHashOpsGenerator), each family in its own
 * trace. Every trace puts the values on stacks in the player inventory,
 * picks each stack up and puts it back in the inventory screen (two
 * container_click packets carrying HashedStacks), then lists one
 * expect_hash line per value: the component type id, the value in its 777
 * stream form and the hash.
 *
 * Values are written in the component's persistent form (SNBT) and parsed by
 * the component codec, or taken from item prototypes; hash_all_components
 * checks that every non-transient component type has a value somewhere in
 * the HASH traces.
 */

import java.util.ArrayList;
import java.util.BitSet;
import java.util.List;
import net.minecraft.core.component.DataComponentType;
import net.minecraft.core.component.DataComponents;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.nbt.ByteArrayTag;
import net.minecraft.nbt.CompoundTag;
import net.minecraft.nbt.DoubleTag;
import net.minecraft.nbt.IntArrayTag;
import net.minecraft.nbt.ListTag;
import net.minecraft.nbt.LongArrayTag;
import net.minecraft.nbt.StringTag;
import net.minecraft.util.Unit;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.Items;
import net.minecraft.world.item.component.CustomData;
import net.minecraft.world.level.GameType;

final class HashScenarios {
    private HashScenarios() {
    }

    /* component type ids that appear in some HASH trace */
    static final BitSet COVERED = new BitSet();

    static final class H {
        final InventoryOracle o;
        final InventoryOracle.Trace t;
        final List<Runnable> hashes = new ArrayList<>();
        final List<Integer> carriers = new ArrayList<>();
        int next = 9;

        H(final InventoryOracle o, final String name) {
            this.o = o;
            this.t = o.new Trace(name, InventoryOracle.Config.FEATURES);
            this.t.gamemode(GameType.SURVIVAL);
        }

        /* a value from its persistent form (SNBT); listed as expect_hash */
        <T> T v(final DataComponentType<T> type, final String json) {
            return this.v(type, this.o.parse(type, json));
        }

        /* the first of the values (SNBT) the client decodes in the order it
         * was written (InventoryOracle.Trace.roundTrip): which entries of a
         * hash-ordered map share a bucket depends on the JVM's identity hash
         * codes */
        <T> T stable(final DataComponentType<T> type, final String... candidates) {
            for (String candidate : candidates) {
                T value = this.o.parse(type, candidate);
                if (this.t.decodesStably(type, value)) {
                    return this.v(type, value);
                }
            }
            throw new IllegalStateException(this.t.name + ": no " + type + " value decodes in its own order");
        }

        <T> T v(final DataComponentType<T> type, final T value) {
            COVERED.set(BuiltInRegistries.DATA_COMPONENT_TYPE.getId(type));
            this.hashes.add(() -> this.t.expectHash(type, value));
            return value;
        }

        /* the prototype value of an item */
        <T> T proto(final DataComponentType<T> type, final Item item) {
            T value = item.components().get(type);
            if (value == null) {
                throw new IllegalArgumentException(item + " has no " + type);
            }
            return this.v(type, value);
        }

        /* a stack in the next free inventory slot (main inventory, then hotbar) */
        ItemStack carry(final ItemStack stack) {
            if (this.next == 36) {
                this.next = 0;
            }
            if (this.next == 9 && !this.carriers.isEmpty()) {
                throw new IllegalStateException("too many carriers");
            }
            this.t.inv(this.next, stack);
            this.carriers.add(this.next);
            this.next++;
            return stack;
        }

        <T> ItemStack carry(final Item item, final DataComponentType<T> type, final T value) {
            ItemStack stack = new ItemStack(item);
            stack.set(type, value);
            return this.carry(stack);
        }

        void finish() throws Exception {
            this.t.begin();
            for (int slot : this.carriers) {
                int menuSlot = this.t.menuSlot(slot);
                this.t.pickup(menuSlot, 0);
                this.t.pickup(menuSlot, 0);
            }
            this.t.comment("component values: type id, 777 stream form, CRC32C HashOps hash");
            this.hashes.forEach(Runnable::run);
            this.t.finish();
        }
    }

    static ItemStack with(final Item item, final Object... typeValues) {
        ItemStack stack = new ItemStack(item);
        for (int i = 0; i < typeValues.length; i += 2) {
            set(stack, (DataComponentType<?>) typeValues[i], typeValues[i + 1]);
        }
        return stack;
    }

    @SuppressWarnings("unchecked")
    static <T> void set(final ItemStack stack, final DataComponentType<T> type, final Object value) {
        stack.set(type, (T) value);
    }

    static void all(final InventoryOracle o) throws Exception {
        enchantments(o);
        customName(o);
        lore(o);
        damage(o);
        potionContents(o);
        fireworks(o);
        writtenBookContent(o);
        bannerPatterns(o);
        dyedColor(o);
        trim(o);
        bundleContents(o);
        container(o);
        attributeModifiers(o);
        allComponents(o);
    }

    static void enchantments(final InventoryOracle o) throws Exception {
        H h = new H(o, "hash_enchantments");
        // several entries: the first candidate whose entries the client keeps in wire order
        var sharp = h.stable(DataComponents.ENCHANTMENTS,
            "{\"minecraft:sharpness\":5,\"minecraft:unbreaking\":3,\"minecraft:mending\":1}",
            "{\"minecraft:smite\":5,\"minecraft:unbreaking\":3,\"minecraft:mending\":1}",
            "{\"minecraft:sharpness\":5,\"minecraft:looting\":3,\"minecraft:mending\":1}",
            "{\"minecraft:sharpness\":5,\"minecraft:unbreaking\":3,\"minecraft:fire_aspect\":2}",
            "{\"minecraft:bane_of_arthropods\":5,\"minecraft:knockback\":2,\"minecraft:mending\":1}",
            "{\"minecraft:smite\":4,\"minecraft:looting\":2,\"minecraft:sweeping_edge\":3}",
            "{\"minecraft:sharpness\":5,\"minecraft:mending\":1}",
            "{\"minecraft:unbreaking\":3,\"minecraft:looting\":3}");
        var one = h.v(DataComponents.ENCHANTMENTS, "{\"minecraft:efficiency\":10}");
        var curses = h.stable(DataComponents.ENCHANTMENTS,
            "{\"minecraft:binding_curse\":1,\"minecraft:vanishing_curse\":1,\"minecraft:protection\":4}",
            "{\"minecraft:binding_curse\":1,\"minecraft:vanishing_curse\":1,\"minecraft:fire_protection\":4}",
            "{\"minecraft:binding_curse\":1,\"minecraft:vanishing_curse\":1,\"minecraft:blast_protection\":4}",
            "{\"minecraft:binding_curse\":1,\"minecraft:vanishing_curse\":1,\"minecraft:projectile_protection\":4}",
            "{\"minecraft:binding_curse\":1,\"minecraft:protection\":4,\"minecraft:respiration\":3}",
            "{\"minecraft:vanishing_curse\":1,\"minecraft:protection\":4,\"minecraft:aqua_affinity\":1}",
            "{\"minecraft:binding_curse\":1,\"minecraft:thorns\":3}",
            "{\"minecraft:vanishing_curse\":1,\"minecraft:thorns\":3}");
        h.v(DataComponents.ENCHANTMENTS, "{}");
        var stored = h.stable(DataComponents.STORED_ENCHANTMENTS,
            "{\"minecraft:fortune\":3,\"minecraft:silk_touch\":1}",
            "{\"minecraft:fortune\":3,\"minecraft:efficiency\":5}",
            "{\"minecraft:silk_touch\":1,\"minecraft:efficiency\":5}",
            "{\"minecraft:fortune\":3,\"minecraft:unbreaking\":3}",
            "{\"minecraft:silk_touch\":1,\"minecraft:unbreaking\":3}",
            "{\"minecraft:mending\":1,\"minecraft:efficiency\":5}");
        h.carry(Items.DIAMOND_SWORD, DataComponents.ENCHANTMENTS, sharp);
        h.carry(Items.DIAMOND_PICKAXE, DataComponents.ENCHANTMENTS, one);
        h.carry(Items.NETHERITE_HELMET, DataComponents.ENCHANTMENTS, curses);
        h.carry(Items.ENCHANTED_BOOK, DataComponents.STORED_ENCHANTMENTS, stored);
        h.carry(with(Items.BOOK, DataComponents.ENCHANTMENTS, one, DataComponents.STORED_ENCHANTMENTS, stored));
        h.finish();
    }

    static void customName(final InventoryOracle o) throws Exception {
        H h = new H(o, "hash_custom_name");
        String[] names = {
            "\"Sword\"",
            "\"\"",
            "{\"text\":\"Red Bold\",\"color\":\"red\",\"bold\":true}",
            "{\"text\":\"plain\",\"italic\":false,\"color\":\"#123456\",\"shadow_color\":-16777216}",
            "{\"translate\":\"item.minecraft.diamond_sword\"}",
            "{\"translate\":\"chat.type.text\",\"with\":[\"a\",{\"text\":\"b\",\"underlined\":true},3]}",
            "{\"translate\":\"missing.key\",\"fallback\":\"Fallback\"}",
            "[\"a\",{\"text\":\"b\",\"color\":\"aqua\"},{\"text\":\"c\",\"obfuscated\":true,\"strikethrough\":true}]",
            "{\"text\":\"Café ☕ 𝄞\",\"font\":\"minecraft:alt\"}",
            "{\"text\":\"events\",\"insertion\":\"ins\",\"hover_event\":{\"action\":\"show_text\",\"value\":\"tip\"},"
                + "\"click_event\":{\"action\":\"suggest_command\",\"command\":\"/say hi\"}}",
            "{\"keybind\":\"key.jump\"}",
            "{\"score\":{\"name\":\"@p\",\"objective\":\"obj\"}}",
            "{\"selector\":\"@a\",\"separator\":\", \"}",
            "{\"text\":\"x\",\"extra\":[{\"text\":\"y\",\"extra\":[\"z\"]}]}"
        };
        for (String json : names) {
            var name = h.v(DataComponents.CUSTOM_NAME, json);
            h.carry(Items.DIAMOND, DataComponents.CUSTOM_NAME, name);
        }
        h.finish();
    }

    static void lore(final InventoryOracle o) throws Exception {
        H h = new H(o, "hash_lore");
        var a = h.v(DataComponents.LORE, "[\"line one\"]");
        var b = h.v(DataComponents.LORE, "[\"first\",{\"text\":\"second\",\"color\":\"gray\",\"italic\":true},\"\","
            + "{\"translate\":\"item.minecraft.stick\"}]");
        h.v(DataComponents.LORE, "[]");
        h.carry(Items.STICK, DataComponents.LORE, a);
        h.carry(Items.NETHER_STAR, DataComponents.LORE, b);
        h.finish();
    }

    static void damage(final InventoryOracle o) throws Exception {
        H h = new H(o, "hash_damage");
        int[] values = {1, 63, 64, 127, 128, 1560, 16384, 2031};
        Item[] items = {Items.DIAMOND_SWORD, Items.WOODEN_PICKAXE, Items.BOW, Items.IRON_AXE, Items.SHIELD, Items.DIAMOND_SWORD,
            Items.NETHERITE_PICKAXE, Items.NETHERITE_SWORD};
        for (int i = 0; i < values.length; i++) {
            h.carry(items[i], DataComponents.DAMAGE, h.v(DataComponents.DAMAGE, values[i]));
        }
        h.v(DataComponents.DAMAGE, 0);
        h.carry(Items.ELYTRA, DataComponents.DAMAGE, 0);
        h.finish();
    }

    static void potionContents(final InventoryOracle o) throws Exception {
        H h = new H(o, "hash_potion_contents");
        var water = h.v(DataComponents.POTION_CONTENTS, "{\"potion\":\"minecraft:water\"}");
        var healing = h.v(DataComponents.POTION_CONTENTS, "\"minecraft:strong_healing\"");
        var custom = h.v(DataComponents.POTION_CONTENTS, "{\"potion\":\"minecraft:long_swiftness\",\"custom_color\":-16711936,"
            + "\"custom_effects\":[{\"id\":\"minecraft:speed\",\"amplifier\":1,\"duration\":600,\"ambient\":true,\"show_particles\":false,"
            + "\"show_icon\":true},{\"id\":\"minecraft:jump_boost\",\"duration\":-1,\"hidden_effect\":{\"id\":\"minecraft:jump_boost\","
            + "\"amplifier\":2,\"duration\":100}}],\"custom_name\":\"oracle\"}");
        var effectsOnly = h.v(DataComponents.POTION_CONTENTS, "{\"custom_effects\":[{\"id\":\"minecraft:poison\",\"duration\":200}]}");
        h.v(DataComponents.POTION_CONTENTS, "{}");
        h.carry(Items.POTION, DataComponents.POTION_CONTENTS, water);
        h.carry(Items.SPLASH_POTION, DataComponents.POTION_CONTENTS, healing);
        h.carry(Items.LINGERING_POTION, DataComponents.POTION_CONTENTS, custom);
        h.carry(Items.TIPPED_ARROW, DataComponents.POTION_CONTENTS, effectsOnly);
        h.finish();
    }

    static void fireworks(final InventoryOracle o) throws Exception {
        H h = new H(o, "hash_fireworks");
        var plain = h.v(DataComponents.FIREWORKS, "{\"flight_duration\":3}");
        var rich = h.v(DataComponents.FIREWORKS, "{\"flight_duration\":2,\"explosions\":[{\"shape\":\"star\",\"colors\":[16711680,255],"
            + "\"fade_colors\":[16777215],\"has_trail\":true},{\"shape\":\"creeper\",\"colors\":[65280],\"has_twinkle\":true},"
            + "{\"shape\":\"small_ball\"},{\"shape\":\"large_ball\",\"colors\":[1]},{\"shape\":\"burst\",\"fade_colors\":[2,3]}]}");
        h.v(DataComponents.FIREWORKS, "{\"flight_duration\":0}");
        var star = h.v(DataComponents.FIREWORK_EXPLOSION, "{\"shape\":\"burst\",\"colors\":[11743532],\"fade_colors\":[],\"has_trail\":false,"
            + "\"has_twinkle\":true}");
        h.carry(Items.FIREWORK_ROCKET, DataComponents.FIREWORKS, plain);
        h.carry(Items.FIREWORK_ROCKET, DataComponents.FIREWORKS, rich);
        h.carry(Items.FIREWORK_STAR, DataComponents.FIREWORK_EXPLOSION, star);
        h.finish();
    }

    static void writtenBookContent(final InventoryOracle o) throws Exception {
        H h = new H(o, "hash_written_book_content");
        var simple = h.v(DataComponents.WRITTEN_BOOK_CONTENT, "{\"title\":\"Notes\",\"author\":\"oracle\",\"pages\":[\"one\",\"two\"]}");
        var full = h.v(DataComponents.WRITTEN_BOOK_CONTENT, "{\"title\":{\"raw\":\"Raw title\",\"filtered\":\"Clean\"},\"author\":\"someone\","
            + "\"generation\":2,\"pages\":[{\"raw\":{\"text\":\"page\",\"color\":\"red\"},\"filtered\":\"p\"},\"plain\",{\"raw\":\"\"}],"
            + "\"resolved\":true}");
        h.carry(Items.WRITTEN_BOOK, DataComponents.WRITTEN_BOOK_CONTENT, simple);
        h.carry(Items.WRITTEN_BOOK, DataComponents.WRITTEN_BOOK_CONTENT, full);
        h.finish();
    }

    static void bannerPatterns(final InventoryOracle o) throws Exception {
        H h = new H(o, "hash_banner_patterns");
        var two = h.v(DataComponents.BANNER_PATTERNS, "[{\"pattern\":\"minecraft:stripe_bottom\",\"color\":\"red\"},"
            + "{\"pattern\":\"minecraft:creeper\",\"color\":\"black\"}]");
        var one = h.v(DataComponents.BANNER_PATTERNS, "[{\"pattern\":\"minecraft:globe\",\"color\":\"light_blue\"}]");
        h.v(DataComponents.BANNER_PATTERNS, "[]");
        h.carry(Items.BANNER.pick(net.minecraft.world.item.DyeColor.WHITE), DataComponents.BANNER_PATTERNS, two);
        h.carry(with(Items.SHIELD, DataComponents.BANNER_PATTERNS, one, DataComponents.BASE_COLOR,
            h.v(DataComponents.BASE_COLOR, net.minecraft.world.item.DyeColor.ORANGE)));
        h.finish();
    }

    static void dyedColor(final InventoryOracle o) throws Exception {
        H h = new H(o, "hash_dyed_color");
        int[] colors = {0xFF0000, 0, 0xFFFFFF, 0x123456, 0xA06540};
        Item[] items = {Items.LEATHER_HELMET, Items.LEATHER_CHESTPLATE, Items.LEATHER_BOOTS, Items.LEATHER_HORSE_ARMOR, Items.WOLF_ARMOR};
        for (int i = 0; i < colors.length; i++) {
            h.carry(items[i], DataComponents.DYED_COLOR, h.v(DataComponents.DYED_COLOR, Integer.toString(colors[i])));
        }
        h.finish();
    }

    static void trim(final InventoryOracle o) throws Exception {
        H h = new H(o, "hash_trim");
        var a = h.v(DataComponents.TRIM, "{\"material\":\"minecraft:diamond\",\"pattern\":\"minecraft:sentry\"}");
        var b = h.v(DataComponents.TRIM, "{\"material\":\"minecraft:netherite\",\"pattern\":\"minecraft:silence\"}");
        var c = h.v(DataComponents.TRIM, "{\"material\":\"minecraft:resin\",\"pattern\":\"minecraft:bolt\"}");
        h.carry(Items.DIAMOND_CHESTPLATE, DataComponents.TRIM, a);
        h.carry(Items.IRON_BOOTS, DataComponents.TRIM, b);
        h.carry(Items.TURTLE_HELMET, DataComponents.TRIM, c);
        h.finish();
    }

    static void bundleContents(final InventoryOracle o) throws Exception {
        H h = new H(o, "hash_bundle_contents");
        var some = h.v(DataComponents.BUNDLE_CONTENTS, "[{\"id\":\"minecraft:stone\",\"count\":16},{\"id\":\"minecraft:diamond\","
            + "\"components\":{\"minecraft:custom_name\":\"Gem\"}},{\"id\":\"minecraft:iron_sword\",\"components\":{\"minecraft:damage\":10,"
            + "\"!minecraft:enchantable\":{}}}]");
        var one = h.v(DataComponents.BUNDLE_CONTENTS, "[{\"id\":\"minecraft:arrow\",\"count\":32}]");
        h.v(DataComponents.BUNDLE_CONTENTS, "[]");
        h.carry(Items.BUNDLE, DataComponents.BUNDLE_CONTENTS, some);
        h.carry(Items.DYED_BUNDLE.pick(net.minecraft.world.item.DyeColor.RED), DataComponents.BUNDLE_CONTENTS, one);
        h.finish();
    }

    static void container(final InventoryOracle o) throws Exception {
        H h = new H(o, "hash_container");
        var some = h.v(DataComponents.CONTAINER, "[{\"slot\":0,\"item\":{\"id\":\"minecraft:stone\",\"count\":64}},"
            + "{\"slot\":5,\"item\":{\"id\":\"minecraft:diamond_sword\",\"components\":{\"minecraft:enchantments\":{\"minecraft:sharpness\":2}}}},"
            + "{\"slot\":26,\"item\":{\"id\":\"minecraft:dirt\",\"count\":3}}]");
        var nested = h.v(DataComponents.CONTAINER, "[{\"slot\":1,\"item\":{\"id\":\"minecraft:bundle\",\"components\":{\"minecraft:bundle_contents\":"
            + "[{\"id\":\"minecraft:apple\"}]}}}]");
        h.v(DataComponents.CONTAINER, "[]");
        h.carry(Items.SHULKER_BOX, DataComponents.CONTAINER, some);
        h.carry(Items.DYED_SHULKER_BOX.pick(net.minecraft.world.item.DyeColor.BLUE), DataComponents.CONTAINER, nested);
        h.finish();
    }

    static void attributeModifiers(final InventoryOracle o) throws Exception {
        H h = new H(o, "hash_attribute_modifiers");
        var a = h.v(DataComponents.ATTRIBUTE_MODIFIERS, "[{\"type\":\"minecraft:attack_damage\",\"id\":\"minecraft:base_attack_damage\","
            + "\"amount\":7.5,\"operation\":\"add_value\",\"slot\":\"mainhand\"},{\"type\":\"minecraft:movement_speed\",\"id\":\"oracle:speed\","
            + "\"amount\":0.1,\"operation\":\"add_multiplied_base\",\"slot\":\"feet\"},{\"type\":\"minecraft:max_health\",\"id\":\"oracle:health\","
            + "\"amount\":-0.25,\"operation\":\"add_multiplied_total\",\"slot\":\"any\",\"display\":{\"type\":\"hidden\"}},"
            + "{\"type\":\"minecraft:armor\",\"id\":\"oracle:armor\",\"amount\":2.0,\"operation\":\"add_value\",\"slot\":\"armor\","
            + "\"display\":{\"type\":\"override\",\"value\":{\"text\":\"+2 armor\",\"color\":\"blue\"}}}]");
        var b = h.v(DataComponents.ATTRIBUTE_MODIFIERS, "[{\"type\":\"minecraft:luck\",\"id\":\"oracle:luck\",\"amount\":1.0,"
            + "\"operation\":\"add_value\",\"slot\":\"offhand\"}]");
        h.v(DataComponents.ATTRIBUTE_MODIFIERS, "[]");
        h.carry(Items.DIAMOND_SWORD, DataComponents.ATTRIBUTE_MODIFIERS, a);
        h.carry(Items.RABBIT_FOOT, DataComponents.ATTRIBUTE_MODIFIERS, b);
        h.carry(Items.IRON_SWORD, DataComponents.ATTRIBUTE_MODIFIERS, net.minecraft.world.item.component.ItemAttributeModifiers.EMPTY);
        h.finish();
    }

    static CompoundTag customTag() {
        CompoundTag tag = new CompoundTag();
        tag.putByte("byte", (byte) -3);
        tag.putShort("short", (short) 300);
        tag.putInt("int", 123456);
        tag.putLong("long", -9876543210L);
        tag.putFloat("float", 1.25F);
        tag.putDouble("double", -0.5);
        tag.putString("string", "text é");
        tag.putBoolean("flag", true);
        tag.put("bytes", new ByteArrayTag(new byte[] {1, -2, 3}));
        tag.put("ints", new IntArrayTag(new int[] {7, -8}));
        tag.put("longs", new LongArrayTag(new long[] {1L << 40}));
        ListTag list = new ListTag();
        list.add(StringTag.valueOf("a"));
        list.add(StringTag.valueOf("b"));
        tag.put("list", list);
        ListTag mixed = new ListTag();
        mixed.add(DoubleTag.valueOf(2.0));
        mixed.add(StringTag.valueOf("c"));
        tag.put("mixed", mixed);
        CompoundTag inner = new CompoundTag();
        inner.putInt("x", 1);
        inner.put("empty", new CompoundTag());
        tag.put("inner", inner);
        tag.put("empty_list", new ListTag());
        return tag;
    }

    static void allComponents(final InventoryOracle o) throws Exception {
        H h = new H(o, "hash_all_components");
        // the stacks: up to four components each
        List<Object[]> stacks = new ArrayList<>();
        stacks.add(new Object[] {Items.STONE,
            DataComponents.CUSTOM_DATA, h.v(DataComponents.CUSTOM_DATA, CustomData.of(customTag())),
            DataComponents.MAX_STACK_SIZE, h.v(DataComponents.MAX_STACK_SIZE, 16),
            DataComponents.UNBREAKABLE, h.v(DataComponents.UNBREAKABLE, Unit.INSTANCE),
            DataComponents.USE_EFFECTS, h.v(DataComponents.USE_EFFECTS, "{\"can_sprint\":true,\"interact_vibrations\":false,\"speed_multiplier\":0.5}")});
        stacks.add(new Object[] {Items.STICK,
            DataComponents.MAX_DAMAGE, h.v(DataComponents.MAX_DAMAGE, 500),
            DataComponents.MAX_STACK_SIZE, 1,
            DataComponents.MINIMUM_ATTACK_CHARGE, h.v(DataComponents.MINIMUM_ATTACK_CHARGE, 0.75F),
            DataComponents.DAMAGE_TYPE, h.v(DataComponents.DAMAGE_TYPE, "\"minecraft:arrow\"")});
        stacks.add(new Object[] {Items.STONE,
            DataComponents.ITEM_NAME, h.v(DataComponents.ITEM_NAME, "{\"text\":\"Name\",\"color\":\"gold\"}"),
            DataComponents.ITEM_MODEL, h.v(DataComponents.ITEM_MODEL, "\"minecraft:diamond\""),
            DataComponents.RARITY, h.v(DataComponents.RARITY, "\"epic\""),
            DataComponents.REPAIR_COST, h.v(DataComponents.REPAIR_COST, 7)});
        stacks.add(new Object[] {Items.DIAMOND_PICKAXE,
            DataComponents.CAN_PLACE_ON, h.v(DataComponents.CAN_PLACE_ON, "[{\"blocks\":\"minecraft:stone\"},{\"blocks\":\"#minecraft:logs\"},"
                + "{\"blocks\":\"minecraft:oak_stairs\",\"state\":{\"facing\":\"north\"}}]"),
            DataComponents.CAN_BREAK, h.v(DataComponents.CAN_BREAK, "{\"blocks\":[\"minecraft:dirt\",\"minecraft:grass_block\"]}"),
            DataComponents.CUSTOM_MODEL_DATA, h.v(DataComponents.CUSTOM_MODEL_DATA, "{\"floats\":[1.5,-2.0],\"flags\":[true,false],"
                + "\"strings\":[\"a\",\"b\"],\"colors\":[16711680,255]}"),
            DataComponents.TOOLTIP_DISPLAY, h.v(DataComponents.TOOLTIP_DISPLAY, "{\"hide_tooltip\":false,"
                + "\"hidden_components\":[\"minecraft:damage\",\"minecraft:enchantments\"]}")});
        stacks.add(new Object[] {Items.APPLE,
            DataComponents.ENCHANTMENT_GLINT_OVERRIDE, h.v(DataComponents.ENCHANTMENT_GLINT_OVERRIDE, false),
            DataComponents.FOOD, h.v(DataComponents.FOOD, "{\"nutrition\":6,\"saturation\":7.2,\"can_always_eat\":true}"),
            DataComponents.CONSUMABLE, h.proto(DataComponents.CONSUMABLE, Items.GOLDEN_APPLE),
            DataComponents.USE_REMAINDER, h.v(DataComponents.USE_REMAINDER, "{\"id\":\"minecraft:glass_bottle\",\"count\":3}")});
        stacks.add(new Object[] {Items.ARROW,
            DataComponents.INTANGIBLE_PROJECTILE, h.v(DataComponents.INTANGIBLE_PROJECTILE, Unit.INSTANCE),
            DataComponents.USE_COOLDOWN, h.v(DataComponents.USE_COOLDOWN, "{\"seconds\":2.5,\"cooldown_group\":\"minecraft:oracle\"}"),
            DataComponents.DAMAGE_RESISTANT, h.v(DataComponents.DAMAGE_RESISTANT, "{\"types\":\"#minecraft:is_explosion\"}")});
        stacks.add(new Object[] {Items.STICK,
            DataComponents.TOOL, h.proto(DataComponents.TOOL, Items.DIAMOND_PICKAXE),
            DataComponents.WEAPON, h.v(DataComponents.WEAPON, "{\"item_damage_per_attack\":2,\"disable_blocking_for_seconds\":5.0}"),
            DataComponents.ATTACK_RANGE, h.proto(DataComponents.ATTACK_RANGE, Items.WOODEN_SPEAR),
            DataComponents.ENCHANTABLE, h.v(DataComponents.ENCHANTABLE, "{\"value\":15}")});
        stacks.add(new Object[] {Items.STICK,
            DataComponents.EQUIPPABLE, h.v(DataComponents.EQUIPPABLE, "{\"slot\":\"chest\",\"equip_sound\":\"minecraft:item.armor.equip_iron\","
                + "\"asset_id\":\"minecraft:iron\",\"dispensable\":true,\"swappable\":true,\"damage_on_hurt\":true,"
                + "\"allowed_entities\":[\"minecraft:player\",\"minecraft:zombie\"]}"),
            DataComponents.REPAIRABLE, h.v(DataComponents.REPAIRABLE, "{\"items\":[\"minecraft:diamond\",\"minecraft:emerald\"]}"),
            DataComponents.GLIDER, h.v(DataComponents.GLIDER, Unit.INSTANCE),
            DataComponents.TOOLTIP_STYLE, h.v(DataComponents.TOOLTIP_STYLE, "\"minecraft:oracle\"")});
        h.proto(DataComponents.EQUIPPABLE, Items.ELYTRA);
        h.proto(DataComponents.EQUIPPABLE, Items.CARVED_PUMPKIN);
        stacks.add(new Object[] {Items.STICK,
            DataComponents.DEATH_PROTECTION, h.proto(DataComponents.DEATH_PROTECTION, Items.TOTEM_OF_UNDYING),
            DataComponents.BLOCKS_ATTACKS, h.proto(DataComponents.BLOCKS_ATTACKS, Items.SHIELD),
            DataComponents.PIERCING_WEAPON, h.proto(DataComponents.PIERCING_WEAPON, Items.WOODEN_SPEAR),
            DataComponents.KINETIC_WEAPON, h.proto(DataComponents.KINETIC_WEAPON, Items.WOODEN_SPEAR)});
        stacks.add(new Object[] {Items.STICK,
            DataComponents.ATTACK_ANIMATION, h.v(DataComponents.ATTACK_ANIMATION, "{\"type\":\"stab\",\"duration\":10}"),
            DataComponents.INTERACT_ANIMATION, h.v(DataComponents.INTERACT_ANIMATION, "{\"type\":\"none\",\"duration\":0}"),
            DataComponents.BLOCK_TRANSFORMER, h.proto(DataComponents.BLOCK_TRANSFORMER, Items.WOODEN_AXE),
            DataComponents.VILLAGER_FOOD, h.proto(DataComponents.VILLAGER_FOOD, Items.BREAD)});
        stacks.add(new Object[] {Items.BOOK,
            DataComponents.STORED_ENCHANTMENTS, h.v(DataComponents.STORED_ENCHANTMENTS, "{\"minecraft:protection\":4}"),
            DataComponents.DYE, h.v(DataComponents.DYE, "\"lime\""),
            DataComponents.MAP_ID, h.v(DataComponents.MAP_ID, new net.minecraft.world.level.saveddata.maps.MapId(42)),
            DataComponents.MAP_DECORATIONS, h.v(DataComponents.MAP_DECORATIONS, "{\"oracle\":{\"type\":\"minecraft:red_x\",\"x\":10.5,"
                + "\"z\":-3.0,\"rotation\":180.0}}")});
        stacks.add(new Object[] {Items.CROSSBOW,
            DataComponents.CHARGED_PROJECTILES, h.v(DataComponents.CHARGED_PROJECTILES, "[{\"id\":\"minecraft:arrow\"},"
                + "{\"id\":\"minecraft:firework_rocket\",\"components\":{\"minecraft:fireworks\":{\"flight_duration\":2}}}]"),
            DataComponents.POTION_DURATION_SCALE, h.v(DataComponents.POTION_DURATION_SCALE, 0.5F),
            DataComponents.SUSPICIOUS_STEW_EFFECTS, h.v(DataComponents.SUSPICIOUS_STEW_EFFECTS, "[{\"id\":\"minecraft:night_vision\","
                + "\"duration\":100},{\"id\":\"minecraft:weakness\"}]"),
            DataComponents.WRITABLE_BOOK_CONTENT, h.v(DataComponents.WRITABLE_BOOK_CONTENT, "{\"pages\":[\"first\",{\"raw\":\"second\","
                + "\"filtered\":\"s****d\"}]}")});
        stacks.add(new Object[] {Items.STICK,
            DataComponents.DEBUG_STICK_STATE, h.v(DataComponents.DEBUG_STICK_STATE, "{\"minecraft:oak_stairs\":\"facing\","
                + "\"minecraft:redstone_wire\":\"power\"}"),
            DataComponents.ENTITY_DATA, h.v(DataComponents.ENTITY_DATA, "{\"id\":\"minecraft:zombie\",\"Health\":5.0f,\"NoAI\":1b}"),
            DataComponents.BUCKET_ENTITY_DATA, h.v(DataComponents.BUCKET_ENTITY_DATA, "{\"Variant\":3,\"Health\":2.5f}"),
            DataComponents.BLOCK_ENTITY_DATA, h.v(DataComponents.BLOCK_ENTITY_DATA, "{\"id\":\"minecraft:furnace\",\"cooking_time_spent\":5s}")});
        stacks.add(new Object[] {Items.STICK,
            DataComponents.INSTRUMENT, h.v(DataComponents.INSTRUMENT, "\"minecraft:sing_goat_horn\""),
            DataComponents.PROVIDES_TRIM_MATERIAL, h.v(DataComponents.PROVIDES_TRIM_MATERIAL, "\"minecraft:emerald\""),
            DataComponents.OMINOUS_BOTTLE_AMPLIFIER, h.v(DataComponents.OMINOUS_BOTTLE_AMPLIFIER, "3"),
            DataComponents.JUKEBOX_PLAYABLE, h.v(DataComponents.JUKEBOX_PLAYABLE, "\"minecraft:pigstep\"")});
        stacks.add(new Object[] {Items.STICK,
            DataComponents.PROVIDES_BANNER_PATTERNS, h.v(DataComponents.PROVIDES_BANNER_PATTERNS, "\"#minecraft:pattern_item/creeper\""),
            DataComponents.RECIPES, h.v(DataComponents.RECIPES, "[\"minecraft:stick\",\"minecraft:torch\"]"),
            DataComponents.LODESTONE_TRACKER, h.v(DataComponents.LODESTONE_TRACKER, "{\"target\":{\"dimension\":\"minecraft:the_nether\","
                + "\"pos\":[10,64,-20]},\"tracked\":false}"),
            DataComponents.FIREWORK_EXPLOSION, h.v(DataComponents.FIREWORK_EXPLOSION, "{\"shape\":\"star\",\"colors\":[16711680],"
                + "\"fade_colors\":[255],\"has_trail\":true}")});
        h.v(DataComponents.PROVIDES_BANNER_PATTERNS, "[\"minecraft:creeper\",\"minecraft:skull\"]");
        h.v(DataComponents.LODESTONE_TRACKER, "{}");
        stacks.add(new Object[] {Items.PLAYER_HEAD,
            DataComponents.PROFILE, h.v(DataComponents.PROFILE, "{\"name\":\"oracle\",\"id\":[I;1,2,3,4],"
                + "\"properties\":[{\"name\":\"textures\",\"value\":\"abc\",\"signature\":\"sig\"}]}"),
            DataComponents.NOTE_BLOCK_SOUND, h.v(DataComponents.NOTE_BLOCK_SOUND, "\"minecraft:block.note_block.bell\""),
            DataComponents.BASE_COLOR, h.v(DataComponents.BASE_COLOR, "\"magenta\""),
            DataComponents.POT_DECORATIONS, h.v(DataComponents.POT_DECORATIONS, "{\"back\":{\"id\":\"minecraft:brick\"},\"left\":{\"id\":\"minecraft:angler_pottery_sherd\"},"
                + "\"right\":{\"id\":\"minecraft:brick\"},\"front\":{\"id\":\"minecraft:skull_pottery_sherd\"}}")});
        h.v(DataComponents.PROFILE, "\"Steve\"");
        h.v(DataComponents.PROFILE, "{\"name\":\"skin\",\"texture\":\"minecraft:entity/player/wide/steve\",\"model\":\"slim\"}");
        stacks.add(new Object[] {Items.BEEHIVE,
            DataComponents.BLOCK_STATE, h.v(DataComponents.BLOCK_STATE, "{\"facing\":\"east\",\"honey_level\":\"3\"}"),
            DataComponents.BEES, h.v(DataComponents.BEES, "[{\"entity_data\":{\"id\":\"minecraft:bee\",\"CustomName\":\"b\"},"
                + "\"ticks_in_hive\":20,\"min_ticks_in_hive\":600}]"),
            DataComponents.SULFUR_CUBE_CONTENT, h.v(DataComponents.SULFUR_CUBE_CONTENT, "{\"id\":\"minecraft:stone\",\"count\":1}"),
            DataComponents.LOCK, h.v(DataComponents.LOCK, "{\"items\":\"minecraft:diamond\",\"components\":{\"minecraft:custom_name\":\"key\"}}")});
        stacks.add(new Object[] {Items.CHEST,
            DataComponents.CONTAINER_LOOT, h.v(DataComponents.CONTAINER_LOOT, "{\"loot_table\":\"minecraft:chests/simple_dungeon\","
                + "\"seed\":123456789012L}"),
            DataComponents.BREAK_SOUND, h.v(DataComponents.BREAK_SOUND, "\"minecraft:block.glass.break\""),
            DataComponents.COMPOSTABLE, h.proto(DataComponents.COMPOSTABLE, Items.PUMPKIN_PIE),
            DataComponents.COOKING_FUEL, h.proto(DataComponents.COOKING_FUEL, Items.COAL)});
        stacks.add(new Object[] {Items.STICK,
            DataComponents.BREWING_FUEL, h.proto(DataComponents.BREWING_FUEL, Items.BLAZE_POWDER),
            DataComponents.MOB_VISIBILITY, h.proto(DataComponents.MOB_VISIBILITY, Items.CREEPER_HEAD),
            DataComponents.PROVIDES_POTTERY_PATTERN, h.v(DataComponents.PROVIDES_POTTERY_PATTERN, "\"minecraft:skull\""),
            DataComponents.WAXED, h.v(DataComponents.WAXED, Unit.INSTANCE)});
        stacks.add(new Object[] {Items.OAK_SIGN,
            DataComponents.SIGN_TEXT_FRONT, h.v(DataComponents.SIGN_TEXT_FRONT, "{\"messages\":[\"a\",{\"text\":\"b\",\"color\":\"red\"},\"\",\"\"],"
                + "\"color\":\"blue\",\"has_glowing_text\":true}"),
            DataComponents.SIGN_TEXT_BACK, h.v(DataComponents.SIGN_TEXT_BACK, "{\"messages\":[\"\",\"raw\",\"\",\"\"],"
                + "\"filtered_messages\":[\"\",\"r*w\",\"\",\"\"],\"color\":\"black\",\"has_glowing_text\":false}")});
        // entity variants
        stacks.add(new Object[] {Items.STICK,
            DataComponents.VILLAGER_VARIANT, h.v(DataComponents.VILLAGER_VARIANT, "\"minecraft:desert\""),
            DataComponents.WOLF_VARIANT, h.v(DataComponents.WOLF_VARIANT, "\"minecraft:ashen\""),
            DataComponents.WOLF_SOUND_VARIANT, h.v(DataComponents.WOLF_SOUND_VARIANT, "\"minecraft:angry\""),
            DataComponents.WOLF_COLLAR, h.v(DataComponents.WOLF_COLLAR, "\"red\"")});
        stacks.add(new Object[] {Items.STICK,
            DataComponents.FOX_VARIANT, h.v(DataComponents.FOX_VARIANT, "\"snow\""),
            DataComponents.SALMON_SIZE, h.v(DataComponents.SALMON_SIZE, "\"large\""),
            DataComponents.PARROT_VARIANT, h.v(DataComponents.PARROT_VARIANT, "\"blue\""),
            DataComponents.TROPICAL_FISH_PATTERN, h.v(DataComponents.TROPICAL_FISH_PATTERN, "\"sunstreak\"")});
        stacks.add(new Object[] {Items.STICK,
            DataComponents.TROPICAL_FISH_BASE_COLOR, h.v(DataComponents.TROPICAL_FISH_BASE_COLOR, "\"lime\""),
            DataComponents.TROPICAL_FISH_PATTERN_COLOR, h.v(DataComponents.TROPICAL_FISH_PATTERN_COLOR, "\"orange\""),
            DataComponents.MOOSHROOM_VARIANT, h.v(DataComponents.MOOSHROOM_VARIANT, "\"brown\""),
            DataComponents.RABBIT_VARIANT, h.v(DataComponents.RABBIT_VARIANT, "\"evil\"")});
        stacks.add(new Object[] {Items.STICK,
            DataComponents.PIG_VARIANT, h.v(DataComponents.PIG_VARIANT, "\"minecraft:cold\""),
            DataComponents.PIG_SOUND_VARIANT, h.v(DataComponents.PIG_SOUND_VARIANT, last(o, net.minecraft.core.registries.Registries.PIG_SOUND_VARIANT)),
            DataComponents.COW_VARIANT, h.v(DataComponents.COW_VARIANT, "\"minecraft:warm\""),
            DataComponents.COW_SOUND_VARIANT, h.v(DataComponents.COW_SOUND_VARIANT, last(o, net.minecraft.core.registries.Registries.COW_SOUND_VARIANT))});
        stacks.add(new Object[] {Items.STICK,
            DataComponents.CHICKEN_VARIANT, h.v(DataComponents.CHICKEN_VARIANT, "\"minecraft:cold\""),
            DataComponents.CHICKEN_SOUND_VARIANT, h.v(DataComponents.CHICKEN_SOUND_VARIANT,
                last(o, net.minecraft.core.registries.Registries.CHICKEN_SOUND_VARIANT)),
            DataComponents.ZOMBIE_NAUTILUS_VARIANT, h.v(DataComponents.ZOMBIE_NAUTILUS_VARIANT,
                last(o, net.minecraft.core.registries.Registries.ZOMBIE_NAUTILUS_VARIANT)),
            DataComponents.FROG_VARIANT, h.v(DataComponents.FROG_VARIANT, "\"minecraft:cold\"")});
        stacks.add(new Object[] {Items.STICK,
            DataComponents.HORSE_VARIANT, h.v(DataComponents.HORSE_VARIANT, "\"chestnut\""),
            DataComponents.PAINTING_VARIANT, h.v(DataComponents.PAINTING_VARIANT, "\"minecraft:kebab\""),
            DataComponents.LLAMA_VARIANT, h.v(DataComponents.LLAMA_VARIANT, "\"gray\""),
            DataComponents.AXOLOTL_VARIANT, h.v(DataComponents.AXOLOTL_VARIANT, "\"blue\"")});
        stacks.add(new Object[] {Items.STICK,
            DataComponents.CAT_VARIANT, h.v(DataComponents.CAT_VARIANT, "\"minecraft:all_black\""),
            DataComponents.CAT_SOUND_VARIANT, h.v(DataComponents.CAT_SOUND_VARIANT, last(o, net.minecraft.core.registries.Registries.CAT_SOUND_VARIANT)),
            DataComponents.CAT_COLLAR, h.v(DataComponents.CAT_COLLAR, "\"blue\""),
            DataComponents.SHEEP_COLOR, h.v(DataComponents.SHEEP_COLOR, "\"pink\"")});
        stacks.add(new Object[] {Items.STICK,
            DataComponents.SHULKER_COLOR, h.v(DataComponents.SHULKER_COLOR, "\"purple\""),
            DataComponents.CUSHION_COLOR, h.v(DataComponents.CUSHION_COLOR, "\"cyan\"")});
        // removed prototype components (HashedPatchMap removals)
        ItemStack noFood = new ItemStack(Items.APPLE);
        noFood.remove(DataComponents.FOOD);
        noFood.remove(DataComponents.CONSUMABLE);
        ItemStack noDamage = new ItemStack(Items.DIAMOND_SWORD);
        noDamage.remove(DataComponents.MAX_DAMAGE);
        noDamage.remove(DataComponents.DAMAGE);
        noDamage.remove(DataComponents.TOOLTIP_DISPLAY);
        for (Object[] spec : stacks) {
            Object[] rest = new Object[spec.length - 1];
            System.arraycopy(spec, 1, rest, 0, rest.length);
            h.carry(with((Item) spec[0], rest));
        }
        h.carry(noFood);
        h.carry(noDamage);
        h.finish();

        // every non-transient type has a value in some HASH trace
        StringBuilder missing = new StringBuilder();
        for (DataComponentType<?> type : BuiltInRegistries.DATA_COMPONENT_TYPE) {
            int id = BuiltInRegistries.DATA_COMPONENT_TYPE.getId(type);
            if (!type.isTransient() && !COVERED.get(id)) {
                missing.append(' ').append(BuiltInRegistries.DATA_COMPONENT_TYPE.getKey(type));
            }
        }
        if (!missing.isEmpty()) {
            throw new IllegalStateException("component types without a hash value:" + missing);
        }
    }

    /* the element of a synchronized registry with the greatest key, as JSON */
    static String last(final InventoryOracle o, final net.minecraft.resources.ResourceKey<? extends net.minecraft.core.Registry<?>> key) {
        return o.env.registries.lookupOrThrow(key).listElementIds()
            .map(k -> k.identifier().toString())
            .sorted()
            .reduce((a, b) -> b)
            .map(s -> "\"" + s + "\"")
            .orElseThrow();
    }
}
