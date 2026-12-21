#include "api.h"

#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static void expect_string(McReader *reader, const char *expected)
{
    McBytes value;
    assert(mc_reader_string(reader, &value));
    assert(value.size == strlen(expected));
    assert(memcmp(value.data, expected, value.size) == 0);
}

static void status_packet_catalog_is_public(void)
{
    static const struct {
        McPacketDirection direction;
        int32_t id;
        const char *name;
    } expected[] = {
        {MC_PACKET_SERVERBOUND, 0, "ping_start"},
        {MC_PACKET_SERVERBOUND, 1, "ping"},
        {MC_PACKET_CLIENTBOUND, 0, "server_info"},
        {MC_PACKET_CLIENTBOUND, 1, "ping"},
    };
    for (size_t index = 0U; index < sizeof(expected) / sizeof(expected[0]); ++index) {
        assert(mc_packet_id(4, MC_STATE_STATUS,
            expected[index].direction, expected[index].name) == expected[index].id);
        assert(strcmp(mc_packet_name(776, MC_STATE_STATUS,
            expected[index].direction, expected[index].id), expected[index].name) == 0);
    }

    size_t status_count = 0U;
    McPacketInfo packet = {0};
    for (size_t index = 0U; mc_packet_at(776, index, &packet); ++index) {
        if (packet.state == MC_STATE_STATUS) ++status_count;
    }
    assert(status_count == sizeof(expected) / sizeof(expected[0]));
}

static void place_carrier_ids_match_release_sources(void)
{
    static const struct {
        int protocol;
        int32_t set_test_block;
        int32_t update_sign;
        int32_t test_instance_block_action;
        int32_t block_place;
    } expected[] = {
        {770, 57, 58, 61, 62},
        {771, 58, 59, 62, 63},
        {772, 58, 59, 62, 63},
        {773, 58, 59, 62, 63},
        {774, 58, 59, 62, 63},
        {775, 60, 61, 65, 66},
        {776, 60, 61, 65, 66},
    };
    for (size_t index = 0U;
            index < sizeof(expected) / sizeof(expected[0]); ++index) {
        assert(mc_packet_id(expected[index].protocol,
            MC_STATE_PLAY, MC_PACKET_SERVERBOUND,
            "set_test_block") == expected[index].set_test_block);
        assert(mc_packet_id(expected[index].protocol,
            MC_STATE_PLAY, MC_PACKET_SERVERBOUND,
            "update_sign") == expected[index].update_sign);
        assert(mc_packet_id(expected[index].protocol,
            MC_STATE_PLAY, MC_PACKET_SERVERBOUND,
            "test_instance_block_action") ==
            expected[index].test_instance_block_action);
        assert(mc_packet_id(expected[index].protocol,
            MC_STATE_PLAY, MC_PACKET_SERVERBOUND,
            "block_place") == expected[index].block_place);
    }
}

static void nbt_writer_validates_complete_values(void)
{
    static const unsigned char compound[] = {10U, 0U};
    static const unsigned char named_compound[] = {10U, 0U, 0U, 0U};
    static const unsigned char truncated[] = {10U};
    unsigned char storage[8];
    McPacket packet;
    const McBytes valid = {compound, sizeof(compound)};
    const McBytes invalid = {truncated, sizeof(truncated)};

    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_nbt(&packet, false, &valid));
    assert(packet.length == sizeof(compound));
    assert(memcmp(packet.data, compound, sizeof(compound)) == 0);

    const McBytes named = {named_compound, sizeof(named_compound)};
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_nbt(&packet, true, &named));
    assert(packet.length == sizeof(named_compound));

    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_nbt(&packet, false, &named));
    assert(packet.failed);
    assert(packet.length == 0U);

    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_nbt(&packet, false, &invalid));
    assert(packet.failed);
    assert(packet.length == 0U);
}

static void length_prefixed_buffers_round_trip(void)
{
    static const unsigned char bytes[] = {0x00U, 0x7fU, 0x80U, 0xffU};
    unsigned char storage[32];
    const McBytes expected = {bytes, sizeof(bytes)};
    McPacket packet;
    McReader reader;
    McBytes decoded = {0};

    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_buffer_i32(&packet, &expected));
    mc_reader_init(&reader, packet.data, packet.length);
    assert(mc_reader_buffer_i32(&reader, &decoded));
    assert(mc_reader_remaining(&reader) == 0U);
    assert(decoded.size == expected.size);
    assert(memcmp(decoded.data, expected.data, expected.size) == 0);

    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_buffer_varint(&packet, &expected));
    mc_reader_init(&reader, packet.data, packet.length);
    assert(mc_reader_buffer_varint(&reader, &decoded));
    assert(mc_reader_remaining(&reader) == 0U);
    assert(decoded.size == expected.size);
    assert(memcmp(decoded.data, expected.data, expected.size) == 0);

    static const unsigned char negative_i32[] = {0xffU, 0xffU, 0xffU, 0xffU};
    mc_reader_init(&reader, negative_i32, sizeof(negative_i32));
    assert(!mc_reader_buffer_i32(&reader, &decoded));
    assert(reader.failed);

    static const unsigned char truncated_varint[] = {3U, 1U, 2U};
    mc_reader_init(&reader, truncated_varint, sizeof(truncated_varint));
    assert(!mc_reader_buffer_varint(&reader, &decoded));
    assert(reader.failed);
}

static void expect_command(int protocol)
{
    unsigned char storage[384];
    McPacket packet;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_command(&packet, protocol, "/tps",
        INT64_C(1234567890), INT64_C(987654321)));

    McReader reader;
    mc_reader_init(&reader, packet.data, packet.length);
    expect_string(&reader, protocol <= 758 ? "/tps" : "tps");
    if (protocol >= 759 && protocol <= 765) {
        int64_t timestamp = 0;
        int64_t salt = 0;
        int32_t signatures = -1;
        assert(mc_reader_i64(&reader, &timestamp));
        assert(mc_reader_i64(&reader, &salt));
        assert(mc_reader_varint(&reader, &signatures));
        assert(timestamp == INT64_C(1234567890));
        assert(salt == INT64_C(987654321));
        assert(signatures == 0);
        if (protocol == 759) {
            bool signed_preview = true;
            assert(mc_reader_bool(&reader, &signed_preview));
            assert(!signed_preview);
        } else if (protocol == 760) {
            bool signed_preview = true;
            int32_t previous_messages = -1;
            bool has_last_rejected = true;
            assert(mc_reader_bool(&reader, &signed_preview));
            assert(mc_reader_varint(&reader, &previous_messages));
            assert(mc_reader_bool(&reader, &has_last_rejected));
            assert(!signed_preview);
            assert(previous_messages == 0);
            assert(!has_last_rejected);
        } else {
            int32_t message_count = -1;
            McBytes acknowledged;
            assert(mc_reader_varint(&reader, &message_count));
            assert(mc_reader_bytes(&reader, 3U, &acknowledged));
            assert(message_count == 0);
            assert(acknowledged.data[0] == 0U);
            assert(acknowledged.data[1] == 0U);
            assert(acknowledged.data[2] == 0U);
        }
    }
    assert(mc_reader_remaining(&reader) == 0U);
    const char *packet_name = protocol <= 758 ? "chat" : "chat_command";
    assert(mc_packet_id(protocol, MC_STATE_PLAY,
        MC_PACKET_SERVERBOUND, packet_name) >= 0);
}

static void invalid_commands_fail_sticky(void)
{
    unsigned char storage[512];
    char too_long[258];
    memset(too_long, 'a', sizeof(too_long));
    too_long[sizeof(too_long) - 1U] = '\0';

    McPacket packet;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_command(&packet, 776, "", 0, 0));
    assert(packet.failed);

    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_command(&packet, 776, "/", 0, 0));
    assert(packet.failed);

    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_command(&packet, 776, too_long, 0, 0));
    assert(packet.failed);

    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_command(&packet, 6, "tps", 0, 0));
    assert(packet.failed);
}

static void expect_player_abilities(int protocol)
{
    const McPlayerAbilities expected = {
        .flags = 0x0dU,
        .flying_speed = 0.05F,
        .walking_speed = 0.1F,
    };
    unsigned char storage[9];
    McPacket packet;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_player_abilities(&packet, protocol, &expected));
    assert(packet.length == (protocol < 735 ? sizeof(storage) : 1U));

    McReader reader;
    uint8_t flags = 0U;
    float flying_speed = 0.0F;
    float walking_speed = 0.0F;
    mc_reader_init(&reader, packet.data, packet.length);
    assert(mc_reader_u8(&reader, &flags));
    if (protocol < 735) {
        assert(mc_reader_float(&reader, &flying_speed));
        assert(mc_reader_float(&reader, &walking_speed));
    }
    assert(mc_reader_remaining(&reader) == 0U);
    assert(flags == expected.flags);
    if (protocol < 735) {
        assert(flying_speed == expected.flying_speed);
        assert(walking_speed == expected.walking_speed);
    }

    unsigned char short_storage[8];
    mc_packet_init(&packet, short_storage, sizeof(short_storage));
    assert(mc_packet_player_abilities(&packet, protocol, &expected) == (protocol >= 735));
    assert(packet.failed == (protocol < 735));
    if (protocol < 735) {
        assert(!mc_packet_player_abilities(&packet, protocol, &expected));
    }

    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_player_abilities(&packet, protocol, NULL));
    assert(packet.failed);

    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_player_abilities(&packet, 6, &expected));
    assert(packet.failed);
}

static void attack_and_respawn_bodies_are_versioned(void)
{
    static const struct {
        int protocol;
        unsigned char bytes[5];
        size_t size;
    } attacks[] = {
        {5, {0x00U, 0x00U, 0x01U, 0x2cU, 0x01U}, 5U},
        {47, {0xacU, 0x02U, 0x01U}, 3U},
        {578, {0xacU, 0x02U, 0x01U}, 3U},
        {735, {0xacU, 0x02U, 0x01U, 0x00U}, 4U},
        {774, {0xacU, 0x02U, 0x01U, 0x00U}, 4U},
        {775, {0xacU, 0x02U}, 2U},
        {776, {0xacU, 0x02U}, 2U},
    };
    unsigned char storage[16];
    McPacket packet;
    for (size_t index = 0U; index < sizeof(attacks) / sizeof(attacks[0]); ++index) {
        mc_packet_init(&packet, storage, sizeof(storage));
        assert(mc_packet_attack_entity(&packet, attacks[index].protocol, 300));
        assert(packet.length == attacks[index].size);
        assert(memcmp(packet.data, attacks[index].bytes, packet.length) == 0);

        mc_packet_init(&packet, storage, sizeof(storage));
        assert(mc_packet_respawn_request(&packet, attacks[index].protocol));
        assert(packet.length == 1U && packet.data[0] == 0U);
    }

    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_attack_entity(&packet, 776, 0));
    assert(packet.failed);
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_attack_entity(&packet, 6, 1));
    assert(packet.failed);
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_respawn_request(&packet, 6));
    assert(packet.failed);
    assert(!mc_packet_attack_entity(NULL, 776, 1));
    assert(!mc_packet_respawn_request(NULL, 776));
}

static void block_dig_bodies_are_versioned(void)
{
    static const struct {
        int protocol;
        McBlockDig dig;
        unsigned char bytes[11];
        size_t size;
    } cases[] = {
        {5, {0, {-9, 64, 11}, 1, 7},
            {0x00U,0xffU,0xffU,0xffU,0xf7U,0x40U,0x00U,0x00U,0x00U,0x0bU,0x01U}, 11U},
        {47, {0, {-9, 64, 11}, 1, 7},
            {0x00U,0xffU,0xffU,0xfdU,0xc1U,0x00U,0x00U,0x00U,0x0bU,0x01U}, 10U},
        {758, {0, {-9, -60, 11}, 1, 7},
            {0x00U,0xffU,0xffU,0xfdU,0xc0U,0x00U,0x00U,0xbfU,0xc4U,0x01U}, 10U},
        {759, {0, {-9, -60, 11}, 1, 7},
            {0x00U,0xffU,0xffU,0xfdU,0xc0U,0x00U,0x00U,0xbfU,0xc4U,0x01U,0x07U}, 11U},
        {776, {4, {0, 0, 0}, 0, 0},
            {0x04U,0x00U,0x00U,0x00U,0x00U,0x00U,0x00U,0x00U,0x00U,0x00U,0x00U}, 11U},
    };
    unsigned char storage[16];
    McPacket packet;
    for (size_t index = 0U; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        mc_packet_init(&packet, storage, sizeof(storage));
        assert(mc_packet_block_dig(
            &packet, cases[index].protocol, &cases[index].dig));
        assert(packet.length == cases[index].size);
        assert(memcmp(packet.data, cases[index].bytes, packet.length) == 0);
    }

    const McBlockDig invalid_status = {7, {0, 0, 0}, 0, 0};
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_block_dig(&packet, 776, &invalid_status));
    assert(packet.failed);
    const McBlockDig invalid_legacy_y = {0, {0, -1, 0}, 1, 0};
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_block_dig(&packet, 5, &invalid_legacy_y));
    assert(packet.failed);
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_block_dig(&packet, 6, &cases[0].dig));
    assert(packet.failed);
    assert(!mc_packet_block_dig(NULL, 776, &cases[4].dig));
}

static void block_changes_are_versioned(void)
{
    static const unsigned char legacy[] = {
        0xffU,0xffU,0xffU,0xf7U,0x40U,0x00U,0x00U,0x00U,0x0bU,0x80U,0x01U,0x07U,
    };
    McReader reader;
    McPosition position = {0};
    int32_t state_id = -1;
    mc_reader_init(&reader, legacy, sizeof(legacy));
    assert(mc_reader_block_change(&reader, 4, &position, &state_id));
    assert(position.x == -9 && position.y == 64 && position.z == 11);
    assert(state_id == ((128 << 4) | 7) && mc_reader_remaining(&reader) == 0U);

    unsigned char modern[16];
    McPacket packet;
    mc_packet_init(&packet, modern, sizeof(modern));
    assert(mc_packet_position(&packet, 776, (McPosition){-9, -60, 11}));
    assert(mc_packet_varint(&packet, 30417));
    mc_reader_init(&reader, modern, packet.length);
    position = (McPosition){0};
    state_id = -1;
    assert(mc_reader_block_change(&reader, 776, &position, &state_id));
    assert(position.x == -9 && position.y == -60 && position.z == 11);
    assert(state_id == 30417 && mc_reader_remaining(&reader) == 0U);

    static const unsigned char negative_state[] = {
        0x00U,0x00U,0x00U,0x00U,0x40U,0x00U,0x00U,0x00U,0x00U,
        0xffU,0xffU,0xffU,0xffU,0x0fU,
    };
    mc_reader_init(&reader, negative_state, sizeof(negative_state));
    assert(!mc_reader_block_change(&reader, 5, &position, &state_id));
    assert(reader.failed);
    assert(!mc_reader_block_change(NULL, 776, &position, &state_id));
}

static void clientbound_block_events_are_versioned(void)
{
    /* Independent golden bodies derived from the archived packet serializers;
     * provenance and SHA-256 hashes are in fixtures/block_event_sources.tsv.
     * Protocol 777 (26.3) has no archived client sources: ViaVersion 5.12.0
     * through 5.12.3 only re-IDs this packet, so its body keeps the 776 packed_xzy layout
     * (schema/derived/26.3-wire-delta.md, "Packet bodies that changed"). */
    static const unsigned char legacy[] = {
        0xffU,0xffU,0xffU,0xf7U,0x00U,0x40U,0x00U,0x00U,0x00U,0x08U,
        0xfeU,0xffU,0xc9U,0x01U,
    };
    static const unsigned char packed_xyz[] = {
        0xffU,0xffU,0xfdU,0xc1U,0x00U,0x00U,0x00U,0x08U,
        0xfeU,0xffU,0xc9U,0x01U,
    };
    static const unsigned char packed_xzy[] = {
        0xffU,0xffU,0xfdU,0xc0U,0x00U,0x00U,0x8fU,0xc4U,
        0xfeU,0xffU,0xc9U,0x01U,
    };
    size_t protocol_count = 0U;
    const int *protocols = mc_supported_protocols(&protocol_count);
    assert(protocols != NULL && protocol_count == 52U);
    for (size_t index = 0U; index < protocol_count; ++index) {
        const int protocol = protocols[index];
        const unsigned char *body = protocol <= 5 ? legacy
            : protocol < 477 ? packed_xyz : packed_xzy;
        const size_t size = protocol <= 5 ? sizeof(legacy) : sizeof(packed_xyz);
        McReader reader;
        McClientboundBlockEvent decoded = {0};
        mc_reader_init_mode(&reader, body, size, MC_DECODE_STRICT, NULL);
        assert(mc_reader_clientbound_block_event(&reader, protocol, &decoded));
        assert(mc_reader_finish(&reader));
        assert(decoded.position.x == -9 && decoded.position.z == 8);
        assert(decoded.position.y == (protocol < 477 ? 64 : -60));
        assert(decoded.action == 254U && decoded.parameter == 255U);
        assert(decoded.block_id == 201);

        unsigned char extended[20];
        memcpy(extended, body, size);
        extended[size - 2U] = 0x88U;
        extended[size - 1U] = 0x27U; /* registry ID 5000 */
        mc_reader_init_mode(&reader, extended, size, MC_DECODE_STRICT, NULL);
        assert(mc_reader_clientbound_block_event(&reader, protocol, &decoded));
        assert(mc_reader_finish(&reader));
        assert(decoded.block_id == (protocol <= 340 ? 904 : 5000));

        for (size_t length = 0U; length < size; ++length) {
            decoded = (McClientboundBlockEvent){{11, 12, 13}, 42, 9U, 10U};
            mc_reader_init_mode(&reader, body, length, MC_DECODE_STRICT, NULL);
            assert(!mc_reader_clientbound_block_event(&reader, protocol, &decoded));
            assert(reader.failed);
            assert(decoded.position.x == 11 && decoded.position.y == 12
                && decoded.position.z == 13 && decoded.block_id == 42
                && decoded.action == 9U && decoded.parameter == 10U);
        }
        memcpy(extended, body, size);
        extended[size] = 0U;
        mc_reader_init_mode(&reader, extended, size + 1U, MC_DECODE_STRICT, NULL);
        assert(mc_reader_clientbound_block_event(&reader, protocol, &decoded));
        assert(!mc_reader_finish(&reader));

        memcpy(extended, body, size - 2U);
        memset(extended + size - 2U, 0xff, 4U);
        extended[size + 2U] = 0x0fU; /* negative registry ID */
        mc_reader_init_mode(&reader, extended, size + 3U, MC_DECODE_STRICT, NULL);
        assert(!mc_reader_clientbound_block_event(&reader, protocol, &decoded));
        assert(reader.failed);
    }
    unsigned char signed_legacy[sizeof(legacy)];
    memcpy(signed_legacy, legacy, sizeof(legacy));
    signed_legacy[4] = 0xffU;
    signed_legacy[5] = 0xc4U;
    McReader reader;
    McClientboundBlockEvent decoded = {0};
    mc_reader_init(&reader, signed_legacy, sizeof(signed_legacy));
    assert(mc_reader_clientbound_block_event(&reader, 5, &decoded));
    assert(decoded.position.y == -60 && mc_reader_finish(&reader));
    assert(!mc_reader_clientbound_block_event(NULL, 776, &decoded));
    mc_reader_init(&reader, packed_xzy, sizeof(packed_xzy));
    assert(!mc_reader_clientbound_block_event(&reader, 999, &decoded));
    assert(reader.failed);
    mc_reader_init(&reader, packed_xzy, sizeof(packed_xzy));
    assert(!mc_reader_clientbound_block_event(&reader, 776, NULL));
    assert(reader.failed);
}

