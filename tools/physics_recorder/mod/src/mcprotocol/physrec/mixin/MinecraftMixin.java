package mcprotocol.physrec.mixin;

import mcprotocol.physrec.Recorder;
import net.minecraft.client.Minecraft;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** Tick boundaries for the recorder; the recording client never pauses. */
@Mixin(Minecraft.class)
public abstract class MinecraftMixin {
    @Inject(method = "tick()V", at = @At("HEAD"))
    private void physrec$tickHead(CallbackInfo ci) {
        Recorder.INSTANCE.onTickHead((Minecraft) (Object) this);
    }

    @Inject(method = "tick()V", at = @At("TAIL"))
    private void physrec$tickTail(CallbackInfo ci) {
        Recorder.INSTANCE.onTickTail((Minecraft) (Object) this);
    }

    @Inject(method = "pauseGame(Z)V", at = @At("HEAD"), cancellable = true)
    private void physrec$neverPause(boolean suppressPauseMenu, CallbackInfo ci) {
        ci.cancel();
    }
}
