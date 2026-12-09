/*
 * Expected values of tests/medium_gamemode_test.c (its GENERATED regions),
 * computed by Mojang 26.3 code and fastutil 8.5.18. Run by
 * tools/unit_oracle/gamemode/run.sh, compiled with
 * tools/inventory_oracle/OracleEnv.java (the vanilla data pack, a client
 * Level and a LocalPlayer stand-in); it only drives classes of the 26.3
 * classpath, no Mojang code is part of the repository.
 *
 * Regions, in the order of the test:
 * - ids: BuiltInRegistries.ITEM / MOB_EFFECT ids of the items and effects
 *   the test uses;
 * - orders: Int2ObjectOpenHashMap iteration orders (the order
 *   ServerboundContainerClickPacket writes its changed slots in);
 * - packets: serverbound packet bodies, each built with its Mojang
 *   constructor and encoded with its STREAM_CODEC;
 * - use_classes: the declaring class of Item.use per item, mapped to the
 *   Mc777GmUseClass the library models it with;
 * - throws: ItemStack.use of thrown items in a client-side player's hand,
 *   the stack left and the cooldown that follows, and the
 *   DataComponentPatch bytes of the patched stacks.
 *
 * Usage: java GamemodeUnitOracle <output file>
 */

import it.unimi.dsi.fastutil.ints.Int2ObjectMap;
import it.unimi.dsi.fastutil.ints.Int2ObjectOpenHashMap;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HexFormat;
import java.util.List;
import java.util.Locale;
import java.util.Optional;
import java.util.Random;
import java.util.Set;
import java.util.TreeSet;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Direction;
import net.minecraft.core.Holder;
import net.minecraft.core.component.DataComponentPatch;
import net.minecraft.core.component.DataComponents;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.network.HashedPatchMap;
import net.minecraft.network.HashedStack;
import net.minecraft.network.RegistryFriendlyByteBuf;
import net.minecraft.network.codec.StreamCodec;
import net.minecraft.network.protocol.game.ServerboundContainerButtonClickPacket;
import net.minecraft.network.protocol.game.ServerboundContainerClickPacket;
import net.minecraft.network.protocol.game.ServerboundContainerClosePacket;
import net.minecraft.network.protocol.game.ServerboundContainerSlotStateChangedPacket;
import net.minecraft.network.protocol.game.ServerboundPickItemFromBlockPacket;
import net.minecraft.network.protocol.game.ServerboundPickItemFromEntityPacket;
import net.minecraft.network.protocol.game.ServerboundPlayerActionPacket;
import net.minecraft.network.protocol.game.ServerboundRenameItemPacket;
import net.minecraft.network.protocol.game.ServerboundSelectTradePacket;
import net.minecraft.network.protocol.game.ServerboundSetBeaconPacket;
import net.minecraft.network.protocol.game.ServerboundSetCarriedItemPacket;
import net.minecraft.network.protocol.game.ServerboundSetCreativeModeSlotPacket;
import net.minecraft.network.protocol.game.ServerboundUseItemOnPacket;
import net.minecraft.network.protocol.game.ServerboundUseItemPacket;
import net.minecraft.resources.Identifier;
import net.minecraft.world.InteractionHand;
import net.minecraft.world.InteractionResult;
import net.minecraft.world.effect.MobEffect;
import net.minecraft.world.effect.MobEffects;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.inventory.ContainerInput;
import net.minecraft.world.item.BowItem;
import net.minecraft.world.item.BucketItem;
import net.minecraft.world.item.CrossbowItem;
import net.minecraft.world.item.EggItem;
import net.minecraft.world.item.EnderpearlItem;
import net.minecraft.world.item.ExperienceBottleItem;
import net.minecraft.world.item.FireworkRocketItem;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemCooldowns;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.ItemStackTemplate;
import net.minecraft.world.item.Items;
import net.minecraft.world.item.SnowballItem;
import net.minecraft.world.item.SpyglassItem;
import net.minecraft.world.item.ThrowablePotionItem;
import net.minecraft.world.item.TridentItem;
import net.minecraft.world.item.WindChargeItem;
import net.minecraft.world.item.component.Consumable;
import net.minecraft.world.item.component.UseCooldown;
import net.minecraft.world.item.component.UseRemainder;
import net.minecraft.world.level.ClipContext;
import net.minecraft.world.level.Level;
import net.minecraft.world.phys.BlockHitResult;
import net.minecraft.world.phys.Vec3;

