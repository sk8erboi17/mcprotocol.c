/* MEDIUM move tests (Task 7, MOVE slot): Entity.move and the overrides
 * the 26.3 client player reaches (Player.maybeBackOffFromEdge,
 * Player.getBlockSpeedFactor, Player.makeStuckInBlock), Entity.collide with
 * step-up candidates, block and world border collision, fall distance and
 * landing (Block.fallOn variants), restitution (slime and bed bounce),
 * Entity.checkInsideBlocks with the per-block entityInside/stepOn hooks
 * (cobweb, sweet berry bush, powder snow, honey slide, fire, slime) and the
 * InsideBlockEffectApplier collector, plus the small Entity helpers (Java
 * float remainder in setXRot, getInputVector, the movement ring buffer).
 *
 * Every expected value was computed by running Mojang 26.3 code: a Player
 * whose isLocalPlayer() is true on a client-side Level with the vanilla data
 * pack loaded; each scenario places blocks, sets the player state with
 * snapTo, setDeltaMovement, setOnGround and the fields below, calls
 * Player.move(MoverType.SELF, delta) once (or twice around
 * Entity.applyEffectsFromBlocks) and records the resulting state. Doubles
 * and floats are written as hexadecimal literals and compared bit for bit.
 * No Mojang code is part of this file.
 *
 * The MOVE functions are static, so this file includes api.c. The Makefile
 * links api.c as well, so every public definition of this copy is renamed
 * below; the list follows tests/public_symbols.txt (a public symbol missing
 * here shows up as a duplicate-symbol link error).
 *
 * MOVE needs the MATH, GENERATED-777, WORLD and TRAVEL slots for collisions.
 * Each group probes the slots it needs and prints SKIP while one of them is
 * still a stub; the checks that need only MOVE always run.
 * MC_MOVE_REQUIRE_PHYSICS=1 turns every SKIP into a failure. */

#define mc776_play_serverbound_block_dig_decode   movetest_mc776_play_serverbound_block_dig_decode
#define mc776_play_serverbound_block_dig_encode   movetest_mc776_play_serverbound_block_dig_encode
#define mc776_play_serverbound_use_item_decode    movetest_mc776_play_serverbound_use_item_decode
#define mc776_play_serverbound_use_item_encode    movetest_mc776_play_serverbound_use_item_encode
#define mc_attribute_iterator_next                movetest_mc_attribute_iterator_next
#define mc_backend_name                           movetest_mc_backend_name
#define mc_block_change_iterator_next             movetest_mc_block_change_iterator_next
#define mc_canonical_header_init                  movetest_mc_canonical_header_init
#define mc_chunk_section_block_state              movetest_mc_chunk_section_block_state
#define mc_chunk_section_iterator_init            movetest_mc_chunk_section_iterator_init
#define mc_chunk_section_iterator_next            movetest_mc_chunk_section_iterator_next
#define mc_client_attack_entity                   movetest_mc_client_attack_entity
#define mc_client_backend                         movetest_mc_client_backend
#define mc_client_click_container_button          movetest_mc_client_click_container_button
#define mc_client_click_window                    movetest_mc_client_click_window
#define mc_client_close_window                    movetest_mc_client_close_window
#define mc_client_connect                         movetest_mc_client_connect
#define mc_client_connect_profile                 movetest_mc_client_connect_profile
#define mc_client_create                          movetest_mc_client_create
#define mc_client_destroy                         movetest_mc_client_destroy
#define mc_client_dig_block                       movetest_mc_client_dig_block
#define mc_client_disconnect                      movetest_mc_client_disconnect
#define mc_client_open                            movetest_mc_client_open
#define mc_client_place_block                     movetest_mc_client_place_block
#define mc_client_poll                            movetest_mc_client_poll
#define mc_client_protocol                        movetest_mc_client_protocol
#define mc_client_request_respawn                 movetest_mc_client_request_respawn
#define mc_client_run                             movetest_mc_client_run
#define mc_client_select_hotbar_slot              movetest_mc_client_select_hotbar_slot
#define mc_client_send                            movetest_mc_client_send
#define mc_client_send_batch                      movetest_mc_client_send_batch
#define mc_client_send_client_information         movetest_mc_client_send_client_information
#define mc_client_send_command                    movetest_mc_client_send_command
#define mc_client_send_entity_action              movetest_mc_client_send_entity_action
#define mc_client_send_named                      movetest_mc_client_send_named
#define mc_client_send_player_abilities           movetest_mc_client_send_player_abilities
#define mc_client_send_player_input               movetest_mc_client_send_player_input
#define mc_client_send_player_position            movetest_mc_client_send_player_position
#define mc_client_set_automatic_replies           movetest_mc_client_set_automatic_replies
#define mc_client_set_backend                     movetest_mc_client_set_backend
#define mc_client_set_compression                 movetest_mc_client_set_compression
#define mc_client_set_local_address               movetest_mc_client_set_local_address
#define mc_client_set_creative_slot               movetest_mc_client_set_creative_slot
#define mc_client_set_creative_slot_damage        movetest_mc_client_set_creative_slot_damage
#define mc_client_set_read_timeout                movetest_mc_client_set_read_timeout
#define mc_client_set_state                       movetest_mc_client_set_state
#define mc_client_set_stream_transforms           movetest_mc_client_set_stream_transforms
#define mc_client_shutdown_write                  movetest_mc_client_shutdown_write
#define mc_client_state                           movetest_mc_client_state
#define mc_client_swing_arm                       movetest_mc_client_swing_arm
#define mc_client_traffic                         movetest_mc_client_traffic
#define mc_client_use_item                        movetest_mc_client_use_item
#define mc_client_wait                            movetest_mc_client_wait
#define mc_client_wait_closed                     movetest_mc_client_wait_closed
#define mc_decode_canonical_action                movetest_mc_decode_canonical_action
#define mc_decode_canonical_block_change          movetest_mc_decode_canonical_block_change
#define mc_decode_canonical_inventory             movetest_mc_decode_canonical_inventory
#define mc_decode_canonical_movement              movetest_mc_decode_canonical_movement
#define mc_decode_packet                          movetest_mc_decode_packet
#define mc_entity_id_iterator_next                movetest_mc_entity_id_iterator_next
#define mc_entity_metadata_iterator               movetest_mc_entity_metadata_iterator
#define mc_entity_metadata_iterator_next          movetest_mc_entity_metadata_iterator_next
#define mc_entity_equipment_slot_supported        movetest_mc_entity_equipment_slot_supported
#define mc_error_clear                            movetest_mc_error_clear
#define mc_error_name                             movetest_mc_error_name
#define mc_item_component_iterator_next           movetest_mc_item_component_iterator_next
#define mc_item_components_iterator               movetest_mc_item_components_iterator
#define mc_item_iterator_next                     movetest_mc_item_iterator_next
#define mc_local_player_add_effect                movetest_mc_local_player_add_effect
#define mc_local_player_apply_packet              movetest_mc_local_player_apply_packet
#define mc_local_player_create                    movetest_mc_local_player_create
#define mc_local_player_destroy                   movetest_mc_local_player_destroy
#define mc_local_player_reset                     movetest_mc_local_player_reset
#define mc_local_player_set_abilities             movetest_mc_local_player_set_abilities
#define mc_local_player_set_attribute_base        movetest_mc_local_player_set_attribute_base
#define mc_local_player_set_game_mode             movetest_mc_local_player_set_game_mode
#define mc_local_player_set_option                movetest_mc_local_player_set_option
#define mc_local_player_state                     movetest_mc_local_player_state
#define mc_local_player_tick                      movetest_mc_local_player_tick
#define mc_local_player_tick_move                 movetest_mc_local_player_tick_move
#define mc_multi_block_change_iterator            movetest_mc_multi_block_change_iterator
#define mc_offline_uuid                           movetest_mc_offline_uuid
#define mc_packet_arm_animation                   movetest_mc_packet_arm_animation
#define mc_packet_at                              movetest_mc_packet_at
#define mc_packet_attack_entity                   movetest_mc_packet_attack_entity
#define mc_packet_block_dig                       movetest_mc_packet_block_dig
#define mc_packet_block_place                     movetest_mc_packet_block_place
#define mc_packet_bool                            movetest_mc_packet_bool
#define mc_packet_buffer_i32                      movetest_mc_packet_buffer_i32
#define mc_packet_buffer_varint                   movetest_mc_packet_buffer_varint
#define mc_packet_bytes                           movetest_mc_packet_bytes
#define mc_packet_client_information              movetest_mc_packet_client_information
#define mc_packet_close_window                    movetest_mc_packet_close_window
#define mc_packet_command                         movetest_mc_packet_command
#define mc_packet_container_button                movetest_mc_packet_container_button
#define mc_packet_count                           movetest_mc_packet_count
#define mc_packet_decoded_size                    movetest_mc_packet_decoded_size
#define mc_packet_double                          movetest_mc_packet_double
#define mc_packet_empty_window_click              movetest_mc_packet_empty_window_click
#define mc_packet_entity_action                   movetest_mc_packet_entity_action
#define mc_packet_family                          movetest_mc_packet_family
#define mc_packet_family_name                     movetest_mc_packet_family_name
#define mc_packet_float                           movetest_mc_packet_float
#define mc_packet_held_item_slot                  movetest_mc_packet_held_item_slot
#define mc_packet_i16                             movetest_mc_packet_i16
#define mc_packet_i32                             movetest_mc_packet_i32
#define mc_packet_i64                             movetest_mc_packet_i64
#define mc_packet_i8                              movetest_mc_packet_i8
#define mc_packet_id                              movetest_mc_packet_id
#define mc_packet_init                            movetest_mc_packet_init
#define mc_packet_name                            movetest_mc_packet_name
#define mc_packet_nbt                             movetest_mc_packet_nbt
#define mc_packet_plain_item                      movetest_mc_packet_plain_item
#define mc_packet_player_abilities                movetest_mc_packet_player_abilities
#define mc_packet_player_input                    movetest_mc_packet_player_input
#define mc_packet_player_position                 movetest_mc_packet_player_position
#define mc_packet_position                        movetest_mc_packet_position
#define mc_packet_respawn_request                 movetest_mc_packet_respawn_request
#define mc_packet_set_creative_slot               movetest_mc_packet_set_creative_slot
#define mc_packet_set_creative_slot_damage        movetest_mc_packet_set_creative_slot_damage
#define mc_packet_string                          movetest_mc_packet_string
#define mc_packet_string_n                        movetest_mc_packet_string_n
#define mc_packet_u16                             movetest_mc_packet_u16
#define mc_packet_u32                             movetest_mc_packet_u32
#define mc_packet_u64                             movetest_mc_packet_u64
#define mc_packet_u8                              movetest_mc_packet_u8
#define mc_packet_untrusted_component_item        movetest_mc_packet_untrusted_component_item
#define mc_packet_use_item                        movetest_mc_packet_use_item
#define mc_packet_uuid                            movetest_mc_packet_uuid
#define mc_packet_varint                          movetest_mc_packet_varint
#define mc_packet_varlong                         movetest_mc_packet_varlong
#define mc_packet_window_click                    movetest_mc_packet_window_click
#define mc_protocol_by_name                       movetest_mc_protocol_by_name
#define mc_protocol_features                      movetest_mc_protocol_features
#define mc_protocol_name                          movetest_mc_protocol_name
#define mc_protocol_supported                     movetest_mc_protocol_supported
#define mc_reader_block_change                    movetest_mc_reader_block_change
#define mc_reader_clientbound_block_event         movetest_mc_reader_clientbound_block_event
#define mc_reader_bool                            movetest_mc_reader_bool
#define mc_reader_buffer_i32                      movetest_mc_reader_buffer_i32
#define mc_reader_buffer_varint                   movetest_mc_reader_buffer_varint
#define mc_reader_bytes                           movetest_mc_reader_bytes
#define mc_reader_clientbound_entity_spawn        movetest_mc_reader_clientbound_entity_spawn
#define mc_reader_clientbound_object_spawn        movetest_mc_reader_clientbound_object_spawn
#define mc_reader_clientbound_world_particles     movetest_mc_reader_clientbound_world_particles
#define mc_reader_clientbound_entity_status       movetest_mc_reader_clientbound_entity_status
#define mc_reader_clientbound_entity_look         movetest_mc_reader_clientbound_entity_look
#define mc_reader_clientbound_entity_move         movetest_mc_reader_clientbound_entity_move
#define mc_reader_clientbound_entity_move_look    movetest_mc_reader_clientbound_entity_move_look
#define mc_reader_clientbound_join_game           movetest_mc_reader_clientbound_join_game
#define mc_reader_clientbound_living_entity_spawn movetest_mc_reader_clientbound_living_entity_spawn
#define mc_reader_clientbound_player_info         movetest_mc_reader_clientbound_player_info
#define mc_reader_clientbound_player_remove       movetest_mc_reader_clientbound_player_remove
#define mc_reader_clientbound_player_position     movetest_mc_reader_clientbound_player_position
#define mc_reader_clientbound_remove_entities     movetest_mc_reader_clientbound_remove_entities
#define mc_reader_clientbound_respawn             movetest_mc_reader_clientbound_respawn
#define mc_reader_clientbound_system_chat         movetest_mc_reader_clientbound_system_chat
#define mc_reader_clientbound_time_update         movetest_mc_reader_clientbound_time_update
#define mc_reader_container_content               movetest_mc_reader_container_content
#define mc_reader_container_data                  movetest_mc_reader_container_data
#define mc_reader_container_open                  movetest_mc_reader_container_open
#define mc_reader_double                          movetest_mc_reader_double
#define mc_reader_entity_equipment                movetest_mc_reader_entity_equipment
#define mc_reader_entity_hand_use_metadata        movetest_mc_reader_entity_hand_use_metadata
#define mc_reader_finish                          movetest_mc_reader_finish
#define mc_reader_float                           movetest_mc_reader_float
#define mc_reader_i16                             movetest_mc_reader_i16
#define mc_reader_i32                             movetest_mc_reader_i32
#define mc_reader_i64                             movetest_mc_reader_i64
#define mc_reader_i8                              movetest_mc_reader_i8
#define mc_reader_init                            movetest_mc_reader_init
#define mc_reader_init_mode                       movetest_mc_reader_init_mode
#define mc_reader_inventory_slot_update           movetest_mc_reader_inventory_slot_update
#define mc_reader_item_stack                      movetest_mc_reader_item_stack
#define mc_reader_nbt                             movetest_mc_reader_nbt
#define mc_reader_nbt_name                        movetest_mc_reader_nbt_name
#define mc_reader_nbt_value                       movetest_mc_reader_nbt_value
#define mc_reader_plain_item                      movetest_mc_reader_plain_item
#define mc_reader_position                        movetest_mc_reader_position
#define mc_reader_remaining                       movetest_mc_reader_remaining
#define mc_reader_scoreboard_display              movetest_mc_reader_scoreboard_display
#define mc_reader_scoreboard_objective            movetest_mc_reader_scoreboard_objective
#define mc_reader_scoreboard_reset                movetest_mc_reader_scoreboard_reset
#define mc_reader_scoreboard_score                movetest_mc_reader_scoreboard_score
#define mc_reader_skip                            movetest_mc_reader_skip
#define mc_reader_string                          movetest_mc_reader_string
#define mc_reader_string_bounded                  movetest_mc_reader_string_bounded
#define mc_reader_u16                             movetest_mc_reader_u16
#define mc_reader_u32                             movetest_mc_reader_u32
#define mc_reader_u64                             movetest_mc_reader_u64
#define mc_reader_u8                              movetest_mc_reader_u8
#define mc_reader_uuid                            movetest_mc_reader_uuid
#define mc_player_info_iterator                   movetest_mc_player_info_iterator
#define mc_player_info_iterator_next              movetest_mc_player_info_iterator_next
#define mc_player_remove_iterator                 movetest_mc_player_remove_iterator
#define mc_session_client                         movetest_mc_session_client
#define mc_session_connect                        movetest_mc_session_connect
#define mc_session_create                         movetest_mc_session_create
#define mc_session_destroy                        movetest_mc_session_destroy
#define mc_session_player                         movetest_mc_session_player
#define mc_session_poll                           movetest_mc_session_poll
#define mc_session_set_callbacks                  movetest_mc_session_set_callbacks
#define mc_session_tick                           movetest_mc_session_tick
#define mc_session_world                          movetest_mc_session_world
#define mc_uuid_iterator_next                     movetest_mc_uuid_iterator_next
#define mc_reader_varint                          movetest_mc_reader_varint
#define mc_reader_varlong                         movetest_mc_reader_varlong
#define mc_remove_entities_iterator               movetest_mc_remove_entities_iterator
#define mc_replay_reader_finish                   movetest_mc_replay_reader_finish
#define mc_replay_reader_init                     movetest_mc_replay_reader_init
#define mc_replay_reader_next                     movetest_mc_replay_reader_next
#define mc_server_accept                          movetest_mc_server_accept
#define mc_server_create                          movetest_mc_server_create
#define mc_server_destroy                         movetest_mc_server_destroy
#define mc_server_port                            movetest_mc_server_port
#define mc_status_ping                            movetest_mc_status_ping
#define mc_status_ping_nonce                      movetest_mc_status_ping_nonce
#define mc_stream_decoder_buffered_size           movetest_mc_stream_decoder_buffered_size
#define mc_stream_decoder_config_init             movetest_mc_stream_decoder_config_init
#define mc_stream_decoder_create                  movetest_mc_stream_decoder_create
#define mc_stream_decoder_destroy                 movetest_mc_stream_decoder_destroy
#define mc_stream_decoder_feed                    movetest_mc_stream_decoder_feed
#define mc_stream_decoder_finish                  movetest_mc_stream_decoder_finish
#define mc_stream_decoder_reset                   movetest_mc_stream_decoder_reset
#define mc_stream_decoder_retained_size           movetest_mc_stream_decoder_retained_size
#define mc_stream_decoder_set_compression         movetest_mc_stream_decoder_set_compression
#define mc_supported_protocols                    movetest_mc_supported_protocols
#define mc_time_update_iterator                   movetest_mc_time_update_iterator
#define mc_time_update_iterator_next              movetest_mc_time_update_iterator_next
#define mc_update_attributes_iterator             movetest_mc_update_attributes_iterator
#define mc_uuid_format                            movetest_mc_uuid_format
#define mc_uuid_parse                             movetest_mc_uuid_parse
#define mc_window_items_iterator                  movetest_mc_window_items_iterator
#define mc_world_apply_packet                     movetest_mc_world_apply_packet
#define mc_world_create                           movetest_mc_world_create
#define mc_world_destroy                          movetest_mc_world_destroy
#define mc_world_get_block                        movetest_mc_world_get_block
#define mc_world_set_block                        movetest_mc_world_set_block
#define mc_world_set_border                       movetest_mc_world_set_border
#define mc_world_set_prediction_sequence          movetest_mc_world_set_prediction_sequence
#include "api.c"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP medium move (MEDIUM unavailable on this target)");
    return 0;
}

