import java.io.PrintWriter;
import java.lang.reflect.Field;
import java.lang.reflect.InvocationHandler;
import java.lang.reflect.Method;
import java.lang.reflect.Proxy;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collection;
import java.util.HashSet;
import java.util.IdentityHashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.TreeMap;

import net.minecraft.block.Block;
import net.minecraft.block.BlockLeaves;
import net.minecraft.block.material.Material;
import net.minecraft.block.properties.IProperty;
import net.minecraft.block.state.IBlockState;
import net.minecraft.client.model.*;
import net.minecraft.client.renderer.ItemMeshDefinition;
import net.minecraft.client.renderer.entity.RenderItem;
import net.minecraft.client.renderer.texture.TextureMap;
import net.minecraft.client.resources.model.ModelManager;
import net.minecraft.client.resources.model.ModelResourceLocation;
import net.minecraft.init.Blocks;
import net.minecraft.init.Bootstrap;
import net.minecraft.item.Item;
import net.minecraft.item.ItemArmor;
import net.minecraft.item.ItemBlock;
import net.minecraft.item.ItemStack;
import net.minecraft.util.BlockPos;
import net.minecraft.world.ColorizerFoliage;
import net.minecraft.world.ColorizerGrass;
import net.minecraft.world.IBlockAccess;
import net.minecraft.world.biome.BiomeGenBase;
import net.minecraft.world.biome.BiomeGenMutated;

/** Writes what the 1.8.8 renderer asks of every block, biome and item. */
public class Render188 {
    static PrintWriter out;

    static String owner(Object o, String name, Class<?>... args) throws Exception {
        for (Class<?> c = o.getClass(); c != null; c = c.getSuperclass()) {
            try {
                c.getDeclaredMethod(name, args);
                return c.getSimpleName();
            } catch (NoSuchMethodException e) { }
        }
        return "Block";
    }

    static Object field(Class<?> type, Object o, String name) throws Exception {
        Field f = type.getDeclaredField(name);
        f.setAccessible(true);
        return f.get(o);
    }

    static String q(String s) { return "\"" + s.replace("\\", "\\\\").replace("\"", "\\\"") + "\""; }

    @SuppressWarnings({"unchecked", "rawtypes"})
    static String value(IProperty p, Comparable v) { return p.getName(v); }

    static boolean burns(Block b) throws Exception {
        Method m = Blocks.fire.getClass().getDeclaredMethod("getEncouragement", Block.class);
        m.setAccessible(true);
        return (Integer) m.invoke(Blocks.fire, b) > 0;
    }

    static String material(Material m) throws Exception {
        for (Field f : Material.class.getDeclaredFields()) {
            if (f.getType() == Material.class && f.get(null) == m) return f.getName();
        }
        return "?";
    }

    static String bounds(Block b) {
        return "[" + b.getBlockBoundsMinX() + "," + b.getBlockBoundsMinY() + "," + b.getBlockBoundsMinZ() + ","
            + b.getBlockBoundsMaxX() + "," + b.getBlockBoundsMaxY() + "," + b.getBlockBoundsMaxZ() + "]";
    }

    /** A world with one block at the origin. */
    static IBlockAccess alone(final IBlockState st) {
        return (IBlockAccess) Proxy.newProxyInstance(Render188.class.getClassLoader(), new Class<?>[] {IBlockAccess.class}, new InvocationHandler() {
            public Object invoke(Object proxy, Method m, Object[] args) {
                if (m.getReturnType() == IBlockState.class) return BlockPos.ORIGIN.equals(args[0]) ? st : Blocks.air.getDefaultState();
                return m.getReturnType() == boolean.class ? (Object) false : m.getReturnType() == int.class ? (Object) 0 : null;
            }
        });
    }