public final class GamemodeUnitOracle {
    static final String TOOL = "tools/unit_oracle/gamemode/run.sh";

    final OracleEnv env;
    final StringBuilder out = new StringBuilder();

    GamemodeUnitOracle(final OracleEnv env) {
        this.env = env;
    }

    void begin(final String region) {
        this.out.append("/* ---- BEGIN GENERATED ").append(region).append(": ").append(TOOL).append(" ---- */\n");
    }

    void end(final String region) {
        this.out.append("/* ---- END GENERATED ").append(region).append(" ---- */\n");
    }

    // ---------------------------------------------------------------- ids

    void ids() {
        this.begin("ids");
        this.out.append("/* item registry ids of 26.3 (BuiltInRegistries.ITEM.getId) */\n");
        List<Item> items = new ArrayList<>(List.of(Items.STONE, Items.DIRT, Items.OAK_PLANKS, Items.DIAMOND, Items.DIAMOND_SWORD, Items.SNOWBALL,
            Items.EGG, Items.ENDER_PEARL, Items.WIND_CHARGE, Items.SHIELD));
        items.sort((a, b) -> Integer.compare(BuiltInRegistries.ITEM.getId(a), BuiltInRegistries.ITEM.getId(b)));
        for (Item item : items) {
            this.out.append("#define ITEM_").append(BuiltInRegistries.ITEM.getKey(item).getPath().toUpperCase(Locale.ROOT)).append(' ')
                .append(BuiltInRegistries.ITEM.getId(item)).append('\n');
        }
        this.out.append("/* MobEffect registry ids (BuiltInRegistries.MOB_EFFECT.getId) */\n");
        for (Holder<MobEffect> effect : List.of(MobEffects.SPEED, MobEffects.HASTE, MobEffects.REGENERATION)) {
            this.out.append("#define EFFECT_").append(BuiltInRegistries.MOB_EFFECT.getKey(effect.value()).getPath().toUpperCase(Locale.ROOT)).append(' ')
                .append(BuiltInRegistries.MOB_EFFECT.getId(effect.value())).append('\n');
        }
        this.end("ids");
    }

    // ------------------------------------------------------------- orders

    /* Key sets from java.util.Random(777): for each size, distinct keys
     * below max(91, size + 1) put in ascending order, then distinct keys
     * below 32768 put in shuffled order. The output is the order
     * ServerboundContainerClickPacket.changedSlots().forEach visits them. */
    void orders() {
        Random random = new Random(777L);
        int[] sizes = { 0, 1, 2, 3, 7, 12, 13, 23, 24, 25, 26, 40, 47, 48, 49, 50, 64, 89, 90, 96, 97, 100, 127, 128 };
        List<Integer> inputs = new ArrayList<>();
        List<Integer> outputs = new ArrayList<>();
        List<String> cases = new ArrayList<>();
        for (int size : sizes) {
            for (int variant = 0; variant < 2; variant++) {
                int bound = variant == 0 ? Math.max(91, size + 1) : 32768;
                TreeSet<Integer> distinct = new TreeSet<>();
                while (distinct.size() < size) {
                    distinct.add(random.nextInt(bound));
                }
                List<Integer> keys = new ArrayList<>(distinct);
                if (variant == 1) {
                    Collections.shuffle(keys, random);
                }
                Int2ObjectMap<HashedStack> changed = new Int2ObjectOpenHashMap<>();
                for (int key : keys) {
                    changed.put(key, HashedStack.EMPTY);
                }
                ServerboundContainerClickPacket packet = new ServerboundContainerClickPacket(0, 0, (short) 0, (byte) 0, ContainerInput.PICKUP, changed,
                    HashedStack.EMPTY);
                cases.add("{" + inputs.size() + ", " + keys.size() + "}");
                inputs.addAll(keys);
                packet.changedSlots().forEach((key, value) -> outputs.add(key));
            }
        }
        this.begin("orders");
        this.out.append("/* fastutil 8.5.18 Int2ObjectOpenHashMap: put order, then forEach order */\n");
        this.intArray("order_inputs", inputs);
        this.out.append('\n');
        this.intArray("order_outputs", outputs);
        this.out.append('\n');
        this.out.append("static const struct { size_t offset, count; } order_cases[").append(cases.size()).append("] = {\n    ")
            .append(String.join(", ", cases)).append("\n};\n");
        this.end("orders");
    }

