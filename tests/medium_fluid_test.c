/* MEDIUM fluid tests (Task 9): FluidState height, flow, camera height and
 * shape (FlowingFluid), EntityFluidInteraction (fluid heights, eyes,
 * currents), swimming, LivingEntity.travelInFluid/travelInWater/
 * travelInLava, jumpInLiquid/goDownInWater and bubble columns.
 *
 * Every expected value was computed by running Mojang 26.3 code headless:
 * FluidState methods on a map-backed BlockGetter (vanilla data-pack tags
 * loaded), and a Player in a stub ClientLevel whose Entity.move is the
 * open-fluid case (no collision, block speed factor 1) followed by the
 * checkFallDamage call the real move makes for a local-authoritative
 * entity (LivingEntity.checkFallDamage re-runs updateFluidInteraction when
 * not in water, which moves the LAVA_SLOPE cases). Doubles and floats
 * are stored as IEEE-754 bit patterns and compared bit for bit.
 *
 * The FLUID functions are static, so this file includes api.c. The Makefile
 * links api.c as well, so every public definition of this copy is renamed
 * below; the list must follow tests/public_symbols.txt (a public symbol
 * missing here shows up as a duplicate-symbol link error).
 *
 * Groups that need other MEDIUM slots (MATH, WORLD, MOVE, TRAVEL,
 * GENERATED-777) first probe them and print SKIP while those slots are still
 * stubs; the pure FLUID checks always run. */

#define mc776_play_serverbound_block_dig_decode   fluidtest_mc776_play_serverbound_block_dig_decode
#define mc776_play_serverbound_block_dig_encode   fluidtest_mc776_play_serverbound_block_dig_encode
#define mc776_play_serverbound_use_item_decode    fluidtest_mc776_play_serverbound_use_item_decode
#define mc776_play_serverbound_use_item_encode    fluidtest_mc776_play_serverbound_use_item_encode
#define mc_attribute_iterator_next                fluidtest_mc_attribute_iterator_next
#define mc_backend_name                           fluidtest_mc_backend_name
#define mc_block_change_iterator_next             fluidtest_mc_block_change_iterator_next
#define mc_canonical_header_init                  fluidtest_mc_canonical_header_init
#define mc_chunk_section_block_state              fluidtest_mc_chunk_section_block_state
#define mc_chunk_section_iterator_init            fluidtest_mc_chunk_section_iterator_init
#define mc_chunk_section_iterator_next            fluidtest_mc_chunk_section_iterator_next
#define mc_client_attack_entity                   fluidtest_mc_client_attack_entity
#define mc_client_backend                         fluidtest_mc_client_backend
#define mc_client_click_container_button          fluidtest_mc_client_click_container_button
#define mc_client_click_window                    fluidtest_mc_client_click_window
#define mc_client_close_window                    fluidtest_mc_client_close_window
#define mc_client_connect                         fluidtest_mc_client_connect
#define mc_client_connect_profile                 fluidtest_mc_client_connect_profile
#define mc_client_create                          fluidtest_mc_client_create
#define mc_client_destroy                         fluidtest_mc_client_destroy
#define mc_client_dig_block                       fluidtest_mc_client_dig_block
#define mc_client_disconnect                      fluidtest_mc_client_disconnect
#define mc_client_open                            fluidtest_mc_client_open
#define mc_client_place_block                     fluidtest_mc_client_place_block
#define mc_client_poll                            fluidtest_mc_client_poll
#define mc_client_protocol                        fluidtest_mc_client_protocol
#define mc_client_request_respawn                 fluidtest_mc_client_request_respawn
#define mc_client_run                             fluidtest_mc_client_run
#define mc_client_select_hotbar_slot              fluidtest_mc_client_select_hotbar_slot
#define mc_client_send                            fluidtest_mc_client_send
#define mc_client_send_batch                      fluidtest_mc_client_send_batch
#define mc_client_send_client_information         fluidtest_mc_client_send_client_information
#define mc_client_send_command                    fluidtest_mc_client_send_command
#define mc_client_send_entity_action              fluidtest_mc_client_send_entity_action
#define mc_client_send_named                      fluidtest_mc_client_send_named
#define mc_client_send_player_abilities           fluidtest_mc_client_send_player_abilities
#define mc_client_send_player_input               fluidtest_mc_client_send_player_input
#define mc_client_send_player_position            fluidtest_mc_client_send_player_position
#define mc_client_set_automatic_replies           fluidtest_mc_client_set_automatic_replies
#define mc_client_set_backend                     fluidtest_mc_client_set_backend
#define mc_client_set_compression                 fluidtest_mc_client_set_compression
#define mc_client_set_local_address               fluidtest_mc_client_set_local_address
#define mc_client_set_creative_slot               fluidtest_mc_client_set_creative_slot
#define mc_client_set_creative_slot_damage        fluidtest_mc_client_set_creative_slot_damage
#define mc_client_set_read_timeout                fluidtest_mc_client_set_read_timeout
#define mc_client_set_state                       fluidtest_mc_client_set_state
#define mc_client_set_stream_transforms           fluidtest_mc_client_set_stream_transforms
#define mc_client_shutdown_write                  fluidtest_mc_client_shutdown_write
#define mc_client_state                           fluidtest_mc_client_state
#define mc_client_swing_arm                       fluidtest_mc_client_swing_arm
#define mc_client_traffic                         fluidtest_mc_client_traffic
#define mc_client_use_item                        fluidtest_mc_client_use_item
#define mc_client_wait                            fluidtest_mc_client_wait
#define mc_client_wait_closed                     fluidtest_mc_client_wait_closed
#define mc_decode_canonical_action                fluidtest_mc_decode_canonical_action
#define mc_decode_canonical_block_change          fluidtest_mc_decode_canonical_block_change
#define mc_decode_canonical_inventory             fluidtest_mc_decode_canonical_inventory
#define mc_decode_canonical_movement              fluidtest_mc_decode_canonical_movement
#define mc_decode_packet                          fluidtest_mc_decode_packet
#define mc_entity_id_iterator_next                fluidtest_mc_entity_id_iterator_next
#define mc_entity_metadata_iterator               fluidtest_mc_entity_metadata_iterator
#define mc_entity_metadata_iterator_next          fluidtest_mc_entity_metadata_iterator_next
#define mc_entity_equipment_slot_supported        fluidtest_mc_entity_equipment_slot_supported
#define mc_error_clear                            fluidtest_mc_error_clear
#define mc_error_name                             fluidtest_mc_error_name
#define mc_item_component_iterator_next           fluidtest_mc_item_component_iterator_next
#define mc_item_components_iterator               fluidtest_mc_item_components_iterator
#define mc_item_iterator_next                     fluidtest_mc_item_iterator_next
#define mc_local_player_add_effect                fluidtest_mc_local_player_add_effect
#define mc_local_player_apply_packet              fluidtest_mc_local_player_apply_packet
#define mc_local_player_create                    fluidtest_mc_local_player_create
#define mc_local_player_destroy                   fluidtest_mc_local_player_destroy
#define mc_local_player_reset                     fluidtest_mc_local_player_reset
#define mc_local_player_set_abilities             fluidtest_mc_local_player_set_abilities
#define mc_local_player_set_attribute_base        fluidtest_mc_local_player_set_attribute_base
#define mc_local_player_set_game_mode             fluidtest_mc_local_player_set_game_mode
#define mc_local_player_set_option                fluidtest_mc_local_player_set_option
#define mc_local_player_state                     fluidtest_mc_local_player_state
#define mc_local_player_tick                      fluidtest_mc_local_player_tick
#define mc_local_player_tick_move                 fluidtest_mc_local_player_tick_move
#define mc_multi_block_change_iterator            fluidtest_mc_multi_block_change_iterator
#define mc_offline_uuid                           fluidtest_mc_offline_uuid
#define mc_packet_arm_animation                   fluidtest_mc_packet_arm_animation
#define mc_packet_at                              fluidtest_mc_packet_at
#define mc_packet_attack_entity                   fluidtest_mc_packet_attack_entity
#define mc_packet_block_dig                       fluidtest_mc_packet_block_dig
#define mc_packet_block_place                     fluidtest_mc_packet_block_place
#define mc_packet_bool                            fluidtest_mc_packet_bool
#define mc_packet_buffer_i32                      fluidtest_mc_packet_buffer_i32
#define mc_packet_buffer_varint                   fluidtest_mc_packet_buffer_varint
#define mc_packet_bytes                           fluidtest_mc_packet_bytes
#define mc_packet_client_information              fluidtest_mc_packet_client_information
#define mc_packet_close_window                    fluidtest_mc_packet_close_window
#define mc_packet_command                         fluidtest_mc_packet_command
#define mc_packet_container_button                fluidtest_mc_packet_container_button
#define mc_packet_count                           fluidtest_mc_packet_count
#define mc_packet_decoded_size                    fluidtest_mc_packet_decoded_size
#define mc_packet_double                          fluidtest_mc_packet_double
#define mc_packet_empty_window_click              fluidtest_mc_packet_empty_window_click
#define mc_packet_entity_action                   fluidtest_mc_packet_entity_action
#define mc_packet_family                          fluidtest_mc_packet_family
#define mc_packet_family_name                     fluidtest_mc_packet_family_name
#define mc_packet_float                           fluidtest_mc_packet_float
#define mc_packet_held_item_slot                  fluidtest_mc_packet_held_item_slot
#define mc_packet_i16                             fluidtest_mc_packet_i16
#define mc_packet_i32                             fluidtest_mc_packet_i32
#define mc_packet_i64                             fluidtest_mc_packet_i64
#define mc_packet_i8                              fluidtest_mc_packet_i8
#define mc_packet_id                              fluidtest_mc_packet_id
#define mc_packet_init                            fluidtest_mc_packet_init
#define mc_packet_name                            fluidtest_mc_packet_name
#define mc_packet_nbt                             fluidtest_mc_packet_nbt
#define mc_packet_plain_item                      fluidtest_mc_packet_plain_item
#define mc_packet_player_abilities                fluidtest_mc_packet_player_abilities
#define mc_packet_player_input                    fluidtest_mc_packet_player_input
#define mc_packet_player_position                 fluidtest_mc_packet_player_position
#define mc_packet_position                        fluidtest_mc_packet_position
#define mc_packet_respawn_request                 fluidtest_mc_packet_respawn_request
#define mc_packet_set_creative_slot               fluidtest_mc_packet_set_creative_slot
#define mc_packet_set_creative_slot_damage        fluidtest_mc_packet_set_creative_slot_damage
#define mc_packet_string                          fluidtest_mc_packet_string
#define mc_packet_string_n                        fluidtest_mc_packet_string_n
#define mc_packet_u16                             fluidtest_mc_packet_u16
#define mc_packet_u32                             fluidtest_mc_packet_u32
#define mc_packet_u64                             fluidtest_mc_packet_u64
#define mc_packet_u8                              fluidtest_mc_packet_u8
#define mc_packet_untrusted_component_item        fluidtest_mc_packet_untrusted_component_item
#define mc_packet_use_item                        fluidtest_mc_packet_use_item
#define mc_packet_uuid                            fluidtest_mc_packet_uuid
#define mc_packet_varint                          fluidtest_mc_packet_varint
#define mc_packet_varlong                         fluidtest_mc_packet_varlong
#define mc_packet_window_click                    fluidtest_mc_packet_window_click
#define mc_protocol_by_name                       fluidtest_mc_protocol_by_name
#define mc_protocol_features                      fluidtest_mc_protocol_features
#define mc_protocol_name                          fluidtest_mc_protocol_name
#define mc_protocol_supported                     fluidtest_mc_protocol_supported
#define mc_reader_block_change                    fluidtest_mc_reader_block_change
#define mc_reader_clientbound_block_event         fluidtest_mc_reader_clientbound_block_event
#define mc_reader_bool                            fluidtest_mc_reader_bool
#define mc_reader_buffer_i32                      fluidtest_mc_reader_buffer_i32
#define mc_reader_buffer_varint                   fluidtest_mc_reader_buffer_varint
#define mc_reader_bytes                           fluidtest_mc_reader_bytes
#define mc_reader_clientbound_entity_spawn        fluidtest_mc_reader_clientbound_entity_spawn
#define mc_reader_clientbound_object_spawn        fluidtest_mc_reader_clientbound_object_spawn
#define mc_reader_clientbound_world_particles     fluidtest_mc_reader_clientbound_world_particles
#define mc_reader_clientbound_entity_status       fluidtest_mc_reader_clientbound_entity_status
#define mc_reader_clientbound_entity_look         fluidtest_mc_reader_clientbound_entity_look
#define mc_reader_clientbound_entity_move         fluidtest_mc_reader_clientbound_entity_move
#define mc_reader_clientbound_entity_move_look    fluidtest_mc_reader_clientbound_entity_move_look
#define mc_reader_clientbound_join_game           fluidtest_mc_reader_clientbound_join_game
#define mc_reader_clientbound_living_entity_spawn fluidtest_mc_reader_clientbound_living_entity_spawn
#define mc_reader_clientbound_player_info         fluidtest_mc_reader_clientbound_player_info
#define mc_reader_clientbound_player_remove       fluidtest_mc_reader_clientbound_player_remove
#define mc_reader_clientbound_player_position     fluidtest_mc_reader_clientbound_player_position
#define mc_reader_clientbound_remove_entities     fluidtest_mc_reader_clientbound_remove_entities
#define mc_reader_clientbound_respawn             fluidtest_mc_reader_clientbound_respawn
#define mc_reader_clientbound_system_chat         fluidtest_mc_reader_clientbound_system_chat
#define mc_reader_clientbound_time_update         fluidtest_mc_reader_clientbound_time_update
#define mc_reader_container_content               fluidtest_mc_reader_container_content
#define mc_reader_container_data                  fluidtest_mc_reader_container_data
#define mc_reader_container_open                  fluidtest_mc_reader_container_open
#define mc_reader_double                          fluidtest_mc_reader_double
#define mc_reader_entity_equipment                fluidtest_mc_reader_entity_equipment
#define mc_reader_entity_hand_use_metadata        fluidtest_mc_reader_entity_hand_use_metadata
#define mc_reader_finish                          fluidtest_mc_reader_finish
#define mc_reader_float                           fluidtest_mc_reader_float
#define mc_reader_i16                             fluidtest_mc_reader_i16
#define mc_reader_i32                             fluidtest_mc_reader_i32
#define mc_reader_i64                             fluidtest_mc_reader_i64
#define mc_reader_i8                              fluidtest_mc_reader_i8
#define mc_reader_init                            fluidtest_mc_reader_init
#define mc_reader_init_mode                       fluidtest_mc_reader_init_mode
#define mc_reader_inventory_slot_update           fluidtest_mc_reader_inventory_slot_update
#define mc_reader_item_stack                      fluidtest_mc_reader_item_stack
#define mc_reader_nbt                             fluidtest_mc_reader_nbt
#define mc_reader_nbt_name                        fluidtest_mc_reader_nbt_name
#define mc_reader_nbt_value                       fluidtest_mc_reader_nbt_value
#define mc_reader_plain_item                      fluidtest_mc_reader_plain_item
#define mc_reader_position                        fluidtest_mc_reader_position
#define mc_reader_remaining                       fluidtest_mc_reader_remaining
#define mc_reader_scoreboard_display              fluidtest_mc_reader_scoreboard_display
#define mc_reader_scoreboard_objective            fluidtest_mc_reader_scoreboard_objective
#define mc_reader_scoreboard_reset                fluidtest_mc_reader_scoreboard_reset
#define mc_reader_scoreboard_score                fluidtest_mc_reader_scoreboard_score
#define mc_reader_skip                            fluidtest_mc_reader_skip
#define mc_reader_string                          fluidtest_mc_reader_string
#define mc_reader_string_bounded                  fluidtest_mc_reader_string_bounded
#define mc_reader_u16                             fluidtest_mc_reader_u16
#define mc_reader_u32                             fluidtest_mc_reader_u32
#define mc_reader_u64                             fluidtest_mc_reader_u64
#define mc_reader_u8                              fluidtest_mc_reader_u8
#define mc_reader_uuid                            fluidtest_mc_reader_uuid
#define mc_player_info_iterator                   fluidtest_mc_player_info_iterator
#define mc_player_info_iterator_next              fluidtest_mc_player_info_iterator_next
#define mc_player_remove_iterator                 fluidtest_mc_player_remove_iterator
#define mc_session_client                         fluidtest_mc_session_client
#define mc_session_connect                        fluidtest_mc_session_connect
#define mc_session_create                         fluidtest_mc_session_create
#define mc_session_destroy                        fluidtest_mc_session_destroy
#define mc_session_player                         fluidtest_mc_session_player
#define mc_session_poll                           fluidtest_mc_session_poll
#define mc_session_set_callbacks                  fluidtest_mc_session_set_callbacks
#define mc_session_tick                           fluidtest_mc_session_tick
#define mc_session_world                          fluidtest_mc_session_world
#define mc_uuid_iterator_next                     fluidtest_mc_uuid_iterator_next
#define mc_reader_varint                          fluidtest_mc_reader_varint
#define mc_reader_varlong                         fluidtest_mc_reader_varlong
#define mc_remove_entities_iterator               fluidtest_mc_remove_entities_iterator
#define mc_replay_reader_finish                   fluidtest_mc_replay_reader_finish
#define mc_replay_reader_init                     fluidtest_mc_replay_reader_init
#define mc_replay_reader_next                     fluidtest_mc_replay_reader_next
#define mc_server_accept                          fluidtest_mc_server_accept
#define mc_server_create                          fluidtest_mc_server_create
#define mc_server_destroy                         fluidtest_mc_server_destroy
#define mc_server_port                            fluidtest_mc_server_port
#define mc_status_ping                            fluidtest_mc_status_ping
#define mc_status_ping_nonce                      fluidtest_mc_status_ping_nonce
#define mc_stream_decoder_buffered_size           fluidtest_mc_stream_decoder_buffered_size
#define mc_stream_decoder_config_init             fluidtest_mc_stream_decoder_config_init
#define mc_stream_decoder_create                  fluidtest_mc_stream_decoder_create
#define mc_stream_decoder_destroy                 fluidtest_mc_stream_decoder_destroy
#define mc_stream_decoder_feed                    fluidtest_mc_stream_decoder_feed
#define mc_stream_decoder_finish                  fluidtest_mc_stream_decoder_finish
#define mc_stream_decoder_reset                   fluidtest_mc_stream_decoder_reset
#define mc_stream_decoder_retained_size           fluidtest_mc_stream_decoder_retained_size
#define mc_stream_decoder_set_compression         fluidtest_mc_stream_decoder_set_compression
#define mc_supported_protocols                    fluidtest_mc_supported_protocols
#define mc_time_update_iterator                   fluidtest_mc_time_update_iterator
#define mc_time_update_iterator_next              fluidtest_mc_time_update_iterator_next
#define mc_update_attributes_iterator             fluidtest_mc_update_attributes_iterator
#define mc_uuid_format                            fluidtest_mc_uuid_format
#define mc_uuid_parse                             fluidtest_mc_uuid_parse
#define mc_window_items_iterator                  fluidtest_mc_window_items_iterator
#define mc_world_apply_packet                     fluidtest_mc_world_apply_packet
#define mc_world_create                           fluidtest_mc_world_create
#define mc_world_destroy                          fluidtest_mc_world_destroy
#define mc_world_get_block                        fluidtest_mc_world_get_block
#define mc_world_set_block                        fluidtest_mc_world_set_block
#define mc_world_set_border                       fluidtest_mc_world_set_border
#define mc_world_set_prediction_sequence          fluidtest_mc_world_set_prediction_sequence
#include "api.c"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP medium fluid (MEDIUM unavailable on this target)");
    return 0;
}