static void container_data_bodies_are_versioned(void)
{
    /* Independent signed-short/unsigned-ID golden bodies. The archived
     * sources and buffer hashes are in fixtures/container_data_sources.tsv.
     * Protocol 777 (26.3) only re-IDs this packet in ViaVersion 5.12.0-5.12.3, so it
     * keeps the 776 VarInt container ID (schema/derived/26.3-wire-delta.md). */
    static const unsigned char byte_id[] = {0xc8U,0xffU,0xfeU,0x80U,0x00U};
    static const unsigned char varint_id[] = {0xc8U,0x01U,0xffU,0xfeU,0x80U,0x00U};
    size_t count = 0U;
    const int *protocols = mc_supported_protocols(&count);
    assert(protocols != NULL && count == 52U);
    for (size_t index = 0U; index < count; ++index) {
        const int protocol = protocols[index];
        const unsigned char *body = protocol >= 768 ? varint_id : byte_id;
        const size_t size = protocol >= 768 ? sizeof(varint_id) : sizeof(byte_id);
        McReader reader;
        McContainerData decoded = {0};
        mc_reader_init_mode(&reader, body, size, MC_DECODE_STRICT, NULL);
        assert(mc_reader_container_data(&reader, protocol, &decoded));
        assert(mc_reader_finish(&reader));
        assert(decoded.window_id == 200 && decoded.property == -2 && decoded.value == INT16_MIN);
        for (size_t length = 0U; length < size; ++length) {
            decoded = (McContainerData){42, 13, 14};
            mc_reader_init_mode(&reader, body, length, MC_DECODE_STRICT, NULL);
            assert(!mc_reader_container_data(&reader, protocol, &decoded));
            assert(reader.failed);
            assert(decoded.window_id == 42 && decoded.property == 13 && decoded.value == 14);
        }
        unsigned char trailing[sizeof(varint_id) + 1U];
        memcpy(trailing, body, size);
        trailing[size] = 0U;
        mc_reader_init_mode(&reader, trailing, size + 1U, MC_DECODE_STRICT, NULL);
        assert(mc_reader_container_data(&reader, protocol, &decoded));
        assert(!mc_reader_finish(&reader));
    }
    static const unsigned char negative_id[] = {0xffU,0xffU,0xffU,0xffU,0x0fU,0U,0U,0U,0U};
    McReader reader;
    McContainerData decoded = {0};
    mc_reader_init_mode(&reader, negative_id, sizeof(negative_id), MC_DECODE_STRICT, NULL);
    assert(!mc_reader_container_data(&reader, 768, &decoded));
    assert(reader.failed);
    assert(!mc_reader_container_data(NULL, 776, &decoded));
    mc_reader_init(&reader, varint_id, sizeof(varint_id));
    assert(!mc_reader_container_data(&reader, 999, &decoded));
    assert(reader.failed);
    mc_reader_init(&reader, varint_id, sizeof(varint_id));
    assert(!mc_reader_container_data(&reader, 776, NULL));
    assert(reader.failed);
}

static void client_information_bodies_match_node(void)
{
    /* Bodies exclude the packet ID. They were serialized by the historical
     * node-minecraft-protocol client at each field-family boundary. */
    static const unsigned char body_1_7[] = {
        0x05U,0x65U,0x6eU,0x5fU,0x75U,0x73U,0x02U,0x00U,0x01U,0x00U,0x01U,
    };
    static const unsigned char body_1_8[] = {
        0x05U,0x65U,0x6eU,0x5fU,0x75U,0x73U,0x02U,0x00U,0x01U,0x7fU,
    };
    static const unsigned char body_1_9[] = {
        0x05U,0x65U,0x6eU,0x5fU,0x75U,0x73U,0x02U,0x00U,0x01U,0x7fU,0x01U,
    };
    static const unsigned char body_1_17[] = {
        0x05U,0x65U,0x6eU,0x5fU,0x75U,0x73U,0x02U,0x00U,0x01U,0x7fU,0x01U,0x00U,
    };
    static const unsigned char body_1_18[] = {
        0x05U,0x65U,0x6eU,0x5fU,0x75U,0x73U,0x02U,0x00U,0x01U,0x7fU,0x01U,0x00U,0x01U,
    };
    static const unsigned char body_1_21_3[] = {
        0x05U,0x65U,0x6eU,0x5fU,0x75U,0x73U,0x02U,0x00U,0x01U,0x7fU,0x01U,0x00U,0x01U,0x00U,
    };
    static const struct {
        int protocol;
        const unsigned char *bytes;
        size_t size;
    } cases[] = {
        {4, body_1_7, sizeof(body_1_7)},
        {47, body_1_8, sizeof(body_1_8)},
        {107, body_1_9, sizeof(body_1_9)},
        {755, body_1_17, sizeof(body_1_17)},
        {757, body_1_18, sizeof(body_1_18)},
        {765, body_1_18, sizeof(body_1_18)},
        {768, body_1_21_3, sizeof(body_1_21_3)},
        {776, body_1_21_3, sizeof(body_1_21_3)},
    };
    McClientInformation information = {
        .locale = "en_us",
        .view_distance = 2,
        .chat_mode = 0,
        .chat_colors = true,
        .skin_parts = 0x7fU,
        .difficulty = 0U,
        .show_cape = true,
        .main_hand = 1,
        .text_filtering = false,
        .server_listing = true,
        .particle_status = 0,
    };
    unsigned char storage[64];
    McPacket packet;
    for (size_t index = 0U; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        mc_packet_init(&packet, storage, sizeof(storage));
        assert(mc_packet_client_information(
            &packet, cases[index].protocol, &information));
        assert(packet.length == cases[index].size);
        assert(memcmp(packet.data, cases[index].bytes, packet.length) == 0);
    }

    information.view_distance = 1;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_client_information(&packet, 776, &information));
    assert(packet.failed);
    information.view_distance = 2;
    information.particle_status = 3;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_client_information(&packet, 768, &information));
    information.particle_status = 0;
    information.main_hand = 2;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_client_information(&packet, 107, &information));
    information.main_hand = 1;
    information.difficulty = 4U;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_client_information(&packet, 4, &information));
    assert(!mc_packet_client_information(NULL, 776, &information));
}

static void player_action_bodies_match_node(void)
{
    static const unsigned char sneak_1_7[] = {
        0x00U,0x00U,0x00U,0x2aU,0x01U,0x00U,0x00U,0x00U,0x00U,
    };
    static const unsigned char sneak_1_8[] = {0x2aU,0x00U,0x00U};
    static const unsigned char sprint_1_21_5[] = {0x2aU,0x03U,0x00U};
    static const unsigned char sprint_1_21_6[] = {0x2aU,0x01U,0x00U};
    static const struct {
        int protocol;
        McEntityActionKind action;
        const unsigned char *bytes;
        size_t size;
    } action_cases[] = {
        {4, MC_ENTITY_ACTION_START_SNEAKING,
            sneak_1_7, sizeof(sneak_1_7)},
        {47, MC_ENTITY_ACTION_START_SNEAKING,
            sneak_1_8, sizeof(sneak_1_8)},
        {770, MC_ENTITY_ACTION_START_SPRINTING,
            sprint_1_21_5, sizeof(sprint_1_21_5)},
        {771, MC_ENTITY_ACTION_START_SPRINTING,
            sprint_1_21_6, sizeof(sprint_1_21_6)},
    };
    unsigned char storage[32];
    McPacket packet;
    for (size_t index = 0U;
            index < sizeof(action_cases) / sizeof(action_cases[0]); ++index) {
        const McEntityAction action = {
            .entity_id = 42,
            .action = action_cases[index].action,
            .jump_boost = 0,
        };
        mc_packet_init(&packet, storage, sizeof(storage));
        assert(mc_packet_entity_action(
            &packet, action_cases[index].protocol, &action));
        assert(packet.length == action_cases[index].size);
        assert(memcmp(packet.data,
            action_cases[index].bytes, packet.length) == 0);
    }

    const McEntityAction removed_sneak = {
        .entity_id = 42,
        .action = MC_ENTITY_ACTION_START_SNEAKING,
        .jump_boost = 0,
    };
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_entity_action(&packet, 771, &removed_sneak));
    assert(packet.failed);
    McEntityAction early_elytra = removed_sneak;
    early_elytra.action = MC_ENTITY_ACTION_START_ELYTRA_FLYING;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_entity_action(&packet, 47, &early_elytra));
    assert(!mc_packet_entity_action(NULL, 776, &removed_sneak));

    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_player_input(&packet, 768, MC_PLAYER_INPUT_SHIFT));
    assert(packet.length == 1U && packet.data[0] == 0x20U);
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_player_input(&packet, 767, MC_PLAYER_INPUT_SHIFT));
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_player_input(&packet, 776, UINT8_C(0x80)));
    assert(!mc_packet_player_input(NULL, 776, 0U));

    static const unsigned char arm_1_7[] = {
        0x00U,0x00U,0x00U,0x2aU,0x01U,
    };
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_arm_animation(&packet, 4, 42, 0));
    assert(packet.length == sizeof(arm_1_7));
    assert(memcmp(packet.data, arm_1_7, packet.length) == 0);
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_arm_animation(&packet, 47, 0, 0));
    assert(packet.length == 0U);
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_arm_animation(&packet, 107, 0, 0));
    assert(packet.length == 1U && packet.data[0] == 0x00U);
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_arm_animation(&packet, 776, 0, 2));
    assert(!mc_packet_arm_animation(NULL, 776, 0, 0));
}

static void player_positions_are_versioned(void)
{
    unsigned char storage[64];
    McPacket packet;
    const McPlayerPosition position = {
        .x = -8.5,
        .y = 64.0,
        .z = 9.5,
        .yaw = 12.0F,
        .pitch = 34.0F,
        .on_ground = true,
    };
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_player_position(&packet, 4, &position));
    McReader reader;
    double value = 0.0;
    float rotation = 0.0F;
    bool on_ground = false;
    mc_reader_init(&reader, storage, packet.length);
    assert(mc_reader_double(&reader, &value) && value == position.x);
    assert(mc_reader_double(&reader, &value) && fabs(value - position.y) < 1.0e-12);
    assert(mc_reader_double(&reader, &value) &&
        fabs(value - (position.y + 1.62)) < 1.0e-12);
    assert(mc_reader_double(&reader, &value) && value == position.z);
    assert(mc_reader_float(&reader, &rotation) && rotation == position.yaw);
    assert(mc_reader_float(&reader, &rotation) && rotation == position.pitch);
    assert(mc_reader_bool(&reader, &on_ground) && on_ground);
    assert(mc_reader_remaining(&reader) == 0U);

    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_player_position(&packet, 47, &position));
    assert(packet.length == 33U);
}

static void clientbound_player_positions_are_versioned(void)
{
    static const int protocols[] = {4, 47, 107, 754, 755, 762, 763, 767, 768, 776};
    for (size_t index = 0U; index < sizeof(protocols) / sizeof(protocols[0]); ++index) {
        const int protocol = protocols[index];
        unsigned char storage[96] = {0};
        McPacket packet;
        mc_packet_init(&packet, storage, sizeof(storage));
        if (protocol >= 768) {
            assert(mc_packet_varint(&packet, 17));
        }
        assert(mc_packet_double(&packet, -8.5));
        assert(mc_packet_double(&packet,
            protocol <= 5 ? 65.6200000047683716 : 64.0));
        assert(mc_packet_double(&packet, 9.5));
        if (protocol >= 768) {
            assert(mc_packet_double(&packet, 0.25));
            assert(mc_packet_double(&packet, -0.5));
            assert(mc_packet_double(&packet, 0.75));
        }
        assert(mc_packet_float(&packet, 12.0F));
        assert(mc_packet_float(&packet, 34.0F));
        if (protocol >= 768) {
            assert(mc_packet_i32(&packet, 0x101));
        } else {
            assert(mc_packet_u8(&packet, 0x05U));
            if (protocol >= 107) assert(mc_packet_varint(&packet, 17));
            if (protocol >= 755 && protocol <= 762) {
                assert(mc_packet_bool(&packet, true));
            }
        }

        McReader reader;
        McClientboundPlayerPosition decoded = {0};
        mc_reader_init(&reader, packet.data, packet.length);
        assert(mc_reader_clientbound_player_position(
            &reader, protocol, &decoded));
        assert(mc_reader_remaining(&reader) == 0U);
        assert(decoded.position.x == -8.5);
        assert(fabs(decoded.position.y - 64.0) < 1.0e-12);
        assert(decoded.position.z == 9.5);
        assert(decoded.position.yaw == 12.0F);
        assert(decoded.position.pitch == 34.0F);
        assert(decoded.relative_flags == (protocol >= 768 ? 0x101U : 0x05U));
        assert(decoded.has_velocity_delta == (protocol >= 768));
        assert(decoded.has_teleport_id == (protocol >= 107));
        assert(decoded.teleport_id == (protocol >= 107 ? 17 : 0));
        assert(decoded.dismount_vehicle == (protocol >= 755 && protocol <= 762));
        assert(decoded.delta_x == (protocol >= 768 ? 0.25 : 0.0));
        assert(decoded.delta_y == (protocol >= 768 ? -0.5 : 0.0));
        assert(decoded.delta_z == (protocol >= 768 ? 0.75 : 0.0));
    }

    unsigned char malformed[] = {0U};
    McReader reader;
    McClientboundPlayerPosition decoded = {0};
    mc_reader_init(&reader, malformed, sizeof(malformed));
    assert(!mc_reader_clientbound_player_position(&reader, 47, &decoded));
    assert(reader.failed);
    mc_reader_init(&reader, malformed, sizeof(malformed));
    assert(!mc_reader_clientbound_player_position(&reader, 999, &decoded));
    assert(reader.failed);
    assert(!mc_reader_clientbound_player_position(NULL, 47, &decoded));
}

static void build_clientbound_respawn_body(McPacket *packet, int protocol,
    uint8_t keep_data_mask)
{
    static const unsigned char empty_named_compound[] = {10U, 0U, 0U, 0U};
    static const McBytes dimension_nbt = {
        empty_named_compound, sizeof(empty_named_compound)
    };
    if (protocol <= 404) {
        assert(mc_packet_i32(packet, 0));
        assert(mc_packet_u8(packet, 1U));
        assert(mc_packet_u8(packet, 0U));
        assert(mc_packet_string(packet, "flat"));
    } else if (protocol <= 498) {
        assert(mc_packet_i32(packet, 0));
        assert(mc_packet_u8(packet, 0U));
        assert(mc_packet_string(packet, "flat"));
    } else if (protocol <= 578) {
        assert(mc_packet_i32(packet, 0));
        assert(mc_packet_i64(packet, INT64_C(123456789)));
        assert(mc_packet_u8(packet, 0U));
        assert(mc_packet_string(packet, "flat"));
    } else if (protocol <= 736) {
        assert(mc_packet_string(packet, "minecraft:overworld"));
        assert(mc_packet_string(packet, "minecraft:overworld"));
        assert(mc_packet_i64(packet, INT64_C(123456789)));
        assert(mc_packet_u8(packet, 0U));
        assert(mc_packet_i8(packet, -1));
        assert(mc_packet_bool(packet, false));
        assert(mc_packet_bool(packet, true));
        assert(mc_packet_bool(packet, keep_data_mask != 0U));
    } else if (protocol <= 758) {
        assert(mc_packet_nbt(packet, true, &dimension_nbt));
        assert(mc_packet_string(packet, "minecraft:overworld"));
        assert(mc_packet_i64(packet, INT64_C(123456789)));
        assert(mc_packet_u8(packet, 0U));
        assert(mc_packet_i8(packet, -1));
        assert(mc_packet_bool(packet, false));
        assert(mc_packet_bool(packet, true));
        assert(mc_packet_bool(packet, keep_data_mask != 0U));
    } else if (protocol <= 765) {
        assert(mc_packet_string(packet, "minecraft:overworld"));
        assert(mc_packet_string(packet, "minecraft:overworld"));
        assert(mc_packet_i64(packet, INT64_C(123456789)));
        assert(mc_packet_u8(packet, 0U));
        assert(mc_packet_i8(packet, -1));
        assert(mc_packet_bool(packet, false));
        assert(mc_packet_bool(packet, true));
        if (protocol <= 760) {
            assert(mc_packet_bool(packet, keep_data_mask != 0U));
        } else if (protocol <= 763) {
            assert(mc_packet_u8(packet, keep_data_mask));
        }
        assert(mc_packet_bool(packet, false));
        if (protocol >= 763) assert(mc_packet_varint(packet, 7));
        if (protocol >= 764) assert(mc_packet_u8(packet, keep_data_mask));
    } else {
        assert(mc_packet_varint(packet, 0));
        assert(mc_packet_string(packet, "minecraft:overworld"));
        assert(mc_packet_i64(packet, INT64_C(123456789)));
        assert(mc_packet_u8(packet, 0U)); /* 777: VarInt 0, the same byte. */
        if (protocol >= 777) {
            assert(mc_packet_varint(packet, 0)); /* OptVarInt: no previous mode. */
        } else {
            assert(mc_packet_i8(packet, -1));
        }
        assert(mc_packet_bool(packet, false));
        assert(mc_packet_bool(packet, true));
        assert(mc_packet_bool(packet, false));
        assert(mc_packet_varint(packet, 7));
        if (protocol >= 768) assert(mc_packet_varint(packet, 63));
        assert(mc_packet_u8(packet, keep_data_mask));
    }
}