    void intArray(final String name, final List<Integer> values) {
        this.out.append("static const int32_t ").append(name).append('[').append(values.size()).append("] = {\n");
        for (int i = 0; i < values.size(); i += 16) {
            this.out.append("    ");
            for (int value : values.subList(i, Math.min(values.size(), i + 16))) {
                this.out.append(value).append(',');
            }
            this.out.append('\n');
        }
        this.out.append("};\n");
    }

    // ------------------------------------------------------------ packets

    /* stacks of the click cases carry no component patch: nothing to hash */
    static final HashedPatchMap.HashGenerator NO_COMPONENTS = component -> {
        throw new IllegalStateException("unexpected component " + component);
    };

    <T> String encode(final StreamCodec<? super RegistryFriendlyByteBuf, T> codec, final T value) {
        RegistryFriendlyByteBuf buf = this.env.buffer(this.env.registries);
        codec.encode(buf, value);
        return HexFormat.of().formatHex(OracleEnv.bytes(buf));
    }

    void define(final String comment, final String name, final String hex) {
        this.out.append("/* ").append(comment).append(" */\n#define ").append(name);
        if (hex.length() <= 64) {
            this.out.append(" \"").append(hex).append("\"\n");
            return;
        }
        for (int i = 0; i < hex.length(); i += 64) {
            this.out.append(" \\\n    \"").append(hex, i, Math.min(hex.length(), i + 64)).append('"');
        }
        this.out.append('\n');
    }

    /* container_click as MultiPlayerGameMode.handleContainerInput builds it:
     * the changed slots put in the given order, the stacks as HashedStack */
    String click(final int containerId, final int stateId, final int slot, final int button, final ContainerInput input, final int[] slots,
        final ItemStack[] stacks, final ItemStack carried) {
        Int2ObjectMap<HashedStack> changed = new Int2ObjectOpenHashMap<>();
        for (int i = 0; i < slots.length; i++) {
            changed.put(slots[i], HashedStack.create(stacks[i], NO_COMPONENTS));
        }
        return this.encode(ServerboundContainerClickPacket.STREAM_CODEC, new ServerboundContainerClickPacket(containerId, stateId, (short) slot,
            (byte) button, input, changed, HashedStack.create(carried, NO_COMPONENTS)));
    }

    String action(final ServerboundPlayerActionPacket.Action action) {
        return this.encode(ServerboundPlayerActionPacket.STREAM_CODEC, new ServerboundPlayerActionPacket(action, BlockPos.ZERO, Direction.DOWN));
    }

    String useItem(final InteractionHand hand, final int sequence, final float yRot, final float xRot) {
        return this.encode(ServerboundUseItemPacket.STREAM_CODEC, new ServerboundUseItemPacket(hand, sequence, yRot, xRot));
    }

    String carried(final int slot) {
        return this.encode(ServerboundSetCarriedItemPacket.STREAM_CODEC, new ServerboundSetCarriedItemPacket(slot));
    }

