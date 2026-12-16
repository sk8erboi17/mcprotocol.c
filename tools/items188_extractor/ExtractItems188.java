import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.TreeMap;
import net.minecraft.block.Block;
import net.minecraft.block.BlockFire;
import net.minecraft.block.IGrowable;
import net.minecraft.block.ITileEntityProvider;
import net.minecraft.block.state.IBlockState;
import net.minecraft.enchantment.Enchantment;
import net.minecraft.entity.Entity;
import net.minecraft.entity.EntityList;
import net.minecraft.entity.EntityLivingBase;
import net.minecraft.entity.passive.EntityHorse;
import net.minecraft.entity.passive.EntitySheep;
import net.minecraft.entity.player.EntityPlayer;
import net.minecraft.init.Blocks;
import net.minecraft.init.Bootstrap;
import net.minecraft.item.EnumDyeColor;
import net.minecraft.item.Item;
import net.minecraft.item.ItemArmor;
import net.minecraft.item.ItemBlock;
import net.minecraft.item.ItemBucket;
import net.minecraft.item.ItemDoor;
import net.minecraft.item.ItemDye;
import net.minecraft.item.ItemFood;
import net.minecraft.item.ItemReed;
import net.minecraft.item.ItemSeedFood;
import net.minecraft.item.ItemSeeds;
import net.minecraft.item.ItemStack;
import net.minecraft.item.crafting.CraftingManager;
import net.minecraft.item.crafting.FurnaceRecipes;
import net.minecraft.item.crafting.IRecipe;
import net.minecraft.item.crafting.ShapedRecipes;
import net.minecraft.item.crafting.ShapelessRecipes;
import net.minecraft.tileentity.TileEntity;
import net.minecraft.tileentity.TileEntityBanner;
import net.minecraft.tileentity.TileEntityFurnace;
import net.minecraft.util.BlockPos;
import net.minecraft.util.EnumFacing;
import net.minecraft.world.IBlockAccess;
import net.minecraft.world.World;
import net.minecraft.world.chunk.IChunkProvider;

/**
 * Items, recipes, enchantments and the hand-related block data of vanilla
 * 1.8.8, as JSON. Where the behaviour is code (a block's onBlockPlaced, an
 * item's onItemUse) the output names the class that declares it; api.c ports
 * those methods and the oracles check the result.
 *
 * Usage: java ExtractItems188 <out.json>
 */
public final class ExtractItems188 {
    /** A world that holds one block state everywhere, its block entity as the client creates it. */
    private static final class OneStateWorld extends World {
        IBlockState state;

        private OneStateWorld() {
            super(null, null, null, null, true);
        }

        static OneStateWorld create() throws Exception {
            final Field f = sun.misc.Unsafe.class.getDeclaredField("theUnsafe");
            f.setAccessible(true);
            return (OneStateWorld) ((sun.misc.Unsafe) f.get(null)).allocateInstance(OneStateWorld.class);
        }

        @Override
        public IBlockState getBlockState(final BlockPos pos) {
            return this.state;
        }

        @Override
        public TileEntity getTileEntity(final BlockPos pos) {
            final Block b = this.state.getBlock();
            return b instanceof ITileEntityProvider && b != Blocks.piston_extension
                ? ((ITileEntityProvider) b).createNewTileEntity(this, b.getMetaFromState(this.state)) : null;
        }

        @Override
        protected IChunkProvider createChunkProvider() {
            return null;
        }

        @Override
        protected int getRenderDistanceChunks() {
            return 0;
        }
    }

    private static final List<Block> BLOCKS = new ArrayList<Block>();
    private static final Map<String, Integer> DIG = new LinkedHashMap<String, Integer>();
    private static final Map<String, Integer> HARVEST = new LinkedHashMap<String, Integer>();

