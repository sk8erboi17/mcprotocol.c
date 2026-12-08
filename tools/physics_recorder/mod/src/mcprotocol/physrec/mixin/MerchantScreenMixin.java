package mcprotocol.physrec.mixin;

import mcprotocol.physrec.InvRecorder;
import net.minecraft.client.gui.screens.inventory.MerchantScreen;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Shadow;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** MerchantScreen.postButtonClick: setSelectionHint, tryMoveItems, select_trade. */
@Mixin(MerchantScreen.class)
public abstract class MerchantScreenMixin {
    @Shadow
    private int shopItem;

    @Inject(method = "postButtonClick()V", at = @At("HEAD"))
    private void physrec$tradeHead(CallbackInfo ci) {
        InvRecorder.INSTANCE.beginAction("trade " + this.shopItem);
    }

    @Inject(method = "postButtonClick()V", at = @At("RETURN"))
    private void physrec$tradeReturn(CallbackInfo ci) {
        InvRecorder.INSTANCE.endAction(true);
    }
}