    void packets() {
        ItemStack empty = ItemStack.EMPTY;
        this.begin("packets");
        this.out.append("/* serverbound packet bodies: the Mojang packet built as each comment says,\n"
            + " * encoded with its STREAM_CODEC (container_click stacks: HashedStack.create) */\n");

        this.define("container_click(0, 5, 36, 0, PICKUP, {36: empty}, stone x64)", "PK_CLICK_PICKUP",
            this.click(0, 5, 36, 0, ContainerInput.PICKUP, new int[] { 36 }, new ItemStack[] { empty }, new ItemStack(Items.STONE, 64)));
        this.define("container_click(3, 12, 2, 0, QUICK_MOVE, {2: empty, 54: oak_planks x64, 55: oak_planks x6}, empty)", "PK_CLICK_SHIFT",
            this.click(3, 12, 2, 0, ContainerInput.QUICK_MOVE, new int[] { 2, 54, 55 },
                new ItemStack[] { empty, new ItemStack(Items.OAK_PLANKS, 64), new ItemStack(Items.OAK_PLANKS, 6) }, empty));
        int[] drag = new int[30];
        ItemStack[] dragStacks = new ItemStack[30];
        for (int i = 0; i < drag.length; i++) {
            drag[i] = i;
            dragStacks[i] = new ItemStack(Items.DIRT, 2);
        }
        this.define("container_click(1, 32767, -999, 2, QUICK_CRAFT, {0..29: dirt x2}, dirt x4)", "PK_CLICK_DRAG",
            this.click(1, 32767, -999, 2, ContainerInput.QUICK_CRAFT, drag, dragStacks, new ItemStack(Items.DIRT, 4)));
        this.define("container_click(7, 0, 45, 40, SWAP, {36: empty, 45: shield}, empty)", "PK_CLICK_OFFHAND_SWAP",
            this.click(7, 0, 45, 40, ContainerInput.SWAP, new int[] { 36, 45 }, new ItemStack[] { empty, new ItemStack(Items.SHIELD, 1) }, empty));
        this.define("container_click(2, 100, -999, 0, PICKUP, {}, empty)", "PK_CLICK_OUTSIDE",
            this.click(2, 100, -999, 0, ContainerInput.PICKUP, new int[0], new ItemStack[0], empty));
        int[] all = new int[90];
        ItemStack[] allStacks = new ItemStack[90];
        for (int i = 0; i < all.length; i++) {
            all[i] = i;
            allStacks[i] = i % 3 == 0 ? empty : new ItemStack(Items.DIAMOND, 1 + i % 64);
        }
        this.define("container_click(9, 300, 10, -1, PICKUP_ALL, {i: i % 3 == 0 ? empty : diamond x(1 + i % 64) for i in 0..89}, diamond x64)",
            "PK_CLICK_CHEST_ALL", this.click(9, 300, 10, -1, ContainerInput.PICKUP_ALL, all, allStacks, new ItemStack(Items.DIAMOND, 64)));

        this.define("container_button_click(5, 2)", "PK_BUTTON_CLICK_5_2",
            this.encode(ServerboundContainerButtonClickPacket.STREAM_CODEC, new ServerboundContainerButtonClickPacket(5, 2)));
        this.define("container_button_click(200, 104)", "PK_BUTTON_CLICK_200_104",
            this.encode(ServerboundContainerButtonClickPacket.STREAM_CODEC, new ServerboundContainerButtonClickPacket(200, 104)));
        this.define("container_close(0)", "PK_CONTAINER_CLOSE_0",
            this.encode(ServerboundContainerClosePacket.STREAM_CODEC, new ServerboundContainerClosePacket(0)));
        this.define("container_close(130)", "PK_CONTAINER_CLOSE_130",
            this.encode(ServerboundContainerClosePacket.STREAM_CODEC, new ServerboundContainerClosePacket(130)));
        this.define("container_slot_state_changed(4, 7, true)", "PK_SLOT_STATE_4_7_TRUE",
            this.encode(ServerboundContainerSlotStateChangedPacket.STREAM_CODEC, new ServerboundContainerSlotStateChangedPacket(4, 7, true)));
        this.define("container_slot_state_changed(0, 1, false)", "PK_SLOT_STATE_0_1_FALSE",
            this.encode(ServerboundContainerSlotStateChangedPacket.STREAM_CODEC, new ServerboundContainerSlotStateChangedPacket(0, 1, false)));
        this.define("pick_item_from_block((12, -60, -345), true)", "PK_PICK_BLOCK",
            this.encode(ServerboundPickItemFromBlockPacket.STREAM_CODEC, new ServerboundPickItemFromBlockPacket(new BlockPos(12, -60, -345), true)));
        this.define("pick_item_from_block((33554431, 2047, -33554432), false)", "PK_PICK_BLOCK_LIMITS",
            this.encode(ServerboundPickItemFromBlockPacket.STREAM_CODEC,
                new ServerboundPickItemFromBlockPacket(new BlockPos(33554431, 2047, -33554432), false)));
        this.define("pick_item_from_block((40000000, -3000, 2147483647), true)", "PK_PICK_BLOCK_WRAP",
            this.encode(ServerboundPickItemFromBlockPacket.STREAM_CODEC,
                new ServerboundPickItemFromBlockPacket(new BlockPos(40000000, -3000, 2147483647), true)));
        this.define("pick_item_from_entity(1234, false)", "PK_PICK_ENTITY",
            this.encode(ServerboundPickItemFromEntityPacket.STREAM_CODEC, new ServerboundPickItemFromEntityPacket(1234, false)));
        this.define("pick_item_from_entity(-7, true)", "PK_PICK_ENTITY_NEGATIVE",
            this.encode(ServerboundPickItemFromEntityPacket.STREAM_CODEC, new ServerboundPickItemFromEntityPacket(-7, true)));
        for (ServerboundPlayerActionPacket.Action action : List.of(ServerboundPlayerActionPacket.Action.DROP_ALL_ITEMS,
            ServerboundPlayerActionPacket.Action.DROP_ITEM, ServerboundPlayerActionPacket.Action.RELEASE_USE_ITEM,
            ServerboundPlayerActionPacket.Action.SWAP_ITEM_WITH_OFFHAND)) {
            this.define("player_action(" + action.name() + ", BlockPos.ZERO, DOWN)", "PK_ACTION_" + action.name(), this.action(action));
        }
        for (int slot : new int[] { 0, 1, 3, 4, 8 }) {
            this.define("set_carried_item(" + slot + ")", "PK_SET_CARRIED_ITEM_" + slot, this.carried(slot));
        }
        this.define("use_item(MAIN_HAND, 1, 90.5F, -12.25F)", "PK_USE_ITEM_MAIN_1", this.useItem(InteractionHand.MAIN_HAND, 1, 90.5F, -12.25F));
        this.define("use_item(MAIN_HAND, 2, 90.5F, -12.25F)", "PK_USE_ITEM_MAIN_2", this.useItem(InteractionHand.MAIN_HAND, 2, 90.5F, -12.25F));
        this.define("use_item(MAIN_HAND, 3, 90.5F, -12.25F)", "PK_USE_ITEM_MAIN_3", this.useItem(InteractionHand.MAIN_HAND, 3, 90.5F, -12.25F));
        this.define("use_item(OFF_HAND, 4, 90.5F, -12.25F)", "PK_USE_ITEM_OFF_4", this.useItem(InteractionHand.OFF_HAND, 4, 90.5F, -12.25F));
        this.define("use_item(OFF_HAND, 2, -179.9F, 89.0F)", "PK_USE_ITEM_OFF_2_TURNED", this.useItem(InteractionHand.OFF_HAND, 2, -179.9F, 89.0F));
        this.define("use_item(MAIN_HAND, 300, 0.0F, -0.0F)", "PK_USE_ITEM_MAIN_300", this.useItem(InteractionHand.MAIN_HAND, 300, 0.0F, -0.0F));
        this.define("use_item_on(MAIN_HAND, hit (10.5, 65.0, -4.25) UP at (10, 64, -5), 3)", "PK_USE_ITEM_ON_MAIN",
            this.encode(ServerboundUseItemOnPacket.STREAM_CODEC, new ServerboundUseItemOnPacket(InteractionHand.MAIN_HAND,
                new BlockHitResult(new Vec3(10.5, 65.0, -4.25), Direction.UP, new BlockPos(10, 64, -5), false), 3)));
        this.define("use_item_on(OFF_HAND, hit (-0.30000001192092896, 70.875, 1000.1) WEST at (-1, 70, 1000), inside, world border, 129)",
            "PK_USE_ITEM_ON_OFF", this.encode(ServerboundUseItemOnPacket.STREAM_CODEC, new ServerboundUseItemOnPacket(InteractionHand.OFF_HAND,
                new BlockHitResult(new Vec3(-0.30000001192092896, 70.875, 1000.1), Direction.WEST, new BlockPos(-1, 70, 1000), true, true), 129)));
        this.define("rename_item(\"Foo\")", "PK_RENAME_FOO",
            this.encode(ServerboundRenameItemPacket.STREAM_CODEC, new ServerboundRenameItemPacket("Foo")));
        this.define("rename_item(\"\")", "PK_RENAME_EMPTY", this.encode(ServerboundRenameItemPacket.STREAM_CODEC, new ServerboundRenameItemPacket("")));
        this.define("rename_item(\"\\u00dcn\\u00efc\\u00f8d\\u00e9 \\u2713\")", "PK_RENAME_UTF8",
            this.encode(ServerboundRenameItemPacket.STREAM_CODEC, new ServerboundRenameItemPacket("\u00dcn\u00efc\u00f8d\u00e9 \u2713")));
        this.define("select_trade(2)", "PK_SELECT_TRADE_2", this.encode(ServerboundSelectTradePacket.STREAM_CODEC, new ServerboundSelectTradePacket(2)));
        this.define("select_trade(300)", "PK_SELECT_TRADE_300",
            this.encode(ServerboundSelectTradePacket.STREAM_CODEC, new ServerboundSelectTradePacket(300)));
        this.define("set_beacon(speed, none)", "PK_SET_BEACON_SPEED",
            this.encode(ServerboundSetBeaconPacket.STREAM_CODEC, new ServerboundSetBeaconPacket(Optional.of(MobEffects.SPEED), Optional.empty())));
        this.define("set_beacon(haste, regeneration)", "PK_SET_BEACON_HASTE_REGENERATION",
            this.encode(ServerboundSetBeaconPacket.STREAM_CODEC,
                new ServerboundSetBeaconPacket(Optional.of(MobEffects.HASTE), Optional.of(MobEffects.REGENERATION))));
        this.define("set_beacon(none, none)", "PK_SET_BEACON_NONE",
            this.encode(ServerboundSetBeaconPacket.STREAM_CODEC, new ServerboundSetBeaconPacket(Optional.empty(), Optional.empty())));
        this.define("set_creative_mode_slot(36, stone x1)", "PK_CREATIVE_SLOT_36_STONE",
            this.encode(ServerboundSetCreativeModeSlotPacket.STREAM_CODEC, new ServerboundSetCreativeModeSlotPacket(36, new ItemStack(Items.STONE, 1))));
        this.define("set_creative_mode_slot(-1, diamond_sword x1)", "PK_CREATIVE_DROP_DIAMOND_SWORD",
            this.encode(ServerboundSetCreativeModeSlotPacket.STREAM_CODEC,
                new ServerboundSetCreativeModeSlotPacket(-1, new ItemStack(Items.DIAMOND_SWORD, 1))));
        this.define("set_creative_mode_slot(45, empty)", "PK_CREATIVE_SLOT_45_EMPTY",
            this.encode(ServerboundSetCreativeModeSlotPacket.STREAM_CODEC, new ServerboundSetCreativeModeSlotPacket(45, ItemStack.EMPTY)));
        this.end("packets");
    }