    public static void main(final String[] args) throws Exception {
        Bootstrap.register();
        for (final Object o : Block.blockRegistry) BLOCKS.add((Block) o);

        final List<String> items = new ArrayList<String>();
        for (final Object o : Item.itemRegistry) items.add(item((Item) o));
        final List<String> blocks = new ArrayList<String>();
        for (final Block block : BLOCKS) blocks.add(block(block));

        final StringBuilder sb = new StringBuilder("{\n");
        section(sb, "items", items);
        section(sb, "dig", new ArrayList<String>(DIG.keySet()));
        section(sb, "harvest", new ArrayList<String>(HARVEST.keySet()));
        section(sb, "blocks", blocks);
        section(sb, "recipes", recipes());
        section(sb, "smelting", smelting());
        section(sb, "enchantments", enchantments());
        section(sb, "banner_patterns", bannerPatterns());
        section(sb, "dyes", dyes());
        final List<String> eggs = new ArrayList<String>();
        for (final Object id : EntityList.entityEggs.keySet()) eggs.add(id.toString());
        section(sb, "eggs", eggs);
        sb.setLength(sb.length() - 2);
        Files.write(Paths.get(args[0]), sb.append("\n}\n").toString().getBytes(StandardCharsets.UTF_8));
        System.err.println("wrote " + items.size() + " items to " + args[0]);
    }

    private static void section(final StringBuilder sb, final String name, final List<String> lines) {
        sb.append('"').append(name).append("\": [\n");
        for (int i = 0; i < lines.size(); i++) {
            sb.append(lines.get(i)).append(i + 1 < lines.size() ? ",\n" : "\n");
        }
        sb.append("],\n");
    }

    private static Object get(final Class<?> owner, final Object target, final Class<?> type, final int index)
        throws Exception {
        int n = 0;
        for (final Field f : owner.getDeclaredFields()) {
            if (f.getType() == type && n++ == index) {
                f.setAccessible(true);
                return f.get(target);
            }
        }
        throw new IllegalStateException(owner + " has no field " + index + " of type " + type);
    }

    private static String declaring(final Class<?> type, final String name, final Class<?>... args) {
        for (Class<?> c = type; c != null; c = c.getSuperclass()) {
            try {
                final Method m = c.getDeclaredMethod(name, args);
                return m.getDeclaringClass().getSimpleName();
            } catch (final NoSuchMethodException e) {
                /* look in the superclass */
            }
        }
        throw new IllegalStateException(type + "." + name);
    }

    private static int index(final Map<String, Integer> map, final String key) {
        final Integer known = map.get(key);
        if (known != null) return known;
        map.put(key, map.size());
        return map.size() - 1;
    }

    private static int blockId(final Block b) {
        return b == null ? -1 : Block.getIdFromBlock(b);
    }

