package mcprotocol.physrec.mixin;

import io.netty.channel.Channel;
import io.netty.channel.ChannelFutureListener;
import mcprotocol.physrec.InvRecorder;
import mcprotocol.physrec.Recorder;
import net.minecraft.network.Connection;
import net.minecraft.network.protocol.Packet;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Shadow;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** Every serverbound packet passes through Connection.send(packet, listener, flush). */
@Mixin(Connection.class)
public abstract class ConnectionMixin {
    @Shadow
    private Channel channel;

    @Inject(method = "send(Lnet/minecraft/network/protocol/Packet;Lio/netty/channel/ChannelFutureListener;Z)V",
        at = @At("HEAD"))
    private void physrec$send(Packet<?> packet, ChannelFutureListener listener, boolean flush, CallbackInfo ci) {
        Recorder.INSTANCE.onSend((Connection) (Object) this, this.channel, packet);
        InvRecorder.INSTANCE.onSend(this.channel, packet);
    }
}
