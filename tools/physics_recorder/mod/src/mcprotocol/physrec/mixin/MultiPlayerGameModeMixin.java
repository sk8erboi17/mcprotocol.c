package mcprotocol.physrec.mixin;

import mcprotocol.physrec.InvRecorder;
import net.minecraft.client.multiplayer.MultiPlayerGameMode;
import net.minecraft.world.entity.player.Player;
import net.minecraft.world.inventory.ContainerInput;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** The inventory actions of MultiPlayerGameMode, bracketed for the inventory recorder. */
@Mixin(MultiPlayerGameMode.class)
public abstract class MultiPlayerGameModeMixin {
    @Inject(method = "handleContainerInput", at = @At("HEAD"))
    private void physrec$clickHead(int containerId, int slotNum, int buttonNum, ContainerInput input, Player player,
        CallbackInfo ci) {
        InvRecorder.INSTANCE.beginAction("click " + containerId + " " + slotNum + " " + buttonNum + " " + input.id());
    }

    @Inject(method = "handleContainerInput", at = @At("RETURN"))
    private void physrec$clickReturn(CallbackInfo ci) {
        InvRecorder.INSTANCE.endAction(true);
    }

    @Inject(method = "handleInventoryButtonClick", at = @At("HEAD"))
    private void physrec$buttonHead(int containerId, int buttonId, CallbackInfo ci) {
        InvRecorder.INSTANCE.beginAction("button " + containerId + " " + buttonId);
    }

    @Inject(method = "handleInventoryButtonClick", at = @At("RETURN"))
    private void physrec$buttonReturn(CallbackInfo ci) {
        InvRecorder.INSTANCE.endAction(true);
    }

    @Inject(method = "handleSlotStateChanged", at = @At("HEAD"))
    private void physrec$slotStateHead(int slotId, int containerId, boolean newState, CallbackInfo ci) {
        InvRecorder.INSTANCE.beginAction("slot_state " + slotId + " " + (newState ? 1 : 0));
    }

    @Inject(method = "handleSlotStateChanged", at = @At("RETURN"))
    private void physrec$slotStateReturn(CallbackInfo ci) {
        InvRecorder.INSTANCE.endAction(true);
    }

    @Inject(method = "tick()V", at = @At("HEAD"))
    private void physrec$tickHead(CallbackInfo ci) {
        InvRecorder.INSTANCE.beginTickAction();
    }

    @Inject(method = "tick()V", at = @At("RETURN"))
    private void physrec$tickReturn(CallbackInfo ci) {
        InvRecorder.INSTANCE.endAction(false);
    }
}