    private static String item(final Item item) throws Exception {
        final int id = Item.getIdFromItem(item);
        final ItemStack one = new ItemStack(item);

        final StringBuilder dig = new StringBuilder("{");
        final StringBuilder harvest = new StringBuilder("[");
        for (final Block b : BLOCKS) {
            final float speed = item.getStrVsBlock(one, b);
            if (speed != 1.0F) {
                dig.append(dig.length() > 1 ? "," : "").append('"').append(Block.getIdFromBlock(b)).append("\":").append(speed);
            }
            if (item.canHarvestBlock(b)) {
                harvest.append(harvest.length() > 1 ? "," : "").append(Block.getIdFromBlock(b));
            }
        }

        int block = -1;
        int soil = -1;
        if (item instanceof ItemBlock) block = blockId(((ItemBlock) item).getBlock());
        else if (item instanceof ItemReed) block = blockId((Block) get(ItemReed.class, item, Block.class, 0));
        else if (item instanceof ItemDoor) block = blockId((Block) get(ItemDoor.class, item, Block.class, 0));
        else if (item instanceof ItemBucket) block = blockId((Block) get(ItemBucket.class, item, Block.class, 0));
        else if (item instanceof ItemSeeds) {
            block = blockId((Block) get(ItemSeeds.class, item, Block.class, 0));
            soil = blockId((Block) get(ItemSeeds.class, item, Block.class, 1));
        } else if (item instanceof ItemSeedFood) {
            block = blockId((Block) get(ItemSeedFood.class, item, Block.class, 0));
            soil = blockId((Block) get(ItemSeedFood.class, item, Block.class, 1));
        }

        int repair = -1;
        for (final Object o : Item.itemRegistry) {
            if (item.getIsRepairable(one, new ItemStack((Item) o))) {
                if (repair >= 0) throw new IllegalStateException("two repair items for " + id);
                repair = Item.getIdFromItem((Item) o);
            }
        }

        final StringBuilder enchant = new StringBuilder("[");
        for (final Enchantment e : Enchantment.enchantmentsBookList) {
            if (e.canApply(one)) enchant.append(enchant.length() > 1 ? "," : "").append(e.effectId);
        }

        final StringBuilder ingredient = new StringBuilder("[");
        for (int meta = 0; meta < 16; meta++) {
            if (item.isPotionIngredient(new ItemStack(item, 1, meta))) {
                ingredient.append(ingredient.length() > 1 ? "," : "").append(meta);
            }
        }

        final StringBuilder food = new StringBuilder("[");
        boolean always = false;
        boolean wolf = false;
        if (item instanceof ItemFood) {
            for (int meta = 0; meta < 16; meta++) {
                final ItemStack stack = new ItemStack(item, 1, meta);
                final ItemFood f = (ItemFood) item;
                food.append(meta > 0 ? "," : "").append('[').append(f.getHealAmount(stack)).append(',')
                    .append(f.getSaturationModifier(stack)).append(']');
            }
            always = (Boolean) get(ItemFood.class, item, boolean.class, 1);
            wolf = ((ItemFood) item).isWolfsFavoriteMeat();
        }

        final Item container = item.hasContainerItem() ? item.getContainerItem() : null;
        return "{\"id\":" + id
            + ",\"name\":\"" + Item.itemRegistry.getNameForObject(item) + '"'
            + ",\"class\":\"" + item.getClass().getSimpleName() + '"'
            + ",\"max_stack\":" + item.getItemStackLimit()
            + ",\"max_damage\":" + item.getMaxDamage()
            + ",\"subtypes\":" + item.getHasSubtypes()
            + ",\"damageable\":" + item.isDamageable()
            + ",\"share_tag\":" + item.getShareTag()
            + ",\"placed\":" + placed(item)
            + ",\"use\":\"" + declaring(item.getClass(), "onItemUse", ItemStack.class, EntityPlayer.class,
                World.class, BlockPos.class, EnumFacing.class, float.class, float.class, float.class) + '"'
            + ",\"right_click\":\"" + declaring(item.getClass(), "onItemRightClick", ItemStack.class, World.class,
                EntityPlayer.class) + '"'
            + ",\"finish\":\"" + declaring(item.getClass(), "onItemUseFinish", ItemStack.class, World.class,
                EntityPlayer.class) + '"'
            + ",\"block_destroyed\":\"" + declaring(item.getClass(), "onBlockDestroyed", ItemStack.class, World.class,
                Block.class, BlockPos.class, EntityLivingBase.class) + '"'
            + ",\"hit\":\"" + declaring(item.getClass(), "hitEntity", ItemStack.class, EntityLivingBase.class,
                EntityLivingBase.class) + '"'
            + ",\"interact\":\"" + declaring(item.getClass(), "itemInteractionForEntity", ItemStack.class,
                EntityPlayer.class, EntityLivingBase.class) + '"'
            + ",\"action\":\"" + item.getItemUseAction(one) + '"'
            + ",\"duration\":" + item.getMaxItemUseDuration(one)
            + ",\"block\":" + block + ",\"soil\":" + soil
            + ",\"container\":" + (container == null ? -1 : Item.getIdFromItem(container))
            + ",\"armor\":" + (item instanceof ItemArmor ? ((ItemArmor) item).armorType : -1)
            + ",\"leather\":" + (item instanceof ItemArmor
                && ((ItemArmor) item).getArmorMaterial() == ItemArmor.ArmorMaterial.LEATHER)
            + ",\"horse_armor\":" + EntityHorse.isArmorItem(item)
            + ",\"fuel\":" + TileEntityFurnace.isItemFuel(one)
            + ",\"repair\":" + repair
            + ",\"enchant\":" + enchant.append(']')
            + ",\"ingredient\":" + ingredient.append(']')
            + ",\"food\":" + food.append(']') + ",\"always_edible\":" + always + ",\"wolf_food\":" + wolf
            + ",\"dig\":" + index(DIG, dig.append('}').toString())
            + ",\"harvest\":" + index(HARVEST, harvest.append(']').toString()) + "}";
    }

