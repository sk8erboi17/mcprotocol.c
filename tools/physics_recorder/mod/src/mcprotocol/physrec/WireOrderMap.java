package mcprotocol.physrec;

import it.unimi.dsi.fastutil.objects.Object2IntOpenHashMap;
import java.util.ArrayList;
import java.util.List;
import java.util.function.BiConsumer;
import java.util.function.Supplier;

/**
 * The Object2IntOpenHashMap that ItemEnchantments.STREAM_CODEC decodes into (installed by
 * ItemEnchantmentsMixin), which also remembers the order its keys arrived on the wire.
 *
 * <p>ItemEnchantments keys its map by Holder.Reference, which has no hashCode of its own: the
 * map iterates in identity-hash order, which follows the JVM's identity-hash sequence and not
 * the wire bytes (decoding the same bytes re-encodes them in either order depending on how many
 * identity hashes the thread took before the game loaded). A trace that wrote the client's
 * re-encoding would hold a byte order nothing in the trace determines. Inside {@link #wireOrder}
 * (the recorder's own encodings of client state: expectations and the synthesized start
 * packets) the map iterates in wire order instead, the order the C client keeps. Everywhere
 * else, including every packet the client sends, it behaves exactly as Object2IntOpenHashMap.
 */
public final class WireOrderMap<K> extends Object2IntOpenHashMap<K> {
    private static final ThreadLocal<Boolean> WIRE_ORDER = ThreadLocal.withInitial(() -> Boolean.FALSE);

    private final List<K> order = new ArrayList<>();

    public WireOrderMap(int expected) {
        super(expected);
    }

    /** Runs an encoding of client state with decoded ItemEnchantments in wire order. */
    public static <T> T wireOrder(Supplier<T> body) {
        boolean previous = WIRE_ORDER.get();
        WIRE_ORDER.set(Boolean.TRUE);
        try {
            return body.get();
        } finally {
            WIRE_ORDER.set(previous);
        }
    }

    @Override
    public int put(K key, int value) {
        // BaseMapCodec / ByteBufCodecs.map: a key read twice keeps its first position
        if (!containsKey(key)) {
            order.add(key);
        }
        return super.put(key, value);
    }

    /** The keys in wire order, or null when the map no longer holds exactly them. */
    private List<K> keysInWireOrder() {
        if (order.size() != size()) {
            return null;
        }
        for (K key : order) {
            if (!containsKey(key)) {
                return null;
            }
        }
        return order;
    }

    @Override
    @SuppressWarnings("deprecation")
    public void forEach(BiConsumer<? super K, ? super Integer> consumer) {
        List<K> keys = WIRE_ORDER.get() ? keysInWireOrder() : null;
        if (keys == null) {
            super.forEach(consumer);
            return;
        }
        for (K key : keys) {
            consumer.accept(key, getInt(key));
        }
    }
}