#else

typedef struct {
    int32_t x, y, z, state;
} MoveTestBlock;

typedef struct {
    float max_step, skip;
    size_t count;
    float heights[12];
} MoveCandidateCase;

/* One Entity.move scenario: setup, the move calls, and the state Mojang
 * computed afterwards. */
typedef struct {
    const char *name;
    const MoveTestBlock *blocks;
    size_t block_count;
    int border;
    double border_x, border_z, border_size;
    double x, y, z;
    float yaw, pitch;
    double motion_x, motion_y, motion_z;
    int on_ground;
    double fall;
    int shift, flying, mayfly, no_physics, boots, frozen, fire;
    double stuck_x, stuck_y, stuck_z;
    double move_x, move_y, move_z;
    int apply_effects, second_move;
    double move2_x, move2_y, move2_z;
    /* expected */
    double x_after, y_after, z_after;
    double motion_x_after, motion_y_after, motion_z_after;
    double fall_after;
    int on_ground_after, horizontal_collision, vertical_collision, vertical_collision_below, minor_collision;
    float move_dist, fly_dist, next_step;
    int has_support;
    int32_t support_x, support_y, support_z;
    double stuck_x_after, stuck_y_after, stuck_z_after;
    int32_t frozen_after, fire_after;
    int in_powder_snow;
    float speed_factor, jump_factor;
    int32_t on_pos_x, on_pos_y, on_pos_z, below_x, below_y, below_z;
    int movements;
} MoveTestCase;

/* ---- expected values (26.3 Entity/Player code, see the header) ---- */
static const float move_frem_cases[][3] = {
    {0x1.728p8F, 0x1.68p8F, 0x1.5p3F},
    {-0x1.c2p8F, 0x1.68p8F, -0x1.68p6F},
    {0x1.68p9F, 0x1.68p8F, 0x0.0p0F},
    {-0x1.68p9F, 0x1.68p8F, -0x0.0p0F},
    {0x0.022d84p-126F, 0x1.68p8F, 0x0.022d84p-126F},
    {0x1.ff933cp127F, 0x1.68p8F, 0x1.cp7F},
    {-0x0.0p0F, 0x1.68p8F, -0x0.0p0F},
    {0x1.67fffep8F, 0x1.68p8F, 0x1.67fffep8F},
    {0x1.2d687ep20F, 0x1.68p8F, 0x1.ff8p6F},
    {-0x1.67fefap6F, 0x1.68p8F, -0x1.67fefap6F},
    {0x1.6p2F, -0x1.0p1F, 0x1.8p0F},
    {0x0.000002p-126F, 0x1.68p8F, 0x0.000002p-126F},
    {-0x1.dp2F, 0x1.0p-1F, -0x1.0p-2F},
    {0x0.15c73p-126F, 0x0.06888ep-126F, 0x0.022d86p-126F},
    {0x1.fffffep127F, 0x0.d9c7dcp-126F, 0x0.6b38bcp-126F},
    {0x1.edd2f2p6F, 0x1.f8f5c2p2F, 0x1.46c8c2p2F},
};

static const float move_x_rot_cases[][2] = {
    {0x1.9p7F, 0x1.68p6F},
    {-0x1.c2p8F, -0x1.68p6F},
    {0x1.66p6F, 0x1.66p6F},
    {0x1.c24p8F, 0x1.68p6F},
    {-0x1.68001ap6F, -0x1.68p6F},
    {0x1.68p9F, 0x0.0p0F},
    {-0x0.0p0F, -0x0.0p0F},
    {0x1.2a05f2p33F, 0x1.68p6F},
    {-0x1.2a05f2p33F, -0x1.68p6F},
    {0x1.678p8F, 0x1.68p6F},
    {-0x1.0e8p8F, -0x1.68p6F},
};

static const double move_input_vector_cases[][8] = {
    {0x0.0p0, 0x0.0p0, 0x1.0p0, 0x1.99999ap-4, 0x0.0p0,
     0x0.0p0, 0x0.0p0, 0x1.99999ap-4},
    {0x1.0p0, 0x0.0p0, 0x1.0p0, 0x1.47ae14p-6, 0x1.68p5,
     0x0.0p0, 0x0.0p0, 0x1.47ae13a1e9ce2p-6},
    {0x1.f5c28f5c28f5cp-1, 0x0.0p0, 0x1.f5c28f5c28f5cp-1, 0x1.99999ap-4, -0x1.e8p4,
     0x1.8c892289057b4p-4, 0x0.0p0, 0x1.9a3863b2223bep-6},
    {0x1.a36e2eb1c432dp-14, 0x0.0p0, 0x1.a36e2eb1c432dp-14, 0x1.99999ap-4, 0x1.4p3,
     0x0.0p0, 0x0.0p0, 0x0.0p0},
    {0x1.3333333333333p-2, 0x1.0p-1, -0x1.6666666666666p-1, 0x1.a9fbe8p-6, -0x1.ed999ap6,
     -0x1.3f4aeb59a280cp-6, 0x1.a9fbe8p-7, 0x1.cb9767bcfd79ap-9},
    {0x0.0p0, 0x0.0p0, 0x1.0p0, 0x1.99999ap-4, 0x1.312dp23,
     0x1.939ddb981aaap-4, 0x0.0p0, 0x1.170541df5aeap-6},
    {0x1.0p1, 0x0.0p0, 0x0.0p0, 0x1.47ae14p-6, 0x1.68p8,
     0x1.47ae14p-6, 0x0.0p0, 0x0.0p0},
    {-0x1.2d0e566666666p-2, 0x0.0p0, 0x1.f5c29p-1, 0x1.99999ap-4, 0x1.0fcp8,
     0x1.848e3713b5222p-4, 0x0.0p0, 0x1.033462e51f471p-5},
};

static const MoveTestBlock move_blocks_candidates[] = {
    {-2, 63, -2, 1}, {-1, 63, -2, 1}, {0, 63, -2, 1}, {1, 63, -2, 1},
    {2, 63, -2, 1}, {3, 63, -2, 1}, {-2, 63, -1, 1}, {-1, 63, -1, 1},
    {0, 63, -1, 1}, {1, 63, -1, 1}, {2, 63, -1, 1}, {3, 63, -1, 1},
    {-2, 63, 0, 1}, {-1, 63, 0, 1}, {0, 63, 0, 1}, {1, 63, 0, 1},
    {2, 63, 0, 1}, {3, 63, 0, 1}, {-2, 63, 1, 1}, {-1, 63, 1, 1},
    {0, 63, 1, 1}, {1, 63, 1, 1}, {2, 63, 1, 1}, {3, 63, 1, 1},
    {-2, 63, 2, 1}, {-1, 63, 2, 1}, {0, 63, 2, 1}, {1, 63, 2, 1},
    {2, 63, 2, 1}, {3, 63, 2, 1}, {1, 64, 0, 5534}, {1, 64, 1, 15180},
    {0, 64, 1, 11726}, {-1, 64, 0, 8668}
};
static const double move_candidate_box[6] = {-0x1.333333999999ap-1, 0x1.fffffac1d2ap5, 0x1.999998p-3, 0x1.999999ccccccdp0, 0x1.09999998p6, 0x1.999999ccccccdp0};
static const size_t move_candidate_collider_count = 10;
static const MoveCandidateCase move_candidate_cases[] = {
    {0x1.333334p-1F, 0x0.0p0F, 4, {0x1.0p-3F, 0x1.0p-2F, 0x1.8p-2F, 0x1.0p-1F}},
    {0x1.333334p-1F, 0x1.0p-1F, 4, {0x0.0p0F, 0x1.0p-3F, 0x1.0p-2F, 0x1.8p-2F}},
    {0x1.8p0F, -0x1.0p0F, 10, {0x0.0p0F, 0x1.0p-3F, 0x1.0p-2F, 0x1.8p-2F, 0x1.0p-1F, 0x1.4p-1F, 0x1.8p-1F, 0x1.cp-1F, 0x1.0p0F, 0x1.8p0F}},
};