    /** The metadata of block.getStateFromMeta(item.getMetadata(damage)), -1 where vanilla throws. */
    private static String placed(final Item item) {
        if (!(item instanceof ItemBlock)) return "[]";
        final Block b = ((ItemBlock) item).getBlock();
        final StringBuilder out = new StringBuilder("[");
        for (int damage = 0; damage < 256; damage++) {
            int meta;
            try {
                meta = b.getMetaFromState(b.getStateFromMeta(item.getMetadata(damage)));
            } catch (IllegalArgumentException e) {
                meta = -1;
            }
            out.append(damage > 0 ? "," : "").append(meta);
        }
        return out.append(']').toString();
    }

    private static String block(final Block b) throws Exception {
        final Class<?> type = b.getClass();
        final int id = Block.getIdFromBlock(b);
        final OneStateWorld world = OneStateWorld.create();
        final java.lang.reflect.Method encouragement = BlockFire.class.getDeclaredMethod("getEncouragement", Block.class);
        encouragement.setAccessible(true);
        final StringBuilder pick = new StringBuilder("["), gives = new StringBuilder(), grows = new StringBuilder();
        for (int meta = 0; meta < 16; meta++) {
            final IBlockState state = (IBlockState) Block.BLOCK_STATE_IDS.getByValue(id << 4 | meta);
            pick.append(meta > 0 ? "," : "");
            if (state == null) {
                pick.append("null");
                continue;
            }
            world.state = state;
            if (b.isReplaceable(world, BlockPos.ORIGIN)) gives.append(gives.length() > 0 ? "," : "").append(meta);
            if (b instanceof IGrowable && ((IGrowable) b).canGrow(world, BlockPos.ORIGIN, state, true)) {
                grows.append(grows.length() > 0 ? "," : "").append(meta);
            }
            /* the block whose damage value Minecraft.middleClickMouse asks for */
            final Item item = b.getItem(world, BlockPos.ORIGIN);
            final Block valued = item instanceof ItemBlock && !b.isFlowerPot() ? Block.getBlockFromItem(item) : b;
            pick.append('[').append(item == null ? -1 : Item.getIdFromItem(item)).append(',')
                .append(item == null ? 0 : valued.getDamageValue(world, BlockPos.ORIGIN)).append(']');
        }
        return "{\"id\":" + id
            + ",\"name\":\"" + Block.blockRegistry.getNameForObject(b) + '"'
            + ",\"default_meta\":" + b.getMetaFromState(b.getDefaultState())
            + ",\"hardness\":" + b.getBlockHardness(null, null)
            + ",\"tool_not_required\":" + b.getMaterial().isToolNotRequired()
            + ",\"replaceable_material\":" + b.getMaterial().isReplaceable()
            + ",\"opaque_cube\":" + b.isOpaqueCube()
            + ",\"burns\":" + ((Integer) encouragement.invoke(Blocks.fire, b) > 0)
            + ",\"tile_entity\":" + (b instanceof ITileEntityProvider)
            + ",\"class\":\"" + type.getSimpleName() + '"'
            + ",\"clicked\":\"" + declaring(type, "onBlockClicked", World.class, BlockPos.class, EntityPlayer.class) + '"'
            + ",\"activated\":\"" + declaring(type, "onBlockActivated", World.class, BlockPos.class, IBlockState.class,
                EntityPlayer.class, EnumFacing.class, float.class, float.class, float.class) + '"'
            + ",\"placed\":\"" + declaring(type, "onBlockPlaced", World.class, BlockPos.class, EnumFacing.class,
                float.class, float.class, float.class, int.class, EntityLivingBase.class) + '"'
            + ",\"placed_by\":\"" + declaring(type, "onBlockPlacedBy", World.class, BlockPos.class, IBlockState.class,
                EntityLivingBase.class, ItemStack.class) + '"'
            + ",\"place_at\":\"" + declaring(type, "canPlaceBlockAt", World.class, BlockPos.class) + '"'
            + ",\"place_side\":\"" + declaring(type, "canPlaceBlockOnSide", World.class, BlockPos.class,
                EnumFacing.class) + '"'
            + ",\"can_replace\":\"" + declaring(type, "canReplace", World.class, BlockPos.class, EnumFacing.class,
                ItemStack.class) + '"'
            + ",\"replaceable\":[" + gives + "],\"can_grow\":[" + grows + ']'
            + ",\"pick\":" + pick.append(']') + "}";
    }

