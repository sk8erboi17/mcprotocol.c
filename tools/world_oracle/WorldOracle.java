import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.PrintStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;
import net.minecraft.SharedConstants;
import net.minecraft.commands.Commands;
import net.minecraft.core.BlockPos;
import net.minecraft.core.Holder;
import net.minecraft.core.HolderSet;
import net.minecraft.core.LayeredRegistryAccess;
import net.minecraft.core.RegistryAccess;
import net.minecraft.core.component.DataComponents;
import net.minecraft.core.registries.BuiltInRegistries;
import net.minecraft.core.registries.Registries;
import net.minecraft.resources.Identifier;
import net.minecraft.server.Bootstrap;
import net.minecraft.server.RegistryLayer;
import net.minecraft.server.WorldLoader;
import net.minecraft.server.packs.repository.PackRepository;
import net.minecraft.server.packs.repository.ServerPacksSource;
import net.minecraft.server.permissions.LevelBasedPermissionSet;
import net.minecraft.util.Util;
import net.minecraft.world.effect.MobEffectInstance;
import net.minecraft.world.effect.MobEffects;
import net.minecraft.world.entity.ai.attributes.Attributes;
import net.minecraft.world.item.Item;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.item.component.Tool;
import net.minecraft.world.level.WorldDataConfiguration;
import net.minecraft.world.level.block.Block;
import net.minecraft.world.level.block.state.BlockState;
import net.minecraft.world.level.dimension.BuiltinDimensionTypes;
import net.minecraft.world.level.dimension.DimensionType;

/**
 * O1 oracle of the MEDIUM block breaking: runs Mojang's 26.3 code (a Player
 * with a real Inventory, attributes and effects, and
 * BlockStateBase.getDestroyProgress) over a matrix of blocks, tools, effects
 * and ground contact, and writes tests/fixtures/world/destroy.trace in the
 * "mcworld 1" format. Every "progress" line carries the Tool component of the
 * held item as a data component patch of a stick (rules resolved to block ids,
 * so that the C test needs no tag data) and the float bits of the result.
 *
 * Usage: WorldOracle <output.trace>
 */
public final class WorldOracle {
    private static final String[] BLOCKS = {
        "stone", "dirt", "grass_block", "oak_log", "obsidian", "sand", "bedrock", "diamond_ore",
        "glass", "oak_planks", "white_wool", "cobweb", "oak_leaves", "netherrack", "ice",
        "iron_block", "deepslate", "gravel", "clay", "snow", "sponge", "hay_block",
    };
    private static final String[] TOOLS = {
        "", "wooden_pickaxe", "stone_pickaxe", "iron_pickaxe", "diamond_pickaxe", "golden_pickaxe",
        "netherite_pickaxe", "iron_axe", "diamond_shovel", "shears", "iron_sword", "diamond_hoe",
        "wooden_shovel", "stick",
    };

    /** efficiency attribute base, haste amplifier or -1, fatigue amplifier or -1, on ground, block break speed */
    private static final double[][] VARIANTS = {
        {0.0, -1, -1, 1, 1.0},
        {0.0, -1, -1, 0, 1.0},
        {26.0, -1, -1, 1, 1.0},
        {0.0, 0, -1, 1, 1.0},
        {0.0, 2, -1, 1, 1.0},
        {26.0, 1, -1, 1, 1.0},
        {0.0, -1, 0, 1, 1.0},
        {0.0, -1, 3, 1, 1.0},
        {5.0, 4, 1, 1, 1.0},
        {0.0, -1, -1, 1, 1.5},
        {10.0, 2, -1, 0, 0.5},
    };

    private WorldOracle() {
    }