    // -------------------------------------------------------- use classes

    /* Plain Item.use items checked besides every 40th one: block items with
     * their own class, food, armor, potions, maps, shields, spears, ... */
    static final Set<String> PLAIN_PICKS = Set.of("oak_sapling", "snow_block", "carved_pumpkin", "dragon_egg", "turtle_egg", "sniffer_egg", "elytra",
        "apple", "arrow", "diamond_helmet", "powder_snow_bucket", "milk_bucket", "book", "filled_map", "potion", "mace", "enchanted_book",
        "spectral_arrow", "tipped_arrow", "shield", "wooden_spear", "totem_of_undying", "music_disc_13", "honey_bottle", "ominous_bottle");

    /* the Mc777GmUseClass of an item: what api.c models each declaring
     * class of Item.use as */
    static String useClass(final Item item) throws NoSuchMethodException {
        Class<?> declaring = item.getClass().getMethod("use", Level.class, Player.class, InteractionHand.class).getDeclaringClass();
        if (declaring == Item.class) {
            return "MC777_GM_USE_ITEM";
        }
        if (declaring == BowItem.class) {
            return "MC777_GM_USE_BOW";
        }
        if (declaring == CrossbowItem.class) {
            return "MC777_GM_USE_CROSSBOW";
        }
        if (declaring == TridentItem.class) {
            return "MC777_GM_USE_TRIDENT";
        }
        if (declaring == SpyglassItem.class) {
            return "MC777_GM_USE_SPYGLASS";
        }
        if (declaring == FireworkRocketItem.class) {
            return "MC777_GM_USE_FIREWORK";
        }
        // a bucket holding a fluid does not pick fluids up (ClipContext.Fluid.NONE)
        if (declaring == BucketItem.class && ((BucketItem) item).getFluidContext() == ClipContext.Fluid.NONE) {
            return "MC777_GM_USE_FILLED_BUCKET";
        }
        if (declaring == SnowballItem.class || declaring == EggItem.class || declaring == EnderpearlItem.class
            || declaring == ExperienceBottleItem.class || ThrowablePotionItem.class.isAssignableFrom(declaring) || declaring == WindChargeItem.class) {
            return "MC777_GM_USE_THROWABLE";
        }
        return "MC777_GM_USE_UNMODELLED";
    }

