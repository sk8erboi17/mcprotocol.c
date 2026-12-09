package mcprotocol.rcap.mixin;

import mcprotocol.rcap.RCap;
import net.minecraft.client.Minecraft;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

@Mixin(Minecraft.class)
public abstract class MinecraftMixin {
    @Inject(method = "tick()V", at = @At("HEAD"))
    private void rcap$tickHead(CallbackInfo ci) {
        RCap.onTickHead((Minecraft) (Object) this);
    }

    /** After the whole frame (game tick and render): the main target holds the finished image. */
    @Inject(method = "runTick(Z)V", at = @At("TAIL"))
    private void rcap$frameDone(boolean advance, CallbackInfo ci) {
        RCap.onFrameDone((Minecraft) (Object) this);
    }

    @Inject(method = "pauseGame(Z)V", at = @At("HEAD"), cancellable = true)
    private void rcap$neverPause(boolean suppressPauseMenu, CallbackInfo ci) {
        ci.cancel();
    }
}