static void clientbound_respawns_are_versioned(void)
{
    size_t protocol_count = 0U;
    const int *protocols = mc_supported_protocols(&protocol_count);
    assert(protocols != NULL && protocol_count != 0U);
    for (size_t index = 0U; index < protocol_count; ++index) {
        const int protocol = protocols[index];
        unsigned char storage[256] = {0};
        McPacket packet;
        mc_packet_init(&packet, storage, sizeof(storage));
        build_clientbound_respawn_body(&packet, protocol, 3U);
        assert(!packet.failed);

        McReader reader;
        McClientboundRespawn decoded = {0};
        mc_reader_init(&reader, packet.data, packet.length);
        assert(mc_reader_clientbound_respawn(&reader, protocol, &decoded));
        assert(mc_reader_remaining(&reader) == 0U);
        assert(decoded.game_mode == 0U);
        if (protocol <= 578) {
            assert(decoded.has_legacy_dimension);
            assert(decoded.legacy_dimension == 0);
            assert(decoded.has_level_type);
            assert(decoded.level_type.size == 4U);
            assert(memcmp(decoded.level_type.data, "flat", 4U) == 0);
            assert(decoded.has_difficulty == (protocol <= 404));
            assert(decoded.has_hashed_seed == (protocol >= 573));
        } else {
            assert(decoded.has_world_name);
            assert(decoded.world_name.size == strlen("minecraft:overworld"));
            assert(memcmp(decoded.world_name.data, "minecraft:overworld",
                decoded.world_name.size) == 0);
            assert(decoded.has_hashed_seed);
            assert(decoded.has_previous_game_mode);
            assert(decoded.previous_game_mode == -1);
            assert(decoded.flat);
            assert(decoded.keep_data_mask == 3U);
        }
        assert(decoded.has_dimension_identifier
            == ((protocol >= 735 && protocol <= 736)
                || (protocol >= 759 && protocol <= 765)));
        assert(decoded.has_dimension_nbt
            == (protocol >= 751 && protocol <= 758));
        assert(decoded.has_dimension_type_id == (protocol >= 766));
        assert(decoded.has_portal_cooldown == (protocol >= 763));
        assert(decoded.has_sea_level == (protocol >= 768));
        if (decoded.has_portal_cooldown) assert(decoded.portal_cooldown == 7);
        if (decoded.has_sea_level) assert(decoded.sea_level == 63);
    }

    unsigned char malformed[] = {0U, 0U, 0U, 0U, 1U, 4U,
        'f', 'l', 'a', 't'};
    McReader reader;
    McClientboundRespawn decoded = {0};
    mc_reader_init(&reader, malformed, sizeof(malformed));
    assert(!mc_reader_clientbound_respawn(&reader, 4, &decoded));
    assert(reader.failed);
    mc_reader_init(&reader, malformed, sizeof(malformed));
    assert(!mc_reader_clientbound_respawn(&reader, 999, &decoded));
    assert(!mc_reader_clientbound_respawn(NULL, 47, &decoded));

    unsigned char invalid_mask_storage[256] = {0};
    McPacket invalid_mask;
    mc_packet_init(&invalid_mask, invalid_mask_storage,
        sizeof(invalid_mask_storage));
    build_clientbound_respawn_body(&invalid_mask, 761, 4U);
    assert(!invalid_mask.failed);
    mc_reader_init(&reader, invalid_mask.data, invalid_mask.length);
    assert(!mc_reader_clientbound_respawn(&reader, 761, &decoded));
    assert(reader.failed);
}

static void build_clientbound_entity_spawn_body(McPacket *packet,
    int protocol)
{
    McUuid uuid = {{0}};
    for (size_t index = 0U; index < sizeof(uuid.bytes); ++index) {
        uuid.bytes[index] = (unsigned char)index;
    }
    assert(mc_packet_varint(packet, 42));
    if (protocol <= 5) {
        assert(mc_packet_string(packet,
            "00112233-4455-6677-8899-aabbccddeeff"));
        assert(mc_packet_string(packet, "Perry"));
        assert(mc_packet_varint(packet, 1));
        assert(mc_packet_string(packet, "textures"));
        assert(mc_packet_string(packet, "value"));
        assert(mc_packet_bool(packet, true));
        assert(mc_packet_string(packet, "signature"));
    } else {
        assert(mc_packet_uuid(packet, &uuid));
    }
    if (protocol <= 47) {
        assert(mc_packet_i32(packet, 400));
        assert(mc_packet_i32(packet, 2048));
        assert(mc_packet_i32(packet, -104));
        assert(mc_packet_u8(packet, 64U));
        assert(mc_packet_u8(packet, 32U));
        assert(mc_packet_u16(packet, 5U));
        assert(mc_packet_u8(packet, 0U));
        assert(mc_packet_u8(packet, 2U));
        assert(mc_packet_u8(packet, 0x7fU));
        return;
    }
    if (protocol <= 763) {
        assert(mc_packet_double(packet, 12.5));
        assert(mc_packet_double(packet, 64.0));
        assert(mc_packet_double(packet, -3.25));
        assert(mc_packet_u8(packet, 64U));
        assert(mc_packet_u8(packet, 32U));
        if (protocol <= 498) assert(mc_packet_u8(packet, 0xffU));
        return;
    }
    assert(mc_packet_varint(packet, 123));
    assert(mc_packet_double(packet, 12.5));
    assert(mc_packet_double(packet, 64.0));
    assert(mc_packet_double(packet, -3.25));
    if (protocol >= 773) assert(mc_packet_u8(packet, 0U));
    assert(mc_packet_u8(packet, 32U));
    assert(mc_packet_u8(packet, 64U));
    assert(mc_packet_u8(packet, 64U));
    assert(mc_packet_varint(packet, 0));
    if (protocol <= 772) {
        assert(mc_packet_i16(packet, 800));
        assert(mc_packet_i16(packet, -400));
        assert(mc_packet_i16(packet, 0));
    }
}

static void build_clientbound_object_spawn_body(McPacket *packet,
    int protocol)
{
    McUuid uuid = {{0}};
    for (size_t index = 0U; index < sizeof(uuid.bytes); ++index) {
        uuid.bytes[index] = (unsigned char)(15U - index);
    }
    assert(mc_packet_varint(packet, 43));
    if (protocol <= 47) {
        assert(mc_packet_u8(packet, 2U));
        assert(mc_packet_i32(packet, 400));
        assert(mc_packet_i32(packet, 2048));
        assert(mc_packet_i32(packet, -104));
    } else {
        assert(mc_packet_uuid(packet, &uuid));
        if (protocol <= 404) {
            assert(mc_packet_u8(packet, 2U));
        } else {
            assert(mc_packet_varint(packet, 2));
        }
        assert(mc_packet_double(packet, 12.5));
        assert(mc_packet_double(packet, 64.0));
        assert(mc_packet_double(packet, -3.25));
        if (protocol >= 773) assert(mc_packet_u8(packet, 0U));
    }
    assert(mc_packet_u8(packet, 32U));
    assert(mc_packet_u8(packet, 64U));
    if (protocol >= 761) assert(mc_packet_u8(packet, 96U));
    if (protocol >= 761) {
        assert(mc_packet_varint(packet, 1));
    } else {
        assert(mc_packet_i32(packet, 1));
    }
    if (protocol <= 772) {
        assert(mc_packet_i16(packet, 800));
        assert(mc_packet_i16(packet, -400));
        assert(mc_packet_i16(packet, 0));
    }
}

static void build_clientbound_world_particles_body(McPacket *packet,
    int protocol)
{
    if (protocol >= 777) {
        /* 26.3: particle first, per-axis maximum speed, VarInt count and a
         * trailing randomization mode. */
        assert(mc_packet_varint(packet, 0));
        assert(mc_packet_bool(packet, false));
        assert(mc_packet_bool(packet, true));
        assert(mc_packet_double(packet, 12.5));
        assert(mc_packet_double(packet, 64.0));
        assert(mc_packet_double(packet, -3.25));
        assert(mc_packet_float(packet, 0.125F));
        assert(mc_packet_float(packet, 0.25F));
        assert(mc_packet_float(packet, 0.5F));
        assert(mc_packet_float(packet, 1.0F));
        assert(mc_packet_float(packet, 2.0F));
        assert(mc_packet_float(packet, 3.0F));
        assert(mc_packet_varint(packet, 0));
        assert(mc_packet_varint(packet, 1));
        return;
    }
    if (protocol <= 5) {
        assert(mc_packet_string(packet, "note"));
    } else if (protocol < 766) {
        if (protocol >= 759) {
            assert(mc_packet_varint(packet, 0));
        } else {
            assert(mc_packet_i32(packet, 0));
        }
    }
    if (protocol > 5) assert(mc_packet_bool(packet, false));
    if (protocol >= 769) assert(mc_packet_bool(packet, true));
    if (protocol >= 573) {
        assert(mc_packet_double(packet, 12.5));
        assert(mc_packet_double(packet, 64.0));
        assert(mc_packet_double(packet, -3.25));
    } else {
        assert(mc_packet_float(packet, 12.5F));
        assert(mc_packet_float(packet, 64.0F));
        assert(mc_packet_float(packet, -3.25F));
    }
    assert(mc_packet_float(packet, 0.125F));
    assert(mc_packet_float(packet, 0.25F));
    assert(mc_packet_float(packet, 0.5F));
    assert(mc_packet_float(packet, 1.0F));
    assert(mc_packet_i32(packet, 0));
    if (protocol >= 766) assert(mc_packet_varint(packet, 0));
}

/* A world_particles body carrying `particle` with `data`, written by hand
 * from each release's ClientboundLevelParticlesPacket layout. */
static void build_particle_with_data(McPacket *packet, int protocol,
    int32_t particle, const McPacket *data)
{
    if (protocol >= 777) {
        assert(mc_packet_varint(packet, particle));
        assert(mc_packet_bytes(packet, data->data, data->length));
    }
    assert(mc_packet_bool(packet, false));
    if (protocol >= 769) assert(mc_packet_bool(packet, true));
    assert(mc_packet_double(packet, 12.5));
    assert(mc_packet_double(packet, 64.0));
    assert(mc_packet_double(packet, -3.25));
    for (int axis = 0; axis < (protocol >= 777 ? 6 : 4); ++axis) {
        assert(mc_packet_float(packet, 0.25F));
    }
    if (protocol >= 777) {
        assert(mc_packet_varint(packet, 1));
        assert(mc_packet_varint(packet, 0));
        return;
    }
    assert(mc_packet_i32(packet, 1));
    assert(mc_packet_varint(packet, particle));
    assert(mc_packet_bytes(packet, data->data, data->length));
}

/* DUST and DUST_COLOR_TRANSITION since 1.21.2 (768): an RGB int and a float
 * scale, and two RGB ints and a float scale (DustParticleOptions /
 * DustColorTransitionOptions STREAM_CODEC in the 1.21.11 and 26.2 jars).
 * 766/767 keep the float triples. Reading floats at 768+ consumed the next
 * field's bytes and refused every dust particle a 26.2 server sends. */
static void dust_particle_options_are_versioned(void)
{
    for (int protocol = 766; protocol <= 777; ++protocol) {
        const int32_t dust = protocol < 773 ? 13 : protocol < 776 ? 14 : 21;
        for (int transition = 0; transition < 2; ++transition) {
            unsigned char data_storage[32];
            McPacket data;
            mc_packet_init(&data, data_storage, sizeof(data_storage));
            if (protocol >= 768) {
                assert(mc_packet_i32(&data, 0x00f1c975));
                if (transition) assert(mc_packet_i32(&data, 0x0088c0e8));
                assert(mc_packet_float(&data, 1.5F));
            } else {
                for (int value = 0; value < (transition ? 7 : 4); ++value) {
                    assert(mc_packet_float(&data, 0.5F));
                }
            }
            unsigned char storage[128];
            McPacket packet;
            mc_packet_init(&packet, storage, sizeof(storage));
            build_particle_with_data(&packet, protocol, dust + transition, &data);
            assert(!packet.failed && !data.failed);
            McReader reader;
            McClientboundWorldParticles decoded = {0};
            mc_reader_init_mode(&reader, packet.data, packet.length,
                MC_DECODE_STRICT, NULL);
            assert(mc_reader_clientbound_world_particles(&reader, protocol, &decoded));
            assert(mc_reader_finish(&reader));
            assert(decoded.particle_id == dust + transition);
            assert(decoded.particle_data.size == data.length);
            assert(memcmp(decoded.particle_data.data, data.data, data.length) == 0);
            assert(decoded.count == 1);

            /* The pre-768 float layout is not a 768+ dust particle. */
            if (protocol >= 768) {
                mc_packet_init(&data, data_storage, sizeof(data_storage));
                for (int value = 0; value < (transition ? 7 : 4); ++value) {
                    assert(mc_packet_float(&data, 0.5F));
                }
                mc_packet_init(&packet, storage, sizeof(storage));
                build_particle_with_data(&packet, protocol, dust + transition, &data);
                mc_reader_init_mode(&reader, packet.data, packet.length,
                    MC_DECODE_STRICT, NULL);
                memset(&decoded, 0, sizeof(decoded));
                assert(!mc_reader_clientbound_world_particles(&reader, protocol, &decoded)
                    || !mc_reader_finish(&reader)
                    || decoded.particle_data.size != data.length);
            }
        }
    }
}

/* 26.3 (and 26.2) world particles whose options used to be skipped as empty: the geyser family (an INT of
 * water blocks, and for geyser_base / geyser_poof a FLOAT burst impulse), trail (Vec3, INT colour, VAR_INT
 * duration: TrailParticleOption.STREAM_CODEC) and vibration (block position source). Every one must decode
 * strictly with the options measured, so the packet that follows them does not desync. */
static void geyser_trail_and_vibration_options_are_measured(void)
{
    static const int protocols[] = {777};
    for (size_t index = 0U; index < sizeof(protocols) / sizeof(protocols[0]); ++index) {
        const int protocol = protocols[index];
        for (int kind = 0; kind < 5; ++kind) {
            /* ids of the 26.3 registry: geyser 7, geyser_base 8, geyser_poof 9, geyser_plume 10, trail 59 (26.2: 58),
             * vibration 58 (26.2: 57) */
            const int32_t id = kind == 0 ? 7 : kind == 1 ? 8 : kind == 2 ? 10 : kind == 3 ? (protocol == 777 ? 59 : 58)
                : (protocol == 777 ? 58 : 57);
            unsigned char data_storage[64];
            McPacket data;
            mc_packet_init(&data, data_storage, sizeof(data_storage));
            if (kind == 0 || kind == 2) assert(mc_packet_i32(&data, 12));
            if (kind == 1) { assert(mc_packet_i32(&data, 12)); assert(mc_packet_float(&data, 0.75F)); }
            if (kind == 3) {
                assert(mc_packet_double(&data, 1.5)); assert(mc_packet_double(&data, 70.0)); assert(mc_packet_double(&data, -2.5));
                assert(mc_packet_i32(&data, 0x00ff8000)); assert(mc_packet_varint(&data, 300));
            }
            if (kind == 4) {
                assert(mc_packet_varint(&data, 0));              /* PositionSource: block */
                assert(mc_packet_position(&data, protocol, (McPosition){10, 64, -3}));
                assert(mc_packet_varint(&data, 40));             /* arrival in ticks */
            }
            unsigned char storage[160];
            McPacket packet;
            mc_packet_init(&packet, storage, sizeof(storage));
            build_particle_with_data(&packet, protocol, id, &data);
            assert(!packet.failed && !data.failed);
            McReader reader;
            McClientboundWorldParticles decoded = {0};
            mc_reader_init_mode(&reader, packet.data, packet.length, MC_DECODE_STRICT, NULL);
            assert(mc_reader_clientbound_world_particles(&reader, protocol, &decoded));
            assert(mc_reader_finish(&reader));
            assert(decoded.particle_id == id);
            assert(decoded.particle_data.size == data.length);
            assert(decoded.count == 1);
            /* the same packet with the options cut short must not decode */
            if (data.length > 1U) {
                unsigned char cut_storage[160];
                McPacket cut;
                mc_packet_init(&cut, cut_storage, sizeof(cut_storage));
                build_particle_with_data(&cut, protocol, id, &(McPacket){.data = data.data, .length = data.length - 1U});
                mc_reader_init_mode(&reader, cut.data, cut.length, MC_DECODE_STRICT, NULL);
                memset(&decoded, 0, sizeof(decoded));
                assert(!mc_reader_clientbound_world_particles(&reader, protocol, &decoded) || !mc_reader_finish(&reader));
            }
        }
    }
}