    /* every item whose class overrides Item.use, in registry order, then
     * the PLAIN_PICKS and every 40th plain item, each in registry order */
    void useClasses() throws NoSuchMethodException {
        List<String> overrides = new ArrayList<>();
        List<String> picks = new ArrayList<>();
        List<String> plain = new ArrayList<>();
        for (Item item : BuiltInRegistries.ITEM) {
            String key = BuiltInRegistries.ITEM.getKey(item).toString();
            String use = useClass(item);
            String line = "    {\"" + key + "\", " + use + "},\n";
            if (!use.equals("MC777_GM_USE_ITEM")) {
                overrides.add(line);
                continue;
            }
            if (PLAIN_PICKS.contains(BuiltInRegistries.ITEM.getKey(item).getPath())) {
                picks.add(line);
            }
            plain.add(line);
        }
        List<String> rows = new ArrayList<>(overrides);
        rows.addAll(picks);
        for (int i = 0; i < plain.size(); i += 40) {
            rows.add(plain.get(i));
        }
        this.begin("use_classes");
        this.out.append("/* Item.use declaring class of 26.3 items (").append(TOOL).append("): every override and a sample of plain Item.use */\n");
        this.out.append("static const struct { const char *key; Mc777GmUseClass use; } use_classes[").append(rows.size()).append("] = {\n");
        rows.forEach(this.out::append);
        this.out.append("};\n");
        this.end("use_classes");
    }

