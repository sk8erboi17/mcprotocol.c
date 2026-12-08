#include "api.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <zlib.h>

typedef union {
    max_align_t alignment;
    unsigned char bytes[2048];
    McEntityMetadataPacket metadata;
    McExplosionPacket explosion;
    McEntityEffectPacket effect;
    McRemoveEntityEffectPacket remove_effect;
    McUpdateAttributesPacket attributes;
    McAttachEntityPacket attach;
    McPassengersPacket passengers;
    McUnloadChunkPacket unload;
    McRespawnPacket respawn;
    McGameStateChangePacket game_state;
    McChunkEnvelope chunk;
} EnvelopeStorage;

static int32_t packet_id(int protocol, const char *name)
{
    return mc_packet_id(protocol, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND, name);
}

static McPacketFamily decode(int protocol, const char *name,
    const unsigned char *payload, size_t payload_size, EnvelopeStorage *output)
{
    const int32_t id = packet_id(protocol, name);
    assert(id >= 0);
    McPacketFamily family = MC_FAMILY_UNKNOWN;
    McError error;
    memset(output, 0, sizeof(*output));
    assert(mc_decode_packet(protocol, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND,
        id, payload, payload_size, MC_DECODE_STRICT, output, sizeof(*output),
        &family, &error) == 0);
    assert(error.code == MC_ERROR_NONE);
    return family;
}

static void assert_exact(int protocol, const char *name,
    const unsigned char *payload, size_t payload_size)
{
    const int32_t id = packet_id(protocol, name);
    assert(id >= 0);
    for (size_t prefix = 0U; prefix < payload_size; ++prefix) {
        EnvelopeStorage output;
        EnvelopeStorage before;
        memset(&output, 0xa5, sizeof(output));
        before = output;
        McPacketFamily family = MC_FAMILY_UNKNOWN;
        McError error;
        assert(mc_decode_packet(protocol, MC_STATE_PLAY,
            MC_PACKET_CLIENTBOUND, id, payload, prefix, MC_DECODE_STRICT,
            &output, sizeof(output), &family, &error) != 0);
        assert(error.code != MC_ERROR_NONE);
        assert(memcmp(&output, &before, sizeof(output)) == 0);
    }
    unsigned char trailing[2049];
    assert(payload_size + 1U <= sizeof(trailing));
    memcpy(trailing, payload, payload_size);
    trailing[payload_size] = 0U;
    EnvelopeStorage output;
    McPacketFamily family = MC_FAMILY_UNKNOWN;
    McError error;
    assert(mc_decode_packet(protocol, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND,
        id, trailing, payload_size + 1U, MC_DECODE_STRICT, &output,
        sizeof(output), &family, &error) != 0);
    assert(error.code == MC_ERROR_TRAILING_BYTES
        || error.code == MC_ERROR_INVALID_PACKET_BODY);
}

static void test_entity_metadata(void)
{
    size_t protocol_count = 0U;
    const int *protocols = mc_supported_protocols(&protocol_count);
    for (size_t index = 0U; index < protocol_count; ++index) {
        const int protocol = protocols[index];
        unsigned char bytes[64];
        McPacket packet;
        mc_packet_init(&packet, bytes, sizeof(bytes));
        assert(protocol <= 5 ? mc_packet_i32(&packet, 7)
                             : mc_packet_varint(&packet, 7));
        if (protocol <= 47) {
            assert(mc_packet_u8(&packet, 1U));
        } else {
            assert(mc_packet_u8(&packet, 1U));
            assert(mc_packet_varint(&packet, 0));
        }
        assert(mc_packet_i8(&packet, -3));
        assert(mc_packet_u8(&packet,
            protocol <= 47 ? UINT8_C(0x7f) : UINT8_MAX));

        EnvelopeStorage decoded;
        assert(decode(protocol, "entity_metadata", packet.data,
            packet.length, &decoded) == MC_FAMILY_ENTITY_METADATA);
        assert(decoded.metadata.entity_id == 7);
        assert(decoded.metadata.entry_count == 1U);
        assert(decoded.metadata.terminated);
        assert(decoded.metadata.entries.size == (protocol <= 47 ? 3U : 4U));
        assert_exact(protocol, "entity_metadata", packet.data, packet.length);
    }
}

static void test_simple_tier_b_envelopes(void)
{
    size_t protocol_count = 0U;
    const int *protocols = mc_supported_protocols(&protocol_count);
    for (size_t index = 0U; index < protocol_count; ++index) {
        const int protocol = protocols[index];
        unsigned char bytes[256];
        McPacket packet;
        EnvelopeStorage decoded;

        if (packet_id(protocol, "attach_entity") >= 0) {
            mc_packet_init(&packet, bytes, sizeof(bytes));
            assert(mc_packet_i32(&packet, 7));
            assert(mc_packet_i32(&packet, 2));
            if (protocol <= 47) assert(mc_packet_bool(&packet, true));
            assert(decode(protocol, "attach_entity", packet.data,
                packet.length, &decoded) == MC_FAMILY_ATTACH_ENTITY);
            assert(decoded.attach.entity_id == 7);
            assert(decoded.attach.vehicle_id == 2);
            assert(decoded.attach.has_leash == (protocol <= 47));
            assert_exact(protocol, "attach_entity", packet.data,
                packet.length);
        }

        if (packet_id(protocol, "update_attributes") >= 0) {
            mc_packet_init(&packet, bytes, sizeof(bytes));
            assert(protocol <= 5 ? mc_packet_i32(&packet, 4)
                                 : mc_packet_varint(&packet, 4));
            assert(protocol >= 755 ? mc_packet_varint(&packet, 1)
                                   : mc_packet_i32(&packet, 1));
            if (protocol >= 766) {
                assert(mc_packet_varint(&packet, 17));
            } else {
                assert(mc_packet_string(&packet, "generic.movementSpeed"));
            }
            assert(mc_packet_double(&packet, 0.1));
            assert(protocol <= 5 ? mc_packet_i16(&packet, 1)
                                 : mc_packet_varint(&packet, 1));
            if (protocol >= 767) {
                assert(mc_packet_string(&packet, "minecraft:test"));
            } else {
                const McUuid modifier_id = {{
                    0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U,
                    8U, 9U, 10U, 11U, 12U, 13U, 14U, 15U,
                }};
                assert(mc_packet_uuid(&packet, &modifier_id));
            }
            assert(mc_packet_double(&packet, 0.25));
            assert(mc_packet_i8(&packet, 2));
            assert(decode(protocol, "update_attributes", packet.data,
                packet.length, &decoded) == MC_FAMILY_UPDATE_ATTRIBUTES);
            assert(decoded.attributes.entity_id == 4);
            assert(decoded.attributes.attribute_count == 1U);
            assert(decoded.attributes.modifier_count == 1U);
            McAttributeIterator iterator;
            McAttributeView attribute = {0};
            assert(mc_update_attributes_iterator(
                &decoded.attributes, protocol, &iterator));
            assert(mc_attribute_iterator_next(&iterator, &attribute));
            assert(attribute.registry_keyed == (protocol >= 766));
            assert(attribute.registry_key == (protocol >= 766 ? 17 : 0));
            assert(attribute.base_value == 0.1);
            assert(attribute.modifier_count == 1U);
            assert(attribute.modifiers.size != 0U);
            if (protocol < 766) {
                assert(attribute.key.size == strlen("generic.movementSpeed"));
                assert(memcmp(attribute.key.data, "generic.movementSpeed",
                    attribute.key.size) == 0);
            }
            assert(!mc_attribute_iterator_next(&iterator, &attribute));
            assert_exact(protocol, "update_attributes", packet.data,
                packet.length);
        }

        if (packet_id(protocol, "set_passengers") >= 0) {
            mc_packet_init(&packet, bytes, sizeof(bytes));
            assert(mc_packet_varint(&packet, 2));
            assert(mc_packet_varint(&packet, 0));
            assert(decode(protocol, "set_passengers", packet.data,
                packet.length, &decoded) == MC_FAMILY_SET_PASSENGERS);
            assert(decoded.passengers.entity_id == 2);
            assert(decoded.passengers.passenger_count == 0U);
            assert_exact(protocol, "set_passengers", packet.data,
                packet.length);

            /* Virtual display ids are signed VarInts, including their riders. */
            mc_packet_init(&packet, bytes, sizeof(bytes));
            assert(mc_packet_varint(&packet, INT32_MIN));
            assert(mc_packet_varint(&packet, 2));
            assert(mc_packet_varint(&packet, -1));
            assert(mc_packet_varint(&packet, INT32_MAX));
            assert(decode(protocol, "set_passengers", packet.data,
                packet.length, &decoded) == MC_FAMILY_SET_PASSENGERS);
            assert(decoded.passengers.entity_id == INT32_MIN);
            assert(decoded.passengers.passenger_count == 2U);
            McReader ids;
            mc_reader_init(&ids, decoded.passengers.passengers.data,
                decoded.passengers.passengers.size);
            int32_t id = 0;
            assert(mc_reader_varint(&ids, &id) && id == -1);
            assert(mc_reader_varint(&ids, &id) && id == INT32_MAX);
            assert(mc_reader_finish(&ids));
            assert_exact(protocol, "set_passengers", packet.data,
                packet.length);
        }

        if (packet_id(protocol, "game_state_change") >= 0) {
            mc_packet_init(&packet, bytes, sizeof(bytes));
            assert(mc_packet_u8(&packet, 1U));
            assert(mc_packet_float(&packet, 0.0F));
            assert(decode(protocol, "game_state_change", packet.data,
                packet.length, &decoded) == MC_FAMILY_GAME_STATE_CHANGE);
            assert(decoded.game_state.reason == 1U);
            assert(decoded.game_state.value == 0.0F);
            assert_exact(protocol, "game_state_change", packet.data,
                packet.length);
        }
    }
}

