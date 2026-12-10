/* Differential oracle for the session-management wire formats.
 *
 * Runs Mojang's own 26.3 packet codecs (client.jar classpath) over fixed
 * inputs and prints one "name <hex bytes>" line per packet, so the C test
 * can compare the bytes the library produces (handshake, cookie answers,
 * known-pack selection, ...) against the vanilla encoder byte for byte.
 *
 * Usage: java SessionOracle > wire.txt   (stdout, deterministic)
 */

import io.netty.buffer.ByteBuf;
import io.netty.buffer.Unpooled;
import java.util.List;
import java.util.Optional;

import net.minecraft.core.RegistrySynchronization;
import net.minecraft.nbt.CompoundTag;
import net.minecraft.network.FriendlyByteBuf;
import net.minecraft.network.codec.StreamCodec;

import net.minecraft.network.protocol.common.ClientboundPingPacket;
import net.minecraft.network.protocol.common.ClientboundStoreCookiePacket;
import net.minecraft.network.protocol.common.ClientboundTransferPacket;
import net.minecraft.network.protocol.configuration.ClientboundRegistryDataPacket;
import net.minecraft.network.protocol.configuration.ClientboundSelectKnownPacks;
import net.minecraft.network.protocol.configuration.ServerboundFinishConfigurationPacket;
import net.minecraft.network.protocol.configuration.ServerboundSelectKnownPacks;
import net.minecraft.network.protocol.cookie.ClientboundCookieRequestPacket;
import net.minecraft.network.protocol.cookie.ServerboundCookieResponsePacket;
import net.minecraft.network.protocol.game.ServerboundConfigurationAcknowledgedPacket;
import net.minecraft.network.protocol.handshake.ClientIntentionPacket;
import net.minecraft.network.protocol.handshake.ClientIntent;
import net.minecraft.network.protocol.login.ClientboundCustomQueryPacket;
import net.minecraft.network.protocol.login.ServerboundCustomQueryAnswerPacket;
import net.minecraft.network.protocol.login.custom.DiscardedQueryPayload;
import net.minecraft.resources.Identifier;
import net.minecraft.resources.ResourceKey;
import net.minecraft.server.packs.repository.KnownPack;

public final class SessionOracle {
    private static final int PROTOCOL = 777;
    private static final String HOST = "127.0.0.1";
    private static final int PORT = 25599;

    private SessionOracle() {}

    @SuppressWarnings({"unchecked", "rawtypes"})
    private static void emit(String name, Object packet, StreamCodec codec) {
        FriendlyByteBuf buf = new FriendlyByteBuf(Unpooled.buffer());
        codec.encode(buf, packet);
        StringBuilder out = new StringBuilder();
        for (int i = 0; i < buf.readableBytes(); ++i) {
            if (out.length() > 0) out.append(' ');
            out.append(String.format("%02x", buf.getByte(buf.readerIndex() + i)));
        }
        System.out.println(name + " " + out);
    }

    public static void main(String[] args) {
        // Handshake: ClientIntentionPacket (protocol, host, port, intention).
        emit("handshake_status",
            new ClientIntentionPacket(PROTOCOL, HOST, PORT, ClientIntent.STATUS),
            ClientIntentionPacket.STREAM_CODEC);
        emit("handshake_login",
            new ClientIntentionPacket(PROTOCOL, HOST, PORT, ClientIntent.LOGIN),
            ClientIntentionPacket.STREAM_CODEC);
        emit("handshake_transfer",
            new ClientIntentionPacket(PROTOCOL, HOST, PORT, ClientIntent.TRANSFER),
            ClientIntentionPacket.STREAM_CODEC);

        // Cookie answers: absent vs present-but-empty vs present with data.
        emit("cookie_absent",
            new ServerboundCookieResponsePacket(
                Identifier.fromNamespaceAndPath("mc", "absent"), null),
            ServerboundCookieResponsePacket.STREAM_CODEC);
        emit("cookie_empty",
            new ServerboundCookieResponsePacket(
                Identifier.fromNamespaceAndPath("mc", "empty"), new byte[0]),
            ServerboundCookieResponsePacket.STREAM_CODEC);
        emit("cookie_data",
            new ServerboundCookieResponsePacket(
                Identifier.fromNamespaceAndPath("mc", "session"),
                "abc".getBytes(java.nio.charset.StandardCharsets.UTF_8)),
            ServerboundCookieResponsePacket.STREAM_CODEC);

        // Login custom query and its null answer (ServerboundCustomQueryAnswer).
        emit("custom_query_answer",
            new ServerboundCustomQueryAnswerPacket(7, null),
            ServerboundCustomQueryAnswerPacket.STREAM_CODEC);
        emit("custom_query_request",
            new ClientboundCustomQueryPacket(7,
                new DiscardedQueryPayload(
                    Identifier.fromNamespaceAndPath("mc", "negotiate"))),
            ClientboundCustomQueryPacket.STREAM_CODEC);

        // Common clientbound packets a lobby sends.
        emit("ping_cb", new ClientboundPingPacket(42),
            ClientboundPingPacket.STREAM_CODEC);
        emit("cookie_request_cb",
            new ClientboundCookieRequestPacket(
                Identifier.fromNamespaceAndPath("mc", "session")),
            ClientboundCookieRequestPacket.STREAM_CODEC);
        emit("store_cookie_cb",
            new ClientboundStoreCookiePacket(
                Identifier.fromNamespaceAndPath("mc", "session"),
                "abc".getBytes(java.nio.charset.StandardCharsets.UTF_8)),
            ClientboundStoreCookiePacket.STREAM_CODEC);
        emit("store_cookie_empty_cb",
            new ClientboundStoreCookiePacket(
                Identifier.fromNamespaceAndPath("mc", "empty"), new byte[0]),
            ClientboundStoreCookiePacket.STREAM_CODEC);
        emit("transfer_cb",
            new ClientboundTransferPacket(HOST, PORT - 1),
            ClientboundTransferPacket.STREAM_CODEC);

        // Known packs: the server list and the client's full-selection echo.
        List<KnownPack> packs = List.of(
            new KnownPack("minecraft", "oracle_pack", "1.0.0"));
        emit("known_packs_cb", new ClientboundSelectKnownPacks(packs),
            ClientboundSelectKnownPacks.STREAM_CODEC);
        emit("known_packs_sb", new ServerboundSelectKnownPacks(packs),
            ServerboundSelectKnownPacks.STREAM_CODEC);

        // Registry data: one entry without contents, one with an empty compound.
        List<RegistrySynchronization.PackedRegistryEntry> entries = List.of(
            new RegistrySynchronization.PackedRegistryEntry(
                Identifier.fromNamespaceAndPath("minecraft", "entry_a"),
                Optional.empty()),
            new RegistrySynchronization.PackedRegistryEntry(
                Identifier.fromNamespaceAndPath("minecraft", "entry_b"),
                Optional.of(new CompoundTag())));
        emit("registry_data_cb",
            new ClientboundRegistryDataPacket(
                ResourceKey.createRegistryKey(
                    Identifier.fromNamespaceAndPath("minecraft", "oracle_registry")),
                entries),
            ClientboundRegistryDataPacket.STREAM_CODEC);

        // Empty serverbound acknowledgements.
        emit("finish_configuration_sb", ServerboundFinishConfigurationPacket.INSTANCE,
            ServerboundFinishConfigurationPacket.STREAM_CODEC);
        emit("configuration_acknowledged_sb",
            ServerboundConfigurationAcknowledgedPacket.INSTANCE,
            ServerboundConfigurationAcknowledgedPacket.STREAM_CODEC);
    }
}