    static void block(Block b, Map<IBlockState, ModelResourceLocation> models, boolean first) throws Exception {
        Class<?> access = net.minecraft.world.IBlockAccess.class, pos = net.minecraft.util.BlockPos.class;
        Class<?> face = net.minecraft.util.EnumFacing.class;
        List<IProperty> props = new ArrayList<IProperty>(b.getDefaultState().getProperties().keySet());
        List<List<Comparable>> values = new ArrayList<List<Comparable>>();
        StringBuilder s = new StringBuilder();
        for (IProperty p : props) values.add(new ArrayList<Comparable>((Collection<Comparable>) p.getAllowedValues()));
        if (b instanceof BlockLeaves) ((BlockLeaves) b).setGraphicsLevel(true);
        s.append(first ? "" : ",\n").append("{\"id\":").append(Block.getIdFromBlock(b));
        s.append(",\"name\":").append(q(Block.blockRegistry.getNameForObject(b).toString()));
        s.append(",\"render\":").append(b.getRenderType()).append(",\"layer\":").append(q(b.getBlockLayer().toString()));
        s.append(",\"material\":").append(q(material(b.getMaterial())));
        s.append(",\"light\":").append(b.getLightValue()).append(",\"opacity\":").append(b.getLightOpacity()).append(",\"ao\":").append(b.getAmbientOcclusionLightValue());
        s.append(",\"opaque\":").append(b.isOpaqueCube()).append(",\"full_cube\":").append(b.isFullCube());
        s.append(",\"full_block\":").append(b.isFullBlock()).append(",\"normal\":").append(b.isBlockNormalCube());
        s.append(",\"normal_cube\":").append(b.isNormalCube()).append(",\"visually_opaque\":").append(b.isVisuallyOpaque());
        s.append(",\"translucent\":").append(b.isTranslucent()).append(",\"neighbor_light\":").append(b.getUseNeighborBrightness());
        s.append(",\"solid\":").append(b.getMaterial().isSolid()).append(",\"blocks_movement\":").append(b.getMaterial().blocksMovement());
        s.append(",\"mat_opaque\":").append(b.getMaterial().isOpaque()).append(",\"power\":").append(b.canProvidePower());
        s.append(",\"burns\":").append(burns(b));
        s.append(",\"offset\":").append(q(b.getOffsetType().toString()));
        s.append(",\"sound\":").append(q(b.stepSound.soundName)).append(",\"slippery\":").append(b.slipperiness);
        s.append(",\"bounds\":").append(bounds(b)).append(",\"meta_bounds\":[");
        for (int meta = 0; meta < 16; meta++) {
            IBlockState st = Block.BLOCK_STATE_IDS.getByValue(Block.getIdFromBlock(b) << 4 | meta);
            s.append(meta == 0 ? "" : ",");
            if (st != null) b.setBlockBoundsBasedOnState(alone(st), BlockPos.ORIGIN);
            s.append(bounds(b));
        }
        s.append("]");
        s.append(",\"side\":").append(q(owner(b, "shouldSideBeRendered", access, pos, face)));
        s.append(",\"actual\":").append(q(owner(b, "getActualState", IBlockState.class, access, pos)));
        s.append(",\"tint\":").append(q(owner(b, "colorMultiplier", access, pos, int.class)));
        s.append(",\"class\":[");
        for (Class<?> c = b.getClass(); c != Object.class; c = c.getSuperclass()) {
            s.append(c == b.getClass() ? "" : ",").append(q(c.getSimpleName()));
        }
        s.append("],\"props\":[");
        for (int i = 0; i < props.size(); i++) {
            s.append(i == 0 ? "" : ",").append("[").append(q(props.get(i).getName())).append(",[");
            for (int k = 0; k < values.get(i).size(); k++) {
                s.append(k == 0 ? "" : ",").append(q(value(props.get(i), values.get(i).get(k))));
            }
            s.append("]]");
        }
        s.append("],\"metas\":[");
        for (int meta = 0; meta < 16; meta++) {
            IBlockState st = null;
            try { st = b.getStateFromMeta(meta); } catch (RuntimeException e) { }
            /* Chunk data goes through BLOCK_STATE_IDS: a state no block maps to its metadata reads as air. */
            IBlockState known = Block.BLOCK_STATE_IDS.getByValue(Block.getIdFromBlock(b) << 4 | meta);
            s.append(meta == 0 ? "" : ",");
            if (known == null || st == null) { s.append("-1"); continue; }
            s.append(index(known, props, values));
        }
        s.append("],\"default\":").append(index(b.getDefaultState(), props, values)).append(",\"models\":{");
        Map<Integer, String> sorted = new TreeMap<Integer, String>();
        for (Object o : b.getBlockState().getValidStates()) {
            IBlockState st = (IBlockState) o;
            ModelResourceLocation m = models.get(st);
            if (m != null) sorted.put(index(st, props, values), m.getResourcePath() + "#" + m.getVariant());
        }
        boolean one = true;
        for (Map.Entry<Integer, String> e : sorted.entrySet()) {
            s.append(one ? "" : ",").append(q("" + e.getKey())).append(":").append(q(e.getValue()));
            one = false;
        }
        s.append("}}");
        out.print(s);
    }

