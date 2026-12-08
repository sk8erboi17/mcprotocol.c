package mcprotocol.physrec.mixin;

import mcprotocol.physrec.InvRecorder;
import net.minecraft.client.KeyboardHandler;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** Real keyboard events are dropped: only the recorders press keys (InvRecorder.synthetic). */
@Mixin(KeyboardHandler.class)
public abstract class KeyboardHandlerMixin {
    @Inject(method = "keyPress", at = @At("HEAD"), cancellable = true)
    private void physrec$noKeys(CallbackInfo ci) {
        if (!InvRecorder.synthetic) {
            ci.cancel();
        }
    }

    @Inject(method = "charTyped", at = @At("HEAD"), cancellable = true)
    private void physrec$noChars(CallbackInfo ci) {
        if (!InvRecorder.synthetic) {
            ci.cancel();
        }
    }
}