static const MoveTestBlock move_blocks_flat_walk[] = {
    {-2, 63, -2, 1}, {-1, 63, -2, 1}, {0, 63, -2, 1}, {1, 63, -2, 1},
    {2, 63, -2, 1}, {3, 63, -2, 1}, {-2, 63, -1, 1}, {-1, 63, -1, 1},
    {0, 63, -1, 1}, {1, 63, -1, 1}, {2, 63, -1, 1}, {3, 63, -1, 1},
    {-2, 63, 0, 1}, {-1, 63, 0, 1}, {0, 63, 0, 1}, {1, 63, 0, 1},
    {2, 63, 0, 1}, {3, 63, 0, 1}, {-2, 63, 1, 1}, {-1, 63, 1, 1},
    {0, 63, 1, 1}, {1, 63, 1, 1}, {2, 63, 1, 1}, {3, 63, 1, 1},
    {-2, 63, 2, 1}, {-1, 63, 2, 1}, {0, 63, 2, 1}, {1, 63, 2, 1},
    {2, 63, 2, 1}, {3, 63, 2, 1}
};
static const MoveTestCase move_case_flat_walk = {
    "flat_walk", move_blocks_flat_walk, 30,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.999999999999ap-4, -0x1.41205c28f5c29p-4, 0x1.999999999999ap-5,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.999999999999ap-4, -0x1.41205c28f5c29p-4, 0x1.999999999999ap-5, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.3333333333333p-1, 0x1.0p6, 0x1.199999999999ap-1,
    0x1.999999999999ap-4, 0x0.0p0, 0x1.999999999999ap-5,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x1.12c49ep-4F, 0x1.12c49ep-4F, 0x1.0p0F,
    1, 0, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, 63, 0, 0, 63, 0, 1
};

static const MoveTestBlock move_blocks_stairs_step_up[] = {
    {-2, 63, -2, 1}, {-1, 63, -2, 1}, {0, 63, -2, 1}, {1, 63, -2, 1},
    {2, 63, -2, 1}, {3, 63, -2, 1}, {-2, 63, -1, 1}, {-1, 63, -1, 1},
    {0, 63, -1, 1}, {1, 63, -1, 1}, {2, 63, -1, 1}, {3, 63, -1, 1},
    {-2, 63, 0, 1}, {-1, 63, 0, 1}, {0, 63, 0, 1}, {1, 63, 0, 1},
    {2, 63, 0, 1}, {3, 63, 0, 1}, {-2, 63, 1, 1}, {-1, 63, 1, 1},
    {0, 63, 1, 1}, {1, 63, 1, 1}, {2, 63, 1, 1}, {3, 63, 1, 1},
    {-2, 63, 2, 1}, {-1, 63, 2, 1}, {0, 63, 2, 1}, {1, 63, 2, 1},
    {2, 63, 2, 1}, {3, 63, 2, 1}, {1, 64, 0, 5534}
};
static const MoveTestCase move_case_stairs_step_up = {
    "stairs_step_up", move_blocks_stairs_step_up, 31,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.999999999999ap-2, -0x1.41205c28f5c29p-4, 0x1.999999999999ap-4,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.999999999999ap-2, -0x1.41205c28f5c29p-4, 0x1.999999999999ap-4, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.ccccccccccccdp-1, 0x1.02p6, 0x1.3333333333333p-1,
    0x1.999999999999ap-2, 0x0.0p0, 0x1.999999999999ap-4,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x1.faa5b2p-3F, 0x1.8e2d3ep-2F, 0x1.0p0F,
    1, 1, 64, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    1, 64, 0, 1, 63, 0, 1
};

static const MoveTestBlock move_blocks_stairs_flat_dy[] = {
    {-2, 63, -2, 1}, {-1, 63, -2, 1}, {0, 63, -2, 1}, {1, 63, -2, 1},
    {2, 63, -2, 1}, {3, 63, -2, 1}, {-2, 63, -1, 1}, {-1, 63, -1, 1},
    {0, 63, -1, 1}, {1, 63, -1, 1}, {2, 63, -1, 1}, {3, 63, -1, 1},
    {-2, 63, 0, 1}, {-1, 63, 0, 1}, {0, 63, 0, 1}, {1, 63, 0, 1},
    {2, 63, 0, 1}, {3, 63, 0, 1}, {-2, 63, 1, 1}, {-1, 63, 1, 1},
    {0, 63, 1, 1}, {1, 63, 1, 1}, {2, 63, 1, 1}, {3, 63, 1, 1},
    {-2, 63, 2, 1}, {-1, 63, 2, 1}, {0, 63, 2, 1}, {1, 63, 2, 1},
    {2, 63, 2, 1}, {3, 63, 2, 1}, {1, 64, 0, 5534}
};
static const MoveTestCase move_case_stairs_flat_dy = {
    "stairs_flat_dy", move_blocks_stairs_flat_dy, 31,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.6666666666666p-2, 0x0.0p0, 0x0.0p0,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.6666666666666p-2, 0x0.0p0, 0x0.0p0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.b333333333333p-1, 0x1.02p6, 0x1.0p-1,
    0x1.6666666666666p-2, 0x0.0p0, 0x0.0p0,
    0x0.0p0, 0, 0, 1, 0, 0,
    0x1.ae147cp-3F, 0x1.76fc44p-2F, 0x1.0p0F,
    0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, 64, 0, 0, 63, 0, 1
};

static const MoveTestBlock move_blocks_stairs_blocked[] = {
    {-2, 63, -2, 1}, {-1, 63, -2, 1}, {0, 63, -2, 1}, {1, 63, -2, 1},
    {2, 63, -2, 1}, {3, 63, -2, 1}, {-2, 63, -1, 1}, {-1, 63, -1, 1},
    {0, 63, -1, 1}, {1, 63, -1, 1}, {2, 63, -1, 1}, {3, 63, -1, 1},
    {-2, 63, 0, 1}, {-1, 63, 0, 1}, {0, 63, 0, 1}, {1, 63, 0, 1},
    {2, 63, 0, 1}, {3, 63, 0, 1}, {-2, 63, 1, 1}, {-1, 63, 1, 1},
    {0, 63, 1, 1}, {1, 63, 1, 1}, {2, 63, 1, 1}, {3, 63, 1, 1},
    {-2, 63, 2, 1}, {-1, 63, 2, 1}, {0, 63, 2, 1}, {1, 63, 2, 1},
    {2, 63, 2, 1}, {3, 63, 2, 1}, {1, 64, 0, 5474}
};
static const MoveTestCase move_case_stairs_blocked = {
    "stairs_blocked", move_blocks_stairs_blocked, 31,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.999999999999ap-2, -0x1.41205c28f5c29p-4, 0x0.0p0,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.999999999999ap-2, -0x1.41205c28f5c29p-4, 0x0.0p0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.666666p-1, 0x1.0p6, 0x1.0p-1,
    -0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x0.0p0, 1, 1, 1, 1, 0,
    0x1.eb851ep-4F, 0x1.eb851ep-4F, 0x1.0p0F,
    1, 0, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, 63, 0, 0, 63, 0, 1
};

static const MoveTestBlock move_blocks_slab_step[] = {
    {-2, 63, -2, 1}, {-1, 63, -2, 1}, {0, 63, -2, 1}, {1, 63, -2, 1},
    {2, 63, -2, 1}, {3, 63, -2, 1}, {-2, 63, -1, 1}, {-1, 63, -1, 1},
    {0, 63, -1, 1}, {1, 63, -1, 1}, {2, 63, -1, 1}, {3, 63, -1, 1},
    {-2, 63, 0, 1}, {-1, 63, 0, 1}, {0, 63, 0, 1}, {1, 63, 0, 1},
    {2, 63, 0, 1}, {3, 63, 0, 1}, {-2, 63, 1, 1}, {-1, 63, 1, 1},
    {0, 63, 1, 1}, {1, 63, 1, 1}, {2, 63, 1, 1}, {3, 63, 1, 1},
    {-2, 63, 2, 1}, {-1, 63, 2, 1}, {0, 63, 2, 1}, {1, 63, 2, 1},
    {2, 63, 2, 1}, {3, 63, 2, 1}, {1, 64, 0, 15180}
};
static const MoveTestCase move_case_slab_step = {
    "slab_step", move_blocks_slab_step, 31,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.0p-1, -0x1.41205c28f5c29p-4, 0x0.0p0,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, -0x1.41205c28f5c29p-4, 0x0.0p0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.0p0, 0x1.02p6, 0x1.0p-1,
    0x1.0p-1, 0x0.0p0, 0x0.0p0,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x1.333334p-2F, 0x1.b27248p-2F, 0x1.0p0F,
    1, 1, 64, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    1, 64, 0, 1, 63, 0, 1
};

static const MoveTestBlock move_blocks_top_slab_ceiling[] = {
    {0, 66, 0, 15178}
};
static const MoveTestCase move_case_top_slab_ceiling = {
    "top_slab_ceiling", move_blocks_top_slab_ceiling, 1,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.019999999999ap6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x0.0p0, 0x1.ae147ae147ae1p-2, 0x0.0p0,
    0, 0x0.0p0, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x0.0p0, 0x1.ae147ae147ae1p-2, 0x0.0p0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.0p-1, 0x1.02ccccdp6, 0x1.0p-1,
    0x0.0p0, -0x0.0p0, 0x0.0p0,
    0x0.0p0, 0, 0, 1, 0, 0,
    0x0.0p0F, 0x1.70a3dcp-3F, 0x1.0p0F,
    0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, 64, 0, 0, 64, 0, 1
};

static const MoveTestBlock move_blocks_wall_post[] = {
    {-2, 63, -2, 1}, {-1, 63, -2, 1}, {0, 63, -2, 1}, {1, 63, -2, 1},
    {2, 63, -2, 1}, {3, 63, -2, 1}, {-2, 63, -1, 1}, {-1, 63, -1, 1},
    {0, 63, -1, 1}, {1, 63, -1, 1}, {2, 63, -1, 1}, {3, 63, -1, 1},
    {-2, 63, 0, 1}, {-1, 63, 0, 1}, {0, 63, 0, 1}, {1, 63, 0, 1},
    {2, 63, 0, 1}, {3, 63, 0, 1}, {-2, 63, 1, 1}, {-1, 63, 1, 1},
    {0, 63, 1, 1}, {1, 63, 1, 1}, {2, 63, 1, 1}, {3, 63, 1, 1},
    {-2, 63, 2, 1}, {-1, 63, 2, 1}, {0, 63, 2, 1}, {1, 63, 2, 1},
    {2, 63, 2, 1}, {3, 63, 2, 1}, {1, 64, 0, 11726}
};
static const MoveTestCase move_case_wall_post = {
    "wall_post", move_blocks_wall_post, 31,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.0p-1, -0x1.41205c28f5c29p-4, 0x1.3333333333333p-2,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, -0x1.41205c28f5c29p-4, 0x1.3333333333333p-2, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.e66666p-1, 0x1.0p6, 0x1.999999999999ap-1,
    -0x0.0p0, 0x0.0p0, 0x1.3333333333333p-2,
    0x0.0p0, 1, 1, 1, 1, 0,
    0x1.4c49ap-2F, 0x1.4c49ap-2F, 0x1.0p0F,
    1, 0, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, 63, 0, 0, 63, 0, 1
};

static const MoveTestBlock move_blocks_wall_sides[] = {
    {-2, 63, -2, 1}, {-1, 63, -2, 1}, {0, 63, -2, 1}, {1, 63, -2, 1},
    {2, 63, -2, 1}, {3, 63, -2, 1}, {-2, 63, -1, 1}, {-1, 63, -1, 1},
    {0, 63, -1, 1}, {1, 63, -1, 1}, {2, 63, -1, 1}, {3, 63, -1, 1},
    {-2, 63, 0, 1}, {-1, 63, 0, 1}, {0, 63, 0, 1}, {1, 63, 0, 1},
    {2, 63, 0, 1}, {3, 63, 0, 1}, {-2, 63, 1, 1}, {-1, 63, 1, 1},
    {0, 63, 1, 1}, {1, 63, 1, 1}, {2, 63, 1, 1}, {3, 63, 1, 1},
    {-2, 63, 2, 1}, {-1, 63, 2, 1}, {0, 63, 2, 1}, {1, 63, 2, 1},
    {2, 63, 2, 1}, {3, 63, 2, 1}, {0, 64, 1, 11841}
};
static const MoveTestCase move_case_wall_sides = {
    "wall_sides", move_blocks_wall_sides, 31,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0p6, 0x1.999999999999ap-2, 0x0.0p0F, 0x0.0p0F,
    0x1.999999999999ap-3, -0x1.41205c28f5c29p-4, 0x1.3333333333333p-1,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.999999999999ap-3, -0x1.41205c28f5c29p-4, 0x1.3333333333333p-1, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.6666666666666p-1, 0x1.0p6, 0x1.0p0,
    0x1.999999999999ap-3, 0x0.0p0, 0x1.3333333333333p-1,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x1.8494a8p-2F, 0x1.8494a8p-2F, 0x1.0p0F,
    1, 0, 63, 1,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, 63, 1, 0, 63, 1, 1
};

