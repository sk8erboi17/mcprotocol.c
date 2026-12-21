import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import net.minecraft.block.Block;
import net.minecraft.block.ITileEntityProvider;
import net.minecraft.init.Bootstrap;
import net.minecraft.tileentity.TileEntity;
import net.minecraft.world.biome.BiomeGenBase;

/**
 * What the chunk and light code of vanilla 1.8.8 asks a block, as JSON: its
 * light opacity and value, and the block entity it creates ("" for none).
 * "provider" is instanceof ITileEntityProvider: a moving piston is one, but its
 * block entity comes from the piston. "biomes" are the registered biome ids.
 *
 * Usage: java LightExtract188 <out.json>
 */
public final class LightExtract188 {
    public static void main(final String[] args) throws Exception {
        Bootstrap.register();
        final List<String> lines = new ArrayList<String>();
        for (final Object o : Block.blockRegistry) {
            final Block block = (Block) o;
            final boolean provider = block instanceof ITileEntityProvider;
            final TileEntity tile = provider && block.hasTileEntity()
                ? ((ITileEntityProvider) block).createNewTileEntity(null, 0) : null;
            lines.add(String.format(Locale.ROOT,
                "{\"id\":%d,\"name\":\"%s\",\"opacity\":%d,\"light\":%d,\"provider\":%b,"
                + "\"tile\":\"%s\"}",
                Block.getIdFromBlock(block), Block.blockRegistry.getNameForObject(block),
                block.getLightOpacity(), block.getLightValue(), provider,
                tile == null ? "" : tile.getClass().getSimpleName()));
        }
        final StringBuilder sb = new StringBuilder("{\"blocks\":[\n");
        for (int i = 0; i < lines.size(); i++) {
            sb.append(lines.get(i)).append(i + 1 < lines.size() ? ",\n" : "\n");
        }
        sb.append("],\n\"biomes\":[");
        String separator = "\n";
        for (final BiomeGenBase biome : BiomeGenBase.getBiomeGenArray()) {
            if (biome == null) continue;
            sb.append(separator).append(String.format(Locale.ROOT,
                "{\"id\":%d,\"name\":\"%s\",\"temperature\":%s,\"rain\":%b,\"snow\":%b}",
                biome.biomeID, biome.biomeName, Float.toString(biome.temperature),
                biome.canSpawnLightningBolt(), biome.getEnableSnow()));
            separator = ",\n";
        }
        sb.append("\n]}\n");
        Files.write(Paths.get(args[0]), sb.toString().getBytes(StandardCharsets.UTF_8));
        System.err.println("wrote " + lines.size() + " blocks to " + args[0]);
    }
}