static void test_explosion_envelope(void)
{
    size_t protocol_count = 0U;
    const int *protocols = mc_supported_protocols(&protocol_count);
    for (size_t index = 0U; index < protocol_count; ++index) {
        const int protocol = protocols[index];
        if (packet_id(protocol, "explosion") < 0) continue;
        unsigned char bytes[256];
        McPacket packet;
        mc_packet_init(&packet, bytes, sizeof(bytes));
        if (protocol >= 761) {
            assert(mc_packet_double(&packet, 1.0));
            assert(mc_packet_double(&packet, 2.0));
            assert(mc_packet_double(&packet, 3.0));
        } else {
            assert(mc_packet_float(&packet, 1.0F));
            assert(mc_packet_float(&packet, 2.0F));
            assert(mc_packet_float(&packet, 3.0F));
        }
        if (protocol >= 773) {
            assert(mc_packet_float(&packet, 4.0F));
            assert(mc_packet_i32(&packet, 0));
            assert(mc_packet_bool(&packet, false));
            assert(mc_packet_varint(&packet, 0));
            assert(mc_packet_varint(&packet, 1));
            assert(mc_packet_varint(&packet, 0));
            if (protocol >= 777) assert(mc_packet_bool(&packet, true)); /* playSound */
        } else if (protocol >= 768) {
            assert(mc_packet_bool(&packet, false));
            assert(mc_packet_varint(&packet, 0));
            assert(mc_packet_varint(&packet, 1));
        } else {
            assert(mc_packet_float(&packet, 4.0F));
            assert(protocol >= 755 ? mc_packet_varint(&packet, 0)
                                   : mc_packet_i32(&packet, 0));
            assert(mc_packet_float(&packet, 0.0F));
            assert(mc_packet_float(&packet, 0.0F));
            assert(mc_packet_float(&packet, 0.0F));
            if (protocol >= 765) {
                assert(mc_packet_varint(&packet, 0));
                assert(mc_packet_varint(&packet, 0));
                assert(mc_packet_varint(&packet, 0));
                assert(mc_packet_varint(&packet, 1));
            }
        }
        EnvelopeStorage decoded;
        assert(decode(protocol, "explosion", packet.data, packet.length,
            &decoded) == MC_FAMILY_EXPLOSION);
        assert(decoded.explosion.x == 1.0);
        assert(decoded.explosion.y == 2.0);
        assert(decoded.explosion.z == 3.0);
        assert_exact(protocol, "explosion", packet.data, packet.length);
    }
}

static void encode_respawn(McPacket *packet, int protocol)
{
    static const unsigned char empty_compound_bytes[] = {10U, 0U, 0U, 0U};
    const McBytes empty_compound = {
        empty_compound_bytes, sizeof(empty_compound_bytes)
    };
    if (protocol < 735) {
        assert(mc_packet_i32(packet, 0));
        if (protocol <= 404) assert(mc_packet_u8(packet, 2U));
        if (protocol >= 573) assert(mc_packet_i64(packet, 123));
        assert(mc_packet_u8(packet, 1U));
        assert(mc_packet_string(packet, "default"));
        return;
    }
    if (protocol >= 766) {
        assert(mc_packet_varint(packet, 0));
    } else if (protocol < 751 || protocol >= 759) {
        assert(mc_packet_string(packet, "minecraft:overworld"));
    } else {
        assert(mc_packet_nbt(packet, true, &empty_compound));
    }
    assert(mc_packet_string(packet, "minecraft:overworld"));
    assert(mc_packet_i64(packet, 123));
    assert(mc_packet_u8(packet, 1U)); /* 777: VarInt 1, the same byte. */
    if (protocol >= 777) {
        assert(mc_packet_varint(packet, 0)); /* OptVarInt: no previous mode. */
    } else {
        assert(mc_packet_u8(packet, UINT8_MAX));
    }
    assert(mc_packet_bool(packet, false));
    assert(mc_packet_bool(packet, false));
    if (protocol < 759) {
        assert(mc_packet_bool(packet, true));
    } else if (protocol <= 763) {
        assert(mc_packet_bool(packet, true));
        assert(mc_packet_bool(packet, false));
        if (protocol == 763) assert(mc_packet_varint(packet, 0));
    } else {
        assert(mc_packet_bool(packet, false));
        assert(mc_packet_varint(packet, 0));
        if (protocol >= 768) assert(mc_packet_varint(packet, 63));
        if (protocol >= 766) assert(mc_packet_u8(packet, 1U));
        else assert(mc_packet_bool(packet, true));
    }
}

static void test_effects_respawn_and_chunk_unload(void)
{
    size_t protocol_count = 0U;
    const int *protocols = mc_supported_protocols(&protocol_count);
    for (size_t index = 0U; index < protocol_count; ++index) {
        const int protocol = protocols[index];
        unsigned char bytes[512];
        McPacket packet;
        EnvelopeStorage decoded;

        mc_packet_init(&packet, bytes, sizeof(bytes));
        assert(protocol <= 5 ? mc_packet_i32(&packet, 7)
                             : mc_packet_varint(&packet, 7));
        assert(protocol >= 759 ? mc_packet_varint(&packet, 2)
                               : mc_packet_u8(&packet, 2U));
        assert(protocol >= 766 ? mc_packet_varint(&packet, 3)
                               : mc_packet_u8(&packet, 3U));
        assert(protocol <= 5 ? mc_packet_i16(&packet, 20)
                             : mc_packet_varint(&packet, 20));
        if (protocol == 47) assert(mc_packet_bool(&packet, false));
        else if (protocol >= 107) assert(mc_packet_u8(&packet, 2U));
        if (protocol >= 759 && protocol < 766) {
            assert(mc_packet_bool(&packet, false));
        }
        assert(decode(protocol, "entity_effect", packet.data, packet.length,
            &decoded) == MC_FAMILY_ENTITY_EFFECT);
        assert(decoded.effect.entity_id == 7);
        assert(decoded.effect.effect_id == 2);
        assert(decoded.effect.amplifier == 3);
        assert(decoded.effect.duration == 20);
        assert_exact(protocol, "entity_effect", packet.data, packet.length);

        mc_packet_init(&packet, bytes, sizeof(bytes));
        assert(protocol <= 5 ? mc_packet_i32(&packet, 7)
                             : mc_packet_varint(&packet, 7));
        assert(protocol >= 759 ? mc_packet_varint(&packet, 2)
                               : mc_packet_u8(&packet, 2U));
        assert(decode(protocol, "remove_entity_effect", packet.data,
            packet.length, &decoded) == MC_FAMILY_REMOVE_ENTITY_EFFECT);
        assert(decoded.remove_effect.entity_id == 7);
        assert(decoded.remove_effect.effect_id == 2);
        assert_exact(protocol, "remove_entity_effect", packet.data,
            packet.length);

        if (packet_id(protocol, "unload_chunk") >= 0) {
            mc_packet_init(&packet, bytes, sizeof(bytes));
            if (protocol >= 764) {
                assert(mc_packet_i32(&packet, -3));
                assert(mc_packet_i32(&packet, 4));
            } else {
                assert(mc_packet_i32(&packet, 4));
                assert(mc_packet_i32(&packet, -3));
            }
            assert(decode(protocol, "unload_chunk", packet.data,
                packet.length, &decoded) == MC_FAMILY_UNLOAD_CHUNK);
            assert(decoded.unload.chunk_x == 4);
            assert(decoded.unload.chunk_z == -3);
            assert_exact(protocol, "unload_chunk", packet.data,
                packet.length);
        }

        mc_packet_init(&packet, bytes, sizeof(bytes));
        encode_respawn(&packet, protocol);
        assert(decode(protocol, "respawn", packet.data, packet.length,
            &decoded) == MC_FAMILY_RESPAWN);
        assert(decoded.respawn.game_mode == 1);
        if (protocol >= 768) {
            assert(decoded.respawn.has_sea_level);
            assert(decoded.respawn.sea_level == 63);
        }
        assert_exact(protocol, "respawn", packet.data, packet.length);
    }
}

