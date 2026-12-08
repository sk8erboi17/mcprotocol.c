package mcprotocol.physrec.mixin;

import mcprotocol.physrec.InvRecorder;
import net.minecraft.client.multiplayer.ClientLevel;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** ClientLevel.update: pollLightUpdates + runLightUpdates, once per frame. */
@Mixin(ClientLevel.class)
public abstract class ClientLevelMixin {
    @Inject(method = "update()V", at = @At("HEAD"))
    private void physrec$updateHead(CallbackInfo ci) {
        InvRecorder.INSTANCE.onLevelUpdate((ClientLevel) (Object) this);
    }
}
