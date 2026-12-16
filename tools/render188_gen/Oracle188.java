import java.awt.image.BufferedImage;
import java.io.BufferedOutputStream;
import java.io.DataOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileNotFoundException;
import java.io.FileOutputStream;
import java.io.IOException;
import java.lang.reflect.Field;
import java.nio.ByteBuffer;
import java.util.ArrayList;
import java.util.Collection;
import java.util.Collections;
import java.util.HashMap;
import java.util.IdentityHashMap;
import java.util.List;
import java.util.Map;
import java.util.Random;
import java.util.Set;

import javax.imageio.ImageIO;

import net.minecraft.block.Block;
import net.minecraft.block.BlockLeaves;
import net.minecraft.block.properties.IProperty;
import net.minecraft.block.state.IBlockState;
import net.minecraft.client.Minecraft;
import net.minecraft.client.renderer.BlockFluidRenderer;
import net.minecraft.client.renderer.BlockModelRenderer;
import net.minecraft.client.renderer.BlockModelShapes;
import net.minecraft.client.renderer.WorldRenderer;
import net.minecraft.client.renderer.block.model.BakedQuad;
import net.minecraft.client.renderer.texture.IIconCreator;
import net.minecraft.client.renderer.texture.TextureAtlasSprite;
import net.minecraft.client.renderer.texture.TextureMap;
import net.minecraft.client.renderer.vertex.DefaultVertexFormats;
import net.minecraft.client.resources.IResource;
import net.minecraft.client.resources.IResourceManager;
import net.minecraft.client.resources.SimpleResource;
import net.minecraft.client.resources.model.IBakedModel;
import net.minecraft.client.resources.model.ModelManager;
import net.minecraft.client.resources.model.WeightedBakedModel;
import net.minecraft.client.settings.GameSettings;
import net.minecraft.init.Blocks;
import net.minecraft.init.Bootstrap;
import net.minecraft.item.Item;
import net.minecraft.tileentity.TileEntity;
import net.minecraft.tileentity.TileEntityFlowerPot;
import net.minecraft.util.BlockPos;
import net.minecraft.util.EnumFacing;
import net.minecraft.util.ResourceLocation;
import net.minecraft.world.ColorizerFoliage;
import net.minecraft.world.ColorizerGrass;
import net.minecraft.world.EnumSkyBlock;
import net.minecraft.world.IBlockAccess;
import net.minecraft.world.WorldType;
import net.minecraft.world.biome.BiomeGenBase;

/**
 * Bakes every block state with ModelBakery and renders random sections with BlockModelRenderer and
 * BlockFluidRenderer; tests/high_188_oracle_test.c compares render.m with the result.
 *
 *   Oracle188 ASSETS OUT.bin SEED SECTIONS
 */
public class Oracle188 {
    static final int N = 22, NY = 20, M = 3, MY = 2;
    static File root;

    /** Sprites with a range of their own: u = 2 * id + texel / 16. */
    static class Sprite extends TextureAtlasSprite {
        final int id;
        Sprite(String name, int id) { super(name); this.id = id; width = height = 16; }
        @Override public float getMinU() { return id * 2; }
        @Override public float getMaxU() { return id * 2 + 1; }
        @Override public float getInterpolatedU(double u) { return id * 2 + (float) u / 16.0F; }
        @Override public float getMinV() { return 0; }
        @Override public float getMaxV() { return 1; }
        @Override public float getInterpolatedV(double v) { return (float) v / 16.0F; }
    }