    /* Mixed radix over the sorted properties, the last one fastest. */
    static int index(IBlockState st, List<IProperty> props, List<List<Comparable>> values) {
        int n = 0;
        for (int i = 0; i < props.size(); i++) n = n * values.get(i).size() + values.get(i).indexOf(st.getValue(props.get(i)));
        return n;
    }

    /* BiomeGenMutated forwards colours and temperature noise to its base. */
    static BiomeGenBase base(BiomeGenBase b) throws Exception {
        while (b instanceof BiomeGenMutated) b = (BiomeGenBase) field(BiomeGenMutated.class, b, "baseBiome");
        return b;
    }

    static String grassKind(BiomeGenBase b) throws Exception {
        Object src = base(b);
        String c = owner(src, "getGrassColorAtPos", net.minecraft.util.BlockPos.class);
        if (c.equals("BiomeGenForest")) return ((Integer) field(src.getClass(), src, "field_150632_aF")) == 3 ? "roofed" : "plain";
        return c.equals("BiomeGenSwamp") ? "swamp" : c.equals("BiomeGenMesa") ? "mesa" : "plain";
    }

    public static void main(String[] args) throws Exception {
        Bootstrap.register();
        int[] grass = new int[65536], foliage = new int[65536];
        Arrays.fill(grass, 0x010203);
        Arrays.fill(foliage, 0x040506);
        ColorizerGrass.setGrassBiomeColorizer(grass);
        ColorizerFoliage.setFoliageBiomeColorizer(foliage);
        out = new PrintWriter(args[0], "UTF-8");
        ModelManager manager = new ModelManager(new TextureMap("textures"));
        Field registry = ModelManager.class.getDeclaredField("modelRegistry");
        registry.setAccessible(true);
        registry.set(manager, new net.minecraft.util.RegistrySimple<Object, Object>());   /* no model is loaded here, only named */
        Map<IBlockState, ModelResourceLocation> models = new IdentityHashMap<IBlockState, ModelResourceLocation>(
            manager.getBlockModelShapes().getBlockStateMapper().putAllStateModelLocations());
        out.print("{\"blocks\":[\n");
        boolean first = true;
        for (Object o : Block.blockRegistry) { block((Block) o, models, first); first = false; }
        out.print("\n],\"biomes\":[\n");
        first = true;
        for (BiomeGenBase b : BiomeGenBase.getBiomeGenArray()) {
            if (b == null) continue;
            BiomeGenBase src = base(b);      /* the tint asks the base, the rain the biome itself */
            out.print((first ? "" : ",\n") + "{\"id\":" + b.biomeID + ",\"name\":" + q(b.biomeName) + ",\"temperature\":" + b.temperature
                + ",\"rainfall\":" + b.rainfall + ",\"tint_temperature\":" + src.temperature + ",\"tint_rainfall\":" + src.rainfall
                + ",\"water\":" + b.waterColorMultiplier + ",\"grass\":" + q(grassKind(b)) + ",\"sky_black\":"
                + owner(b, "getSkyColorByTemp", float.class).equals("BiomeGenEnd") + ",\"rain\":" + (Boolean) field(BiomeGenBase.class, b, "enableRain")
                + ",\"snow\":" + b.getEnableSnow() + "}");
            first = false;
        }
        out.print("\n],\"items\":[\n");
        RenderItem render = new RenderItem(null, manager);
        Map<Integer, ModelResourceLocation> simple =
            (Map<Integer, ModelResourceLocation>) field(render.getItemModelMesher().getClass(), render.getItemModelMesher(), "simpleShapes");
        Map<Item, ItemMeshDefinition> shapers =
            (Map<Item, ItemMeshDefinition>) field(render.getItemModelMesher().getClass(), render.getItemModelMesher(), "shapers");
        first = true;
        for (Object o : Item.itemRegistry) {
            Item it = (Item) o;
            int id = Item.getIdFromItem(it);
            StringBuilder s = new StringBuilder();
            ItemStack st = new ItemStack(it);
            s.append(first ? "" : ",\n").append("{\"id\":").append(id).append(",\"name\":").append(q(Item.itemRegistry.getNameForObject(it).toString()));
            s.append(",\"stack\":").append(it.getItemStackLimit()).append(",\"damage\":").append(it.getMaxDamage());
            s.append(",\"subtypes\":").append(it.getHasSubtypes()).append(",\"full3d\":").append(it.isFull3D());
            s.append(",\"rotate\":").append(it.shouldRotateAroundWhenRendering());
            s.append(",\"block\":").append(it instanceof ItemBlock ? Block.getIdFromBlock(((ItemBlock) it).getBlock()) : -1);
            String action = "NONE";
            int use = 0;
            try { action = it.getItemUseAction(st).toString(); use = it.getMaxItemUseDuration(st); } catch (RuntimeException e) { }
            s.append(",\"action\":").append(q(action)).append(",\"use\":").append(use);
            s.append(",\"rarity\":").append(q(it.getRarity(st).toString()));
            if (it instanceof ItemArmor) {
                ItemArmor a = (ItemArmor) it;
                s.append(",\"armor\":[").append(a.armorType).append(",").append(q(a.getArmorMaterial().getName())).append("]");
            }
            Map<Integer, String> shapes = new TreeMap<Integer, String>();
            for (Map.Entry<Integer, ModelResourceLocation> e : simple.entrySet()) {
                if (e.getKey() >> 16 == id) shapes.put(e.getKey() & 65535, e.getValue().getResourcePath());
            }
            if (shapers.containsKey(it)) {
                shapes.put(0, shapers.get(it).getModelLocation(st).getResourcePath());
                ItemStack splash = new ItemStack(it, 1, 16384);
                String other = shapers.get(it).getModelLocation(splash).getResourcePath();
                if (!other.equals(shapes.get(0))) shapes.put(16384, other);
            }
            s.append(",\"models\":{");
            boolean one = true;
            for (Map.Entry<Integer, String> e : shapes.entrySet()) {
                s.append(one ? "" : ",").append(q("" + e.getKey())).append(":").append(q(e.getValue()));
                one = false;
            }
            s.append("},\"names\":[");
            int metas = it.getHasSubtypes() && it.getMaxDamage() == 0 ? 16 : 1;
            for (int meta = 0; meta < metas; meta++) {
                String name = "";
                try { name = it.getUnlocalizedName(new ItemStack(it, 1, meta)); } catch (RuntimeException e) { }
                s.append(meta == 0 ? "" : ",").append(q(name == null ? "" : name));
            }
            s.append("],\"colors\":[");
            for (int meta = 0; meta < metas; meta++) {
                int c = 0xFFFFFF;
                try { c = it.getColorFromItemStack(new ItemStack(it, 1, meta), 0); } catch (RuntimeException e) { }
                s.append(meta == 0 ? "" : ",").append(c & 0xFFFFFF);
            }
            s.append("]}");
            out.print(s);
            first = false;
        }
        out.print("\n],\"models\":[\n");
        models(out);
        out.print("\n]}\n");
        out.close();
    }

