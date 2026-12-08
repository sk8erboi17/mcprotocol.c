package mcprotocol.physrec.mixin;

import mcprotocol.physrec.InvRecorder;
import net.minecraft.client.gui.screens.inventory.AnvilScreen;
import net.minecraft.core.component.DataComponents;
import net.minecraft.world.inventory.AnvilMenu;
import net.minecraft.world.inventory.Slot;
import net.minecraft.world.item.ItemStack;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/**
 * AnvilScreen.onNameChanged: the name the screen passes to AnvilMenu.setItemName (the hover name
 * of an item without custom_name becomes ""), then rename_item when setItemName returned true.
 */
@Mixin(AnvilScreen.class)
public abstract class AnvilScreenMixin {
    @Inject(method = "onNameChanged(Ljava/lang/String;)V", at = @At("HEAD"))
    private void physrec$renameHead(String name, CallbackInfo ci) {
        AnvilMenu menu = ((AnvilScreen) (Object) this).getMenu();
        Slot slot = menu.getSlot(0);
        if (!slot.hasItem()) {
            return;
        }
        ItemStack item = slot.getItem();
        String newName = name;
        if (!item.has(DataComponents.CUSTOM_NAME) && name.equals(item.getHoverName().getString())) {
            newName = "";
        }
        InvRecorder.INSTANCE.beginAction("rename " + InvRecorder.utf8Hex(newName));
        InvRecorder.INSTANCE.markRenameOpen();
    }

    @Inject(method = "onNameChanged(Ljava/lang/String;)V", at = @At("RETURN"))
    private void physrec$renameReturn(String name, CallbackInfo ci) {
        InvRecorder.INSTANCE.endRename();
    }
}