static void encode_chunk(McPacket *packet, int protocol)
{
    static const unsigned char named_empty_compound[] = {
        UINT8_C(0x0a), 0U, 0U, 0U
    };
    static const unsigned char anonymous_empty_compound[] = {
        UINT8_C(0x0a), 0U
    };
    static const unsigned char modern_section[] = {
        0U, 0U, /* non-air block count */
        0U, 0U, 0U, /* singleton block palette and empty packed data */
        0U, 0U, 0U  /* singleton biome palette and empty packed data */
    };
    static const unsigned char fixed_modern_section[] = {
        0U, 0U, /* non-air block count */
        0U, 0U, /* singleton block palette; fixed layout has no long count */
        0U, 0U  /* singleton biome palette; fixed layout has no long count */
    };
    static const unsigned char fluid_fixed_modern_section[] = {
        0U, 0U, /* non-air block count */
        0U, 7U, /* protocol 775+ fluid count */
        0U, 0U, /* singleton block palette */
        0U, 0U  /* singleton biome palette */
    };
    const McBytes named_nbt = {
        named_empty_compound, sizeof(named_empty_compound)
    };
    const McBytes anonymous_nbt = {
        anonymous_empty_compound, sizeof(anonymous_empty_compound)
    };
    const McBytes section = protocol >= 775
        ? (McBytes){fluid_fixed_modern_section,
            sizeof(fluid_fixed_modern_section)}
        : protocol >= 770
            ? (McBytes){fixed_modern_section, sizeof(fixed_modern_section)}
            : (McBytes){modern_section, sizeof(modern_section)};

    assert(mc_packet_i32(packet, 3));
    assert(mc_packet_i32(packet, -2));
    if (protocol <= 5) {
        unsigned char compressed[32];
        static const unsigned char empty = 0U;
        uLongf compressed_size = (uLongf)sizeof(compressed);
        assert(compress2(compressed, &compressed_size, &empty, 0U,
            Z_BEST_SPEED) == Z_OK);
        assert(compressed_size <= (uLongf)INT32_MAX);
        assert(mc_packet_bool(packet, false));
        assert(mc_packet_u16(packet, 0U));
        assert(mc_packet_u16(packet, 0U));
        assert(mc_packet_i32(packet, (int32_t)compressed_size));
        assert(mc_packet_bytes(packet, compressed, (size_t)compressed_size));
        return;
    }
    if (protocol == 47) {
        assert(mc_packet_bool(packet, false));
        assert(mc_packet_u16(packet, 0U));
        assert(mc_packet_varint(packet, 0));
        return;
    }
    if (protocol < 757) {
        if (protocol <= 754) {
            assert(mc_packet_bool(packet, false));
            if (protocol == 735 || protocol == 736) {
                assert(mc_packet_bool(packet, false));
            }
            assert(mc_packet_varint(packet, 0));
        } else {
            assert(mc_packet_varint(packet, 0));
        }
        if (protocol >= 477) assert(mc_packet_nbt(packet, true, &named_nbt));
        if (protocol >= 755) assert(mc_packet_varint(packet, 0));
        assert(mc_packet_varint(packet, 0));
        if (protocol >= 110) assert(mc_packet_varint(packet, 0));
        return;
    }

    if (protocol >= 770) {
        assert(mc_packet_varint(packet, 0));
    } else {
        assert(mc_packet_nbt(packet, protocol < 764,
            protocol < 764 ? &named_nbt : &anonymous_nbt));
    }
    assert(mc_packet_buffer_varint(packet, &section));
    assert(mc_packet_varint(packet, 0));
    if (protocol <= 762) assert(mc_packet_bool(packet, false));
    for (size_t mask = 0U; mask < 4U; ++mask) {
        assert(mc_packet_varint(packet, 0));
    }
    assert(mc_packet_varint(packet, 0));
    assert(mc_packet_varint(packet, 0));
}

/* 26.3 (777) light masks are BitSet byte arrays: a non-empty trimmed mask
 * decodes, an untrimmed one (trailing zero byte) is rejected in strict mode,
 * and the 776 long-array reading of the same bytes does not apply. */
static void test_777_light_masks(void)
{
    static const unsigned char section[] = {0U, 0U, 0U, 7U, 0U, 0U, 0U, 0U};
    for (int trailing = 0; trailing <= 1; ++trailing) {
        unsigned char bytes[2400];
        McPacket packet;
        mc_packet_init(&packet, bytes, sizeof(bytes));
        assert(mc_packet_i32(&packet, 3) && mc_packet_i32(&packet, -2));
        assert(mc_packet_varint(&packet, 0)); /* registry heightmaps */
        assert(mc_packet_buffer_varint(&packet, &(McBytes){section, sizeof(section)}));
        assert(mc_packet_varint(&packet, 0)); /* block entities */
        assert(mc_packet_varint(&packet, trailing ? 2 : 1)); /* sky mask */
        assert(mc_packet_u8(&packet, 0x02U));
        if (trailing) assert(mc_packet_u8(&packet, 0x00U));
        for (int mask = 0; mask < 3; ++mask) assert(mc_packet_varint(&packet, 0));
        unsigned char light[2048];
        memset(light, 0xff, sizeof(light));
        assert(mc_packet_varint(&packet, 1));
        assert(mc_packet_buffer_varint(&packet, &(McBytes){light, sizeof(light)}));
        assert(mc_packet_varint(&packet, 0));
        assert(!packet.failed);
        EnvelopeStorage decoded;
        McPacketFamily family = MC_FAMILY_UNKNOWN;
        McError error;
        const int result = mc_decode_packet(777, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND,
            packet_id(777, "map_chunk"), packet.data, packet.length,
            MC_DECODE_STRICT, &decoded, sizeof(decoded), &family, &error);
        assert((result == 0) == (trailing == 0));
        if (result == 0) assert(decoded.chunk.sky_light_count == 1U);
    }
}

static void test_chunk_envelopes_and_sections(void)
{
    size_t protocol_count = 0U;
    const int *protocols = mc_supported_protocols(&protocol_count);
    for (size_t index = 0U; index < protocol_count; ++index) {
        const int protocol = protocols[index];
        unsigned char bytes[512];
        McPacket packet;
        EnvelopeStorage decoded;
        mc_packet_init(&packet, bytes, sizeof(bytes));
        encode_chunk(&packet, protocol);
        assert(decode(protocol, "map_chunk", packet.data, packet.length,
            &decoded) == MC_FAMILY_MAP_CHUNK);
        assert(decoded.chunk.chunk_x == 3);
        assert(decoded.chunk.chunk_z == -2);
        assert(decoded.chunk.block_entity_count == 0U);
        assert(decoded.chunk.sky_light_count == 0U);
        assert(decoded.chunk.block_light_count == 0U);
        assert_exact(protocol, "map_chunk", packet.data, packet.length);

        if (protocol >= 757) {
            assert(decoded.chunk.ground_up);
            McChunkSectionIterator iterator;
            McChunkSectionView section;
            int32_t state_id = -1;
            assert(mc_chunk_section_iterator_init(&decoded.chunk, protocol,
                1U, &iterator));
            assert(mc_chunk_section_iterator_next(&iterator, &section));
            assert(section.non_air_block_count == 0U);
            assert(section.has_fluid_count == (protocol >= 775));
            assert(section.fluid_count == (protocol >= 775 ? 7U : 0U));
            assert(section.block_palette_count == 1U);
            assert(section.biome_palette_count == 1U);
            assert(mc_chunk_section_block_state(&section, 0U, &state_id));
            assert(state_id == 0);
            assert(!mc_chunk_section_iterator_next(&iterator, &section));
        } else if (protocol < 107) {
            McChunkSectionIterator iterator;
            McChunkSectionView section;
            McError error;
            size_t scratch_size = SIZE_MAX;
            assert(!mc_chunk_section_iterator_init(&decoded.chunk, protocol,
                0U, &iterator));
            /* The empty non-ground-up fixture is a valid zero-section legacy
             * column, so it needs no scratch even before inflating. */
            assert(decoded.chunk.add_section_mask == 0U);
            assert(mc_chunk_legacy_scratch_size(&decoded.chunk, protocol,
                MC_CHUNK_SKY_LIGHT_AUTO, &scratch_size));
            assert(scratch_size == 0U);
            assert(mc_chunk_section_iterator_init_legacy(&decoded.chunk,
                protocol, MC_CHUNK_SKY_LIGHT_AUTO, NULL, 0U, &iterator,
                &error));
            assert(error.code == MC_ERROR_NONE);
            assert(iterator.legacy && iterator.remaining == 0U);
            assert(!mc_chunk_section_iterator_next(&iterator, &section));
            assert(mc_reader_finish(&iterator.reader));
        } else {
            McChunkSectionIterator iterator;
            assert(mc_chunk_section_iterator_init(&decoded.chunk, protocol,
                0U, &iterator));
            assert(iterator.remaining == 0U);
            assert(mc_reader_finish(&iterator.reader));
        }
    }
}

static void test_indirect_chunk_palette_indexing(void)
{
    size_t protocol_count = 0U;
    const int *protocols = mc_supported_protocols(&protocol_count);
    for (size_t protocol_index = 0U; protocol_index < protocol_count;
         ++protocol_index) {
        const int protocol = protocols[protocol_index];
        if (protocol < 757) continue;

        unsigned char bytes[4096];
        McPacket packet;
        mc_packet_init(&packet, bytes, sizeof(bytes));
        assert(mc_packet_u16(&packet, 1U));
        if (protocol >= 775) assert(mc_packet_u16(&packet, 0U));
        assert(mc_packet_u8(&packet, 4U));
        assert(mc_packet_varint(&packet, 2));
        assert(mc_packet_varint(&packet, 85));
        assert(mc_packet_varint(&packet, 30417));
        if (protocol < 770) assert(mc_packet_varint(&packet, 256));
        for (uint32_t word = 0U; word < 256U; ++word) {
            assert(mc_packet_u64(&packet, word == 0U ? UINT64_C(0x10) : 0U));
        }
        assert(mc_packet_u8(&packet, 0U));
        assert(mc_packet_varint(&packet, 39));
        if (protocol < 770) assert(mc_packet_varint(&packet, 0));

        const McChunkEnvelope chunk = {
            .chunk_data = {packet.data, packet.length},
        };
        McChunkSectionIterator iterator;
        McChunkSectionView section;
        int32_t state_id = -1;
        assert(mc_chunk_section_iterator_init(&chunk, protocol, 1U, &iterator));
        assert(mc_chunk_section_iterator_next(&iterator, &section));
        assert(section.block_palette_count == 2U);
        assert(mc_chunk_section_block_state(&section, 0U, &state_id));
        assert(state_id == 85);
        assert(mc_chunk_section_block_state(&section, 1U, &state_id));
        assert(state_id == 30417);
        assert(iterator.remaining == 0U);
        assert(mc_reader_finish(&iterator.reader));
    }
}

/* One 1.21.5+ (fixed storage, fluid count) section whose block states use the
 * direct palette: no palette entries, 1024 longs of padded values. Only the
 * first word is non-zero. */
static void encode_direct_block_section(McPacket *packet, uint8_t bits,
    uint64_t first_word)
{
    assert(mc_packet_u16(packet, 4096U));
    assert(mc_packet_u16(packet, 0U));
    assert(mc_packet_u8(packet, bits));
    for (uint32_t word = 0U; word < 1024U; ++word) {
        assert(mc_packet_u64(packet, word == 0U ? first_word : 0U));
    }
    assert(mc_packet_u8(packet, 0U));
    assert(mc_packet_varint(packet, 39));
}

