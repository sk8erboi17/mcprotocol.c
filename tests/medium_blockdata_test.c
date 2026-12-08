/* MEDIUM blockdata tests (Task 2): the GENERATED-777 tables of api.c against
 * values printed by Mojang code.
 *
 * Every expected value below was printed by a standalone probe that calls
 * Minecraft 26.3 directly (Bootstrap.bootStrap(), vanilla tags and item
 * components bound), independently of tools/physics_extractor:
 *   Block.getId, BuiltInRegistries.BLOCK.getKey/getId, BlockState
 *   isAir/liquid/hasLargeCollisionShape/isCollisionShapeFullBlock/
 *   isSuffocating/isSolid/canBeReplaced/is(BlockTags.*)/isFaceSturdy,
 *   Block.hasDynamicShape/getFriction/getSpeedFactor/getJumpFactor/
 *   getBounceRestitution/getFallDistanceReduction/getMaxHorizontalOffset/
 *   getMaxVerticalOffset, FluidState getType/getAmount/getOwnHeight/isSource,
 *   BlockState.getOffset(5, 64, 7), and VoxelShape.toAabbs() of
 *   getCollisionShape/getShape/getEntityInsideCollisionShape at (5, 64, 7)
 *   in EmptyBlockGetter (ScaffoldingBlock SHAPE_STABLE/SHAPE_UNSTABLE_BOTTOM/
 *   SHAPE_BELOW_BLOCK and PowderSnowBlock FALLING_COLLISION_SHAPE read by
 *   reflection). Face masks use BlockPos.ZERO. Floats and doubles are
 *   Float/Double.toString text, so the comparisons are exact.
 *
 * The test includes api.c to reach the static generated tables; the
 * Makefile links api.c as well, so every public definition of the included
 * copy is renamed first. Keep the list in step with tests/public_symbols.txt.
 */
#include <stdio.h>
#include <string.h>

