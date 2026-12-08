package mcprotocol.physrec.mixin;

import java.util.function.IntFunction;
import mcprotocol.physrec.WireOrderMap;
import net.minecraft.world.item.enchantment.ItemEnchantments;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.ModifyArg;

/**
 * ItemEnchantments.STREAM_CODEC decodes into a {@link WireOrderMap} (same initial size, same
 * Object2IntOpenHashMap behaviour) so the recorder can write decoded enchantments in the order
 * the server sent them; see WireOrderMap for why the client's own order cannot be traced.
 */
@Mixin(ItemEnchantments.class)
public abstract class ItemEnchantmentsMixin {
    @ModifyArg(method = "<clinit>", at = @At(value = "INVOKE",
        target = "Lnet/minecraft/network/codec/ByteBufCodecs;map(Ljava/util/function/IntFunction;"
            + "Lnet/minecraft/network/codec/StreamCodec;Lnet/minecraft/network/codec/StreamCodec;)"
            + "Lnet/minecraft/network/codec/StreamCodec;"), index = 0)
    private static IntFunction<?> physrec$wireOrderMap(IntFunction<?> constructor) {
        return WireOrderMap::new;
    }
}