/* 26.3 (777) has 35723 block states, so its direct block palette is 16 bits
 * wide (ViaVersion 5.12.3 sizes it as ceilLog2 of the mapped state count;
 * PacketEvents 2.15.0 GlobalPalette.BITS_PER_ENTRY = 16). 26.2 (776) has
 * 32366 states and stays at 15 bits. */
static void test_777_direct_block_palette(void)
{
    static unsigned char bytes[8448];
    McPacket packet;
    McChunkSectionIterator iterator;
    McChunkSectionView section;
    int32_t state_id = -1;

    mc_packet_init(&packet, bytes, sizeof(bytes));
    encode_direct_block_section(&packet, 16U,
        (UINT64_C(32768) << 16U) | UINT64_C(35722));
    McChunkEnvelope chunk = {.chunk_data = {packet.data, packet.length}};
    assert(mc_chunk_section_iterator_init(&chunk, 777, 1U, &iterator));
    assert(mc_chunk_section_iterator_next(&iterator, &section));
    assert(section.block_bits_per_entry == 16U);
    assert(section.block_palette_count == 0U);
    assert(section.block_long_count == 1024U);
    assert(mc_chunk_section_block_state(&section, 0U, &state_id)
        && state_id == 35722);
    assert(mc_chunk_section_block_state(&section, 1U, &state_id)
        && state_id == 32768);
    assert(mc_chunk_section_block_state(&section, 4U, &state_id)
        && state_id == 0);
    assert(mc_reader_finish(&iterator.reader));

    /* 776 tops out at 15 bits: the same section is rejected... */
    assert(mc_chunk_section_iterator_init(&chunk, 776, 1U, &iterator));
    assert(!mc_chunk_section_iterator_next(&iterator, &section));

    /* ...and its own 15-bit direct section still decodes. */
    mc_packet_init(&packet, bytes, sizeof(bytes));
    encode_direct_block_section(&packet, 15U,
        (UINT64_C(1) << 15U) | UINT64_C(32365));
    chunk = (McChunkEnvelope){.chunk_data = {packet.data, packet.length}};
    assert(mc_chunk_section_iterator_init(&chunk, 776, 1U, &iterator));
    assert(mc_chunk_section_iterator_next(&iterator, &section));
    assert(section.block_bits_per_entry == 15U);
    assert(mc_chunk_section_block_state(&section, 0U, &state_id)
        && state_id == 32365);
    assert(mc_chunk_section_block_state(&section, 1U, &state_id)
        && state_id == 1);
    assert(mc_reader_finish(&iterator.reader));

    /* 17 bits is past the 26.3 global palette. */
    mc_packet_init(&packet, bytes, sizeof(bytes));
    encode_direct_block_section(&packet, 17U, 0U);
    chunk = (McChunkEnvelope){.chunk_data = {packet.data, packet.length}};
    assert(mc_chunk_section_iterator_init(&chunk, 777, 1U, &iterator));
    assert(!mc_chunk_section_iterator_next(&iterator, &section));
}

static bool bytes_equal_value(McBytes bytes, unsigned char value)
{
    for (size_t index = 0U; index < bytes.size; ++index) {
        if (bytes.data[index] != value) return false;
    }
    return true;
}

static void test_legacy_chunk_section_views(void)
{
    size_t protocol_count = 0U;
    const int *protocols = mc_supported_protocols(&protocol_count);
    for (size_t protocol_index = 0U; protocol_index < protocol_count;
         ++protocol_index) {
        const int protocol = protocols[protocol_index];
        if (protocol < 107 || protocol >= 757) continue;

        unsigned char bytes[8192];
        McPacket packet;
        mc_packet_init(&packet, bytes, sizeof(bytes));
        if (protocol >= 477) assert(mc_packet_u16(&packet, 1U));
        assert(mc_packet_u8(&packet, 5U));
        assert(mc_packet_varint(&packet, 2));
        assert(mc_packet_varint(&packet, 85));
        assert(mc_packet_varint(&packet, 30417));

        const bool padded = protocol >= 735;
        const uint32_t long_count = padded ? 342U : 320U;
        assert(mc_packet_varint(&packet, (int32_t)long_count));
        for (uint32_t word = 0U; word < long_count; ++word) {
            const uint64_t packed = padded
                ? (word == 1U ? UINT64_C(1) : UINT64_C(0))
                : (word == 0U ? UINT64_C(1) << 60U : UINT64_C(0));
            assert(mc_packet_u64(&packet, packed));
        }
        if (protocol <= 404) {
            unsigned char block_light[2048] = {0};
            unsigned char sky_light[2048];
            memset(sky_light, 0xff, sizeof(sky_light));
            assert(mc_packet_bytes(&packet, block_light, sizeof(block_light)));
            assert(mc_packet_bytes(&packet, sky_light, sizeof(sky_light)));
        }

        const McChunkEnvelope chunk = {
            .chunk_data = {packet.data, packet.length},
        };
        McChunkSectionIterator iterator;
        McChunkSectionView section;
        int32_t state_id = -1;
        assert(mc_chunk_section_iterator_init(&chunk, protocol, 1U, &iterator));
        assert(mc_chunk_section_iterator_next(&iterator, &section));
        assert(section.has_non_air_block_count == (protocol >= 477));
        assert(section.non_air_block_count == (protocol >= 477 ? 1U : 0U));
        assert(section.block_storage_padded == padded);
        assert(section.block_bits_per_entry == 5U);
        assert(section.block_palette_count == 2U);
        assert(section.biome_palette_count == 0U);
        assert(section.has_block_light == (protocol <= 404));
        assert(section.has_sky_light == (protocol <= 404));
        assert(section.block_light.size == (protocol <= 404 ? 2048U : 0U));
        assert(section.sky_light.size == (protocol <= 404 ? 2048U : 0U));
        assert(bytes_equal_value(section.block_light, 0U));
        assert(bytes_equal_value(section.sky_light,
            protocol <= 404 ? UINT8_C(0xff) : 0U));
        assert(mc_chunk_section_block_state(&section, 0U, &state_id));
        assert(state_id == 85);
        assert(mc_chunk_section_block_state(&section, 12U, &state_id));
        assert(state_id == 30417);
        assert(mc_chunk_section_block_state(&section, 13U, &state_id));
        assert(state_id == 85);
        assert(iterator.remaining == 0U);
        assert(mc_reader_finish(&iterator.reader));
    }
}

/* ---- 1.7/1.8 (protocols 4, 5, 47) chunk sections and map_chunk_bulk ---- */

enum {
    LEGACY_TEST_CAPACITY = 64 * 1024
};

static unsigned char legacy_raw[LEGACY_TEST_CAPACITY];
static unsigned char legacy_payload[LEGACY_TEST_CAPACITY];
static unsigned char legacy_compressed[LEGACY_TEST_CAPACITY];
static unsigned char legacy_scratch[MC_MAX_LEGACY_CHUNK_DATA_SIZE];

static void put_u16le(unsigned char *bytes, uint32_t value)
{
    bytes[0] = (unsigned char)(value & 0xffU);
    bytes[1] = (unsigned char)(value >> 8U);
}

static void set_nibble(unsigned char *array, uint32_t index, uint32_t value)
{
    unsigned char *byte = &array[index >> 1U];
    *byte = (index & 1U) != 0U
        ? (unsigned char)((*byte & 0x0fU) | (value << 4U))
        : (unsigned char)((*byte & 0xf0U) | value);
}

static size_t legacy_compress(const unsigned char *data, size_t size)
{
    uLongf compressed_size = (uLongf)sizeof(legacy_compressed);
    assert(compress2(legacy_compressed, &compressed_size, data, (uLong)size,
        Z_BEST_SPEED) == Z_OK);
    return (size_t)compressed_size;
}

static int32_t state_at(const McChunkSectionView *section, uint32_t index)
{
    int32_t state = -1;
    assert(mc_chunk_section_block_state(section, index, &state));
    return state;
}

static void assert_biome_tail(McChunkSectionIterator *iterator, bool present,
    unsigned char value)
{
    McBytes biomes;
    assert(mc_reader_remaining(&iterator->reader) == (present ? 256U : 0U));
    assert(mc_reader_bytes(&iterator->reader, present ? 256U : 0U, &biomes));
    assert(bytes_equal_value(biomes, value));
    assert(mc_reader_finish(&iterator->reader));
}

/* 1.8: sections 1 and 3 of the primary bitmask; all u16 blocks, then all
 * block light, then all sky light, then biomes. */
static size_t build_legacy18_column(unsigned char *data, bool sky_light,
    bool ground_up)
{
    memset(data, 0, 2U * 12288U + 256U);
    put_u16le(data, 16U);                      /* stone */
    put_u16le(data + 4095U * 2U, 574U);        /* red wool, id 35 meta 14 */
    put_u16le(data + 8192U + 0x123U * 2U, 65535U);
    size_t offset = 2U * 8192U;
    memset(data + offset, 0x11, 2048U);
    memset(data + offset + 2048U, 0x22, 2048U);
    offset += 4096U;
    if (sky_light) {
        memset(data + offset, 0x33, 2048U);
        memset(data + offset + 2048U, 0x44, 2048U);
        offset += 4096U;
    }
    if (ground_up) {
        memset(data + offset, 7, 256U);
        offset += 256U;
    }
    return offset;
}