    // ------------------------------------------------------------- throws

    /* One case: its comment, the stack's patch when it has one (NAME_PATCH),
     * then the item part of MultiPlayerGameMode.useItem for the main hand
     * of a new client-side player: ItemStack.use, after which the hand holds
     * the stack a Success names (or what the use left there). NAME_COUNT is
     * the count left in the hand; NAME_COOLDOWN, when asked for, the
     * ItemCooldowns.tick calls until isOnCooldown(stack before the use) is
     * false (at most 100). */
    void throwOnce(final String name, final String comment, final ItemStack stack, final boolean infiniteMaterials, final boolean cooldown) {
        this.out.append("/* ").append(comment).append(" */\n");
        if (!stack.getComponentsPatch().isEmpty()) {
            this.out.append("#define THROW_").append(name).append("_PATCH \"")
                .append(this.encode(DataComponentPatch.STREAM_CODEC, stack.getComponentsPatch())).append("\"\n");
        }
        OracleEnv.ClientWorld level = new OracleEnv.ClientWorld(this.env);
        OracleEnv.LocalPlayerStandIn player = new OracleEnv.LocalPlayerStandIn(level);
        player.getAbilities().instabuild = infiniteMaterials;
        ItemStack before = stack.copy();
        player.setItemInHand(InteractionHand.MAIN_HAND, stack);
        ItemStack held = player.getItemInHand(InteractionHand.MAIN_HAND);
        InteractionResult result = held.use(level, player, InteractionHand.MAIN_HAND);
        ItemStack left = player.getItemInHand(InteractionHand.MAIN_HAND);
        if (result instanceof InteractionResult.Success success && success.heldItemTransformedTo() != null) {
            left = success.heldItemTransformedTo();
        }
        if (left != held) {
            player.setItemInHand(InteractionHand.MAIN_HAND, left);
        }
        this.out.append("#define THROW_").append(name).append("_COUNT ").append(player.getItemInHand(InteractionHand.MAIN_HAND).getCount()).append('\n');
        if (cooldown) {
            ItemCooldowns cooldowns = player.getCooldowns();
            int ticks = 0;
            while (cooldowns.isOnCooldown(before) && ticks < 100) {
                cooldowns.tick();
                ticks++;
            }
            this.out.append("#define THROW_").append(name).append("_COOLDOWN ").append(ticks).append('\n');
        }
    }