static void clientbound_entity_lifecycle_is_versioned(void)
{
    size_t protocol_count = 0U;
    const int *protocols = mc_supported_protocols(&protocol_count);
    assert(protocols != NULL && protocol_count != 0U);
    for (size_t index = 0U; index < protocol_count; ++index) {
        const int protocol = protocols[index];
        unsigned char spawn_storage[512] = {0};
        McPacket spawn;
        mc_packet_init(&spawn, spawn_storage, sizeof(spawn_storage));
        build_clientbound_entity_spawn_body(&spawn, protocol);
        assert(!spawn.failed);

        McReader reader;
        McClientboundEntitySpawn decoded_spawn = {0};
        mc_reader_init_mode(&reader, spawn.data, spawn.length,
            MC_DECODE_STRICT, NULL);
        assert(mc_reader_clientbound_entity_spawn(
            &reader, protocol, &decoded_spawn));
        assert(mc_reader_finish(&reader));
        assert(decoded_spawn.entity_id == 42);
        assert(fabs(decoded_spawn.x - 12.5) < 1.0e-12);
        assert(fabs(decoded_spawn.y - 64.0) < 1.0e-12);
        assert(fabs(decoded_spawn.z + 3.25) < 1.0e-12);
        assert(fabsf(decoded_spawn.yaw - 90.0F) < 1.0e-6F);
        assert(fabsf(decoded_spawn.pitch - 45.0F) < 1.0e-6F);
        assert(decoded_spawn.named_player == (protocol <= 763));
        assert(decoded_spawn.has_binary_profile_id == (protocol >= 47));
        assert(decoded_spawn.has_player_name == (protocol <= 5));
        assert(decoded_spawn.has_properties == (protocol <= 5));
        assert(decoded_spawn.property_count == (protocol <= 5 ? 1U : 0U));
        assert(decoded_spawn.has_metadata == (protocol <= 498));
        assert(decoded_spawn.metadata_entry_count
            == (protocol <= 47 ? 1U : 0U));
        assert(decoded_spawn.has_held_item == (protocol <= 47));
        assert(decoded_spawn.has_entity_type == (protocol >= 764));
        assert(decoded_spawn.has_velocity == (protocol >= 764));
        assert(decoded_spawn.low_precision_velocity == (protocol >= 773));
        if (protocol <= 5) {
            assert(decoded_spawn.legacy_profile_id.size == 36U);
            assert(decoded_spawn.player_name.size == 5U);
            assert(decoded_spawn.properties.size != 0U);
        } else {
            assert(decoded_spawn.profile_id.bytes[15] == 15U);
        }
        if (protocol <= 47) {
            assert(decoded_spawn.held_item_id == 5);
            assert(decoded_spawn.metadata.size == 3U);
        } else if (protocol <= 498) {
            assert(decoded_spawn.metadata.size == 1U);
        }
        if (protocol >= 764) {
            assert(decoded_spawn.entity_type == 123);
            assert(decoded_spawn.velocity_wire.size
                == (protocol >= 773 ? 1U : 6U));
            const double expected_x = protocol >= 773 ? 0.0 : 0.1;
            const double expected_y = protocol >= 773 ? 0.0 : -0.05;
            assert(fabs(decoded_spawn.velocity_x - expected_x) < 1.0e-12);
            assert(fabs(decoded_spawn.velocity_y - expected_y) < 1.0e-12);
        }

        unsigned char object_storage[128] = {0};
        McPacket object;
        mc_packet_init(&object, object_storage, sizeof(object_storage));
        build_clientbound_object_spawn_body(&object, protocol);
        assert(!object.failed);
        McClientboundObjectSpawn decoded_object = {0};
        mc_reader_init_mode(&reader, object.data, object.length,
            MC_DECODE_STRICT, NULL);
        assert(mc_reader_clientbound_object_spawn(
            &reader, protocol, &decoded_object));
        assert(mc_reader_finish(&reader));
        assert(decoded_object.entity_id == 43);
        assert(decoded_object.entity_type == 2);
        assert(decoded_object.data == 1);
        assert(fabs(decoded_object.x - 12.5) < 1.0e-12);
        assert(fabs(decoded_object.y - 64.0) < 1.0e-12);
        assert(fabs(decoded_object.z + 3.25) < 1.0e-12);
        assert(fabsf(decoded_object.yaw - 90.0F) < 1.0e-6F);
        assert(fabsf(decoded_object.pitch - 45.0F) < 1.0e-6F);
        assert(decoded_object.has_entity_uuid == (protocol > 47));
        assert(decoded_object.has_head_yaw == (protocol >= 761));
        assert(decoded_object.has_velocity);
        assert(decoded_object.low_precision_velocity == (protocol >= 773));
        assert(decoded_object.velocity_wire.size
            == (protocol >= 773 ? 1U : 6U));
        const double expected_object_x = protocol >= 773 ? 0.0 : 0.1;
        const double expected_object_y = protocol >= 773 ? 0.0 : -0.05;
        assert(fabs(decoded_object.velocity_x - expected_object_x) < 1.0e-12);
        assert(fabs(decoded_object.velocity_y - expected_object_y) < 1.0e-12);
        if (decoded_object.has_entity_uuid) {
            assert(decoded_object.entity_uuid.bytes[0] == 15U);
        }
        if (decoded_object.has_head_yaw) {
            assert(fabsf(decoded_object.head_yaw - 135.0F) < 1.0e-6F);
        }

        unsigned char particle_storage[96] = {0};
        McPacket particle;
        mc_packet_init(&particle, particle_storage,
            sizeof(particle_storage));
        build_clientbound_world_particles_body(&particle, protocol);
        assert(!particle.failed);
        McClientboundWorldParticles decoded_particle = {0};
        mc_reader_init_mode(&reader, particle.data, particle.length,
            MC_DECODE_STRICT, NULL);
        assert(mc_reader_clientbound_world_particles(
            &reader, protocol, &decoded_particle));
        assert(mc_reader_finish(&reader));
        assert(decoded_particle.named_particle == (protocol <= 5));
        assert(decoded_particle.has_long_distance == (protocol > 5));
        assert(decoded_particle.has_always_show == (protocol >= 769));
        assert(decoded_particle.double_precision_position
            == (protocol >= 573));
        assert(decoded_particle.particle_after_common_fields
            == (protocol >= 766 && protocol < 777));
        assert(decoded_particle.has_axis_speed == (protocol >= 777));
        if (protocol >= 777) {
            assert(decoded_particle.speed_y == 2.0F);
            assert(decoded_particle.speed_z == 3.0F);
            assert(decoded_particle.randomization == 1);
        }
        assert(!decoded_particle.long_distance);
        assert(decoded_particle.always_show == (protocol >= 769));
        assert(fabs(decoded_particle.x - 12.5) < 1.0e-12);
        assert(fabs(decoded_particle.y - 64.0) < 1.0e-12);
        assert(fabs(decoded_particle.z + 3.25) < 1.0e-12);
        assert(decoded_particle.offset_x == 0.125F);
        assert(decoded_particle.offset_y == 0.25F);
        assert(decoded_particle.offset_z == 0.5F);
        assert(decoded_particle.speed == 1.0F);
        assert(decoded_particle.count == 0);
        assert(decoded_particle.particle_data.size == 0U);
        if (protocol <= 5) {
            assert(decoded_particle.particle_id == -1);
            assert(decoded_particle.particle_name.size == 4U);
            assert(memcmp(decoded_particle.particle_name.data,
                "note", 4U) == 0);
        } else {
            assert(decoded_particle.particle_id == 0);
            assert(decoded_particle.particle_name.size == 0U);
        }

        unsigned char remove_storage[32] = {0};
        McPacket remove;
        mc_packet_init(&remove, remove_storage, sizeof(remove_storage));
        const uint32_t expected_count = protocol == 755 ? 1U : 2U;
        if (protocol <= 5) {
            assert(mc_packet_u8(&remove, 2U));
            assert(mc_packet_i32(&remove, 11));
            assert(mc_packet_i32(&remove, 22));
        } else if (protocol == 755) {
            assert(mc_packet_varint(&remove, 11));
        } else {
            assert(mc_packet_varint(&remove, 2));
            assert(mc_packet_varint(&remove, 11));
            assert(mc_packet_varint(&remove, 22));
        }
        McClientboundRemoveEntities decoded_remove = {0};
        mc_reader_init_mode(&reader, remove.data, remove.length,
            MC_DECODE_STRICT, NULL);
        assert(mc_reader_clientbound_remove_entities(
            &reader, protocol, &decoded_remove));
        assert(mc_reader_finish(&reader));
        assert(decoded_remove.entity_count == expected_count);
        assert(decoded_remove.fixed_i32_ids == (protocol <= 5));
        McEntityIdIterator iterator;
        assert(mc_remove_entities_iterator(&decoded_remove, &iterator));
        int32_t entity_id = -1;
        assert(mc_entity_id_iterator_next(&iterator, &entity_id));
        assert(entity_id == 11);
        if (expected_count == 2U) {
            assert(mc_entity_id_iterator_next(&iterator, &entity_id));
            assert(entity_id == 22);
        }
        assert(!mc_entity_id_iterator_next(&iterator, &entity_id));

        unsigned char status_storage[5] = {0};
        McPacket status;
        mc_packet_init(&status, status_storage, sizeof(status_storage));
        assert(mc_packet_i32(&status, 42));
        assert(mc_packet_u8(&status, 3U));
        McClientboundEntityStatus decoded_status = {0};
        mc_reader_init_mode(&reader, status.data, status.length,
            MC_DECODE_STRICT, NULL);
        assert(mc_reader_clientbound_entity_status(
            &reader, protocol, &decoded_status));
        assert(mc_reader_finish(&reader));
        assert(decoded_status.entity_id == 42);
        assert(decoded_status.status == 3U);
    }

    unsigned char oversized_storage[96] = {0};
    McPacket oversized;
    mc_packet_init(&oversized, oversized_storage, sizeof(oversized_storage));
    assert(mc_packet_varint(&oversized, 1));
    assert(mc_packet_string(&oversized,
        "00112233-4455-6677-8899-aabbccddeeff"));
    assert(mc_packet_string(&oversized, "Perry"));
    assert(mc_packet_varint(&oversized,
        (int32_t)MC_MAX_PROFILE_PROPERTY_COUNT + 1));
    McReader reader;
    McClientboundEntitySpawn decoded_spawn = {0};
    mc_reader_init(&reader, oversized.data, oversized.length);
    assert(!mc_reader_clientbound_entity_spawn(&reader, 4, &decoded_spawn));
    assert(reader.failed);

    unsigned char negative_remove[] = {1U, 0xffU, 0xffU, 0xffU, 0xffU, 0x0fU};
    McClientboundRemoveEntities decoded_remove = {0};
    mc_reader_init(&reader, negative_remove, sizeof(negative_remove));
    assert(mc_reader_clientbound_remove_entities(&reader, 47,
        &decoded_remove));
    assert(mc_reader_finish(&reader));
    McEntityIdIterator virtual_ids;
    int32_t virtual_id = 0;
    assert(mc_remove_entities_iterator(&decoded_remove, &virtual_ids));
    assert(mc_entity_id_iterator_next(&virtual_ids, &virtual_id));
    assert(virtual_id == -1);
    assert(!mc_entity_id_iterator_next(&virtual_ids, &virtual_id));
    mc_reader_init(&reader, negative_remove + 1U, sizeof(negative_remove) - 1U);
    assert(!mc_reader_clientbound_remove_entities(&reader, 47, &decoded_remove));
    assert(reader.failed);
    assert(!mc_reader_clientbound_entity_spawn(NULL, 47, &decoded_spawn));
    McClientboundObjectSpawn decoded_object = {0};
    mc_reader_init(&reader, negative_remove, 1U);
    assert(!mc_reader_clientbound_object_spawn(
        &reader, 47, &decoded_object));
    assert(reader.failed);
    assert(!mc_reader_clientbound_object_spawn(NULL, 47, &decoded_object));
    mc_reader_init(&reader, NULL, 0U);
    assert(!mc_reader_clientbound_entity_spawn(&reader, 999,
        &decoded_spawn));
    mc_reader_init(&reader, NULL, 0U);
    assert(!mc_reader_clientbound_object_spawn(&reader, 999,
        &decoded_object));
    McClientboundWorldParticles decoded_particle = {0};
    mc_reader_init(&reader, negative_remove, 1U);
    assert(!mc_reader_clientbound_world_particles(
        &reader, 776, &decoded_particle));
    assert(reader.failed);
    assert(!mc_reader_clientbound_world_particles(
        NULL, 47, &decoded_particle));
    mc_reader_init(&reader, NULL, 0U);
    assert(!mc_reader_clientbound_world_particles(
        &reader, 999, &decoded_particle));
}

static void append_join_world_names(McPacket *packet)
{
    assert(mc_packet_varint(packet, 1));
    assert(mc_packet_string(packet, "minecraft:overworld"));
}

static void build_clientbound_join_game_body(McPacket *packet, int protocol)
{
    static const unsigned char empty_named_compound[] = {
        UINT8_C(0x0a), 0U, 0U, 0U
    };
    const McBytes empty_nbt = {
        empty_named_compound, sizeof(empty_named_compound)
    };
    assert(mc_packet_i32(packet, 42));
    if (protocol < 735) {
        assert(mc_packet_u8(packet, protocol <= 5 ? 9U : 1U));
        if (protocol <= 47 || protocol == 107) {
            assert(mc_packet_i8(packet, -1));
        } else {
            assert(mc_packet_i32(packet, -1));
        }
        if (protocol <= 404) assert(mc_packet_u8(packet, 2U));
        if (protocol >= 573) assert(mc_packet_i64(packet, INT64_C(123456789)));
        assert(mc_packet_u8(packet, 1U));
        assert(mc_packet_string(packet, "flat"));
        if (protocol >= 477) assert(mc_packet_varint(packet, 2));
        if (protocol >= 47) assert(mc_packet_bool(packet, false));
        if (protocol >= 573) assert(mc_packet_bool(packet, true));
        return;
    }
    if (protocol >= 764) {
        assert(mc_packet_bool(packet, true));
        append_join_world_names(packet);
        assert(mc_packet_varint(packet, 1));
        assert(mc_packet_varint(packet, 2));
        assert(mc_packet_varint(packet, 2));
        assert(mc_packet_bool(packet, false));
        assert(mc_packet_bool(packet, true));
        assert(mc_packet_bool(packet, false));
        if (protocol >= 766) {
            assert(mc_packet_varint(packet, 0));
        } else {
            assert(mc_packet_string(packet, "minecraft:overworld"));
        }
        assert(mc_packet_string(packet, "minecraft:overworld"));
        assert(mc_packet_i64(packet, INT64_C(123456789)));
        assert(mc_packet_u8(packet, 1U)); /* 777: VarInt 1, the same byte. */
        if (protocol >= 777) {
            assert(mc_packet_varint(packet, 0)); /* OptVarInt: no previous mode. */
        } else {
            assert(mc_packet_i8(packet, -1));
        }
        assert(mc_packet_bool(packet, false));
        assert(mc_packet_bool(packet, true));
        assert(mc_packet_bool(packet, false));
        assert(mc_packet_varint(packet, 7));
        if (protocol >= 768) assert(mc_packet_varint(packet, -63));
        if (protocol >= 776) assert(mc_packet_bool(packet, true));
        if (protocol >= 766) assert(mc_packet_bool(packet, false));
        return;
    }
    if (protocol >= 751) {
        assert(mc_packet_bool(packet, true));
        assert(mc_packet_u8(packet, 1U));
    } else {
        assert(mc_packet_u8(packet, 9U));
    }
    assert(mc_packet_i8(packet, -1));
    append_join_world_names(packet);
    assert(mc_packet_nbt(packet, true, &empty_nbt));
    if (protocol <= 736 || protocol >= 759) {
        assert(mc_packet_string(packet, "minecraft:overworld"));
    } else {
        assert(mc_packet_nbt(packet, true, &empty_nbt));
    }
    assert(mc_packet_string(packet, "minecraft:overworld"));
    assert(mc_packet_i64(packet, INT64_C(123456789)));
    if (protocol <= 736) {
        assert(mc_packet_u8(packet, 1U));
    } else {
        assert(mc_packet_varint(packet, 1));
    }
    assert(mc_packet_varint(packet, 2));
    if (protocol >= 757) assert(mc_packet_varint(packet, 2));
    assert(mc_packet_bool(packet, false));
    assert(mc_packet_bool(packet, true));
    assert(mc_packet_bool(packet, false));
    assert(mc_packet_bool(packet, true));
    if (protocol >= 759) assert(mc_packet_bool(packet, false));
    if (protocol == 763) assert(mc_packet_varint(packet, 7));
}