static void check_legacy18_sections(McChunkSectionIterator *iterator,
    bool sky_light, bool ground_up)
{
    McChunkSectionView section;
    int32_t state = -1;
    assert(iterator->legacy && iterator->remaining == 2U);
    assert(iterator->legacy_sky_light == sky_light);
    assert(mc_chunk_section_iterator_next(iterator, &section));
    assert(section.format == MC_CHUNK_SECTION_LEGACY_U16);
    assert(section.section_y == 1U);
    assert(section.legacy_blocks.size == 8192U);
    assert(section.legacy_metadata.size == 0U && !section.has_legacy_add);
    assert(section.block_bits_per_entry == 0U);
    assert(section.block_palette_count == 0U && section.encoded.size == 0U);
    assert(section.has_block_light && section.block_light.size == 2048U);
    assert(bytes_equal_value(section.block_light, 0x11));
    assert(section.has_sky_light == sky_light);
    assert(section.sky_light.size == (sky_light ? 2048U : 0U));
    if (sky_light) assert(bytes_equal_value(section.sky_light, 0x33));
    assert(state_at(&section, 0U) == 16);
    assert(state_at(&section, 1U) == 0);
    assert(state_at(&section, 4095U) == 574);
    assert(!mc_chunk_section_block_state(&section, 4096U, &state));
    assert(mc_chunk_section_iterator_next(iterator, &section));
    assert(section.section_y == 3U);
    assert(bytes_equal_value(section.block_light, 0x22));
    if (sky_light) assert(bytes_equal_value(section.sky_light, 0x44));
    assert(state_at(&section, 0x123U) == 65535);
    assert(state_at(&section, 0x124U) == 0);
    assert(!mc_chunk_section_iterator_next(iterator, &section));
    assert_biome_tail(iterator, ground_up, 7);
}

static void test_legacy18_chunk_sections(void)
{
    for (int variant = 0; variant < 4; ++variant) {
        const bool sky_light = (variant & 1) != 0;
        const bool ground_up = (variant & 2) != 0;
        const size_t size = build_legacy18_column(legacy_raw, sky_light,
            ground_up);
        McPacket packet;
        mc_packet_init(&packet, legacy_payload, sizeof(legacy_payload));
        assert(mc_packet_i32(&packet, 5) && mc_packet_i32(&packet, -6));
        assert(mc_packet_bool(&packet, ground_up));
        assert(mc_packet_u16(&packet, 0x000aU));
        assert(mc_packet_buffer_varint(&packet,
            &(McBytes){legacy_raw, size}));
        EnvelopeStorage decoded;
        assert(decode(47, "map_chunk", packet.data, packet.length, &decoded)
            == MC_FAMILY_MAP_CHUNK);
        const McChunkEnvelope chunk = decoded.chunk;
        assert(chunk.section_mask == 0x000aU && chunk.add_section_mask == 0U);
        assert(chunk.ground_up == ground_up);

        size_t scratch_size = SIZE_MAX;
        assert(mc_chunk_legacy_scratch_size(&chunk, 47,
            MC_CHUNK_SKY_LIGHT_AUTO, &scratch_size));
        assert(scratch_size == 0U);

        const McChunkSkyLight exact = sky_light
            ? MC_CHUNK_SKY_LIGHT_PRESENT : MC_CHUNK_SKY_LIGHT_ABSENT;
        const McChunkSkyLight wrong = sky_light
            ? MC_CHUNK_SKY_LIGHT_ABSENT : MC_CHUNK_SKY_LIGHT_PRESENT;
        McChunkSectionIterator iterator;
        McError error;
        assert(mc_chunk_section_iterator_init_legacy(&chunk, 47,
            MC_CHUNK_SKY_LIGHT_AUTO, NULL, 0U, &iterator, &error));
        assert(error.code == MC_ERROR_NONE);
        assert(iterator.legacy_data.data == chunk.chunk_data.data);
        check_legacy18_sections(&iterator, sky_light, ground_up);
        assert(mc_chunk_section_iterator_init_legacy(&chunk, 47, exact,
            NULL, 0U, &iterator, NULL));
        check_legacy18_sections(&iterator, sky_light, ground_up);
        assert(!mc_chunk_section_iterator_init_legacy(&chunk, 47, wrong,
            NULL, 0U, &iterator, &error));
        assert(error.code == MC_ERROR_INVALID_LENGTH);

        /* Every truncated prefix fails with the exact sky-light layout. With
         * AUTO the only accepted prefix of the sky-light column is the
         * complete sky-less layout (2 * 10240 + biomes), never a partial one. */
        const size_t skyless = 2U * 10240U + (ground_up ? 256U : 0U);
        for (size_t prefix = 0U; prefix < size; ++prefix) {
            McChunkEnvelope truncated = chunk;
            truncated.chunk_data.size = prefix;
            McChunkSectionIterator before;
            memset(&before, 0xa5, sizeof(before));
            iterator = before;
            assert(!mc_chunk_section_iterator_init_legacy(&truncated, 47,
                exact, NULL, 0U, &iterator, &error));
            assert(error.code == MC_ERROR_INVALID_LENGTH);
            assert(memcmp(&iterator, &before, sizeof(iterator)) == 0);
            assert(mc_chunk_section_iterator_init_legacy(&truncated, 47,
                MC_CHUNK_SKY_LIGHT_AUTO, NULL, 0U, &iterator, NULL)
                == (sky_light && prefix == skyless));
        }
        /* legacy_raw still holds the column; append one trailing byte. */
        legacy_raw[size] = 0U;
        McChunkEnvelope extended = chunk;
        extended.chunk_data = (McBytes){legacy_raw, size + 1U};
        assert(!mc_chunk_section_iterator_init_legacy(&extended, 47,
            MC_CHUNK_SKY_LIGHT_AUTO, NULL, 0U, &iterator, &error));
        assert(error.code == MC_ERROR_INVALID_LENGTH);

        McChunkEnvelope flipped = chunk;
        flipped.ground_up = !ground_up;
        assert(!mc_chunk_section_iterator_init_legacy(&flipped, 47,
            MC_CHUNK_SKY_LIGHT_AUTO, NULL, 0U, &iterator, &error));
        assert(error.code == MC_ERROR_INVALID_LENGTH);
    }
}

/* 1.7 (after inflating): sections 0 and 2, add array only for section 2.
 * All block IDs, all metadata, all block light, all sky light, add, biomes. */
static size_t build_legacy17_column(unsigned char *data, bool sky_light)
{
    const size_t size = 2U * 4096U + 2U * 2048U + 2U * 2048U
        + (sky_light ? 2U * 2048U : 0U) + 2048U + 256U;
    memset(data, 0, size);
    unsigned char *ids = data;
    unsigned char *metadata = ids + 2U * 4096U;
    unsigned char *block_light = metadata + 2U * 2048U;
    unsigned char *sky = block_light + 2U * 2048U;
    unsigned char *add = sky + (sky_light ? 2U * 2048U : 0U);
    unsigned char *biomes = add + 2048U;
    ids[0] = 1U;                                    /* stone */
    ids[1] = 35U;
    set_nibble(metadata, 1U, 14U);                  /* red wool */
    ids[4096U + 2U] = 0x34U;
    set_nibble(add, 2U, 1U);
    set_nibble(metadata + 2048U, 2U, 5U);           /* id 0x134 meta 5 */
    ids[4096U + 3U] = 0xffU;
    set_nibble(add, 3U, 0xfU);
    set_nibble(metadata + 2048U, 3U, 0xfU);         /* id 0xfff meta 15 */
    memset(block_light, 0x11, 2048U);
    memset(block_light + 2048U, 0x22, 2048U);
    if (sky_light) {
        memset(sky, 0x33, 2048U);
        memset(sky + 2048U, 0x44, 2048U);
    }
    memset(biomes, 9, 256U);
    assert((size_t)(biomes + 256U - data) == size);
    return size;
}

static void check_legacy17_sections(McChunkSectionIterator *iterator,
    bool sky_light)
{
    McChunkSectionView section;
    assert(iterator->legacy && iterator->remaining == 2U);
    assert(mc_chunk_section_iterator_next(iterator, &section));
    assert(section.format == MC_CHUNK_SECTION_LEGACY_NIBBLE);
    assert(section.section_y == 0U);
    assert(section.legacy_blocks.size == 4096U);
    assert(section.legacy_metadata.size == 2048U);
    assert(!section.has_legacy_add && section.legacy_add.size == 0U);
    assert(bytes_equal_value(section.block_light, 0x11));
    assert(section.has_sky_light == sky_light);
    if (sky_light) assert(bytes_equal_value(section.sky_light, 0x33));
    assert(state_at(&section, 0U) == 16);
    assert(state_at(&section, 1U) == (35 << 4 | 14));
    assert(state_at(&section, 2U) == 0);
    assert(mc_chunk_section_iterator_next(iterator, &section));
    assert(section.section_y == 2U);
    assert(section.has_legacy_add && section.legacy_add.size == 2048U);
    assert(bytes_equal_value(section.block_light, 0x22));
    if (sky_light) assert(bytes_equal_value(section.sky_light, 0x44));
    assert(state_at(&section, 2U) == (0x134 << 4 | 5));
    assert(state_at(&section, 3U) == 65535);
    assert(state_at(&section, 4U) == 0);
    assert(!mc_chunk_section_iterator_next(iterator, &section));
    assert_biome_tail(iterator, true, 9);
}

