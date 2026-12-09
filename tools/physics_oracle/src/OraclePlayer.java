import com.mojang.authlib.GameProfile;
import java.util.UUID;
import net.minecraft.network.syncher.EntityDataAccessor;
import net.minecraft.world.level.GameType;
import net.minecraft.world.level.Level;
import net.minecraft.world.entity.player.Player;

/**
 * The simulated player of the O1 oracle: a plain Player (no LocalPlayer
 * input layer) that is the local, client-authoritative player of a client
 * level. It is built like GameTestHelper.makeMockPlayer, except that
 * isLocalPlayer() is true (so isLocalInstanceAuthoritative() and
 * canSimulateMovement() hold on the client side) and isClientAuthoritative()
 * keeps Player's default (true).
 */
final class OraclePlayer extends Player {
    /**
     * Entity id of the simulated player; o1 server lines address it. On a
     * client level Level.getNextEntityId() is 0, which Entity.getId() treats
     * as "not assigned yet" (the server assigns ids), so the oracle fixes 1.
     */
    static final int ENTITY_ID = 1;
    static final UUID PROFILE_ID = new UUID(0x6d63706879730000L, 0x00000000006f3101L);
    static final String PROFILE_NAME = "PhysBot1";

    private GameType gameType = GameType.SURVIVAL;

    OraclePlayer(final Level level) {
        super(level, new GameProfile(PROFILE_ID, PROFILE_NAME));
        this.setId(ENTITY_ID);
        // Entity.random only feeds particles and sounds on the client; seed it anyway so a run is reproducible.
        this.random.setSeed(0L);
    }

    void setGameType(final GameType gameType) {
        this.gameType = gameType;
    }

    @Override
    public GameType gameMode() {
        return this.gameType;
    }

    @Override
    public boolean isLocalPlayer() {
        return true;
    }

    /**
     * The O1 input step that precedes ClientLevel.tickNonPassenger, in this
     * order: rotation (setYRot, setXRot), the movement impulses xxa and zza
     * (before LivingEntity.applyInput scales them by 0.98F), the jumping
     * flag, the shift-key-down shared flag and setSprinting (always called,
     * which also re-applies the sprint speed modifier).
     */
    static void applyInput(final OraclePlayer player, final Scenario.Input input) {
        player.setYRot(input.yaw);
        player.setXRot(input.pitch);
        player.xxa = input.xxa;
        player.zza = input.zza;
        player.setJumping(input.jump);
        player.setShiftKeyDown(input.shift);
        player.setSprinting(input.sprint);
    }

    static EntityDataAccessor<Byte> sharedFlagsAccessor() {
        return DATA_SHARED_FLAGS_ID;
    }

    static byte sharedFlags(final OraclePlayer player) {
        return player.entityData.get(DATA_SHARED_FLAGS_ID);
    }
}