    static class Atlas extends TextureMap {
        final Map<String, Sprite> all = new HashMap<String, Sprite>();
        final List<Sprite> order = new ArrayList<Sprite>();
        Atlas() { super("textures"); }
        Sprite get(String name) {
            String key = new ResourceLocation(name).getResourcePath();
            Sprite s = all.get(key);
            if (s == null) {
                s = new Sprite(key, order.size());
                all.put(key, s);
                order.add(s);
                /* ItemModelGenerator reads the pixels */
                File f = new File(root, "minecraft/textures/" + key + ".png");
                try {
                    if (f.exists()) {
                        BufferedImage img = ImageIO.read(f);
                        int w = img.getWidth(), h = Math.min(img.getHeight(), w);
                        int[][] frame = {new int[w * h]};
                        img.getRGB(0, 0, w, h, frame[0], 0, w);
                        s.setFramesTextureData(new ArrayList<int[][]>(Collections.singletonList(frame)));
                        s.setIconWidth(w);
                        s.setIconHeight(h);
                    }
                } catch (IOException e) { throw new RuntimeException(e); }
            }
            return s;
        }
        @Override public void loadSprites(IResourceManager r, IIconCreator c) { get("missingno"); c.registerSprites(this); }
        @Override public TextureAtlasSprite registerSprite(ResourceLocation l) { return get(l.toString()); }
        @Override public TextureAtlasSprite getAtlasSprite(String n) { return get(n); }
        @Override public TextureAtlasSprite getMissingSprite() { return get("missingno"); }
    }

    static class Assets implements IResourceManager {
        public Set<String> getResourceDomains() { return Collections.singleton("minecraft"); }
        public IResource getResource(ResourceLocation l) throws IOException {
            File f = new File(root, l.getResourceDomain() + "/" + l.getResourcePath());
            if (!f.exists()) throw new FileNotFoundException(l.toString());
            return new SimpleResource("assets188", l, new FileInputStream(f), null, null);
        }
        public List<IResource> getAllResources(ResourceLocation l) throws IOException { return Collections.singletonList(getResource(l)); }
    }

    /** ChunkCache over random cells. */
    static class Cells implements IBlockAccess {
        int x0, y0, z0;
        final IBlockState[] st = new IBlockState[N * N * NY];
        final byte[] sky = new byte[N * N * NY], blk = new byte[N * N * NY], biome = new byte[N * N];
        final Map<BlockPos, TileEntityFlowerPot> pots = new HashMap<BlockPos, TileEntityFlowerPot>();

        int cell(BlockPos p) {
            int x = p.getX() - x0 + M, y = p.getY() - y0 + MY, z = p.getZ() - z0 + M;
            return x < 0 || y < 0 || z < 0 || x >= N || z >= N || y >= NY ? -1 : (y * N + z) * N + x;
        }
        public IBlockState getBlockState(BlockPos p) {
            int i = p.getY() < 0 || p.getY() >= 256 ? -1 : cell(p);
            return i < 0 ? Blocks.air.getDefaultState() : st[i];
        }
        int lightFor(EnumSkyBlock t, BlockPos p) {
            int i = cell(p);
            if (p.getY() < 0 || p.getY() >= 256) return t.defaultLightValue;
            return i < 0 ? 0 : t == EnumSkyBlock.SKY ? sky[i] : blk[i];
        }
        int lightExt(EnumSkyBlock t, BlockPos p) {
            if (p.getY() < 0 || p.getY() >= 256) return t.defaultLightValue;
            if (!getBlockState(p).getBlock().getUseNeighborBrightness()) return lightFor(t, p);
            int best = 0;
            for (EnumFacing f : EnumFacing.values()) best = Math.max(best, lightFor(t, p.offset(f)));
            return best;
        }
        public int getCombinedLight(BlockPos p, int min) {
            return lightExt(EnumSkyBlock.SKY, p) << 20 | Math.max(lightExt(EnumSkyBlock.BLOCK, p), min) << 4;
        }
        public TileEntity getTileEntity(BlockPos p) { return pots.get(new BlockPos(p)); }
        public boolean isAirBlock(BlockPos p) { return getBlockState(p).getBlock().getMaterial() == net.minecraft.block.material.Material.air; }
        public BiomeGenBase getBiomeGenForCoords(BlockPos p) {
            int x = p.getX() - x0 + M, z = p.getZ() - z0 + M;
            return BiomeGenBase.getBiome(biome[z * N + x] & 255);
        }
        public boolean extendedLevelsInChunkCache() { return false; }
        public int getStrongPower(BlockPos p, EnumFacing f) { IBlockState s = getBlockState(p); return s.getBlock().getStrongPower(this, p, s, f); }
        public WorldType getWorldType() { return WorldType.DEFAULT; }
    }