static McChunkEnvelope legacy17_envelope(int protocol, size_t compressed_size)
{
    McPacket packet;
    mc_packet_init(&packet, legacy_payload, sizeof(legacy_payload));
    assert(mc_packet_i32(&packet, -1) && mc_packet_i32(&packet, 2));
    assert(mc_packet_bool(&packet, true));
    assert(mc_packet_u16(&packet, 0x0005U));
    assert(mc_packet_u16(&packet, 0x0004U));
    assert(mc_packet_i32(&packet, (int32_t)compressed_size));
    assert(mc_packet_bytes(&packet, legacy_compressed, compressed_size));
    EnvelopeStorage decoded;
    assert(decode(protocol, "map_chunk", packet.data, packet.length, &decoded)
        == MC_FAMILY_MAP_CHUNK);
    assert(packet.length < 2048U);
    assert_exact(protocol, "map_chunk", packet.data, packet.length);
    assert(decoded.chunk.section_mask == 0x0005U);
    assert(decoded.chunk.add_section_mask == 0x0004U);
    assert(decoded.chunk.ignore_old_data); /* historical add-mask flag */
    return decoded.chunk;
}

static void test_legacy17_chunk_sections(void)
{
    static const int protocols[] = {4, 5};
    for (size_t index = 0U; index < 2U; ++index) {
        const int protocol = protocols[index];
        for (int sky = 0; sky <= 1; ++sky) {
            const bool sky_light = sky != 0;
            const size_t size = build_legacy17_column(legacy_raw, sky_light);
            const size_t compressed_size = legacy_compress(legacy_raw, size);
            const McChunkEnvelope chunk = legacy17_envelope(protocol,
                compressed_size);

            size_t automatic = 0U;
            size_t absent = 0U;
            size_t present = 0U;
            assert(mc_chunk_legacy_scratch_size(&chunk, protocol,
                MC_CHUNK_SKY_LIGHT_AUTO, &automatic));
            assert(mc_chunk_legacy_scratch_size(&chunk, protocol,
                MC_CHUNK_SKY_LIGHT_ABSENT, &absent));
            assert(mc_chunk_legacy_scratch_size(&chunk, protocol,
                MC_CHUNK_SKY_LIGHT_PRESENT, &present));
            assert(absent == 18688U && present == 22784U);
            assert(automatic == present);

            McChunkSectionIterator iterator;
            McError error;
            assert(mc_chunk_section_iterator_init_legacy(&chunk, protocol,
                MC_CHUNK_SKY_LIGHT_AUTO, legacy_scratch,
                sizeof(legacy_scratch), &iterator, &error));
            assert(error.code == MC_ERROR_NONE);
            assert(iterator.legacy_data.data == legacy_scratch);
            assert(iterator.legacy_data.size == size);
            check_legacy17_sections(&iterator, sky_light);
            const McChunkSkyLight exact = sky_light
                ? MC_CHUNK_SKY_LIGHT_PRESENT : MC_CHUNK_SKY_LIGHT_ABSENT;
            const size_t exact_size = sky_light ? present : absent;
            assert(mc_chunk_section_iterator_init_legacy(&chunk, protocol,
                exact, legacy_scratch, exact_size, &iterator, NULL));
            check_legacy17_sections(&iterator, sky_light);

            /* Scratch is caller-owned and bounded before inflating. */
            assert(!mc_chunk_section_iterator_init_legacy(&chunk, protocol,
                exact, legacy_scratch, exact_size - 1U, &iterator, &error));
            assert(error.code == MC_ERROR_BUFFER_LIMIT);
            assert(!mc_chunk_section_iterator_init_legacy(&chunk, protocol,
                exact, NULL, exact_size, &iterator, &error));
            assert(error.code == MC_ERROR_BUFFER_LIMIT);
            /* A sky-light stream is too large for the sky-less layout; a
             * sky-less stream is too short for the sky-light layout. */
            assert(!mc_chunk_section_iterator_init_legacy(&chunk, protocol,
                sky_light ? MC_CHUNK_SKY_LIGHT_ABSENT
                    : MC_CHUNK_SKY_LIGHT_PRESENT,
                legacy_scratch, sizeof(legacy_scratch), &iterator, &error));
            assert(error.code == (sky_light
                ? MC_ERROR_DECOMPRESSED_TOO_LARGE : MC_ERROR_INVALID_LENGTH));

            /* Every truncated compressed prefix is rejected. */
            for (size_t prefix = 0U; prefix < compressed_size; ++prefix) {
                McChunkEnvelope truncated = chunk;
                truncated.chunk_data.size = prefix;
                assert(!mc_chunk_section_iterator_init_legacy(&truncated,
                    protocol, MC_CHUNK_SKY_LIGHT_AUTO, legacy_scratch,
                    sizeof(legacy_scratch), &iterator, &error));
                assert(error.code != MC_ERROR_NONE);
            }
            /* Trailing bytes after the zlib stream are rejected. */
            legacy_compressed[compressed_size] = 0U;
            McChunkEnvelope trailing = chunk;
            trailing.chunk_data = (McBytes){legacy_compressed,
                compressed_size + 1U};
            assert(!mc_chunk_section_iterator_init_legacy(&trailing, protocol,
                MC_CHUNK_SKY_LIGHT_AUTO, legacy_scratch,
                sizeof(legacy_scratch), &iterator, &error));
            assert(error.code == MC_ERROR_ZLIB);
        }

        /* Every truncated inflated layout, and one trailing inflated byte,
         * is rejected. AUTO accepts only the complete sky-less layout. */
        const size_t size = build_legacy17_column(legacy_raw, true);
        McChunkEnvelope chunk = {
            .ground_up = true,
            .section_mask = 0x0005U,
            .section_mask_word_count = 1U,
            .add_section_mask = 0x0004U,
        };
        for (size_t prefix = 0U; prefix <= size + 1U; ++prefix) {
            if (prefix == size) continue;
            chunk.chunk_data = (McBytes){legacy_compressed,
                legacy_compress(legacy_raw, prefix)};
            McChunkSectionIterator iterator;
            McError error;
            assert(!mc_chunk_section_iterator_init_legacy(&chunk, protocol,
                MC_CHUNK_SKY_LIGHT_PRESENT, legacy_scratch,
                sizeof(legacy_scratch), &iterator, &error));
            assert(error.code == (prefix > size
                ? MC_ERROR_DECOMPRESSED_TOO_LARGE : MC_ERROR_INVALID_LENGTH));
            assert(mc_chunk_section_iterator_init_legacy(&chunk, protocol,
                MC_CHUNK_SKY_LIGHT_AUTO, legacy_scratch,
                sizeof(legacy_scratch), &iterator, NULL)
                == (prefix == 18688U));
        }
    }
}