    private static String stack(final ItemStack s) {
        if (s == null) return "null";
        if (s.hasTagCompound()) throw new IllegalStateException("recipe stack with NBT");
        return "[" + Item.getIdFromItem(s.getItem()) + "," + s.stackSize + "," + s.getMetadata() + "]";
    }

    private static List<String> recipes() throws Exception {
        final List<String> out = new ArrayList<String>();
        for (final Object o : CraftingManager.getInstance().getRecipeList()) {
            final IRecipe r = (IRecipe) o;
            final StringBuilder in = new StringBuilder("[");
            if (r instanceof ShapedRecipes) {
                final int w = (Integer) get(ShapedRecipes.class, r, int.class, 0);
                final int h = (Integer) get(ShapedRecipes.class, r, int.class, 1);
                final ItemStack[] items = (ItemStack[]) get(ShapedRecipes.class, r, ItemStack[].class, 0);
                for (int i = 0; i < items.length; i++) in.append(i > 0 ? "," : "").append(stack(items[i]));
                out.add("{\"type\":\"" + r.getClass().getSimpleName() + "\",\"width\":" + w + ",\"height\":" + h
                    + ",\"copy_nbt\":" + get(ShapedRecipes.class, r, boolean.class, 0)
                    + ",\"in\":" + in.append(']') + ",\"out\":" + stack(r.getRecipeOutput()) + "}");
            } else if (r instanceof ShapelessRecipes) {
                final List<?> items = (List<?>) get(ShapelessRecipes.class, r, List.class, 0);
                for (int i = 0; i < items.size(); i++) {
                    in.append(i > 0 ? "," : "").append(stack((ItemStack) items.get(i)));
                }
                out.add("{\"type\":\"ShapelessRecipes\",\"in\":" + in.append(']') + ",\"out\":"
                    + stack(r.getRecipeOutput()) + "}");
            } else {
                out.add("{\"type\":\"" + r.getClass().getSimpleName() + "\"}");
            }
        }
        return out;
    }

    private static List<String> smelting() {
        final Map<Integer, String> sorted = new TreeMap<Integer, String>();
        for (final Map.Entry<ItemStack, ItemStack> e : FurnaceRecipes.instance().getSmeltingList().entrySet()) {
            sorted.put(Item.getIdFromItem(e.getKey().getItem()) << 16 | e.getKey().getMetadata(),
                "{\"in\":" + stack(e.getKey()) + ",\"out\":" + stack(e.getValue()) + "}");
        }
        return new ArrayList<String>(sorted.values());
    }

    private static List<String> enchantments() {
        final List<String> out = new ArrayList<String>();
        for (final Enchantment e : Enchantment.enchantmentsBookList) {
            final StringBuilder with = new StringBuilder("[");
            for (final Enchantment o : Enchantment.enchantmentsBookList) {
                if (e.canApplyTogether(o)) with.append(with.length() > 1 ? "," : "").append(o.effectId);
            }
            out.add("{\"id\":" + e.effectId + ",\"name\":\"" + e.getName() + "\",\"weight\":" + e.getWeight()
                + ",\"max_level\":" + e.getMaxLevel() + ",\"together\":" + with.append(']') + "}");
        }
        return out;
    }

    private static List<String> bannerPatterns() {
        final List<String> out = new ArrayList<String>();
        for (final TileEntityBanner.EnumBannerPattern p : TileEntityBanner.EnumBannerPattern.values()) {
            final String[] rows = p.getCraftingLayers();
            out.add("{\"id\":\"" + p.getPatternID() + "\",\"rows\":"
                + (rows[0] == null ? "null" : "[\"" + rows[0] + "\",\"" + rows[1] + "\",\"" + rows[2] + "\"]")
                + ",\"stack\":" + stack(p.getCraftingStack()) + "}");
        }
        return out;
    }

    private static List<String> dyes() {
        final List<String> out = new ArrayList<String>();
        for (int damage = 0; damage < 16; damage++) {
            final float[] rgb = EntitySheep.func_175513_a(EnumDyeColor.byDyeDamage(damage));
            out.add("{\"damage\":" + damage + ",\"firework\":" + ItemDye.dyeColors[damage] + ",\"armor\":["
                + (int) (rgb[0] * 255.0F) + "," + (int) (rgb[1] * 255.0F) + "," + (int) (rgb[2] * 255.0F) + "]}");
        }
        return out;
    }
}