    void throwsRegion() {
        this.begin("throws");
        this.out.append("/* ItemStack.use of thrown items in a client-side player's main hand\n"
            + " * (MultiPlayerGameMode.useItem's setItemInHand): the count left in the\n"
            + " * hand (_COUNT) and the ItemCooldowns.tick calls until\n"
            + " * isOnCooldown(stackBeforeUse) is false (_COOLDOWN); _PATCH is the\n"
            + " * stack's DataComponentPatch.STREAM_CODEC bytes */\n");
        this.throwOnce("EGG_X16", "egg x16", new ItemStack(Items.EGG, 16), false, true);
        this.throwOnce("ENDER_PEARL_X1", "ender_pearl x1", new ItemStack(Items.ENDER_PEARL, 1), false, true);
        this.throwOnce("ENDER_PEARL_X2_INFINITE", "ender_pearl x2, infinite materials", new ItemStack(Items.ENDER_PEARL, 2), true, true);
        this.throwOnce("WIND_CHARGE_X5", "wind_charge x5", new ItemStack(Items.WIND_CHARGE, 5), false, true);
        ItemStack group = new ItemStack(Items.SNOWBALL, 2);
        group.set(DataComponents.USE_COOLDOWN, new UseCooldown(0.33F, Optional.of(Identifier.parse("test:snow"))));
        this.throwOnce("SNOWBALL_GROUP", "snowball x2, use_cooldown 0.33 s in group test:snow", group, false, true);
        ItemStack consumable = new ItemStack(Items.ENDER_PEARL, 2);
        consumable.set(DataComponents.CONSUMABLE, Consumable.builder().consumeSeconds(1.0F).build());
        this.throwOnce("ENDER_PEARL_CONSUMABLE", "ender_pearl x2, a consumable of 1 s", consumable, false, true);
        ItemStack remainder = new ItemStack(Items.SNOWBALL, 2);
        remainder.set(DataComponents.USE_REMAINDER, new UseRemainder(new ItemStackTemplate(Items.STONE)));
        this.throwOnce("SNOWBALL_REMAINDER", "snowball x2, use_remainder stone, infinite materials", remainder, true, false);
        this.end("throws");
    }

    // ---------------------------------------------------------------- main

    public static void main(final String[] args) throws Exception {
        if (args.length != 1) {
            throw new IllegalArgumentException("usage: GamemodeUnitOracle <output file>");
        }
        GamemodeUnitOracle oracle = new GamemodeUnitOracle(OracleEnv.load());
        oracle.ids();
        oracle.orders();
        oracle.packets();
        oracle.useClasses();
        oracle.throwsRegion();
        Files.writeString(Path.of(args[0]), oracle.out.toString(), StandardCharsets.UTF_8);
    }
}