static void test_legacy_chunk_hostile_inputs(void)
{
    static const unsigned char empty_section_data[1] = {0U};
    McChunkEnvelope chunk = {
        .ground_up = false,
        .section_mask = 0x0001U,
        .section_mask_word_count = 1U,
        .chunk_data = {empty_section_data, 0U},
    };
    McChunkSectionIterator iterator;
    McChunkSectionView section;
    McError error;
    size_t scratch_size = 0U;

    /* Masks wider than the 16 legacy sections, foreign add masks and add
     * bits without block data never reach any multiplication or inflate. */
    const uint64_t masks[] = {
        UINT64_C(0x10000), UINT64_C(0xffffffff), UINT64_MAX
    };
    for (size_t index = 0U; index < sizeof(masks) / sizeof(masks[0]);
         ++index) {
        chunk.section_mask = masks[index];
        assert(!mc_chunk_legacy_scratch_size(&chunk, 47,
            MC_CHUNK_SKY_LIGHT_AUTO, &scratch_size));
        assert(!mc_chunk_section_iterator_init_legacy(&chunk, 47,
            MC_CHUNK_SKY_LIGHT_AUTO, NULL, 0U, &iterator, &error));
        assert(error.code == MC_ERROR_INVALID_PACKET_BODY);
        assert(!mc_chunk_section_iterator_init_legacy(&chunk, 5,
            MC_CHUNK_SKY_LIGHT_AUTO, legacy_scratch, sizeof(legacy_scratch),
            &iterator, &error));
        assert(error.code == MC_ERROR_INVALID_PACKET_BODY);
    }
    chunk.section_mask = 0x0001U;
    chunk.add_section_mask = 0x0001U;
    assert(!mc_chunk_section_iterator_init_legacy(&chunk, 47,
        MC_CHUNK_SKY_LIGHT_AUTO, NULL, 0U, &iterator, &error));
    assert(error.code == MC_ERROR_INVALID_PACKET_BODY);
    chunk.add_section_mask = 0x0002U;
    assert(!mc_chunk_legacy_scratch_size(&chunk, 4, MC_CHUNK_SKY_LIGHT_AUTO,
        &scratch_size));
    assert(!mc_chunk_section_iterator_init_legacy(&chunk, 4,
        MC_CHUNK_SKY_LIGHT_AUTO, legacy_scratch, sizeof(legacy_scratch),
        &iterator, &error));
    assert(error.code == MC_ERROR_INVALID_PACKET_BODY);
    chunk.add_section_mask = 0U;

    /* All 16 sections plus every add array is the bounded maximum. */
    chunk.section_mask = 0xffffU;
    chunk.add_section_mask = 0xffffU;
    chunk.ground_up = true;
    assert(mc_chunk_legacy_scratch_size(&chunk, 4, MC_CHUNK_SKY_LIGHT_AUTO,
        &scratch_size));
    assert(scratch_size == MC_MAX_LEGACY_CHUNK_DATA_SIZE);
    /* A full mask over a tiny payload is a length error, not a read. */
    chunk.add_section_mask = 0U;
    chunk.chunk_data.size = 1U;
    assert(!mc_chunk_section_iterator_init_legacy(&chunk, 47,
        MC_CHUNK_SKY_LIGHT_AUTO, NULL, 0U, &iterator, &error));
    assert(error.code == MC_ERROR_INVALID_LENGTH);
    /* A zlib bomb for the declared masks stops at the bounded layout. */
    memset(legacy_raw, 0, sizeof(legacy_raw));
    chunk.section_mask = 0x0001U;
    chunk.chunk_data = (McBytes){legacy_compressed,
        legacy_compress(legacy_raw, sizeof(legacy_raw))};
    assert(!mc_chunk_section_iterator_init_legacy(&chunk, 4,
        MC_CHUNK_SKY_LIGHT_AUTO, legacy_scratch, sizeof(legacy_scratch),
        &iterator, &error));
    assert(error.code == MC_ERROR_DECOMPRESSED_TOO_LARGE);
    chunk.chunk_data = (McBytes){legacy_raw, 4U};
    assert(!mc_chunk_section_iterator_init_legacy(&chunk, 4,
        MC_CHUNK_SKY_LIGHT_AUTO, legacy_scratch, sizeof(legacy_scratch),
        &iterator, &error));
    assert(error.code == MC_ERROR_ZLIB);

    /* Arguments and protocols outside the legacy releases. */
    chunk.chunk_data = (McBytes){NULL, 0U};
    chunk.section_mask = 0U;
    chunk.ground_up = false;
    assert(mc_chunk_section_iterator_init_legacy(&chunk, 47,
        MC_CHUNK_SKY_LIGHT_AUTO, NULL, 0U, &iterator, &error));
    assert(!mc_chunk_section_iterator_next(&iterator, &section));
    assert(!mc_chunk_section_iterator_init_legacy(&chunk, 47,
        (McChunkSkyLight)7, NULL, 0U, &iterator, &error));
    assert(error.code == MC_ERROR_INVALID_ARGUMENT);
    assert(!mc_chunk_section_iterator_init_legacy(NULL, 47,
        MC_CHUNK_SKY_LIGHT_AUTO, NULL, 0U, &iterator, &error));
    assert(error.code == MC_ERROR_INVALID_ARGUMENT);
    assert(!mc_chunk_section_iterator_init_legacy(&chunk, 47,
        MC_CHUNK_SKY_LIGHT_AUTO, NULL, 0U, NULL, &error));
    assert(!mc_chunk_legacy_scratch_size(&chunk, 47, MC_CHUNK_SKY_LIGHT_AUTO,
        NULL));
    static const int modern[] = {0, 6, 46, 48, 107, 340, 757, 777};
    for (size_t index = 0U; index < sizeof(modern) / sizeof(modern[0]);
         ++index) {
        assert(!mc_chunk_legacy_scratch_size(&chunk, modern[index],
            MC_CHUNK_SKY_LIGHT_AUTO, &scratch_size));
        assert(!mc_chunk_section_iterator_init_legacy(&chunk, modern[index],
            MC_CHUNK_SKY_LIGHT_AUTO, NULL, 0U, &iterator, &error));
        assert(error.code == MC_ERROR_UNSUPPORTED_PROTOCOL);
        assert(error.protocol == modern[index]);
    }
    assert(!mc_chunk_section_iterator_init(&chunk, 47, 0U, &iterator));

    /* A caller-modified iterator cannot produce views outside its data. */
    const size_t size = build_legacy18_column(legacy_raw, true, true);
    chunk = (McChunkEnvelope){
        .ground_up = true,
        .section_mask = 0x000aU,
        .section_mask_word_count = 1U,
        .chunk_data = {legacy_raw, size},
    };
    assert(mc_chunk_section_iterator_init_legacy(&chunk, 47,
        MC_CHUNK_SKY_LIGHT_AUTO, NULL, 0U, &iterator, NULL));
    McChunkSectionIterator tampered = iterator;
    tampered.legacy_data.size = 2U * 8192U;
    assert(!mc_chunk_section_iterator_next(&tampered, &section));
    tampered = iterator;
    tampered.legacy_section_mask = 0x1000aU;
    assert(!mc_chunk_section_iterator_next(&tampered, &section));
    tampered = iterator;
    tampered.legacy_add_mask = 0x0002U;
    assert(!mc_chunk_section_iterator_next(&tampered, &section));
    assert(mc_chunk_section_iterator_next(&iterator, &section));
    McChunkSectionView forged = section;
    forged.legacy_blocks.size = 8191U;
    int32_t state = -1;
    assert(!mc_chunk_section_block_state(&forged, 0U, &state));
    forged = section;
    forged.format = (McChunkSectionFormat)9;
    assert(!mc_chunk_section_block_state(&forged, 0U, &state));
}

/* 1.8 bulk: three ground-up columns (sections {0}, none, {15}). */
static size_t build_bulk18(unsigned char *payload, size_t capacity,
    bool sky_light)
{
    static const struct {
        int32_t x;
        int32_t z;
        uint16_t mask;
    } columns[] = {{1, 2, 0x0001U}, {-3, 4, 0x0000U}, {7, -8, 0x8000U}};
    McPacket packet;
    mc_packet_init(&packet, payload, capacity);
    assert(mc_packet_bool(&packet, sky_light));
    assert(mc_packet_varint(&packet, 3));
    for (size_t index = 0U; index < 3U; ++index) {
        assert(mc_packet_i32(&packet, columns[index].x));
        assert(mc_packet_i32(&packet, columns[index].z));
        assert(mc_packet_u16(&packet, columns[index].mask));
    }
    for (size_t index = 0U; index < 3U; ++index) {
        unsigned char *column = legacy_raw;
        size_t size = 0U;
        if (columns[index].mask != 0U) {
            memset(column, 0, 8192U);
            put_u16le(column + (index == 0U ? 0U : 4095U * 2U),
                index == 0U ? 16U : 574U);
            size = 8192U;
            memset(column + size, index == 0U ? 0x11 : 0x22, 2048U);
            size += 2048U;
            if (sky_light) {
                memset(column + size, index == 0U ? 0x33 : 0x44, 2048U);
                size += 2048U;
            }
        }
        memset(column + size, (int)index + 1, 256U);
        size += 256U;
        assert(mc_packet_bytes(&packet, column, size));
    }
    assert(!packet.failed);
    return packet.length;
}

static void test_legacy18_chunk_bulk(void)
{
    for (int sky = 0; sky <= 1; ++sky) {
        const bool sky_light = sky != 0;
        const size_t size = build_bulk18(legacy_payload,
            sizeof(legacy_payload), sky_light);
        McReader reader;
        McError error;
        McChunkBulkPacket bulk;
        mc_reader_init_mode(&reader, legacy_payload, size, MC_DECODE_STRICT,
            &error);
        assert(mc_reader_map_chunk_bulk(&reader, 47, &bulk));
        assert(mc_reader_finish(&reader));
        const size_t column = (sky_light ? 12288U : 10240U) + 256U;
        assert(bulk.column_count == 3U && bulk.sky_light == sky_light);
        assert(bulk.columns.size == 30U);
        assert(bulk.data_size == 2U * column + 256U);
        assert(bulk.chunk_data.size == bulk.data_size);

        McChunkBulkIterator columns;
        McChunkBulkColumn value;
        McChunkSectionIterator sections;
        McChunkSectionView section;
        assert(mc_chunk_bulk_iterator_init(&bulk, 47, NULL, 0U, &columns,
            &error));
        assert(mc_chunk_bulk_iterator_next(&columns, &value, &sections));
        assert(value.chunk_x == 1 && value.chunk_z == 2);
        assert(value.section_mask == 0x0001U && value.data.size == column);
        assert(mc_chunk_section_iterator_next(&sections, &section));
        assert(section.section_y == 0U && state_at(&section, 0U) == 16);
        assert(bytes_equal_value(section.block_light, 0x11));
        assert(section.has_sky_light == sky_light);
        if (sky_light) assert(bytes_equal_value(section.sky_light, 0x33));
        assert(!mc_chunk_section_iterator_next(&sections, &section));
        assert_biome_tail(&sections, true, 1);
        assert(mc_chunk_bulk_iterator_next(&columns, &value, &sections));
        assert(value.chunk_x == -3 && value.section_mask == 0U);
        assert(value.data.size == 256U && sections.remaining == 0U);
        assert_biome_tail(&sections, true, 2);
        assert(mc_chunk_bulk_iterator_next(&columns, &value, NULL));
        assert(value.chunk_z == -8 && value.section_mask == 0x8000U);
        McChunkSectionIterator last;
        McChunkBulkIterator replay;
        assert(mc_chunk_bulk_iterator_init(&bulk, 47, NULL, 0U, &replay,
            NULL));
        for (int index = 0; index < 3; ++index) {
            assert(mc_chunk_bulk_iterator_next(&replay, &value, &last));
        }
        assert(mc_chunk_section_iterator_next(&last, &section));
        assert(section.section_y == 15U && state_at(&section, 4095U) == 574);
        assert(!mc_chunk_bulk_iterator_next(&columns, &value, &sections));

        /* Every truncated prefix fails; one trailing byte fails finish. */
        for (size_t prefix = 0U; prefix < size; ++prefix) {
            McChunkBulkPacket before;
            memset(&before, 0xa5, sizeof(before));
            McChunkBulkPacket output = before;
            mc_reader_init_mode(&reader, legacy_payload, prefix,
                MC_DECODE_STRICT, &error);
            assert(!mc_reader_map_chunk_bulk(&reader, 47, &output));
            assert(error.code == MC_ERROR_PARTIAL_INPUT);
            assert(memcmp(&output, &before, sizeof(output)) == 0);
        }
        legacy_payload[size] = 0U;
        mc_reader_init_mode(&reader, legacy_payload, size + 1U,
            MC_DECODE_STRICT, &error);
        assert(mc_reader_map_chunk_bulk(&reader, 47, &bulk));
        assert(!mc_reader_finish(&reader));
        assert(error.code == MC_ERROR_TRAILING_BYTES);

        /* Caller-built packets are re-validated against their metadata. */
        McChunkBulkPacket forged = bulk;
        forged.data_size += 1U;
        assert(!mc_chunk_bulk_iterator_init(&forged, 47, NULL, 0U, &columns,
            &error));
        assert(error.code == MC_ERROR_INVALID_PACKET_BODY);
        forged = bulk;
        forged.chunk_data.size -= 1U;
        assert(!mc_chunk_bulk_iterator_init(&forged, 47, NULL, 0U, &columns,
            &error));
        assert(error.code == MC_ERROR_INVALID_LENGTH);
        forged = bulk;
        forged.column_count = 2U;
        assert(!mc_chunk_bulk_iterator_init(&forged, 47, NULL, 0U, &columns,
            &error));
    }

    /* Hostile counts: above the bound, negative, and unbacked. */
    static const unsigned char too_many[] = {1U, 0x81U, 0x08U}; /* 1025 */
    static const unsigned char negative[] = {
        1U, 0xffU, 0xffU, 0xffU, 0xffU, 0x0fU
    };
    static const unsigned char unbacked[] = {0U, 0x80U, 0x08U}; /* 1024 */
    const struct {
        const unsigned char *bytes;
        size_t size;
        McErrorCode code;
    } hostile[] = {
        {too_many, sizeof(too_many), MC_ERROR_INVALID_LENGTH},
        {negative, sizeof(negative), MC_ERROR_INVALID_LENGTH},
        {unbacked, sizeof(unbacked), MC_ERROR_PARTIAL_INPUT},
    };
    for (size_t index = 0U; index < sizeof(hostile) / sizeof(hostile[0]);
         ++index) {
        McReader reader;
        McError error;
        McChunkBulkPacket bulk;
        mc_reader_init_mode(&reader, hostile[index].bytes, hostile[index].size,
            MC_DECODE_STRICT, &error);
        assert(!mc_reader_map_chunk_bulk(&reader, 47, &bulk));
        assert(error.code == hostile[index].code);
    }
    McReader reader;
    McError error;
    McChunkBulkPacket bulk;
    mc_reader_init_mode(&reader, too_many, sizeof(too_many), MC_DECODE_STRICT,
        &error);
    assert(!mc_reader_map_chunk_bulk(&reader, 107, &bulk));
    assert(error.code == MC_ERROR_UNSUPPORTED_PROTOCOL);
}

