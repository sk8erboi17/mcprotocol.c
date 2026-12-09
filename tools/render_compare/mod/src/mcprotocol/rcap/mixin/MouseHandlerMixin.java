package mcprotocol.rcap.mixin;

import net.minecraft.client.MouseHandler;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** The capture owns the camera: real mouse input is dropped and the cursor is never grabbed. */
@Mixin(MouseHandler.class)
public abstract class MouseHandlerMixin {
    @Inject(method = "grabMouse()V", at = @At("HEAD"), cancellable = true)
    private void rcap$noGrab(CallbackInfo ci) {
        ci.cancel();
    }

    @Inject(method = "onMove", at = @At("HEAD"), cancellable = true)
    private void rcap$noMove(CallbackInfo ci) {
        ci.cancel();
    }

    @Inject(method = "onButton", at = @At("HEAD"), cancellable = true)
    private void rcap$noButton(CallbackInfo ci) {
        ci.cancel();
    }

    @Inject(method = "onScroll", at = @At("HEAD"), cancellable = true)
    private void rcap$noScroll(CallbackInfo ci) {
        ci.cancel();
    }
}
