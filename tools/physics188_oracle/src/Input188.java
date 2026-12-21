import java.lang.reflect.Method;
import java.nio.ByteBuffer;
import java.util.ArrayList;
import java.util.List;
import net.minecraft.client.Minecraft;
import net.minecraft.client.audio.MusicTicker;
import net.minecraft.client.gui.GuiIngame;
import net.minecraft.client.gui.GuiSpectator;
import net.minecraft.client.renderer.EntityRenderer;
import net.minecraft.client.renderer.ItemRenderer;
import net.minecraft.client.multiplayer.WorldClient;
import net.minecraft.client.renderer.RenderGlobal;
import net.minecraft.client.renderer.texture.TextureManager;
import net.minecraft.client.resources.I18n;
import net.minecraft.client.resources.Locale;
import net.minecraft.client.settings.GameSettings;
import net.minecraft.client.settings.KeyBinding;
import net.minecraft.entity.player.EntityPlayer;
import net.minecraft.item.ItemStack;
import net.minecraft.profiler.Profiler;
import net.minecraft.util.MouseHelper;
import net.minecraft.util.MovingObjectPosition;
import org.lwjgl.input.Keyboard;
import org.lwjgl.input.Mouse;

/**
 * What the real Minecraft.runTick needs on top of Client188: the parts of the
 * client it ticks, without their drawing, and the key presses. LWJGL is never
 * initialised; its event buffer is filled by hand, and every key the hands use
 * is bound to a mouse button.
 */
final class Input188 {
    static final int ATTACK = 0, USE = 1, PICK = 3, DROP = 4, HOTBAR = 5;
    private static final int CTRL = Minecraft.isRunningOnMac ? 219 : 29;
    static MovingObjectPosition forced; // objectMouseOver, instead of the real aim
    private static final List<int[]> EVENTS = new ArrayList<int[]>();

    private Input188() {
    }

    private static final class Eyes extends EntityRenderer {
        private Eyes() {
            super(null, null);
        }

        @Override
        public void getMouseOver(float partial) {
            if (forced != null) {
                Client188.MC.objectMouseOver = forced;
            } else {
                try { // the replay is given the hit: the bounds the aim leaves behind are not its
                    double[][] bounds = Client188.bounds();
                    super.getMouseOver(partial);
                    Client188.bounds(bounds);
                } catch (Exception e) {
                    throw new IllegalStateException(e);
                }
            }
        }

        /** Only what the state shows: the zoom and the item in the hand */
        @Override
        public void updateRenderer() {
            try {
                FOV.invoke(this);
            } catch (Exception e) {
                throw new IllegalStateException(e);
            }
            this.itemRenderer.updateEquippedItem();
        }
    }

    private static final Method FOV;

    static {
        try {
            FOV = EntityRenderer.class.getDeclaredMethod("updateFovModifierHand");
            FOV.setAccessible(true);
        } catch (Exception e) {
            throw new IllegalStateException(e);
        }
    }

    private static final class Clouds extends RenderGlobal {
        private Clouds() {
            super(null);
        }

        @Override
        public void updateClouds() {
        }

        @Override
        public void setWorldAndLoadRenderers(WorldClient world) {
        }
    }

    private static final class Overlay extends GuiIngame {
        private Overlay() {
            super(null);
        }

        @Override
        public void updateTick() {
        }

        @Override
        public GuiSpectator getSpectatorGui() {
            return SPECTATOR;
        }
    }

    private static final class NoMenu extends GuiSpectator {
        private NoMenu() {
            super(null);
        }

        @Override
        public void func_175260_a(int slot) {
        }
    }

    private static final class Textures extends TextureManager {
        private Textures() {
            super(null);
        }

        @Override
        public void tick() {
        }
    }

    private static final class NoMusic extends MusicTicker {
        private NoMusic() {
            super(null);
        }

        @Override
        public void update() {
        }
    }

    private static final class NoCursor extends MouseHelper {
        @Override
        public void grabMouseCursor() {
        }

        @Override
        public void ungrabMouseCursor() {
        }
    }

    private static GuiSpectator SPECTATOR;