static void clientbound_join_games_are_versioned(void)
{
    size_t protocol_count = 0U;
    const int *protocols = mc_supported_protocols(&protocol_count);
    assert(protocols != NULL && protocol_count != 0U);
    for (size_t index = 0U; index < protocol_count; ++index) {
        const int protocol = protocols[index];
        unsigned char storage[512] = {0};
        McPacket packet;
        mc_packet_init(&packet, storage, sizeof(storage));
        build_clientbound_join_game_body(&packet, protocol);
        assert(!packet.failed);

        McReader reader;
        McJoinGamePacket decoded = {0};
        mc_reader_init_mode(&reader, packet.data, packet.length,
            MC_DECODE_STRICT, NULL);
        assert(mc_reader_clientbound_join_game(&reader, protocol, &decoded));
        assert(mc_reader_remaining(&reader) == 0U);
        assert(decoded.entity_id == 42);
        assert(decoded.game_mode == 1U);
        assert(decoded.hardcore == (protocol <= 5 || protocol >= 735));
        assert(decoded.maximum_players == 1);
        if (protocol < 735) {
            assert(decoded.has_dimension_id && decoded.dimension_id == -1);
            assert(decoded.has_level_type);
            assert(decoded.has_registry_codec == false);
            assert(decoded.has_previous_game_mode == false);
            assert(decoded.has_hashed_seed == (protocol >= 573));
            assert(decoded.has_view_distance == (protocol >= 477));
        } else {
            assert(decoded.world_count == 1U);
            assert(decoded.has_world_name && decoded.has_hashed_seed);
            assert(decoded.has_previous_game_mode);
            assert(decoded.previous_game_mode == -1);
            assert(decoded.has_view_distance);
            assert(decoded.view_distance == 2);
            assert(decoded.has_simulation_distance == (protocol >= 757));
            assert(decoded.has_registry_codec == (protocol <= 763));
            assert(decoded.has_dimension_id == (protocol >= 766));
            assert(decoded.has_portal_cooldown == (protocol >= 763));
            assert(decoded.has_sea_level == (protocol >= 768));
            assert(decoded.has_online_mode == (protocol >= 776));
            if (decoded.has_online_mode) assert(decoded.online_mode);
            if (decoded.has_sea_level) assert(decoded.sea_level == -63);
        }

        const int32_t packet_id = mc_packet_id(protocol, MC_STATE_PLAY,
            MC_PACKET_CLIENTBOUND, "login");
        assert(packet_id >= 0);
        McJoinGamePacket dispatched = {0};
        McPacketFamily family = MC_FAMILY_UNKNOWN;
        McError error;
        assert(mc_decode_packet(protocol, MC_STATE_PLAY,
            MC_PACKET_CLIENTBOUND, packet_id, packet.data, packet.length,
            MC_DECODE_STRICT, &dispatched, sizeof(dispatched), &family,
            &error) == 0);
        assert(error.code == MC_ERROR_NONE);
        assert(family == MC_FAMILY_JOIN_GAME);
        assert(dispatched.entity_id == decoded.entity_id);
        assert(dispatched.game_mode == decoded.game_mode);
    }

    /* 26.3 reads the modes as a VarInt and an optional VarInt (0 = none,
     * else mode + 1) and maps out-of-range ids to SURVIVAL like GameType. */
    static const struct {
        int32_t current, prior;
        uint8_t expected_current;
        int8_t expected_prior;
    } modes[] = {
        {3, -1, 3U, 0}, /* A proxy can send the old sentinel as a VarInt. */
        {INT32_MIN, INT32_MIN, 0U, 0},
        {INT32_MAX, INT32_MAX, 0U, 0},
        {4, 5, 0U, 0},
        {2, 4, 2U, 3},
        {0, 0, 0U, -1},
    };
    for (size_t i = 0U; i < sizeof(modes) / sizeof(modes[0]); ++i) {
        unsigned char storage[512] = {0};
        McPacket packet;
        mc_packet_init(&packet, storage, sizeof(storage));
        assert(mc_packet_i32(&packet, 42));
        assert(mc_packet_bool(&packet, true));
        append_join_world_names(&packet);
        assert(mc_packet_varint(&packet, 1));
        assert(mc_packet_varint(&packet, 2));
        assert(mc_packet_varint(&packet, 2));
        assert(mc_packet_bool(&packet, false));
        assert(mc_packet_bool(&packet, true));
        assert(mc_packet_bool(&packet, false));
        assert(mc_packet_varint(&packet, 0));
        assert(mc_packet_string(&packet, "minecraft:overworld"));
        assert(mc_packet_i64(&packet, INT64_C(123456789)));
        assert(mc_packet_varint(&packet, modes[i].current));
        assert(mc_packet_varint(&packet, modes[i].prior));
        assert(mc_packet_bool(&packet, false));
        assert(mc_packet_bool(&packet, true));
        assert(mc_packet_bool(&packet, false));
        assert(mc_packet_varint(&packet, 7));
        assert(mc_packet_varint(&packet, -63));
        assert(mc_packet_bool(&packet, true));
        assert(mc_packet_bool(&packet, false));
        assert(!packet.failed);
        McReader reader;
        McJoinGamePacket decoded = {0};
        mc_reader_init(&reader, packet.data, packet.length);
        assert(mc_reader_clientbound_join_game(&reader, 777, &decoded));
        assert(mc_reader_remaining(&reader) == 0U);
        assert(decoded.game_mode == modes[i].expected_current);
        assert(decoded.previous_game_mode == modes[i].expected_prior);
        assert(decoded.enforces_secure_chat == false);
        assert(decoded.online_mode == true);
    }

    unsigned char truncated[] = {0U, 0U, 0U};
    McReader reader;
    McJoinGamePacket decoded = {0};
    mc_reader_init(&reader, truncated, sizeof(truncated));
    assert(!mc_reader_clientbound_join_game(&reader, 776, &decoded));
    assert(reader.failed);
    mc_reader_init(&reader, truncated, sizeof(truncated));
    assert(!mc_reader_clientbound_join_game(&reader, 999, &decoded));
    assert(!mc_reader_clientbound_join_game(NULL, 776, &decoded));
}

static int32_t equipment_wire_slot(int protocol, McEquipmentSlot slot)
{
    if (protocol > 47) return (int32_t)slot;
    switch (slot) {
    case MC_EQUIPMENT_MAIN_HAND: return 0;
    case MC_EQUIPMENT_FEET: return 1;
    case MC_EQUIPMENT_LEGS: return 2;
    case MC_EQUIPMENT_CHEST: return 3;
    case MC_EQUIPMENT_HEAD: return 4;
    default: return -1;
    }
}

static void append_equipment_entry(McPacket *packet, int protocol,
    McEquipmentSlot slot, bool more, int32_t item_id, int32_t count)
{
    const int32_t wire_slot = equipment_wire_slot(protocol, slot);
    assert(wire_slot >= 0);
    if (protocol <= 47) {
        assert(!more);
        assert(mc_packet_u16(packet, (uint16_t)wire_slot));
    } else if (protocol < 735) {
        assert(!more);
        assert(mc_packet_varint(packet, wire_slot));
    } else {
        assert(mc_packet_u8(packet, (uint8_t)wire_slot
            | (more ? UINT8_C(0x80) : UINT8_C(0))));
    }
    assert(mc_packet_plain_item(packet, protocol, item_id, count));
}

static void entity_equipment_bodies_are_versioned(void)
{
    size_t protocol_count = 0U;
    const int *protocols = mc_supported_protocols(&protocol_count);
    assert(protocols != NULL && protocol_count == 52U);
    for (size_t index = 0U; index < protocol_count; ++index) {
        const int protocol = protocols[index];
        assert(mc_entity_equipment_slot_supported(
            protocol, MC_EQUIPMENT_MAIN_HAND));
        assert(mc_entity_equipment_slot_supported(
            protocol, MC_EQUIPMENT_OFF_HAND) == (protocol >= 107));
        assert(mc_entity_equipment_slot_supported(
            protocol, MC_EQUIPMENT_BODY) == (protocol >= 766));
        assert(mc_entity_equipment_slot_supported(
            protocol, MC_EQUIPMENT_SADDLE) == (protocol >= 770));

        unsigned char storage[128] = {0};
        McPacket packet;
        mc_packet_init(&packet, storage, sizeof(storage));
        if (protocol <= 5) {
            assert(mc_packet_i32(&packet, 123));
        } else {
            assert(mc_packet_varint(&packet, 123));
        }
        const McEquipmentSlot first_slot = protocol <= 47
            ? MC_EQUIPMENT_FEET : MC_EQUIPMENT_MAIN_HAND;
        append_equipment_entry(&packet, protocol, first_slot,
            protocol >= 735, 3, 7);
        if (protocol >= 735) {
            append_equipment_entry(&packet, protocol,
                MC_EQUIPMENT_OFF_HAND, false, 0, 0);
        }

        McReader reader;
        McEntityEquipment decoded = {0};
        mc_reader_init(&reader, packet.data, packet.length);
        assert(mc_reader_entity_equipment(&reader, protocol, &decoded));
        assert(mc_reader_remaining(&reader) == 0U);
        assert(decoded.entity_id == 123);
        assert(decoded.entry_count == (protocol >= 735 ? 2U : 1U));
        assert(decoded.entries[0].slot == first_slot);
        assert(decoded.entries[0].item_id == 3);
        assert(decoded.entries[0].count == 7);
        if (protocol >= 735) {
            assert(decoded.entries[1].slot == MC_EQUIPMENT_OFF_HAND);
            assert(decoded.entries[1].item_id == 0);
            assert(decoded.entries[1].count == 0);
        }
    }

    static const struct {
        int protocol;
        McEquipmentSlot slot;
    } new_slot_boundaries[] = {
        {766, MC_EQUIPMENT_BODY},
        {770, MC_EQUIPMENT_SADDLE},
    };
    for (size_t index = 0U;
            index < sizeof(new_slot_boundaries) / sizeof(new_slot_boundaries[0]);
            ++index) {
        unsigned char storage[32] = {0};
        McPacket packet;
        mc_packet_init(&packet, storage, sizeof(storage));
        assert(mc_packet_varint(&packet, 9));
        append_equipment_entry(&packet, new_slot_boundaries[index].protocol,
            new_slot_boundaries[index].slot, false, 3, 1);
        McReader reader;
        McEntityEquipment decoded = {0};
        mc_reader_init(&reader, packet.data, packet.length);
        assert(mc_reader_entity_equipment(&reader,
            new_slot_boundaries[index].protocol, &decoded));
        assert(mc_reader_remaining(&reader) == 0U);
        assert(decoded.entry_count == 1U);
        assert(decoded.entries[0].slot == new_slot_boundaries[index].slot);
    }

    unsigned char duplicate_storage[32] = {0};
    McPacket duplicate;
    mc_packet_init(&duplicate, duplicate_storage, sizeof(duplicate_storage));
    assert(mc_packet_varint(&duplicate, 4));
    append_equipment_entry(&duplicate, 776,
        MC_EQUIPMENT_MAIN_HAND, true, 3, 1);
    append_equipment_entry(&duplicate, 776,
        MC_EQUIPMENT_MAIN_HAND, false, 3, 1);
    McReader reader;
    McEntityEquipment decoded = {0};
    mc_reader_init(&reader, duplicate.data, duplicate.length);
    assert(!mc_reader_entity_equipment(&reader, 776, &decoded));
    assert(reader.failed);

    static const unsigned char truncated[] = {1U, 0x80U};
    mc_reader_init(&reader, truncated, sizeof(truncated));
    assert(!mc_reader_entity_equipment(&reader, 776, &decoded));
    assert(reader.failed);
    mc_reader_init(&reader, truncated, sizeof(truncated));
    assert(!mc_reader_entity_equipment(&reader, 999, &decoded));
    assert(reader.failed);
    assert(!mc_reader_entity_equipment(NULL, 776, &decoded));
}

static uint8_t expected_hand_use_metadata_index(int protocol)
{
    if (protocol < 107) return 0U;
    if (protocol <= 110) return 5U;
    if (protocol <= 404) return 6U;
    if (protocol <= 754) return 7U;
    return 8U;
}

static void entity_hand_use_metadata_is_versioned(void)
{
    size_t protocol_count = 0U;
    const int *protocols = mc_supported_protocols(&protocol_count);
    assert(protocols != NULL && protocol_count == 52U);
    for (size_t index = 0U; index < protocol_count; ++index) {
        const int protocol = protocols[index];
        unsigned char storage[32] = {0};
        McPacket packet;
        mc_packet_init(&packet, storage, sizeof(storage));
        assert(protocol <= 5
            ? mc_packet_i32(&packet, 123)
            : mc_packet_varint(&packet, 123));
        const uint8_t metadata_index = expected_hand_use_metadata_index(protocol);
        if (protocol <= 47) {
            assert(mc_packet_u8(&packet, metadata_index));
        } else {
            assert(mc_packet_u8(&packet, metadata_index));
            assert(protocol <= 340
                ? mc_packet_u8(&packet, 0U)
                : mc_packet_varint(&packet, 0));
        }
        assert(mc_packet_u8(&packet, protocol < 107 ? 0x12U : 0x03U));
        assert(mc_packet_u8(&packet, protocol <= 47 ? 0x7fU : 0xffU));

        McReader reader;
        McEntityHandUseMetadata decoded = {0};
        mc_reader_init(&reader, packet.data, packet.length);
        assert(mc_reader_entity_hand_use_metadata(&reader, protocol, &decoded));
        assert(mc_reader_remaining(&reader) == 0U);
        assert(decoded.entity_id == 123);
        assert(decoded.metadata_index == metadata_index);
        assert(decoded.raw_flags == (protocol < 107 ? 0x12U : 0x03U));
        assert(decoded.active);
        assert(decoded.off_hand == (protocol >= 107));
        assert(decoded.uses_living_flags == (protocol >= 107));
    }

    static const unsigned char wrong_index[] = {1U, 7U, 0U, 1U, 0xffU};
    McReader reader;
    McEntityHandUseMetadata decoded = {0};
    mc_reader_init(&reader, wrong_index, sizeof(wrong_index));
    assert(!mc_reader_entity_hand_use_metadata(&reader, 776, &decoded));
    assert(reader.failed);
    static const unsigned char wrong_terminator[] = {1U, 8U, 0U, 1U, 0U};
    mc_reader_init(&reader, wrong_terminator, sizeof(wrong_terminator));
    assert(!mc_reader_entity_hand_use_metadata(&reader, 776, &decoded));
    assert(reader.failed);
    mc_reader_init(&reader, wrong_index, sizeof(wrong_index));
    assert(!mc_reader_entity_hand_use_metadata(&reader, 999, &decoded));
    assert(reader.failed);
    assert(!mc_reader_entity_hand_use_metadata(NULL, 776, &decoded));
}

static void movement_and_hotbar_bodies_match_node(void)
{
    /* Bodies excluding ID. The 1.7 position pair follows the canonical
     * PacketPlayInPosition source (feet Y, then stance Y); minecraft-data's
     * inherited field labels are reversed and must not dictate wire order. */
    static const unsigned char position_1_7[] = {
        0xc0U,0x21U,0x00U,0x00U,0x00U,0x00U,0x00U,0x00U,
        0x40U,0x50U,0x00U,0x00U,0x00U,0x00U,0x00U,0x00U,
        0x40U,0x50U,0x67U,0xaeU,0x14U,0x7aU,0xe1U,0x48U,
        0x40U,0x23U,0x00U,0x00U,0x00U,0x00U,0x00U,0x00U,
        0x42U,0xb4U,0x00U,0x00U,0x41U,0xa0U,0x00U,0x00U,0x01U,
    };
    static const unsigned char position_1_8[] = {
        0xc0U,0x21U,0x00U,0x00U,0x00U,0x00U,0x00U,0x00U,
        0x40U,0x50U,0x00U,0x00U,0x00U,0x00U,0x00U,0x00U,
        0x40U,0x23U,0x00U,0x00U,0x00U,0x00U,0x00U,0x00U,
        0x42U,0xb4U,0x00U,0x00U,0x41U,0xa0U,0x00U,0x00U,0x01U,
    };
    static const unsigned char position_26_2[] = {
        0xc0U,0x21U,0x00U,0x00U,0x00U,0x00U,0x00U,0x00U,
        0xc0U,0x4eU,0x00U,0x00U,0x00U,0x00U,0x00U,0x00U,
        0x40U,0x23U,0x00U,0x00U,0x00U,0x00U,0x00U,0x00U,
        0x42U,0xb4U,0x00U,0x00U,0x41U,0xa0U,0x00U,0x00U,0x01U,
    };
    static const struct {
        int protocol;
        double y;
        const unsigned char *bytes;
        size_t size;
    } cases[] = {
        {4, 64.0, position_1_7, sizeof(position_1_7)},
        {47, 64.0, position_1_8, sizeof(position_1_8)},
        {776, -60.0, position_26_2, sizeof(position_26_2)},
    };
    unsigned char storage[64];
    McPacket packet;
    for (size_t index = 0U; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        const McPlayerPosition position = {
            -8.5, cases[index].y, 9.5, 90.0F, 20.0F, true
        };
        mc_packet_init(&packet, storage, sizeof(storage));
        assert(mc_packet_player_position(
            &packet, cases[index].protocol, &position));
        assert(packet.length == cases[index].size);
        assert(memcmp(packet.data, cases[index].bytes, packet.length) == 0);
    }

    const McPlayerPosition non_finite = {
        (double)NAN, 64.0, 9.5, 0.0F, 0.0F, true
    };
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_player_position(&packet, 47, &non_finite));
    assert(packet.failed);
    assert(!mc_packet_player_position(NULL, 47, &non_finite));

    static const unsigned char held_slot[] = {0x00U, 0x07U};
    for (size_t index = 0U; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        mc_packet_init(&packet, storage, sizeof(storage));
        assert(mc_packet_held_item_slot(&packet, cases[index].protocol, 7));
        assert(packet.length == sizeof(held_slot));
        assert(memcmp(packet.data, held_slot, packet.length) == 0);
    }
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_held_item_slot(&packet, 776, 9));
    assert(packet.failed);
    assert(!mc_packet_held_item_slot(NULL, 776, 0));
}

