package mcprotocol.physrec.mixin;

import io.netty.buffer.ByteBuf;
import io.netty.channel.ChannelHandlerContext;
import java.util.List;
import mcprotocol.physrec.Recorder;
import net.minecraft.network.PacketDecoder;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** Keeps the exact wire bytes (id + body, after decompression) of each decoded packet. */
@Mixin(PacketDecoder.class)
public abstract class PacketDecoderMixin {
    @Inject(method = "decode(Lio/netty/channel/ChannelHandlerContext;Lio/netty/buffer/ByteBuf;Ljava/util/List;)V",
        at = @At("HEAD"))
    private void physrec$head(ChannelHandlerContext ctx, ByteBuf input, List<Object> out, CallbackInfo ci) {
        Recorder.decodeHead(input);
    }

    @Inject(method = "decode(Lio/netty/channel/ChannelHandlerContext;Lio/netty/buffer/ByteBuf;Ljava/util/List;)V",
        at = @At("TAIL"))
    private void physrec$tail(ChannelHandlerContext ctx, ByteBuf input, List<Object> out, CallbackInfo ci) {
        Recorder.decodeTail(this, out);
    }
}