    /** The entity models: every box, with the pose the model rests in. */
    private static void models(PrintWriter out) throws Exception {
        Object[][] list = {
            {"player", new ModelPlayer(0.0F, false)}, {"player_slim", new ModelPlayer(0.0F, true)}, {"armor_outer", new ModelBiped(1.0F)},
            {"armor_inner", new ModelBiped(0.5F)}, {"zombie", new ModelZombie()}, {"zombie_armor_outer", new ModelZombie(1.0F, true)},
            {"zombie_armor_inner", new ModelZombie(0.5F, true)}, {"zombie_villager", new ModelZombieVillager()}, {"skeleton", new ModelSkeleton()},
            {"creeper", new ModelCreeper()}, {"spider", new ModelSpider()}, {"pig", new ModelPig()}, {"cow", new ModelCow()},
            {"sheep", new ModelSheep2()}, {"sheep_wool", new ModelSheep1()}, {"chicken", new ModelChicken()}, {"villager", new ModelVillager(0.0F)},
            {"witch", new ModelWitch(0.0F)}, {"enderman", new ModelEnderman(0.0F)}, {"slime", new ModelSlime(16)}, {"slime_outer", new ModelSlime(0)},
            {"magma_cube", new ModelMagmaCube()}, {"ghast", new ModelGhast()}, {"blaze", new ModelBlaze()}, {"squid", new ModelSquid()},
            {"wolf", new ModelWolf()}, {"ocelot", new ModelOcelot()}, {"rabbit", new ModelRabbit()}, {"silverfish", new ModelSilverfish()},
            {"endermite", new ModelEnderMite()}, {"snowman", new ModelSnowMan()}, {"iron_golem", new ModelIronGolem()}, {"bat", new ModelBat()},
            {"guardian", new ModelGuardian()}, {"horse", new ModelHorse()}, {"wither", new ModelWither(0.0F)}, {"dragon", new ModelDragon(0.0F)},
            {"armor_stand", new ModelArmorStand()}, {"boat", new ModelBoat()}, {"minecart", new ModelMinecart()},
            {"ender_crystal", new ModelEnderCrystal(0.0F, true)}, {"chest", new ModelChest()}, {"large_chest", new ModelLargeChest()},
            {"sign", new ModelSign()}, {"skull", new ModelSkeletonHead(0, 0, 64, 32)}, {"wither_skull", new ModelSkeletonHead()}, {"head", new ModelHumanoidHead()},
            {"banner", new ModelBanner()}, {"leash_knot", new ModelLeashKnot()}
        };
        for (int i = 0; i < list.length; i++) {
            Object model = list[i][1];
            StringBuilder s = new StringBuilder(i == 0 ? "" : ",\n");
            Map<ModelRenderer, String> names = new LinkedHashMap<ModelRenderer, String>();
            List<ModelRenderer> order = new ArrayList<ModelRenderer>();
            for (Class<?> c = model.getClass(); c != Object.class; c = c.getSuperclass()) for (Field f : c.getDeclaredFields()) {
                f.setAccessible(true);
                if (java.lang.reflect.Modifier.isStatic(f.getModifiers())) continue;
                Object v = f.get(model);
                if (v instanceof ModelRenderer) names.put((ModelRenderer) v, f.getName());
                if (v instanceof ModelRenderer[]) for (int k = 0; k < ((ModelRenderer[]) v).length; k++)
                    if (((ModelRenderer[]) v)[k] != null) names.put(((ModelRenderer[]) v)[k], f.getName() + k);
            }
            /* poses that are only set while drawing; a model that needs the entity keeps its constructor's */
            if (model instanceof ModelBase) try { ((ModelBase) model).setRotationAngles(0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0625F, null); } catch (RuntimeException e) { }
            Set<ModelRenderer> kids = new HashSet<ModelRenderer>();
            List<ModelRenderer> roots = new ArrayList<ModelRenderer>(names.keySet());
            for (ModelRenderer r : roots) children(r, kids);
            for (ModelRenderer r : roots) if (!kids.contains(r)) walk(r, order);
            s.append("{\"name\":").append(q((String) list[i][0])).append(",\"parts\":[");
            for (int k = 0; k < order.size(); k++) {
                ModelRenderer r = order.get(k);
                int parent = -1;
                for (int j = 0; j < k; j++) if (order.get(j).childModels != null && order.get(j).childModels.contains(r)) parent = j;
                s.append(k == 0 ? "" : ",").append("{\"name\":").append(q(names.containsKey(r) ? names.get(r) : "")).append(",\"parent\":").append(parent);
                s.append(",\"tex\":[").append((int) r.textureWidth).append(",").append((int) r.textureHeight).append("]");
                s.append(",\"at\":[").append(r.rotationPointX).append(",").append(r.rotationPointY).append(",").append(r.rotationPointZ).append("]");
                s.append(",\"rot\":[").append(r.rotateAngleX).append(",").append(r.rotateAngleY).append(",").append(r.rotateAngleZ).append("]");
                s.append(",\"show\":").append(r.showModel && !r.isHidden).append(",\"boxes\":[");
                for (int j = 0; j < r.cubeList.size(); j++) {
                    ModelBox b = (ModelBox) r.cubeList.get(j);
                    TexturedQuad[] quads = (TexturedQuad[]) field(ModelBox.class, b, "quadList");
                    float lo = 1e9F, u = 1e9F, v = 1e9F;
                    float hi = -1e9F;
                    boolean mirror = true;
                    for (TexturedQuad t : quads) for (PositionTextureVertex p : t.vertexPositions) { lo = Math.min(lo, (float) p.vector3D.xCoord); hi = Math.max(hi, (float) p.vector3D.xCoord); }
                    for (PositionTextureVertex p : quads[0].vertexPositions) mirror &= (float) p.vector3D.xCoord == lo;
                    if (hi == lo) mirror = r.mirror;
                    for (PositionTextureVertex p : quads[1].vertexPositions) { u = Math.min(u, p.texturePositionX); v = Math.min(v, p.texturePositionY); }
                    int d = Math.round(b.posZ2 - b.posZ1);
                    s.append(j == 0 ? "" : ",").append("[").append(Math.round(u * r.textureWidth)).append(",").append(Math.round(v * r.textureHeight) - d);
                    s.append(",").append(b.posX1).append(",").append(b.posY1).append(",").append(b.posZ1);
                    s.append(",").append(Math.round(b.posX2 - b.posX1)).append(",").append(Math.round(b.posY2 - b.posY1)).append(",").append(d);
                    s.append(",").append(b.posX1 - lo).append(",").append(mirror ? 1 : 0).append("]");
                }
                s.append("]}");
            }
            s.append("]}");
            out.print(s);
        }
    }

    private static void children(ModelRenderer r, Set<ModelRenderer> out) {
        if (r.childModels != null) for (Object o : r.childModels) { out.add((ModelRenderer) o); children((ModelRenderer) o, out); }
    }

    private static void walk(ModelRenderer r, List<ModelRenderer> out) {
        out.add(r);
        if (r.childModels != null) for (Object o : r.childModels) walk((ModelRenderer) o, out);
    }
}