static const MoveTestBlock move_blocks_fence_diagonal[] = {
    {-2, 63, -2, 1}, {-1, 63, -2, 1}, {0, 63, -2, 1}, {1, 63, -2, 1},
    {2, 63, -2, 1}, {3, 63, -2, 1}, {-2, 63, -1, 1}, {-1, 63, -1, 1},
    {0, 63, -1, 1}, {1, 63, -1, 1}, {2, 63, -1, 1}, {3, 63, -1, 1},
    {-2, 63, 0, 1}, {-1, 63, 0, 1}, {0, 63, 0, 1}, {1, 63, 0, 1},
    {2, 63, 0, 1}, {3, 63, 0, 1}, {-2, 63, 1, 1}, {-1, 63, 1, 1},
    {0, 63, 1, 1}, {1, 63, 1, 1}, {2, 63, 1, 1}, {3, 63, 1, 1},
    {-2, 63, 2, 1}, {-1, 63, 2, 1}, {0, 63, 2, 1}, {1, 63, 2, 1},
    {2, 63, 2, 1}, {3, 63, 2, 1}, {1, 64, 1, 8666}
};
static const MoveTestCase move_case_fence_diagonal = {
    "fence_diagonal", move_blocks_fence_diagonal, 31,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.6666666666666p-1, -0x1.41205c28f5c29p-4, 0x1.6666666666666p-1,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.6666666666666p-1, -0x1.41205c28f5c29p-4, 0x1.6666666666666p-1, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.3333333333333p0, 0x1.0p6, 0x1.133333p0,
    0x1.6666666666666p-1, 0x0.0p0, -0x0.0p0,
    0x0.0p0, 1, 1, 1, 1, 0,
    0x1.164996p-1F, 0x1.164996p-1F, 0x1.0p0F,
    1, 1, 63, 1,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    1, 63, 1, 1, 63, 1, 1
};

static const MoveTestBlock move_blocks_sneak_edge_x[] = {
    {0, 63, 0, 1}
};
static const MoveTestCase move_case_sneak_edge_x = {
    "sneak_edge_x", move_blocks_sneak_edge_x, 1,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.ccccccccccccdp-1, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.0p-1, -0x1.41205c28f5c29p-4, 0x0.0p0,
    1, 0x0.0p0, 1, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, -0x1.41205c28f5c29p-4, 0x0.0p0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.4p0, 0x1.0p6, 0x1.0p-1,
    0x1.0p-1, 0x0.0p0, 0x0.0p0,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x0.0p0F, 0x0.0p0F, 0x1.0p0F,
    1, 0, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, 63, 0, 0, 63, 0, 1
};

static const MoveTestBlock move_blocks_sneak_edge_diag[] = {
    {0, 63, 0, 1}
};
static const MoveTestCase move_case_sneak_edge_diag = {
    "sneak_edge_diag", move_blocks_sneak_edge_diag, 1,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.b333333333333p-1, 0x1.0p6, 0x1.b333333333333p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.999999999999ap-2, -0x1.41205c28f5c29p-4, 0x1.3333333333333p-2,
    1, 0x0.0p0, 1, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.999999999999ap-2, -0x1.41205c28f5c29p-4, 0x1.3333333333333p-2, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.4p0, 0x1.0p6, 0x1.2666666666666p0,
    0x1.999999999999ap-2, 0x0.0p0, 0x1.3333333333333p-2,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x0.0p0F, 0x0.0p0F, 0x1.0p0F,
    1, 0, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, 63, 0, 0, 63, 0, 1
};

static const MoveTestBlock move_blocks_sneak_airborne[] = {
    {0, 63, 0, 1}
};
static const MoveTestCase move_case_sneak_airborne = {
    "sneak_airborne", move_blocks_sneak_airborne, 1,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.ccccccccccccdp-1, 0x1.0033333333333p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.3333333333333p-2, -0x1.41205c28f5c29p-4, -0x1.999999999999ap-3,
    0, 0x1.0p-1, 1, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.3333333333333p-2, -0x1.41205c28f5c29p-4, -0x1.999999999999ap-3, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.3333333333333p0, 0x1.0p6, 0x1.3333333333333p-2,
    0x1.3333333333333p-2, 0x0.0p0, -0x1.999999999999ap-3,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x0.0p0F, 0x0.0p0F, 0x1.0p0F,
    1, 0, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, 63, 0, 0, 63, 0, 1
};

static const MoveTestBlock move_blocks_sneak_flying[] = {
    {0, 63, 0, 1}
};
static const MoveTestCase move_case_sneak_flying = {
    "sneak_flying", move_blocks_sneak_flying, 1,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.ccccccccccccdp-1, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.0p-1, 0x0.0p0, 0x0.0p0,
    1, 0x0.0p0, 1, 1, 1, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x0.0p0, 0x0.0p0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.6666666666666p0, 0x1.0p6, 0x1.0p-1,
    0x1.0p-1, 0x0.0p0, 0x0.0p0,
    0x0.0p0, 0, 0, 0, 0, 0,
    0x0.0p0F, 0x0.0p0F, 0x1.0p0F,
    0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    1, 63, 0, 1, 63, 0, 1
};

static const MoveTestBlock move_blocks_border_x[] = {
    {2, 63, -1, 1}, {3, 63, -1, 1}, {4, 63, -1, 1}, {2, 63, 0, 1},
    {3, 63, 0, 1}, {4, 63, 0, 1}, {2, 63, 1, 1}, {3, 63, 1, 1},
    {4, 63, 1, 1}
};
static const MoveTestCase move_case_border_x = {
    "border_x", move_blocks_border_x, 9,
    1, 0x0.0p0, 0x0.0p0, 0x1.4p3,
    0x1.2666666666666p2, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.3333333333333p-2, -0x1.41205c28f5c29p-4, 0x1.999999999999ap-4,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.3333333333333p-2, -0x1.41205c28f5c29p-4, 0x1.999999999999ap-4, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.2ccccccp2, 0x1.0p6, 0x1.3333333333333p-1,
    -0x0.0p0, 0x0.0p0, 0x1.999999999999ap-4,
    0x0.0p0, 1, 1, 1, 1, 0,
    0x1.5b8eap-4F, 0x1.5b8eap-4F, 0x1.0p0F,
    1, 4, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    4, 63, 0, 4, 63, 0, 1
};

static const MoveTestBlock move_blocks_border_z_neg[] = {{0, 0, 0, -1}
};
static const MoveTestCase move_case_border_z_neg = {
    "border_z_neg", move_blocks_border_z_neg, 0,
    1, 0x1.92p6, -0x1.92p5, 0x1.48p4,
    0x1.9p6, 0x1.4p6, -0x1.e0ccccccccccdp5, 0x0.0p0F, 0x0.0p0F,
    0x1.999999999999ap-5, -0x1.999999999999ap-3, -0x1.0p-1,
    0, 0x1.4p0, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.999999999999ap-5, -0x1.999999999999ap-3, -0x1.0p-1, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.9033333333333p6, 0x1.3f33333333333p6, -0x1.e4ccccccccccdp5,
    0x1.999999999999ap-5, -0x1.999999999999ap-3, -0x1.0p-1,
    0x1.7333334p0, 0, 0, 0, 0, 0,
    0x1.34bb7p-2F, 0x1.4c49a2p-2F, 0x1.0p0F,
    0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    100, 79, -61, 100, 79, -61, 1
};

static const MoveTestBlock move_blocks_x_29999984[] = {
    {29999981, 63, -1, 1}, {29999982, 63, -1, 1}, {29999983, 63, -1, 1}, {29999981, 63, 0, 1},
    {29999982, 63, 0, 1}, {29999983, 63, 0, 1}, {29999981, 63, 1, 1}, {29999982, 63, 1, 1},
    {29999983, 63, 1, 1}
};
static const MoveTestCase move_case_x_29999984 = {
    "x_29999984", move_blocks_x_29999984, 9,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.c9c36f8p24, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.3333333333333p-1, -0x1.41205c28f5c29p-4, 0x0.0p0,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.3333333333333p-1, -0x1.41205c28f5c29p-4, 0x0.0p0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.c9c36fb33333p24, 0x1.0p6, 0x1.0p-1,
    -0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x0.0p0, 1, 1, 1, 1, 0,
    0x1.eb851ep-4F, 0x1.eb851ep-4F, 0x1.0p0F,
    1, 29999983, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    29999983, 63, 0, 29999983, 63, 0, 1
};

static const MoveTestBlock move_blocks_x_29999984_diag[] = {
    {29999981, 63, -1, 1}, {29999982, 63, -1, 1}, {29999983, 63, -1, 1}, {29999981, 63, 0, 1},
    {29999982, 63, 0, 1}, {29999983, 63, 0, 1}, {29999981, 63, 1, 1}, {29999982, 63, 1, 1},
    {29999983, 63, 1, 1}
};
static const MoveTestCase move_case_x_29999984_diag = {
    "x_29999984_diag", move_blocks_x_29999984_diag, 9,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.c9c36f999999ap24, 0x1.0p6, 0x1.3333333333333p-2, 0x0.0p0F, 0x0.0p0F,
    0x1.3333333333333p-2, -0x1.41205c28f5c29p-4, 0x1.0p-2,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.3333333333333p-2, -0x1.41205c28f5c29p-4, 0x1.0p-2, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.c9c36fb33333p24, 0x1.0p6, 0x1.199999999999ap-1,
    -0x0.0p0, 0x0.0p0, 0x1.0p-2,
    0x0.0p0, 1, 1, 1, 1, 0,
    0x1.4add52p-3F, 0x1.4add52p-3F, 0x1.0p0F,
    1, 29999983, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    29999983, 63, 0, 29999983, 63, 0, 1
};

static const MoveTestBlock move_blocks_below_min_y[] = {{0, 0, 0, -1}
};
static const MoveTestCase move_case_below_min_y = {
    "below_min_y", move_blocks_below_min_y, 0,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, -0x1.18p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x0.0p0, -0x1.8p1, 0x1.47ae147ae147bp-7,
    0, 0x1.4p3, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x0.0p0, -0x1.8p1, 0x1.47ae147ae147bp-7, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.0p-1, -0x1.24p6, 0x1.051eb851eb852p-1,
    0x0.0p0, -0x1.8p1, 0x1.47ae147ae147bp-7,
    0x1.ap3, 0, 0, 0, 0, 0,
    0x1.89374cp-8F, 0x1.cccd76p0F, 0x1.0p0F,
    0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, -74, 0, 0, -74, 0, 1
};

static const MoveTestBlock move_blocks_below_min_y_floor[] = {
    {-1, -64, -1, 1}, {0, -64, -1, 1}, {1, -64, -1, 1}, {-1, -64, 0, 1},
    {0, -64, 0, 1}, {1, -64, 0, 1}, {-1, -64, 1, 1}, {0, -64, 1, 1},
    {1, -64, 1, 1}
};
static const MoveTestCase move_case_below_min_y_floor = {
    "below_min_y_floor", move_blocks_below_min_y_floor, 9,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, -0x1.f99999999999ap5, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.999999999999ap-4, -0x1.8p0, 0x0.0p0,
    0, 0x1.0p2, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.999999999999ap-4, -0x1.8p0, 0x0.0p0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.3333333333333p-1, -0x1.02ccccccccccdp6, 0x1.0p-1,
    0x1.999999999999ap-4, -0x1.8p0, 0x0.0p0,
    0x1.6p2, 0, 0, 0, 0, 0,
    0x1.eb852p-5F, 0x1.cdd2a8p-1F, 0x1.0p0F,
    0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, -65, 0, 0, -66, 0, 1
};

static const MoveTestBlock move_blocks_build_ceiling[] = {
    {0, 319, 0, 1}
};
static const MoveTestCase move_case_build_ceiling = {
    "build_ceiling", move_blocks_build_ceiling, 1,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.4p8, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.999999999999ap-3, -0x1.41205c28f5c29p-4, 0x1.999999999999ap-4,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.999999999999ap-3, -0x1.41205c28f5c29p-4, 0x1.999999999999ap-4, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.6666666666666p-1, 0x1.4p8, 0x1.3333333333333p-1,
    0x1.999999999999ap-3, 0x0.0p0, 0x1.999999999999ap-4,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x1.12c49ep-3F, 0x1.12c49ep-3F, 0x1.0p0F,
    1, 0, 319, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, 319, 0, 0, 319, 0, 1
};

static const MoveTestBlock move_blocks_build_ceiling_jump[] = {
    {0, 319, 0, 1}, {1, 319, 0, 1}
};
static const MoveTestCase move_case_build_ceiling_jump = {
    "build_ceiling_jump", move_blocks_build_ceiling_jump, 2,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.4p8, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.3333333333333p-2, 0x1.ae147ae147ae1p-2, 0x0.0p0,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.3333333333333p-2, 0x1.ae147ae147ae1p-2, 0x0.0p0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.999999999999ap-1, 0x1.406b851eb851fp8, 0x1.0p-1,
    0x1.3333333333333p-2, 0x1.ae147ae147ae1p-2, 0x0.0p0,
    0x0.0p0, 0, 0, 0, 0, 0,
    0x1.70a3d8p-3F, 0x1.3d1dbap-2F, 0x1.0p0F,
    0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, 320, 0, 0, 319, 0, 1
};

static const MoveTestBlock move_blocks_land_hay[] = {
    {0, 63, 0, 14741}
};
static const MoveTestCase move_case_land_hay = {
    "land_hay", move_blocks_land_hay, 1,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0133333333333p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x0.0p0, -0x1.0p-1, 0x0.0p0,
    0, 0x1.4p2, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x0.0p0, -0x1.0p-1, 0x0.0p0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.0p-1, 0x1.0p6, 0x1.0p-1,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x0.0p0F, 0x1.70a3d8p-3F, 0x1.0p0F,
    1, 0, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, 63, 0, 0, 63, 0, 1
};

static const MoveTestBlock move_blocks_land_slime[] = {
    {0, 63, 0, 14379}
};
static const MoveTestCase move_case_land_slime = {
    "land_slime", move_blocks_land_slime, 1,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0133333333333p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.999999999999ap-4, -0x1.0p-1, 0x0.0p0,
    0, 0x1.4p2, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.999999999999ap-4, -0x1.0p-1, 0x0.0p0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.3333333333333p-1, 0x1.0p6, 0x1.0p-1,
    0x1.999999999999ap-4, 0x1.1535870068db6p-1, 0x0.0p0,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x1.eb852p-5F, 0x1.8494a8p-3F, 0x1.0p0F,
    1, 0, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, 63, 0, 0, 63, 0, 1
};

