/* MEDIUM math tests (Task 5): Mth, Vec3, AABB, BlockPos, Direction,
 * EntityDimensions and VoxelShape/Shapes from the MATH slot of api.c,
 * compared bit for bit with Minecraft 26.3 (protocol 777).
 *
 * Every expected value below was produced by running the Mojang classes
 * (net.minecraft.util.Mth, world.phys.*, world.phys.shapes.*) on the HotSpot
 * runtime shipped with the macOS arm64 launcher; no Mojang code is copied
 * here. Bulk checks regenerate the same SplitMix64 input streams the Java
 * generator used and compare a 64-bit hash of every result; NaN results are
 * hashed as the canonical NaN except for Math.sin/Math.cos, whose NaN bits
 * are part of the port. Explicit tables cover Mth.sin/Mth.cos at 1218 angles
 * and Shapes.collide on named block states (full cube, slabs, stairs,
 * fences, walls, panes, ...) including the 1.0E-7 epsilon edges.
 *
 * The test includes api.c to reach the static MATH functions; the build
 * also links api.c, so the public symbols of this copy are renamed below. */

/* Rename this copy's public definitions (tests/public_symbols.txt). */
#define mc776_play_serverbound_block_dig_decode mc_math_test_mc776_play_serverbound_block_dig_decode
#define mc776_play_serverbound_block_dig_encode mc_math_test_mc776_play_serverbound_block_dig_encode
#define mc776_play_serverbound_use_item_decode mc_math_test_mc776_play_serverbound_use_item_decode
#define mc776_play_serverbound_use_item_encode mc_math_test_mc776_play_serverbound_use_item_encode
#define mc_attribute_iterator_next mc_math_test_mc_attribute_iterator_next
#define mc_backend_name mc_math_test_mc_backend_name
#define mc_block_change_iterator_next mc_math_test_mc_block_change_iterator_next
#define mc_canonical_header_init mc_math_test_mc_canonical_header_init
#define mc_chunk_section_block_state mc_math_test_mc_chunk_section_block_state
#define mc_chunk_section_iterator_init mc_math_test_mc_chunk_section_iterator_init
#define mc_chunk_section_iterator_next mc_math_test_mc_chunk_section_iterator_next
#define mc_client_attack_entity mc_math_test_mc_client_attack_entity
#define mc_client_backend mc_math_test_mc_client_backend
#define mc_client_click_container_button mc_math_test_mc_client_click_container_button
#define mc_client_click_window mc_math_test_mc_client_click_window
#define mc_client_close_window mc_math_test_mc_client_close_window
#define mc_client_connect mc_math_test_mc_client_connect
#define mc_client_connect_profile mc_math_test_mc_client_connect_profile
#define mc_client_create mc_math_test_mc_client_create
#define mc_client_destroy mc_math_test_mc_client_destroy
#define mc_client_dig_block mc_math_test_mc_client_dig_block
#define mc_client_disconnect mc_math_test_mc_client_disconnect
#define mc_client_open mc_math_test_mc_client_open
#define mc_client_place_block mc_math_test_mc_client_place_block
#define mc_client_poll mc_math_test_mc_client_poll
#define mc_client_protocol mc_math_test_mc_client_protocol
#define mc_client_request_respawn mc_math_test_mc_client_request_respawn
#define mc_client_run mc_math_test_mc_client_run
#define mc_client_select_hotbar_slot mc_math_test_mc_client_select_hotbar_slot
#define mc_client_send mc_math_test_mc_client_send
#define mc_client_send_batch mc_math_test_mc_client_send_batch
#define mc_client_send_client_information mc_math_test_mc_client_send_client_information
#define mc_client_send_command mc_math_test_mc_client_send_command
#define mc_client_send_entity_action mc_math_test_mc_client_send_entity_action
#define mc_client_send_named mc_math_test_mc_client_send_named
#define mc_client_send_player_abilities mc_math_test_mc_client_send_player_abilities
#define mc_client_send_player_input mc_math_test_mc_client_send_player_input
#define mc_client_send_player_position mc_math_test_mc_client_send_player_position
#define mc_client_set_automatic_replies mc_math_test_mc_client_set_automatic_replies
#define mc_client_set_backend mc_math_test_mc_client_set_backend
#define mc_client_set_compression mc_math_test_mc_client_set_compression
#define mc_client_set_local_address mc_math_test_mc_client_set_local_address
#define mc_client_set_creative_slot mc_math_test_mc_client_set_creative_slot
#define mc_client_set_creative_slot_damage mc_math_test_mc_client_set_creative_slot_damage
#define mc_client_set_read_timeout mc_math_test_mc_client_set_read_timeout
#define mc_client_set_state mc_math_test_mc_client_set_state
#define mc_client_set_stream_transforms mc_math_test_mc_client_set_stream_transforms
#define mc_client_shutdown_write mc_math_test_mc_client_shutdown_write
#define mc_client_state mc_math_test_mc_client_state
#define mc_client_swing_arm mc_math_test_mc_client_swing_arm
#define mc_client_traffic mc_math_test_mc_client_traffic
#define mc_client_use_item mc_math_test_mc_client_use_item
#define mc_client_wait mc_math_test_mc_client_wait
#define mc_client_wait_closed mc_math_test_mc_client_wait_closed
#define mc_decode_canonical_action mc_math_test_mc_decode_canonical_action
#define mc_decode_canonical_block_change mc_math_test_mc_decode_canonical_block_change
#define mc_decode_canonical_inventory mc_math_test_mc_decode_canonical_inventory
#define mc_decode_canonical_movement mc_math_test_mc_decode_canonical_movement
#define mc_decode_packet mc_math_test_mc_decode_packet
#define mc_entity_id_iterator_next mc_math_test_mc_entity_id_iterator_next
#define mc_entity_metadata_iterator mc_math_test_mc_entity_metadata_iterator
#define mc_entity_metadata_iterator_next mc_math_test_mc_entity_metadata_iterator_next
#define mc_entity_equipment_slot_supported mc_math_test_mc_entity_equipment_slot_supported
#define mc_error_clear mc_math_test_mc_error_clear
#define mc_error_name mc_math_test_mc_error_name
#define mc_item_component_iterator_next mc_math_test_mc_item_component_iterator_next
#define mc_item_components_iterator mc_math_test_mc_item_components_iterator
#define mc_item_iterator_next mc_math_test_mc_item_iterator_next
#define mc_local_player_add_effect mc_math_test_mc_local_player_add_effect
#define mc_local_player_apply_packet mc_math_test_mc_local_player_apply_packet
#define mc_local_player_create mc_math_test_mc_local_player_create
#define mc_local_player_destroy mc_math_test_mc_local_player_destroy
#define mc_local_player_reset mc_math_test_mc_local_player_reset
#define mc_local_player_set_abilities mc_math_test_mc_local_player_set_abilities
#define mc_local_player_set_attribute_base mc_math_test_mc_local_player_set_attribute_base
#define mc_local_player_set_game_mode mc_math_test_mc_local_player_set_game_mode
#define mc_local_player_set_option mc_math_test_mc_local_player_set_option
#define mc_local_player_state mc_math_test_mc_local_player_state
#define mc_local_player_tick mc_math_test_mc_local_player_tick
#define mc_local_player_tick_move mc_math_test_mc_local_player_tick_move
#define mc_multi_block_change_iterator mc_math_test_mc_multi_block_change_iterator
#define mc_offline_uuid mc_math_test_mc_offline_uuid
#define mc_packet_arm_animation mc_math_test_mc_packet_arm_animation
#define mc_packet_at mc_math_test_mc_packet_at
#define mc_packet_attack_entity mc_math_test_mc_packet_attack_entity
#define mc_packet_block_dig mc_math_test_mc_packet_block_dig
#define mc_packet_block_place mc_math_test_mc_packet_block_place
#define mc_packet_bool mc_math_test_mc_packet_bool
#define mc_packet_buffer_i32 mc_math_test_mc_packet_buffer_i32
#define mc_packet_buffer_varint mc_math_test_mc_packet_buffer_varint
#define mc_packet_bytes mc_math_test_mc_packet_bytes
#define mc_packet_client_information mc_math_test_mc_packet_client_information
#define mc_packet_close_window mc_math_test_mc_packet_close_window
#define mc_packet_command mc_math_test_mc_packet_command
#define mc_packet_container_button mc_math_test_mc_packet_container_button
#define mc_packet_count mc_math_test_mc_packet_count
#define mc_packet_decoded_size mc_math_test_mc_packet_decoded_size
#define mc_packet_double mc_math_test_mc_packet_double
#define mc_packet_empty_window_click mc_math_test_mc_packet_empty_window_click
#define mc_packet_entity_action mc_math_test_mc_packet_entity_action
#define mc_packet_family mc_math_test_mc_packet_family
#define mc_packet_family_name mc_math_test_mc_packet_family_name
#define mc_packet_float mc_math_test_mc_packet_float
#define mc_packet_held_item_slot mc_math_test_mc_packet_held_item_slot
#define mc_packet_i16 mc_math_test_mc_packet_i16
#define mc_packet_i32 mc_math_test_mc_packet_i32
#define mc_packet_i64 mc_math_test_mc_packet_i64
#define mc_packet_i8 mc_math_test_mc_packet_i8
#define mc_packet_id mc_math_test_mc_packet_id
#define mc_packet_init mc_math_test_mc_packet_init
#define mc_packet_name mc_math_test_mc_packet_name
#define mc_packet_nbt mc_math_test_mc_packet_nbt
#define mc_packet_plain_item mc_math_test_mc_packet_plain_item
#define mc_packet_player_abilities mc_math_test_mc_packet_player_abilities
#define mc_packet_player_input mc_math_test_mc_packet_player_input
#define mc_packet_player_position mc_math_test_mc_packet_player_position
#define mc_packet_position mc_math_test_mc_packet_position
#define mc_packet_respawn_request mc_math_test_mc_packet_respawn_request
#define mc_packet_set_creative_slot mc_math_test_mc_packet_set_creative_slot
#define mc_packet_set_creative_slot_damage mc_math_test_mc_packet_set_creative_slot_damage
#define mc_packet_string mc_math_test_mc_packet_string
#define mc_packet_string_n mc_math_test_mc_packet_string_n
#define mc_packet_u16 mc_math_test_mc_packet_u16
#define mc_packet_u32 mc_math_test_mc_packet_u32
#define mc_packet_u64 mc_math_test_mc_packet_u64
#define mc_packet_u8 mc_math_test_mc_packet_u8
#define mc_packet_untrusted_component_item mc_math_test_mc_packet_untrusted_component_item
#define mc_packet_use_item mc_math_test_mc_packet_use_item
#define mc_packet_uuid mc_math_test_mc_packet_uuid
#define mc_packet_varint mc_math_test_mc_packet_varint
#define mc_packet_varlong mc_math_test_mc_packet_varlong
#define mc_packet_window_click mc_math_test_mc_packet_window_click
#define mc_protocol_by_name mc_math_test_mc_protocol_by_name
#define mc_protocol_features mc_math_test_mc_protocol_features
#define mc_protocol_name mc_math_test_mc_protocol_name
#define mc_protocol_supported mc_math_test_mc_protocol_supported
#define mc_reader_block_change mc_math_test_mc_reader_block_change
#define mc_reader_clientbound_block_event mc_math_test_mc_reader_clientbound_block_event
#define mc_reader_bool mc_math_test_mc_reader_bool
#define mc_reader_buffer_i32 mc_math_test_mc_reader_buffer_i32
#define mc_reader_buffer_varint mc_math_test_mc_reader_buffer_varint
#define mc_reader_bytes mc_math_test_mc_reader_bytes
#define mc_reader_clientbound_entity_spawn mc_math_test_mc_reader_clientbound_entity_spawn
#define mc_reader_clientbound_object_spawn mc_math_test_mc_reader_clientbound_object_spawn
#define mc_reader_clientbound_world_particles mc_math_test_mc_reader_clientbound_world_particles
#define mc_reader_clientbound_entity_status mc_math_test_mc_reader_clientbound_entity_status
#define mc_reader_clientbound_entity_look mc_math_test_mc_reader_clientbound_entity_look
#define mc_reader_clientbound_entity_move mc_math_test_mc_reader_clientbound_entity_move
#define mc_reader_clientbound_entity_move_look mc_math_test_mc_reader_clientbound_entity_move_look
#define mc_reader_clientbound_join_game mc_math_test_mc_reader_clientbound_join_game
#define mc_reader_clientbound_living_entity_spawn mc_math_test_mc_reader_clientbound_living_entity_spawn
#define mc_reader_clientbound_player_info mc_math_test_mc_reader_clientbound_player_info
#define mc_reader_clientbound_player_remove mc_math_test_mc_reader_clientbound_player_remove
#define mc_reader_clientbound_player_position mc_math_test_mc_reader_clientbound_player_position
#define mc_reader_clientbound_remove_entities mc_math_test_mc_reader_clientbound_remove_entities
#define mc_reader_clientbound_respawn mc_math_test_mc_reader_clientbound_respawn
#define mc_reader_clientbound_system_chat mc_math_test_mc_reader_clientbound_system_chat
#define mc_reader_clientbound_time_update mc_math_test_mc_reader_clientbound_time_update
#define mc_reader_container_content mc_math_test_mc_reader_container_content
#define mc_reader_container_data mc_math_test_mc_reader_container_data
#define mc_reader_container_open mc_math_test_mc_reader_container_open
#define mc_reader_double mc_math_test_mc_reader_double
#define mc_reader_entity_equipment mc_math_test_mc_reader_entity_equipment
#define mc_reader_entity_hand_use_metadata mc_math_test_mc_reader_entity_hand_use_metadata
#define mc_reader_finish mc_math_test_mc_reader_finish
#define mc_reader_float mc_math_test_mc_reader_float
#define mc_reader_i16 mc_math_test_mc_reader_i16
#define mc_reader_i32 mc_math_test_mc_reader_i32
#define mc_reader_i64 mc_math_test_mc_reader_i64
#define mc_reader_i8 mc_math_test_mc_reader_i8
#define mc_reader_init mc_math_test_mc_reader_init
#define mc_reader_init_mode mc_math_test_mc_reader_init_mode
#define mc_reader_inventory_slot_update mc_math_test_mc_reader_inventory_slot_update
#define mc_reader_item_stack mc_math_test_mc_reader_item_stack
#define mc_reader_nbt mc_math_test_mc_reader_nbt
#define mc_reader_nbt_name mc_math_test_mc_reader_nbt_name
#define mc_reader_nbt_value mc_math_test_mc_reader_nbt_value
#define mc_reader_plain_item mc_math_test_mc_reader_plain_item
#define mc_reader_position mc_math_test_mc_reader_position
#define mc_reader_remaining mc_math_test_mc_reader_remaining
#define mc_reader_scoreboard_display mc_math_test_mc_reader_scoreboard_display
#define mc_reader_scoreboard_objective mc_math_test_mc_reader_scoreboard_objective
#define mc_reader_scoreboard_reset mc_math_test_mc_reader_scoreboard_reset
#define mc_reader_scoreboard_score mc_math_test_mc_reader_scoreboard_score
#define mc_reader_skip mc_math_test_mc_reader_skip
#define mc_reader_string mc_math_test_mc_reader_string
#define mc_reader_string_bounded mc_math_test_mc_reader_string_bounded
#define mc_reader_u16 mc_math_test_mc_reader_u16
#define mc_reader_u32 mc_math_test_mc_reader_u32
#define mc_reader_u64 mc_math_test_mc_reader_u64
#define mc_reader_u8 mc_math_test_mc_reader_u8
#define mc_reader_uuid mc_math_test_mc_reader_uuid
#define mc_player_info_iterator mc_math_test_mc_player_info_iterator
#define mc_player_info_iterator_next mc_math_test_mc_player_info_iterator_next
#define mc_player_remove_iterator mc_math_test_mc_player_remove_iterator
#define mc_session_client mc_math_test_mc_session_client
#define mc_session_connect mc_math_test_mc_session_connect
#define mc_session_create mc_math_test_mc_session_create
#define mc_session_destroy mc_math_test_mc_session_destroy
#define mc_session_player mc_math_test_mc_session_player
#define mc_session_poll mc_math_test_mc_session_poll
#define mc_session_set_callbacks mc_math_test_mc_session_set_callbacks
#define mc_session_tick mc_math_test_mc_session_tick
#define mc_session_world mc_math_test_mc_session_world
#define mc_uuid_iterator_next mc_math_test_mc_uuid_iterator_next
#define mc_reader_varint mc_math_test_mc_reader_varint
#define mc_reader_varlong mc_math_test_mc_reader_varlong
#define mc_remove_entities_iterator mc_math_test_mc_remove_entities_iterator
#define mc_replay_reader_finish mc_math_test_mc_replay_reader_finish
#define mc_replay_reader_init mc_math_test_mc_replay_reader_init
#define mc_replay_reader_next mc_math_test_mc_replay_reader_next
#define mc_server_accept mc_math_test_mc_server_accept
#define mc_server_create mc_math_test_mc_server_create
#define mc_server_destroy mc_math_test_mc_server_destroy
#define mc_server_port mc_math_test_mc_server_port
#define mc_status_ping mc_math_test_mc_status_ping
#define mc_status_ping_nonce mc_math_test_mc_status_ping_nonce
#define mc_stream_decoder_buffered_size mc_math_test_mc_stream_decoder_buffered_size
#define mc_stream_decoder_config_init mc_math_test_mc_stream_decoder_config_init
#define mc_stream_decoder_create mc_math_test_mc_stream_decoder_create
#define mc_stream_decoder_destroy mc_math_test_mc_stream_decoder_destroy
#define mc_stream_decoder_feed mc_math_test_mc_stream_decoder_feed
#define mc_stream_decoder_finish mc_math_test_mc_stream_decoder_finish
#define mc_stream_decoder_reset mc_math_test_mc_stream_decoder_reset
#define mc_stream_decoder_retained_size mc_math_test_mc_stream_decoder_retained_size
#define mc_stream_decoder_set_compression mc_math_test_mc_stream_decoder_set_compression
#define mc_supported_protocols mc_math_test_mc_supported_protocols
#define mc_time_update_iterator mc_math_test_mc_time_update_iterator
#define mc_time_update_iterator_next mc_math_test_mc_time_update_iterator_next
#define mc_update_attributes_iterator mc_math_test_mc_update_attributes_iterator
#define mc_uuid_format mc_math_test_mc_uuid_format
#define mc_uuid_parse mc_math_test_mc_uuid_parse
#define mc_window_items_iterator mc_math_test_mc_window_items_iterator
#define mc_world_apply_packet mc_math_test_mc_world_apply_packet
#define mc_world_create mc_math_test_mc_world_create
#define mc_world_destroy mc_math_test_mc_world_destroy
#define mc_world_get_block mc_math_test_mc_world_get_block
#define mc_world_set_block mc_math_test_mc_world_set_block
#define mc_world_set_border mc_math_test_mc_world_set_border
#define mc_world_set_prediction_sequence mc_math_test_mc_world_set_prediction_sequence

#include "../api.c"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP medium math (MEDIUM unavailable in this build)");
    return 0;
}

#else

#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#pragma clang fp contract(off)
#elif defined(__GNUC__) && !defined(__STRICT_ANSI__)
#pragma GCC optimize ("fp-contract=off")
#endif

typedef struct { uint64_t angle; uint32_t sin_bits; uint32_t cos_bits; } SinCase;
typedef struct { int shape; int axis; uint64_t box[6]; uint64_t distance; uint64_t expect; } ExplicitCollide;
typedef struct { const char *name; int count; uint64_t expect; } SuiteExpect;

#define T_COUNT(array) ((int)(sizeof(array) / sizeof((array)[0])))

/* ---- generated by a scratch Java program from the 26.3 classes; do not edit ---- */

static const uint64_t SPECIAL_D[] = {
    0x0000000000000000ULL, 0x8000000000000000ULL, 0x3FF0000000000000ULL, 0xBFF0000000000000ULL,
    0x3FE0000000000000ULL, 0xBFE0000000000000ULL, 0x7FF8000000000000ULL, 0x7FF0000000000000ULL,
    0xFFF0000000000000ULL, 0x0000000000000001ULL, 0x8000000000000001ULL, 0x7FEFFFFFFFFFFFFFULL,
    0xFFEFFFFFFFFFFFFFULL, 0x0010000000000000ULL, 0x3E7AD7F29ABCAF48ULL, 0xBE7AD7F29ABCAF48ULL,
    0x3FF000001AD7F29BULL, 0x3FEFFFFFCA501ACBULL, 0x41DFFFFFFFC00000ULL, 0x41E0000000000000ULL,
    0xC1E0000000000000ULL, 0xC1E0000000200000ULL, 0x43E0000000000000ULL, 0xC3E0000000000000ULL,
    0x4330000000000000ULL, 0x4330000000000001ULL, 0x4340000000000000ULL, 0x3FDFFFFFFFFFFFFFULL,
    0xBFDFFFFFFFFFFFFFULL, 0x3FF8000000000000ULL, 0x4004000000000000ULL, 0xBFF8000000000000ULL,
    0xC004000000000000ULL, 0x400921FB54442D18ULL, 0xC00921FB54442D18ULL, 0x3FF921FB54442D18ULL,
    0x4005BF0A8B145769ULL, 0x7E37E43C8800759CULL, 0xFE37E43C8800759CULL, 0x01A56E1FC2F8F359ULL,
    0x417C9C3800000000ULL, 0xC17C9C3800000000ULL, 0x417C9C37FFFFFFFFULL, 0x4076800000000000ULL,
    0xC076800000000000ULL, 0x4066800000000000ULL, 0xC066800000000000ULL, 0x4086840000000000ULL,
    0x4480F0CF064DD592ULL, 0x4341C37937E08000ULL, 0x3EE4F8B588E368F1ULL, 0x3FB41205BC01A36EULL,
    0xBFB41205BC01A36EULL, 0x3FB47AE147AE147BULL, 0x3FEF5C28F5C28F5CULL, 0x3FE3333333333333ULL,
    0x3FFCCCCCCCCCCCCDULL, 0x3FED1EB851EB851FULL, 0x3FE178D4FDF3B646ULL, 0x401921FB6134CE3EULL,
    0x3F1A36E2EB1C432DULL, 0x7FF0000000000001ULL, 0xFFF8000000000000ULL, 0x40F0000000000000ULL,
    0x40C45F306DC9C883ULL, 0x3F1921FB54442D18ULL, 0xBFB41205C28F5C29ULL, 0x3FDAE147A0000000ULL,
    0x3EBAD7F29ABCAF48ULL, 0x3FEFFFFFFFFFFFFFULL, 0xBFEFFFFFFFFFFFFFULL, 0x3FF0000000000001ULL,
};
static const uint32_t SPECIAL_F[] = {
    0x00000000U, 0x80000000U, 0x3F800000U, 0xBF800000U, 0x3F000000U, 0xBF000000U,
    0x7FC00000U, 0x7F800000U, 0xFF800000U, 0x00000001U, 0x80000001U, 0x7F7FFFFFU,
    0xFF7FFFFFU, 0x43340000U, 0xC3340000U, 0x43B40000U, 0xC3B40000U, 0x42B40000U,
    0xC2B40000U, 0x4333FFFFU, 0xC333FFFFU, 0x43340001U, 0x3727C5ACU, 0x38D1B717U,
    0x4F000000U, 0xCF000000U, 0x5F000000U, 0xDF000000U, 0x3C8EFA35U, 0x40490FDBU,
    0x3F19999AU, 0x3FE66666U, 0x3FCF5C29U, 0x3F59999AU, 0x7149F2CAU, 0xF149F2CAU,
    0x4B800000U, 0x4AFFFFFFU, 0x3F7AE148U, 0x3F68F5C3U, 0x3F0BC6A8U, 0x42340000U,
    0xC2340000U, 0x43870000U, 0x44070000U, 0xC4070000U, 0x33D6BF95U, 0x7F800001U,
    0xFFC00000U, 0x3DCCCCCCU, 0x3F800001U,
};
static const int32_t SPECIAL_I[] = {
    0, 1, -1, 2147483647, INT32_MIN, 2147483646, -2147483647, 30000000, -30000000, 33554431, -33554432, 33554432, 2047, -2048, 2048, 4096, 65535, 65536, -65536, 319, -64
};
static const uint64_t EPS[] = {
    0x0000000000000000ULL, 0x3E7AD7F29ABCAF48ULL, 0xBE7AD7F29ABCAF48ULL, 0x3E7AD7F29ABCAF49ULL,
    0x3E7AD7F29ABCAF47ULL, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF47ULL, 0x3E8AD7F29ABCAF48ULL,
    0xBE8AD7F29ABCAF48ULL, 0x3E6AD7F29ABCAF48ULL, 0xBE6AD7F29ABCAF48ULL, 0x3E45798EE2308C3AULL,
    0xBE45798EE2308C3AULL, 0x3EB0C6F7A0B5ED8DULL, 0xBEB0C6F7A0B5ED8DULL, 0x3E112E0BE826D695ULL,
    0x0000000000000001ULL, 0x3CB0000000000000ULL, 0xBCB0000000000000ULL, 0x3E8421F5F40D8376ULL,
    0xBE8421F5F40D8376ULL,
};
static const uint64_t DIST_EPS[] = {
    0x0000000000000000ULL, 0x8000000000000000ULL, 0x3E7AD7F29ABCAF48ULL, 0xBE7AD7F29ABCAF48ULL,
    0x3E7AD7F29ABCAF47ULL, 0xBE7AD7F29ABCAF47ULL, 0x3E7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL,
    0x3E6AD7F29ABCAF48ULL, 0xBE6AD7F29ABCAF48ULL, 0x3EB0C6F7A0B5ED8DULL, 0xBEB0C6F7A0B5ED8DULL,
    0xBFB41205BC01A36EULL, 0x3FB41205BC01A36EULL, 0xBFB41205C28F5C29ULL, 0x3FDAE147AE147AE1ULL,
    0xC00F5C28F5C28F5CULL, 0x3D719799812DEA11ULL, 0x4024000000000000ULL, 0xC024000000000000ULL,
    0x7E37E43C8800759CULL, 0xFE37E43C8800759CULL, 0x7FF0000000000000ULL, 0xFFF0000000000000ULL,
};
static const uint64_t SIZES[] = {
    0x3FE3333333333333ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FD0000000000000ULL, 0x3FF0000000000000ULL,
    0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL, 0x3E8AD7F29ABCAF48ULL, 0x3FEF5C28F5C28F5CULL,
    0x4008000000000000ULL, 0x0000000000000000ULL, 0x3FE3333340000000ULL, 0x3FFCCCCCC0000000ULL,
    0x3FB0000000000000ULL, 0x3FF8000000000000ULL,
};
static const uint64_t MOVES[] = {
    0x3FF0000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL,
    0xBFF0000000000000ULL, 0x0000000000000000ULL, 0xBFF0000000000000ULL, 0x4050000000000000ULL,
    0x4008000000000000ULL, 0x3FE0000000000000ULL, 0x3FD0000000000000ULL, 0xBFE8000000000000ULL,
    0x417C9C37F8000000ULL, 0x4073F00000000000ULL, 0xC17C9C37F8000000ULL, 0xC17C9C3800000000ULL,
    0x3E7AD7F29ABCAF48ULL, 0x3FF3C0C9539B8887ULL, 0x3E112E0BE826D695ULL, 0xBE112E0BE826D695ULL,
    0x0000000000000000ULL, 0x3FB0000000000000ULL, 0xBFA0000000000000ULL, 0x3FB999999999999AULL,
    0xC030000000000000ULL, 0xC050000000000000ULL, 0x4030000000000000ULL, 0x4415AF1D78B58C40ULL,
    0xC415AF1D78B58C40ULL, 0x0000000000000000ULL, 0x3FD3333333333333ULL, 0x3FE6666666666666ULL,
    0x3FECCCCCCCCCCCCDULL,
};
static const uint64_t POOL_OFF[] = {
    0x0000000000000000ULL, 0x3FF0000000000000ULL, 0xBFF0000000000000ULL, 0x3FE0000000000000ULL,
    0xBFE0000000000000ULL, 0x3FB0000000000000ULL, 0x3E7AD7F29ABCAF48ULL, 0xBE7AD7F29ABCAF48ULL,
    0x3FD0000000000000ULL, 0x4000000000000000ULL,
};
static const uint64_t SPECIAL_G[] = {
    0x7FF0000000000000ULL, 0xFFF0000000000000ULL, 0x7FF8000000000000ULL, 0x8000000000000000ULL,
    0x3FF000001AD7F29BULL, 0xBE7AD7F29ABCAF48ULL, 0x3FF000001D872477ULL, 0xBE7D87247702C0D0ULL,
    0x3FE0000000000000ULL, 0x0000000000000000ULL, 0x3FF0000000000000ULL, 0x3FEFFFFFFAA19C47ULL,
    0x3FF000000D6BF94DULL, 0x3FC0000015798EE2ULL, 0x3FAFFFFFAA19C477ULL,
};
static const int32_t TRIG_EDGE_HI[] = {
    0x3E400000, 0x3E46A09E, 0x3FD33333, 0x3FE90000, 0x3FE921FB, 0x3FF921FB, 0x4002D97C, 0x400921FB,
    0x400F6A7A, 0x4012D97C, 0x4015FDBC, 0x401921FB, 0x401C463B, 0x413921FB, 0x41E00000, 0x7FEFFFFF,
    0x7FF00000, 0x00100000, 0x00000000,
};
static const uint64_t SHAPE_VALUES[] = {
    0x0000000000000000ULL, 0x3FC8000000000000ULL, 0x3FEA000000000000ULL, 0x3FF0000000000000ULL,
    0x3FE2000000000000ULL, 0x3FD0000000000000ULL, 0x3FD4000000000000ULL, 0x3FE0000000000000ULL,
    0x3FE8000000000000ULL, 0x3FD8000000000000ULL, 0x3FE4000000000000ULL, 0x3FF4000000000000ULL,
    0xBFD0000000000000ULL, 0x3FE6000000000000ULL, 0x3FB0000000000000ULL, 0x3FEE000000000000ULL,
    0x3FEC000000000000ULL, 0x3FF8000000000000ULL, 0x3FDC000000000000ULL, 0x3FDA000000000000ULL,
    0x3FE3000000000000ULL, 0x3FB8000000000000ULL, 0x3FC0000000000000ULL, 0xBFB0000000000000ULL,
    0xBFC0000000000000ULL,
};
static const uint16_t SHAPE_LIST[] = {
    0, 0, 0, 0, 1, 2, 3, 0, 1, 4, 0, 1, 3, 0, 1, 2,
    3, 0, 1, 4, 0, 2, 3, 0, 1, 3, 0, 1, 4, 0, 1, 2,
    3, 0, 2, 3, 0, 1, 4, 0, 1, 2, 3, 0, 5, 6, 7, 8,
    3, 0, 7, 3, 0, 3, 0, 5, 6, 7, 8, 3, 0, 7, 3, 0,
    7, 3, 0, 5, 6, 7, 8, 3, 0, 3, 0, 7, 3, 0, 5, 6,
    7, 8, 3, 0, 9, 10, 3, 0, 9, 10, 3, 0, 5, 7, 8, 3,
    11, 12, 0, 5, 7, 8, 3, 0, 9, 10, 3, 0, 9, 10, 3, 0,
    9, 10, 3, 0, 9, 10, 3, 12, 0, 5, 7, 8, 3, 0, 5, 7,
    8, 3, 11, 0, 9, 10, 3, 0, 9, 10, 3, 0, 9, 10, 3, 12,
    0, 5, 7, 8, 3, 0, 9, 10, 3, 0, 9, 10, 3, 0, 5, 7,
    8, 3, 11, 0, 9, 10, 3, 0, 3, 0, 5, 8, 3, 13, 2, 3,
    0, 3, 0, 5, 8, 3, 0, 1, 6, 13, 2, 3, 0, 5, 8, 3,
    0, 3, 0, 1, 6, 0, 5, 8, 3, 0, 3, 14, 15, 0, 16, 14,
    15, 14, 3, 0, 16, 14, 15, 0, 15, 0, 16, 14, 15, 14, 15, 0,
    16, 0, 15, 14, 15, 0, 16, 14, 3, 0, 3, 0, 15, 0, 3, 0,
    1, 0, 3, 0, 3, 0, 3, 0, 3, 2, 3, 2, 3, 0, 3, 0,
    3, 0, 3, 0, 3, 0, 1, 14, 15, 0, 15, 14, 15, 0, 9, 10,
    3, 0, 17, 0, 9, 10, 3, 9, 10, 3, 0, 17, 0, 9, 10, 3,
    0, 9, 10, 3, 0, 17, 0, 9, 10, 9, 10, 3, 0, 17, 0, 9,
    10, 0, 9, 10, 3, 0, 17, 9, 10, 3, 9, 10, 3, 0, 17, 9,
    10, 3, 0, 3, 0, 17, 9, 10, 9, 3, 0, 17, 9, 10, 0, 9,
    10, 0, 17, 0, 9, 10, 3, 9, 10, 0, 17, 0, 3, 0, 9, 10,
    0, 17, 0, 9, 10, 9, 10, 0, 17, 0, 10, 0, 9, 10, 0, 17,
    9, 10, 3, 9, 10, 0, 17, 9, 3, 0, 10, 0, 17, 9, 10, 9,
    10, 0, 17, 9, 10, 14, 15, 0, 7, 14, 15, 1, 15, 0, 7, 14,
    15, 6, 15, 0, 7, 14, 15, 18, 15, 0, 7, 14, 15, 4, 15, 0,
    7, 14, 15, 13, 15, 0, 7, 14, 15, 2, 15, 0, 7, 14, 15, 0,
    3, 2, 3, 0, 3, 0, 3, 0, 1, 0, 3, 0, 18, 4, 3, 0,
    3, 0, 18, 4, 3, 18, 4, 3, 0, 3, 0, 18, 4, 3, 0, 18,
    4, 3, 0, 3, 0, 18, 4, 18, 4, 3, 0, 3, 0, 18, 4, 0,
    18, 4, 3, 0, 3, 18, 4, 3, 18, 4, 3, 0, 3, 18, 4, 3,
    0, 3, 0, 3, 18, 4, 18, 3, 0, 3, 18, 4, 0, 18, 4, 0,
    3, 0, 18, 4, 3, 18, 4, 0, 3, 0, 3, 0, 18, 4, 0, 3,
    0, 18, 4, 18, 4, 0, 3, 0, 4, 0, 18, 4, 0, 3, 18, 4,
    3, 18, 4, 0, 3, 18, 3, 0, 4, 0, 3, 18, 4, 18, 4, 0,
    3, 18, 4, 0, 3, 19, 20, 19, 20, 19, 20, 0, 3, 19, 20, 19,
    20, 19, 20, 0, 3, 14, 15, 0, 21, 14, 15, 5, 8, 0, 17, 5,
    8, 0, 5, 8, 0, 17, 5, 6, 13, 8, 0, 13, 0, 17, 6, 13,
    5, 6, 13, 8, 0, 17, 5, 8, 3, 0, 5, 6, 13, 8, 0, 17,
    5, 6, 13, 8, 3, 6, 13, 0, 17, 6, 3, 0, 6, 13, 0, 17,
    6, 13, 3, 5, 6, 13, 8, 0, 17, 0, 5, 8, 0, 5, 6, 13,
    8, 0, 17, 0, 5, 6, 13, 8, 6, 13, 0, 17, 0, 13, 0, 6,
    13, 0, 17, 0, 6, 13, 5, 6, 13, 8, 0, 17, 0, 5, 8, 3,
    0, 5, 6, 13, 8, 0, 17, 0, 5, 6, 13, 8, 3, 6, 13, 0,
    17, 0, 3, 0, 6, 13, 0, 17, 0, 6, 13, 3, 5, 8, 3, 0,
    17, 5, 6, 13, 8, 0, 5, 8, 3, 0, 17, 5, 6, 13, 8, 6,
    3, 0, 17, 6, 13, 0, 3, 0, 17, 6, 13, 5, 6, 13, 8, 3,
    0, 17, 5, 6, 13, 8, 3, 0, 5, 6, 13, 8, 3, 0, 17, 5,
    6, 13, 8, 3, 6, 13, 3, 0, 17, 6, 13, 3, 0, 6, 13, 3,
    0, 17, 6, 13, 3, 5, 6, 13, 8, 3, 0, 17, 0, 5, 6, 13,
    8, 0, 5, 6, 13, 8, 3, 0, 17, 0, 5, 6, 13, 8, 6, 13,
    3, 0, 17, 0, 6, 13, 0, 6, 13, 3, 0, 17, 0, 6, 13, 5,
    6, 13, 8, 3, 0, 17, 0, 5, 6, 13, 8, 3, 0, 5, 6, 13,
    8, 3, 0, 17, 0, 5, 6, 13, 8, 3, 6, 13, 3, 0, 17, 0,
    6, 13, 3, 0, 6, 13, 3, 0, 17, 0, 6, 13, 3, 14, 18, 4,
    15, 0, 22, 16, 14, 18, 4, 15, 0, 22, 5, 9, 7, 10, 8, 16,
    3, 0, 1, 5, 7, 8, 3, 0, 22, 5, 9, 7, 10, 8, 16, 3,
    0, 5, 8, 3, 0, 2, 3, 0, 5, 8, 3, 0, 3, 0, 2, 0,
    3, 14, 15, 0, 3, 14, 15, 9, 10, 18, 8, 14, 6, 9, 10, 18,
    8, 13, 15, 14, 6, 18, 8, 9, 10, 13, 15, 18, 8, 9, 10, 6,
    13, 6, 8, 14, 18, 6, 13, 6, 8, 4, 15, 14, 18, 6, 8, 6,
    13, 4, 15, 6, 8, 6, 13, 5, 8, 1, 8, 14, 4, 5, 8, 1,
    8, 18, 15, 14, 4, 1, 8, 5, 8, 18, 15, 1, 8, 5, 8, 1,
    6, 13, 2, 7, 4, 13, 4, 8, 3, 1, 6, 13, 2, 7, 4, 13,
    0, 5, 18, 4, 8, 3, 7, 4, 13, 1, 6, 13, 2, 0, 5, 18,
    7, 4, 13, 1, 6, 13, 2, 14, 5, 8, 15, 9, 7, 13, 9, 10,
    3, 14, 5, 8, 15, 9, 7, 13, 0, 9, 10, 9, 10, 3, 9, 7,
    13, 14, 5, 8, 15, 0, 9, 10, 9, 7, 13, 14, 5, 8, 15, 6,
    13, 0, 9, 6, 13, 1, 2, 0, 7, 1, 2, 1, 2, 5, 8, 7,
    3, 1, 2, 5, 8, 0, 7, 7, 3, 5, 8, 1, 2, 0, 7, 5,
    8, 1, 2, 0, 22, 1, 5, 9, 7, 10, 8, 2, 16, 3, 0, 5,
    6, 7, 10, 8, 3, 0, 22, 1, 5, 9, 7, 10, 8, 2, 16, 3,
    0, 22, 1, 5, 9, 7, 10, 8, 2, 16, 3, 0, 5, 6, 7, 10,
    8, 3, 0, 22, 1, 5, 9, 7, 10, 8, 2, 16, 3, 0, 22, 5,
    9, 10, 8, 16, 3, 0, 5, 10, 13, 3, 0, 22, 5, 9, 10, 8,
    16, 3, 0, 22, 5, 9, 7, 10, 8, 16, 3, 0, 5, 7, 10, 13,
    8, 3, 0, 22, 5, 7, 8, 16, 3, 0, 22, 5, 9, 7, 10, 8,
    16, 3, 0, 5, 7, 10, 13, 8, 3, 0, 22, 5, 7, 8, 16, 3,
    0, 22, 5, 7, 8, 16, 3, 0, 5, 7, 10, 13, 8, 3, 0, 22,
    5, 9, 7, 10, 8, 16, 3, 0, 22, 5, 7, 8, 16, 3, 0, 5,
    7, 10, 13, 8, 3, 0, 22, 5, 9, 7, 10, 8, 16, 3, 0, 3,
    0, 14, 0, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3,
    1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0,
    1, 2, 0, 1, 2, 3, 1, 2, 3, 0, 1, 2, 0, 1, 2, 3,
    0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 1, 2, 3, 0, 1,
    2, 3, 0, 1, 2, 0, 1, 2, 3, 0, 1, 2, 0, 1, 2, 1,
    2, 3, 0, 1, 2, 0, 1, 2, 0, 1, 2, 3, 0, 1, 2, 3,
    1, 2, 3, 1, 2, 3, 0, 1, 2, 3, 1, 2, 3, 0, 1, 2,
    3, 0, 1, 2, 1, 2, 3, 1, 2, 3, 0, 1, 2, 1, 2, 3,
    0, 1, 2, 3, 0, 1, 2, 3, 1, 2, 1, 2, 3, 0, 1, 2,
    3, 1, 2, 0, 1, 2, 3, 0, 1, 2, 1, 2, 1, 2, 3, 0,
    1, 2, 1, 2, 0, 1, 2, 0, 1, 2, 3, 0, 1, 2, 3, 1,
    2, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 0, 1, 2, 0,
    1, 2, 3, 1, 2, 0, 1, 2, 0, 1, 2, 3, 0, 1, 2, 0,
    1, 2, 3, 0, 1, 2, 1, 2, 0, 1, 2, 3, 0, 1, 2, 0,
    1, 2, 0, 1, 2, 0, 1, 2, 1, 2, 0, 1, 2, 0, 1, 2,
    0, 1, 2, 0, 1, 2, 3, 1, 2, 3, 1, 2, 0, 1, 2, 3,
    1, 2, 3, 0, 1, 2, 0, 1, 2, 1, 2, 3, 1, 2, 0, 1,
    2, 1, 2, 3, 0, 1, 2, 0, 1, 2, 3, 1, 2, 1, 2, 0,
    3, 1, 2, 0, 1, 2, 0, 1, 2, 1, 2, 1, 2, 0, 2, 1,
    2, 0, 1, 2, 3, 1, 2, 3, 0, 1, 2, 3, 1, 2, 3, 1,
    2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 1, 2, 0, 1, 2, 3,
    1, 2, 3, 1, 2, 0, 1, 2, 3, 0, 1, 2, 3, 1, 2, 3,
    0, 1, 2, 1, 2, 3, 1, 2, 3, 0, 1, 2, 0, 1, 2, 3,
    1, 2, 0, 1, 2, 1, 2, 3, 1, 2, 0, 1, 2, 0, 1, 2,
    3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3,
    0, 1, 2, 3, 1, 2, 1, 2, 3, 1, 2, 3, 1, 2, 1, 2,
    3, 0, 1, 2, 3, 1, 2, 3, 1, 2, 1, 2, 3, 1, 2, 3,
    1, 2, 0, 3, 1, 2, 1, 2, 1, 3, 1, 2, 1, 2, 0, 1,
    2, 1, 2, 3, 0, 1, 2, 3, 1, 2, 1, 2, 3, 0, 1, 2,
    3, 0, 1, 2, 1, 2, 0, 1, 2, 3, 1, 2, 1, 2, 0, 3,
    0, 1, 2, 1, 2, 3, 0, 1, 2, 1, 2, 1, 2, 3, 0, 1,
    2, 0, 1, 2, 1, 2, 0, 1, 2, 1, 2, 1, 2, 0, 2, 0,
    1, 2, 1, 2, 3, 1, 2, 3, 1, 2, 1, 2, 3, 1, 2, 3,
    0, 1, 2, 1, 2, 1, 2, 3, 1, 2, 1, 2, 1, 3, 0, 1,
    2, 1, 2, 3, 1, 2, 1, 2, 1, 3, 1, 2, 0, 2, 1, 2,
    1, 2, 1, 2, 1, 2, 1, 2, 6, 13, 23, 1, 6, 13, 1, 2,
    23, 6, 1, 2, 1, 8, 0, 18, 1, 8, 14, 15, 0, 18, 14, 15,
    14, 15, 0, 3, 22, 16, 1, 2, 0, 10, 1, 2, 1, 2, 0, 9,
    1, 2, 22, 16, 0, 18, 22, 16, 6, 13, 6, 13, 6, 13, 19, 20,
    0, 3, 19, 20, 0, 22, 5, 7, 8, 16, 3, 0, 5, 18, 7, 8,
    2, 3, 0, 22, 5, 6, 9, 7, 10, 13, 8, 16, 3, 0, 22, 5,
    6, 9, 7, 10, 13, 8, 16, 3, 0, 5, 18, 7, 8, 2, 3, 0,
    22, 5, 7, 8, 16, 3, 0, 22, 5, 7, 8, 16, 3, 0, 22, 5,
    6, 9, 7, 10, 13, 8, 16, 3, 0, 1, 5, 7, 4, 8, 3, 0,
    22, 5, 7, 8, 16, 3, 0, 22, 5, 6, 9, 7, 10, 13, 8, 16,
    3, 0, 5, 18, 7, 8, 2, 3, 0, 1, 5, 7, 4, 8, 3, 0,
    22, 5, 6, 9, 7, 10, 13, 8, 16, 3, 0, 22, 5, 7, 8, 16,
    3, 0, 5, 18, 7, 8, 2, 3, 0, 22, 5, 6, 9, 7, 10, 13,
    8, 16, 3, 0, 22, 5, 7, 8, 16, 3, 0, 22, 5, 7, 8, 16,
    3, 0, 1, 5, 7, 4, 8, 3, 0, 22, 5, 6, 9, 7, 10, 13,
    8, 16, 3, 0, 22, 5, 6, 9, 7, 10, 13, 8, 16, 3, 0, 1,
    5, 7, 4, 8, 3, 0, 22, 5, 7, 8, 16, 3, 0, 3, 0, 4,
    0, 3, 0, 5, 6, 18, 7, 4, 13, 8, 3, 0, 22, 5, 9, 7,
    10, 8, 2, 16, 3, 0, 5, 6, 18, 7, 4, 13, 8, 3, 0, 5,
    6, 18, 7, 4, 13, 8, 3, 0, 22, 5, 9, 7, 10, 8, 2, 16,
    15, 3, 0, 5, 6, 7, 13, 8, 2, 3, 0, 5, 6, 18, 7, 4,
    13, 8, 3, 0, 22, 5, 9, 7, 10, 8, 2, 16, 15, 3, 0, 1,
    5, 6, 7, 13, 8, 3, 0, 5, 6, 7, 13, 8, 2, 3, 0, 22,
    5, 9, 7, 10, 8, 2, 16, 15, 3, 0, 5, 6, 18, 7, 4, 13,
    8, 3, 0, 1, 5, 6, 7, 13, 8, 3, 0, 22, 5, 9, 7, 10,
    8, 2, 16, 15, 3, 0, 5, 6, 18, 7, 4, 13, 8, 3, 0, 5,
    6, 18, 7, 4, 13, 8, 3, 0, 22, 5, 9, 7, 10, 8, 2, 16,
    15, 3, 0, 5, 6, 7, 13, 8, 3, 0, 5, 6, 7, 13, 8, 3,
    0, 22, 5, 9, 7, 10, 8, 2, 16, 15, 3, 0, 5, 6, 18, 7,
    4, 13, 8, 3, 0, 22, 5, 6, 9, 7, 10, 13, 8, 16, 3, 0,
    14, 22, 5, 9, 7, 10, 8, 16, 3, 0, 22, 5, 6, 9, 7, 10,
    13, 8, 16, 3, 6, 9, 10, 13, 0, 18, 4, 6, 9, 10, 13, 0,
    3, 0, 18, 0, 3, 0, 22, 5, 9, 7, 10, 8, 16, 3, 18, 4,
    0, 9, 18, 4, 6, 13, 0, 9, 9, 4, 6, 10, 0, 9, 9, 13,
    6, 13, 0, 9, 6, 10, 14, 18, 4, 15, 0, 7, 16, 14, 18, 4,
    15, 1, 2, 1, 2, 4, 3, 0, 18, 1, 2, 1, 2, 1, 2, 1,
    2, 0, 18, 4, 3, 1, 2, 1, 2, 1, 2, 0, 18, 1, 2, 1,
    2, 4, 3, 1, 2, 1, 2, 1, 2, 13, 3, 0, 6, 1, 2, 1,
    2, 1, 2, 1, 2, 0, 6, 13, 3, 1, 2, 1, 2, 1, 2, 0,
    6, 1, 2, 1, 2, 13, 3, 1, 2, 1, 2, 1, 2, 8, 3, 0,
    5, 1, 2, 1, 2, 1, 2, 1, 2, 0, 5, 8, 3, 1, 2, 1,
    2, 1, 2, 0, 5, 1, 2, 1, 2, 8, 3, 1, 2, 5, 8, 5,
    8, 2, 3, 0, 1, 5, 8, 5, 8, 5, 8, 5, 8, 0, 1, 2,
    3, 5, 8, 5, 8, 5, 8, 0, 1, 5, 8, 5, 8, 2, 3, 5,
    8, 1, 2, 0, 16, 1, 2, 6, 13, 0, 3, 6, 13, 6, 13, 0,
    13, 6, 13, 6, 13, 6, 3, 6, 13, 1, 2, 0, 3, 1, 2, 0,
    3, 13, 15, 0, 3, 0, 3, 13, 2, 0, 3,
};
static const uint64_t SHAPE_WORDS[] = {
    0x0000000000000000ULL, 0x0000000000000001ULL, 0x0000000000000DCDULL, 0x0000000000000ECEULL,
    0x0000000000000E3DULL, 0x0000000000000F78ULL, 0x0000000000000007ULL, 0x0000000000000001ULL,
    0x000000000000000BULL, 0x0000000000000023ULL, 0x0000000000000061ULL, 0x000000000000000EULL,
    0x0000000000000007ULL, 0x0000000000000007ULL, 0x000000000000000EULL, 0x0000000000000007ULL,
    0x000000000000000EULL, 0x1111111111111111ULL, 0x111FF11111111111ULL, 0x11111111111FF111ULL,
    0x1111111111111111ULL, 0x0000010843F08421ULL, 0x0000001818000000ULL, 0x0000001818000000ULL,
    0x0000001818000000ULL, 0xFFFFFFFFFFFFFFFFULL, 0x00001FF080402010ULL, 0x8888888888888888ULL,
    0x888FF88888888888ULL, 0x88888888888FF888ULL, 0x8888888888888888ULL, 0x0000108421F84210ULL,
    0xFFFFFFFFFFFFFFFFULL, 0x0000001818000000ULL, 0x0000001818000000ULL, 0x0000001818000000ULL,
    0x00000100804021FFULL, 0xFF000000FF000000ULL, 0xFF181818FF000000ULL, 0xFF000000FF181818ULL,
    0xFF000000FF000000ULL, 0x00001C003A497000ULL, 0x000000FF000000FFULL, 0x181818FF000000FFULL,
    0x000000FF181818FFULL, 0x000000FF000000FFULL, 0x00000001D24B8007ULL, 0x000000000000000DULL,
    0x00000000000000DFULL, 0x00000000000000FDULL, 0x00000000000000CDULL, 0x00000000000000DCULL,
    0x0000000000000007ULL, 0x000000000000007FULL, 0x00000000000000F7ULL, 0x0000000000000037ULL,
    0x0000000000000073ULL, 0x000000000000000EULL, 0x00000000000000FEULL, 0x00000000000000EFULL,
    0x00000000000000ECULL, 0x00000000000000CEULL, 0x000000000000000BULL, 0x00000000000000FBULL,
    0x00000000000000BFULL, 0x00000000000000B3ULL, 0x000000000000003BULL, 0x000000000000000BULL,
    0x0000000000000007ULL, 0x000000000000000EULL, 0x000000000000000DULL, 0x0000000000000002ULL,
    0x0000000000000001ULL, 0x000000000000003BULL, 0x0000000000000037ULL, 0x000000000000003DULL,
    0x000000000000002FULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x1800000000000000ULL,
    0x0000008080000000ULL, 0x0000000000000001ULL, 0x0000000000000007ULL, 0x000000000000001FULL,
    0x000000000000007FULL, 0x0000000000000001ULL, 0x00000000000000BAULL, 0x0000000000000017ULL,
    0x000000000000002EULL, 0x000000000000000BULL, 0x000000000000001DULL, 0x0000000000000007ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x000000000000003AULL, 0x0000000000000001ULL,
    0x000000000000000EULL, 0x0000000000000001ULL, 0x000000000000000DULL, 0x0000000000000001ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x00000000000000BAULL,
    0x0000000000000017ULL, 0x000000000000002EULL, 0x000000000000000BULL, 0x000000000000001DULL,
    0x0000000000000007ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x000000000000003AULL,
    0x0000000000000001ULL, 0x000000000000000EULL, 0x0000000000000001ULL, 0x000000000000000DULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
    0x000000000000003AULL, 0x0000000000000001ULL, 0x000000000000001DULL, 0x0000000000007F72ULL,
    0x0000000000000001ULL, 0x000000000000000DULL, 0x000000000000002EULL, 0x000000000000EFE4ULL,
    0x0000000000000001ULL, 0x000000000000000EULL, 0x00000000000000BAULL, 0x0000000000077DC4ULL,
    0x0000000000000001ULL, 0x000000000000003AULL, 0x0000000000000017ULL, 0x00000000000000BAULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x00000000000027F7ULL, 0x0000000000027F72ULL,
    0x0000000000000007ULL, 0x000000000000001DULL, 0x0000000000004EFEULL, 0x000000000004EFE4ULL,
    0x000000000000000BULL, 0x000000000000002EULL, 0x0000000000023BEEULL, 0x0000000000477DC4ULL,
    0x0000000000000017ULL, 0x00000000000000BAULL, 0x00000000000075C7ULL, 0x81FF81FFFFFFFFC3ULL,
    0x00818181FF008181ULL, 0x8181FF00818181FFULL, 0xFF81818181FF0081ULL, 0xFFFFFFFFC3818181ULL,
    0x00000000000075C7ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000CECULL,
    0x0000000000000CDCULL, 0x0000000000000EB8ULL, 0x0000000000000E3AULL, 0x0000000000000CECULL,
    0x0000000000000CDCULL, 0x0000000000000EB8ULL, 0x0000000000000E3AULL, 0x0000000000000001ULL,
    0x0000000000060600ULL, 0x0000000000282800ULL, 0x0000000000141400ULL, 0x0000000006600000ULL,
    0x0000000000000660ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0xE000000000000000ULL, 0xFE0000000000001FULL,
    0x1FEFFFFF00000001ULL, 0xF1FEFFFFF000003FULL, 0x3F1FEFFFFF1E0783ULL, 0x03F1FEFFFFF1E078ULL,
    0x00001FEFFFFF0000ULL, 0x000001FEFFFFF000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL,
    0xE3F0FC0000000000ULL, 0xFE3F0FC00000001FULL, 0x1FE3F0FC000001E1ULL, 0xE1FE3F0FC0C0301EULL,
    0x1E1FE3F0FC0C0301ULL, 0x01E1FE3F0FC0C030ULL, 0x001E1FE3F0FC0C03ULL, 0x000001FE3F0FC000ULL,
    0x0000000003F0FC00ULL, 0x00000000003F0FC0ULL, 0x0083FC000FFFC000ULL, 0xCE0083FCE0883FCEULL,
    0xFFC00083FC00083FULL, 0x000000000000000FULL, 0x1FC0000FFFFC0000ULL, 0xCC3C0861FCC30086ULL,
    0x300861FCC3C0861FULL, 0x0861FC0000861FCCULL, 0x00000000FFFFC000ULL, 0x1FC0000FFFFC0000ULL,
    0xCCF00861FCC30086ULL, 0x300861FCCF00861FULL, 0x0861FC0000861FCCULL, 0x00000000FFFFC000ULL,
    0x1800FFFFFF001800ULL, 0xFF3C3C008181FF00ULL, 0x8181FF3C3C008181ULL, 0x00008181FF000000ULL,
    0x00000000FFFFFF00ULL, 0x0000FFFFFF000000ULL, 0xFF3C3C008181FF00ULL, 0x8181FF3C3C008181ULL,
    0x18008181FF001800ULL, 0x00000000FFFFFF00ULL, 0x0000000000000001ULL, 0x0000001818000000ULL,
    0x0000001818000000ULL, 0x0000001818000000ULL, 0x0000000000417410ULL, 0x00000000000020BAULL,
    0x0000000000010E90ULL, 0x000000000000043AULL, 0x0000000000008B88ULL, 0x000000000000022EULL,
    0x00000000000008E8ULL, 0x000000000000008EULL, 0x0000000000004744ULL, 0x000000000000011DULL,
    0x00000000000004D4ULL, 0x000000000000004DULL, 0x00000000000000BAULL, 0x0000000000000017ULL,
    0x000000000000002EULL, 0x000000000000000BULL, 0x0000000000017410ULL, 0x00000000000000BAULL,
    0x0000000000000E90ULL, 0x000000000000003AULL, 0x0000000000000B88ULL, 0x000000000000002EULL,
    0x00000000000000E8ULL, 0x000000000000000EULL, 0x0000000000000744ULL, 0x000000000000001DULL,
    0x00000000000000D4ULL, 0x000000000000000DULL, 0x000000000000003AULL, 0x0000000000000001ULL,
    0x000000000000000EULL, 0x0000000000000001ULL, 0x00000000000025C2ULL, 0x0000000000000097ULL,
    0x00000000000000BAULL, 0x0000000000000017ULL, 0x00000000000002B2ULL, 0x000000000000002BULL,
    0x000000000000002EULL, 0x000000000000000BULL, 0x0000000000000171ULL, 0x0000000000000017ULL,
    0x000000000000001DULL, 0x0000000000000007ULL, 0x000000000000001DULL, 0x0000000000000007ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x00000000000005C2ULL, 0x0000000000000017ULL,
    0x000000000000003AULL, 0x0000000000000001ULL, 0x00000000000000B2ULL, 0x000000000000000BULL,
    0x000000000000000EULL, 0x0000000000000001ULL, 0x0000000000000071ULL, 0x0000000000000007ULL,
    0x000000000000000DULL, 0x0000000000000001ULL, 0x000000000000000DULL, 0x0000000000000001ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
    0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000181818ULL,
    0x0000000000181818ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL,
    0x0000000000000001ULL, 0x0000000000000000ULL, 0x00000000007E7E7EULL, 0x00000000007E7E7EULL,
    0x00000000007E7E7EULL, 0x00000000007E7E7EULL, 0x00000000007E7E7EULL, 0x00000000007E7E7EULL,
    0x0000000000000000ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
    0xFF81818181818181ULL, 0xFF00000000000000ULL, 0xFF00000000000000ULL, 0xFF00000000000000ULL,
    0xFF00000000000000ULL, 0xFF00000000000000ULL, 0xFF00000000000000ULL, 0xFF81818181818181ULL,
    0x0000000000000000ULL, 0x00000781E0780C03ULL, 0x8007F9FE7F9FE7F8ULL, 0xC0307F9FE7F9FE7FULL,
    0x00000000781E0780ULL, 0x0000000000000000ULL, 0xC30C300000000000ULL, 0x9E30030C30C30030ULL,
    0x79231E79E79231E7ULL, 0x031E79E30031E79EULL, 0x0C30C30030C30C30ULL, 0x0000000000000003ULL,
    0x0000000000000000ULL, 0xC000000EFBE38000ULL, 0x7C001F7DF7DF7DF7ULL, 0x000001F7DF7DF7DFULL,
    0x0000000000EFBE38ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x8000001C7DF70000ULL,
    0xF8003EFBEFBEFBEFULL, 0x000003EFBEFBEFBEULL, 0x0000000001C7DF70ULL, 0x0000000000000000ULL,
    0x000C30C30C30C300ULL, 0x0000C31E79E78C30ULL, 0x30000C31E79E78C3ULL, 0xC30000C31E79E78CULL,
    0x0000000C30C79E30ULL, 0x0000000000004920ULL, 0x0000000492000000ULL, 0x0000C30C79E30C30ULL,
    0x30000C31E79E78C3ULL, 0xC30000C31E79E78CULL, 0x0C30000C31E79E78ULL, 0x00000000C30C30C3ULL,
    0x0000000000000000ULL, 0xFE0C0301E0781E00ULL, 0x9FE001FE7F9FE7F9ULL, 0xE000001FE7F9FE7FULL,
    0x000000C0301E0781ULL, 0x0000000000000000ULL, 0xC30C30C000000000ULL, 0x9E78C00C30C30C00ULL,
    0x78C49E79E78C00C7ULL, 0xC00C79E78C49E79EULL, 0x0C30C30C00C30C30ULL, 0x0000000000000000ULL,
    0x0666666F0000000FULL, 0x0000000F0666666FULL, 0x0000000000000001ULL, 0x0000000000000006ULL,
    0x0000000000000006ULL, 0x0000000000000000ULL, 0x000000007E000000ULL, 0x3C3C3C7E00000000ULL,
    0x3C3C7E000000003CULL, 0x3C7E000018183C3CULL, 0x7E000018183C3C3CULL, 0x000000003C3C3C3CULL,
    0x000000000000007EULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000001E00000ULL,
    0x03060C1878000000ULL, 0xC183061E00000000ULL, 0x60C187800000FDF8ULL, 0x3061E000003F7E30ULL,
    0x0078000000000C18ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL,
    0x0000000003C00000ULL, 0x060C1830F0000000ULL, 0x83060C3C00000000ULL, 0xC1830F000001FBF1ULL,
    0x60C3C000007EFC60ULL, 0x00F0000000001830ULL, 0x0000000000000000ULL, 0x0000000000000000ULL,
    0x1800000000000000ULL, 0x0000007E00000018ULL, 0x3C7E000000181800ULL, 0x00000018183C3C3CULL,
    0x0018183C3C3C3C7EULL, 0x18000000007E0000ULL, 0x0000000000000018ULL, 0x0000000000181800ULL,
    0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x007E000000181800ULL,
    0x0000001818000000ULL, 0x0018183C3C3C3C7EULL, 0x183C3C3C3C7E0000ULL, 0x0000007E00000018ULL,
    0x0000000000181800ULL, 0x0000001818000000ULL, 0x0000000000000000ULL, 0x0000000000001E00ULL,
    0x00000000C30C31E0ULL, 0xE00003FFCC30C31EULL, 0x1E00003FFCC30C31ULL, 0x01E00000000C30C3ULL,
    0x0000000000000000ULL, 0x0000000000000000ULL, 0x1800000000000000ULL, 0x0000007E00000018ULL,
    0x3C7E000000181800ULL, 0x00000018183C3C3CULL, 0x0018183C3C3C3C7EULL, 0x18000000007E0000ULL,
    0x0000000000000018ULL, 0x0000000000181800ULL, 0x0000000000000000ULL, 0x0000000000000000ULL,
    0x0000000000000000ULL, 0x0000000000000000ULL, 0x1E0781E078000000ULL, 0x81E0000000000000ULL,
    0x00000000C0781E07ULL, 0x0301E0781E078000ULL, 0xE0781E0000000000ULL, 0x0000000000000781ULL,
    0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL,
    0x0000000000000000ULL, 0x00000000000075C7ULL, 0x0000000000000001ULL, 0xFFFFFFFFFFFFFFFFULL,
    0x81818181818181FFULL, 0x81818181818181FFULL, 0x81818181818181FFULL, 0x81818181818181FFULL,
    0x81818181818181FFULL, 0x81818181818181FFULL, 0xFFFFFFFFFFFFFFFFULL, 0x0000000000000001ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x00000000000075C7ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
    0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
    0x0000000000000660ULL, 0x0000000000000001ULL, 0x007E7E7E7E7E7E00ULL, 0xFF18FF00FF00FF00ULL,
    0xFF00FF00FF00FF18ULL, 0x0000000000000001ULL, 0x0000000000000001ULL,
};
#define SHAPE_COUNT 338
#define SHAPE_STRIDE 28
/* id, kind, size xyz, firstFull xyz, lastFull xyz, word at, word count, then per axis:
 * CubePointRange parts, SHAPE_LIST at (-1: none), offset count, offset value indexes */
static const int32_t SHAPE_ROWS[] = {
    0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,0,-1,-1,0,1,0,-1,-1,0,2,0,-1,-1,
    1,1,1,1,1,0,0,0,1,1,1,1,1,1,-1,0,-1,-1,1,-1,0,-1,-1,1,-1,0,-1,-1,
    4,0,3,2,2,0,0,0,3,2,2,2,1,0,3,0,-1,-1,0,7,0,-1,-1,0,10,0,-1,-1,
    5,0,3,2,2,0,0,0,3,2,2,3,1,0,13,0,-1,-1,0,17,0,-1,-1,0,20,0,-1,-1,
    6,0,2,2,3,0,0,0,2,2,3,4,1,0,23,0,-1,-1,0,26,0,-1,-1,0,29,0,-1,-1,
    7,0,2,2,3,0,0,0,2,2,3,5,1,0,33,0,-1,-1,0,36,0,-1,-1,0,39,0,-1,-1,
    8,0,1,5,2,0,0,0,1,2,2,6,1,1,-1,0,-1,-1,0,43,0,-1,-1,0,49,0,-1,-1,
    9,1,1,4,1,0,0,0,1,1,1,7,1,1,-1,0,-1,-1,4,-1,0,-1,-1,1,-1,0,-1,-1,
    10,0,1,5,2,0,0,0,1,2,2,8,1,0,52,0,-1,-1,0,54,0,-1,-1,0,60,0,-1,-1,
    11,0,2,5,1,0,0,0,2,2,1,9,1,0,63,0,-1,-1,0,66,0,-1,-1,0,72,0,-1,-1,
    12,0,2,5,1,0,0,0,2,2,1,10,1,0,74,0,-1,-1,0,77,0,-1,-1,1,-1,0,-1,-1,
    13,1,1,1,4,0,0,1,1,1,4,11,1,1,-1,0,-1,-1,1,-1,0,-1,-1,4,-1,0,-1,-1,
    14,1,4,1,1,0,0,0,3,1,1,12,1,4,-1,0,-1,-1,1,-1,0,-1,-1,1,-1,0,-1,-1,
    15,1,1,1,4,0,0,0,1,1,3,13,1,1,-1,0,-1,-1,1,-1,0,-1,-1,4,-1,0,-1,-1,
    16,1,4,1,1,1,0,0,4,1,1,14,1,4,-1,0,-1,-1,1,-1,0,-1,-1,1,-1,0,-1,-1,
    17,1,1,4,1,0,0,0,1,3,1,15,1,1,-1,0,-1,-1,4,-1,0,-1,-1,1,-1,0,-1,-1,
    18,1,1,4,1,0,1,0,1,4,1,16,1,1,-1,0,-1,-1,4,-1,0,-1,-1,1,-1,0,-1,-1,
    19,1,8,8,4,0,0,0,8,8,4,17,4,8,-1,0,-1,-1,8,-1,0,-1,-1,4,-1,0,-1,-1,
    20,0,3,3,5,0,0,0,3,3,5,21,1,0,83,0,-1,-1,0,87,0,-1,-1,0,91,0,-1,-1,
    21,1,4,8,8,0,0,0,4,8,8,22,4,4,-1,0,-1,-1,8,-1,0,-1,-1,8,-1,0,-1,-1,
    22,0,5,3,3,0,0,0,5,3,3,26,1,0,97,0,-1,-1,0,103,0,-1,-1,0,107,0,-1,-1,
    23,1,8,8,4,0,0,0,8,8,4,27,4,8,-1,0,-1,-1,8,-1,0,-1,-1,4,-1,0,-1,-1,
    24,0,3,3,5,0,0,0,3,3,5,31,1,0,111,0,-1,-1,0,115,0,-1,-1,0,119,0,-1,-1,
    25,1,4,8,8,0,0,0,4,8,8,32,4,4,-1,0,-1,-1,8,-1,0,-1,-1,8,-1,0,-1,-1,
    26,0,5,3,3,0,0,0,5,3,3,36,1,0,125,0,-1,-1,0,131,0,-1,-1,0,135,0,-1,-1,
    27,1,8,4,8,0,0,0,8,4,8,37,4,8,-1,0,-1,-1,4,-1,0,-1,-1,8,-1,0,-1,-1,
    28,0,3,5,3,0,0,0,3,5,3,41,1,0,139,0,-1,-1,0,143,0,-1,-1,0,149,0,-1,-1,
    29,1,8,4,8,0,0,0,8,4,8,42,4,8,-1,0,-1,-1,4,-1,0,-1,-1,8,-1,0,-1,-1,
    30,0,3,5,3,0,0,0,3,5,3,46,1,0,153,0,-1,-1,0,157,0,-1,-1,0,163,0,-1,-1,
    31,1,1,2,2,0,0,0,1,2,2,47,1,1,-1,0,-1,-1,2,-1,0,-1,-1,2,-1,0,-1,-1,
    32,1,2,2,2,0,0,0,2,2,2,48,1,2,-1,0,-1,-1,2,-1,0,-1,-1,2,-1,0,-1,-1,
    33,1,2,2,2,0,0,0,2,2,2,49,1,2,-1,0,-1,-1,2,-1,0,-1,-1,2,-1,0,-1,-1,
    34,1,2,2,2,0,0,0,2,2,2,50,1,2,-1,0,-1,-1,2,-1,0,-1,-1,2,-1,0,-1,-1,
    35,1,2,2,2,0,0,0,2,2,2,51,1,2,-1,0,-1,-1,2,-1,0,-1,-1,2,-1,0,-1,-1,
    36,1,1,2,2,0,0,0,1,2,2,52,1,1,-1,0,-1,-1,2,-1,0,-1,-1,2,-1,0,-1,-1,
    37,1,2,2,2,0,0,0,2,2,2,53,1,2,-1,0,-1,-1,2,-1,0,-1,-1,2,-1,0,-1,-1,
    38,1,2,2,2,0,0,0,2,2,2,54,1,2,-1,0,-1,-1,2,-1,0,-1,-1,2,-1,0,-1,-1,
    39,1,2,2,2,0,0,0,2,2,2,55,1,2,-1,0,-1,-1,2,-1,0,-1,-1,2,-1,0,-1,-1,
    40,1,2,2,2,0,0,0,2,2,2,56,1,2,-1,0,-1,-1,2,-1,0,-1,-1,2,-1,0,-1,-1,
    41,1,1,2,2,0,0,0,1,2,2,57,1,1,-1,0,-1,-1,2,-1,0,-1,-1,2,-1,0,-1,-1,
    42,1,2,2,2,0,0,0,2,2,2,58,1,2,-1,0,-1,-1,2,-1,0,-1,-1,2,-1,0,-1,-1,
    43,1,2,2,2,0,0,0,2,2,2,59,1,2,-1,0,-1,-1,2,-1,0,-1,-1,2,-1,0,-1,-1,
    44,1,2,2,2,0,0,0,2,2,2,60,1,2,-1,0,-1,-1,2,-1,0,-1,-1,2,-1,0,-1,-1,
    45,1,2,2,2,0,0,0,2,2,2,61,1,2,-1,0,-1,-1,2,-1,0,-1,-1,2,-1,0,-1,-1,
    46,1,1,2,2,0,0,0,1,2,2,62,1,1,-1,0,-1,-1,2,-1,0,-1,-1,2,-1,0,-1,-1,
    47,1,2,2,2,0,0,0,2,2,2,63,1,2,-1,0,-1,-1,2,-1,0,-1,-1,2,-1,0,-1,-1,
    48,1,2,2,2,0,0,0,2,2,2,64,1,2,-1,0,-1,-1,2,-1,0,-1,-1,2,-1,0,-1,-1,
    49,1,2,2,2,0,0,0,2,2,2,65,1,2,-1,0,-1,-1,2,-1,0,-1,-1,2,-1,0,-1,-1,
    50,1,2,2,2,0,0,0,2,2,2,66,1,2,-1,0,-1,-1,2,-1,0,-1,-1,2,-1,0,-1,-1,
    51,1,2,2,1,0,0,0,2,2,1,67,1,2,-1,0,-1,-1,2,-1,0,-1,-1,1,-1,0,-1,-1,
    52,1,2,2,1,0,0,0,2,2,1,68,1,2,-1,0,-1,-1,2,-1,0,-1,-1,1,-1,0,-1,-1,
    53,1,2,2,1,0,0,0,2,2,1,69,1,2,-1,0,-1,-1,2,-1,0,-1,-1,1,-1,0,-1,-1,
    54,1,2,2,1,0,0,0,2,2,1,70,1,2,-1,0,-1,-1,2,-1,0,-1,-1,1,-1,0,-1,-1,
    55,1,1,2,1,0,1,0,1,2,1,71,1,1,-1,0,-1,-1,2,-1,0,-1,-1,1,-1,0,-1,-1,
    56,1,1,2,1,0,0,0,1,1,1,72,1,1,-1,0,-1,-1,2,-1,0,-1,-1,1,-1,0,-1,-1,
    57,0,1,3,2,0,0,0,1,3,2,73,1,0,167,0,-1,-1,0,169,0,-1,-1,0,173,0,-1,-1,
    58,0,1,3,2,0,0,0,1,3,2,74,1,0,176,0,-1,-1,0,178,0,-1,-1,0,182,0,-1,-1,
    59,0,2,3,1,0,0,0,2,3,1,75,1,0,185,0,-1,-1,0,188,0,-1,-1,0,192,0,-1,-1,
    60,0,2,3,1,0,0,0,2,3,1,76,1,0,194,0,-1,-1,0,197,0,-1,-1,0,201,0,-1,-1,
    61,0,1,1,1,0,0,0,1,1,1,77,1,0,203,0,-1,-1,0,205,0,-1,-1,0,207,0,-1,-1,
    62,0,1,1,1,0,0,0,1,1,1,78,1,0,209,0,-1,-1,0,211,0,-1,-1,0,213,0,-1,-1,
    63,0,1,1,1,0,0,0,1,1,1,79,1,0,215,0,-1,-1,0,217,0,-1,-1,0,219,0,-1,-1,
    64,0,1,1,1,0,0,0,1,1,1,80,1,0,221,0,-1,-1,0,223,0,-1,-1,0,225,0,-1,-1,
    65,0,1,1,1,0,0,0,1,1,1,81,1,0,227,0,-1,-1,0,229,0,-1,-1,0,231,0,-1,-1,
    66,0,1,1,1,0,0,0,1,1,1,82,1,0,233,0,-1,-1,0,235,0,-1,-1,0,237,0,-1,-1,
    67,0,1,1,1,0,0,0,1,1,1,83,1,0,239,0,-1,-1,0,241,0,-1,-1,0,243,0,-1,-1,
    68,0,1,1,1,0,0,0,1,1,1,84,1,0,245,0,-1,-1,0,247,0,-1,-1,0,249,0,-1,-1,
    69,0,1,1,1,0,0,0,1,1,1,85,1,0,251,0,-1,-1,0,253,0,-1,-1,0,255,0,-1,-1,
    70,0,1,1,1,0,0,0,1,1,1,86,1,0,257,0,-1,-1,0,259,0,-1,-1,0,261,0,-1,-1,
    71,1,1,8,8,0,7,3,1,8,5,87,1,1,-1,0,-1,-1,8,-1,0,-1,-1,8,-1,0,-1,-1,
    72,1,8,8,1,3,7,0,5,8,1,88,1,8,-1,0,-1,-1,8,-1,0,-1,-1,1,-1,0,-1,-1,
    73,1,1,8,1,0,0,0,1,1,1,89,1,1,-1,0,-1,-1,8,-1,0,-1,-1,1,-1,0,-1,-1,
    74,1,1,8,1,0,0,0,1,3,1,90,1,1,-1,0,-1,-1,8,-1,0,-1,-1,1,-1,0,-1,-1,
    75,1,1,8,1,0,0,0,1,5,1,91,1,1,-1,0,-1,-1,8,-1,0,-1,-1,1,-1,0,-1,-1,
    76,1,1,8,1,0,0,0,1,7,1,92,1,1,-1,0,-1,-1,8,-1,0,-1,-1,1,-1,0,-1,-1,
    77,0,1,1,1,0,0,0,1,1,1,93,1,0,263,0,-1,-1,0,265,0,-1,-1,0,267,0,-1,-1,
    78,0,3,1,3,0,0,0,3,1,3,94,1,0,269,0,-1,-1,0,273,0,-1,-1,0,275,0,-1,-1,
    79,0,2,1,3,0,0,0,2,1,3,95,1,0,279,0,-1,-1,0,282,0,-1,-1,0,284,0,-1,-1,
    80,0,3,1,2,0,0,0,3,1,2,96,1,0,288,0,-1,-1,0,292,0,-1,-1,0,294,0,-1,-1,
    81,0,2,1,2,0,0,0,2,1,2,97,1,0,297,0,-1,-1,0,300,0,-1,-1,0,302,0,-1,-1,
    82,0,3,1,2,0,0,0,3,1,2,98,1,0,305,0,-1,-1,0,309,0,-1,-1,0,311,0,-1,-1,
    83,0,2,1,2,0,0,0,2,1,2,99,1,0,314,0,-1,-1,0,317,0,-1,-1,0,319,0,-1,-1,
    84,0,1,1,1,0,0,0,1,1,1,100,1,0,322,0,-1,-1,0,324,0,-1,-1,0,326,0,-1,-1,
    85,0,1,1,1,0,0,0,1,1,1,101,1,0,328,0,-1,-1,0,330,0,-1,-1,0,332,0,-1,-1,
    86,0,2,1,3,0,0,0,2,1,3,102,1,0,334,0,-1,-1,0,337,0,-1,-1,0,339,0,-1,-1,
    87,0,1,1,1,0,0,0,1,1,1,103,1,0,343,0,-1,-1,0,345,0,-1,-1,0,347,0,-1,-1,
    88,0,2,1,2,0,0,0,2,1,2,104,1,0,349,0,-1,-1,0,352,0,-1,-1,0,354,0,-1,-1,
    89,0,1,1,1,0,0,0,1,1,1,105,1,0,357,0,-1,-1,0,359,0,-1,-1,0,361,0,-1,-1,
    90,0,2,1,2,0,0,0,2,1,2,106,1,0,363,0,-1,-1,0,366,0,-1,-1,0,368,0,-1,-1,
    91,0,1,1,1,0,0,0,1,1,1,107,1,0,371,0,-1,-1,0,373,0,-1,-1,0,375,0,-1,-1,
    92,0,1,1,1,0,0,0,1,1,1,108,1,0,377,0,-1,-1,0,379,0,-1,-1,0,381,0,-1,-1,
    93,0,1,1,1,0,0,0,1,1,1,109,1,0,383,0,-1,-1,0,385,0,-1,-1,0,387,0,-1,-1,
    94,0,1,1,1,0,0,0,1,1,1,110,1,0,389,0,-1,-1,0,391,0,-1,-1,0,393,0,-1,-1,
    95,0,1,1,1,0,0,0,1,1,1,111,1,0,395,0,-1,-1,0,397,0,-1,-1,0,399,0,-1,-1,
    96,0,1,1,1,0,0,0,1,1,1,112,1,0,401,0,-1,-1,0,403,0,-1,-1,0,405,0,-1,-1,
    97,0,1,1,1,0,0,0,1,1,1,113,1,0,407,0,-1,-1,0,409,0,-1,-1,0,411,0,-1,-1,
    98,0,1,1,1,0,0,0,1,1,1,114,1,0,413,0,-1,-1,0,415,0,-1,-1,0,417,0,-1,-1,
    99,0,1,1,1,0,0,0,1,1,1,115,1,0,419,0,-1,-1,0,421,0,-1,-1,0,423,0,-1,-1,
    100,0,1,1,1,0,0,0,1,1,1,116,1,0,425,0,-1,-1,0,427,0,-1,-1,0,429,0,-1,-1,
    101,0,1,1,1,0,0,0,1,1,1,117,1,0,431,0,-1,-1,0,433,0,-1,-1,0,435,0,-1,-1,
    102,0,1,1,1,0,0,0,1,1,1,118,1,0,437,0,-1,-1,0,439,0,-1,-1,0,441,0,-1,-1,
    103,0,3,1,3,0,0,0,3,1,3,119,1,0,443,0,-1,-1,0,447,0,-1,-1,0,449,0,-1,-1,
    104,0,2,1,3,0,0,0,2,1,3,120,1,0,453,0,-1,-1,0,456,0,-1,-1,0,458,0,-1,-1,
    105,0,3,1,2,0,0,0,3,1,2,121,1,0,462,0,-1,-1,0,466,0,-1,-1,0,468,0,-1,-1,
    106,0,2,1,2,0,0,0,2,1,2,122,1,0,471,0,-1,-1,0,474,0,-1,-1,0,476,0,-1,-1,
    107,0,3,1,2,0,0,0,3,1,2,123,1,0,479,0,-1,-1,0,483,0,-1,-1,0,485,0,-1,-1,
    108,0,2,1,2,0,0,0,2,1,2,124,1,0,488,0,-1,-1,0,491,0,-1,-1,0,493,0,-1,-1,
    109,0,1,1,1,0,0,0,1,1,1,125,1,0,496,0,-1,-1,0,498,0,-1,-1,0,500,0,-1,-1,
    110,0,1,1,1,0,0,0,1,1,1,126,1,0,502,0,-1,-1,0,504,0,-1,-1,0,506,0,-1,-1,
    111,0,2,1,3,0,0,0,2,1,3,127,1,0,508,0,-1,-1,0,511,0,-1,-1,0,513,0,-1,-1,
    112,0,1,1,1,0,0,0,1,1,1,128,1,0,517,0,-1,-1,0,519,0,-1,-1,0,521,0,-1,-1,
    113,0,2,1,2,0,0,0,2,1,2,129,1,0,523,0,-1,-1,0,526,0,-1,-1,0,528,0,-1,-1,
    114,0,1,1,1,0,0,0,1,1,1,130,1,0,531,0,-1,-1,0,533,0,-1,-1,0,535,0,-1,-1,
    115,0,2,1,2,0,0,0,2,1,2,131,1,0,537,0,-1,-1,0,540,0,-1,-1,0,542,0,-1,-1,
    116,0,1,1,1,0,0,0,1,1,1,132,1,0,545,0,-1,-1,0,547,0,-1,-1,0,549,0,-1,-1,
    117,0,1,1,1,0,0,0,1,1,1,133,1,0,551,0,-1,-1,0,553,0,-1,-1,0,555,0,-1,-1,
    118,0,1,1,1,0,0,0,1,1,1,134,1,0,557,0,-1,-1,0,559,0,-1,-1,0,561,0,-1,-1,
    119,0,1,1,1,0,0,0,1,1,1,135,1,0,563,0,-1,-1,0,565,0,-1,-1,0,567,0,-1,-1,
    120,0,1,1,1,0,0,0,1,1,1,136,1,0,569,0,-1,-1,0,571,0,-1,-1,0,573,0,-1,-1,
    121,0,1,1,1,0,0,0,1,1,1,137,1,0,575,0,-1,-1,0,577,0,-1,-1,0,579,0,-1,-1,
    122,0,1,1,1,0,0,0,1,1,1,138,1,0,581,0,-1,-1,0,583,0,-1,-1,0,585,0,-1,-1,
    123,0,1,1,1,0,0,0,1,1,1,139,1,0,587,0,-1,-1,0,589,0,-1,-1,0,591,0,-1,-1,
    124,0,2,1,3,0,0,0,2,1,3,140,1,0,593,0,-1,-1,0,596,0,-1,-1,0,598,0,-1,-1,
    125,0,1,1,1,0,0,0,1,1,1,141,1,0,602,0,-1,-1,0,604,0,-1,-1,0,606,0,-1,-1,
    126,0,3,1,2,0,0,0,3,1,2,142,1,0,608,0,-1,-1,0,612,0,-1,-1,0,614,0,-1,-1,
    127,0,4,1,4,0,0,0,4,1,4,143,1,0,617,0,-1,-1,0,622,0,-1,-1,0,624,0,-1,-1,
    128,0,1,1,1,0,0,0,1,1,1,144,1,0,629,0,-1,-1,0,631,0,-1,-1,0,633,0,-1,-1,
    129,0,2,1,2,0,0,0,2,1,2,145,1,0,635,0,-1,-1,0,638,0,-1,-1,0,640,0,-1,-1,
    130,0,3,1,2,0,0,0,3,1,2,146,1,0,643,0,-1,-1,0,647,0,-1,-1,0,649,0,-1,-1,
    131,0,4,1,4,0,0,0,4,1,4,147,1,0,652,0,-1,-1,0,657,0,-1,-1,0,659,0,-1,-1,
    132,0,1,1,1,0,0,0,1,1,1,148,1,0,664,0,-1,-1,0,666,0,-1,-1,0,668,0,-1,-1,
    133,0,2,1,2,0,0,0,2,1,2,149,1,0,670,0,-1,-1,0,673,0,-1,-1,0,675,0,-1,-1,
    134,0,3,1,3,0,0,0,3,1,3,150,1,0,678,0,-1,-1,0,682,0,-1,-1,0,684,0,-1,-1,
    135,0,4,1,5,0,0,0,4,1,5,151,1,0,688,0,-1,-1,0,693,0,-1,-1,0,695,0,-1,-1,
    136,0,1,1,1,0,0,0,1,1,1,152,1,0,701,0,-1,-1,0,703,0,-1,-1,0,705,0,-1,-1,
    137,0,2,1,3,0,0,0,2,1,3,153,1,0,707,0,-1,-1,0,710,0,-1,-1,0,712,0,-1,-1,
    138,0,2,1,3,0,0,0,2,1,3,154,1,0,716,0,-1,-1,0,719,0,-1,-1,0,721,0,-1,-1,
    139,0,3,1,3,0,0,0,3,1,3,155,1,0,725,0,-1,-1,0,729,0,-1,-1,0,731,0,-1,-1,
    140,0,1,1,1,0,0,0,1,1,1,156,1,0,735,0,-1,-1,0,737,0,-1,-1,0,739,0,-1,-1,
    141,0,1,1,1,0,0,0,1,1,1,157,1,0,741,0,-1,-1,0,743,0,-1,-1,0,745,0,-1,-1,
    142,0,4,1,4,0,0,0,4,1,4,158,1,0,747,0,-1,-1,0,752,0,-1,-1,0,754,0,-1,-1,
    143,0,5,1,4,0,0,0,5,1,4,159,1,0,759,0,-1,-1,0,765,0,-1,-1,0,767,0,-1,-1,
    144,0,2,1,2,0,0,0,2,1,2,160,1,0,772,0,-1,-1,0,775,0,-1,-1,0,777,0,-1,-1,
    145,0,3,1,2,0,0,0,3,1,2,161,1,0,780,0,-1,-1,0,784,0,-1,-1,0,786,0,-1,-1,
    146,0,4,1,4,0,0,0,4,1,4,162,1,0,789,0,-1,-1,0,794,0,-1,-1,0,796,0,-1,-1,
    147,0,5,1,4,0,0,0,5,1,4,163,1,0,801,0,-1,-1,0,807,0,-1,-1,0,809,0,-1,-1,
    148,0,2,1,2,0,0,0,2,1,2,164,1,0,814,0,-1,-1,0,817,0,-1,-1,0,819,0,-1,-1,
    149,0,3,1,2,0,0,0,3,1,2,165,1,0,822,0,-1,-1,0,826,0,-1,-1,0,828,0,-1,-1,
    150,0,4,1,5,0,0,0,4,1,5,166,1,0,831,0,-1,-1,0,836,0,-1,-1,0,838,0,-1,-1,
    151,0,5,1,5,0,0,0,5,1,5,167,1,0,844,0,-1,-1,0,850,0,-1,-1,0,852,0,-1,-1,
    152,0,2,1,3,0,0,0,2,1,3,168,1,0,858,0,-1,-1,0,861,0,-1,-1,0,863,0,-1,-1,
    153,0,3,1,3,0,0,0,3,1,3,169,1,0,867,0,-1,-1,0,871,0,-1,-1,0,873,0,-1,-1,
    154,0,3,2,3,0,0,0,3,2,3,170,1,0,877,0,-1,-1,0,881,0,-1,-1,0,884,0,-1,-1,
    155,0,8,5,8,0,0,0,8,5,8,171,5,0,888,0,-1,-1,0,897,0,-1,-1,0,903,0,-1,-1,
    156,0,3,2,3,0,0,0,3,2,3,176,1,0,912,0,-1,-1,0,916,0,-1,-1,0,919,0,-1,-1,
    157,0,1,1,1,0,0,0,1,1,1,177,1,0,923,0,-1,-1,0,925,0,-1,-1,0,927,0,-1,-1,
    158,0,1,1,1,0,0,0,1,1,1,178,1,0,929,0,-1,-1,0,931,0,-1,-1,0,933,0,-1,-1,
    159,0,1,1,1,0,0,0,1,1,1,179,1,0,935,0,-1,-1,0,937,0,-1,-1,0,939,0,-1,-1,
    160,0,1,1,1,0,0,0,1,1,1,180,1,0,941,0,-1,-1,0,943,0,-1,-1,0,945,0,-1,-1,
    161,0,1,1,1,0,0,0,1,1,1,181,1,0,947,0,-1,-1,0,949,0,-1,-1,0,951,0,-1,-1,
    162,0,1,1,1,0,0,0,1,1,1,182,1,0,953,0,-1,-1,0,955,0,-1,-1,0,957,0,-1,-1,
    163,0,1,1,1,0,0,0,1,1,1,183,1,0,959,0,-1,-1,0,961,0,-1,-1,0,963,0,-1,-1,
    164,0,1,1,1,0,0,0,1,1,1,184,1,0,965,0,-1,-1,0,967,0,-1,-1,0,969,0,-1,-1,
    165,0,1,1,1,0,0,0,1,1,1,185,1,0,971,0,-1,-1,0,973,0,-1,-1,0,975,0,-1,-1,
    166,0,1,1,1,0,0,0,1,1,1,186,1,0,977,0,-1,-1,0,979,0,-1,-1,0,981,0,-1,-1,
    167,0,1,1,1,0,0,0,1,1,1,187,1,0,983,0,-1,-1,0,985,0,-1,-1,0,987,0,-1,-1,
    168,0,1,1,1,0,0,0,1,1,1,188,1,0,989,0,-1,-1,0,991,0,-1,-1,0,993,0,-1,-1,
    169,0,1,1,1,0,0,0,1,1,1,189,1,0,995,0,-1,-1,0,997,0,-1,-1,0,999,0,-1,-1,
    170,0,1,1,1,0,0,0,1,1,1,190,1,0,1001,0,-1,-1,0,1003,0,-1,-1,0,1005,0,-1,-1,
    171,0,3,2,2,0,0,0,3,2,2,191,1,0,1007,0,-1,-1,0,1011,0,-1,-1,0,1014,0,-1,-1,
    172,0,3,2,2,0,0,0,3,2,2,192,1,0,1017,0,-1,-1,0,1021,0,-1,-1,0,1024,0,-1,-1,
    173,0,2,2,3,0,0,0,2,2,3,193,1,0,1027,0,-1,-1,0,1030,0,-1,-1,0,1033,0,-1,-1,
    174,0,2,2,3,0,0,0,2,2,3,194,1,0,1037,0,-1,-1,0,1040,0,-1,-1,0,1043,0,-1,-1,
    175,0,3,2,2,0,0,0,3,2,2,195,1,0,1047,0,-1,-1,0,1051,0,-1,-1,0,1054,0,-1,-1,
    176,0,3,2,2,0,0,0,3,2,2,196,1,0,1057,0,-1,-1,0,1061,0,-1,-1,0,1064,0,-1,-1,
    177,0,2,2,3,0,0,0,2,2,3,197,1,0,1067,0,-1,-1,0,1070,0,-1,-1,0,1073,0,-1,-1,
    178,0,2,2,3,0,0,0,2,2,3,198,1,0,1077,0,-1,-1,0,1080,0,-1,-1,0,1083,0,-1,-1,
    179,0,1,1,1,0,0,0,1,1,1,199,1,0,1087,0,-1,-1,0,1089,0,-1,-1,0,1091,0,-1,-1,
    180,1,4,2,4,1,0,1,3,1,3,200,1,4,-1,0,-1,-1,2,-1,0,-1,-1,4,-1,0,-1,-1,
    181,1,4,4,2,1,1,1,3,3,2,201,1,4,-1,0,-1,-1,4,-1,0,-1,-1,2,-1,0,-1,-1,
    182,1,4,4,2,1,1,0,3,3,1,202,1,4,-1,0,-1,-1,4,-1,0,-1,-1,2,-1,0,-1,-1,
    183,1,2,4,4,1,1,1,2,3,3,203,1,2,-1,0,-1,-1,4,-1,0,-1,-1,4,-1,0,-1,-1,
    184,1,2,4,4,0,1,1,1,3,3,204,1,2,-1,0,-1,-1,4,-1,0,-1,-1,4,-1,0,-1,-1,
    185,0,1,1,1,0,0,0,1,1,1,205,1,0,1093,0,-1,-1,0,1095,0,-1,-1,0,1097,0,-1,-1,
    186,0,1,1,1,0,0,0,1,1,1,206,1,0,1099,0,-1,-1,0,1101,0,-1,-1,0,1103,0,-1,-1,
    187,0,1,1,1,0,0,0,1,1,1,207,1,0,1105,0,-1,-1,0,1107,0,-1,-1,0,1109,0,-1,-1,
    188,0,1,1,1,0,0,0,1,1,1,208,1,0,1111,0,-1,-1,0,1113,0,-1,-1,0,1115,0,-1,-1,
    189,0,1,1,1,0,0,0,1,1,1,209,1,0,1117,0,-1,-1,0,1119,0,-1,-1,0,1121,0,-1,-1,
    190,0,10,6,10,1,0,0,9,6,10,210,10,0,1123,0,-1,-1,0,1134,0,-1,-1,0,1141,0,-1,-1,
    191,0,10,6,10,0,0,1,10,6,9,220,10,0,1152,0,-1,-1,0,1163,0,-1,-1,0,1170,0,-1,-1,
    192,0,7,4,7,0,0,0,7,4,7,230,4,0,1181,0,-1,-1,0,1189,0,-1,-1,0,1194,0,-1,-1,
    193,0,8,6,6,0,1,0,8,6,6,234,5,0,1202,0,-1,-1,0,1211,0,-1,-1,0,1218,0,-1,-1,
    194,0,8,6,6,0,1,0,8,6,6,239,5,0,1225,0,-1,-1,0,1234,0,-1,-1,0,1241,0,-1,-1,
    195,0,6,6,8,0,1,0,6,6,8,244,5,0,1248,0,-1,-1,0,1255,0,-1,-1,0,1262,0,-1,-1,
    196,0,6,6,8,0,1,0,6,6,8,249,5,0,1271,0,-1,-1,0,1278,0,-1,-1,0,1285,0,-1,-1,
    197,0,1,1,1,0,0,0,1,1,1,254,1,0,1294,0,-1,-1,0,1296,0,-1,-1,0,1298,0,-1,-1,
    198,1,8,8,1,3,3,0,5,5,1,255,1,8,-1,0,-1,-1,8,-1,0,-1,-1,1,-1,0,-1,-1,
    199,1,1,8,8,0,3,3,1,5,5,256,1,1,-1,0,-1,-1,8,-1,0,-1,-1,8,-1,0,-1,-1,
    200,1,8,1,8,3,0,3,5,1,5,257,1,8,-1,0,-1,-1,1,-1,0,-1,-1,8,-1,0,-1,-1,
    201,0,3,3,3,0,0,0,3,3,3,258,1,0,1300,0,-1,-1,0,1304,0,-1,-1,0,1308,0,-1,-1,
    202,0,2,3,3,0,0,0,2,3,3,259,1,0,1312,0,-1,-1,0,1315,0,-1,-1,0,1319,0,-1,-1,
    203,0,3,2,3,0,0,0,3,2,3,260,1,0,1323,0,-1,-1,0,1327,0,-1,-1,0,1330,0,-1,-1,
    204,0,2,2,3,0,0,0,2,2,3,261,1,0,1334,0,-1,-1,0,1337,0,-1,-1,0,1340,0,-1,-1,
    205,0,3,3,2,0,0,0,3,3,2,262,1,0,1344,0,-1,-1,0,1348,0,-1,-1,0,1352,0,-1,-1,
    206,0,2,3,2,0,0,0,2,3,2,263,1,0,1355,0,-1,-1,0,1358,0,-1,-1,0,1362,0,-1,-1,
    207,0,3,2,2,0,0,0,3,2,2,264,1,0,1365,0,-1,-1,0,1369,0,-1,-1,0,1372,0,-1,-1,
    208,0,2,2,2,0,0,0,2,2,2,265,1,0,1375,0,-1,-1,0,1378,0,-1,-1,0,1381,0,-1,-1,
    209,0,3,3,2,0,0,0,3,3,2,266,1,0,1384,0,-1,-1,0,1388,0,-1,-1,0,1392,0,-1,-1,
    210,0,2,3,2,0,0,0,2,3,2,267,1,0,1395,0,-1,-1,0,1398,0,-1,-1,0,1402,0,-1,-1,
    211,0,3,2,2,0,0,0,3,2,2,268,1,0,1405,0,-1,-1,0,1409,0,-1,-1,0,1412,0,-1,-1,
    212,0,2,2,2,0,0,0,2,2,2,269,1,0,1415,0,-1,-1,0,1418,0,-1,-1,0,1421,0,-1,-1,
    213,0,3,3,1,0,0,0,3,3,1,270,1,0,1424,0,-1,-1,0,1428,0,-1,-1,0,1432,0,-1,-1,
    214,0,2,3,1,0,0,0,2,3,1,271,1,0,1434,0,-1,-1,0,1437,0,-1,-1,0,1441,0,-1,-1,
    215,0,3,2,1,0,0,0,3,2,1,272,1,0,1443,0,-1,-1,0,1447,0,-1,-1,0,1450,0,-1,-1,
    216,0,2,2,1,0,0,0,2,2,1,273,1,0,1452,0,-1,-1,0,1455,0,-1,-1,0,1458,0,-1,-1,
    217,0,2,3,3,0,0,0,2,3,3,274,1,0,1460,0,-1,-1,0,1463,0,-1,-1,0,1467,0,-1,-1,
    218,0,1,3,3,0,0,0,1,3,3,275,1,0,1471,0,-1,-1,0,1473,0,-1,-1,0,1477,0,-1,-1,
    219,0,2,2,3,0,0,0,2,2,3,276,1,0,1481,0,-1,-1,0,1484,0,-1,-1,0,1487,0,-1,-1,
    220,0,1,2,3,0,0,0,1,2,3,277,1,0,1491,0,-1,-1,0,1493,0,-1,-1,0,1496,0,-1,-1,
    221,0,2,3,2,0,0,0,2,3,2,278,1,0,1500,0,-1,-1,0,1503,0,-1,-1,0,1507,0,-1,-1,
    222,0,1,3,2,0,0,0,1,3,2,279,1,0,1510,0,-1,-1,0,1512,0,-1,-1,0,1516,0,-1,-1,
    223,0,2,2,2,0,0,0,2,2,2,280,1,0,1519,0,-1,-1,0,1522,0,-1,-1,0,1525,0,-1,-1,
    224,0,1,2,2,0,0,0,1,2,2,281,1,0,1528,0,-1,-1,0,1530,0,-1,-1,0,1533,0,-1,-1,
    225,0,2,3,2,0,0,0,2,3,2,282,1,0,1536,0,-1,-1,0,1539,0,-1,-1,0,1543,0,-1,-1,
    226,0,1,3,2,0,0,0,1,3,2,283,1,0,1546,0,-1,-1,0,1548,0,-1,-1,0,1552,0,-1,-1,
    227,0,2,2,2,0,0,0,2,2,2,284,1,0,1555,0,-1,-1,0,1558,0,-1,-1,0,1561,0,-1,-1,
    228,0,1,2,2,0,0,0,1,2,2,285,1,0,1564,0,-1,-1,0,1566,0,-1,-1,0,1569,0,-1,-1,
    229,0,2,3,1,0,0,0,2,3,1,286,1,0,1572,0,-1,-1,0,1575,0,-1,-1,0,1579,0,-1,-1,
    230,0,1,1,1,0,0,0,1,1,1,287,1,0,1581,0,-1,-1,0,1583,0,-1,-1,0,1585,0,-1,-1,
    231,0,2,2,1,0,0,0,2,2,1,288,1,0,1587,0,-1,-1,0,1590,0,-1,-1,0,1593,0,-1,-1,
    232,0,1,1,1,0,0,0,1,1,1,289,1,0,1595,0,-1,-1,0,1597,0,-1,-1,0,1599,0,-1,-1,
    233,0,3,2,3,0,0,0,3,2,3,290,1,0,1601,0,-1,-1,0,1605,0,-1,-1,0,1608,0,-1,-1,
    234,0,2,2,3,0,0,0,2,2,3,291,1,0,1612,0,-1,-1,0,1615,0,-1,-1,0,1618,0,-1,-1,
    235,0,3,1,3,0,0,0,3,1,3,292,1,0,1622,0,-1,-1,0,1626,0,-1,-1,0,1628,0,-1,-1,
    236,0,2,1,3,0,0,0,2,1,3,293,1,0,1632,0,-1,-1,0,1635,0,-1,-1,0,1637,0,-1,-1,
    237,0,3,2,2,0,0,0,3,2,2,294,1,0,1641,0,-1,-1,0,1645,0,-1,-1,0,1648,0,-1,-1,
    238,0,2,2,2,0,0,0,2,2,2,295,1,0,1651,0,-1,-1,0,1654,0,-1,-1,0,1657,0,-1,-1,
    239,0,3,1,2,0,0,0,3,1,2,296,1,0,1660,0,-1,-1,0,1664,0,-1,-1,0,1666,0,-1,-1,
    240,0,2,1,2,0,0,0,2,1,2,297,1,0,1669,0,-1,-1,0,1672,0,-1,-1,0,1674,0,-1,-1,
    241,0,3,2,2,0,0,0,3,2,2,298,1,0,1677,0,-1,-1,0,1681,0,-1,-1,0,1684,0,-1,-1,
    242,0,2,2,2,0,0,0,2,2,2,299,1,0,1687,0,-1,-1,0,1690,0,-1,-1,0,1693,0,-1,-1,
    243,0,3,1,2,0,0,0,3,1,2,300,1,0,1696,0,-1,-1,0,1700,0,-1,-1,0,1702,0,-1,-1,
    244,0,2,1,2,0,0,0,2,1,2,301,1,0,1705,0,-1,-1,0,1708,0,-1,-1,0,1710,0,-1,-1,
    245,0,3,2,1,0,0,0,3,2,1,302,1,0,1713,0,-1,-1,0,1717,0,-1,-1,0,1720,0,-1,-1,
    246,0,2,2,1,0,0,0,2,2,1,303,1,0,1722,0,-1,-1,0,1725,0,-1,-1,0,1728,0,-1,-1,
    247,0,1,1,1,0,0,0,1,1,1,304,1,0,1730,0,-1,-1,0,1732,0,-1,-1,0,1734,0,-1,-1,
    248,0,1,1,1,0,0,0,1,1,1,305,1,0,1736,0,-1,-1,0,1738,0,-1,-1,0,1740,0,-1,-1,
    249,0,2,2,3,0,0,0,2,2,3,306,1,0,1742,0,-1,-1,0,1745,0,-1,-1,0,1748,0,-1,-1,
    250,0,1,2,3,0,0,0,1,2,3,307,1,0,1752,0,-1,-1,0,1754,0,-1,-1,0,1757,0,-1,-1,
    251,0,2,1,3,0,0,0,2,1,3,308,1,0,1761,0,-1,-1,0,1764,0,-1,-1,0,1766,0,-1,-1,
    252,0,1,1,1,0,0,0,1,1,1,309,1,0,1770,0,-1,-1,0,1772,0,-1,-1,0,1774,0,-1,-1,
    253,0,2,2,2,0,0,0,2,2,2,310,1,0,1776,0,-1,-1,0,1779,0,-1,-1,0,1782,0,-1,-1,
    254,0,1,2,2,0,0,0,1,2,2,311,1,0,1785,0,-1,-1,0,1787,0,-1,-1,0,1790,0,-1,-1,
    255,0,2,1,2,0,0,0,2,1,2,312,1,0,1793,0,-1,-1,0,1796,0,-1,-1,0,1798,0,-1,-1,
    256,0,1,1,1,0,0,0,1,1,1,313,1,0,1801,0,-1,-1,0,1803,0,-1,-1,0,1805,0,-1,-1,
    257,0,2,2,2,0,0,0,2,2,2,314,1,0,1807,0,-1,-1,0,1810,0,-1,-1,0,1813,0,-1,-1,
    258,0,1,2,2,0,0,0,1,2,2,315,1,0,1816,0,-1,-1,0,1818,0,-1,-1,0,1821,0,-1,-1,
    259,0,2,1,2,0,0,0,2,1,2,316,1,0,1824,0,-1,-1,0,1827,0,-1,-1,0,1829,0,-1,-1,
    260,0,1,1,1,0,0,0,1,1,1,317,1,0,1832,0,-1,-1,0,1834,0,-1,-1,0,1836,0,-1,-1,
    261,0,2,2,1,0,0,0,2,2,1,318,1,0,1838,0,-1,-1,0,1841,0,-1,-1,0,1844,0,-1,-1,
    262,0,1,1,1,0,0,0,1,1,1,319,1,0,1846,0,-1,-1,0,1848,0,-1,-1,0,1850,0,-1,-1,
    263,0,1,1,1,0,0,0,1,1,1,320,1,0,1852,0,-1,-1,0,1854,0,-1,-1,0,1856,0,-1,-1,
    264,0,1,1,1,0,0,0,1,1,1,321,1,0,1858,0,-1,-1,0,1860,0,-1,-1,0,1862,0,-1,-1,
    265,0,1,1,1,0,0,0,1,1,1,322,1,0,1864,0,-1,-1,0,1866,0,-1,-1,0,1868,0,-1,-1,
    266,0,1,1,1,0,0,0,1,1,1,323,1,0,1870,0,-1,-1,0,1872,0,-1,-1,0,1874,0,-1,-1,
    267,0,1,1,1,0,0,0,1,1,1,324,1,0,1876,0,-1,-1,0,1878,0,-1,-1,0,1880,0,-1,-1,
    268,0,1,1,1,0,0,0,1,1,1,325,1,0,1882,0,-1,-1,0,1884,0,-1,-1,0,1886,0,-1,-1,
    269,0,1,1,1,0,0,0,1,1,1,326,1,0,1888,0,-1,-1,0,1890,0,-1,-1,0,1892,0,-1,-1,
    270,0,1,1,1,0,0,0,1,1,1,327,1,0,1894,0,-1,-1,0,1896,0,-1,-1,0,1898,0,-1,-1,
    271,1,8,8,8,3,0,3,5,3,5,328,8,8,-1,0,-1,-1,8,-1,0,-1,-1,8,-1,0,-1,-1,
    272,0,1,1,1,0,0,0,1,1,1,336,1,0,1900,0,-1,-1,0,1902,0,-1,-1,0,1904,0,-1,-1,
    273,1,8,8,8,1,0,1,7,3,7,337,8,8,-1,0,-1,-1,8,-1,0,-1,-1,8,-1,0,-1,-1,
    274,0,1,1,1,0,0,0,1,1,1,345,1,0,1906,0,-1,-1,0,1908,0,-1,-1,0,1910,0,-1,-1,
    275,0,1,1,1,0,0,0,1,1,1,346,1,0,1912,0,-1,-1,0,1914,0,-1,-1,0,1916,0,-1,-1,
    276,0,1,1,1,0,0,0,1,1,1,347,1,0,1918,1,12,-1,0,1920,1,0,-1,0,1922,1,12,-1,
    277,0,8,8,8,0,0,0,8,8,8,348,8,8,-1,0,-1,-1,8,-1,0,-1,-1,8,-1,0,-1,-1,
    278,0,6,6,10,1,0,1,5,6,9,356,6,0,1924,0,-1,-1,0,1931,0,-1,-1,0,1938,0,-1,-1,
    279,0,10,6,6,1,0,1,9,6,5,362,6,0,1949,0,-1,-1,0,1960,0,-1,-1,0,1967,0,-1,-1,
    280,0,6,10,6,1,1,0,5,9,6,368,6,0,1974,0,-1,-1,0,1981,0,-1,-1,0,1992,0,-1,-1,
    281,0,6,10,6,1,1,0,5,9,6,374,6,0,1999,0,-1,-1,0,2006,0,-1,-1,0,2017,0,-1,-1,
    282,0,6,10,6,0,1,1,6,9,5,380,6,0,2024,0,-1,-1,0,2031,0,-1,-1,0,2042,0,-1,-1,
    283,0,6,10,6,0,1,1,6,9,5,386,6,0,2049,0,-1,-1,0,2056,0,-1,-1,0,2067,0,-1,-1,
    284,0,6,6,10,1,0,1,5,6,9,392,6,0,2074,0,-1,-1,0,2081,0,-1,-1,0,2088,0,-1,-1,
    285,0,10,6,6,1,0,1,9,6,5,398,6,0,2099,0,-1,-1,0,2110,0,-1,-1,0,2117,0,-1,-1,
    286,1,4,8,4,0,0,0,4,7,4,404,2,4,-1,0,-1,-1,8,-1,0,-1,-1,4,-1,0,-1,-1,
    287,0,1,1,1,0,0,0,1,1,1,406,1,0,2124,0,-1,-1,0,2126,0,-1,-1,0,2128,0,-1,-1,
    288,1,1,1,4,0,0,1,1,1,3,407,1,1,-1,0,-1,-1,1,-1,0,-1,-1,4,-1,0,-1,-1,
    289,1,4,1,1,1,0,0,3,1,1,408,1,4,-1,0,-1,-1,1,-1,0,-1,-1,1,-1,0,-1,-1,
    290,0,8,9,8,1,2,1,7,9,7,409,9,0,2130,0,-1,-1,0,2139,0,-1,-1,0,2149,0,-1,-1,
    291,0,8,10,7,1,2,0,7,9,6,418,9,0,2158,0,-1,-1,0,2167,0,-1,-1,0,2178,0,-1,-1,
    292,0,8,10,7,1,2,1,7,9,7,427,9,0,2186,0,-1,-1,0,2195,0,-1,-1,0,2206,0,-1,-1,
    293,0,7,10,8,0,2,1,6,9,7,436,9,0,2214,0,-1,-1,0,2222,0,-1,-1,0,2233,0,-1,-1,
    294,0,7,10,8,1,2,1,7,9,7,445,9,0,2242,0,-1,-1,0,2250,0,-1,-1,0,2261,0,-1,-1,
    295,0,8,10,6,1,2,0,7,9,6,454,8,0,2270,0,-1,-1,0,2279,0,-1,-1,0,2290,0,-1,-1,
    296,0,6,10,8,0,2,1,6,9,7,462,8,0,2297,0,-1,-1,0,2304,0,-1,-1,0,2315,0,-1,-1,
    297,0,10,9,10,3,1,3,7,6,7,470,15,0,2324,0,-1,-1,0,2335,0,-1,-1,0,2345,0,-1,-1,
    298,0,3,2,3,0,0,0,3,2,3,485,1,0,2356,0,-1,-1,0,2360,0,-1,-1,0,2363,0,-1,-1,
    299,0,1,1,1,0,0,0,1,1,1,486,1,0,2367,0,-1,-1,0,2369,0,-1,-1,0,2371,0,-1,-1,
    300,0,8,8,8,0,0,0,8,8,8,487,8,8,-1,0,-1,-1,8,-1,0,-1,-1,0,2373,0,-1,-1,
    301,0,1,1,1,0,0,0,1,1,1,495,1,0,2382,0,-1,-1,0,2384,0,-1,-1,0,2386,0,-1,-1,
    302,0,1,1,1,0,0,0,1,1,1,496,1,0,2388,0,-1,-1,0,2390,0,-1,-1,0,2392,0,-1,-1,
    303,0,1,1,1,0,0,0,1,1,1,497,1,0,2394,0,-1,-1,0,2396,0,-1,-1,0,2398,0,-1,-1,
    304,0,1,1,1,0,0,0,1,1,1,498,1,0,2400,0,-1,-1,0,2402,0,-1,-1,0,2404,0,-1,-1,
    305,0,3,2,3,0,0,0,3,2,3,499,1,0,2406,0,-1,-1,0,2410,0,-1,-1,0,2413,0,-1,-1,
    306,0,1,1,1,0,0,0,1,1,1,500,1,0,2417,0,-1,-1,0,2419,0,-1,-1,0,2421,0,-1,-1,
    307,0,1,1,1,0,0,0,1,1,1,501,1,0,2423,0,-1,-1,0,2425,0,-1,-1,0,2427,0,-1,-1,
    308,0,1,1,1,0,0,0,1,1,1,502,1,0,2429,0,-1,-1,0,2431,0,-1,-1,0,2433,0,-1,-1,
    309,0,1,1,1,0,0,0,1,1,1,503,1,0,2435,0,-1,-1,0,2437,0,-1,-1,0,2439,0,-1,-1,
    310,0,1,1,1,0,0,0,1,1,1,504,1,0,2441,0,-1,-1,0,2443,0,-1,-1,0,2445,0,-1,-1,
    311,0,1,1,1,0,0,0,1,1,1,505,1,0,2447,0,-1,-1,0,2449,0,-1,-1,0,2451,0,-1,-1,
    312,0,1,1,1,0,0,0,1,1,1,506,1,0,2453,0,-1,-1,0,2455,0,-1,-1,0,2457,0,-1,-1,
    313,0,1,1,1,0,0,0,1,1,1,507,1,0,2459,0,-1,-1,0,2461,0,-1,-1,0,2463,0,-1,-1,
    314,0,1,1,1,0,0,0,1,1,1,508,1,0,2465,0,-1,-1,0,2467,0,-1,-1,0,2469,0,-1,-1,
    315,0,1,1,1,0,0,0,1,1,1,509,1,0,2471,0,-1,-1,0,2473,0,-1,-1,0,2475,0,-1,-1,
    316,0,1,1,1,0,0,0,1,1,1,510,1,0,2477,0,-1,-1,0,2479,0,-1,-1,0,2481,0,-1,-1,
    317,0,1,1,1,0,0,0,1,1,1,511,1,0,2483,0,-1,-1,0,2485,0,-1,-1,0,2487,0,-1,-1,
    318,0,1,1,1,0,0,0,1,1,1,512,1,0,2489,0,-1,-1,0,2491,0,-1,-1,0,2493,0,-1,-1,
    319,0,1,1,1,0,0,0,1,1,1,513,1,0,2495,0,-1,-1,0,2497,0,-1,-1,0,2499,0,-1,-1,
    320,0,1,1,1,0,0,0,1,1,1,514,1,0,2501,0,-1,-1,0,2503,0,-1,-1,0,2505,0,-1,-1,
    321,0,1,1,1,0,0,0,1,1,1,515,1,0,2507,0,-1,-1,0,2509,0,-1,-1,0,2511,0,-1,-1,
    322,0,1,1,1,0,0,0,1,1,1,516,1,0,2513,0,-1,-1,0,2515,0,-1,-1,0,2517,0,-1,-1,
    323,0,1,1,1,0,0,0,1,1,1,517,1,0,2519,0,-1,-1,0,2521,0,-1,-1,0,2523,0,-1,-1,
    324,0,1,1,1,0,0,0,1,1,1,518,1,0,2525,0,-1,-1,0,2527,0,-1,-1,0,2529,0,-1,-1,
    325,0,1,1,1,0,0,0,1,1,1,519,1,0,2531,0,-1,-1,0,2533,0,-1,-1,0,2535,0,-1,-1,
    326,0,1,1,1,0,0,0,1,1,1,520,1,0,2537,0,-1,-1,0,2539,0,-1,-1,0,2541,0,-1,-1,
    327,0,1,1,1,0,0,0,1,1,1,521,1,0,2543,0,-1,-1,0,2545,0,-1,-1,0,2547,0,-1,-1,
    328,0,1,1,1,0,0,0,1,1,1,522,1,0,2549,0,-1,-1,0,2551,0,-1,-1,0,2553,0,-1,-1,
    329,0,1,1,1,0,0,0,1,1,1,523,1,0,2555,0,-1,-1,0,2557,0,-1,-1,0,2559,0,-1,-1,
    330,0,1,1,1,0,0,0,1,1,1,524,1,0,2561,0,-1,-1,0,2563,0,-1,-1,0,2565,0,-1,-1,
    331,0,1,1,1,0,0,0,1,1,1,525,1,0,2567,1,24,-1,0,2569,1,0,-1,0,2571,1,24,-1,
    332,0,1,1,1,0,0,0,1,1,1,526,1,0,2573,1,24,-1,0,2575,1,0,-1,0,2577,1,24,-1,
    333,0,1,1,1,0,0,0,1,1,1,527,1,0,2579,1,24,-1,0,2581,1,0,-1,0,2583,1,24,-1,
    334,0,4,1,4,1,0,1,3,1,3,528,1,4,-1,1,24,-1,1,-1,1,0,-1,4,-1,1,24,-1,
    335,0,1,1,1,0,0,0,1,1,1,529,1,0,2585,1,24,-1,0,2587,1,0,-1,0,2589,1,24,-1,
    336,0,8,1,8,1,0,1,7,1,7,530,1,8,-1,1,24,-1,1,-1,1,0,-1,8,-1,1,24,-1,
    337,1,8,2,8,0,0,0,8,2,8,531,2,8,-1,0,-1,-1,2,-1,0,-1,-1,8,-1,0,-1,-1,
    338,0,1,1,1,0,0,0,1,1,1,533,1,0,2591,0,-1,-1,0,2593,0,-1,-1,0,2595,0,-1,-1,
    339,0,1,1,1,0,0,0,1,1,1,534,1,0,2597,0,-1,-1,0,2599,0,-1,-1,0,2601,0,-1,-1,
};
static const uint64_t SHAPE_EXPECT[] = { /* basic, collide, moved */
    0xA2AFBBDECF90D020ULL, 0x83A164B05BD1CE8BULL, 0x9C6FB75610B63F54ULL,
    0xDE60D6885443AA20ULL, 0xF042B42FC6A0895DULL, 0x5336CB3FA90AC119ULL,
    0x53EB8996E2F40CDBULL, 0x28E6CA1BD635B436ULL, 0xFA598E58266BA0CDULL,
    0x6CB8E4EC96A8AB9CULL, 0xD1EB8DD33EF614DEULL, 0x29E86A8C84C57152ULL,
    0xAB665CCD2833CF37ULL, 0x53E67C1EF0B39635ULL, 0x62813565FFC196F2ULL,
    0xA932B2FECFF1E33CULL, 0x05DA0BE709030CC3ULL, 0x499D6048E17E2926ULL,
    0x282398706FEDCDB1ULL, 0x94C229A6087B6ECFULL, 0x78034EA0DBD2D0A4ULL,
    0x11BC04C2971F92C3ULL, 0x97CE00C85464E781ULL, 0x79221C8AA61E4377ULL,
    0x33CB2F85DFFDF986ULL, 0xCCEFE663ADBBCF0CULL, 0xBF8DD1F8EDEDF226ULL,
    0x8EE25951E732692EULL, 0x78E624FF661AB321ULL, 0xE255A9847FD6CA49ULL,
    0xFA050406529605C9ULL, 0xDFE0979DFD3BA278ULL, 0x57A0C0B6DA69E972ULL,
    0xC50FDAA6B3F7C8BAULL, 0xC92025989FF89F52ULL, 0x32D8E4C6094BECADULL,
    0x678A33F9FF3DA632ULL, 0x4A5B96C66C64427DULL, 0x4CA744D62D4735BDULL,
    0xD137F8A46D1692BAULL, 0x1B6C1A9862D5B4C5ULL, 0x0FB3CBF27A30DB67ULL,
    0xBC3877BCAB6F1785ULL, 0x4B6504C5A92623F1ULL, 0x2046A04AA405D81EULL,
    0xFEB7DD123FD0449DULL, 0xF498D537791A7BA5ULL, 0x00D2B2A78BD42F6FULL,
    0x60E98FA0F28CBEA2ULL, 0xE2FD6D786969FD6FULL, 0x3AF89C1A5FD656ADULL,
    0xA80AD5D423743805ULL, 0xECCA42CC03A7F9D8ULL, 0x2D596FAFBC5EBD17ULL,
    0x4FC6CBC1B5D7A7E7ULL, 0x415192D182E92FE6ULL, 0xD3AA560291CAA68BULL,
    0xE7FB225B6405C61EULL, 0xA30B7AF835356958ULL, 0xB019CC4907F97138ULL,
    0x2FA5EC03F9BF9952ULL, 0x113E16EE844A82C2ULL, 0xB40A81A7AFF36E8DULL,
    0x552627C2FEDB6510ULL, 0xAE283184AE375F73ULL, 0x88F65A3BE3C22B39ULL,
    0x7885BFB8E2F45631ULL, 0xFF51CC97BA21B2E8ULL, 0x1D761F0B4BC7F7FAULL,
    0x4A428CA087386D5BULL, 0x4D5533EF158FCBFBULL, 0xC8D44F4CF51DD7A2ULL,
    0xBF39EC05CC81DE6EULL, 0x67756A4C8A3A7589ULL, 0x02D88E663A59485BULL,
    0x613ACF8BF004B407ULL, 0x46938E7402FA7B63ULL, 0x1B5AC4CEAF420DB4ULL,
    0xD84C255FB6C1AF06ULL, 0x4332370729232AE2ULL, 0x9614618350340786ULL,
    0xA4C9617246C44212ULL, 0xED17084B9B6D3BC3ULL, 0xB019CC4907F97138ULL,
    0x5EE3AC93F0C4F540ULL, 0x62AE5D5CE43FF41CULL, 0xE42D00859ABA80D5ULL,
    0xFB6E0B02F065527FULL, 0xC12352A944038E69ULL, 0x566CF1AA6256D969ULL,
    0x38E36CE751D35DB1ULL, 0x460C7C8C9A7EA55DULL, 0x2E9967438953612DULL,
    0x7BFCB3FCCF432422ULL, 0x6B1E15E108C2AEB1ULL, 0x701C8BB0BF23AE5BULL,
    0x84AF9E4D8B1341EBULL, 0xF9DFDA9BBB732CBCULL, 0x0C4FC546DAC2148FULL,
    0x417040088328FC76ULL, 0xBAF6991C70E9E3D6ULL, 0x11580CCA7FE5A34BULL,
    0x9AA3AC8596405605ULL, 0xFFC3DE0DCC45AD7FULL, 0xAF40D5AC5DE19683ULL,
    0x67E401ED37C875D4ULL, 0xEADD168A05F29B6EULL, 0xC85C40A1BFC47D85ULL,
    0x06830E83CA65232DULL, 0x1B59D8F8C82E90A2ULL, 0x6BE146246E37E9DCULL,
    0x9ADE40BC8F5CF994ULL, 0xE33D547852537744ULL, 0x3681E07A14739A87ULL,
    0x5307F7154453D252ULL, 0x91E514F2CA1B821CULL, 0x913741A77009480BULL,
    0xDCF73083289F31C0ULL, 0x4771F7C8BD84FDAFULL, 0x8192403B62C8E5EFULL,
    0x92C1454888CA09C8ULL, 0xF54515EAFBE45CCAULL, 0x0825BB3177A7E654ULL,
    0x794DC8A90C271701ULL, 0xC9455FCCA60720ECULL, 0x95FD0445A08EAFDAULL,
    0x7C192C48E999EFD6ULL, 0x75E995F9444A4500ULL, 0x330AC1F509AF8016ULL,
    0x0C34DD68A3A0D47CULL, 0xFBB322A3C434300CULL, 0x4D9A2D9769C2461DULL,
    0xCBF12D064877334AULL, 0x25D2B5CF5EF9FBB9ULL, 0x515F7C0864587030ULL,
    0x531F046D24B73161ULL, 0x4DDC394A8813DA4AULL, 0x10803113FBB243B0ULL,
    0x36A3C8701F244159ULL, 0x306338E06BB3B107ULL, 0x3B926381ECEE30F2ULL,
    0x658D5E2178421F02ULL, 0xD075B7B22EB6FF6BULL, 0x7D583AB12EAC20BDULL,
    0xEBBE75D81011DC5AULL, 0x0AFC2779D7A200BFULL, 0xEF8BF3C9BB8A76EFULL,
    0xF42A4F58BC83E021ULL, 0x1BDCE903B27BF6F2ULL, 0xA3CC9CAB340EB4A2ULL,
    0x8DFB8F08A26B4EA5ULL, 0x7D09AE1CB98B94EFULL, 0xB1D5DBAFDA68118DULL,
    0x4BD4E2141D2D8462ULL, 0x3C8EC65AF8C4D372ULL, 0x49A6019E4FCBD9A3ULL,
    0xA00783CF57CB2366ULL, 0xFC35BEC322BD7DEFULL, 0x4A7CE57C243CF33CULL,
    0xF19D585B21CB995DULL, 0xD84A4BFCCB52F18DULL, 0x3AAEEE2D142C2F6CULL,
    0x9050AEFABE10CF1AULL, 0xC80D09E157B3DD05ULL, 0xE447608EB54FA192ULL,
    0xDE7B162E2F42239AULL, 0x21AAE9EC75DC3742ULL, 0x8B8D0B5241234F58ULL,
    0x82D0318CDF790F73ULL, 0xFCF38F054643B625ULL, 0x0224A190F1E64392ULL,
    0x73F162A23554F6E8ULL, 0x2107C2858A40758EULL, 0xBA239E300B6AA053ULL,
    0x97040E61F9634C7EULL, 0x4E35F98E34D36711ULL, 0xC3331E6057246AA8ULL,
    0xD8DC833D6F2D6A26ULL, 0x81904E36DB4D0A9AULL, 0x5FE9D28C278696EAULL,
    0x786D6F5AAE04AF9CULL, 0x5DB2459852741A32ULL, 0x91343DD1604D9EC6ULL,
    0xA677C47D87166295ULL, 0x65BBA222E5674FC5ULL, 0x38CB5B12B3FB2F89ULL,
    0x83E2EC706912A8F2ULL, 0xFF0C48DE8BD6F42FULL, 0x584F4C3C4A8F3238ULL,
    0x9E209BC9A438126DULL, 0x45F1EFBAB945A636ULL, 0x7401F46E587217D2ULL,
    0x92883DD8AC3C22F6ULL, 0xE7EA51F11CD61C23ULL, 0x067F8C87CADFB2A2ULL,
    0xE759639FAF24AACEULL, 0x600FE775AC9DE510ULL, 0xCA201F0B30F05A22ULL,
    0xA969B9E5F565BA30ULL, 0x25A8782A0BB5FC54ULL, 0x1A4246CDB5F71E26ULL,
    0xA523B66E477DD310ULL, 0x1F0895B50DA8EEB6ULL, 0x8B15E4C78EAC8A75ULL,
    0xEBACC080C6D8B956ULL, 0x44E7970B7C017A48ULL, 0x8095CCBE71D0F0CEULL,
    0x6F9574BA00ADD246ULL, 0x9F6149CD4CFC0493ULL, 0xA04578851D65B4E0ULL,
    0x9E0D56E8E7CC8713ULL, 0xA8C094376FFB408AULL, 0x0F4A0348C8FE3D32ULL,
    0xD63E629BE1226944ULL, 0x98BF33BD12B1EA18ULL, 0x51FB771CDDCCED0FULL,
    0xD331E0081A476AA8ULL, 0xFF703A05BDAC26E5ULL, 0x8B3F1F6086189677ULL,
    0xCFAA700D0063777EULL, 0x219083B97AEAD5D8ULL, 0xE186A6B741A5D1D5ULL,
    0x3CE2EA01A45A3DCCULL, 0x8C1520CD7AAE4957ULL, 0xB019CC4907F97138ULL,
    0x465E6CC4169CB8C3ULL, 0xC21A2538BBEA7196ULL, 0xE282FAF8597FE4EDULL,
    0xF4E5A32442D1C7C7ULL, 0xFE4A8972A18002E1ULL, 0x22F6BA905D80B9F9ULL,
    0xDAC85778559DE147ULL, 0x2BD8F1F693DCF2D7ULL, 0x20B2DB6199910F95ULL,
    0x39BA8E0BBBE8E72BULL, 0x71FB38E338D9082AULL, 0xE852B91201CCEACCULL,
    0xCD9A05EC623C8CADULL, 0x6486FD2FABE4878DULL, 0x582018AD85BD535DULL,
    0x144ED7C5872498C9ULL, 0xB66E4B9731A55AF8ULL, 0xE3E4C689FA13374DULL,
    0xCA5B6CB50DA56FBBULL, 0x6730D0126803468EULL, 0xC8CC0F8182F8898AULL,
    0x3F32CCCEA8C53062ULL, 0xAC0C1C7F84B27EA2ULL, 0xCD26D18EAFEE7DB4ULL,
    0xDE27FC15FABEFBF2ULL, 0x4CDFFFF4CC78CA7BULL, 0xD0664691E1569927ULL,
    0x9E0B56E681F1B9B7ULL, 0xCAB3B851BE128CEAULL, 0x4DC7045151F108EEULL,
    0xB566F0193E6DE21CULL, 0xF402641E859700B8ULL, 0x45233AE1C0D63447ULL,
    0x42E7124A762E2D7DULL, 0xE37A2CD8A632EC3FULL, 0x5202DE90F465DD44ULL,
    0x8BF3E443683D42E4ULL, 0xDD931A7B8AD1A1BAULL, 0xF43B26559515372EULL,
    0xE3FDE9307834F6E7ULL, 0xCD7851AFA5D48390ULL, 0xF1AA05A20C1008E8ULL,
    0xF657E69F7AE12FD7ULL, 0x2023FE49235B5B39ULL, 0xEA27345806249FA4ULL,
    0x4E0FDAE597279E42ULL, 0x8DF3105EFBB057F4ULL, 0x29B9B91837D897E3ULL,
    0x6C104D6B1174B0F0ULL, 0xDE5E9E1F76F7F461ULL, 0x7B7350FF59BC560EULL,
    0x90E295DD1533F176ULL, 0x3EB62C332A61093DULL, 0x9211FEFBC21E4B37ULL,
    0xDD8B352846CBE28EULL, 0x5D6F2FB0E8581345ULL, 0xF934131BD73E0B58ULL,
    0xCCB6D053333E528BULL, 0x2DE5CC86C0D3DF32ULL, 0x6D87436D5A5F9896ULL,
    0xC4988217F2307848ULL, 0xD5950FAA5D809C5BULL, 0x3D0268584FD04E99ULL,
    0x2123FFCF6348C19AULL, 0x547E96EB81555EFAULL, 0x1DD6E413AAA81B97ULL,
    0x71109D003B3C1F5DULL, 0x0CF92E261C496511ULL, 0xEC65F87BAAE44BACULL,
    0xFB01B51468963F76ULL, 0xA2B3925BD6DE505AULL, 0x958B773C24638CDDULL,
    0xCAE8B5D92AAE61F8ULL, 0xC5E38C90216934B5ULL, 0x016E4F4AA7793EB1ULL,
    0x2C95F677A45378E8ULL, 0x0AE93D4DDA1B9A42ULL, 0x4D89A2E25D497E35ULL,
    0xCCDD687255F540DEULL, 0x9C7D7F053102CC8EULL, 0x84B2D8B35E05FCF5ULL,
    0xB09CFEE3702DF9BAULL, 0x07F13DE71DF3E4AEULL, 0x33329000D07AF5D1ULL,
    0x5CBFE43F64B49A61ULL, 0xA3291B311EDD845DULL, 0xE034A6E1B2A0C156ULL,
    0x57AC29FEFAEE88EAULL, 0x93685EAEB3EEFA9DULL, 0x8F16A24F16491212ULL,
    0x5C661AB9BEE57DAAULL, 0x46F1EEB5B229133BULL, 0xC89C454683B2083AULL,
    0xC84B507559AE4B16ULL, 0xFAC7D2A4182D15C7ULL, 0x304779708FB6386DULL,
    0x1FAA35942D5F369FULL, 0x406FBC90AA0CA8A3ULL, 0xE33A8020164F67F8ULL,
    0xA767FC82A2A4F7B1ULL, 0xD39ACD740BAE6069ULL, 0xEC345AAEB3197E5DULL,
    0x6E88F14CFFAED5BBULL, 0xADC81D1E43036C24ULL, 0xB7B35C7A61602C1EULL,
    0x7DFCC8C677D5581BULL, 0xD3FC3F583277F10DULL, 0x17A2EC442F575545ULL,
    0x85077E627A283DEEULL, 0x9B45907E47EE6024ULL, 0xDD21AF14FFD747C2ULL,
    0xEA8F7AAB0280CCE1ULL, 0xE811F1D41E82D2CCULL, 0x4B66D9361602DDCCULL,
    0x6504F1F2B4E960CEULL, 0x0E89509192677EEAULL, 0xDE433F9BEC6EAABDULL,
    0xFF4C07E5E7944017ULL, 0xE7E6CE20E4663CFDULL, 0x94E4F37482EF67F3ULL,
    0x7943E4960C8348A2ULL, 0x7FFCDA525ED3812AULL, 0x88C4767F073E8088ULL,
    0x80EE9CA2134A7C89ULL, 0xDD7DF77DB86FBD49ULL, 0x83AEC4AF4966DF9EULL,
    0x917F24C91814D1AFULL, 0x1301BDD754F9E840ULL, 0x212E6A575F6B953BULL,
    0x39D256C033937B48ULL, 0xE26E9B405059B55CULL, 0x397A7E820DB96FFDULL,
    0xF73B7ACD9A4616ABULL, 0x655902E6E1E41C8CULL, 0x3561ABDF89BA2785ULL,
    0x9CC30FCBFBD316DEULL, 0x1ACF1C3ED0BC7B85ULL, 0x59C080EBE9E44990ULL,
    0x7EA471FFCFD6764CULL, 0xE1F2BBB1B7E3202BULL, 0x4B1AEE0C7968F5F6ULL,
    0x687E25D1BF6D8F84ULL, 0x583FC832844C8854ULL, 0xCB038421E693CA3CULL,
    0x783E8DE844B9C37AULL, 0xFEC254A83484618EULL, 0xB2304D623C4AF6D0ULL,
    0xF6453AC319D94141ULL, 0x1A829CB9C17661EBULL, 0xADEE01EFDFE890AEULL,
    0x8F6B3D52635223DAULL, 0x8ADA26FB667B07B4ULL, 0x0C5536BF60D40270ULL,
    0x24F8D952D065FB89ULL, 0x7284256974E61636ULL, 0x1C12E20DA2E75010ULL,
    0xC625E0A05EDBE6CCULL, 0x24C6D94B343483B0ULL, 0xD9DB2D036EF115EAULL,
    0x4CF4B80E1B0E7E39ULL, 0x3E1B055838FC86A9ULL, 0x334B777E067D2CE1ULL,
    0xB6A94B6E547FF988ULL, 0x8AF4FFB9EBA50C89ULL, 0x8C919D22E2250D85ULL,
    0xC3806D2B21AE8015ULL, 0x132DE657F3E1283FULL, 0xE2877087316F3E69ULL,
    0x1AD6651D5D329C3FULL, 0xD70822395F2F41B3ULL, 0xC9BF40D41B734981ULL,
    0x73DB92A221BD39F8ULL, 0x041B125559A1EDDBULL, 0xA161FD413886EBC9ULL,
    0x1B835F5F140BB20DULL, 0xC3F04A5A9A5F0525ULL, 0x4E540F4DAD3964EDULL,
    0x587E37B5C02C7E99ULL, 0xF5613FF4EDD4E878ULL, 0x10A6DCFDD7B0D994ULL,
    0xF11B86B1C3D7E898ULL, 0x7BD4F2B50B117F0BULL, 0x05B32AB6B3BE7CC2ULL,
    0x18D3CBDEF2242FAEULL, 0xBBCDB6DBBB8465B7ULL, 0xE0CC99683985A6DFULL,
    0x99917DB62093BE34ULL, 0x37371953C13DCDEBULL, 0x961C1E042E20A005ULL,
    0x35C2CCC4D989763CULL, 0xA058F4CBA5E83C7FULL, 0x0ACC8C0836CC0ADBULL,
    0x77A0AA21F4773AE0ULL, 0x98661BAA5D3902BEULL, 0x885AC389D3653884ULL,
    0x25D99F29AF848991ULL, 0x48439001112E1BE3ULL, 0x2C04DEAD020E6F12ULL,
    0xD802AF42A1070D4EULL, 0x36B14AB141EFE0FBULL, 0x376AEF16D98E81E4ULL,
    0x2393DB402BD68E89ULL, 0xC126F6421CD00E79ULL, 0xEE4E69D4B515D902ULL,
    0x5EB73F68526A5452ULL, 0xED3F710FD46BA937ULL, 0x93A59B70F038D646ULL,
    0x896E89655D6F5A70ULL, 0x94CC84C1ABB4D66AULL, 0xE91DD7AF58142A9FULL,
    0x698AFDF7B4F4CD5DULL, 0xBB86D0D8EF79C431ULL, 0xB311A2E718098B5FULL,
    0x4A200514805CA8C6ULL, 0xBF3C656AEA58C51DULL, 0x00E7B0C932707980ULL,
    0x6CC8008808B3C453ULL, 0xE98B1D503C0755C3ULL, 0x73772BFE210353C1ULL,
    0x00F83B34DE12FE9DULL, 0xD9B5946EB66CF283ULL, 0xCF2337476617B153ULL,
    0x1179716E3FC92E71ULL, 0xAF6F01C627F7A647ULL, 0x5172D14D408131CFULL,
    0x8C77F9331A787560ULL, 0xC36212DE325DA1A9ULL, 0x2AE821ED622818A2ULL,
    0x4B0F39E7A9359382ULL, 0xC14B504C28BC2577ULL, 0x998FEA1154D818B0ULL,
    0xE6B301566E894B20ULL, 0xF4C5731BCB40583DULL, 0xA593640D19516BFEULL,
    0xC7879EB3E8A963A0ULL, 0x8BFB53EC4A214AACULL, 0x970E4679DE89E0A4ULL,
    0x819C8A576F15FCFCULL, 0x3F23067D78C199C4ULL, 0x7F5540C8E5D2EBEEULL,
    0xA03C44ED2E95DDA8ULL, 0xDB73C3F3A756BE0EULL, 0x004B3D3F9474C2D2ULL,
    0x318F6D2E5000A6E1ULL, 0x85D8C2FA94B9A534ULL, 0x5320B48C079425F7ULL,
    0xC9D24BA11BDDE617ULL, 0xAE1A06B57F0EFB0AULL, 0xD40DBC30F51E9377ULL,
    0x48F9177B1DC42ED0ULL, 0x54A6E85070AF93A5ULL, 0x05855A9BDE8F3353ULL,
    0x14E6C41D7EBCA80BULL, 0x8EFD33DE33DA6480ULL, 0xB1CFC03F3E835B2AULL,
    0x177D4E7E14DC1F31ULL, 0x5B096BD00A094174ULL, 0x9F1CCFFBDF990EBEULL,
    0x273AF83CFE7F251AULL, 0x4BCB16D19F198DEAULL, 0x62B500BB61BAAEF7ULL,
    0xEC64296C7D858D9EULL, 0x11FC0967CA995C00ULL, 0xCF7DFCFB11F460ECULL,
    0x9F1F11F99BEA0BE2ULL, 0xDBC4EE1B57FBCCEFULL, 0x06E3F703599C8F90ULL,
    0x826AC249C097F4E7ULL, 0x3BB8A571B916A0BBULL, 0x28B3F7A09E4A9FC2ULL,
    0x445A3C404FD1E4C3ULL, 0x3084ACF4E7C71376ULL, 0x92A454C281B6BF82ULL,
    0xC67C698B2E8F1F32ULL, 0x5958F838D9BD2BAAULL, 0xE4A6C94E138F8715ULL,
    0xBA3386325B83141AULL, 0xFC6E347FC5537731ULL, 0x311B3A67B318559FULL,
    0xBF0C19A53A71E13EULL, 0xB008EC0933BF432BULL, 0x71A1DF78E3E8A0FEULL,
    0x5C5FB9812CFE8D61ULL, 0x8C4B94C1AE5027A8ULL, 0x3F7DB233263267F7ULL,
    0x78E956521596FC1AULL, 0x788CBB35E85A78F2ULL, 0x7C7EC6573232A895ULL,
    0xCB66668EB6FF24B7ULL, 0xA73A8E28CF4EAFBBULL, 0xA60F6A74707D18F4ULL,
    0xB35907BEF9C4DA73ULL, 0xBD9D2878F1270C25ULL, 0xAB9CE69AF94ABD62ULL,
    0x4D6EE560D47C306AULL, 0x551AA56A7DC8D5E4ULL, 0x0E56097D04B6B8BEULL,
    0x884C54F8513BD157ULL, 0x400652B8427AA5F8ULL, 0x994773D553AB689FULL,
    0xCAC5ACB905846C9BULL, 0xE8739488F3F204BCULL, 0x43CDEDBD9EF28AC1ULL,
    0x15FCED4BEABA5784ULL, 0x78D94E2BD17D7C86ULL, 0x0F3C230C3C27CCEBULL,
    0x5A55043A65C549ECULL, 0xFB55A744374F6B72ULL, 0xBEFE19D299CDEF14ULL,
    0x3C1428BB30B08BC9ULL, 0xACA4409A51AF2695ULL, 0xC801B2FC90F53626ULL,
    0xC0349068C99A4DD9ULL, 0x657A6BB5B280854CULL, 0x78183ED02D4D4667ULL,
    0x154C82F4F75B0092ULL, 0x90D92448512ADCECULL, 0x86805681FAC5F45CULL,
    0x705688D63616335BULL, 0x7763DEE6720DD088ULL, 0x25E1003AE5CDFC2AULL,
    0xF5D99C7048D6E6E0ULL, 0x1D854E1F960D77ADULL, 0x4A9C662FC3F1B282ULL,
    0xD6236E3235C8BD3CULL, 0x7D2BF7C03B132203ULL, 0x8C68624C208122BCULL,
    0x62C990BA6884A2AFULL, 0xC821CCD03830DFA5ULL, 0xABB21FEBC69721E3ULL,
    0xEEBB8190F85FA799ULL, 0xBC46321C1A72C02DULL, 0x62A18E90B6265C2EULL,
    0xACA1B790D308D3C3ULL, 0xB89F1EBB2836C8B3ULL, 0x23C248F1EF15831EULL,
    0xF5F2D44B429E833FULL, 0xBF464F65B6BF9863ULL, 0xF9B4AD73816CB7D8ULL,
    0xF12C16FB1C1D7796ULL, 0x1A71A6A8D1C37F8FULL, 0x7BCDE17E01A041ABULL,
    0xABC7ECB65FA60C5BULL, 0x3275E7BF1F4B5DEBULL, 0xDE3C3CE3B3AD646CULL,
    0xCDC2B5DA0A8E3E96ULL, 0x1361454ABACA30D5ULL, 0x10CA4860AB9A6037ULL,
    0xA42638D0FFB39450ULL, 0x92B29B19C8583CA8ULL, 0x5EE93F5C812A83A3ULL,
    0xD5D2686EA63871BFULL, 0xF08DCF112B0CD2EAULL, 0xB019CC4907F97138ULL,
    0xDC0AE9F68BCEE9CDULL, 0x6DED6B8B92D666B1ULL, 0x153C4090F5BAA15CULL,
    0xD26D1171D4AF281BULL, 0xDF87AFCFBFBF917AULL, 0xB019CC4907F97138ULL,
    0x1DFF2224B414785CULL, 0x5ACE7F7527AACE18ULL, 0xF6CE5DBFBD942AC0ULL,
    0xA5111C6925FE2E43ULL, 0xAC8CFFD0E7F15FD4ULL, 0xB019CC4907F97138ULL,
    0x951E1174BFF6E2ADULL, 0x2C7F983BF6E0E152ULL, 0xBC79F087A9F82526ULL,
    0x3E46F111C543142BULL, 0x968B444E56F7086DULL, 0xB019CC4907F97138ULL,
    0xD8181F0F01AE101EULL, 0xCC710FF2C49190FBULL, 0x3227E433AE918F96ULL,
    0x987503DC884CC6BAULL, 0xD59E15F2B16F72BEULL, 0x97DF5F223E4DD7ABULL,
    0xFD9A3FDFFE5C6AC9ULL, 0x7350FB624459A9C9ULL, 0x5CD0BF43161BD99CULL,
    0xF2E9A3AFFCA98DF7ULL, 0xB223EE83F960FE86ULL, 0x3305FB7844E8DF74ULL,
    0x5C276D6A339D6AB7ULL, 0x2F9BBCAD8B159030ULL, 0x0783FD83AB3FC1AAULL,
    0x7CDD263C563D0E9FULL, 0xFB4DEBB28171BCF7ULL, 0x8E9C0366DD80596FULL,
    0xD5B54D58BC012C90ULL, 0xE268890EF61B3D61ULL, 0x4D586B3DC136CE77ULL,
    0xD6A2A249AB0D8221ULL, 0x5E0DC4E06D3C08B7ULL, 0x1E5F6936F5040177ULL,
    0xE302F79510C3D0D3ULL, 0xDB82EE6F12EC3B13ULL, 0xB8986D763DCF94ADULL,
    0xEB6762A3A5753B75ULL, 0xB3BEE3EA2E184515ULL, 0xA58ED599C95538B9ULL,
    0x02C42D4DEF89F789ULL, 0xCF35BF3870056867ULL, 0x0B2D714D08C2A46DULL,
    0x26E0FFC1130C8367ULL, 0x3E1FE31553A89D04ULL, 0xA2C93A36D1D71151ULL,
    0x89B04148143401C0ULL, 0x620612C1038FDE0BULL, 0xDD2857580EFA1E04ULL,
    0xC1A4999158E2B777ULL, 0x09E849D7C37D785CULL, 0x849765F187A84AB8ULL,
    0x16B5F2F3DD1BB32FULL, 0x12EDBA0A28C12CD0ULL, 0xEC7E7DBC02156CF8ULL,
    0x883217507FC4311AULL, 0x51976A8714C6D931ULL, 0x7F58957F63F65D72ULL,
    0x021DCF120D2E0C46ULL, 0x546591B71D82B1D8ULL, 0xB320CD1C82A6BB8CULL,
    0x50C5CAF3273393E7ULL, 0x42A6ACFE90DBF603ULL, 0x6913D78A2C632499ULL,
    0x8F2C9DDB51CB3F0BULL, 0x66942FEB72FA40A1ULL, 0x326A6FC2575FAA43ULL,
    0x48BB1DD6F110123EULL, 0xA245BE821C1D1FBDULL, 0x6CE70F236158A430ULL,
    0xC22C8B351AAE8558ULL, 0x5EB3ED2CD9EF07EFULL, 0x78762A3B2DE3A8A5ULL,
    0xD275FA6B360A4495ULL, 0x07B91E581E1CB8F6ULL, 0xF6E8CC23B1E3A2B1ULL,
    0xFEFFA9463C6A16FDULL, 0xB8EB9CA1B17980EFULL, 0x1F8E65E2F65E0C88ULL,
    0x8D49CECE3D4945D7ULL, 0x748BD5515C88AD48ULL, 0xB9FF1AD90F1DA0B0ULL,
    0x604F7D9DB15BD1EFULL, 0x13BBEF12E3CEE542ULL, 0x7D8B08914D5AD373ULL,
    0xB986E6401B4F29CDULL, 0xAF589A3C97592DD9ULL, 0x9363B57F347A289DULL,
    0xA2E6D15E6C962B6EULL, 0xA368748D4C2C5D49ULL, 0xA768F0623C24A176ULL,
    0xFF0A02420DB1B51BULL, 0x4E795EF3F6DA500DULL, 0xFA61B47321BA5276ULL,
    0x604687C849A09B4CULL, 0xC70735AFADE84256ULL, 0xD0499E578A343022ULL,
    0x4807C06D1415512BULL, 0x4519002C1A3C81C0ULL, 0x1A207FB38A4E5D87ULL,
    0x387E955200D51999ULL, 0x6048721009F042AEULL, 0x547C5D21C1A56ECEULL,
    0xB40FC08B26EE01DAULL, 0x0158845AF6B0A1E3ULL, 0xBBCF610554DF0D8CULL,
    0xF750BAB6B1E08988ULL, 0x549BA57CF58946C8ULL, 0x2C3A657F933F9100ULL,
    0x2F3B61D49C2E532DULL, 0x55EE163AAE4A6DD8ULL, 0xAD76E7A10A339B62ULL,
    0xC0065841B0C67C83ULL, 0xF4A587B057A14C62ULL, 0x8DE07B689945C94EULL,
    0xD9B13206E6BF0075ULL, 0xDAE9DCCAD9BEDC55ULL, 0x74AE6DD535B9180CULL,
    0x5AE9A34C04F5AF0DULL, 0x476A8910B05001EDULL, 0x37E0448A752F54B1ULL,
    0xA6A7A29F004BDE29ULL, 0xE9303F00DFC1301BULL, 0xEE70CF8B3F94FBEEULL,
    0xC1B2293FC71544B2ULL, 0xA2A9E3E090CD9D75ULL, 0xC746D59A280BFFFCULL,
    0x10A7B37721E2CBA2ULL, 0x93ECE3CC5127F232ULL, 0xE9979BFD5AE794F4ULL,
    0x98A3A9F240813C27ULL, 0x2EC5E08386987CB4ULL, 0xDA02D407730D873CULL,
    0x8F6D0D22781B229AULL, 0x1E7A73DAE117AE19ULL, 0xABECB921BA01B9E9ULL,
    0x8B742144890A1D28ULL, 0x5C5B329E84636E52ULL, 0xDC519646C0EDB004ULL,
    0x5AA437EDA5E12DCEULL, 0xA0708162ADEE8CDEULL, 0x36D92B511B29D682ULL,
    0x1F60C2AACD31A09DULL, 0x2CFB3F3FE7719679ULL, 0x24EFF258F6387464ULL,
    0xD364DD4ECE5952AAULL, 0x9DF54A74DA178D8AULL, 0xE7C81412AB4C5528ULL,
    0x3376387B5062D4E0ULL, 0xE558C2D4434828CFULL, 0x193C2FD8FDE392F0ULL,
    0x26679A123BF7F724ULL, 0xF4DAA81D977CA72BULL, 0x8B40EDF828BD6E53ULL,
    0x987943073CC74380ULL, 0x0DBBF26D4EF0A750ULL, 0x697957BCC4D8DDD0ULL,
    0x1E23377A2CB9D19DULL, 0x07EF338B2471891DULL, 0x44C8A58AAC8A58AFULL,
    0x2111FA4095DB831EULL, 0x6D9AF09EBCEFBE67ULL, 0xEB5DA9D6C614ECAFULL,
    0xA4662AFAA539EDA5ULL, 0x39DA6F382A691C81ULL, 0x414F455AE555ABBAULL,
    0x9D57988C5FBD7A40ULL, 0x23B937AA3868FB26ULL, 0x7A41D6395951E217ULL,
    0x8470360CF5CD423DULL, 0xF5090FF5948C51C7ULL, 0x1FFEBC6DF6E8287DULL,
    0x275502867E9FE3C5ULL, 0x774CAC24DEC431E1ULL, 0x0C2B5C619EB10139ULL,
    0xA18A5F7CE4FDDC0FULL, 0x8D8B08E858ED5837ULL, 0x5CE16C6B8A1342DEULL,
    0x823278A3C6B7FE93ULL, 0xCABC0AD665E942E1ULL, 0xA35875F27DBF1954ULL,
    0xBABD3E2D529A9CB6ULL, 0x6A85FAA2ECDC02F1ULL, 0x35B1ADE7D0E3DC7EULL,
    0x1FF7AEFB1AB0C3A5ULL, 0xD66CA368B8DD2015ULL, 0xBCDB5FBDCBC03F5CULL,
    0xA204CD11795B2FF4ULL, 0x5A99571FA33A39A5ULL, 0x0328571536E7117BULL,
    0xFC9751F786B5EFC4ULL, 0x23B05BE75368BD1DULL, 0xA58EE1C713FA029BULL,
    0x2A7C525BF1379B76ULL, 0x23266FEB4B04F004ULL, 0x5A61BBB739833DADULL,
    0x80F70926B2B6EE73ULL, 0x2C206A00EFDB6682ULL, 0x40AD79A9EF40D214ULL,
    0xC166496B77037473ULL, 0xCCFD890D9CF3490EULL, 0x605A1696AC9AE024ULL,
    0x1DCC40DF61FB4463ULL, 0xE079CBB033E9F916ULL, 0xBC5B74B6F5245EF7ULL,
    0x2F89993A6511EDF2ULL, 0xC21AE680AF7D59D8ULL, 0x86CC568F0968C4F8ULL,
    0x27031C70B9672D77ULL, 0x87BDC1984A2154C2ULL, 0x72E4B3F09116F35FULL,
    0xD5CA385E30918AE0ULL, 0xC00F9D4D0A4B3718ULL, 0xB07D9BDE3F9A695FULL,
    0xC748FD5739094D66ULL, 0x345EC2D66E27CAD5ULL, 0xDECE85D0F67B1697ULL,
    0xDF58B25B716A8176ULL, 0x7AA2AA83F5D8A980ULL, 0x816F304956EE231EULL,
    0xC5F95712EC15D24DULL, 0xCC3693BD4F8E61E5ULL, 0xB019CC4907F97138ULL,
    0x28ADB6CF3AA9C566ULL, 0xE59C5FCB43828E4FULL, 0x3EFBC1AFCE401F4BULL,
    0x6BC68F757BFF96C9ULL, 0x19D3A3B98DA3D657ULL, 0xB019CC4907F97138ULL,
    0xF38E7192587991D4ULL, 0x300DFA0DD67D95D6ULL, 0x492CFB6975786414ULL,
    0xAB5DB2507BADF059ULL, 0x486CEEE28E624316ULL, 0xF4A7CD1D20ADEA2DULL,
    0x3C140383113AFDF9ULL, 0xA14DE34FC84DEA6BULL, 0x45B428D50868A446ULL,
    0x90E76F322EAC9EE5ULL, 0xE7FC270A49267A42ULL, 0xB019CC4907F97138ULL,
    0x8D0F3AFC217B9B07ULL, 0x3292298D1653429EULL, 0x17EDC013FFC28820ULL,
    0x28CD8A92769B092CULL, 0x962E10FE9D27648EULL, 0xE454AB9FC690EDE6ULL,
    0x6CB4DB83ADDD8C36ULL, 0xA7593345AB231F6CULL, 0xF28B584E8D390A2DULL,
    0xDA032E588D04D47FULL, 0x9142463E407EDD40ULL, 0xB019CC4907F97138ULL,
    0x9E6149D8ED515EE4ULL, 0xC1009A1D10FB0CE1ULL, 0xF2A63C8CF7BC517EULL,
    0xCEE3F5DE95080798ULL, 0x2B4CD6EA16104585ULL, 0xB019CC4907F97138ULL,
    0x44EEFDEF22379D79ULL, 0x51B3333E769879A2ULL, 0xB019CC4907F97138ULL,
    0x0BC5F4B76330D064ULL, 0xD9D7CC7DBDE0C151ULL, 0x529B58ADDEDDA2F9ULL,
    0x28114D6C119E8F9FULL, 0x999F7E4B78688C10ULL, 0xB019CC4907F97138ULL,
    0xE33430C57784A217ULL, 0xEF8878F662FADC6FULL, 0x5BB7B549DC082677ULL,
    0xE6BE85AD2A0ED501ULL, 0x06B9987C3EB298E4ULL, 0xA201C6E7747236D2ULL,
    0x5ADA1FD1908137BFULL, 0xF8BB07E9E4CF4DCFULL, 0xAA2AA43EE12A8999ULL,
    0x584FFFBE00CC469BULL, 0xCE296191FA597E89ULL, 0xB019CC4907F97138ULL,
    0xD1D2FAE1C37FE5B4ULL, 0x9E2EFDDE555E5CCDULL, 0x08BAEC331429EF0CULL,
    0x05E6B8B16B0E349FULL, 0x4CAB7A5179450100ULL, 0x39AAC666BCE0FEB8ULL,
    0x69C69E9F96E0138FULL, 0xE9E40C01C207A803ULL, 0xB019CC4907F97138ULL,
    0xC32FE469BF0951AEULL, 0x45AE84648A0C94F3ULL, 0x471A1E21ABCB72F0ULL,
    0xF1D20FC6A3138BB6ULL, 0xB68DA0446F0A8D73ULL, 0xB019CC4907F97138ULL,
    0xFA062F027A53AB45ULL, 0xC7605A1FCDB36662ULL, 0xFFC12511CF122940ULL,
    0xFE3728FB030D2445ULL, 0x70A627D7381421B9ULL, 0xB019CC4907F97138ULL,
    0x31A3A70DC700F298ULL, 0x77D3D96BFA7686B0ULL, 0x1C69812853F69873ULL,
    0xEEBB91F1BB9E1260ULL, 0x8BDDC15B7F00D320ULL, 0x6EDA75D0AC582198ULL,
    0x2E4F231F31745729ULL, 0x5E600294F759FB17ULL, 0x1416B8BC066513A7ULL,
    0x362A67AEEE205CA9ULL, 0x5B04AF4C7956A435ULL, 0x8767EAD5CE69A677ULL,
    0x9D292B89E86E9590ULL, 0xA8C539CAB77878FFULL, 0x6292739D7B3B395BULL,
    0x6223D42015CC309EULL, 0xAAF44F58A69C88D2ULL, 0x3CE229C1B9A3648FULL,
    0x402FB108B68E6A1CULL, 0xA6F06899D5817C89ULL, 0x3DCD923A021D3633ULL,
    0xB4E5EAAF88275ED3ULL, 0xE045A15AE39DD0E9ULL, 0x255C7738877AC7E6ULL,
    0x0218DA9C2FE8E24AULL, 0x7F9347ADD2129790ULL, 0x3EF0ECA54D3ECAEBULL,
    0x204512DD16E24E34ULL, 0xAB3E73AFABA28E95ULL, 0x63D0C63C293068E3ULL,
    0x80C89BD722B6E172ULL, 0xC585029EE59771D2ULL, 0x5A53FA8C834029C2ULL,
    0x2A9434E086DC7C85ULL, 0xF586F8D0C13A6180ULL, 0xDC0741F85A3E5B64ULL,
    0xFFB15646695ED4D4ULL, 0x070334F1655DEC22ULL, 0xC2C826D7375381BFULL,
    0xB0BB2830EB394A2DULL, 0x4CCA87CA1A118FDDULL, 0x409CA17068532826ULL,
    0x0B557DB9E5D7A4EFULL, 0x1BF91E5758BBB199ULL, 0x188D874BF7BA10A7ULL,
    0x0CFABF15B3710CEAULL, 0xFCF2C8FF9D94986DULL, 0xE36359DEF797A550ULL,
    0xE312F68146392A7BULL, 0x78821060E7747167ULL, 0x61CBB66D77F130F3ULL,
    0x7DCFAF69DEAADD06ULL, 0x9A04A3EC04C5A471ULL, 0x71E5B552263E834EULL,
    0x05C0DCC5549A84C9ULL, 0x97BCC602ABEEEEFAULL, 0x94A362ECCDFACE7EULL,
    0x63BEDF65C206CC6EULL, 0xD66808833DD50AF9ULL, 0x5347860040AC5ADDULL,
    0x323286F220825A0CULL, 0x0086C925DA43ABC3ULL, 0x0946277AE14AD388ULL,
    0x19A60A5CEA1B1E34ULL, 0xC5D39DC7D09B5B35ULL, 0xDEBAEB4BC3992378ULL,
    0x6085009BB6B95067ULL, 0xC53F7E9CA37BEB78ULL, 0xF7FEC4EB987A322DULL,
    0x220577134E628107ULL, 0x0EFC39E3FAFE8B1DULL, 0xBAFD415033C76543ULL,
    0x58FD69225C6B8A8CULL, 0x560088DE3879F38AULL, 0x6091B32816D60D2FULL,
    0x9DD04E7F3926E94FULL, 0x8FC2F6DE968628C7ULL, 0xEC7BB33371E57236ULL,
    0xB6C4020E0051DA3CULL, 0x01E86F2B5CFC712BULL, 0x336D2FCA4089CD30ULL,
    0x5DD7D8A8C00D4921ULL, 0x7E7F5FA023309841ULL, 0xA33BD0FB071BF54BULL,
    0xE591B820EB93665DULL, 0xDCCC2EF2E6D87701ULL, 0xB4D4FD5DA31F21FCULL,
    0xEC77D32027CD1858ULL, 0x66742E15272B8C80ULL, 0x425B2D1D9F8210F1ULL,
    0x9F021329745CE670ULL, 0x85B6552826862DBAULL, 0xE0B8EE20BDD8FFC3ULL,
    0x1D8EE62AAB242690ULL, 0x1F6F68B0C39838D3ULL, 0x347DDCB0BC9E7DAEULL,
    0x8F79BF6F0E3F09D8ULL, 0x8BCDFF6E2614BB79ULL, 0xE9C258E1EF657C9EULL,
    0x16705A1BA9E642FCULL, 0x67CCB39893841FECULL, 0xD4E2A8B22B7BEF98ULL,
    0x69E960C6B8197063ULL, 0x4059E2B10385AA32ULL, 0xB1268E334DB5B778ULL,
    0xB716ECB613E780E9ULL, 0x5DB8870C483185ACULL, 0x975A565577AED29DULL,
    0xE5C3ABA8EABD63ADULL, 0x775599EC31B6602DULL, 0xFD4CEB755CE2FFA0ULL,
    0x81AF9E58EBCF7BD5ULL, 0x09B61735544A4C4EULL, 0x102315D796963A2AULL,
    0xBB7571BAC74B97BCULL, 0x2EC3045EDE31A448ULL, 0x184C9FB6C7AD3573ULL,
    0xC2598D8CBE5AB21FULL, 0x1EDED19290B83749ULL, 0x59AE19C064643F5BULL,
    0x717FD3876A0AC2D6ULL, 0x78806D8AA1B62703ULL, 0x28F68F27A6EA7C8AULL,
    0x0E643FC05867C12CULL, 0xD228687751F5B07EULL, 0xDDCDB9DAF0A168BFULL,
};
static const char *const SHAPE_NAMES[] = {
    "Block{minecraft:air}",
    "Block{minecraft:stone}",
    "Block{minecraft:white_bed}[facing=north,occupied=true,part=head]",
    "Block{minecraft:white_bed}[facing=north,occupied=true,part=foot]",
    "Block{minecraft:white_bed}[facing=west,occupied=true,part=head]",
    "Block{minecraft:white_bed}[facing=west,occupied=true,part=foot]",
    "Block{minecraft:straw_bed}[facing=north,occupied=true,part=head]",
    "Block{minecraft:straw_bed}[facing=north,occupied=true,part=foot]",
    "Block{minecraft:straw_bed}[facing=south,occupied=true,part=head]",
    "Block{minecraft:straw_bed}[facing=west,occupied=true,part=head]",
    "Block{minecraft:straw_bed}[facing=east,occupied=true,part=head]",
    "Block{minecraft:sticky_piston}[extended=true,facing=north]",
    "Block{minecraft:sticky_piston}[extended=true,facing=east]",
    "Block{minecraft:sticky_piston}[extended=true,facing=south]",
    "Block{minecraft:sticky_piston}[extended=true,facing=west]",
    "Block{minecraft:sticky_piston}[extended=true,facing=up]",
    "Block{minecraft:sticky_piston}[extended=true,facing=down]",
    "Block{minecraft:piston_head}[facing=north,short=true,type=normal]",
    "Block{minecraft:piston_head}[facing=north,short=false,type=normal]",
    "Block{minecraft:piston_head}[facing=east,short=true,type=normal]",
    "Block{minecraft:piston_head}[facing=east,short=false,type=normal]",
    "Block{minecraft:piston_head}[facing=south,short=true,type=normal]",
    "Block{minecraft:piston_head}[facing=south,short=false,type=normal]",
    "Block{minecraft:piston_head}[facing=west,short=true,type=normal]",
    "Block{minecraft:piston_head}[facing=west,short=false,type=normal]",
    "Block{minecraft:piston_head}[facing=up,short=true,type=normal]",
    "Block{minecraft:piston_head}[facing=up,short=false,type=normal]",
    "Block{minecraft:piston_head}[facing=down,short=true,type=normal]",
    "Block{minecraft:piston_head}[facing=down,short=false,type=normal]",
    "Block{minecraft:white_wool_stairs}[facing=north,half=top,shape=straight,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=north,half=top,shape=inner_left,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=north,half=top,shape=inner_right,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=north,half=top,shape=outer_left,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=north,half=top,shape=outer_right,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=north,half=bottom,shape=straight,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=north,half=bottom,shape=inner_left,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=north,half=bottom,shape=inner_right,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=north,half=bottom,shape=outer_left,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=north,half=bottom,shape=outer_right,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=south,half=top,shape=straight,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=south,half=top,shape=inner_left,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=south,half=top,shape=inner_right,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=south,half=top,shape=outer_left,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=south,half=top,shape=outer_right,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=south,half=bottom,shape=straight,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=south,half=bottom,shape=inner_left,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=south,half=bottom,shape=inner_right,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=south,half=bottom,shape=outer_left,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=south,half=bottom,shape=outer_right,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=west,half=top,shape=straight,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=west,half=bottom,shape=straight,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=east,half=top,shape=straight,waterlogged=true]",
    "Block{minecraft:white_wool_stairs}[facing=east,half=bottom,shape=straight,waterlogged=true]",
    "Block{minecraft:white_wool_slab}[type=top,waterlogged=true]",
    "Block{minecraft:white_wool_slab}[type=bottom,waterlogged=true]",
    "Block{minecraft:acacia_shelf}[facing=north,powered=true,side_chain=unconnected,waterlogged=true]",
    "Block{minecraft:acacia_shelf}[facing=south,powered=true,side_chain=unconnected,waterlogged=true]",
    "Block{minecraft:acacia_shelf}[facing=west,powered=true,side_chain=unconnected,waterlogged=true]",
    "Block{minecraft:acacia_shelf}[facing=east,powered=true,side_chain=unconnected,waterlogged=true]",
    "Block{minecraft:chest}[facing=north,type=single,waterlogged=true]",
    "Block{minecraft:chest}[facing=north,type=left,waterlogged=true]",
    "Block{minecraft:chest}[facing=north,type=right,waterlogged=true]",
    "Block{minecraft:chest}[facing=west,type=left,waterlogged=true]",
    "Block{minecraft:chest}[facing=west,type=right,waterlogged=true]",
    "Block{minecraft:farmland}[moisture=0]",
    "Block{minecraft:oak_door}[facing=north,half=upper,hinge=left,open=true,powered=true]",
    "Block{minecraft:oak_door}[facing=north,half=upper,hinge=left,open=false,powered=true]",
    "Block{minecraft:oak_door}[facing=north,half=upper,hinge=right,open=true,powered=true]",
    "Block{minecraft:oak_door}[facing=south,half=upper,hinge=left,open=false,powered=true]",
    "Block{minecraft:oak_wall_hanging_sign}[facing=north,waterlogged=true]",
    "Block{minecraft:oak_wall_hanging_sign}[facing=west,waterlogged=true]",
    "Block{minecraft:snow}[layers=2]",
    "Block{minecraft:snow}[layers=4]",
    "Block{minecraft:snow}[layers=6]",
    "Block{minecraft:snow}[layers=8]",
    "Block{minecraft:cactus}[age=0]",
    "Block{minecraft:oak_fence}[east=true,north=true,south=true,waterlogged=true,west=true]",
    "Block{minecraft:oak_fence}[east=true,north=true,south=true,waterlogged=true,west=false]",
    "Block{minecraft:oak_fence}[east=true,north=true,south=false,waterlogged=true,west=true]",
    "Block{minecraft:oak_fence}[east=true,north=true,south=false,waterlogged=true,west=false]",
    "Block{minecraft:oak_fence}[east=true,north=false,south=true,waterlogged=true,west=true]",
    "Block{minecraft:oak_fence}[east=true,north=false,south=true,waterlogged=true,west=false]",
    "Block{minecraft:oak_fence}[east=true,north=false,south=false,waterlogged=true,west=true]",
    "Block{minecraft:oak_fence}[east=true,north=false,south=false,waterlogged=true,west=false]",
    "Block{minecraft:oak_fence}[east=false,north=true,south=true,waterlogged=true,west=true]",
    "Block{minecraft:oak_fence}[east=false,north=true,south=true,waterlogged=true,west=false]",
    "Block{minecraft:oak_fence}[east=false,north=true,south=false,waterlogged=true,west=true]",
    "Block{minecraft:oak_fence}[east=false,north=true,south=false,waterlogged=true,west=false]",
    "Block{minecraft:oak_fence}[east=false,north=false,south=true,waterlogged=true,west=true]",
    "Block{minecraft:oak_fence}[east=false,north=false,south=true,waterlogged=true,west=false]",
    "Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=true,west=true]",
    "Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=true,west=false]",
    "Block{minecraft:cake}[bites=0]",
    "Block{minecraft:cake}[bites=1]",
    "Block{minecraft:cake}[bites=2]",
    "Block{minecraft:cake}[bites=3]",
    "Block{minecraft:cake}[bites=4]",
    "Block{minecraft:cake}[bites=5]",
    "Block{minecraft:cake}[bites=6]",
    "Block{minecraft:oak_trapdoor}[facing=north,half=top,open=false,powered=true,waterlogged=true]",
    "Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=false,powered=true,waterlogged=true]",
    "Block{minecraft:iron_bars}[east=true,north=true,south=true,waterlogged=true,west=true]",
    "Block{minecraft:iron_bars}[east=true,north=true,south=true,waterlogged=true,west=false]",
    "Block{minecraft:iron_bars}[east=true,north=true,south=false,waterlogged=true,west=true]",
    "Block{minecraft:iron_bars}[east=true,north=true,south=false,waterlogged=true,west=false]",
    "Block{minecraft:iron_bars}[east=true,north=false,south=true,waterlogged=true,west=true]",
    "Block{minecraft:iron_bars}[east=true,north=false,south=true,waterlogged=true,west=false]",
    "Block{minecraft:iron_bars}[east=true,north=false,south=false,waterlogged=true,west=true]",
    "Block{minecraft:iron_bars}[east=true,north=false,south=false,waterlogged=true,west=false]",
    "Block{minecraft:iron_bars}[east=false,north=true,south=true,waterlogged=true,west=true]",
    "Block{minecraft:iron_bars}[east=false,north=true,south=true,waterlogged=true,west=false]",
    "Block{minecraft:iron_bars}[east=false,north=true,south=false,waterlogged=true,west=true]",
    "Block{minecraft:iron_bars}[east=false,north=true,south=false,waterlogged=true,west=false]",
    "Block{minecraft:iron_bars}[east=false,north=false,south=true,waterlogged=true,west=true]",
    "Block{minecraft:iron_bars}[east=false,north=false,south=true,waterlogged=true,west=false]",
    "Block{minecraft:iron_bars}[east=false,north=false,south=false,waterlogged=true,west=true]",
    "Block{minecraft:iron_bars}[east=false,north=false,south=false,waterlogged=true,west=false]",
    "Block{minecraft:iron_chain}[axis=x,waterlogged=true]",
    "Block{minecraft:iron_chain}[axis=y,waterlogged=true]",
    "Block{minecraft:iron_chain}[axis=z,waterlogged=true]",
    "Block{minecraft:lily_pad}",
    "Block{minecraft:resin_brick_wall}[east=none,north=none,south=none,up=true,waterlogged=true,west=none]",
    "Block{minecraft:resin_brick_wall}[east=none,north=none,south=none,up=true,waterlogged=true,west=low]",
    "Block{minecraft:resin_brick_wall}[east=none,north=none,south=none,up=false,waterlogged=true,west=low]",
    "Block{minecraft:resin_brick_wall}[east=none,north=none,south=low,up=true,waterlogged=true,west=none]",
    "Block{minecraft:resin_brick_wall}[east=none,north=none,south=low,up=true,waterlogged=true,west=low]",
    "Block{minecraft:resin_brick_wall}[east=none,north=none,south=low,up=false,waterlogged=true,west=none]",
    "Block{minecraft:resin_brick_wall}[east=none,north=none,south=low,up=false,waterlogged=true,west=low]",
    "Block{minecraft:resin_brick_wall}[east=none,north=low,south=none,up=true,waterlogged=true,west=none]",
    "Block{minecraft:resin_brick_wall}[east=none,north=low,south=none,up=true,waterlogged=true,west=low]",
    "Block{minecraft:resin_brick_wall}[east=none,north=low,south=none,up=false,waterlogged=true,west=none]",
    "Block{minecraft:resin_brick_wall}[east=none,north=low,south=none,up=false,waterlogged=true,west=low]",
    "Block{minecraft:resin_brick_wall}[east=none,north=low,south=low,up=true,waterlogged=true,west=none]",
    "Block{minecraft:resin_brick_wall}[east=none,north=low,south=low,up=true,waterlogged=true,west=low]",
    "Block{minecraft:resin_brick_wall}[east=none,north=low,south=low,up=false,waterlogged=true,west=none]",
    "Block{minecraft:resin_brick_wall}[east=none,north=low,south=low,up=false,waterlogged=true,west=low]",
    "Block{minecraft:resin_brick_wall}[east=low,north=none,south=none,up=true,waterlogged=true,west=none]",
    "Block{minecraft:resin_brick_wall}[east=low,north=none,south=none,up=true,waterlogged=true,west=low]",
    "Block{minecraft:resin_brick_wall}[east=low,north=none,south=none,up=false,waterlogged=true,west=none]",
    "Block{minecraft:resin_brick_wall}[east=low,north=none,south=none,up=false,waterlogged=true,west=low]",
    "Block{minecraft:resin_brick_wall}[east=low,north=none,south=low,up=true,waterlogged=true,west=none]",
    "Block{minecraft:resin_brick_wall}[east=low,north=none,south=low,up=true,waterlogged=true,west=low]",
    "Block{minecraft:resin_brick_wall}[east=low,north=none,south=low,up=false,waterlogged=true,west=none]",
    "Block{minecraft:resin_brick_wall}[east=low,north=none,south=low,up=false,waterlogged=true,west=low]",
    "Block{minecraft:resin_brick_wall}[east=low,north=low,south=none,up=true,waterlogged=true,west=none]",
    "Block{minecraft:resin_brick_wall}[east=low,north=low,south=none,up=true,waterlogged=true,west=low]",
    "Block{minecraft:resin_brick_wall}[east=low,north=low,south=none,up=false,waterlogged=true,west=none]",
    "Block{minecraft:resin_brick_wall}[east=low,north=low,south=none,up=false,waterlogged=true,west=low]",
    "Block{minecraft:resin_brick_wall}[east=low,north=low,south=low,up=true,waterlogged=true,west=none]",
    "Block{minecraft:resin_brick_wall}[east=low,north=low,south=low,up=true,waterlogged=true,west=low]",
    "Block{minecraft:resin_brick_wall}[east=low,north=low,south=low,up=false,waterlogged=true,west=none]",
    "Block{minecraft:resin_brick_wall}[east=low,north=low,south=low,up=false,waterlogged=true,west=low]",
    "Block{minecraft:brewing_stand}[has_bottle_0=true,has_bottle_1=true,has_bottle_2=true]",
    "Block{minecraft:cauldron}",
    "Block{minecraft:end_portal_frame}[eye=true,facing=north]",
    "Block{minecraft:end_portal_frame}[eye=false,facing=north]",
    "Block{minecraft:dragon_egg}",
    "Block{minecraft:cocoa}[age=0,facing=north]",
    "Block{minecraft:cocoa}[age=0,facing=south]",
    "Block{minecraft:cocoa}[age=0,facing=west]",
    "Block{minecraft:cocoa}[age=0,facing=east]",
    "Block{minecraft:cocoa}[age=1,facing=north]",
    "Block{minecraft:cocoa}[age=1,facing=south]",
    "Block{minecraft:cocoa}[age=1,facing=west]",
    "Block{minecraft:cocoa}[age=1,facing=east]",
    "Block{minecraft:cocoa}[age=2,facing=north]",
    "Block{minecraft:cocoa}[age=2,facing=south]",
    "Block{minecraft:cocoa}[age=2,facing=west]",
    "Block{minecraft:cocoa}[age=2,facing=east]",
    "Block{minecraft:shelf_mushroom}[age=0,facing=north]",
    "Block{minecraft:shelf_mushroom}[age=0,facing=south]",
    "Block{minecraft:shelf_mushroom}[age=0,facing=west]",
    "Block{minecraft:shelf_mushroom}[age=0,facing=east]",
    "Block{minecraft:shelf_mushroom}[age=1,facing=north]",
    "Block{minecraft:shelf_mushroom}[age=1,facing=south]",
    "Block{minecraft:shelf_mushroom}[age=1,facing=west]",
    "Block{minecraft:shelf_mushroom}[age=1,facing=east]",
    "Block{minecraft:flower_pot}",
    "Block{minecraft:skeleton_skull}[powered=true,rotation=0]",
    "Block{minecraft:skeleton_wall_skull}[facing=north,powered=true]",
    "Block{minecraft:skeleton_wall_skull}[facing=south,powered=true]",
    "Block{minecraft:skeleton_wall_skull}[facing=west,powered=true]",
    "Block{minecraft:skeleton_wall_skull}[facing=east,powered=true]",
    "Block{minecraft:piglin_head}[powered=true,rotation=0]",
    "Block{minecraft:piglin_wall_head}[facing=north,powered=true]",
    "Block{minecraft:piglin_wall_head}[facing=south,powered=true]",
    "Block{minecraft:piglin_wall_head}[facing=west,powered=true]",
    "Block{minecraft:piglin_wall_head}[facing=east,powered=true]",
    "Block{minecraft:anvil}[facing=north]",
    "Block{minecraft:anvil}[facing=west]",
    "Block{minecraft:hopper}[enabled=true,facing=down]",
    "Block{minecraft:hopper}[enabled=true,facing=north]",
    "Block{minecraft:hopper}[enabled=true,facing=south]",
    "Block{minecraft:hopper}[enabled=true,facing=west]",
    "Block{minecraft:hopper}[enabled=true,facing=east]",
    "Block{minecraft:white_carpet}",
    "Block{minecraft:end_rod}[facing=north]",
    "Block{minecraft:end_rod}[facing=east]",
    "Block{minecraft:end_rod}[facing=up]",
    "Block{minecraft:chorus_plant}[down=true,east=true,north=true,south=true,up=true,west=true]",
    "Block{minecraft:chorus_plant}[down=true,east=true,north=true,south=true,up=true,west=false]",
    "Block{minecraft:chorus_plant}[down=true,east=true,north=true,south=true,up=false,west=true]",
    "Block{minecraft:chorus_plant}[down=true,east=true,north=true,south=true,up=false,west=false]",
    "Block{minecraft:chorus_plant}[down=true,east=true,north=true,south=false,up=true,west=true]",
    "Block{minecraft:chorus_plant}[down=true,east=true,north=true,south=false,up=true,west=false]",
    "Block{minecraft:chorus_plant}[down=true,east=true,north=true,south=false,up=false,west=true]",
    "Block{minecraft:chorus_plant}[down=true,east=true,north=true,south=false,up=false,west=false]",
    "Block{minecraft:chorus_plant}[down=true,east=true,north=false,south=true,up=true,west=true]",
    "Block{minecraft:chorus_plant}[down=true,east=true,north=false,south=true,up=true,west=false]",
    "Block{minecraft:chorus_plant}[down=true,east=true,north=false,south=true,up=false,west=true]",
    "Block{minecraft:chorus_plant}[down=true,east=true,north=false,south=true,up=false,west=false]",
    "Block{minecraft:chorus_plant}[down=true,east=true,north=false,south=false,up=true,west=true]",
    "Block{minecraft:chorus_plant}[down=true,east=true,north=false,south=false,up=true,west=false]",
    "Block{minecraft:chorus_plant}[down=true,east=true,north=false,south=false,up=false,west=true]",
    "Block{minecraft:chorus_plant}[down=true,east=true,north=false,south=false,up=false,west=false]",
    "Block{minecraft:chorus_plant}[down=true,east=false,north=true,south=true,up=true,west=true]",
    "Block{minecraft:chorus_plant}[down=true,east=false,north=true,south=true,up=true,west=false]",
    "Block{minecraft:chorus_plant}[down=true,east=false,north=true,south=true,up=false,west=true]",
    "Block{minecraft:chorus_plant}[down=true,east=false,north=true,south=true,up=false,west=false]",
    "Block{minecraft:chorus_plant}[down=true,east=false,north=true,south=false,up=true,west=true]",
    "Block{minecraft:chorus_plant}[down=true,east=false,north=true,south=false,up=true,west=false]",
    "Block{minecraft:chorus_plant}[down=true,east=false,north=true,south=false,up=false,west=true]",
    "Block{minecraft:chorus_plant}[down=true,east=false,north=true,south=false,up=false,west=false]",
    "Block{minecraft:chorus_plant}[down=true,east=false,north=false,south=true,up=true,west=true]",
    "Block{minecraft:chorus_plant}[down=true,east=false,north=false,south=true,up=true,west=false]",
    "Block{minecraft:chorus_plant}[down=true,east=false,north=false,south=true,up=false,west=true]",
    "Block{minecraft:chorus_plant}[down=true,east=false,north=false,south=true,up=false,west=false]",
    "Block{minecraft:chorus_plant}[down=true,east=false,north=false,south=false,up=true,west=true]",
    "Block{minecraft:chorus_plant}[down=true,east=false,north=false,south=false,up=true,west=false]",
    "Block{minecraft:chorus_plant}[down=true,east=false,north=false,south=false,up=false,west=true]",
    "Block{minecraft:chorus_plant}[down=true,east=false,north=false,south=false,up=false,west=false]",
    "Block{minecraft:chorus_plant}[down=false,east=true,north=true,south=true,up=true,west=true]",
    "Block{minecraft:chorus_plant}[down=false,east=true,north=true,south=true,up=true,west=false]",
    "Block{minecraft:chorus_plant}[down=false,east=true,north=true,south=true,up=false,west=true]",
    "Block{minecraft:chorus_plant}[down=false,east=true,north=true,south=true,up=false,west=false]",
    "Block{minecraft:chorus_plant}[down=false,east=true,north=true,south=false,up=true,west=true]",
    "Block{minecraft:chorus_plant}[down=false,east=true,north=true,south=false,up=true,west=false]",
    "Block{minecraft:chorus_plant}[down=false,east=true,north=true,south=false,up=false,west=true]",
    "Block{minecraft:chorus_plant}[down=false,east=true,north=true,south=false,up=false,west=false]",
    "Block{minecraft:chorus_plant}[down=false,east=true,north=false,south=true,up=true,west=true]",
    "Block{minecraft:chorus_plant}[down=false,east=true,north=false,south=true,up=true,west=false]",
    "Block{minecraft:chorus_plant}[down=false,east=true,north=false,south=true,up=false,west=true]",
    "Block{minecraft:chorus_plant}[down=false,east=true,north=false,south=true,up=false,west=false]",
    "Block{minecraft:chorus_plant}[down=false,east=true,north=false,south=false,up=true,west=true]",
    "Block{minecraft:chorus_plant}[down=false,east=true,north=false,south=false,up=true,west=false]",
    "Block{minecraft:chorus_plant}[down=false,east=true,north=false,south=false,up=false,west=true]",
    "Block{minecraft:chorus_plant}[down=false,east=true,north=false,south=false,up=false,west=false]",
    "Block{minecraft:chorus_plant}[down=false,east=false,north=true,south=true,up=true,west=true]",
    "Block{minecraft:chorus_plant}[down=false,east=false,north=true,south=true,up=true,west=false]",
    "Block{minecraft:chorus_plant}[down=false,east=false,north=true,south=true,up=false,west=true]",
    "Block{minecraft:chorus_plant}[down=false,east=false,north=true,south=true,up=false,west=false]",
    "Block{minecraft:chorus_plant}[down=false,east=false,north=true,south=false,up=true,west=true]",
    "Block{minecraft:chorus_plant}[down=false,east=false,north=true,south=false,up=true,west=false]",
    "Block{minecraft:chorus_plant}[down=false,east=false,north=true,south=false,up=false,west=true]",
    "Block{minecraft:chorus_plant}[down=false,east=false,north=true,south=false,up=false,west=false]",
    "Block{minecraft:chorus_plant}[down=false,east=false,north=false,south=true,up=true,west=true]",
    "Block{minecraft:chorus_plant}[down=false,east=false,north=false,south=true,up=true,west=false]",
    "Block{minecraft:chorus_plant}[down=false,east=false,north=false,south=true,up=false,west=true]",
    "Block{minecraft:chorus_plant}[down=false,east=false,north=false,south=true,up=false,west=false]",
    "Block{minecraft:chorus_plant}[down=false,east=false,north=false,south=false,up=true,west=true]",
    "Block{minecraft:chorus_plant}[down=false,east=false,north=false,south=false,up=true,west=false]",
    "Block{minecraft:chorus_plant}[down=false,east=false,north=false,south=false,up=false,west=true]",
    "Block{minecraft:chorus_plant}[down=false,east=false,north=false,south=false,up=false,west=false]",
    "Block{minecraft:pitcher_crop}[age=0,half=lower]",
    "Block{minecraft:pitcher_crop}[age=1,half=lower]",
    "Block{minecraft:turtle_egg}[eggs=1,hatch=0]",
    "Block{minecraft:turtle_egg}[eggs=2,hatch=0]",
    "Block{minecraft:sniffer_egg}[hatch=0]",
    "Block{minecraft:dried_ghast}[facing=north,hydration=0,waterlogged=true]",
    "Block{minecraft:sea_pickle}[pickles=1,waterlogged=true]",
    "Block{minecraft:sea_pickle}[pickles=2,waterlogged=true]",
    "Block{minecraft:sea_pickle}[pickles=3,waterlogged=true]",
    "Block{minecraft:sea_pickle}[pickles=4,waterlogged=true]",
    "Block{minecraft:conduit}[waterlogged=true]",
    "Block{minecraft:bamboo}[age=0,leaves=none,stage=0]",
    "Block{minecraft:scaffolding}[bottom=true,distance=0,waterlogged=true]",
    "Block{minecraft:grindstone}[face=floor,facing=north]",
    "Block{minecraft:grindstone}[face=floor,facing=west]",
    "Block{minecraft:grindstone}[face=wall,facing=north]",
    "Block{minecraft:grindstone}[face=wall,facing=south]",
    "Block{minecraft:grindstone}[face=wall,facing=west]",
    "Block{minecraft:grindstone}[face=wall,facing=east]",
    "Block{minecraft:grindstone}[face=ceiling,facing=north]",
    "Block{minecraft:grindstone}[face=ceiling,facing=west]",
    "Block{minecraft:lectern}[facing=north,has_book=true,powered=true]",
    "Block{minecraft:stonecutter}[facing=north]",
    "Block{minecraft:bell}[attachment=floor,facing=north,powered=true]",
    "Block{minecraft:bell}[attachment=floor,facing=west,powered=true]",
    "Block{minecraft:bell}[attachment=ceiling,facing=north,powered=true]",
    "Block{minecraft:bell}[attachment=single_wall,facing=north,powered=true]",
    "Block{minecraft:bell}[attachment=single_wall,facing=south,powered=true]",
    "Block{minecraft:bell}[attachment=single_wall,facing=west,powered=true]",
    "Block{minecraft:bell}[attachment=single_wall,facing=east,powered=true]",
    "Block{minecraft:bell}[attachment=double_wall,facing=north,powered=true]",
    "Block{minecraft:bell}[attachment=double_wall,facing=west,powered=true]",
    "Block{minecraft:lantern}[hanging=true,waterlogged=true]",
    "Block{minecraft:lantern}[hanging=false,waterlogged=true]",
    "Block{minecraft:campfire}[facing=north,lit=true,signal_fire=true,waterlogged=true]",
    "Block{minecraft:composter}[level=0]",
    "Block{minecraft:candle}[candles=1,lit=true,waterlogged=true]",
    "Block{minecraft:candle}[candles=2,lit=true,waterlogged=true]",
    "Block{minecraft:candle}[candles=3,lit=true,waterlogged=true]",
    "Block{minecraft:candle}[candles=4,lit=true,waterlogged=true]",
    "Block{minecraft:candle_cake}[lit=true]",
    "Block{minecraft:amethyst_cluster}[facing=north,waterlogged=true]",
    "Block{minecraft:amethyst_cluster}[facing=east,waterlogged=true]",
    "Block{minecraft:amethyst_cluster}[facing=south,waterlogged=true]",
    "Block{minecraft:amethyst_cluster}[facing=west,waterlogged=true]",
    "Block{minecraft:amethyst_cluster}[facing=up,waterlogged=true]",
    "Block{minecraft:amethyst_cluster}[facing=down,waterlogged=true]",
    "Block{minecraft:large_amethyst_bud}[facing=north,waterlogged=true]",
    "Block{minecraft:large_amethyst_bud}[facing=east,waterlogged=true]",
    "Block{minecraft:large_amethyst_bud}[facing=south,waterlogged=true]",
    "Block{minecraft:large_amethyst_bud}[facing=west,waterlogged=true]",
    "Block{minecraft:large_amethyst_bud}[facing=up,waterlogged=true]",
    "Block{minecraft:large_amethyst_bud}[facing=down,waterlogged=true]",
    "Block{minecraft:medium_amethyst_bud}[facing=north,waterlogged=true]",
    "Block{minecraft:medium_amethyst_bud}[facing=east,waterlogged=true]",
    "Block{minecraft:medium_amethyst_bud}[facing=south,waterlogged=true]",
    "Block{minecraft:medium_amethyst_bud}[facing=west,waterlogged=true]",
    "Block{minecraft:medium_amethyst_bud}[facing=up,waterlogged=true]",
    "Block{minecraft:medium_amethyst_bud}[facing=down,waterlogged=true]",
    "Block{minecraft:small_amethyst_bud}[facing=north,waterlogged=true]",
    "Block{minecraft:small_amethyst_bud}[facing=east,waterlogged=true]",
    "Block{minecraft:small_amethyst_bud}[facing=south,waterlogged=true]",
    "Block{minecraft:small_amethyst_bud}[facing=west,waterlogged=true]",
    "Block{minecraft:small_amethyst_bud}[facing=up,waterlogged=true]",
    "Block{minecraft:small_amethyst_bud}[facing=down,waterlogged=true]",
    "Block{minecraft:copper_golem_statue}[copper_golem_pose=standing,facing=north,waterlogged=true]",
    "Block{minecraft:pointed_dripstone}[thickness=tip_merge,vertical_direction=up,waterlogged=true]",
    "Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=up,waterlogged=true]",
    "Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=down,waterlogged=true]",
    "Block{minecraft:pointed_dripstone}[thickness=frustum,vertical_direction=up,waterlogged=true]",
    "Block{minecraft:pointed_dripstone}[thickness=middle,vertical_direction=up,waterlogged=true]",
    "Block{minecraft:pointed_dripstone}[thickness=base,vertical_direction=up,waterlogged=true]",
    "Block{minecraft:azalea}",
    "Block{minecraft:big_dripleaf}[facing=north,tilt=none,waterlogged=true]",
    "Block{minecraft:big_dripleaf}[facing=north,tilt=partial,waterlogged=true]",
};
#define EXPLICIT_COUNT 957
static const ExplicitCollide EXPLICIT[] = {
    {1, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:stone} fall: y -0.0784000015258789 -> 0.0 */
    {1, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:stone} fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {1, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:stone} fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {1, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:stone} fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {1, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:stone} fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {1, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:stone} fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {1, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:stone} fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {1, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:stone} fall: y -1.0 -> -0.5 */
    {1, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:stone} jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {1, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:stone} +x: x 0.2 -> 0.05 */
    {1, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:stone} -x: x -0.2 -> -0.050000000000000044 */
    {1, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:stone} +z: z 0.2 -> 0.05 */
    {1, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:stone} -z: z -0.2 -> -0.050000000000000044 */
    {1, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:stone} touch +x: x 0.5 -> 0.0 */
    {1, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:stone} eps +x: x 0.5 -> 1.0E-7 */
    {1, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:stone} tiny: y -1.0E-7 -> 0.0 */
    {1, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:stone} tiny-: y -9.999999999999998E-8 -> 0.0 */
    {1, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:stone} tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {54, 1, {0x3FC999999999999AULL, 0x3FE0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_slab}[type=bottom,waterlogged=true] fall: y -0.0784000015258789 -> 0.0 */
    {54, 1, {0x3FC999999999999AULL, 0x3FE0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:oak_slab}[type=bottom,waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {54, 1, {0x3FC999999999999AULL, 0x3FE0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:oak_slab}[type=bottom,waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {54, 1, {0x3FC999999999999AULL, 0x3FE0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:oak_slab}[type=bottom,waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {54, 1, {0x3FC999999999999AULL, 0x3FE000006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40026666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:oak_slab}[type=bottom,waterlogged=true] fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {54, 1, {0x3FC999999999999AULL, 0x3FDFFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:oak_slab}[type=bottom,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {54, 1, {0x3FC999999999999AULL, 0x3FDFFFFF29406B2AULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400266664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:oak_slab}[type=bottom,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {54, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:oak_slab}[type=bottom,waterlogged=true] fall: y -1.0 -> -0.5 */
    {54, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:oak_slab}[type=bottom,waterlogged=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {54, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:oak_slab}[type=bottom,waterlogged=true] +x: x 0.2 -> 0.05 */
    {54, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_slab}[type=bottom,waterlogged=true] -x: x -0.2 -> -0.050000000000000044 */
    {54, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:oak_slab}[type=bottom,waterlogged=true] +z: z 0.2 -> 0.05 */
    {54, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_slab}[type=bottom,waterlogged=true] -z: z -0.2 -> -0.050000000000000044 */
    {54, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_slab}[type=bottom,waterlogged=true] touch +x: x 0.5 -> 0.0 */
    {54, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:oak_slab}[type=bottom,waterlogged=true] eps +x: x 0.5 -> 1.0E-7 */
    {54, 1, {0x3FC999999999999AULL, 0x3FE0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_slab}[type=bottom,waterlogged=true] tiny: y -1.0E-7 -> 0.0 */
    {54, 1, {0x3FC999999999999AULL, 0x3FE0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_slab}[type=bottom,waterlogged=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {54, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:oak_slab}[type=bottom,waterlogged=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {53, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_slab}[type=top,waterlogged=true] fall: y -0.0784000015258789 -> 0.0 */
    {53, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_slab}[type=top,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {53, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_slab}[type=top,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {53, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_slab}[type=top,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {53, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:oak_slab}[type=top,waterlogged=true] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {53, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:oak_slab}[type=top,waterlogged=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {53, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:oak_slab}[type=top,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {53, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:oak_slab}[type=top,waterlogged=true] fall: y -1.0 -> -0.5 */
    {53, 1, {0x3FC999999999999AULL, 0xBFF4F5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FDF5C28F5C28F5CULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:oak_slab}[type=top,waterlogged=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {53, 0, {0xBFE4CCCCCCCCCCCDULL, 0x3FE0000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x4002666666666666ULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:oak_slab}[type=top,waterlogged=true] +x: x 0.2 -> 0.05 */
    {53, 0, {0x3FF0CCCCCCCCCCCDULL, 0x3FE0000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x4002666666666666ULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_slab}[type=top,waterlogged=true] -x: x -0.2 -> -0.050000000000000044 */
    {53, 2, {0x3FC999999999999AULL, 0x3FE0000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x4002666666666666ULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:oak_slab}[type=top,waterlogged=true] +z: z 0.2 -> 0.05 */
    {53, 2, {0x3FC999999999999AULL, 0x3FE0000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x4002666666666666ULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_slab}[type=top,waterlogged=true] -z: z -0.2 -> -0.050000000000000044 */
    {53, 0, {0xBFE3333333333333ULL, 0x3FE0000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x4002666666666666ULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_slab}[type=top,waterlogged=true] touch +x: x 0.5 -> 0.0 */
    {53, 0, {0xBFE3333368E31868ULL, 0x3FE0000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x4002666666666666ULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:oak_slab}[type=top,waterlogged=true] eps +x: x 0.5 -> 1.0E-7 */
    {53, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_slab}[type=top,waterlogged=true] tiny: y -1.0E-7 -> 0.0 */
    {53, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_slab}[type=top,waterlogged=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {53, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:oak_slab}[type=top,waterlogged=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {1, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_slab}[type=double,waterlogged=true] fall: y -0.0784000015258789 -> 0.0 */
    {1, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_slab}[type=double,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {1, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_slab}[type=double,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {1, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_slab}[type=double,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {1, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:oak_slab}[type=double,waterlogged=true] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {1, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:oak_slab}[type=double,waterlogged=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {1, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:oak_slab}[type=double,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {1, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:oak_slab}[type=double,waterlogged=true] fall: y -1.0 -> -0.5 */
    {1, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:oak_slab}[type=double,waterlogged=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {1, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:oak_slab}[type=double,waterlogged=true] +x: x 0.2 -> 0.05 */
    {1, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_slab}[type=double,waterlogged=true] -x: x -0.2 -> -0.050000000000000044 */
    {1, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:oak_slab}[type=double,waterlogged=true] +z: z 0.2 -> 0.05 */
    {1, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_slab}[type=double,waterlogged=true] -z: z -0.2 -> -0.050000000000000044 */
    {1, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_slab}[type=double,waterlogged=true] touch +x: x 0.5 -> 0.0 */
    {1, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:oak_slab}[type=double,waterlogged=true] eps +x: x 0.5 -> 1.0E-7 */
    {1, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_slab}[type=double,waterlogged=true] tiny: y -1.0E-7 -> 0.0 */
    {1, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_slab}[type=double,waterlogged=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {1, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:oak_slab}[type=double,waterlogged=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {34, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_stairs}[facing=north,half=bottom,shape=straight,waterlogged=true] fall: y -0.0784000015258789 -> 0.0 */
    {34, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_stairs}[facing=north,half=bottom,shape=straight,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {34, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_stairs}[facing=north,half=bottom,shape=straight,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {34, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_stairs}[facing=north,half=bottom,shape=straight,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {34, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:oak_stairs}[facing=north,half=bottom,shape=straight,waterlogged=true] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {34, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:oak_stairs}[facing=north,half=bottom,shape=straight,waterlogged=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {34, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:oak_stairs}[facing=north,half=bottom,shape=straight,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {34, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:oak_stairs}[facing=north,half=bottom,shape=straight,waterlogged=true] fall: y -1.0 -> -0.5 */
    {34, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:oak_stairs}[facing=north,half=bottom,shape=straight,waterlogged=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {34, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:oak_stairs}[facing=north,half=bottom,shape=straight,waterlogged=true] +x: x 0.2 -> 0.05 */
    {34, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_stairs}[facing=north,half=bottom,shape=straight,waterlogged=true] -x: x -0.2 -> -0.050000000000000044 */
    {34, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:oak_stairs}[facing=north,half=bottom,shape=straight,waterlogged=true] +z: z 0.2 -> 0.05 */
    {34, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_stairs}[facing=north,half=bottom,shape=straight,waterlogged=true] -z: z -0.2 -> -0.050000000000000044 */
    {34, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_stairs}[facing=north,half=bottom,shape=straight,waterlogged=true] touch +x: x 0.5 -> 0.0 */
    {34, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:oak_stairs}[facing=north,half=bottom,shape=straight,waterlogged=true] eps +x: x 0.5 -> 1.0E-7 */
    {34, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_stairs}[facing=north,half=bottom,shape=straight,waterlogged=true] tiny: y -1.0E-7 -> 0.0 */
    {34, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_stairs}[facing=north,half=bottom,shape=straight,waterlogged=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {34, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:oak_stairs}[facing=north,half=bottom,shape=straight,waterlogged=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {33, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_stairs}[facing=east,half=top,shape=outer_left,waterlogged=true] fall: y -0.0784000015258789 -> 0.0 */
    {33, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_stairs}[facing=east,half=top,shape=outer_left,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {33, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_stairs}[facing=east,half=top,shape=outer_left,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {33, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_stairs}[facing=east,half=top,shape=outer_left,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {33, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:oak_stairs}[facing=east,half=top,shape=outer_left,waterlogged=true] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {33, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:oak_stairs}[facing=east,half=top,shape=outer_left,waterlogged=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {33, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:oak_stairs}[facing=east,half=top,shape=outer_left,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {33, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:oak_stairs}[facing=east,half=top,shape=outer_left,waterlogged=true] fall: y -1.0 -> -0.5 */
    {33, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:oak_stairs}[facing=east,half=top,shape=outer_left,waterlogged=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {33, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:oak_stairs}[facing=east,half=top,shape=outer_left,waterlogged=true] +x: x 0.2 -> 0.05 */
    {33, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_stairs}[facing=east,half=top,shape=outer_left,waterlogged=true] -x: x -0.2 -> -0.050000000000000044 */
    {33, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:oak_stairs}[facing=east,half=top,shape=outer_left,waterlogged=true] +z: z 0.2 -> 0.05 */
    {33, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_stairs}[facing=east,half=top,shape=outer_left,waterlogged=true] -z: z -0.2 -> -0.050000000000000044 */
    {33, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_stairs}[facing=east,half=top,shape=outer_left,waterlogged=true] touch +x: x 0.5 -> 0.0 */
    {33, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:oak_stairs}[facing=east,half=top,shape=outer_left,waterlogged=true] eps +x: x 0.5 -> 1.0E-7 */
    {33, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_stairs}[facing=east,half=top,shape=outer_left,waterlogged=true] tiny: y -1.0E-7 -> 0.0 */
    {33, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_stairs}[facing=east,half=top,shape=outer_left,waterlogged=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {33, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:oak_stairs}[facing=east,half=top,shape=outer_left,waterlogged=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {46, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_stairs}[facing=south,half=bottom,shape=inner_right,waterlogged=true] fall: y -0.0784000015258789 -> 0.0 */
    {46, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_stairs}[facing=south,half=bottom,shape=inner_right,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {46, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_stairs}[facing=south,half=bottom,shape=inner_right,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {46, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_stairs}[facing=south,half=bottom,shape=inner_right,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {46, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:oak_stairs}[facing=south,half=bottom,shape=inner_right,waterlogged=true] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {46, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:oak_stairs}[facing=south,half=bottom,shape=inner_right,waterlogged=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {46, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:oak_stairs}[facing=south,half=bottom,shape=inner_right,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {46, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:oak_stairs}[facing=south,half=bottom,shape=inner_right,waterlogged=true] fall: y -1.0 -> -0.5 */
    {46, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:oak_stairs}[facing=south,half=bottom,shape=inner_right,waterlogged=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {46, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:oak_stairs}[facing=south,half=bottom,shape=inner_right,waterlogged=true] +x: x 0.2 -> 0.05 */
    {46, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_stairs}[facing=south,half=bottom,shape=inner_right,waterlogged=true] -x: x -0.2 -> -0.050000000000000044 */
    {46, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:oak_stairs}[facing=south,half=bottom,shape=inner_right,waterlogged=true] +z: z 0.2 -> 0.05 */
    {46, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_stairs}[facing=south,half=bottom,shape=inner_right,waterlogged=true] -z: z -0.2 -> -0.050000000000000044 */
    {46, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_stairs}[facing=south,half=bottom,shape=inner_right,waterlogged=true] touch +x: x 0.5 -> 0.0 */
    {46, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:oak_stairs}[facing=south,half=bottom,shape=inner_right,waterlogged=true] eps +x: x 0.5 -> 1.0E-7 */
    {46, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_stairs}[facing=south,half=bottom,shape=inner_right,waterlogged=true] tiny: y -1.0E-7 -> 0.0 */
    {46, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_stairs}[facing=south,half=bottom,shape=inner_right,waterlogged=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {46, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:oak_stairs}[facing=south,half=bottom,shape=inner_right,waterlogged=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {91, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=true,west=false] fall: y -0.0784000015258789 -> 0.0 */
    {91, 1, {0x3FC999999999999AULL, 0x3FF800001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {91, 1, {0x3FC999999999999AULL, 0x3FF800001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {91, 1, {0x3FC999999999999AULL, 0x3FF800001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {91, 1, {0x3FC999999999999AULL, 0x3FF8000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A6666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {91, 1, {0x3FC999999999999AULL, 0x3FF7FFFFE5280D65ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {91, 1, {0x3FC999999999999AULL, 0x3FF7FFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A66664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {91, 1, {0x3FC999999999999AULL, 0x4000000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400E666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=true,west=false] fall: y -1.0 -> -0.5 */
    {91, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=true,west=false] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {91, 0, {0xBFD199999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD4CCCCCCCCCCCDULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=true,west=false] +x: x 0.2 -> 0.04999999999999999 */
    {91, 0, {0x3FE599999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FF4666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=true,west=false] -x: x -0.2 -> -0.050000000000000044 */
    {91, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFD199999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FD4CCCCCCCCCCCDULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=true,west=false] +z: z 0.2 -> 0.04999999999999999 */
    {91, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FE599999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF4666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=true,west=false] -z: z -0.2 -> -0.050000000000000044 */
    {91, 0, {0xBFCCCCCCCCCCCCCCULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD8000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=true,west=false] touch +x: x 0.5 -> 0.0 */
    {91, 0, {0xBFCCCCCDA38C61A2ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD7FFFF94A03595ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=true,west=false] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {91, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=true,west=false] tiny: y -1.0E-7 -> 0.0 */
    {91, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=true,west=false] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {91, 1, {0x3FC999999999999AULL, 0x4000000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400E666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=true,west=false] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {85, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_fence}[east=false,north=true,south=true,waterlogged=true,west=false] fall: y -0.0784000015258789 -> 0.0 */
    {85, 1, {0x3FC999999999999AULL, 0x3FF800001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_fence}[east=false,north=true,south=true,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {85, 1, {0x3FC999999999999AULL, 0x3FF800001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_fence}[east=false,north=true,south=true,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {85, 1, {0x3FC999999999999AULL, 0x3FF800001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_fence}[east=false,north=true,south=true,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {85, 1, {0x3FC999999999999AULL, 0x3FF8000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A6666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:oak_fence}[east=false,north=true,south=true,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {85, 1, {0x3FC999999999999AULL, 0x3FF7FFFFE5280D65ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:oak_fence}[east=false,north=true,south=true,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {85, 1, {0x3FC999999999999AULL, 0x3FF7FFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A66664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:oak_fence}[east=false,north=true,south=true,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {85, 1, {0x3FC999999999999AULL, 0x4000000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400E666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:oak_fence}[east=false,north=true,south=true,waterlogged=true,west=false] fall: y -1.0 -> -0.5 */
    {85, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:oak_fence}[east=false,north=true,south=true,waterlogged=true,west=false] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {85, 0, {0xBFD199999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD4CCCCCCCCCCCDULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:oak_fence}[east=false,north=true,south=true,waterlogged=true,west=false] +x: x 0.2 -> 0.04999999999999999 */
    {85, 0, {0x3FE599999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FF4666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_fence}[east=false,north=true,south=true,waterlogged=true,west=false] -x: x -0.2 -> -0.050000000000000044 */
    {85, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:oak_fence}[east=false,north=true,south=true,waterlogged=true,west=false] +z: z 0.2 -> 0.05 */
    {85, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_fence}[east=false,north=true,south=true,waterlogged=true,west=false] -z: z -0.2 -> -0.050000000000000044 */
    {85, 0, {0xBFCCCCCCCCCCCCCCULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD8000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_fence}[east=false,north=true,south=true,waterlogged=true,west=false] touch +x: x 0.5 -> 0.0 */
    {85, 0, {0xBFCCCCCDA38C61A2ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD7FFFF94A03595ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:oak_fence}[east=false,north=true,south=true,waterlogged=true,west=false] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {85, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_fence}[east=false,north=true,south=true,waterlogged=true,west=false] tiny: y -1.0E-7 -> 0.0 */
    {85, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_fence}[east=false,north=true,south=true,waterlogged=true,west=false] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {85, 1, {0x3FC999999999999AULL, 0x4000000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400E666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:oak_fence}[east=false,north=true,south=true,waterlogged=true,west=false] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {79, 1, {0x3FD8CCCCCCCCCCCDULL, 0x3FF8000000000000ULL, 0x3F899999999999A0ULL, 0x3FEF99999999999AULL, 0x400A666666666666ULL, 0x3FE399999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_fence}[east=true,north=true,south=false,waterlogged=true,west=false] fall: y -0.0784000015258789 -> 0.0 */
    {79, 1, {0x3FD8CCCCCCCCCCCDULL, 0x3FF800001AD7F29BULL, 0x3F899999999999A0ULL, 0x3FEF99999999999AULL, 0x400A666673D25FB4ULL, 0x3FE399999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_fence}[east=true,north=true,south=false,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {79, 1, {0x3FD8CCCCCCCCCCCDULL, 0x3FF800001AD7F29BULL, 0x3F899999999999A0ULL, 0x3FEF99999999999AULL, 0x400A666673D25FB4ULL, 0x3FE399999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_fence}[east=true,north=true,south=false,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {79, 1, {0x3FD8CCCCCCCCCCCDULL, 0x3FF800001AD7F29BULL, 0x3F899999999999A0ULL, 0x3FEF99999999999AULL, 0x400A666673D25FB4ULL, 0x3FE399999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_fence}[east=true,north=true,south=false,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {79, 1, {0x3FD8CCCCCCCCCCCDULL, 0x3FF8000035AFE535ULL, 0x3F899999999999A0ULL, 0x3FEF99999999999AULL, 0x400A6666813E5901ULL, 0x3FE399999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:oak_fence}[east=true,north=true,south=false,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {79, 1, {0x3FD8CCCCCCCCCCCDULL, 0x3FF7FFFFE5280D65ULL, 0x3F899999999999A0ULL, 0x3FEF99999999999AULL, 0x400A666658FA6D19ULL, 0x3FE399999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:oak_fence}[east=true,north=true,south=false,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {79, 1, {0x3FD8CCCCCCCCCCCDULL, 0x3FF7FFFFCA501ACBULL, 0x3F899999999999A0ULL, 0x3FEF99999999999AULL, 0x400A66664B8E73CCULL, 0x3FE399999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:oak_fence}[east=true,north=true,south=false,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {79, 1, {0x3FD8CCCCCCCCCCCDULL, 0x4000000000000000ULL, 0x3F899999999999A0ULL, 0x3FEF99999999999AULL, 0x400E666666666666ULL, 0x3FE399999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:oak_fence}[east=true,north=true,south=false,waterlogged=true,west=false] fall: y -1.0 -> -0.5 */
    {79, 1, {0x3FD8CCCCCCCCCCCDULL, 0xBFFCF5C28F5C28F6ULL, 0x3F899999999999A0ULL, 0x3FEF99999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE399999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:oak_fence}[east=true,north=true,south=false,waterlogged=true,west=false] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {79, 0, {0xBFD199999999999AULL, 0x0000000000000000ULL, 0x3F899999999999A0ULL, 0x3FD4CCCCCCCCCCCDULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE399999999999AULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:oak_fence}[east=true,north=true,south=false,waterlogged=true,west=false] +x: x 0.2 -> 0.04999999999999999 */
    {79, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3F899999999999A0ULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE399999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_fence}[east=true,north=true,south=false,waterlogged=true,west=false] -x: x -0.2 -> -0.050000000000000044 */
    {79, 2, {0x3FD8CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FEF99999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:oak_fence}[east=true,north=true,south=false,waterlogged=true,west=false] +z: z 0.2 -> 0.05 */
    {79, 2, {0x3FD8CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FE599999999999AULL, 0x3FEF99999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF4666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_fence}[east=true,north=true,south=false,waterlogged=true,west=false] -z: z -0.2 -> -0.050000000000000044 */
    {79, 0, {0xBFCCCCCCCCCCCCCCULL, 0x0000000000000000ULL, 0x3F899999999999A0ULL, 0x3FD8000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE399999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_fence}[east=true,north=true,south=false,waterlogged=true,west=false] touch +x: x 0.5 -> 0.0 */
    {79, 0, {0xBFCCCCCDA38C61A2ULL, 0x0000000000000000ULL, 0x3F899999999999A0ULL, 0x3FD7FFFF94A03595ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE399999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:oak_fence}[east=true,north=true,south=false,waterlogged=true,west=false] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {79, 1, {0x3FD8CCCCCCCCCCCDULL, 0x3FF8000000000000ULL, 0x3F899999999999A0ULL, 0x3FEF99999999999AULL, 0x400A666666666666ULL, 0x3FE399999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_fence}[east=true,north=true,south=false,waterlogged=true,west=false] tiny: y -1.0E-7 -> 0.0 */
    {79, 1, {0x3FD8CCCCCCCCCCCDULL, 0x3FF8000000000000ULL, 0x3F899999999999A0ULL, 0x3FEF99999999999AULL, 0x400A666666666666ULL, 0x3FE399999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_fence}[east=true,north=true,south=false,waterlogged=true,west=false] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {79, 1, {0x3FD8CCCCCCCCCCCDULL, 0x4000000000000000ULL, 0x3F899999999999A0ULL, 0x3FEF99999999999AULL, 0x400E666666666666ULL, 0x3FE399999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:oak_fence}[east=true,north=true,south=false,waterlogged=true,west=false] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {132, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=low,south=tall,up=true,waterlogged=true,west=none] fall: y -0.0784000015258789 -> 0.0 */
    {132, 1, {0x3FC999999999999AULL, 0x3FF800001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=low,south=tall,up=true,waterlogged=true,west=none] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {132, 1, {0x3FC999999999999AULL, 0x3FF800001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=low,south=tall,up=true,waterlogged=true,west=none] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {132, 1, {0x3FC999999999999AULL, 0x3FF800001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=low,south=tall,up=true,waterlogged=true,west=none] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {132, 1, {0x3FC999999999999AULL, 0x3FF8000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A6666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=low,south=tall,up=true,waterlogged=true,west=none] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {132, 1, {0x3FC999999999999AULL, 0x3FF7FFFFE5280D65ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=low,south=tall,up=true,waterlogged=true,west=none] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {132, 1, {0x3FC999999999999AULL, 0x3FF7FFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A66664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=low,south=tall,up=true,waterlogged=true,west=none] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {132, 1, {0x3FC999999999999AULL, 0x4000000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400E666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=low,south=tall,up=true,waterlogged=true,west=none] fall: y -1.0 -> -0.5 */
    {132, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=low,south=tall,up=true,waterlogged=true,west=none] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {132, 0, {0xBFD999999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FC999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=low,south=tall,up=true,waterlogged=true,west=none] +x: x 0.2 -> 0.04999999999999999 */
    {132, 0, {0x3FE999999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FF6666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=low,south=tall,up=true,waterlogged=true,west=none] -x: x -0.2 -> -0.050000000000000044 */
    {132, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=low,south=tall,up=true,waterlogged=true,west=none] +z: z 0.2 -> 0.05 */
    {132, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=low,south=tall,up=true,waterlogged=true,west=none] -z: z -0.2 -> -0.050000000000000044 */
    {132, 0, {0xBFD6666666666666ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD0000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=low,south=tall,up=true,waterlogged=true,west=none] touch +x: x 0.5 -> 0.0 */
    {132, 0, {0xBFD66666D1C630D1ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FCFFFFF29406B2AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=low,south=tall,up=true,waterlogged=true,west=none] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {132, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=low,south=tall,up=true,waterlogged=true,west=none] tiny: y -1.0E-7 -> 0.0 */
    {132, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=low,south=tall,up=true,waterlogged=true,west=none] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {132, 1, {0x3FC999999999999AULL, 0x4000000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400E666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=low,south=tall,up=true,waterlogged=true,west=none] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {134, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=tall,south=tall,up=false,waterlogged=true,west=none] fall: y -0.0784000015258789 -> 0.0 */
    {134, 1, {0x3FC999999999999AULL, 0x3FF800001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=tall,south=tall,up=false,waterlogged=true,west=none] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {134, 1, {0x3FC999999999999AULL, 0x3FF800001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=tall,south=tall,up=false,waterlogged=true,west=none] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {134, 1, {0x3FC999999999999AULL, 0x3FF800001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=tall,south=tall,up=false,waterlogged=true,west=none] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {134, 1, {0x3FC999999999999AULL, 0x3FF8000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A6666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=tall,south=tall,up=false,waterlogged=true,west=none] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {134, 1, {0x3FC999999999999AULL, 0x3FF7FFFFE5280D65ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=tall,south=tall,up=false,waterlogged=true,west=none] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {134, 1, {0x3FC999999999999AULL, 0x3FF7FFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A66664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=tall,south=tall,up=false,waterlogged=true,west=none] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {134, 1, {0x3FC999999999999AULL, 0x4000000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400E666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=tall,south=tall,up=false,waterlogged=true,west=none] fall: y -1.0 -> -0.5 */
    {134, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=tall,south=tall,up=false,waterlogged=true,west=none] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {134, 0, {0xBFD599999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD0CCCCCCCCCCCDULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=tall,south=tall,up=false,waterlogged=true,west=none] +x: x 0.2 -> 0.04999999999999999 */
    {134, 0, {0x3FE799999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FF5666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=tall,south=tall,up=false,waterlogged=true,west=none] -x: x -0.2 -> -0.050000000000000044 */
    {134, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=tall,south=tall,up=false,waterlogged=true,west=none] +z: z 0.2 -> 0.05 */
    {134, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=tall,south=tall,up=false,waterlogged=true,west=none] -z: z -0.2 -> -0.050000000000000044 */
    {134, 0, {0xBFD2666666666666ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD4000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=tall,south=tall,up=false,waterlogged=true,west=none] touch +x: x 0.5 -> 0.0 */
    {134, 0, {0xBFD26666D1C630D1ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD3FFFF94A03595ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=tall,south=tall,up=false,waterlogged=true,west=none] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {134, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=tall,south=tall,up=false,waterlogged=true,west=none] tiny: y -1.0E-7 -> 0.0 */
    {134, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=tall,south=tall,up=false,waterlogged=true,west=none] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {134, 1, {0x3FC999999999999AULL, 0x4000000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400E666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=tall,south=tall,up=false,waterlogged=true,west=none] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {121, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=none,south=none,up=true,waterlogged=true,west=none] fall: y -0.0784000015258789 -> 0.0 */
    {121, 1, {0x3FC999999999999AULL, 0x3FF800001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=none,south=none,up=true,waterlogged=true,west=none] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {121, 1, {0x3FC999999999999AULL, 0x3FF800001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=none,south=none,up=true,waterlogged=true,west=none] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {121, 1, {0x3FC999999999999AULL, 0x3FF800001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=none,south=none,up=true,waterlogged=true,west=none] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {121, 1, {0x3FC999999999999AULL, 0x3FF8000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A6666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=none,south=none,up=true,waterlogged=true,west=none] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {121, 1, {0x3FC999999999999AULL, 0x3FF7FFFFE5280D65ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=none,south=none,up=true,waterlogged=true,west=none] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {121, 1, {0x3FC999999999999AULL, 0x3FF7FFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A66664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=none,south=none,up=true,waterlogged=true,west=none] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {121, 1, {0x3FC999999999999AULL, 0x4000000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400E666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=none,south=none,up=true,waterlogged=true,west=none] fall: y -1.0 -> -0.5 */
    {121, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=none,south=none,up=true,waterlogged=true,west=none] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {121, 0, {0xBFD999999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FC999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=none,south=none,up=true,waterlogged=true,west=none] +x: x 0.2 -> 0.04999999999999999 */
    {121, 0, {0x3FE999999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FF6666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=none,south=none,up=true,waterlogged=true,west=none] -x: x -0.2 -> -0.050000000000000044 */
    {121, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFD999999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FC999999999999AULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=none,south=none,up=true,waterlogged=true,west=none] +z: z 0.2 -> 0.04999999999999999 */
    {121, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FE999999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF6666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=none,south=none,up=true,waterlogged=true,west=none] -z: z -0.2 -> -0.050000000000000044 */
    {121, 0, {0xBFD6666666666666ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD0000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=none,south=none,up=true,waterlogged=true,west=none] touch +x: x 0.5 -> 0.0 */
    {121, 0, {0xBFD66666D1C630D1ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FCFFFFF29406B2AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=none,south=none,up=true,waterlogged=true,west=none] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {121, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=none,south=none,up=true,waterlogged=true,west=none] tiny: y -1.0E-7 -> 0.0 */
    {121, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=none,south=none,up=true,waterlogged=true,west=none] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {121, 1, {0x3FC999999999999AULL, 0x4000000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400E666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:cobblestone_wall}[east=none,north=none,south=none,up=true,waterlogged=true,west=none] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {82, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_fence_gate}[facing=north,in_wall=true,open=false,powered=true] fall: y -0.0784000015258789 -> 0.0 */
    {82, 1, {0x3FC999999999999AULL, 0x3FF800001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_fence_gate}[facing=north,in_wall=true,open=false,powered=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {82, 1, {0x3FC999999999999AULL, 0x3FF800001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_fence_gate}[facing=north,in_wall=true,open=false,powered=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {82, 1, {0x3FC999999999999AULL, 0x3FF800001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_fence_gate}[facing=north,in_wall=true,open=false,powered=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {82, 1, {0x3FC999999999999AULL, 0x3FF8000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A6666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:oak_fence_gate}[facing=north,in_wall=true,open=false,powered=true] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {82, 1, {0x3FC999999999999AULL, 0x3FF7FFFFE5280D65ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:oak_fence_gate}[facing=north,in_wall=true,open=false,powered=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {82, 1, {0x3FC999999999999AULL, 0x3FF7FFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A66664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:oak_fence_gate}[facing=north,in_wall=true,open=false,powered=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {82, 1, {0x3FC999999999999AULL, 0x4000000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400E666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:oak_fence_gate}[facing=north,in_wall=true,open=false,powered=true] fall: y -1.0 -> -0.5 */
    {82, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:oak_fence_gate}[facing=north,in_wall=true,open=false,powered=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {82, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:oak_fence_gate}[facing=north,in_wall=true,open=false,powered=true] +x: x 0.2 -> 0.05 */
    {82, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_fence_gate}[facing=north,in_wall=true,open=false,powered=true] -x: x -0.2 -> -0.050000000000000044 */
    {82, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFD199999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FD4CCCCCCCCCCCDULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:oak_fence_gate}[facing=north,in_wall=true,open=false,powered=true] +z: z 0.2 -> 0.04999999999999999 */
    {82, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FE599999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF4666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_fence_gate}[facing=north,in_wall=true,open=false,powered=true] -z: z -0.2 -> -0.050000000000000044 */
    {82, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_fence_gate}[facing=north,in_wall=true,open=false,powered=true] touch +x: x 0.5 -> 0.0 */
    {82, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:oak_fence_gate}[facing=north,in_wall=true,open=false,powered=true] eps +x: x 0.5 -> 1.0E-7 */
    {82, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_fence_gate}[facing=north,in_wall=true,open=false,powered=true] tiny: y -1.0E-7 -> 0.0 */
    {82, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_fence_gate}[facing=north,in_wall=true,open=false,powered=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {82, 1, {0x3FC999999999999AULL, 0x4000000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400E666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:oak_fence_gate}[facing=north,in_wall=true,open=false,powered=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {0, 1, {0x3FC999999999999AULL, 0x3FE0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFF0000000000000ULL}, /* Block{minecraft:oak_fence_gate}[facing=north,in_wall=true,open=true,powered=true]: y -1.0 -> -1.0 */
    {110, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:glass_pane}[east=false,north=true,south=true,waterlogged=true,west=false] fall: y -0.0784000015258789 -> 0.0 */
    {110, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:glass_pane}[east=false,north=true,south=true,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {110, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:glass_pane}[east=false,north=true,south=true,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {110, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:glass_pane}[east=false,north=true,south=true,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {110, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:glass_pane}[east=false,north=true,south=true,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {110, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:glass_pane}[east=false,north=true,south=true,waterlogged=true,west=false] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {110, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:glass_pane}[east=false,north=true,south=true,waterlogged=true,west=false] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {110, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:glass_pane}[east=false,north=true,south=true,waterlogged=true,west=false] fall: y -1.0 -> -0.5 */
    {110, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:glass_pane}[east=false,north=true,south=true,waterlogged=true,west=false] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {110, 0, {0xBFCB333333333334ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD8CCCCCCCCCCCDULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:glass_pane}[east=false,north=true,south=true,waterlogged=true,west=false] +x: x 0.2 -> 0.04999999999999999 */
    {110, 0, {0x3FE399999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FF3666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:glass_pane}[east=false,north=true,south=true,waterlogged=true,west=false] -x: x -0.2 -> -0.050000000000000044 */
    {110, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:glass_pane}[east=false,north=true,south=true,waterlogged=true,west=false] +z: z 0.2 -> 0.05 */
    {110, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:glass_pane}[east=false,north=true,south=true,waterlogged=true,west=false] -z: z -0.2 -> -0.050000000000000044 */
    {110, 0, {0xBFC4CCCCCCCCCCCCULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FDC000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:glass_pane}[east=false,north=true,south=true,waterlogged=true,west=false] touch +x: x 0.5 -> 0.0 */
    {110, 0, {0xBFC4CCCDA38C61A2ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FDBFFFF94A03595ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:glass_pane}[east=false,north=true,south=true,waterlogged=true,west=false] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {110, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:glass_pane}[east=false,north=true,south=true,waterlogged=true,west=false] tiny: y -1.0E-7 -> 0.0 */
    {110, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:glass_pane}[east=false,north=true,south=true,waterlogged=true,west=false] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {110, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:glass_pane}[east=false,north=true,south=true,waterlogged=true,west=false] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {107, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:iron_bars}[east=true,north=false,south=false,waterlogged=true,west=true] fall: y -0.0784000015258789 -> 0.0 */
    {107, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:iron_bars}[east=true,north=false,south=false,waterlogged=true,west=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {107, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:iron_bars}[east=true,north=false,south=false,waterlogged=true,west=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {107, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:iron_bars}[east=true,north=false,south=false,waterlogged=true,west=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {107, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:iron_bars}[east=true,north=false,south=false,waterlogged=true,west=true] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {107, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:iron_bars}[east=true,north=false,south=false,waterlogged=true,west=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {107, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:iron_bars}[east=true,north=false,south=false,waterlogged=true,west=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {107, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:iron_bars}[east=true,north=false,south=false,waterlogged=true,west=true] fall: y -1.0 -> -0.5 */
    {107, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:iron_bars}[east=true,north=false,south=false,waterlogged=true,west=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {107, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:iron_bars}[east=true,north=false,south=false,waterlogged=true,west=true] +x: x 0.2 -> 0.05 */
    {107, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:iron_bars}[east=true,north=false,south=false,waterlogged=true,west=true] -x: x -0.2 -> -0.050000000000000044 */
    {107, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFCB333333333334ULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FD8CCCCCCCCCCCDULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:iron_bars}[east=true,north=false,south=false,waterlogged=true,west=true] +z: z 0.2 -> 0.04999999999999999 */
    {107, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FE399999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF3666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:iron_bars}[east=true,north=false,south=false,waterlogged=true,west=true] -z: z -0.2 -> -0.050000000000000044 */
    {107, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:iron_bars}[east=true,north=false,south=false,waterlogged=true,west=true] touch +x: x 0.5 -> 0.0 */
    {107, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:iron_bars}[east=true,north=false,south=false,waterlogged=true,west=true] eps +x: x 0.5 -> 1.0E-7 */
    {107, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:iron_bars}[east=true,north=false,south=false,waterlogged=true,west=true] tiny: y -1.0E-7 -> 0.0 */
    {107, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:iron_bars}[east=true,north=false,south=false,waterlogged=true,west=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {107, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:iron_bars}[east=true,north=false,south=false,waterlogged=true,west=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {118, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:iron_chain}[axis=y,waterlogged=true] fall: y -0.0784000015258789 -> 0.0 */
    {118, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:iron_chain}[axis=y,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {118, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:iron_chain}[axis=y,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {118, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:iron_chain}[axis=y,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {118, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:iron_chain}[axis=y,waterlogged=true] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {118, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:iron_chain}[axis=y,waterlogged=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {118, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:iron_chain}[axis=y,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {118, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:iron_chain}[axis=y,waterlogged=true] fall: y -1.0 -> -0.5 */
    {118, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:iron_chain}[axis=y,waterlogged=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {118, 0, {0xBFCF333333333334ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD6CCCCCCCCCCCDULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:iron_chain}[axis=y,waterlogged=true] +x: x 0.2 -> 0.04999999999999999 */
    {118, 0, {0x3FE499999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FF3E66666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:iron_chain}[axis=y,waterlogged=true] -x: x -0.2 -> -0.050000000000000044 */
    {118, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFCF333333333334ULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FD6CCCCCCCCCCCDULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:iron_chain}[axis=y,waterlogged=true] +z: z 0.2 -> 0.04999999999999999 */
    {118, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FE499999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF3E66666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:iron_chain}[axis=y,waterlogged=true] -z: z -0.2 -> -0.050000000000000044 */
    {118, 0, {0xBFC8CCCCCCCCCCCCULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FDA000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:iron_chain}[axis=y,waterlogged=true] touch +x: x 0.5 -> 0.0 */
    {118, 0, {0xBFC8CCCDA38C61A2ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD9FFFF94A03595ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:iron_chain}[axis=y,waterlogged=true] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {118, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:iron_chain}[axis=y,waterlogged=true] tiny: y -1.0E-7 -> 0.0 */
    {118, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:iron_chain}[axis=y,waterlogged=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {118, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:iron_chain}[axis=y,waterlogged=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {296, 1, {0x3FC999999999999AULL, 0x3FE2000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002E66666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:lantern}[hanging=false,waterlogged=true] fall: y -0.0784000015258789 -> 0.0 */
    {296, 1, {0x3FC999999999999AULL, 0x3FE2000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:lantern}[hanging=false,waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {296, 1, {0x3FC999999999999AULL, 0x3FE2000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:lantern}[hanging=false,waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {296, 1, {0x3FC999999999999AULL, 0x3FE2000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:lantern}[hanging=false,waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {296, 1, {0x3FC999999999999AULL, 0x3FE200006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002E666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:lantern}[hanging=false,waterlogged=true] fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {296, 1, {0x3FC999999999999AULL, 0x3FE1FFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002E66658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:lantern}[hanging=false,waterlogged=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {296, 1, {0x3FC999999999999AULL, 0x3FE1FFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002E6664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:lantern}[hanging=false,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {296, 1, {0x3FC999999999999AULL, 0x3FF1000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006E66666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:lantern}[hanging=false,waterlogged=true] fall: y -1.0 -> -0.5 */
    {296, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:lantern}[hanging=false,waterlogged=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {296, 0, {0xBFD599999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD0CCCCCCCCCCCDULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:lantern}[hanging=false,waterlogged=true] +x: x 0.2 -> 0.04999999999999999 */
    {296, 0, {0x3FE799999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FF5666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:lantern}[hanging=false,waterlogged=true] -x: x -0.2 -> -0.050000000000000044 */
    {296, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFD599999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FD0CCCCCCCCCCCDULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:lantern}[hanging=false,waterlogged=true] +z: z 0.2 -> 0.04999999999999999 */
    {296, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FE799999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF5666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:lantern}[hanging=false,waterlogged=true] -z: z -0.2 -> -0.050000000000000044 */
    {296, 0, {0xBFD2666666666666ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD4000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:lantern}[hanging=false,waterlogged=true] touch +x: x 0.5 -> 0.0 */
    {296, 0, {0xBFD26666D1C630D1ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD3FFFF94A03595ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:lantern}[hanging=false,waterlogged=true] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {296, 1, {0x3FC999999999999AULL, 0x3FE2000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:lantern}[hanging=false,waterlogged=true] tiny: y -1.0E-7 -> 0.0 */
    {296, 1, {0x3FC999999999999AULL, 0x3FE2000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:lantern}[hanging=false,waterlogged=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {296, 1, {0x3FC999999999999AULL, 0x3FF1000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:lantern}[hanging=false,waterlogged=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {295, 1, {0x3FC999999999999AULL, 0x3FE4000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4003666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:lantern}[hanging=true,waterlogged=true] fall: y -0.0784000015258789 -> 0.0 */
    {295, 1, {0x3FC999999999999AULL, 0x3FE4000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4003666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:lantern}[hanging=true,waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {295, 1, {0x3FC999999999999AULL, 0x3FE4000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4003666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:lantern}[hanging=true,waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {295, 1, {0x3FC999999999999AULL, 0x3FE4000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4003666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:lantern}[hanging=true,waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {295, 1, {0x3FC999999999999AULL, 0x3FE400006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40036666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:lantern}[hanging=true,waterlogged=true] fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {295, 1, {0x3FC999999999999AULL, 0x3FE3FFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4003666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:lantern}[hanging=true,waterlogged=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {295, 1, {0x3FC999999999999AULL, 0x3FE3FFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400366664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:lantern}[hanging=true,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {295, 1, {0x3FC999999999999AULL, 0x3FF2000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4007666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:lantern}[hanging=true,waterlogged=true] fall: y -1.0 -> -0.5 */
    {295, 1, {0x3FC999999999999AULL, 0xBFFBF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FAAE147AE147AE0ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:lantern}[hanging=true,waterlogged=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {295, 0, {0xBFD599999999999AULL, 0x3FB0000000000000ULL, 0x3FC999999999999AULL, 0x3FD0CCCCCCCCCCCDULL, 0x3FFDCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:lantern}[hanging=true,waterlogged=true] +x: x 0.2 -> 0.04999999999999999 */
    {295, 0, {0x3FE799999999999AULL, 0x3FB0000000000000ULL, 0x3FC999999999999AULL, 0x3FF5666666666666ULL, 0x3FFDCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:lantern}[hanging=true,waterlogged=true] -x: x -0.2 -> -0.050000000000000044 */
    {295, 2, {0x3FC999999999999AULL, 0x3FB0000000000000ULL, 0xBFD599999999999AULL, 0x3FE999999999999AULL, 0x3FFDCCCCCCCCCCCDULL, 0x3FD0CCCCCCCCCCCDULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:lantern}[hanging=true,waterlogged=true] +z: z 0.2 -> 0.04999999999999999 */
    {295, 2, {0x3FC999999999999AULL, 0x3FB0000000000000ULL, 0x3FE799999999999AULL, 0x3FE999999999999AULL, 0x3FFDCCCCCCCCCCCDULL, 0x3FF5666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:lantern}[hanging=true,waterlogged=true] -z: z -0.2 -> -0.050000000000000044 */
    {295, 0, {0xBFD2666666666666ULL, 0x3FB0000000000000ULL, 0x3FC999999999999AULL, 0x3FD4000000000000ULL, 0x3FFDCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:lantern}[hanging=true,waterlogged=true] touch +x: x 0.5 -> 0.0 */
    {295, 0, {0xBFD26666D1C630D1ULL, 0x3FB0000000000000ULL, 0x3FC999999999999AULL, 0x3FD3FFFF94A03595ULL, 0x3FFDCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:lantern}[hanging=true,waterlogged=true] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {295, 1, {0x3FC999999999999AULL, 0x3FE4000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4003666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:lantern}[hanging=true,waterlogged=true] tiny: y -1.0E-7 -> 0.0 */
    {295, 1, {0x3FC999999999999AULL, 0x3FE4000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4003666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:lantern}[hanging=true,waterlogged=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {295, 1, {0x3FC999999999999AULL, 0x3FF2000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4007666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:lantern}[hanging=true,waterlogged=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {0, 1, {0x3FC999999999999AULL, 0x3FE0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFF0000000000000ULL}, /* Block{minecraft:snow}[layers=1]: y -1.0 -> -1.0 */
    {7, 1, {0x3FC999999999999AULL, 0x3FD0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4000666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:snow}[layers=3] fall: y -0.0784000015258789 -> 0.0 */
    {7, 1, {0x3FC999999999999AULL, 0x3FD000006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4000666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:snow}[layers=3] fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {7, 1, {0x3FC999999999999AULL, 0x3FD000006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4000666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:snow}[layers=3] fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {7, 1, {0x3FC999999999999AULL, 0x3FD000006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4000666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:snow}[layers=3] fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {7, 1, {0x3FC999999999999AULL, 0x3FD00000D6BF94D6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40006666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:snow}[layers=3] fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {7, 1, {0x3FC999999999999AULL, 0x3FCFFFFF29406B2AULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4000666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:snow}[layers=3] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {7, 1, {0x3FC999999999999AULL, 0x3FCFFFFE5280D654ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400066664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:snow}[layers=3] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {7, 1, {0x3FC999999999999AULL, 0x3FE8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4004666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:snow}[layers=3] fall: y -1.0 -> -0.5 */
    {7, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:snow}[layers=3] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {7, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:snow}[layers=3] +x: x 0.2 -> 0.05 */
    {7, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:snow}[layers=3] -x: x -0.2 -> -0.050000000000000044 */
    {7, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:snow}[layers=3] +z: z 0.2 -> 0.05 */
    {7, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:snow}[layers=3] -z: z -0.2 -> -0.050000000000000044 */
    {7, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:snow}[layers=3] touch +x: x 0.5 -> 0.0 */
    {7, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:snow}[layers=3] eps +x: x 0.5 -> 1.0E-7 */
    {7, 1, {0x3FC999999999999AULL, 0x3FD0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4000666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:snow}[layers=3] tiny: y -1.0E-7 -> 0.0 */
    {7, 1, {0x3FC999999999999AULL, 0x3FD0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4000666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:snow}[layers=3] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {7, 1, {0x3FC999999999999AULL, 0x3FE8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4004666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:snow}[layers=3] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {74, 1, {0x3FC999999999999AULL, 0x3FEC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:snow}[layers=8] fall: y -0.0784000015258789 -> 0.0 */
    {74, 1, {0x3FC999999999999AULL, 0x3FEC000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:snow}[layers=8] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {74, 1, {0x3FC999999999999AULL, 0x3FEC000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:snow}[layers=8] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {74, 1, {0x3FC999999999999AULL, 0x3FEC000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:snow}[layers=8] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {74, 1, {0x3FC999999999999AULL, 0x3FEC00006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40056666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:snow}[layers=8] fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {74, 1, {0x3FC999999999999AULL, 0x3FEBFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:snow}[layers=8] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {74, 1, {0x3FC999999999999AULL, 0x3FEBFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400566664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:snow}[layers=8] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {74, 1, {0x3FC999999999999AULL, 0x3FF6000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4009666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:snow}[layers=8] fall: y -1.0 -> -0.5 */
    {74, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:snow}[layers=8] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {74, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:snow}[layers=8] +x: x 0.2 -> 0.05 */
    {74, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:snow}[layers=8] -x: x -0.2 -> -0.050000000000000044 */
    {74, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:snow}[layers=8] +z: z 0.2 -> 0.05 */
    {74, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:snow}[layers=8] -z: z -0.2 -> -0.050000000000000044 */
    {74, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:snow}[layers=8] touch +x: x 0.5 -> 0.0 */
    {74, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:snow}[layers=8] eps +x: x 0.5 -> 1.0E-7 */
    {74, 1, {0x3FC999999999999AULL, 0x3FEC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:snow}[layers=8] tiny: y -1.0E-7 -> 0.0 */
    {74, 1, {0x3FC999999999999AULL, 0x3FEC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:snow}[layers=8] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {74, 1, {0x3FC999999999999AULL, 0x3FF6000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4009666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:snow}[layers=8] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {74, 1, {0x3FC999999999999AULL, 0x3FEC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:soul_sand} fall: y -0.0784000015258789 -> 0.0 */
    {74, 1, {0x3FC999999999999AULL, 0x3FEC000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:soul_sand} fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {74, 1, {0x3FC999999999999AULL, 0x3FEC000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:soul_sand} fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {74, 1, {0x3FC999999999999AULL, 0x3FEC000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:soul_sand} fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {74, 1, {0x3FC999999999999AULL, 0x3FEC00006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40056666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:soul_sand} fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {74, 1, {0x3FC999999999999AULL, 0x3FEBFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:soul_sand} fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {74, 1, {0x3FC999999999999AULL, 0x3FEBFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400566664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:soul_sand} fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {74, 1, {0x3FC999999999999AULL, 0x3FF6000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4009666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:soul_sand} fall: y -1.0 -> -0.5 */
    {74, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:soul_sand} jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {74, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:soul_sand} +x: x 0.2 -> 0.05 */
    {74, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:soul_sand} -x: x -0.2 -> -0.050000000000000044 */
    {74, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:soul_sand} +z: z 0.2 -> 0.05 */
    {74, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:soul_sand} -z: z -0.2 -> -0.050000000000000044 */
    {74, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:soul_sand} touch +x: x 0.5 -> 0.0 */
    {74, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:soul_sand} eps +x: x 0.5 -> 1.0E-7 */
    {74, 1, {0x3FC999999999999AULL, 0x3FEC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:soul_sand} tiny: y -1.0E-7 -> 0.0 */
    {74, 1, {0x3FC999999999999AULL, 0x3FEC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:soul_sand} tiny-: y -9.999999999999998E-8 -> 0.0 */
    {74, 1, {0x3FC999999999999AULL, 0x3FF6000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4009666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:soul_sand} tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {75, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:honey_block} fall: y -0.0784000015258789 -> 0.0 */
    {75, 1, {0x3FC999999999999AULL, 0x3FEE000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:honey_block} fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {75, 1, {0x3FC999999999999AULL, 0x3FEE000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:honey_block} fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {75, 1, {0x3FC999999999999AULL, 0x3FEE000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:honey_block} fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {75, 1, {0x3FC999999999999AULL, 0x3FEE00006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:honey_block} fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {75, 1, {0x3FC999999999999AULL, 0x3FEDFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:honey_block} fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {75, 1, {0x3FC999999999999AULL, 0x3FEDFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E6664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:honey_block} fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {75, 1, {0x3FC999999999999AULL, 0x3FF7000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4009E66666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:honey_block} fall: y -1.0 -> -0.5 */
    {75, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:honey_block} jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {75, 0, {0xBFE2CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3F89999999999998ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:honey_block} +x: x 0.2 -> 0.05 */
    {75, 0, {0x3FEF99999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FF9666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:honey_block} -x: x -0.2 -> -0.050000000000000044 */
    {75, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE2CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3F89999999999998ULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:honey_block} +z: z 0.2 -> 0.05 */
    {75, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FEF99999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF9666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:honey_block} -z: z -0.2 -> -0.050000000000000044 */
    {75, 0, {0xBFE1333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FB0000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:honey_block} touch +x: x 0.5 -> 0.0 */
    {75, 0, {0xBFE1333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FAFFFFCA501ACA8ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:honey_block} eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {75, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:honey_block} tiny: y -1.0E-7 -> 0.0 */
    {75, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:honey_block} tiny-: y -9.999999999999998E-8 -> 0.0 */
    {75, 1, {0x3FC999999999999AULL, 0x3FF7000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4009E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:honey_block} tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {64, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:farmland}[moisture=0] fall: y -0.0784000015258789 -> 0.0 */
    {64, 1, {0x3FC999999999999AULL, 0x3FEE000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:farmland}[moisture=0] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {64, 1, {0x3FC999999999999AULL, 0x3FEE000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:farmland}[moisture=0] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {64, 1, {0x3FC999999999999AULL, 0x3FEE000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:farmland}[moisture=0] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {64, 1, {0x3FC999999999999AULL, 0x3FEE00006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:farmland}[moisture=0] fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {64, 1, {0x3FC999999999999AULL, 0x3FEDFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:farmland}[moisture=0] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {64, 1, {0x3FC999999999999AULL, 0x3FEDFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E6664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:farmland}[moisture=0] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {64, 1, {0x3FC999999999999AULL, 0x3FF7000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4009E66666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:farmland}[moisture=0] fall: y -1.0 -> -0.5 */
    {64, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:farmland}[moisture=0] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {64, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:farmland}[moisture=0] +x: x 0.2 -> 0.05 */
    {64, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:farmland}[moisture=0] -x: x -0.2 -> -0.050000000000000044 */
    {64, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:farmland}[moisture=0] +z: z 0.2 -> 0.05 */
    {64, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:farmland}[moisture=0] -z: z -0.2 -> -0.050000000000000044 */
    {64, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:farmland}[moisture=0] touch +x: x 0.5 -> 0.0 */
    {64, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:farmland}[moisture=0] eps +x: x 0.5 -> 1.0E-7 */
    {64, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:farmland}[moisture=0] tiny: y -1.0E-7 -> 0.0 */
    {64, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:farmland}[moisture=0] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {64, 1, {0x3FC999999999999AULL, 0x3FF7000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4009E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:farmland}[moisture=0] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {64, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:dirt_path} fall: y -0.0784000015258789 -> 0.0 */
    {64, 1, {0x3FC999999999999AULL, 0x3FEE000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:dirt_path} fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {64, 1, {0x3FC999999999999AULL, 0x3FEE000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:dirt_path} fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {64, 1, {0x3FC999999999999AULL, 0x3FEE000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:dirt_path} fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {64, 1, {0x3FC999999999999AULL, 0x3FEE00006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:dirt_path} fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {64, 1, {0x3FC999999999999AULL, 0x3FEDFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:dirt_path} fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {64, 1, {0x3FC999999999999AULL, 0x3FEDFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E6664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:dirt_path} fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {64, 1, {0x3FC999999999999AULL, 0x3FF7000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4009E66666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:dirt_path} fall: y -1.0 -> -0.5 */
    {64, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:dirt_path} jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {64, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:dirt_path} +x: x 0.2 -> 0.05 */
    {64, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:dirt_path} -x: x -0.2 -> -0.050000000000000044 */
    {64, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:dirt_path} +z: z 0.2 -> 0.05 */
    {64, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:dirt_path} -z: z -0.2 -> -0.050000000000000044 */
    {64, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:dirt_path} touch +x: x 0.5 -> 0.0 */
    {64, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:dirt_path} eps +x: x 0.5 -> 1.0E-7 */
    {64, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:dirt_path} tiny: y -1.0E-7 -> 0.0 */
    {64, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:dirt_path} tiny-: y -9.999999999999998E-8 -> 0.0 */
    {64, 1, {0x3FC999999999999AULL, 0x3FF7000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4009E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:dirt_path} tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {190, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:hopper}[enabled=true,facing=down] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {190, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:hopper}[enabled=true,facing=down] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {190, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:hopper}[enabled=true,facing=down] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {190, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:hopper}[enabled=true,facing=down] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {190, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:hopper}[enabled=true,facing=down] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {190, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:hopper}[enabled=true,facing=down] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {190, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:hopper}[enabled=true,facing=down] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {190, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFEA000000000000ULL}, /* Block{minecraft:hopper}[enabled=true,facing=down] fall: y -1.0 -> -0.8125 */
    {190, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:hopper}[enabled=true,facing=down] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {190, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:hopper}[enabled=true,facing=down] +x: x 0.2 -> 0.05 */
    {190, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:hopper}[enabled=true,facing=down] -x: x -0.2 -> -0.050000000000000044 */
    {190, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:hopper}[enabled=true,facing=down] +z: z 0.2 -> 0.05 */
    {190, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:hopper}[enabled=true,facing=down] -z: z -0.2 -> -0.050000000000000044 */
    {190, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:hopper}[enabled=true,facing=down] touch +x: x 0.5 -> 0.0 */
    {190, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:hopper}[enabled=true,facing=down] eps +x: x 0.5 -> 1.0E-7 */
    {190, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0xBE7AD7F29ABCAF48ULL}, /* Block{minecraft:hopper}[enabled=true,facing=down] tiny: y -1.0E-7 -> -1.0E-7 */
    {190, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:hopper}[enabled=true,facing=down] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {190, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:hopper}[enabled=true,facing=down] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {153, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:cauldron} fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {153, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:cauldron} fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {153, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:cauldron} fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {153, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:cauldron} fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {153, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:cauldron} fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {153, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:cauldron} fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {153, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:cauldron} fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {153, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFF0000000000000ULL}, /* Block{minecraft:cauldron} fall: y -1.0 -> -1.0 */
    {153, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3FC947AE147AE148ULL}, /* Block{minecraft:cauldron} jump: y 0.41999998688697815 -> 0.1975 */
    {153, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:cauldron} +x: x 0.2 -> 0.05 */
    {153, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:cauldron} -x: x -0.2 -> -0.050000000000000044 */
    {153, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:cauldron} +z: z 0.2 -> 0.05 */
    {153, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:cauldron} -z: z -0.2 -> -0.050000000000000044 */
    {153, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:cauldron} touch +x: x 0.5 -> 0.0 */
    {153, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:cauldron} eps +x: x 0.5 -> 1.0E-7 */
    {153, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0xBE7AD7F29ABCAF48ULL}, /* Block{minecraft:cauldron} tiny: y -1.0E-7 -> -1.0E-7 */
    {153, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:cauldron} tiny-: y -9.999999999999998E-8 -> 0.0 */
    {153, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:cauldron} tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {188, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:anvil}[facing=north] fall: y -0.0784000015258789 -> 0.0 */
    {188, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:anvil}[facing=north] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {188, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:anvil}[facing=north] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {188, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:anvil}[facing=north] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {188, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:anvil}[facing=north] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {188, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:anvil}[facing=north] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {188, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:anvil}[facing=north] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {188, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:anvil}[facing=north] fall: y -1.0 -> -0.5 */
    {188, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:anvil}[facing=north] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {188, 0, {0xBFE0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FB3333333333333ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:anvil}[facing=north] +x: x 0.2 -> 0.05 */
    {188, 0, {0x3FED99999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FF8666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:anvil}[facing=north] -x: x -0.2 -> -0.050000000000000044 */
    {188, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:anvil}[facing=north] +z: z 0.2 -> 0.05 */
    {188, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:anvil}[facing=north] -z: z -0.2 -> -0.050000000000000044 */
    {188, 0, {0xBFDE666666666666ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FC0000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:anvil}[facing=north] touch +x: x 0.5 -> 0.0 */
    {188, 0, {0xBFDE6666D1C630D1ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FBFFFFE5280D654ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:anvil}[facing=north] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {188, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:anvil}[facing=north] tiny: y -1.0E-7 -> 0.0 */
    {188, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:anvil}[facing=north] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {188, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:anvil}[facing=north] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {298, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:composter}[level=0] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {298, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:composter}[level=0] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {298, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:composter}[level=0] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {298, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:composter}[level=0] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {298, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:composter}[level=0] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {298, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:composter}[level=0] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {298, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:composter}[level=0] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {298, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFF0000000000000ULL}, /* Block{minecraft:composter}[level=0] fall: y -1.0 -> -1.0 */
    {298, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:composter}[level=0] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {298, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:composter}[level=0] +x: x 0.2 -> 0.05 */
    {298, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:composter}[level=0] -x: x -0.2 -> -0.050000000000000044 */
    {298, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:composter}[level=0] +z: z 0.2 -> 0.05 */
    {298, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:composter}[level=0] -z: z -0.2 -> -0.050000000000000044 */
    {298, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:composter}[level=0] touch +x: x 0.5 -> 0.0 */
    {298, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:composter}[level=0] eps +x: x 0.5 -> 1.0E-7 */
    {298, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0xBE7AD7F29ABCAF48ULL}, /* Block{minecraft:composter}[level=0] tiny: y -1.0E-7 -> -1.0E-7 */
    {298, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:composter}[level=0] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {298, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:composter}[level=0] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {284, 1, {0x3FC999999999999AULL, 0x3FEC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:lectern}[facing=north,has_book=true,powered=true] fall: y -0.0784000015258789 -> 0.0 */
    {284, 1, {0x3FC999999999999AULL, 0x3FEC000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:lectern}[facing=north,has_book=true,powered=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {284, 1, {0x3FC999999999999AULL, 0x3FEC000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:lectern}[facing=north,has_book=true,powered=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {284, 1, {0x3FC999999999999AULL, 0x3FEC000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:lectern}[facing=north,has_book=true,powered=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {284, 1, {0x3FC999999999999AULL, 0x3FEC00006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40056666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:lectern}[facing=north,has_book=true,powered=true] fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {284, 1, {0x3FC999999999999AULL, 0x3FEBFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:lectern}[facing=north,has_book=true,powered=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {284, 1, {0x3FC999999999999AULL, 0x3FEBFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400566664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:lectern}[facing=north,has_book=true,powered=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {284, 1, {0x3FC999999999999AULL, 0x3FF6000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4009666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:lectern}[facing=north,has_book=true,powered=true] fall: y -1.0 -> -0.5 */
    {284, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:lectern}[facing=north,has_book=true,powered=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {284, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:lectern}[facing=north,has_book=true,powered=true] +x: x 0.2 -> 0.05 */
    {284, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:lectern}[facing=north,has_book=true,powered=true] -x: x -0.2 -> -0.050000000000000044 */
    {284, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:lectern}[facing=north,has_book=true,powered=true] +z: z 0.2 -> 0.05 */
    {284, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:lectern}[facing=north,has_book=true,powered=true] -z: z -0.2 -> -0.050000000000000044 */
    {284, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:lectern}[facing=north,has_book=true,powered=true] touch +x: x 0.5 -> 0.0 */
    {284, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:lectern}[facing=north,has_book=true,powered=true] eps +x: x 0.5 -> 1.0E-7 */
    {284, 1, {0x3FC999999999999AULL, 0x3FEC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:lectern}[facing=north,has_book=true,powered=true] tiny: y -1.0E-7 -> 0.0 */
    {284, 1, {0x3FC999999999999AULL, 0x3FEC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:lectern}[facing=north,has_book=true,powered=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {284, 1, {0x3FC999999999999AULL, 0x3FF6000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4009666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:lectern}[facing=north,has_book=true,powered=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {286, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:bell}[attachment=floor,facing=north,powered=true] fall: y -0.0784000015258789 -> 0.0 */
    {286, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:bell}[attachment=floor,facing=north,powered=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {286, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:bell}[attachment=floor,facing=north,powered=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {286, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:bell}[attachment=floor,facing=north,powered=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {286, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:bell}[attachment=floor,facing=north,powered=true] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {286, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:bell}[attachment=floor,facing=north,powered=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {286, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:bell}[attachment=floor,facing=north,powered=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {286, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:bell}[attachment=floor,facing=north,powered=true] fall: y -1.0 -> -0.5 */
    {286, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:bell}[attachment=floor,facing=north,powered=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {286, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:bell}[attachment=floor,facing=north,powered=true] +x: x 0.2 -> 0.05 */
    {286, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:bell}[attachment=floor,facing=north,powered=true] -x: x -0.2 -> -0.050000000000000044 */
    {286, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFD999999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FC999999999999AULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:bell}[attachment=floor,facing=north,powered=true] +z: z 0.2 -> 0.04999999999999999 */
    {286, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FE999999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF6666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:bell}[attachment=floor,facing=north,powered=true] -z: z -0.2 -> -0.050000000000000044 */
    {286, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:bell}[attachment=floor,facing=north,powered=true] touch +x: x 0.5 -> 0.0 */
    {286, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:bell}[attachment=floor,facing=north,powered=true] eps +x: x 0.5 -> 1.0E-7 */
    {286, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:bell}[attachment=floor,facing=north,powered=true] tiny: y -1.0E-7 -> 0.0 */
    {286, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:bell}[attachment=floor,facing=north,powered=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {286, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:bell}[attachment=floor,facing=north,powered=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {274, 1, {0xBFA9999999999998ULL, 0x3FF0000000000000ULL, 0xBFA9999999999998ULL, 0x3FE199999999999AULL, 0x4006666666666666ULL, 0x3FE199999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:bamboo}[age=0,leaves=none,stage=0] fall: y -0.0784000015258789 -> 0.0 */
    {274, 1, {0xBFA9999999999998ULL, 0x3FF000001AD7F29BULL, 0xBFA9999999999998ULL, 0x3FE199999999999AULL, 0x4006666673D25FB4ULL, 0x3FE199999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:bamboo}[age=0,leaves=none,stage=0] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {274, 1, {0xBFA9999999999998ULL, 0x3FF000001AD7F29BULL, 0xBFA9999999999998ULL, 0x3FE199999999999AULL, 0x4006666673D25FB4ULL, 0x3FE199999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:bamboo}[age=0,leaves=none,stage=0] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {274, 1, {0xBFA9999999999998ULL, 0x3FF000001AD7F29BULL, 0xBFA9999999999998ULL, 0x3FE199999999999AULL, 0x4006666673D25FB4ULL, 0x3FE199999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:bamboo}[age=0,leaves=none,stage=0] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {274, 1, {0xBFA9999999999998ULL, 0x3FF0000035AFE535ULL, 0xBFA9999999999998ULL, 0x3FE199999999999AULL, 0x40066666813E5901ULL, 0x3FE199999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:bamboo}[age=0,leaves=none,stage=0] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {274, 1, {0xBFA9999999999998ULL, 0x3FEFFFFFCA501ACBULL, 0xBFA9999999999998ULL, 0x3FE199999999999AULL, 0x4006666658FA6D19ULL, 0x3FE199999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:bamboo}[age=0,leaves=none,stage=0] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {274, 1, {0xBFA9999999999998ULL, 0x3FEFFFFF94A03595ULL, 0xBFA9999999999998ULL, 0x3FE199999999999AULL, 0x400666664B8E73CCULL, 0x3FE199999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:bamboo}[age=0,leaves=none,stage=0] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {274, 1, {0xBFA9999999999998ULL, 0x3FF8000000000000ULL, 0xBFA9999999999998ULL, 0x3FE199999999999AULL, 0x400A666666666666ULL, 0x3FE199999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:bamboo}[age=0,leaves=none,stage=0] fall: y -1.0 -> -0.5 */
    {274, 1, {0xBFA9999999999998ULL, 0xBFFCF5C28F5C28F6ULL, 0xBFA9999999999998ULL, 0x3FE199999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE199999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:bamboo}[age=0,leaves=none,stage=0] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {274, 0, {0xBFDF99999999999AULL, 0x0000000000000000ULL, 0xBFA9999999999998ULL, 0x3FBB333333333333ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE199999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:bamboo}[age=0,leaves=none,stage=0] +x: x 0.2 -> 0.05 */
    {274, 0, {0x3FD9333333333333ULL, 0x0000000000000000ULL, 0xBFA9999999999998ULL, 0x3FEFCCCCCCCCCCCDULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE199999999999AULL}, 0xBFC999999999999AULL, 0xBFA9999999999998ULL}, /* Block{minecraft:bamboo}[age=0,leaves=none,stage=0] -x: x -0.2 -> -0.04999999999999999 */
    {274, 2, {0xBFA9999999999998ULL, 0x0000000000000000ULL, 0xBFDF99999999999AULL, 0x3FE199999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FBB333333333333ULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:bamboo}[age=0,leaves=none,stage=0] +z: z 0.2 -> 0.05 */
    {274, 2, {0xBFA9999999999998ULL, 0x0000000000000000ULL, 0x3FD9333333333333ULL, 0x3FE199999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FEFCCCCCCCCCCCDULL}, 0xBFC999999999999AULL, 0xBFA9999999999998ULL}, /* Block{minecraft:bamboo}[age=0,leaves=none,stage=0] -z: z -0.2 -> -0.04999999999999999 */
    {274, 0, {0xBFDC666666666666ULL, 0x0000000000000000ULL, 0xBFA9999999999998ULL, 0x3FC4000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE199999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:bamboo}[age=0,leaves=none,stage=0] touch +x: x 0.5 -> 0.0 */
    {274, 0, {0xBFDC6666D1C630D1ULL, 0x0000000000000000ULL, 0xBFA9999999999998ULL, 0x3FC3FFFF29406B2AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE199999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:bamboo}[age=0,leaves=none,stage=0] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {274, 1, {0xBFA9999999999998ULL, 0x3FF0000000000000ULL, 0xBFA9999999999998ULL, 0x3FE199999999999AULL, 0x4006666666666666ULL, 0x3FE199999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:bamboo}[age=0,leaves=none,stage=0] tiny: y -1.0E-7 -> 0.0 */
    {274, 1, {0xBFA9999999999998ULL, 0x3FF0000000000000ULL, 0xBFA9999999999998ULL, 0x3FE199999999999AULL, 0x4006666666666666ULL, 0x3FE199999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:bamboo}[age=0,leaves=none,stage=0] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {274, 1, {0xBFA9999999999998ULL, 0x3FF8000000000000ULL, 0xBFA9999999999998ULL, 0x3FE199999999999AULL, 0x400A666666666666ULL, 0x3FE199999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:bamboo}[age=0,leaves=none,stage=0] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {330, 1, {0x3FB3333333333334ULL, 0x3FE6000000000000ULL, 0x3FB3333333333334ULL, 0x3FE599999999999AULL, 0x4003E66666666666ULL, 0x3FE599999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=up,waterlogged=true] fall: y -0.0784000015258789 -> 0.0 */
    {330, 1, {0x3FB3333333333334ULL, 0x3FE6000035AFE535ULL, 0x3FB3333333333334ULL, 0x3FE599999999999AULL, 0x4003E66673D25FB4ULL, 0x3FE599999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=up,waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {330, 1, {0x3FB3333333333334ULL, 0x3FE6000035AFE535ULL, 0x3FB3333333333334ULL, 0x3FE599999999999AULL, 0x4003E66673D25FB4ULL, 0x3FE599999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=up,waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {330, 1, {0x3FB3333333333334ULL, 0x3FE6000035AFE535ULL, 0x3FB3333333333334ULL, 0x3FE599999999999AULL, 0x4003E66673D25FB4ULL, 0x3FE599999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=up,waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {330, 1, {0x3FB3333333333334ULL, 0x3FE600006B5FCA6BULL, 0x3FB3333333333334ULL, 0x3FE599999999999AULL, 0x4003E666813E5901ULL, 0x3FE599999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=up,waterlogged=true] fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {330, 1, {0x3FB3333333333334ULL, 0x3FE5FFFFCA501ACBULL, 0x3FB3333333333334ULL, 0x3FE599999999999AULL, 0x4003E66658FA6D19ULL, 0x3FE599999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=up,waterlogged=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {330, 1, {0x3FB3333333333334ULL, 0x3FE5FFFF94A03595ULL, 0x3FB3333333333334ULL, 0x3FE599999999999AULL, 0x4003E6664B8E73CCULL, 0x3FE599999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=up,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {330, 1, {0x3FB3333333333334ULL, 0x3FF3000000000000ULL, 0x3FB3333333333334ULL, 0x3FE599999999999AULL, 0x4007E66666666666ULL, 0x3FE599999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=up,waterlogged=true] fall: y -1.0 -> -0.5 */
    {330, 1, {0x3FB3333333333334ULL, 0xBFFCF5C28F5C28F6ULL, 0x3FB3333333333334ULL, 0x3FE599999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE599999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=up,waterlogged=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {330, 0, {0xBFDD99999999999AULL, 0x0000000000000000ULL, 0x3FB3333333333334ULL, 0x3FC199999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE599999999999AULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=up,waterlogged=true] +x: x 0.2 -> 0.04999999999999999 */
    {330, 0, {0x3FE399999999999AULL, 0x0000000000000000ULL, 0x3FB3333333333334ULL, 0x3FF3666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE599999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=up,waterlogged=true] -x: x -0.2 -> -0.050000000000000044 */
    {330, 2, {0x3FB3333333333334ULL, 0x0000000000000000ULL, 0xBFDD99999999999AULL, 0x3FE599999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FC199999999999AULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=up,waterlogged=true] +z: z 0.2 -> 0.04999999999999999 */
    {330, 2, {0x3FB3333333333334ULL, 0x0000000000000000ULL, 0x3FE399999999999AULL, 0x3FE599999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF3666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=up,waterlogged=true] -z: z -0.2 -> -0.050000000000000044 */
    {330, 0, {0xBFDA666666666666ULL, 0x0000000000000000ULL, 0x3FB3333333333334ULL, 0x3FC8000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE599999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=up,waterlogged=true] touch +x: x 0.5 -> 0.0 */
    {330, 0, {0xBFDA6666D1C630D1ULL, 0x0000000000000000ULL, 0x3FB3333333333334ULL, 0x3FC7FFFF29406B2AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE599999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=up,waterlogged=true] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {330, 1, {0x3FB3333333333334ULL, 0x3FE6000000000000ULL, 0x3FB3333333333334ULL, 0x3FE599999999999AULL, 0x4003E66666666666ULL, 0x3FE599999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=up,waterlogged=true] tiny: y -1.0E-7 -> 0.0 */
    {330, 1, {0x3FB3333333333334ULL, 0x3FE6000000000000ULL, 0x3FB3333333333334ULL, 0x3FE599999999999AULL, 0x4003E66666666666ULL, 0x3FE599999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=up,waterlogged=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {330, 1, {0x3FB3333333333334ULL, 0x3FF3000000000000ULL, 0x3FB3333333333334ULL, 0x3FE599999999999AULL, 0x4007E66666666666ULL, 0x3FE599999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=up,waterlogged=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {154, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:end_portal_frame}[eye=true,facing=north] fall: y -0.0784000015258789 -> 0.0 */
    {154, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:end_portal_frame}[eye=true,facing=north] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {154, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:end_portal_frame}[eye=true,facing=north] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {154, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:end_portal_frame}[eye=true,facing=north] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {154, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:end_portal_frame}[eye=true,facing=north] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {154, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:end_portal_frame}[eye=true,facing=north] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {154, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:end_portal_frame}[eye=true,facing=north] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {154, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:end_portal_frame}[eye=true,facing=north] fall: y -1.0 -> -0.5 */
    {154, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:end_portal_frame}[eye=true,facing=north] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {154, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:end_portal_frame}[eye=true,facing=north] +x: x 0.2 -> 0.05 */
    {154, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:end_portal_frame}[eye=true,facing=north] -x: x -0.2 -> -0.050000000000000044 */
    {154, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:end_portal_frame}[eye=true,facing=north] +z: z 0.2 -> 0.05 */
    {154, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:end_portal_frame}[eye=true,facing=north] -z: z -0.2 -> -0.050000000000000044 */
    {154, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:end_portal_frame}[eye=true,facing=north] touch +x: x 0.5 -> 0.0 */
    {154, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:end_portal_frame}[eye=true,facing=north] eps +x: x 0.5 -> 1.0E-7 */
    {154, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:end_portal_frame}[eye=true,facing=north] tiny: y -1.0E-7 -> 0.0 */
    {154, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:end_portal_frame}[eye=true,facing=north] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {154, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:end_portal_frame}[eye=true,facing=north] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {59, 1, {0x3FC999999999999AULL, 0x3FEC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:chest}[facing=north,type=single,waterlogged=true] fall: y -0.0784000015258789 -> 0.0 */
    {59, 1, {0x3FC999999999999AULL, 0x3FEC000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:chest}[facing=north,type=single,waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {59, 1, {0x3FC999999999999AULL, 0x3FEC000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:chest}[facing=north,type=single,waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {59, 1, {0x3FC999999999999AULL, 0x3FEC000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:chest}[facing=north,type=single,waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {59, 1, {0x3FC999999999999AULL, 0x3FEC00006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40056666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:chest}[facing=north,type=single,waterlogged=true] fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {59, 1, {0x3FC999999999999AULL, 0x3FEBFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:chest}[facing=north,type=single,waterlogged=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {59, 1, {0x3FC999999999999AULL, 0x3FEBFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400566664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:chest}[facing=north,type=single,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {59, 1, {0x3FC999999999999AULL, 0x3FF6000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4009666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:chest}[facing=north,type=single,waterlogged=true] fall: y -1.0 -> -0.5 */
    {59, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:chest}[facing=north,type=single,waterlogged=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {59, 0, {0xBFE2CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3F89999999999998ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:chest}[facing=north,type=single,waterlogged=true] +x: x 0.2 -> 0.05 */
    {59, 0, {0x3FEF99999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FF9666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:chest}[facing=north,type=single,waterlogged=true] -x: x -0.2 -> -0.050000000000000044 */
    {59, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE2CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3F89999999999998ULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:chest}[facing=north,type=single,waterlogged=true] +z: z 0.2 -> 0.05 */
    {59, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FEF99999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF9666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:chest}[facing=north,type=single,waterlogged=true] -z: z -0.2 -> -0.050000000000000044 */
    {59, 0, {0xBFE1333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FB0000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:chest}[facing=north,type=single,waterlogged=true] touch +x: x 0.5 -> 0.0 */
    {59, 0, {0xBFE1333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FAFFFFCA501ACA8ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:chest}[facing=north,type=single,waterlogged=true] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {59, 1, {0x3FC999999999999AULL, 0x3FEC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:chest}[facing=north,type=single,waterlogged=true] tiny: y -1.0E-7 -> 0.0 */
    {59, 1, {0x3FC999999999999AULL, 0x3FEC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:chest}[facing=north,type=single,waterlogged=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {59, 1, {0x3FC999999999999AULL, 0x3FF6000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4009666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:chest}[facing=north,type=single,waterlogged=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {15, 1, {0x3FC999999999999AULL, 0x3FE8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4004666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:enchanting_table} fall: y -0.0784000015258789 -> 0.0 */
    {15, 1, {0x3FC999999999999AULL, 0x3FE8000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4004666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:enchanting_table} fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {15, 1, {0x3FC999999999999AULL, 0x3FE8000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4004666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:enchanting_table} fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {15, 1, {0x3FC999999999999AULL, 0x3FE8000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4004666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:enchanting_table} fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {15, 1, {0x3FC999999999999AULL, 0x3FE800006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40046666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:enchanting_table} fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {15, 1, {0x3FC999999999999AULL, 0x3FE7FFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4004666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:enchanting_table} fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {15, 1, {0x3FC999999999999AULL, 0x3FE7FFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400466664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:enchanting_table} fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {15, 1, {0x3FC999999999999AULL, 0x3FF4000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4008666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:enchanting_table} fall: y -1.0 -> -0.5 */
    {15, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:enchanting_table} jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {15, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:enchanting_table} +x: x 0.2 -> 0.05 */
    {15, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:enchanting_table} -x: x -0.2 -> -0.050000000000000044 */
    {15, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:enchanting_table} +z: z 0.2 -> 0.05 */
    {15, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:enchanting_table} -z: z -0.2 -> -0.050000000000000044 */
    {15, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:enchanting_table} touch +x: x 0.5 -> 0.0 */
    {15, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:enchanting_table} eps +x: x 0.5 -> 1.0E-7 */
    {15, 1, {0x3FC999999999999AULL, 0x3FE8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4004666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:enchanting_table} tiny: y -1.0E-7 -> 0.0 */
    {15, 1, {0x3FC999999999999AULL, 0x3FE8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4004666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:enchanting_table} tiny-: y -9.999999999999998E-8 -> 0.0 */
    {15, 1, {0x3FC999999999999AULL, 0x3FF4000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4008666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:enchanting_table} tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {152, 1, {0x3FC999999999999AULL, 0x3FEC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:brewing_stand}[has_bottle_0=true,has_bottle_1=true,has_bottle_2=true] fall: y -0.0784000015258789 -> 0.0 */
    {152, 1, {0x3FC999999999999AULL, 0x3FEC000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:brewing_stand}[has_bottle_0=true,has_bottle_1=true,has_bottle_2=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {152, 1, {0x3FC999999999999AULL, 0x3FEC000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:brewing_stand}[has_bottle_0=true,has_bottle_1=true,has_bottle_2=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {152, 1, {0x3FC999999999999AULL, 0x3FEC000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:brewing_stand}[has_bottle_0=true,has_bottle_1=true,has_bottle_2=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {152, 1, {0x3FC999999999999AULL, 0x3FEC00006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40056666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:brewing_stand}[has_bottle_0=true,has_bottle_1=true,has_bottle_2=true] fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {152, 1, {0x3FC999999999999AULL, 0x3FEBFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:brewing_stand}[has_bottle_0=true,has_bottle_1=true,has_bottle_2=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {152, 1, {0x3FC999999999999AULL, 0x3FEBFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400566664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:brewing_stand}[has_bottle_0=true,has_bottle_1=true,has_bottle_2=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {152, 1, {0x3FC999999999999AULL, 0x3FF6000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4009666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:brewing_stand}[has_bottle_0=true,has_bottle_1=true,has_bottle_2=true] fall: y -1.0 -> -0.5 */
    {152, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:brewing_stand}[has_bottle_0=true,has_bottle_1=true,has_bottle_2=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {152, 0, {0xBFE2CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3F89999999999998ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:brewing_stand}[has_bottle_0=true,has_bottle_1=true,has_bottle_2=true] +x: x 0.2 -> 0.05 */
    {152, 0, {0x3FEF99999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FF9666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:brewing_stand}[has_bottle_0=true,has_bottle_1=true,has_bottle_2=true] -x: x -0.2 -> -0.050000000000000044 */
    {152, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE2CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3F89999999999998ULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:brewing_stand}[has_bottle_0=true,has_bottle_1=true,has_bottle_2=true] +z: z 0.2 -> 0.05 */
    {152, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FEF99999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF9666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:brewing_stand}[has_bottle_0=true,has_bottle_1=true,has_bottle_2=true] -z: z -0.2 -> -0.050000000000000044 */
    {152, 0, {0xBFE1333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FB0000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:brewing_stand}[has_bottle_0=true,has_bottle_1=true,has_bottle_2=true] touch +x: x 0.5 -> 0.0 */
    {152, 0, {0xBFE1333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FAFFFFCA501ACA8ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:brewing_stand}[has_bottle_0=true,has_bottle_1=true,has_bottle_2=true] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {152, 1, {0x3FC999999999999AULL, 0x3FEC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:brewing_stand}[has_bottle_0=true,has_bottle_1=true,has_bottle_2=true] tiny: y -1.0E-7 -> 0.0 */
    {152, 1, {0x3FC999999999999AULL, 0x3FEC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:brewing_stand}[has_bottle_0=true,has_bottle_1=true,has_bottle_2=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {152, 1, {0x3FC999999999999AULL, 0x3FF6000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4009666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:brewing_stand}[has_bottle_0=true,has_bottle_1=true,has_bottle_2=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {72, 1, {0x3FC999999999999AULL, 0x3FD8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:daylight_detector}[inverted=true,power=0] fall: y -0.0784000015258789 -> 0.0 */
    {72, 1, {0x3FC999999999999AULL, 0x3FD800006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:daylight_detector}[inverted=true,power=0] fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {72, 1, {0x3FC999999999999AULL, 0x3FD800006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:daylight_detector}[inverted=true,power=0] fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {72, 1, {0x3FC999999999999AULL, 0x3FD800006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:daylight_detector}[inverted=true,power=0] fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {72, 1, {0x3FC999999999999AULL, 0x3FD80000D6BF94D6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40016666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:daylight_detector}[inverted=true,power=0] fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {72, 1, {0x3FC999999999999AULL, 0x3FD7FFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:daylight_detector}[inverted=true,power=0] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {72, 1, {0x3FC999999999999AULL, 0x3FD7FFFF29406B2AULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400166664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:daylight_detector}[inverted=true,power=0] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {72, 1, {0x3FC999999999999AULL, 0x3FEC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:daylight_detector}[inverted=true,power=0] fall: y -1.0 -> -0.5 */
    {72, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:daylight_detector}[inverted=true,power=0] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {72, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:daylight_detector}[inverted=true,power=0] +x: x 0.2 -> 0.05 */
    {72, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:daylight_detector}[inverted=true,power=0] -x: x -0.2 -> -0.050000000000000044 */
    {72, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:daylight_detector}[inverted=true,power=0] +z: z 0.2 -> 0.05 */
    {72, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:daylight_detector}[inverted=true,power=0] -z: z -0.2 -> -0.050000000000000044 */
    {72, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:daylight_detector}[inverted=true,power=0] touch +x: x 0.5 -> 0.0 */
    {72, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:daylight_detector}[inverted=true,power=0] eps +x: x 0.5 -> 1.0E-7 */
    {72, 1, {0x3FC999999999999AULL, 0x3FD8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:daylight_detector}[inverted=true,power=0] tiny: y -1.0E-7 -> 0.0 */
    {72, 1, {0x3FC999999999999AULL, 0x3FD8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:daylight_detector}[inverted=true,power=0] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {72, 1, {0x3FC999999999999AULL, 0x3FEC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:daylight_detector}[inverted=true,power=0] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {75, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:cactus}[age=0] fall: y -0.0784000015258789 -> 0.0 */
    {75, 1, {0x3FC999999999999AULL, 0x3FEE000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:cactus}[age=0] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {75, 1, {0x3FC999999999999AULL, 0x3FEE000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:cactus}[age=0] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {75, 1, {0x3FC999999999999AULL, 0x3FEE000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:cactus}[age=0] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {75, 1, {0x3FC999999999999AULL, 0x3FEE00006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:cactus}[age=0] fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {75, 1, {0x3FC999999999999AULL, 0x3FEDFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:cactus}[age=0] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {75, 1, {0x3FC999999999999AULL, 0x3FEDFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E6664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:cactus}[age=0] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {75, 1, {0x3FC999999999999AULL, 0x3FF7000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4009E66666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:cactus}[age=0] fall: y -1.0 -> -0.5 */
    {75, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:cactus}[age=0] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {75, 0, {0xBFE2CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3F89999999999998ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:cactus}[age=0] +x: x 0.2 -> 0.05 */
    {75, 0, {0x3FEF99999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FF9666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:cactus}[age=0] -x: x -0.2 -> -0.050000000000000044 */
    {75, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE2CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3F89999999999998ULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:cactus}[age=0] +z: z 0.2 -> 0.05 */
    {75, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FEF99999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF9666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:cactus}[age=0] -z: z -0.2 -> -0.050000000000000044 */
    {75, 0, {0xBFE1333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FB0000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:cactus}[age=0] touch +x: x 0.5 -> 0.0 */
    {75, 0, {0xBFE1333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FAFFFFCA501ACA8ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:cactus}[age=0] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {75, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:cactus}[age=0] tiny: y -1.0E-7 -> 0.0 */
    {75, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:cactus}[age=0] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {75, 1, {0x3FC999999999999AULL, 0x3FF7000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4009E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:cactus}[age=0] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {66, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FF34CCCCCCCCCCDULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_door}[facing=north,half=lower,hinge=left,open=false,powered=true] fall: y -0.0784000015258789 -> 0.0 */
    {66, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FF34CCCCCCCCCCDULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_door}[facing=north,half=lower,hinge=left,open=false,powered=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {66, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FF34CCCCCCCCCCDULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_door}[facing=north,half=lower,hinge=left,open=false,powered=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {66, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FF34CCCCCCCCCCDULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:oak_door}[facing=north,half=lower,hinge=left,open=false,powered=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {66, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FF34CCCCCCCCCCDULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:oak_door}[facing=north,half=lower,hinge=left,open=false,powered=true] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {66, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FF34CCCCCCCCCCDULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:oak_door}[facing=north,half=lower,hinge=left,open=false,powered=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {66, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FF34CCCCCCCCCCDULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:oak_door}[facing=north,half=lower,hinge=left,open=false,powered=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {66, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FF34CCCCCCCCCCDULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:oak_door}[facing=north,half=lower,hinge=left,open=false,powered=true] fall: y -1.0 -> -0.5 */
    {66, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FF34CCCCCCCCCCDULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:oak_door}[facing=north,half=lower,hinge=left,open=false,powered=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {66, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FE3666666666666ULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF34CCCCCCCCCCDULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:oak_door}[facing=north,half=lower,hinge=left,open=false,powered=true] +x: x 0.2 -> 0.05 */
    {66, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FE3666666666666ULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF34CCCCCCCCCCDULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_door}[facing=north,half=lower,hinge=left,open=false,powered=true] -x: x -0.2 -> -0.050000000000000044 */
    {66, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FC4CCCCCCCCCCCCULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE8666666666666ULL}, 0x3FC999999999999AULL, 0x3FA99999999999A0ULL}, /* Block{minecraft:oak_door}[facing=north,half=lower,hinge=left,open=false,powered=true] +z: z 0.2 -> 0.050000000000000044 */
    {66, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_door}[facing=north,half=lower,hinge=left,open=false,powered=true] -z: z -0.2 -> -0.050000000000000044 */
    {66, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FE3666666666666ULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF34CCCCCCCCCCDULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_door}[facing=north,half=lower,hinge=left,open=false,powered=true] touch +x: x 0.5 -> 0.0 */
    {66, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FE3666666666666ULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF34CCCCCCCCCCDULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:oak_door}[facing=north,half=lower,hinge=left,open=false,powered=true] eps +x: x 0.5 -> 1.0E-7 */
    {66, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FF34CCCCCCCCCCDULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_door}[facing=north,half=lower,hinge=left,open=false,powered=true] tiny: y -1.0E-7 -> 0.0 */
    {66, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FF34CCCCCCCCCCDULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_door}[facing=north,half=lower,hinge=left,open=false,powered=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {66, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FF34CCCCCCCCCCDULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:oak_door}[facing=north,half=lower,hinge=left,open=false,powered=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {100, 1, {0x3FC999999999999AULL, 0x3FC8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FFFCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=false,powered=true,waterlogged=true] fall: y -0.0784000015258789 -> 0.0 */
    {100, 1, {0x3FC999999999999AULL, 0x3FC80000D6BF94D6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FFFCCCCE7A4BF68ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=false,powered=true,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {100, 1, {0x3FC999999999999AULL, 0x3FC80000D6BF94D6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FFFCCCCE7A4BF68ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=false,powered=true,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {100, 1, {0x3FC999999999999AULL, 0x3FC80000D6BF94D6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FFFCCCCE7A4BF68ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=false,powered=true,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {100, 1, {0x3FC999999999999AULL, 0x3FC80001AD7F29ACULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FFFCCCD027CB202ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=false,powered=true,waterlogged=true] fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {100, 1, {0x3FC999999999999AULL, 0x3FC7FFFF29406B2AULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FFFCCCCB1F4DA32ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=false,powered=true,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {100, 1, {0x3FC999999999999AULL, 0x3FC7FFFE5280D654ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FFFCCCC971CE798ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=false,powered=true,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {100, 1, {0x3FC999999999999AULL, 0x3FE6000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4003E66666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=false,powered=true,waterlogged=true] fall: y -1.0 -> -0.5 */
    {100, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=false,powered=true,waterlogged=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {100, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=false,powered=true,waterlogged=true] +x: x 0.2 -> 0.05 */
    {100, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=false,powered=true,waterlogged=true] -x: x -0.2 -> -0.050000000000000044 */
    {100, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=false,powered=true,waterlogged=true] +z: z 0.2 -> 0.05 */
    {100, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=false,powered=true,waterlogged=true] -z: z -0.2 -> -0.050000000000000044 */
    {100, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=false,powered=true,waterlogged=true] touch +x: x 0.5 -> 0.0 */
    {100, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=false,powered=true,waterlogged=true] eps +x: x 0.5 -> 1.0E-7 */
    {100, 1, {0x3FC999999999999AULL, 0x3FC8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FFFCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=false,powered=true,waterlogged=true] tiny: y -1.0E-7 -> 0.0 */
    {100, 1, {0x3FC999999999999AULL, 0x3FC8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FFFCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=false,powered=true,waterlogged=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {100, 1, {0x3FC999999999999AULL, 0x3FE6000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4003E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=false,powered=true,waterlogged=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {66, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FF34CCCCCCCCCCDULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:ladder}[facing=north,waterlogged=true] fall: y -0.0784000015258789 -> 0.0 */
    {66, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FF34CCCCCCCCCCDULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:ladder}[facing=north,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {66, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FF34CCCCCCCCCCDULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:ladder}[facing=north,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {66, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FF34CCCCCCCCCCDULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:ladder}[facing=north,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {66, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FF34CCCCCCCCCCDULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:ladder}[facing=north,waterlogged=true] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {66, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FF34CCCCCCCCCCDULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:ladder}[facing=north,waterlogged=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {66, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FF34CCCCCCCCCCDULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:ladder}[facing=north,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {66, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FF34CCCCCCCCCCDULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:ladder}[facing=north,waterlogged=true] fall: y -1.0 -> -0.5 */
    {66, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FF34CCCCCCCCCCDULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:ladder}[facing=north,waterlogged=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {66, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FE3666666666666ULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF34CCCCCCCCCCDULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:ladder}[facing=north,waterlogged=true] +x: x 0.2 -> 0.05 */
    {66, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FE3666666666666ULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF34CCCCCCCCCCDULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:ladder}[facing=north,waterlogged=true] -x: x -0.2 -> -0.050000000000000044 */
    {66, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FC4CCCCCCCCCCCCULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE8666666666666ULL}, 0x3FC999999999999AULL, 0x3FA99999999999A0ULL}, /* Block{minecraft:ladder}[facing=north,waterlogged=true] +z: z 0.2 -> 0.050000000000000044 */
    {66, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:ladder}[facing=north,waterlogged=true] -z: z -0.2 -> -0.050000000000000044 */
    {66, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FE3666666666666ULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF34CCCCCCCCCCDULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:ladder}[facing=north,waterlogged=true] touch +x: x 0.5 -> 0.0 */
    {66, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FE3666666666666ULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF34CCCCCCCCCCDULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:ladder}[facing=north,waterlogged=true] eps +x: x 0.5 -> 1.0E-7 */
    {66, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FF34CCCCCCCCCCDULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:ladder}[facing=north,waterlogged=true] tiny: y -1.0E-7 -> 0.0 */
    {66, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FF34CCCCCCCCCCDULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:ladder}[facing=north,waterlogged=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {66, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FE3666666666666ULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FF34CCCCCCCCCCDULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:ladder}[facing=north,waterlogged=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {195, 1, {0x3FC999999999999AULL, 0x3FB0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FFDCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:white_carpet} fall: y -0.0784000015258789 -> 0.0 */
    {195, 1, {0x3FC999999999999AULL, 0x3FB00001AD7F29ACULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FFDCCCCE7A4BF68ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:white_carpet} fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {195, 1, {0x3FC999999999999AULL, 0x3FB00001AD7F29ACULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FFDCCCCE7A4BF68ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:white_carpet} fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {195, 1, {0x3FC999999999999AULL, 0x3FB00001AD7F29ACULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FFDCCCCE7A4BF68ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:white_carpet} fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {195, 1, {0x3FC999999999999AULL, 0x3FB000035AFE5358ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FFDCCCD027CB202ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:white_carpet} fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {195, 1, {0x3FC999999999999AULL, 0x3FAFFFFCA501ACA8ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FFDCCCCB1F4DA32ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:white_carpet} fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {195, 1, {0x3FC999999999999AULL, 0x3FAFFFF94A035951ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FFDCCCC971CE798ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:white_carpet} fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {195, 1, {0x3FC999999999999AULL, 0x3FE2000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002E66666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:white_carpet} fall: y -1.0 -> -0.5 */
    {195, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:white_carpet} jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {195, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:white_carpet} +x: x 0.2 -> 0.05 */
    {195, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:white_carpet} -x: x -0.2 -> -0.050000000000000044 */
    {195, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:white_carpet} +z: z 0.2 -> 0.05 */
    {195, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:white_carpet} -z: z -0.2 -> -0.050000000000000044 */
    {195, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:white_carpet} touch +x: x 0.5 -> 0.0 */
    {195, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:white_carpet} eps +x: x 0.5 -> 1.0E-7 */
    {195, 1, {0x3FC999999999999AULL, 0x3FB0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FFDCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:white_carpet} tiny: y -1.0E-7 -> 0.0 */
    {195, 1, {0x3FC999999999999AULL, 0x3FB0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FFDCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:white_carpet} tiny-: y -9.999999999999998E-8 -> 0.0 */
    {195, 1, {0x3FC999999999999AULL, 0x3FE2000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:white_carpet} tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {275, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:scaffolding}[bottom=false,distance=0,waterlogged=true] fall: y -0.0784000015258789 -> 0.0 */
    {275, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:scaffolding}[bottom=false,distance=0,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {275, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:scaffolding}[bottom=false,distance=0,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {275, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:scaffolding}[bottom=false,distance=0,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {275, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:scaffolding}[bottom=false,distance=0,waterlogged=true] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {275, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:scaffolding}[bottom=false,distance=0,waterlogged=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {275, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:scaffolding}[bottom=false,distance=0,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {275, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:scaffolding}[bottom=false,distance=0,waterlogged=true] fall: y -1.0 -> -0.5 */
    {275, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3FDAE147A0000000ULL}, /* Block{minecraft:scaffolding}[bottom=false,distance=0,waterlogged=true] jump: y 0.41999998688697815 -> 0.41999998688697815 */
    {275, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:scaffolding}[bottom=false,distance=0,waterlogged=true] +x: x 0.2 -> 0.05 */
    {275, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:scaffolding}[bottom=false,distance=0,waterlogged=true] -x: x -0.2 -> -0.050000000000000044 */
    {275, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:scaffolding}[bottom=false,distance=0,waterlogged=true] +z: z 0.2 -> 0.05 */
    {275, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:scaffolding}[bottom=false,distance=0,waterlogged=true] -z: z -0.2 -> -0.050000000000000044 */
    {275, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:scaffolding}[bottom=false,distance=0,waterlogged=true] touch +x: x 0.5 -> 0.0 */
    {275, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:scaffolding}[bottom=false,distance=0,waterlogged=true] eps +x: x 0.5 -> 1.0E-7 */
    {275, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:scaffolding}[bottom=false,distance=0,waterlogged=true] tiny: y -1.0E-7 -> 0.0 */
    {275, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:scaffolding}[bottom=false,distance=0,waterlogged=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {275, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:scaffolding}[bottom=false,distance=0,waterlogged=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {0, 1, {0x3FC999999999999AULL, 0x3FE0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4002666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFF0000000000000ULL}, /* Block{minecraft:air}: y -1.0 -> -1.0 */
    {276, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:grindstone}[face=floor,facing=north] fall: y -0.0784000015258789 -> 0.0 */
    {276, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:grindstone}[face=floor,facing=north] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {276, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:grindstone}[face=floor,facing=north] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {276, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:grindstone}[face=floor,facing=north] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {276, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:grindstone}[face=floor,facing=north] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {276, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:grindstone}[face=floor,facing=north] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {276, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:grindstone}[face=floor,facing=north] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {276, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:grindstone}[face=floor,facing=north] fall: y -1.0 -> -0.5 */
    {276, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:grindstone}[face=floor,facing=north] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {276, 0, {0xBFE0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FB3333333333333ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:grindstone}[face=floor,facing=north] +x: x 0.2 -> 0.05 */
    {276, 0, {0x3FED99999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FF8666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:grindstone}[face=floor,facing=north] -x: x -0.2 -> -0.050000000000000044 */
    {276, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FB3333333333333ULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:grindstone}[face=floor,facing=north] +z: z 0.2 -> 0.05 */
    {276, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FED99999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF8666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:grindstone}[face=floor,facing=north] -z: z -0.2 -> -0.050000000000000044 */
    {276, 0, {0xBFDE666666666666ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FC0000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:grindstone}[face=floor,facing=north] touch +x: x 0.5 -> 0.0 */
    {276, 0, {0xBFDE6666D1C630D1ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FBFFFFE5280D654ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:grindstone}[face=floor,facing=north] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {276, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:grindstone}[face=floor,facing=north] tiny: y -1.0E-7 -> 0.0 */
    {276, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:grindstone}[face=floor,facing=north] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {276, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:grindstone}[face=floor,facing=north] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {297, 1, {0x3FC999999999999AULL, 0x3FDC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:campfire}[facing=north,lit=true,signal_fire=true,waterlogged=true] fall: y -0.0784000015258789 -> 0.0 */
    {297, 1, {0x3FC999999999999AULL, 0x3FDC00006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:campfire}[facing=north,lit=true,signal_fire=true,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {297, 1, {0x3FC999999999999AULL, 0x3FDC00006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:campfire}[facing=north,lit=true,signal_fire=true,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {297, 1, {0x3FC999999999999AULL, 0x3FDC00006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:campfire}[facing=north,lit=true,signal_fire=true,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {297, 1, {0x3FC999999999999AULL, 0x3FDC0000D6BF94D6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:campfire}[facing=north,lit=true,signal_fire=true,waterlogged=true] fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {297, 1, {0x3FC999999999999AULL, 0x3FDBFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:campfire}[facing=north,lit=true,signal_fire=true,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {297, 1, {0x3FC999999999999AULL, 0x3FDBFFFF29406B2AULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E6664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:campfire}[facing=north,lit=true,signal_fire=true,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {297, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:campfire}[facing=north,lit=true,signal_fire=true,waterlogged=true] fall: y -1.0 -> -0.5 */
    {297, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:campfire}[facing=north,lit=true,signal_fire=true,waterlogged=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {297, 0, {0xBFE4CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:campfire}[facing=north,lit=true,signal_fire=true,waterlogged=true] +x: x 0.2 -> 0.05 */
    {297, 0, {0x3FF0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:campfire}[facing=north,lit=true,signal_fire=true,waterlogged=true] -x: x -0.2 -> -0.050000000000000044 */
    {297, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:campfire}[facing=north,lit=true,signal_fire=true,waterlogged=true] +z: z 0.2 -> 0.05 */
    {297, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:campfire}[facing=north,lit=true,signal_fire=true,waterlogged=true] -z: z -0.2 -> -0.050000000000000044 */
    {297, 0, {0xBFE3333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:campfire}[facing=north,lit=true,signal_fire=true,waterlogged=true] touch +x: x 0.5 -> 0.0 */
    {297, 0, {0xBFE3333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:campfire}[facing=north,lit=true,signal_fire=true,waterlogged=true] eps +x: x 0.5 -> 1.0E-7 */
    {297, 1, {0x3FC999999999999AULL, 0x3FDC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:campfire}[facing=north,lit=true,signal_fire=true,waterlogged=true] tiny: y -1.0E-7 -> 0.0 */
    {297, 1, {0x3FC999999999999AULL, 0x3FDC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:campfire}[facing=north,lit=true,signal_fire=true,waterlogged=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {297, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:campfire}[facing=north,lit=true,signal_fire=true,waterlogged=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {273, 1, {0x3FC999999999999AULL, 0x3FE6000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4003E66666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:conduit}[waterlogged=true] fall: y -0.0784000015258789 -> 0.0 */
    {273, 1, {0x3FC999999999999AULL, 0x3FE6000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4003E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:conduit}[waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {273, 1, {0x3FC999999999999AULL, 0x3FE6000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4003E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:conduit}[waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {273, 1, {0x3FC999999999999AULL, 0x3FE6000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4003E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:conduit}[waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {273, 1, {0x3FC999999999999AULL, 0x3FE600006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4003E666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:conduit}[waterlogged=true] fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {273, 1, {0x3FC999999999999AULL, 0x3FE5FFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4003E66658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:conduit}[waterlogged=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {273, 1, {0x3FC999999999999AULL, 0x3FE5FFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4003E6664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:conduit}[waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {273, 1, {0x3FC999999999999AULL, 0x3FF3000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4007E66666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:conduit}[waterlogged=true] fall: y -1.0 -> -0.5 */
    {273, 1, {0x3FC999999999999AULL, 0xBFF7F5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FD35C28F5C28F5CULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:conduit}[waterlogged=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {273, 0, {0xBFD599999999999AULL, 0x3FD4000000000000ULL, 0x3FC999999999999AULL, 0x3FD0CCCCCCCCCCCDULL, 0x4000E66666666666ULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:conduit}[waterlogged=true] +x: x 0.2 -> 0.04999999999999999 */
    {273, 0, {0x3FE799999999999AULL, 0x3FD4000000000000ULL, 0x3FC999999999999AULL, 0x3FF5666666666666ULL, 0x4000E66666666666ULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:conduit}[waterlogged=true] -x: x -0.2 -> -0.050000000000000044 */
    {273, 2, {0x3FC999999999999AULL, 0x3FD4000000000000ULL, 0xBFD599999999999AULL, 0x3FE999999999999AULL, 0x4000E66666666666ULL, 0x3FD0CCCCCCCCCCCDULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:conduit}[waterlogged=true] +z: z 0.2 -> 0.04999999999999999 */
    {273, 2, {0x3FC999999999999AULL, 0x3FD4000000000000ULL, 0x3FE799999999999AULL, 0x3FE999999999999AULL, 0x4000E66666666666ULL, 0x3FF5666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:conduit}[waterlogged=true] -z: z -0.2 -> -0.050000000000000044 */
    {273, 0, {0xBFD2666666666666ULL, 0x3FD4000000000000ULL, 0x3FC999999999999AULL, 0x3FD4000000000000ULL, 0x4000E66666666666ULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:conduit}[waterlogged=true] touch +x: x 0.5 -> 0.0 */
    {273, 0, {0xBFD26666D1C630D1ULL, 0x3FD4000000000000ULL, 0x3FC999999999999AULL, 0x3FD3FFFF94A03595ULL, 0x4000E66666666666ULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:conduit}[waterlogged=true] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {273, 1, {0x3FC999999999999AULL, 0x3FE6000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4003E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:conduit}[waterlogged=true] tiny: y -1.0E-7 -> 0.0 */
    {273, 1, {0x3FC999999999999AULL, 0x3FE6000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4003E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:conduit}[waterlogged=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {273, 1, {0x3FC999999999999AULL, 0x3FF3000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4007E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:conduit}[waterlogged=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {198, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:lightning_rod}[facing=up,powered=true,waterlogged=true] fall: y -0.0784000015258789 -> 0.0 */
    {198, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:lightning_rod}[facing=up,powered=true,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {198, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:lightning_rod}[facing=up,powered=true,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {198, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:lightning_rod}[facing=up,powered=true,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {198, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:lightning_rod}[facing=up,powered=true,waterlogged=true] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {198, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:lightning_rod}[facing=up,powered=true,waterlogged=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {198, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:lightning_rod}[facing=up,powered=true,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {198, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:lightning_rod}[facing=up,powered=true,waterlogged=true] fall: y -1.0 -> -0.5 */
    {198, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:lightning_rod}[facing=up,powered=true,waterlogged=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {198, 0, {0xBFD199999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD4CCCCCCCCCCCDULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:lightning_rod}[facing=up,powered=true,waterlogged=true] +x: x 0.2 -> 0.04999999999999999 */
    {198, 0, {0x3FE599999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FF4666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:lightning_rod}[facing=up,powered=true,waterlogged=true] -x: x -0.2 -> -0.050000000000000044 */
    {198, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFD199999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FD4CCCCCCCCCCCDULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:lightning_rod}[facing=up,powered=true,waterlogged=true] +z: z 0.2 -> 0.04999999999999999 */
    {198, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FE599999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF4666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:lightning_rod}[facing=up,powered=true,waterlogged=true] -z: z -0.2 -> -0.050000000000000044 */
    {198, 0, {0xBFCCCCCCCCCCCCCCULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD8000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:lightning_rod}[facing=up,powered=true,waterlogged=true] touch +x: x 0.5 -> 0.0 */
    {198, 0, {0xBFCCCCCDA38C61A2ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD7FFFF94A03595ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:lightning_rod}[facing=up,powered=true,waterlogged=true] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {198, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:lightning_rod}[facing=up,powered=true,waterlogged=true] tiny: y -1.0E-7 -> 0.0 */
    {198, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:lightning_rod}[facing=up,powered=true,waterlogged=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {198, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:lightning_rod}[facing=up,powered=true,waterlogged=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {272, 1, {0x3FC999999999999AULL, 0x3FDC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:sea_pickle}[pickles=4,waterlogged=true] fall: y -0.0784000015258789 -> 0.0 */
    {272, 1, {0x3FC999999999999AULL, 0x3FDC00006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:sea_pickle}[pickles=4,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {272, 1, {0x3FC999999999999AULL, 0x3FDC00006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:sea_pickle}[pickles=4,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {272, 1, {0x3FC999999999999AULL, 0x3FDC00006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:sea_pickle}[pickles=4,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {272, 1, {0x3FC999999999999AULL, 0x3FDC0000D6BF94D6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:sea_pickle}[pickles=4,waterlogged=true] fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {272, 1, {0x3FC999999999999AULL, 0x3FDBFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:sea_pickle}[pickles=4,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {272, 1, {0x3FC999999999999AULL, 0x3FDBFFFF29406B2AULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E6664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:sea_pickle}[pickles=4,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {272, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:sea_pickle}[pickles=4,waterlogged=true] fall: y -1.0 -> -0.5 */
    {272, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:sea_pickle}[pickles=4,waterlogged=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {272, 0, {0xBFE0CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FB3333333333333ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:sea_pickle}[pickles=4,waterlogged=true] +x: x 0.2 -> 0.05 */
    {272, 0, {0x3FED99999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FF8666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:sea_pickle}[pickles=4,waterlogged=true] -x: x -0.2 -> -0.050000000000000044 */
    {272, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FB3333333333333ULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:sea_pickle}[pickles=4,waterlogged=true] +z: z 0.2 -> 0.05 */
    {272, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FED99999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF8666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:sea_pickle}[pickles=4,waterlogged=true] -z: z -0.2 -> -0.050000000000000044 */
    {272, 0, {0xBFDE666666666666ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FC0000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:sea_pickle}[pickles=4,waterlogged=true] touch +x: x 0.5 -> 0.0 */
    {272, 0, {0xBFDE6666D1C630D1ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FBFFFFE5280D654ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:sea_pickle}[pickles=4,waterlogged=true] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {272, 1, {0x3FC999999999999AULL, 0x3FDC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:sea_pickle}[pickles=4,waterlogged=true] tiny: y -1.0E-7 -> 0.0 */
    {272, 1, {0x3FC999999999999AULL, 0x3FDC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:sea_pickle}[pickles=4,waterlogged=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {272, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:sea_pickle}[pickles=4,waterlogged=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {266, 1, {0x3FC999999999999AULL, 0x3FDC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:turtle_egg}[eggs=4,hatch=0] fall: y -0.0784000015258789 -> 0.0 */
    {266, 1, {0x3FC999999999999AULL, 0x3FDC00006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:turtle_egg}[eggs=4,hatch=0] fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {266, 1, {0x3FC999999999999AULL, 0x3FDC00006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:turtle_egg}[eggs=4,hatch=0] fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {266, 1, {0x3FC999999999999AULL, 0x3FDC00006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:turtle_egg}[eggs=4,hatch=0] fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {266, 1, {0x3FC999999999999AULL, 0x3FDC0000D6BF94D6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:turtle_egg}[eggs=4,hatch=0] fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {266, 1, {0x3FC999999999999AULL, 0x3FDBFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:turtle_egg}[eggs=4,hatch=0] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {266, 1, {0x3FC999999999999AULL, 0x3FDBFFFF29406B2AULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E6664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:turtle_egg}[eggs=4,hatch=0] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {266, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:turtle_egg}[eggs=4,hatch=0] fall: y -1.0 -> -0.5 */
    {266, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:turtle_egg}[eggs=4,hatch=0] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {266, 0, {0xBFE2CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3F89999999999998ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:turtle_egg}[eggs=4,hatch=0] +x: x 0.2 -> 0.05 */
    {266, 0, {0x3FEF99999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FF9666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:turtle_egg}[eggs=4,hatch=0] -x: x -0.2 -> -0.050000000000000044 */
    {266, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE2CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3F89999999999998ULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:turtle_egg}[eggs=4,hatch=0] +z: z 0.2 -> 0.05 */
    {266, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FEF99999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF9666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:turtle_egg}[eggs=4,hatch=0] -z: z -0.2 -> -0.050000000000000044 */
    {266, 0, {0xBFE1333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FB0000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:turtle_egg}[eggs=4,hatch=0] touch +x: x 0.5 -> 0.0 */
    {266, 0, {0xBFE1333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FAFFFFCA501ACA8ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:turtle_egg}[eggs=4,hatch=0] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {266, 1, {0x3FC999999999999AULL, 0x3FDC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:turtle_egg}[eggs=4,hatch=0] tiny: y -1.0E-7 -> 0.0 */
    {266, 1, {0x3FC999999999999AULL, 0x3FDC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:turtle_egg}[eggs=4,hatch=0] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {266, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:turtle_egg}[eggs=4,hatch=0] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {177, 1, {0x3FC999999999999AULL, 0x3FD8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:flower_pot} fall: y -0.0784000015258789 -> 0.0 */
    {177, 1, {0x3FC999999999999AULL, 0x3FD800006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:flower_pot} fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {177, 1, {0x3FC999999999999AULL, 0x3FD800006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:flower_pot} fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {177, 1, {0x3FC999999999999AULL, 0x3FD800006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29AC00000ULL}, /* Block{minecraft:flower_pot} fall: y -0.0784000015258789 -> -1.0000000000287557E-7 */
    {177, 1, {0x3FC999999999999AULL, 0x3FD80000D6BF94D6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40016666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:flower_pot} fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {177, 1, {0x3FC999999999999AULL, 0x3FD7FFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:flower_pot} fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {177, 1, {0x3FC999999999999AULL, 0x3FD7FFFF29406B2AULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400166664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:flower_pot} fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {177, 1, {0x3FC999999999999AULL, 0x3FEC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:flower_pot} fall: y -1.0 -> -0.5 */
    {177, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:flower_pot} jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {177, 0, {0xBFD599999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD0CCCCCCCCCCCDULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:flower_pot} +x: x 0.2 -> 0.04999999999999999 */
    {177, 0, {0x3FE799999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FF5666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:flower_pot} -x: x -0.2 -> -0.050000000000000044 */
    {177, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFD599999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FD0CCCCCCCCCCCDULL}, 0x3FC999999999999AULL, 0x3FA9999999999998ULL}, /* Block{minecraft:flower_pot} +z: z 0.2 -> 0.04999999999999999 */
    {177, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FE799999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF5666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:flower_pot} -z: z -0.2 -> -0.050000000000000044 */
    {177, 0, {0xBFD2666666666666ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD4000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:flower_pot} touch +x: x 0.5 -> 0.0 */
    {177, 0, {0xBFD26666D1C630D1ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FD3FFFF94A03595ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:flower_pot} eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {177, 1, {0x3FC999999999999AULL, 0x3FD8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:flower_pot} tiny: y -1.0E-7 -> 0.0 */
    {177, 1, {0x3FC999999999999AULL, 0x3FD8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4001666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:flower_pot} tiny-: y -9.999999999999998E-8 -> 0.0 */
    {177, 1, {0x3FC999999999999AULL, 0x3FEC000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:flower_pot} tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {156, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:decorated_pot}[cracked=true,facing=north,waterlogged=true] fall: y -0.0784000015258789 -> 0.0 */
    {156, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:decorated_pot}[cracked=true,facing=north,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {156, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:decorated_pot}[cracked=true,facing=north,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {156, 1, {0x3FC999999999999AULL, 0x3FF000001AD7F29BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29B000000ULL}, /* Block{minecraft:decorated_pot}[cracked=true,facing=north,waterlogged=true] fall: y -0.0784000015258789 -> -1.0000000005838672E-7 */
    {156, 1, {0x3FC999999999999AULL, 0x3FF0000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x40066666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29A800000ULL}, /* Block{minecraft:decorated_pot}[cracked=true,facing=north,waterlogged=true] fall: y -0.0784000015258789 -> -1.9999999989472883E-7 */
    {156, 1, {0x3FC999999999999AULL, 0x3FEFFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:decorated_pot}[cracked=true,facing=north,waterlogged=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {156, 1, {0x3FC999999999999AULL, 0x3FEFFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400666664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:decorated_pot}[cracked=true,facing=north,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {156, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:decorated_pot}[cracked=true,facing=north,waterlogged=true] fall: y -1.0 -> -0.5 */
    {156, 1, {0x3FC999999999999AULL, 0xBFFCF5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0xBF847AE147AE1480ULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:decorated_pot}[cracked=true,facing=north,waterlogged=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {156, 0, {0xBFE2CCCCCCCCCCCDULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3F89999999999998ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:decorated_pot}[cracked=true,facing=north,waterlogged=true] +x: x 0.2 -> 0.05 */
    {156, 0, {0x3FEF99999999999AULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FF9666666666666ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:decorated_pot}[cracked=true,facing=north,waterlogged=true] -x: x -0.2 -> -0.050000000000000044 */
    {156, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0xBFE2CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3F89999999999998ULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:decorated_pot}[cracked=true,facing=north,waterlogged=true] +z: z 0.2 -> 0.05 */
    {156, 2, {0x3FC999999999999AULL, 0x0000000000000000ULL, 0x3FEF99999999999AULL, 0x3FE999999999999AULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FF9666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:decorated_pot}[cracked=true,facing=north,waterlogged=true] -z: z -0.2 -> -0.050000000000000044 */
    {156, 0, {0xBFE1333333333333ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FB0000000000000ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:decorated_pot}[cracked=true,facing=north,waterlogged=true] touch +x: x 0.5 -> 0.0 */
    {156, 0, {0xBFE1333368E31868ULL, 0x0000000000000000ULL, 0x3FC999999999999AULL, 0x3FAFFFFCA501ACA8ULL, 0x3FFCCCCCCCCCCCCDULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29AC00000ULL}, /* Block{minecraft:decorated_pot}[cracked=true,facing=north,waterlogged=true] eps +x: x 0.5 -> 1.0000000000287557E-7 */
    {156, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:decorated_pot}[cracked=true,facing=north,waterlogged=true] tiny: y -1.0E-7 -> 0.0 */
    {156, 1, {0x3FC999999999999AULL, 0x3FF0000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4006666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:decorated_pot}[cracked=true,facing=north,waterlogged=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {156, 1, {0x3FC999999999999AULL, 0x3FF8000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x400A666666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:decorated_pot}[cracked=true,facing=north,waterlogged=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
    {336, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x0000000000000000ULL}, /* Block{minecraft:big_dripleaf}[facing=north,tilt=none,waterlogged=true] fall: y -0.0784000015258789 -> 0.0 */
    {336, 1, {0x3FC999999999999AULL, 0x3FEE000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:big_dripleaf}[facing=north,tilt=none,waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {336, 1, {0x3FC999999999999AULL, 0x3FEE000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:big_dripleaf}[facing=north,tilt=none,waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {336, 1, {0x3FC999999999999AULL, 0x3FEE000035AFE535ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66673D25FB4ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE7AD7F29A800000ULL}, /* Block{minecraft:big_dripleaf}[facing=north,tilt=none,waterlogged=true] fall: y -0.0784000015258789 -> -9.999999994736442E-8 */
    {336, 1, {0x3FC999999999999AULL, 0x3FEE00006B5FCA6BULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E666813E5901ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBE8AD7F29AC00000ULL}, /* Block{minecraft:big_dripleaf}[facing=north,tilt=none,waterlogged=true] fall: y -0.0784000015258789 -> -2.0000000000575113E-7 */
    {336, 1, {0x3FC999999999999AULL, 0x3FEDFFFFCA501ACBULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66658FA6D19ULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0x3E7AD7F29A800000ULL}, /* Block{minecraft:big_dripleaf}[facing=north,tilt=none,waterlogged=true] fall: y -0.0784000015258789 -> 9.999999994736442E-8 */
    {336, 1, {0x3FC999999999999AULL, 0x3FEDFFFF94A03595ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E6664B8E73CCULL, 0x3FE999999999999AULL}, 0xBFB41205C28F5C29ULL, 0xBFB41205C28F5C29ULL}, /* Block{minecraft:big_dripleaf}[facing=north,tilt=none,waterlogged=true] fall: y -0.0784000015258789 -> -0.0784000015258789 */
    {336, 1, {0x3FC999999999999AULL, 0x3FF7000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4009E66666666666ULL, 0x3FE999999999999AULL}, 0xBFF0000000000000ULL, 0xBFE0000000000000ULL}, /* Block{minecraft:big_dripleaf}[facing=north,tilt=none,waterlogged=true] fall: y -1.0 -> -0.5 */
    {336, 1, {0x3FC999999999999AULL, 0xBFF1F5C28F5C28F6ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x3FE5AE147AE147AEULL, 0x3FE999999999999AULL}, 0x3FDAE147A0000000ULL, 0x3F847AE147AE1480ULL}, /* Block{minecraft:big_dripleaf}[facing=north,tilt=none,waterlogged=true] jump: y 0.41999998688697815 -> 0.010000000000000009 */
    {336, 0, {0xBFE4CCCCCCCCCCCDULL, 0x3FE6000000000000ULL, 0x3FC999999999999AULL, 0xBFA999999999999AULL, 0x4003E66666666666ULL, 0x3FE999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:big_dripleaf}[facing=north,tilt=none,waterlogged=true] +x: x 0.2 -> 0.05 */
    {336, 0, {0x3FF0CCCCCCCCCCCDULL, 0x3FE6000000000000ULL, 0x3FC999999999999AULL, 0x3FFA666666666666ULL, 0x4003E66666666666ULL, 0x3FE999999999999AULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:big_dripleaf}[facing=north,tilt=none,waterlogged=true] -x: x -0.2 -> -0.050000000000000044 */
    {336, 2, {0x3FC999999999999AULL, 0x3FE6000000000000ULL, 0xBFE4CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x4003E66666666666ULL, 0xBFA999999999999AULL}, 0x3FC999999999999AULL, 0x3FA999999999999AULL}, /* Block{minecraft:big_dripleaf}[facing=north,tilt=none,waterlogged=true] +z: z 0.2 -> 0.05 */
    {336, 2, {0x3FC999999999999AULL, 0x3FE6000000000000ULL, 0x3FF0CCCCCCCCCCCDULL, 0x3FE999999999999AULL, 0x4003E66666666666ULL, 0x3FFA666666666666ULL}, 0xBFC999999999999AULL, 0xBFA99999999999A0ULL}, /* Block{minecraft:big_dripleaf}[facing=north,tilt=none,waterlogged=true] -z: z -0.2 -> -0.050000000000000044 */
    {336, 0, {0xBFE3333333333333ULL, 0x3FE6000000000000ULL, 0x3FC999999999999AULL, 0x0000000000000000ULL, 0x4003E66666666666ULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x0000000000000000ULL}, /* Block{minecraft:big_dripleaf}[facing=north,tilt=none,waterlogged=true] touch +x: x 0.5 -> 0.0 */
    {336, 0, {0xBFE3333368E31868ULL, 0x3FE6000000000000ULL, 0x3FC999999999999AULL, 0xBE7AD7F29ABCAF48ULL, 0x4003E66666666666ULL, 0x3FE999999999999AULL}, 0x3FE0000000000000ULL, 0x3E7AD7F29ABCAF48ULL}, /* Block{minecraft:big_dripleaf}[facing=north,tilt=none,waterlogged=true] eps +x: x 0.5 -> 1.0E-7 */
    {336, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF48ULL, 0x0000000000000000ULL}, /* Block{minecraft:big_dripleaf}[facing=north,tilt=none,waterlogged=true] tiny: y -1.0E-7 -> 0.0 */
    {336, 1, {0x3FC999999999999AULL, 0x3FEE000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4005E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF47ULL, 0x0000000000000000ULL}, /* Block{minecraft:big_dripleaf}[facing=north,tilt=none,waterlogged=true] tiny-: y -9.999999999999998E-8 -> 0.0 */
    {336, 1, {0x3FC999999999999AULL, 0x3FF7000000000000ULL, 0x3FC999999999999AULL, 0x3FE999999999999AULL, 0x4009E66666666666ULL, 0x3FE999999999999AULL}, 0xBE7AD7F29ABCAF49ULL, 0xBE7AD7F29ABCAF49ULL}, /* Block{minecraft:big_dripleaf}[facing=north,tilt=none,waterlogged=true] tiny+: y -1.0000000000000001E-7 -> -1.0000000000000001E-7 */
};
#define SIN_CASE_COUNT 1218
static const SinCase SIN_CASES[] = { /* angle bits, Mth.sin bits, Mth.cos bits */
    {0xCDC588A3717ABCBEULL, 0x00000000U, 0x00000000U},
    {0x4073BAA99355ACD8ULL, 0x3F7F7AD9U, 0x3D827BE8U},
    {0x3FF7BC26CBC329A0ULL, 0x3F7F05A4U, 0x3DB2D7BBU},
    {0xE0FDC34B135D3558ULL, 0x00000000U, 0x00000000U},
    {0x40532C0000000000ULL, 0x3F75EB03U, 0x3E8E45A4U},
    {0x4027E00000000000ULL, 0xBF16999FU, 0x3F4F0417U},
    {0x408F1C6AF191A98EULL, 0x3EA73564U, 0xBF71F6A6U},
    {0xBFB41205C28F5C29ULL, 0xBDA040EBU, 0x3F7F3691U},
    {0xC074ECC784B72862ULL, 0xBF79E1AAU, 0xBE5E8A10U},
    {0x5CDF526EF731BCB4ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x3FEFFFFFCA501ACBULL, 0x3F57695CU, 0x3F0A5341U},
    {0xC036D23FB841EC66ULL, 0x3F3CEC67U, 0xBF2CC103U},
    {0xC2D751EDA93B5280ULL, 0x3F778BC5U, 0x3E827DC0U},
    {0x619C34DF688946B7ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x509B0B976361AFFBULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xC083AC9FF85374AEULL, 0xBF73B20CU, 0x3E9CD329U},
    {0x3F1921FB54442D18ULL, 0x38C90FDBU, 0x3F800000U},
    {0x4045900000000000ULL, 0xBF418E7EU, 0x3F278BE9U},
    {0xFA0DEDA72CC092BEULL, 0x00000000U, 0x00000000U},
    {0xC057BFFFFFCA501BULL, 0xBF2EE5E9U, 0x3F3AF0B4U},
    {0x4157314FB855EBC8ULL, 0x3F68F8AAU, 0xBED43AC9U},
    {0x5D09FFFF9D7C09F1ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x404F500000000000ULL, 0xBE525A58U, 0x3F7A8A56U},
    {0x409DA0278023303EULL, 0xBF7F0631U, 0x3DB2A5A8U},
    {0xC0744DA50A57F68AULL, 0x3F746828U, 0xBE985517U},
    {0xC08EE97A07236D0BULL, 0xBECF704DU, 0xBF6A0C32U},
    {0x4031000001AD7F2AULL, 0xBF761D66U, 0xBE8CE76DU},
    {0x761E903B1775D2D3ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x43E0000000000000ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xC022CEBB737CA5E0ULL, 0xBCACC658U, 0xBF7FF16CU},
    {0xBFE044793EBB0740ULL, 0xBEF9326EU, 0x3F5F9EB4U},
    {0xF6C1511E49421D91ULL, 0x00000000U, 0x00000000U},
    {0xF71580BD58198FAAULL, 0x00000000U, 0x00000000U},
    {0xC031D00000000000ULL, 0x3F5C64F9U, 0x3F023D48U},
    {0x4A10133C28AA3FF6ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x402E1BDEF75D45D0ULL, 0x3F1BA796U, 0xBF4B3E28U},
    {0x4047000001421F5FULL, 0x3F66DCB3U, 0xBEDD41D9U},
    {0xDCC636308A3440DEULL, 0x00000000U, 0x00000000U},
    {0x4036DCCA8BD62180ULL, 0xBF43E200U, 0xBF24D225U},
    {0x4052FFFFFFCA501BULL, 0x3F10E885U, 0x3F530A10U},
    {0xC00921FB54442D18ULL, 0x250D3132U, 0xBF800000U},
    {0x404A400000000000ULL, 0x3F49AA64U, 0xBF1DB155U},
    {0x80E8E3B210BEE5BAULL, 0x00000000U, 0x3F800000U},
    {0x609D4C5D1F1BFD7DULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xC00921FB54442D18ULL, 0x250D3132U, 0xBF800000U},
    {0xC040FFFFFE5280D6ULL, 0xBF077692U, 0xBF593908U},
    {0x3F4B6F5A5BFA3F32ULL, 0x3A490FD9U, 0x3F7FFFFBU},
    {0x721DDA1B8E7EA962ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xBC469E450A067F82ULL, 0x00000000U, 0x3F800000U},
    {0x4086840000000000ULL, 0xBF6133D3U, 0xBEF37946U},
    {0xC0797292F37F9832ULL, 0x3F72A302U, 0x3EA34268U},
    {0x405FD7781CD18A40ULL, 0x3F7DC4E5U, 0xBE06E442U},
    {0x4031F893FC195978ULL, 0xBF45141DU, 0x3F2363A5U},
    {0xBD7697487CFF9B82ULL, 0x00000000U, 0x3F800000U},
    {0xC037646D52A693C0ULL, 0x3F7C52A5U, 0xBE2CEFC1U},
    {0xC024CDACF1B8E6D4ULL, 0x3F542883U, 0xBF0F43DAU},
    {0x3FDAE147A0000000ULL, 0x3ED0BD45U, 0x3F69C224U},
    {0x404D029C6538C8C0ULL, 0x3F7EBE3DU, 0x3DCAB16CU},
    {0xBE7AD7F29ABCAF47ULL, 0x00000000U, 0x3F800000U},
    {0x65A664C5210F3896ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x405F000000000000ULL, 0xBF7EE4CFU, 0xBDBE2F45U},
    {0x402A070649684D0CULL, 0x3EDD7A81U, 0x3F66CF1EU},
    {0xEC83CCE491E7485DULL, 0x00000000U, 0x00000000U},
    {0x406FB0CB659C3660ULL, 0x3F4F6059U, 0xBF161A7CU},
    {0xC01B66CA091827D8ULL, 0xBF098A1DU, 0x3F57EA01U},
    {0x4089BA9C45407296ULL, 0x3E68660BU, 0x3F7951E7U},
    {0x6A1D1B1AFEEB17A0ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xC027D2D587C4C584ULL, 0x3F1BDE6FU, 0x3F4B141BU},
    {0x4024000000000000ULL, 0xBF0B40D6U, 0xBF56D012U},
    {0xC06B93DB16323758ULL, 0xBF26AC33U, 0x3F424F43U},
    {0x407CA9A7028B4B48ULL, 0xBD8DD8D9U, 0x3F7F629EU},
    {0xC049680000000000ULL, 0xBF0524D3U, 0x3F5AA6ECU},
    {0x41A5ABAE24CDF52CULL, 0xBDDDD4E4U, 0x3F7E7E6BU},
    {0x405AD40000000000ULL, 0x3EF4AE94U, 0x3F60DFF4U},
    {0xC04C800000D6BF95ULL, 0xBEDF4A96U, 0x3F665F39U},
    {0x3FE0000000000000ULL, 0x3EF5752EU, 0x3F60A9D2U},
    {0x6FE880EE9D4D75CDULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x6B265E96E1F1AC21ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x3FE178D4FDF3B646ULL, 0x3F04E9C6U, 0x3F5ACAD6U},
    {0x3F36AE42C70F6E20ULL, 0x3996CBE4U, 0x3F7FFFFFU},
    {0x5A4FE315652ED94CULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x3C81F8974E0A36BEULL, 0x00000000U, 0x3F800000U},
    {0xFE37E43C8800759CULL, 0x00000000U, 0x00000000U},
    {0xC0583FFFFF29406BULL, 0xBEC26415U, 0xBF6CD4CDU},
    {0x6FDF4DE4E2FFB460ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x408DCBD19D23FAD6ULL, 0xBF7FFF7EU, 0x3B80CE12U},
    {0x3C94E9B6DA16F50EULL, 0x00000000U, 0x3F800000U},
    {0xC0110C7BAB161BE0ULL, 0x3F667D55U, 0xBEDECE2AU},
    {0x195B58608B8F3D36ULL, 0x00000000U, 0x3F800000U},
    {0xC057F40000000000ULL, 0xBF7FFEC4U, 0x3BC90F88U},
    {0xC04D000000000000ULL, 0xBF7E2C32U, 0x3DF443D8U},
    {0xC20C37A0A0DBDB20ULL, 0xBF7DAD7CU, 0x3E099DB7U},
    {0x57D6611928FA795CULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x0000000000000001ULL, 0x00000000U, 0x3F800000U},
    {0xE36F5034ACA5E127ULL, 0x00000000U, 0x00000000U},
    {0x404CA619A1152580ULL, 0x3F2E4E47U, 0x3F3B7E1FU},
    {0xC03BF08F8ECA442EULL, 0xBEA82EBBU, 0xBF71CB6FU},
    {0x3CCE56AD248F1ECFULL, 0x00000000U, 0x3F800000U},
    {0xC057A00000000000ULL, 0xBE7F78EBU, 0x3F77E7ABU},
    {0xC08C67DAAB00A5E8ULL, 0x3F5F8017U, 0xBEF9AB25U},
    {0x4040FFFFFEBDE0A1ULL, 0x3F077692U, 0xBF593908U},
    {0xC079715E601E1072ULL, 0x3F78166FU, 0x3E7C9E82U},
    {0x403E6424028B33DAULL, 0xBF5AC793U, 0x3F04EF25U},
    {0xEE80F21AD715BF6EULL, 0x00000000U, 0x00000000U},
    {0xBDB149C6ECC17DD1ULL, 0x00000000U, 0x3F800000U},
    {0xC02D9219B0F13BCCULL, 0xBF4C1723U, 0xBF1A8AA8U},
    {0xC04D7FFFFE5280D6ULL, 0xBF2302D3U, 0xBF456439U},
    {0x40852A665EB0D5C2ULL, 0xBF758BE3U, 0x3E90D102U},
    {0x3FED5F6A8C5A700FULL, 0x3F4B58E3U, 0x3F1B84A9U},
    {0x3C32F554AE670439ULL, 0x00000000U, 0x3F800000U},
    {0x4087367B20A1E6FEULL, 0x3F7C04B4U, 0x3E33E640U},
    {0xC02FA871DC6D5B60ULL, 0x3DF73061U, 0xBF7E20E3U},
    {0xC050780000000000ULL, 0xBDC95347U, 0xBF7EC293U},
    {0xBE43102F73BA8498ULL, 0x00000000U, 0x3F800000U},
    {0x6B1D479C174AE349ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x4037B6CED1B43800ULL, 0xBF7D0BD5U, 0x3E1B1B1AU},
    {0xC341D9FF650F31D5ULL, 0x00000000U, 0x00000000U},
    {0x032E8A864BB35EC1ULL, 0x00000000U, 0x3F800000U},
    {0xC08E912F913D521CULL, 0x3F65A0DCU, 0xBEE2559BU},
    {0x0010000000000000ULL, 0x00000000U, 0x3F800000U},
    {0xC04A000000D6BF95ULL, 0xBF7C9451U, 0xBE26D656U},
    {0x4341C37937E08000ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xC05B700000000000ULL, 0xBE513326U, 0xBF7A99C8U},
    {0x4053FFFFFFF54339ULL, 0xBF7E6F4DU, 0xBDE22019U},
    {0xC0398D8F0310239EULL, 0xBED0DFB1U, 0x3F69BA74U},
    {0x0CFB6ED34A5B57F2ULL, 0x00000000U, 0x3F800000U},
    {0xC04CA00000000000ULL, 0xBF252D6CU, 0x3F43950FU},
    {0x0000000000000000ULL, 0x00000000U, 0x3F800000U},
    {0x405C8453D5EA9D40ULL, 0x3F5334B5U, 0x3F10AA57U},
    {0x4DFFFF9A5FFF316DULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x4088B541B00C3B78ULL, 0xBF5AB741U, 0x3F0509FDU},
    {0x4058500000000000ULL, 0x3E0E48C4U, 0xBF7D8444U},
    {0xC03EFFFFFF29406BULL, 0x3ECEE667U, 0x3F6A2AB4U},
    {0xFEF86EC8B3A73C5AULL, 0x00000000U, 0x00000000U},
    {0xC032C145991C47B0ULL, 0x3DC18206U, 0x3F7EDACDU},
    {0xC18658CAD8957D24ULL, 0x3F1F599FU, 0xBF485BCAU},
    {0xDB22C53A914DB82EULL, 0x00000000U, 0x00000000U},
    {0xC036842B7B290334ULL, 0x3F005536U, 0xBF5D828FU},
    {0xC010059D25E23EA0ULL, 0x3F42A511U, 0xBF2647F6U},
    {0xC054500000000000ULL, 0x3ED61AA7U, 0x3F688ACBU},
    {0x4022659B3A5FD6A0ULL, 0x3E65D0F8U, 0xBF797831U},
    {0x40204B985F0460B8ULL, 0x3F750A6FU, 0xBE9433F4U},
    {0xE545606BE1E56337ULL, 0x00000000U, 0x00000000U},
    {0xC3B18675600170C5ULL, 0x00000000U, 0x00000000U},
    {0xF5719619DE5C9EDCULL, 0x00000000U, 0x00000000U},
    {0x41E0000000000000ULL, 0xBF78A88CU, 0x3E7379A1U},
    {0xC95DB3B33EE2324EULL, 0x00000000U, 0x00000000U},
    {0x4038761A324FDE9AULL, 0xBF1F4108U, 0x3F486F57U},
    {0xC035E00000000000ULL, 0xBDED70C3U, 0xBF7E460FU},
    {0xC006000000000000ULL, 0xBEC36F59U, 0xBF6C9DC9U},
    {0xC020DDBA9190FC64ULL, 0xBF564384U, 0xBF0C18BAU},
    {0xC04DFFFFFFEA8671ULL, 0x3E9C07BFU, 0xBF73D2AEU},
    {0xC081208EE9C38AADULL, 0xBF7D8F91U, 0x3E0D052FU},
    {0x408711E523EABE72ULL, 0x3D191DF1U, 0xBF7FD232U},
    {0x12A64F1E18ADB984ULL, 0x00000000U, 0x3F800000U},
    {0xC07E113BA479EC68ULL, 0x3ECDA45CU, 0xBF6A7195U},
    {0xC04AC00000000000ULL, 0x3DBDFD38U, 0xBF7EE564U},
    {0xC0008F08E0962D50ULL, 0xBF60C7EBU, 0xBEF506DEU},
    {0xC1E0000000200000ULL, 0x3EA647C4U, 0x3F721F93U},
    {0x4423C851A04FE42DULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x3FF000001AD7F29BULL, 0x3F57695CU, 0x3F0A5341U},
    {0xBE7AA2E2B4DEB6F4ULL, 0x00000000U, 0x3F800000U},
    {0x4073ED3BFB7A5C54ULL, 0xBF7FBEE2U, 0xBD368B6AU},
    {0xC0523FFFFFFEED1FULL, 0x3F2D3E10U, 0xBF3C79C3U},
    {0xBC98ACC78725705DULL, 0x00000000U, 0x3F800000U},
    {0x405A5C0000000000ULL, 0xBF7B30C8U, 0x3E458EB0U},
    {0x4009DC130001C200ULL, 0xBDB9B00AU, 0xBF7EF212U},
    {0x408EB0DDBFD17DD4ULL, 0x3F6F8BB8U, 0xBEB498D6U},
    {0xC03C338E054FF70CULL, 0xBD954A1BU, 0xBF7F51A6U},
    {0xC02971ED4BE173BCULL, 0xBE1F2E2CU, 0x3F7CE355U},
    {0xC17C9C3800000000ULL, 0xBF76D16FU, 0xBE87E4FDU},
    {0x401BFFFFF94A0359ULL, 0x3F282D34U, 0x3F41026AU},
    {0x3FF6000000000000ULL, 0x3F7B1ADEU, 0x3E474A81U},
    {0xC036FB4F7A04DA31ULL, 0x3F5616C6U, 0xBF0C5D10U},
    {0xC03CE8D802D84EB6ULL, 0x3F17E321U, 0xBF4E12CEU},
    {0x7BC94D60C1366E29ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xC03058D60141A4A4ULL, 0x3F18AD28U, 0xBF4D7D4EU},
    {0x3E9DB9A60486B282ULL, 0x00000000U, 0x3F800000U},
    {0x4054280000000000ULL, 0xBF5EE00EU, 0x3EFBE4D8U},
    {0x56736E3CBC4E56EDULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xEF510FF9346ACB42ULL, 0x00000000U, 0x00000000U},
    {0xC018800000000000ULL, 0x3E215048U, 0x3F7CCDB4U},
    {0x40733D45057F9CF0ULL, 0xBD3F9137U, 0x3F7FB849U},
    {0x3FE0000000000000ULL, 0x3EF5752EU, 0x3F60A9D2U},
    {0x7A7E0C53DFB5E5EDULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xC084395B580893D2ULL, 0xBABC7ED9U, 0x3F7FFFEFU},
    {0x402699E662C52930ULL, 0xBF742FD1U, 0x3E99BCD9U},
    {0x3FEFFFFFCA501ACBULL, 0x3F57695CU, 0x3F0A5341U},
    {0x408549ED511ABC08ULL, 0x3EEE9479U, 0xBF628210U},
    {0x4031000000000000ULL, 0xBF761D66U, 0xBE8CE76DU},
    {0xC05D5273B674C798ULL, 0x3F5DF9DFU, 0xBEFF0CCDU},
    {0x4055BFFFFBCE4218ULL, 0xBF5265EFU, 0x3F11D66DU},
    {0x3DB47BD4DA3145F1ULL, 0x00000000U, 0x3F800000U},
    {0x645A6EBE219FFA4CULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xC58395A559CBEDE7ULL, 0x00000000U, 0x00000000U},
    {0xC031000000000000ULL, 0x3F761D66U, 0xBE8CE76DU},
    {0x4341C37937E08000ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xC2820E3F12530505ULL, 0xBF75A67BU, 0x3E901C2CU},
    {0x01A56E1FC2F8F359ULL, 0x00000000U, 0x3F800000U},
    {0x404EFFFFFF29406BULL, 0xBF3D3CE2U, 0x3F2C68D7U},
    {0x6DE429D8E18D017BULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xC05180000035AFE5ULL, 0xBF461BC6U, 0x3F222390U},
    {0xBD256A332E72CD99ULL, 0x00000000U, 0x3F800000U},
    {0xE0FA45CD12906074ULL, 0x00000000U, 0x00000000U},
    {0x40F510BD4F7442FBULL, 0x3C29A49AU, 0xBF7FFC7DU},
    {0x4FC9AD6B427B3B6BULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xC022000000000000ULL, 0xBED305D5U, 0xBF693EC9U},
    {0x494C16B0C5F923E9ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xCBDC4150C90805A8ULL, 0x00000000U, 0x00000000U},
    {0x41A36A23DF89FBCCULL, 0x3CBF9EA3U, 0x3F7FEE12U},
    {0x4340000000000000ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x086530C641C4CBCDULL, 0x00000000U, 0x3F800000U},
    {0x3FF0000000000000ULL, 0x3F57695CU, 0x3F0A5341U},
    {0x46464C60EE94FDA4ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x4085231451A7886AULL, 0xBF4F1A43U, 0xBF167B21U},
    {0x4052400000000000ULL, 0xBF2D3E10U, 0xBF3C79C3U},
    {0x408DF7D5D3A10F1EULL, 0xBF368175U, 0xBF33854BU},
    {0x48808E55E5617D23ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x404C800000D6BF95ULL, 0x3EDF4A96U, 0x3F665F39U},
    {0x4036908B5A7B017EULL, 0xBF0AE1E2U, 0xBF570D82U},
    {0x3FE3333333333333ULL, 0x3F108B3BU, 0x3F534A00U},
    {0x4F3B00D049337B64ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x4265C6211A83F8ECULL, 0x3ED72C77U, 0x3F684B94U},
    {0xBFE0000000000000ULL, 0xBEF5752EU, 0x3F60A6CFU},
    {0x4076800000000000ULL, 0x3F757BDEU, 0xBE913D79U},
    {0xC04CF80000000000ULL, 0xBF7BC5F6U, 0x3E394F20U},
    {0xC06A178753AA2500ULL, 0xBF7BD4B1U, 0x3E380DC1U},
    {0x3EE4F8B588E368F1ULL, 0x00000000U, 0x3F800000U},
    {0xC12F7D13980156CCULL, 0x3F12E27CU, 0x3F51AB23U},
    {0xBC91C04F6001C1EBULL, 0x00000000U, 0x3F800000U},
    {0x3E7AD7F29ABCAF48ULL, 0x00000000U, 0x3F800000U},
    {0x6B9BCB0689C8CB1AULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x403B800000000000ULL, 0x3F330336U, 0xBF37010EU},
    {0xC0474471AC00E6E0ULL, 0xBF0E444CU, 0xBF54D436U},
    {0x4042000000D6BF95ULL, 0xBF7DE4B8U, 0xBE031862U},
    {0xC005B891BCCB0830ULL, 0xBED3D3D7U, 0xBF691015U},
    {0xC03203012BB00816ULL, 0x3F3E4262U, 0x3F2B4819U},
    {0x40351C7B4ABB9D4EULL, 0x3F454C35U, 0xBF231FE3U},
    {0x4087DD30379AEF8EULL, 0xBE74E7BFU, 0xBF789212U},
    {0x0168C1152BF9AB98ULL, 0x00000000U, 0x3F800000U},
    {0xB3E4DFC93801F6F6ULL, 0x00000000U, 0x3F800000U},
    {0xD9AA7954C5FC2B62ULL, 0x00000000U, 0x00000000U},
    {0x4082E1297966994AULL, 0x3F51A052U, 0x3F12F1ECU},
    {0x40878D46F61799B6ULL, 0xBEA2541FU, 0x3F72CAF7U},
    {0x4036D7270A30E47CULL, 0xBF403377U, 0xBF291991U},
    {0x0010000000000000ULL, 0x00000000U, 0x3F800000U},
    {0xC05E680000000000ULL, 0xBF481550U, 0xBF1FB214U},
    {0x4035000000000000ULL, 0x3F563251U, 0xBF0C3304U},
    {0x4085AB9C4BA78000ULL, 0x3F3EC04CU, 0xBF2ABBD3U},
    {0x40030B03BC70E980ULL, 0x3F3097EEU, 0xBF3956ECU},
    {0x4049000008637BD0ULL, 0xBE86611FU, 0x3F770680U},
    {0xFE37E43C8800759CULL, 0x00000000U, 0x00000000U},
    {0xC08885174AFD2F91ULL, 0x3F30B337U, 0x3F393CE9U},
    {0xC079DE13301D8B7EULL, 0x3F398693U, 0x3F3065DDU},
    {0xC03674FAA1ECB06AULL, 0x3EE5F019U, 0xBF64BB4AU},
    {0x403CDA6BBE03761AULL, 0xBF0C08F2U, 0xBF564DD4U},
    {0xC033800000000000ULL, 0xBF1B02C6U, 0x3F4BBBF8U},
    {0xC031ED1C6BC2A03AULL, 0x3F4C31ADU, 0x3F1A6796U},
    {0xC042E00000000000ULL, 0xBD500A7CU, 0x3F7FAB6AU},
    {0xD07DE01EC11FACDBULL, 0x00000000U, 0x00000000U},
    {0x4038000001AD7F2AULL, 0xBF67D433U, 0x3ED92D13U},
    {0xC1E6733DEC515834ULL, 0x3F58F319U, 0x3F07E676U},
    {0x4044800000000000ULL, 0xBE226144U, 0xBF7CC2C7U},
    {0xC3A2A5F7472C1BC4ULL, 0x00000000U, 0x00000000U},
    {0x421C298829149EADULL, 0x3F3E8164U, 0x3F2B0202U},
    {0xC081745884E431FAULL, 0x3F1D03DEU, 0x3F4A3190U},
    {0xC03FC00000000000ULL, 0xBEA7DBA3U, 0x3F71D9DEU},
    {0xC077B92A858EAEA4ULL, 0xBF07F66FU, 0xBF58E916U},
    {0x3FB41205BC01A36EULL, 0x3DA040EBU, 0x3F7F370FU},
    {0xBD1B2970C491A36AULL, 0x00000000U, 0x3F800000U},
    {0xC0190FBA27581CD8ULL, 0x3C921389U, 0x3F7FF595U},
    {0xEF1684FE33C62A20ULL, 0x00000000U, 0x00000000U},
    {0x4028000000000000ULL, 0xBF095FB5U, 0x3F5804FEU},
    {0x407E7682D0907AD0ULL, 0xBEE34D75U, 0xBF6563A0U},
    {0xBEEA482A306D4730ULL, 0x00000000U, 0x3F800000U},
    {0xC084F4F701A74B7DULL, 0x3F7E7795U, 0xBDDFC890U},
    {0xC05680000035AFE5ULL, 0xBF64DD1CU, 0xBEE56953U},
    {0xC0D3E51E6E08281CULL, 0xBF2F0A9BU, 0xBF3ACE59U},
    {0xFF82DCA7ED0AE089ULL, 0x00000000U, 0x00000000U},
    {0xDC1F24DE30F3C160ULL, 0x00000000U, 0x00000000U},
    {0x403F9F5CE9079764ULL, 0x3E51F7F4U, 0x3F7A8F7EU},
    {0xC027000000000000ULL, 0x3F601EB3U, 0x3EF76FDCU},
    {0x42075FEFBF78749FULL, 0x3F62155EU, 0x3EF02F7AU},
    {0x401FFFFFF94A0359ULL, 0x3F7D469BU, 0xBE14FD4BU},
    {0xC057300000000000ULL, 0x3F7F51A6U, 0x3D954A1BU},
    {0xC297551CD45B524FULL, 0x3F7FC9DCU, 0x3D267564U},
    {0xEC3C7428D29D1A1DULL, 0x00000000U, 0x00000000U},
    {0x4044980000000000ULL, 0xBEAE030EU, 0xBF70C2DFU},
    {0x403DFFFFFE5280D6ULL, 0xBF7CEFFBU, 0x3E1DEB63U},
    {0xF1E53A48A81865B8ULL, 0x00000000U, 0x00000000U},
    {0xFFF8000000000000ULL, 0x00000000U, 0x00000000U},
    {0xC015F20AD32C7C60ULL, 0x3F371704U, 0x3F32ECC0U},
    {0x4324584CFE5E9075ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x404980000015798FULL, 0x3F2B92C2U, 0x3F3DFF10U},
    {0x3D5D1779AE648436ULL, 0x00000000U, 0x3F800000U},
    {0xC032C00000000000ULL, 0x3DCBAB82U, 0x3F7EBB1FU},
    {0x426561A35214DF48ULL, 0x3F7B96D8U, 0x3E3D442FU},
    {0xC0581207F27D4D20ULL, 0xBF650A16U, 0xBEE4B582U},
    {0xE40F6453888EB99FULL, 0x00000000U, 0x00000000U},
    {0xC079BB62BF2132C8ULL, 0x3E260FF3U, 0xBF7C9C7DU},
    {0x4E3368AB622A7D94ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xBE3B5262E35D912EULL, 0x00000000U, 0x3F800000U},
    {0x3EE117EAFFB2A1F5ULL, 0x00000000U, 0x3F800000U},
    {0x417C9C37FFFFFFFFULL, 0x3F76D16FU, 0xBE87E4FDU},
    {0xC053A40000000000ULL, 0x3CB95691U, 0xBF7FEF3AU},
    {0x18E550C0C137F8D0ULL, 0x00000000U, 0x3F800000U},
    {0xC030175D85025862ULL, 0x3EBF7B20U, 0xBF6D6C55U},
    {0xC03B6153C208A0C2ULL, 0xBF479B95U, 0xBF204A21U},
    {0x40229B5C8C679458ULL, 0x3DF7F7F7U, 0xBF7E1DD9U},
    {0x4055DC0000000000ULL, 0xBF00C751U, 0x3F5D404CU},
    {0xC080A608EB50D214ULL, 0x3F77C376U, 0x3E80D444U},
    {0xDAE488F4FCECA303ULL, 0x00000000U, 0x00000000U},
    {0x402533FF072A22B4ULL, 0xBF6C61A7U, 0xBEC49193U},
    {0x3DBEB114276ED9B0ULL, 0x00000000U, 0x3F800000U},
    {0x40366B32CDB7509AULL, 0xBED44639U, 0xBF68F60FU},
    {0xC3424BC8C2295261ULL, 0x00000000U, 0x00000000U},
    {0xC084AF700802324CULL, 0xBF4FB147U, 0xBF15AA6DU},
    {0xC00AA47F40FE8230ULL, 0x3E401049U, 0xBF7B74EAU},
    {0xCA23ACD06EA38E7AULL, 0x00000000U, 0x00000000U},
    {0xC0354C290E18013AULL, 0xBF23B0FCU, 0xBF44D3E4U},
    {0x40888A8B1A4D72A2ULL, 0xBDA42B12U, 0x3F7F2D1BU},
    {0xC05CEC0000000000ULL, 0xBF0620B5U, 0xBF5A0CC4U},
    {0xBEC2D6A4BCA3AD4EULL, 0x00000000U, 0x3F800000U},
    {0x41DFFFFFFFC00000ULL, 0xBF39938FU, 0xBF305834U},
    {0x44496B24972D56CEULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x403A81694AA66FEEULL, 0x3F7AFE96U, 0x3E498161U},
    {0x4393DE7A3B8E2B46ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x40574C0000000000ULL, 0xBF5F5E5BU, 0x3EFA23CBU},
    {0x4057C40000000000ULL, 0x3F3A3C06U, 0x3F2FA641U},
    {0x40111347E2554E58ULL, 0xBF6738B4U, 0xBEDBC03FU},
    {0x41A67899D52ADF5BULL, 0xBD84A3AFU, 0x3F7F7669U},
    {0xC0686F60EC8D11D0ULL, 0xBF25456BU, 0x3F4380C8U},
    {0xC05BB00000000000ULL, 0x3F369BE3U, 0xBF336A68U},
    {0xC033217DE3E5C3E2ULL, 0xBE8E155AU, 0x3F75F1FDU},
    {0x401C000000000000ULL, 0x3F282D34U, 0x3F41026AU},
    {0xC03A936D4EE5F09EULL, 0xBF7DEA56U, 0x3E0269E5U},
    {0xC045E80000000000ULL, 0x3E2D214CU, 0x3F7C5085U},
    {0x3FEF73DC5ECB00B4ULL, 0x3F55018FU, 0x3F0E005DU},
    {0xC051480000000000ULL, 0xBC21CA16U, 0x3F7FFCCEU},
    {0xC04D7FFFF79C8430ULL, 0xBF2302D3U, 0xBF456439U},
    {0x4307D6D24F05C871ULL, 0xBE47C5C2U, 0xBF7B14BEU},
    {0x4042000001421F5FULL, 0xBF7DE4B8U, 0xBE031862U},
    {0xBFB48242354E1115ULL, 0xBDA3C6DCU, 0x3F7F2D9CU},
    {0x173CDCB0377142A6ULL, 0x00000000U, 0x3F800000U},
    {0x3E8DAEFA5C3EE4FCULL, 0x00000000U, 0x3F800000U},
    {0x4083DA6961AB766CULL, 0x3F24DBC2U, 0x3F43D9E9U},
    {0x402A000000089706ULL, 0x3ED715A9U, 0x3F6850DBU},
    {0x402F2ED1A170C20CULL, 0x3DEE3876U, 0xBF7E4323U},
    {0x3D78EECFA0822A9EULL, 0x00000000U, 0x3F800000U},
    {0x406CA909DB43C898ULL, 0x3D5C9712U, 0xBF7FA0E4U},
    {0xC054965F777043F0ULL, 0xBF1E998EU, 0x3F48F3F6U},
    {0xBC4DE63381DA048CULL, 0x00000000U, 0x3F800000U},
    {0x3FEA184973551880ULL, 0x3F3A5E80U, 0x3F2F81ACU},
    {0xCFBBFBE0A26CD356ULL, 0x00000000U, 0x00000000U},
    {0xC049000000D6BF95ULL, 0x3E86611FU, 0x3F770680U},
    {0x407E1844CF723B98ULL, 0xBF40D91EU, 0xBF285C8EU},
    {0xC02C236ADC316638ULL, 0xBF7F683AU, 0x3D8B4CF0U},
    {0xFF6DDCEF19ED093CULL, 0x00000000U, 0x00000000U},
    {0x4054C000006B5FCAULL, 0x3F77E61AU, 0x3E7F9141U},
    {0xBFEC000000000000ULL, 0xBF447B64U, 0x3F24165AU},
    {0x3FE178D4FDF3B646ULL, 0x3F04E9C6U, 0x3F5ACAD6U},
    {0x402F77FBE6E4B038ULL, 0xBCD7F5A0U, 0xBF7FE939U},
    {0xC073A55BF0E43B02ULL, 0xBE32EECFU, 0x3F7C0FB7U},
    {0x3FE3333333333333ULL, 0x3F108B3BU, 0x3F534A00U},
    {0xC0851C0A39113FDAULL, 0x3D7FDF83U, 0xBF7F8000U},
    {0xC04F800000D6BF95ULL, 0xBE2B4A93U, 0x3F7C6499U},
    {0xC03A0E9860787C1CULL, 0xBF4C53C4U, 0x3F1A3A77U},
    {0xC057BFFFFFFEED1FULL, 0xBF2EE5E9U, 0x3F3AF0B4U},
    {0xBE24A8D4AB5E6D66ULL, 0x00000000U, 0x3F800000U},
    {0xC03EEA0D364A2984ULL, 0x3EF63B97U, 0x3F607384U},
    {0xC059600000000000ULL, 0xBF530681U, 0x3F10EDB3U},
    {0xC08C218E1508CF8AULL, 0xBF7DE7EFU, 0xBE02B4ADU},
    {0x430F8577343D6FC1ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xC01EFE13FA724278ULL, 0xBF7E9093U, 0x3DD88F85U},
    {0xBC484EED494B02BAULL, 0x00000000U, 0x3F800000U},
    {0x7FEFFFFFFFFFFFFFULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x4045E9F3B3B11220ULL, 0xBE1DA0E4U, 0x3F7CF2E2U},
    {0x40467FFFF79C8430ULL, 0x3F59D4BAU, 0x3F067BA4U},
    {0x3FDFFFFFFFFFFFFFULL, 0x3EF5752EU, 0x3F60A9D2U},
    {0x0E5602F575CFD5CAULL, 0x00000000U, 0x3F800000U},
    {0xA47CC1C50E8D4979ULL, 0x00000000U, 0x3F800000U},
    {0xC0489FD1DE26C830ULL, 0x3F59BA4EU, 0x3F06A667U},
    {0x407947B3685A858CULL, 0x3F34CB28U, 0xBF353EACU},
    {0x403A942C739605F0ULL, 0x3F7E0213U, 0x3DFEFBD4U},
    {0x3FDAE147A0000000ULL, 0x3ED0BD45U, 0x3F69C224U},
    {0x4049180000000000ULL, 0xBD9FAA95U, 0x3F7F3888U},
    {0x3F89A4BAF574E7D9ULL, 0x3C4C32C0U, 0x3F7FFAE9U},
    {0x4272EBCB3A322500ULL, 0xBF7F257BU, 0xBDA71A95U},
    {0xC080782D8C4F30C4ULL, 0x3F315B26U, 0x3F389C26U},
    {0x6AF436145A15D92BULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xC003800000000000ULL, 0xBF25B877U, 0xBF431F4CU},
    {0xC053A00000000000ULL, 0xBD2351CBU, 0xBF7FCBE2U},
    {0x400966DF22FEE3F0ULL, 0xBD096B3CU, 0xBF7FDB1BU},
    {0xC072FB453375B5E8ULL, 0xBF5B7D7AU, 0xBF03C1F4U},
    {0x404C7FFFFF94A036ULL, 0x3EDF4A96U, 0x3F665F39U},
    {0x403816BA1A0B27A4ULL, 0xBF5D49C7U, 0x3F00B706U},
    {0x4181434A023F1FFDULL, 0x3F5C4B62U, 0x3F02688CU},
    {0x4304802E6E8DFDB9ULL, 0xBF0E39DAU, 0xBF54DB31U},
    {0x40789E4A152223D6ULL, 0xBF6E0884U, 0xBEBC6D45U},
    {0xC026EBD02F6BD4C8ULL, 0x3F64D1D8U, 0x3EE59642U},
    {0xC01D3D70A3D70A3DULL, 0xBF5B0BFAU, 0x3F047E50U},
    {0xC01CF295E9E1B089ULL, 0xBF50C70AU, 0x3F142600U},
    {0xC01CA7BB2FEC56D6ULL, 0xBF456839U, 0x3F22FDFBU},
    {0xC01C5CE075F6FD22ULL, 0xBF38F777U, 0x3F30FBE7U},
    {0xC01C1205BC01A36EULL, 0xBF2B8E19U, 0x3F3E0346U},
    {0xC01BC72B020C49BAULL, 0xBF1D357AU, 0x3F4A0B01U},
    {0xC01B7C504816F006ULL, 0xBF0E0AD2U, 0x3F54FA97U},
    {0xC01B31758E219653ULL, 0xBEFC3169U, 0x3F5ECA68U},
    {0xC01AE69AD42C3C9FULL, 0xBEDAFF38U, 0x3F676678U},
    {0xC01A9BC01A36E2EBULL, 0xBEB89639U, 0x3F6EC8C6U},
    {0xC01A50E560418937ULL, 0xBE953C7EU, 0x3F74E248U},
    {0xC01A060AA64C2F83ULL, 0xBE621563U, 0x3F79AEBDU},
    {0xC019BB2FEC56D5D0ULL, 0xBE189511U, 0x3F7D2460U},
    {0xC019705532617C1CULL, 0xBD9C88BCU, 0x3F7F404AU},
    {0xC019257A786C2268ULL, 0xBB5BE93CU, 0x3F7FFFA2U},
    {0xC018DA9FBE76C8B4ULL, 0x3D8EA16DU, 0x3F7F60E0U},
    {0xC0188FC504816F00ULL, 0x3E11C88DU, 0x3F7D6473U},
    {0xC01844EA4A8C154CULL, 0x3E5B6038U, 0x3F7A0E68U},
    {0xC017FA0F9096BB99ULL, 0x3E91F230U, 0x3F756111U},
    {0xC017AF34D6A161E5ULL, 0x3EB560ACU, 0x3F6F65F6U},
    {0xC017645A1CAC0831ULL, 0x3ED7E2D8U, 0x3F682142U},
    {0xC017197F62B6AE7DULL, 0x3EF9326EU, 0x3F5FA1C3U},
    {0xC016CEA4A8C154C9ULL, 0x3F0C9C18U, 0x3F55ED65U},
    {0xC01683C9EECBFB16ULL, 0x3F1BD973U, 0x3F4B17EEU},
    {0xC01638EF34D6A162ULL, 0x3F2A41F7U, 0x3F3F2D19U},
    {0xC015EE147AE147AEULL, 0x3F37C655U, 0x3F3238AAU},
    {0xC015A339C0EBEDFAULL, 0x3F444B06U, 0x3F245503U},
    {0xC015585F06F69446ULL, 0x3F4FC74FU, 0x3F158BD5U},
    {0xC0150D844D013A92ULL, 0x3F5A23CCU, 0x3F05FB3CU},
    {0xC014C2A9930BE0DFULL, 0x3F635943U, 0x3EEB5C28U},
    {0xC01477CED916872BULL, 0x3F6B54F1U, 0x3EC98B1FU},
    {0xC0142CF41F212D77ULL, 0x3F721147U, 0x3EA69AF4U},
    {0xC013E219652BD3C3ULL, 0x3F77808CU, 0x3E82D2CEU},
    {0xC013973EAB367A0FULL, 0x3F7B9EF5U, 0x3E3C9746U},
    {0xC0134C63F141205CULL, 0x3F7E6420U, 0x3DE53F5CU},
    {0xC0130189374BC6A8ULL, 0x3F7FCE1DU, 0x3D1FC9B8U},
    {0xC012B6AE7D566CF4ULL, 0x3F7FDA0CU, 0xBD0B619AU},
    {0xC0126BD3C3611340ULL, 0x3F7E888FU, 0xBDDAE749U},
    {0xC01220F9096BB98CULL, 0x3F7BDA55U, 0xBE379222U},
    {0xC011D61E4F765FD9ULL, 0x3F77D4D1U, 0xBE804E77U},
    {0xC0118B4395810625ULL, 0x3F727AD3U, 0xBEA4308AU},
    {0xC0114068DB8BAC71ULL, 0x3F6BD740U, 0xBEC72636U},
    {0xC010F58E219652BDULL, 0x3F63EEBAU, 0xBEE91718U},
    {0xC010AAB367A0F909ULL, 0x3F5AD15CU, 0xBF04DF09U},
    {0xC0105FD8ADAB9F56ULL, 0x3F508582U, 0xBF14822DU},
    {0xC01014FDF3B645A2ULL, 0x3F452024U, 0xBF235521U},
    {0xC00F94467381D7DCULL, 0x3F38A934U, 0xBF314D8DU},
    {0xC00EFE90FF972474ULL, 0x3F2B3A16U, 0xBF3E4EFEU},
    {0xC00E68DB8BAC710CULL, 0x3F1CDC28U, 0xBF4A5061U},
    {0xC00DD32617C1BDA5ULL, 0x3F0DACACU, 0xBF553943U},
    {0xC00D3D70A3D70A3DULL, 0x3EFB7769U, 0xBF5EFEF1U},
    {0xC00CA7BB2FEC56D6ULL, 0x3EDA32ADU, 0xBF6796C1U},
    {0xC00C1205BC01A36EULL, 0x3EB7CEE6U, 0xBF6EEF33U},
    {0xC00B7C504816F006ULL, 0x3E946410U, 0xBF750327U},
    {0xC00AE69AD42C3C9FULL, 0x3E607499U, 0xBF79C63DU},
    {0xC00A50E560418937ULL, 0x3E16D5ACU, 0xBF7D3521U},
    {0xC009BB2FEC56D5D0ULL, 0x3D99028BU, 0xBF7F48D6U},
    {0xC009257A786C2268ULL, 0x3AD5A0D2U, 0xBF7FFFEAU},
    {0xC0088FC504816F00ULL, 0xBD9227F4U, 0xBF7F58E6U},
    {0xC007FA0F9096BB99ULL, 0xBE138847U, 0xBF7D5441U},
    {0xC007645A1CAC0831ULL, 0xBE5D1A05U, 0xBF79F615U},
    {0xC006CEA4A8C154C9ULL, 0xBE92CAF1U, 0xBF7540BCU},
    {0xC00638EF34D6A162ULL, 0xBEB63421U, 0xBF6F3DCEU},
    {0xC005A339C0EBEDFAULL, 0xBED8A47BU, 0xBF67F424U},
    {0xC0050D844D013A92ULL, 0xBEF9F7EEU, 0xBF5F6AA1U},
    {0xC00477CED916872BULL, 0xBF0CF54EU, 0xBF55B2A8U},
    {0xC003E219652BD3C3ULL, 0xBF1C331DU, 0xBF4AD300U},
    {0xC0034C63F141205CULL, 0xBF2A965CU, 0xBF3EE1CFU},
    {0xC002B6AE7D566CF4ULL, 0xBF3814FFU, 0xBF31E768U},
    {0xC00220F9096BB98CULL, 0xBF44938DU, 0xBF23FE3BU},
    {0xC0018B4395810625ULL, 0xBF50094CU, 0xBF152FFCU},
    {0xC000F58E219652BDULL, 0xBF5A5EE8U, 0xBF059AD0U},
    {0xC0005FD8ADAB9F56ULL, 0xBF638D2AU, 0xBEEA9330U},
    {0xBFFF94467381D7DCULL, 0xBF6B815FU, 0xBEC8BB1DU},
    {0xBFFE68DB8BAC710CULL, 0xBF7235FDU, 0xBEA5C501U},
    {0xBFFD3D70A3D70A3DULL, 0xBF779D5AU, 0xBE81F811U},
    {0xBFFC1205BC01A36EULL, 0xBF7BB28BU, 0xBE3AF343U},
    {0xBFFAE69AD42C3C9FULL, 0xBF7E70B0U, 0xBDE1BC2EU},
    {0xBFF9BB2FEC56D5D0ULL, 0xBF7FD232U, 0xBD191DF1U},
    {0xBFF88FC504816F00ULL, 0xBF7FD619U, 0x3D120D97U},
    {0xBFF7645A1CAC0831ULL, 0xBF7E7C60U, 0x3DDE38D4U},
    {0xBFF638EF34D6A162ULL, 0xBF7BC5F6U, 0x3E393668U},
    {0xBFF50D844D013A92ULL, 0xBF77B861U, 0x3E811D3CU},
    {0xBFF3E219652BD3C3ULL, 0xBF725677U, 0x3EA4FAD4U},
    {0xBFF2B6AE7D566CF4ULL, 0xBF6BAB2BU, 0x3EC7EAF3U},
    {0xBFF18B4395810625ULL, 0xBF63BB27U, 0x3EE9D539U},
    {0xBFF05FD8ADAB9F56ULL, 0xBF5A9694U, 0x3F053A4AU},
    {0xBFEE68DB8BAC710CULL, 0xBF5043D2U, 0x3F14D921U},
    {0xBFEC1205BC01A36EULL, 0xBF44D7E8U, 0x3F23A753U},
    {0xBFE9BB2FEC56D5D0ULL, 0xBF385F2AU, 0x3F319604U},
    {0xBFE7645A1CAC0831ULL, 0xBF2AE5F2U, 0x3F3E965FU},
    {0xBFE50D844D013A92ULL, 0xBF1C87B0U, 0x3F4A8DEAU},
    {0xBFE2B6AE7D566CF4ULL, 0xBF0D4E6CU, 0x3F55744DU},
    {0xBFE05FD8ADAB9F56ULL, 0xBEFAB248U, 0x3F5F3354U},
    {0xBFDC1205BC01A36EULL, 0xBED965F8U, 0x3F67C432U},
    {0xBFD7645A1CAC0831ULL, 0xBEB6FBB6U, 0x3F6F1577U},
    {0xBFD2B6AE7D566CF4ULL, 0xBE938B85U, 0x3F752207U},
    {0xBFCC1205BC01A36EULL, 0xBE5EBB20U, 0x3F79DD91U},
    {0xBFC2B6AE7D566CF4ULL, 0xBE151629U, 0x3F7D44C7U},
    {0xBFB2B6AE7D566CF4ULL, 0xBD957C3CU, 0x3F7F50BBU},
    {0x0000000000000000ULL, 0x00000000U, 0x3F800000U},
    {0x3FB2B6AE7D566CF4ULL, 0x3D957C3CU, 0x3F7F5131U},
    {0x3FC2B6AE7D566CF4ULL, 0x3E151629U, 0x3F7D45B1U},
    {0x3FCC1205BC01A36EULL, 0x3E5EBB20U, 0x3F79DEEFU},
    {0x3FD2B6AE7D566CF4ULL, 0x3E938B85U, 0x3F7523D7U},
    {0x3FD7645A1CAC0831ULL, 0x3EB6FBB6U, 0x3F6F17B6U},
    {0x3FDC1205BC01A36EULL, 0x3ED965F8U, 0x3F67C6DEU},
    {0x3FE05FD8ADAB9F56ULL, 0x3EFAB248U, 0x3F5F3667U},
    {0x3FE2B6AE7D566CF4ULL, 0x3F0D4E6CU, 0x3F5577C5U},
    {0x3FE50D844D013A92ULL, 0x3F1C87B0U, 0x3F4A91C2U},
    {0x3FE7645A1CAC0831ULL, 0x3F2AE5F2U, 0x3F3E9A91U},
    {0x3FE9BB2FEC56D5D0ULL, 0x3F385F2AU, 0x3F319A8AU},
    {0x3FEC1205BC01A36EULL, 0x3F44D7E8U, 0x3F23AC28U},
    {0x3FEE68DB8BAC710CULL, 0x3F5043D2U, 0x3F14DE3EU},
    {0x3FF05FD8ADAB9F56ULL, 0x3F5A9694U, 0x3F053FA8U},
    {0x3FF18B4395810625ULL, 0x3F63BB27U, 0x3EE9E066U},
    {0x3FF2B6AE7D566CF4ULL, 0x3F6BAB2BU, 0x3EC7F685U},
    {0x3FF3E219652BD3C3ULL, 0x3F725677U, 0x3EA506B9U},
    {0x3FF50D844D013A92ULL, 0x3F77B861U, 0x3E812965U},
    {0x3FF638EF34D6A162ULL, 0x3F7BC5F6U, 0x3E394F20U},
    {0x3FF7645A1CAC0831ULL, 0x3F7E7C60U, 0x3DDE6ACCU},
    {0x3FF88FC504816F00ULL, 0x3F7FD619U, 0x3D12720FU},
    {0x3FF9BB2FEC56D5D0ULL, 0x3F7FD232U, 0xBD191DF1U},
    {0x3FFAE69AD42C3C9FULL, 0x3F7E70B0U, 0xBDE1BC2EU},
    {0x3FFC1205BC01A36EULL, 0x3F7BB28BU, 0xBE3AF343U},
    {0x3FFD3D70A3D70A3DULL, 0x3F779D5AU, 0xBE81F811U},
    {0x3FFE68DB8BAC710CULL, 0x3F7235FDU, 0xBEA5C501U},
    {0x3FFF94467381D7DCULL, 0x3F6B815FU, 0xBEC8BB1DU},
    {0x40005FD8ADAB9F56ULL, 0x3F638D2AU, 0xBEEA9330U},
    {0x4000F58E219652BDULL, 0x3F5A5EE8U, 0xBF059AD0U},
    {0x40018B4395810625ULL, 0x3F50094CU, 0xBF152FFCU},
    {0x400220F9096BB98CULL, 0x3F44938DU, 0xBF23FE3BU},
    {0x4002B6AE7D566CF4ULL, 0x3F3814FFU, 0xBF31E768U},
    {0x40034C63F141205CULL, 0x3F2A965CU, 0xBF3EE1CFU},
    {0x4003E219652BD3C3ULL, 0x3F1C331DU, 0xBF4AD300U},
    {0x400477CED916872BULL, 0x3F0CF54EU, 0xBF55B2A8U},
    {0x40050D844D013A92ULL, 0x3EF9F7EEU, 0xBF5F6AA1U},
    {0x4005A339C0EBEDFAULL, 0x3ED8A47BU, 0xBF67F424U},
    {0x400638EF34D6A162ULL, 0x3EB63421U, 0xBF6F3DCEU},
    {0x4006CEA4A8C154C9ULL, 0x3E92CAF1U, 0xBF7540BCU},
    {0x4007645A1CAC0831ULL, 0x3E5D1A05U, 0xBF79F615U},
    {0x4007FA0F9096BB99ULL, 0x3E138847U, 0xBF7D5441U},
    {0x40088FC504816F00ULL, 0x3D9227F4U, 0xBF7F58E6U},
    {0x4009257A786C2268ULL, 0xBAD5A0D2U, 0xBF7FFFEAU},
    {0x4009BB2FEC56D5D0ULL, 0xBD99028BU, 0xBF7F48D6U},
    {0x400A50E560418937ULL, 0xBE16D5ACU, 0xBF7D3521U},
    {0x400AE69AD42C3C9FULL, 0xBE607499U, 0xBF79C63DU},
    {0x400B7C504816F006ULL, 0xBE946410U, 0xBF750327U},
    {0x400C1205BC01A36EULL, 0xBEB7CEE6U, 0xBF6EEF33U},
    {0x400CA7BB2FEC56D6ULL, 0xBEDA32ADU, 0xBF6796C1U},
    {0x400D3D70A3D70A3DULL, 0xBEFB7769U, 0xBF5EFEF1U},
    {0x400DD32617C1BDA5ULL, 0xBF0DACACU, 0xBF553943U},
    {0x400E68DB8BAC710CULL, 0xBF1CDC28U, 0xBF4A5061U},
    {0x400EFE90FF972474ULL, 0xBF2B3A16U, 0xBF3E4EFEU},
    {0x400F94467381D7DCULL, 0xBF38A934U, 0xBF314D8DU},
    {0x401014FDF3B645A2ULL, 0xBF452024U, 0xBF235521U},
    {0x40105FD8ADAB9F56ULL, 0xBF508582U, 0xBF14822DU},
    {0x4010AAB367A0F909ULL, 0xBF5AD15CU, 0xBF04DF09U},
    {0x4010F58E219652BDULL, 0xBF63EEBAU, 0xBEE91718U},
    {0x40114068DB8BAC71ULL, 0xBF6BD740U, 0xBEC72636U},
    {0x40118B4395810625ULL, 0xBF727AD3U, 0xBEA4308AU},
    {0x4011D61E4F765FD9ULL, 0xBF77D4D1U, 0xBE804E77U},
    {0x401220F9096BB98CULL, 0xBF7BDA55U, 0xBE379222U},
    {0x40126BD3C3611340ULL, 0xBF7E888FU, 0xBDDAE749U},
    {0x4012B6AE7D566CF4ULL, 0xBF7FDA0CU, 0xBD0B619AU},
    {0x40130189374BC6A8ULL, 0xBF7FCE1DU, 0x3D1FC9B8U},
    {0x40134C63F141205CULL, 0xBF7E6420U, 0x3DE53F5CU},
    {0x4013973EAB367A0FULL, 0xBF7B9EF5U, 0x3E3C9746U},
    {0x4013E219652BD3C3ULL, 0xBF77808CU, 0x3E82D2CEU},
    {0x40142CF41F212D77ULL, 0xBF721147U, 0x3EA69AF4U},
    {0x401477CED916872BULL, 0xBF6B54F1U, 0x3EC98B1FU},
    {0x4014C2A9930BE0DFULL, 0xBF635943U, 0x3EEB5C28U},
    {0x40150D844D013A92ULL, 0xBF5A23CCU, 0x3F05FB3CU},
    {0x4015585F06F69446ULL, 0xBF4FC74FU, 0x3F158BD5U},
    {0x4015A339C0EBEDFAULL, 0xBF444B06U, 0x3F245503U},
    {0x4015EE147AE147AEULL, 0xBF37C655U, 0x3F3238AAU},
    {0x401638EF34D6A162ULL, 0xBF2A41F7U, 0x3F3F2D19U},
    {0x401683C9EECBFB16ULL, 0xBF1BD973U, 0x3F4B17EEU},
    {0x4016CEA4A8C154C9ULL, 0xBF0C9C18U, 0x3F55ED65U},
    {0x4017197F62B6AE7DULL, 0xBEF9326EU, 0x3F5FA1C3U},
    {0x4017645A1CAC0831ULL, 0xBED7E2D8U, 0x3F682142U},
    {0x4017AF34D6A161E5ULL, 0xBEB560ACU, 0x3F6F65F6U},
    {0x4017FA0F9096BB99ULL, 0xBE91F230U, 0x3F756111U},
    {0x401844EA4A8C154CULL, 0xBE5B6038U, 0x3F7A0E68U},
    {0x40188FC504816F00ULL, 0xBE11C88DU, 0x3F7D6473U},
    {0x4018DA9FBE76C8B4ULL, 0xBD8EA16DU, 0x3F7F60E0U},
    {0x4019257A786C2268ULL, 0x3B5BE93CU, 0x3F7FFFA2U},
    {0x4019705532617C1CULL, 0x3D9C88BCU, 0x3F7F404AU},
    {0x4019BB2FEC56D5D0ULL, 0x3E189511U, 0x3F7D2460U},
    {0x401A060AA64C2F83ULL, 0x3E621563U, 0x3F79AEBDU},
    {0x401A50E560418937ULL, 0x3E953C7EU, 0x3F74E248U},
    {0x401A9BC01A36E2EBULL, 0x3EB89639U, 0x3F6EC8C6U},
    {0x401AE69AD42C3C9FULL, 0x3EDAFF38U, 0x3F676678U},
    {0x401B31758E219653ULL, 0x3EFC3169U, 0x3F5ECA68U},
    {0x401B7C504816F006ULL, 0x3F0E0AD2U, 0x3F54FA97U},
    {0x401BC72B020C49BAULL, 0x3F1D357AU, 0x3F4A0B01U},
    {0x401C1205BC01A36EULL, 0x3F2B8E19U, 0x3F3E0346U},
    {0x401C5CE075F6FD22ULL, 0x3F38F777U, 0x3F30FBE7U},
    {0x401CA7BB2FEC56D6ULL, 0x3F456839U, 0x3F22FDFBU},
    {0x401CF295E9E1B089ULL, 0x3F50C70AU, 0x3F142600U},
    {0x401D3D70A3D70A3DULL, 0x3F5B0BFAU, 0x3F047E50U},
    {0xDF9918F1A7625C6DULL, 0x00000000U, 0x00000000U},
    {0xDA5AB45F22AFB6BBULL, 0x00000000U, 0x00000000U},
    {0xE4FD6AB1243CA4BFULL, 0x00000000U, 0x00000000U},
    {0xF2B3033580788D18ULL, 0x00000000U, 0x00000000U},
    {0xCF2D030B0555147EULL, 0x00000000U, 0x00000000U},
    {0xD050549134E50336ULL, 0x00000000U, 0x00000000U},
    {0xF46C3F5218A4E76BULL, 0x00000000U, 0x00000000U},
    {0xDC901140C911A4DAULL, 0x00000000U, 0x00000000U},
    {0xE2425092037D9563ULL, 0x00000000U, 0x00000000U},
    {0xF541BD7AA89ACE59ULL, 0x00000000U, 0x00000000U},
    {0xF9D32A68B199DC14ULL, 0x00000000U, 0x00000000U},
    {0xC4F8321F7171C492ULL, 0x00000000U, 0x00000000U},
    {0xCB1111D807400DE8ULL, 0x00000000U, 0x00000000U},
    {0xC69D8B21B5C51A78ULL, 0x00000000U, 0x00000000U},
    {0xE7862A4E16D78F3AULL, 0x00000000U, 0x00000000U},
    {0xEE9D39883D75235DULL, 0x00000000U, 0x00000000U},
    {0xC271568D219BBF47ULL, 0x3F5D72CEU, 0x3F007064U},
    {0xC6E55F75E635864FULL, 0x00000000U, 0x00000000U},
    {0xCA2266A531A5E28CULL, 0x00000000U, 0x00000000U},
    {0xDF261F2F4E02EFFEULL, 0x00000000U, 0x00000000U},
    {0xCB65EE2C427996C5ULL, 0x00000000U, 0x00000000U},
    {0xCCABE1C0FD1673D2ULL, 0x00000000U, 0x00000000U},
    {0xCA010CE5ADF457D1ULL, 0x00000000U, 0x00000000U},
    {0xDBEEA5BD52A572D7ULL, 0x00000000U, 0x00000000U},
    {0xDA0AD1B218B5D112ULL, 0x00000000U, 0x00000000U},
    {0xCACD2C69F44798DBULL, 0x00000000U, 0x00000000U},
    {0xCB2CBC9C3CDF2576ULL, 0x00000000U, 0x00000000U},
    {0xE686A69BE6408E6EULL, 0x00000000U, 0x00000000U},
    {0xDAE17F1CBF9437ACULL, 0x00000000U, 0x00000000U},
    {0xE5E14E016151DF67ULL, 0x00000000U, 0x00000000U},
    {0xFD5B22A9DBC6E76DULL, 0x00000000U, 0x00000000U},
    {0xEC9516B050F7D059ULL, 0x00000000U, 0x00000000U},
    {0xDEC0CC6B0E835C20ULL, 0x00000000U, 0x00000000U},
    {0xDAECF5D9EBE517BCULL, 0x00000000U, 0x00000000U},
    {0xCB9F6F9CD034C66AULL, 0x00000000U, 0x00000000U},
    {0xE39A8EF9E4236D77ULL, 0x00000000U, 0x00000000U},
    {0xDA427A809CD7B79EULL, 0x00000000U, 0x00000000U},
    {0xE84D0734E5BD940DULL, 0x00000000U, 0x00000000U},
    {0xD615F43CEC5D53BEULL, 0x00000000U, 0x00000000U},
    {0xCFC97072A4FA6056ULL, 0x00000000U, 0x00000000U},
    {0xF32D2516D6003558ULL, 0x00000000U, 0x00000000U},
    {0xD43829DD672E903CULL, 0x00000000U, 0x00000000U},
    {0xDFC58464471709B6ULL, 0x00000000U, 0x00000000U},
    {0xDF76FC00738B61B8ULL, 0x00000000U, 0x00000000U},
    {0xE01218AE48BCF012ULL, 0x00000000U, 0x00000000U},
    {0xEDBD15551D126FCEULL, 0x00000000U, 0x00000000U},
    {0xFA6D22B19159ACA5ULL, 0x00000000U, 0x00000000U},
    {0xFE0C4DC422215A7CULL, 0x00000000U, 0x00000000U},
    {0xF41B4EA477AC881CULL, 0x00000000U, 0x00000000U},
    {0xEB2E07DF45C31744ULL, 0x00000000U, 0x00000000U},
    {0xD80C1650A55E586CULL, 0x00000000U, 0x00000000U},
    {0xEDBBF5886DD98FEBULL, 0x00000000U, 0x00000000U},
    {0xD2C95433997B276CULL, 0x00000000U, 0x00000000U},
    {0xF18064A87607F328ULL, 0x00000000U, 0x00000000U},
    {0xE24879DD84137B13ULL, 0x00000000U, 0x00000000U},
    {0xC97B98E663F9BE9DULL, 0x00000000U, 0x00000000U},
    {0xCE732972BF41D696ULL, 0x00000000U, 0x00000000U},
    {0xC7EE0B62F37F3088ULL, 0x00000000U, 0x00000000U},
    {0xFCD01D0C809DF272ULL, 0x00000000U, 0x00000000U},
    {0xDC1BE65589E1380FULL, 0x00000000U, 0x00000000U},
    {0xE2B6D73BAEB9A1CBULL, 0x00000000U, 0x00000000U},
    {0xE4CA8F5FFEC75850ULL, 0x00000000U, 0x00000000U},
    {0xE926E5F2533991E5ULL, 0x00000000U, 0x00000000U},
    {0xE77BC4F624B3DA17ULL, 0x00000000U, 0x00000000U},
    {0xEE1287003F93D23FULL, 0x00000000U, 0x00000000U},
    {0xFD244C0FF4C7F763ULL, 0x00000000U, 0x00000000U},
    {0xC673DCD667B11427ULL, 0x00000000U, 0x00000000U},
    {0xC22DBC9E710B71A4ULL, 0xBF72BF00U, 0xBEA29BA0U},
    {0xFEB0D33103FDC478ULL, 0x00000000U, 0x00000000U},
    {0xD005B25E92DC3A31ULL, 0x00000000U, 0x00000000U},
    {0xD2F4FA815F8C5DACULL, 0x00000000U, 0x00000000U},
    {0xD53B5AE385B1C6E0ULL, 0x00000000U, 0x00000000U},
    {0xD0D80D507A58115CULL, 0x00000000U, 0x00000000U},
    {0xC3D00F7C10859089ULL, 0x00000000U, 0x00000000U},
    {0xDEF6CF0A46DA8716ULL, 0x00000000U, 0x00000000U},
    {0xED2F745EB4A0A38AULL, 0x00000000U, 0x00000000U},
    {0xEB08D7BC63BAB6D8ULL, 0x00000000U, 0x00000000U},
    {0xCF2A56254262C64AULL, 0x00000000U, 0x00000000U},
    {0xE9A8A8FC1D253D49ULL, 0x00000000U, 0x00000000U},
    {0xC171FC2E3BEBDA9AULL, 0xBF1C2E23U, 0x3F4AD6D5U},
    {0xE459AA8EB770F84FULL, 0x00000000U, 0x00000000U},
    {0xF7AB9300097BDBE2ULL, 0x00000000U, 0x00000000U},
    {0xE921A9120BC328A5ULL, 0x00000000U, 0x00000000U},
    {0xD6EFCA820F1D8018ULL, 0x00000000U, 0x00000000U},
    {0xD9AA9B6286FA2128ULL, 0x00000000U, 0x00000000U},
    {0xF618A279A64A1314ULL, 0x00000000U, 0x00000000U},
    {0xE0B854B49B99D247ULL, 0x00000000U, 0x00000000U},
    {0xCD171256F9AC4630ULL, 0x00000000U, 0x00000000U},
    {0xD8E185909624A58FULL, 0x00000000U, 0x00000000U},
    {0xD01FB2B2BC750E8AULL, 0x00000000U, 0x00000000U},
    {0xFC4D088EFBA903C9ULL, 0x00000000U, 0x00000000U},
    {0xEC7FB41710AD95D6ULL, 0x00000000U, 0x00000000U},
    {0xC24FB0207A375DDAULL, 0x3EA1A14FU, 0x3F72E8C8U},
    {0xC1F1FCAC19E557CCULL, 0xBF67E6D7U, 0xBED8DD67U},
    {0xC4A8318D8B11DD4BULL, 0x00000000U, 0x00000000U},
    {0xDCB3C8E97C1213B2ULL, 0x00000000U, 0x00000000U},
    {0xC68BFFD3DC0F0F4EULL, 0x00000000U, 0x00000000U},
    {0xDE0979C30CBF8F32ULL, 0x00000000U, 0x00000000U},
    {0xD79A5A1914ACF4A5ULL, 0x00000000U, 0x00000000U},
    {0xD98259FFA0BBD9AFULL, 0x00000000U, 0x00000000U},
    {0x403D303FA5D5EBDBULL, 0xBF4ABFD3U, 0xBF1C4C00U},
    {0x40038F31E3F382E7ULL, 0x3F24468FU, 0xBF44571FU},
    {0x42011DCD93061DD0ULL, 0xBEB9BB1EU, 0x3F6E8FF8U},
    {0x446231C4B9C5C683ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x4435C2BCD01FA670ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x401C5282B4ADEC87ULL, 0x3F372CF8U, 0x3F32D646U},
    {0x41111C4D300B6D5CULL, 0x3F297C8AU, 0xBF3FDC35U},
    {0x402867CA4E67906FULL, 0xBEB62863U, 0x3F6F400AU},
    {0x412671C09204AAC8ULL, 0xBCA4EC27U, 0xBF7FF2B8U},
    {0x433E88A27A16E5E2ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x425656B7F900825EULL, 0xBF7FFF64U, 0xBB8D5F09U},
    {0x444547470B71E2B4ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x430C97111468BBC8ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x40782400045E4F82ULL, 0x3E292959U, 0xBF7C7B94U},
    {0x42EE0B7DBEAA9D0DULL, 0xBF54DB31U, 0x3F0E39DAU},
    {0x41F9A738D0166665ULL, 0x3F7FDB51U, 0xBD0906C3U},
    {0x401C4AD1D5F1C0C2ULL, 0x3F35D0DFU, 0x3F343821U},
    {0x430DC0BC4F5FA030ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x40D0FA61C3CF612AULL, 0xBD3D36AEU, 0x3F7FBA0AU},
    {0x42036CD1EC1206C4ULL, 0x3CE2F377U, 0x3F7FE6D8U},
    {0x428C0307090859BAULL, 0x3F7BD14DU, 0xBE3857ECU},
    {0x412273DF991BF1E3ULL, 0xBE8196D2U, 0x3F77AA17U},
    {0x40C9E956726E0B61ULL, 0x3E88CB20U, 0xBF76B1A4U},
    {0x449BF6BC96A23783ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x42B0CC8EC992EAE0ULL, 0x3E870ADAU, 0xBF76EF5BU},
    {0x42A57DB4E8DF3A66ULL, 0xBF34768FU, 0xBF3592E7U},
    {0x42724BD63BCDB3D9ULL, 0xBF03FD32U, 0xBF5B59E0U},
    {0x44A18D49424B2931ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x429A32511A7755B7ULL, 0x3F7FFFECU, 0xBAC90FD5U},
    {0x438339C1ABCEFDCDULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x439076541B451404ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x41AC07EE5C385CCCULL, 0x3F5E1605U, 0x3EFEAAB6U},
    {0x43AD0F73733C5351ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x4376E935C76BB168ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x406D74CC44E4B716ULL, 0xBCF8EED2U, 0xBF7FE1BCU},
    {0x4179E0B27BE8A8A7ULL, 0x3F4834A8U, 0x3F1F8AC7U},
    {0x44DC9E61F15748A2ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x406F46AA718CB7CBULL, 0xBF665442U, 0x3EDF77D1U},
    {0x435E8B3E70F8BDFAULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x4036A16807FAADD6ULL, 0xBF18BC49U, 0xBF4D720FU},
    {0x4210B6D9C4D74489ULL, 0x3F42D1EFU, 0xBF261363U},
    {0x4075D189DF18F9B4ULL, 0xBEBD9CEAU, 0xBF6DCC34U},
    {0x42FC77703C348DCAULL, 0x3F45E403U, 0xBF226799U},
    {0x40F43455C3810D29ULL, 0x3F7FBFB9U, 0x3D355E1FU},
    {0x4040FF4F899AA2C8ULL, 0x3F08A0A1U, 0xBF587E0BU},
    {0x4215941CE5EB242EULL, 0x3F0AC77DU, 0x3F571E8CU},
    {0x443D8D6771BA313DULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x405168211A5A9BA1ULL, 0x3EFAD326U, 0x3F5F2D2CU},
    {0x40A1FEBF78162D57ULL, 0xBF0DACACU, 0xBF553943U},
    {0x411360DCD75478B0ULL, 0xBED3D3D7U, 0x3F691015U},
    {0x4251F2956104FB6FULL, 0xBF68ACE7U, 0xBED58638U},
    {0x42EE9CAE97F228A7ULL, 0xBF5B941AU, 0x3F039C3DU},
    {0x421BAB4912AA84C1ULL, 0x3F54217BU, 0xBF0F4E44U},
    {0x44B482BCD0BC2345ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x439BAE3782562BAEULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x4214EBFB35AB30C7ULL, 0x3F6773E6U, 0x3EDAC66BU},
    {0x40FFBC27D20E497AULL, 0xBD48325DU, 0x3F7FB1ADU},
    {0x429A107A344086CBULL, 0xBF6136D0U, 0x3EF36E38U},
    {0x402D1A54989A5607ULL, 0x3F6A5AD9U, 0xBECE0BEAU},
    {0x41222C818C674BB9ULL, 0x3EE83736U, 0x3F6427D4U},
    {0x43D61F996EC6F8B0ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x404233991884B16AULL, 0xBF766583U, 0x3E8AEBBBU},
    {0x443A0323C1342A2AULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x416480C07AAEDD69ULL, 0x3F312948U, 0x3F38CC01U},
    {0x4292757CB7BE3A43ULL, 0xBF73FCAAU, 0xBE9B0059U},
    {0x43B528F84CE1A27FULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x4115B7BD5A796483ULL, 0x3E891FE3U, 0x3F76A5E0U},
    {0x42148985339507FDULL, 0xBF7FFF4EU, 0x3B96CBC1U},
    {0x40D773C3ABEC01F1ULL, 0x3F2964FEU, 0x3F3FF100U},
    {0x4275BF1D1AEE0056ULL, 0xBF45C41CU, 0x3F228E71U},
    {0x401FD7F2DA65F66DULL, 0x3F7E89E7U, 0xBDDA8354U},
    {0x430CCE1D9B40734BULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x448C6AFBE87E36CAULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x43FA428E2D011720ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x42E63D6E290C002FULL, 0xBDFAB273U, 0xBF7E1324U},
    {0x428C418DB34DB9ECULL, 0x3F7E1F5EU, 0x3DF7942CU},
    {0x444C194ADC9CA5D2ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x41270AF3E285E04DULL, 0x3E12DA2CU, 0xBF7D5A93U},
    {0x407395C78D6232F1ULL, 0xBF374BAFU, 0x3F32B6CBU},
    {0x41878D8D1766A066ULL, 0x3E889AB0U, 0xBF76B85AU},
    {0x409547A46890A966ULL, 0xBF7FE24EU, 0x3CF693E9U},
    {0x43F22A37552875A7ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x41963A32BE6303B4ULL, 0x3EE74BE7U, 0x3F64638EU},
    {0x41B882A0A7B5AF42ULL, 0x3EA0D68DU, 0xBF730A6BU},
    {0x4147407D6ACB61E0ULL, 0xBDBE6151U, 0xBF7EE43AU},
    {0x44719C388B597404ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x40A2E77AE8A4C961ULL, 0x3F279569U, 0x3F418645U},
    {0x427E0C6992598DA0ULL, 0x3F7FECE0U, 0x3CC5E6ADU},
    {0x43E79184B1D8E99FULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x440FF9CE5B4AA12FULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x4442F5C96B51DE32ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x422DC74B9226A7BCULL, 0xBF7FF277U, 0x3CA67E32U},
    {0x40C68664042307F1ULL, 0x3BACC96BU, 0xBF7FFF17U},
    {0x44732FC9B1B84F35ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x44ABDCFC219FBEEAULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x406B9C1BC226995CULL, 0x3F52B821U, 0x3F115F90U},
    {0x4142D7F73DA1D290ULL, 0x3F111C4DU, 0x3F52E679U},
    {0x444EAE4B933BCE9CULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x42411DB1112B4F21ULL, 0x3F4C5F1EU, 0xBF1A2B6BU},
    {0x411C6C5BD3CFA8C9ULL, 0x3F2DF229U, 0xBF3BD398U},
    {0xC05354C7AD43A65CULL, 0xBF6FFC04U, 0xBEB24098U},
    {0xC04D24C8837279AAULL, 0xBF7C66B3U, 0xBE2B1905U},
    {0xC05013BC806DD357ULL, 0xBF7EDC95U, 0x3DC0EBE6U},
    {0xC022088C23E1F23FULL, 0xBECB3637U, 0xBF6AF90DU},
    {0xC048254C3DA9111CULL, 0x3F6B750DU, 0xBEC8F4E8U},
    {0xC0322B0F4F360E11ULL, 0x3F213E9DU, 0x3F46D64BU},
    {0xC04380CE837D59B9ULL, 0xBF77275EU, 0x3E856E8BU},
    {0xC05884FFBFCB2823ULL, 0x3F22B069U, 0xBF45A82CU},
    {0xC02544E76628D3D3ULL, 0x3F6F7E69U, 0xBEB4DF62U},
    {0xC035BABC43BB30C9ULL, 0xBE847BD6U, 0xBF774800U},
    {0xC03C972CC024D48BULL, 0x3E9F34C3U, 0xBF734F26U},
    {0xC055C1673FA73BB3ULL, 0x3F4F2557U, 0x3F166BE0U},
    {0xC03317F84430A256ULL, 0xBE77620AU, 0x3F786ACEU},
    {0xC04B984DCC386B66ULL, 0x3F7A451AU, 0x3E577145U},
    {0xC0559B85645E244CULL, 0x3F7FD532U, 0x3D1403ECU},
    {0xC047BF5346707C0FULL, 0x3EB98090U, 0xBF6E9B5BU},
    {0xC01C3E2B32889CF8ULL, 0xBF3392BAU, 0x3F36743DU},
    {0xC03FB77FD43AFAD4ULL, 0xBE97B918U, 0x3F748069U},
    {0xC04D26083FF9CE76ULL, 0xBF7BF887U, 0xBE34F662U},
    {0xC02CAF2C922E5576ULL, 0xBF7AA54FU, 0xBE5055B4U},
    {0xC022FBD4EFA3EC00ULL, 0x3D892547U, 0xBF7F6CE4U},
    {0xC048F075B96F0AEAULL, 0x3EC135ABU, 0x3F6D12A2U},
    {0xC03136B55B337DE5ULL, 0x3F7F752FU, 0xBD853A29U},
    {0xC02F5CEF67E24D71ULL, 0xBCD8BE9EU, 0xBF7FE90FU},
    {0xC025303B34BBED84ULL, 0x3F6BA643U, 0xBEC80DA7U},
    {0xC02EA147561D1F57ULL, 0xBEC411E9U, 0xBF6C7C27U},
    {0xC05826421B0E558CULL, 0xBF3624D6U, 0xBF33E344U},
    {0xC055867D52D67B25ULL, 0x3F752207U, 0xBE93978EU},
    {0xC02F4C14E9C07F80ULL, 0xBD735480U, 0xBF7F8C41U},
    {0xC0584A67C6308EFAULL, 0xBE664B6CU, 0xBF797122U},
    {0xC053D6A88082C969ULL, 0x3F3A2677U, 0xBF2FBD1AU},
    {0xC0278CB2293F54B5ULL, 0x3F3624D6U, 0x3F33E344U},
    {0xC052C728D21865A2ULL, 0x3E90A0CBU, 0x3F7592FEU},
    {0xC046B82DFEE137B0ULL, 0xBF7E5482U, 0x3DE98A1FU},
    {0xC049504AD92963B6ULL, 0xBEB531AAU, 0x3F6F6EDCU},
    {0xBFF86B53E41CC382ULL, 0xBF7FBE9BU, 0x3D368B6AU},
    {0xC021EE0C2DF3D745ULL, 0xBEE34233U, 0xBF65666AU},
    {0xC052504F8F309168ULL, 0x3F5728C3U, 0xBF0AB7A5U},
    {0xC053BF42ECCFE7ACULL, 0x3EDE0DBFU, 0xBF66ABBCU},
    {0xC0560EEF7F9689CCULL, 0xBE87F11AU, 0x3F76CFC4U},
    {0xC00551905A5DC7D4ULL, 0xBEEAF7B2U, 0xBF63733CU},
    {0xC044BDB10F73D5A1ULL, 0x3F19210FU, 0xBF4D26FDU},
    {0xC04441040928D060ULL, 0xBEA74145U, 0xBF71F499U},
    {0xC04CA9CE01FF5DDEULL, 0xBF33A91DU, 0x3F365E32U},
    {0xC048961CF700F2B2ULL, 0x3F634DB4U, 0x3EEB88CBU},
    {0xC0491A6E87C6113AULL, 0x3D71C315U, 0x3F7F8DBEU},
    {0xC054D2E4A8AC779EULL, 0xBF7FC38FU, 0xBD2FE007U},
    {0xC027C7E86049F471ULL, 0x3F202CBBU, 0x3F47B32EU},
    {0xBFF68DA25E14C2D4ULL, 0xBF7CADB9U, 0x3E24517CU},
    {0xC0582AFD8160FDFEULL, 0xBF285C8EU, 0xBF40D91EU},
    {0xC054CE52FF7AC4E3ULL, 0xBF7FE56FU, 0x3CE93B53U},
    {0xC051FD3512F23FAEULL, 0xBE977113U, 0xBF748B92U},
    {0xC044F50A834A654FULL, 0x3F6100F4U, 0xBEF4351FU},
    {0xC0392A9F14471DA3ULL, 0xBD0A342FU, 0x3F7FDAAFU},
    {0xC043A8A075A387E4ULL, 0xBF7FB637U, 0xBD425026U},
    {0xC04304F43079FE39ULL, 0xBEAA8B89U, 0x3F71616FU},
    {0xC034E6485E7C7ECDULL, 0xBF632AFBU, 0xBEEC0EA5U},
    {0xC0216E8B739F7309ULL, 0xBF26A76EU, 0xBF42535BU},
    {0xC051E715BEEEFD4BULL, 0xBF1A1C5EU, 0xBF4C6A78U},
    {0xC04123218E0C9857ULL, 0xBE8F06BEU, 0xBF75CF00U},
    {0xC04EE8E5F3485952ULL, 0x3F591E6AU, 0x3F07A136U},
    {0xC058ABD2C1A651DDULL, 0x3F765991U, 0xBE8B4063U},
    {0xC02314BCAA316309ULL, 0x3DEC771FU, 0xBF7E49B1U},
    {0xC05783FE5D751623ULL, 0x3E3CC8AEU, 0x3F7B9CA4U},
    {0xC057CDB1D9ECAB6DULL, 0xBF529B92U, 0x3F1188EDU},
    {0xC03B737DFC1CE6D8ULL, 0xBF3BBE3EU, 0xBF2E0934U},
    {0xC04EB0EAA812BC12ULL, 0x3F7E2021U, 0x3DF76247U},
    {0xC05170D9EFABA6B7ULL, 0xBF1A8FABU, 0x3F4C1358U},
    {0xC040EABF6F3DFBF0ULL, 0xBF297C8AU, 0xBF3FDC35U},
    {0xC05257500554B782ULL, 0x3F650479U, 0xBEE4CBFEU},
    {0xBFDAFFB223792DF0ULL, 0xBED1A2AAU, 0x3F698C3AU},
    {0xC0535E9DF2679F1FULL, 0xBF5F8327U, 0xBEF9A02DU},
    {0xC051DC30CD78EDDDULL, 0xBF3A80F2U, 0xBF2F5D11U},
    {0xC04F528D0D46A508ULL, 0x3E3E53DAU, 0x3F7B8A08U},
    {0xC03C3CFFC7E57C52ULL, 0xBD1403ECU, 0xBF7FD532U},
    {0xC035703BB5F555D5ULL, 0xBF066B99U, 0xBF59DEA1U},
    {0xC058EEA753BD6006ULL, 0x3F380387U, 0x3F31F97AU},
    {0xC050B8A7B4C58623ULL, 0x3F4A639FU, 0xBF1CC353U},
    {0xC0538D37471573FAULL, 0xBEA78886U, 0xBF71E846U},
    {0xC04D9CF18A97DC09ULL, 0xBEE53C62U, 0xBF64E85EU},
    {0xC023CE8356F8A7ADULL, 0x3EEBC093U, 0xBF633F3EU},
    {0xC053283646732A45ULL, 0xBF714847U, 0x3EAB19B1U},
    {0xC036B080611F194AULL, 0x3F24939CU, 0xBF44168DU},
    {0xC0491F6271FBCF82ULL, 0x3CA67E32U, 0x3F7FF277U},
    {0xC052436D81207D61ULL, 0x3F371704U, 0xBF32ECC0U},
    {0xC04AB0438F57ABEAULL, 0xBCF693E9U, 0xBF7FE24EU},
    {0xC0493D0E4243A8ACULL, 0xBE56F66AU, 0x3F7A4BB4U},
    {0xC058A0167856ED1FULL, 0x3F65850FU, 0xBEE2C64CU},
    {0xC04D612B13E29DE4ULL, 0xBF4D66D0U, 0xBF18CB69U},
    {0xC057FBC74EDE8BB2ULL, 0xBF7E4BDEU, 0xBDEBE155U},
    {0xC053DAA5B19142C0ULL, 0x3F44BBC7U, 0xBF23CDF7U},
    {0xC051B51AF8EEE888ULL, 0xBF7D5A93U, 0xBE12DA2CU},
    {0xC0258BEC093072A7ULL, 0x3F79B2E6U, 0xBE61CBD9U},
    {0xC04E8656768EB251ULL, 0x3F7A4A62U, 0xBE570EFCU},
    {0xC02B7842175CCED2ULL, 0xBF6B8DAFU, 0x3EC8814EU},
    {0xC0551DFE72473FA7ULL, 0xBEB1A76BU, 0xBF701867U},
    {0xC03C27481F82DAD8ULL, 0xBDF6FE7BU, 0xBF7E21A5U},
    {0xC04C3797DDE88E7AULL, 0x3DE9BC0EU, 0x3F7E53CAU},
    {0xC05210009EF9D909ULL, 0xBBD8C4B0U, 0xBF7FFE91U},
    {0xC051852CADD4B037ULL, 0xBF528D47U, 0x3F119D9AU},
    {0xC001AA9DFD7CA83EULL, 0xBF4DB932U, 0xBF185C6AU},
    {0xC000B5F732F46098ULL, 0xBF5E6A36U, 0xBEFD8426U},
    {0xC002CCD25F8DAB77ULL, 0xBF3624D6U, 0xBF33E344U},
    {0xBFF35758ABCF1F3CULL, 0xBF6F6830U, 0x3EB5492BU},
    {0xBFFCA63E90F49F2FULL, 0xBF79D818U, 0xBE5F35C6U},
    {0xC0042601176703D2ULL, 0xBF156306U, 0xBF4FE4A8U},
    {0x4000F2A33BADCD2CULL, 0x3F5A9009U, 0xBF054A62U},
    {0x3FEB6F6C4EB87C09ULL, 0x3F418E7EU, 0x3F278BE9U},
    {0xBFF0363D80B1221EULL, 0xBF593908U, 0x3F07713DU},
    {0x4008599B6781598CULL, 0x3DC82723U, 0xBF7EC645U},
    {0xBFFCEE804386E331ULL, 0xBF78D226U, 0xBE70CDDFU},
    {0xC0072D637B4CC32AULL, 0xBE77DBF9U, 0xBF786335U},
    {0x3FD4B4A6F6E44AC6ULL, 0x3EA2BF5EU, 0x3F72B903U},
    {0x3FEA1E7CBD56CA0DULL, 0x3F3A80F2U, 0x3F2F5D11U},
    {0x400463762FFB1289ULL, 0x3F0F14FAU, 0xBF544824U},
    {0x4003541B4A694272ULL, 0x3F29DF57U, 0xBF3F84C0U},
    {0xBFF843E911899AB1ULL, 0xBF7F9F89U, 0x3D5DC439U},
    {0xBFE264DACCE01571ULL, 0xBF0B2BBFU, 0x3F56DA52U},
    {0xC005A9349F713E29ULL, 0xBED74EACU, 0xBF6843A7U},
    {0xBFE9AFBF01EB7DA6ULL, 0xBF381DBBU, 0x3F31D9DAU},
    {0xBFFFDEE997B19C37ULL, 0xBF69A35DU, 0xBED146EEU},
    {0xBFD5000CE8E1174EULL, 0xBEA4FAD4U, 0x3F725677U},
    {0x400549955536A2C6ULL, 0x3EECC0FEU, 0xBF62FC8FU},
    {0xBFD57C24B1D127ECULL, 0xBEA8A567U, 0x3F71B4B2U},
    {0x40053BA47BCDE4F5ULL, 0x3EEFD6ADU, 0xBF622CEFU},
    {0x3FE7A8991266DD63ULL, 0x3F2C7B6AU, 0x3F3D2BF4U},
    {0x3FBA3FDDDF22B499ULL, 0x3DD187C8U, 0x3F7EA81BU},
    {0x3FEA589B5289A7B5ULL, 0x3F3BBE3EU, 0x3F2E0934U},
    {0x400019DE23F70127ULL, 0x3F676BD8U, 0xBEDAE880U},
    {0xBF8F1F1437586BD7ULL, 0xBC782D24U, 0x3F7FF863U},
    {0x3FD11C2A61F609D3ULL, 0x3E873B56U, 0x3F76E8B9U},
    {0x3FD6115E76157CB8ULL, 0x3EAD0AC7U, 0x3F70EF97U},
    {0xBFF39D3F2ED17CD9ULL, 0xBF70EB58U, 0x3EAD169BU},
    {0x3FE14178D3071F06ULL, 0x3F03711DU, 0x3F5BADEDU},
    {0xC0013A4E225C1795ULL, 0xBF55C3F2U, 0xBF0CDB13U},
    {0x3F97CEB0935294B7ULL, 0x3CBE0C9FU, 0x3F7FEE5DU},
    {0xC00130E1641C7E04ULL, 0xBF56694FU, 0xBF0BDEDCU},
    {0x4008A5339D74CE9CULL, 0x3D799A15U, 0xBF7F8634U},
    {0xBFFBD941670D531FULL, 0xBF7C52A5U, 0xBE2CEFC1U},
    {0xC006C8127E211054ULL, 0xBE945809U, 0xBF7504FAU},
    {0xBFFB2ED2F6B9E4CEULL, 0xBF7DE721U, 0xBE02CD9BU},
    {0xBFFEACFFF88BEE62ULL, 0xBF70CB68U, 0xBEADD3C7U},
    {0xBFFEABD260C3FB30ULL, 0xBF70D1CEU, 0xBEADB051U},
    {0xBFEEBC82F1A9F076ULL, 0xBF51C7F6U, 0x3F12B428U},
    {0xBFE2A3AFC132BFE1ULL, 0xBF0CD095U, 0x3F55C767U},
    {0xC00723C479168110ULL, 0xBE7C8627U, 0xBF7817FCU},
    {0xBFCAF4821D905E9DULL, 0xBE5600A9U, 0x3F7A578DU},
    {0x3FE2A2E6B1581DC0ULL, 0x3F0CCB56U, 0x3F55CE51U},
    {0xBFF00070C2B0C02EULL, 0xBF576CC1U, 0x3F0A48ADU},
    {0x400594647B4F75B4ULL, 0x3EDC0456U, 0xBF672883U},
    {0xC0078DFE1958A937ULL, 0xBE48BC3BU, 0xBF7B0875U},
    {0x4000CCBDFEB8BE60ULL, 0x3F5CFDCFU, 0xBF013949U},
    {0x4008C46BD3A77B4CULL, 0x3D3B408FU, 0xBF7FBB7BU},
    {0xBFF372D5D6B349CDULL, 0xBF700293U, 0x3EB21178U},
    {0x3FC75F29C80CA62FULL, 0x3E39E36CU, 0x3F7BBF20U},
    {0xC006DC7E1A5587B9ULL, 0xBE8F7353U, 0xBF75BF2EU},
    {0xBFF4E19DC2890CBFULL, 0xBF770334U, 0x3E866D40U},
    {0xBFFC5D33CE87B90CULL, 0xBF7ACCA8U, 0xBE4D5AA6U},
    {0xBFF25BA052972468ULL, 0xBF6962FCU, 0x3ED25A09U},
    {0x3FE9225FDC317E29ULL, 0x3F3504F3U, 0x3F3504F3U},
    {0x4007F495D047A384ULL, 0x3E1627A7U, 0xBF7D3B98U},
    {0x4007F495D047A382ULL, 0x3E164083U, 0xBF7D3B98U},
    {0x4011A792E00D73FEULL, 0xBF74A93BU, 0xBE96B0F7U},
    {0x4011A792E00D73FCULL, 0xBF74A762U, 0xBE96BCF9U},
    {0x3FE1938BCBC64DAAULL, 0x3F05A588U, 0x3F5A5859U},
    {0x3FE1938BCBC64DA8ULL, 0x3F05A02CU, 0x3F5A5859U},
    {0x4003FBE3253ACD94ULL, 0x3F199ED4U, 0xBF4CC8E1U},
    {0x4003FBE3253ACD92ULL, 0x3F19A3DAU, 0xBF4CC8E1U},
    {0x4008B8587FE5FE8BULL, 0x3D532DAEU, 0xBF7FA8D7U},
    {0x4008B8587FE5FE89ULL, 0x3D539214U, 0xBF7FA884U},
    {0x3FE21459F3D62B11ULL, 0x3F091024U, 0x3F583782U},
    {0x3FE21459F3D62B0FULL, 0x3F090AD6U, 0x3F583782U},
    {0x40120BB6457133A2ULL, 0xBF7AD93AU, 0xBE4C6467U},
    {0x40120BB6457133A0ULL, 0xBF7AD7F9U, 0xBE4C7D08U},
    {0x3FE985BA31BA9BACULL, 0x3F3735BFU, 0x3F32CD48U},
    {0x3FE985BA31BA9BAAULL, 0x3F37315CU, 0x3F32CD48U},
    {0x40108CBB729E20BFULL, 0xBF56D6E8U, 0xBF0B364BU},
    {0x40108CBB729E20BDULL, 0xBF56D37DU, 0xBF0B3B90U},
    {0x3FEB5B653A7155B6ULL, 0x3F41278CU, 0x3F28028DU},
    {0x3FEB5B653A7155B4ULL, 0x3F41236CU, 0x3F28028DU},
    {0x40100E7ABE14D244ULL, 0xBF44168DU, 0xBF24939CU},
    {0x40100E7ABE14D242ULL, 0xBF441283U, 0xBF24986DU},
    {0x4005ED0B58D5B230ULL, 0x3EC7C83EU, 0xBF6BB4FBU},
    {0x4005ED0B58D5B22EULL, 0x3EC7D3CFU, 0xBF6BB4FBU},
    {0x40154FDDD40BB3D2ULL, 0xBF510127U, 0x3F13D3F8U},
    {0x40154FDDD40BB3D0ULL, 0xBF5104C8U, 0x3F13D3F8U},
    {0x4010EB2D2510C8F0ULL, 0xBF62BF6EU, 0xBEEDAADBU},
    {0x4010EB2D2510C8EEULL, 0xBF62BC83U, 0xBEEDB5FCU},
    {0x3FFFD28ADDFE22AAULL, 0x3F69F2B6U, 0xBECFE32AU},
    {0x3FFFD28ADDFE22A8ULL, 0x3F69F2B6U, 0xBECFE32AU},
    {0x4013E75E670B01EBULL, 0xBF772901U, 0x3E856269U},
    {0x4013E75E670B01E9ULL, 0xBF772AA4U, 0x3E856269U},
    {0x40152EFA5C286E9BULL, 0xBF55A4D0U, 0x3F0D0A48U},
    {0x40152EFA5C286E99ULL, 0xBF55A846U, 0x3F0D0A48U},
    {0x40112F4F446739C2ULL, 0xBF6A25A0U, 0xBECEFD64U},
    {0x40112F4F446739C0ULL, 0xBF6A2316U, 0xBECF08E2U},
    {0x400B8F3B50CF2253ULL, 0xBE98F106U, 0xBF744FCEU},
    {0x400B8F3B50CF2251ULL, 0xBE98E508U, 0xBF7451AEU},
    {0x3FEEC4C2182196D5ULL, 0x3F51EF8CU, 0x3F1280A6U},
    {0x3FEEC4C2182196D3ULL, 0x3F51EBF3U, 0x3F1280A6U},
    {0x4010C2D396907F7CULL, 0xBF5DE3F3U, 0xBEFF590FU},
    {0x4010C2D396907F7AULL, 0xBF5DE0D1U, 0xBEFF63F4U},
    {0x3FF19DC199E0895CULL, 0x3F64444DU, 0x3EE7C731U},
    {0x3FF19DC199E0895AULL, 0x3F644174U, 0x3EE7D265U},
    {0x401579C982414189ULL, 0xBF4AC77FU, 0x3F1C420CU},
    {0x401579C982414187ULL, 0xBF4ACB55U, 0x3F1C420CU},
    {0x40056B7420EB32A7ULL, 0x3EE53126U, 0xBF64EB2EU},
    {0x40056B7420EB32A5ULL, 0x3EE53C62U, 0xBF64E85EU},
    {0x4015F5E14B315228ULL, 0xBF366704U, 0x3F33A029U},
    {0x4015F5E14B315226ULL, 0xBF366B6CU, 0x3F33A029U},
    {0x3FF2D6BCC7B5EA5EULL, 0x3F6C7286U, 0x3EC44057U},
    {0x3FF2D6BCC7B5EA5CULL, 0x3F6C701EU, 0x3EC44057U},
    {0x401457C76426E6D9ULL, 0xBF6E5DB0U, 0x3EBABCA4U},
    {0x401457C76426E6D7ULL, 0xBF6E5FFBU, 0x3EBABCA4U},
    {0x4014C62097A4E22FULL, 0xBF62F0EFU, 0x3EECED8FU},
    {0x4014C62097A4E22DULL, 0xBF62F3D8U, 0x3EECED8FU},
    {0x4012E05BC9EC2C77ULL, 0xBF7FFE86U, 0x3BDBE8EBU},
    {0x4012E05BC9EC2C75ULL, 0xBF7FFE91U, 0x3BD8C4B0U},
    {0x401489424AF4CD12ULL, 0xBF6993F1U, 0x3ED18BBCU},
    {0x401489424AF4CD10ULL, 0xBF699684U, 0x3ED18BBCU},
    {0x400789C5642181C4ULL, 0x3E4AC1ADU, 0xBF7AEE76U},
    {0x400789C5642181C2ULL, 0x3E4ADA4FU, 0xBF7AED37U},
    {0x401892A586E79848ULL, 0xBE0EDE18U, 0x3F7D7F04U},
    {0x401892A586E79846ULL, 0xBE0EF6FBU, 0x3F7D7F04U},
    {0x40023E9107FDB595ULL, 0x3F422E86U, 0xBF26D256U},
    {0x40023E9107FDB593ULL, 0x3F42329EU, 0xBF26D256U},
    {0x3FE4B7CB364ED34DULL, 0x3F1A6796U, 0x3F4C31ADU},
    {0x3FE4B7CB364ED34BULL, 0x3F1A6293U, 0x3F4C31ADU},
    {0x3FA4D02421C87559ULL, 0x3D267564U, 0x3F7FC9DCU},
    {0x3FA4D02421C87557ULL, 0x3D2610F1U, 0x3F7FC9DCU},
    {0x3FF9708585AB8226ULL, 0x3F7FF3F4U, 0xBC9D11ECU},
    {0x3FF9708585AB8224ULL, 0x3F7FF3F4U, 0xBC9D11ECU},
    {0x4004CBD24A95F9A1ULL, 0x3F0412BAU, 0xBF5B4CEAU},
    {0x4004CBD24A95F99FULL, 0x3F04181CU, 0xBF5B4CEAU},
    {0x3F646B9C347764A4ULL, 0x3B235CD7U, 0x3F7FFFCCU},
    {0x3F646B9C347764A2ULL, 0x3B1D1459U, 0x3F7FFFCCU},
    {0x40017421519CF872ULL, 0x3F51B259U, 0xBF12D831U},
    {0x40017421519CF870ULL, 0x3F51B5F3U, 0xBF12D831U},
    {0x3FDCAF790B3D9039ULL, 0x3EDDE073U, 0x3F66B6A2U},
    {0x3FDCAF790B3D9037ULL, 0x3EDDE073U, 0x3F66B6A2U},
    {0x3FEAA92180000000ULL, 0x3F3D73DBU, 0x3F2C2C6DU},
    {0x3FDAE72520000000ULL, 0x3ED0EB2AU, 0x3F69B7E4U},
    {0x401562C020000000ULL, 0xBF4E3F81U, 0x3F17A669U},
    {0xC0267393A0000000ULL, 0x3F7940C0U, 0x3E698BBAU},
    {0x3FF7F09520000000ULL, 0x3F7F49C6U, 0x3D989E4BU},
    {0x40232D1E80000000ULL, 0xBE267325U, 0xBF7C9868U},
    {0x4016B43F40000000ULL, 0xBF120F35U, 0x3F523E88U},
    {0xC0250AC000000000ULL, 0x3F63B28AU, 0xBEEA01EFU},
    {0x4016D49660000000ULL, 0xBF0B5B32U, 0x3F56BEF9U},
    {0xC0282800E0000000ULL, 0x3EF02F7AU, 0x3F62155EU},
    {0x40113C69C0000000ULL, 0xBF6B7295U, 0xBEC90077U},
    {0xBFF563EEA0000000ULL, 0xBF7906F6U, 0x3E6D45A7U},
    {0x40065F9D60000000ULL, 0x3EAD226FU, 0xBF70EB58U},
    {0x4022D7CDE0000000ULL, 0x3B5BE93CU, 0xBF7FFFA2U},
    {0xBFC0525100000000ULL, 0xBE021F1CU, 0x3F7DEBEFU},
    {0x401CD57AE0000000ULL, 0x3F4C7D60U, 0x3F1A0347U},
    {0x4028690CA0000000ULL, 0xBEB4F6E5U, 0x3F6F79F8U},
    {0xC022F53BC0000000ULL, 0x3D5DC439U, 0xBF7F9FE0U},
    {0x3FDEBB9FA0000000ULL, 0x3EEC7E21U, 0x3F630DFCU},
    {0x4024F992E0000000ULL, 0xBF5FA7E0U, 0xBEF91C79U},
    {0xC006850680000000ULL, 0xBEA44858U, 0xBF7276CBU},
    {0xC0171A4840000000ULL, 0x3EF8DA97U, 0x3F5FBA35U},
    {0x4025424740000000ULL, 0xBF6F07FBU, 0xBEB74DDBU},
    {0xBFFEC84B60000000ULL, 0xBF7034B3U, 0xBEB10E2BU},
    {0x4016B5FBE0000000ULL, 0xBF11B76FU, 0x3F527B67U},
    {0xC01B2C8960000000ULL, 0xBEFA0DDDU, 0x3F5F647EU},
    {0xC00B4AFC20000000ULL, 0x3E888E93U, 0xBF76BA07U},
    {0x4023625780000000ULL, 0xBE872F37U, 0xBF76EA62U},
    {0xC0138CD900000000ULL, 0x3F7C164AU, 0x3E325A54U},
    {0xC016840BA0000000ULL, 0x3F1BCA7FU, 0x3F4B2367U},
    {0xC02811D7A0000000ULL, 0x3F01C0CAU, 0x3F5CAE5BU},
    {0x4019D02C80000000ULL, 0x3E2D52D6U, 0x3F7C4E65U},
    {0xC02201D5A0000000ULL, 0xBED15DDEU, 0xBF699E39U},
    {0x401A732260000000ULL, 0x3EA5898EU, 0x3F724027U},
    {0xC0224188E0000000ULL, 0xBE95C0B3U, 0xBF74CE1AU},
    {0x400D983E40000000ULL, 0xBF077BE6U, 0xBF5935B4U},
    {0xC027CB6BE0000000ULL, 0x3F1ECADBU, 0x3F48CD03U},
    {0x400988C600000000ULL, 0xBD4D4BAAU, 0xBF7FADA2U},
    {0x4024D8ACA0000000ULL, 0xBF572F92U, 0xBF0AAD16U},
    {0xC00266EAE0000000ULL, 0xBF3EDD9FU, 0xBF2A9B0BU},
    {0x40210AAF60000000ULL, 0x3F492A69U, 0xBF1E5478U},
    {0x4020D73540000000ULL, 0x3F58085DU, 0xBF095A68U},
    {0x3FF061B940000000ULL, 0x3F5AA6ECU, 0x3F0524D3U},
    {0x401C0FA340000000ULL, 0x3F2B1961U, 0x3F3E6C66U},
    {0x4003D7A7C0000000ULL, 0x3F1D3A6FU, 0xBF4A0725U},
    {0xC027D0B3C0000000ULL, 0x3F1CB963U, 0x3F4A6B51U},
    {0xC0025530C0000000ULL, 0xBF4054A7U, 0xBF28F3D0U},
    {0xC01BEFF5C0000000ULL, 0xBF2523D2U, 0x3F439D2AU},
    {0xC015388F00000000ULL, 0x3F5452ACU, 0x3F0F0558U},
    {0x40218CD960000000ULL, 0x3F1ADFC3U, 0xBF4BD696U},
    {0xC013DB1B20000000ULL, 0x3F77F110U, 0x3E7EE6E1U},
    {0x4016AB1BC0000000ULL, 0xBF13F2BDU, 0x3F50EB60U},
    {0xC02391E320000000ULL, 0x3EB469CDU, 0xBF6F9494U},
    {0x4025A15460000000ULL, 0xBF7BD6F3U, 0xBE37DC4FU},
    {0x400999CEA0000000ULL, 0xBD6F68F0U, 0xBF7F8FF5U},
    {0xC010BD5CE0000000ULL, 0x3F5D33A7U, 0xBF00DD09U},
    {0xC00419C760000000ULL, 0xBF169EB3U, 0xBF4F0065U},
    {0x4001FA01E0000000ULL, 0x3F47AB51U, 0xBF203688U},
    {0xC011C5A2E0000000ULL, 0x3F76C413U, 0xBE8845E7U},
    {0xC022449B40000000ULL, 0xBE92CAF1U, 0xBF7540BCU},
    {0xC02018BA00000000ULL, 0xBF7B2F92U, 0xBE45A759U},
    {0x400C149960000000ULL, 0xBEB86755U, 0xBF6ED1D4U},
    {0xC0137EA320000000ULL, 0x3F7CADB9U, 0x3E246A4BU},
    {0x401347AD80000000ULL, 0xBF7E8532U, 0x3DDBE12BU},
    {0x4019F6E460000000ULL, 0x3E535049U, 0x3F7A7D66U},
    {0x4025AF2BE0000000ULL, 0xBF7CFD7DU, 0xBE1C8FB4U},
    {0x3FF4130520000000ULL, 0x3F734F26U, 0x3E9F34C3U},
    {0xC018194DE0000000ULL, 0x3E82DEF4U, 0x3F777EF1U},
    {0x40133A6C80000000ULL, 0xBF7EDACDU, 0x3DC18206U},
    {0xC012E133A0000000ULL, 0x3F7FFE2BU, 0x3BF50ABDU},
    {0x401F061140000000ULL, 0x3F7EC50BU, 0x3DC88B30U},
    {0xBFE5FCAE60000000ULL, 0xBF225DE2U, 0x3F45E800U},
    {0xBFF9CD07C0000000ULL, 0xBF7FC704U, 0xBD2AC64BU},
    {0x400D149A80000000ULL, 0xBEF285EFU, 0xBF61756EU},
    {0xC0182348A0000000ULL, 0x3E7C24B8U, 0x3F781E2DU},
    {0xBFF15B0800000000ULL, 0xBF625905U, 0x3EEF24F7U},
    {0xC01A46E080000000ULL, 0xBE907093U, 0x3F759A16U},
    {0xC0244FDAE0000000ULL, 0x3F2AEF4DU, 0xBF3E922DU},
    {0x3FF23CDC00000000ULL, 0x3F6897ECU, 0x3ED5E193U},
    {0xC0106DA5C0000000ULL, 0x3F52828EU, 0xBF11AD1AU},
    {0xC009AF2C80000000ULL, 0x3D8D1044U, 0xBF7F645BU},
    {0xC023519780000000ULL, 0x3E6DF0C7U, 0xBF78FE36U},
    {0xC02232BF80000000ULL, 0xBEA3D14EU, 0xBF728AEDU},
    {0xC02142A780000000ULL, 0xBF36AD7FU, 0xBF33587AU},
    {0x40010C4500000000ULL, 0x3F58DF13U, 0xBF080667U},
    {0xC0284D88A0000000ULL, 0x3ECE67EEU, 0x3F6A469AU},
    {0x40284DB540000000ULL, 0xBECE456EU, 0x3F6A4E33U},
    {0xC028F8FFE0000000ULL, 0x3DA3C6DCU, 0x3F7F2E1CU},
    {0xBFC769B3C0000000ULL, 0xBE3A2D91U, 0x3F7BBA8FU},
    {0x401FF8A420000000ULL, 0x3F7D897EU, 0xBE0DB36DU},
    {0xBFEEBFF5A0000000ULL, 0xBF51D65DU, 0x3F129F8FU},
    {0x3FF5493F80000000ULL, 0x3F78A291U, 0x3E73DB46U},
    {0x4022972840000000ULL, 0x3E045C65U, 0xBF7DDA36U},
    {0x4017AF0E40000000ULL, 0xBEB5782DU, 0x3F6F6182U},
    {0x3FC3984040000000ULL, 0x3E1C1383U, 0x3F7D0249U},
    {0x4025F9EAE0000000ULL, 0xBF7FFE2BU, 0xBBF50ABDU},
    {0xBFE176E720000000ULL, 0xBF04DF09U, 0x3F5ACE1AU},
    {0xC02531DB00000000ULL, 0x3F6BF6F9U, 0xBEC68FACU},
    {0xBFCE441260000000ULL, 0xBE6FD990U, 0x3F78DF6CU},
    {0xC02190CCE0000000ULL, 0xBF194955U, 0xBF4D08E8U},
    {0x0000000000000000ULL, 0x00000000U, 0x3F800000U},
    {0x8000000000000000ULL, 0x00000000U, 0x3F800000U},
    {0x3FF0000000000000ULL, 0x3F57695CU, 0x3F0A5341U},
    {0xBFF0000000000000ULL, 0xBF57695CU, 0x3F0A4DF7U},
    {0x3FE0000000000000ULL, 0x3EF5752EU, 0x3F60A9D2U},
    {0xBFE0000000000000ULL, 0xBEF5752EU, 0x3F60A6CFU},
    {0x7FF8000000000000ULL, 0x00000000U, 0x00000000U},
    {0x7FF0000000000000ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xFFF0000000000000ULL, 0x00000000U, 0x00000000U},
    {0x0000000000000001ULL, 0x00000000U, 0x3F800000U},
    {0x8000000000000001ULL, 0x00000000U, 0x3F800000U},
    {0x7FEFFFFFFFFFFFFFULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xFFEFFFFFFFFFFFFFULL, 0x00000000U, 0x00000000U},
    {0x0010000000000000ULL, 0x00000000U, 0x3F800000U},
    {0x3E7AD7F29ABCAF48ULL, 0x00000000U, 0x3F800000U},
    {0xBE7AD7F29ABCAF48ULL, 0x00000000U, 0x3F800000U},
    {0x3FF000001AD7F29BULL, 0x3F57695CU, 0x3F0A5341U},
    {0x3FEFFFFFCA501ACBULL, 0x3F57695CU, 0x3F0A5341U},
    {0x41DFFFFFFFC00000ULL, 0xBF39938FU, 0xBF305834U},
    {0x41E0000000000000ULL, 0xBF78A88CU, 0x3E7379A1U},
    {0xC1E0000000000000ULL, 0x3F78A88CU, 0x3E7379A1U},
    {0xC1E0000000200000ULL, 0x3EA647C4U, 0x3F721F93U},
    {0x43E0000000000000ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xC3E0000000000000ULL, 0x00000000U, 0x00000000U},
    {0x4330000000000000ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x4330000000000001ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x4340000000000000ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x3FDFFFFFFFFFFFFFULL, 0x3EF5752EU, 0x3F60A9D2U},
    {0xBFDFFFFFFFFFFFFFULL, 0xBEF5752EU, 0x3F60A6CFU},
    {0x3FF8000000000000ULL, 0x3F7F5B94U, 0x3D90FB1FU},
    {0x4004000000000000ULL, 0x3F193A3BU, 0xBF4D1431U},
    {0xBFF8000000000000ULL, 0xBF7F5B94U, 0x3D90C8FBU},
    {0xC004000000000000ULL, 0xBF193A3BU, 0xBF4D1431U},
    {0x400921FB54442D18ULL, 0x250D3132U, 0xBF800000U},
    {0xC00921FB54442D18ULL, 0x250D3132U, 0xBF800000U},
    {0x3FF921FB54442D18ULL, 0x3F800000U, 0x250D3132U},
    {0x4005BF0A8B145769ULL, 0x3ED25A09U, 0xBF696591U},
    {0x7E37E43C8800759CULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xFE37E43C8800759CULL, 0x00000000U, 0x00000000U},
    {0x01A56E1FC2F8F359ULL, 0x00000000U, 0x3F800000U},
    {0x417C9C3800000000ULL, 0x3F76D16FU, 0xBE87E4FDU},
    {0xC17C9C3800000000ULL, 0xBF76D16FU, 0xBE87E4FDU},
    {0x417C9C37FFFFFFFFULL, 0x3F76D16FU, 0xBE87E4FDU},
    {0x4076800000000000ULL, 0x3F757BDEU, 0xBE913D79U},
    {0xC076800000000000ULL, 0xBF757BDEU, 0xBE913D79U},
    {0x4066800000000000ULL, 0xBF4D17F4U, 0xBF193533U},
    {0xC066800000000000ULL, 0x3F4D17F4U, 0xBF193533U},
    {0x4086840000000000ULL, 0xBF6133D3U, 0xBEF37946U},
    {0x4480F0CF064DD592ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x4341C37937E08000ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0x3EE4F8B588E368F1ULL, 0x00000000U, 0x3F800000U},
    {0x3FB41205BC01A36EULL, 0x3DA040EBU, 0x3F7F370FU},
    {0xBFB41205BC01A36EULL, 0xBDA040EBU, 0x3F7F3691U},
    {0x3FB47AE147AE147BULL, 0x3DA394C2U, 0x3F7F2E9DU},
    {0x3FEF5C28F5C28F5CULL, 0x3F5498C7U, 0x3F0E9D0DU},
    {0x3FE3333333333333ULL, 0x3F108B3BU, 0x3F534A00U},
    {0x3FFCCCCCCCCCCCCDULL, 0x3F794F0DU, 0xBE6896FFU},
    {0x3FED1EB851EB851FULL, 0x3F4A1A6FU, 0x3F1D21A3U},
    {0x3FE178D4FDF3B646ULL, 0x3F04E9C6U, 0x3F5ACAD6U},
    {0x401921FB6134CE3EULL, 0x00000000U, 0x3F800000U},
    {0x3F1A36E2EB1C432DULL, 0x38C90FDBU, 0x3F800000U},
    {0x7FF0000000000001ULL, 0x00000000U, 0x00000000U},
    {0xFFF8000000000000ULL, 0x00000000U, 0x00000000U},
    {0x40F0000000000000ULL, 0x3F312DD1U, 0xBF38C7A8U},
    {0x40C45F306DC9C883ULL, 0x3E92BEE7U, 0x3F754289U},
    {0x3F1921FB54442D18ULL, 0x38C90FDBU, 0x3F800000U},
    {0xBFB41205C28F5C29ULL, 0xBDA040EBU, 0x3F7F3691U},
    {0x3FDAE147A0000000ULL, 0x3ED0BD45U, 0x3F69C224U},
    {0x3EBAD7F29ABCAF48ULL, 0x00000000U, 0x3F800000U},
    {0x3FEFFFFFFFFFFFFFULL, 0x3F57695CU, 0x3F0A5341U},
    {0xBFEFFFFFFFFFFFFFULL, 0xBF57695CU, 0x3F0A4DF7U},
    {0x3FF0000000000001ULL, 0x3F57695CU, 0x3F0A5341U},
    {0x430921FB54442D18ULL, 0xB8C90FDBU, 0xB8C90FDBU},
    {0xC30921FB54442D18ULL, 0x00000000U, 0x3F800000U},
    {0x401921FB54442D18ULL, 0x00000000U, 0x3F800000U},
    {0xBFF921FB54442D18ULL, 0xBF800000U, 0x00000000U},
    {0x3FF0000000000000ULL, 0x3F57695CU, 0x3F0A5341U},
};
#define EXPECT_BORDER_DESCRIBE 0x4A92550BDAE9ABFAULL
#define EXPECT_INFINITY_DESCRIBE 0x9794C0D981D95F10ULL
#define EXPECT_EMPTY_DESCRIBE 0xA20F012B4B68BD88ULL
#define EXPECT_BLOCK_DESCRIBE 0x695E4A43F34EF367ULL
#define EXPECT_BORDER_COLLIDE 0x3FB99999A0000000ULL /* 0.10000000149011612 */
static const SuiteExpect SUITE_EXPECT[] = {
    {"math_sin_cos", 200000, 0x5CD06AAC4600D439ULL},
    {"math_asin_acos", 100000, 0xBB10A6D0B12F6EF4ULL},
    {"math_atan_atan2", 100000, 0xC20CA48E5D2BB7C5ULL},
    {"math_sqrt", 100000, 0x0D11DB90C5E632F8ULL},
    {"math_floor_ceil_round", 100000, 0x3397560487DAE41DULL},
    {"math_remainder", 100000, 0xE2EDCFDC14484068ULL},
    {"math_narrowing", 100000, 0x30725672034F077FULL},
    {"math_minmax_abs", 100000, 0xF682CEEB08F6571EULL},
    {"mth_sin_cos", 200000, 0xE75807531E435F25ULL},
    {"mth_sin_table", 65536, 0x08E1C9F3ADDDD692ULL},
    {"mth_floor_ceil", 100000, 0x5C713BA989A41B28ULL},
    {"mth_clamp", 100000, 0x159360A92E801618ULL},
    {"mth_lerp", 100000, 0xE3E08C17B858E79AULL},
    {"mth_degrees", 100000, 0x19C361840EEE709DULL},
    {"mth_misc", 100000, 0x00414A5F73C5737BULL},
    {"mth_atan2", 100000, 0xB1AD234B602198AAULL},
    {"mth_get_seed", 100000, 0xF47D13DAEE64EC0EULL},
    {"vec3_ops", 50000, 0xF0522262794593C8ULL},
    {"vec3_view_vector", 100000, 0xAEBC0AAF7A8F1C1CULL},
    {"vec3_block_corners", 50000, 0x64F88C0AB11D96C7ULL},
    {"vec2_ops", 100000, 0x68D7A6401ED8AC39ULL},
    {"block_pos", 100000, 0xC6D7AA607845B01BULL},
    {"direction", 20000, 0x2BD7C7C464624C1EULL},
    {"aabb_ops", 50000, 0xC6B9C55C8FD84EECULL},
    {"aabb_clip", 100000, 0xA8973BD0DA15809BULL},
    {"entity_dimensions", 100000, 0xB1208BA33FFB4EC6ULL},
    {"shapes_box_create", 100000, 0xF0CC167BEE01C261ULL},
    {"shapes_collide_list", 30000, 0x05F259694C5CB2A8ULL},
    {"shapes_join_is_not_empty", 40000, 0xD1CD83BE3A6BA431ULL},
    {"shapes_join", 20000, 0xC844A73CA7F93332ULL},
    {"shapes_join_grid", 30000, 0x7B47CC4D77B03E18ULL},
    {"math_sin_cos_edges", 200000, 0x2ED74CE5182CED79ULL},
    {"shapes_collide_tiny", 30000, 0x69AC84F21B99E137ULL},
    {"aabb_clip_edges", 100000, 0xE536D19FBE5165CAULL},
};

static int g_failures;
static int g_checks;

static void t_fail(const char *what)
{
    g_failures++;
    if (g_failures <= 40) printf("FAIL %s\n", what);
}

/* ---- bits ---- */

static uint64_t t_dbits(double value)
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

static double t_d(uint64_t bits)
{
    double value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

static uint32_t t_fbits(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

static float t_f(uint32_t bits)
{
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

static int32_t t_i32(uint64_t value)
{
    uint32_t low = (uint32_t)(value & 0xFFFFFFFFU);
    return low <= (uint32_t)INT32_MAX ? (int32_t)low : (int32_t)(low - 0x80000000U) + INT32_MIN;
}

/* ---- SplitMix64, the generator's stream ---- */

static uint64_t g_state;

static void t_seed(uint64_t seed)
{
    g_state = seed;
}

static uint64_t t_next(void)
{
    uint64_t z = (g_state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

static int t_below(int n)
{
    return (int)((t_next() >> 33) % (uint64_t)n);
}

static double t_unit(void)
{
    return (double)(t_next() >> 11) * 0x1.0p-53;
}

/* ---- result hash ---- */

#define T_HASH_INIT 0xCBF29CE484222325ULL

static uint64_t g_hash;

static void t_mix(uint64_t value)
{
    g_hash ^= value;
    g_hash *= 0x100000001B3ULL;
    g_hash ^= g_hash >> 29;
}

static void mi(int64_t value) { t_mix((uint64_t)value); }
static void mb(bool value) { t_mix(value ? 1U : 0U); }
static void md(double value) { t_mix(t_dbits(value)); }
static void mdc(double value) { t_mix(isnan(value) ? 0x7FF8000000000000ULL : t_dbits(value)); }
static void mf(float value) { t_mix(t_fbits(value)); }
static void mfc(float value) { t_mix(isnan(value) ? 0x7FC00000U : t_fbits(value)); }
static void hv(Mc777Vec3 v) { mdc(v.x); mdc(v.y); mdc(v.z); }
static void hv2(Mc777Vec2 v) { mfc(v.x); mfc(v.y); }
static void hp(Mc777BlockPos p) { mi(p.x); mi(p.y); mi(p.z); }
static void ha(Mc777Aabb a)
{
    mdc(a.min_x); mdc(a.min_y); mdc(a.min_z); mdc(a.max_x); mdc(a.max_y); mdc(a.max_z);
}

/* ---- input generators (mirror the Java generator draw for draw) ---- */

static double dmix(void)
{
    switch (t_below(8)) {
    case 0: return t_d(t_next());
    case 1: return t_d(SPECIAL_D[t_below(T_COUNT(SPECIAL_D))]);
    case 2: return t_unit() * 2000.0 - 1000.0;
    case 3: return (double)(t_below(4097) - 2048) / 16.0;
    case 4: {
        int e = t_below(141);
        uint64_t m = t_next() >> 12;
        uint64_t s = t_next() & 0x8000000000000000ULL;
        return t_d(((uint64_t)(1023 - 60 + e) << 52) | m | s);
    }
    case 5: {
        int k = t_below(201) - 100;
        double eps = t_d(EPS[t_below(T_COUNT(EPS))]);
        return (double)k + eps;
    }
    case 6: return t_unit() * 64.0 - 32.0;
    default: {
        int e = t_below(1000);
        uint64_t m = t_next() >> 12;
        uint64_t s = t_next() & 0x8000000000000000ULL;
        return t_d(((uint64_t)(1043 + e) << 52) | m | s);
    }
    }
}

static float fmix(void)
{
    switch (t_below(6)) {
    case 0: return t_f((uint32_t)(t_next() & 0xFFFFFFFFU));
    case 1: return t_f(SPECIAL_F[t_below(T_COUNT(SPECIAL_F))]);
    case 2: return (float)(t_unit() * 720.0 - 360.0);
    case 3: return (float)(t_below(4097) - 2048) / 16.0F;
    case 4: return (float)dmix();
    default: return (float)(t_unit() * 2.0 - 1.0);
    }
}

static int32_t imix(void)
{
    switch (t_below(4)) {
    case 0: return t_i32(t_next());
    case 1: return t_below(2001) - 1000;
    case 2: return SPECIAL_I[t_below(T_COUNT(SPECIAL_I))];
    default: return t_below(60000001) - 30000000;
    }
}

static double pmix(void)
{
    switch (t_below(4)) {
    case 0: return t_unit() * 64.0 - 32.0;
    case 1: {
        int k = t_below(129) - 64;
        double eps = t_d(EPS[t_below(T_COUNT(EPS))]);
        return (double)k / 16.0 + eps;
    }
    case 2: return dmix();
    default: return t_unit() * 6.0E7 - 3.0E7;
    }
}

static double gmix(void)
{
    switch (t_below(8)) {
    case 0: return (double)t_below(17) / 16.0;
    case 1: return (double)t_below(9) / 8.0;
    case 2: {
        int k = t_below(17);
        double eps = t_d(EPS[t_below(T_COUNT(EPS))]);
        return (double)k / 16.0 + eps;
    }
    case 3: return t_unit();
    case 4: return t_unit() * 3.0 - 1.0;
    case 5: return (double)t_below(5) / 4.0;
    case 6: return t_d(SPECIAL_G[t_below(T_COUNT(SPECIAL_G))]);
    default: return (double)(t_below(65) - 16) / 32.0;
    }
}

static Mc777Vec3 vmix(void)
{
    double x = pmix();
    double y = pmix();
    double z = pmix();
    return mc777_vec3(x, y, z);
}

static Mc777Aabb amix(void)
{
    double a = pmix(); double b = pmix(); double c = pmix();
    double d = pmix(); double e = pmix(); double f = pmix();
    return mc777_aabb(a, b, c, d, e, f);
}

static Mc777BlockPos bmix(void)
{
    int32_t x = imix();
    int32_t y = imix();
    int32_t z = imix();
    return mc777_block_pos(x, y, z);
}

static double near_value(void)
{
    switch (t_below(3)) {
    case 0: return t_unit() * 8.0 - 4.0;
    case 1: return (double)(t_below(65) - 32) / 8.0;
    default: return pmix();
    }
}

static Mc777Vec3 vnear(void)
{
    double x = near_value();
    double y = near_value();
    double z = near_value();
    return mc777_vec3(x, y, z);
}

static void gbox(double v[6])
{
    int i;
    for (i = 0; i < 6; i++) v[i] = gmix();
    if (t_below(4) != 0) {
        for (i = 0; i < 3; i++) {
            if (v[i] > v[i + 3]) {
                double swap = v[i];
                v[i] = v[i + 3];
                v[i + 3] = swap;
            }
        }
    }
}

/* ---- the extracted collision shapes ---- */

static Mc777Shape g_shapes[SHAPE_COUNT];
static double g_coords[T_COUNT(SHAPE_LIST)];
static Mc777Shape g_empty, g_block, g_infinity;

static void build_shapes(void)
{
    int i, axis;
    for (i = 0; i < T_COUNT(SHAPE_LIST); i++) g_coords[i] = t_d(SHAPE_VALUES[SHAPE_LIST[i]]);
    for (i = 0; i < SHAPE_COUNT; i++) {
        const int32_t *row = SHAPE_ROWS + i * SHAPE_STRIDE;
        Mc777Shape *shape = &g_shapes[i];
        int64_t cells = (int64_t)row[2] * row[3] * row[4];
        memset(shape, 0, sizeof(*shape));
        shape->id = (uint16_t)row[0];
        shape->kind = (uint8_t)row[1];
        shape->discrete.x_size = row[2];
        shape->discrete.y_size = row[3];
        shape->discrete.z_size = row[4];
        shape->discrete.x_min = row[5];
        shape->discrete.y_min = row[6];
        shape->discrete.z_min = row[7];
        shape->discrete.x_max = row[8];
        shape->discrete.y_max = row[9];
        shape->discrete.z_max = row[10];
        if (cells <= 64) shape->discrete.inline_bits = SHAPE_WORDS[row[11]];
        else shape->discrete.bits = SHAPE_WORDS + row[11];
        for (axis = 0; axis < 3; axis++) {
            const int32_t *list = row + 13 + 5 * axis;
            int k;
            shape->axes[axis].parts = list[0];
            if (list[1] >= 0) shape->axes[axis].values = g_coords + list[1];
            shape->axes[axis].offset_count = (uint8_t)list[2];
            for (k = 0; k < list[2]; k++) shape->axes[axis].offsets[k] = t_d(SHAPE_VALUES[list[3 + k]]);
        }
    }
    mc777_shape_empty(&g_empty);
    mc777_shape_block(&g_block);
    mc777_shape_infinity(&g_infinity);
}

/* hash of everything Java can observe of a VoxelShape */
static void describe(const Mc777Shape *s)
{
    const Mc777DiscreteShape *d = &s->discrete;
    uint64_t word = 0;
    int bit = 0;
    int32_t x, y, z;
    int axis;
    mb(s->kind == MC777_SHAPE_KIND_CUBE);
    mi(d->x_size); mi(d->y_size); mi(d->z_size);
    mi(d->x_min); mi(d->x_max); mi(d->y_min); mi(d->y_max); mi(d->z_min); mi(d->z_max);
    for (x = 0; x < d->x_size; x++) {
        for (y = 0; y < d->y_size; y++) {
            for (z = 0; z < d->z_size; z++) {
                if (mc777_shape_is_full(s, x, y, z)) word |= (uint64_t)1U << bit;
                if (++bit == 64) {
                    t_mix(word);
                    word = 0;
                    bit = 0;
                }
            }
        }
    }
    t_mix(word);
    for (axis = 0; axis < 3; axis++) {
        int32_t count = mc777_shape_coord_count(s, (Mc777Axis)axis);
        int32_t i;
        mb(s->kind == MC777_SHAPE_KIND_CUBE || (s->axes[axis].parts > 0 && s->axes[axis].offset_count == 0));
        mi(count);
        for (i = 0; i < count; i++) mdc(mc777_shape_get_coord(s, (Mc777Axis)axis, i));
    }
}

static double edge(const Mc777Shape *s, Mc777Axis axis)
{
    return mc777_shape_get_coord(s, axis, t_below(mc777_shape_coord_count(s, axis)));
}

static Mc777Aabb query_box(const Mc777Shape *s)
{
    double lo[3], hi[3];
    int i;
    for (i = 0; i < 3; i++) {
        Mc777Axis axis = (Mc777Axis)i;
        double size = t_d(SIZES[t_below(T_COUNT(SIZES))]);
        switch (t_below(6)) {
        case 0: {
            double e = edge(s, axis);
            double eps = t_d(EPS[t_below(T_COUNT(EPS))]);
            hi[i] = e + eps;
            lo[i] = hi[i] - size;
            break;
        }
        case 1: {
            double e = edge(s, axis);
            double eps = t_d(EPS[t_below(T_COUNT(EPS))]);
            lo[i] = e + eps;
            hi[i] = lo[i] + size;
            break;
        }
        case 2:
            lo[i] = t_unit() * 3.0 - 1.5;
            hi[i] = lo[i] + size;
            break;
        case 3:
            lo[i] = t_unit() - 0.3;
            hi[i] = lo[i] + 0.6;
            break;
        case 4:
            lo[i] = dmix();
            hi[i] = dmix();
            break;
        default: {
            double e = edge(s, axis);
            lo[i] = e - size * 0.5;
            hi[i] = e + size * 0.5;
            break;
        }
        }
    }
    return mc777_aabb(lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
}

static double query_distance(const Mc777Shape *s, Mc777Axis axis, Mc777Aabb box)
{
    switch (t_below(6)) {
    case 0: return t_unit() * 4.0 - 2.0;
    case 1: return t_d(DIST_EPS[t_below(T_COUNT(DIST_EPS))]);
    case 2: {
        double e = edge(s, axis);
        double eps = t_d(EPS[t_below(T_COUNT(EPS))]);
        return (e - mc777_aabb_max(box, axis)) + eps;
    }
    case 3: {
        double e = edge(s, axis);
        double eps = t_d(EPS[t_below(T_COUNT(EPS))]);
        return (e - mc777_aabb_min(box, axis)) + eps;
    }
    case 4: return dmix();
    default: return (t_unit() - 0.5) * 0.2;
    }
}

static void collide_queries(const Mc777Shape *s, int n)
{
    int k;
    for (k = 0; k < n; k++) {
        Mc777Axis axis = (Mc777Axis)t_below(3);
        Mc777Aabb box = query_box(s);
        double distance = query_distance(s, axis, box);
        mdc(mc777_shape_collide(s, axis, box, distance));
    }
}

static double coord_query(const Mc777Shape *s, Mc777Axis axis)
{
    switch (t_below(4)) {
    case 0: {
        double e = edge(s, axis);
        double eps = t_d(EPS[t_below(T_COUNT(EPS))]);
        return e + eps;
    }
    case 1: return t_unit() * 3.0 - 1.0;
    case 2: return dmix();
    default: return edge(s, axis);
    }
}

static void basic(const Mc777Shape *s)
{
    Mc777AabbList boxes;
    size_t i;
    int axis, k;
    describe(s);
    mb(mc777_shape_is_empty(s));
    for (axis = 0; axis < 3; axis++) {
        mdc(mc777_shape_min(s, (Mc777Axis)axis));
        mdc(mc777_shape_max(s, (Mc777Axis)axis));
    }
    if (!mc777_shape_is_empty(s)) ha(mc777_shape_bounds(s));
    memset(&boxes, 0, sizeof boxes);
    if (!mc777_shape_to_aabbs(s, &boxes) || boxes.failed) t_fail("toAabbs allocation");
    mi((int64_t)boxes.count);
    for (i = 0; i < boxes.count; i++) ha(boxes.items[i]);
    mc777_aabb_list_free(&boxes);
    for (k = 0; k < 24; k++) {
        Mc777Axis a = (Mc777Axis)t_below(3);
        double c = coord_query(s, a);
        mi(mc777_shape_find_index(s, a, c));
    }
}

static void moved(const Mc777Shape *s, int n)
{
    int times = 1 + t_below(3);
    Mc777Shape t = *s;
    int m;
    for (m = 0; m < times; m++) {
        const uint64_t *move = MOVES + 3 * t_below(T_COUNT(MOVES) / 3);
        Mc777Shape next;
        if (!mc777_shape_move(&t, t_d(move[0]), t_d(move[1]), t_d(move[2]), &next)) {
            mi(0xFA11);
            return;
        }
        t = next;
    }
    describe(&t);
    mb(t.id == MC777_SHAPE_ID_EMPTY);
    collide_queries(&t, n);
}

static const Mc777BooleanOp VALID_OPS[] = {
    MC777_OP_FALSE, MC777_OP_ONLY_SECOND, MC777_OP_ONLY_FIRST, MC777_OP_NOT_SAME,
    MC777_OP_AND, MC777_OP_SECOND, MC777_OP_FIRST, MC777_OP_OR
};

static const Mc777Shape *pool_shape(Mc777Shape *storage)
{
    switch (t_below(8)) {
    case 0: case 1: case 2:
        return &g_shapes[t_below(SHAPE_COUNT)];
    case 3: {
        const Mc777Shape *base = &g_shapes[t_below(SHAPE_COUNT)];
        double dx = t_d(POOL_OFF[t_below(T_COUNT(POOL_OFF))]);
        double dy = t_d(POOL_OFF[t_below(T_COUNT(POOL_OFF))]);
        double dz = t_d(POOL_OFF[t_below(T_COUNT(POOL_OFF))]);
        if (!mc777_shape_move(base, dx, dy, dz, storage)) t_fail("pool move");
        return storage;
    }
    case 4: {
        double v[6];
        gbox(v);
        if (!mc777_shapes_box(v[0], v[1], v[2], v[3], v[4], v[5], storage)) mc777_shape_empty(storage);
        return storage;
    }
    case 5: return &g_block;
    case 6: return &g_infinity;
    default: return &g_empty;
    }
}

/* ---- suites, in the generator's order of definition ---- */

static void suite_math_sin_cos(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        double x = dmix();
        md(mc777_java_sin(x));
        md(mc777_java_cos(x));
    }
}

static void suite_math_asin_acos(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        double x = t_below(2) == 0 ? t_unit() * 2.0 - 1.0 : dmix();
        mdc(mc777_java_asin(x));
        mdc(mc777_java_acos(x));
    }
}

static void suite_math_atan_atan2(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        double x = dmix();
        double y, z, y2, x2;
        mdc(mc777_java_atan(x));
        y = dmix();
        z = dmix();
        mdc(mc777_java_atan2(y, z));
        y2 = t_unit() * 2.0 - 1.0;
        x2 = t_unit() * 2.0 - 1.0;
        mdc(mc777_java_atan2(y2, x2));
    }
}

static void suite_math_sqrt(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        double x = dmix();
        mdc(mc777_java_sqrt(x));
        mdc(mc777_java_sqrt(mc777_java_abs(x)));
    }
}

static void suite_math_floor_ceil_round(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        double x = dmix();
        mdc(mc777_java_floor(x));
        mdc(mc777_java_ceil(x));
        mi(mc777_math_round(x));
    }
}

static void suite_math_remainder(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        double x = dmix();
        double y = dmix();
        double p;
        float fx, fy, fp;
        mdc(mc777_math_fmod(x, y));
        p = pmix();
        mdc(mc777_math_fmod(p, 360.0));
        fx = fmix();
        fy = fmix();
        mfc(mc777_math_fmodf(fx, fy));
        fp = fmix();
        mfc(mc777_math_fmodf(fp, 360.0F));
    }
}

static void suite_math_narrowing(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        double x = dmix();
        float f;
        mi(mc777_java_d2i(x));
        mi(mc777_java_d2l(x));
        f = fmix();
        mi(mc777_java_f2i(f));
        mi(mc777_java_f2l(f));
    }
}

static void suite_math_minmax_abs(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        double a = dmix();
        double b = dmix();
        float fa, fb;
        mdc(mc777_java_max(a, b));
        mdc(mc777_java_min(a, b));
        mdc(mc777_java_abs(a));
        mdc(mc777_java_signum(a));
        mdc(mc777_java_to_radians(a));
        fa = fmix();
        fb = fmix();
        mfc(mc777_java_maxf(fa, fb));
        mfc(mc777_java_minf(fa, fb));
        mfc(mc777_java_absf(fa));
    }
}

static void suite_mth_sin_cos(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        double x;
        switch (t_below(3)) {
        case 0: x = dmix(); break;
        case 1: x = (double)(fmix() * 0.017453292F); break;
        default: x = t_unit() * 100.0 - 50.0; break;
        }
        mf(mc777_mth_sin(x));
        mf(mc777_mth_cos(x));
    }
}

static void suite_mth_sin_table(int n)
{
    int32_t i;
    for (i = 0; i < n; i++) mf(mc777_math_sin_table(i));
}

static void suite_mth_floor_ceil(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        double x = dmix();
        float f;
        mi(mc777_mth_floor(x));
        mi(mc777_mth_lfloor(x));
        mi(mc777_mth_ceil(x));
        mdc(mc777_mth_frac(x));
        mi(mc777_mth_sign(x));
        f = fmix();
        mi(mc777_mth_floorf(f));
        mi(mc777_mth_ceilf(f));
    }
}

static void suite_mth_clamp(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        double v = dmix(); double lo = dmix(); double hi = dmix();
        float fv, flo, fhi;
        int32_t iv, ilo, ihi;
        mdc(mc777_mth_clamp(v, lo, hi));
        fv = fmix(); flo = fmix(); fhi = fmix();
        mfc(mc777_mth_clampf(fv, flo, fhi));
        iv = imix(); ilo = imix(); ihi = imix();
        mi(mc777_mth_clampi(iv, ilo, ihi));
    }
}

static void suite_mth_lerp(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        double a = dmix(); double p = dmix(); double q = dmix();
        double a2, p2, q2;
        float fa, fp, fq;
        mdc(mc777_mth_lerp(a, p, q));
        a2 = t_unit(); p2 = pmix(); q2 = pmix();
        mdc(mc777_mth_lerp(a2, p2, q2));
        fa = fmix(); fp = fmix(); fq = fmix();
        mfc(mc777_mth_lerpf(fa, fp, fq));
    }
}

static void suite_mth_degrees(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        float f = fmix();
        double d;
        float f1, f2, f3;
        mfc(mc777_mth_wrap_degrees(f));
        d = dmix();
        mdc(mc777_mth_wrap_degrees_d(d));
        f1 = fmix(); f2 = fmix();
        mfc(mc777_mth_degrees_difference(f1, f2));
        f3 = fmix();
        mfc(mc777_mth_approach_degrees(f1, f2, f3));
    }
}

static void suite_mth_misc(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        double a = dmix(); double b = dmix(); double c = dmix();
        double eps;
        float fa, fb;
        mdc(mc777_mth_abs_max(a, b));
        mb(mc777_mth_equal(a, b));
        eps = t_d(EPS[t_below(T_COUNT(EPS))]);
        mb(mc777_mth_equal(a, a + eps * 100.0));
        fa = fmix(); fb = fmix();
        mb(mc777_mth_equalf(fa, fb));
        mdc(mc777_mth_square(a));
        mfc(mc777_mth_squaref(fa));
        mfc(mc777_mth_sqrt(fa));
        mdc(mc777_mth_length_squared(a, b, c));
        mdc(mc777_mth_length_squared2(a, b));
        mdc(mc777_mth_length(a, b, c));
    }
}

static void suite_mth_atan2(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        double y = dmix(); double x = dmix();
        double y2, x2, y3, x3;
        mdc(mc777_mth_atan2(y, x));
        y2 = t_unit() * 2.0 - 1.0; x2 = t_unit() * 2.0 - 1.0;
        mdc(mc777_mth_atan2(y2, x2));
        y3 = pmix(); x3 = pmix();
        mdc(mc777_mth_atan2(y3, x3));
    }
}

static void suite_mth_get_seed(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        int32_t x = imix(); int32_t y = imix(); int32_t z = imix();
        mi(mc777_mth_get_seed(x, y, z));
    }
}

static void suite_vec3_ops(int n)
{
    int k, axis;
    for (k = 0; k < n; k++) {
        Mc777Vec3 a = vmix(); Mc777Vec3 b = vmix(); double f = dmix();
        float r;
        hv(mc777_vec3_add(a, b)); hv(mc777_vec3_add_xyz(a, b.x, f, b.z)); hv(mc777_vec3_subtract(a, b));
        hv(mc777_vec3_scale(a, f)); hv(mc777_vec3_multiply(a, b)); hv(mc777_vec3_multiply_xyz(a, f, b.y, 0.98));
        hv(mc777_vec3_normalize(a)); hv(mc777_vec3_reverse(a)); hv(mc777_vec3_cross(a, b)); hv(mc777_vec3_horizontal(a));
        mdc(mc777_vec3_dot(a, b)); mdc(mc777_vec3_length(a)); mdc(mc777_vec3_length_sqr(a));
        mdc(mc777_vec3_horizontal_distance(a)); mdc(mc777_vec3_horizontal_distance_sqr(a));
        mdc(mc777_vec3_distance_to_sqr(a, b));
        for (axis = 0; axis < 3; axis++) {
            mdc(mc777_vec3_get(a, (Mc777Axis)axis));
            hv(mc777_vec3_with(a, (Mc777Axis)axis, f));
        }
        mb(mc777_vec3_is_finite(a));
        r = fmix();
        hv(mc777_vec3_x_rot(a, r));
        hv(mc777_vec3_y_rot(a, r));
    }
}

static void suite_vec3_view_vector(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        float x = fmix();
        float y = fmix();
        hv(mc777_calculate_view_vector(x, y));
    }
}

static void suite_vec3_block_corners(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        Mc777BlockPos p = bmix();
        hv(mc777_vec3_at_lower_corner_of(p));
        hv(mc777_vec3_at_center_of(p));
        hv(mc777_vec3_at_bottom_center_of(p));
    }
}

static void suite_vec2_ops(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        float x = fmix(); float y = fmix();
        Mc777Vec2 v = mc777_vec2(x, y);
        float f = fmix();
        hv2(mc777_vec2_scale(v, f));
        hv2(mc777_vec2_normalized(v));
        mfc(mc777_vec2_length_squared(v));
        mfc(mc777_vec2_length(v));
    }
}

static void suite_block_pos(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        double x = pmix(); double y = pmix(); double z = pmix();
        Mc777BlockPos q, r;
        Mc777Direction direction;
        int32_t steps, dx, dy, dz;
        Mc777Vec3 v;
        hp(mc777_block_pos_containing(x, y, z));
        q = bmix();
        direction = (Mc777Direction)t_below(6);
        steps = imix();
        hp(mc777_block_pos_relative(q, direction, steps));
        dx = imix(); dy = imix(); dz = imix();
        hp(mc777_block_pos_offset(q, dx, dy, dz));
        mi(mc777_block_pos_as_long(q));
        v = vmix();
        mdc(mc777_block_pos_dist_to_center_sqr(q, v));
        r = t_below(4) == 0 ? mc777_block_pos(q.x, q.y, q.z) : bmix();
        mi(mc777_block_pos_compare(q, r));
        mb(mc777_block_pos_equal(q, r));
    }
}

static void suite_direction(int n)
{
    int k, i;
    for (i = 0; i < 6; i++) {
        Mc777Direction d = (Mc777Direction)i;
        mi((int64_t)mc777_direction_axis(d));
        mi(mc777_direction_step_x(d)); mi(mc777_direction_step_y(d)); mi(mc777_direction_step_z(d));
        mi((int64_t)mc777_direction_opposite(d));
    }
    for (i = 0; i < 3; i++) {
        mi((int64_t)mc777_direction_from_axis_and_direction((Mc777Axis)i, true));
        mi((int64_t)mc777_direction_from_axis_and_direction((Mc777Axis)i, false));
    }
    for (k = 0; k < n; k++) {
        Mc777Vec3 v = vmix();
        Mc777Axis order[3];
        double x, y, z;
        mc777_direction_axis_step_order(v, order);
        for (i = 0; i < 3; i++) mi((int64_t)order[i]);
        x = dmix(); y = dmix(); z = dmix();
        for (i = 0; i < 3; i++) mdc(mc777_axis_choose((Mc777Axis)i, x, y, z));
    }
}

static void suite_aabb_ops(int n)
{
    int k, axis;
    for (k = 0; k < n; k++) {
        Mc777Aabb a = amix(); Mc777Aabb b = amix(); Mc777Vec3 v = vmix();
        double x = pmix(); double y = pmix(); double z = pmix();
        Mc777BlockPos p1, p2;
        ha(a); ha(mc777_aabb_move(a, x, y, z)); ha(mc777_aabb_move_vec(a, v)); ha(mc777_aabb_inflate(a, x, y, z));
        ha(mc777_aabb_inflate_all(a, x)); ha(mc777_aabb_deflate(a, x, y, z)); ha(mc777_aabb_deflate_all(a, x));
        ha(mc777_aabb_expand_towards(a, v)); ha(mc777_aabb_contract(a, x, y, z));
        ha(mc777_aabb_intersect(a, b)); ha(mc777_aabb_minmax(a, b)); mb(mc777_aabb_intersects(a, b));
        mb(mc777_aabb_intersects_xyz(a, b.min_x, b.min_y, b.min_z, b.max_x, b.max_y, b.max_z));
        mb(mc777_aabb_contains(a, v));
        mdc(mc777_aabb_get_size(a)); mdc(mc777_aabb_get_xsize(a)); mdc(mc777_aabb_get_ysize(a)); mdc(mc777_aabb_get_zsize(a));
        for (axis = 0; axis < 3; axis++) {
            mdc(mc777_aabb_min(a, (Mc777Axis)axis));
            mdc(mc777_aabb_max(a, (Mc777Axis)axis));
        }
        hv(mc777_aabb_get_center(a)); hv(mc777_aabb_get_bottom_center(a)); mdc(mc777_aabb_distance_to_sqr(a, v));
        ha(mc777_aabb_of_size(v, x, y, z));
        p1 = bmix(); p2 = bmix();
        ha(mc777_aabb_encapsulating_full_blocks(p1, p2));
        ha(mc777_aabb_of_block(p1));
    }
}

static void suite_aabb_clip(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        double x0 = near_value(); double y0 = near_value(); double z0 = near_value();
        double sx = t_unit() * 3.0; double sy = t_unit() * 3.0; double sz = t_unit() * 3.0;
        Mc777Aabb a = mc777_aabb(x0, y0, z0, x0 + sx, y0 + sy, z0 + sz);
        Mc777Vec3 from = vnear();
        Mc777Vec3 to = vnear();
        Mc777Vec3 hit = {0.0, 0.0, 0.0};
        bool found = mc777_aabb_clip(a, from, to, &hit);
        mb(found);
        if (found) hv(hit);
    }
}

static void suite_entity_dimensions(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        float w = fmix(); float h = fmix();
        bool fixed = t_below(4) == 0;
        Mc777EntityDimensions d, s;
        float f;
        Mc777Vec3 v;
        d.width = w;
        d.height = h;
        d.eye_height = h * 0.85F;
        d.fixed = fixed;
        mfc(d.eye_height);
        f = t_below(5) == 0 ? 1.0F : fmix();
        s = mc777_dimensions_scale(&d, f);
        mfc(s.width); mfc(s.height); mfc(s.eye_height); mb(s.fixed);
        v = vmix();
        ha(mc777_dimensions_make_bounding_box(&d, v));
    }
}

static void suite_shapes_box_create(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        double v[6], w[6];
        Mc777Shape s, c;
        gbox(v);
        if (!mc777_shapes_box(v[0], v[1], v[2], v[3], v[4], v[5], &s)) {
            mi(0xDEAD);
        } else {
            describe(&s);
            mb(s.id == MC777_SHAPE_ID_EMPTY);
            mb(mc777_shape_is_block_singleton(&s));
        }
        gbox(w);
        mc777_shapes_create(mc777_aabb(w[0], w[1], w[2], w[3], w[4], w[5]), &c);
        describe(&c);
        mb(c.id == MC777_SHAPE_ID_EMPTY);
        mb(mc777_shape_is_block_singleton(&c));
    }
}

static void suite_shapes_collide_list(int n)
{
    Mc777ShapeList list;
    int k, j;
    memset(&list, 0, sizeof list);
    for (k = 0; k < n; k++) {
        int count = t_below(13);
        double x0, y0, z0, distance;
        Mc777Aabb box;
        Mc777Axis axis;
        mc777_shape_list_clear(&list);
        for (j = 0; j < count; j++) {
            const Mc777Shape *base = &g_shapes[t_below(SHAPE_COUNT)];
            int bx = t_below(3) - 1; int by = t_below(3) - 1; int bz = t_below(3) - 1;
            Mc777Shape shape;
            if (!mc777_shape_move(base, (double)bx, (double)by, (double)bz, &shape)) t_fail("collide list move");
            if (!mc777_shape_list_push(&list, &shape)) t_fail("collide list push");
        }
        x0 = t_unit() * 2.0 - 1.3; y0 = t_unit() * 2.0 - 1.0; z0 = t_unit() * 2.0 - 1.3;
        box = mc777_aabb(x0, y0, z0, x0 + 0.6, y0 + 1.8, z0 + 0.6);
        axis = (Mc777Axis)t_below(3);
        switch (t_below(3)) {
        case 0: distance = t_unit() * 2.0 - 1.0; break;
        case 1: distance = t_d(DIST_EPS[t_below(T_COUNT(DIST_EPS))]); break;
        default: distance = (t_unit() - 0.5) * 0.2; break;
        }
        mdc(mc777_shapes_collide(axis, box, &list, distance));
    }
    mc777_shape_list_free(&list);
}

static void suite_shapes_join_is_not_empty(int n)
{
    static Mc777Shape storage[96];
    const Mc777Shape *pool[96];
    int i, k;
    for (i = 0; i < 96; i++) pool[i] = pool_shape(&storage[i]);
    for (k = 0; k < n; k++) {
        int a = t_below(96);
        int b = t_below(8) == 0 ? a : t_below(96);
        Mc777BooleanOp op = VALID_OPS[t_below(T_COUNT(VALID_OPS))];
        mb(mc777_shapes_join_is_not_empty(pool[a], pool[b], op));
    }
}

static void suite_shapes_join(int n)
{
    static Mc777Shape storage[96];
    const Mc777Shape *pool[96];
    int i, k;
    for (i = 0; i < 96; i++) pool[i] = pool_shape(&storage[i]);
    for (k = 0; k < n; k++) {
        int a = t_below(96);
        int b = t_below(8) == 0 ? a : t_below(96);
        Mc777BooleanOp op = VALID_OPS[t_below(T_COUNT(VALID_OPS))];
        Mc777Shape result;
        if (!mc777_shapes_join(pool[a], pool[b], op, &result)) {
            mi(0xFA11);
            continue;
        }
        describe(&result);
        mb(result.id == MC777_SHAPE_ID_EMPTY);
        mb(mc777_shape_is_block_singleton(&result));
    }
}

/* a box on the 1/2^k grid (CubeVoxelShape, DiscreteCubeMerger joins) */
static void grid_box(Mc777Shape *out)
{
    int32_t lo[3], hi[3], parts[3];
    int i;
    for (i = 0; i < 3; i++) {
        parts[i] = 1 << t_below(4);
        lo[i] = t_below(parts[i]);
        hi[i] = lo[i] + 1 + t_below(parts[i] - lo[i]);
    }
    if (!mc777_shapes_box((double)lo[0] / (double)parts[0], (double)lo[1] / (double)parts[1],
            (double)lo[2] / (double)parts[2], (double)hi[0] / (double)parts[0], (double)hi[1] / (double)parts[1],
            (double)hi[2] / (double)parts[2], out)) {
        t_fail("grid box");
    }
}

static void suite_shapes_join_grid(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        Mc777Shape first, second, result;
        const Mc777Shape *b;
        Mc777BooleanOp op;
        grid_box(&first);
        if (t_below(4) == 0) {
            b = &first;
        } else {
            grid_box(&second);
            b = &second;
        }
        op = VALID_OPS[t_below(T_COUNT(VALID_OPS))];
        mb(mc777_shapes_join_is_not_empty(&first, b, op));
        if (!mc777_shapes_join(&first, b, op, &result)) {
            mi(0xFA11);
            continue;
        }
        describe(&result);
        mb(result.id == MC777_SHAPE_ID_EMPTY);
        mb(mc777_shape_is_block_singleton(&result));
    }
}

static void suite_math_sin_cos_edges(int n)
{
    int k;
    for (k = 0; k < n; k++) {
        int idx = t_below(T_COUNT(TRIG_EDGE_HI));
        int delta = t_below(3);
        uint64_t hi = (uint64_t)(uint32_t)(TRIG_EDGE_HI[idx] + delta - 1) & 0x7FFFFFFFU;
        uint64_t lo = t_next() & 0xFFFFFFFFU;
        uint64_t sign = t_next() & 0x8000000000000000ULL;
        double x = t_d((hi << 32) | lo | sign);
        md(mc777_java_sin(x));
        md(mc777_java_cos(x));
    }
}

static void suite_shapes_collide_tiny(int n)
{
    Mc777ShapeList list;
    int k, j;
    memset(&list, 0, sizeof list);
    for (k = 0; k < n; k++) {
        int count = t_below(4);
        double y0, distance;
        Mc777Aabb box;
        Mc777Axis axis;
        mc777_shape_list_clear(&list);
        for (j = 0; j < count; j++) {
            const Mc777Shape *base;
            int by;
            Mc777Shape shape;
            if (t_below(2) == 0) {
                if (!mc777_shape_list_push(&list, &g_empty)) t_fail("tiny list push");
                continue;
            }
            base = &g_shapes[t_below(SHAPE_COUNT)];
            by = t_below(3) - 1;
            if (!mc777_shape_move(base, 0.0, (double)by, 0.0, &shape)) t_fail("tiny list move");
            if (!mc777_shape_list_push(&list, &shape)) t_fail("tiny list push");
        }
        y0 = t_unit() * 2.0 - 1.0;
        box = mc777_aabb(0.2, y0, 0.2, 0.8, y0 + 1.8, 0.8);
        axis = (Mc777Axis)t_below(3);
        distance = t_d(DIST_EPS[t_below(T_COUNT(DIST_EPS))]);
        mdc(mc777_shapes_collide(axis, box, &list, distance));
    }
    mc777_shape_list_free(&list);
}

static void suite_aabb_clip_edges(int n)
{
    int k, i;
    for (k = 0; k < n; k++) {
        double x0 = (double)(t_below(33) - 16) / 8.0;
        double y0 = (double)(t_below(33) - 16) / 8.0;
        double z0 = (double)(t_below(33) - 16) / 8.0;
        double sx = (double)(1 + t_below(16)) / 8.0;
        double sy = (double)(1 + t_below(16)) / 8.0;
        double sz = (double)(1 + t_below(16)) / 8.0;
        Mc777Aabb a = mc777_aabb(x0, y0, z0, x0 + sx, y0 + sy, z0 + sz);
        int axis = t_below(3);
        double p[3], f[3], t[3], len;
        bool from_max, found;
        Mc777Vec3 hit = {0.0, 0.0, 0.0};
        for (i = 0; i < 3; i++) {
            double lo = mc777_aabb_min(a, (Mc777Axis)i);
            double hi = mc777_aabb_max(a, (Mc777Axis)i);
            switch (t_below(3)) {
            case 0: { double eps = t_d(EPS[t_below(T_COUNT(EPS))]); p[i] = lo + eps; break; }
            case 1: { double eps = t_d(EPS[t_below(T_COUNT(EPS))]); p[i] = hi + eps; break; }
            default: p[i] = lo + (hi - lo) * 0.5; break;
            }
        }
        len = (double)(1 + t_below(4));
        from_max = t_below(2) == 0;
        for (i = 0; i < 3; i++) {
            f[i] = p[i];
            t[i] = p[i];
        }
        f[axis] = from_max ? mc777_aabb_max(a, (Mc777Axis)axis) + len : mc777_aabb_min(a, (Mc777Axis)axis) - len;
        t[axis] = from_max ? mc777_aabb_min(a, (Mc777Axis)axis) - len : mc777_aabb_max(a, (Mc777Axis)axis) + len;
        if (t_below(2) == 0) {
            int j = (axis + 1 + t_below(2)) % 3;
            double eps = t_d(EPS[t_below(T_COUNT(EPS))]);
            t[j] = t[j] + eps;
        }
        found = mc777_aabb_clip(a, mc777_vec3(f[0], f[1], f[2]), mc777_vec3(t[0], t[1], t[2]), &hit);
        mb(found);
        if (found) hv(hit);
    }
}

typedef void (*SuiteFn)(int n);

static const struct { const char *name; SuiteFn run; } SUITES[] = {
    {"math_sin_cos", suite_math_sin_cos},
    {"math_asin_acos", suite_math_asin_acos},
    {"math_atan_atan2", suite_math_atan_atan2},
    {"math_sqrt", suite_math_sqrt},
    {"math_floor_ceil_round", suite_math_floor_ceil_round},
    {"math_remainder", suite_math_remainder},
    {"math_narrowing", suite_math_narrowing},
    {"math_minmax_abs", suite_math_minmax_abs},
    {"mth_sin_cos", suite_mth_sin_cos},
    {"mth_sin_table", suite_mth_sin_table},
    {"mth_floor_ceil", suite_mth_floor_ceil},
    {"mth_clamp", suite_mth_clamp},
    {"mth_lerp", suite_mth_lerp},
    {"mth_degrees", suite_mth_degrees},
    {"mth_misc", suite_mth_misc},
    {"mth_atan2", suite_mth_atan2},
    {"mth_get_seed", suite_mth_get_seed},
    {"vec3_ops", suite_vec3_ops},
    {"vec3_view_vector", suite_vec3_view_vector},
    {"vec3_block_corners", suite_vec3_block_corners},
    {"vec2_ops", suite_vec2_ops},
    {"block_pos", suite_block_pos},
    {"direction", suite_direction},
    {"aabb_ops", suite_aabb_ops},
    {"aabb_clip", suite_aabb_clip},
    {"entity_dimensions", suite_entity_dimensions},
    {"shapes_box_create", suite_shapes_box_create},
    {"shapes_collide_list", suite_shapes_collide_list},
    {"shapes_join_is_not_empty", suite_shapes_join_is_not_empty},
    {"shapes_join", suite_shapes_join},
    {"shapes_join_grid", suite_shapes_join_grid},
    {"math_sin_cos_edges", suite_math_sin_cos_edges},
    {"shapes_collide_tiny", suite_shapes_collide_tiny},
    {"aabb_clip_edges", suite_aabb_clip_edges},
};

/* ---- checks ---- */

static void check_sin_cases(void)
{
    int i, bad = 0;
    for (i = 0; i < SIN_CASE_COUNT; i++) {
        double angle = t_d(SIN_CASES[i].angle);
        uint32_t s = t_fbits(mc777_mth_sin(angle));
        uint32_t c = t_fbits(mc777_mth_cos(angle));
        g_checks += 2;
        if (s != SIN_CASES[i].sin_bits || c != SIN_CASES[i].cos_bits) {
            char what[160];
            snprintf(what, sizeof what, "Mth.sin/cos(%.17g): got %08X/%08X want %08X/%08X", angle,
                (unsigned)s, (unsigned)c, (unsigned)SIN_CASES[i].sin_bits, (unsigned)SIN_CASES[i].cos_bits);
            t_fail(what);
            bad++;
        }
    }
    printf("  Mth.sin/Mth.cos explicit angles: %d, mismatches %d\n", SIN_CASE_COUNT, bad);
    /* Mth.sin(1.0F), spelled out */
    g_checks += 3;
    for (i = 0; i < SIN_CASE_COUNT && SIN_CASES[i].angle != 0x3FF0000000000000ULL; i++) {
    }
    if (i == SIN_CASE_COUNT || t_fbits(mc777_mth_sin((double)1.0F)) != SIN_CASES[i].sin_bits) t_fail("Mth.sin(1.0F)");
    if (t_fbits(mc777_mth_sin(0.0)) != 0U) t_fail("Mth.sin(0)");
    if (t_fbits(mc777_mth_cos(0.0)) != 0x3F800000U) t_fail("Mth.cos(0)");
}

static void check_explicit_collides(void)
{
    int i, bad = 0;
    for (i = 0; i < EXPLICIT_COUNT; i++) {
        const ExplicitCollide *e = &EXPLICIT[i];
        Mc777Aabb box;
        double got;
        box.min_x = t_d(e->box[0]); box.min_y = t_d(e->box[1]); box.min_z = t_d(e->box[2]);
        box.max_x = t_d(e->box[3]); box.max_y = t_d(e->box[4]); box.max_z = t_d(e->box[5]);
        got = mc777_shape_collide(&g_shapes[e->shape], (Mc777Axis)e->axis, box, t_d(e->distance));
        g_checks++;
        if (t_dbits(got) != e->expect) {
            char what[400];
            snprintf(what, sizeof what, "collide %s axis %d distance %.17g: got %.17g want %.17g",
                SHAPE_NAMES[e->shape], e->axis, t_d(e->distance), got, t_d(e->expect));
            t_fail(what);
            bad++;
        }
    }
    printf("  VoxelShape.collide named block states: %d cases, mismatches %d\n", EXPLICIT_COUNT, bad);
}

static void check_shape_table(void)
{
    int i, bad[3] = {0, 0, 0};
    for (i = 0; i < SHAPE_COUNT; i++) {
        uint64_t got[3];
        int part;
        t_seed(0x5EED0000ULL + (uint64_t)i * 3U); g_hash = T_HASH_INIT; basic(&g_shapes[i]); got[0] = g_hash;
        t_seed(0x5EED0001ULL + (uint64_t)i * 3U); g_hash = T_HASH_INIT; collide_queries(&g_shapes[i], 300); got[1] = g_hash;
        t_seed(0x5EED0002ULL + (uint64_t)i * 3U); g_hash = T_HASH_INIT; moved(&g_shapes[i], 100); got[2] = g_hash;
        for (part = 0; part < 3; part++) {
            static const char *const parts[3] = {"bounds/toAabbs/findIndex", "collide", "move+collide"};
            g_checks++;
            if (got[part] != SHAPE_EXPECT[i * 3 + part]) {
                char what[400];
                snprintf(what, sizeof what, "shape %d %s: %s", i, SHAPE_NAMES[i], parts[part]);
                t_fail(what);
                bad[part]++;
            }
        }
    }
    printf("  %d distinct collision shapes: basic mismatches %d, collide %d, moved %d\n", SHAPE_COUNT,
        bad[0], bad[1], bad[2]);
}

static void check_special_shapes(void)
{
    Mc777Shape box, border;
    double got;
    g_checks += 6;
    g_hash = T_HASH_INIT; describe(&g_empty);
    if (g_hash != EXPECT_EMPTY_DESCRIBE) t_fail("Shapes.empty()");
    g_hash = T_HASH_INIT; describe(&g_block);
    if (g_hash != EXPECT_BLOCK_DESCRIBE) t_fail("Shapes.block()");
    g_hash = T_HASH_INIT; describe(&g_infinity);
    if (g_hash != EXPECT_INFINITY_DESCRIBE) t_fail("Shapes.INFINITY");
    if (!mc777_shapes_box(-29999984.0, t_d(0xFFF0000000000000ULL), -29999984.0, 29999984.0,
            t_d(0x7FF0000000000000ULL), 29999984.0, &box)) {
        t_fail("world border box");
        return;
    }
    if (!mc777_shapes_join(&g_infinity, &box, MC777_OP_ONLY_FIRST, &border)) {
        t_fail("world border join");
        return;
    }
    g_hash = T_HASH_INIT; describe(&border);
    if (g_hash != EXPECT_BORDER_DESCRIBE) t_fail("world border shape");
    got = mc777_shape_collide(&border, MC777_AXIS_X, mc777_aabb(29999983.5, 64.0, 0.0, 29999983.9, 65.8, 0.6), 1.0);
    if (t_dbits(got) != EXPECT_BORDER_COLLIDE) t_fail("world border collide");
    if (!mc777_shape_is_block_singleton(&g_shapes[1]) || mc777_shape_is_block_singleton(&g_infinity)) t_fail("block singleton");
    printf("  Shapes.empty/block/INFINITY and the world border join checked\n");
}

static void check_lists(void)
{
    Mc777ShapeList shapes;
    Mc777AabbList boxes;
    int i;
    memset(&shapes, 0, sizeof shapes);
    memset(&boxes, 0, sizeof boxes);
    for (i = 0; i < 1000; i++) {
        if (!mc777_shape_list_push(&shapes, &g_shapes[i % SHAPE_COUNT])) t_fail("shape list push");
        if (!mc777_aabb_list_push(&boxes, mc777_aabb((double)i, 0.0, 0.0, 0.0, 1.0, 1.0))) t_fail("aabb list push");
    }
    g_checks += 4;
    if (shapes.count != 1000 || shapes.items[999].id != g_shapes[999 % SHAPE_COUNT].id) t_fail("shape list contents");
    if (boxes.count != 1000 || boxes.items[999].max_x != 999.0 || boxes.items[999].min_x != 0.0) t_fail("aabb list contents");
    mc777_shape_list_clear(&shapes);
    mc777_aabb_list_clear(&boxes);
    if (shapes.count != 0 || boxes.count != 0 || shapes.capacity < 1000) t_fail("list clear");
    mc777_shape_list_free(&shapes);
    mc777_aabb_list_free(&boxes);
    if (shapes.items != NULL || boxes.items != NULL) t_fail("list free");
}

static void check_suites(void)
{
    int i, j;
    for (i = 0; i < T_COUNT(SUITE_EXPECT); i++) {
        SuiteFn run = NULL;
        for (j = 0; j < T_COUNT(SUITES); j++) {
            if (strcmp(SUITES[j].name, SUITE_EXPECT[i].name) == 0) run = SUITES[j].run;
        }
        g_checks++;
        if (run == NULL) {
            t_fail(SUITE_EXPECT[i].name);
            continue;
        }
        t_seed(0xC0FFEE00ULL + (uint64_t)i);
        g_hash = T_HASH_INIT;
        run(SUITE_EXPECT[i].count);
        if (g_hash != SUITE_EXPECT[i].expect) {
            char what[160];
            snprintf(what, sizeof what, "suite %s (%d inputs): hash %016llX want %016llX", SUITE_EXPECT[i].name,
                SUITE_EXPECT[i].count, (unsigned long long)g_hash, (unsigned long long)SUITE_EXPECT[i].expect);
            t_fail(what);
        } else {
            printf("  %-26s %7d inputs ok\n", SUITE_EXPECT[i].name, SUITE_EXPECT[i].count);
        }
    }
}

int main(void)
{
    build_shapes();
    check_sin_cases();
    check_explicit_collides();
    check_special_shapes();
    check_shape_table();
    check_lists();
    check_suites();
    if (g_failures != 0) {
        printf("FAIL medium math: %d of %d checks failed\n", g_failures, g_checks);
        return 1;
    }
    printf("PASS medium math (%d checks)\n", g_checks);
    return 0;
}

#endif /* MC_MEDIUM_AVAILABLE */
