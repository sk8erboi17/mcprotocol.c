import java.io.IOException;
import java.lang.reflect.Field;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import net.minecraft.block.Block;
import net.minecraft.block.BlockFence;
import net.minecraft.block.BlockFenceGate;
import net.minecraft.block.BlockPane;
import net.minecraft.block.BlockPistonBase;
import net.minecraft.block.BlockStairs;
import net.minecraft.block.ITileEntityProvider;
import net.minecraft.block.material.Material;
import net.minecraft.block.state.IBlockState;
import net.minecraft.entity.Entity;
import net.minecraft.init.Bootstrap;
import net.minecraft.util.AxisAlignedBB;
import net.minecraft.util.BlockPos;
import net.minecraft.util.Vec3;
import net.minecraft.world.IBlockAccess;
import net.minecraft.world.World;

/**
 * Per-block movement data of vanilla 1.8.8, as JSON (one block per line).
 *
 * The collision of many blocks depends on their neighbours or on the mutable
 * Block.minX..maxZ bounds, so no per-state box list is extracted: the output
 * names, for each block, the class whose addCollisionBoxesToList,
 * getCollisionBoundingBox and setBlockBoundsBasedOnState it runs, and api.c
 * ports those methods. The same goes for aiming: canCollideCheck,
 * collisionRayTrace and getSelectedBoundingBox. The oracles check the result.
 *
 * Usage: java Extract188 <out.json>
 */
public final class Extract188 {
    public static void main(final String[] args) throws Exception {
        Bootstrap.register();
        final Field materialField = Block.class.getDeclaredField("blockMaterial");
        materialField.setAccessible(true);
        final List<String> lines = new ArrayList<String>();
        for (final Object o : Block.blockRegistry) {
            final Block block = (Block) o;
            lines.add(line(block, (Material) materialField.get(block)));
        }
        final StringBuilder sb = new StringBuilder("[\n");
        for (int i = 0; i < lines.size(); i++) {
            sb.append(lines.get(i)).append(i + 1 < lines.size() ? ",\n" : "\n");
        }
        Files.write(Paths.get(args[0]), sb.append("]\n").toString().getBytes(StandardCharsets.UTF_8));
        System.err.println("wrote " + lines.size() + " blocks to " + args[0]);
    }

    private static String line(final Block block, final Material material) throws Exception {
        final int id = Block.getIdFromBlock(block);
        int metas = 0;
        for (int meta = 0; meta < 16; meta++) {
            /* ExtendedBlockStorage.get: an unregistered value reads as air. */
            final IBlockState state = (IBlockState) Block.BLOCK_STATE_IDS.getByValue(id << 4 | meta);
            if (state != null) metas |= 1 << meta;
        }
        final Class<?> type = block.getClass();
        return String.format(Locale.ROOT,
            "{\"id\":%d,\"name\":\"%s\",\"metas\":%d,\"material\":\"%s\",\"slipperiness\":%s,"
            + "\"bounds\":[%s,%s,%s,%s,%s,%s],\"add\":\"%s\",\"box\":\"%s\",\"state_bounds\":\"%s\","
            + "\"opaque_material\":%b,\"blocks_movement\":%b,\"solid\":%b,\"liquid\":%b,"
            + "\"full_cube\":%b,\"full_block\":%b,\"normal_cube\":%b,"
            + "\"fence\":%b,\"fence_gate\":%b,\"pane\":%b,\"stairs\":%b%s}",
            id, Block.blockRegistry.getNameForObject(block), metas, materialName(material),
            Float.toString(block.slipperiness),
            block.getBlockBoundsMinX(), block.getBlockBoundsMinY(), block.getBlockBoundsMinZ(),
            block.getBlockBoundsMaxX(), block.getBlockBoundsMaxY(), block.getBlockBoundsMaxZ(),
            declaring(type, "addCollisionBoxesToList", World.class, BlockPos.class, IBlockState.class,
                AxisAlignedBB.class, List.class, Entity.class),
            declaring(type, "getCollisionBoundingBox", World.class, BlockPos.class, IBlockState.class),
            declaring(type, "setBlockBoundsBasedOnState", IBlockAccess.class, BlockPos.class),
            material.isOpaque(), material.blocksMovement(), material.isSolid(), material.isLiquid(),
            block.isFullCube(), block.isFullBlock(), block.isNormalCube(),
            block instanceof BlockFence, block instanceof BlockFenceGate, block instanceof BlockPane,
            block instanceof BlockStairs, aim(block) + push(id, block));
    }

    /** What World.rayTraceBlocks and RenderGlobal.drawSelectionBox ask the block. */
    private static String aim(final Block block) throws Exception {
        final Class<?> type = block.getClass();
        int model = Block.getIdFromBlock(block);
        if (block instanceof BlockStairs) {
            final Field field = BlockStairs.class.getDeclaredField("modelBlock");
            field.setAccessible(true);
            model = Block.getIdFromBlock((Block) field.get(block));
        }
        return String.format(Locale.ROOT,
            ",\"collidable\":%b,\"check\":\"%s\",\"trace\":\"%s\",\"select\":\"%s\",\"model\":%d",
            block.isCollidable(),
            declaring(type, "canCollideCheck", IBlockState.class, boolean.class),
            declaring(type, "collisionRayTrace", World.class, BlockPos.class, Vec3.class, Vec3.class),
            declaring(type, "getSelectedBoundingBox", World.class, BlockPos.class), model);
    }

    /** What a piston asks of a block. */
    private static String push(final int id, final Block block) {
        final StringBuilder facings = new StringBuilder();
        for (int meta = 0; meta < 16; meta++) {
            final IBlockState state = (IBlockState) Block.BLOCK_STATE_IDS.getByValue(id << 4 | meta);
            /* Properties are equal when their names and types are, so a piston
             * reads the facing of any block that has one. */
            facings.append(state != null && state.getProperties().containsKey(BlockPistonBase.FACING)
                ? (char) ('0' + state.getValue(BlockPistonBase.FACING).getIndex()) : '-');
            if (state != null && state.getProperties().containsKey(BlockPistonBase.EXTENDED)
                    && !(block instanceof BlockPistonBase)) {
                throw new IllegalStateException(block + " has the property extended");
            }
        }
        return String.format(Locale.ROOT,
            ",\"tile_entity\":%b,\"hardness\":%s,\"mobility\":%d,\"facings\":\"%s\"",
            block instanceof ITileEntityProvider, Float.toString(block.getBlockHardness(null, null)),
            block.getMobilityFlag(), facings);
    }

    /** Simple name of the class whose override of the method this type runs. */
    private static String declaring(final Class<?> type, final String name, final Class<?>... params) {
        for (Class<?> c = type; c != null; c = c.getSuperclass()) {
            try {
                c.getDeclaredMethod(name, params);
                return c.getSimpleName();
            } catch (final NoSuchMethodException e) {
                continue;
            }
        }
        throw new IllegalStateException(type + "." + name);
    }

    private static String materialName(final Material material) throws IllegalAccessException {
        for (final Field f : Material.class.getFields()) {
            if (f.getType() == Material.class && f.get(null) == material) return f.getName();
        }
        throw new IllegalStateException("unnamed material");
    }
}