static void block_place_bodies_are_versioned(void)
{
    static const unsigned char body_5[] = {
        0xffU,0xffU,0xffU,0xf7U,0x3fU,0x00U,0x00U,0x00U,0x0bU,0x01U,
        0x00U,0x01U,0x40U,0x00U,0x00U,0xffU,0xffU,0x08U,0x10U,0x08U};
    static const unsigned char body_47[] = {
        0xffU,0xffU,0xfdU,0xc0U,0xfcU,0x00U,0x00U,0x0bU,0x01U,0x00U,
        0x01U,0x40U,0x00U,0x00U,0x00U,0x08U,0x10U,0x08U};
    static const unsigned char body_107[] = {
        0xffU,0xffU,0xfdU,0xc0U,0xfcU,0x00U,0x00U,0x0bU,0x01U,0x00U,
        0x08U,0x10U,0x08U};
    static const unsigned char body_315[] = {
        0xffU,0xffU,0xfdU,0xc0U,0xfcU,0x00U,0x00U,0x0bU,0x01U,0x00U,
        0x3fU,0x00U,0x00U,0x00U,0x3fU,0x80U,0x00U,0x00U,0x3fU,0x00U,
        0x00U,0x00U};
    static const unsigned char body_477[] = {
        0x00U,0xffU,0xffU,0xfdU,0xc0U,0x00U,0x00U,0xb0U,0x3fU,0x01U,
        0x3fU,0x00U,0x00U,0x00U,0x3fU,0x80U,0x00U,0x00U,0x3fU,0x00U,
        0x00U,0x00U,0x00U};
    static const unsigned char body_758[] = {
        0x00U,0xffU,0xffU,0xfdU,0xc0U,0x00U,0x00U,0xbfU,0xc3U,0x01U,
        0x3fU,0x00U,0x00U,0x00U,0x3fU,0x80U,0x00U,0x00U,0x3fU,0x00U,
        0x00U,0x00U,0x00U};
    static const unsigned char body_759[] = {
        0x00U,0xffU,0xffU,0xfdU,0xc0U,0x00U,0x00U,0xbfU,0xc3U,0x01U,
        0x3fU,0x00U,0x00U,0x00U,0x3fU,0x80U,0x00U,0x00U,0x3fU,0x00U,
        0x00U,0x00U,0x00U,0x01U};
    static const unsigned char body_768[] = {
        0x00U,0xffU,0xffU,0xfdU,0xc0U,0x00U,0x00U,0xbfU,0xc3U,0x01U,
        0x3fU,0x00U,0x00U,0x00U,0x3fU,0x80U,0x00U,0x00U,0x3fU,0x00U,
        0x00U,0x00U,0x00U,0x00U,0x01U};
    static const struct {
        int protocol;
        const unsigned char *bytes;
        size_t size;
    } cases[] = {
        {5, body_5, sizeof(body_5)},
        {47, body_47, sizeof(body_47)},
        {107, body_107, sizeof(body_107)},
        {315, body_315, sizeof(body_315)},
        {477, body_477, sizeof(body_477)},
        {758, body_758, sizeof(body_758)},
        {759, body_759, sizeof(body_759)},
        {768, body_768, sizeof(body_768)},
        {775, body_768, sizeof(body_768)},
        {776, body_768, sizeof(body_768)},
    };
    unsigned char storage[32];
    McPacket packet;
    for (size_t index = 0U; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        const int protocol = cases[index].protocol;
        const McBlockPlace place = {
            .location = {-9, protocol <= 756 ? 63 : -61, 11},
            .direction = 1,
            .hand = 0,
            .held_item_id = 1,
            .held_item_count = 64,
            .cursor_x = 0.5F,
            .cursor_y = 1.0F,
            .cursor_z = 0.5F,
            .inside_block = false,
            .world_border_hit = false,
            .sequence = 1,
        };
        mc_packet_init(&packet, storage, sizeof(storage));
        assert(mc_packet_block_place(&packet, protocol, &place));
        assert(packet.length == cases[index].size);
        assert(memcmp(packet.data, cases[index].bytes, packet.length) == 0);
    }

    static const unsigned char reported_nbt[] = {
        0x0aU,0x00U,0x00U,
        0x0aU,0x00U,0x07U,'d','i','s','p','l','a','y',
        0x08U,0x00U,0x04U,'N','a','m','e',
        0x00U,0x0dU,'r','e','p','o','r','t','e','d','-','o','n','l','y',
        0x00U,0x00U,
    };
    const McBlockPlace tagged = {
        .location = {-9, 64, 11},
        .direction = 1,
        .held_item_id = 276,
        .held_item_count = 1,
        .held_item_damage = 7,
        .held_item_nbt = {reported_nbt, sizeof(reported_nbt)},
        .cursor_x = 0.5F,
        .cursor_y = 0.5F,
        .cursor_z = 0.5F,
    };
    unsigned char insufficient[32];
    mc_packet_init(&packet, insufficient, sizeof(insufficient));
    assert(!mc_packet_block_place(&packet, 5, &tagged));
    assert(packet.failed);
    unsigned char tagged_storage[256];
    mc_packet_init(&packet, tagged_storage, sizeof(tagged_storage));
    assert(mc_packet_block_place(&packet, 47, &tagged));
    assert(packet.length == 9U + 5U + sizeof(reported_nbt) + 3U);
    static const unsigned char tagged_header[] = {
        0x01U,0x14U,0x01U,0x00U,0x07U,
    };
    assert(memcmp(packet.data + 9U,
        tagged_header, sizeof(tagged_header)) == 0);
    assert(memcmp(packet.data + 14U,
        reported_nbt, sizeof(reported_nbt)) == 0);

    mc_packet_init(&packet, tagged_storage, sizeof(tagged_storage));
    assert(mc_packet_block_place(&packet, 5, &tagged));
    assert(memcmp(packet.data + 10U,
        tagged_header, sizeof(tagged_header)) == 0);
    const size_t gzip_size = ((size_t)packet.data[15U] << 8U)
        | (size_t)packet.data[16U];
    assert(gzip_size > 0U && 17U + gzip_size + 3U == packet.length);
    unsigned char inflated[sizeof(reported_nbt)];
    z_stream stream;
    memset(&stream, 0, sizeof(stream));
    stream.next_in = packet.data + 17U;
    stream.avail_in = (uInt)gzip_size;
    stream.next_out = inflated;
    stream.avail_out = (uInt)sizeof(inflated);
    assert(inflateInit2(&stream, 15 + 16) == Z_OK);
    assert(inflate(&stream, Z_FINISH) == Z_STREAM_END);
    assert(inflateEnd(&stream) == Z_OK);
    assert(stream.total_out == (uLong)sizeof(reported_nbt));
    assert(memcmp(inflated, reported_nbt, sizeof(reported_nbt)) == 0);

    McBlockPlace malformed_tag = tagged;
    malformed_tag.held_item_nbt.size = sizeof(reported_nbt) - 1U;
    mc_packet_init(&packet, tagged_storage, sizeof(tagged_storage));
    assert(!mc_packet_block_place(&packet, 47, &malformed_tag));
    assert(packet.failed);

    McBlockPlace invalid = {
        .location = {0, 0, 0}, .direction = 6, .cursor_x = 0.5F,
        .cursor_y = 1.0F, .cursor_z = 0.5F,
    };
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_block_place(&packet, 776, &invalid));
    assert(packet.failed);
    invalid.direction = 1;
    invalid.cursor_x = 0.3F;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_block_place(&packet, 47, &invalid));
    assert(packet.failed);
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_block_place(&packet, 6, &invalid));
    assert(packet.failed);
    assert(!mc_packet_block_place(NULL, 776, &invalid));
}

static void use_item_bodies_match_node(void)
{
    static const unsigned char body_1_7[] = {
        0xffU,0xffU,0xffU,0xffU,0xffU,0xffU,0xffU,0xffU,
        0xffU,0xffU,0xffU,0xffU,0x00U,0x00U,0x00U,
    };
    static const unsigned char body_1_8[] = {
        0xffU,0xffU,0xffU,0xffU,0xffU,0xffU,0xffU,0xffU,
        0xffU,0xffU,0xffU,0x00U,0x00U,0x00U,
    };
    static const unsigned char body_1_9[] = {0x00U};
    static const unsigned char body_1_19[] = {0x00U,0xacU,0x02U};
    static const unsigned char body_1_21_1[] = {
        0x00U,0xacU,0x02U,0x42U,0xb4U,0x00U,0x00U,
        0x41U,0xa0U,0x00U,0x00U,
    };
    static const struct {
        int protocol;
        const unsigned char *bytes;
        size_t size;
    } cases[] = {
        {4, body_1_7, sizeof(body_1_7)},
        {47, body_1_8, sizeof(body_1_8)},
        {107, body_1_9, sizeof(body_1_9)},
        {759, body_1_19, sizeof(body_1_19)},
        {767, body_1_21_1, sizeof(body_1_21_1)},
        {776, body_1_21_1, sizeof(body_1_21_1)},
    };
    McUseItem use = {
        .hand = 0,
        .held_item_id = 0,
        .held_item_count = 0,
        .held_item_damage = 0,
        .sequence = 300,
        .yaw = 90.0F,
        .pitch = 20.0F,
    };
    unsigned char storage[64];
    McPacket packet;
    for (size_t index = 0U; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        mc_packet_init(&packet, storage, sizeof(storage));
        assert(mc_packet_use_item(&packet, cases[index].protocol, &use));
        assert(packet.length == cases[index].size);
        assert(memcmp(packet.data, cases[index].bytes, packet.length) == 0);
    }
    use.hand = 2;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_use_item(&packet, 776, &use));
    assert(packet.failed);
    use.hand = 0;
    use.sequence = -1;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_use_item(&packet, 759, &use));
    use.sequence = 0;
    use.yaw = NAN;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_use_item(&packet, 767, &use));
    assert(!mc_packet_use_item(NULL, 776, &use));
}

static void untrusted_component_items_match_node(void)
{
    static const unsigned char enchantment_data[] = {0x01U, 0x21U, 0x05U};
    const McItemComponentPatch enchantment = {
        .type_id = 13,
        .data = {enchantment_data, sizeof(enchantment_data)},
    };
    static const unsigned char expected[] = {
        0x01U,0xa9U,0x07U,0x01U,0x00U,0x0dU,0x03U,0x01U,0x21U,0x05U,
    };
    unsigned char storage[32];
    McPacket packet;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_untrusted_component_item(
        &packet, 776, 937, 1, &enchantment, 1U, NULL, 0U));
    assert(packet.length == sizeof(expected));
    assert(memcmp(packet.data, expected, sizeof(expected)) == 0);

    static const int32_t removed[] = {42};
    static const unsigned char removed_expected[] = {
        0x01U,0xddU,0x09U,0x00U,0x01U,0x2aU,
    };
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_untrusted_component_item(
        &packet, 776, 1245, 1, NULL, 0U, removed, 1U));
    assert(packet.length == sizeof(removed_expected));
    assert(memcmp(packet.data, removed_expected, sizeof(removed_expected)) == 0);

    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_untrusted_component_item(
        &packet, 776, 0, 0, NULL, 0U, NULL, 0U));
    assert(packet.length == 1U && packet.data[0] == 0U);
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_untrusted_component_item(
        &packet, 765, 937, 1, &enchantment, 1U, NULL, 0U));
    assert(packet.failed);
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_untrusted_component_item(
        &packet, 769, 937, 1, &enchantment, 1U, NULL, 0U));
    assert(packet.failed);
    const McItemComponentPatch invalid = {.type_id = -1, .data = {NULL, 0U}};
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_untrusted_component_item(
        &packet, 776, 937, 1, &invalid, 1U, NULL, 0U));
    assert(packet.failed);
    assert(!mc_packet_untrusted_component_item(
        NULL, 776, 937, 1, &enchantment, 1U, NULL, 0U));
}

static void expect_component(McItemComponentIterator *iterator, int32_t type_id,
    const unsigned char *data, size_t size, bool removed)
{
    McItemComponentView value = {0};
    assert(mc_item_component_iterator_next(iterator, &value));
    assert(value.type_id == type_id && value.removed == removed);
    assert(value.data.size == size);
    if (removed) assert(value.data.data == NULL);
    else if (size != 0U) assert(value.data.data == iterator->reader.data + iterator->reader.offset - size);
    if (size != 0U) assert(memcmp(value.data.data, data, size) == 0);
}

/* ATTRIBUTE_MODIFIERS since 1.21.6 (771). The vanilla codec is
 * ItemAttributeModifiers.STREAM_CODEC = list(Entry.STREAM_CODEC) with
 * Entry = attribute holder id (VarInt), modifier id (String), amount (f64),
 * operation (VarInt), slot group (VarInt), display (VarInt type, then the text
 * component NBT only for OVERRIDE = 2; DEFAULT = 0 and HIDDEN = 1 are units).
 * minecraft-data 1.21.11 writes the display once after the list, and a ProtoDef
 * switch without a default must read nothing for the unlisted types; both
 * errors made a real 1.21.11 server's sword unreadable. The bytes below are
 * written by hand from that codec, independent of the library encoder. */
static void attribute_modifier_display_is_per_entry(void)
{
    static const unsigned char entries[] = {
        3U,
        /* attack_damage, "a:b", +4.0, add, mainhand, DEFAULT */
        1U, 3U, 'a', ':', 'b', 0x40U, 0x10U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 1U, 0U,
        /* attack_speed, "a:c", -2.4, add, mainhand, HIDDEN */
        4U, 3U, 'a', ':', 'c', 0xc0U, 0x03U, 0x33U, 0x33U, 0x33U, 0x33U, 0x33U,
        0x33U, 0U, 1U, 1U,
        /* armor, "a:d", +2.0, multiply_total, chest, OVERRIDE "hi" (NBT string) */
        0U, 3U, 'a', ':', 'd', 0x40U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 2U, 6U, 2U,
        0x08U, 0U, 2U, 'h', 'i',
    };
    for (int protocol = 771; protocol <= 777; ++protocol) {
        /* 1.21.11 inserted use_effects, minimum_attack_charge and damage_type
         * before it: ID 13 up to 1.21.9, 16 from 1.21.11. */
        const unsigned char type = protocol <= 773 ? 13U : 16U;
        unsigned char wire[8U + sizeof(entries) + 1U];
        const unsigned char header[] = {1U, 0x99U, 0x07U, 1U, 0U, type};
        memcpy(wire, header, sizeof(header));
        memcpy(wire + sizeof(header), entries, sizeof(entries));
        const size_t size = sizeof(header) + sizeof(entries);
        McReader reader;
        McItemStackView item;
        mc_reader_init(&reader, wire, size);
        assert(mc_reader_item_stack(&reader, protocol, MC_ITEM_WIRE_FULL, &item));
        assert(mc_reader_finish(&reader));
        McItemComponentIterator iterator;
        assert(mc_item_components_iterator(&item, protocol, &iterator));
        expect_component(&iterator, type, entries, sizeof(entries), false);
        assert(!iterator.reader.failed && mc_reader_finish(&iterator.reader));

        /* An empty list is the whole value: no trailing display follows it. */
        const unsigned char empty[] = {1U, 0x99U, 0x07U, 1U, 0U, type, 0U};
        mc_reader_init(&reader, empty, sizeof(empty));
        assert(mc_reader_item_stack(&reader, protocol, MC_ITEM_WIRE_FULL, &item));
        assert(mc_reader_finish(&reader));

        /* Every display type outside DEFAULT/HIDDEN/OVERRIDE is still refused,
         * and so is an OVERRIDE whose text component is missing. */
        wire[sizeof(header) + 16U] = 3U;
        mc_reader_init(&reader, wire, size);
        assert(!mc_reader_item_stack(&reader, protocol, MC_ITEM_WIRE_FULL, &item));
        wire[sizeof(header) + 16U] = 0U;
        mc_reader_init(&reader, wire, size - 5U);
        assert(!mc_reader_item_stack(&reader, protocol, MC_ITEM_WIRE_FULL, &item));
    }
}

