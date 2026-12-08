package mcprotocol.physrec.mixin;

import mcprotocol.physrec.InvRecorder;
import net.minecraft.client.MouseHandler;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/**
 * The recorders own all input: real mouse events are dropped and the cursor is never grabbed.
 * The inventory recorder's synthetic events (InvRecorder.synthetic) go through.
 */
@Mixin(MouseHandler.class)
public abstract class MouseHandlerMixin {
    @Inject(method = "grabMouse()V", at = @At("HEAD"), cancellable = true)
    private void physrec$noGrab(CallbackInfo ci) {
        ci.cancel();
    }

    @Inject(method = "onMove", at = @At("HEAD"), cancellable = true)
    private void physrec$noMove(CallbackInfo ci) {
        if (!InvRecorder.synthetic) {
            ci.cancel();
        }
    }

    @Inject(method = "onButton", at = @At("HEAD"), cancellable = true)
    private void physrec$noButton(CallbackInfo ci) {
        if (!InvRecorder.synthetic) {
            ci.cancel();
        }
    }

    @Inject(method = "onScroll", at = @At("HEAD"), cancellable = true)
    private void physrec$noScroll(CallbackInfo ci) {
        ci.cancel();
    }
}