    static Object get(Class<?> c, Object o, String name) throws Exception { Field f = c.getDeclaredField(name); f.setAccessible(true); return f.get(o); }
    static void set(Class<?> c, Object o, String name, Object v) throws Exception { Field f = c.getDeclaredField(name); f.setAccessible(true); f.set(o, v); }

    static DataOutputStream out;

    static void model(IBakedModel m) throws Exception {
        List<BakedQuad> quads = new ArrayList<BakedQuad>();
        List<Integer> cull = new ArrayList<Integer>();
        for (EnumFacing f : EnumFacing.values()) for (BakedQuad q : m.getFaceQuads(f)) { quads.add(q); cull.add(f.getIndex()); }
        for (BakedQuad q : m.getGeneralQuads()) { quads.add(q); cull.add(-1); }
        out.writeByte(m.isAmbientOcclusion() ? 1 : 0);
        out.writeInt(quads.size());
        for (int i = 0; i < quads.size(); i++) {
            BakedQuad q = quads.get(i);
            out.writeByte(cull.get(i));
            out.writeByte(q.getFace().getIndex());
            out.writeByte(q.getTintIndex());
            int[] v = q.getVertexData();
            for (int k = 0; k < 4; k++) {
                for (int c = 0; c < 3; c++) out.writeInt(v[k * 7 + c]);
                out.writeByte(v[k * 7 + 3] & 255);
                out.writeInt(v[k * 7 + 4]);
                out.writeInt(v[k * 7 + 5]);
            }
        }
    }

    static int index(IBlockState st) {
        int n = 0;
        for (Object o : st.getProperties().keySet()) {
            IProperty p = (IProperty) o;
            List<Object> values = new ArrayList<Object>((Collection<Object>) p.getAllowedValues());
            n = n * values.size() + values.indexOf(st.getValue(p));
        }
        return n;
    }

    static int[] colormap(String name) throws Exception {
        BufferedImage img = ImageIO.read(new File(root, "minecraft/textures/colormap/" + name + ".png"));
        int[] px = new int[65536];
        img.getRGB(0, 0, 256, 256, px, 0, 256);
        return px;
    }

