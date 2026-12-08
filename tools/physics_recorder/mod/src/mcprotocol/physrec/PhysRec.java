package mcprotocol.physrec;

import net.fabricmc.api.ClientModInitializer;

/** Client entrypoint: opens the control socket the Python driver talks to. */
public final class PhysRec implements ClientModInitializer {
    @Override
    public void onInitializeClient() {
        int port = Integer.getInteger("physrec.port", 0);
        if (port > 0) {
            Control.start(port);
        }
    }
}
