package mcprotocol.physrec.mixin;

import mcprotocol.physrec.InvRecorder;
import mcprotocol.physrec.Recorder;
import net.minecraft.client.Minecraft;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfoReturnable;

/** Tick boundaries for the recorders; the recording client never pauses. */
@Mixin(Minecraft.class)
public abstract class MinecraftMixin {
    @Inject(method = "tick()V", at = @At("HEAD"))
    private void physrec$tickHead(CallbackInfo ci) {
        Recorder.INSTANCE.onTickHead((Minecraft) (Object) this);
        InvRecorder.INSTANCE.onTickHead((Minecraft) (Object) this);
    }

    @Inject(method = "tick()V", at = @At("TAIL"))
    private void physrec$tickTail(CallbackInfo ci) {
        Recorder.INSTANCE.onTickTail((Minecraft) (Object) this);
        InvRecorder.INSTANCE.onTickTail((Minecraft) (Object) this);
    }

    @Inject(method = "handleKeybinds()V", at = @At("HEAD"))
    private void physrec$keybindsHead(CallbackInfo ci) {
        InvRecorder.INSTANCE.onKeybindsHead();
    }

    @Inject(method = "handleKeybinds()V", at = @At("RETURN"))
    private void physrec$keybindsReturn(CallbackInfo ci) {
        InvRecorder.INSTANCE.onKeybindsReturn();
    }

    @Inject(method = "pauseGame(Z)V", at = @At("HEAD"), cancellable = true)
    private void physrec$neverPause(boolean suppressPauseMenu, CallbackInfo ci) {
        ci.cancel();
    }

    /** A ctrl key step (drop with ctrl) without touching the real keyboard state. */
    @Inject(method = "hasControlDown()Z", at = @At("HEAD"), cancellable = true)
    private void physrec$ctrl(CallbackInfoReturnable<Boolean> cir) {
        if (InvRecorder.forceControlDown()) {
            cir.setReturnValue(true);
        }
    }

    /** Synthetic mouse drags need an active window (MouseHandler.handleAccumulatedMovement). */
    @Inject(method = "isWindowActive()Z", at = @At("HEAD"), cancellable = true)
    private void physrec$active(CallbackInfoReturnable<Boolean> cir) {
        if (InvRecorder.forceWindowActive()) {
            cir.setReturnValue(true);
        }
    }
}
