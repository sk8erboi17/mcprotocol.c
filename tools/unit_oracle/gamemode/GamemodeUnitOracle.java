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
 *   DataComponentPatch bytes of the patched stacks;
 * - uses: ItemStack.use of the other Item.use overrides the library models
 *   (firework rocket, fishing rod, empty map, food on a stick, books, ender
 *   eye, goat horn, empty bucket, glass bottle, boats, spawn eggs), as a
 *   table of cases: the stack used and the scene around the player, the
 *   InteractionResult, the stack left and the cooldown that follows; and
 *   Item.getPlayerPOVHitResult in those scenes;
 * - consume: the uses that end in Consumable.onConsume or leave more than
 *   a count behind (a consumable without a duration, an equippable in a
 *   stack, use_remainder), and Player.handleEntityEvent(9), the server's
 *   order to finish the item in use: the hand, the food, the effects, the
 *   rest of the inventory.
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
import java.util.HashMap;
import java.util.HexFormat;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Optional;
import java.util.Random;
import java.util.Set;
import java.util.TreeSet;
import java.util.UUID;
import java.util.function.BooleanSupplier;
import java.util.function.Consumer;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Direction;
import net.minecraft.core.Holder;
import net.minecraft.core.Registry;
import net.minecraft.core.RegistrySynchronization;
import net.minecraft.core.component.DataComponentPatch;
import net.minecraft.core.component.DataComponents;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.core.registries.Registries;
import net.minecraft.network.HashedPatchMap;
import net.minecraft.network.HashedStack;
import net.minecraft.network.RegistryFriendlyByteBuf;
import net.minecraft.network.chat.Component;
import net.minecraft.network.codec.StreamCodec;
import net.minecraft.network.protocol.configuration.ClientboundRegistryDataPacket;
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
import net.minecraft.resources.ResourceKey;
import net.minecraft.sounds.SoundEvents;
import net.minecraft.util.AbortableIterationConsumer;
import net.minecraft.world.InteractionHand;
import net.minecraft.world.InteractionResult;
import net.minecraft.world.effect.MobEffect;
import net.minecraft.world.effect.MobEffects;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.inventory.ContainerInput;
import net.minecraft.world.item.BoatItem;
import net.minecraft.world.item.BottleItem;
import net.minecraft.world.item.BowItem;
import net.minecraft.world.item.BucketItem;
import net.minecraft.world.item.CrossbowItem;
import net.minecraft.world.item.EggItem;
import net.minecraft.world.item.EmptyMapItem;
import net.minecraft.world.item.EnderEyeItem;
import net.minecraft.world.item.EnderpearlItem;
import net.minecraft.world.item.ExperienceBottleItem;
import net.minecraft.world.item.FireworkRocketItem;
import net.minecraft.world.item.FishingRodItem;
import net.minecraft.world.item.FoodOnAStickItem;
import net.minecraft.world.item.Instrument;
import net.minecraft.world.item.InstrumentItem;
import net.minecraft.world.item.Instruments;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemCooldowns;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.ItemStackTemplate;
import net.minecraft.world.item.Items;
import net.minecraft.world.item.KnowledgeBookItem;
import net.minecraft.world.item.SnowballItem;
import net.minecraft.world.item.SpawnEggItem;
import net.minecraft.world.item.SpyglassItem;
import net.minecraft.world.item.ThrowablePotionItem;
import net.minecraft.world.item.alchemy.PotionContents;
import net.minecraft.world.item.alchemy.Potions;
import net.minecraft.world.item.TridentItem;
import net.minecraft.world.item.WindChargeItem;
import net.minecraft.world.item.WrittenBookItem;
import net.minecraft.world.item.component.Consumable;
import net.minecraft.world.item.component.InstrumentComponent;
import net.minecraft.world.item.component.UseCooldown;
import net.minecraft.world.item.component.UseRemainder;
import net.minecraft.world.item.context.UseOnContext;
import net.minecraft.world.level.BlockGetter;
import net.minecraft.world.level.ChunkPos;
import net.minecraft.world.level.ClipContext;
import net.minecraft.world.level.Level;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.Blocks;
import net.minecraft.world.level.block.EndPortalFrameBlock;
import net.minecraft.world.level.block.LiquidBlock;
import net.minecraft.world.level.block.SlabBlock;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.block.state.properties.BlockStateProperties;
import net.minecraft.world.level.block.state.properties.SlabType;
import net.minecraft.world.level.dimension.BuiltinDimensionTypes;
import net.minecraft.world.level.dimension.DimensionType;
import net.minecraft.world.level.chunk.ChunkAccess;
import net.minecraft.world.level.chunk.ChunkSource;
import net.minecraft.world.level.chunk.LevelChunk;
import net.minecraft.world.level.chunk.status.ChunkStatus;
import net.minecraft.world.level.entity.EntityTypeTest;
import net.minecraft.world.level.entity.LevelEntityGetter;
import net.minecraft.world.level.lighting.LevelLightEngine;
import net.minecraft.world.phys.AABB;
import net.minecraft.world.phys.BlockHitResult;
import net.minecraft.world.phys.HitResult;
import net.minecraft.world.phys.shapes.CollisionContext;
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
        if (declaring == FishingRodItem.class) {
            return "MC777_GM_USE_FISHING_ROD";
        }
        if (declaring == EmptyMapItem.class) {
            return "MC777_GM_USE_EMPTY_MAP";
        }
        if (declaring == FoodOnAStickItem.class) {
            return "MC777_GM_USE_FOOD_ON_A_STICK";
        }
        if (declaring == KnowledgeBookItem.class) {
            return "MC777_GM_USE_KNOWLEDGE_BOOK";
        }
        // WritableBookItem.use is WrittenBookItem.use: openItemGui, the stat, SUCCESS
        if (declaring == WrittenBookItem.class || declaring == net.minecraft.world.item.WritableBookItem.class) {
            return "MC777_GM_USE_WRITTEN_BOOK";
        }
        if (declaring == EnderEyeItem.class) {
            return "MC777_GM_USE_ENDER_EYE";
        }
        if (declaring == InstrumentItem.class) {
            return "MC777_GM_USE_INSTRUMENT";
        }
        // an empty bucket picks fluids up (ClipContext.Fluid.SOURCE_ONLY)
        if (declaring == BucketItem.class && ((BucketItem) item).getFluidContext() == ClipContext.Fluid.SOURCE_ONLY) {
            return "MC777_GM_USE_EMPTY_BUCKET";
        }
        if (declaring == BottleItem.class) {
            return "MC777_GM_USE_BOTTLE";
        }
        if (declaring == BoatItem.class) {
            return "MC777_GM_USE_BOAT";
        }
        if (declaring == SpawnEggItem.class) {
            return "MC777_GM_USE_SPAWN_EGG";
        }
        if (declaring == net.minecraft.world.item.PlaceOnWaterBlockItem.class) {
            return "MC777_GM_USE_PLACE_ON_WATER";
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

    // --------------------------------------------------------------- uses

    /* The chunk source of an arena of empty columns around the origin:
     * ClientChunkCache's role for Level.getBlockState and Level.clip. */
    static final class Arena extends ChunkSource {
        final OracleEnv.ClientWorld level;
        final Map<Long, LevelChunk> chunks = new HashMap<>();
        final LevelLightEngine light;

        Arena(final OracleEnv env) {
            this(env, BuiltinDimensionTypes.OVERWORLD);
        }

        Arena(final OracleEnv env, final ResourceKey<DimensionType> dimensionType) {
            this.level = new OracleEnv.ClientWorld(env, dimensionType);
            this.level.chunkSource = this;
            this.level.entityGetter = new NoEntities();
            for (int x = -2; x <= 1; x++) {
                for (int z = -2; z <= 1; z++) {
                    LevelChunk chunk = new LevelChunk(this.level, new ChunkPos(x, z));
                    chunk.initializeLightSources();
                    this.chunks.put(ChunkPos.pack(x, z), chunk);
                }
            }
            this.light = new LevelLightEngine(this, true, this.level.dimensionType().hasSkyLight());
        }

        void setBlock(final BlockPos pos, final BlockState state) {
            this.chunks.get(ChunkPos.pack(pos.getX() >> 4, pos.getZ() >> 4)).setBlockState(pos, state, 19);
        }

        @Override
        public ChunkAccess getChunk(final int x, final int z, final ChunkStatus targetStatus, final boolean loadOrGenerate) {
            return this.chunks.get(ChunkPos.pack(x, z));
        }

        @Override
        public void tick(final BooleanSupplier haveTime, final boolean tickChunks) {
        }

        @Override
        public String gatherStats() {
            return "";
        }

        @Override
        public int getLoadedChunksCount() {
            return this.chunks.size();
        }

        @Override
        public LevelLightEngine getLightEngine() {
            return this.light;
        }

        @Override
        public BlockGetter getLevel() {
            return this.level;
        }
    }

    /* ClientLevel.getEntities of a level that tracks no entity (BottleItem.use
     * looks for area effect clouds around the player). */
    static final class NoEntities implements LevelEntityGetter<Entity> {
        @Override
        public Entity get(final int id) {
            return null;
        }

        @Override
        public Entity get(final UUID id) {
            return null;
        }

        @Override
        public Iterable<Entity> getAll() {
            return List.of();
        }

        @Override
        public <U extends Entity> void get(final EntityTypeTest<Entity, U> type, final AbortableIterationConsumer<U> consumer) {
        }

        @Override
        public void get(final AABB bb, final Consumer<Entity> output) {
        }

        @Override
        public <U extends Entity> void get(final EntityTypeTest<Entity, U> type, final AABB bb, final AbortableIterationConsumer<U> consumer) {
        }
    }

    /* the entities of a level: the local player and what a case adds */
    static final class SomeEntities implements LevelEntityGetter<Entity> {
        final List<Entity> list = new ArrayList<>();

        @Override
        public Entity get(final int id) {
            for (Entity entity : this.list) {
                if (entity.getId() == id) {
                    return entity;
                }
            }
            return null;
        }

        @Override
        public Entity get(final UUID id) {
            for (Entity entity : this.list) {
                if (entity.getUUID().equals(id)) {
                    return entity;
                }
            }
            return null;
        }

        @Override
        public Iterable<Entity> getAll() {
            return this.list;
        }

        @Override
        public <U extends Entity> void get(final EntityTypeTest<Entity, U> type, final AbortableIterationConsumer<U> consumer) {
            for (Entity entity : this.list) {
                U cast = type.tryCast(entity);
                if (cast != null && consumer.accept(cast).shouldAbort()) {
                    return;
                }
            }
        }

        // EntitySection.getEntities: entity.getBoundingBox().intersects(bb)
        @Override
        public void get(final AABB bb, final Consumer<Entity> output) {
            for (Entity entity : this.list) {
                if (entity.getBoundingBox().intersects(bb)) {
                    output.accept(entity);
                }
            }
        }

        @Override
        public <U extends Entity> void get(final EntityTypeTest<Entity, U> type, final AABB bb, final AbortableIterationConsumer<U> consumer) {
            for (Entity entity : this.list) {
                U cast = type.tryCast(entity);
                if (cast != null && entity.getBoundingBox().intersects(bb) && consumer.accept(cast).shouldAbort()) {
                    return;
                }
            }
        }
    }

    final List<String> boatRows = new ArrayList<>();

    /* One row of boat_cases: BoatItem.use (through ItemStack.use) of the
     * main hand of a new client-side player in the scene, in a level whose
     * entities are that player and, when a type is given, one new entity of
     * that type at a position: the InteractionResult, the item and count
     * left in the hand and the cooldown ticks. */
    void boatOnce(final String comment, final ItemStack stack, final boolean infiniteMaterials, final Scene scene,
        final net.minecraft.world.entity.EntityType<?> other, final double x, final double y, final double z) {
        this.boatOnce(comment, stack, infiniteMaterials, scene, other, x, y, z, false, 0.0);
    }

    /* vine: a vine fills the other entity's block (a climbable block: a living entity in it is not pushable);
     * border: the size of the world border around (0, 0), 0 for the default */
    void boatOnce(final String comment, final ItemStack stack, final boolean infiniteMaterials, final Scene scene,
        final net.minecraft.world.entity.EntityType<?> other, final double x, final double y, final double z, final boolean vine, final double border) {
        String key = BuiltInRegistries.ITEM.getKey(stack.getItem()).toString();
        int count = stack.getCount();
        String patch = stack.getComponentsPatch().isEmpty() ? "" : this.encode(DataComponentPatch.STREAM_CODEC, stack.getComponentsPatch());
        Arena arena = new Arena(this.env);
        SomeEntities entities = new SomeEntities();
        arena.level.entityGetter = entities;
        OracleEnv.LocalPlayerStandIn player = this.playerIn(arena, scene);
        player.getAbilities().instabuild = infiniteMaterials;
        entities.list.add(player);
        if (other != null) {
            Entity entity = other.create(arena.level, net.minecraft.world.entity.EntitySpawnReason.LOAD);
            if (entity == null) {
                throw new IllegalStateException("no entity of " + other);
            }
            if (vine) {
                arena.setBlock(BlockPos.containing(x, y, z), Blocks.VINE.defaultBlockState());
            }
            entity.setPos(x, y, z);
            entities.list.add(entity);
        }
        if (border > 0.0) {
            arena.level.getWorldBorder().setSize(border);
        }
        ItemStack before = stack.copy();
        player.setItemInHand(InteractionHand.MAIN_HAND, stack);
        ItemStack held = player.getItemInHand(InteractionHand.MAIN_HAND);
        InteractionResult result = held.use(arena.level, player, InteractionHand.MAIN_HAND);
        if (result instanceof InteractionResult.Success success && success.heldItemTransformedTo() != null && success.heldItemTransformedTo() != held) {
            player.setItemInHand(InteractionHand.MAIN_HAND, success.heldItemTransformedTo());
        }
        ItemStack hand = player.getItemInHand(InteractionHand.MAIN_HAND);
        String kind;
        if (result instanceof InteractionResult.Success success) {
            kind = "USE_RESULT_SUCCESS_" + success.swingSource().name();
        } else if (result instanceof InteractionResult.Fail) {
            kind = "USE_RESULT_FAIL";
        } else if (result instanceof InteractionResult.Pass) {
            kind = "USE_RESULT_PASS";
        } else {
            throw new IllegalStateException("unexpected InteractionResult " + result);
        }
        ItemCooldowns cooldowns = player.getCooldowns();
        int ticks = 0;
        while (cooldowns.isOnCooldown(before) && ticks < 1000) {
            cooldowns.tick();
            ticks++;
        }
        this.boatRows.add("    /* " + comment + scene.describe()
            + (other == null ? "" : ", " + BuiltInRegistries.ENTITY_TYPE.getKey(other).getPath() + " at " + x + " " + y + " " + z) + " */\n    {\"" + key + "\", "
            + count + ", \"" + patch + "\", " + infiniteMaterials + ", " + scene.columns() + ", " + (other == null ? -1 : BuiltInRegistries.ENTITY_TYPE.getId(other))
            + ", " + Double.toString(x) + ", " + Double.toString(y) + ", " + Double.toString(z) + ", " + vine + ", " + Double.toString(border) + ",\n        "
            + kind + ", " + (hand.isEmpty() ? 0 : BuiltInRegistries.ITEM.getId(hand.getItem())) + ", " + hand.getCount() + ", " + ticks + "},\n");
    }

    final List<String> padRows = new ArrayList<>();

    /* One row of pad_cases: PlaceOnWaterBlockItem.use for the main hand of a
     * new client-side player at (0.5, 64, 0.5) with the given rotation, in
     * an arena of air with the given blocks, whose only entity is that
     * player. The block that changed is
     * looked for in x -1..5, y 60..67, z -1..1. */
    void padOnce(final String comment, final ItemStack stack, final boolean infiniteMaterials, final boolean mayBuild, final float yaw, final float pitch,
        final Object... blocks) {
        String key = BuiltInRegistries.ITEM.getKey(stack.getItem()).toString();
        int count = stack.getCount();
        String patch = this.patchOf(stack);
        Arena arena = new Arena(this.env);
        StringBuilder set = new StringBuilder();
        StringBuilder described = new StringBuilder();
        int blockCount = blocks.length / 2;
        if (blockCount > 3) {
            throw new IllegalArgumentException("at most three blocks");
        }
        for (int i = 0; i < 3; i++) {
            if (i < blockCount) {
                BlockPos pos = (BlockPos) blocks[2 * i];
                BlockState state = (BlockState) blocks[2 * i + 1];
                arena.setBlock(pos, state);
                set.append("{").append(pos.getX()).append(", ").append(pos.getY()).append(", ").append(pos.getZ()).append(", ").append(Block.getId(state)).append("}");
                described.append(i == 0 ? ": " : ", ").append(stateName(state)).append(" at ").append(pos.getX()).append(' ').append(pos.getY()).append(' ')
                    .append(pos.getZ());
            } else {
                set.append("{0, 0, 0, -1}");
            }
            set.append(i < 2 ? ", " : "");
        }
        arena.level.getRandom().setSeed(0x5eedL);
        OracleEnv.LocalPlayerStandIn player = this.playerIn(arena, new Scene(yaw, pitch, null, null));
        // the level holds its player, as a client's does (Level.isUnobstructed asks for the entities in the way)
        SomeEntities entities = new SomeEntities();
        entities.list.add(player);
        arena.level.entityGetter = entities;
        player.getAbilities().instabuild = infiniteMaterials;
        player.getAbilities().mayBuild = mayBuild;
        Map<BlockPos, BlockState> before = new HashMap<>();
        for (BlockPos pos : BlockPos.betweenClosed(-1, 60, -1, 5, 67, 1)) {
            before.put(pos.immutable(), arena.level.getBlockState(pos));
        }
        ItemStack used = stack.copy();
        player.setItemInHand(InteractionHand.MAIN_HAND, stack);
        ItemStack held = player.getItemInHand(InteractionHand.MAIN_HAND);
        InteractionResult result = held.use(arena.level, player, InteractionHand.MAIN_HAND);
        ItemStack left = player.getItemInHand(InteractionHand.MAIN_HAND);
        if (result instanceof InteractionResult.Success success && success.heldItemTransformedTo() != null) {
            left = success.heldItemTransformedTo();
        }
        if (left != held) {
            player.setItemInHand(InteractionHand.MAIN_HAND, left);
        }
        String kind;
        if (result instanceof InteractionResult.Success success) {
            kind = "USE_RESULT_SUCCESS_" + success.swingSource().name();
        } else if (result instanceof InteractionResult.Fail) {
            kind = "USE_RESULT_FAIL";
        } else if (result instanceof InteractionResult.Pass) {
            kind = "USE_RESULT_PASS";
        } else {
            throw new IllegalStateException("unexpected InteractionResult " + result);
        }
        BlockPos changed = null;
        for (Map.Entry<BlockPos, BlockState> entry : before.entrySet()) {
            if (arena.level.getBlockState(entry.getKey()) != entry.getValue()) {
                if (changed != null) {
                    throw new IllegalStateException("more than one block changed: " + comment);
                }
                changed = entry.getKey();
            }
        }
        ItemCooldowns cooldowns = player.getCooldowns();
        int ticks = 0;
        while (cooldowns.isOnCooldown(used) && ticks < 1000) {
            cooldowns.tick();
            ticks++;
        }
        ItemStack hand = player.getItemInHand(InteractionHand.MAIN_HAND);
        this.padRows.add("    /* " + comment + described + " */\n    {\"" + key + "\", " + count + ", \"" + patch + "\", " + infiniteMaterials + ", " + mayBuild + ", "
            + Float.toString(yaw) + "F, " + Float.toString(pitch) + "F, {" + set + "},\n        " + kind + ", "
            + (changed == null ? "false, 0, 0, 0, 0" : "true, " + changed.getX() + ", " + changed.getY() + ", " + changed.getZ() + ", "
                + Block.getId(arena.level.getBlockState(changed)))
            + ", " + (hand.isEmpty() ? 0 : hand.getCount()) + ", " + ticks + "},\n");
    }

    /* update_tags with the four tags PlaceOnWaterBlockItem's blocks ask */
    String padTags() {
        Map<ResourceKey<? extends Registry<?>>, net.minecraft.tags.TagNetworkSerialization.NetworkPayload> all =
            this.env.tagsPacket(List.of(Registries.BLOCK, Registries.FLUID)).tags();
        Map<ResourceKey<? extends Registry<?>>, net.minecraft.tags.TagNetworkSerialization.NetworkPayload> subset = new java.util.LinkedHashMap<>();
        for (ResourceKey<? extends Registry<?>> key : List.of(Registries.BLOCK, Registries.FLUID)) {
            Map<Identifier, it.unimi.dsi.fastutil.ints.IntList> tags = new java.util.LinkedHashMap<>();
            for (String name : List.of("supports_frogspawn", "supports_lily_pad")) {
                Identifier id = Identifier.withDefaultNamespace(name);
                it.unimi.dsi.fastutil.ints.IntList ids = all.get(key).tags().get(id);
                if (ids == null) {
                    throw new IllegalStateException("no tag " + id + " in " + key);
                }
                tags.put(id, ids);
            }
            subset.put(key, new net.minecraft.tags.TagNetworkSerialization.NetworkPayload(tags));
        }
        return this.encode(net.minecraft.network.protocol.common.ClientboundUpdateTagsPacket.STREAM_CODEC,
            new net.minecraft.network.protocol.common.ClientboundUpdateTagsPacket(subset));
    }

    void padRegion() {
        this.begin("pads");
        BlockState stone = Blocks.STONE.defaultBlockState();
        BlockState water = Blocks.WATER.defaultBlockState();
        BlockState flowing = Blocks.WATER.defaultBlockState().setValue(LiquidBlock.LEVEL, 1);
        BlockState topSlab = Blocks.OAK_SLAB.defaultBlockState().setValue(SlabBlock.TYPE, SlabType.TOP);
        BlockState wetTopSlab = topSlab.setValue(SlabBlock.WATERLOGGED, true);
        // east and 41 degrees down: the ray meets the top of the block at (2, 63, 0), clear of the player
        float yaw = -90.0F;
        float pitch = 41.0F;
        BlockPos target = new BlockPos(2, 63, 0);
        BlockPos above = target.above();
        ItemStack pad = new ItemStack(Items.LILY_PAD, 3);
        ItemStack spawn = new ItemStack(Items.FROGSPAWN, 3);
        this.padOnce("lily_pad x3 on a water source", pad.copy(), false, true, yaw, pitch, target, water);
        this.padOnce("lily_pad x3 on a water source, infinite materials", pad.copy(), true, true, yaw, pitch, target, water);
        this.padOnce("lily_pad x1 on a water source", new ItemStack(Items.LILY_PAD), false, true, yaw, pitch, target, water);
        this.padOnce("lily_pad x3 on a water source, a player that may not build", pad.copy(), false, false, yaw, pitch, target, water);
        this.padOnce("lily_pad x3, use_cooldown 0.5 s, on a water source", with(pad.copy(), 0.5F, false, false), false, true, yaw, pitch, target, water);
        this.padOnce("lily_pad x3, use_remainder stone, infinite materials, on a water source", with(pad.copy(), 0.0F, true, false), true, true, yaw, pitch, target,
            water);
        this.padOnce("frogspawn x3 on a water source", spawn.copy(), false, true, yaw, pitch, target, water);
        this.padOnce("lily_pad x3 on ice", pad.copy(), false, true, yaw, pitch, target, Blocks.ICE.defaultBlockState());
        this.padOnce("lily_pad x3 on frosted ice", pad.copy(), false, true, yaw, pitch, target, Blocks.FROSTED_ICE.defaultBlockState());
        this.padOnce("lily_pad x3 on packed ice", pad.copy(), false, true, yaw, pitch, target, Blocks.PACKED_ICE.defaultBlockState());
        this.padOnce("frogspawn x3 on ice", spawn.copy(), false, true, yaw, pitch, target, Blocks.ICE.defaultBlockState());
        this.padOnce("lily_pad x3 on stone", pad.copy(), false, true, yaw, pitch, target, stone);
        this.padOnce("lily_pad x3, nothing in reach", pad.copy(), false, true, yaw, pitch);
        this.padOnce("frogspawn x3, nothing in reach", spawn.copy(), false, true, yaw, pitch);
        this.padOnce("lily_pad x3 through flowing water", pad.copy(), false, true, yaw, pitch, target, flowing);
        this.padOnce("lily_pad x3 through flowing water onto stone", pad.copy(), false, true, yaw, pitch, target, flowing, new BlockPos(3, 62, 0), stone);
        this.padOnce("lily_pad x3 through flowing water onto a water source", pad.copy(), false, true, yaw, pitch, target, flowing, new BlockPos(3, 62, 0), water);
        this.padOnce("lily_pad x3 on a water source under flowing water", pad.copy(), false, true, yaw, pitch, target, water, above, flowing);
        this.padOnce("lily_pad x3 on a water source under a top slab", pad.copy(), false, true, yaw, pitch, target, water, above, topSlab);
        this.padOnce("lily_pad x3 on a top slab that holds water", pad.copy(), false, true, yaw, pitch, target, water, above, wetTopSlab);
        this.padOnce("lily_pad x3 on water two blocks deep", pad.copy(), false, true, yaw, pitch, target, water, above, water);
        this.padOnce("lily_pad x3 on a lily pad", pad.copy(), false, true, yaw, pitch, target, water, above, Blocks.LILY_PAD.defaultBlockState());
        this.padOnce("frogspawn x3 on frogspawn", spawn.copy(), false, true, yaw, pitch, target, water, above, Blocks.FROGSPAWN.defaultBlockState());
        this.padOnce("lily_pad x3 on a water source with stone around", pad.copy(), false, true, yaw, pitch, target, water, new BlockPos(3, 64, 0), stone,
            new BlockPos(2, 64, 1), stone);
        // straight down: the lily pad's shape would be inside the player, the frogspawn has none
        this.padOnce("lily_pad x3 on water under the player", pad.copy(), false, true, 0.0F, 90.0F, new BlockPos(0, 63, 0), water);
        this.padOnce("frogspawn x3 on water under the player", spawn.copy(), false, true, 0.0F, 90.0F, new BlockPos(0, 63, 0), water);
        this.define("update_tags with minecraft:supports_frogspawn and minecraft:supports_lily_pad of the block and the fluid registry", "PAD_TAGS", this.padTags());
        this.out.append("/* PlaceOnWaterBlockItem.use on a client level that holds its player: the stack (item key, count,\n"
            + " * DataComponentPatch bytes), infinite materials, Abilities.mayBuild, the\n"
            + " * rotation and up to three blocks (position, state id; -1 for none); then\n"
            + " * the InteractionResult, the one block that changed (position and new state\n"
            + " * id), the count left in the hand and the ItemCooldowns.tick calls until\n"
            + " * the stack is off cooldown */\n");
        this.out.append("static const PadCase pad_cases[").append(this.padRows.size()).append("] = {\n");
        this.padRows.forEach(this.out::append);
        this.out.append("};\n");
        this.end("pads");
    }

    void boatRegion() {
        this.begin("boats");
        BlockState stone = Blocks.STONE.defaultBlockState();
        BlockState water = Blocks.WATER.defaultBlockState();
        BlockState flowing = Blocks.WATER.defaultBlockState().setValue(LiquidBlock.LEVEL, 3);
        // 45 degrees down to the south: the ray meets the top of a block at (0, 63, 2), clear of the player
        Scene ahead = new Scene(0.0F, 45.0F, new BlockPos(0, 63, 2), stone);
        Scene aheadWater = new Scene(0.0F, 45.0F, new BlockPos(0, 63, 2), water);
        Scene aheadFlowing = new Scene(0.0F, 45.0F, new BlockPos(0, 63, 2), flowing);
        // level ahead: the north face of a block at eye height
        Scene wall = new Scene(0.0F, 0.0F, new BlockPos(0, 65, 2), stone);
        Scene slab = new Scene(0.0F, 45.0F, new BlockPos(0, 63, 2), Blocks.OAK_SLAB.defaultBlockState());
        Scene fence = new Scene(0.0F, 45.0F, new BlockPos(0, 63, 2), Blocks.OAK_FENCE.defaultBlockState());
        ItemStack boat = new ItemStack(Items.OAK_BOAT);
        this.boatOnce("oak_boat x1: the ray misses", boat.copy(), false, Scene.AIR, null, 0.0, 0.0, 0.0);
        this.boatOnce("oak_boat x1: on the block under the player, whose own box is in the way", boat.copy(), false, Scene.down(63, stone), null, 0.0, 0.0, 0.0);
        this.boatOnce("oak_boat x1: on water under the player", boat.copy(), false, Scene.down(63, water), null, 0.0, 0.0, 0.0);
        this.boatOnce("oak_boat x1", boat.copy(), false, ahead, null, 0.0, 0.0, 0.0);
        this.boatOnce("oak_boat x1, infinite materials", boat.copy(), true, ahead, null, 0.0, 0.0, 0.0);
        this.boatOnce("oak_boat x2, use_cooldown 0.5 s", with(new ItemStack(Items.OAK_BOAT, 2), 0.5F, false, false), false, ahead, null, 0.0, 0.0, 0.0);
        this.boatOnce("oak_boat x2, use_remainder stone, use_cooldown 0.5 s", with(new ItemStack(Items.OAK_BOAT, 2), 0.5F, true, false), false, ahead, null, 0.0,
            0.0, 0.0);
        this.boatOnce("oak_boat x1: a water source", boat.copy(), false, aheadWater, null, 0.0, 0.0, 0.0);
        this.boatOnce("oak_boat x1: flowing water", boat.copy(), false, aheadFlowing, null, 0.0, 0.0, 0.0);
        this.boatOnce("oak_boat x1: the side of a block", boat.copy(), false, wall, null, 0.0, 0.0, 0.0);
        this.boatOnce("oak_boat x1: the top of a slab", boat.copy(), false, slab, null, 0.0, 0.0, 0.0);
        this.boatOnce("oak_boat x1: a fence", boat.copy(), false, fence, null, 0.0, 0.0, 0.0);
        this.boatOnce("oak_boat x2, use_cooldown 0.5 s: the side of a block", with(new ItemStack(Items.OAK_BOAT, 2), 0.5F, false, false), false, wall, null, 0.0,
            0.0, 0.0);
        // an entity where the boat would be
        for (net.minecraft.world.entity.EntityType<?> type : List.of(net.minecraft.world.entity.EntityTypes.PIG, net.minecraft.world.entity.EntityTypes.OAK_BOAT,
            net.minecraft.world.entity.EntityTypes.MINECART, net.minecraft.world.entity.EntityTypes.ITEM, net.minecraft.world.entity.EntityTypes.ARMOR_STAND,
            net.minecraft.world.entity.EntityTypes.SHULKER, net.minecraft.world.entity.EntityTypes.EXPERIENCE_ORB, net.minecraft.world.entity.EntityTypes.ARROW,
            net.minecraft.world.entity.EntityTypes.ZOMBIE, net.minecraft.world.entity.EntityTypes.ITEM_FRAME, net.minecraft.world.entity.EntityTypes.END_CRYSTAL,
            net.minecraft.world.entity.EntityTypes.HAPPY_GHAST)) {
            this.boatOnce("oak_boat x1: an entity where the boat would be", boat.copy(), false, ahead, type, 0.5, 64.0, 2.5);
        }
        // an entity that only touches the boat's box, and one just inside it
        this.boatOnce("oak_boat x1: a pig clear of the boat's box", boat.copy(), false, ahead, net.minecraft.world.entity.EntityTypes.PIG, 0.5, 64.0, 4.0);
        this.boatOnce("oak_boat x1: a pig above the boat's box", boat.copy(), false, ahead, net.minecraft.world.entity.EntityTypes.PIG, 0.5, 64.5625, 2.5);
        this.boatOnce("oak_boat x1: a pig that reaches into the boat's box", boat.copy(), false, ahead, net.minecraft.world.entity.EntityTypes.PIG, 0.5, 64.5, 2.5);
        // an entity around the player's eye
        for (net.minecraft.world.entity.EntityType<?> type : List.of(net.minecraft.world.entity.EntityTypes.PIG, net.minecraft.world.entity.EntityTypes.ARMOR_STAND,
            net.minecraft.world.entity.EntityTypes.ITEM, net.minecraft.world.entity.EntityTypes.OAK_BOAT, net.minecraft.world.entity.EntityTypes.ARROW,
            net.minecraft.world.entity.EntityTypes.FIREBALL, net.minecraft.world.entity.EntityTypes.EXPERIENCE_ORB)) {
            this.boatOnce("oak_boat x1: an entity whose box holds the eye", boat.copy(), false, ahead, type, 0.5, 65.5, 0.5);
        }
        this.boatOnce("oak_boat x1: a fireball within its pick radius of the eye", boat.copy(), false, ahead, net.minecraft.world.entity.EntityTypes.FIREBALL, 0.5,
            66.5, 0.5);
        this.boatOnce("oak_boat x1: a fireball out of its pick radius", boat.copy(), false, ahead, net.minecraft.world.entity.EntityTypes.FIREBALL, 0.5, 66.75, 0.5);
        this.boatOnce("oak_boat x1: a pig over the eye", boat.copy(), false, ahead, net.minecraft.world.entity.EntityTypes.PIG, 0.5, 66.0, 0.5);
        this.boatOnce("oak_boat x1: the ray misses, an entity holds the eye", boat.copy(), false, Scene.AIR, net.minecraft.world.entity.EntityTypes.PIG, 0.5, 65.5,
            0.5);
        // the boat's box is 1.375 wide around the hit location (0.5, 64, 2.12)
        this.boatOnce("oak_boat x1: a pig that reaches the side of the boat's box", boat.copy(), false, ahead, net.minecraft.world.entity.EntityTypes.PIG, 1.55,
            64.0, 2.12);
        this.boatOnce("oak_boat x1: a pig beside the boat's box", boat.copy(), false, ahead, net.minecraft.world.entity.EntityTypes.PIG, 1.7, 64.0, 2.12);
        // CollisionContext.of(boat): a scaffolding the boat is not above has no collision shape for it.
        // 7.3 degrees up: the ray passes between the legs and meets the underside of the top plate.
        this.boatOnce("oak_boat x1: the underside of a scaffolding's top", boat.copy(), false,
            new Scene(0.0F, -7.3F, new BlockPos(0, 65, 2), Blocks.SCAFFOLDING.defaultBlockState()), null, 0.0, 0.0, 0.0);
        this.boatOnce("oak_boat x1: level at a scaffolding, between its legs", boat.copy(), false,
            new Scene(0.0F, 0.0F, new BlockPos(0, 65, 2), Blocks.SCAFFOLDING.defaultBlockState()), null, 0.0, 0.0, 0.0);
        // and a happy ghast out of reach of the eye is pushable like any living entity
        this.boatOnce("oak_boat x1: a happy ghast that reaches into the boat's box", boat.copy(), false, ahead, net.minecraft.world.entity.EntityTypes.HAPPY_GHAST,
            0.5, 64.0, 4.6);
        // a living entity in a climbable block is not pushable: the shulker still collides, the pig does not
        this.boatOnce("oak_boat x1: a shulker on a vine where the boat would be", boat.copy(), false, ahead, net.minecraft.world.entity.EntityTypes.SHULKER, 0.5,
            64.0, 2.5, true, 0.0);
        this.boatOnce("oak_boat x1: a pig on a vine where the boat would be", boat.copy(), false, ahead, net.minecraft.world.entity.EntityTypes.PIG, 0.5, 64.0, 2.5,
            true, 0.0);
        // the world border: its edge at z 2 runs through the boat's box; an edge at z 2.5 collides from z 3
        // on (the collision shape is rounded outwards to whole blocks), clear of the box
        this.boatOnce("oak_boat x1: the world border through the boat's box", boat.copy(), false, ahead, null, 0.0, 0.0, 0.0, false, 4.0);
        this.boatOnce("oak_boat x1: the world border's edge inside the box, its collision shape clear of it", boat.copy(), false, ahead, null, 0.0, 0.0, 0.0, false,
            5.0);
        this.out.append("/* BoatItem.use on a client level whose entities are the player and at most\n"
            + " * one more: the stack (item key, count, DataComponentPatch bytes), infinite\n"
            + " * materials, the scene (yaw, pitch, the block set and its state id), the\n"
            + " * other entity (EntityType id, -1 for none, its position, and whether a\n"
            + " * vine fills its block), the size of the world border (0: the default); then the\n"
            + " * InteractionResult, the item id and count left in the hand and the\n"
            + " * ItemCooldowns.tick calls until the stack is off cooldown */\n");
        this.out.append("#define BOAT_VINE_STATE ").append(Block.getId(Blocks.VINE.defaultBlockState())).append("  /* minecraft:vine, the default state */\n");
        this.out.append("#define BOAT_HAPPY_GHAST ").append(BuiltInRegistries.ENTITY_TYPE.getId(net.minecraft.world.entity.EntityTypes.HAPPY_GHAST))
            .append("  /* EntityType id of minecraft:happy_ghast */\n");
        this.out.append("#define BOAT_PLAYER ").append(BuiltInRegistries.ENTITY_TYPE.getId(net.minecraft.world.entity.EntityTypes.PLAYER))
            .append("  /* EntityType id of minecraft:player */\n");
        this.out.append("static const BoatCase boat_cases[").append(this.boatRows.size()).append("] = {\n");
        this.boatRows.forEach(this.out::append);
        this.out.append("};\n");

        // every BoatItem in the same scene; the entity it makes has the dimensions the library assumes
        this.boatRows.clear();
        for (Item item : BuiltInRegistries.ITEM) {
            if (!(item instanceof net.minecraft.world.item.BoatItem)) {
                continue;
            }
            this.boatOnce(BuiltInRegistries.ITEM.getKey(item).getPath(), new ItemStack(item), false, ahead, null, 0.0, 0.0, 0.0);
        }
        for (net.minecraft.world.entity.EntityType<?> type : BuiltInRegistries.ENTITY_TYPE) {
            Entity made = type.create(new Arena(this.env).level, net.minecraft.world.entity.EntitySpawnReason.LOAD);
            if (made instanceof net.minecraft.world.entity.vehicle.boat.AbstractBoat
                && (type.getDimensions().width() != 1.375F || type.getDimensions().height() != 0.5625F || !type.getDimensions().fixed() == false && false)) {
                throw new IllegalStateException("a boat type with other dimensions: " + type);
            }
        }
        this.out.append("/* every BoatItem in the scene of the first plain success above (each makes\n"
            + " * an AbstractBoat 1.375 wide and 0.5625 high), in the columns of boat_cases */\n");
        this.out.append("static const BoatCase boat_items[").append(this.boatRows.size()).append("] = {\n");
        this.boatRows.forEach(this.out::append);
        this.out.append("};\n");
        this.end("boats");
    }

    /* Where a case runs: the player stands at (0.5, 64, 0.5) of an arena of
     * air with the given rotation, and at most one block is set. */
    record Scene(float yaw, float pitch, BlockPos pos, BlockState state) {
        /* the fixture's rotation, nothing in reach */
        static final Scene AIR = new Scene(90.5F, -12.25F, null, null);

        /* looking straight down at a block y levels up from 0 (the feet are at 64) */
        static Scene down(final int y, final BlockState state) {
            return new Scene(0.0F, 90.0F, new BlockPos(0, y, 0), state);
        }

        String columns() {
            return Float.toString(this.yaw) + "F, " + Float.toString(this.pitch) + "F, " + (this.pos == null ? "0, 0, 0, -1"
                : this.pos.getX() + ", " + this.pos.getY() + ", " + this.pos.getZ() + ", " + Block.getId(this.state));
        }

        String describe() {
            return this.pos == null ? "" : ", looking at " + BuiltInRegistries.BLOCK.getKey(this.state.getBlock()).getPath() + " (state "
                + Block.getId(this.state) + ") at " + this.pos.getX() + " " + this.pos.getY() + " " + this.pos.getZ();
        }
    }

    OracleEnv.LocalPlayerStandIn playerIn(final Arena arena, final Scene scene) {
        if (scene.pos != null) {
            arena.setBlock(scene.pos, scene.state);
        }
        OracleEnv.LocalPlayerStandIn player = new OracleEnv.LocalPlayerStandIn(arena.level);
        player.setPos(0.5, 64.0, 0.5);
        player.setYRot(scene.yaw);
        player.setXRot(scene.pitch);
        return player;
    }

    final List<String> useRows = new ArrayList<>();

    /* One row of use_cases: the stack used (item key, count, its
     * DataComponentPatch.STREAM_CODEC bytes, "" without a patch), whether
     * the player has infinite materials and whether it is fall flying
     * (Player.startFallFlying), and the scene (yaw, pitch, the block set
     * and its state id, -1 without one); then, from the item part of
     * MultiPlayerGameMode.useItem for the main hand of a new client-side
     * player (ItemStack.use, then the hand holds the stack a Success names
     * or what the use left there): the InteractionResult, the registry id
     * and the count of the item left in the hand (0 and 0 when it is
     * empty), whether the player is using an item, and the
     * ItemCooldowns.tick calls until isOnCooldown(stack before the use) is
     * false (at most 1000). */
    void useOnce(final String comment, final ItemStack stack, final boolean infiniteMaterials) {
        this.useOnce(comment, stack, infiniteMaterials, false, Scene.AIR);
    }

    void useOnce(final String comment, final ItemStack stack, final Scene scene) {
        this.useOnce(comment, stack, false, false, scene);
    }

    void useOnce(final String comment, final ItemStack stack, final boolean infiniteMaterials, final boolean fallFlying, final Scene scene) {
        this.useOnce(this.useRows, comment, stack, infiniteMaterials, fallFlying, scene);
    }

    /* the uses the library refuses: Mojang's result, for the record */
    final List<String> refusedRows = new ArrayList<>();

    void refusedOnce(final String comment, final ItemStack stack, final Scene scene) {
        this.useOnce(this.refusedRows, comment, stack, false, false, scene);
    }

    void useOnce(final List<String> rows, final String comment, final ItemStack stack, final boolean infiniteMaterials, final boolean fallFlying,
        final Scene scene) {
        String key = BuiltInRegistries.ITEM.getKey(stack.getItem()).toString();
        int count = stack.getCount();
        String patch = stack.getComponentsPatch().isEmpty() ? "" : this.encode(DataComponentPatch.STREAM_CODEC, stack.getComponentsPatch());
        Arena arena = new Arena(this.env);
        OracleEnv.ClientWorld level = arena.level;
        OracleEnv.LocalPlayerStandIn player = this.playerIn(arena, scene);
        player.getAbilities().instabuild = infiniteMaterials;
        if (fallFlying) {
            player.startFallFlying();
        }
        if (player.isFallFlying() != fallFlying) {
            throw new IllegalStateException("fall flying flag of " + comment);
        }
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
        ItemStack hand = player.getItemInHand(InteractionHand.MAIN_HAND);
        String kind;
        if (result instanceof InteractionResult.Success success) {
            kind = "USE_RESULT_SUCCESS_" + success.swingSource().name();
        } else if (result instanceof InteractionResult.Fail) {
            kind = "USE_RESULT_FAIL";
        } else if (result instanceof InteractionResult.Pass) {
            kind = "USE_RESULT_PASS";
        } else {
            throw new IllegalStateException("unexpected InteractionResult " + result);
        }
        ItemCooldowns cooldowns = player.getCooldowns();
        int ticks = 0;
        while (cooldowns.isOnCooldown(before) && ticks < 1000) {
            cooldowns.tick();
            ticks++;
        }
        rows.add("    /* " + comment + (fallFlying ? ", fall flying" : "") + scene.describe() + " */\n    {\"" + key + "\", " + count + ", \"" + patch + "\", "
            + infiniteMaterials + ", " + fallFlying + ", " + scene.columns() + ",\n        " + kind + ", "
            + (hand.isEmpty() ? 0 : BuiltInRegistries.ITEM.getId(hand.getItem())) + ", " + hand.getCount() + ", " + player.isUsingItem() + ", " + ticks + "},\n");
    }

    final List<String> useOnRows = new ArrayList<>();

    /* One row of use_on_cases: the item half of
     * MultiPlayerGameMode.performUseItemOn (ItemStack.useOn of the main
     * hand on the block the scene's player looks at, the count put back
     * with infinite materials), in the columns of use_cases. */
    void useOnOnce(final String comment, final ItemStack stack, final boolean infiniteMaterials, final Scene scene) {
        String key = BuiltInRegistries.ITEM.getKey(stack.getItem()).toString();
        int count = stack.getCount();
        String patch = stack.getComponentsPatch().isEmpty() ? "" : this.encode(DataComponentPatch.STREAM_CODEC, stack.getComponentsPatch());
        Arena arena = new Arena(this.env);
        OracleEnv.LocalPlayerStandIn player = this.playerIn(arena, scene);
        player.getAbilities().instabuild = infiniteMaterials;
        ItemStack before = stack.copy();
        player.setItemInHand(InteractionHand.MAIN_HAND, stack);
        ItemStack held = player.getItemInHand(InteractionHand.MAIN_HAND);
        Vec3 from = player.getEyePosition();
        Vec3 to = from.add(Player.calculateViewVector(player.getXRot(), player.getYRot()).scale(player.blockInteractionRange()));
        BlockHitResult hit = arena.level.clip(new ClipContext(from, to, ClipContext.Block.OUTLINE, ClipContext.Fluid.NONE, player));
        if (hit.getType() != HitResult.Type.BLOCK) {
            throw new IllegalStateException("no block in the scene of " + comment);
        }
        InteractionResult result = held.useOn(new UseOnContext(player, InteractionHand.MAIN_HAND, hit));
        if (infiniteMaterials) {
            held.setCount(count);
        }
        ItemStack hand = player.getItemInHand(InteractionHand.MAIN_HAND);
        String kind;
        if (result instanceof InteractionResult.Success success) {
            kind = "USE_RESULT_SUCCESS_" + success.swingSource().name();
        } else if (result instanceof InteractionResult.Fail) {
            kind = "USE_RESULT_FAIL";
        } else if (result instanceof InteractionResult.Pass) {
            kind = "USE_RESULT_PASS";
        } else {
            throw new IllegalStateException("unexpected InteractionResult " + result);
        }
        ItemCooldowns cooldowns = player.getCooldowns();
        int ticks = 0;
        while (cooldowns.isOnCooldown(before) && ticks < 1000) {
            cooldowns.tick();
            ticks++;
        }
        this.useOnRows.add("    /* " + comment + scene.describe() + " */\n    {\"" + key + "\", " + count + ", \"" + patch + "\", " + infiniteMaterials + ", false, "
            + scene.columns() + ",\n        " + kind + ", " + (hand.isEmpty() ? 0 : BuiltInRegistries.ITEM.getId(hand.getItem())) + ", " + hand.getCount() + ", "
            + player.isUsingItem() + ", " + ticks + "},\n");
    }

    final List<String> rayRows = new ArrayList<>();

    /* One row of ray_cases: Item.getPlayerPOVHitResult of the scene's player
     * (Level.clip from getEyePosition along calculateViewVector,
     * blockInteractionRange long, ClipContext.Block.OUTLINE): whether it
     * misses, the block position, the Direction's 3D data value and the
     * location of the BlockHitResult. */
    void rayOnce(final Scene scene, final ClipContext.Fluid fluid) {
        Arena arena = new Arena(this.env);
        OracleEnv.LocalPlayerStandIn player = this.playerIn(arena, scene);
        Vec3 from = player.getEyePosition();
        Vec3 to = from.add(Player.calculateViewVector(player.getXRot(), player.getYRot()).scale(player.blockInteractionRange()));
        BlockHitResult hit = arena.level.clip(new ClipContext(from, to, ClipContext.Block.OUTLINE, fluid, player));
        boolean miss = hit.getType() == HitResult.Type.MISS;
        this.rayRows.add("    /* Fluid." + fluid.name() + scene.describe() + " */\n    {" + scene.columns() + ", MC777_CLIP_FLUID_" + fluid.name() + ",\n        " + miss + ", "
            + hit.getBlockPos().getX() + ", " + hit.getBlockPos().getY() + ", " + hit.getBlockPos().getZ() + ", " + hit.getDirection().get3DDataValue() + ", "
            + Double.toString(hit.getLocation().x) + ", " + Double.toString(hit.getLocation().y) + ", " + Double.toString(hit.getLocation().z) + "},\n");
    }

    static ItemStack with(final ItemStack stack, final float cooldownSeconds, final boolean remainder, final boolean consumable) {
        if (cooldownSeconds > 0.0F) {
            stack.set(DataComponents.USE_COOLDOWN, new UseCooldown(cooldownSeconds, Optional.empty()));
        }
        if (remainder) {
            stack.set(DataComponents.USE_REMAINDER, new UseRemainder(new ItemStackTemplate(Items.STONE)));
        }
        if (consumable) {
            stack.set(DataComponents.CONSUMABLE, Consumable.builder().consumeSeconds(1.0F).build());
        }
        return stack;
    }

    static ItemStack recipes(final ItemStack stack, final String... ids) {
        List<ResourceKey<net.minecraft.world.item.crafting.Recipe<?>>> keys = new ArrayList<>();
        for (String id : ids) {
            keys.add(ResourceKey.create(Registries.RECIPE, Identifier.parse(id)));
        }
        stack.set(DataComponents.RECIPES, List.copyOf(keys));
        return stack;
    }

    /* a goat horn whose instrument is not a registry entry (Holder.direct) */
    static ItemStack horn(final float useDuration) {
        ItemStack stack = new ItemStack(Items.GOAT_HORN);
        stack.set(DataComponents.INSTRUMENT,
            new InstrumentComponent(Holder.direct(new Instrument(SoundEvents.GOAT_HORN_SOUND_VARIANTS.get(0), useDuration, 16.0F, 0, Component.literal("x")))));
        return stack;
    }

    void usesRegion() {
        this.begin("uses");
        // the instrument registry a vanilla server sends in the configuration phase
        Registry<Instrument> instruments = this.env.registries.lookupOrThrow(Registries.INSTRUMENT);
        List<RegistrySynchronization.PackedRegistryEntry> entries = new ArrayList<>();
        for (int id = 0; id < instruments.size(); id++) {
            entries.add(new RegistrySynchronization.PackedRegistryEntry(instruments.getKey(instruments.byId(id)), Optional.empty()));
        }
        this.define("ClientboundRegistryDataPacket(instrument, the " + entries.size() + " instruments of the vanilla pack in registry order, no data)",
            "USE_PK_INSTRUMENT_REGISTRY", this.encode(ClientboundRegistryDataPacket.STREAM_CODEC, new ClientboundRegistryDataPacket(Registries.INSTRUMENT, entries)));
        Arena probe = new Arena(this.env);
        this.out.append("/* Entity.getEyeY of the cases' player, whose feet are at (0.5, 64, 0.5) */\n#define USE_EYE_Y ")
            .append(Double.toString(this.playerIn(probe, Scene.AIR).getEyeY())).append('\n');

        BlockState stone = Blocks.STONE.defaultBlockState();
        BlockState water = Blocks.WATER.defaultBlockState();
        BlockState flowing = Blocks.WATER.defaultBlockState().setValue(LiquidBlock.LEVEL, 3);
        BlockState lava = Blocks.LAVA.defaultBlockState();
        BlockState frame = Blocks.END_PORTAL_FRAME.defaultBlockState();
        Scene diagonal = new Scene(30.0F, 40.0F, new BlockPos(-1, 63, 2), stone);
        Scene diagonalWater = new Scene(30.0F, 40.0F, new BlockPos(-1, 63, 2), water);

        // FireworkRocketItem.use: SUCCESS while fall flying (the stack stays on a client level), else PASS
        this.useOnce("firework_rocket x3", new ItemStack(Items.FIREWORK_ROCKET, 3), false);
        this.useOnce("firework_rocket x3", new ItemStack(Items.FIREWORK_ROCKET, 3), false, true, Scene.AIR);
        this.useOnce("firework_rocket x3, use_remainder stone, use_cooldown 0.5 s", with(new ItemStack(Items.FIREWORK_ROCKET, 3), 0.5F, true, false), false, true,
            Scene.AIR);
        this.useOnce("firework_rocket x3, use_cooldown 0.5 s, a consumable of 1 s", with(new ItemStack(Items.FIREWORK_ROCKET, 3), 0.5F, false, true), false, true,
            Scene.AIR);
        this.useOnce("firework_rocket x3, use_cooldown 0.5 s", with(new ItemStack(Items.FIREWORK_ROCKET, 3), 0.5F, false, false), false);
        // FishingRodItem.use: SUCCESS, the stack stays
        this.useOnce("fishing_rod x1", new ItemStack(Items.FISHING_ROD), false);
        this.useOnce("fishing_rod x1, use_cooldown 0.5 s", with(new ItemStack(Items.FISHING_ROD), 0.5F, false, false), false);
        this.useOnce("fishing_rod x1, use_cooldown 0.5 s, a consumable of 1 s", with(new ItemStack(Items.FISHING_ROD), 0.5F, false, true), false);
        this.useOnce("fishing_rod x1, use_remainder stone, use_cooldown 0.5 s", with(new ItemStack(Items.FISHING_ROD), 0.5F, true, false), false);
        // EmptyMapItem.use: SUCCESS, the stack stays
        this.useOnce("map x3", new ItemStack(Items.MAP, 3), false);
        this.useOnce("map x1", new ItemStack(Items.MAP, 1), false);
        this.useOnce("map x2, use_remainder stone, use_cooldown 0.25 s", with(new ItemStack(Items.MAP, 2), 0.25F, true, false), false);
        this.useOnce("map x2, use_cooldown 0.25 s, infinite materials", with(new ItemStack(Items.MAP, 2), 0.25F, false, false), true);
        // FoodOnAStickItem.use: PASS on a client level
        this.useOnce("carrot_on_a_stick x1", new ItemStack(Items.CARROT_ON_A_STICK), false);
        this.useOnce("carrot_on_a_stick x1, use_cooldown 0.5 s", with(new ItemStack(Items.CARROT_ON_A_STICK), 0.5F, false, false), false);
        this.useOnce("warped_fungus_on_a_stick x1, use_remainder stone", with(new ItemStack(Items.WARPED_FUNGUS_ON_A_STICK), 0.0F, true, false), false);
        // KnowledgeBookItem.use: consume, then FAIL without recipes, else SUCCESS
        this.useOnce("knowledge_book x1", new ItemStack(Items.KNOWLEDGE_BOOK), false);
        this.useOnce("knowledge_book x1, infinite materials", new ItemStack(Items.KNOWLEDGE_BOOK), true);
        this.useOnce("knowledge_book x2, use_cooldown 0.5 s", with(new ItemStack(Items.KNOWLEDGE_BOOK, 2), 0.5F, false, false), false);
        this.useOnce("knowledge_book x1, no recipes in the list, use_remainder stone", with(recipes(new ItemStack(Items.KNOWLEDGE_BOOK)), 0.0F, true, false), false);
        this.useOnce("knowledge_book x1, recipe minecraft:stick", recipes(new ItemStack(Items.KNOWLEDGE_BOOK), "minecraft:stick"), false);
        this.useOnce("knowledge_book x2, recipes minecraft:stick and test:a, use_cooldown 0.5 s",
            with(recipes(new ItemStack(Items.KNOWLEDGE_BOOK, 2), "minecraft:stick", "test:a"), 0.5F, false, false), false);
        this.useOnce("knowledge_book x2, recipe minecraft:stick, use_cooldown 0.5 s, a consumable of 1 s",
            with(recipes(new ItemStack(Items.KNOWLEDGE_BOOK, 2), "minecraft:stick"), 0.5F, false, true), false);
        this.useOnce("knowledge_book x2, recipe minecraft:stick, use_remainder stone, infinite materials",
            with(recipes(new ItemStack(Items.KNOWLEDGE_BOOK, 2), "minecraft:stick"), 0.0F, true, false), true);
        // WrittenBookItem.use: SUCCESS, the stack stays (LocalPlayer.openItemGui opens a screen only for writable_book_content)
        this.useOnce("written_book x1", new ItemStack(Items.WRITTEN_BOOK), false);
        this.useOnce("written_book x1, use_cooldown 0.5 s", with(new ItemStack(Items.WRITTEN_BOOK), 0.5F, false, false), false);
        // EnderEyeItem.use: PASS on an end portal frame, else startUsingItem and SUCCESS_SERVER
        this.useOnce("ender_eye x1", new ItemStack(Items.ENDER_EYE), false);
        this.useOnce("ender_eye x2, use_cooldown 0.5 s", with(new ItemStack(Items.ENDER_EYE, 2), 0.5F, false, false), false);
        this.useOnce("ender_eye x2, use_remainder stone, use_cooldown 0.5 s", with(new ItemStack(Items.ENDER_EYE, 2), 0.5F, true, false), false);
        this.useOnce("ender_eye x1", new ItemStack(Items.ENDER_EYE), Scene.down(63, frame));
        this.useOnce("ender_eye x1", new ItemStack(Items.ENDER_EYE), Scene.down(63, stone));
        this.useOnce("ender_eye x1, out of reach", new ItemStack(Items.ENDER_EYE), Scene.down(60, frame));
        // InstrumentItem.use: FAIL without an instrument, else startUsingItem, a cooldown and CONSUME
        this.useOnce("goat_horn x1 (the default instrument, a registry entry)", new ItemStack(Items.GOAT_HORN), false);
        ItemStack dream = new ItemStack(Items.GOAT_HORN);
        dream.set(DataComponents.INSTRUMENT, new InstrumentComponent(instruments.getOrThrow(Instruments.DREAM_GOAT_HORN)));
        this.useOnce("goat_horn x1, instrument dream_goat_horn (a registry entry), use_cooldown 0.5 s", with(dream, 0.5F, false, false), false);
        this.useOnce("goat_horn x1, a direct instrument of 2.5 s", horn(2.5F), false);
        this.useOnce("goat_horn x1, a direct instrument of 2.5 s, use_cooldown 0.5 s", with(horn(2.5F), 0.5F, false, false), false);
        this.useOnce("goat_horn x1, a direct instrument of 0 s", horn(0.0F), false);
        this.useOnce("goat_horn x1, a direct instrument of 0 s, use_cooldown 0.5 s", with(horn(0.0F), 0.5F, false, false), false);
        this.useOnce("goat_horn x1, a direct instrument of 0.01 s", horn(0.01F), false);
        this.useOnce("goat_horn x1, a direct instrument of 0.01 s, use_cooldown 0.5 s", with(horn(0.01F), 0.5F, false, false), false);
        ItemStack mute = new ItemStack(Items.GOAT_HORN);
        mute.remove(DataComponents.INSTRUMENT);
        this.useOnce("goat_horn x1 without an instrument", mute, false);
        // BucketItem.use of an empty bucket: PASS on a miss, FAIL on a block that holds nothing to pick up
        this.useOnce("bucket x1", new ItemStack(Items.BUCKET), false);
        this.useOnce("bucket x1", new ItemStack(Items.BUCKET), Scene.down(63, stone));
        this.useOnce("bucket x1, a slab that holds no water", new ItemStack(Items.BUCKET), Scene.down(63, Blocks.OAK_SLAB.defaultBlockState()));
        this.useOnce("bucket x1", new ItemStack(Items.BUCKET), Scene.down(63, frame));
        this.useOnce("bucket x1, grass has an outline and no collision", new ItemStack(Items.BUCKET), Scene.down(63, Blocks.SHORT_GRASS.defaultBlockState()));
        this.useOnce("bucket x1, out of reach", new ItemStack(Items.BUCKET), Scene.down(60, water));
        this.useOnce("bucket x1, flowing water is not picked by the ray", new ItemStack(Items.BUCKET), Scene.down(63, flowing));
        // BottleItem.use: PASS unless the ray ends in water
        this.useOnce("glass_bottle x3", new ItemStack(Items.GLASS_BOTTLE, 3), false);
        this.useOnce("glass_bottle x3", new ItemStack(Items.GLASS_BOTTLE, 3), Scene.down(63, stone));
        this.useOnce("glass_bottle x3", new ItemStack(Items.GLASS_BOTTLE, 3), Scene.down(63, lava));
        this.useOnce("glass_bottle x3", new ItemStack(Items.GLASS_BOTTLE, 3), Scene.down(63, flowing));
        // BoatItem.use and SpawnEggItem.use: PASS on a miss
        this.useOnce("oak_boat x1", new ItemStack(Items.OAK_BOAT), false);
        this.useOnce("bamboo_raft x1", new ItemStack(Items.BAMBOO_RAFT), false);
        this.useOnce("pig_spawn_egg x2", new ItemStack(Items.PIG_SPAWN_EGG, 2), false);
        this.useOnce("pig_spawn_egg x2, flowing water is not picked by the ray", new ItemStack(Items.PIG_SPAWN_EGG, 2), Scene.down(63, flowing));
        // the swing source of uses the library already modelled
        this.useOnce("snowball x2", new ItemStack(Items.SNOWBALL, 2), false);
        this.useOnce("egg x2", new ItemStack(Items.EGG, 2), false);
        this.useOnce("ender_pearl x2", new ItemStack(Items.ENDER_PEARL, 2), false);
        this.useOnce("experience_bottle x2", new ItemStack(Items.EXPERIENCE_BOTTLE, 2), false);
        this.useOnce("wind_charge x2", new ItemStack(Items.WIND_CHARGE, 2), false);
        this.useOnce("splash_potion x1", new ItemStack(Items.SPLASH_POTION), false);
        this.useOnce("iron_helmet x1", new ItemStack(Items.IRON_HELMET), false);
        this.useOnce("shield x1", new ItemStack(Items.SHIELD), false);
        this.useOnce("spyglass x1", new ItemStack(Items.SPYGLASS), false);

        this.out.append("/* ItemStack.use of Item.use overrides in a client-side player's main hand\n"
            + " * (MultiPlayerGameMode.useItem's setItemInHand): the stack used (item key,\n"
            + " * count, DataComponentPatch.STREAM_CODEC bytes, infinite materials, fall\n"
            + " * flying), the scene (yaw, pitch, the block set and its state id, -1\n"
            + " * without one), then the InteractionResult, the registry id and count of\n"
            + " * the item left in the hand (0, 0 when empty), LivingEntity.isUsingItem and\n"
            + " * the ItemCooldowns.tick calls until isOnCooldown(stackBeforeUse) is false */\n");
        this.out.append("static const UseCase use_cases[").append(this.useRows.size()).append("] = {\n");
        this.useRows.forEach(this.out::append);
        this.out.append("};\n");

        // BundleItem.use starts a use whose ticks drop the contents (BundleContents.Mutable.removeOne): not modelled
        this.refusedOnce("bundle x1: the use that drops the contents", new ItemStack(Items.BUNDLE), Scene.AIR);
        this.refusedOnce("lily_pad x3, use_remainder stone: the remainder handed out after the placement", with(new ItemStack(Items.LILY_PAD, 3), 0.0F, true, false),
            new Scene(-90.0F, 41.0F, new BlockPos(2, 63, 0), Blocks.WATER.defaultBlockState()));
        this.refusedOnce("lily_pad x3 on a kelp plant: the plant under it turns into a kelp of a random age", new ItemStack(Items.LILY_PAD, 3),
            new Scene(-90.0F, 41.0F, new BlockPos(2, 63, 0), Blocks.KELP_PLANT.defaultBlockState()));
        // what Mojang does where the library refuses the use before sending anything
        this.out.append("/* Uses the library refuses before sending anything, with Mojang's outcome\n"
            + " * in the columns of use_cases */\n");
        this.out.append("static const UseCase use_refused_cases[").append(this.refusedRows.size()).append("] = {\n");
        this.refusedRows.forEach(this.out::append);
        this.out.append("};\n");

        for (ClipContext.Fluid fluid : new ClipContext.Fluid[] {ClipContext.Fluid.NONE, ClipContext.Fluid.SOURCE_ONLY, ClipContext.Fluid.ANY}) {
            this.rayOnce(Scene.AIR, fluid);
            this.rayOnce(Scene.down(63, stone), fluid);
            this.rayOnce(Scene.down(63, water), fluid);
            this.rayOnce(Scene.down(63, flowing), fluid);
            this.rayOnce(Scene.down(63, lava), fluid);
            this.rayOnce(Scene.down(63, frame), fluid);
            this.rayOnce(Scene.down(63, Blocks.SHORT_GRASS.defaultBlockState()), fluid);
            this.rayOnce(new Scene(30.0F, 40.0F, new BlockPos(-1, 63, 2), Blocks.OAK_SLAB.defaultBlockState()), fluid);
            this.rayOnce(Scene.down(61, water), fluid);
            this.rayOnce(Scene.down(60, water), fluid);
            this.rayOnce(diagonal, fluid);
            this.rayOnce(diagonalWater, fluid);
        }
        this.out.append("/* Item.getPlayerPOVHitResult in the scenes (yaw, pitch, the block set and\n"
            + " * its state id) per ClipContext.Fluid: whether the ray misses, the\n"
            + " * BlockHitResult's block position, Direction.get3DDataValue and location */\n");
        this.out.append("static const RayCase ray_cases[").append(this.rayRows.size()).append("] = {\n");
        this.rayRows.forEach(this.out::append);
        this.out.append("};\n");

        // ItemStack.useOn: the eye of ender on a frame, and the use_cooldown of a placed block
        BlockState eyed = frame.setValue(EndPortalFrameBlock.HAS_EYE, true);
        Scene onStone = new Scene(30.0F, 40.0F, new BlockPos(-1, 63, 2), stone);
        this.useOnOnce("ender_eye x2", new ItemStack(Items.ENDER_EYE, 2), false, Scene.down(63, stone));
        this.useOnOnce("ender_eye x2", new ItemStack(Items.ENDER_EYE, 2), false, Scene.down(63, frame));
        this.useOnOnce("ender_eye x2, use_cooldown 0.5 s", with(new ItemStack(Items.ENDER_EYE, 2), 0.5F, false, false), false, Scene.down(63, frame));
        this.useOnOnce("ender_eye x2, use_remainder stone, use_cooldown 0.5 s", with(new ItemStack(Items.ENDER_EYE, 2), 0.5F, true, false), false, Scene.down(63, frame));
        this.useOnOnce("ender_eye x2, the frame has its eye", new ItemStack(Items.ENDER_EYE, 2), false, Scene.down(63, eyed));
        this.useOnOnce("stone x3", new ItemStack(Items.STONE, 3), false, onStone);
        this.useOnOnce("stone x3, use_cooldown 0.5 s", with(new ItemStack(Items.STONE, 3), 0.5F, false, false), false, onStone);
        this.useOnOnce("stone x3, use_cooldown 0.5 s, infinite materials", with(new ItemStack(Items.STONE, 3), 0.5F, false, false), true, onStone);
        this.useOnOnce("stone x3, use_remainder stone, use_cooldown 0.5 s, infinite materials", with(new ItemStack(Items.STONE, 3), 0.5F, true, false), true, onStone);
        this.out.append("/* ItemStack.useOn of the main hand on the block the scene's player looks at\n"
            + " * (the item half of MultiPlayerGameMode.performUseItemOn), in the columns\n"
            + " * of use_cases */\n");
        this.out.append("static const UseCase use_on_cases[").append(this.useOnRows.size()).append("] = {\n");
        this.useOnRows.forEach(this.out::append);
        this.out.append("};\n");

        // the outline of the blocks with a random offset: only some getShape overrides move with it
        List<String> outlineRows = new ArrayList<>();
        Arena shapes = new Arena(this.env);
        for (Block block : BuiltInRegistries.BLOCK) {
            BlockState state = block.defaultBlockState();
            if (!state.hasOffsetFunction()) {
                continue;
            }
            for (BlockPos pos : new BlockPos[] {new BlockPos(3, 70, 5), new BlockPos(-7, 12, 9)}) {
                AABB bounds = state.getShape(shapes.level, pos, CollisionContext.empty()).bounds();
                outlineRows.add("    /* " + BuiltInRegistries.BLOCK.getKey(block).getPath() + " */\n    {" + Block.getId(state) + ", " + pos.getX() + ", " + pos.getY() + ", "
                    + pos.getZ() + ",\n        " + Double.toString(bounds.minX) + ", " + Double.toString(bounds.minY) + ", " + Double.toString(bounds.minZ) + ", "
                    + Double.toString(bounds.maxX) + ", " + Double.toString(bounds.maxY) + ", " + Double.toString(bounds.maxZ) + "},\n");
            }
        }
        this.out.append("/* BlockState.getShape(level, pos).bounds() of the default state of every\n"
            + " * block with an offset function (BlockBehaviour.Properties.offsetType), at\n"
            + " * two positions: the state id, the position, then min and max */\n");
        this.out.append("static const OutlineCase outline_cases[").append(outlineRows.size()).append("] = {\n");
        outlineRows.forEach(this.out::append);
        this.out.append("};\n");
        this.end("uses");
    }

    // ------------------------------------------------------- fluid uses

    record FluidOutcome(String kind, int[] after, String inventory, int handItem, int handCount, boolean dropped, int ticks) {
    }

    String patchOf(final ItemStack stack) {
        return stack.getComponentsPatch().isEmpty() ? "" : this.encode(DataComponentPatch.STREAM_CODEC, stack.getComponentsPatch());
    }

    /* The item part of MultiPlayerGameMode.useItem for the main hand (slot
     * 0) of a new client-side player at (0.5, 64, 0.5), in an arena of air
     * with at most two blocks (null for none). Looking straight down: block
     * at (0, 63, 0) over floor at (0, 62, 0). With side, looking east and
     * 16 degrees down at the west face of floor at (3, 64, 0), over the top
     * of block at (2, 64, 0). The level's random is seeded. Another stack
     * may sit in a slot, and full fills every empty main slot with 64
     * sticks. The states after are the floor's, the block's and the one
     * above the block. */
    FluidOutcome fluidUse(final ItemStack stack, final boolean infiniteMaterials, final boolean shift, final boolean nether, final boolean side,
        final BlockState block, final BlockState floor, final int otherSlot, final ItemStack other, final boolean full) {
        Arena arena = nether ? new Arena(this.env, BuiltinDimensionTypes.NETHER) : new Arena(this.env);
        BlockPos floorPos = side ? new BlockPos(3, 64, 0) : new BlockPos(0, 62, 0);
        BlockPos blockPos = side ? new BlockPos(2, 64, 0) : new BlockPos(0, 63, 0);
        if (floor != null) {
            arena.setBlock(floorPos, floor);
        }
        arena.level.getRandom().setSeed(0x5eedL);
        OracleEnv.LocalPlayerStandIn player = this.playerIn(arena,
            new Scene(side ? -90.0F : 0.0F, side ? 16.0F : 90.0F, block == null ? null : blockPos, block));
        player.getAbilities().instabuild = infiniteMaterials;
        player.setShiftKeyDown(shift);
        ItemStack before = stack.copy();
        player.setItemInHand(InteractionHand.MAIN_HAND, stack);
        if (other != null) {
            player.getInventory().setItem(otherSlot, other);
        }
        if (full) {
            for (int slot = 0; slot < 36; slot++) {
                if (player.getInventory().getItem(slot).isEmpty()) {
                    player.getInventory().setItem(slot, new ItemStack(Items.STICK, 64));
                }
            }
        }
        ItemStack held = player.getItemInHand(InteractionHand.MAIN_HAND);
        InteractionResult result = held.use(arena.level, player, InteractionHand.MAIN_HAND);
        ItemStack left = player.getItemInHand(InteractionHand.MAIN_HAND);
        if (result instanceof InteractionResult.Success success && success.heldItemTransformedTo() != null) {
            left = success.heldItemTransformedTo();
        }
        if (left != held) {
            player.setItemInHand(InteractionHand.MAIN_HAND, left);
        }
        String kind;
        if (result instanceof InteractionResult.Success success) {
            kind = "USE_RESULT_SUCCESS_" + success.swingSource().name();
        } else if (result instanceof InteractionResult.Fail) {
            kind = "USE_RESULT_FAIL";
        } else if (result instanceof InteractionResult.Pass) {
            kind = "USE_RESULT_PASS";
        } else {
            throw new IllegalStateException("unexpected InteractionResult " + result);
        }
        int[] after = {Block.getId(arena.level.getBlockState(floorPos)), Block.getId(arena.level.getBlockState(blockPos)),
            Block.getId(arena.level.getBlockState(blockPos.above()))};
        StringBuilder inventory = new StringBuilder();
        for (int slot = 0; slot < player.getInventory().getContainerSize(); slot++) {
            ItemStack item = player.getInventory().getItem(slot);
            if (!item.isEmpty()) {
                inventory.append(slot).append(':').append(BuiltInRegistries.ITEM.getId(item.getItem())).append(':').append(item.getCount()).append(':')
                    .append(this.patchOf(item)).append(',');
            }
        }
        ItemCooldowns cooldowns = player.getCooldowns();
        int ticks = 0;
        while (cooldowns.isOnCooldown(before) && ticks < 1000) {
            cooldowns.tick();
            ticks++;
        }
        ItemStack hand = player.getItemInHand(InteractionHand.MAIN_HAND);
        return new FluidOutcome(kind, after, inventory.toString(), hand.isEmpty() ? 0 : BuiltInRegistries.ITEM.getId(hand.getItem()), hand.getCount(),
            player.isSwinging(), ticks);
    }

    final List<String> fluidRows = new ArrayList<>();

    static String stateName(final BlockState state) {
        return state == null ? "nothing" : BuiltInRegistries.BLOCK.getKey(state.getBlock()).getPath() + " (state " + Block.getId(state) + ")";
    }

    /* One row of fluid_cases */
    void fluidOnce(final String comment, final ItemStack stack, final boolean infiniteMaterials, final boolean shift, final boolean nether, final BlockState block,
        final BlockState floor, final int otherSlot, final ItemStack other, final boolean full) {
        this.fluidOnce(comment, stack, infiniteMaterials, shift, nether, false, block, floor, otherSlot, other, full);
    }

    void fluidOnce(final String comment, final ItemStack stack, final boolean infiniteMaterials, final boolean shift, final boolean nether, final boolean side,
        final BlockState block, final BlockState floor, final int otherSlot, final ItemStack other, final boolean full) {
        String key = BuiltInRegistries.ITEM.getKey(stack.getItem()).toString();
        int count = stack.getCount();
        String patch = this.patchOf(stack);
        String otherColumns = other == null ? "-1, 0, 0, \"\""
            : otherSlot + ", " + BuiltInRegistries.ITEM.getId(other.getItem()) + ", " + other.getCount() + ", \"" + this.patchOf(other) + "\"";
        FluidOutcome outcome = this.fluidUse(stack, infiniteMaterials, shift, nether, side, block, floor, otherSlot, other == null ? null : other.copy(), full);
        this.fluidRows.add("    /* " + comment + ": " + stateName(block) + (side ? " beside " : " over ") + stateName(floor) + " */\n    {\"" + key + "\", " + count + ", \""
            + patch + "\", " + infiniteMaterials + ", " + shift + ", " + nether + ", " + side + ", " + (block == null ? -1 : Block.getId(block)) + ", " + (floor == null ? -1 : Block.getId(floor)) + ", "
            + otherColumns + ", " + full + ",\n        " + outcome.kind + ", {" + outcome.after[0] + ", " + outcome.after[1] + ", " + outcome.after[2] + "}, \""
            + outcome.inventory + "\", " + outcome.dropped + ", " + outcome.ticks + "},\n");
    }

    void fluidOnce(final String comment, final ItemStack stack, final boolean infiniteMaterials, final BlockState block, final BlockState floor) {
        this.fluidOnce(comment, stack, infiniteMaterials, false, false, block, floor, -1, null, false);
    }

    static ItemStack stacked(final ItemStack stack, final int count) {
        stack.set(DataComponents.MAX_STACK_SIZE, 16);
        stack.setCount(count);
        return stack;
    }

    final List<String> eggRows = new ArrayList<>();

    /* One row of egg_cases: a stack in the main hand of a new client-side
     * player in a level of the given Difficulty, in the scene; the item
     * part of MultiPlayerGameMode.useItem (ItemStack.use), or with onBlock
     * that of performUseItemOn (ItemStack.useOn on the block the player
     * looks at): the InteractionResult, the item and count left in the hand
     * and the ItemCooldowns.tick calls until the stack is off cooldown. */
    void eggOnce(final String comment, final ItemStack stack, final net.minecraft.world.Difficulty difficulty, final Scene scene, final boolean onBlock) {
        String key = BuiltInRegistries.ITEM.getKey(stack.getItem()).toString();
        int count = stack.getCount();
        String patch = stack.getComponentsPatch().isEmpty() ? "" : this.encode(DataComponentPatch.STREAM_CODEC, stack.getComponentsPatch());
        Arena arena = new Arena(this.env);
        ((net.minecraft.client.multiplayer.ClientLevel.ClientLevelData)arena.level.getLevelData()).setDifficulty(difficulty);
        if (arena.level.getDifficulty() != difficulty) {
            throw new IllegalStateException("difficulty of " + comment);
        }
        OracleEnv.LocalPlayerStandIn player = this.playerIn(arena, scene);
        ItemStack before = stack.copy();
        player.setItemInHand(InteractionHand.MAIN_HAND, stack);
        ItemStack held = player.getItemInHand(InteractionHand.MAIN_HAND);
        InteractionResult result;
        if (onBlock) {
            Vec3 from = player.getEyePosition();
            Vec3 to = from.add(Player.calculateViewVector(player.getXRot(), player.getYRot()).scale(player.blockInteractionRange()));
            BlockHitResult hit = arena.level.clip(new ClipContext(from, to, ClipContext.Block.OUTLINE, ClipContext.Fluid.NONE, player));
            if (hit.getType() != HitResult.Type.BLOCK) {
                throw new IllegalStateException("no block in the scene of " + comment);
            }
            result = held.useOn(new UseOnContext(player, InteractionHand.MAIN_HAND, hit));
        } else {
            result = held.use(arena.level, player, InteractionHand.MAIN_HAND);
            if (result instanceof InteractionResult.Success success && success.heldItemTransformedTo() != null && success.heldItemTransformedTo() != held) {
                player.setItemInHand(InteractionHand.MAIN_HAND, success.heldItemTransformedTo());
            }
        }
        ItemStack hand = player.getItemInHand(InteractionHand.MAIN_HAND);
        String kind;
        if (result instanceof InteractionResult.Success success) {
            kind = "USE_RESULT_SUCCESS_" + success.swingSource().name();
        } else if (result instanceof InteractionResult.Fail) {
            kind = "USE_RESULT_FAIL";
        } else if (result instanceof InteractionResult.Pass) {
            kind = "USE_RESULT_PASS";
        } else {
            throw new IllegalStateException("unexpected InteractionResult " + result);
        }
        ItemCooldowns cooldowns = player.getCooldowns();
        int ticks = 0;
        while (cooldowns.isOnCooldown(before) && ticks < 1000) {
            cooldowns.tick();
            ticks++;
        }
        this.eggRows.add("    /* " + comment + ", " + difficulty.getSerializedName() + (onBlock ? ", useOn" : ", use") + scene.describe() + " */\n    {\"" + key + "\", "
            + count + ", \"" + patch + "\", " + difficulty.getId() + ", " + onBlock + ", " + scene.columns() + ",\n        " + kind + ", "
            + (hand.isEmpty() ? 0 : BuiltInRegistries.ITEM.getId(hand.getItem())) + ", " + hand.getCount() + ", " + ticks + "},\n");
    }

    void eggRegion() {
        this.begin("eggs");
        BlockState stone = Blocks.STONE.defaultBlockState();
        BlockState water = Blocks.WATER.defaultBlockState();
        BlockState flowing = Blocks.WATER.defaultBlockState().setValue(LiquidBlock.LEVEL, 3);
        net.minecraft.world.Difficulty peaceful = net.minecraft.world.Difficulty.PEACEFUL;
        net.minecraft.world.Difficulty normal = net.minecraft.world.Difficulty.NORMAL;
        ItemStack bare = new ItemStack(Items.PIG_SPAWN_EGG);
        bare.remove(DataComponents.ENTITY_DATA);
        ItemStack zombiePig = new ItemStack(Items.PIG_SPAWN_EGG);
        zombiePig.set(DataComponents.ENTITY_DATA, net.minecraft.world.item.component.TypedEntityData.of(net.minecraft.world.entity.EntityTypes.ZOMBIE,
            new net.minecraft.nbt.CompoundTag()));
        ItemStack pigZombie = new ItemStack(Items.ZOMBIE_SPAWN_EGG);
        net.minecraft.nbt.CompoundTag named = new net.minecraft.nbt.CompoundTag();
        named.putString("CustomName", "x");
        pigZombie.set(DataComponents.ENTITY_DATA, net.minecraft.world.item.component.TypedEntityData.of(net.minecraft.world.entity.EntityTypes.PIG, named));
        for (boolean onBlock : new boolean[] {false, true}) {
            if (!onBlock) {
                this.eggOnce("pig_spawn_egg x2: the ray misses", new ItemStack(Items.PIG_SPAWN_EGG, 2), normal, Scene.AIR, false);
                this.eggOnce("zombie_spawn_egg x1: the ray misses", new ItemStack(Items.ZOMBIE_SPAWN_EGG), peaceful, Scene.AIR, false);
                this.eggOnce("pig_spawn_egg x2: a water source", new ItemStack(Items.PIG_SPAWN_EGG, 2), normal, Scene.down(63, water), false);
                this.eggOnce("pig_spawn_egg x2: flowing water is not picked", new ItemStack(Items.PIG_SPAWN_EGG, 2), normal, Scene.down(63, flowing), false);
                this.eggOnce("zombie_spawn_egg x1: a water source", new ItemStack(Items.ZOMBIE_SPAWN_EGG), peaceful, Scene.down(63, water), false);
            }
            Scene onStone = Scene.down(63, stone);
            this.eggOnce("pig_spawn_egg x2", new ItemStack(Items.PIG_SPAWN_EGG, 2), normal, onStone, onBlock);
            this.eggOnce("pig_spawn_egg x2", new ItemStack(Items.PIG_SPAWN_EGG, 2), peaceful, onStone, onBlock);
            for (net.minecraft.world.Difficulty difficulty : net.minecraft.world.Difficulty.values()) {
                this.eggOnce("zombie_spawn_egg x1", new ItemStack(Items.ZOMBIE_SPAWN_EGG), difficulty, onStone, onBlock);
            }
            this.eggOnce("pig_spawn_egg x1 without entity_data", bare.copy(), normal, onStone, onBlock);
            this.eggOnce("pig_spawn_egg x1 with the entity_data of a zombie", zombiePig.copy(), normal, onStone, onBlock);
            this.eggOnce("pig_spawn_egg x1 with the entity_data of a zombie", zombiePig.copy(), peaceful, onStone, onBlock);
            this.eggOnce("zombie_spawn_egg x1 with the entity_data of a pig", pigZombie.copy(), peaceful, onStone, onBlock);
            this.eggOnce("pig_spawn_egg x3, use_cooldown 0.5 s", with(new ItemStack(Items.PIG_SPAWN_EGG, 3), 0.5F, false, false), normal, onStone, onBlock);
            this.eggOnce("zombie_spawn_egg x3, use_cooldown 0.5 s", with(new ItemStack(Items.ZOMBIE_SPAWN_EGG, 3), 0.5F, false, false), peaceful, onStone,
                onBlock);
            this.eggOnce("pig_spawn_egg x3, use_remainder stone, use_cooldown 0.5 s", with(new ItemStack(Items.PIG_SPAWN_EGG, 3), 0.5F, true, false), normal,
                onStone, onBlock);
        }
        this.out.append("/* SpawnEggItem.use and SpawnEggItem.useOn on a client level: the stack (item\n"
            + " * key, count, DataComponentPatch bytes), Difficulty.getId of the level,\n"
            + " * whether the item is used on the block (ItemStack.useOn) or with nothing\n"
            + " * targeted (ItemStack.use), the scene (yaw, pitch, the block set and its\n"
            + " * state id, -1 without one); then the InteractionResult, the item id and\n"
            + " * count left in the hand and the ItemCooldowns.tick calls until the stack\n"
            + " * is off cooldown */\n");
        this.out.append("static const EggCase egg_cases[").append(this.eggRows.size()).append("] = {\n");
        this.eggRows.forEach(this.out::append);
        this.out.append("};\n");

        // every spawn egg: SpawnEggItem.getType of the item's prototype
        List<String> eggs = new ArrayList<>();
        for (Item item : BuiltInRegistries.ITEM) {
            if (!(item instanceof SpawnEggItem)) {
                continue;
            }
            net.minecraft.world.entity.EntityType<?> type = SpawnEggItem.getType(new ItemStack(item));
            eggs.add("    {" + BuiltInRegistries.ITEM.getId(item) + ", " + (type == null ? -1 : BuiltInRegistries.ENTITY_TYPE.getId(type)) + "}, /* "
                + BuiltInRegistries.ITEM.getKey(item).getPath() + " */\n");
        }
        this.out.append("/* every SpawnEggItem: the item id and the entity type id of\n * SpawnEggItem.getType(new ItemStack(item)) */\n");
        this.out.append("static const int32_t egg_types[").append(eggs.size()).append("][2] = {\n");
        eggs.forEach(this.out::append);
        this.out.append("};\n");

        // every entity type: EntityType.isAllowedInPeaceful and the required features
        StringBuilder allowed = new StringBuilder();
        int column = 0;
        int types = 0;
        for (net.minecraft.world.entity.EntityType<?> type : BuiltInRegistries.ENTITY_TYPE) {
            if (BuiltInRegistries.ENTITY_TYPE.getId(type) != types) {
                throw new IllegalStateException("entity type ids are not dense");
            }
            if (!type.requiredFeatures().equals(net.minecraft.world.flag.FeatureFlags.VANILLA_SET)) {
                throw new IllegalStateException("an entity type needs more than the vanilla features: " + type);
            }
            allowed.append(column == 0 ? "    " : " ").append(type.isAllowedInPeaceful() ? "1," : "0,");
            if (++column == 40) {
                allowed.append('\n');
                column = 0;
            }
            types++;
        }
        if (column != 0) {
            allowed.append('\n');
        }
        this.out.append("/* EntityType.isAllowedInPeaceful by entity type id (every type requires\n * FeatureFlags.VANILLA_SET only) */\n");
        this.out.append("static const uint8_t entity_allowed_in_peaceful[").append(types).append("] = {\n").append(allowed).append("};\n");
        this.end("eggs");
    }

    void fluidRegion() {
        this.begin("fluids");
        BlockState stone = Blocks.STONE.defaultBlockState();
        BlockState water = Blocks.WATER.defaultBlockState();
        BlockState flowing = Blocks.WATER.defaultBlockState().setValue(LiquidBlock.LEVEL, 3);
        BlockState lava = Blocks.LAVA.defaultBlockState();
        BlockState slab = Blocks.OAK_SLAB.defaultBlockState();
        BlockState wetSlab = slab.setValue(BlockStateProperties.WATERLOGGED, true);
        BlockState wetStairs = Blocks.OAK_STAIRS.defaultBlockState().setValue(BlockStateProperties.WATERLOGGED, true);
        BlockState grass = Blocks.SHORT_GRASS.defaultBlockState();
        ItemStack waterBottle = PotionContents.createItemStack(Items.POTION, Potions.WATER);
        this.define("DataComponentPatch of PotionContents.createItemStack(Items.POTION, Potions.WATER)", "USE_WATER_POTION_PATCH", this.patchOf(waterBottle));

        // BucketItem.use of a bucket that holds a fluid: emptyContents, then ItemUtils.createFilledResult
        this.fluidOnce("water_bucket x1", new ItemStack(Items.WATER_BUCKET), false, stone, null);
        this.fluidOnce("water_bucket x1, infinite materials", new ItemStack(Items.WATER_BUCKET), true, stone, null);
        this.fluidOnce("lava_bucket x1", new ItemStack(Items.LAVA_BUCKET), false, stone, null);
        this.fluidOnce("cod_bucket x1", new ItemStack(Items.COD_BUCKET), false, stone, null);
        this.fluidOnce("axolotl_bucket x1", new ItemStack(Items.AXOLOTL_BUCKET), false, stone, null);
        this.fluidOnce("water_bucket x1, nothing in reach", new ItemStack(Items.WATER_BUCKET), false, null, null);
        this.fluidOnce("water_bucket x1, use_cooldown 0.5 s", with(new ItemStack(Items.WATER_BUCKET), 0.5F, false, false), false, stone, null);
        this.fluidOnce("water_bucket x1, use_remainder stone, use_cooldown 0.5 s", with(new ItemStack(Items.WATER_BUCKET), 0.5F, true, false), false, stone, null);
        this.fluidOnce("water_bucket x1, use_cooldown 0.5 s, a consumable of 1 s", with(new ItemStack(Items.WATER_BUCKET), 0.5F, false, true), false, stone, null);
        this.fluidOnce("water_bucket x3 (max_stack_size 16)", stacked(new ItemStack(Items.WATER_BUCKET), 3), false, stone, null);
        this.fluidOnce("water_bucket x3 (max_stack_size 16), use_remainder stone", with(stacked(new ItemStack(Items.WATER_BUCKET), 3), 0.0F, true, false), false, stone,
            null);
        this.fluidOnce("water_bucket x3 (max_stack_size 16), a full inventory", stacked(new ItemStack(Items.WATER_BUCKET), 3), false, false, false, stone, null, -1,
            null, true);
        this.fluidOnce("water_bucket x3 (max_stack_size 16), buckets x15 in slot 7", stacked(new ItemStack(Items.WATER_BUCKET), 3), false, false, false, stone, null, 7,
            new ItemStack(Items.BUCKET, 15), true);
        this.fluidOnce("water_bucket x1 into a slab", new ItemStack(Items.WATER_BUCKET), false, slab, null);
        this.fluidOnce("water_bucket x1 on a slab, sneaking", new ItemStack(Items.WATER_BUCKET), false, true, false, slab, null, -1, null, false);
        this.fluidOnce("lava_bucket x1 on a slab", new ItemStack(Items.LAVA_BUCKET), false, slab, null);
        this.fluidOnce("water_bucket x1 into a slab that holds water", new ItemStack(Items.WATER_BUCKET), false, wetSlab, null);
        this.fluidOnce("water_bucket x1 on a double slab", new ItemStack(Items.WATER_BUCKET), false, slab.setValue(SlabBlock.TYPE, SlabType.DOUBLE), null);
        this.fluidOnce("water_bucket x1 replaces grass", new ItemStack(Items.WATER_BUCKET), false, grass, stone);
        this.fluidOnce("water_bucket x1 replaces grass, sneaking", new ItemStack(Items.WATER_BUCKET), false, true, false, grass, stone, -1, null, false);
        this.fluidOnce("water_bucket x1 over water", new ItemStack(Items.WATER_BUCKET), false, water, stone);
        this.fluidOnce("water_bucket x1 over flowing water", new ItemStack(Items.WATER_BUCKET), false, flowing, stone);
        this.fluidOnce("lava_bucket x1 over water", new ItemStack(Items.LAVA_BUCKET), false, water, stone);
        this.fluidOnce("water_bucket x1 on kelp", new ItemStack(Items.WATER_BUCKET), false, Blocks.KELP.defaultBlockState(), stone);
        this.fluidOnce("water_bucket x1 on a barrier", new ItemStack(Items.WATER_BUCKET), false, Blocks.BARRIER.defaultBlockState(), null);
        this.fluidOnce("water_bucket x1 on an end portal", new ItemStack(Items.WATER_BUCKET), false, Blocks.END_PORTAL.defaultBlockState(), stone);
        // the face of a block beside the position that takes the fluid
        this.fluidOnce("water_bucket x1 on the side of stone", new ItemStack(Items.WATER_BUCKET), false, false, false, true, null, stone, -1, null, false);
        this.fluidOnce("water_bucket x1 on the side of stone, grass in the way", new ItemStack(Items.WATER_BUCKET), false, false, false, true, grass, stone, -1, null,
            false);
        this.fluidOnce("water_bucket x1 on the side of stone, an end portal in the way", new ItemStack(Items.WATER_BUCKET), false, false, false, true,
            Blocks.END_PORTAL.defaultBlockState(), stone, -1, null, false);
        this.fluidOnce("lava_bucket x1 on the side of stone, an end portal in the way", new ItemStack(Items.LAVA_BUCKET), false, false, false, true,
            Blocks.END_PORTAL.defaultBlockState(), stone, -1, null, false);
        this.fluidOnce("lava_bucket x1 on the side of stone, a slab that holds water in the way", new ItemStack(Items.LAVA_BUCKET), false, false, false, true, wetSlab,
            stone, -1, null, false);
        this.fluidOnce("water_bucket x1 on the side of a slab, sneaking", new ItemStack(Items.WATER_BUCKET), false, true, false, true, null, slab, -1, null, false);
        this.fluidOnce("water_bucket x1 in the nether", new ItemStack(Items.WATER_BUCKET), false, false, true, stone, null, -1, null, false);
        this.fluidOnce("water_bucket x1 in the nether into a slab", new ItemStack(Items.WATER_BUCKET), false, false, true, slab, null, -1, null, false);
        this.fluidOnce("cod_bucket x1 in the nether", new ItemStack(Items.COD_BUCKET), false, false, true, stone, null, -1, null, false);
        this.fluidOnce("lava_bucket x1 in the nether", new ItemStack(Items.LAVA_BUCKET), false, false, true, stone, null, -1, null, false);

        // BucketItem.use of an empty bucket: BucketPickup.pickupBlock, then ItemUtils.createFilledResult
        this.fluidOnce("bucket x1", new ItemStack(Items.BUCKET), false, water, null);
        this.fluidOnce("bucket x1, infinite materials", new ItemStack(Items.BUCKET), true, water, null);
        this.fluidOnce("bucket x1, infinite materials, a water bucket in slot 20", new ItemStack(Items.BUCKET), true, false, false, water, null, 20,
            new ItemStack(Items.WATER_BUCKET), false);
        this.fluidOnce("bucket x1, infinite materials, a water bucket on the head", new ItemStack(Items.BUCKET), true, false, false, water, null, 39,
            new ItemStack(Items.WATER_BUCKET), false);
        this.fluidOnce("bucket x1, infinite materials, a full inventory", new ItemStack(Items.BUCKET), true, false, false, water, null, -1, null, true);
        this.fluidOnce("bucket x16", new ItemStack(Items.BUCKET, 16), false, water, null);
        this.fluidOnce("bucket x16, a full inventory", new ItemStack(Items.BUCKET, 16), false, false, false, water, null, -1, null, true);
        this.fluidOnce("bucket x16, use_remainder stone, use_cooldown 0.5 s", with(new ItemStack(Items.BUCKET, 16), 0.5F, true, false), false, water, null);
        this.fluidOnce("bucket x1, use_cooldown 0.5 s", with(new ItemStack(Items.BUCKET), 0.5F, false, false), false, water, null);
        this.fluidOnce("bucket x1", new ItemStack(Items.BUCKET), false, lava, null);
        this.fluidOnce("bucket x1", new ItemStack(Items.BUCKET), false, Blocks.POWDER_SNOW.defaultBlockState(), null);
        this.fluidOnce("bucket x1", new ItemStack(Items.BUCKET), false, wetSlab, null);
        this.fluidOnce("bucket x1", new ItemStack(Items.BUCKET), false, wetStairs, null);
        this.fluidOnce("bucket x1", new ItemStack(Items.BUCKET), false, Blocks.KELP.defaultBlockState(), null);
        this.fluidOnce("bucket x1, flowing water is not picked by the ray", new ItemStack(Items.BUCKET), false, flowing, stone);
        this.fluidOnce("bucket x1 in the nether", new ItemStack(Items.BUCKET), false, false, true, water, null, -1, null, false);

        // BottleItem.use on water: ItemUtils.createFilledResult with a water bottle
        this.fluidOnce("glass_bottle x1", new ItemStack(Items.GLASS_BOTTLE), false, water, null);
        this.fluidOnce("glass_bottle x3", new ItemStack(Items.GLASS_BOTTLE, 3), false, water, null);
        this.fluidOnce("glass_bottle x3, a water bottle in slot 5", new ItemStack(Items.GLASS_BOTTLE, 3), false, false, false, water, null, 5, waterBottle.copy(),
            false);
        this.fluidOnce("glass_bottle x3, a full inventory", new ItemStack(Items.GLASS_BOTTLE, 3), false, false, false, water, null, -1, null, true);
        this.fluidOnce("glass_bottle x3, infinite materials", new ItemStack(Items.GLASS_BOTTLE, 3), true, water, null);
        this.fluidOnce("glass_bottle x3, infinite materials, a water bottle in slot 5", new ItemStack(Items.GLASS_BOTTLE, 3), true, false, false, water, null, 5,
            waterBottle.copy(), false);
        this.fluidOnce("glass_bottle x3, infinite materials, another potion in slot 5", new ItemStack(Items.GLASS_BOTTLE, 3), true, false, false, water, null, 5,
            PotionContents.createItemStack(Items.POTION, Potions.AWKWARD), false);
        this.fluidOnce("glass_bottle x3, use_cooldown 0.5 s", with(new ItemStack(Items.GLASS_BOTTLE, 3), 0.5F, false, false), false, water, null);
        this.fluidOnce("glass_bottle x3 on a slab that holds water", new ItemStack(Items.GLASS_BOTTLE, 3), false, wetSlab, null);
        this.fluidOnce("glass_bottle x3 on lava", new ItemStack(Items.GLASS_BOTTLE, 3), false, lava, null);

        this.out.append("/* The item part of MultiPlayerGameMode.useItem for buckets and bottles, in\n"
            + " * the main hand (slot 0) of a new client-side player at (0.5, 64, 0.5)\n"
            + " * looking straight down: the stack used (item key, count,\n"
            + " * DataComponentPatch.STREAM_CODEC bytes), infinite materials, the shift\n"
            + " * key, a level of the nether's dimension type, the side scene (looking\n"
            + " * east at the west face of the floor at (3, 64, 0), over the block at\n"
            + " * (2, 64, 0)) instead of the block at (0, 63, 0) over the floor at\n"
            + " * (0, 62, 0), the states of the block and the floor (-1 for none),\n"
            + " * another stack (slot, item id, count, patch; slot -1 for none), whether\n"
            + " * every other main slot holds 64 sticks; then the InteractionResult, the\n"
            + " * states of the floor, the block and the position above the block, every\n"
            + " * stack of the inventory (slot:item:count:patch,), LivingEntity.isSwinging\n"
            + " * (Player.drop of what did not fit) and the ItemCooldowns.tick calls until\n"
            + " * isOnCooldown(stackBeforeUse) is false */\n");
        this.out.append("static const FluidCase fluid_cases[").append(this.fluidRows.size()).append("] = {\n");
        this.fluidRows.forEach(this.out::append);
        this.out.append("};\n");

        // every block under a water bucket, a lava bucket and an empty bucket
        List<String> outcomes = new ArrayList<>();
        Map<String, Integer> outcomeIds = new HashMap<>();
        List<String> sweep = new ArrayList<>();
        Item[] buckets = {Items.WATER_BUCKET, Items.LAVA_BUCKET, Items.BUCKET};
        int failed = 0;
        for (Block block : BuiltInRegistries.BLOCK) {
            List<BlockState> states = new ArrayList<>();
            BlockState def = block.defaultBlockState();
            states.add(def);
            if (def.hasProperty(BlockStateProperties.WATERLOGGED)) {
                states.add(def.setValue(BlockStateProperties.WATERLOGGED, !def.getValue(BlockStateProperties.WATERLOGGED)));
            }
            if (block instanceof SlabBlock) {
                states.add(def.setValue(SlabBlock.TYPE, SlabType.DOUBLE));
            }
            if (block instanceof LiquidBlock) {
                states.add(def.setValue(LiquidBlock.LEVEL, 3));
            }
            for (BlockState state : states) {
                StringBuilder row = new StringBuilder("    {").append(Block.getId(state)).append(", {");
                for (int b = 0; b < buckets.length; b++) {
                    int id;
                    try {
                        FluidOutcome outcome = this.fluidUse(new ItemStack(buckets[b]), false, false, false, false, state, stone, -1, null, false);
                        int stoneId = Block.getId(stone);
                        String text = outcome.kind + ", " + outcome.handItem + ", " + (outcome.after[0] == stoneId ? -1 : outcome.after[0]) + ", "
                            + (outcome.after[1] == Block.getId(state) ? -1 : outcome.after[1]) + ", " + (outcome.after[2] == 0 ? -1 : outcome.after[2]);
                        Integer known = outcomeIds.get(text);
                        if (known == null) {
                            known = outcomes.size();
                            outcomeIds.put(text, known);
                            outcomes.add(text);
                        }
                        id = known;
                    } catch (RuntimeException e) {
                        id = 65535;
                        failed++;
                    }
                    row.append(id).append(b + 1 < buckets.length ? ", " : "}},");
                }
                sweep.add(row.append(" /* ").append(BuiltInRegistries.BLOCK.getKey(block).getPath()).append(" */\n").toString());
            }
        }
        this.out.append("/* The outcomes of the sweep below: the InteractionResult, the item id in\n"
            + " * the hand, and the states at y 62, 63 and 64 where they changed (-1 where\n"
            + " * they did not) */\n");
        this.out.append("static const FluidOutcome fluid_outcomes[").append(outcomes.size()).append("] = {\n");
        for (String text : outcomes) {
            this.out.append("    {").append(text).append("},\n");
        }
        this.out.append("};\n");
        this.out.append("/* A water bucket, a lava bucket and an empty bucket, one of each in the\n"
            + " * main hand outside creative, used looking straight down at a state at\n"
            + " * (0, 63, 0) over stone: the default state of every block, the same with\n"
            + " * WATERLOGGED flipped, a double slab and a flowing fluid; the index of the\n"
            + " * outcome per bucket (65535 where the bare level of the oracle threw: "
            + failed + " uses) */\n");
        this.out.append("static const FluidSweepCase fluid_sweep[").append(sweep.size()).append("] = {\n");
        sweep.forEach(this.out::append);
        this.out.append("};\n");

        // an empty bucket on a water source over every block: what the block below does when the water goes
        List<String> floors = new ArrayList<>();
        int floorsFailed = 0;
        for (Block block : BuiltInRegistries.BLOCK) {
            BlockState state = block.defaultBlockState();
            String row;
            try {
                FluidOutcome outcome = this.fluidUse(new ItemStack(Items.BUCKET), false, false, false, false, water, state, -1, null, false);
                row = "    {" + Block.getId(state) + ", " + outcome.kind + ", " + outcome.handItem + ", " + outcome.after[0] + ", " + outcome.after[1] + ", "
                    + outcome.after[2] + "},";
            } catch (RuntimeException e) {
                floorsFailed++;
                continue;
            }
            floors.add(row + " /* " + BuiltInRegistries.BLOCK.getKey(block).getPath() + " */\n");
        }
        this.out.append("/* An empty bucket, one in the main hand outside creative, used looking\n"
            + " * straight down at a water source at (0, 63, 0) over the default state of\n"
            + " * every block at (0, 62, 0): the floor's state, the InteractionResult, the\n"
            + " * item id in the hand and the states at y 62, 63 and 64 (" + floorsFailed + " floors left\n"
            + " * out where the bare level of the oracle threw) */\n");
        this.out.append("static const FluidFloorCase fluid_floors[").append(floors.size()).append("] = {\n");
        floors.forEach(this.out::append);
        this.out.append("};\n");
        this.end("fluids");
    }

    // ---------------------------------------------------------------- main

    // ------------------------------------------------------------ consume

    final List<String> consumeRows = new ArrayList<>();

    /* the stack with a consumable that has no duration (consume_seconds 0) */
    static ItemStack instant(final ItemStack stack) {
        stack.set(DataComponents.CONSUMABLE, Consumable.builder().consumeSeconds(0.0F).build());
        return stack;
    }

    static ItemStack stew(final ItemStack stack, final int jumpTicks, final int blindTicks) {
        List<net.minecraft.world.item.component.SuspiciousStewEffects.Entry> entries = new ArrayList<>();
        if (jumpTicks != 0) {
            entries.add(new net.minecraft.world.item.component.SuspiciousStewEffects.Entry(net.minecraft.world.effect.MobEffects.JUMP_BOOST, jumpTicks));
        }
        if (blindTicks != 0) {
            entries.add(new net.minecraft.world.item.component.SuspiciousStewEffects.Entry(net.minecraft.world.effect.MobEffects.BLINDNESS, blindTicks));
        }
        stack.set(DataComponents.SUSPICIOUS_STEW_EFFECTS, new net.minecraft.world.item.component.SuspiciousStewEffects(entries));
        return stack;
    }

    static ItemStack ominous(final ItemStack stack, final int amplifier) {
        stack.set(DataComponents.OMINOUS_BOTTLE_AMPLIFIER, new net.minecraft.world.item.component.OminousBottleAmplifier(amplifier));
        return stack;
    }

    /* One row of consume_cases. Before: the stack in the main hand (item
     * key, count, DataComponentPatch bytes), infinite materials,
     * FoodData.foodLevel (the saturation is 5), an item worn before (its
     * key and Inventory slot, "" and -1 without one), whether slots 1 to 35
     * hold stone x64, and a jump boost the player has (amplifier, ticks; 0
     * ticks for none). Mode 0 is the item part of
     * MultiPlayerGameMode.useItem (ItemStack.use, then the hand holds what a
     * Success names or what the use left); mode 1 follows it with
     * Player.handleEntityEvent(9); mode 2 puts a copy of the stack in the
     * hand before the event (another ItemStack object). After: the
     * InteractionResult of the use, the item and count in the hand, whether
     * an item is in use, the ItemCooldowns.tick calls until the stack before
     * the use is off cooldown, the food level and the bits of the
     * saturation, the active effects with a registry id below 32 as a
     * bitmask, the jump boost (present, amplifier, ticks, the length of its
     * hiddenEffect chain, the first hidden amplifier and ticks), whether
     * LivingEntity.drop swung the arm, and the other inventory slots that
     * are not empty as "slot:item*count " (the off hand is left out). */
    void consumeOnce(final String comment, final ItemStack stack, final boolean infiniteMaterials, final int foodBefore, final ItemStack worn,
        final boolean full, final int jumpAmplifier, final int jumpTicks, final int mode) throws ReflectiveOperationException {
        String key = BuiltInRegistries.ITEM.getKey(stack.getItem()).toString();
        int count = stack.getCount();
        String patch = stack.getComponentsPatch().isEmpty() ? "" : this.encode(DataComponentPatch.STREAM_CODEC, stack.getComponentsPatch());
        Arena arena = new Arena(this.env);
        OracleEnv.ClientWorld level = arena.level;
        OracleEnv.LocalPlayerStandIn player = this.playerIn(arena, Scene.AIR);
        player.getAbilities().instabuild = infiniteMaterials;
        player.getFoodData().setFoodLevel(foodBefore);
        player.getFoodData().setSaturation(5.0F);
        net.minecraft.world.entity.player.Inventory inventory = player.getInventory();
        String wornKey = "";
        int wornSlot = -1;
        if (worn != null) {
            wornKey = BuiltInRegistries.ITEM.getKey(worn.getItem()).toString();
            player.setItemSlot(player.getEquipmentSlotForItem(worn), worn);
            for (int slot = 0; slot < inventory.getContainerSize(); slot++) {
                if (inventory.getItem(slot) == worn) {
                    wornSlot = slot;
                }
            }
            if (wornSlot < 0) {
                throw new IllegalStateException("worn item of " + comment);
            }
        }
        if (full) {
            for (int slot = 1; slot < 36; slot++) {
                inventory.setItem(slot, new ItemStack(Items.STONE, 64));
            }
        }
        if (jumpTicks != 0) {
            player.addEffect(new net.minecraft.world.effect.MobEffectInstance(net.minecraft.world.effect.MobEffects.JUMP_BOOST, jumpTicks, jumpAmplifier));
        }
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
        if (mode != 0) {
            if (!player.isUsingItem()) {
                throw new IllegalStateException("nothing in use: " + comment);
            }
            if (mode == 2) {
                player.setItemInHand(InteractionHand.MAIN_HAND, player.getItemInHand(InteractionHand.MAIN_HAND).copy());
            }
            player.handleEntityEvent((byte) 9);
        }
        ItemStack hand = player.getItemInHand(InteractionHand.MAIN_HAND);
        String kind;
        if (result instanceof InteractionResult.Success success) {
            kind = "USE_RESULT_SUCCESS_" + success.swingSource().name();
        } else if (result instanceof InteractionResult.Fail) {
            kind = "USE_RESULT_FAIL";
        } else if (result instanceof InteractionResult.Pass) {
            kind = "USE_RESULT_PASS";
        } else {
            throw new IllegalStateException("unexpected InteractionResult " + result);
        }
        ItemCooldowns cooldowns = player.getCooldowns();
        int ticks = 0;
        while (cooldowns.isOnCooldown(before) && ticks < 1000) {
            cooldowns.tick();
            ticks++;
        }
        int effects = 0;
        for (net.minecraft.world.effect.MobEffectInstance instance : player.getActiveEffects()) {
            int id = BuiltInRegistries.MOB_EFFECT.getId(instance.getEffect().value());
            if (id >= 0 && id < 32) {
                effects |= 1 << id;
            }
        }
        net.minecraft.world.effect.MobEffectInstance jump = player.getEffect(net.minecraft.world.effect.MobEffects.JUMP_BOOST);
        int hidden = 0;
        int hiddenAmplifier = 0;
        int hiddenTicks = 0;
        if (jump != null) {
            java.lang.reflect.Field field = net.minecraft.world.effect.MobEffectInstance.class.getDeclaredField("hiddenEffect");
            field.setAccessible(true);
            net.minecraft.world.effect.MobEffectInstance next = (net.minecraft.world.effect.MobEffectInstance) field.get(jump);
            if (next != null) {
                hiddenAmplifier = next.getAmplifier();
                hiddenTicks = next.getDuration();
            }
            while (next != null) {
                hidden++;
                next = (net.minecraft.world.effect.MobEffectInstance) field.get(next);
            }
        }
        StringBuilder digest = new StringBuilder();
        for (int slot = 1; slot < inventory.getContainerSize(); slot++) {
            ItemStack item = inventory.getItem(slot);
            if (slot != 40 && !item.isEmpty()) {
                digest.append(slot).append(':').append(BuiltInRegistries.ITEM.getId(item.getItem())).append('*').append(item.getCount()).append(' ');
            }
        }
        this.consumeRows.add("    /* " + comment + (mode == 1 ? ", then entity event 9" : mode == 2 ? ", another stack object in the hand, then entity event 9" : "")
            + " */\n    {\"" + key + "\", " + count + ", \"" + patch + "\", " + infiniteMaterials + ", " + foodBefore + ", \"" + wornKey + "\", " + wornSlot + ", "
            + full + ", " + jumpAmplifier + ", " + jumpTicks + ", " + mode + ",\n        " + kind + ", "
            + (hand.isEmpty() ? 0 : BuiltInRegistries.ITEM.getId(hand.getItem())) + ", " + hand.getCount() + ", " + player.isUsingItem() + ", " + ticks + ", "
            + player.getFoodData().getFoodLevel() + ", 0x" + Integer.toHexString(Float.floatToRawIntBits(player.getFoodData().getSaturationLevel())) + "U, 0x"
            + Integer.toHexString(effects) + "U, " + (jump != null) + ", " + (jump != null ? jump.getAmplifier() : 0) + ", "
            + (jump != null ? jump.getDuration() : 0) + ", " + hidden + ", " + hiddenAmplifier + ", " + hiddenTicks + ", " + player.isSwinging() + ",\n        \""
            + digest.toString().trim() + "\"},\n");
    }

    void consumeRegion() throws ReflectiveOperationException {
        this.begin("consume");
        ItemStack leather = new ItemStack(Items.LEATHER_HELMET);
        // a consumable without a duration: Consumable.startConsuming runs onConsume at once
        this.consumeOnce("apple x3, consume_seconds 0, hungry", instant(new ItemStack(Items.APPLE, 3)), false, 10, null, false, 0, 0, 0);
        this.consumeOnce("apple x3, consume_seconds 0, not hungry: Player.canEat", instant(new ItemStack(Items.APPLE, 3)), false, 20, null, false, 0, 0, 0);
        this.consumeOnce("golden_apple x1, consume_seconds 0, not hungry: canAlwaysEat", instant(new ItemStack(Items.GOLDEN_APPLE)), false, 20, null, false, 0, 0, 0);
        this.consumeOnce("apple x1, consume_seconds 0, use_remainder stone, use_cooldown 0.5 s", instant(with(new ItemStack(Items.APPLE), 0.5F, true, false)), false, 10, null, false, 0, 0, 0);
        this.consumeOnce("apple x3, consume_seconds 0, use_remainder stone", instant(with(new ItemStack(Items.APPLE, 3), 0.0F, true, false)), false, 10, null, false, 0, 0, 0);
        this.consumeOnce("apple x1, consume_seconds 0, use_remainder stone, infinite materials", instant(with(new ItemStack(Items.APPLE), 0.0F, true, false)), true, 10, null, false, 0, 0, 0);
        this.consumeOnce("suspicious_stew (jump boost 100, blindness 60), consume_seconds 0", instant(stew(new ItemStack(Items.SUSPICIOUS_STEW), 100, 60)), false, 10, null, false, 0, 0, 0);
        this.consumeOnce("suspicious_stew (jump boost 100), consume_seconds 0, jump boost II for 50 ticks", instant(stew(new ItemStack(Items.SUSPICIOUS_STEW), 100, 0)), false, 10, null, false, 1, 50, 0);
        this.consumeOnce("suspicious_stew (jump boost 100), consume_seconds 0, jump boost I for 500 ticks", instant(stew(new ItemStack(Items.SUSPICIOUS_STEW), 100, 0)), false, 10, null, false, 0, 500, 0);
        this.consumeOnce("suspicious_stew (jump boost 100), consume_seconds 0, jump boost I for 40 ticks", instant(stew(new ItemStack(Items.SUSPICIOUS_STEW), 100, 0)), false, 10, null, false, 0, 40, 0);
        this.consumeOnce("suspicious_stew (jump boost 100), consume_seconds 0, jump boost II for 500 ticks", instant(stew(new ItemStack(Items.SUSPICIOUS_STEW), 100, 0)), false, 10, null, false, 1, 500, 0);
        this.consumeOnce("ominous_bottle x2 (amplifier 2), consume_seconds 0", instant(ominous(new ItemStack(Items.OMINOUS_BOTTLE, 2), 2)), false, 20, null, false, 0, 0, 0);
        this.consumeOnce("golden_apple x1, consume_seconds 0, starving: the saturation stops at the food level", instant(new ItemStack(Items.GOLDEN_APPLE)), false, 2, null, false, 0, 0, 0);
        this.consumeOnce("honey_bottle x1, consume_seconds 0", instant(new ItemStack(Items.HONEY_BOTTLE)), false, 10, null, false, 0, 0, 0);
        this.consumeOnce("honey_bottle x3, consume_seconds 0", instant(new ItemStack(Items.HONEY_BOTTLE, 3)), false, 10, null, false, 0, 0, 0);
        // Equippable.swapWithEquipmentSlot of a stack of more than one item, and what an instant equip adds
        this.consumeOnce("iron_helmet x2", new ItemStack(Items.IRON_HELMET, 2), false, 20, null, false, 0, 0, 0);
        this.consumeOnce("iron_helmet x2, a leather helmet on", new ItemStack(Items.IRON_HELMET, 2), false, 20, leather.copy(), false, 0, 0, 0);
        this.consumeOnce("iron_helmet x2, a leather helmet on, no room", new ItemStack(Items.IRON_HELMET, 2), false, 20, leather.copy(), true, 0, 0, 0);
        this.consumeOnce("iron_helmet x2, a leather helmet on, infinite materials", new ItemStack(Items.IRON_HELMET, 2), true, 20, leather.copy(), false, 0, 0, 0);
        this.consumeOnce("iron_helmet x2, a leather helmet on, no room, infinite materials", new ItemStack(Items.IRON_HELMET, 2), true, 20, leather.copy(), true, 0, 0, 0);
        this.consumeOnce("iron_helmet x1, use_remainder stone, use_cooldown 0.5 s", with(new ItemStack(Items.IRON_HELMET), 0.5F, true, false), false, 20, null, false, 0, 0, 0);
        this.consumeOnce("iron_helmet x1, use_remainder stone, a leather helmet on", with(new ItemStack(Items.IRON_HELMET), 0.0F, true, false), false, 20, leather.copy(), false, 0, 0, 0);
        this.consumeOnce("iron_helmet x2, use_remainder stone, use_cooldown 0.5 s", with(new ItemStack(Items.IRON_HELMET, 2), 0.5F, true, false), false, 20, null, false, 0, 0, 0);
        this.consumeOnce("iron_helmet x1, use_remainder stone, infinite materials", with(new ItemStack(Items.IRON_HELMET), 0.0F, true, false), true, 20, null, false, 0, 0, 0);
        // a thrown item with a remainder
        this.consumeOnce("snowball x1, use_remainder stone", with(new ItemStack(Items.SNOWBALL), 0.0F, true, false), false, 20, null, false, 0, 0, 0);
        this.consumeOnce("snowball x2, use_remainder stone, use_cooldown 0.5 s", with(new ItemStack(Items.SNOWBALL, 2), 0.5F, true, false), false, 20, null, false, 0, 0, 0);
        // Player.handleEntityEvent(9): LivingEntity.completeUsingItem
        this.consumeOnce("apple x3, hungry", new ItemStack(Items.APPLE, 3), false, 10, null, false, 0, 0, 1);
        this.consumeOnce("apple x3, hungry, infinite materials", new ItemStack(Items.APPLE, 3), true, 10, null, false, 0, 0, 1);
        this.consumeOnce("apple x3, use_cooldown 0.5 s, hungry", with(new ItemStack(Items.APPLE, 3), 0.5F, false, false), false, 18, null, false, 0, 0, 1);
        this.consumeOnce("golden_apple x1", new ItemStack(Items.GOLDEN_APPLE), false, 20, null, false, 0, 0, 1);
        this.consumeOnce("golden_apple x1, starving: the saturation stops at the food level", new ItemStack(Items.GOLDEN_APPLE), false, 2, null, false, 0, 0, 1);
        this.consumeOnce("honey_bottle x1", new ItemStack(Items.HONEY_BOTTLE), false, 10, null, false, 0, 0, 1);
        this.consumeOnce("honey_bottle x3", new ItemStack(Items.HONEY_BOTTLE, 3), false, 10, null, false, 0, 0, 1);
        this.consumeOnce("mushroom_stew x1", new ItemStack(Items.MUSHROOM_STEW), false, 10, null, false, 0, 0, 1);
        this.consumeOnce("milk_bucket x1", new ItemStack(Items.MILK_BUCKET), false, 20, null, false, 0, 0, 1);
        this.consumeOnce("suspicious_stew (jump boost 100, blindness 60), jump boost II for 50 ticks", stew(new ItemStack(Items.SUSPICIOUS_STEW), 100, 60), false, 10, null, false, 1, 50, 1);
        this.consumeOnce("ominous_bottle x1 (amplifier 1)", ominous(new ItemStack(Items.OMINOUS_BOTTLE), 1), false, 20, null, false, 0, 0, 1);
        this.consumeOnce("bread x2, use_remainder stone", with(new ItemStack(Items.BREAD, 2), 0.0F, true, false), false, 10, null, false, 0, 0, 1);
        this.consumeOnce("bow x1, infinite materials: no consumable", new ItemStack(Items.BOW), true, 20, null, false, 0, 0, 1);
        this.consumeOnce("spyglass x1: SpyglassItem.finishUsingItem", new ItemStack(Items.SPYGLASS), false, 20, null, false, 0, 0, 1);
        this.consumeOnce("shield x1: no consumable", new ItemStack(Items.SHIELD), false, 20, null, false, 0, 0, 1);
        this.consumeOnce("apple x3, hungry", new ItemStack(Items.APPLE, 3), false, 10, null, false, 0, 0, 2);
        this.out.append("/* ItemStack.use and Player.handleEntityEvent(9) on a client-side player:\n"
            + " * the uses that run Consumable.onConsume or leave more than a count behind.\n"
            + " * Before: the stack, infinite materials, the food level, the item worn and\n"
            + " * its Inventory slot, a full inventory, a jump boost (amplifier, ticks), the\n"
            + " * mode (0 the use; 1 the use, then entity event 9; 2 the use, another stack\n"
            + " * object in the hand, then entity event 9). After: the InteractionResult,\n"
            + " * the hand, LivingEntity.isUsingItem, the cooldown ticks, the food level and\n"
            + " * saturation bits, the active effects below registry id 32, the jump boost\n"
            + " * (present, amplifier, ticks, hidden effects, the first hidden one), the\n"
            + " * swing of LivingEntity.drop, the other inventory slots */\n");
        this.out.append("static const ConsumeCase consume_cases[").append(this.consumeRows.size()).append("] = {\n");
        this.consumeRows.forEach(this.out::append);
        this.out.append("};\n");

        // LivingEntity.addEffect in a row: MobEffectInstance.update and its hiddenEffect chain
        int[][][] sequences = {
            {{0, 100, 0, 1, 1}},
            {{0, 100, 0, 1, 1}, {0, 200, 0, 1, 1}},
            {{0, 200, 0, 1, 1}, {0, 100, 0, 1, 1}},
            {{0, 500, 0, 1, 1}, {2, 100, 0, 1, 1}},
            {{0, 100, 0, 1, 1}, {2, 500, 0, 1, 1}},
            {{2, 100, 0, 1, 1}, {0, 500, 0, 1, 1}},
            {{2, 500, 0, 1, 1}, {0, 100, 0, 1, 1}},
            {{0, 900, 0, 1, 1}, {1, 600, 0, 1, 1}, {2, 300, 0, 1, 1}},
            {{2, 300, 0, 1, 1}, {0, 900, 0, 1, 1}, {1, 600, 0, 1, 1}},
            {{2, 300, 0, 1, 1}, {1, 600, 0, 1, 1}, {0, 900, 0, 1, 1}},
            {{2, 300, 0, 1, 1}, {0, 900, 0, 1, 1}, {1, 1200, 0, 1, 1}},
            {{3, 100, 0, 1, 1}, {2, 200, 0, 1, 1}, {1, 300, 0, 1, 1}, {0, 400, 0, 1, 1}},
            {{0, 400, 0, 1, 1}, {1, 300, 0, 1, 1}, {2, 200, 0, 1, 1}, {3, 100, 0, 1, 1}},
            {{3, 100, 0, 1, 1}, {0, 400, 0, 1, 1}, {1, 300, 0, 1, 1}, {2, 200, 0, 1, 1}},
            {{3, 100, 0, 1, 1}, {1, 300, 0, 1, 1}, {1, 350, 0, 1, 1}},
            {{0, -1, 0, 1, 1}, {1, 100, 0, 1, 1}},
            {{1, 100, 0, 1, 1}, {0, -1, 0, 1, 1}},
            {{0, 100, 0, 1, 1}, {0, -1, 0, 1, 1}},
            {{0, -1, 0, 1, 1}, {0, 100, 0, 1, 1}},
            {{1, -1, 0, 1, 1}, {0, 100, 0, 1, 1}},
            {{0, 100, 1, 1, 1}, {0, 50, 0, 1, 1}},
            {{0, 100, 0, 1, 1}, {0, 50, 1, 1, 1}},
            {{0, 100, 0, 1, 1}, {0, 200, 1, 1, 1}},
            {{0, 100, 0, 1, 1}, {0, 50, 0, 0, 1}},
            {{0, 100, 0, 1, 1}, {0, 50, 0, 1, 0}},
            {{0, 100, 0, 0, 0}, {1, 50, 1, 1, 1}},
            {{1, 50, 1, 0, 1}, {0, 100, 0, 1, 0}},
            {{2, 100, 0, 1, 1}, {0, 500, 1, 0, 0}, {1, 300, 0, 1, 1}},
            {{300, 100, 0, 1, 1}, {255, 200, 0, 1, 1}},
            {{-3, 100, 0, 1, 1}, {0, 50, 0, 1, 1}},
        };
        this.out.append("/* LivingEntity.addEffect of jump boost instances in a row on a client-side\n"
            + " * player: the steps (amplifier, duration, ambient, visible, showIcon), then\n"
            + " * the active instance and its MobEffectInstance.hiddenEffect chain */\n");
        this.out.append("static const EffectCase effect_cases[").append(sequences.length).append("] = {\n");
        java.lang.reflect.Field hiddenField = net.minecraft.world.effect.MobEffectInstance.class.getDeclaredField("hiddenEffect");
        hiddenField.setAccessible(true);
        for (int[][] sequence : sequences) {
            Arena arena = new Arena(this.env);
            OracleEnv.LocalPlayerStandIn player = this.playerIn(arena, Scene.AIR);
            StringBuilder row = new StringBuilder("    {").append(sequence.length).append(", {");
            for (int[] step : sequence) {
                player.addEffect(new net.minecraft.world.effect.MobEffectInstance(net.minecraft.world.effect.MobEffects.JUMP_BOOST, step[1], step[0], step[2] != 0,
                    step[3] != 0, step[4] != 0));
                row.append('{').append(step[0]).append(", ").append(step[1]).append(", ").append(step[2] != 0).append(", ").append(step[3] != 0).append(", ")
                    .append(step[4] != 0).append("}, ");
            }
            row.setLength(row.length() - 2);
            row.append("},\n        ");
            StringBuilder links = new StringBuilder();
            int count = 0;
            for (net.minecraft.world.effect.MobEffectInstance link = player.getEffect(net.minecraft.world.effect.MobEffects.JUMP_BOOST); link != null;
                link = (net.minecraft.world.effect.MobEffectInstance) hiddenField.get(link)) {
                links.append('{').append(link.getAmplifier()).append(", ").append(link.getDuration()).append(", ").append(link.isAmbient()).append(", ")
                    .append(link.isVisible()).append(", ").append(link.showIcon()).append("}, ");
                count++;
            }
            links.setLength(links.length() - 2);
            row.append(count).append(", {").append(links).append("}},\n");
            this.out.append(row);
        }
        this.out.append("};\n");
        this.end("consume");
    }

    // ------------------------------------------------- game master blocks
    /* The block half of MultiPlayerGameMode.performUseItemOn for the main
     * hand (BlockState.useItemOn, then useWithoutItem after a
     * TryEmptyHandInteraction) on the blocks that implement GameMasterBlock,
     * for a client-side player with a stone in the hand, with and without
     * infinite materials, with each permission set LocalPlayer.handleEntityEvent
     * assigns for the events 24 to 28. */
    void masterRegion() {
        this.begin("masters");
        Block[] blocks = {
            Blocks.COMMAND_BLOCK, Blocks.CHAIN_COMMAND_BLOCK, Blocks.REPEATING_COMMAND_BLOCK, Blocks.STRUCTURE_BLOCK, Blocks.JIGSAW, Blocks.TEST_BLOCK,
            Blocks.TEST_INSTANCE_BLOCK,
        };
        net.minecraft.server.permissions.PermissionSet[] sets = {
            net.minecraft.server.permissions.PermissionSet.NO_PERMISSIONS,
            net.minecraft.server.permissions.LevelBasedPermissionSet.MODERATOR,
            net.minecraft.server.permissions.LevelBasedPermissionSet.GAMEMASTER,
            net.minecraft.server.permissions.LevelBasedPermissionSet.ADMIN,
            net.minecraft.server.permissions.LevelBasedPermissionSet.OWNER,
        };
        int implementers = 0;
        for (Block block : BuiltInRegistries.BLOCK) {
            if (block instanceof net.minecraft.world.level.block.GameMasterBlock) {
                implementers++;
            }
        }
        if (implementers != blocks.length) {
            throw new IllegalStateException(implementers + " blocks implement GameMasterBlock, " + blocks.length + " are listed");
        }
        List<String> rows = new ArrayList<>();
        for (Block block : blocks) {
            for (int creative = 0; creative < 2; creative++) {
                for (int level = 0; level < sets.length; level++) {
                    BlockState state = block.defaultBlockState();
                    Arena arena = new Arena(this.env);
                    OracleEnv.LocalPlayerStandIn player = this.playerIn(arena, new Scene(0.0F, 45.0F, new BlockPos(0, 63, 2), state));
                    player.getAbilities().instabuild = creative != 0;
                    player.permissions = sets[level];
                    player.setItemInHand(InteractionHand.MAIN_HAND, new ItemStack(Items.STONE, 3));
                    Vec3 from = player.getEyePosition();
                    Vec3 to = from.add(Player.calculateViewVector(player.getXRot(), player.getYRot()).scale(player.blockInteractionRange()));
                    BlockHitResult hit = arena.level.clip(new ClipContext(from, to, ClipContext.Block.OUTLINE, ClipContext.Fluid.NONE, player));
                    if (hit.getType() != HitResult.Type.BLOCK || !arena.level.getBlockState(hit.getBlockPos()).is(block)) {
                        throw new IllegalStateException("the scene's ray misses " + block);
                    }
                    BlockState clicked = arena.level.getBlockState(hit.getBlockPos());
                    InteractionResult result = InteractionResult.PASS;
                    InteractionResult itemUse = clicked.useItemOn(player.getItemInHand(InteractionHand.MAIN_HAND), arena.level, player, InteractionHand.MAIN_HAND, hit);
                    if (itemUse.consumesAction()) {
                        result = itemUse;
                    } else if (itemUse instanceof InteractionResult.TryEmptyHandInteraction) {
                        InteractionResult use = clicked.useWithoutItem(arena.level, player, hit);
                        if (use.consumesAction()) {
                            result = use;
                        }
                    }
                    String kind;
                    if (result instanceof InteractionResult.Success success) {
                        kind = "USE_RESULT_SUCCESS_" + success.swingSource().name();
                    } else if (result instanceof InteractionResult.Pass) {
                        kind = "USE_RESULT_PASS";
                    } else {
                        throw new IllegalStateException("unexpected InteractionResult " + result);
                    }
                    rows.add("    {\"" + BuiltInRegistries.BLOCK.getKey(block) + "\", " + Block.getId(state) + ", " + (creative != 0) + ", " + (24 + level) + ", " + kind + "},\n");
                }
            }
        }
        this.out.append("/* The block's own use (BlockState.useItemOn, then useWithoutItem) of the\n"
            + " * GameMasterBlocks for the main hand of a client-side player holding stone:\n"
            + " * the block and its default state, infinite materials, the entity event\n"
            + " * that set the player's permissions (24 none to 28 owner), the result (a\n"
            + " * pass goes on to the item) */\n");
        this.out.append("static const MasterCase master_cases[").append(rows.size()).append("] = {\n");
        rows.forEach(this.out::append);
        this.out.append("};\n");

        // GameMasterBlockItem.getPlacementState: the item of each block used on the top of a stone block
        int itemCount = 0;
        for (net.minecraft.world.item.Item item : BuiltInRegistries.ITEM) {
            if (item instanceof net.minecraft.world.item.GameMasterBlockItem) {
                itemCount++;
            }
        }
        if (itemCount != blocks.length) {
            throw new IllegalStateException(itemCount + " items are GameMasterBlockItems, " + blocks.length + " blocks are listed");
        }
        List<String> places = new ArrayList<>();
        // looking down at the stone ahead, and east at a stone further away
        Scene[] stones = {
            new Scene(0.0F, 60.0F, new BlockPos(0, 63, 1), Blocks.STONE.defaultBlockState()),
            new Scene(-90.0F, 30.0F, new BlockPos(3, 63, 0), Blocks.STONE.defaultBlockState()),
        };
        for (Block block : blocks) {
            if (!(block.asItem() instanceof net.minecraft.world.item.GameMasterBlockItem)) {
                throw new IllegalStateException(block + " has no GameMasterBlockItem");
            }
            for (Scene stone : stones) for (int creative = 0; creative < 2; creative++) {
                for (int level = 0; level < sets.length; level++) {
                    Arena arena = new Arena(this.env);
                    OracleEnv.LocalPlayerStandIn player = this.playerIn(arena, stone);
                    player.getAbilities().instabuild = creative != 0;
                    player.permissions = sets[level];
                    player.setItemInHand(InteractionHand.MAIN_HAND, new ItemStack(block.asItem(), 3));
                    ItemStack held = player.getItemInHand(InteractionHand.MAIN_HAND);
                    Vec3 from = player.getEyePosition();
                    Vec3 to = from.add(Player.calculateViewVector(player.getXRot(), player.getYRot()).scale(player.blockInteractionRange()));
                    BlockHitResult hit = arena.level.clip(new ClipContext(from, to, ClipContext.Block.OUTLINE, ClipContext.Fluid.NONE, player));
                    if (hit.getType() != HitResult.Type.BLOCK || hit.getDirection() != Direction.UP || !hit.getBlockPos().equals(stone.pos)) {
                        throw new IllegalStateException("the scene's ray misses the top of the stone");
                    }
                    InteractionResult result = held.useOn(new UseOnContext(player, InteractionHand.MAIN_HAND, hit));
                    String kind;
                    if (result instanceof InteractionResult.Success success) {
                        kind = "USE_RESULT_SUCCESS_" + success.swingSource().name();
                    } else if (result instanceof InteractionResult.Fail) {
                        kind = "USE_RESULT_FAIL";
                    } else if (result instanceof InteractionResult.Pass) {
                        kind = "USE_RESULT_PASS";
                    } else {
                        throw new IllegalStateException("unexpected InteractionResult " + result);
                    }
                    BlockState placed = arena.level.getBlockState(stone.pos.above());
                    places.add("    {\"" + BuiltInRegistries.ITEM.getKey(block.asItem()) + "\", " + stone.yaw + "F, " + stone.pitch + "F, " + stone.pos.getX() + ", "
                        + stone.pos.getY() + ", " + stone.pos.getZ() + ", " + (creative != 0) + ", " + (24 + level) + ", " + kind + ", "
                        + (placed.isAir() ? 0 : Block.getId(placed)) + "},\n");
                }
            }
        }
        this.out.append("/* ItemStack.useOn of three GameMasterBlockItems on the top of a stone block\n"
            + " * (GameMasterBlockItem.getPlacementState): the item, the player's yaw and\n"
            + " * pitch, the stone, infinite materials, the entity event that set the\n"
            + " * permissions, the result, the state id of the block above the stone\n"
            + " * afterwards (0 air) */\n");
        this.out.append("static const MasterPlaceCase master_place_cases[").append(places.size()).append("] = {\n");
        places.forEach(this.out::append);
        this.out.append("};\n");
        this.end("masters");
    }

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
        oracle.usesRegion();
        oracle.fluidRegion();
        oracle.eggRegion();
        oracle.boatRegion();
        oracle.padRegion();
        oracle.consumeRegion();
        oracle.masterRegion();
        Files.writeString(Path.of(args[0]), oracle.out.toString(), StandardCharsets.UTF_8);
    }
}
