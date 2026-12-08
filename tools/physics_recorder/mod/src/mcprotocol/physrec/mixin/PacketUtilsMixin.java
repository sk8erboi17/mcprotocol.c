package mcprotocol.physrec.mixin;

import mcprotocol.physrec.InvRecorder;
import mcprotocol.physrec.Recorder;
import net.minecraft.network.PacketListener;
import net.minecraft.network.PacketProcessor;
import net.minecraft.network.protocol.Packet;
import net.minecraft.network.protocol.PacketUtils;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** Sees each clientbound packet (bundle members included) when the main thread handles it. */
@Mixin(PacketUtils.class)
public abstract class PacketUtilsMixin {
    @Inject(method = "ensureRunningOnSameThread(Lnet/minecraft/network/protocol/Packet;Lnet/minecraft/network/PacketListener;Lnet/minecraft/network/PacketProcessor;)V",
        at = @At("HEAD"))
    private static void physrec$handled(Packet<?> packet, PacketListener listener, PacketProcessor processor,
        CallbackInfo ci) {
        if (processor.isSameThread()) {
            Recorder.INSTANCE.onClientbound(packet, listener);
            InvRecorder.INSTANCE.onClientbound(packet, listener);
        }
    }
}