    public static void main(String[] args) throws Exception {
        root = new File(args[0]);
        Bootstrap.register();
        Field uf = sun.misc.Unsafe.class.getDeclaredField("theUnsafe");
        uf.setAccessible(true);
        sun.misc.Unsafe unsafe = (sun.misc.Unsafe) uf.get(null);
        Atlas atlas = new Atlas();
        Minecraft mc = (Minecraft) unsafe.allocateInstance(Minecraft.class);
        GameSettings gs = (GameSettings) unsafe.allocateInstance(GameSettings.class);
        gs.ambientOcclusion = 2;
        gs.fancyGraphics = true;
        gs.allowBlockAlternatives = true;
        mc.gameSettings = gs;
        set(Minecraft.class, null, "theMinecraft", mc);
        set(Minecraft.class, mc, "textureMapBlocks", atlas);
        ((BlockLeaves) Blocks.leaves).setGraphicsLevel(true);
        ((BlockLeaves) Blocks.leaves2).setGraphicsLevel(true);
        ColorizerGrass.setGrassBiomeColorizer(colormap("grass"));
        ColorizerFoliage.setFoliageBiomeColorizer(colormap("foliage"));
        ModelManager manager = new ModelManager(atlas);
        manager.onResourceManagerReload(new Assets());
        BlockModelShapes shapes = manager.getBlockModelShapes();
        BlockFluidRenderer fluid = new BlockFluidRenderer();
        BlockModelRenderer renderer = new BlockModelRenderer();

        out = new DataOutputStream(new BufferedOutputStream(new FileOutputStream(args[1]), 1 << 20));
        List<IBlockState> states = new ArrayList<IBlockState>();
        Map<IBlockState, Object> located = shapes.getBlockStateMapper().putAllStateModelLocations() instanceof IdentityHashMap
            ? (Map) shapes.getBlockStateMapper().putAllStateModelLocations() : new IdentityHashMap<IBlockState, Object>((Map) shapes.getBlockStateMapper().putAllStateModelLocations());
        for (Object o : Block.blockRegistry) for (Object s : ((Block) o).getBlockState().getValidStates()) if (located.containsKey(s)) states.add((IBlockState) s);
        out.writeInt(0x52313838);
        out.writeInt(states.size());
        for (IBlockState s : states) {
            IBakedModel m = shapes.getModelForState(s);
            out.writeShort(Block.getIdFromBlock(s.getBlock()));
            out.writeInt(index(s));
            out.writeByte(m == manager.getMissingModel() ? 1 : 0);
            if (m instanceof WeightedBakedModel) {
                List<?> list = (List<?>) get(WeightedBakedModel.class, m, "models");
                out.writeByte(list.size());
                for (Object w : list) {
                    out.writeInt((Integer) get(Class.forName("net.minecraft.util.WeightedRandom$Item"), w, "itemWeight"));
                    model((IBakedModel) get(w.getClass(), w, "model"));
                }
            } else {
                out.writeByte(1);
                out.writeInt(1);
                model(m);
            }
        }

        Random rnd = new Random(Long.parseLong(args[2]));
        int sections = Integer.parseInt(args[3]);
        out.writeInt(sections);
        int[][] palettes = {
            null,
            {0, 1, 85, 113, 107, 183, 139, 103, 86, 20, 166, 188},
            {0, 53, 67, 53, 67, 108, 1},
            {0, 44, 43, 126, 182, 1, 2, 98, 208},
            {0, 8, 9, 10, 11, 8, 9, 1, 20, 44, 79},
            {0, 55, 55, 93, 94, 149, 150, 75, 76, 1, 20, 44, 69, 152},
            {0, 2, 3, 31, 175, 78, 80, 106, 18, 161, 17, 83, 6, 37, 38, 110, 60},
            {0, 102, 160, 101, 20, 95, 1, 79, 165, 90, 49},
            {0, 51, 1, 5, 17, 87, 112, 53, 44, 154},
            {0, 64, 71, 26, 131, 132, 104, 105, 86, 103, 140, 60, 3},
            {1, 1, 1, 1, 0, 89, 50, 1, 4, 2, 78}
        };
        List<Integer> ids = new ArrayList<Integer>();
        for (Object o : Block.blockRegistry) ids.add(Block.getIdFromBlock((Block) o));
        WorldRenderer[] wr = new WorldRenderer[4];
        for (int i = 0; i < 4; i++) wr[i] = new WorldRenderer(1 << 22);
        for (int s = 0; s < sections; s++) {
            Cells w = new Cells();
            int[] pal = palettes[s % palettes.length];
            int density = 1 + rnd.nextInt(9);
            boolean flat = rnd.nextInt(4) == 0;
            w.x0 = (rnd.nextInt(2000) - 1000) * 16 * (rnd.nextInt(3) == 0 ? 300 : 1);
            w.z0 = (rnd.nextInt(2000) - 1000) * 16 * (rnd.nextInt(3) == 0 ? 300 : 1);
            w.y0 = rnd.nextInt(16) * 16;
            for (int i = 0; i < w.st.length; i++) {
                int y = i / (N * N) - MY + w.y0, meta = rnd.nextInt(16);
                int id = pal == null ? ids.get(rnd.nextInt(ids.size())) : pal[rnd.nextInt(pal.length)];
                if (rnd.nextInt(10) >= density || (flat && y % 3 != 0)) id = 0;
                IBlockState st = Block.BLOCK_STATE_IDS.getByValue(id << 4 | meta);
                w.st[i] = y < 0 || y >= 256 || st == null ? Blocks.air.getDefaultState() : st;
                w.sky[i] = (byte) (rnd.nextInt(3) == 0 ? 0 : rnd.nextInt(16));
                w.blk[i] = (byte) (rnd.nextInt(3) == 0 ? 0 : rnd.nextInt(16));
            }
            int biomeBase = rnd.nextInt(167);
            for (int i = 0; i < w.biome.length; i++) {
                int b = rnd.nextInt(3) == 0 ? rnd.nextInt(167) : biomeBase;
                w.biome[i] = (byte) (BiomeGenBase.getBiome(b) == null ? 0 : BiomeGenBase.getBiome(b).biomeID);
            }
            int[] potItems = {6, 31, 32, 37, 38, 39, 40, 81, 1, 0};
            List<int[]> pots = new ArrayList<int[]>();
            for (int i = 0; i < w.st.length; i++) {
                int x = i % N - M, z = i / N % N - M, y = i / (N * N) - MY;
                if (w.st[i].getBlock() != Blocks.flower_pot || x < 0 || y < 0 || z < 0 || x > 15 || y > 15 || z > 15 || pots.size() == 32) continue;
                int item = potItems[rnd.nextInt(potItems.length)], damage = rnd.nextInt(10);
                pots.add(new int[] {i, item, damage});
                w.pots.put(new BlockPos(x + w.x0, y + w.y0, z + w.z0), new TileEntityFlowerPot(Item.getItemById(item), damage));
            }
            out.writeInt(w.x0);
            out.writeInt(w.y0);
            out.writeInt(w.z0);
            for (IBlockState st : w.st) out.writeShort(Block.BLOCK_STATE_IDS.get(st));
            out.write(w.sky);
            out.write(w.blk);
            out.write(w.biome);
            out.writeInt(pots.size());
            for (int[] p : pots) { out.writeShort(p[0]); out.writeShort(p[1]); out.writeShort(p[2]); }
            for (int i = 0; i < 4; i++) { wr[i].begin(7, DefaultVertexFormats.BLOCK); wr[i].setTranslation(-w.x0, -w.y0, -w.z0); }
            int[] counts = new int[4];
            List<int[]> perBlock = new ArrayList<int[]>();
            for (int y = 0; y < 16; y++) for (int z = 0; z < 16; z++) for (int x = 0; x < 16; x++) {
                BlockPos p = new BlockPos(x + w.x0, y + w.y0, z + w.z0);
                IBlockState st = w.getBlockState(p);
                Block b = st.getBlock();
                int layer = b.getBlockLayer().ordinal(), before = wr[layer].getVertexCount();
                if (b.getRenderType() == 1) fluid.renderFluid(w, st, p, wr[layer]);
                else if (b.getRenderType() == 3) {
                    /* BlockRendererDispatcher.getModelFromBlockState */
                    IBlockState actual = b.getActualState(st, w, p);
                    IBakedModel m = shapes.getModelForState(actual);
                    if (m instanceof WeightedBakedModel) m = ((WeightedBakedModel) m).getAlternativeModel(net.minecraft.util.MathHelper.getPositionRandom(p));
                    renderer.renderModel(w, m, st, p, wr[layer]);
                }
                perBlock.add(new int[] {layer, wr[layer].getVertexCount() - before});
            }
            int[] at = new int[4];
            for (int i = 0; i < 4; i++) wr[i].finishDrawing();
            for (int[] e : perBlock) {
                ByteBuffer buf = wr[e[0]].getByteBuffer();
                out.writeByte(e[0]);
                out.writeInt(e[1]);
                for (int v = 0; v < e[1]; v++, at[e[0]]++) {
                    int o = at[e[0]] * 28;
                    for (int c = 0; c < 3; c++) out.writeInt(buf.getInt(o + c * 4));
                    for (int c = 0; c < 4; c++) out.writeByte(buf.get(o + 12 + c));
                    out.writeInt(buf.getInt(o + 16));
                    out.writeInt(buf.getInt(o + 20));
                    out.writeShort(buf.getShort(o + 24));
                    out.writeShort(buf.getShort(o + 26));
                }
            }
            for (int i = 0; i < 4; i++) wr[i].reset();
        }
        out.writeInt(atlas.order.size());
        for (Sprite sp : atlas.order) out.writeUTF(sp.getIconName());
        out.close();
        System.err.println("oracle: " + states.size() + " states, " + sections + " sections, " + atlas.order.size() + " sprites");
    }
}