#else

typedef struct {
    int32_t x, y, z, state;
} FluidTestBlock;

/* FluidState.getFlow / getHeight / getHeightForCamera / getShape (max y) /
 * Fluid.getAABB (max y) at one position of world 0, 1 or 2. */
typedef struct {
    int world;
    int32_t x, y, z;
    uint64_t flow_x, flow_y, flow_z;
    uint32_t height, camera_height;
    int shape_empty;
    uint64_t shape_max_y;
    int has_aabb;
    uint64_t aabb_max_y;
} FluidFlowCase;

/* Entity.updateFluidInteraction, Player.updateIsUnderwater, then (travel)
 * LivingEntity.travelInFluid. flags: 1 sprinting, 2 on ground, 4 flying,
 * 8 dolphins grace, 16 slow falling, 32 first tick kept. */
typedef struct {
    const char *name;
    const FluidTestBlock *blocks;
    size_t block_count;
    uint64_t x, y, z, dx, dy, dz;
    uint32_t yaw;
    int flags;
    uint64_t water_efficiency;
    uint32_t input_x, input_y, input_z;
    int travel;
    int updated, in_water, in_lava, eye_in_water, eye_in_lava, underwater,
        should_travel;
    uint64_t water_height, lava_height, fall_distance;
    uint64_t current_x, current_y, current_z;
    uint64_t travel_x, travel_y, travel_z;
} FluidEntityCase;

/* BubbleColumnBlock.entityInside; mode 0 precise, 1 not precise, 2 flying. */
typedef struct {
    int32_t x, y, z, state;
    int mode;
    uint64_t dx, dy, dz;
    uint64_t result_x, result_y, result_z, fall_distance;
} FluidBubbleCase;

/* LivingEntity.getFluidFallingAdjustedMovement on (0.25, y, -0.5). */
typedef struct {
    uint64_t gravity;
    int falling, sprinting;
    uint64_t y, result_y;
} FluidAdjustCase;

/* LivingEntity.updateSwimAmount from start with the given pose. */
typedef struct {
    uint32_t start;
    int32_t pose;
    uint32_t result;
} FluidSwimAmountCase;

/* Player.updateSwimming at (x + 0.5, 64.1, 800.5) of FLUID_SWIM_WORLD.
 * flags: 1 sprinting, 2 swimming already, 4 flying, 8 wasEyeInWater. */
typedef struct {
    int32_t x;
    int flags;
    int in_water, under_water, swimming, swimming_flag;
} FluidSwimCase;

