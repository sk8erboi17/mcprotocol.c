package mcprotocol.physrec.mixin;

import mcprotocol.physrec.InvRecorder;
import net.minecraft.client.player.LocalPlayer;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** LocalPlayer.closeContainer: container_close, then the client-side close. */
@Mixin(LocalPlayer.class)
public abstract class LocalPlayerMixin {
    @Inject(method = "closeContainer()V", at = @At("HEAD"))
    private void physrec$closeHead(CallbackInfo ci) {
        InvRecorder.INSTANCE.beginAction("close");
    }

    @Inject(method = "closeContainer()V", at = @At("RETURN"))
    private void physrec$closeReturn(CallbackInfo ci) {
        InvRecorder.INSTANCE.endAction(true);
    }
}