static const MoveTestBlock move_blocks_land_slime_shift[] = {
    {0, 63, 0, 14379}
};
static const MoveTestCase move_case_land_slime_shift = {
    "land_slime_shift", move_blocks_land_slime_shift, 1,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0133333333333p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.999999999999ap-4, -0x1.0p-1, 0x0.0p0,
    0, 0x1.4p2, 1, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.999999999999ap-4, -0x1.0p-1, 0x0.0p0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.3333333333333p-1, 0x1.0p6, 0x1.0p-1,
    0x1.999999999999ap-4, 0x0.0p0, 0x0.0p0,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x0.0p0F, 0x0.0p0F, 0x1.0p0F,
    1, 0, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, 63, 0, 0, 63, 0, 1
};

static const MoveTestBlock move_blocks_land_bed[] = {
    {0, 63, 0, 2033}
};
static const MoveTestCase move_case_land_bed = {
    "land_bed", move_blocks_land_bed, 1,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x0.0p0, -0x1.3333333333333p-1, 0x0.0p0,
    0, 0x1.8p1, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x0.0p0, -0x1.3333333333333p-1, 0x0.0p0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.0p-1, 0x1.fc8p5, 0x1.0p-1,
    0x0.0p0, 0x1.f23a074999999p-2, 0x0.0p0,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x0.0p0F, 0x1.0ccccep-2F, 0x1.0p0F,
    1, 0, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, 63, 0, 0, 63, 0, 1
};

static const MoveTestBlock move_blocks_land_honey[] = {
    {0, 63, 0, 25173}
};
static const MoveTestCase move_case_land_honey = {
    "land_honey", move_blocks_land_honey, 1,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.00ccccccccccdp6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.999999999999ap-5, -0x1.999999999999ap-2, 0x0.0p0,
    0, 0x1.8p2, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.999999999999ap-5, -0x1.999999999999ap-2, 0x0.0p0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.199999999999ap-1, 0x1.ff8p5, 0x1.0p-1,
    0x1.47ae14ccccccdp-6, 0x0.0p0, 0x0.0p0,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x1.eb852p-6F, 0x1.485bfcp-3F, 0x1.0p0F,
    1, 0, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.99999ap-2F, 0x1.0p-1F,
    0, 63, 0, 0, 63, 0, 1
};

static const MoveTestBlock move_blocks_soul_sand_walk[] = {
    {0, 63, 0, 8668}, {1, 63, 0, 8668}
};
static const MoveTestCase move_case_soul_sand_walk = {
    "soul_sand_walk", move_blocks_soul_sand_walk, 2,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.ffp5, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.999999999999ap-3, -0x1.41205c28f5c29p-4, 0x0.0p0,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.999999999999ap-3, -0x1.41205c28f5c29p-4, 0x0.0p0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.6666666666666p-1, 0x1.ffp5, 0x1.0p-1,
    0x1.47ae14ccccccdp-4, 0x0.0p0, 0x0.0p0,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x1.eb852p-4F, 0x1.eb852p-4F, 0x1.0p0F,
    1, 0, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.99999ap-2F, 0x1.0p0F,
    0, 63, 0, 0, 63, 0, 1
};

static const MoveTestBlock move_blocks_honey_slide[] = {
    {0, 64, 0, 25173}
};
static const MoveTestCase move_case_honey_slide = {
    "honey_slide", move_blocks_honey_slide, 1,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.3cccccccccccdp0, 0x1.00ccccccccccdp6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    -0x1.999999999999ap-4, -0x1.3333333333333p-2, 0x1.47ae147ae147bp-6,
    0, 0x1.0p1, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    -0x1.999999999999ap-4, -0x1.3333333333333p-2, 0x1.47ae147ae147bp-6, 1, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.3ccccdp0, 0x1.ff33333333334p5, 0x1.0a3d70a3d70a4p-1,
    0x0.0p0, -0x1.04ea4ae147ae1p-3, 0x1.21d34571e2cdep-8,
    0x0.0p0, 0, 1, 0, 0, 0,
    0x1.89374cp-7F, 0x1.717554p-3F, 0x1.0p0F,
    0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    1, 63, 0, 1, 63, 0, 0
};

static const MoveTestBlock move_blocks_cobweb[] = {
    {-2, 63, -2, 1}, {-1, 63, -2, 1}, {0, 63, -2, 1}, {1, 63, -2, 1},
    {2, 63, -2, 1}, {3, 63, -2, 1}, {-2, 63, -1, 1}, {-1, 63, -1, 1},
    {0, 63, -1, 1}, {1, 63, -1, 1}, {2, 63, -1, 1}, {3, 63, -1, 1},
    {-2, 63, 0, 1}, {-1, 63, 0, 1}, {0, 63, 0, 1}, {1, 63, 0, 1},
    {2, 63, 0, 1}, {3, 63, 0, 1}, {-2, 63, 1, 1}, {-1, 63, 1, 1},
    {0, 63, 1, 1}, {1, 63, 1, 1}, {2, 63, 1, 1}, {3, 63, 1, 1},
    {-2, 63, 2, 1}, {-1, 63, 2, 1}, {0, 63, 2, 1}, {1, 63, 2, 1},
    {2, 63, 2, 1}, {3, 63, 2, 1}, {1, 64, 0, 2362}
};
static const MoveTestCase move_case_cobweb = {
    "cobweb", move_blocks_cobweb, 31,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.3333333333333p-1, -0x1.41205c28f5c29p-4, 0x0.0p0,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.3333333333333p-1, -0x1.41205c28f5c29p-4, 0x0.0p0, 1, 1,
    0x1.3333333333333p-2, -0x1.41205c28f5c29p-4, 0x1.999999999999ap-4,
    /* expected */
    0x1.2cccccccccccdp0, 0x1.0p6, 0x1.0cccccccccccdp-1,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x1.a1366cp-2F, 0x1.a1366cp-2F, 0x1.0p0F,
    1, 1, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    1, 63, 0, 1, 63, 0, 1
};

static const MoveTestBlock move_blocks_sweet_berry[] = {
    {-2, 63, -2, 1}, {-1, 63, -2, 1}, {0, 63, -2, 1}, {1, 63, -2, 1},
    {2, 63, -2, 1}, {3, 63, -2, 1}, {-2, 63, -1, 1}, {-1, 63, -1, 1},
    {0, 63, -1, 1}, {1, 63, -1, 1}, {2, 63, -1, 1}, {3, 63, -1, 1},
    {-2, 63, 0, 1}, {-1, 63, 0, 1}, {0, 63, 0, 1}, {1, 63, 0, 1},
    {2, 63, 0, 1}, {3, 63, 0, 1}, {-2, 63, 1, 1}, {-1, 63, 1, 1},
    {0, 63, 1, 1}, {1, 63, 1, 1}, {2, 63, 1, 1}, {3, 63, 1, 1},
    {-2, 63, 2, 1}, {-1, 63, 2, 1}, {0, 63, 2, 1}, {1, 63, 2, 1},
    {2, 63, 2, 1}, {3, 63, 2, 1}, {1, 64, 0, 24298}
};
static const MoveTestCase move_case_sweet_berry = {
    "sweet_berry", move_blocks_sweet_berry, 31,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.3333333333333p-1, -0x1.41205c28f5c29p-4, 0x0.0p0,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.3333333333333p-1, -0x1.41205c28f5c29p-4, 0x0.0p0, 1, 1,
    0x1.3333333333333p-2, -0x1.41205c28f5c29p-4, 0x1.999999999999ap-4,
    /* expected */
    0x1.570a3d8p0, 0x1.0p6, 0x1.28f5c2999999ap-1,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x1.06094p-1F, 0x1.06094p-1F, 0x1.0p0F,
    1, 1, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    1, 63, 0, 1, 63, 0, 1
};

static const MoveTestBlock move_blocks_powder_snow[] = {
    {-2, 63, -2, 1}, {-1, 63, -2, 1}, {0, 63, -2, 1}, {1, 63, -2, 1},
    {2, 63, -2, 1}, {3, 63, -2, 1}, {-2, 63, -1, 1}, {-1, 63, -1, 1},
    {0, 63, -1, 1}, {1, 63, -1, 1}, {2, 63, -1, 1}, {3, 63, -1, 1},
    {-2, 63, 0, 1}, {-1, 63, 0, 1}, {0, 63, 0, 1}, {1, 63, 0, 1},
    {2, 63, 0, 1}, {3, 63, 0, 1}, {-2, 63, 1, 1}, {-1, 63, 1, 1},
    {0, 63, 1, 1}, {1, 63, 1, 1}, {2, 63, 1, 1}, {3, 63, 1, 1},
    {-2, 63, 2, 1}, {-1, 63, 2, 1}, {0, 63, 2, 1}, {1, 63, 2, 1},
    {2, 63, 2, 1}, {3, 63, 2, 1}, {0, 64, 0, 30519}, {1, 64, 0, 30519}
};
static const MoveTestCase move_case_powder_snow = {
    "powder_snow", move_blocks_powder_snow, 32,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.999999999999ap-4, -0x1.41205c28f5c29p-4, 0x0.0p0,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, 7,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.999999999999ap-4, -0x1.41205c28f5c29p-4, 0x0.0p0, 1, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.3333333333333p-1, 0x1.0p6, 0x1.0p-1,
    0x1.999999999999ap-4, 0x0.0p0, 0x0.0p0,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x1.eb852p-5F, 0x1.eb852p-5F, 0x1.0p0F,
    1, 0, 63, 0,
    0x1.ccccccp-1, 0x1.8p0, 0x1.ccccccp-1,
    1, 0, 1,
    0x1.0p0F, 0x1.0p0F,
    0, 63, 0, 0, 63, 0, 0
};

static const MoveTestBlock move_blocks_powder_snow_boots[] = {
    {-2, 63, -2, 1}, {-1, 63, -2, 1}, {0, 63, -2, 1}, {1, 63, -2, 1},
    {2, 63, -2, 1}, {3, 63, -2, 1}, {-2, 63, -1, 1}, {-1, 63, -1, 1},
    {0, 63, -1, 1}, {1, 63, -1, 1}, {2, 63, -1, 1}, {3, 63, -1, 1},
    {-2, 63, 0, 1}, {-1, 63, 0, 1}, {0, 63, 0, 1}, {1, 63, 0, 1},
    {2, 63, 0, 1}, {3, 63, 0, 1}, {-2, 63, 1, 1}, {-1, 63, 1, 1},
    {0, 63, 1, 1}, {1, 63, 1, 1}, {2, 63, 1, 1}, {3, 63, 1, 1},
    {-2, 63, 2, 1}, {-1, 63, 2, 1}, {0, 63, 2, 1}, {1, 63, 2, 1},
    {2, 63, 2, 1}, {3, 63, 2, 1}, {0, 64, 0, 30519}, {1, 64, 0, 30519}
};
static const MoveTestCase move_case_powder_snow_boots = {
    "powder_snow_boots", move_blocks_powder_snow_boots, 32,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.999999999999ap-4, -0x1.41205c28f5c29p-4, 0x0.0p0,
    1, 0x0.0p0, 0, 0, 0, 0, 1, 30, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.999999999999ap-4, -0x1.41205c28f5c29p-4, 0x0.0p0, 1, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.3333333333333p-1, 0x1.0p6, 0x1.0p-1,
    0x1.999999999999ap-4, 0x0.0p0, 0x0.0p0,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x1.eb852p-5F, 0x1.eb852p-5F, 0x1.0p0F,
    1, 0, 63, 0,
    0x1.ccccccp-1, 0x1.8p0, 0x1.ccccccp-1,
    30, 0, 1,
    0x1.0p0F, 0x1.0p0F,
    0, 63, 0, 0, 63, 0, 0
};

static const MoveTestBlock move_blocks_fire_walk[] = {
    {-2, 63, -2, 1}, {-1, 63, -2, 1}, {0, 63, -2, 1}, {1, 63, -2, 1},
    {2, 63, -2, 1}, {3, 63, -2, 1}, {-2, 63, -1, 1}, {-1, 63, -1, 1},
    {0, 63, -1, 1}, {1, 63, -1, 1}, {2, 63, -1, 1}, {3, 63, -1, 1},
    {-2, 63, 0, 1}, {-1, 63, 0, 1}, {0, 63, 0, 1}, {1, 63, 0, 1},
    {2, 63, 0, 1}, {3, 63, 0, 1}, {-2, 63, 1, 1}, {-1, 63, 1, 1},
    {0, 63, 1, 1}, {1, 63, 1, 1}, {2, 63, 1, 1}, {3, 63, 1, 1},
    {-2, 63, 2, 1}, {-1, 63, 2, 1}, {0, 63, 2, 1}, {1, 63, 2, 1},
    {2, 63, 2, 1}, {3, 63, 2, 1}, {1, 64, 0, 4962}
};
static const MoveTestCase move_case_fire_walk = {
    "fire_walk", move_blocks_fire_walk, 31,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.0p-1, -0x1.41205c28f5c29p-4, 0x0.0p0,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 12, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, -0x1.41205c28f5c29p-4, 0x0.0p0, 1, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.0p0, 0x1.0p6, 0x1.0p-1,
    0x1.0p-1, 0x0.0p0, 0x0.0p0,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x1.333334p-2F, 0x1.333334p-2F, 0x1.0p0F,
    1, 1, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 160, 0,
    0x1.0p0F, 0x1.0p0F,
    1, 63, 0, 1, 63, 0, 0
};