static void item_components_are_bounded_borrowed_views(void)
{
    /* Independent wire bytes: damage=1500, max_damage=1561, empty network
     * compound custom_data, removed max_stack_size. No library encoder. */
    static const unsigned char full[] = {
        1U, 1U, 3U, 1U, 3U, 0xdcU, 0x0bU, 2U, 0x99U, 0x0cU,
        0U, 0x0aU, 0U, 1U,
    };
    static const unsigned char untrusted[] = {
        1U, 1U, 3U, 1U, 3U, 2U, 0xdcU, 0x0bU, 2U, 2U, 0x99U, 0x0cU,
        0U, 2U, 0x0aU, 0U, 1U,
    };
    static const unsigned char damage[] = {0xdcU, 0x0bU};
    static const unsigned char maximum[] = {0x99U, 0x0cU};
    static const unsigned char nbt[] = {0x0aU, 0U};
    const McItemComponentView sentinel = {
        .type_id = 900, .data = {NULL, 17U}, .removed = true,
    };
    size_t profiles = 0U;
    for (int protocol = 766; protocol <= 777; ++protocol) {
        assert(mc_protocol_supported(protocol));
        ++profiles;
        for (int kind = 0; kind < 2; ++kind) {
            if (kind == 1 && protocol < 770) continue;
            const unsigned char *bytes = kind == 0 ? full : untrusted;
            const size_t size = kind == 0 ? sizeof(full) : sizeof(untrusted);
            McReader reader;
            McItemStackView item;
            mc_reader_init(&reader, bytes, size);
            assert(mc_reader_item_stack(&reader, protocol,
                kind == 0 ? MC_ITEM_WIRE_FULL : MC_ITEM_WIRE_UNTRUSTED, &item));
            assert(mc_reader_finish(&reader));
            McItemComponentIterator iterator;
            assert(mc_item_components_iterator(&item, protocol, &iterator));
            assert(iterator.remaining_added == 3U && iterator.remaining_removed == 1U);
            expect_component(&iterator, 3, damage, sizeof(damage), false);
            expect_component(&iterator, 2, maximum, sizeof(maximum), false);
            expect_component(&iterator, 0, nbt, sizeof(nbt), false);
            expect_component(&iterator, 1, NULL, 0U, true);
            McItemComponentView untouched = sentinel;
            assert(!mc_item_component_iterator_next(&iterator, &untouched));
            assert(untouched.type_id == sentinel.type_id
                && untouched.data.data == NULL && untouched.data.size == 17U
                && untouched.removed);
            assert(!iterator.reader.failed && mc_reader_finish(&iterator.reader));

            /* The view cannot outlive or manufacture extra component bytes.
             * Every bounded truncation fails without publishing a partial value. */
            for (size_t length = 0U; length < item.components.size; ++length) {
                McItemStackView short_item = item;
                short_item.components.size = length;
                assert(mc_item_components_iterator(&short_item, protocol, &iterator));
                for (unsigned int entry = 0U; entry < 4U; ++entry) {
                    untouched = sentinel;
                    if (!mc_item_component_iterator_next(&iterator, &untouched)) break;
                }
                assert(iterator.reader.failed);
                assert(untouched.type_id == 900 && untouched.data.size == 17U
                    && untouched.data.data == NULL && untouched.removed);
            }
            /* Fewer declared entries must not publish the last value with
             * a trailing patch entry still inside the borrowed envelope. */
            McItemStackView trailing = item;
            trailing.removed_component_count = 0U;
            assert(mc_item_components_iterator(&trailing, protocol, &iterator));
            expect_component(&iterator, 3, damage, sizeof(damage), false);
            expect_component(&iterator, 2, maximum, sizeof(maximum), false);
            untouched = sentinel;
            assert(!mc_item_component_iterator_next(&iterator, &untouched));
            assert(iterator.reader.failed && untouched.type_id == 900);
        }
        /* UNBREAKABLE became a unit component in 1.21.5. Its FULL value is
         * one boolean before that boundary and zero bytes after it. */
        static const unsigned char unit[] = {1U, 1U, 1U, 0U, 4U, 0U};
        McReader reader;
        McItemStackView item;
        McItemComponentIterator iterator;
        mc_reader_init(&reader, unit, protocol < 770 ? sizeof(unit) : sizeof(unit) - 1U);
        assert(mc_reader_item_stack(&reader, protocol, MC_ITEM_WIRE_FULL, &item));
        assert(mc_reader_finish(&reader));
        assert(mc_item_components_iterator(&item, protocol, &iterator));
        expect_component(&iterator, 4, unit + 5U, protocol < 770 ? 1U : 0U, false);
        assert(!iterator.reader.failed);
        if (protocol >= 770) {
            mc_reader_init(&reader, unit, sizeof(unit));
            assert(mc_reader_item_stack(&reader, protocol, MC_ITEM_WIRE_UNTRUSTED, &item));
            assert(mc_reader_finish(&reader));
            assert(mc_item_components_iterator(&item, protocol, &iterator));
            expect_component(&iterator, 4, NULL, 0U, false);
        }
    }
    assert(profiles == 12U);
    McItemStackView item = {.wire_kind = MC_ITEM_WIRE_FULL};
    McItemComponentIterator iterator = {.protocol = 123};
    assert(mc_item_components_iterator(&item, 776, &iterator));
    McItemComponentView untouched = sentinel;
    assert(!mc_item_component_iterator_next(&iterator, &untouched));
    assert(!iterator.reader.failed && untouched.type_id == 900);
    assert(!mc_item_components_iterator(NULL, 776, &iterator));
    assert(!mc_item_components_iterator(&item, 776, NULL));
    assert(!mc_item_components_iterator(&item, 765, &iterator));
    assert(!mc_item_components_iterator(&item, 778, &iterator));
    item.wire_kind = MC_ITEM_WIRE_HASHED;
    assert(!mc_item_components_iterator(&item, 776, &iterator));
    item.wire_kind = MC_ITEM_WIRE_UNTRUSTED;
    assert(!mc_item_components_iterator(&item, 769, &iterator));
    item.wire_kind = MC_ITEM_WIRE_FULL;
    item.component_values_length_prefixed = true;
    assert(!mc_item_components_iterator(&item, 776, &iterator));
    item.component_values_length_prefixed = false;
    item.added_component_count = MC_MAX_ITEM_COMPONENT_COUNT + 1U;
    assert(!mc_item_components_iterator(&item, 776, &iterator));
    item.added_component_count = MC_MAX_ITEM_COMPONENT_COUNT;
    item.removed_component_count = 1U;
    assert(!mc_item_components_iterator(&item, 776, &iterator));
    item.added_component_count = 0U;
    item.removed_component_count = 0U;
    item.components = (McBytes){full, 1U};
    assert(!mc_item_components_iterator(&item, 776, &iterator));
    item.components = (McBytes){NULL, 1U};
    assert(!mc_item_components_iterator(&item, 776, &iterator));
    const McItemComponentIterator unchanged = iterator;
    assert(!mc_item_components_iterator(&item, 776, &iterator));
    assert(memcmp(&iterator, &unchanged, sizeof(iterator)) == 0);
    assert(!mc_item_component_iterator_next(NULL, &untouched));
    assert(!mc_item_component_iterator_next(&iterator, NULL));
}

static void empty_window_clicks_are_versioned(void)
{
    static const struct {
        int protocol;
        unsigned char bytes[9];
        size_t size;
    } cases[] = {
        {4, {0x00U,0x00U,0x24U,0x00U,0x00U,0x01U,0x00U,0xffU,0xffU}, 9U},
        {47, {0x00U,0x00U,0x24U,0x00U,0x00U,0x01U,0x00U,0xffU,0xffU}, 9U},
        {754, {0x00U,0x00U,0x24U,0x00U,0x00U,0x01U,0x00U,0x00U}, 8U},
        {755, {0x00U,0x00U,0x24U,0x00U,0x00U,0x00U}, 7U},
        {756, {0x00U,0x11U,0x00U,0x24U,0x00U,0x00U,0x00U,0x00U}, 8U},
        {765, {0x00U,0x11U,0x00U,0x24U,0x00U,0x00U,0x00U,0x00U}, 8U},
        {766, {0x00U,0x11U,0x00U,0x24U,0x00U,0x00U,0x00U,0x00U}, 8U},
        {769, {0x00U,0x11U,0x00U,0x24U,0x00U,0x00U,0x00U,0x00U}, 8U},
        {770, {0x00U,0x11U,0x00U,0x24U,0x00U,0x00U,0x00U,0x00U}, 8U},
        {776, {0x00U,0x11U,0x00U,0x24U,0x00U,0x00U,0x00U,0x00U}, 8U},
    };
    const McEmptyWindowClick click = {
        .window_id = 0,
        .state_id = 17,
        .slot = 36,
        .mouse_button = 0,
        .action_number = 1,
        .mode = 0,
    };
    unsigned char storage[16];
    McPacket packet;
    for (size_t index = 0U; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        mc_packet_init(&packet, storage, sizeof(storage));
        assert(mc_packet_empty_window_click(
            &packet, cases[index].protocol, &click));
        assert(packet.length == cases[index].size);
        assert(memcmp(packet.data, cases[index].bytes, packet.length) == 0);
    }

    McEmptyWindowClick invalid = click;
    invalid.mode = 7;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_empty_window_click(&packet, 776, &invalid));
    assert(packet.failed);
    invalid = click;
    invalid.window_id = 256;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_empty_window_click(&packet, 765, &invalid));
    assert(packet.failed);
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_empty_window_click(&packet, 6, &click));
    assert(packet.failed);
    assert(!mc_packet_empty_window_click(NULL, 776, &click));
}

static void legacy_window_clicks_include_predicted_stacks(void)
{
    static const struct {
        int protocol;
        unsigned char bytes[14];
        size_t size;
    } cases[] = {
        {4, {0x00U,0x00U,0x25U,0x00U,0x00U,0x07U,0x00U,0x00U,0x80U,
             0x20U,0x00U,0x00U,0xffU,0xffU}, 14U},
        {47, {0x00U,0x00U,0x25U,0x00U,0x00U,0x07U,0x00U,0x00U,0x80U,
              0x20U,0x00U,0x00U,0x00U}, 13U},
        {754, {0x00U,0x00U,0x25U,0x00U,0x00U,0x07U,0x00U,0x01U,
               0x80U,0x01U,0x20U,0x00U}, 12U},
    };
    const McWindowClick click = {
        .window_id = 0,
        .state_id = 0,
        .slot = 37,
        .mouse_button = 0,
        .action_number = 7,
        .mode = 0,
        .clicked_item_id = 128,
        .clicked_item_count = 32,
    };
    unsigned char storage[32];
    McPacket packet;
    for (size_t index = 0U; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        mc_packet_init(&packet, storage, sizeof(storage));
        assert(mc_packet_window_click(&packet, cases[index].protocol, &click));
        assert(packet.length == cases[index].size);
        assert(memcmp(packet.data, cases[index].bytes, packet.length) == 0);
    }

    McWindowClick invalid = click;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_window_click(&packet, 755, &invalid));
    assert(packet.failed);
}

static void container_buttons_match_node_and_source(void)
{
    static const unsigned char legacy[] = {0x02U, 0x01U};
    static const unsigned char one_twenty_one_one[] = {
        0xc8U, 0xacU, 0x02U,
    };
    static const unsigned char modern[] = {
        0xacU, 0x02U, 0xacU, 0x02U,
    };
    static const struct {
        int protocol;
        int32_t window_id;
        int32_t button_id;
        const unsigned char *bytes;
        size_t size;
    } cases[] = {
        {4, 2, 1, legacy, sizeof(legacy)},
        {767, 200, 300, one_twenty_one_one, sizeof(one_twenty_one_one)},
        {768, 300, 300, modern, sizeof(modern)},
        /* minecraft-data 1.21.11 incorrectly labels buttonId i8; Mojang's
         * ServerboundContainerButtonClickPacket uses VAR_INT here. */
        {774, 300, 300, modern, sizeof(modern)},
        {775, 300, 300, modern, sizeof(modern)},
    };
    unsigned char storage[16];
    McPacket packet;
    for (size_t index = 0U; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        mc_packet_init(&packet, storage, sizeof(storage));
        assert(mc_packet_container_button(&packet,
            cases[index].protocol, cases[index].window_id,
            cases[index].button_id));
        assert(packet.length == cases[index].size);
        assert(memcmp(packet.data, cases[index].bytes, packet.length) == 0);
    }
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_container_button(&packet, 766, 128, 0));
    assert(packet.failed);
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_container_button(&packet, 767, 256, 0));
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_container_button(&packet, 776, 0, -1));
    assert(!mc_packet_container_button(NULL, 776, 0, 0));
}

static void close_windows_and_container_ids_are_versioned(void)
{
    unsigned char storage[16];
    McPacket packet;

    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_close_window(&packet, 767, 128));
    assert(packet.length == 1U && packet.data[0] == 0x80U);

    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_close_window(&packet, 768, 128));
    assert(packet.length == 2U && packet.data[0] == 0x80U
        && packet.data[1] == 0x01U);

    static const unsigned char close_1_21_1[] = {0x80U};
    static const unsigned char close_1_21_3[] = {0x80U, 0x01U};
    static const unsigned char close_26_2[] = {0x01U};
    static const struct {
        int protocol;
        const unsigned char *body;
        size_t body_size;
        int32_t window_id;
    } clientbound_cases[] = {
        {767, close_1_21_1, sizeof(close_1_21_1), 128},
        {768, close_1_21_3, sizeof(close_1_21_3), 128},
        {776, close_26_2, sizeof(close_26_2), 1},
    };
    for (size_t index = 0U;
            index < sizeof(clientbound_cases) / sizeof(clientbound_cases[0]);
            ++index) {
        const int32_t packet_id = mc_packet_id(clientbound_cases[index].protocol,
            MC_STATE_PLAY, MC_PACKET_CLIENTBOUND, "close_window");
        assert(packet_id >= 0);
        assert(mc_packet_family(clientbound_cases[index].protocol,
            MC_STATE_PLAY, MC_PACKET_CLIENTBOUND, packet_id) ==
            MC_FAMILY_CLOSE_WINDOW);
        McCloseWindowPacket decoded = {0};
        McPacketFamily family = MC_FAMILY_UNKNOWN;
        McError error;
        assert(mc_decode_packet(clientbound_cases[index].protocol,
            MC_STATE_PLAY, MC_PACKET_CLIENTBOUND, packet_id,
            clientbound_cases[index].body,
            clientbound_cases[index].body_size, MC_DECODE_STRICT,
            &decoded, sizeof(decoded), &family, &error) == 0);
        assert(family == MC_FAMILY_CLOSE_WINDOW);
        assert(decoded.window_id == clientbound_cases[index].window_id);
    }

    const McEmptyWindowClick click = {
        .window_id = 128,
        .state_id = 17,
        .slot = 36,
        .mouse_button = 0,
        .action_number = 1,
        .mode = 0,
    };
    static const unsigned char click_1_21_1[] = {
        0x80U,0x11U,0x00U,0x24U,0x00U,0x00U,0x00U,0x00U,
    };
    static const unsigned char click_1_21_3[] = {
        0x80U,0x01U,0x11U,0x00U,0x24U,0x00U,0x00U,0x00U,0x00U,
    };
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_empty_window_click(&packet, 767, &click));
    assert(packet.length == sizeof(click_1_21_1));
    assert(memcmp(packet.data, click_1_21_1, packet.length) == 0);
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_empty_window_click(&packet, 768, &click));
    assert(packet.length == sizeof(click_1_21_3));
    assert(memcmp(packet.data, click_1_21_3, packet.length) == 0);

    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_close_window(&packet, 767, 256));
    assert(packet.failed);
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_close_window(&packet, 768, -1));
    assert(packet.failed);
    assert(!mc_packet_close_window(NULL, 768, 0));
}

static void creative_slots_match_node_release_boundaries(void)
{
    static const struct {
        int protocol;
        unsigned char bytes[9];
        size_t size;
    } cases[] = {
        {4, {0x00U,0x25U,0x00U,0x03U,0x07U,0x00U,0x00U,0xffU,0xffU}, 9U},
        {47, {0x00U,0x25U,0x00U,0x03U,0x07U,0x00U,0x00U,0x00U}, 8U},
        {340, {0x00U,0x25U,0x00U,0x03U,0x07U,0x00U,0x00U,0x00U}, 8U},
        {393, {0x00U,0x25U,0x00U,0x03U,0x07U,0x00U}, 6U},
        {401, {0x00U,0x25U,0x00U,0x03U,0x07U,0x00U}, 6U},
        {404, {0x00U,0x25U,0x01U,0x03U,0x07U,0x00U}, 6U},
        {765, {0x00U,0x25U,0x01U,0x03U,0x07U,0x00U}, 6U},
        {766, {0x00U,0x25U,0x07U,0x03U,0x00U,0x00U}, 6U},
        {770, {0x00U,0x25U,0x07U,0x03U,0x00U,0x00U}, 6U},
        {775, {0x00U,0x25U,0x07U,0x03U,0x00U,0x00U}, 6U},
        {776, {0x00U,0x25U,0x07U,0x03U,0x00U,0x00U}, 6U},
    };
    unsigned char storage[16];
    McPacket packet;
    for (size_t index = 0U; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        mc_packet_init(&packet, storage, sizeof(storage));
        assert(mc_packet_set_creative_slot(
            &packet, cases[index].protocol, 37, 3, 7));
        assert(packet.length == cases[index].size);
        assert(memcmp(packet.data, cases[index].bytes, packet.length) == 0);
    }

    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_set_creative_slot(&packet, 776, 37, 0, 1));
    assert(packet.failed);
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_set_creative_slot(&packet, 776, 37, 3, 128));
    assert(packet.failed);
    assert(!mc_packet_set_creative_slot(NULL, 776, 37, 3, 7));

    static const unsigned char spawn_egg_17[] = {
        0x00U, 0x24U, 0x01U, 0x7fU, 0x01U, 0x00U, 0x5aU, 0xffU, 0xffU,
    };
    static const unsigned char spawn_egg_18[] = {
        0x00U, 0x24U, 0x01U, 0x7fU, 0x01U, 0x00U, 0x5aU, 0x00U,
    };
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_set_creative_slot_damage(&packet, 4, 36, 383, 1, 90));
    assert(packet.length == sizeof(spawn_egg_17));
    assert(memcmp(packet.data, spawn_egg_17, sizeof(spawn_egg_17)) == 0);
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_set_creative_slot_damage(&packet, 47, 36, 383, 1, 90));
    assert(packet.length == sizeof(spawn_egg_18));
    assert(memcmp(packet.data, spawn_egg_18, sizeof(spawn_egg_18)) == 0);
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_set_creative_slot_damage(&packet, 393, 36, 383, 1, 90));
    assert(packet.failed);
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(!mc_packet_set_creative_slot_damage(&packet, 47, 36, 0, 0, 90));
    assert(packet.failed);
}

