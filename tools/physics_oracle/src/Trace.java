import java.util.Locale;
import net.minecraft.world.entity.player.Player;

/** Trace format v1 writer (docs/superpowers/plans/2026-12-08-medium-physics.md). */
final class Trace {
    static final int FLAG_ON_GROUND = 1 << 0;
    static final int FLAG_HORIZONTAL_COLLISION = 1 << 1;
    static final int FLAG_VERTICAL_COLLISION = 1 << 2;
    static final int FLAG_MINOR_HORIZONTAL_COLLISION = 1 << 3;
    static final int FLAG_SPRINTING = 1 << 4;
    static final int FLAG_CROUCHING = 1 << 5;
    static final int FLAG_SWIMMING = 1 << 6;
    static final int FLAG_FALL_FLYING = 1 << 7;
    static final int FLAG_IN_WATER = 1 << 8;
    static final int FLAG_IN_LAVA = 1 << 9;
    static final int FLAG_UNDER_WATER = 1 << 10;
    static final int FLAG_FLYING = 1 << 11;

    private final StringBuilder text = new StringBuilder();

    void line(final String line) {
        this.text.append(line).append('\n');
    }

    /** state <n> <x> <y> <z> <mx> <my> <mz> <yaw> <pitch> <fall> <pose> <flags>, read through the accessors. */
    void state(final int tick, final Player player) {
        int flags = 0;
        if (player.onGround()) flags |= FLAG_ON_GROUND;
        if (player.horizontalCollision) flags |= FLAG_HORIZONTAL_COLLISION;
        if (player.verticalCollision) flags |= FLAG_VERTICAL_COLLISION;
        if (player.minorHorizontalCollision) flags |= FLAG_MINOR_HORIZONTAL_COLLISION;
        if (player.isSprinting()) flags |= FLAG_SPRINTING;
        if (player.isCrouching()) flags |= FLAG_CROUCHING;
        if (player.isSwimming()) flags |= FLAG_SWIMMING;
        if (player.isFallFlying()) flags |= FLAG_FALL_FLYING;
        if (player.isInWater()) flags |= FLAG_IN_WATER;
        if (player.isInLava()) flags |= FLAG_IN_LAVA;
        if (player.isUnderWater()) flags |= FLAG_UNDER_WATER;
        if (player.getAbilities().flying) flags |= FLAG_FLYING;
        this.line("state " + tick + " " + d(player.getX()) + " " + d(player.getY()) + " " + d(player.getZ()) + " "
            + d(player.getDeltaMovement().x) + " " + d(player.getDeltaMovement().y) + " " + d(player.getDeltaMovement().z) + " "
            + f(player.getYRot()) + " " + f(player.getXRot()) + " " + d(player.fallDistance) + " " + player.getPose().id() + " "
            + Integer.toHexString(flags));
    }

    static String d(final double value) {
        return String.format(Locale.ROOT, "%016x", Double.doubleToRawLongBits(value));
    }

    static String f(final float value) {
        return String.format(Locale.ROOT, "%08x", Float.floatToRawIntBits(value));
    }

    static String hex(final byte[] bytes) {
        if (bytes.length == 0) {
            return "-";
        }
        StringBuilder out = new StringBuilder(bytes.length * 2);
        for (byte b : bytes) {
            out.append(Character.forDigit((b >> 4) & 0xF, 16)).append(Character.forDigit(b & 0xF, 16));
        }
        return out.toString();
    }

    @Override
    public String toString() {
        return this.text.toString();
    }
}