static const FluidTestBlock FLUID_WORLD_SPREAD[] = {
    { 0, 64, 0, 89 },
    { 1, 64, 0, 90 },
    { 2, 64, 0, 91 },
    { 3, 64, 0, 92 },
    { 0, 64, 1, 90 },
    { 0, 64, 2, 92 },
    { -1, 64, 0, 1 },
    { 0, 63, -1, 93 },
    { 1, 64, -1, 6908 },
    { 1, 63, -1, 91 },
    { 1, 64, 1, 4926 },
    { 1, 63, 1, 94 },
    { 2, 64, 1, 107 },
    { 3, 64, 1, 96 },
    { 2, 64, -1, 89 },
    { 0, 65, 0, 90 },
    { 2, 65, 0, 1 },
    { 2, 64, 2, 15179 },
    { 2, 65, 2, 661 },
    { 3, 64, 2, 95 },
    { 2, 65, -1, 15178 },
    { 3, 64, -1, 104 },
    { 3, 65, -1, 89 },
    { 4, 64, 0, 18652 },
    { 4, 65, 0, 18419 },
};
static const FluidTestBlock FLUID_WORLD_FALLING[] = {
    { 10, 70, 10, 97 },
    { 11, 70, 10, 1 },
    { 10, 70, 12, 98 },
    { 10, 71, 11, 1 },
    { 14, 70, 10, 97 },
    { 15, 70, 10, 8597 },
    { 13, 70, 10, 92 },
    { 14, 70, 9, 95 },
    { 14, 70, 14, 101 },
    { 15, 70, 14, 105 },
    { 13, 70, 14, 91 },
    { 14, 70, 15, 99 },
    { 14, 70, 13, 15179 },
    { 17, 70, 10, 97 },
    { 20, 70, 10, 97 },
    { 21, 70, 10, 94 },
    { 19, 70, 10, 90 },
    { 20, 70, 11, 14761 },
    { 23, 70, 10, 97 },
    { 24, 70, 10, 8597 },
    { 23, 71, 11, 8597 },
    { 22, 71, 10, 15178 },
    { 23, 70, 9, 93 },
};
static const FluidTestBlock FLUID_WORLD_LAVA[] = {
    { 30, 64, 30, 105 },
    { 31, 64, 30, 107 },
    { 30, 64, 31, 113 },
    { 29, 64, 30, 89 },
    { 30, 63, 29, 108 },
    { 30, 65, 30, 1 },
    { 32, 64, 30, 112 },
    { 31, 64, 31, 116 },
    { 32, 64, 31, 1 },
};
static const FluidFlowCase FLUID_FLOW_CASES[] = {
    { 0, 0, 64, 0, 0x3fb72d599ec19691ULL, 0x0000000000000000ULL, 0xbfefde5b6e7038e0ULL, 0x3f800000U, 0x3f800000U, 0, 0x3ff0000000000000ULL, 1, 0x4050400000000000ULL },
    { 0, 1, 64, 0, 0x3fc50b068a464618ULL, 0x0000000000000000ULL, 0x3fef9089fec2380bULL, 0x3f471c72U, 0x3f471c72U, 0, 0x3fe8e38e40000000ULL, 1, 0x405031c720000000ULL },
    { 0, 2, 64, 0, 0x3fe6a09e667f3bcdULL, 0x0000000000000000ULL, 0x3fe6a09e667f3bcdULL, 0x3f2aaaabU, 0x3f2aaaabU, 0, 0x3fe5555560000000ULL, 1, 0x40502aaaa0000000ULL },
    { 0, 3, 64, 0, 0xbfd19507d80f71b5ULL, 0x0000000000000000ULL, 0x3feec4cde1aa58caULL, 0x3f0e38e4U, 0x3f0e38e4U, 0, 0x3fe1c71c80000000ULL, 1, 0x4050238e40000000ULL },
    { 0, 0, 64, 1, 0x3fef0b684b8fed01ULL, 0x0000000000000000ULL, 0x3fcf0b681cfed0a7ULL, 0x3f471c72U, 0x3f471c72U, 0, 0x3fe8e38e40000000ULL, 1, 0x405031c720000000ULL },
    { 0, 0, 64, 2, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ff0000000000000ULL, 0x3f0e38e4U, 0x3f0e38e4U, 0, 0x3fe1c71c80000000ULL, 1, 0x4050238e40000000ULL },
    { 0, 0, 63, -1, 0xbff0000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ee38e39U, 0x3ee38e39U, 0, 0x3fdc71c720000000ULL, 1, 0x404fb8e380000000ULL },
    { 0, 1, 63, -1, 0xbff0000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3f2aaaabU, 0x3f2aaaabU, 0, 0x3fe5555560000000ULL, 1, 0x404fd55560000000ULL },
    { 0, 1, 63, 1, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3eaaaaabU, 0x3eaaaaabU, 0, 0x3fd5555560000000ULL, 1, 0x404faaaaa0000000ULL },
    { 0, 2, 64, 1, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3f2aaaabU, 0x3f2aaaabU, 0, 0x3fe5555560000000ULL, 1, 0x40502aaaa0000000ULL },
    { 0, 3, 64, 1, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ff0000000000000ULL, 0x3de38e39U, 0x3de38e39U, 0, 0x3fbc71c720000000ULL, 1, 0x4050071c80000000ULL },
    { 0, 2, 64, -1, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ff0000000000000ULL, 0x3f638e39U, 0x3f638e39U, 0, 0x3fec71c720000000ULL, 1, 0x405038e380000000ULL },
    { 0, 0, 65, 0, 0x3fe6a09e667f3bccULL, 0x0000000000000000ULL, 0x3fe6a09e667f3bccULL, 0x3f471c72U, 0x3f471c72U, 0, 0x3fe8e38e40000000ULL, 1, 0x405071c720000000ULL },
    { 0, 2, 64, 2, 0x3ff0000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3f638e39U, 0x3f800000U, 0, 0x3fec71c720000000ULL, 1, 0x405038e380000000ULL },
    { 0, 3, 64, 2, 0x3fef9089fdcc86e0ULL, 0x0000000000000000ULL, 0xbfc50b06a14ee21aULL, 0x3e638e39U, 0x3e638e39U, 0, 0x3fcc71c720000000ULL, 1, 0x40500e38e0000000ULL },
    { 0, 3, 64, -1, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ff0000000000000ULL, 0x3f800000U, 0x3f800000U, 0, 0x3ff0000000000000ULL, 1, 0x4050400000000000ULL },
    { 0, 3, 65, -1, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ff0000000000000ULL, 0x3f638e39U, 0x3f638e39U, 0, 0x3fec71c720000000ULL, 1, 0x405078e380000000ULL },
    { 0, 4, 64, 0, 0xbff0000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3f800000U, 0x3f800000U, 0, 0x3ff0000000000000ULL, 1, 0x4050400000000000ULL },
    { 0, 4, 65, 0, 0xbff0000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3f638e39U, 0x3f638e39U, 0, 0x3fec71c720000000ULL, 1, 0x405078e380000000ULL },
    { 0, 0, 64, -1, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 1, 0x0000000000000000ULL, 0, 0x0000000000000000ULL },
    { 0, -1, 64, 0, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 1, 0x0000000000000000ULL, 0, 0x0000000000000000ULL },
    { 0, 1, 64, -1, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 1, 0x0000000000000000ULL, 0, 0x0000000000000000ULL },
    { 1, 10, 70, 10, 0x0000000000000000ULL, 0xbff0000000000000ULL, 0x0000000000000000ULL, 0x3f638e39U, 0x3f638e39U, 0, 0x3fec71c720000000ULL, 1, 0x4051b8e380000000ULL },
    { 1, 10, 70, 12, 0x0000000000000000ULL, 0xbff0000000000000ULL, 0x0000000000000000ULL, 0x3f638e39U, 0x3f638e39U, 0, 0x3fec71c720000000ULL, 1, 0x4051b8e380000000ULL },
    { 1, 14, 70, 10, 0xbfdc9f25a3675a20ULL, 0x0000000000000000ULL, 0xbfec9f25ce5612c0ULL, 0x3f638e39U, 0x3f638e39U, 0, 0x3fec71c720000000ULL, 1, 0x4051b8e380000000ULL },
    { 1, 14, 70, 14, 0xbff0000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3f638e39U, 0x3f638e39U, 0, 0x3fec71c720000000ULL, 1, 0x4051b8e380000000ULL },
    { 1, 17, 70, 10, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3f638e39U, 0x3f638e39U, 0, 0x3fec71c720000000ULL, 1, 0x4051b8e380000000ULL },
    { 1, 20, 70, 10, 0x3fc50b06a8fc6b70ULL, 0xbfef9089fd7aa128ULL, 0x0000000000000000ULL, 0x3f638e39U, 0x3f638e39U, 0, 0x3fec71c720000000ULL, 1, 0x4051b8e380000000ULL },
    { 1, 23, 70, 10, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbff0000000000000ULL, 0x3f638e39U, 0x3f638e39U, 0, 0x3fec71c720000000ULL, 1, 0x4051b8e380000000ULL },
    { 1, 13, 70, 10, 0xbff0000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3f0e38e4U, 0x3f0e38e4U, 0, 0x3fe1c71c80000000ULL, 1, 0x4051a38e40000000ULL },
    { 1, 14, 70, 15, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3f638e39U, 0x3f638e39U, 0, 0x3fec71c720000000ULL, 1, 0x4051b8e380000000ULL },
    { 1, 14, 70, 13, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3f638e39U, 0x3f638e39U, 0, 0x3fec71c720000000ULL, 1, 0x4051b8e380000000ULL },
    { 2, 30, 64, 30, 0x3fc6e5b7bf43dcceULL, 0x0000000000000000ULL, 0xbfef7bdcc0bfbe6dULL, 0x3f638e39U, 0x3f800000U, 0, 0x3fec71c720000000ULL, 1, 0x405038e380000000ULL },
    { 2, 31, 64, 30, 0x3feec4cde1aa58caULL, 0x0000000000000000ULL, 0xbfd19507d80f71b5ULL, 0x3f2aaaabU, 0x3f2aaaabU, 0, 0x3fe5555560000000ULL, 1, 0x40502aaaa0000000ULL },
    { 2, 30, 64, 31, 0x0000000000000000ULL, 0xbff0000000000000ULL, 0x0000000000000000ULL, 0x3f638e39U, 0x3f638e39U, 0, 0x3fec71c720000000ULL, 1, 0x405038e380000000ULL },
    { 2, 29, 64, 30, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3f638e39U, 0x3f638e39U, 0, 0x3fec71c720000000ULL, 1, 0x405038e380000000ULL },
    { 2, 30, 63, 29, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3f0e38e4U, 0x3f0e38e4U, 0, 0x3fe1c71c80000000ULL, 1, 0x404fc71c80000000ULL },
    { 2, 32, 64, 30, 0x3ff0000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3de38e39U, 0x3de38e39U, 0, 0x3fbc71c720000000ULL, 1, 0x4050071c80000000ULL },
    { 2, 31, 64, 31, 0x0000000000000000ULL, 0xbfef9089fd7aa128ULL, 0xbfc50b06a8fc6b70ULL, 0x3f638e39U, 0x3f638e39U, 0, 0x3fec71c720000000ULL, 1, 0x405038e380000000ULL },
};
static const FluidTestBlock FLUID_ENTITY_WORLD_RIVER[] = {
    { 200, 64, 199, 89 },
    { 200, 64, 200, 89 },
    { 200, 64, 201, 89 },
    { 201, 64, 199, 90 },
    { 201, 64, 200, 90 },
    { 201, 64, 201, 90 },
    { 202, 64, 199, 91 },
    { 202, 64, 200, 91 },
    { 202, 64, 201, 91 },
    { 203, 64, 199, 92 },
    { 203, 64, 200, 92 },
    { 203, 64, 201, 92 },
    { 204, 64, 199, 93 },
    { 204, 64, 200, 93 },
    { 204, 64, 201, 93 },
    { 205, 64, 199, 94 },
    { 205, 64, 200, 94 },
    { 205, 64, 201, 94 },
    { 206, 64, 199, 95 },
    { 206, 64, 200, 95 },
    { 206, 64, 201, 95 },
    { 207, 64, 199, 96 },
    { 207, 64, 200, 96 },
    { 207, 64, 201, 96 },
};
static const FluidTestBlock FLUID_ENTITY_WORLD_POOL[] = {
    { 14, 64, 100, 89 },
    { 14, 64, 101, 89 },
    { 14, 64, 102, 89 },
    { 14, 64, 103, 89 },
    { 14, 64, 104, 89 },
    { 14, 65, 100, 89 },
    { 14, 65, 101, 89 },
    { 14, 65, 102, 89 },
    { 14, 65, 103, 89 },
    { 14, 65, 104, 89 },
    { 14, 66, 100, 89 },
    { 14, 66, 101, 89 },
    { 14, 66, 102, 89 },
    { 14, 66, 103, 89 },
    { 14, 66, 104, 89 },
    { 15, 64, 100, 89 },
    { 15, 64, 101, 89 },
    { 15, 64, 102, 89 },
    { 15, 64, 103, 89 },
    { 15, 64, 104, 89 },
    { 15, 65, 100, 89 },
    { 15, 65, 101, 89 },
    { 15, 65, 102, 89 },
    { 15, 65, 103, 89 },
    { 15, 65, 104, 89 },
    { 15, 66, 100, 89 },
    { 15, 66, 101, 89 },
    { 15, 66, 102, 89 },
    { 15, 66, 103, 89 },
    { 15, 66, 104, 89 },
    { 16, 64, 100, 89 },
    { 16, 64, 101, 89 },
    { 16, 64, 102, 89 },
    { 16, 64, 103, 89 },
    { 16, 64, 104, 89 },
    { 16, 65, 100, 89 },
    { 16, 65, 101, 89 },
    { 16, 65, 102, 89 },
    { 16, 65, 103, 89 },
    { 16, 65, 104, 89 },
    { 16, 66, 100, 89 },
    { 16, 66, 101, 89 },
    { 16, 66, 102, 89 },
    { 16, 66, 103, 89 },
    { 16, 66, 104, 89 },
    { 17, 64, 100, 89 },
    { 17, 64, 101, 89 },
    { 17, 64, 102, 89 },
    { 17, 64, 103, 89 },
    { 17, 64, 104, 89 },
    { 17, 65, 100, 89 },
    { 17, 65, 101, 89 },
    { 17, 65, 102, 89 },
    { 17, 65, 103, 89 },
    { 17, 65, 104, 89 },
    { 17, 66, 100, 89 },
    { 17, 66, 101, 89 },
    { 17, 66, 102, 89 },
    { 17, 66, 103, 89 },
    { 17, 66, 104, 89 },
    { 18, 64, 100, 89 },
    { 18, 64, 101, 89 },
    { 18, 64, 102, 89 },
    { 18, 64, 103, 89 },
    { 18, 64, 104, 89 },
    { 18, 65, 100, 89 },
    { 18, 65, 101, 89 },
    { 18, 65, 102, 89 },
    { 18, 65, 103, 89 },
    { 18, 65, 104, 89 },
    { 18, 66, 100, 89 },
    { 18, 66, 101, 89 },
    { 18, 66, 102, 89 },
    { 18, 66, 103, 89 },
    { 18, 66, 104, 89 },
};
static const FluidTestBlock FLUID_ENTITY_WORLD_LAVA_LAKE[] = {
    { 300, 64, 300, 105 },
    { 300, 64, 301, 105 },
    { 300, 64, 302, 105 },
    { 300, 65, 300, 105 },
    { 300, 65, 301, 105 },
    { 300, 65, 302, 105 },
    { 301, 64, 300, 105 },
    { 301, 64, 301, 105 },
    { 301, 64, 302, 105 },
    { 301, 65, 300, 105 },
    { 301, 65, 301, 105 },
    { 301, 65, 302, 105 },
    { 302, 64, 300, 105 },
    { 302, 64, 301, 105 },
    { 302, 64, 302, 105 },
    { 302, 65, 300, 105 },
    { 302, 65, 301, 105 },
    { 302, 65, 302, 105 },
};
static const FluidTestBlock FLUID_ENTITY_WORLD_LAVA_SLOPE[] = {
    { 310, 64, 310, 109 },
    { 311, 64, 310, 110 },
    { 312, 64, 310, 111 },
    { 310, 64, 311, 109 },
    { 311, 64, 311, 110 },
    { 312, 64, 311, 111 },
    { 310, 64, 312, 109 },
    { 311, 64, 312, 110 },
    { 312, 64, 312, 111 },
};
static const FluidTestBlock FLUID_ENTITY_WORLD_MIXED[] = {
    { 400, 64, 400, 89 },
    { 401, 64, 400, 105 },
    { 400, 64, 401, 92 },
    { 401, 64, 401, 107 },
    { 400, 65, 400, 89 },
    { 401, 65, 400, 105 },
    { 400, 65, 401, 92 },
    { 401, 65, 401, 107 },
};
static const FluidTestBlock FLUID_ENTITY_WORLD_CAMERA[] = {
    { 500, 64, 500, 89 },
    { 500, 65, 500, 89 },
    { 500, 66, 500, 1 },
    { 504, 64, 500, 89 },
    { 504, 65, 500, 89 },
};
static const FluidTestBlock FLUID_ENTITY_WORLD_FALLING[] = {
    { 520, 64, 520, 97 },
    { 520, 65, 520, 97 },
    { 520, 66, 520, 97 },
    { 520, 67, 520, 97 },
    { 521, 64, 520, 1 },
    { 519, 66, 520, 89 },
};
static const FluidTestBlock FLUID_ENTITY_WORLD_EDGE[] = {
    { 540, 64, 540, 96 },
    { 559, 64, 560, 95 },
    { 560, 64, 560, 96 },
};
static const FluidTestBlock FLUID_ENTITY_WORLD_DRY[] = {
    { 700, 63, 700, 1 },
};
static const FluidEntityCase FLUID_ENTITY_CASES[] = {
    { "RIVER#0", FLUID_ENTITY_WORLD_RIVER, sizeof(FLUID_ENTITY_WORLD_RIVER) / sizeof(FLUID_ENTITY_WORLD_RIVER[0]),
      0x406969999999999aULL, 0x4050000000000000ULL, 0x4069100000000000ULL, 0x0000000000000000ULL, 0xbfb41205c28f5c29ULL, 0x0000000000000000ULL, 0x41f00000U, 2, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x3f7ae148U, 1,
      1, 1, 0, 0, 0, 0, 1, 0x3fe1c71c80000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3f8cac083126e979ULL, 0xbfb41205c28f5c29ULL, 0x0000000000000000ULL, 0x3f6b87575ef22ce0ULL, 0xbfb156191a8ac5c3ULL, 0x3f8bcf957e1beb83ULL },
    { "RIVER#1", FLUID_ENTITY_WORLD_RIVER, sizeof(FLUID_ENTITY_WORLD_RIVER) / sizeof(FLUID_ENTITY_WORLD_RIVER[0]),
      0x40693ccccccccccdULL, 0x4050100000000000ULL, 0x4068eccccccccccdULL, 0x3f53a92a30553261ULL, 0xbfa999999999999aULL, 0xbf613404ea4a8c15ULL, 0xc2f10000U, 0, 0x0000000000000000ULL, 0x3e99999aU, 0x00000000U, 0xbf333333U, 1,
      1, 1, 0, 0, 0, 0, 1, 0x3fe0e38e40000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3f8f212d77318fc5ULL, 0xbfa999999999999aULL, 0xbf613404ea4a8c15ULL, 0x3f13459ec3de187dULL, 0xbfa70a3d75c28f5cULL, 0xbf2146901d77c7c6ULL },
    { "RIVER#2", FLUID_ENTITY_WORLD_RIVER, sizeof(FLUID_ENTITY_WORLD_RIVER) / sizeof(FLUID_ENTITY_WORLD_RIVER[0]),
      0x4069a00000000000ULL, 0x4050000000000000ULL, 0x4069000000000000ULL, 0x3fc999999999999aULL, 0x0000000000000000ULL, 0x3fb999999999999aULL, 0x00000000U, 1, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x3f7ae148U, 1,
      1, 1, 0, 0, 0, 0, 1, 0x3fdc71c720000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3fcb645a1cac0832ULL, 0x0000000000000000ULL, 0x3fb999999999999aULL, 0x3fc8a71ddba5e355ULL, 0x0000000000000000ULL, 0x3fbb8e4b7b46887aULL },
    { "RIVER#3", FLUID_ENTITY_WORLD_RIVER, sizeof(FLUID_ENTITY_WORLD_RIVER) / sizeof(FLUID_ENTITY_WORLD_RIVER[0]),
      0x406969999999999aULL, 0x4050000000000000ULL, 0x4069100000000000ULL, 0x0000000000000000ULL, 0xbfb41205c28f5c29ULL, 0x0000000000000000ULL, 0x41f00000U, 4, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x3f7ae148U, 0,
      1, 1, 0, 0, 0, 0, 0, 0x3fe1c71c80000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfb41205c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfb41205c28f5c29ULL, 0x0000000000000000ULL },
    { "RIVER#4", FLUID_ENTITY_WORLD_RIVER, sizeof(FLUID_ENTITY_WORLD_RIVER) / sizeof(FLUID_ENTITY_WORLD_RIVER[0]),
      0x4069b00000000000ULL, 0x4050000000000000ULL, 0x4069100000000000ULL, 0x3fb999999999999aULL, 0xbfb47ae147ae147bULL, 0x3fa999999999999aULL, 0x00000000U, 0, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x3f7ae148U, 1,
      1, 1, 0, 0, 0, 0, 1, 0x3fd5555560000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3fbacb6f46e978d5ULL, 0xbfb47ae147ae147bULL, 0x3fa999999999999aULL, 0x3fb56f8c3e16aa1fULL, 0xbfb1a9fbeb851eb9ULL, 0x3fac8216ccd20af9ULL },
    { "POOL#5", FLUID_ENTITY_WORLD_POOL, sizeof(FLUID_ENTITY_WORLD_POOL) / sizeof(FLUID_ENTITY_WORLD_POOL[0]),
      0x4030000000000000ULL, 0x40500ccccccccccdULL, 0x4059a00000000000ULL, 0x3f947ae147ae147bULL, 0xbf847ae147ae147bULL, 0x3f9eb851eb851eb8ULL, 0xc2340000U, 1, 0x0000000000000000ULL, 0x3f7ae148U, 0x00000000U, 0x3f7ae148U, 1,
      1, 1, 0, 1, 0, 1, 1, 0x3ffcccccccccccc0ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3f947ae147ae147bULL, 0xbf847ae147ae147bULL, 0x3f9eb851eb851eb8ULL, 0x3fa26e7a8d88e2f8ULL, 0xbf80624dd70a3d71ULL, 0x3f9ba5a964b6bbc7ULL },
    { "POOL#6", FLUID_ENTITY_WORLD_POOL, sizeof(FLUID_ENTITY_WORLD_POOL) / sizeof(FLUID_ENTITY_WORLD_POOL[0]),
      0x402e99999999999aULL, 0x40502ccccccccccdULL, 0x4059466666666666ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x42b40000U, 10, 0x3ff0000000000000ULL, 0x3f000000U, 0x00000000U, 0xbf7ae148U, 1,
      1, 1, 0, 1, 0, 1, 1, 0x400182d82e666660ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3fb5e4304cdf46b7ULL, 0xbf747ae147ae147bULL, 0x3fa6568f4c5f1423ULL },
    { "POOL#7", FLUID_ENTITY_WORLD_POOL, sizeof(FLUID_ENTITY_WORLD_POOL) / sizeof(FLUID_ENTITY_WORLD_POOL[0]),
      0x4031b33333333333ULL, 0x4050466666666666ULL, 0x4059f9999999999aULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x43330000U, 0, 0x3fe0000000000000ULL, 0x00000000U, 0x00000000U, 0x3f7ae148U, 1,
      1, 1, 0, 1, 0, 1, 1, 0x3ffc9f49f6666680ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbf4098e8d1cca2edULL, 0xbf747ae147ae147bULL, 0xbf9d8f247907858dULL },
    { "POOL#8", FLUID_ENTITY_WORLD_POOL, sizeof(FLUID_ENTITY_WORLD_POOL) / sizeof(FLUID_ENTITY_WORLD_POOL[0]),
      0x4030800000000000ULL, 0x4050000000000000ULL, 0x4059a00000000000ULL, 0x0000000000000000ULL, 0xbf60624dd2f1a9fcULL, 0x0000000000000000ULL, 0x41400000U, 16, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x00000000U, 1,
      1, 1, 0, 1, 0, 1, 1, 0x4000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbf60624dd2f1a9fcULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbf689374bc6a7efaULL, 0x0000000000000000ULL },
    { "POOL#9", FLUID_ENTITY_WORLD_POOL, sizeof(FLUID_ENTITY_WORLD_POOL) / sizeof(FLUID_ENTITY_WORLD_POOL[0]),
      0x4030800000000000ULL, 0x4050000000000000ULL, 0x4059a00000000000ULL, 0x0000000000000000ULL, 0xbf741205bc01a36eULL, 0x0000000000000000ULL, 0x41400000U, 0, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x00000000U, 1,
      1, 1, 0, 1, 0, 1, 1, 0x4000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbf741205bc01a36eULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbf8244a6243fe5c9ULL, 0x0000000000000000ULL },
    { "POOL#10", FLUID_ENTITY_WORLD_POOL, sizeof(FLUID_ENTITY_WORLD_POOL) / sizeof(FLUID_ENTITY_WORLD_POOL[0]),
      0x4030800000000000ULL, 0x4050a00000000000ULL, 0x4059a00000000000ULL, 0x3f847ae147ae147bULL, 0x3fb999999999999aULL, 0x0000000000000000ULL, 0x43960000U, 3, 0x3fd0000000000000ULL, 0x3f7ae148U, 0x00000000U, 0x00000000U, 1,
      1, 1, 0, 0, 0, 0, 1, 0x3fd8e38e40000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3f847ae147ae147bULL, 0x3fb999999999999aULL, 0x0000000000000000ULL, 0x3f989892acc2e9abULL, 0x3fb47ae14ccccccdULL, 0xbf9c35ed9037d8d4ULL },
    { "LAVA_LAKE#11", FLUID_ENTITY_WORLD_LAVA_LAKE, sizeof(FLUID_ENTITY_WORLD_LAVA_LAKE) / sizeof(FLUID_ENTITY_WORLD_LAVA_LAKE[0]),
      0x4072d80000000000ULL, 0x4050066666666666ULL, 0x4072d80000000000ULL, 0x3fb999999999999aULL, 0xbfc999999999999aULL, 0x0000000000000000ULL, 0x41200000U, 0, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x3f7ae148U, 1,
      1, 0, 1, 0, 1, 0, 1, 0x0000000000000000ULL, 0x3ffc9f49f6666680ULL, 0x4014000000000000ULL, 0x3fb999999999999aULL, 0xbfc999999999999aULL, 0x0000000000000000ULL, 0x3fa8ba9a125f2faaULL, 0xbfbeb851eb851eb9ULL, 0x3f83c400a003c813ULL },
    { "LAVA_LAKE#12", FLUID_ENTITY_WORLD_LAVA_LAKE, sizeof(FLUID_ENTITY_WORLD_LAVA_LAKE) / sizeof(FLUID_ENTITY_WORLD_LAVA_LAKE[0]),
      0x4072d80000000000ULL, 0x4050066666666666ULL, 0x4072d80000000000ULL, 0x3fb999999999999aULL, 0xbfc999999999999aULL, 0x0000000000000000ULL, 0x41200000U, 32, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x3f7ae148U, 0,
      1, 0, 0, 0, 1, 0, 0, 0x0000000000000000ULL, 0x3ffc9f49f6666680ULL, 0x4014000000000000ULL, 0x3fb999999999999aULL, 0xbfc999999999999aULL, 0x0000000000000000ULL, 0x3fb999999999999aULL, 0xbfc999999999999aULL, 0x0000000000000000ULL },
    { "LAVA_LAKE#13", FLUID_ENTITY_WORLD_LAVA_LAKE, sizeof(FLUID_ENTITY_WORLD_LAVA_LAKE) / sizeof(FLUID_ENTITY_WORLD_LAVA_LAKE[0]),
      0x4072c33333333333ULL, 0x4050600000000000ULL, 0x4072ee6666666666ULL, 0x0000000000000000ULL, 0x3fa999999999999aULL, 0xbf847ae147ae147bULL, 0xc1200000U, 16, 0x0000000000000000ULL, 0xbf7ae148U, 0x00000000U, 0x00000000U, 1,
      1, 0, 1, 0, 0, 0, 1, 0x0000000000000000ULL, 0x3fd8e38e40000000ULL, 0x4014000000000000ULL, 0x0000000000000000ULL, 0x3fa999999999999aULL, 0xbf847ae147ae147bULL, 0xbf83c3eaac4d8382ULL, 0x3f8eb85200000002ULL, 0xbf6b05ca1bb589faULL },
    { "LAVA_SLOPE#14", FLUID_ENTITY_WORLD_LAVA_SLOPE, sizeof(FLUID_ENTITY_WORLD_LAVA_SLOPE) / sizeof(FLUID_ENTITY_WORLD_LAVA_SLOPE[0]),
      0x4073780000000000ULL, 0x4050000000000000ULL, 0x4073780000000000ULL, 0x0000000000000000ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x00000000U, 0, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x3f7ae148U, 1,
      1, 0, 1, 0, 0, 0, 1, 0x0000000000000000ULL, 0x3fd5555560000000ULL, 0x4014000000000000ULL, 0x3f726e978d4fdf3cULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3f6bfd44f3078264ULL, 0xbfb1eb851eb851ecULL, 0x3f841205bb089a00ULL },
    { "LAVA_SLOPE#15", FLUID_ENTITY_WORLD_LAVA_SLOPE, sizeof(FLUID_ENTITY_WORLD_LAVA_SLOPE) / sizeof(FLUID_ENTITY_WORLD_LAVA_SLOPE[0]),
      0x4073700000000000ULL, 0x4050000000000000ULL, 0x4073700000000000ULL, 0x3f847ae147ae147bULL, 0xbfb41205c28f5c29ULL, 0x0000000000000000ULL, 0x42340000U, 1, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x3f7ae148U, 1,
      1, 0, 1, 0, 0, 0, 1, 0x0000000000000000ULL, 0x3fdc71c720000000ULL, 0x4014000000000000ULL, 0x3f894237fa89e60fULL, 0xbfb41205c28f5c29ULL, 0x0000000000000000ULL, 0x3f3a74be886d4884ULL, 0xbfae4f7666666666ULL, 0x3f7c6242c4dee31bULL },
    { "LAVA_SLOPE#16", FLUID_ENTITY_WORLD_LAVA_SLOPE, sizeof(FLUID_ENTITY_WORLD_LAVA_SLOPE) / sizeof(FLUID_ENTITY_WORLD_LAVA_SLOPE[0]),
      0x407369999999999aULL, 0x4050066666666666ULL, 0x4073833333333333ULL, 0x3f50624dd2f1a9fcULL, 0xbf50624dd2f1a9fcULL, 0x3f60624dd2f1a9fcULL, 0x42a00000U, 0, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x00000000U, 1,
      1, 0, 1, 0, 0, 0, 1, 0x0000000000000000ULL, 0x3fd60b60b9999a00ULL, 0x4014000000000000ULL, 0x3f76872b020c49bbULL, 0xbf50624dd2f1a9fcULL, 0x3f60624dd2f1a9fcULL, 0x3f69d45bedfe75d9ULL, 0xbf9a6b50b126e979ULL, 0x3f50624dd2f1a9fcULL },
    { "MIXED#17", FLUID_ENTITY_WORLD_MIXED, sizeof(FLUID_ENTITY_WORLD_MIXED) / sizeof(FLUID_ENTITY_WORLD_MIXED[0]),
      0x4079100000000000ULL, 0x4050000000000000ULL, 0x4079080000000000ULL, 0x0000000000000000ULL, 0xbfb41205c28f5c29ULL, 0x0000000000000000ULL, 0x00000000U, 0, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x3f7ae148U, 1,
      1, 1, 1, 0, 1, 0, 1, 0x3ffe38e390000000ULL, 0x3ffe38e390000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfb41205c28f5c29ULL, 0x3f90b9af72015d87ULL, 0x0000000000000000ULL, 0xbfb156191a8ac5c3ULL, 0x3f9d6fc42b63ea43ULL },
    { "MIXED#18", FLUID_ENTITY_WORLD_MIXED, sizeof(FLUID_ENTITY_WORLD_MIXED) / sizeof(FLUID_ENTITY_WORLD_MIXED[0]),
      0x40790e6666666666ULL, 0x4050200000000000ULL, 0x4079100000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x43480000U, 0, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x00000000U, 1,
      1, 1, 1, 0, 0, 0, 1, 0x3ff638e390000000ULL, 0x3ff638e390000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3f90b9af72015d87ULL, 0x0000000000000000ULL, 0xbf747ae147ae147bULL, 0x3f8ac2b256b2dbd2ULL },
    { "CAMERA#19", FLUID_ENTITY_WORLD_CAMERA, sizeof(FLUID_ENTITY_WORLD_CAMERA) / sizeof(FLUID_ENTITY_WORLD_CAMERA[0]),
      0x407f480000000000ULL, 0x40501851eb800000ULL, 0x407f480000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x00000000U, 0, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x00000000U, 1,
      1, 1, 0, 1, 0, 1, 1, 0x3ff82468b0000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbf747ae147ae147bULL, 0x0000000000000000ULL },
    { "CAMERA#20", FLUID_ENTITY_WORLD_CAMERA, sizeof(FLUID_ENTITY_WORLD_CAMERA) / sizeof(FLUID_ENTITY_WORLD_CAMERA[0]),
      0x407f480000000000ULL, 0x4050133333333333ULL, 0x407f480000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x00000000U, 0, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x00000000U, 1,
      1, 1, 0, 1, 0, 1, 1, 0x3ff96c16c3333340ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbf747ae147ae147bULL, 0x0000000000000000ULL },
    { "CAMERA#21", FLUID_ENTITY_WORLD_CAMERA, sizeof(FLUID_ENTITY_WORLD_CAMERA) / sizeof(FLUID_ENTITY_WORLD_CAMERA[0]),
      0x407f880000000000ULL, 0x4050133333333333ULL, 0x407f480000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x00000000U, 0, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x00000000U, 1,
      1, 1, 0, 0, 0, 0, 1, 0x3ff96c16c3333340ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbf747ae147ae147bULL, 0x0000000000000000ULL },
    { "CAMERA#22", FLUID_ENTITY_WORLD_CAMERA, sizeof(FLUID_ENTITY_WORLD_CAMERA) / sizeof(FLUID_ENTITY_WORLD_CAMERA[0]),
      0x407f880000000000ULL, 0x40500ccccccccccdULL, 0x407f480000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x00000000U, 1, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x00000000U, 1,
      1, 1, 0, 1, 0, 1, 1, 0x3ffb05b05cccccc0ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL },
    { "FALLING#23", FLUID_ENTITY_WORLD_FALLING, sizeof(FLUID_ENTITY_WORLD_FALLING) / sizeof(FLUID_ENTITY_WORLD_FALLING[0]),
      0x4080440000000000ULL, 0x4050200000000000ULL, 0x4080440000000000ULL, 0x0000000000000000ULL, 0xbfd3333333333333ULL, 0x0000000000000000ULL, 0x00000000U, 0, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x00000000U, 1,
      1, 1, 0, 1, 0, 1, 1, 0x4004000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd37fa89e60f04cULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfcfd67e75d867c3ULL, 0x0000000000000000ULL },
    { "FALLING#24", FLUID_ENTITY_WORLD_FALLING, sizeof(FLUID_ENTITY_WORLD_FALLING) / sizeof(FLUID_ENTITY_WORLD_FALLING[0]),
      0x408040cccccccccdULL, 0x4050400000000000ULL, 0x4080473333333333ULL, 0x3f50624dd2f1a9fcULL, 0xbf947ae147ae147bULL, 0x0000000000000000ULL, 0x00000000U, 0, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x00000000U, 1,
      1, 1, 0, 1, 0, 1, 1, 0x4000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3f50624dd2f1a9fcULL, 0xbf947ae147ae147bULL, 0x0000000000000000ULL, 0x3f4a36e2f1a9fbe8ULL, 0xbf95810628f5c290ULL, 0x0000000000000000ULL },
    { "EDGE#25", FLUID_ENTITY_WORLD_EDGE, sizeof(FLUID_ENTITY_WORLD_EDGE) / sizeof(FLUID_ENTITY_WORLD_EDGE[0]),
      0x4080e40000000000ULL, 0x4050070c0f7a2d0eULL, 0x4080e40000000000ULL, 0x0000000000000000ULL, 0xbf847ae147ae147bULL, 0x0000000000000000ULL, 0x00000000U, 0, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x00000000U, 1,
      1, 1, 0, 0, 0, 0, 1, 0x3f50624dd2f20000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbf847ae147ae147bULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbf8a9fbe7ae147aeULL, 0x0000000000000000ULL },
    { "EDGE#26", FLUID_ENTITY_WORLD_EDGE, sizeof(FLUID_ENTITY_WORLD_EDGE) / sizeof(FLUID_ENTITY_WORLD_EDGE[0]),
      0x4081840000000000ULL, 0x405006e8a23a3d1dULL, 0x4081840000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x00000000U, 0, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x00000000U, 1,
      1, 1, 0, 0, 0, 0, 1, 0x3f69e7c6e1718000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3f726e978d4fdf3cULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3f6d7dbf4fdf3b65ULL, 0xbf747ae147ae147bULL, 0x0000000000000000ULL },
    { "DRY#27", FLUID_ENTITY_WORLD_DRY, sizeof(FLUID_ENTITY_WORLD_DRY) / sizeof(FLUID_ENTITY_WORLD_DRY[0]),
      0x4085e40000000000ULL, 0x4050000000000000ULL, 0x4085e40000000000ULL, 0x0000000000000000ULL, 0xbfb41205c28f5c29ULL, 0x0000000000000000ULL, 0x00000000U, 2, 0x0000000000000000ULL, 0x00000000U, 0x00000000U, 0x3f7ae148U, 0,
      0, 0, 0, 0, 0, 0, 0, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x4014000000000000ULL, 0x0000000000000000ULL, 0xbfb41205c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfb41205c28f5c29ULL, 0x0000000000000000ULL },
};
static const FluidTestBlock FLUID_BUBBLE_WORLD[] = {
    { 600, 64, 600, 18652 },
    { 600, 64, 602, 18651 },
    { 600, 65, 602, 89 },
    { 602, 64, 600, 18652 },
    { 602, 65, 600, 1 },
    { 602, 64, 602, 18651 },
    { 604, 64, 600, 18652 },
    { 604, 65, 600, 4926 },
    { 604, 64, 602, 18651 },
    { 604, 65, 602, 18419 },
    { 606, 64, 600, 1 },
};
static const FluidBubbleCase FLUID_BUBBLE_CASES[] = {
    { 600, 64, 600, 18652, 0, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfb999999999999aULL, 0x3f947ae147ae147bULL, 0x4010000000000000ULL },
    { 600, 64, 600, 18652, 1, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x4010000000000000ULL },
    { 600, 64, 600, 18652, 2, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x4010000000000000ULL },
    { 600, 64, 600, 18652, 0, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ffccccccccccccdULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 600, 64, 600, 18652, 1, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 600, 64, 600, 18652, 2, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 600, 64, 600, 18652, 0, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfe8f5c28f5c28f6ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 600, 64, 600, 18652, 1, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 600, 64, 600, 18652, 2, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 600, 64, 600, 18652, 0, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe8f5c28f5c28f6ULL, 0xbfb999999999999aULL, 0x4010000000000000ULL },
    { 600, 64, 600, 18652, 1, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x4010000000000000ULL },
    { 600, 64, 600, 18652, 2, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x4010000000000000ULL },
    { 600, 64, 600, 18652, 0, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfc851eb851eb851ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 600, 64, 600, 18652, 1, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 600, 64, 600, 18652, 2, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 600, 64, 602, 18651, 0, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfcd70a3d70a3d71ULL, 0x3f947ae147ae147bULL, 0x0000000000000000ULL },
    { 600, 64, 602, 18651, 1, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x4010000000000000ULL },
    { 600, 64, 602, 18651, 2, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x4010000000000000ULL },
    { 600, 64, 602, 18651, 0, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ffb851eb851eb85ULL, 0x0000000000000000ULL, 0x0000000000000000ULL },
    { 600, 64, 602, 18651, 1, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 600, 64, 602, 18651, 2, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 600, 64, 602, 18651, 0, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd3333333333333ULL, 0x0000000000000000ULL, 0x0000000000000000ULL },
    { 600, 64, 602, 18651, 1, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 600, 64, 602, 18651, 2, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 600, 64, 602, 18651, 0, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe4cccccccccccdULL, 0xbfb999999999999aULL, 0x0000000000000000ULL },
    { 600, 64, 602, 18651, 1, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x4010000000000000ULL },
    { 600, 64, 602, 18651, 2, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x4010000000000000ULL },
    { 600, 64, 602, 18651, 0, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd3333333333333ULL, 0x0000000000000000ULL, 0x0000000000000000ULL },
    { 600, 64, 602, 18651, 1, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 600, 64, 602, 18651, 2, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 602, 64, 600, 18652, 0, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfc1eb851eb851ecULL, 0x3f947ae147ae147bULL, 0x0000000000000000ULL },
    { 602, 64, 600, 18652, 1, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x4010000000000000ULL },
    { 602, 64, 600, 18652, 2, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x4010000000000000ULL },
    { 602, 64, 600, 18652, 0, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3fe6666666666666ULL, 0x0000000000000000ULL, 0x0000000000000000ULL },
    { 602, 64, 600, 18652, 1, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 602, 64, 600, 18652, 2, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 602, 64, 600, 18652, 0, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfea3d70a3d70a3eULL, 0x0000000000000000ULL, 0x0000000000000000ULL },
    { 602, 64, 600, 18652, 1, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 602, 64, 600, 18652, 2, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 602, 64, 600, 18652, 0, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe6666666666666ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL },
    { 602, 64, 600, 18652, 1, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x4010000000000000ULL },
    { 602, 64, 600, 18652, 2, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x4010000000000000ULL },
    { 602, 64, 600, 18652, 0, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfcd70a3d70a3d70ULL, 0x0000000000000000ULL, 0x0000000000000000ULL },
    { 602, 64, 600, 18652, 1, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 602, 64, 600, 18652, 2, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 602, 64, 602, 18651, 0, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfcd70a3d70a3d71ULL, 0x3f947ae147ae147bULL, 0x4010000000000000ULL },
    { 602, 64, 602, 18651, 1, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x4010000000000000ULL },
    { 602, 64, 602, 18651, 2, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x4010000000000000ULL },
    { 602, 64, 602, 18651, 0, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ffb851eb851eb85ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 602, 64, 602, 18651, 1, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 602, 64, 602, 18651, 2, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 602, 64, 602, 18651, 0, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfeccccccccccccdULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 602, 64, 602, 18651, 1, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 602, 64, 602, 18651, 2, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 602, 64, 602, 18651, 0, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe4cccccccccccdULL, 0xbfb999999999999aULL, 0x4010000000000000ULL },
    { 602, 64, 602, 18651, 1, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x4010000000000000ULL },
    { 602, 64, 602, 18651, 2, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x4010000000000000ULL },
    { 602, 64, 602, 18651, 0, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd47ae147ae147aULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 602, 64, 602, 18651, 1, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 602, 64, 602, 18651, 2, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 604, 64, 600, 18652, 0, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfb999999999999aULL, 0x3f947ae147ae147bULL, 0x4010000000000000ULL },
    { 604, 64, 600, 18652, 1, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x4010000000000000ULL },
    { 604, 64, 600, 18652, 2, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x4010000000000000ULL },
    { 604, 64, 600, 18652, 0, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ffccccccccccccdULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 604, 64, 600, 18652, 1, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 604, 64, 600, 18652, 2, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 604, 64, 600, 18652, 0, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfe8f5c28f5c28f6ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 604, 64, 600, 18652, 1, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 604, 64, 600, 18652, 2, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 604, 64, 600, 18652, 0, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe8f5c28f5c28f6ULL, 0xbfb999999999999aULL, 0x4010000000000000ULL },
    { 604, 64, 600, 18652, 1, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x4010000000000000ULL },
    { 604, 64, 600, 18652, 2, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x4010000000000000ULL },
    { 604, 64, 600, 18652, 0, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfc851eb851eb851ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 604, 64, 600, 18652, 1, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 604, 64, 600, 18652, 2, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 604, 64, 602, 18651, 0, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfcd70a3d70a3d71ULL, 0x3f947ae147ae147bULL, 0x0000000000000000ULL },
    { 604, 64, 602, 18651, 1, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x4010000000000000ULL },
    { 604, 64, 602, 18651, 2, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x4010000000000000ULL },
    { 604, 64, 602, 18651, 0, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ffb851eb851eb85ULL, 0x0000000000000000ULL, 0x0000000000000000ULL },
    { 604, 64, 602, 18651, 1, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 604, 64, 602, 18651, 2, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 604, 64, 602, 18651, 0, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd3333333333333ULL, 0x0000000000000000ULL, 0x0000000000000000ULL },
    { 604, 64, 602, 18651, 1, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 604, 64, 602, 18651, 2, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 604, 64, 602, 18651, 0, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe4cccccccccccdULL, 0xbfb999999999999aULL, 0x0000000000000000ULL },
    { 604, 64, 602, 18651, 1, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x4010000000000000ULL },
    { 604, 64, 602, 18651, 2, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x4010000000000000ULL },
    { 604, 64, 602, 18651, 0, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd3333333333333ULL, 0x0000000000000000ULL, 0x0000000000000000ULL },
    { 604, 64, 602, 18651, 1, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 604, 64, 602, 18651, 2, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 606, 64, 600, 1, 0, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x4010000000000000ULL },
    { 606, 64, 600, 1, 1, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x4010000000000000ULL },
    { 606, 64, 600, 1, 2, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x3f847ae147ae147bULL, 0xbfc999999999999aULL, 0x3f947ae147ae147bULL, 0x4010000000000000ULL },
    { 606, 64, 600, 1, 0, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 606, 64, 600, 1, 1, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 606, 64, 600, 1, 2, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0x3ffc000000000000ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 606, 64, 600, 1, 0, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 606, 64, 600, 1, 1, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 606, 64, 600, 1, 2, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfec28f5c28f5c29ULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 606, 64, 600, 1, 0, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x4010000000000000ULL },
    { 606, 64, 600, 1, 1, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x4010000000000000ULL },
    { 606, 64, 600, 1, 2, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x0000000000000000ULL, 0x3fe5c28f5c28f5c3ULL, 0xbfb999999999999aULL, 0x4010000000000000ULL },
    { 606, 64, 600, 1, 0, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 606, 64, 600, 1, 1, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
    { 606, 64, 600, 1, 2, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x0000000000000000ULL, 0xbfd28f5c28f5c28fULL, 0x0000000000000000ULL, 0x4010000000000000ULL },
};
static const FluidAdjustCase FLUID_ADJUST_CASES[] = {
    { 0x3fb47ae147ae147bULL, 0, 0, 0xbf689374bc6a7efaULL, 0xbf80624dd2f1a9fcULL },
    { 0x3fb47ae147ae147bULL, 1, 0, 0xbf689374bc6a7efaULL, 0xbf80624dd2f1a9fcULL },
    { 0x3fb47ae147ae147bULL, 0, 1, 0xbf689374bc6a7efaULL, 0xbf689374bc6a7efaULL },
    { 0x3fb47ae147ae147bULL, 1, 1, 0xbf689374bc6a7efaULL, 0xbf689374bc6a7efaULL },
    { 0x3fb47ae147ae147bULL, 0, 0, 0x3f747ae147ae147bULL, 0x0000000000000000ULL },
    { 0x3fb47ae147ae147bULL, 1, 0, 0x3f747ae147ae147bULL, 0x0000000000000000ULL },
    { 0x3fb47ae147ae147bULL, 0, 1, 0x3f747ae147ae147bULL, 0x3f747ae147ae147bULL },
    { 0x3fb47ae147ae147bULL, 1, 1, 0x3f747ae147ae147bULL, 0x3f747ae147ae147bULL },
    { 0x3fb47ae147ae147bULL, 0, 0, 0x3f747ae14e8d4c71ULL, 0x3ddb7cdfd8000000ULL },
    { 0x3fb47ae147ae147bULL, 1, 0, 0x3f747ae14e8d4c71ULL, 0x3ddb7cdfd8000000ULL },
    { 0x3fb47ae147ae147bULL, 0, 1, 0x3f747ae14e8d4c71ULL, 0x3f747ae14e8d4c71ULL },
    { 0x3fb47ae147ae147bULL, 1, 1, 0x3f747ae14e8d4c71ULL, 0x3f747ae14e8d4c71ULL },
    { 0x3fb47ae147ae147bULL, 0, 0, 0x3f7cac083126e979ULL, 0x3f60624dd2f1a9fcULL },
    { 0x3fb47ae147ae147bULL, 1, 0, 0x3f7cac083126e979ULL, 0x3f60624dd2f1a9fcULL },
    { 0x3fb47ae147ae147bULL, 0, 1, 0x3f7cac083126e979ULL, 0x3f7cac083126e979ULL },
    { 0x3fb47ae147ae147bULL, 1, 1, 0x3f7cac083126e979ULL, 0x3f7cac083126e979ULL },
    { 0x3fb47ae147ae147bULL, 0, 0, 0x3f741205bc01a36eULL, 0xbf1a36e2eb1c4340ULL },
    { 0x3fb47ae147ae147bULL, 1, 0, 0x3f741205bc01a36eULL, 0xbf1a36e2eb1c4340ULL },
    { 0x3fb47ae147ae147bULL, 0, 1, 0x3f741205bc01a36eULL, 0x3f741205bc01a36eULL },
    { 0x3fb47ae147ae147bULL, 1, 1, 0x3f741205bc01a36eULL, 0x3f741205bc01a36eULL },
    { 0x3fb47ae147ae147bULL, 0, 0, 0xbfb999999999999aULL, 0xbfbae147ae147ae2ULL },
    { 0x3fb47ae147ae147bULL, 1, 0, 0xbfb999999999999aULL, 0xbfbae147ae147ae2ULL },
    { 0x3fb47ae147ae147bULL, 0, 1, 0xbfb999999999999aULL, 0xbfb999999999999aULL },
    { 0x3fb47ae147ae147bULL, 1, 1, 0xbfb999999999999aULL, 0xbfb999999999999aULL },
    { 0x3fb47ae147ae147bULL, 0, 0, 0x0000000000000000ULL, 0xbf747ae147ae147bULL },
    { 0x3fb47ae147ae147bULL, 1, 0, 0x0000000000000000ULL, 0xbf747ae147ae147bULL },
    { 0x3fb47ae147ae147bULL, 0, 1, 0x0000000000000000ULL, 0x0000000000000000ULL },
    { 0x3fb47ae147ae147bULL, 1, 1, 0x0000000000000000ULL, 0x0000000000000000ULL },
    { 0x3fb47ae147ae147bULL, 0, 0, 0x3f60624dd2f1a9fcULL, 0xbf689374bc6a7efaULL },
    { 0x3fb47ae147ae147bULL, 1, 0, 0x3f60624dd2f1a9fcULL, 0xbf689374bc6a7efaULL },
    { 0x3fb47ae147ae147bULL, 0, 1, 0x3f60624dd2f1a9fcULL, 0x3f60624dd2f1a9fcULL },
    { 0x3fb47ae147ae147bULL, 1, 1, 0x3f60624dd2f1a9fcULL, 0x3f60624dd2f1a9fcULL },
    { 0x3fb47ae147ae147bULL, 0, 0, 0x3f7d7dbf487fcb92ULL, 0x3f6205bc01a36e2eULL },
    { 0x3fb47ae147ae147bULL, 1, 0, 0x3f7d7dbf487fcb92ULL, 0x3f6205bc01a36e2eULL },
    { 0x3fb47ae147ae147bULL, 0, 1, 0x3f7d7dbf487fcb92ULL, 0x3f7d7dbf487fcb92ULL },
    { 0x3fb47ae147ae147bULL, 1, 1, 0x3f7d7dbf487fcb92ULL, 0x3f7d7dbf487fcb92ULL },
    { 0x3fb47ae147ae147bULL, 0, 0, 0x3f76872b020c49baULL, 0x3f40624dd2f1a9f8ULL },
    { 0x3fb47ae147ae147bULL, 1, 0, 0x3f76872b020c49baULL, 0x3f40624dd2f1a9f8ULL },
    { 0x3fb47ae147ae147bULL, 0, 1, 0x3f76872b020c49baULL, 0x3f76872b020c49baULL },
    { 0x3fb47ae147ae147bULL, 1, 1, 0x3f76872b020c49baULL, 0x3f76872b020c49baULL },
    { 0x3fb47ae147ae147bULL, 0, 0, 0x3f80624dd2f1a9fcULL, 0x3f689374bc6a7efaULL },
    { 0x3fb47ae147ae147bULL, 1, 0, 0x3f80624dd2f1a9fcULL, 0x3f689374bc6a7efaULL },
    { 0x3fb47ae147ae147bULL, 0, 1, 0x3f80624dd2f1a9fcULL, 0x3f80624dd2f1a9fcULL },
    { 0x3fb47ae147ae147bULL, 1, 1, 0x3f80624dd2f1a9fcULL, 0x3f80624dd2f1a9fcULL },
    { 0x3fb47ae147ae147bULL, 0, 0, 0x3f689374ca28eee7ULL, 0xbf60624dc5333a0fULL },
    { 0x3fb47ae147ae147bULL, 1, 0, 0x3f689374ca28eee7ULL, 0xbf60624dc5333a0fULL },
    { 0x3fb47ae147ae147bULL, 0, 1, 0x3f689374ca28eee7ULL, 0x3f689374ca28eee7ULL },
    { 0x3fb47ae147ae147bULL, 1, 1, 0x3f689374ca28eee7ULL, 0x3f689374ca28eee7ULL },
    { 0x3f847ae147ae147bULL, 0, 0, 0xbf689374bc6a7efaULL, 0xbf6db22d0e560419ULL },
    { 0x3f847ae147ae147bULL, 1, 0, 0xbf689374bc6a7efaULL, 0xbf6db22d0e560419ULL },
    { 0x3f847ae147ae147bULL, 0, 1, 0xbf689374bc6a7efaULL, 0xbf689374bc6a7efaULL },
    { 0x3f847ae147ae147bULL, 1, 1, 0xbf689374bc6a7efaULL, 0xbf689374bc6a7efaULL },
    { 0x3f847ae147ae147bULL, 0, 0, 0x3f747ae147ae147bULL, 0x3f71eb851eb851ecULL },
    { 0x3f847ae147ae147bULL, 1, 0, 0x3f747ae147ae147bULL, 0x3f71eb851eb851ecULL },
    { 0x3f847ae147ae147bULL, 0, 1, 0x3f747ae147ae147bULL, 0x3f747ae147ae147bULL },
    { 0x3f847ae147ae147bULL, 1, 1, 0x3f747ae147ae147bULL, 0x3f747ae147ae147bULL },
    { 0x3f847ae147ae147bULL, 0, 0, 0x3f747ae14e8d4c71ULL, 0x3f71eb85259789e2ULL },
    { 0x3f847ae147ae147bULL, 1, 0, 0x3f747ae14e8d4c71ULL, 0x3f71eb85259789e2ULL },
    { 0x3f847ae147ae147bULL, 0, 1, 0x3f747ae14e8d4c71ULL, 0x3f747ae14e8d4c71ULL },
    { 0x3f847ae147ae147bULL, 1, 1, 0x3f747ae14e8d4c71ULL, 0x3f747ae14e8d4c71ULL },
    { 0x3f847ae147ae147bULL, 0, 0, 0x3f7cac083126e979ULL, 0x3f7a1cac083126eaULL },
    { 0x3f847ae147ae147bULL, 1, 0, 0x3f7cac083126e979ULL, 0x3f7a1cac083126eaULL },
    { 0x3f847ae147ae147bULL, 0, 1, 0x3f7cac083126e979ULL, 0x3f7cac083126e979ULL },
    { 0x3f847ae147ae147bULL, 1, 1, 0x3f7cac083126e979ULL, 0x3f7cac083126e979ULL },
    { 0x3f847ae147ae147bULL, 0, 0, 0x3f741205bc01a36eULL, 0x3f7182a9930be0dfULL },
    { 0x3f847ae147ae147bULL, 1, 0, 0x3f741205bc01a36eULL, 0x3f7182a9930be0dfULL },
    { 0x3f847ae147ae147bULL, 0, 1, 0x3f741205bc01a36eULL, 0x3f741205bc01a36eULL },
    { 0x3f847ae147ae147bULL, 1, 1, 0x3f741205bc01a36eULL, 0x3f741205bc01a36eULL },
    { 0x3f847ae147ae147bULL, 0, 0, 0xbfb999999999999aULL, 0xbfb9c28f5c28f5c3ULL },
    { 0x3f847ae147ae147bULL, 1, 0, 0xbfb999999999999aULL, 0xbfb9c28f5c28f5c3ULL },
    { 0x3f847ae147ae147bULL, 0, 1, 0xbfb999999999999aULL, 0xbfb999999999999aULL },
    { 0x3f847ae147ae147bULL, 1, 1, 0xbfb999999999999aULL, 0xbfb999999999999aULL },
    { 0x3f847ae147ae147bULL, 0, 0, 0x0000000000000000ULL, 0xbf447ae147ae147bULL },
    { 0x3f847ae147ae147bULL, 1, 0, 0x0000000000000000ULL, 0xbf689374bc6a7efaULL },
    { 0x3f847ae147ae147bULL, 0, 1, 0x0000000000000000ULL, 0x0000000000000000ULL },
    { 0x3f847ae147ae147bULL, 1, 1, 0x0000000000000000ULL, 0x0000000000000000ULL },
    { 0x3f847ae147ae147bULL, 0, 0, 0x3f60624dd2f1a9fcULL, 0x3f56872b020c49baULL },
    { 0x3f847ae147ae147bULL, 1, 0, 0x3f60624dd2f1a9fcULL, 0xbf689374bc6a7efaULL },
    { 0x3f847ae147ae147bULL, 0, 1, 0x3f60624dd2f1a9fcULL, 0x3f60624dd2f1a9fcULL },
    { 0x3f847ae147ae147bULL, 1, 1, 0x3f60624dd2f1a9fcULL, 0x3f60624dd2f1a9fcULL },
    { 0x3f847ae147ae147bULL, 0, 0, 0x3f7d7dbf487fcb92ULL, 0x3f7aee631f8a0903ULL },
    { 0x3f847ae147ae147bULL, 1, 0, 0x3f7d7dbf487fcb92ULL, 0x3f7aee631f8a0903ULL },
    { 0x3f847ae147ae147bULL, 0, 1, 0x3f7d7dbf487fcb92ULL, 0x3f7d7dbf487fcb92ULL },
    { 0x3f847ae147ae147bULL, 1, 1, 0x3f7d7dbf487fcb92ULL, 0x3f7d7dbf487fcb92ULL },
    { 0x3f847ae147ae147bULL, 0, 0, 0x3f76872b020c49baULL, 0x3f73f7ced916872bULL },
    { 0x3f847ae147ae147bULL, 1, 0, 0x3f76872b020c49baULL, 0x3f73f7ced916872bULL },
    { 0x3f847ae147ae147bULL, 0, 1, 0x3f76872b020c49baULL, 0x3f76872b020c49baULL },
    { 0x3f847ae147ae147bULL, 1, 1, 0x3f76872b020c49baULL, 0x3f76872b020c49baULL },
    { 0x3f847ae147ae147bULL, 0, 0, 0x3f80624dd2f1a9fcULL, 0x3f7e353f7ced9169ULL },
    { 0x3f847ae147ae147bULL, 1, 0, 0x3f80624dd2f1a9fcULL, 0x3f7e353f7ced9169ULL },
    { 0x3f847ae147ae147bULL, 0, 1, 0x3f80624dd2f1a9fcULL, 0x3f80624dd2f1a9fcULL },
    { 0x3f847ae147ae147bULL, 1, 1, 0x3f80624dd2f1a9fcULL, 0x3f80624dd2f1a9fcULL },
    { 0x3f847ae147ae147bULL, 0, 0, 0x3f689374ca28eee7ULL, 0x3f6374bc783d69c8ULL },
    { 0x3f847ae147ae147bULL, 1, 0, 0x3f689374ca28eee7ULL, 0x3f6374bc783d69c8ULL },
    { 0x3f847ae147ae147bULL, 0, 1, 0x3f689374ca28eee7ULL, 0x3f689374ca28eee7ULL },
    { 0x3f847ae147ae147bULL, 1, 1, 0x3f689374ca28eee7ULL, 0x3f689374ca28eee7ULL },
    { 0x0000000000000000ULL, 0, 0, 0xbf689374bc6a7efaULL, 0xbf689374bc6a7efaULL },
    { 0x0000000000000000ULL, 1, 0, 0xbf689374bc6a7efaULL, 0xbf689374bc6a7efaULL },
    { 0x0000000000000000ULL, 0, 1, 0xbf689374bc6a7efaULL, 0xbf689374bc6a7efaULL },
    { 0x0000000000000000ULL, 1, 1, 0xbf689374bc6a7efaULL, 0xbf689374bc6a7efaULL },
    { 0x0000000000000000ULL, 0, 0, 0x3f747ae147ae147bULL, 0x3f747ae147ae147bULL },
    { 0x0000000000000000ULL, 1, 0, 0x3f747ae147ae147bULL, 0x3f747ae147ae147bULL },
    { 0x0000000000000000ULL, 0, 1, 0x3f747ae147ae147bULL, 0x3f747ae147ae147bULL },
    { 0x0000000000000000ULL, 1, 1, 0x3f747ae147ae147bULL, 0x3f747ae147ae147bULL },
    { 0x0000000000000000ULL, 0, 0, 0x3f747ae14e8d4c71ULL, 0x3f747ae14e8d4c71ULL },
    { 0x0000000000000000ULL, 1, 0, 0x3f747ae14e8d4c71ULL, 0x3f747ae14e8d4c71ULL },
    { 0x0000000000000000ULL, 0, 1, 0x3f747ae14e8d4c71ULL, 0x3f747ae14e8d4c71ULL },
    { 0x0000000000000000ULL, 1, 1, 0x3f747ae14e8d4c71ULL, 0x3f747ae14e8d4c71ULL },
    { 0x0000000000000000ULL, 0, 0, 0x3f7cac083126e979ULL, 0x3f7cac083126e979ULL },
    { 0x0000000000000000ULL, 1, 0, 0x3f7cac083126e979ULL, 0x3f7cac083126e979ULL },
    { 0x0000000000000000ULL, 0, 1, 0x3f7cac083126e979ULL, 0x3f7cac083126e979ULL },
    { 0x0000000000000000ULL, 1, 1, 0x3f7cac083126e979ULL, 0x3f7cac083126e979ULL },
    { 0x0000000000000000ULL, 0, 0, 0x3f741205bc01a36eULL, 0x3f741205bc01a36eULL },
    { 0x0000000000000000ULL, 1, 0, 0x3f741205bc01a36eULL, 0x3f741205bc01a36eULL },
    { 0x0000000000000000ULL, 0, 1, 0x3f741205bc01a36eULL, 0x3f741205bc01a36eULL },
    { 0x0000000000000000ULL, 1, 1, 0x3f741205bc01a36eULL, 0x3f741205bc01a36eULL },
    { 0x0000000000000000ULL, 0, 0, 0xbfb999999999999aULL, 0xbfb999999999999aULL },
    { 0x0000000000000000ULL, 1, 0, 0xbfb999999999999aULL, 0xbfb999999999999aULL },
    { 0x0000000000000000ULL, 0, 1, 0xbfb999999999999aULL, 0xbfb999999999999aULL },
    { 0x0000000000000000ULL, 1, 1, 0xbfb999999999999aULL, 0xbfb999999999999aULL },
    { 0x0000000000000000ULL, 0, 0, 0x0000000000000000ULL, 0x0000000000000000ULL },
    { 0x0000000000000000ULL, 1, 0, 0x0000000000000000ULL, 0x0000000000000000ULL },
    { 0x0000000000000000ULL, 0, 1, 0x0000000000000000ULL, 0x0000000000000000ULL },
    { 0x0000000000000000ULL, 1, 1, 0x0000000000000000ULL, 0x0000000000000000ULL },
    { 0x0000000000000000ULL, 0, 0, 0x3f60624dd2f1a9fcULL, 0x3f60624dd2f1a9fcULL },
    { 0x0000000000000000ULL, 1, 0, 0x3f60624dd2f1a9fcULL, 0x3f60624dd2f1a9fcULL },
    { 0x0000000000000000ULL, 0, 1, 0x3f60624dd2f1a9fcULL, 0x3f60624dd2f1a9fcULL },
    { 0x0000000000000000ULL, 1, 1, 0x3f60624dd2f1a9fcULL, 0x3f60624dd2f1a9fcULL },
    { 0x0000000000000000ULL, 0, 0, 0x3f7d7dbf487fcb92ULL, 0x3f7d7dbf487fcb92ULL },
    { 0x0000000000000000ULL, 1, 0, 0x3f7d7dbf487fcb92ULL, 0x3f7d7dbf487fcb92ULL },
    { 0x0000000000000000ULL, 0, 1, 0x3f7d7dbf487fcb92ULL, 0x3f7d7dbf487fcb92ULL },
    { 0x0000000000000000ULL, 1, 1, 0x3f7d7dbf487fcb92ULL, 0x3f7d7dbf487fcb92ULL },
    { 0x0000000000000000ULL, 0, 0, 0x3f76872b020c49baULL, 0x3f76872b020c49baULL },
    { 0x0000000000000000ULL, 1, 0, 0x3f76872b020c49baULL, 0x3f76872b020c49baULL },
    { 0x0000000000000000ULL, 0, 1, 0x3f76872b020c49baULL, 0x3f76872b020c49baULL },
    { 0x0000000000000000ULL, 1, 1, 0x3f76872b020c49baULL, 0x3f76872b020c49baULL },
    { 0x0000000000000000ULL, 0, 0, 0x3f80624dd2f1a9fcULL, 0x3f80624dd2f1a9fcULL },
    { 0x0000000000000000ULL, 1, 0, 0x3f80624dd2f1a9fcULL, 0x3f80624dd2f1a9fcULL },
    { 0x0000000000000000ULL, 0, 1, 0x3f80624dd2f1a9fcULL, 0x3f80624dd2f1a9fcULL },
    { 0x0000000000000000ULL, 1, 1, 0x3f80624dd2f1a9fcULL, 0x3f80624dd2f1a9fcULL },
    { 0x0000000000000000ULL, 0, 0, 0x3f689374ca28eee7ULL, 0x3f689374ca28eee7ULL },
    { 0x0000000000000000ULL, 1, 0, 0x3f689374ca28eee7ULL, 0x3f689374ca28eee7ULL },
    { 0x0000000000000000ULL, 0, 1, 0x3f689374ca28eee7ULL, 0x3f689374ca28eee7ULL },
    { 0x0000000000000000ULL, 1, 1, 0x3f689374ca28eee7ULL, 0x3f689374ca28eee7ULL },
    { 0x3fa999999999999aULL, 0, 0, 0xbf689374bc6a7efaULL, 0xbf7916872b020c4aULL },
    { 0x3fa999999999999aULL, 1, 0, 0xbf689374bc6a7efaULL, 0xbf7916872b020c4aULL },
    { 0x3fa999999999999aULL, 0, 1, 0xbf689374bc6a7efaULL, 0xbf689374bc6a7efaULL },
    { 0x3fa999999999999aULL, 1, 1, 0xbf689374bc6a7efaULL, 0xbf689374bc6a7efaULL },
    { 0x3fa999999999999aULL, 0, 0, 0x3f747ae147ae147bULL, 0x3f5eb851eb851eb8ULL },
    { 0x3fa999999999999aULL, 1, 0, 0x3f747ae147ae147bULL, 0x3f5eb851eb851eb8ULL },
    { 0x3fa999999999999aULL, 0, 1, 0x3f747ae147ae147bULL, 0x3f747ae147ae147bULL },
    { 0x3fa999999999999aULL, 1, 1, 0x3f747ae147ae147bULL, 0x3f747ae147ae147bULL },
    { 0x3fa999999999999aULL, 0, 0, 0x3f747ae14e8d4c71ULL, 0x3f5eb8520701fe90ULL },
    { 0x3fa999999999999aULL, 1, 0, 0x3f747ae14e8d4c71ULL, 0x3f5eb8520701fe90ULL },
    { 0x3fa999999999999aULL, 0, 1, 0x3f747ae14e8d4c71ULL, 0x3f747ae14e8d4c71ULL },
    { 0x3fa999999999999aULL, 1, 1, 0x3f747ae14e8d4c71ULL, 0x3f747ae14e8d4c71ULL },
    { 0x3fa999999999999aULL, 0, 0, 0x3f7cac083126e979ULL, 0x3f6fbe76c8b43958ULL },
    { 0x3fa999999999999aULL, 1, 0, 0x3f7cac083126e979ULL, 0x3f6fbe76c8b43958ULL },
    { 0x3fa999999999999aULL, 0, 1, 0x3f7cac083126e979ULL, 0x3f7cac083126e979ULL },
    { 0x3fa999999999999aULL, 1, 1, 0x3f7cac083126e979ULL, 0x3f7cac083126e979ULL },
    { 0x3fa999999999999aULL, 0, 0, 0x3f741205bc01a36eULL, 0x3f5d14e3bcd35a84ULL },
    { 0x3fa999999999999aULL, 1, 0, 0x3f741205bc01a36eULL, 0x3f5d14e3bcd35a84ULL },
    { 0x3fa999999999999aULL, 0, 1, 0x3f741205bc01a36eULL, 0x3f741205bc01a36eULL },
    { 0x3fa999999999999aULL, 1, 1, 0x3f741205bc01a36eULL, 0x3f741205bc01a36eULL },
    { 0x3fa999999999999aULL, 0, 0, 0xbfb999999999999aULL, 0xbfba666666666667ULL },
    { 0x3fa999999999999aULL, 1, 0, 0xbfb999999999999aULL, 0xbfba666666666667ULL },
    { 0x3fa999999999999aULL, 0, 1, 0xbfb999999999999aULL, 0xbfb999999999999aULL },
    { 0x3fa999999999999aULL, 1, 1, 0xbfb999999999999aULL, 0xbfb999999999999aULL },
    { 0x3fa999999999999aULL, 0, 0, 0x0000000000000000ULL, 0xbf6999999999999aULL },
    { 0x3fa999999999999aULL, 1, 0, 0x0000000000000000ULL, 0xbf6999999999999aULL },
    { 0x3fa999999999999aULL, 0, 1, 0x0000000000000000ULL, 0x0000000000000000ULL },
    { 0x3fa999999999999aULL, 1, 1, 0x0000000000000000ULL, 0x0000000000000000ULL },
    { 0x3fa999999999999aULL, 0, 0, 0x3f60624dd2f1a9fcULL, 0xbf526e978d4fdf3cULL },
    { 0x3fa999999999999aULL, 1, 0, 0x3f60624dd2f1a9fcULL, 0xbf689374bc6a7efaULL },
    { 0x3fa999999999999aULL, 0, 1, 0x3f60624dd2f1a9fcULL, 0x3f60624dd2f1a9fcULL },
    { 0x3fa999999999999aULL, 1, 1, 0x3f60624dd2f1a9fcULL, 0x3f60624dd2f1a9fcULL },
    { 0x3fa999999999999aULL, 0, 0, 0x3f7d7dbf487fcb92ULL, 0x3f70b0f27bb2fec5ULL },
    { 0x3fa999999999999aULL, 1, 0, 0x3f7d7dbf487fcb92ULL, 0x3f70b0f27bb2fec5ULL },
    { 0x3fa999999999999aULL, 0, 1, 0x3f7d7dbf487fcb92ULL, 0x3f7d7dbf487fcb92ULL },
    { 0x3fa999999999999aULL, 1, 1, 0x3f7d7dbf487fcb92ULL, 0x3f7d7dbf487fcb92ULL },
    { 0x3fa999999999999aULL, 0, 0, 0x3f76872b020c49baULL, 0x3f6374bc6a7ef9daULL },
    { 0x3fa999999999999aULL, 1, 0, 0x3f76872b020c49baULL, 0x3f6374bc6a7ef9daULL },
    { 0x3fa999999999999aULL, 0, 1, 0x3f76872b020c49baULL, 0x3f76872b020c49baULL },
    { 0x3fa999999999999aULL, 1, 1, 0x3f76872b020c49baULL, 0x3f76872b020c49baULL },
    { 0x3fa999999999999aULL, 0, 0, 0x3f80624dd2f1a9fcULL, 0x3f73f7ced916872bULL },
    { 0x3fa999999999999aULL, 1, 0, 0x3f80624dd2f1a9fcULL, 0x3f73f7ced916872bULL },
    { 0x3fa999999999999aULL, 0, 1, 0x3f80624dd2f1a9fcULL, 0x3f80624dd2f1a9fcULL },
    { 0x3fa999999999999aULL, 1, 1, 0x3f80624dd2f1a9fcULL, 0x3f80624dd2f1a9fcULL },
    { 0x3fa999999999999aULL, 0, 0, 0x3f689374ca28eee7ULL, 0xbf20624cf70aab30ULL },
    { 0x3fa999999999999aULL, 1, 0, 0x3f689374ca28eee7ULL, 0xbf20624cf70aab30ULL },
    { 0x3fa999999999999aULL, 0, 1, 0x3f689374ca28eee7ULL, 0x3f689374ca28eee7ULL },
    { 0x3fa999999999999aULL, 1, 1, 0x3f689374ca28eee7ULL, 0x3f689374ca28eee7ULL },
};
static const uint64_t FLUID_JUMP_IN_LIQUID_Y = 0xbfc47ae14999999aULL;
static const uint64_t FLUID_GO_DOWN_TWICE_Y = 0xbfceb851e999999aULL;
static const uint64_t FLUID_JUMP_OUT_Y[2] = { 0x3fd3333340000000ULL, 0xbfb999999999999aULL };
static const FluidSwimAmountCase FLUID_SWIM_AMOUNT_CASES[] = {
    { 0x00000000U, 0, 0x00000000U },
    { 0x00000000U, 3, 0x3db851ecU },
    { 0x00000000U, 1, 0x3db851ecU },
    { 0x3d4ccccdU, 0, 0x00000000U },
    { 0x3d4ccccdU, 3, 0x3e0f5c29U },
    { 0x3d4ccccdU, 1, 0x3e0f5c29U },
    { 0x3f000000U, 0, 0x3ed1eb85U },
    { 0x3f000000U, 3, 0x3f170a3eU },
    { 0x3f000000U, 1, 0x3f170a3eU },
    { 0x3f733333U, 0, 0x3f5c28f6U },
    { 0x3f733333U, 3, 0x3f800000U },
    { 0x3f733333U, 1, 0x3f800000U },
    { 0x3f800000U, 0, 0x3f68f5c2U },
    { 0x3f800000U, 3, 0x3f800000U },
    { 0x3f800000U, 1, 0x3f800000U },
    { 0x3f68f5c3U, 0, 0x3f51eb86U },
    { 0x3f68f5c3U, 3, 0x3f800000U },
    { 0x3f68f5c3U, 1, 0x3f800000U },
};
static const FluidTestBlock FLUID_SWIM_WORLD[] = {
    { 800, 64, 800, 89 },
    { 800, 65, 800, 89 },
    { 800, 66, 800, 89 },
    { 802, 64, 800, 89 },
    { 802, 65, 800, 1 },
    { 804, 65, 800, 89 },
};
static const FluidSwimCase FLUID_SWIM_CASES[] = {
    { 800, 0, 1, 0, 0, 0 },
    { 800, 1, 1, 0, 0, 0 },
    { 800, 2, 1, 0, 0, 0 },
    { 800, 3, 1, 0, 1, 1 },
    { 800, 4, 1, 0, 0, 0 },
    { 800, 5, 1, 0, 0, 0 },
    { 800, 6, 1, 0, 0, 0 },
    { 800, 7, 1, 0, 0, 0 },
    { 800, 8, 1, 1, 0, 0 },
    { 800, 9, 1, 1, 1, 1 },
    { 800, 10, 1, 1, 0, 0 },
    { 800, 11, 1, 1, 1, 1 },
    { 800, 12, 1, 1, 0, 0 },
    { 800, 13, 1, 1, 0, 0 },
    { 800, 14, 1, 1, 0, 0 },
    { 800, 15, 1, 1, 0, 0 },
    { 802, 0, 1, 0, 0, 0 },
    { 802, 1, 1, 0, 0, 0 },
    { 802, 2, 1, 0, 0, 0 },
    { 802, 3, 1, 0, 1, 1 },
    { 802, 4, 1, 0, 0, 0 },
    { 802, 5, 1, 0, 0, 0 },
    { 802, 6, 1, 0, 0, 0 },
    { 802, 7, 1, 0, 0, 0 },
    { 802, 8, 1, 1, 0, 0 },
    { 802, 9, 1, 1, 1, 1 },
    { 802, 10, 1, 1, 0, 0 },
    { 802, 11, 1, 1, 1, 1 },
    { 802, 12, 1, 1, 0, 0 },
    { 802, 13, 1, 1, 0, 0 },
    { 802, 14, 1, 1, 0, 0 },
    { 802, 15, 1, 1, 0, 0 },
    { 804, 0, 1, 0, 0, 0 },
    { 804, 1, 1, 0, 0, 0 },
    { 804, 2, 1, 0, 0, 0 },
    { 804, 3, 1, 0, 1, 1 },
    { 804, 4, 1, 0, 0, 0 },
    { 804, 5, 1, 0, 0, 0 },
    { 804, 6, 1, 0, 0, 0 },
    { 804, 7, 1, 0, 0, 0 },
    { 804, 8, 1, 1, 0, 0 },
    { 804, 9, 1, 1, 0, 0 },
    { 804, 10, 1, 1, 0, 0 },
    { 804, 11, 1, 1, 1, 1 },
    { 804, 12, 1, 1, 0, 0 },
    { 804, 13, 1, 1, 0, 0 },
    { 804, 14, 1, 1, 0, 0 },
    { 804, 15, 1, 1, 0, 0 },
    { 806, 0, 0, 0, 0, 0 },
    { 806, 1, 0, 0, 0, 0 },
    { 806, 2, 0, 0, 0, 0 },
    { 806, 3, 0, 0, 0, 0 },
    { 806, 4, 0, 0, 0, 0 },
    { 806, 5, 0, 0, 0, 0 },
    { 806, 6, 0, 0, 0, 0 },
    { 806, 7, 0, 0, 0, 0 },
    { 806, 8, 0, 0, 0, 0 },
    { 806, 9, 0, 0, 0, 0 },
    { 806, 10, 0, 0, 0, 0 },
    { 806, 11, 0, 0, 0, 0 },
    { 806, 12, 0, 0, 0, 0 },
    { 806, 13, 0, 0, 0, 0 },
    { 806, 14, 0, 0, 0, 0 },
    { 806, 15, 0, 0, 0, 0 },
};

static int checks;
static int failures;
static int skipped_groups;

static uint64_t bits_of_double(double value)
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

static uint32_t bits_of_float(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

static double double_of_bits(uint64_t bits)
{
    double value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

static float float_of_bits(uint32_t bits)
{
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

static void check_true(bool condition, const char *what, const char *field)
{
    checks++;
    if (!condition) {
        failures++;
        fprintf(stderr, "FAIL %s: %s\n", what, field);
    }
}

static void check_bool(bool got, int expected, const char *what,
    const char *field)
{
    checks++;
    if (got != (expected != 0)) {
        failures++;
        fprintf(stderr, "FAIL %s: %s is %d, expected %d\n", what, field,
            got ? 1 : 0, expected != 0 ? 1 : 0);
    }
}

static void check_double(double got, uint64_t expected, const char *what,
    const char *field)
{
    checks++;
    if (bits_of_double(got) != expected) {
        failures++;
        fprintf(stderr,
            "FAIL %s: %s is %.17g (0x%016" PRIx64 "), expected %.17g (0x%016" PRIx64 ")\n",
            what, field, got, bits_of_double(got), double_of_bits(expected),
            expected);
    }
}

static void check_float(float got, uint32_t expected, const char *what,
    const char *field)
{
    checks++;
    if (bits_of_float(got) != expected) {
        failures++;
        fprintf(stderr,
            "FAIL %s: %s is %.9g (0x%08" PRIx32 "), expected %.9g (0x%08" PRIx32 ")\n",
            what, field, (double)got, bits_of_float(got),
            (double)float_of_bits(expected), expected);
    }
}

static void skip_group(const char *group, const char *reason)
{
    skipped_groups++;
    printf("SKIP medium fluid %s (%s)\n", group, reason);
}

static McWorld *fluid_world(const FluidTestBlock *blocks, size_t count)
{
    McError error;
    memset(&error, 0, sizeof error);
    McWorld *world = mc_world_create(-64, 384, &error);
    if (world == NULL) return NULL;
    for (size_t i = 0; i < count; i++) {
        if (!mc_world_set_block(world, blocks[i].x, blocks[i].y, blocks[i].z,
                blocks[i].state, &error)) {
            mc_world_destroy(world);
            return NULL;
        }
    }
    return world;
}

/* A Player (not LocalPlayer) past its first tick, as the oracle's. */
static McLocalPlayer *fluid_player(McWorld *world)
{
    McError error;
    memset(&error, 0, sizeof error);
    McLocalPlayer *player = mc_local_player_create(world, &error);
    if (player == NULL) return NULL;
    player->sim = (uint8_t)MC777_SIM_PLAYER;
    player->entity.first_tick = false;
    return player;
}

/* ---------------------------------------------------------------- probes */

/* Each probe only tells a slot that is still a stub (zero, false, no-op)
 * from an implemented one; the checks themselves live in the tests, so a
 * wrong implementation fails instead of being skipped. */

/* MATH */
static bool probe_math(void)
{
    const Mc777Vec3 v = mc777_vec3(3.0, 0.0, 4.0);
    return v.x == 3.0 && v.z == 4.0 && mc777_vec3_length(v) == 5.0
        && mc777_mth_floor(-0.5) == -1;
}

/* GENERATED-777 */
static bool probe_block_data(void)
{
    const Mc777BlockPhys *water = mc777_block_phys(89);
    return water != NULL && water->fluid == (uint8_t)MC777_FLUID_WATER;
}

/* WORLD */
static bool probe_world(void)
{
    static const FluidTestBlock blocks[] = { { 3, 70, -5, 89 } };
    McWorld *world = fluid_world(blocks, 1);
    if (world == NULL) return false;
    const bool ok = mc777_world_get_block_state(world,
        mc777_block_pos(3, 70, -5)) == 89;
    mc_world_destroy(world);
    return ok;
}

/* MOVE */
static bool probe_entity(void)
{
    McWorld *world = fluid_world(NULL, 0);
    if (world == NULL) return false;
    McLocalPlayer *player = fluid_player(world);
    if (player == NULL) {
        mc_world_destroy(world);
        return false;
    }
    mc777_entity_set_pos(player, mc777_vec3(0.5, 70.0, 0.5));
    mc777_entity_set_delta_movement(player, mc777_vec3(0.1, 0.2, 0.3));
    mc777_entity_set_shared_flag(player, MC777_FLAG_SPRINTING, true);
    const bool ok = player->entity.position.y == 70.0
        && player->entity.bb.max_y > player->entity.bb.min_y
        && player->entity.delta_movement.z == 0.3
        && mc777_entity_get_shared_flag(player, MC777_FLAG_SPRINTING);
    mc_local_player_destroy(player);
    mc_world_destroy(world);
    return ok;
}

/* TRAVEL */
static bool probe_living(void)
{
    McWorld *world = fluid_world(NULL, 0);
    if (world == NULL) return false;
    McLocalPlayer *player = fluid_player(world);
    if (player == NULL) {
        mc_world_destroy(world);
        return false;
    }
    const bool ok = mc_local_player_set_attribute_base(player,
            "minecraft:water_movement_efficiency", 0.5)
        && mc777_living_get_attribute_value(player,
            MC777_ATTR_WATER_MOVEMENT_EFFICIENCY) == 0.5
        && mc777_living_get_effective_gravity(player) != 0.0
        && mc_local_player_add_effect(player, "minecraft:dolphins_grace", 0, 200)
        && mc777_living_has_effect(player, MC777_EFFECT_DOLPHINS_GRACE);
    mc_local_player_destroy(player);
    mc_world_destroy(world);
    return ok;
}

/* ------------------------------------------------------------ pure FLUID */

static void test_fluid_types(void)
{
    static const Mc777FluidType types[MC777_FLUID_TYPE_COUNT] = {
        MC777_FLUID_EMPTY, MC777_FLUID_FLOWING_WATER, MC777_FLUID_WATER,
        MC777_FLUID_FLOWING_LAVA, MC777_FLUID_LAVA
    };
    /* family: 0 empty, 1 water, 2 lava */
    static const int family[MC777_FLUID_TYPE_COUNT] = { 0, 1, 1, 2, 2 };
    for (int a = 0; a < MC777_FLUID_TYPE_COUNT; a++) {
        for (int b = 0; b < MC777_FLUID_TYPE_COUNT; b++) {
            check_bool(mc777_fluid_is_same(types[a], types[b]),
                family[a] == family[b], "Fluid.isSame", "result");
        }
        check_bool(mc777_fluid_is_tag(types[a], MC777_FLUID_TAG_WATER),
            family[a] == 1, "FluidState.is", "water tag");
        check_bool(mc777_fluid_is_tag(types[a], MC777_FLUID_TAG_LAVA),
            family[a] == 2, "FluidState.is", "lava tag");
        check_bool(mc777_fluid_is_source_type(types[a]),
            types[a] == MC777_FLUID_WATER || types[a] == MC777_FLUID_LAVA,
            "FluidState.isSource", "result");
    }
}

static McLocalPlayer pure_player;

static void pure_reset(void)
{
    memset(&pure_player, 0, sizeof pure_player);
    pure_player.sim = (uint8_t)MC777_SIM_PLAYER;
    pure_player.entity.eye_height = 1.62F;
}

static void pure_tracker(Mc777FluidType type, double height, bool eyes)
{
    Mc777FluidInteraction *interaction = &pure_player.entity.fluid_interaction;
    Mc777FluidTracker *tracker = mc777_fluid_tracker_for(interaction, type);
    tracker->height = height;
    tracker->eyes_inside = eyes;
}

static void test_interaction_state(void)
{
    const char *what = "EntityFluidInteraction";
    pure_reset();
    Mc777FluidInteraction *interaction = &pure_player.entity.fluid_interaction;
    pure_tracker(MC777_FLUID_LAVA, 0.25, false);
    pure_tracker(MC777_FLUID_FLOWING_WATER, 0.5, false);
    pure_tracker(MC777_FLUID_WATER, 1.5, true);
    pure_tracker(MC777_FLUID_FLOWING_LAVA, 0.0, false);
    check_true(interaction->tracker_count == 4U
        && interaction->tracker_order[0] == (uint8_t)MC777_FLUID_LAVA
        && interaction->tracker_order[1] == (uint8_t)MC777_FLUID_FLOWING_WATER
        && interaction->tracker_order[2] == (uint8_t)MC777_FLUID_WATER
        && interaction->tracker_order[3] == (uint8_t)MC777_FLUID_FLOWING_LAVA,
        what, "getOrCreateTrackerFor appends in first-seen order");
    check_true(mc777_fluid_tracker_for(interaction, MC777_FLUID_WATER)
            == &interaction->trackers[MC777_FLUID_WATER]
        && interaction->tracker_count == 4U, what, "existing tracker reused");
    check_double(mc777_fluid_interaction_get_height(&pure_player,
        MC777_FLUID_TAG_WATER), bits_of_double(1.5), what, "water height");
    check_double(mc777_entity_get_fluid_height(&pure_player,
        MC777_FLUID_TAG_LAVA), bits_of_double(0.25), what, "lava height");
    check_bool(mc777_fluid_interaction_is_in(&pure_player, MC777_FLUID_TAG_LAVA),
        1, what, "in lava");
    check_bool(mc777_fluid_interaction_is_eye_in(&pure_player,
        MC777_FLUID_TAG_WATER), 1, what, "eye in water");
    check_bool(mc777_entity_is_eye_in_fluid(&pure_player, MC777_FLUID_TAG_LAVA),
        0, what, "eye in lava");
    check_bool(mc777_living_is_in_fluid_deeper_than(&pure_player, 1.25,
        MC777_FLUID_TAG_WATER), 1, what, "water deeper than 1.25");
    check_bool(mc777_living_is_in_fluid_deeper_than(&pure_player, 1.5,
        MC777_FLUID_TAG_WATER), 0, what, "water deeper than 1.5");
    check_bool(mc777_living_is_in_shallow_fluid(&pure_player,
        MC777_FLUID_TAG_LAVA), 1, what, "shallow lava (0.25 <= 0.4)");
    check_bool(mc777_living_is_in_shallow_fluid(&pure_player,
        MC777_FLUID_TAG_WATER), 0, what, "shallow water (1.5 > 0.4)");

    /* EntityFluidInteraction.update first drops the trackers whose height is
     * 0 with no eyes and zeroes the rest; with no level it stops there. */
    interaction->currents[MC777_FLUID_TAG_WATER].current_count = 3;
    interaction->currents[MC777_FLUID_TAG_WATER].height = 0.75;
    check_bool(mc777_fluid_interaction_update(&pure_player, false), 0, what,
        "update without a level");
    check_true(interaction->tracker_count == 3U
        && interaction->tracker_order[0] == (uint8_t)MC777_FLUID_LAVA
        && interaction->tracker_order[1] == (uint8_t)MC777_FLUID_FLOWING_WATER
        && interaction->tracker_order[2] == (uint8_t)MC777_FLUID_WATER
        && !interaction->trackers[MC777_FLUID_FLOWING_LAVA].present,
        what, "Tracker.reset removes the empty tracker only");
    check_true(interaction->trackers[MC777_FLUID_WATER].height == 0.0
        && !interaction->trackers[MC777_FLUID_WATER].eyes_inside
        && interaction->trackers[MC777_FLUID_WATER].present,
        what, "Tracker.reset zeroes the kept trackers");
    check_true(interaction->currents[MC777_FLUID_TAG_WATER].current_count == 0
        && interaction->currents[MC777_FLUID_TAG_WATER].height == 0.0,
        what, "CurrentAccumulator.reset");
    check_bool(mc777_fluid_interaction_update(&pure_player, false), 0, what,
        "second update without a level");
    check_true(interaction->tracker_count == 0U, what,
        "every zeroed tracker dropped on the next update");
}

static void test_entity_predicates(void)
{
    const char *what = "Entity fluid predicates";
    pure_reset();
    check_double(mc777_entity_get_fluid_jump_threshold(&pure_player),
        bits_of_double(0.4), what, "jump threshold (eye 1.62)");
    pure_player.entity.eye_height = 0.4F;
    check_double(mc777_entity_get_fluid_jump_threshold(&pure_player),
        bits_of_double(0.4), what, "jump threshold (eye 0.4F)");
    pure_player.entity.eye_height = 0.39999998F;
    check_double(mc777_entity_get_fluid_jump_threshold(&pure_player),
        bits_of_double(0.0), what, "jump threshold (eye below 0.4)");
    pure_player.entity.eye_height = 1.62F;

    check_bool(mc777_entity_is_pushed_by_fluid(&pure_player), 1, what,
        "pushed by fluid");
    check_bool(mc777_living_is_affected_by_fluids(&pure_player), 1, what,
        "affected by fluids");
    pure_player.player.abilities.flying = true;
    check_bool(mc777_entity_is_pushed_by_fluid(&pure_player), 0, what,
        "pushed by fluid while flying");
    check_bool(mc777_living_is_affected_by_fluids(&pure_player), 0, what,
        "affected by fluids while flying");
    pure_player.player.abilities.flying = false;

    check_bool(mc777_entity_is_in_water(&pure_player), 0, what, "in water");
    pure_player.entity.was_touching_water = true;
    check_bool(mc777_entity_is_in_water(&pure_player), 1, what, "in water");
    check_bool(mc777_entity_is_in_liquid(&pure_player), 1, what, "in liquid");
    check_bool(mc777_entity_is_under_water(&pure_player), 0, what,
        "under water without wasEyeInWater");
    check_bool(mc777_entity_is_in_shallow_water(&pure_player), 1, what,
        "shallow water");
    pure_player.entity.was_eye_in_water = true;
    check_bool(mc777_entity_is_under_water(&pure_player), 1, what,
        "under water");
    check_bool(mc777_entity_is_in_shallow_water(&pure_player), 0, what,
        "shallow water while under water");
    pure_player.entity.was_touching_water = false;
    check_bool(mc777_entity_is_under_water(&pure_player), 0, what,
        "under water needs isInWater");

    pure_tracker(MC777_FLUID_FLOWING_LAVA, 0.125, false);
    pure_player.entity.first_tick = true;
    check_bool(mc777_entity_is_in_lava(&pure_player), 0, what,
        "in lava on the first tick");
    check_bool(mc777_living_should_travel_in_fluid(&pure_player, 0), 0, what,
        "travel in fluid on the first tick");
    pure_player.entity.first_tick = false;
    check_bool(mc777_entity_is_in_lava(&pure_player), 1, what, "in lava");
    check_bool(mc777_entity_is_in_liquid(&pure_player), 1, what,
        "in liquid (lava)");
    check_bool(mc777_living_should_travel_in_fluid(&pure_player, 0), 1, what,
        "travel in fluid");
    pure_player.player.abilities.flying = true;
    check_bool(mc777_living_should_travel_in_fluid(&pure_player, 0), 0, what,
        "travel in fluid while flying");
    pure_player.player.abilities.flying = false;
    check_bool(mc777_living_can_stand_on_fluid(&pure_player, 89), 0, what,
        "can stand on fluid");
    check_float(mc777_living_get_water_slow_down(&pure_player),
        bits_of_float(0.8F), what, "water slow down");

    pure_reset();
    pure_player.player.was_underwater = true;
    check_bool(mc777_player_update_is_underwater(&pure_player), 0, what,
        "Player.updateIsUnderwater");
    check_bool(pure_player.player.was_underwater, 0, what, "wasUnderwater");
    pure_tracker(MC777_FLUID_WATER, 0.0, true);
    check_bool(mc777_player_update_is_underwater(&pure_player), 1, what,
        "Player.updateIsUnderwater with eyes in water");
}

/* --------------------------------------------------------- dependent groups */

static void test_flow(void)
{
    static const struct {
        const FluidTestBlock *blocks;
        size_t count;
    } worlds[3] = {
        { FLUID_WORLD_SPREAD, sizeof FLUID_WORLD_SPREAD / sizeof FLUID_WORLD_SPREAD[0] },
        { FLUID_WORLD_FALLING, sizeof FLUID_WORLD_FALLING / sizeof FLUID_WORLD_FALLING[0] },
        { FLUID_WORLD_LAVA, sizeof FLUID_WORLD_LAVA / sizeof FLUID_WORLD_LAVA[0] },
    };
    McWorld *built[3] = { NULL, NULL, NULL };
    for (size_t w = 0; w < 3U; w++) {
        built[w] = fluid_world(worlds[w].blocks, worlds[w].count);
        check_true(built[w] != NULL, "FluidState", "world built");
    }
    for (size_t i = 0; i < sizeof FLUID_FLOW_CASES / sizeof FLUID_FLOW_CASES[0]; i++) {
        const FluidFlowCase *c = &FLUID_FLOW_CASES[i];
        const McWorld *world = built[c->world];
        if (world == NULL) continue;
        char what[96];
        snprintf(what, sizeof what, "FluidState at (%d, %d, %d) of world %d",
            (int)c->x, (int)c->y, (int)c->z, c->world);
        const Mc777BlockPos pos = mc777_block_pos(c->x, c->y, c->z);
        const int32_t state = mc777_world_get_block_state(world, pos);
        const Mc777Vec3 flow = mc777_fluid_get_flow(world, state, pos);
        check_double(flow.x, c->flow_x, what, "getFlow x");
        check_double(flow.y, c->flow_y, what, "getFlow y");
        check_double(flow.z, c->flow_z, what, "getFlow z");
        check_float(mc777_fluid_get_height(world, state, pos), c->height, what,
            "getHeight");
        check_float(mc777_fluid_get_height_for_camera(world, state, pos),
            c->camera_height, what, "getHeightForCamera");
        Mc777Shape shape;
        check_true(mc777_fluid_get_shape(world, state, pos, &shape), what,
            "getShape built");
        check_bool(mc777_shape_is_empty(&shape), c->shape_empty, what,
            "getShape empty");
        if (!c->shape_empty) {
            check_double(mc777_shape_max(&shape, MC777_AXIS_Y), c->shape_max_y,
                what, "getShape max y");
        }
        Mc777Aabb aabb;
        const bool has_aabb = mc777_fluid_get_aabb(world, state, pos, &aabb);
        check_bool(has_aabb, c->has_aabb, what, "getAABB present");
        if (has_aabb && c->has_aabb) {
            check_double(aabb.max_y, c->aabb_max_y, what, "getAABB max y");
            check_double(aabb.min_y, bits_of_double((double)c->y), what,
                "getAABB min y");
        }
    }
    for (size_t w = 0; w < 3U; w++) {
        if (built[w] != NULL) mc_world_destroy(built[w]);
    }
}

static void test_inside_effects(void)
{
    const char *what = "FluidState.entityInside";
    check_true(mc777_fluid_state_entity_inside_effects(89) == (1U << 4), what,
        "water source: EXTINGUISH");
    check_true(mc777_fluid_state_entity_inside_effects(95) == (1U << 4), what,
        "flowing water: EXTINGUISH");
    check_true(mc777_fluid_state_entity_inside_effects(105)
        == ((1U << 1) | (1U << 3)), what, "lava: CLEAR_FREEZE, LAVA_IGNITE");
    check_true(mc777_fluid_state_entity_inside_effects(18652) == (1U << 4),
        what, "bubble column: EXTINGUISH");
    check_true(mc777_fluid_state_entity_inside_effects(1) == 0U, what,
        "stone: none");
    check_true(mc777_fluid_state_entity_inside_effects(-1) == 0U, what,
        "invalid state: none");
}

static void test_falling_adjusted(void)
{
    McWorld *world = fluid_world(NULL, 0);
    McLocalPlayer *player = world != NULL ? fluid_player(world) : NULL;
    check_true(player != NULL, "getFluidFallingAdjustedMovement", "player");
    if (player != NULL) {
        for (size_t i = 0; i < sizeof FLUID_ADJUST_CASES / sizeof FLUID_ADJUST_CASES[0]; i++) {
            const FluidAdjustCase *c = &FLUID_ADJUST_CASES[i];
            char what[160];
            snprintf(what, sizeof what,
                "getFluidFallingAdjustedMovement(gravity %.17g, falling %d, sprinting %d, y %.17g)",
                double_of_bits(c->gravity), c->falling, c->sprinting,
                double_of_bits(c->y));
            mc777_entity_set_shared_flag(player, MC777_FLAG_SPRINTING,
                c->sprinting != 0);
            const Mc777Vec3 result = mc777_living_get_fluid_falling_adjusted_movement(
                player, double_of_bits(c->gravity), c->falling != 0,
                mc777_vec3(0.25, double_of_bits(c->y), -0.5));
            check_double(result.x, bits_of_double(0.25), what, "x");
            check_double(result.y, c->result_y, what, "y");
            check_double(result.z, bits_of_double(-0.5), what, "z");
        }
        mc777_entity_set_shared_flag(player, MC777_FLAG_SPRINTING, false);

        mc777_entity_set_delta_movement(player, mc777_vec3(0.1, -0.2, 0.3));
        mc777_living_jump_in_liquid(player, MC777_FLUID_TAG_WATER);
        check_double(player->entity.delta_movement.y, FLUID_JUMP_IN_LIQUID_Y,
            "LivingEntity.jumpInLiquid", "y");
        check_double(player->entity.delta_movement.x, bits_of_double(0.1),
            "LivingEntity.jumpInLiquid", "x");
        mc777_living_go_down_in_water(player);
        mc777_living_go_down_in_water(player);
        check_double(player->entity.delta_movement.y, FLUID_GO_DOWN_TWICE_Y,
            "LivingEntity.goDownInWater", "y");
        check_double(player->entity.delta_movement.z, bits_of_double(0.3),
            "LivingEntity.goDownInWater", "z");

        mc777_entity_set_pos(player, mc777_vec3(10.0, 70.25, 10.0));
        mc777_entity_set_delta_movement(player, mc777_vec3(0.05, -0.1, 0.07));
        player->entity.horizontal_collision = true;
        mc777_living_jump_out_of_fluid(player, 70.0);
        check_double(player->entity.delta_movement.y, FLUID_JUMP_OUT_Y[0],
            "LivingEntity.jumpOutOfFluid", "y with horizontal collision");
        check_double(player->entity.delta_movement.x, bits_of_double(0.05),
            "LivingEntity.jumpOutOfFluid", "x with horizontal collision");
        mc777_entity_set_delta_movement(player, mc777_vec3(0.05, -0.1, 0.07));
        player->entity.horizontal_collision = false;
        mc777_living_jump_out_of_fluid(player, 70.0);
        check_double(player->entity.delta_movement.y, FLUID_JUMP_OUT_Y[1],
            "LivingEntity.jumpOutOfFluid", "y without horizontal collision");

        for (size_t i = 0; i < sizeof FLUID_SWIM_AMOUNT_CASES / sizeof FLUID_SWIM_AMOUNT_CASES[0]; i++) {
            const FluidSwimAmountCase *c = &FLUID_SWIM_AMOUNT_CASES[i];
            char what[96];
            snprintf(what, sizeof what, "LivingEntity.updateSwimAmount(%.9g, pose %d)",
                (double)float_of_bits(c->start), (int)c->pose);
            player->entity.pose = c->pose;
            player->living.swim_amount = float_of_bits(c->start);
            mc777_living_update_swim_amount(player);
            check_float(player->living.swim_amount, c->result, what, "swimAmount");
            check_float(player->living.swim_amount_o, c->start, what, "swimAmountO");
        }
        player->entity.pose = (int32_t)MC777_POSE_STANDING;
        mc_local_player_destroy(player);
    }
    if (world != NULL) mc_world_destroy(world);
}

static void test_bubble_columns(void)
{
    McWorld *world = fluid_world(FLUID_BUBBLE_WORLD,
        sizeof FLUID_BUBBLE_WORLD / sizeof FLUID_BUBBLE_WORLD[0]);
    check_true(world != NULL, "BubbleColumnBlock.entityInside", "world built");
    if (world == NULL) return;
    for (size_t i = 0; i < sizeof FLUID_BUBBLE_CASES / sizeof FLUID_BUBBLE_CASES[0]; i++) {
        const FluidBubbleCase *c = &FLUID_BUBBLE_CASES[i];
        char what[128];
        snprintf(what, sizeof what,
            "BubbleColumnBlock.entityInside at (%d, %d, %d) mode %d, dy %.17g",
            (int)c->x, (int)c->y, (int)c->z, c->mode, double_of_bits(c->dy));
        McLocalPlayer *player = fluid_player(world);
        check_true(player != NULL, what, "player");
        if (player == NULL) continue;
        /* The oracle's player answers isLocalPlayer() like LocalPlayer, so
         * Entity.canSimulateMovement holds. */
        player->sim = (uint8_t)MC777_SIM_LOCAL_PLAYER;
        mc777_entity_set_pos(player, mc777_vec3((double)c->x + 0.5,
            (double)c->y + 0.2, (double)c->z + 0.5));
        mc777_entity_set_delta_movement(player, mc777_vec3(double_of_bits(c->dx),
            double_of_bits(c->dy), double_of_bits(c->dz)));
        if (c->mode == 2) player->player.abilities.flying = true;
        player->entity.fall_distance = 4.0;
        const Mc777BlockPos pos = mc777_block_pos(c->x, c->y, c->z);
        check_true(mc777_world_get_block_state(world, pos) == c->state, what,
            "state");
        mc777_fluid_block_entity_inside(player, c->state, pos, c->mode != 1);
        check_double(player->entity.delta_movement.x, c->result_x, what, "x");
        check_double(player->entity.delta_movement.y, c->result_y, what, "y");
        check_double(player->entity.delta_movement.z, c->result_z, what, "z");
        check_double(player->entity.fall_distance, c->fall_distance, what,
            "fallDistance");
        mc_local_player_destroy(player);
    }
    mc_world_destroy(world);
}

static void test_swimming(void)
{
    McWorld *world = fluid_world(FLUID_SWIM_WORLD,
        sizeof FLUID_SWIM_WORLD / sizeof FLUID_SWIM_WORLD[0]);
    check_true(world != NULL, "Player.updateSwimming", "world built");
    if (world == NULL) return;
    for (size_t i = 0; i < sizeof FLUID_SWIM_CASES / sizeof FLUID_SWIM_CASES[0]; i++) {
        const FluidSwimCase *c = &FLUID_SWIM_CASES[i];
        char what[96];
        snprintf(what, sizeof what, "Player.updateSwimming at x %d flags %d",
            (int)c->x, c->flags);
        McLocalPlayer *player = fluid_player(world);
        check_true(player != NULL, what, "player");
        if (player == NULL) continue;
        mc777_entity_set_pos(player, mc777_vec3((double)c->x + 0.5, 64.1, 800.5));
        (void)mc777_entity_update_fluid_interaction(player);
        (void)mc777_player_update_is_underwater(player);
        player->entity.was_eye_in_water = (c->flags & 8) != 0;
        if ((c->flags & 1) != 0) {
            mc777_entity_set_shared_flag(player, MC777_FLAG_SPRINTING, true);
        }
        if ((c->flags & 2) != 0) {
            mc777_entity_set_shared_flag(player, MC777_FLAG_SWIMMING, true);
        }
        if ((c->flags & 4) != 0) player->player.abilities.flying = true;
        mc777_entity_update_swimming(player);
        check_bool(mc777_entity_is_in_water(player), c->in_water, what,
            "isInWater");
        check_bool(mc777_entity_is_under_water(player), c->under_water, what,
            "isUnderWater");
        check_bool(mc777_entity_is_swimming(player), c->swimming, what,
            "isSwimming");
        check_bool(mc777_entity_get_shared_flag(player, MC777_FLAG_SWIMMING),
            c->swimming_flag, what, "swimming flag");
        mc_local_player_destroy(player);
    }
    mc_world_destroy(world);
}

static void test_entity_cases(void)
{
    for (size_t i = 0; i < sizeof FLUID_ENTITY_CASES / sizeof FLUID_ENTITY_CASES[0]; i++) {
        const FluidEntityCase *c = &FLUID_ENTITY_CASES[i];
        const char *what = c->name;
        McWorld *world = fluid_world(c->blocks, c->block_count);
        McLocalPlayer *player = world != NULL ? fluid_player(world) : NULL;
        check_true(player != NULL, what, "world and player");
        if (player == NULL) {
            if (world != NULL) mc_world_destroy(world);
            continue;
        }
        player->entity.first_tick = (c->flags & 32) != 0;
        mc777_entity_set_pos(player, mc777_vec3(double_of_bits(c->x),
            double_of_bits(c->y), double_of_bits(c->z)));
        mc777_entity_set_y_rot(player, float_of_bits(c->yaw));
        mc777_entity_set_delta_movement(player, mc777_vec3(double_of_bits(c->dx),
            double_of_bits(c->dy), double_of_bits(c->dz)));
        if ((c->flags & 1) != 0) {
            mc777_entity_set_shared_flag(player, MC777_FLAG_SPRINTING, true);
        }
        player->entity.on_ground = (c->flags & 2) != 0;
        if ((c->flags & 4) != 0) player->player.abilities.flying = true;
        if ((c->flags & 8) != 0) {
            check_true(mc_local_player_add_effect(player,
                "minecraft:dolphins_grace", 0, 200), what, "dolphins grace");
        }
        if ((c->flags & 16) != 0) {
            check_true(mc_local_player_add_effect(player,
                "minecraft:slow_falling", 0, 200), what, "slow falling");
        }
        check_true(mc_local_player_set_attribute_base(player,
            "minecraft:water_movement_efficiency",
            double_of_bits(c->water_efficiency)), what, "water efficiency");
        player->entity.fall_distance = 5.0;

        check_bool(mc777_entity_update_fluid_interaction(player), c->updated,
            what, "updateFluidInteraction");
        check_bool(mc777_entity_is_in_water(player), c->in_water, what,
            "isInWater");
        check_bool(mc777_entity_is_in_lava(player), c->in_lava, what,
            "isInLava");
        check_bool(mc777_entity_is_eye_in_fluid(player, MC777_FLUID_TAG_WATER),
            c->eye_in_water, what, "isEyeInFluid(water)");
        check_bool(mc777_entity_is_eye_in_fluid(player, MC777_FLUID_TAG_LAVA),
            c->eye_in_lava, what, "isEyeInFluid(lava)");
        check_double(mc777_entity_get_fluid_height(player, MC777_FLUID_TAG_WATER),
            c->water_height, what, "getFluidHeight(water)");
        check_double(mc777_entity_get_fluid_height(player, MC777_FLUID_TAG_LAVA),
            c->lava_height, what, "getFluidHeight(lava)");
        check_double(player->entity.fall_distance, c->fall_distance, what,
            "fallDistance");
        check_double(player->entity.delta_movement.x, c->current_x, what,
            "delta x after currents");
        check_double(player->entity.delta_movement.y, c->current_y, what,
            "delta y after currents");
        check_double(player->entity.delta_movement.z, c->current_z, what,
            "delta z after currents");
        check_bool(mc777_player_update_is_underwater(player), c->underwater,
            what, "updateIsUnderwater");
        check_bool(mc777_living_should_travel_in_fluid(player,
            mc777_world_get_block_state(world, player->entity.block_position)),
            c->should_travel, what, "shouldTravelInFluid");
        if (c->travel) {
            mc777_living_travel_in_fluid(player, mc777_vec3(
                (double)float_of_bits(c->input_x), (double)float_of_bits(c->input_y),
                (double)float_of_bits(c->input_z)));
        }
        check_double(player->entity.delta_movement.x, c->travel_x, what,
            "delta x after travel");
        check_double(player->entity.delta_movement.y, c->travel_y, what,
            "delta y after travel");
        check_double(player->entity.delta_movement.z, c->travel_z, what,
            "delta z after travel");
        mc_local_player_destroy(player);
        mc_world_destroy(world);
    }
}

int main(void)
{
    test_fluid_types();
    test_interaction_state();
    test_entity_predicates();

    const bool math = probe_math();
    const bool block_data = probe_block_data();
    const bool world = math && block_data && probe_world();
    const bool entity = world && probe_entity();
    const bool living = entity && probe_living();

    if (block_data) {
        test_inside_effects();
    } else {
        skip_group("FluidState.entityInside", "GENERATED-777 block data not available");
    }
    if (world) {
        test_flow();
    } else {
        skip_group("flow/height/shape", "MATH, GENERATED-777 or WORLD not available");
    }
    if (living) {
        test_falling_adjusted();
        test_bubble_columns();
        test_swimming();
        test_entity_cases();
    } else {
        skip_group("entity fluid physics", "MATH, GENERATED-777, WORLD, MOVE or TRAVEL not available");
    }

    if (failures != 0) {
        printf("FAIL medium fluid (%d of %d checks failed)\n", failures, checks);
        return 1;
    }
    printf("PASS medium fluid (%d checks, %d groups skipped)\n", checks,
        skipped_groups);
    return 0;
}

#endif /* MC_MEDIUM_AVAILABLE */