static void inventory_slot_updates_are_versioned(void)
{
    static const unsigned char legacy[] = {
        0x00U, 0x00U, 0x24U, 0x00U, 0x01U, 0x40U, 0x00U, 0x00U, 0x00U,
    };
    static const unsigned char stateful_empty[] = {
        0x00U, 0x07U, 0x00U, 0x2dU, 0x00U,
    };
    static const unsigned char component_item[] = {
        0x00U, 0x09U, 0x00U, 0x24U, 0x40U, 0x01U, 0x00U, 0x00U,
    };
    static const unsigned char direct_item[] = {
        0x28U, 0x40U, 0x01U, 0x00U, 0x00U,
    };
    static const struct {
        int protocol;
        bool direct;
        const unsigned char *body;
        size_t body_size;
        int32_t window_id;
        int32_t state_id;
        int32_t slot;
        int32_t item_id;
        int32_t count;
    } cases[] = {
        {107, false, legacy, sizeof(legacy), 0, -1, 36, 1, 64},
        {756, false, stateful_empty, sizeof(stateful_empty), 0, 7, 45, 0, 0},
        {767, false, component_item, sizeof(component_item), 0, 9, 36, 1, 64},
        {768, true, direct_item, sizeof(direct_item), -1, -1, 40, 1, 64},
    };
    for (size_t index = 0U; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        McReader reader;
        McInventorySlotUpdate decoded = {0};
        mc_reader_init(&reader, cases[index].body, cases[index].body_size);
        assert(mc_reader_inventory_slot_update(
            &reader, cases[index].protocol, cases[index].direct, &decoded));
        assert(mc_reader_remaining(&reader) == 0U);
        assert(decoded.direct_player_inventory == cases[index].direct);
        assert(decoded.window_id == cases[index].window_id);
        assert(decoded.state_id == cases[index].state_id);
        assert(decoded.slot == cases[index].slot);
        assert(decoded.item_id == cases[index].item_id);
        assert(decoded.count == cases[index].count);
    }

    McReader reader;
    McInventorySlotUpdate decoded = {0};
    mc_reader_init(&reader, direct_item, sizeof(direct_item));
    assert(!mc_reader_inventory_slot_update(&reader, 767, true, &decoded));
    assert(reader.failed);
    mc_reader_init(&reader, stateful_empty, sizeof(stateful_empty) - 1U);
    assert(!mc_reader_inventory_slot_update(&reader, 756, false, &decoded));
    assert(reader.failed);
}

static void container_open_and_content_are_versioned(void)
{
    static const unsigned char open_legacy[] = {
        0x02U, 0x00U, 0x05U, 'C', 'h', 'e', 's', 't', 0x1bU, 0x01U,
    };
    static const unsigned char open_named[] = {
        0x03U, 0x13U,
        'm','i','n','e','c','r','a','f','t',':','c','o','n','t','a','i','n','e','r',
        0x02U, '{', '}', 0x1bU,
    };
    static const unsigned char open_modern[] = {
        0x04U, 0x05U, 0x0aU, 0x00U,
    };
    static const struct {
        int protocol;
        const unsigned char *body;
        size_t body_size;
        int32_t window_id;
        int32_t menu_type;
        int32_t slot_count;
        bool registry;
        bool nbt_title;
    } open_cases[] = {
        {4, open_legacy, sizeof(open_legacy), 2, 0, 27, false, false},
        {47, open_named, sizeof(open_named), 3, -1, 27, false, false},
        {776, open_modern, sizeof(open_modern), 4, 5, -1, true, true},
    };
    for (size_t index = 0U;
            index < sizeof(open_cases) / sizeof(open_cases[0]); ++index) {
        McReader reader;
        McContainerOpen decoded = {0};
        mc_reader_init(&reader, open_cases[index].body, open_cases[index].body_size);
        assert(mc_reader_container_open(&reader, open_cases[index].protocol, &decoded));
        assert(mc_reader_remaining(&reader) == 0U);
        assert(decoded.window_id == open_cases[index].window_id);
        assert(decoded.menu_type == open_cases[index].menu_type);
        assert(decoded.slot_count == open_cases[index].slot_count);
        assert(decoded.registry_menu_type == open_cases[index].registry);
        assert(decoded.title_is_nbt == open_cases[index].nbt_title);
    }

    static const unsigned char content_legacy[] = {
        0x02U, 0x00U, 0x02U,
        0xffU, 0xffU,
        0x00U, 0x01U, 0x20U, 0x00U, 0x00U, 0xffU, 0xffU,
    };
    static const unsigned char content_modern[] = {
        0x04U, 0x07U, 0x02U,
        0x00U,
        0x20U, 0x01U, 0x00U, 0x00U,
        0x00U,
    };
    static const struct {
        int protocol;
        const unsigned char *body;
        size_t body_size;
        int32_t window_id;
        int32_t state_id;
        bool has_state;
        bool has_carried;
    } content_cases[] = {
        {4, content_legacy, sizeof(content_legacy), 2, -1, false, false},
        {776, content_modern, sizeof(content_modern), 4, 7, true, true},
    };
    for (size_t index = 0U;
            index < sizeof(content_cases) / sizeof(content_cases[0]); ++index) {
        McReader reader;
        McContainerContent decoded = {0};
        mc_reader_init(&reader, content_cases[index].body, content_cases[index].body_size);
        assert(mc_reader_container_content(
            &reader, content_cases[index].protocol, &decoded));
        assert(mc_reader_remaining(&reader) == 0U);
        assert(decoded.window_id == content_cases[index].window_id);
        assert(decoded.state_id == content_cases[index].state_id);
        assert(decoded.has_state_id == content_cases[index].has_state);
        assert(decoded.has_carried == content_cases[index].has_carried);
        assert(decoded.slot_count == 2U);
        assert(decoded.slots[0].count == 0);
        assert(decoded.slots[1].item_id == 1 && decoded.slots[1].count == 32);
        assert(decoded.carried.count == 0);
    }

    unsigned char oversized[] = {0x00U, 0x00U, 0x81U, 0x01U};
    McReader reader;
    McContainerContent decoded = {0};
    mc_reader_init(&reader, oversized, sizeof(oversized));
    assert(!mc_reader_container_content(&reader, 776, &decoded));
    assert(reader.failed);
}

static void dump_command(int protocol)
{
    unsigned char storage[384];
    McPacket packet;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_command(&packet, protocol, "/tps",
        INT64_C(1234567890), INT64_C(987654321)));
    printf("%d:", protocol);
    for (size_t index = 0U; index < packet.length; ++index) {
        printf("%02x", packet.data[index]);
    }
    putchar('\n');
}

static void dump_player_abilities(int protocol)
{
    unsigned char storage[9];
    const McPlayerAbilities abilities = {
        .flags = 0x0dU,
        .flying_speed = 0.05F,
        .walking_speed = 0.1F,
    };
    McPacket packet;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_player_abilities(&packet, protocol, &abilities));
    printf("%d:", protocol);
    for (size_t index = 0U; index < packet.length; ++index) {
        printf("%02x", packet.data[index]);
    }
    putchar('\n');
}

/* Protocol 777 (26.3) payloads that differ from 776, from
 * schema/derived/26.3-wire-delta.md: component IDs and codecs, metadata
 * serializers 41-43, BitSet light masks, renumbered digging statuses and the
 * stepped entity position path. */
static void protocol_777_payloads_are_decoded(void)
{
    unsigned char storage[512];
    McPacket packet;
    McReader reader;
    McItemStackView item;

    /* Stack: attack_animation(40) whack/6, waxed(120), cushion/color(121)=red,
     * pot_decorations(76) with only the front side, custom_name(6) kept at 6. */
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_varint(&packet, 1));       /* count */
    assert(mc_packet_varint(&packet, 42));      /* item id */
    assert(mc_packet_varint(&packet, 5));       /* added */
    assert(mc_packet_varint(&packet, 1));       /* removed */
    assert(mc_packet_varint(&packet, 40));
    assert(mc_packet_varint(&packet, 1));
    assert(mc_packet_varint(&packet, 6));
    assert(mc_packet_varint(&packet, 120));
    assert(mc_packet_varint(&packet, 121));
    assert(mc_packet_varint(&packet, 14));
    assert(mc_packet_varint(&packet, 76));
    assert(mc_packet_bool(&packet, false));
    assert(mc_packet_bool(&packet, false));
    assert(mc_packet_bool(&packet, false));
    assert(mc_packet_bool(&packet, true));
    assert(mc_packet_varint(&packet, 900));     /* template: id first */
    assert(mc_packet_varint(&packet, 1));       /* then count */
    assert(mc_packet_varint(&packet, 0));
    assert(mc_packet_varint(&packet, 0));
    assert(mc_packet_varint(&packet, 6));
    assert(mc_packet_u8(&packet, 8U));          /* NBT string tag name */
    assert(mc_packet_u16(&packet, 3U));
    assert(mc_packet_bytes(&packet, "Pot", 3U));
    assert(mc_packet_varint(&packet, 45));      /* removed: map_color id in 26.2 */
    assert(!packet.failed);
    mc_reader_init_mode(&reader, packet.data, packet.length, MC_DECODE_STRICT, NULL);
    assert(mc_reader_item_stack(&reader, 777, MC_ITEM_WIRE_FULL, &item));
    assert(mc_reader_finish(&reader));
    assert(item.added_component_count == 5U && item.removed_component_count == 1U);

    /* 26.2 had no component 121: the 776 validator must reject it. */
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_varint(&packet, 1) && mc_packet_varint(&packet, 42)
        && mc_packet_varint(&packet, 1) && mc_packet_varint(&packet, 0)
        && mc_packet_varint(&packet, 121) && mc_packet_varint(&packet, 14));
    mc_reader_init_mode(&reader, packet.data, packet.length, MC_DECODE_STRICT, NULL);
    assert(!mc_reader_item_stack(&reader, 776, MC_ITEM_WIRE_FULL, &item));
    mc_reader_init_mode(&reader, packet.data, packet.length, MC_DECODE_STRICT, NULL);
    assert(mc_reader_item_stack(&reader, 777, MC_ITEM_WIRE_FULL, &item)
        && mc_reader_finish(&reader));

    /* consumable(24): the 1.21.11+ use animation enum ends at 11 (spear). */
    for (int32_t animation = 10; animation <= 12; ++animation) {
        mc_packet_init(&packet, storage, sizeof(storage));
        assert(mc_packet_varint(&packet, 1) && mc_packet_varint(&packet, 42)
            && mc_packet_varint(&packet, 1) && mc_packet_varint(&packet, 0)
            && mc_packet_varint(&packet, 24));
        assert(mc_packet_float(&packet, 1.6F) && mc_packet_varint(&packet, animation)
            && mc_packet_varint(&packet, 5) && mc_packet_bool(&packet, true)
            && mc_packet_varint(&packet, 0));
        mc_reader_init_mode(&reader, packet.data, packet.length, MC_DECODE_STRICT, NULL);
        assert(mc_reader_item_stack(&reader, 777, MC_ITEM_WIRE_FULL, &item)
            == (animation <= 11));
    }

    /* Entity metadata: 43 dye_color and 42 humanoid_arm are VarInts in 777. */
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_varint(&packet, 12));
    assert(mc_packet_u8(&packet, 17U) && mc_packet_varint(&packet, 43) && mc_packet_varint(&packet, 4));
    assert(mc_packet_u8(&packet, 18U) && mc_packet_varint(&packet, 42) && mc_packet_varint(&packet, 1));
    assert(mc_packet_u8(&packet, UINT8_MAX));
    {
        McEntityMetadataPacket metadata;
        McPacketFamily family = MC_FAMILY_UNKNOWN;
        McError error;
        const int32_t id = mc_packet_id(777, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND, "entity_metadata");
        assert(id >= 0);
        assert(mc_decode_packet(777, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND, id,
            packet.data, packet.length, MC_DECODE_STRICT, &metadata,
            sizeof(metadata), &family, &error) == 0);
        assert(family == MC_FAMILY_ENTITY_METADATA && metadata.entry_count == 2U);
        const int32_t old_id = mc_packet_id(776, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND, "entity_metadata");
        assert(mc_decode_packet(776, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND, old_id,
            packet.data, packet.length, MC_DECODE_STRICT, &metadata,
            sizeof(metadata), &family, &error) != 0);
    }

    /* Digging: logical CANCEL (1) is wire 2 on 777 and 1 on 776. */
    const McBlockDig cancel = {.status = 1, .location = {1, 64, 2}, .face = 1, .sequence = 3};
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_block_dig(&packet, 777, &cancel) && packet.data[0] == 2U);
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_block_dig(&packet, 776, &cancel) && packet.data[0] == 1U);

    /* Stepped sync_entity_position: x/y/z hold the last point. */
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_varint(&packet, 5) && mc_packet_varint(&packet, 1)
        && mc_packet_varint(&packet, 2));
    assert(mc_packet_double(&packet, 1.0) && mc_packet_double(&packet, 2.0)
        && mc_packet_double(&packet, 3.0) && mc_packet_varint(&packet, 1));
    assert(mc_packet_double(&packet, 4.0) && mc_packet_double(&packet, 5.0)
        && mc_packet_double(&packet, 6.0) && mc_packet_varint(&packet, 2));
    assert(mc_packet_float(&packet, 0.0F) && mc_packet_float(&packet, 0.0F)
        && mc_packet_bool(&packet, false));
    {
        McEntityTeleportPacket teleport;
        McPacketFamily family = MC_FAMILY_UNKNOWN;
        McError error;
        const int32_t id = mc_packet_id(777, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND, "sync_entity_position");
        assert(mc_decode_packet(777, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND, id,
            packet.data, packet.length, MC_DECODE_STRICT, &teleport,
            sizeof(teleport), &family, &error) == 0);
        assert(teleport.step_count == 2U && teleport.x == 4.0 && teleport.z == 6.0);
        /* A third path type does not exist. */
        packet.data[1] = 2U;
        assert(mc_decode_packet(777, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND, id,
            packet.data, packet.length, MC_DECODE_STRICT, &teleport,
            sizeof(teleport), &family, &error) != 0);

        /* The shape ViaVersion 5.12.3 emits for every 26.2 sync: stepped,
         * one point, 3 interpolation ticks (2 for allays and mannequins). */
        mc_packet_init(&packet, storage, sizeof(storage));
        assert(mc_packet_varint(&packet, 5) && mc_packet_varint(&packet, 1)
            && mc_packet_varint(&packet, 1));
        assert(mc_packet_double(&packet, 7.5) && mc_packet_double(&packet, 64.0)
            && mc_packet_double(&packet, -2.25) && mc_packet_varint(&packet, 3));
        assert(mc_packet_float(&packet, 90.0F) && mc_packet_float(&packet, 10.0F)
            && mc_packet_bool(&packet, true));
        assert(mc_decode_packet(777, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND, id,
            packet.data, packet.length, MC_DECODE_STRICT, &teleport,
            sizeof(teleport), &family, &error) == 0);
        assert(teleport.step_count == 1U && teleport.x == 7.5 && teleport.y == 64.0
            && teleport.z == -2.25 && teleport.on_ground);
    }

    /* Packet tables: inserted clientbound packets shift the join-game ID. */
    assert(mc_packet_id(777, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND, "login") == 0x32);
    assert(mc_packet_id(777, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND, "swing_animation") == 123);
    assert(mc_packet_id(777, MC_STATE_PLAY, MC_PACKET_SERVERBOUND, "punch") == 46);
    assert(mc_packet_id(777, MC_STATE_PLAY, MC_PACKET_SERVERBOUND, "arm_animation") < 0);
    assert(strcmp(mc_protocol_name(777), "26.3") == 0);
}

int main(int argc, char **argv)
{
    const int boundary_protocols[] = {4, 578, 735, 758, 759, 760, 761, 765, 766, 776};
    if (argc == 2 && strcmp(argv[1], "--dump-commands") == 0) {
        for (size_t index = 0U;
                index < sizeof(boundary_protocols) / sizeof(boundary_protocols[0]); ++index) {
            dump_command(boundary_protocols[index]);
        }
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--dump-abilities") == 0) {
        for (size_t index = 0U;
                index < sizeof(boundary_protocols) / sizeof(boundary_protocols[0]); ++index) {
            dump_player_abilities(boundary_protocols[index]);
        }
        return 0;
    }
    for (size_t index = 0U;
            index < sizeof(boundary_protocols) / sizeof(boundary_protocols[0]); ++index) {
        expect_command(boundary_protocols[index]);
    }
    invalid_commands_fail_sticky();
    status_packet_catalog_is_public();
    place_carrier_ids_match_release_sources();
    nbt_writer_validates_complete_values();
    length_prefixed_buffers_round_trip();
    expect_player_abilities(4);
    expect_player_abilities(578);
    expect_player_abilities(735);
    expect_player_abilities(776);
    attack_and_respawn_bodies_are_versioned();
    block_dig_bodies_are_versioned();
    block_changes_are_versioned();
    clientbound_block_events_are_versioned();
    container_data_bodies_are_versioned();
    client_information_bodies_match_node();
    player_action_bodies_match_node();
    player_positions_are_versioned();
    clientbound_player_positions_are_versioned();
    clientbound_join_games_are_versioned();
    clientbound_respawns_are_versioned();
    clientbound_entity_lifecycle_is_versioned();
    dust_particle_options_are_versioned();
    geyser_trail_and_vibration_options_are_measured();
    entity_equipment_bodies_are_versioned();
    entity_hand_use_metadata_is_versioned();
    movement_and_hotbar_bodies_match_node();
    block_place_bodies_are_versioned();
    use_item_bodies_match_node();
    untrusted_component_items_match_node();
    item_components_are_bounded_borrowed_views();
    attribute_modifier_display_is_per_entry();
    empty_window_clicks_are_versioned();
    legacy_window_clicks_include_predicted_stacks();
    container_buttons_match_node_and_source();
    close_windows_and_container_ids_are_versioned();
    creative_slots_match_node_release_boundaries();
    inventory_slot_updates_are_versioned();
    container_open_and_content_are_versioned();
    protocol_777_payloads_are_decoded();
    puts("PASS command, client information, movement, player actions, abilities, block actions, hotbar, inventory, component items, combat, entity lifecycle, respawn, NBT and buffer codecs");
    return 0;
}