static const MoveTestBlock move_blocks_fire_immune_ticks[] = {
    {-2, 63, -2, 1}, {-1, 63, -2, 1}, {0, 63, -2, 1}, {1, 63, -2, 1},
    {2, 63, -2, 1}, {3, 63, -2, 1}, {-2, 63, -1, 1}, {-1, 63, -1, 1},
    {0, 63, -1, 1}, {1, 63, -1, 1}, {2, 63, -1, 1}, {3, 63, -1, 1},
    {-2, 63, 0, 1}, {-1, 63, 0, 1}, {0, 63, 0, 1}, {1, 63, 0, 1},
    {2, 63, 0, 1}, {3, 63, 0, 1}, {-2, 63, 1, 1}, {-1, 63, 1, 1},
    {0, 63, 1, 1}, {1, 63, 1, 1}, {2, 63, 1, 1}, {3, 63, 1, 1},
    {-2, 63, 2, 1}, {-1, 63, 2, 1}, {0, 63, 2, 1}, {1, 63, 2, 1},
    {2, 63, 2, 1}, {3, 63, 2, 1}, {1, 64, 0, 4962}
};
static const MoveTestCase move_case_fire_immune_ticks = {
    "fire_immune_ticks", move_blocks_fire_immune_ticks, 31,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.0p-1, -0x1.41205c28f5c29p-4, 0x0.0p0,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, -20,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, -0x1.41205c28f5c29p-4, 0x0.0p0, 1, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.0p0, 0x1.0p6, 0x1.0p-1,
    0x1.0p-1, 0x0.0p0, 0x0.0p0,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x1.333334p-2F, 0x1.333334p-2F, 0x1.0p0F,
    1, 1, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, -19, 0,
    0x1.0p0F, 0x1.0p0F,
    1, 63, 0, 1, 63, 0, 0
};

static const MoveTestBlock move_blocks_slime_step_on[] = {
    {0, 63, 0, 14379}, {1, 63, 0, 14379}
};
static const MoveTestCase move_case_slime_step_on = {
    "slime_step_on", move_blocks_slime_step_on, 2,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.999999999999ap-3, -0x1.41205c28f5c29p-4, 0x1.999999999999ap-4,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.999999999999ap-3, -0x1.41205c28f5c29p-4, 0x1.999999999999ap-4, 1, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.6666666666666p-1, 0x1.0p6, 0x1.3333333333333p-1,
    0x1.47ae147ae147cp-4, 0x0.0p0, 0x1.47ae147ae147cp-5,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x1.12c49ep-3F, 0x1.12c49ep-3F, 0x1.0p0F,
    1, 0, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, 63, 0, 0, 63, 0, 0
};

static const MoveTestBlock move_blocks_no_physics[] = {
    {-2, 63, -2, 1}, {-1, 63, -2, 1}, {0, 63, -2, 1}, {1, 63, -2, 1},
    {2, 63, -2, 1}, {3, 63, -2, 1}, {-2, 63, -1, 1}, {-1, 63, -1, 1},
    {0, 63, -1, 1}, {1, 63, -1, 1}, {2, 63, -1, 1}, {3, 63, -1, 1},
    {-2, 63, 0, 1}, {-1, 63, 0, 1}, {0, 63, 0, 1}, {1, 63, 0, 1},
    {2, 63, 0, 1}, {3, 63, 0, 1}, {-2, 63, 1, 1}, {-1, 63, 1, 1},
    {0, 63, 1, 1}, {1, 63, 1, 1}, {2, 63, 1, 1}, {3, 63, 1, 1},
    {-2, 63, 2, 1}, {-1, 63, 2, 1}, {0, 63, 2, 1}, {1, 63, 2, 1},
    {2, 63, 2, 1}, {3, 63, 2, 1}, {-2, 64, -2, 1}, {-1, 64, -2, 1},
    {0, 64, -2, 1}, {1, 64, -2, 1}, {2, 64, -2, 1}, {3, 64, -2, 1},
    {-2, 64, -1, 1}, {-1, 64, -1, 1}, {0, 64, -1, 1}, {1, 64, -1, 1},
    {2, 64, -1, 1}, {3, 64, -1, 1}, {-2, 64, 0, 1}, {-1, 64, 0, 1},
    {0, 64, 0, 1}, {1, 64, 0, 1}, {2, 64, 0, 1}, {3, 64, 0, 1},
    {-2, 64, 1, 1}, {-1, 64, 1, 1}, {0, 64, 1, 1}, {1, 64, 1, 1},
    {2, 64, 1, 1}, {3, 64, 1, 1}, {-2, 64, 2, 1}, {-1, 64, 2, 1},
    {0, 64, 2, 1}, {1, 64, 2, 1}, {2, 64, 2, 1}, {3, 64, 2, 1},
    {-2, 65, -2, 1}, {-1, 65, -2, 1}, {0, 65, -2, 1}, {1, 65, -2, 1},
    {2, 65, -2, 1}, {3, 65, -2, 1}, {-2, 65, -1, 1}, {-1, 65, -1, 1},
    {0, 65, -1, 1}, {1, 65, -1, 1}, {2, 65, -1, 1}, {3, 65, -1, 1},
    {-2, 65, 0, 1}, {-1, 65, 0, 1}, {0, 65, 0, 1}, {1, 65, 0, 1},
    {2, 65, 0, 1}, {3, 65, 0, 1}, {-2, 65, 1, 1}, {-1, 65, 1, 1},
    {0, 65, 1, 1}, {1, 65, 1, 1}, {2, 65, 1, 1}, {3, 65, 1, 1},
    {-2, 65, 2, 1}, {-1, 65, 2, 1}, {0, 65, 2, 1}, {1, 65, 2, 1},
    {2, 65, 2, 1}, {3, 65, 2, 1}
};
static const MoveTestCase move_case_no_physics = {
    "no_physics", move_blocks_no_physics, 90,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.3333333333333p-2, -0x1.999999999999ap-3, 0x1.999999999999ap-4,
    0, 0x0.0p0, 0, 0, 0, 1, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.3333333333333p-2, -0x1.999999999999ap-3, 0x1.999999999999ap-4, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.999999999999ap-1, 0x1.fe66666666666p5, 0x1.3333333333333p-1,
    0x1.3333333333333p-2, -0x1.999999999999ap-3, 0x1.999999999999ap-4,
    0x0.0p0, 0, 0, 0, 0, 0,
    0x0.0p0F, 0x0.0p0F, 0x1.0p0F,
    0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, 63, 0, 0, 63, 0, 0
};

static const MoveTestBlock move_blocks_stuck_preset[] = {
    {-2, 63, -2, 1}, {-1, 63, -2, 1}, {0, 63, -2, 1}, {1, 63, -2, 1},
    {2, 63, -2, 1}, {3, 63, -2, 1}, {-2, 63, -1, 1}, {-1, 63, -1, 1},
    {0, 63, -1, 1}, {1, 63, -1, 1}, {2, 63, -1, 1}, {3, 63, -1, 1},
    {-2, 63, 0, 1}, {-1, 63, 0, 1}, {0, 63, 0, 1}, {1, 63, 0, 1},
    {2, 63, 0, 1}, {3, 63, 0, 1}, {-2, 63, 1, 1}, {-1, 63, 1, 1},
    {0, 63, 1, 1}, {1, 63, 1, 1}, {2, 63, 1, 1}, {3, 63, 1, 1},
    {-2, 63, 2, 1}, {-1, 63, 2, 1}, {0, 63, 2, 1}, {1, 63, 2, 1},
    {2, 63, 2, 1}, {3, 63, 2, 1}
};
static const MoveTestCase move_case_stuck_preset = {
    "stuck_preset", move_blocks_stuck_preset, 30,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.3333333333333p-2, -0x1.41205c28f5c29p-4, 0x1.999999999999ap-3,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, 0,
    0x1.0p-2, 0x1.99999ap-5, 0x1.0p-2,
    0x1.3333333333333p-2, -0x1.41205c28f5c29p-4, 0x1.999999999999ap-3, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.2666666666666p-1, 0x1.0p6, 0x1.199999999999ap-1,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x1.bb0cd8p-5F, 0x1.bb0cd8p-5F, 0x1.0p0F,
    1, 0, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, 63, 0, 0, 63, 0, 1
};

static const MoveTestBlock move_blocks_vine_fall_reset[] = {
    {0, 63, 0, 10115}, {0, 60, 0, 1}
};
static const MoveTestCase move_case_vine_fall_reset = {
    "vine_fall_reset", move_blocks_vine_fall_reset, 2,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.02p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x0.0p0, -0x1.3333333333333p0, 0x0.0p0,
    0, 0x1.8p1, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x0.0p0, -0x1.3333333333333p0, 0x0.0p0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.0p-1, 0x1.fa66666666666p5, 0x1.0p-1,
    0x0.0p0, -0x1.3333333333333p0, 0x0.0p0,
    0x1.333334p0, 0, 0, 0, 0, 0,
    0x1.70a3d8p-1F, 0x1.70a3d8p-1F, 0x1.0p0F,
    0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, 63, 0, 0, 62, 0, 1
};

static const MoveTestBlock move_blocks_long_fall_no_reset[] = {
    {0, 60, 0, 1}
};
static const MoveTestCase move_case_long_fall_no_reset = {
    "long_fall_no_reset", move_blocks_long_fall_no_reset, 1,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.02p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x0.0p0, -0x1.3333333333333p0, 0x0.0p0,
    0, 0x1.8p1, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x0.0p0, -0x1.3333333333333p0, 0x0.0p0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.0p-1, 0x1.fa66666666666p5, 0x1.0p-1,
    0x0.0p0, -0x1.3333333333333p0, 0x0.0p0,
    0x1.0ccccdp2, 0, 0, 0, 0, 0,
    0x0.0p0F, 0x1.70a3d8p-1F, 0x1.0p0F,
    0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    0, 63, 0, 0, 62, 0, 1
};

static const MoveTestBlock move_blocks_step_counter[] = {
    {-2, 63, -2, 1}, {-1, 63, -2, 1}, {0, 63, -2, 1}, {1, 63, -2, 1},
    {2, 63, -2, 1}, {3, 63, -2, 1}, {-2, 63, -1, 1}, {-1, 63, -1, 1},
    {0, 63, -1, 1}, {1, 63, -1, 1}, {2, 63, -1, 1}, {3, 63, -1, 1},
    {-2, 63, 0, 1}, {-1, 63, 0, 1}, {0, 63, 0, 1}, {1, 63, 0, 1},
    {2, 63, 0, 1}, {3, 63, 0, 1}, {-2, 63, 1, 1}, {-1, 63, 1, 1},
    {0, 63, 1, 1}, {1, 63, 1, 1}, {2, 63, 1, 1}, {3, 63, 1, 1},
    {-2, 63, 2, 1}, {-1, 63, 2, 1}, {0, 63, 2, 1}, {1, 63, 2, 1},
    {2, 63, 2, 1}, {3, 63, 2, 1}
};
static const MoveTestCase move_case_step_counter = {
    "step_counter", move_blocks_step_counter, 30,
    0, 0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.0p-1, 0x1.0p6, 0x1.0p-1, 0x0.0p0F, 0x0.0p0F,
    0x1.ccccccccccccdp0, -0x1.41205c28f5c29p-4, 0x1.999999999999ap-2,
    1, 0x0.0p0, 0, 0, 0, 0, 0, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0x1.ccccccccccccdp0, -0x1.41205c28f5c29p-4, 0x1.999999999999ap-2, 0, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    /* expected */
    0x1.2666666666666p1, 0x1.0p6, 0x1.ccccccccccccdp-1,
    0x1.ccccccccccccdp0, 0x0.0p0, 0x1.999999999999ap-2,
    0x0.0p0, 1, 0, 1, 1, 0,
    0x1.1b3974p0F, 0x1.1b3974p0F, 0x1.0p1F,
    1, 2, 63, 0,
    0x0.0p0, 0x0.0p0, 0x0.0p0,
    0, 0, 0,
    0x1.0p0F, 0x1.0p0F,
    2, 63, 0, 2, 63, 0, 1
};

static const MoveTestCase *const move_cases[] = {
    &move_case_flat_walk,
    &move_case_stairs_step_up,
    &move_case_stairs_flat_dy,
    &move_case_stairs_blocked,
    &move_case_slab_step,
    &move_case_top_slab_ceiling,
    &move_case_wall_post,
    &move_case_wall_sides,
    &move_case_fence_diagonal,
    &move_case_sneak_edge_x,
    &move_case_sneak_edge_diag,
    &move_case_sneak_airborne,
    &move_case_sneak_flying,
    &move_case_border_x,
    &move_case_border_z_neg,
    &move_case_x_29999984,
    &move_case_x_29999984_diag,
    &move_case_below_min_y,
    &move_case_below_min_y_floor,
    &move_case_build_ceiling,
    &move_case_build_ceiling_jump,
    &move_case_land_hay,
    &move_case_land_slime,
    &move_case_land_slime_shift,
    &move_case_land_bed,
    &move_case_land_honey,
    &move_case_soul_sand_walk,
    &move_case_honey_slide,
    &move_case_cobweb,
    &move_case_sweet_berry,
    &move_case_powder_snow,
    &move_case_powder_snow_boots,
    &move_case_fire_walk,
    &move_case_fire_immune_ticks,
    &move_case_slime_step_on,
    &move_case_no_physics,
    &move_case_stuck_preset,
    &move_case_vine_fall_reset,
    &move_case_long_fall_no_reset,
    &move_case_step_counter,
};

/* ---- harness ---- */

static int move_checks;
static int move_failures;
static int move_skips;
static bool move_require_all;

static void move_fail(const char *group, const char *what)
{
    move_failures++;
    fprintf(stderr, "FAIL medium move: %s: %s\n", group, what);
}

static void move_check(bool ok, const char *group, const char *what)
{
    move_checks++;
    if (!ok) move_fail(group, what);
}