#define mc776_play_serverbound_block_dig_decode blockdata_shadow_mc776_play_serverbound_block_dig_decode
#define mc776_play_serverbound_block_dig_encode blockdata_shadow_mc776_play_serverbound_block_dig_encode
#define mc776_play_serverbound_use_item_decode blockdata_shadow_mc776_play_serverbound_use_item_decode
#define mc776_play_serverbound_use_item_encode blockdata_shadow_mc776_play_serverbound_use_item_encode
#define mc_attribute_iterator_next blockdata_shadow_mc_attribute_iterator_next
#define mc_backend_name blockdata_shadow_mc_backend_name
#define mc_block_change_iterator_next blockdata_shadow_mc_block_change_iterator_next
#define mc_canonical_header_init blockdata_shadow_mc_canonical_header_init
#define mc_chunk_section_block_state blockdata_shadow_mc_chunk_section_block_state
#define mc_chunk_section_iterator_init blockdata_shadow_mc_chunk_section_iterator_init
#define mc_chunk_section_iterator_next blockdata_shadow_mc_chunk_section_iterator_next
#define mc_client_attack_entity blockdata_shadow_mc_client_attack_entity
#define mc_client_backend blockdata_shadow_mc_client_backend
#define mc_client_click_container_button blockdata_shadow_mc_client_click_container_button
#define mc_client_click_window blockdata_shadow_mc_client_click_window
#define mc_client_close_window blockdata_shadow_mc_client_close_window
#define mc_client_connect blockdata_shadow_mc_client_connect
#define mc_client_connect_profile blockdata_shadow_mc_client_connect_profile
#define mc_client_create blockdata_shadow_mc_client_create
#define mc_client_destroy blockdata_shadow_mc_client_destroy
#define mc_client_dig_block blockdata_shadow_mc_client_dig_block
#define mc_client_disconnect blockdata_shadow_mc_client_disconnect
#define mc_client_open blockdata_shadow_mc_client_open
#define mc_client_place_block blockdata_shadow_mc_client_place_block
#define mc_client_poll blockdata_shadow_mc_client_poll
#define mc_client_protocol blockdata_shadow_mc_client_protocol
#define mc_client_request_respawn blockdata_shadow_mc_client_request_respawn
#define mc_client_run blockdata_shadow_mc_client_run
#define mc_client_select_hotbar_slot blockdata_shadow_mc_client_select_hotbar_slot
#define mc_client_send blockdata_shadow_mc_client_send
#define mc_client_send_batch blockdata_shadow_mc_client_send_batch
#define mc_client_send_client_information blockdata_shadow_mc_client_send_client_information
#define mc_client_send_command blockdata_shadow_mc_client_send_command
#define mc_client_send_entity_action blockdata_shadow_mc_client_send_entity_action
#define mc_client_send_named blockdata_shadow_mc_client_send_named
#define mc_client_send_player_abilities blockdata_shadow_mc_client_send_player_abilities
#define mc_client_send_player_input blockdata_shadow_mc_client_send_player_input
#define mc_client_send_player_position blockdata_shadow_mc_client_send_player_position
#define mc_client_set_automatic_replies blockdata_shadow_mc_client_set_automatic_replies
#define mc_client_set_backend blockdata_shadow_mc_client_set_backend
#define mc_client_set_compression blockdata_shadow_mc_client_set_compression
#define mc_client_set_local_address blockdata_shadow_mc_client_set_local_address
#define mc_client_set_creative_slot blockdata_shadow_mc_client_set_creative_slot
#define mc_client_set_creative_slot_damage blockdata_shadow_mc_client_set_creative_slot_damage
#define mc_client_set_read_timeout blockdata_shadow_mc_client_set_read_timeout
#define mc_client_set_state blockdata_shadow_mc_client_set_state
#define mc_client_set_stream_transforms blockdata_shadow_mc_client_set_stream_transforms
#define mc_client_shutdown_write blockdata_shadow_mc_client_shutdown_write
#define mc_client_state blockdata_shadow_mc_client_state
#define mc_client_swing_arm blockdata_shadow_mc_client_swing_arm
#define mc_client_traffic blockdata_shadow_mc_client_traffic
#define mc_client_use_item blockdata_shadow_mc_client_use_item
#define mc_client_wait blockdata_shadow_mc_client_wait
#define mc_client_wait_closed blockdata_shadow_mc_client_wait_closed
#define mc_decode_canonical_action blockdata_shadow_mc_decode_canonical_action
#define mc_decode_canonical_block_change blockdata_shadow_mc_decode_canonical_block_change
#define mc_decode_canonical_inventory blockdata_shadow_mc_decode_canonical_inventory
#define mc_decode_canonical_movement blockdata_shadow_mc_decode_canonical_movement
#define mc_decode_packet blockdata_shadow_mc_decode_packet
#define mc_entity_id_iterator_next blockdata_shadow_mc_entity_id_iterator_next
#define mc_entity_metadata_iterator blockdata_shadow_mc_entity_metadata_iterator
#define mc_entity_metadata_iterator_next blockdata_shadow_mc_entity_metadata_iterator_next
#define mc_entity_equipment_slot_supported blockdata_shadow_mc_entity_equipment_slot_supported
#define mc_error_clear blockdata_shadow_mc_error_clear
#define mc_error_name blockdata_shadow_mc_error_name
#define mc_inventory_apply_configuration_packet blockdata_shadow_mc_inventory_apply_configuration_packet
#define mc_inventory_apply_packet blockdata_shadow_mc_inventory_apply_packet
#define mc_inventory_carried blockdata_shadow_mc_inventory_carried
#define mc_inventory_click blockdata_shadow_mc_inventory_click
#define mc_inventory_click_button blockdata_shadow_mc_inventory_click_button
#define mc_inventory_close blockdata_shadow_mc_inventory_close
#define mc_inventory_component_hash blockdata_shadow_mc_inventory_component_hash
#define mc_inventory_create blockdata_shadow_mc_inventory_create
#define mc_inventory_creative_set_slot blockdata_shadow_mc_inventory_creative_set_slot
#define mc_inventory_data blockdata_shadow_mc_inventory_data
#define mc_inventory_destroy blockdata_shadow_mc_inventory_destroy
#define mc_inventory_drop blockdata_shadow_mc_inventory_drop
#define mc_inventory_item blockdata_shadow_mc_inventory_item
#define mc_inventory_menu blockdata_shadow_mc_inventory_menu
#define mc_inventory_pick_block blockdata_shadow_mc_inventory_pick_block
#define mc_inventory_pick_entity blockdata_shadow_mc_inventory_pick_entity
#define mc_inventory_release_use_item blockdata_shadow_mc_inventory_release_use_item
#define mc_inventory_rename_item blockdata_shadow_mc_inventory_rename_item
#define mc_inventory_select_hotbar blockdata_shadow_mc_inventory_select_hotbar
#define mc_inventory_select_trade blockdata_shadow_mc_inventory_select_trade
#define mc_inventory_selected_slot blockdata_shadow_mc_inventory_selected_slot
#define mc_inventory_set_beacon blockdata_shadow_mc_inventory_set_beacon
#define mc_inventory_set_slot_state blockdata_shadow_mc_inventory_set_slot_state
#define mc_inventory_slot blockdata_shadow_mc_inventory_slot
#define mc_inventory_swap_offhand blockdata_shadow_mc_inventory_swap_offhand
#define mc_inventory_tick blockdata_shadow_mc_inventory_tick
#define mc_inventory_use_item blockdata_shadow_mc_inventory_use_item
#define mc_item_component_iterator_next blockdata_shadow_mc_item_component_iterator_next
#define mc_item_components_iterator blockdata_shadow_mc_item_components_iterator
#define mc_item_iterator_next blockdata_shadow_mc_item_iterator_next
#define mc_item_stack_clear blockdata_shadow_mc_item_stack_clear
#define mc_item_stack_copy blockdata_shadow_mc_item_stack_copy
#define mc_item_stack_init blockdata_shadow_mc_item_stack_init
#define mc_item_stack_is_empty blockdata_shadow_mc_item_stack_is_empty
#define mc_item_stack_matches blockdata_shadow_mc_item_stack_matches
#define mc_item_stack_max_stack_size blockdata_shadow_mc_item_stack_max_stack_size
#define mc_item_stack_read blockdata_shadow_mc_item_stack_read
#define mc_item_stack_same_item_same_components blockdata_shadow_mc_item_stack_same_item_same_components
#define mc_item_stack_set blockdata_shadow_mc_item_stack_set
#define mc_item_stack_write blockdata_shadow_mc_item_stack_write
#define mc_local_player_add_effect blockdata_shadow_mc_local_player_add_effect
#define mc_local_player_apply_packet blockdata_shadow_mc_local_player_apply_packet
#define mc_local_player_create blockdata_shadow_mc_local_player_create
#define mc_local_player_destroy blockdata_shadow_mc_local_player_destroy
#define mc_local_player_reset blockdata_shadow_mc_local_player_reset
#define mc_local_player_set_abilities blockdata_shadow_mc_local_player_set_abilities
#define mc_local_player_set_attribute_base blockdata_shadow_mc_local_player_set_attribute_base
#define mc_local_player_set_game_mode blockdata_shadow_mc_local_player_set_game_mode
#define mc_local_player_set_option blockdata_shadow_mc_local_player_set_option
#define mc_local_player_state blockdata_shadow_mc_local_player_state
#define mc_local_player_tick blockdata_shadow_mc_local_player_tick
#define mc_local_player_tick_move blockdata_shadow_mc_local_player_tick_move
#define mc_multi_block_change_iterator blockdata_shadow_mc_multi_block_change_iterator
#define mc_offline_uuid blockdata_shadow_mc_offline_uuid
#define mc_packet_arm_animation blockdata_shadow_mc_packet_arm_animation
#define mc_packet_at blockdata_shadow_mc_packet_at
#define mc_packet_attack_entity blockdata_shadow_mc_packet_attack_entity
#define mc_packet_block_dig blockdata_shadow_mc_packet_block_dig
#define mc_packet_block_place blockdata_shadow_mc_packet_block_place
#define mc_packet_bool blockdata_shadow_mc_packet_bool
#define mc_packet_buffer_i32 blockdata_shadow_mc_packet_buffer_i32
#define mc_packet_buffer_varint blockdata_shadow_mc_packet_buffer_varint
#define mc_packet_bytes blockdata_shadow_mc_packet_bytes
#define mc_packet_client_information blockdata_shadow_mc_packet_client_information
#define mc_packet_close_window blockdata_shadow_mc_packet_close_window
#define mc_packet_command blockdata_shadow_mc_packet_command
#define mc_packet_container_button blockdata_shadow_mc_packet_container_button
#define mc_packet_count blockdata_shadow_mc_packet_count
#define mc_packet_decoded_size blockdata_shadow_mc_packet_decoded_size
#define mc_packet_double blockdata_shadow_mc_packet_double
#define mc_packet_empty_window_click blockdata_shadow_mc_packet_empty_window_click
#define mc_packet_entity_action blockdata_shadow_mc_packet_entity_action
#define mc_packet_family blockdata_shadow_mc_packet_family
#define mc_packet_family_name blockdata_shadow_mc_packet_family_name
#define mc_packet_float blockdata_shadow_mc_packet_float
#define mc_packet_held_item_slot blockdata_shadow_mc_packet_held_item_slot
#define mc_packet_i16 blockdata_shadow_mc_packet_i16
#define mc_packet_i32 blockdata_shadow_mc_packet_i32
#define mc_packet_i64 blockdata_shadow_mc_packet_i64
#define mc_packet_i8 blockdata_shadow_mc_packet_i8
#define mc_packet_id blockdata_shadow_mc_packet_id
#define mc_packet_init blockdata_shadow_mc_packet_init
#define mc_packet_name blockdata_shadow_mc_packet_name
#define mc_packet_nbt blockdata_shadow_mc_packet_nbt
#define mc_packet_plain_item blockdata_shadow_mc_packet_plain_item
#define mc_packet_player_abilities blockdata_shadow_mc_packet_player_abilities
#define mc_packet_player_input blockdata_shadow_mc_packet_player_input
#define mc_packet_player_position blockdata_shadow_mc_packet_player_position
#define mc_packet_position blockdata_shadow_mc_packet_position
#define mc_packet_respawn_request blockdata_shadow_mc_packet_respawn_request
#define mc_packet_set_creative_slot blockdata_shadow_mc_packet_set_creative_slot
#define mc_packet_set_creative_slot_damage blockdata_shadow_mc_packet_set_creative_slot_damage
#define mc_packet_string blockdata_shadow_mc_packet_string
#define mc_packet_string_n blockdata_shadow_mc_packet_string_n
#define mc_packet_u16 blockdata_shadow_mc_packet_u16
#define mc_packet_u32 blockdata_shadow_mc_packet_u32
#define mc_packet_u64 blockdata_shadow_mc_packet_u64
#define mc_packet_u8 blockdata_shadow_mc_packet_u8
#define mc_packet_untrusted_component_item blockdata_shadow_mc_packet_untrusted_component_item
#define mc_packet_use_item blockdata_shadow_mc_packet_use_item
#define mc_packet_uuid blockdata_shadow_mc_packet_uuid
#define mc_packet_varint blockdata_shadow_mc_packet_varint
#define mc_packet_varlong blockdata_shadow_mc_packet_varlong
#define mc_packet_window_click blockdata_shadow_mc_packet_window_click
#define mc_protocol_by_name blockdata_shadow_mc_protocol_by_name
#define mc_protocol_features blockdata_shadow_mc_protocol_features
#define mc_protocol_name blockdata_shadow_mc_protocol_name
#define mc_protocol_supported blockdata_shadow_mc_protocol_supported
#define mc_reader_block_change blockdata_shadow_mc_reader_block_change
#define mc_reader_clientbound_block_event blockdata_shadow_mc_reader_clientbound_block_event
#define mc_reader_bool blockdata_shadow_mc_reader_bool
#define mc_reader_buffer_i32 blockdata_shadow_mc_reader_buffer_i32
#define mc_reader_buffer_varint blockdata_shadow_mc_reader_buffer_varint
#define mc_reader_bytes blockdata_shadow_mc_reader_bytes
#define mc_reader_clientbound_entity_spawn blockdata_shadow_mc_reader_clientbound_entity_spawn
#define mc_reader_clientbound_object_spawn blockdata_shadow_mc_reader_clientbound_object_spawn
#define mc_reader_clientbound_world_particles blockdata_shadow_mc_reader_clientbound_world_particles
#define mc_reader_clientbound_entity_status blockdata_shadow_mc_reader_clientbound_entity_status
#define mc_reader_clientbound_entity_look blockdata_shadow_mc_reader_clientbound_entity_look
#define mc_reader_clientbound_entity_move blockdata_shadow_mc_reader_clientbound_entity_move
#define mc_reader_clientbound_entity_move_look blockdata_shadow_mc_reader_clientbound_entity_move_look
#define mc_reader_clientbound_join_game blockdata_shadow_mc_reader_clientbound_join_game
#define mc_reader_clientbound_living_entity_spawn blockdata_shadow_mc_reader_clientbound_living_entity_spawn
#define mc_reader_clientbound_player_info blockdata_shadow_mc_reader_clientbound_player_info
#define mc_reader_clientbound_player_remove blockdata_shadow_mc_reader_clientbound_player_remove
#define mc_reader_clientbound_player_position blockdata_shadow_mc_reader_clientbound_player_position
#define mc_reader_clientbound_remove_entities blockdata_shadow_mc_reader_clientbound_remove_entities
#define mc_reader_clientbound_respawn blockdata_shadow_mc_reader_clientbound_respawn
#define mc_reader_clientbound_system_chat blockdata_shadow_mc_reader_clientbound_system_chat
#define mc_reader_clientbound_time_update blockdata_shadow_mc_reader_clientbound_time_update
#define mc_reader_container_content blockdata_shadow_mc_reader_container_content
#define mc_reader_container_data blockdata_shadow_mc_reader_container_data
#define mc_reader_container_open blockdata_shadow_mc_reader_container_open
#define mc_reader_double blockdata_shadow_mc_reader_double
#define mc_reader_entity_equipment blockdata_shadow_mc_reader_entity_equipment
#define mc_reader_entity_hand_use_metadata blockdata_shadow_mc_reader_entity_hand_use_metadata
#define mc_reader_finish blockdata_shadow_mc_reader_finish
#define mc_reader_float blockdata_shadow_mc_reader_float
#define mc_reader_i16 blockdata_shadow_mc_reader_i16
#define mc_reader_i32 blockdata_shadow_mc_reader_i32
#define mc_reader_i64 blockdata_shadow_mc_reader_i64
#define mc_reader_i8 blockdata_shadow_mc_reader_i8
#define mc_reader_init blockdata_shadow_mc_reader_init
#define mc_reader_init_mode blockdata_shadow_mc_reader_init_mode
#define mc_reader_inventory_slot_update blockdata_shadow_mc_reader_inventory_slot_update
#define mc_reader_item_stack blockdata_shadow_mc_reader_item_stack
#define mc_reader_nbt blockdata_shadow_mc_reader_nbt
#define mc_reader_nbt_name blockdata_shadow_mc_reader_nbt_name
#define mc_reader_nbt_value blockdata_shadow_mc_reader_nbt_value
#define mc_reader_plain_item blockdata_shadow_mc_reader_plain_item
#define mc_reader_position blockdata_shadow_mc_reader_position
#define mc_reader_remaining blockdata_shadow_mc_reader_remaining
#define mc_reader_scoreboard_display blockdata_shadow_mc_reader_scoreboard_display
#define mc_reader_scoreboard_objective blockdata_shadow_mc_reader_scoreboard_objective
#define mc_reader_scoreboard_reset blockdata_shadow_mc_reader_scoreboard_reset
#define mc_reader_scoreboard_score blockdata_shadow_mc_reader_scoreboard_score
#define mc_reader_skip blockdata_shadow_mc_reader_skip
#define mc_reader_string blockdata_shadow_mc_reader_string
#define mc_reader_string_bounded blockdata_shadow_mc_reader_string_bounded
#define mc_reader_u16 blockdata_shadow_mc_reader_u16
#define mc_reader_u32 blockdata_shadow_mc_reader_u32
#define mc_reader_u64 blockdata_shadow_mc_reader_u64
#define mc_reader_u8 blockdata_shadow_mc_reader_u8
#define mc_reader_uuid blockdata_shadow_mc_reader_uuid
#define mc_player_info_iterator blockdata_shadow_mc_player_info_iterator
#define mc_player_info_iterator_next blockdata_shadow_mc_player_info_iterator_next
#define mc_player_remove_iterator blockdata_shadow_mc_player_remove_iterator
#define mc_session_client blockdata_shadow_mc_session_client
#define mc_session_connect blockdata_shadow_mc_session_connect
#define mc_session_create blockdata_shadow_mc_session_create
#define mc_session_destroy blockdata_shadow_mc_session_destroy
#define mc_session_inventory blockdata_shadow_mc_session_inventory
#define mc_session_player blockdata_shadow_mc_session_player
#define mc_session_poll blockdata_shadow_mc_session_poll
#define mc_session_tick blockdata_shadow_mc_session_tick
#define mc_session_world blockdata_shadow_mc_session_world
#define mc_uuid_iterator_next blockdata_shadow_mc_uuid_iterator_next
#define mc_reader_varint blockdata_shadow_mc_reader_varint
#define mc_reader_varlong blockdata_shadow_mc_reader_varlong
#define mc_remove_entities_iterator blockdata_shadow_mc_remove_entities_iterator
#define mc_replay_reader_finish blockdata_shadow_mc_replay_reader_finish
#define mc_replay_reader_init blockdata_shadow_mc_replay_reader_init
#define mc_replay_reader_next blockdata_shadow_mc_replay_reader_next
#define mc_server_accept blockdata_shadow_mc_server_accept
#define mc_server_create blockdata_shadow_mc_server_create
#define mc_server_destroy blockdata_shadow_mc_server_destroy
#define mc_server_port blockdata_shadow_mc_server_port
#define mc_status_ping blockdata_shadow_mc_status_ping
#define mc_status_ping_nonce blockdata_shadow_mc_status_ping_nonce
#define mc_stream_decoder_buffered_size blockdata_shadow_mc_stream_decoder_buffered_size
#define mc_stream_decoder_config_init blockdata_shadow_mc_stream_decoder_config_init
#define mc_stream_decoder_create blockdata_shadow_mc_stream_decoder_create
#define mc_stream_decoder_destroy blockdata_shadow_mc_stream_decoder_destroy
#define mc_stream_decoder_feed blockdata_shadow_mc_stream_decoder_feed
#define mc_stream_decoder_finish blockdata_shadow_mc_stream_decoder_finish
#define mc_stream_decoder_reset blockdata_shadow_mc_stream_decoder_reset
#define mc_stream_decoder_retained_size blockdata_shadow_mc_stream_decoder_retained_size
#define mc_stream_decoder_set_compression blockdata_shadow_mc_stream_decoder_set_compression
#define mc_supported_protocols blockdata_shadow_mc_supported_protocols
#define mc_time_update_iterator blockdata_shadow_mc_time_update_iterator
#define mc_time_update_iterator_next blockdata_shadow_mc_time_update_iterator_next
#define mc_update_attributes_iterator blockdata_shadow_mc_update_attributes_iterator
#define mc_uuid_format blockdata_shadow_mc_uuid_format
#define mc_uuid_parse blockdata_shadow_mc_uuid_parse
#define mc_window_items_iterator blockdata_shadow_mc_window_items_iterator
#define mc_world_apply_packet blockdata_shadow_mc_world_apply_packet
#define mc_world_create blockdata_shadow_mc_world_create
#define mc_world_destroy blockdata_shadow_mc_world_destroy
#define mc_world_get_block blockdata_shadow_mc_world_get_block
#define mc_world_light blockdata_shadow_mc_world_light
#define mc_world_light_update blockdata_shadow_mc_world_light_update
#define mc_world_set_block blockdata_shadow_mc_world_set_block
#define mc_world_set_border blockdata_shadow_mc_world_set_border
#define mc_world_set_sky_light blockdata_shadow_mc_world_set_sky_light