    static void install() throws Exception {
        Minecraft mc = Client188.MC;
        SPECTATOR = Client188.allocate(NoMenu.class);
        mc.entityRenderer = Client188.allocate(Eyes.class);
        Client188.set(EntityRenderer.class, mc.entityRenderer, "itemRenderer", Client188.allocate(ItemRenderer.class));
        Client188.set(EntityRenderer.class, mc.entityRenderer, "mc", mc);
        Client188.set(ItemRenderer.class, mc.entityRenderer.itemRenderer, "mc", mc);
        mc.renderGlobal = Client188.allocate(Clouds.class);
        mc.ingameGUI = Client188.allocate(Overlay.class);
        mc.mouseHelper = new NoCursor();
        Client188.set(Minecraft.class, mc, "renderEngine", Client188.allocate(Textures.class));
        Client188.set(Minecraft.class, mc, "mcMusicTicker", Client188.allocate(NoMusic.class));
        Client188.set(Minecraft.class, mc, "mcProfiler", new Profiler());
        GameSettings settings = mc.gameSettings;
        settings.chatVisibility = EntityPlayer.EnumChatVisibility.FULL;
        settings.keyBindAttack = new KeyBinding("oracle.attack", ATTACK - 100, "oracle");
        settings.keyBindUseItem = new KeyBinding("oracle.use", USE - 100, "oracle");
        settings.keyBindPickBlock = new KeyBinding("oracle.pick", PICK - 100, "oracle");
        settings.keyBindDrop = new KeyBinding("oracle.drop", DROP - 100, "oracle");
        KeyBinding[] hotbar = new KeyBinding[9];
        for (int i = 0; i < 9; i++) {
            hotbar[i] = new KeyBinding("oracle.hotbar" + i, HOTBAR + i - 100, "oracle");
        }
        Client188.set(GameSettings.class, settings, "keyBindsHotbar", hotbar);
        settings.keyBindInventory = new KeyBinding("oracle.inventory", 300, "oracle");
        settings.keyBindChat = new KeyBinding("oracle.chat", 301, "oracle");
        settings.keyBindCommand = new KeyBinding("oracle.command", 302, "oracle");
        Client188.set(I18n.class, null, "i18nLocale", new Locale());
        Client188.set(Mouse.class, null, "created", true);
        Client188.set(Mouse.class, null, "isGrabbed", true);
        Client188.set(Mouse.class, null, "clipMouseCoordinatesToWindow", false);
        Client188.set(Keyboard.class, null, "created", true);
        Client188.set(Keyboard.class, null, "readBuffer", ByteBuffer.allocate(0));
    }

    /** The start of a case: no key is down, the game has the mouse. */
    static void reset() throws Exception {
        Minecraft mc = Client188.MC;
        KeyBinding.unPressAllKeys();
        EVENTS.clear();
        forced = null;
        mc.objectMouseOver = null;
        mc.inGameHasFocus = true;
        Client188.set(Minecraft.class, mc, "leftClickCounter", 0);
        Client188.set(Minecraft.class, mc, "rightClickDelayTimer", 0);
        for (String name : new String[] {"fovModifierHand", "fovModifierHandPrev"}) {
            Client188.set(EntityRenderer.class, mc.entityRenderer, name, 0.0F);
        }
        for (String name : new String[] {"equippedProgress", "prevEquippedProgress"}) {
            Client188.set(ItemRenderer.class, mc.entityRenderer.itemRenderer, name, 0.0F);
        }
        Client188.set(ItemRenderer.class, mc.entityRenderer.itemRenderer, "itemToRender", null);
        ctrl(false);
    }

    /** Minecraft.setIngameFocus, past the display */
    static void focused() {
        try {
            Client188.set(Minecraft.class, Client188.MC, "leftClickCounter", 10000);
        } catch (Exception e) {
            throw new IllegalStateException(e);
        }
    }

    /** Of EntityRenderer: what its name says, as bits */
    static String zoom() throws Exception {
        Object eyes = Client188.MC.entityRenderer, hand = Client188.MC.entityRenderer.itemRenderer;
        return bits(EntityRenderer.class, eyes, "fovModifierHand") + " " + bits(EntityRenderer.class, eyes, "fovModifierHandPrev")
            + " " + bits(ItemRenderer.class, hand, "equippedProgress") + " "
            + bits(ItemRenderer.class, hand, "prevEquippedProgress");
    }

    static ItemStack drawn() throws Exception {
        return (ItemStack) Client188.field(ItemRenderer.class, "itemToRender")
            .get(Client188.MC.entityRenderer.itemRenderer);
    }

    private static String bits(Class<?> owner, Object target, String name) throws Exception {
        return Integer.toHexString(Float.floatToIntBits(Client188.field(owner, name).getFloat(target)));
    }

    static void event(int button, boolean down) {
        EVENTS.add(new int[] {button, down ? 1 : 0});
    }

    static void ctrl(boolean down) throws Exception {
        ((ByteBuffer) Client188.field(Keyboard.class, "keyDownBuffer").get(null)).put(CTRL, (byte) (down ? 1 : 0));
    }

    /** The real Minecraft.runTick, with the events there are. */
    static void tick() throws Exception {
        ByteBuffer buffer = ByteBuffer.allocate(Mouse.EVENT_SIZE * EVENTS.size());
        for (int[] event : EVENTS) {
            buffer.put((byte) event[0]).put((byte) event[1]).putInt(0).putInt(0).putInt(0).putLong(0L);
        }
        buffer.flip();
        EVENTS.clear();
        Client188.set(Mouse.class, null, "readBuffer", buffer);
        Client188.MC.runTick();
    }
}