static uint64_t move_bits(double value)
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static uint32_t move_fbits(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static void move_check_double(double got, double want, const char *group, const char *what)
{
    move_checks++;
    if (move_bits(got) != move_bits(want)) {
        move_failures++;
        fprintf(stderr, "FAIL medium move: %s: %s = %a, expected %a\n", group, what, got, want);
    }
}

static void move_check_float(float got, float want, const char *group, const char *what)
{
    move_checks++;
    if (move_fbits(got) != move_fbits(want)) {
        move_failures++;
        fprintf(stderr, "FAIL medium move: %s: %s = %a, expected %a\n", group, what, (double)got,
            (double)want);
    }
}

static void move_check_int(long long got, long long want, const char *group, const char *what)
{
    move_checks++;
    if (got != want) {
        move_failures++;
        fprintf(stderr, "FAIL medium move: %s: %s = %lld, expected %lld\n", group, what, got, want);
    }
}

static void move_skip(const char *group, const char *reason)
{
    if (move_require_all) {
        move_fail(group, reason);
        return;
    }
    move_skips++;
    printf("SKIP medium move: %s (%s)\n", group, reason);
}

static Mc777Vec3 move_v(double x, double y, double z)
{
    Mc777Vec3 v;
    v.x = x;
    v.y = y;
    v.z = z;
    return v;
}

/* ---- dependency probes (other slots may still be stubs) ---- */

static bool move_math_ready(void)
{
    Mc777Vec3 v = move_v(1.0, 2.0, 2.0);
    Mc777Aabb box = mc777_aabb(1.0, 2.0, 3.0, 0.0, 0.0, 0.0);
    return mc777_mth_floor(-1.5) == -2 && mc777_mth_floor(2.0) == 2 && mc777_java_abs(-2.0) == 2.0
        && mc777_java_signum(-3.0) == -1.0 && mc777_vec3_length_sqr(v) == 9.0
        && mc777_vec3_length(v) == 3.0 && mc777_mth_cos(0.0) == 1.0F && mc777_mth_sin(0.0) == 0.0F
        && box.min_x == 0.0 && box.max_z == 3.0 && mc777_java_max(1.0, 2.0) == 2.0
        && mc777_java_min(1.0, 2.0) == 1.0;
}

static bool move_shapes_ready(void)
{
    Mc777Shape block;
    memset(&block, 0, sizeof(block));
    mc777_shape_block(&block);
    return mc777_shape_table_size() > 2U && mc777_shape_is_block_singleton(&block)
        && !mc777_shape_is_empty(&block) && mc777_shape_coord_count(&block, MC777_AXIS_Y) == 2
        && mc777_shape_get_coord(&block, MC777_AXIS_Y, 1) == 1.0;
}

static bool move_generated_ready(void)
{
    const Mc777BlockPhys *stone = mc777_block_phys(1);
    const char *name = mc777_block_name(1);
    return stone != NULL && stone->collision_shape == MC777_SHAPE_ID_BLOCK && name != NULL
        && strcmp(name, "minecraft:stone") == 0;
}

static McWorld *move_world(void)
{
    McError error;
    memset(&error, 0, sizeof(error));
    return mc_world_create(-64, 384, &error);
}

static bool move_world_ready(void)
{
    McError error;
    McWorld *world = move_world();
    bool ok;
    if (world == NULL) return false;
    memset(&error, 0, sizeof(error));
    ok = mc_world_set_block(world, 3, 70, -2, 1, &error) && mc_world_get_block(world, 3, 70, -2) == 1
        && mc777_world_get_block_state(world, mc777_block_pos(3, 70, -2)) == 1
        && mc777_world_get_block_state(world, mc777_block_pos(3, 71, -2)) == 0
        && mc777_world_min_y(world) == -64 && mc777_world_max_y(world) == 319;
    mc_world_destroy(world);
    return ok;
}

static bool move_travel_ready(McLocalPlayer *player)
{
    Mc777EntityDimensions dims = mc777_player_get_dimensions(player, (int32_t)MC777_POSE_STANDING);
    return mc777_entity_max_up_step(player) == 0.6F && mc777_living_is_alive(player)
        && mc777_living_get_attribute_value(player, MC777_ATTR_SAFE_FALL_DISTANCE) == 3.0
        && mc777_living_get_attribute_value(player, MC777_ATTR_FALL_DAMAGE_MULTIPLIER) == 1.0
        && mc777_living_get_attribute_value(player, MC777_ATTR_MOVEMENT_EFFICIENCY) == 0.0
        && mc777_living_get_attribute_value(player, MC777_ATTR_BOUNCINESS) == 0.0
        && mc777_living_get_effective_gravity(player) == 0.08 && mc777_entity_get_air_drag(player) == 0.98F
        && dims.width == 0.6F && dims.height == 1.8F && !mc777_player_is_spectator(player);
}

/* ---- checks that only need the MOVE slot ---- */

static void move_test_frem(void)
{
    size_t i;
    char what[64];
    for (i = 0; i < sizeof(move_frem_cases) / sizeof(move_frem_cases[0]); i++) {
        snprintf(what, sizeof(what), "case %zu", i);
        move_check_float(mc777_move_java_frem(move_frem_cases[i][0], move_frem_cases[i][1]),
            move_frem_cases[i][2], "Java float remainder", what);
    }
    move_check(isnan(mc777_move_java_frem(INFINITY, 360.0F)), "Java float remainder", "inf % 360 is NaN");
    move_check(isnan(mc777_move_java_frem(5.0F, 0.0F)), "Java float remainder", "5 % 0 is NaN");
    move_check(isnan(mc777_move_java_frem(NAN, 360.0F)), "Java float remainder", "NaN % 360 is NaN");
    move_check(isnan(mc777_move_java_frem(5.0F, NAN)), "Java float remainder", "5 % NaN is NaN");
    move_check_float(mc777_move_java_frem(5.0F, INFINITY), 5.0F, "Java float remainder", "5 % inf");
    move_check_float(mc777_move_java_frem(-5.0F, -INFINITY), -5.0F, "Java float remainder", "-5 % -inf");
    move_check_float(mc777_move_java_clampf(-0.0F, -90.0F, 90.0F), -0.0F, "Math.clamp(float)", "-0");
    move_check_float(mc777_move_java_clampf(91.0F, -90.0F, 90.0F), 90.0F, "Math.clamp(float)", "above");
    move_check_float(mc777_move_java_clampf(-91.0F, -90.0F, 90.0F), -90.0F, "Math.clamp(float)", "below");
}

static void move_test_rotation(void)
{
    McLocalPlayer player;
    size_t i;
    char what[64];
    memset(&player, 0, sizeof(player));
    for (i = 0; i < sizeof(move_x_rot_cases) / sizeof(move_x_rot_cases[0]); i++) {
        mc777_entity_set_x_rot(&player, 12.5F);
        mc777_entity_set_x_rot(&player, move_x_rot_cases[i][0]);
        snprintf(what, sizeof(what), "setXRot case %zu", i);
        move_check_float(player.entity.x_rot, move_x_rot_cases[i][1], "Entity.setXRot", what);
    }
    mc777_entity_set_x_rot(&player, 33.0F);
    mc777_entity_set_x_rot(&player, NAN);
    move_check_float(player.entity.x_rot, 33.0F, "Entity.setXRot", "NaN ignored");
    mc777_entity_set_x_rot(&player, -INFINITY);
    move_check_float(player.entity.x_rot, 33.0F, "Entity.setXRot", "infinity ignored");
    mc777_entity_set_y_rot(&player, 1234.5F);
    mc777_entity_set_y_rot(&player, INFINITY);
    move_check_float(player.entity.y_rot, 1234.5F, "Entity.setYRot", "infinity ignored");
    player.entity.position = move_v(1.0, 2.0, 3.0);
    mc777_entity_set_old_pos_and_rot(&player);
    move_check(player.entity.xo == 1.0 && player.entity.x_old == 1.0 && player.entity.zo == 3.0
            && player.entity.z_old == 3.0 && player.entity.y_rot_o == 1234.5F
            && player.entity.x_rot_o == 33.0F,
        "Entity.setOldPosAndRot", "copies position and rotation");
}

static void move_test_flags_and_motion(void)
{
    McLocalPlayer player;
    memset(&player, 0, sizeof(player));
    player.sim = (uint8_t)MC777_SIM_PLAYER;
    mc777_entity_set_shared_flag(&player, MC777_FLAG_SPRINTING, true);
    mc777_entity_set_shift_key_down(&player, true);
    mc777_entity_set_shared_flag(&player, MC777_FLAG_FALL_FLYING, true);
    move_check_int(player.entity.shared_flags, 0x8A, "Entity.setSharedFlag", "bits 1, 3, 7");
    move_check(mc777_entity_is_shift_key_down(&player) && mc777_entity_is_stepping_carefully(&player)
            && mc777_entity_is_suppressing_bounce(&player) && mc777_entity_is_sprinting(&player),
        "Entity flags", "shift and sprint read back");
    mc777_entity_set_shift_key_down(&player, false);
    mc777_entity_set_shared_flag(&player, 8, true);
    mc777_entity_set_shared_flag(&player, -1, true);
    move_check_int(player.entity.shared_flags, 0x88, "Entity.setSharedFlag", "clear bit 1, ignore 8 and -1");
    move_check(!mc777_entity_get_shared_flag(&player, 8) && !mc777_entity_is_shift_key_down(&player),
        "Entity.getSharedFlag", "out of range and cleared flags");
    player.entity.pose = (int32_t)MC777_POSE_CROUCHING;
    move_check(mc777_entity_is_crouching(&player) && mc777_entity_has_pose(&player, (int32_t)MC777_POSE_CROUCHING),
        "Entity.isCrouching", "pose CROUCHING");

    mc777_entity_set_delta_movement(&player, move_v(0.25, -0.5, 1.0));
    mc777_entity_set_delta_movement(&player, move_v((double)NAN, 0.0, 0.0));
    mc777_entity_add_delta_movement(&player, move_v(0.0, (double)INFINITY, 0.0));
    mc777_entity_push(&player, 0.0, 0.0, (double)NAN);
    move_check(player.entity.delta_movement.x == 0.25 && player.entity.delta_movement.y == -0.5
            && player.entity.delta_movement.z == 1.0,
        "Entity.setDeltaMovement", "non-finite updates ignored");
    mc777_entity_add_delta_movement(&player, move_v(0.5, 0.25, -1.0));
    mc777_entity_push(&player, 0.25, 0.25, 0.5);
    move_check(player.entity.delta_movement.x == 1.0 && player.entity.delta_movement.y == 0.0
            && player.entity.delta_movement.z == 0.5,
        "Entity.addDeltaMovement/push", "sums");
}

static Mc777Movement move_movement(double from, double to)
{
    Mc777Movement movement;
    memset(&movement, 0, sizeof(movement));
    movement.from = move_v(from, 0.0, 0.0);
    movement.to = move_v(to, 0.0, 0.0);
    movement.has_axis_dependent_original_movement = true;
    movement.axis_dependent_original_movement = move_v(to - from, 0.0, 0.0);
    return movement;
}

static const Mc777Movement *move_ring_at(const McLocalPlayer *player, uint32_t index)
{
    return &player->entity.movement_this_tick[(player->entity.movement_this_tick_head + index)
        % MC777_MAX_MOVEMENTS_THIS_TICK];
}

static void move_test_movement_ring(void)
{
    McLocalPlayer player;
    uint32_t i;
    const Mc777Movement *first;
    memset(&player, 0, sizeof(player));
    for (i = 0; i < 100U; i++) mc777_entity_add_movement_this_tick(&player, move_movement((double)i, (double)(i + 1U)));
    move_check_int(player.entity.movement_this_tick_count, 100, "Entity.addMovementThisTick", "100 kept");
    mc777_entity_add_movement_this_tick(&player, move_movement(100.0, 101.0));
    first = move_ring_at(&player, 0U);
    move_check_int(player.entity.movement_this_tick_count, 100, "Entity.addMovementThisTick", "still 100");
    move_check(first->from.x == 0.0 && first->to.x == 2.0 && !first->has_axis_dependent_original_movement,
        "Entity.addMovementThisTick", "first two merged without axis movement");
    move_check(move_ring_at(&player, 1U)->from.x == 2.0 && move_ring_at(&player, 99U)->from.x == 100.0
            && move_ring_at(&player, 99U)->has_axis_dependent_original_movement,
        "Entity.addMovementThisTick", "order kept");
    mc777_entity_add_movement_this_tick(&player, move_movement(101.0, 102.0));
    first = move_ring_at(&player, 0U);
    move_check(first->from.x == 0.0 && first->to.x == 3.0 && move_ring_at(&player, 1U)->from.x == 3.0
            && move_ring_at(&player, 99U)->to.x == 102.0,
        "Entity.addMovementThisTick", "merges again");
    mc777_entity_remove_latest_movement_recording(&player);
    move_check(player.entity.movement_this_tick_count == 99U && move_ring_at(&player, 98U)->to.x == 101.0,
        "Entity.removeLatestMovementRecording", "drops the last");
    mc777_entity_clear_movement_this_tick(&player);
    mc777_entity_remove_latest_movement_recording(&player);
    move_check_int(player.entity.movement_this_tick_count, 0, "Entity.clearMovementThisTick", "empty");
}

static void move_test_stuck_and_collector(void)
{
    McLocalPlayer player;
    memset(&player, 0, sizeof(player));
    player.entity.fall_distance = 5.0;
    player.living.current_impulse_context_reset_grace_time = 0;
    player.living.has_current_impulse_impact_pos = true;
    mc777_entity_make_stuck_in_block(&player, 2362, move_v(0.25, (double)0.05F, 0.25));
    move_check(player.entity.fall_distance == 0.0 && player.entity.stuck_speed_multiplier.y == (double)0.05F
            && !player.living.has_current_impulse_impact_pos,
        "Player.makeStuckInBlock", "walking: stuck, fall reset, impulse reset");
    player.entity.fall_distance = 5.0;
    player.player.abilities.flying = true;
    player.living.current_impulse_context_reset_grace_time = 3;
    player.living.has_current_impulse_impact_pos = true;
    mc777_entity_make_stuck_in_block(&player, 2362, move_v(0.5, 0.5, 0.5));
    move_check(player.entity.fall_distance == 5.0 && player.entity.stuck_speed_multiplier.x == 0.25
            && player.living.has_current_impulse_impact_pos,
        "Player.makeStuckInBlock", "flying: unchanged, grace kept");

    mc777_move_queue_inside_effect(&player, MC777_MOVE_EFFECT_EXTINGUISH);
    mc777_move_queue_inside_effect(&player, MC777_MOVE_EFFECT_FREEZE);
    mc777_move_queue_inside_effect(&player, MC777_MOVE_EFFECT_FREEZE);
    move_check_int(player.entity.inside_effects, 0x11, "StepBasedCollector.apply", "set semantics");

    move_check(mc777_move_float_compare(-0.0F, 0.0F) < 0 && mc777_move_float_compare(0.0F, -0.0F) > 0
            && mc777_move_float_compare(NAN, 1.0F) > 0 && mc777_move_float_compare(1.0F, NAN) < 0
            && mc777_move_float_compare(NAN, NAN) == 0 && mc777_move_float_compare(0.5F, 0.5F) == 0,
        "Float.compare", "ordering");
    {
        Mc777Vec3 to = mc777_move_vec3_relative_positive(move_v(1.0, 2.0, 3.0), MC777_AXIS_Z, -0.75);
        move_check(to.x == 1.0 && to.y == 2.0 && to.z == 2.25, "Vec3.relative", "positive axis");
    }
}

static void move_test_init(void)
{
    McLocalPlayer player;
    size_t i;
    bool fresh = true;
    memset(&player, 0, sizeof(player));
    move_check(mc777_entity_init(&player), "Entity.<init>", "allocates");
    move_check(player.entity.next_step == 1.0F && player.entity.dimensions.width == 0.6F
            && player.entity.dimensions.height == 1.8F && player.entity.eye_height == 1.62F
            && player.entity.in_block_state == -1 && player.entity.first_tick
            && player.entity.pose == (int32_t)MC777_POSE_STANDING && player.entity.visited_blocks != NULL,
        "Entity.<init>", "defaults");
    for (i = 0; i < 40U; i++) {
        if (!mc777_move_visited_add(&player, (int64_t)i * 7)) fresh = false;
    }
    move_check(fresh && !mc777_move_visited_add(&player, 14) && !mc777_move_visited_add(&player, 273)
            && player.entity.visited_blocks_count == 40U,
        "LongOpenHashSet.add", "visited blocks");
    mc777_entity_free(&player);
    move_check(player.entity.visited_blocks == NULL, "Entity free", "releases");
}

/* ---- checks that need MATH ---- */

static void move_test_input_vector(void)
{
    size_t i;
    char what[64];
    for (i = 0; i < sizeof(move_input_vector_cases) / sizeof(move_input_vector_cases[0]); i++) {
        const double *c = move_input_vector_cases[i];
        Mc777Vec3 got = mc777_entity_get_input_vector(move_v(c[0], c[1], c[2]), (float)c[3], (float)c[4]);
        snprintf(what, sizeof(what), "case %zu x", i);
        move_check_double(got.x, c[5], "Entity.getInputVector", what);
        snprintf(what, sizeof(what), "case %zu y", i);
        move_check_double(got.y, c[6], "Entity.getInputVector", what);
        snprintf(what, sizeof(what), "case %zu z", i);
        move_check_double(got.z, c[7], "Entity.getInputVector", what);
    }
}

/* ---- checks that need MATH, GENERATED, WORLD and TRAVEL ---- */

static McLocalPlayer *move_player(McWorld *world, const MoveTestBlock *blocks, size_t count)
{
    McError error;
    McLocalPlayer *player;
    size_t i;
    memset(&error, 0, sizeof(error));
    for (i = 0; i < count; i++) {
        if (!mc_world_set_block(world, blocks[i].x, blocks[i].y, blocks[i].z, blocks[i].state, &error)) return NULL;
    }
    player = mc_local_player_create(world, &error);
    if (player != NULL) player->sim = (uint8_t)MC777_SIM_PLAYER; /* O1 Player, no LocalPlayer overrides */
    return player;
}

static void move_test_candidates(void)
{
    McWorld *world = move_world();
    McLocalPlayer *player;
    Mc777ShapeList colliders;
    Mc777Aabb box;
    size_t i, k;
    char what[64];
    if (world == NULL) {
        move_fail("candidates", "world");
        return;
    }
    player = move_player(world, move_blocks_candidates, sizeof(move_blocks_candidates) / sizeof(move_blocks_candidates[0]));
    if (player == NULL) {
        move_fail("candidates", "player");
        mc_world_destroy(world);
        return;
    }
    mc777_entity_snap_to(player, 0.5, 64.0, 0.5, 0.0F, 0.0F);
    mc777_entity_set_on_ground(player, true);
    box = mc777_aabb(move_candidate_box[0], move_candidate_box[1], move_candidate_box[2], move_candidate_box[3],
        move_candidate_box[4], move_candidate_box[5]);
    memset(&colliders, 0, sizeof(colliders));
    move_check(mc777_entity_collect_colliders(player, NULL, box, false, &colliders), "Entity.collectColliders", "ok");
    move_check_int((long long)colliders.count, (long long)move_candidate_collider_count, "Entity.collectColliders", "count");
    for (k = 0; k < sizeof(move_candidate_cases) / sizeof(move_candidate_cases[0]); k++) {
        const MoveCandidateCase *c = &move_candidate_cases[k];
        float heights[MC777_MAX_STEP_UP_CANDIDATES];
        size_t count = mc777_entity_collect_candidate_step_up_heights(player->entity.bb, &colliders, c->max_step,
            c->skip, heights, MC777_MAX_STEP_UP_CANDIDATES);
        snprintf(what, sizeof(what), "case %zu count", k);
        move_check_int((long long)count, (long long)c->count, "Entity.collectCandidateStepUpHeights", what);
        for (i = 0; i < count && i < c->count; i++) {
            snprintf(what, sizeof(what), "case %zu height %zu", k, i);
            move_check_float(heights[i], c->heights[i], "Entity.collectCandidateStepUpHeights", what);
        }
    }
    mc777_shape_list_free(&colliders);
    mc_local_player_destroy(player);
    mc_world_destroy(world);
}

static void move_run_case(const MoveTestCase *c)
{
    McWorld *world = move_world();
    McLocalPlayer *player;
    Mc777EntityFields *e;
    Mc777BlockPos pos;
    if (world == NULL) {
        move_fail(c->name, "world");
        return;
    }
    if (c->border) mc_world_set_border(world, c->border_x, c->border_z, c->border_size);
    player = move_player(world, c->blocks, c->block_count);
    if (player == NULL) {
        move_fail(c->name, "player");
        mc_world_destroy(world);
        return;
    }
    e = &player->entity;
    player->player.abilities.flying = c->flying != 0;
    player->player.abilities.mayfly = c->mayfly != 0;
    if (c->boots) {
        player->living.equipment[MC777_SLOT_FEET].item_id = 1071; /* minecraft:leather_boots */
        player->living.equipment[MC777_SLOT_FEET].count = 1;
    }
    mc777_entity_snap_to(player, c->x, c->y, c->z, c->yaw, c->pitch);
    mc777_entity_set_delta_movement(player, move_v(c->motion_x, c->motion_y, c->motion_z));
    mc777_entity_set_on_ground(player, c->on_ground != 0);
    e->fall_distance = c->fall;
    mc777_entity_set_shift_key_down(player, c->shift != 0);
    e->no_physics = c->no_physics != 0;
    e->ticks_frozen = c->frozen;
    e->remaining_fire_ticks = c->fire;
    e->stuck_speed_multiplier = move_v(c->stuck_x, c->stuck_y, c->stuck_z);

    mc777_entity_move(player, MC777_MOVER_SELF, move_v(c->move_x, c->move_y, c->move_z));
    if (c->apply_effects) mc777_entity_apply_effects_from_blocks(player);
    if (c->second_move) mc777_entity_move(player, MC777_MOVER_SELF, move_v(c->move2_x, c->move2_y, c->move2_z));

    move_check_double(e->position.x, c->x_after, c->name, "x");
    move_check_double(e->position.y, c->y_after, c->name, "y");
    move_check_double(e->position.z, c->z_after, c->name, "z");
    move_check_double(e->delta_movement.x, c->motion_x_after, c->name, "motion x");
    move_check_double(e->delta_movement.y, c->motion_y_after, c->name, "motion y");
    move_check_double(e->delta_movement.z, c->motion_z_after, c->name, "motion z");
    move_check_double(e->fall_distance, c->fall_after, c->name, "fallDistance");
    move_check_int(e->on_ground, c->on_ground_after, c->name, "onGround");
    move_check_int(e->horizontal_collision, c->horizontal_collision, c->name, "horizontalCollision");
    move_check_int(e->vertical_collision, c->vertical_collision, c->name, "verticalCollision");
    move_check_int(e->vertical_collision_below, c->vertical_collision_below, c->name, "verticalCollisionBelow");
    move_check_int(e->minor_horizontal_collision, c->minor_collision, c->name, "minorHorizontalCollision");
    move_check_float(e->move_dist, c->move_dist, c->name, "moveDist");
    move_check_float(e->fly_dist, c->fly_dist, c->name, "flyDist");
    move_check_float(e->next_step, c->next_step, c->name, "nextStep");
    move_check_int(e->has_main_supporting_block, c->has_support, c->name, "mainSupportingBlockPos present");
    if (c->has_support && e->has_main_supporting_block) {
        move_check(e->main_supporting_block_pos.x == c->support_x && e->main_supporting_block_pos.y == c->support_y
                && e->main_supporting_block_pos.z == c->support_z,
            c->name, "mainSupportingBlockPos");
    }
    move_check_double(e->stuck_speed_multiplier.x, c->stuck_x_after, c->name, "stuckSpeedMultiplier x");
    move_check_double(e->stuck_speed_multiplier.y, c->stuck_y_after, c->name, "stuckSpeedMultiplier y");
    move_check_double(e->stuck_speed_multiplier.z, c->stuck_z_after, c->name, "stuckSpeedMultiplier z");
    move_check_int(e->ticks_frozen, c->frozen_after, c->name, "ticksFrozen");
    move_check_int(e->remaining_fire_ticks, c->fire_after, c->name, "remainingFireTicks");
    move_check_int(e->is_in_powder_snow, c->in_powder_snow, c->name, "isInPowderSnow");
    move_check_float(mc777_entity_get_block_speed_factor(player), c->speed_factor, c->name, "getBlockSpeedFactor");
    move_check_float(mc777_entity_get_block_jump_factor(player), c->jump_factor, c->name, "getBlockJumpFactor");
    pos = mc777_entity_get_on_pos_legacy(player);
    move_check(pos.x == c->on_pos_x && pos.y == c->on_pos_y && pos.z == c->on_pos_z, c->name, "getOnPosLegacy");
    pos = mc777_entity_get_block_pos_below_that_affects_my_movement(player);
    move_check(pos.x == c->below_x && pos.y == c->below_y && pos.z == c->below_z, c->name,
        "getBlockPosBelowThatAffectsMyMovement");
    move_check_int(e->movement_this_tick_count, c->movements, c->name, "movementThisTick size");
    mc_local_player_destroy(player);
    mc_world_destroy(world);
}

int main(void)
{
    const char *require = getenv("MC_MOVE_REQUIRE_PHYSICS");
    bool math, shapes, generated, world, travel = false;
    size_t i;
    move_require_all = require != NULL && strcmp(require, "1") == 0;

    move_test_frem();
    move_test_rotation();
    move_test_flags_and_motion();
    move_test_movement_ring();
    move_test_stuck_and_collector();
    move_test_init();

    math = move_math_ready();
    shapes = math && move_shapes_ready();
    generated = move_generated_ready();
    world = move_world_ready();
    if (math && shapes && generated && world) {
        McWorld *probe_world = move_world();
        McLocalPlayer *probe = probe_world != NULL ? move_player(probe_world, NULL, 0U) : NULL;
        travel = probe != NULL && move_travel_ready(probe);
        if (probe != NULL) mc_local_player_destroy(probe);
        if (probe_world != NULL) mc_world_destroy(probe_world);
    }

    if (math) {
        move_test_input_vector();
    } else {
        move_skip("Entity.getInputVector", "MATH slot is a stub");
    }
    if (math && shapes && generated && world && travel) {
        move_test_candidates();
        for (i = 0; i < sizeof(move_cases) / sizeof(move_cases[0]); i++) move_run_case(move_cases[i]);
    } else {
        move_skip("Entity.move scenarios and step-up candidates",
            !math ? "MATH slot is a stub" : !shapes ? "MATH shapes are stubs" : !generated ? "GENERATED-777 slot is a stub"
            : !world ? "WORLD slot is a stub" : "TRAVEL slot is a stub");
    }

    if (move_failures != 0) {
        fprintf(stderr, "FAIL medium move: %d of %d checks failed\n", move_failures, move_checks);
        return 1;
    }
    printf("PASS medium move (%d checks, %d groups skipped)\n", move_checks, move_skips);
    return 0;
}

#endif /* MC_MEDIUM_AVAILABLE */