#include "api.c"

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP medium blockdata (MEDIUM level unavailable on this target)");
    return 0;
}

#else

typedef struct {
    int32_t state;
    const char *name;
    uint16_t block_id;
    Mc777BlockKind kind;
    Mc777CollisionKind collision_kind;
    Mc777EntityInsideKind inside_kind;
    Mc777OffsetType offset_type;
    uint32_t flags;
    uint8_t face_full, face_center, face_rigid;
    uint8_t facing;
    float max_horizontal_offset, max_vertical_offset;
    float friction, speed_factor, jump_factor, bounce_restitution, fall_distance_reduction;
    Mc777FluidType fluid;
    uint8_t fluid_amount;
    float fluid_own_height;
    double offset[3];                       /* BlockState.getOffset(5, 64, 7) */
    int collision_first, collision_count;   /* collision_shape */
    int alt_first, alt_count;               /* collision_shape_alt */
    int alt2_first, alt2_count;             /* collision_shape_alt2 */
    int outline_first, outline_count;       /* getShape */
    int inside_first, inside_count;         /* getEntityInsideCollisionShape (MC777_INSIDE_SHAPE) */
} ExpectedState;

/* ---- printed by Mojang code (see the header) ---- */
static const ExpectedState expected_states[] = {
    /* air: Block{minecraft:air} */
    {0, "minecraft:air", 0, MC777_BLOCK_KIND_AIR, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_AIR | MC777_BP_REPLACEABLE,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    /* cave_air: Block{minecraft:cave_air} */
    {18650, "minecraft:cave_air", 885, MC777_BLOCK_KIND_AIR, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_AIR | MC777_BP_REPLACEABLE,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    /* stone: Block{minecraft:stone} */
    {1, "minecraft:stone", 1, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_COLLISION_FULL_BLOCK | MC777_BP_SUFFOCATING | MC777_BP_SOLID | MC777_BP_TAG_BLOCKS_FLUID_FLOW,
     63, 63, 63, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     0, 1, 1, 0, 1, 0, 1, 1, 0, 0},
    /* oak_stairs 5474: Block{minecraft:oak_stairs}[facing=north,half=bottom,shape=straight,waterlogged=false] */
    {5474, "minecraft:oak_stairs", 244, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_SOLID | MC777_BP_TAG_BLOCKS_FLUID_FLOW,
     5, 5, 5, MC777_DIRECTION_NORTH,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     2, 2, 4, 0, 4, 0, 4, 2, 0, 0},
    /* oak_stairs east top outer_left: Block{minecraft:oak_stairs}[facing=east,half=top,shape=outer_left,waterlogged=false] */
    {5530, "minecraft:oak_stairs", 244, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_SOLID | MC777_BP_TAG_BLOCKS_FLUID_FLOW,
     2, 2, 2, MC777_DIRECTION_EAST,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     6, 3, 9, 0, 9, 0, 9, 3, 0, 0},
    /* ice: Block{minecraft:ice} */
    {8597, "minecraft:ice", 326, MC777_BLOCK_KIND_ICE, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_COLLISION_FULL_BLOCK | MC777_BP_SUFFOCATING | MC777_BP_SOLID | MC777_BP_TAG_BLOCKS_FLUID_FLOW,
     63, 63, 63, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.98F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     12, 1, 13, 0, 13, 0, 13, 1, 0, 0},
    /* packed_ice: Block{minecraft:packed_ice} */
    {14761, "minecraft:packed_ice", 610, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_COLLISION_FULL_BLOCK | MC777_BP_SUFFOCATING | MC777_BP_SOLID | MC777_BP_TAG_BLOCKS_FLUID_FLOW,
     63, 63, 63, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.98F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     14, 1, 15, 0, 15, 0, 15, 1, 0, 0},
    /* blue_ice: Block{minecraft:blue_ice} */
    {18632, "minecraft:blue_ice", 879, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_COLLISION_FULL_BLOCK | MC777_BP_SUFFOCATING | MC777_BP_SOLID | MC777_BP_TAG_BLOCKS_FLUID_FLOW,
     63, 63, 63, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.989F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     16, 1, 17, 0, 17, 0, 17, 1, 0, 0},
    /* frosted_ice: Block{minecraft:frosted_ice}[age=0] */
    {16822, "minecraft:frosted_ice", 728, MC777_BLOCK_KIND_ICE, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_COLLISION_FULL_BLOCK | MC777_BP_SUFFOCATING | MC777_BP_SOLID | MC777_BP_TAG_BLOCKS_FLUID_FLOW,
     63, 63, 63, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.98F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     18, 1, 19, 0, 19, 0, 19, 1, 0, 0},
    /* soul_sand: Block{minecraft:soul_sand} */
    {8668, "minecraft:soul_sand", 335, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_SUFFOCATING | MC777_BP_SOLID | MC777_BP_TAG_BLOCKS_FLUID_FLOW,
     63, 63, 63, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 0.4F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     20, 1, 21, 0, 21, 0, 21, 1, 0, 0},
    /* water level 0: Block{minecraft:water}[level=0] */
    {89, "minecraft:water", 37, MC777_BLOCK_KIND_WATER, MC777_COLLISION_LIQUID,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_LIQUID | MC777_BP_FLUID_SOURCE | MC777_BP_REPLACEABLE,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_WATER, 8, 0.8888889F,
     {0.0, 0.0, 0.0},
     22, 0, 22, 1, 23, 0, 23, 0, 0, 0},
    /* water level 1: Block{minecraft:water}[level=1] */
    {90, "minecraft:water", 37, MC777_BLOCK_KIND_WATER, MC777_COLLISION_LIQUID,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_LIQUID | MC777_BP_REPLACEABLE,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_FLOWING_WATER, 7, 0.7777778F,
     {0.0, 0.0, 0.0},
     23, 0, 23, 1, 24, 0, 24, 0, 0, 0},
    /* water level 7: Block{minecraft:water}[level=7] */
    {96, "minecraft:water", 37, MC777_BLOCK_KIND_WATER, MC777_COLLISION_LIQUID,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_LIQUID | MC777_BP_REPLACEABLE,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_FLOWING_WATER, 1, 0.11111111F,
     {0.0, 0.0, 0.0},
     24, 0, 24, 1, 25, 0, 25, 0, 0, 0},
    /* water level 8: Block{minecraft:water}[level=8] */
    {97, "minecraft:water", 37, MC777_BLOCK_KIND_WATER, MC777_COLLISION_LIQUID,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_LIQUID | MC777_BP_FLUID_FALLING | MC777_BP_REPLACEABLE,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_FLOWING_WATER, 8, 0.8888889F,
     {0.0, 0.0, 0.0},
     25, 0, 25, 1, 26, 0, 26, 0, 0, 0},
    /* water level 15: Block{minecraft:water}[level=15] */
    {104, "minecraft:water", 37, MC777_BLOCK_KIND_WATER, MC777_COLLISION_LIQUID,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_LIQUID | MC777_BP_FLUID_FALLING | MC777_BP_REPLACEABLE,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_FLOWING_WATER, 8, 0.8888889F,
     {0.0, 0.0, 0.0},
     26, 0, 26, 1, 27, 0, 27, 0, 0, 0},
    /* lava level 0: Block{minecraft:lava}[level=0] */
    {105, "minecraft:lava", 38, MC777_BLOCK_KIND_LAVA, MC777_COLLISION_LIQUID,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_LIQUID | MC777_BP_FLUID_SOURCE | MC777_BP_REPLACEABLE,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_LAVA, 8, 0.8888889F,
     {0.0, 0.0, 0.0},
     27, 0, 27, 1, 28, 0, 28, 0, 0, 0},
    /* lava level 4: Block{minecraft:lava}[level=4] */
    {109, "minecraft:lava", 38, MC777_BLOCK_KIND_LAVA, MC777_COLLISION_LIQUID,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_LIQUID | MC777_BP_REPLACEABLE,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_FLOWING_LAVA, 4, 0.44444445F,
     {0.0, 0.0, 0.0},
     28, 0, 28, 1, 29, 0, 29, 0, 0, 0},
    /* ladder north: Block{minecraft:ladder}[facing=north,waterlogged=false] */
    {7308, "minecraft:ladder", 266, MC777_BLOCK_KIND_LADDER, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_TAG_CLIMBABLE | MC777_BP_TAG_FALL_DAMAGE_RESETTING,
     8, 8, 8, MC777_DIRECTION_NORTH,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     29, 1, 30, 0, 30, 0, 30, 1, 0, 0},
    /* ladder east waterlogged: Block{minecraft:ladder}[facing=east,waterlogged=true] */
    {7313, "minecraft:ladder", 266, MC777_BLOCK_KIND_LADDER, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_TAG_CLIMBABLE | MC777_BP_TAG_FALL_DAMAGE_RESETTING | MC777_BP_FLUID_SOURCE | MC777_BP_WATERLOGGED,
     16, 16, 16, MC777_DIRECTION_EAST,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_WATER, 8, 0.8888889F,
     {0.0, 0.0, 0.0},
     31, 1, 32, 0, 32, 0, 32, 1, 0, 0},
    /* vine: Block{minecraft:vine}[east=false,north=false,south=false,up=false,west=false] */
    {10123, "minecraft:vine", 416, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_TAG_CLIMBABLE | MC777_BP_TAG_CAN_GLIDE_THROUGH | MC777_BP_TAG_FALL_DAMAGE_RESETTING | MC777_BP_REPLACEABLE,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     33, 0, 33, 0, 33, 0, 33, 1, 0, 0},
    /* scaffolding default: Block{minecraft:scaffolding}[bottom=false,distance=7,waterlogged=false] */
    {24094, "minecraft:scaffolding", 927, MC777_BLOCK_KIND_SCAFFOLDING, MC777_COLLISION_SCAFFOLDING,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_LARGE_COLLISION | MC777_BP_DYNAMIC_SHAPE | MC777_BP_TAG_CLIMBABLE | MC777_BP_TAG_FALL_DAMAGE_RESETTING,
     2, 2, 2, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     34, 7, 41, 1, 42, 1, 43, 7, 0, 0},
    /* scaffolding distance 7 bottom: Block{minecraft:scaffolding}[bottom=true,distance=7,waterlogged=false] */
    {24078, "minecraft:scaffolding", 927, MC777_BLOCK_KIND_SCAFFOLDING, MC777_COLLISION_SCAFFOLDING,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_LARGE_COLLISION | MC777_BP_DYNAMIC_SHAPE | MC777_BP_TAG_CLIMBABLE | MC777_BP_TAG_FALL_DAMAGE_RESETTING | MC777_BP_SCAFFOLD_UNSTABLE_BOTTOM,
     2, 2, 2, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     50, 7, 57, 1, 58, 1, 59, 8, 0, 0},
    /* honey_block: Block{minecraft:honey_block} */
    {25173, "minecraft:honey_block", 1003, MC777_BLOCK_KIND_HONEY, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_SOLID | MC777_BP_TAG_SUPPRESSES_BOUNCE | MC777_BP_TAG_BLOCKS_FLUID_FLOW | MC777_BP_ENTITY_INSIDE | MC777_BP_FALL_ON,
     0, 1, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 0.4F, 0.5F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     67, 1, 68, 0, 68, 0, 68, 1, 0, 0},
    /* slime_block: Block{minecraft:slime_block} */
    {14379, "minecraft:slime_block", 577, MC777_BLOCK_KIND_SLIME, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_COLLISION_FULL_BLOCK | MC777_BP_SUFFOCATING | MC777_BP_SOLID | MC777_BP_TAG_BLOCKS_FLUID_FLOW | MC777_BP_STEP_ON | MC777_BP_FALL_ON,
     63, 63, 63, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.8F, 1.0F, 1.0F, 1.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     69, 1, 70, 0, 70, 0, 70, 1, 0, 0},
    /* cobweb: Block{minecraft:cobweb} */
    {2362, "minecraft:cobweb", 139, MC777_BLOCK_KIND_COBWEB, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_SOLID | MC777_BP_TAG_FALL_DAMAGE_RESETTING | MC777_BP_ENTITY_INSIDE,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     71, 0, 71, 0, 71, 0, 71, 1, 0, 0},
    /* powder_snow: Block{minecraft:powder_snow} */
    {30519, "minecraft:powder_snow", 1117, MC777_BLOCK_KIND_POWDER_SNOW, MC777_COLLISION_POWDER_SNOW,
     MC777_INSIDE_COLLISION_OR_BLOCK, MC777_OFFSET_NONE, MC777_BP_LARGE_COLLISION | MC777_BP_DYNAMIC_SHAPE | MC777_BP_ENTITY_INSIDE | MC777_BP_FALL_ON,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     72, 1, 73, 1, 74, 0, 74, 1, 0, 0},
    /* sweet_berry_bush age 2: Block{minecraft:sweet_berry_bush}[age=2] */
    {24300, "minecraft:sweet_berry_bush", 951, MC777_BLOCK_KIND_SWEET_BERRY_BUSH, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_TAG_FALL_DAMAGE_RESETTING | MC777_BP_ENTITY_INSIDE,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     75, 0, 75, 0, 75, 0, 75, 1, 0, 0},
    /* bubble_column drag: Block{minecraft:bubble_column}[drag=true] */
    {18651, "minecraft:bubble_column", 886, MC777_BLOCK_KIND_BUBBLE_COLUMN, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_LIQUID | MC777_BP_FLUID_SOURCE | MC777_BP_DRAG_DOWN | MC777_BP_ENTITY_INSIDE | MC777_BP_REPLACEABLE,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_WATER, 8, 0.8888889F,
     {0.0, 0.0, 0.0},
     76, 0, 76, 0, 76, 0, 76, 0, 0, 0},
    /* bubble_column up: Block{minecraft:bubble_column}[drag=false] */
    {18652, "minecraft:bubble_column", 886, MC777_BLOCK_KIND_BUBBLE_COLUMN, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_LIQUID | MC777_BP_FLUID_SOURCE | MC777_BP_ENTITY_INSIDE | MC777_BP_REPLACEABLE,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_WATER, 8, 0.8888889F,
     {0.0, 0.0, 0.0},
     76, 0, 76, 0, 76, 0, 76, 0, 0, 0},
    /* oak_trapdoor open: Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=true,powered=false,waterlogged=false] */
    {8795, "minecraft:oak_trapdoor", 365, MC777_BLOCK_KIND_TRAPDOOR, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_SOLID | MC777_BP_TAG_BLOCKS_FLUID_FLOW | MC777_BP_OPEN,
     8, 8, 8, MC777_DIRECTION_NORTH,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     76, 1, 77, 0, 77, 0, 77, 1, 0, 0},
    /* oak_trapdoor closed: Block{minecraft:oak_trapdoor}[facing=north,half=bottom,open=false,powered=false,waterlogged=false] */
    {8799, "minecraft:oak_trapdoor", 365, MC777_BLOCK_KIND_TRAPDOOR, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_SOLID | MC777_BP_TAG_BLOCKS_FLUID_FLOW,
     1, 1, 1, MC777_DIRECTION_NORTH,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     78, 1, 79, 0, 79, 0, 79, 1, 0, 0},
    /* oak_fence: Block{minecraft:oak_fence}[east=false,north=false,south=false,waterlogged=false,west=false] */
    {8666, "minecraft:oak_fence", 333, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_LARGE_COLLISION | MC777_BP_SOLID | MC777_BP_TAG_FENCES | MC777_BP_TAG_BLOCKS_FLUID_FLOW,
     0, 3, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     80, 1, 81, 0, 81, 0, 81, 1, 0, 0},
    /* cobblestone_wall: Block{minecraft:cobblestone_wall}[east=none,north=none,south=none,up=true,waterlogged=false,west=none] */
    {11726, "minecraft:cobblestone_wall", 460, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_LARGE_COLLISION | MC777_BP_SOLID | MC777_BP_TAG_WALLS | MC777_BP_TAG_BLOCKS_FLUID_FLOW,
     0, 3, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     82, 1, 83, 0, 83, 0, 83, 1, 0, 0},
    /* oak_fence_gate open: Block{minecraft:oak_fence_gate}[facing=north,in_wall=false,open=true,powered=false] */
    {10385, "minecraft:oak_fence_gate", 419, MC777_BLOCK_KIND_FENCE_GATE, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_SOLID | MC777_BP_TAG_BLOCKS_FLUID_FLOW | MC777_BP_OPEN,
     0, 0, 0, MC777_DIRECTION_NORTH,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     84, 0, 84, 0, 84, 0, 84, 1, 0, 0},
    /* white_bed: Block{minecraft:white_bed}[facing=north,occupied=false,part=foot] */
    {2033, "minecraft:white_bed", 119, MC777_BLOCK_KIND_BED, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_SOLID | MC777_BP_TAG_BLOCKS_FLUID_FLOW,
     0, 0, 0, MC777_DIRECTION_NORTH,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.75F, 0.5F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     85, 4, 89, 0, 89, 0, 89, 4, 0, 0},
    /* shelf_mushroom: Block{minecraft:shelf_mushroom}[age=0,facing=north] */
    {11227, "minecraft:shelf_mushroom", 447, MC777_BLOCK_KIND_SHELF_MUSHROOM, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, 0U,
     0, 0, 0, MC777_DIRECTION_NORTH,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.75F, 0.5F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     93, 4, 97, 0, 97, 0, 97, 4, 0, 0},
    /* shulker_box: Block{minecraft:shulker_box}[facing=up] */
    {16849, "minecraft:shulker_box", 735, MC777_BLOCK_KIND_SHULKER_BOX, MC777_COLLISION_BLOCK_ENTITY,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_LARGE_COLLISION | MC777_BP_COLLISION_FULL_BLOCK | MC777_BP_SUFFOCATING | MC777_BP_SOLID | MC777_BP_DYNAMIC_SHAPE | MC777_BP_TAG_BLOCKS_FLUID_FLOW,
     63, 63, 63, MC777_DIRECTION_UP,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     101, 1, 102, 0, 102, 0, 102, 1, 0, 0},
    /* moving_piston: Block{minecraft:moving_piston}[facing=north,type=normal] */
    {3801, "minecraft:moving_piston", 199, MC777_BLOCK_KIND_MOVING_PISTON, MC777_COLLISION_MOVING_PISTON,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_LARGE_COLLISION | MC777_BP_SOLID | MC777_BP_DYNAMIC_SHAPE | MC777_BP_TAG_BLOCKS_FLUID_FLOW,
     0, 0, 0, MC777_DIRECTION_NORTH,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     103, 0, 103, 0, 103, 0, 103, 0, 0, 0},
    /* nether_portal: Block{minecraft:nether_portal}[axis=x] */
    {8687, "minecraft:nether_portal", 344, MC777_BLOCK_KIND_NETHER_PORTAL, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_TAG_PORTALS | MC777_BP_ENTITY_INSIDE,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     103, 0, 103, 0, 103, 0, 103, 1, 0, 0},
    /* end_portal: Block{minecraft:end_portal} */
    {11202, "minecraft:end_portal", 441, MC777_BLOCK_KIND_END_PORTAL, MC777_COLLISION_STATIC,
     MC777_INSIDE_SHAPE, MC777_OFFSET_NONE, MC777_BP_TAG_PORTALS | MC777_BP_ENTITY_INSIDE,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     105, 0, 105, 0, 105, 0, 105, 1, 104, 1},
    /* end_gateway: Block{minecraft:end_gateway} */
    {16797, "minecraft:end_gateway", 725, MC777_BLOCK_KIND_END_GATEWAY, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_TAG_PORTALS | MC777_BP_ENTITY_INSIDE,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     106, 0, 106, 0, 106, 0, 106, 1, 0, 0},
    /* cauldron: Block{minecraft:cauldron} */
    {11194, "minecraft:cauldron", 437, MC777_BLOCK_KIND_CAULDRON, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_SOLID | MC777_BP_TAG_BLOCKS_FLUID_FLOW,
     0, 0, 2, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     107, 15, 122, 0, 122, 0, 122, 15, 0, 0},
    /* water_cauldron level 2: Block{minecraft:water_cauldron}[level=2] */
    {11196, "minecraft:water_cauldron", 438, MC777_BLOCK_KIND_CAULDRON, MC777_COLLISION_STATIC,
     MC777_INSIDE_SHAPE, MC777_OFFSET_NONE, MC777_BP_SOLID | MC777_BP_TAG_BLOCKS_FLUID_FLOW | MC777_BP_ENTITY_INSIDE,
     0, 0, 2, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     152, 15, 167, 0, 167, 0, 167, 15, 137, 15},
    /* snow layers 3: Block{minecraft:snow}[layers=3] */
    {8591, "minecraft:snow", 325, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_REPLACEABLE,
     1, 1, 1, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     182, 1, 183, 0, 183, 0, 183, 1, 0, 0},
    /* oak_slab bottom waterlogged: Block{minecraft:oak_slab}[type=bottom,waterlogged=true] */
    {15179, "minecraft:oak_slab", 653, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_SOLID | MC777_BP_TAG_BLOCKS_FLUID_FLOW | MC777_BP_FLUID_SOURCE | MC777_BP_WATERLOGGED,
     1, 1, 1, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_WATER, 8, 0.8888889F,
     {0.0, 0.0, 0.0},
     184, 1, 185, 0, 185, 0, 185, 1, 0, 0},
    /* farmland: Block{minecraft:farmland}[moisture=0] */
    {6875, "minecraft:farmland", 252, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_SUFFOCATING | MC777_BP_SOLID | MC777_BP_TAG_BLOCKS_FLUID_FLOW | MC777_BP_FALL_ON,
     1, 61, 1, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     186, 1, 187, 0, 187, 0, 187, 1, 0, 0},
    /* magma_block: Block{minecraft:magma_block} */
    {16826, "minecraft:magma_block", 729, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_COLLISION_FULL_BLOCK | MC777_BP_SUFFOCATING | MC777_BP_SOLID | MC777_BP_TAG_BLOCKS_FLUID_FLOW | MC777_BP_STEP_ON,
     63, 63, 63, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     188, 1, 189, 0, 189, 0, 189, 1, 0, 0},
    /* tripwire: Block{minecraft:tripwire}[attached=false,disarmed=false,east=false,north=false,powered=false,south=false,west=false] */
    {11468, "minecraft:tripwire", 453, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_STATIC,
     MC777_INSIDE_SHAPE, MC777_OFFSET_NONE, MC777_BP_ENTITY_INSIDE,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     191, 0, 191, 0, 191, 0, 191, 1, 190, 1},
    /* bamboo: Block{minecraft:bamboo}[age=0,leaves=none,stage=0] */
    {18636, "minecraft:bamboo", 882, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_OFFSET,
     MC777_INSIDE_BLOCK, MC777_OFFSET_XZ, MC777_BP_LARGE_COLLISION | MC777_BP_SOLID | MC777_BP_DYNAMIC_SHAPE | MC777_BP_TAG_BLOCKS_FLUID_FLOW | MC777_BP_OUTLINE_OFFSET,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {-0.04999999701976776, 0.0, -0.21666666492819786},
     192, 1, 193, 0, 193, 0, 193, 1, 0, 0},
    /* pointed_dripstone: Block{minecraft:pointed_dripstone}[thickness=tip,vertical_direction=up,waterlogged=false] */
    {33571, "minecraft:pointed_dripstone", 1223, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_OFFSET,
     MC777_INSIDE_BLOCK, MC777_OFFSET_XZ, MC777_BP_LARGE_COLLISION | MC777_BP_SOLID | MC777_BP_DYNAMIC_SHAPE | MC777_BP_TAG_BLOCKS_FLUID_FLOW | MC777_BP_FALL_ON | MC777_BP_OUTLINE_OFFSET,
     0, 1, 0, MC777_NO_DIRECTION,
     0.125F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {-0.04999999701976776, 0.0, -0.125},
     194, 1, 195, 0, 195, 0, 195, 1, 0, 0},
    /* poppy: Block{minecraft:poppy} */
    {3816, "minecraft:poppy", 203, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_XZ, MC777_BP_OUTLINE_OFFSET,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {-0.04999999701976776, 0.0, -0.21666666492819786},
     196, 0, 196, 0, 196, 0, 196, 1, 0, 0},
    /* short_grass: Block{minecraft:short_grass} */
    {2363, "minecraft:short_grass", 140, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_XYZ, MC777_BP_REPLACEABLE,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {-0.04999999701976776, -0.18666666875282922, -0.21666666492819786},
     197, 0, 197, 0, 197, 0, 197, 1, 0, 0},
    /* chest: Block{minecraft:chest}[facing=north,type=single,waterlogged=false] */
    {5544, "minecraft:chest", 245, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_SOLID | MC777_BP_TAG_BLOCKS_FLUID_FLOW,
     0, 1, 0, MC777_DIRECTION_NORTH,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     198, 1, 199, 0, 199, 0, 199, 1, 0, 0},
    /* end_rod: Block{minecraft:end_rod}[facing=up] */
    {16615, "minecraft:end_rod", 712, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, 0U,
     0, 3, 0, MC777_DIRECTION_UP,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     200, 1, 201, 0, 201, 0, 201, 1, 0, 0},
    /* lily_pad: Block{minecraft:lily_pad} */
    {10654, "minecraft:lily_pad", 424, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, MC777_BP_ENTITY_INSIDE,
     0, 1, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     202, 1, 203, 0, 203, 0, 203, 1, 0, 0},
    /* last state: Block{minecraft:firefly_bush} */
    {35722, "minecraft:firefly_bush", 1285, MC777_BLOCK_KIND_DEFAULT, MC777_COLLISION_STATIC,
     MC777_INSIDE_BLOCK, MC777_OFFSET_NONE, 0U,
     0, 0, 0, MC777_NO_DIRECTION,
     0.25F, 0.2F, 0.6F, 1.0F, 1.0F, 0.0F, 0.0F,
     MC777_FLUID_EMPTY, 0, 0.0F,
     {0.0, 0.0, 0.0},
     204, 0, 204, 0, 204, 0, 204, 1, 0, 0},
};
static const double expected_boxes[][6] = {
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 0.5, 1.0},
    {0.0, 0.5, 0.0, 1.0, 1.0, 0.5},
    {0.0, 0.0, 0.0, 1.0, 0.5, 1.0},
    {0.0, 0.5, 0.0, 1.0, 1.0, 0.5},
    {0.5, 0.0, 0.0, 1.0, 1.0, 0.5},
    {0.0, 0.5, 0.0, 0.5, 1.0, 1.0},
    {0.5, 0.5, 0.5, 1.0, 1.0, 1.0},
    {0.5, 0.0, 0.0, 1.0, 1.0, 0.5},
    {0.0, 0.5, 0.0, 0.5, 1.0, 1.0},
    {0.5, 0.5, 0.5, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 0.875, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.8125, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.8125, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 0.1875, 1.0, 1.0},
    {0.0, 0.0, 0.0, 0.1875, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 0.125, 1.0, 0.125},
    {0.0, 0.0, 0.875, 0.125, 1.0, 1.0},
    {0.875, 0.0, 0.0, 1.0, 1.0, 0.125},
    {0.875, 0.0, 0.875, 1.0, 1.0, 1.0},
    {0.0, 0.875, 0.125, 1.0, 1.0, 0.875},
    {0.125, 0.875, 0.0, 0.875, 1.0, 0.125},
    {0.125, 0.875, 0.875, 0.875, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 0.125, 1.0},
    {0.0, -1.0, 0.0, 1.0, 0.0, 1.0},
    {0.0, 0.0, 0.0, 0.125, 1.0, 0.125},
    {0.0, 0.0, 0.875, 0.125, 1.0, 1.0},
    {0.875, 0.0, 0.0, 1.0, 1.0, 0.125},
    {0.875, 0.0, 0.875, 1.0, 1.0, 1.0},
    {0.0, 0.875, 0.125, 1.0, 1.0, 0.875},
    {0.125, 0.875, 0.0, 0.875, 1.0, 0.125},
    {0.125, 0.875, 0.875, 0.875, 1.0, 1.0},
    {0.0, 0.0, 0.0, 0.125, 1.0, 0.125},
    {0.0, 0.0, 0.875, 0.125, 1.0, 1.0},
    {0.875, 0.0, 0.0, 1.0, 1.0, 0.125},
    {0.875, 0.0, 0.875, 1.0, 1.0, 1.0},
    {0.0, 0.875, 0.125, 1.0, 1.0, 0.875},
    {0.125, 0.875, 0.0, 0.875, 1.0, 0.125},
    {0.125, 0.875, 0.875, 0.875, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 0.125, 1.0},
    {0.0, -1.0, 0.0, 1.0, 0.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 0.125, 1.0},
    {0.0, 0.125, 0.0, 0.125, 1.0, 0.125},
    {0.0, 0.125, 0.875, 0.125, 1.0, 1.0},
    {0.875, 0.125, 0.0, 1.0, 1.0, 0.125},
    {0.875, 0.125, 0.875, 1.0, 1.0, 1.0},
    {0.0, 0.875, 0.125, 1.0, 1.0, 0.875},
    {0.125, 0.875, 0.0, 0.875, 1.0, 0.125},
    {0.125, 0.875, 0.875, 0.875, 1.0, 1.0},
    {0.0625, 0.0, 0.0625, 0.9375, 0.9375, 0.9375},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 0.8999999761581421, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0625, 0.0, 0.0625, 0.9375, 1.0, 0.9375},
    {0.0, 0.0, 0.8125, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.8125, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 0.1875, 1.0},
    {0.0, 0.0, 0.0, 1.0, 0.1875, 1.0},
    {0.375, 0.0, 0.375, 0.625, 1.5, 0.625},
    {0.375, 0.0, 0.375, 0.625, 1.0, 0.625},
    {0.25, 0.0, 0.25, 0.75, 1.5, 0.75},
    {0.25, 0.0, 0.25, 0.75, 1.0, 0.75},
    {0.0, 0.0, 0.375, 1.0, 1.0, 0.625},
    {0.0, 0.0, 0.8125, 0.1875, 0.5625, 1.0},
    {0.8125, 0.0, 0.8125, 1.0, 0.5625, 1.0},
    {0.0, 0.1875, 0.0, 1.0, 0.5625, 0.8125},
    {0.1875, 0.1875, 0.8125, 0.8125, 0.5625, 1.0},
    {0.0, 0.0, 0.8125, 0.1875, 0.5625, 1.0},
    {0.8125, 0.0, 0.8125, 1.0, 0.5625, 1.0},
    {0.0, 0.1875, 0.0, 1.0, 0.5625, 0.8125},
    {0.1875, 0.1875, 0.8125, 0.8125, 0.5625, 1.0},
    {0.3125, 0.5, 0.75, 0.6875, 0.6875, 1.0},
    {0.1875, 0.5625, 0.5625, 0.3125, 0.6875, 1.0},
    {0.3125, 0.5625, 0.5625, 0.8125, 0.6875, 0.75},
    {0.6875, 0.5625, 0.75, 0.8125, 0.6875, 1.0},
    {0.3125, 0.5, 0.75, 0.6875, 0.6875, 1.0},
    {0.1875, 0.5625, 0.5625, 0.3125, 0.6875, 1.0},
    {0.3125, 0.5625, 0.5625, 0.8125, 0.6875, 0.75},
    {0.6875, 0.5625, 0.75, 0.8125, 0.6875, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.375, 1.0, 1.0, 0.625},
    {0.0, 0.375, 0.0, 1.0, 0.75, 1.0},
    {0.0, 0.375, 0.0, 1.0, 0.75, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 0.125, 1.0, 0.25},
    {0.0, 0.0, 0.75, 0.125, 1.0, 1.0},
    {0.125, 0.0, 0.0, 0.25, 1.0, 0.125},
    {0.125, 0.0, 0.875, 0.25, 1.0, 1.0},
    {0.75, 0.0, 0.0, 1.0, 1.0, 0.125},
    {0.75, 0.0, 0.875, 1.0, 1.0, 1.0},
    {0.875, 0.0, 0.125, 1.0, 1.0, 0.25},
    {0.875, 0.0, 0.75, 1.0, 1.0, 0.875},
    {0.0, 0.1875, 0.25, 1.0, 0.25, 0.75},
    {0.125, 0.1875, 0.125, 0.875, 0.25, 0.25},
    {0.125, 0.1875, 0.75, 0.875, 0.25, 0.875},
    {0.25, 0.1875, 0.0, 0.75, 1.0, 0.125},
    {0.25, 0.1875, 0.875, 0.75, 1.0, 1.0},
    {0.0, 0.25, 0.25, 0.125, 1.0, 0.75},
    {0.875, 0.25, 0.25, 1.0, 1.0, 0.75},
    {0.0, 0.0, 0.0, 0.125, 1.0, 0.25},
    {0.0, 0.0, 0.75, 0.125, 1.0, 1.0},
    {0.125, 0.0, 0.0, 0.25, 1.0, 0.125},
    {0.125, 0.0, 0.875, 0.25, 1.0, 1.0},
    {0.75, 0.0, 0.0, 1.0, 1.0, 0.125},
    {0.75, 0.0, 0.875, 1.0, 1.0, 1.0},
    {0.875, 0.0, 0.125, 1.0, 1.0, 0.25},
    {0.875, 0.0, 0.75, 1.0, 1.0, 0.875},
    {0.0, 0.1875, 0.25, 1.0, 0.25, 0.75},
    {0.125, 0.1875, 0.125, 0.875, 0.25, 0.25},
    {0.125, 0.1875, 0.75, 0.875, 0.25, 0.875},
    {0.25, 0.1875, 0.0, 0.75, 1.0, 0.125},
    {0.25, 0.1875, 0.875, 0.75, 1.0, 1.0},
    {0.0, 0.25, 0.25, 0.125, 1.0, 0.75},
    {0.875, 0.25, 0.25, 1.0, 1.0, 0.75},
    {0.0, 0.0, 0.0, 0.125, 1.0, 0.25},
    {0.0, 0.0, 0.75, 0.125, 1.0, 1.0},
    {0.125, 0.0, 0.0, 0.25, 1.0, 0.125},
    {0.125, 0.0, 0.875, 0.25, 1.0, 1.0},
    {0.75, 0.0, 0.0, 1.0, 1.0, 0.125},
    {0.75, 0.0, 0.875, 1.0, 1.0, 1.0},
    {0.875, 0.0, 0.125, 1.0, 1.0, 0.25},
    {0.875, 0.0, 0.75, 1.0, 1.0, 0.875},
    {0.0, 0.1875, 0.25, 1.0, 0.75, 0.75},
    {0.125, 0.1875, 0.125, 0.875, 0.75, 0.25},
    {0.125, 0.1875, 0.75, 0.875, 0.75, 0.875},
    {0.25, 0.1875, 0.0, 0.75, 1.0, 0.125},
    {0.25, 0.1875, 0.875, 0.75, 1.0, 1.0},
    {0.0, 0.75, 0.25, 0.125, 1.0, 0.75},
    {0.875, 0.75, 0.25, 1.0, 1.0, 0.75},
    {0.0, 0.0, 0.0, 0.125, 1.0, 0.25},
    {0.0, 0.0, 0.75, 0.125, 1.0, 1.0},
    {0.125, 0.0, 0.0, 0.25, 1.0, 0.125},
    {0.125, 0.0, 0.875, 0.25, 1.0, 1.0},
    {0.75, 0.0, 0.0, 1.0, 1.0, 0.125},
    {0.75, 0.0, 0.875, 1.0, 1.0, 1.0},
    {0.875, 0.0, 0.125, 1.0, 1.0, 0.25},
    {0.875, 0.0, 0.75, 1.0, 1.0, 0.875},
    {0.0, 0.1875, 0.25, 1.0, 0.25, 0.75},
    {0.125, 0.1875, 0.125, 0.875, 0.25, 0.25},
    {0.125, 0.1875, 0.75, 0.875, 0.25, 0.875},
    {0.25, 0.1875, 0.0, 0.75, 1.0, 0.125},
    {0.25, 0.1875, 0.875, 0.75, 1.0, 1.0},
    {0.0, 0.25, 0.25, 0.125, 1.0, 0.75},
    {0.875, 0.25, 0.25, 1.0, 1.0, 0.75},
    {0.0, 0.0, 0.0, 0.125, 1.0, 0.25},
    {0.0, 0.0, 0.75, 0.125, 1.0, 1.0},
    {0.125, 0.0, 0.0, 0.25, 1.0, 0.125},
    {0.125, 0.0, 0.875, 0.25, 1.0, 1.0},
    {0.75, 0.0, 0.0, 1.0, 1.0, 0.125},
    {0.75, 0.0, 0.875, 1.0, 1.0, 1.0},
    {0.875, 0.0, 0.125, 1.0, 1.0, 0.25},
    {0.875, 0.0, 0.75, 1.0, 1.0, 0.875},
    {0.0, 0.1875, 0.25, 1.0, 0.25, 0.75},
    {0.125, 0.1875, 0.125, 0.875, 0.25, 0.25},
    {0.125, 0.1875, 0.75, 0.875, 0.25, 0.875},
    {0.25, 0.1875, 0.0, 0.75, 1.0, 0.125},
    {0.25, 0.1875, 0.875, 0.75, 1.0, 1.0},
    {0.0, 0.25, 0.25, 0.125, 1.0, 0.75},
    {0.875, 0.25, 0.25, 1.0, 1.0, 0.75},
    {0.0, 0.0, 0.0, 1.0, 0.25, 1.0},
    {0.0, 0.0, 0.0, 1.0, 0.375, 1.0},
    {0.0, 0.0, 0.0, 1.0, 0.5, 1.0},
    {0.0, 0.0, 0.0, 1.0, 0.5, 1.0},
    {0.0, 0.0, 0.0, 1.0, 0.9375, 1.0},
    {0.0, 0.0, 0.0, 1.0, 0.9375, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
    {0.0, 0.0, 0.0, 1.0, 0.5, 1.0},
    {0.0, 0.0, 0.0, 1.0, 0.5, 1.0},
    {0.35625000298023224, 0.0, 0.18958333507180214, 0.5437500029802322, 1.0, 0.37708333507180214},
    {0.26250000298023224, 0.0, 0.09583333507180214, 0.6375000029802322, 1.0, 0.47083333507180214},
    {0.26250000298023224, 0.0, 0.1875, 0.6375000029802322, 0.6875, 0.5625},
    {0.26250000298023224, 0.0, 0.1875, 0.6375000029802322, 0.6875, 0.5625},
    {0.26250000298023224, 0.0, 0.09583333507180214, 0.6375000029802322, 0.625, 0.47083333507180214},
    {0.125, 0.0, 0.125, 0.875, 0.8125, 0.875},
    {0.0625, 0.0, 0.0625, 0.9375, 0.875, 0.9375},
    {0.0625, 0.0, 0.0625, 0.9375, 0.875, 0.9375},
    {0.375, 0.0, 0.375, 0.625, 1.0, 0.625},
    {0.375, 0.0, 0.375, 0.625, 1.0, 0.625},
    {0.0625, 0.0, 0.0625, 0.9375, 0.09375, 0.9375},
    {0.0625, 0.0, 0.0625, 0.9375, 0.09375, 0.9375},
    {0.0, 0.0, 0.0, 1.0, 1.0, 1.0},
};

typedef struct {
    int32_t id;
    uint32_t flags;
    int32_t max_damage;
    int8_t equippable_slot;
    float use_speed_multiplier;
    bool use_can_sprint;
    const char *name;
} ExpectedItem;

/* ItemStack(item) default components: GLIDER, MAX_DAMAGE, EQUIPPABLE slot,
 * USE_EFFECTS speedMultiplier/canSprint (UseEffects.DEFAULT when absent). */
static const ExpectedItem expected_items[] = {
    {0, 0U, 0, -1, 0.2F, false, "minecraft:air"},
    {1, 0U, 0, -1, 0.2F, false, "minecraft:stone"},
    {974, MC777_ITEM_GLIDER, 432, MC777_SLOT_CHEST, 0.2F, false, "minecraft:elytra"},
    {1071, MC777_ITEM_LEATHER_BOOTS, 65, MC777_SLOT_FEET, 0.2F, false, "minecraft:leather_boots"},
    {1483, MC777_ITEM_TRIDENT, 250, -1, 0.2F, false, "minecraft:trident"},
    {1393, MC777_ITEM_FIREWORK_ROCKET, 0, -1, 0.2F, false, "minecraft:firework_rocket"},
    {1084, 0U, 363, MC777_SLOT_HEAD, 0.2F, false, "minecraft:diamond_helmet"},
    {1446, 0U, 336, MC777_SLOT_OFFHAND, 0.2F, false, "minecraft:shield"},
    {1008, 0U, 384, -1, 0.2F, false, "minecraft:bow"},
    {1491, 0U, 465, -1, 0.2F, false, "minecraft:crossbow"},
    {431, 0U, 0, MC777_SLOT_HEAD, 0.2F, false, "minecraft:carved_pumpkin"},
    {1450, 0U, 250, -1, 1.0F, true, "minecraft:iron_spear"},
};

/* every item whose default USE_EFFECTS has canSprint (the seven spears) */
static const int32_t expected_can_sprint_items[] = {1447, 1448, 1449, 1450, 1451, 1452, 1453};

typedef struct {
    int32_t id;
    Mc777EntityKind kind;
    float width, height, eye_height;
    bool fixed;
    const char *name;
} ExpectedEntity;

/* BuiltInRegistries.ENTITY_TYPE.getId and EntityType.getDimensions() */
static const ExpectedEntity expected_entities[] = {
    {159, MC777_ENTITY_KIND_PLAYER, 0.6F, 1.8F, 1.62F, false, "minecraft:player"},
    {90, MC777_ENTITY_KIND_BOAT, 1.375F, 0.5625F, 0.5625F, false, "minecraft:oak_boat"},
    {115, MC777_ENTITY_KIND_SHULKER, 1.0F, 1.0F, 0.5F, false, "minecraft:shulker"},
    {59, MC777_ENTITY_KIND_HAPPY_GHAST, 4.0F, 4.0F, 2.6F, false, "minecraft:happy_ghast"},
    {54, MC777_ENTITY_KIND_FIREWORK_ROCKET, 0.25F, 0.25F, 0.2125F, false, "minecraft:firework_rocket"},
    {154, MC777_ENTITY_KIND_OTHER, 0.6F, 1.95F, 1.74F, false, "minecraft:zombie"},
};

/* Attributes.* in Mc777AttributeId order: key, BuiltInRegistries.ATTRIBUTE
 * id, getDefaultValue, RangedAttribute getMinValue/getMaxValue */
static const Mc777AttributeDef expected_attributes[MC777_ATTR_COUNT] = {
    {"minecraft:movement_speed", 26, 0.7, 0.0, 1024.0},
    {"minecraft:jump_strength", 19, 0.41999998688697815, 0.0, 32.0},
    {"minecraft:gravity", 18, 0.08, -1.0, 1.0},
    {"minecraft:step_height", 33, 0.6, 0.0, 10.0},
    {"minecraft:scale", 30, 1.0, 0.0625, 16.0},
    {"minecraft:safe_fall_distance", 29, 3.0, -1024.0, 1024.0},
    {"minecraft:fall_damage_multiplier", 14, 1.0, 0.0, 100.0},
    {"minecraft:water_movement_efficiency", 37, 0.0, 0.0, 1.0},
    {"minecraft:movement_efficiency", 25, 0.0, 0.0, 1.0},
    {"minecraft:sneaking_speed", 31, 0.3, 0.0, 1.0},
    {"minecraft:friction_modifier", 17, 1.0, 0.0, 2048.0},
    {"minecraft:air_drag_modifier", 0, 1.0, 0.0, 2048.0},
    {"minecraft:bounciness", 9, 0.0, 0.0, 1.0},
    {"minecraft:knockback_resistance", 20, 0.0, -2.0, 1.0},
    {"minecraft:explosion_knockback_resistance", 12, 0.0, 0.0, 1.0},
    {"minecraft:max_health", 23, 20.0, 1.0, 1024.0},
    {"minecraft:block_interaction_range", 8, 4.5, 0.0, 64.0},
    {"minecraft:entity_interaction_range", 13, 3.0, 0.0, 64.0},
};

/* MobEffects.* in Mc777EffectId order: key, BuiltInRegistries.MOB_EFFECT id */
static const Mc777EffectDef expected_effects[MC777_EFFECT_COUNT] = {
    {"minecraft:speed", 0},
    {"minecraft:slowness", 1},
    {"minecraft:jump_boost", 7},
    {"minecraft:levitation", 24},
    {"minecraft:slow_falling", 27},
    {"minecraft:dolphins_grace", 29},
    {"minecraft:blindness", 14},
    {"minecraft:weaving", 36},
};

/* registry sizes printed by the probe */
#define EXPECTED_BLOCK_COUNT 1286
#define EXPECTED_ITEM_COUNT 1658
#define EXPECTED_ENTITY_TYPE_COUNT 161
#define EXPECTED_ATTRIBUTE_COUNT 40
#define EXPECTED_EFFECT_COUNT 40

/* ---- harness ---- */

static int failures;
static int checks;

#define CHECK(condition, ...) \
    do { \
        checks++; \
        if (!(condition)) { \
            failures++; \
            printf("FAIL %s:%d: ", __FILE__, __LINE__); \
            printf(__VA_ARGS__); \
            putchar('\n'); \
        } \
    } while (0)

#define TEST_MAX_CELLS 4096
#define TEST_MAX_BOXES 64

typedef struct {
    double v[6];
} TestBox;

/* VoxelShape.getCoords(axis).getDouble(index), offset layers applied in order */
static double test_coord(const Mc777ShapeAxis *axis, int index)
{
    double value;
    uint8_t layer;

    if (axis->parts > 0) {
        value = (double)index / (double)axis->parts;
    } else {
        value = axis->values != NULL ? axis->values[index] : axis->inline_values[index];
    }
    for (layer = 0; layer < axis->offset_count; layer++) value += axis->offsets[layer];
    return value;
}

static bool test_strip_full(const bool *cells, int xs, int ys, int zs, int start_z, int end_z, int x, int y)
{
    int z;

    if (x >= xs || y >= ys) return false;
    for (z = start_z; z < end_z; z++) {
        if (!cells[(x * ys + y) * zs + z]) return false;
    }
    return true;
}

static void test_clear_strip(bool *cells, int ys, int zs, int start_z, int end_z, int x, int y)
{
    int z;

    for (z = start_z; z < end_z; z++) cells[(x * ys + y) * zs + z] = false;
}

/* VoxelShape.toAabbs (forAllBoxes with merged neighbours), each box moved by offset */
static int test_boxes(uint16_t shape_id, const double offset[3], TestBox *out)
{
    Mc777Shape shape;
    bool cells[TEST_MAX_CELLS];
    const uint64_t *words;
    int xs, ys, zs, count = 0, x, y, z, index;

    if (!mc777_shape_from_id(shape_id, &shape)) return -1;
    xs = shape.discrete.x_size;
    ys = shape.discrete.y_size;
    zs = shape.discrete.z_size;
    if (xs * ys * zs > TEST_MAX_CELLS) return -1;
    words = shape.discrete.bits != NULL ? shape.discrete.bits : &shape.discrete.inline_bits;
    for (index = 0; index < xs * ys * zs; index++) {
        cells[index] = ((words[index / 64] >> (index % 64)) & 1U) != 0U;
    }
    for (y = 0; y < ys; y++) {
        for (x = 0; x < xs; x++) {
            int start = -1;

            for (z = 0; z <= zs; z++) {
                int end_x = x, end_y = y, cx;

                if (z < zs && cells[(x * ys + y) * zs + z]) {
                    if (start == -1) start = z;
                    continue;
                }
                if (start == -1) continue;
                test_clear_strip(cells, ys, zs, start, z, x, y);
                while (test_strip_full(cells, xs, ys, zs, start, z, end_x + 1, y)) {
                    test_clear_strip(cells, ys, zs, start, z, end_x + 1, y);
                    end_x++;
                }
                for (;;) {
                    bool full = true;

                    for (cx = x; cx <= end_x && full; cx++) {
                        full = test_strip_full(cells, xs, ys, zs, start, z, cx, end_y + 1);
                    }
                    if (!full) break;
                    for (cx = x; cx <= end_x; cx++) test_clear_strip(cells, ys, zs, start, z, cx, end_y + 1);
                    end_y++;
                }
                if (count == TEST_MAX_BOXES) return -1;
                out[count].v[0] = test_coord(&shape.axes[MC777_AXIS_X], x) + offset[0];
                out[count].v[1] = test_coord(&shape.axes[MC777_AXIS_Y], y) + offset[1];
                out[count].v[2] = test_coord(&shape.axes[MC777_AXIS_Z], start) + offset[2];
                out[count].v[3] = test_coord(&shape.axes[MC777_AXIS_X], end_x + 1) + offset[0];
                out[count].v[4] = test_coord(&shape.axes[MC777_AXIS_Y], end_y + 1) + offset[1];
                out[count].v[5] = test_coord(&shape.axes[MC777_AXIS_Z], z) + offset[2];
                count++;
                start = -1;
            }
        }
    }
    return count;
}

static const double no_offset[3] = {0.0, 0.0, 0.0};

static void check_boxes(const char *what, int32_t state, uint16_t shape_id, const double offset[3], int first, int count)
{
    TestBox boxes[TEST_MAX_BOXES];
    int got = test_boxes(shape_id, offset, boxes), index, k;

    CHECK(got == count, "state %d %s (shape %u): %d boxes, Mojang has %d", (int)state, what, (unsigned)shape_id, got, count);
    if (got != count) return;
    for (index = 0; index < count; index++) {
        for (k = 0; k < 6; k++) {
            CHECK(boxes[index].v[k] == expected_boxes[first + index][k],
                "state %d %s box %d[%d]: %.17g, Mojang has %.17g", (int)state, what, index, k,
                boxes[index].v[k], expected_boxes[first + index][k]);
        }
    }
}

static void check_float(const char *what, int32_t state, float got, float want)
{
    CHECK(got == want, "state %d %s: %.9g, Mojang has %.9g", (int)state, what, (double)got, (double)want);
}

static void check_state(const ExpectedState *e)
{
    const Mc777BlockPhys *p = mc777_block_phys(e->state);
    const char *name = mc777_block_name(e->state);
    const double *collision_offset = e->collision_kind == MC777_COLLISION_OFFSET ? e->offset : no_offset;
    const double *outline_offset = (e->flags & MC777_BP_OUTLINE_OFFSET) != 0U ? e->offset : no_offset;

    CHECK(p != NULL, "state %d has no record", (int)e->state);
    if (p == NULL) return;
    CHECK(name != NULL && strcmp(name, e->name) == 0, "state %d name %s, Mojang has %s",
        (int)e->state, name != NULL ? name : "(null)", e->name);
    CHECK(p->block_id == e->block_id, "state %d block id %u, Mojang has %u", (int)e->state,
        (unsigned)p->block_id, (unsigned)e->block_id);
    CHECK(p->kind == (uint8_t)e->kind, "state %d kind %u, expected %u", (int)e->state, (unsigned)p->kind, (unsigned)e->kind);
    CHECK(p->collision_kind == (uint8_t)e->collision_kind, "state %d collision kind %u, expected %u", (int)e->state,
        (unsigned)p->collision_kind, (unsigned)e->collision_kind);
    CHECK(p->entity_inside_kind == (uint8_t)e->inside_kind, "state %d entity-inside kind %u, expected %u",
        (int)e->state, (unsigned)p->entity_inside_kind, (unsigned)e->inside_kind);
    CHECK(p->offset_type == (uint8_t)e->offset_type, "state %d offset type %u, Mojang has %u", (int)e->state,
        (unsigned)p->offset_type, (unsigned)e->offset_type);
    CHECK(p->flags == e->flags, "state %d flags 0x%08X, Mojang has 0x%08X", (int)e->state,
        (unsigned)p->flags, (unsigned)e->flags);
    CHECK(p->face_sturdy_full == e->face_full && p->face_sturdy_center == e->face_center
        && p->face_sturdy_rigid == e->face_rigid, "state %d face masks %u/%u/%u, Mojang has %u/%u/%u",
        (int)e->state, (unsigned)p->face_sturdy_full, (unsigned)p->face_sturdy_center, (unsigned)p->face_sturdy_rigid,
        (unsigned)e->face_full, (unsigned)e->face_center, (unsigned)e->face_rigid);
    CHECK(p->facing == e->facing, "state %d facing %u, Mojang has %u", (int)e->state, (unsigned)p->facing,
        (unsigned)e->facing);
    check_float("max horizontal offset", e->state, p->max_horizontal_offset, e->max_horizontal_offset);
    check_float("max vertical offset", e->state, p->max_vertical_offset, e->max_vertical_offset);
    check_float("friction", e->state, p->friction, e->friction);
    check_float("speed factor", e->state, p->speed_factor, e->speed_factor);
    check_float("jump factor", e->state, p->jump_factor, e->jump_factor);
    check_float("bounce restitution", e->state, p->bounce_restitution, e->bounce_restitution);
    check_float("fall distance reduction", e->state, p->fall_distance_reduction, e->fall_distance_reduction);
    CHECK(p->fluid == (uint8_t)e->fluid && p->fluid_amount == e->fluid_amount, "state %d fluid %u/%u, Mojang has %u/%u",
        (int)e->state, (unsigned)p->fluid, (unsigned)p->fluid_amount, (unsigned)e->fluid, (unsigned)e->fluid_amount);
    check_float("fluid own height", e->state, p->fluid_own_height, e->fluid_own_height);
    check_boxes("collision", e->state, p->collision_shape, collision_offset, e->collision_first, e->collision_count);
    check_boxes("collision alt", e->state, p->collision_shape_alt, no_offset, e->alt_first, e->alt_count);
    check_boxes("collision alt2", e->state, p->collision_shape_alt2, no_offset, e->alt2_first, e->alt2_count);
    check_boxes("outline", e->state, p->outline_shape, outline_offset, e->outline_first, e->outline_count);
    if (e->inside_kind == MC777_INSIDE_SHAPE) {
        check_boxes("entity inside", e->state, p->entity_inside_shape, no_offset, e->inside_first, e->inside_count);
    } else {
        CHECK(p->entity_inside_shape == MC777_SHAPE_ID_BLOCK, "state %d entity-inside shape %u is not Shapes.block()",
            (int)e->state, (unsigned)p->entity_inside_shape);
    }
}

/* the cases the plan names, spelled out */
static void check_named_cases(void)
{
    const Mc777BlockPhys *p;
    TestBox boxes[TEST_MAX_BOXES];
    int32_t state;

    p = mc777_block_phys(5474);
    CHECK(p != NULL && test_boxes(p->collision_shape, no_offset, boxes) == 2
        && boxes[0].v[0] == 0.0 && boxes[0].v[1] == 0.0 && boxes[0].v[2] == 0.0
        && boxes[0].v[3] == 1.0 && boxes[0].v[4] == 0.5 && boxes[0].v[5] == 1.0
        && boxes[1].v[0] == 0.0 && boxes[1].v[1] == 0.5 && boxes[1].v[2] == 0.0
        && boxes[1].v[3] == 1.0 && boxes[1].v[4] == 1.0 && boxes[1].v[5] == 0.5,
        "oak_stairs 5474 collision is not [0,0,0->1,0.5,1] + [0,0.5,0->1,1,0.5]");
    p = mc777_block_phys(8597);
    CHECK(p != NULL && p->friction == 0.98F && p->kind == MC777_BLOCK_KIND_ICE, "ice friction is not 0.98f");
    p = mc777_block_phys(8668);
    CHECK(p != NULL && p->speed_factor == 0.4F, "soul_sand speed factor is not 0.4f");
    p = mc777_block_phys(25173);
    CHECK(p != NULL && p->jump_factor == 0.5F && p->speed_factor == 0.4F && p->kind == MC777_BLOCK_KIND_HONEY,
        "honey_block jump factor is not 0.5f");
    p = mc777_block_phys(7308);
    CHECK(p != NULL && (p->flags & MC777_BP_TAG_CLIMBABLE) != 0U && p->kind == MC777_BLOCK_KIND_LADDER,
        "ladder is not climbable");
    p = mc777_block_phys(24094);
    CHECK(p != NULL && p->collision_kind == MC777_COLLISION_SCAFFOLDING && p->kind == MC777_BLOCK_KIND_SCAFFOLDING,
        "scaffolding collision is not context dependent");
    p = mc777_block_phys(14379);
    CHECK(p != NULL && p->bounce_restitution == 1.0F && p->friction == 0.8F
        && (p->flags & (MC777_BP_STEP_ON | MC777_BP_FALL_ON)) == (MC777_BP_STEP_ON | MC777_BP_FALL_ON),
        "slime_block bounce/friction/stepOn/fallOn");
    p = mc777_block_phys(2362);
    CHECK(p != NULL && p->kind == MC777_BLOCK_KIND_COBWEB && p->collision_shape == MC777_SHAPE_ID_EMPTY
        && (p->flags & MC777_BP_ENTITY_INSIDE) != 0U, "cobweb");
    p = mc777_block_phys(30519);
    CHECK(p != NULL && p->kind == MC777_BLOCK_KIND_POWDER_SNOW && p->collision_kind == MC777_COLLISION_POWDER_SNOW
        && p->entity_inside_kind == MC777_INSIDE_COLLISION_OR_BLOCK, "powder_snow");
    /* water: level 0 is the source, 1..7 flow with amount 8 - level, 8..15 fall with amount 8 */
    for (state = 89; state < 105; state++) {
        int level = (int)(state - 89);
        int amount = level == 0 ? 8 : level < 8 ? 8 - level : 8;

        p = mc777_block_phys(state);
        CHECK(p != NULL && p->kind == MC777_BLOCK_KIND_WATER && p->fluid_amount == (uint8_t)amount
            && p->fluid == (uint8_t)(level == 0 ? MC777_FLUID_WATER : MC777_FLUID_FLOWING_WATER)
            && ((p->flags & MC777_BP_FLUID_FALLING) != 0U) == (level >= 8)
            && p->fluid_own_height == (float)amount / 9.0F,
            "water level %d", level);
    }
    CHECK(mc777_block_phys(0)->collision_shape == MC777_SHAPE_ID_EMPTY, "air collision is not Shapes.empty()");
    CHECK(mc777_block_phys(1)->collision_shape == MC777_SHAPE_ID_BLOCK, "stone collision is not Shapes.block()");
}

static void check_whole_table(void)
{
    uint32_t shapes = mc777_shape_table_size();
    uint32_t id;
    int32_t state;
    uint16_t previous_block = 0;
    Mc777Shape shape;

    CHECK(mc777_block_phys(-1) == NULL && mc777_block_phys(MC777_BLOCK_STATE_COUNT) == NULL, "out-of-range states");
    CHECK(mc777_block_name(-1) == NULL && mc777_block_name(MC777_BLOCK_STATE_COUNT) == NULL, "out-of-range names");
    CHECK(shapes > 1U && shapes < MC777_SHAPE_ID_RUNTIME, "shape table size %u", (unsigned)shapes);
    CHECK(!mc777_shape_from_id((uint16_t)shapes, &shape), "shape id past the table");
    CHECK(!mc777_shape_from_id(MC777_SHAPE_ID_RUNTIME, &shape), "runtime shape id");
    CHECK(!mc777_shape_from_id(0, NULL), "NULL output");

    CHECK(mc777_shape_from_id(MC777_SHAPE_ID_EMPTY, &shape) && shape.kind == MC777_SHAPE_KIND_ARRAY
        && shape.id == MC777_SHAPE_ID_EMPTY && shape.discrete.x_size == 0 && shape.discrete.y_size == 0
        && shape.discrete.z_size == 0 && shape.axes[0].parts == 0 && shape.axes[0].values != NULL
        && shape.axes[0].values[0] == 0.0, "Shapes.empty() layout");
    CHECK(mc777_shape_from_id(MC777_SHAPE_ID_BLOCK, &shape) && shape.kind == MC777_SHAPE_KIND_CUBE
        && shape.id == MC777_SHAPE_ID_BLOCK && shape.discrete.x_size == 1 && shape.discrete.y_size == 1
        && shape.discrete.z_size == 1 && shape.discrete.bits == NULL && shape.discrete.inline_bits == 1U
        && shape.axes[0].parts == 1 && shape.axes[1].parts == 1 && shape.axes[2].parts == 1, "Shapes.block() layout");

    for (id = 0; id < shapes; id++) {
        int axis;
        bool ok = mc777_shape_from_id((uint16_t)id, &shape) && shape.id == id;

        for (axis = 0; ok && axis < 3; axis++) {
            int size = axis == 0 ? shape.discrete.x_size : axis == 1 ? shape.discrete.y_size : shape.discrete.z_size;
            int index;

            ok = shape.axes[axis].offset_count == 0U
                && (shape.axes[axis].parts > 0 ? shape.axes[axis].parts == size : shape.axes[axis].values != NULL);
            for (index = 0; ok && index < size; index++) {
                ok = test_coord(&shape.axes[axis], index) < test_coord(&shape.axes[axis], index + 1);
            }
        }
        ok = ok && shape.discrete.x_min <= shape.discrete.x_size && shape.discrete.x_max <= shape.discrete.x_size
            && shape.discrete.y_max <= shape.discrete.y_size && shape.discrete.z_max <= shape.discrete.z_size
            && (shape.kind == MC777_SHAPE_KIND_ARRAY || shape.kind == MC777_SHAPE_KIND_CUBE);
        CHECK(ok, "shape %u is malformed", (unsigned)id);
    }

    for (state = 0; state < MC777_BLOCK_STATE_COUNT; state++) {
        const Mc777BlockPhys *p = mc777_block_phys(state);
        const char *name = mc777_block_name(state);
        bool ok = p != NULL && name != NULL && strncmp(name, "minecraft:", 10) == 0
            && p->block_id < EXPECTED_BLOCK_COUNT && p->block_id >= previous_block
            && p->collision_shape < shapes && p->collision_shape_alt < shapes && p->collision_shape_alt2 < shapes
            && p->outline_shape < shapes && p->entity_inside_shape < shapes
            && p->kind <= MC777_BLOCK_KIND_CAULDRON && p->collision_kind <= MC777_COLLISION_MOVING_PISTON
            && p->entity_inside_kind <= MC777_INSIDE_COLLISION_OR_BLOCK && p->offset_type <= MC777_OFFSET_XYZ
            && (p->facing <= MC777_DIRECTION_EAST || p->facing == MC777_NO_DIRECTION)
            && p->fluid <= MC777_FLUID_LAVA && p->fluid_amount <= 8U
            && p->face_sturdy_full < 64U && p->face_sturdy_center < 64U && p->face_sturdy_rigid < 64U;

        if (!ok) {
            CHECK(ok, "state %d record is malformed", (int)state);
            break;
        }
        previous_block = p->block_id;
    }
    CHECK(previous_block == EXPECTED_BLOCK_COUNT - 1, "last block id %u", (unsigned)previous_block);
}

static void check_registries(void)
{
    size_t index;
    int attribute, effect;
    int32_t item;
    int can_sprint = 0;

    for (index = 0; index < sizeof(expected_items) / sizeof(expected_items[0]); index++) {
        const ExpectedItem *e = &expected_items[index];
        const Mc777ItemPhys *p = mc777_item_phys(e->id);

        CHECK(p != NULL && p->flags == e->flags && p->max_damage == e->max_damage
            && p->equippable_slot == e->equippable_slot && p->use_speed_multiplier == e->use_speed_multiplier
            && mc777_item_use_can_sprint(e->id) == e->use_can_sprint, "item %d %s", (int)e->id, e->name);
    }
    for (item = 0; item < EXPECTED_ITEM_COUNT; item++) {
        if (mc777_item_use_can_sprint(item)) can_sprint++;
    }
    CHECK(can_sprint == (int)(sizeof(expected_can_sprint_items) / sizeof(expected_can_sprint_items[0])),
        "%d items can sprint", can_sprint);
    for (index = 0; index < sizeof(expected_can_sprint_items) / sizeof(expected_can_sprint_items[0]); index++) {
        CHECK(mc777_item_use_can_sprint(expected_can_sprint_items[index]), "item %d canSprint",
            (int)expected_can_sprint_items[index]);
    }
    CHECK(mc777_item_phys(-1) == NULL && mc777_item_phys(EXPECTED_ITEM_COUNT) == NULL
        && mc777_item_phys(EXPECTED_ITEM_COUNT - 1) != NULL && !mc777_item_use_can_sprint(-1), "item id range");

    for (index = 0; index < sizeof(expected_entities) / sizeof(expected_entities[0]); index++) {
        const ExpectedEntity *e = &expected_entities[index];
        const Mc777EntityTypeInfo *p = mc777_entity_type_info(e->id);

        CHECK(p != NULL && p->kind == (uint8_t)e->kind && p->dimensions.width == e->width
            && p->dimensions.height == e->height && p->dimensions.eye_height == e->eye_height
            && p->dimensions.fixed == e->fixed, "entity type %d %s", (int)e->id, e->name);
    }
    CHECK(mc777_entity_type_info(-1) == NULL && mc777_entity_type_info(EXPECTED_ENTITY_TYPE_COUNT) == NULL
        && mc777_entity_type_info(EXPECTED_ENTITY_TYPE_COUNT - 1) != NULL, "entity type id range");

    for (attribute = 0; attribute < (int)MC777_ATTR_COUNT; attribute++) {
        const Mc777AttributeDef *e = &expected_attributes[attribute];
        const Mc777AttributeDef *p = mc777_attribute_def((Mc777AttributeId)attribute);

        CHECK(p != NULL && strcmp(p->name, e->name) == 0 && p->registry_id == e->registry_id
            && p->default_value == e->default_value && p->min_value == e->min_value && p->max_value == e->max_value,
            "attribute %s", e->name);
        CHECK(mc777_attribute_from_registry_id(e->registry_id) == attribute, "attribute id %d", (int)e->registry_id);
        CHECK(mc777_attribute_from_name(e->name) == attribute, "attribute name %s", e->name);
        CHECK(mc777_attribute_from_name(e->name + 10) == attribute, "attribute path %s", e->name + 10);
    }
    CHECK(mc777_attribute_def(MC777_ATTR_COUNT) == NULL, "attribute past the enum");
    CHECK(mc777_attribute_from_registry_id(1) == -1 /* minecraft:armor */ && mc777_attribute_from_registry_id(-1) == -1
        && mc777_attribute_from_registry_id(EXPECTED_ATTRIBUTE_COUNT) == -1
        && mc777_attribute_from_registry_id(EXPECTED_ATTRIBUTE_COUNT - 1) == -1, "unmodelled attribute ids");
    CHECK(mc777_attribute_from_name("minecraft:armor") == -1 && mc777_attribute_from_name(NULL) == -1
        && mc777_attribute_from_name("other:gravity") == -1 && mc777_attribute_from_name("") == -1,
        "unmodelled attribute names");

    for (effect = 0; effect < (int)MC777_EFFECT_COUNT; effect++) {
        const Mc777EffectDef *e = &expected_effects[effect];
        const Mc777EffectDef *p = mc777_effect_def((Mc777EffectId)effect);

        CHECK(p != NULL && strcmp(p->name, e->name) == 0 && p->registry_id == e->registry_id, "effect %s", e->name);
        CHECK(mc777_effect_from_registry_id(e->registry_id) == effect, "effect id %d", (int)e->registry_id);
        CHECK(mc777_effect_from_name(e->name) == effect, "effect name %s", e->name);
        CHECK(mc777_effect_from_name(e->name + 10) == effect, "effect path %s", e->name + 10);
    }
    CHECK(mc777_effect_def(MC777_EFFECT_COUNT) == NULL, "effect past the enum");
    CHECK(mc777_effect_from_registry_id(2) == -1 /* minecraft:haste */ && mc777_effect_from_registry_id(-1) == -1
        && mc777_effect_from_registry_id(EXPECTED_EFFECT_COUNT) == -1, "unmodelled effect ids");
    CHECK(mc777_effect_from_name("minecraft:haste") == -1 && mc777_effect_from_name(NULL) == -1,
        "unmodelled effect names");
}

int main(void)
{
    size_t index;
    size_t count = sizeof(expected_states) / sizeof(expected_states[0]);

    for (index = 0; index < count; index++) check_state(&expected_states[index]);
    check_named_cases();
    check_whole_table();
    check_registries();
    if (failures != 0) {
        printf("FAIL medium blockdata: %d of %d checks failed\n", failures, checks);
        return 1;
    }
    printf("PASS medium blockdata (%u sampled states, %d checks)\n", (unsigned)count, checks);
    return 0;
}

#endif /* MC_MEDIUM_AVAILABLE */