/* 1.7 bulk: two ground-up columns, the first with sections {0, 1} and an add
 * array for section 1, the second biome-only. */
static size_t build_bulk17(bool sky_flag, uint16_t first_mask,
    uint16_t first_add, int16_t count_override)
{
    unsigned char *data = legacy_raw;
    const size_t first = 2U * 4096U + 2U * 2048U + 2U * 2048U + 2048U + 256U;
    memset(data, 0, first + 256U);
    data[0] = 7U;                                   /* id 7 meta 0 */
    data[4096U + 5U] = 0x02U;
    unsigned char *add = data + 2U * 4096U + 4U * 2048U;
    set_nibble(add, 5U, 1U);
    set_nibble(data + 2U * 4096U + 2048U, 5U, 3U);  /* id 0x102 meta 3 */
    memset(add + 2048U, 4, 256U);
    memset(add + 2048U + 256U, 5, 256U);
    const size_t compressed_size = legacy_compress(data, first + 256U);
    McPacket packet;
    mc_packet_init(&packet, legacy_payload, sizeof(legacy_payload));
    assert(mc_packet_i16(&packet, count_override));
    assert(mc_packet_i32(&packet, (int32_t)compressed_size));
    assert(mc_packet_bool(&packet, sky_flag));
    assert(mc_packet_bytes(&packet, legacy_compressed, compressed_size));
    assert(mc_packet_i32(&packet, 0) && mc_packet_i32(&packet, 0));
    assert(mc_packet_u16(&packet, first_mask));
    assert(mc_packet_u16(&packet, first_add));
    assert(mc_packet_i32(&packet, 1) && mc_packet_i32(&packet, -1));
    assert(mc_packet_u16(&packet, 0U) && mc_packet_u16(&packet, 0U));
    assert(!packet.failed);
    return packet.length;
}

static void test_legacy17_chunk_bulk(void)
{
    static const int protocols[] = {4, 5};
    for (size_t protocol_index = 0U; protocol_index < 2U; ++protocol_index) {
        const int protocol = protocols[protocol_index];
        const size_t size = build_bulk17(false, 0x0003U, 0x0002U, 2);
        McReader reader;
        McError error;
        McChunkBulkPacket bulk;
        mc_reader_init_mode(&reader, legacy_payload, size, MC_DECODE_STRICT,
            &error);
        assert(mc_reader_map_chunk_bulk(&reader, protocol, &bulk));
        assert(mc_reader_finish(&reader));
        assert(bulk.column_count == 2U && !bulk.sky_light);
        assert(bulk.columns.size == 24U);
        assert(bulk.data_size == 18688U + 256U);

        McChunkBulkIterator columns;
        McChunkBulkColumn value;
        McChunkSectionIterator sections;
        McChunkSectionView section;
        assert(!mc_chunk_bulk_iterator_init(&bulk, protocol, legacy_scratch,
            bulk.data_size - 1U, &columns, &error));
        assert(error.code == MC_ERROR_BUFFER_LIMIT);
        assert(mc_chunk_bulk_iterator_init(&bulk, protocol, legacy_scratch,
            bulk.data_size, &columns, &error));
        assert(mc_chunk_bulk_iterator_next(&columns, &value, &sections));
        assert(value.section_mask == 0x0003U);
        assert(value.add_section_mask == 0x0002U);
        assert(value.data.data == legacy_scratch);
        assert(mc_chunk_section_iterator_next(&sections, &section));
        assert(section.format == MC_CHUNK_SECTION_LEGACY_NIBBLE);
        assert(!section.has_legacy_add && !section.has_sky_light);
        assert(state_at(&section, 0U) == 7 << 4);
        assert(mc_chunk_section_iterator_next(&sections, &section));
        assert(section.section_y == 1U && section.has_legacy_add);
        assert(state_at(&section, 5U) == (0x102 << 4 | 3));
        assert(!mc_chunk_section_iterator_next(&sections, &section));
        assert_biome_tail(&sections, true, 4);
        assert(mc_chunk_bulk_iterator_next(&columns, &value, &sections));
        assert(value.chunk_x == 1 && value.chunk_z == -1);
        assert(sections.remaining == 0U);
        assert_biome_tail(&sections, true, 5);
        assert(!mc_chunk_bulk_iterator_next(&columns, &value, &sections));

        for (size_t prefix = 0U; prefix < size; ++prefix) {
            mc_reader_init_mode(&reader, legacy_payload, prefix,
                MC_DECODE_STRICT, &error);
            assert(!mc_reader_map_chunk_bulk(&reader, protocol, &bulk));
            assert(error.code != MC_ERROR_NONE);
        }
        legacy_payload[size] = 0U;
        mc_reader_init_mode(&reader, legacy_payload, size + 1U,
            MC_DECODE_STRICT, &error);
        assert(mc_reader_map_chunk_bulk(&reader, protocol, &bulk));
        assert(!mc_reader_finish(&reader));
        assert(error.code == MC_ERROR_TRAILING_BYTES);

        const struct {
            bool sky_flag;
            uint16_t mask;
            uint16_t add;
            int16_t count;
            McErrorCode code;
        } hostile[] = {
            /* The sky flag adds 2 * 2048 bytes the stream does not have. */
            {true, 0x0003U, 0x0002U, 2, MC_ERROR_INVALID_LENGTH},
            /* A narrower mask makes the stream larger than the layout. */
            {false, 0x0001U, 0x0000U, 2, MC_ERROR_DECOMPRESSED_TOO_LARGE},
            /* An add array for a section without block data. */
            {false, 0x0001U, 0x0002U, 2, MC_ERROR_INVALID_PACKET_BODY},
            {false, 0x0003U, 0x0002U, -1, MC_ERROR_INVALID_LENGTH},
            {false, 0x0003U, 0x0002U, 1025, MC_ERROR_INVALID_LENGTH},
            /* A count backed by too few metadata bytes. */
            {false, 0x0003U, 0x0002U, 3, MC_ERROR_PARTIAL_INPUT},
        };
        for (size_t index = 0U; index < sizeof(hostile) / sizeof(hostile[0]);
             ++index) {
            const size_t hostile_size = build_bulk17(hostile[index].sky_flag,
                hostile[index].mask, hostile[index].add, hostile[index].count);
            mc_reader_init_mode(&reader, legacy_payload, hostile_size,
                MC_DECODE_STRICT, &error);
            assert(!mc_reader_map_chunk_bulk(&reader, protocol, &bulk));
            assert(error.code == hostile[index].code);
        }
        /* A negative compressed length is rejected before any read. */
        static const unsigned char negative_length[] = {
            0U, 1U, 0xffU, 0xffU, 0xffU, 0xffU, 0U
        };
        mc_reader_init_mode(&reader, negative_length, sizeof(negative_length),
            MC_DECODE_STRICT, &error);
        assert(!mc_reader_map_chunk_bulk(&reader, protocol, &bulk));
        assert(error.code == MC_ERROR_INVALID_LENGTH);
    }
}

int main(void)
{
    test_entity_metadata();
    test_simple_tier_b_envelopes();
    test_explosion_envelope();
    test_effects_respawn_and_chunk_unload();
    test_chunk_envelopes_and_sections();
    test_777_light_masks();
    test_indirect_chunk_palette_indexing();
    test_777_direct_block_palette();
    test_legacy_chunk_section_views();
    test_legacy18_chunk_sections();
    test_legacy17_chunk_sections();
    test_legacy_chunk_hostile_inputs();
    test_legacy18_chunk_bulk();
    test_legacy17_chunk_bulk();
    puts("PASS bounded Tier B envelopes and exact metadata decoding");
    return 0;
}