    public static void main(final String[] args) throws Exception {
        PrintStream console = System.err;
        if (args.length != 1) {
            console.println("usage: WorldOracle <output.trace>");
            System.exit(2);
        }
        SharedConstants.tryDetectVersion();
        Bootstrap.bootStrap();
        RegistryAccess.Frozen registries = loadRegistries();
        Holder<DimensionType> overworld = registries.lookupOrThrow(Registries.DIMENSION_TYPE).getOrThrow(BuiltinDimensionTypes.OVERWORLD);
        OracleLevel level = new OracleLevel(registries, overworld);
        StringBuilder out = new StringBuilder();
        out.append("mcworld 1\n");
        out.append("kind destroy\n");
        out.append("protocol 777\n");
        out.append("# tool <name> <data component patch of a stick with DataComponents.TOOL, hex>\n");
        out.append("# progress <state> <tool or -> <efficiency attribute> <haste or -1> <fatigue or -1> <on ground> <block break speed> <float bits>\n");
        for (String toolName : TOOLS) {
            if (toolName.isEmpty()) continue;
            Item item = BuiltInRegistries.ITEM.getValue(Identifier.withDefaultNamespace(toolName));
            Tool tool = new ItemStack(item).get(DataComponents.TOOL);
            out.append("tool ").append(toolName).append(' ').append(tool == null ? "-" : toolPatch(tool)).append('\n');
        }
        BlockPos pos = new BlockPos(0, 64, 0);
        int cases = 0;
        for (String blockName : BLOCKS) {
            Block block = BuiltInRegistries.BLOCK.getValue(Identifier.withDefaultNamespace(blockName));
            BlockState state = block.defaultBlockState();
            level.putBlock(pos, state);
            for (String toolName : TOOLS) {
                for (double[] variant : VARIANTS) {
                    OraclePlayer player = new OraclePlayer(level);
                    ItemStack stack = ItemStack.EMPTY;
                    if (!toolName.isEmpty()) {
                        Item item = BuiltInRegistries.ITEM.getValue(Identifier.withDefaultNamespace(toolName));
                        stack = new ItemStack(item);
                    }
                    player.getInventory().setItem(0, stack);
                    player.getInventory().setSelectedSlot(0);
                    player.getAttribute(Attributes.MINING_EFFICIENCY).setBaseValue(variant[0]);
                    player.getAttribute(Attributes.BLOCK_BREAK_SPEED).setBaseValue(variant[4]);
                    if (variant[1] >= 0) {
                        player.addEffect(new MobEffectInstance(MobEffects.HASTE, 1000, (int)variant[1]));
                    }
                    if (variant[2] >= 0) {
                        player.addEffect(new MobEffectInstance(MobEffects.MINING_FATIGUE, 1000, (int)variant[2]));
                    }
                    player.setOnGround(variant[3] != 0.0);
                    float progress = state.getDestroyProgress(player, level, pos);
                    out.append("progress ").append(Block.getId(state)).append(' ')
                        .append(toolName.isEmpty() ? "-" : toolName).append(' ')
                        .append(Double.toHexString(variant[0])).append(' ')
                        .append((int)variant[1]).append(' ').append((int)variant[2]).append(' ')
                        .append((int)variant[3]).append(' ').append(Double.toHexString(variant[4])).append(' ')
                        .append(String.format("%08x", Float.floatToRawIntBits(progress))).append('\n');
                    cases++;
                }
            }
        }
        Files.writeString(Path.of(args[0]), out.toString(), StandardCharsets.US_ASCII);
        console.println("wrote " + cases + " progress cases");
        System.exit(0);
    }

    private static void varint(final ByteArrayOutputStream out, final int value) {
        int v = value;
        while ((v & ~0x7F) != 0) {
            out.write((v & 0x7F) | 0x80);
            v >>>= 7;
        }
        out.write(v);
    }

    private static void writeFloat(final ByteArrayOutputStream out, final float value) {
        int bits = Float.floatToRawIntBits(value);
        out.write(bits >>> 24);
        out.write(bits >>> 16);
        out.write(bits >>> 8);
        out.write(bits);
    }

    /** DataComponentPatch adding DataComponents.TOOL (id 28) with the rules resolved to direct block ids. */
    private static String toolPatch(final Tool tool) {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        varint(out, 1);
        varint(out, 0);
        varint(out, 28);
        varint(out, tool.rules().size());
        for (Tool.Rule rule : tool.rules()) {
            List<Integer> ids = new ArrayList<>();
            HolderSet<Block> blocks = rule.blocks();
            for (Holder<Block> holder : blocks) {
                ids.add(BuiltInRegistries.BLOCK.getId(holder.value()));
            }
            varint(out, ids.size() + 1);
            for (int id : ids) {
                varint(out, id);
            }
            out.write(rule.speed().isPresent() ? 1 : 0);
            if (rule.speed().isPresent()) {
                writeFloat(out, rule.speed().get());
            }
            out.write(rule.correctForDrops().isPresent() ? 1 : 0);
            if (rule.correctForDrops().isPresent()) {
                out.write(rule.correctForDrops().get() ? 1 : 0);
            }
        }
        writeFloat(out, tool.defaultMiningSpeed());
        varint(out, tool.damagePerBlock());
        out.write(tool.canDestroyBlocksInCreative() ? 1 : 0);
        StringBuilder hex = new StringBuilder();
        for (byte b : out.toByteArray()) {
            hex.append(String.format("%02x", b & 0xFF));
        }
        return hex.toString();
    }

    private static RegistryAccess.Frozen loadRegistries() throws Exception {
        PackRepository packs = ServerPacksSource.createVanillaTrustedRepository();
        WorldLoader.PackConfig packConfig = new WorldLoader.PackConfig(packs, WorldDataConfiguration.DEFAULT, false, true);
        WorldLoader.InitConfig init = new WorldLoader.InitConfig(packConfig, Commands.CommandSelection.DEDICATED, LevelBasedPermissionSet.OWNER);
        LayeredRegistryAccess<RegistryLayer> layers = Util.<LayeredRegistryAccess<RegistryLayer>>blockUntilDone(
            executor -> WorldLoader.load(
                init,
                context -> new WorldLoader.DataLoadOutput<>(Boolean.TRUE, context.datapackDimensions()),
                (resources, managers, registries, cookie) -> registries,
                Util.backgroundExecutor(),
                executor
            )
        ).get();
        return layers.compositeAccess();
    }
}
