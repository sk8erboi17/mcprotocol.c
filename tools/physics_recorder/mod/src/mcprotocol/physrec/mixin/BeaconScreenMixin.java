package mcprotocol.physrec.mixin;

import mcprotocol.physrec.InvRecorder;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** BeaconScreen.BeaconConfirmButton.onPress: set_beacon, then LocalPlayer.closeContainer, one action. */
@Mixin(targets = "net.minecraft.client.gui.screens.inventory.BeaconScreen$BeaconConfirmButton")
public abstract class BeaconScreenMixin {
    @Inject(method = "onPress(Lnet/minecraft/client/input/InputWithModifiers;)V", at = @At("HEAD"))
    private void physrec$confirmHead(CallbackInfo ci) {
        InvRecorder.INSTANCE.beginBeaconConfirm();
    }

    @Inject(method = "onPress(Lnet/minecraft/client/input/InputWithModifiers;)V", at = @At("RETURN"))
    private void physrec$confirmReturn(CallbackInfo ci) {
        InvRecorder.INSTANCE.endBeaconConfirm();
    }
}
