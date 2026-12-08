/* MEDIUM world tests (Task 6, WORLD slot): the 26.3 client world model
 * (ClientChunkCache columns, LevelChunkSection with vanilla
 * PalettedContainer storage), the 777 world packets (level_chunk_with_light,
 * forget_level_chunk, block_update, section_blocks_update, the world border
 * packets, set_time and the entity packets of the tracked collidable
 * entities), the collision getters (BlockCollisions, clip,
 * forEachBlockIntersectedBetween, findSupportingBlock), the WorldBorder and
 * the boat and shulker tracking used by getEntityCollisions.
 *
 * Every expected value was computed by running Mojang 26.3 code (the
 * registries bootstrapped headless): packet bodies come from the vanilla
 * STREAM_CODECs, block states from LevelChunkSection.getBlockState,
 * collision results from BlockCollisions / BlockGetter.clip /
 * BlockGetter.forEachBlockIntersectedBetween on a CollisionGetter holding the
 * same blocks, border values from WorldBorder, boat and shulker values from
 * EntityDimensions, VecDeltaCodec, the LinearInterpolationHandler step and
 * Shulker.getProgressAabb. Doubles and floats are compared bit for bit. The
 * level chunk built below with the LOW writers is byte-identical to the
 * packet the Mojang encoder produced (same length and FNV-1a hash). No
 * Mojang code is part of this file.
 *
 * The WORLD functions are static, so this file includes api.c. The Makefile
 * links api.c as well, so every public definition of this copy is renamed
 * below; the list follows tests/public_symbols.txt (a public symbol missing
 * here shows up as a duplicate-symbol link error).
 *
 * Storage and packet checks need only WORLD and always run. Groups that need
 * the MATH slot (positions, AABBs, VoxelShapes), the GENERATED-777 tables
 * (block shapes, entity types) or the FLUID slot (fluid shapes, for the one
 * ClipContext.Fluid.ANY ray) print SKIP while those slots are stubs;
 * MC_WORLD_REQUIRE_PHYSICS=1 turns every SKIP into a failure. */

#define mc776_play_serverbound_block_dig_decode    worldtest_mc776_play_serverbound_block_dig_decode
#define mc776_play_serverbound_block_dig_encode    worldtest_mc776_play_serverbound_block_dig_encode
#define mc776_play_serverbound_use_item_decode     worldtest_mc776_play_serverbound_use_item_decode
#define mc776_play_serverbound_use_item_encode     worldtest_mc776_play_serverbound_use_item_encode
#define mc_attribute_iterator_next                 worldtest_mc_attribute_iterator_next
#define mc_backend_name                            worldtest_mc_backend_name
#define mc_block_change_iterator_next              worldtest_mc_block_change_iterator_next
#define mc_canonical_header_init                   worldtest_mc_canonical_header_init
#define mc_chunk_section_block_state               worldtest_mc_chunk_section_block_state
#define mc_chunk_section_iterator_init             worldtest_mc_chunk_section_iterator_init
#define mc_chunk_section_iterator_next             worldtest_mc_chunk_section_iterator_next
#define mc_client_attack_entity                    worldtest_mc_client_attack_entity
#define mc_client_backend                          worldtest_mc_client_backend
#define mc_client_click_container_button           worldtest_mc_client_click_container_button
#define mc_client_click_window                     worldtest_mc_client_click_window
#define mc_client_close_window                     worldtest_mc_client_close_window
#define mc_client_connect                          worldtest_mc_client_connect
#define mc_client_connect_profile                  worldtest_mc_client_connect_profile
#define mc_client_create                           worldtest_mc_client_create
#define mc_client_destroy                          worldtest_mc_client_destroy
#define mc_client_dig_block                        worldtest_mc_client_dig_block
#define mc_client_disconnect                       worldtest_mc_client_disconnect
#define mc_client_open                             worldtest_mc_client_open
#define mc_client_place_block                      worldtest_mc_client_place_block
#define mc_client_poll                             worldtest_mc_client_poll
#define mc_client_protocol                         worldtest_mc_client_protocol
#define mc_client_request_respawn                  worldtest_mc_client_request_respawn
#define mc_client_run                              worldtest_mc_client_run
#define mc_client_select_hotbar_slot               worldtest_mc_client_select_hotbar_slot
#define mc_client_send                             worldtest_mc_client_send
#define mc_client_send_batch                       worldtest_mc_client_send_batch
#define mc_client_send_client_information          worldtest_mc_client_send_client_information
#define mc_client_send_command                     worldtest_mc_client_send_command
#define mc_client_send_entity_action               worldtest_mc_client_send_entity_action
#define mc_client_send_named                       worldtest_mc_client_send_named
#define mc_client_send_player_abilities            worldtest_mc_client_send_player_abilities
#define mc_client_send_player_input                worldtest_mc_client_send_player_input
#define mc_client_send_player_position             worldtest_mc_client_send_player_position
#define mc_client_set_automatic_replies            worldtest_mc_client_set_automatic_replies
#define mc_client_set_backend                      worldtest_mc_client_set_backend
#define mc_client_set_compression                  worldtest_mc_client_set_compression
#define mc_client_set_local_address                worldtest_mc_client_set_local_address
#define mc_client_set_creative_slot                worldtest_mc_client_set_creative_slot
#define mc_client_set_creative_slot_damage         worldtest_mc_client_set_creative_slot_damage
#define mc_client_set_read_timeout                 worldtest_mc_client_set_read_timeout
#define mc_client_set_state                        worldtest_mc_client_set_state
#define mc_client_set_stream_transforms            worldtest_mc_client_set_stream_transforms
#define mc_client_shutdown_write                   worldtest_mc_client_shutdown_write
#define mc_client_state                            worldtest_mc_client_state
#define mc_client_swing_arm                        worldtest_mc_client_swing_arm
#define mc_client_traffic                          worldtest_mc_client_traffic
#define mc_client_use_item                         worldtest_mc_client_use_item
#define mc_client_wait                             worldtest_mc_client_wait
#define mc_client_wait_closed                      worldtest_mc_client_wait_closed
#define mc_decode_canonical_action                 worldtest_mc_decode_canonical_action
#define mc_decode_canonical_block_change           worldtest_mc_decode_canonical_block_change
#define mc_decode_canonical_inventory              worldtest_mc_decode_canonical_inventory
#define mc_decode_canonical_movement               worldtest_mc_decode_canonical_movement
#define mc_decode_packet                           worldtest_mc_decode_packet
#define mc_entity_id_iterator_next                 worldtest_mc_entity_id_iterator_next
#define mc_entity_metadata_iterator                worldtest_mc_entity_metadata_iterator
#define mc_entity_metadata_iterator_next           worldtest_mc_entity_metadata_iterator_next
#define mc_entity_equipment_slot_supported         worldtest_mc_entity_equipment_slot_supported
#define mc_error_clear                             worldtest_mc_error_clear
#define mc_error_name                              worldtest_mc_error_name
#define mc_item_component_iterator_next            worldtest_mc_item_component_iterator_next
#define mc_item_components_iterator                worldtest_mc_item_components_iterator
#define mc_item_iterator_next                      worldtest_mc_item_iterator_next
#define mc_local_player_add_effect                 worldtest_mc_local_player_add_effect
#define mc_local_player_apply_packet               worldtest_mc_local_player_apply_packet
#define mc_local_player_create                     worldtest_mc_local_player_create
#define mc_local_player_destroy                    worldtest_mc_local_player_destroy
#define mc_local_player_reset                      worldtest_mc_local_player_reset
#define mc_local_player_set_abilities              worldtest_mc_local_player_set_abilities
#define mc_local_player_set_attribute_base         worldtest_mc_local_player_set_attribute_base
#define mc_local_player_set_game_mode              worldtest_mc_local_player_set_game_mode
#define mc_local_player_set_option                 worldtest_mc_local_player_set_option
#define mc_local_player_state                      worldtest_mc_local_player_state
#define mc_local_player_tick                       worldtest_mc_local_player_tick
#define mc_local_player_tick_move                  worldtest_mc_local_player_tick_move
#define mc_multi_block_change_iterator             worldtest_mc_multi_block_change_iterator
#define mc_offline_uuid                            worldtest_mc_offline_uuid
#define mc_packet_arm_animation                    worldtest_mc_packet_arm_animation
#define mc_packet_at                               worldtest_mc_packet_at
#define mc_packet_attack_entity                    worldtest_mc_packet_attack_entity
#define mc_packet_block_dig                        worldtest_mc_packet_block_dig
#define mc_packet_block_place                      worldtest_mc_packet_block_place
#define mc_packet_bool                             worldtest_mc_packet_bool
#define mc_packet_buffer_i32                       worldtest_mc_packet_buffer_i32
#define mc_packet_buffer_varint                    worldtest_mc_packet_buffer_varint
#define mc_packet_bytes                            worldtest_mc_packet_bytes
#define mc_packet_client_information               worldtest_mc_packet_client_information
#define mc_packet_close_window                     worldtest_mc_packet_close_window
#define mc_packet_command                          worldtest_mc_packet_command
#define mc_packet_container_button                 worldtest_mc_packet_container_button
#define mc_packet_count                            worldtest_mc_packet_count
#define mc_packet_decoded_size                     worldtest_mc_packet_decoded_size
#define mc_packet_double                           worldtest_mc_packet_double
#define mc_packet_empty_window_click               worldtest_mc_packet_empty_window_click
#define mc_packet_entity_action                    worldtest_mc_packet_entity_action
#define mc_packet_family                           worldtest_mc_packet_family
#define mc_packet_family_name                      worldtest_mc_packet_family_name
#define mc_packet_float                            worldtest_mc_packet_float
#define mc_packet_held_item_slot                   worldtest_mc_packet_held_item_slot
#define mc_packet_i16                              worldtest_mc_packet_i16
#define mc_packet_i32                              worldtest_mc_packet_i32
#define mc_packet_i64                              worldtest_mc_packet_i64
#define mc_packet_i8                               worldtest_mc_packet_i8
#define mc_packet_id                               worldtest_mc_packet_id
#define mc_packet_init                             worldtest_mc_packet_init
#define mc_packet_name                             worldtest_mc_packet_name
#define mc_packet_nbt                              worldtest_mc_packet_nbt
#define mc_packet_plain_item                       worldtest_mc_packet_plain_item
#define mc_packet_player_abilities                 worldtest_mc_packet_player_abilities
#define mc_packet_player_input                     worldtest_mc_packet_player_input
#define mc_packet_player_position                  worldtest_mc_packet_player_position
#define mc_packet_position                         worldtest_mc_packet_position
#define mc_packet_respawn_request                  worldtest_mc_packet_respawn_request
#define mc_packet_set_creative_slot                worldtest_mc_packet_set_creative_slot
#define mc_packet_set_creative_slot_damage         worldtest_mc_packet_set_creative_slot_damage
#define mc_packet_string                           worldtest_mc_packet_string
#define mc_packet_string_n                         worldtest_mc_packet_string_n
#define mc_packet_u16                              worldtest_mc_packet_u16
#define mc_packet_u32                              worldtest_mc_packet_u32
#define mc_packet_u64                              worldtest_mc_packet_u64
#define mc_packet_u8                               worldtest_mc_packet_u8
#define mc_packet_untrusted_component_item         worldtest_mc_packet_untrusted_component_item
#define mc_packet_use_item                         worldtest_mc_packet_use_item
#define mc_packet_uuid                             worldtest_mc_packet_uuid
#define mc_packet_varint                           worldtest_mc_packet_varint
#define mc_packet_varlong                          worldtest_mc_packet_varlong
#define mc_packet_window_click                     worldtest_mc_packet_window_click
#define mc_protocol_by_name                        worldtest_mc_protocol_by_name
#define mc_protocol_features                       worldtest_mc_protocol_features
#define mc_protocol_name                           worldtest_mc_protocol_name
#define mc_protocol_supported                      worldtest_mc_protocol_supported
#define mc_reader_block_change                     worldtest_mc_reader_block_change
#define mc_reader_clientbound_block_event          worldtest_mc_reader_clientbound_block_event
#define mc_reader_bool                             worldtest_mc_reader_bool
#define mc_reader_buffer_i32                       worldtest_mc_reader_buffer_i32
#define mc_reader_buffer_varint                    worldtest_mc_reader_buffer_varint
#define mc_reader_bytes                            worldtest_mc_reader_bytes
#define mc_reader_clientbound_entity_spawn         worldtest_mc_reader_clientbound_entity_spawn
#define mc_reader_clientbound_object_spawn         worldtest_mc_reader_clientbound_object_spawn
#define mc_reader_clientbound_world_particles      worldtest_mc_reader_clientbound_world_particles
#define mc_reader_clientbound_entity_status        worldtest_mc_reader_clientbound_entity_status
#define mc_reader_clientbound_entity_look          worldtest_mc_reader_clientbound_entity_look
#define mc_reader_clientbound_entity_move          worldtest_mc_reader_clientbound_entity_move
#define mc_reader_clientbound_entity_move_look     worldtest_mc_reader_clientbound_entity_move_look
#define mc_reader_clientbound_join_game            worldtest_mc_reader_clientbound_join_game
#define mc_reader_clientbound_living_entity_spawn  worldtest_mc_reader_clientbound_living_entity_spawn
#define mc_reader_clientbound_player_info          worldtest_mc_reader_clientbound_player_info
#define mc_reader_clientbound_player_remove        worldtest_mc_reader_clientbound_player_remove
#define mc_reader_clientbound_player_position      worldtest_mc_reader_clientbound_player_position
#define mc_reader_clientbound_remove_entities      worldtest_mc_reader_clientbound_remove_entities
#define mc_reader_clientbound_respawn              worldtest_mc_reader_clientbound_respawn
#define mc_reader_clientbound_system_chat          worldtest_mc_reader_clientbound_system_chat
#define mc_reader_clientbound_time_update          worldtest_mc_reader_clientbound_time_update
#define mc_reader_container_content                worldtest_mc_reader_container_content
#define mc_reader_container_data                   worldtest_mc_reader_container_data
#define mc_reader_container_open                   worldtest_mc_reader_container_open
#define mc_reader_double                           worldtest_mc_reader_double
#define mc_reader_entity_equipment                 worldtest_mc_reader_entity_equipment
#define mc_reader_entity_hand_use_metadata         worldtest_mc_reader_entity_hand_use_metadata
#define mc_reader_finish                           worldtest_mc_reader_finish
#define mc_reader_float                            worldtest_mc_reader_float
#define mc_reader_i16                              worldtest_mc_reader_i16
#define mc_reader_i32                              worldtest_mc_reader_i32
#define mc_reader_i64                              worldtest_mc_reader_i64
#define mc_reader_i8                               worldtest_mc_reader_i8
#define mc_reader_init                             worldtest_mc_reader_init
#define mc_reader_init_mode                        worldtest_mc_reader_init_mode
#define mc_reader_inventory_slot_update            worldtest_mc_reader_inventory_slot_update
#define mc_reader_item_stack                       worldtest_mc_reader_item_stack
#define mc_reader_nbt                              worldtest_mc_reader_nbt
#define mc_reader_nbt_name                         worldtest_mc_reader_nbt_name
#define mc_reader_nbt_value                        worldtest_mc_reader_nbt_value
#define mc_reader_plain_item                       worldtest_mc_reader_plain_item
#define mc_reader_position                         worldtest_mc_reader_position
#define mc_reader_remaining                        worldtest_mc_reader_remaining
#define mc_reader_scoreboard_display               worldtest_mc_reader_scoreboard_display
#define mc_reader_scoreboard_objective             worldtest_mc_reader_scoreboard_objective
#define mc_reader_scoreboard_reset                 worldtest_mc_reader_scoreboard_reset
#define mc_reader_scoreboard_score                 worldtest_mc_reader_scoreboard_score
#define mc_reader_skip                             worldtest_mc_reader_skip
#define mc_reader_string                           worldtest_mc_reader_string
#define mc_reader_string_bounded                   worldtest_mc_reader_string_bounded
#define mc_reader_u16                              worldtest_mc_reader_u16
#define mc_reader_u32                              worldtest_mc_reader_u32
#define mc_reader_u64                              worldtest_mc_reader_u64
#define mc_reader_u8                               worldtest_mc_reader_u8
#define mc_reader_uuid                             worldtest_mc_reader_uuid
#define mc_player_info_iterator                    worldtest_mc_player_info_iterator
#define mc_player_info_iterator_next               worldtest_mc_player_info_iterator_next
#define mc_player_remove_iterator                  worldtest_mc_player_remove_iterator
#define mc_session_client                          worldtest_mc_session_client
#define mc_session_connect                         worldtest_mc_session_connect
#define mc_session_create                          worldtest_mc_session_create
#define mc_session_destroy                         worldtest_mc_session_destroy
#define mc_session_player                          worldtest_mc_session_player
#define mc_session_poll                            worldtest_mc_session_poll
#define mc_session_set_callbacks                   worldtest_mc_session_set_callbacks
#define mc_session_tick                            worldtest_mc_session_tick
#define mc_session_world                           worldtest_mc_session_world
#define mc_uuid_iterator_next                      worldtest_mc_uuid_iterator_next
#define mc_reader_varint                           worldtest_mc_reader_varint
#define mc_reader_varlong                          worldtest_mc_reader_varlong
#define mc_remove_entities_iterator                worldtest_mc_remove_entities_iterator
#define mc_replay_reader_finish                    worldtest_mc_replay_reader_finish
#define mc_replay_reader_init                      worldtest_mc_replay_reader_init
#define mc_replay_reader_next                      worldtest_mc_replay_reader_next
#define mc_server_accept                           worldtest_mc_server_accept
#define mc_server_create                           worldtest_mc_server_create
#define mc_server_destroy                          worldtest_mc_server_destroy
#define mc_server_port                             worldtest_mc_server_port
#define mc_status_ping                             worldtest_mc_status_ping
#define mc_status_ping_nonce                       worldtest_mc_status_ping_nonce
#define mc_stream_decoder_buffered_size            worldtest_mc_stream_decoder_buffered_size
#define mc_stream_decoder_config_init              worldtest_mc_stream_decoder_config_init
#define mc_stream_decoder_create                   worldtest_mc_stream_decoder_create
#define mc_stream_decoder_destroy                  worldtest_mc_stream_decoder_destroy
#define mc_stream_decoder_feed                     worldtest_mc_stream_decoder_feed
#define mc_stream_decoder_finish                   worldtest_mc_stream_decoder_finish
#define mc_stream_decoder_reset                    worldtest_mc_stream_decoder_reset
#define mc_stream_decoder_retained_size            worldtest_mc_stream_decoder_retained_size
#define mc_stream_decoder_set_compression          worldtest_mc_stream_decoder_set_compression
#define mc_supported_protocols                     worldtest_mc_supported_protocols
#define mc_time_update_iterator                    worldtest_mc_time_update_iterator
#define mc_time_update_iterator_next               worldtest_mc_time_update_iterator_next
#define mc_update_attributes_iterator              worldtest_mc_update_attributes_iterator
#define mc_uuid_format                             worldtest_mc_uuid_format
#define mc_uuid_parse                              worldtest_mc_uuid_parse
#define mc_window_items_iterator                   worldtest_mc_window_items_iterator
#define mc_world_apply_packet                      worldtest_mc_world_apply_packet
#define mc_world_create                            worldtest_mc_world_create
#define mc_world_destroy                           worldtest_mc_world_destroy
#define mc_world_get_block                         worldtest_mc_world_get_block
#define mc_world_set_block                         worldtest_mc_world_set_block
#define mc_world_set_border                        worldtest_mc_world_set_border
#define mc_world_set_prediction_sequence           worldtest_mc_world_set_prediction_sequence
#include "api.c"

/* ---- expected values (computed by running Mojang 26.3 code) ---- */

typedef enum {
    CTX_EMPTY,           /* CollisionContext.empty() */
    CTX_ABOVE65,         /* EntityCollisionContext, entityBottom 65.0 */
    CTX_BOTTOM64_5,      /* entityBottom 64.5 */
    CTX_BELOW64,         /* entityBottom 63.9 */
    CTX_DESCENDING65,    /* descending, entityBottom 65.0 */
    CTX_WITH_POSITION65, /* CollisionContext.withPosition(null, 65.0) */
    CTX_FLUID            /* CollisionContext.emptyWithFluidCollisions() */
} CtxKind;

typedef struct {
    int32_t x, y, z;
    double b[6];                     /* VoxelShape.bounds of the moved shape */
} CollEntry;

typedef struct {
    const char *name;
    CtxKind ctx;
    double box[6];
    size_t count;
    CollEntry entries[8];
} CollCase;

typedef struct {
    Mc777Vec3 from, to;
    uint8_t fluid;
    bool miss;
    uint64_t location[3];
    Mc777Direction direction;
    int32_t pos[3];
    bool inside;
} ClipCase;

typedef struct {
    int32_t x, y, z, step;
} StepEntry;

typedef struct {
    Mc777Vec3 from, to;
    double box[6];
    bool result;
    size_t count;
    StepEntry entries[24];
} StepCase;

typedef struct {
    const char *name;
    uint64_t size, min_x, max_x, min_z, max_z;
    int64_t lerp_time;
    bool moving;
} BorderExpect;

/* Collision world of the Mojang probe: stone (0,64,0), oak_slab (1,64,0),
 * oak_fence (2,64,0), scaffolding distance 0 (3,64,0), scaffolding distance
 * 1 bottom (4,64,0), water (5,64,0), bamboo (6,64,0), powder_snow (7,64,0),
 * stone (-1,64,-1) (2,64,1) (17,64,0) (-30,-64,5), oak_slab (1,65,0), glass
 * (0,65,2), shulker_box (20,80,20); chunk (1, 0) is not loaded. The level
 * chunk is the probe's chunk (-1, -2). */

/* Block states at 120 positions of the chunk above (Random(1234) samples,
 * LevelChunkSection.getBlockState in Mojang 26.3). */
static const int32_t kChunkSamples[][4] = {
    {-6, -60, -17, 1}, {-13, -35, -27, 0}, {-9, -24, -27, 8}, {-15, -13, -32, 0},
    {-11, 7, -23, 0}, {-15, 31, -26, 0}, {-16, 35, -26, 0}, {-9, -63, -19, 1},
    {-16, -48, -29, 0}, {-16, -20, -28, 0}, {-12, -4, -28, 0}, {-2, 6, -25, 0},
    {-5, 27, -30, 0}, {-13, 37, -25, 0}, {-16, -63, -24, 1}, {-4, -34, -22, 0},
    {-4, -31, -26, 0}, {-14, -14, -32, 0}, {-5, 9, -23, 0}, {-6, 29, -30, 0},
    {-11, 38, -28, 0}, {-5, -61, -26, 1}, {-2, -47, -31, 0}, {-14, -19, -21, 0},
    {-15, -3, -27, 0}, {-8, 13, -18, 0}, {-11, 25, -21, 0}, {-13, 47, -29, 0},
    {-3, -57, -22, 1}, {-7, -44, -19, 0}, {-15, -22, -20, 0}, {-16, -14, -27, 0},
    {-10, 2, -31, 0}, {-8, 18, -24, 0}, {-7, 41, -21, 0}, {-14, -63, -25, 1},
    {-1, -43, -23, 0}, {-4, -30, -21, 1}, {-1, -8, -29, 0}, {-4, 11, -22, 0},
    {-7, 24, -22, 0}, {-9, 37, -21, 0}, {-6, -57, -17, 1}, {-8, -36, -17, 0},
    {-7, -32, -32, 0}, {-7, -12, -31, 0}, {-11, 0, -29, 89}, {-2, 20, -23, 0},
    {-5, 33, -26, 0}, {-12, -51, -18, 1}, {-9, -38, -29, 0}, {-2, -22, -29, 0},
    {-3, -5, -31, 0}, {-7, 5, -20, 0}, {-11, 23, -18, 0}, {-15, 43, -25, 0},
    {-16, -55, -20, 1}, {-13, -36, -21, 0}, {-10, -32, -22, 0}, {-4, -15, -22, 0},
    {-7, 13, -22, 0}, {-2, 23, -18, 0}, {-16, 36, -18, 0}, {-2, -57, -18, 1},
    {-2, -47, -22, 0}, {-2, -17, -23, 0}, {-4, -2, -20, 0}, {-2, 4, -17, 0},
    {-8, 28, -22, 0}, {-2, 37, -26, 0}, {-13, -59, -20, 1}, {-7, -46, -22, 0},
    {-3, -30, -23, 0}, {-16, -11, -18, 0}, {-16, 9, -20, 0}, {-15, 16, -24, 0},
    {-16, 47, -30, 0}, {-10, -51, -26, 1}, {-6, -34, -25, 0}, {-3, -28, -29, 18},
    {-4, -10, -25, 0}, {-7, 10, -30, 0}, {-7, 28, -20, 0}, {-13, 33, -29, 0},
    {-12, -58, -25, 1}, {-16, -38, -28, 0}, {-12, -27, -20, 0}, {-7, -16, -20, 7437},
    {-8, 2, -22, 0}, {-6, 26, -24, 0}, {-10, 34, -19, 0}, {-4, -49, -30, 1},
    {-6, -35, -19, 0}, {-5, -28, -17, 16}, {-9, -2, -26, 29250}, {-8, 3, -18, 0},
    {-2, 18, -31, 0}, {-6, 45, -17, 0}, {-16, -50, -21, 1}, {-10, -42, -18, 0},
    {-5, -19, -19, 0}, {-16, -5, -31, 33338}, {-7, 1, -18, 0}, {-15, 16, -22, 0},
    {-2, 35, -22, 0}, {-3, -61, -27, 1}, {-9, -41, -28, 0}, {-15, -20, -22, 0},
    {-7, -11, -21, 0}, {-7, 9, -30, 0}, {-16, 16, -31, 0}, {-10, 41, -30, 0},
    {-13, -61, -30, 1}, {-1, -38, -26, 0}, {-11, -22, -22, 6}, {-8, -8, -20, 0},
    {-11, 5, -18, 0}, {-8, 19, -31, 0}, {-3, 44, -30, 0}, {-13, -58, -25, 1},
};

#define CHUNK_PACKET_SIZE 17394U
#define CHUNK_PACKET_FNV 0xae300abeb89de296ULL

/* Packet bodies encoded by the Mojang 26.3 STREAM_CODECs (hexadecimal). */
static const char kPkt_add_boat[] =
    "64112233445566778899aabbccddeeff005a3ff8000000000000405000000000"
    "0000c00200000000000029336664fffe00400000";
static const char kPkt_add_shulker[] =
    "65112233445566778899aabbccddeeff00733ffb333333333333404fb3333333"
    "3333c00199999999999a0000000000";
static const char kPkt_add_pig[] =
    "67112233445566778899aabbccddeeff00653fe0000000000000405000000000"
    "00003fe00000000000000000000000";
static const char kPkt_move_pos[] = "640110000000f800";
static const char kPkt_sync_linear[] =
    "6400402400000000000040500000000000004024000000000000423400004120"
    "000000";
static const char kPkt_move_pos_stepped[] = "6404020064ffce000003ffe200000199";
static const char kPkt_move_pos_rot[] = "640100010002000340f6";
static const char kPkt_move_rot[] = "640140f6";
static const char kPkt_sync_stepped[] =
    "6401024026000000000000405000000000000040240000000000000140290000"
    "000000004050400000000000402200000000000002000000000000000001";
static const char kPkt_teleport_far[] =
    "6440690000000000004050000000000000406900000000000000000000000000"
    "000000000000000000000000000000000000000000000000000000000000";
static const char kPkt_teleport_rel[] =
    "654004000000000000401e6666666666663ffccccccccccccd00000000000000"
    "000000000000000000000000000000000000000000000000000000000701";
static const char kPkt_remove[] = "0264e707";
static const char kPkt_data_peek[] = "6500000011001eff";
static const char kPkt_data_face[] = "65100c02ff";
static const char kPkt_data_dead[] = "65090300000000ff";
static const char kPkt_block_update[] = "fffffefffffec046da43";
static const char kPkt_forget[] = "fffffffeffffffff";
static const char kPkt_border_init[] =
    "4025000000000000c03440000000000040590000000000004049000000000000"
    "0af086a70e0714";
static const char kPkt_border_center[] = "c0080000000000004010000000000000";
static const char kPkt_border_size[] = "4050000000000000";
static const char kPkt_border_lerp[] = "4050000000000000403000000000000006";
static const char kPkt_border_delay[] = "0f";
static const char kPkt_border_dist[] = "05";
static const char kPkt_section_update[] = "ffffffffffe00004038020ffdff610c6b1a501";

static const CollCase kCollCases[] = {
    {"row_empty", CTX_EMPTY, {-0.5, 64.5, -0.5, 8.5, 65.5, 0.5}, 6, {
        {-1, 64, -1, {-1.0, 64.0, -1.0, 0.0, 65.0, 0.0}},
        {0, 64, 0, {0.0, 64.0, 0.0, 1.0, 65.0, 1.0}},
        {2, 64, 0, {2.375, 64.0, 0.375, 2.625, 65.5, 0.625}},
        {3, 64, 0, {3.0, 64.0, 0.0, 4.0, 65.0, 1.0}},
        {4, 64, 0, {4.0, 64.0, 0.0, 5.0, 65.0, 1.0}},
        {1, 65, 0, {1.0, 65.0, 0.0, 2.0, 65.5, 1.0}},
    }},
    {"row_above65", CTX_ABOVE65, {-0.5, 64.5, -0.5, 8.5, 65.5, 0.5}, 6, {
        {-1, 64, -1, {-1.0, 64.0, -1.0, 0.0, 65.0, 0.0}},
        {0, 64, 0, {0.0, 64.0, 0.0, 1.0, 65.0, 1.0}},
        {2, 64, 0, {2.375, 64.0, 0.375, 2.625, 65.5, 0.625}},
        {3, 64, 0, {3.0, 64.0, 0.0, 4.0, 65.0, 1.0}},
        {4, 64, 0, {4.0, 64.0, 0.0, 5.0, 65.0, 1.0}},
        {1, 65, 0, {1.0, 65.0, 0.0, 2.0, 65.5, 1.0}},
    }},
    {"row_bottom64.5", CTX_BOTTOM64_5, {-0.5, 64.5, -0.5, 8.5, 65.5, 0.5}, 4, {
        {-1, 64, -1, {-1.0, 64.0, -1.0, 0.0, 65.0, 0.0}},
        {0, 64, 0, {0.0, 64.0, 0.0, 1.0, 65.0, 1.0}},
        {2, 64, 0, {2.375, 64.0, 0.375, 2.625, 65.5, 0.625}},
        {1, 65, 0, {1.0, 65.0, 0.0, 2.0, 65.5, 1.0}},
    }},
    {"row_below64", CTX_BELOW64, {-0.5, 64.5, -0.5, 8.5, 65.5, 0.5}, 4, {
        {-1, 64, -1, {-1.0, 64.0, -1.0, 0.0, 65.0, 0.0}},
        {0, 64, 0, {0.0, 64.0, 0.0, 1.0, 65.0, 1.0}},
        {2, 64, 0, {2.375, 64.0, 0.375, 2.625, 65.5, 0.625}},
        {1, 65, 0, {1.0, 65.0, 0.0, 2.0, 65.5, 1.0}},
    }},
    {"row_descending65", CTX_DESCENDING65, {-0.5, 64.5, -0.5, 8.5, 65.5, 0.5}, 4, {
        {-1, 64, -1, {-1.0, 64.0, -1.0, 0.0, 65.0, 0.0}},
        {0, 64, 0, {0.0, 64.0, 0.0, 1.0, 65.0, 1.0}},
        {2, 64, 0, {2.375, 64.0, 0.375, 2.625, 65.5, 0.625}},
        {1, 65, 0, {1.0, 65.0, 0.0, 2.0, 65.5, 1.0}},
    }},
    {"row_withPosition65", CTX_WITH_POSITION65, {-0.5, 64.5, -0.5, 8.5, 65.5, 0.5}, 4, {
        {-1, 64, -1, {-1.0, 64.0, -1.0, 0.0, 65.0, 0.0}},
        {0, 64, 0, {0.0, 64.0, 0.0, 1.0, 65.0, 1.0}},
        {2, 64, 0, {2.375, 64.0, 0.375, 2.625, 65.5, 0.625}},
        {1, 65, 0, {1.0, 65.0, 0.0, 2.0, 65.5, 1.0}},
    }},
    {"row_fluid", CTX_FLUID, {-0.5, 64.5, -0.5, 8.5, 65.5, 0.5}, 7, {
        {-1, 64, -1, {-1.0, 64.0, -1.0, 0.0, 65.0, 0.0}},
        {0, 64, 0, {0.0, 64.0, 0.0, 1.0, 65.0, 1.0}},
        {2, 64, 0, {2.375, 64.0, 0.375, 2.625, 65.5, 0.625}},
        {3, 64, 0, {3.0, 64.0, 0.0, 4.0, 65.0, 1.0}},
        {4, 64, 0, {4.0, 64.0, 0.0, 5.0, 65.0, 1.0}},
        {5, 64, 0, {5.0, 64.0, 0.0, 6.0, 65.0, 1.0}},
        {1, 65, 0, {1.0, 65.0, 0.0, 2.0, 65.5, 1.0}},
    }},
    {"fence_face", CTX_EMPTY, {2.2, 65.2, 0.2, 2.8, 65.4, 0.8}, 1, {
        {2, 64, 0, {2.375, 64.0, 0.375, 2.625, 65.5, 0.625}},
    }},
    {"unloaded", CTX_EMPTY, {15.5, 64.2, -0.5, 17.5, 64.8, 0.5}, 0, {{0, 0, 0, {0}}}},
    {"negative", CTX_EMPTY, {-1.7, 64.0, -1.3, -0.2, 65.0, -0.1}, 1, {
        {-1, 64, -1, {-1.0, 64.0, -1.0, 0.0, 65.0, 0.0}},
    }},
    {"bottom_of_world", CTX_EMPTY, {-30.5, -65.0, 4.5, -29.5, -63.9, 5.5}, 1, {
        {-30, -64, 5, {-30.0, -64.0, 5.0, -29.0, -63.0, 6.0}},
    }},
    {"touching_top", CTX_EMPTY, {0.1, 65.0, 0.1, 0.9, 66.8, 0.9}, 0, {{0, 0, 0, {0}}}},
    {"bamboo", CTX_EMPTY, {5.5, 64.2, -0.5, 7.5, 64.8, 1.5}, 1, {
        {6, 64, 0, {6.422916680574417, 64.0, 0.5229166746139526, 6.610416680574417, 65.0, 0.7104166746139526}},
    }},
    {"tiny", CTX_EMPTY, {0.5, 64.5, 0.5, 0.5, 64.5, 0.5}, 1, {
        {0, 64, 0, {0.0, 64.0, 0.0, 1.0, 65.0, 1.0}},
    }},
};

static const ClipCase kClipCases[] = {
    {{0.5, 66.5, 0.5}, {0.5, 63.5, 0.5}, MC777_CLIP_FLUID_NONE, false,
        {0x3fe0000000000000ULL, 0x4050400000000000ULL, 0x3fe0000000000000ULL},
        MC777_DIRECTION_UP, {0, 64, 0}, false},
    {{-2.3, 64.7, 0.4}, {9.1, 64.2, 0.6}, MC777_CLIP_FLUID_NONE, false,
        {0x0000000000000000ULL, 0x40502658072f9b66ULL, 0x3fdc2eb57213c2ecULL},
        MC777_DIRECTION_WEST, {0, 64, 0}, false},
    {{0.5, 64.5, 0.5}, {0.5, 64.5, 3.5}, MC777_CLIP_FLUID_NONE, false,
        {0x3fe0000000000000ULL, 0x4050200000000000ULL, 0x3fe0189374bc6a7fULL},
        MC777_DIRECTION_NORTH, {0, 64, 0}, true},
    {{0.5, 70.0, 0.5}, {0.5, 69.0, 10.5}, MC777_CLIP_FLUID_NONE, true,
        {0x3fe0000000000000ULL, 0x4051400000000000ULL, 0x4025000000000000ULL},
        MC777_DIRECTION_NORTH, {0, 69, 10}, false},
    {{3.0, 70.0, 3.0}, {3.0, 70.0, 3.0}, MC777_CLIP_FLUID_NONE, true,
        {0x4008000000000000ULL, 0x4051800000000000ULL, 0x4008000000000000ULL},
        MC777_DIRECTION_NORTH, {3, 70, 3}, false},
    {{1.5, 66.0, 0.5}, {1.5, 64.2, 0.5}, MC777_CLIP_FLUID_NONE, false,
        {0x3ff8000000000000ULL, 0x4050600000000000ULL, 0x3fe0000000000000ULL},
        MC777_DIRECTION_UP, {1, 65, 0}, false},
    {{-0.25, 66.0, -0.75}, {-0.5, 63.0, -0.5}, MC777_CLIP_FLUID_NONE, false,
        {0xbfd5555555555555ULL, 0x4050400000000000ULL, 0xbfe5555555555555ULL},
        MC777_DIRECTION_UP, {-1, 64, -1}, false},
    {{5.5, 66.0, 0.5}, {5.5, 63.0, 0.5}, MC777_CLIP_FLUID_ANY, false,
        {0x4016000000000000ULL, 0x405038e38e400000ULL, 0x3fe0000000000000ULL},
        MC777_DIRECTION_UP, {5, 64, 0}, false},
};

static const StepCase kStepCases[] = {
    {{0.5, 64.0, 0.5}, {0.5, 64.0, 0.5},
        {0.2, 64.2, 0.2, 0.8, 65.9, 0.8}, true, 2, {
            {0, 64, 0, 0}, {0, 65, 0, 0},
        }},
    {{0.5, 64.0, 0.5}, {2.7, 64.3, 1.1},
        {2.4, 64.3, 0.8, 3.0, 66.1, 1.4}, true, 18, {
            {0, 64, 0, 0}, {0, 65, 0, 0}, {1, 64, 0, 2}, {1, 65, 0, 2},
            {1, 64, 1, 3}, {2, 64, 0, 3}, {2, 64, 1, 3}, {1, 65, 1, 3},
            {2, 65, 0, 3}, {2, 65, 1, 3}, {3, 64, 0, 4}, {3, 64, 1, 4},
            {3, 65, 0, 4}, {3, 65, 1, 4}, {2, 66, 0, 4}, {2, 66, 1, 4},
            {3, 66, 0, 4}, {3, 66, 1, 4},
        }},
    {{5.0, 70.0, 5.0}, {3.2, 68.1, 4.4},
        {2.9, 68.1, 4.1, 3.5, 69.9, 4.7}, true, 16, {
            {5, 71, 5, 0}, {5, 71, 4, 0}, {4, 71, 5, 0}, {4, 71, 4, 0},
            {5, 70, 5, 0}, {5, 70, 4, 0}, {4, 70, 5, 0}, {4, 70, 4, 0},
            {4, 69, 5, 1}, {4, 69, 4, 1}, {3, 70, 4, 2}, {3, 69, 4, 2},
            {4, 68, 4, 3}, {3, 68, 4, 3}, {2, 69, 4, 5}, {2, 68, 4, 5},
        }},
    {{-3.0, 64.0, -3.0}, {-3.0, 64.0, -0.5},
        {-3.3, 64.0, -0.8, -2.7, 65.8, -0.2}, true, 16, {
            {-4, 64, -4, 0}, {-3, 64, -4, 0}, {-4, 64, -3, 0}, {-3, 64, -3, 0},
            {-4, 65, -4, 0}, {-3, 65, -4, 0}, {-4, 65, -3, 0}, {-3, 65, -3, 0},
            {-4, 64, -2, 1}, {-3, 64, -2, 1}, {-4, 65, -2, 1}, {-3, 65, -2, 1},
            {-4, 64, -1, 2}, {-3, 64, -1, 2}, {-4, 65, -1, 2}, {-3, 65, -1, 2},
        }},
};

static const BorderExpect kBorderExpect[] = {
    {"default", 0x418c9c3700000000ULL, 0xc17c9c3700000000ULL,
        0x417c9c3700000000ULL, 0xc17c9c3700000000ULL, 0x417c9c3700000000ULL, 0, false},
    {"static", 0x4059000000000000ULL, 0xc043c00000000000ULL,
        0x404e400000000000ULL, 0xc051900000000000ULL, 0x403dc00000000000ULL, 0, false},
    {"lerp0", 0x4059000000000000ULL, 0xc043c00000000000ULL,
        0x404e400000000000ULL, 0xc051900000000000ULL, 0x403dc00000000000ULL, 10, true},
    {"lerp1", 0x4057c00000000000ULL, 0xc043c00000000000ULL,
        0x404e400000000000ULL, 0xc051900000000000ULL, 0x403dc00000000000ULL, 9, true},
    {"lerp2", 0x4056800000000000ULL, 0xc042800000000000ULL,
        0x404d000000000000ULL, 0xc050f00000000000ULL, 0x403b400000000000ULL, 8, true},
    {"lerp3", 0x4055400000000000ULL, 0xc041400000000000ULL,
        0x404bc00000000000ULL, 0xc050500000000000ULL, 0x4038c00000000000ULL, 7, true},
    {"lerp4", 0x4054000000000000ULL, 0xc040000000000000ULL,
        0x404a800000000000ULL, 0xc04f600000000000ULL, 0x4036400000000000ULL, 6, true},
    {"lerp5", 0x4052c00000000000ULL, 0xc03d800000000000ULL,
        0x4049400000000000ULL, 0xc04e200000000000ULL, 0x4033c00000000000ULL, 5, true},
    {"lerp6", 0x4051800000000000ULL, 0xc03b000000000000ULL,
        0x4048000000000000ULL, 0xc04ce00000000000ULL, 0x4031400000000000ULL, 4, true},
    {"lerp7", 0x4050400000000000ULL, 0xc038800000000000ULL,
        0x4046c00000000000ULL, 0xc04ba00000000000ULL, 0x402d800000000000ULL, 3, true},
    {"lerp8", 0x404e000000000000ULL, 0xc036000000000000ULL,
        0x4045800000000000ULL, 0xc04a600000000000ULL, 0x4028800000000000ULL, 2, true},
    {"lerp9", 0x404b800000000000ULL, 0xc033800000000000ULL,
        0x4044400000000000ULL, 0xc049200000000000ULL, 0x4023800000000000ULL, 1, true},
    {"lerp10", 0x4049000000000000ULL, 0xc02d000000000000ULL,
        0x4041c00000000000ULL, 0xc046a00000000000ULL, 0x4013000000000000ULL, 0, false},
    {"lerp11", 0x4049000000000000ULL, 0xc02d000000000000ULL,
        0x4041c00000000000ULL, 0xc046a00000000000ULL, 0x4013000000000000ULL, 0, false},
    {"lerp_zero0", 0x403e000000000000ULL, 0xc012000000000000ULL,
        0x4039800000000000ULL, 0xc041a00000000000ULL, 0xc015000000000000ULL, 0, true},
    {"lerp_zero1", 0x403e000000000000ULL, 0xc012000000000000ULL,
        0x4039800000000000ULL, 0xc041a00000000000ULL, 0xc015000000000000ULL, 0, false},
    {"lerp_neg0", 0x4034000000000000ULL, 0x3fe0000000000000ULL,
        0x4034800000000000ULL, 0xc03e400000000000ULL, 0xc024800000000000ULL, -4, true},
    {"lerp_neg1", 0x403e000000000000ULL, 0xc012000000000000ULL,
        0x4039800000000000ULL, 0xc041a00000000000ULL, 0xc015000000000000ULL, 0, false},
    {"absmax", 0x4059000000000000ULL, 0xc034000000000000ULL,
        0x4044000000000000ULL, 0xc044000000000000ULL, 0x4044000000000000ULL, 0, false},
    {"moving_absmax", 0x4056800000000000ULL, 0xc034000000000000ULL,
        0x4044000000000000ULL, 0xc044000000000000ULL, 0x4044000000000000ULL, 3, true},
    {"after_init", 0x4059000000000000ULL, 0xc043c00000000000ULL,
        0x404e400000000000ULL, 0xc051900000000000ULL, 0x403dc00000000000ULL, 10, true},
    {"after_init_tick2", 0x4056800000000000ULL, 0xc042800000000000ULL,
        0x404d000000000000ULL, 0xc050f00000000000ULL, 0x403b400000000000ULL, 8, true},
    {"after_center", 0x4056800000000000ULL, 0xc049400000000000ULL,
        0x4046400000000000ULL, 0xc045c00000000000ULL, 0x4049c00000000000ULL, 8, true},
    {"after_size", 0x4050000000000000ULL, 0xc041800000000000ULL,
        0x403d000000000000ULL, 0xc03c000000000000ULL, 0x4042000000000000ULL, 0, false},
    {"after_lerp_tick1", 0x404c000000000000ULL, 0xc041800000000000ULL,
        0x403d000000000000ULL, 0xc03c000000000000ULL, 0x4042000000000000ULL, 5, true},
};

static const uint64_t kBorderDistance[3] = {
    0x403dc00000000000ULL, 0x3ff8000000000000ULL, 0xc051900000000000ULL,
};

/* Boat: OAK_BOAT dimensions, VecDeltaCodec decode, LinearInterpolationHandler steps. */
static const uint64_t kBoatBox0[6] = {
    0x3fea000000000000ULL, 0x4050000000000000ULL, 0xc007800000000000ULL,
    0x4001800000000000ULL, 0x4050240000000000ULL, 0xbff9000000000000ULL,
};
static const uint64_t kBoatTarget1[3] = {
    0x4004000000000000ULL, 0x4050000000000000ULL, 0xc006000000000000ULL,
};
static const uint64_t kBoatTicks[6][9] = {
    {0x3ffd555555555555ULL, 0x4050000000000000ULL, 0xc003555555555555ULL,
        0x3ff2555555555555ULL, 0x4050000000000000ULL, 0xc008d55555555555ULL,
        0x40042aaaaaaaaaaaULL, 0x4050240000000000ULL, 0xbffbaaaaaaaaaaaaULL},
    {0x4001555555555555ULL, 0x4050000000000000ULL, 0xc004aaaaaaaaaaaaULL,
        0x3ff7aaaaaaaaaaaaULL, 0x4050000000000000ULL, 0xc00a2aaaaaaaaaaaULL,
        0x4006d55555555555ULL, 0x4050240000000000ULL, 0xbffe555555555554ULL},
    {0x4004000000000000ULL, 0x4050000000000000ULL, 0xc006000000000000ULL,
        0x3ffd000000000000ULL, 0x4050000000000000ULL, 0xc00b800000000000ULL,
        0x4009800000000000ULL, 0x4050240000000000ULL, 0xc000800000000000ULL},
    {0x4014000000000000ULL, 0x4050000000000000ULL, 0x3ff8000000000000ULL,
        0x4011400000000000ULL, 0x4050000000000000ULL, 0x3fea000000000000ULL,
        0x4016c00000000000ULL, 0x4050240000000000ULL, 0x4001800000000000ULL},
    {0x401e000000000000ULL, 0x4050000000000000ULL, 0x4017000000000000ULL,
        0x401b400000000000ULL, 0x4050000000000000ULL, 0x4014400000000000ULL,
        0x4020600000000000ULL, 0x4050240000000000ULL, 0x4019c00000000000ULL},
    {0x4024000000000000ULL, 0x4050000000000000ULL, 0x4024000000000000ULL,
        0x4022a00000000000ULL, 0x4050000000000000ULL, 0x4022a00000000000ULL,
        0x4025600000000000ULL, 0x4050240000000000ULL, 0x4025600000000000ULL},
};
static const uint64_t kBoatSyncDistance = 0x406b5a0000000000ULL;
static const uint64_t kBoatStepped[6] = {
    0x40240c8000000000ULL, 0x404ffe7000000000ULL, 0x4024000000000000ULL,
    0x402408c000000000ULL, 0x404ffe7000000000ULL, 0x4024332000000000ULL,
};
static const uint64_t kBoatFar[6] = {
    0x4068ea0000000000ULL, 0x4050000000000000ULL, 0x4068ea0000000000ULL,
    0x4069160000000000ULL, 0x4050240000000000ULL, 0x4069160000000000ULL,
};

/* Shulker: Shulker.setPos, getPhysicalPeek, getProgressAabb. */
static const uint64_t kShulkerPos[3] = {
    0x3ff8000000000000ULL, 0x404f800000000000ULL, 0xc004000000000000ULL,
};
static const uint64_t kShulkerBox0[6] = {
    0x3ff0000000000000ULL, 0x404f800000000000ULL, 0xc008000000000000ULL,
    0x4000000000000000ULL, 0x4050000000000000ULL, 0xc000000000000000ULL,
};
static const struct { uint32_t peek; uint32_t phys; uint64_t box[6]; } kShulkerTicks[] = {
    {0x3d4ccccdU, 0x3bc99dc0U, {
        0x3ff0000000000000ULL, 0x404f800000000000ULL, 0xc008000000000000ULL,
        0x4000000000000000ULL, 0x40500064cee00000ULL, 0xc000000000000000ULL}},
    {0x3dcccccdU, 0x3cc86020U, {
        0x3ff0000000000000ULL, 0x404f800000000000ULL, 0xc008000000000000ULL,
        0x4000000000000000ULL, 0x40500190c0400000ULL, 0xc000000000000000ULL}},
    {0x3e19999aU, 0x3d5f3368U, {
        0x3ff0000000000000ULL, 0x404f800000000000ULL, 0xc008000000000000ULL,
        0x4000000000000000ULL, 0x4050037ccda00000ULL, 0xc000000000000000ULL}},
    {0x3e4ccccdU, 0x3dc38830U, {
        0x3ff0000000000000ULL, 0x404f800000000000ULL, 0xc008000000000000ULL,
        0x4000000000000000ULL, 0x4050061c41800000ULL, 0xc000000000000000ULL}},
    {0x3e800000U, 0x3e15f61aU, {
        0x3ff0000000000000ULL, 0x404f800000000000ULL, 0xc008000000000000ULL,
        0x4000000000000000ULL, 0x4050095f61a00000ULL, 0xc000000000000000ULL}},
    {0x3e999999U, 0x3e5309beU, {
        0x3ff0000000000000ULL, 0x404f800000000000ULL, 0xc008000000000000ULL,
        0x4000000000000000ULL, 0x40500d309be00000ULL, 0xc000000000000000ULL}},
};
static const uint64_t kShulkerNorthBox[6] = {
    0x3ff0000000000000ULL, 0x404f800000000000ULL, 0xc008000000000000ULL,
    0x4000000000000000ULL, 0x4050000000000000ULL, 0xbffcb3d908000000ULL,
};
static const uint64_t kShulkerMovedPos[3] = {
    0x4012000000000000ULL, 0x4051c00000000000ULL, 0xbfe0000000000000ULL,
};
static const uint64_t kShulkerMovedBox[6] = {
    0x4010000000000000ULL, 0x4051c00000000000ULL, 0xbff0000000000000ULL,
    0x4014000000000000ULL, 0x4052000000000000ULL, 0x3fca6137c0000000ULL,
};


/* ---- harness ---- */

static int g_failures;
static int g_checks;
static bool g_require_physics;

#define CHECK(cond) check_true((cond), __LINE__, #cond)
#define CHECK_D(value, bits) check_double((value), (bits), __LINE__, #value)
#define CHECK_F(value, bits) check_float((value), (bits), __LINE__, #value)

static void check_true(bool ok, int line, const char *what)
{
    g_checks++;
    if (!ok) {
        g_failures++;
        fprintf(stderr, "FAIL medium_world_test.c:%d: %s\n", line, what);
    }
}

static uint64_t double_bits(double value)
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static uint32_t float_bits(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static void check_double(double value, uint64_t expected, int line, const char *what)
{
    g_checks++;
    if (double_bits(value) != expected) {
        g_failures++;
        fprintf(stderr, "FAIL medium_world_test.c:%d: %s = %.17g (0x%016llx), expected 0x%016llx\n",
            line, what, value, (unsigned long long)double_bits(value),
            (unsigned long long)expected);
    }
}

static void check_float(float value, uint32_t expected, int line, const char *what)
{
    g_checks++;
    if (float_bits(value) != expected) {
        g_failures++;
        fprintf(stderr, "FAIL medium_world_test.c:%d: %s = %.9g (0x%08x), expected 0x%08x\n",
            line, what, (double)value, (unsigned)float_bits(value), (unsigned)expected);
    }
}

static void check_box(Mc777Aabb box, const uint64_t expected[6], int line)
{
    check_double(box.min_x, expected[0], line, "box.min_x");
    check_double(box.min_y, expected[1], line, "box.min_y");
    check_double(box.min_z, expected[2], line, "box.min_z");
    check_double(box.max_x, expected[3], line, "box.max_x");
    check_double(box.max_y, expected[4], line, "box.max_y");
    check_double(box.max_z, expected[5], line, "box.max_z");
}

static void check_vec3(Mc777Vec3 value, const uint64_t expected[3], int line)
{
    check_double(value.x, expected[0], line, "vec.x");
    check_double(value.y, expected[1], line, "vec.y");
    check_double(value.z, expected[2], line, "vec.z");
}

static bool skip_group(const char *group, const char *reason)
{
    if (g_require_physics) {
        g_failures++;
        fprintf(stderr, "FAIL %s: %s (MC_WORLD_REQUIRE_PHYSICS=1)\n", group, reason);
    } else {
        printf("SKIP %s (%s)\n", group, reason);
    }
    return false;
}

/* MATH is usable when its basic constructors and shapes are not stubs. */
static bool math_ready(void)
{
    Mc777BlockPos pos = mc777_block_pos(1, 2, 3);
    Mc777Shape block;
    mc777_shape_block(&block);
    return pos.x == 1 && pos.y == 2 && pos.z == 3 && mc777_mth_floor(-0.5) == -1
        && !mc777_shape_is_empty(&block) && mc777_vec3(1.0, 2.0, 3.0).z == 3.0;
}

/* GENERATED-777 is usable when block names and entity types are present. */
static bool generated_ready(void)
{
    return mc777_block_name(1) != NULL && mc777_entity_type_info(90) != NULL;
}

static bool need_math(const char *group)
{
    return math_ready() || skip_group(group, "MATH slot is a stub");
}

static bool need_physics(const char *group)
{
    if (!math_ready()) return skip_group(group, "MATH slot is a stub");
    if (!generated_ready()) return skip_group(group, "GENERATED-777 slot is a stub");
    return true;
}

static Mc777BlockPos at(int32_t x, int32_t y, int32_t z)
{
    Mc777BlockPos pos = {x, y, z};
    return pos;
}

static Mc777Aabb aabb6(const double b[6])
{
    Mc777Aabb box = {b[0], b[1], b[2], b[3], b[4], b[5]};
    return box;
}

static size_t hex_decode(const char *hex, unsigned char *out, size_t capacity)
{
    size_t length = strlen(hex) / 2U;
    if (length > capacity) return 0U;
    for (size_t i = 0; i < length; i++) {
        unsigned int value = 0U;
        for (size_t k = 0; k < 2U; k++) {
            char c = hex[i * 2U + k];
            unsigned int digit = c >= '0' && c <= '9' ? (unsigned int)(c - '0')
                : (unsigned int)(c - 'a') + 10U;
            value = value * 16U + digit;
        }
        out[i] = (unsigned char)value;
    }
    return length;
}

static McWorld *new_world(bool arena)
{
    McError error;
    mc_error_clear(&error);
    McWorld *world = calloc(1U, sizeof(*world));
    if (world == NULL) return NULL;
    if (!mc777_world_init(world, -64, 384, arena, &error)) {
        free(world);
        return NULL;
    }
    return world;
}

static void free_world(McWorld *world)
{
    if (world == NULL) return;
    mc777_world_free(world);
    free(world);
}

static bool apply(McWorld *world, int32_t packet_id, const unsigned char *body, size_t size,
    McError *error)
{
    mc_error_clear(error);
    return mc777_world_apply_packet(world, packet_id, body, size, error);
}

static bool apply_hex(McWorld *world, int32_t packet_id, const char *hex)
{
    static unsigned char body[4096];
    McError error;
    size_t size = hex_decode(hex, body, sizeof(body));
    bool ok = apply(world, packet_id, body, size, &error);
    if (!ok) {
        fprintf(stderr, "  packet %d failed with error %d at %zu\n", (int)packet_id,
            (int)error.code, error.offset);
    }
    return ok && error.code == MC_ERROR_NONE;
}

static Mc777WorldSection *section_of(McWorld *world, int32_t chunk_x, int32_t section_y,
    int32_t chunk_z)
{
    Mc777WorldColumn *column = mc777_world_column_find(world, chunk_x, chunk_z);
    if (column == NULL || column->sections == NULL) return NULL;
    return &column->sections[section_y - mc777_world_section_coord(world->min_y)];
}

/* ---- packets built with the LOW writers ---- */

#define PKT_ADD_ENTITY 1
#define PKT_BLOCK_UPDATE 8
#define PKT_ENTITY_POSITION_SYNC 35
#define PKT_FORGET_LEVEL_CHUNK 38
#define PKT_INITIALIZE_BORDER 44
#define PKT_LEVEL_CHUNK 46
#define PKT_MOVE_ENTITY_POS 54
#define PKT_REMOVE_ENTITIES 78
#define PKT_SECTION_BLOCKS_UPDATE 86
#define PKT_SET_BORDER_CENTER 90
#define PKT_SET_BORDER_LERP_SIZE 91
#define PKT_SET_BORDER_SIZE 92
#define PKT_SET_BORDER_WARNING_DELAY 93
#define PKT_SET_BORDER_WARNING_DISTANCE 94
#define PKT_SET_ENTITY_DATA 101
#define PKT_SET_TIME 115
#define PKT_TELEPORT_ENTITY 128

static uint32_t g_values[4096];

/* PalettedContainer.write: bits, palette, SimpleBitStorage longs */
static void write_container(McPacket *packet, uint8_t bits, const int32_t *palette,
    uint32_t palette_size, const uint32_t *values, uint32_t count, uint32_t storage_bits)
{
    mc_packet_u8(packet, bits);
    if (bits == 0U) {
        mc_packet_varint(packet, palette[0]);
    } else if (palette != NULL) {
        mc_packet_varint(packet, (int32_t)palette_size);
        for (uint32_t i = 0; i < palette_size; i++) mc_packet_varint(packet, palette[i]);
    }
    if (storage_bits == 0U) return;
    uint32_t per_long = 64U / storage_bits;
    uint32_t longs = (count + per_long - 1U) / per_long;
    for (uint32_t w = 0; w < longs; w++) {
        uint64_t word = 0U;
        for (uint32_t j = 0; j < per_long; j++) {
            uint32_t index = w * per_long + j;
            if (index < count) word |= (uint64_t)values[index] << (j * storage_bits);
        }
        mc_packet_u64(packet, word);
    }
}

static void write_single(McPacket *packet, int32_t value)
{
    write_container(packet, 0U, &value, 1U, NULL, 0U, 0U);
}

static void write_counts(McPacket *packet, int16_t non_empty, int16_t fluid)
{
    mc_packet_i16(packet, non_empty);
    mc_packet_i16(packet, fluid);
}

/* ClientboundLevelChunkWithLightPacket around the given section bytes */
static size_t wrap_chunk(unsigned char *out, size_t capacity, int32_t chunk_x, int32_t chunk_z,
    const McPacket *sections)
{
    McPacket packet;
    mc_packet_init(&packet, out, capacity);
    mc_packet_i32(&packet, chunk_x);
    mc_packet_i32(&packet, chunk_z);
    mc_packet_varint(&packet, 0);                   /* heightmaps */
    mc_packet_varint(&packet, (int32_t)sections->length);
    mc_packet_bytes(&packet, sections->data, sections->length);
    mc_packet_varint(&packet, 0);                   /* block entities */
    for (int i = 0; i < 4; i++) mc_packet_varint(&packet, 0); /* light masks */
    mc_packet_varint(&packet, 0);                   /* sky light arrays */
    mc_packet_varint(&packet, 0);                   /* block light arrays */
    return packet.failed ? 0U : packet.length;
}

/* The chunk (-1, -2) the Mojang probe encoded: single, linear, hashmap and
 * global block containers, single, linear and global biome containers. */
static size_t build_reference_chunk(unsigned char *out, size_t capacity)
{
    static unsigned char storage[24576];
    McPacket data;
    mc_packet_init(&data, storage, sizeof(storage));
    /* section 0: SingleValuePalette stone, biome 3 */
    write_counts(&data, 4096, 0);
    write_single(&data, 1);
    write_single(&data, 3);
    /* section 1: LinearPalette [air, stone, oak_slab] */
    {
        static const int32_t palette[] = {0, 1, 15180};
        for (uint32_t i = 0; i < 4096U; i++) {
            g_values[i] = i % 7U == 0U ? (i % 3U == 0U ? 1U : 2U) : 0U;
        }
        write_counts(&data, 586, 0);
        write_container(&data, 4U, palette, 3U, g_values, 4096U, 4U);
        write_single(&data, 0);
    }
    /* section 2: HashMapPalette, entries in PalettedContainer.copyFrom order */
    {
        int32_t palette[21];
        palette[0] = 1;
        palette[1] = 0;
        for (int32_t i = 2; i <= 20; i++) palette[i] = i;
        for (uint32_t i = 0; i < 4096U; i++) {
            uint32_t state = 1U + (i / 5U) % 20U;
            g_values[i] = i % 5U != 0U ? 1U : (state == 1U ? 0U : state);
        }
        write_counts(&data, 820, 0);
        write_container(&data, 5U, palette, 21U, g_values, 4096U, 5U);
        write_single(&data, 0);
    }
    /* section 3: GlobalPalette (16 bits) */
    {
        for (uint32_t i = 0; i < 4096U; i++) {
            g_values[i] = i % 3U == 0U ? (i * 37U) % 35723U : 0U;
        }
        write_counts(&data, 1365, 499);
        write_container(&data, 16U, NULL, 0U, g_values, 4096U, 16U);
        write_single(&data, 0);
    }
    /* section 4: a water layer and one stone */
    {
        static const int32_t palette[] = {0, 89, 1};
        for (uint32_t i = 0; i < 4096U; i++) g_values[i] = i < 256U ? 1U : 0U;
        g_values[(5U << 8) | (7U << 4) | 3U] = 2U;
        write_counts(&data, 257, 256);
        write_container(&data, 4U, palette, 3U, g_values, 4096U, 4U);
        write_single(&data, 0);
    }
    /* section 5: air with a linear biome container */
    {
        static const int32_t palette[] = {0, 7, 9};
        uint32_t biomes[64];
        memset(biomes, 0, sizeof(biomes));
        biomes[(2U << 4) | (3U << 2) | 1U] = 1U;
        biomes[0] = 2U;
        write_counts(&data, 0, 0);
        write_single(&data, 0);
        write_container(&data, 2U, palette, 3U, biomes, 64U, 2U);
    }
    /* section 6: one stone, global biomes (7 bits for 65 biomes) */
    {
        static const int32_t palette[] = {0, 1};
        uint32_t biomes[64];
        memset(g_values, 0, sizeof(g_values));
        g_values[4095] = 1U;
        for (uint32_t i = 0; i < 64U; i++) biomes[i] = i % 20U;
        write_counts(&data, 1, 0);
        write_container(&data, 4U, palette, 2U, g_values, 4096U, 4U);
        write_container(&data, 7U, NULL, 0U, biomes, 64U, 7U);
    }
    for (int s = 7; s < 24; s++) {
        write_counts(&data, 0, 0);
        write_single(&data, 0);
        write_single(&data, 0);
    }
    if (data.failed) return 0U;
    return wrap_chunk(out, capacity, -1, -2, &data);
}

/* A chunk whose first section is written by `first`, the others air. */
static size_t build_chunk(unsigned char *out, size_t capacity, int32_t chunk_x, int32_t chunk_z,
    void (*first)(McPacket *))
{
    static unsigned char storage[16384];
    McPacket data;
    mc_packet_init(&data, storage, sizeof(storage));
    first(&data);
    for (int s = 1; s < 24; s++) {
        write_counts(&data, 0, 0);
        write_single(&data, 0);
        write_single(&data, 0);
    }
    if (data.failed) return 0U;
    return wrap_chunk(out, capacity, chunk_x, chunk_z, &data);
}

static void section_air(McPacket *data)
{
    write_counts(data, 0, 0);
    write_single(data, 0);
    write_single(data, 0);
}

static void section_single_glass(McPacket *data)
{
    write_counts(data, 4096, 0);
    write_single(data, 661);
    write_single(data, 0);
}

static void section_single_bad(McPacket *data)
{
    write_counts(data, 4096, 0);
    write_single(data, 35723);
    write_single(data, 0);
}

static void section_single_negative(McPacket *data)
{
    write_counts(data, 4096, 0);
    write_single(data, -1);
    write_single(data, 0);
}

static void section_linear_bad(McPacket *data)
{
    static const int32_t palette[] = {0, 1, 35723};
    for (uint32_t i = 0; i < 4096U; i++) g_values[i] = i % 3U;
    write_counts(data, 2731, 0);
    write_container(data, 4U, palette, 3U, g_values, 4096U, 4U);
    write_single(data, 0);
}

static void section_linear_bad_index(McPacket *data)
{
    static const int32_t palette[] = {0, 1};
    for (uint32_t i = 0; i < 4096U; i++) g_values[i] = i == 77U ? 2U : 1U;
    write_counts(data, 4096, 0);
    write_container(data, 4U, palette, 2U, g_values, 4096U, 4U);
    write_single(data, 0);
}

static void section_hashmap_bad(McPacket *data)
{
    int32_t palette[20];
    for (int32_t i = 0; i < 20; i++) palette[i] = i;
    palette[19] = 40000;
    for (uint32_t i = 0; i < 4096U; i++) g_values[i] = i % 20U;
    write_counts(data, 4000, 0);
    write_container(data, 5U, palette, 20U, g_values, 4096U, 5U);
    write_single(data, 0);
}

static void section_global_bad(McPacket *data)
{
    for (uint32_t i = 0; i < 4096U; i++) g_values[i] = i == 4000U ? 35723U : 1U;
    write_counts(data, 4096, 0);
    write_container(data, 16U, NULL, 0U, g_values, 4096U, 16U);
    write_single(data, 0);
}

static void section_global_ok(McPacket *data)
{
    for (uint32_t i = 0; i < 4096U; i++) g_values[i] = 35722U - i;
    write_counts(data, 4096, 0);
    write_container(data, 16U, NULL, 0U, g_values, 4096U, 16U);
    write_single(data, 0);
}

static size_t build_forget(unsigned char *out, size_t capacity, int32_t chunk_x, int32_t chunk_z)
{
    McPacket packet;
    mc_packet_init(&packet, out, capacity);
    mc_packet_i32(&packet, chunk_z);
    mc_packet_i32(&packet, chunk_x);
    return packet.failed ? 0U : packet.length;
}

static size_t build_block_update(unsigned char *out, size_t capacity, int32_t x, int32_t y,
    int32_t z, int32_t state)
{
    McPacket packet;
    McPosition position;
    memset(&position, 0, sizeof(position));
    position.x = x;
    position.y = y;
    position.z = z;
    mc_packet_init(&packet, out, capacity);
    mc_packet_position(&packet, 777, position);
    mc_packet_varint(&packet, state);
    return packet.failed ? 0U : packet.length;
}

static uint64_t fnv1a(const unsigned char *data, size_t size)
{
    uint64_t hash = 0xcbf29ce484222325ULL;
    for (size_t i = 0; i < size; i++) {
        hash ^= data[i];
        hash *= 0x100000001b3ULL;
    }
    return hash;
}

/* ---- storage (WORLD only) ---- */

static void test_create(void)
{
    McError error;
    mc_error_clear(&error);
    CHECK(mc_world_create(-64, 8, &error) == NULL && error.code == MC_ERROR_INVALID_ARGUMENT);
    CHECK(mc_world_create(-63, 384, &error) == NULL && error.code == MC_ERROR_INVALID_ARGUMENT);
    CHECK(mc_world_create(-2048, 384, &error) == NULL);
    CHECK(mc_world_create(0, 4080, &error) == NULL);
    McWorld *world = mc_world_create(-64, 384, &error);
    CHECK(world != NULL && error.code == MC_ERROR_NONE);
    if (world == NULL) return;
    CHECK(mc777_world_min_y(world) == -64);
    CHECK(mc777_world_max_y(world) == 319);
    CHECK(mc777_world_is_outside_build_height(world, -65));
    CHECK(!mc777_world_is_outside_build_height(world, -64));
    CHECK(!mc777_world_is_outside_build_height(world, 319));
    CHECK(mc777_world_is_outside_build_height(world, 320));
    CHECK(mc777_world_has_chunk(world, 12345, -6789));
    mc_world_destroy(world);
    mc_world_destroy(NULL);
}

/* positions on both sides of section and chunk borders, negative included */
static const int32_t kBorderPositions[][3] = {
    {0, -64, 0}, {-1, -64, -1}, {15, -49, 15}, {16, -48, 16}, {-16, -1, -16},
    {-17, 0, -17}, {31, 15, -32}, {32, 16, -33}, {-1, 319, 0}, {0, 318, -1},
    {7, 63, 8}, {7, 64, 8}, {-8, 64, 7}, {33552991, 100, -33552976},
    {-33552976, 101, 33552991}, {-2049, 255, 2048},
};

static void test_set_get(void)
{
    McError error;
    McWorld *world = new_world(true);
    CHECK(world != NULL);
    if (world == NULL) return;
    size_t count = sizeof(kBorderPositions) / sizeof(kBorderPositions[0]);
    for (size_t i = 0; i < count; i++) {
        Mc777BlockPos pos = at(kBorderPositions[i][0], kBorderPositions[i][1],
            kBorderPositions[i][2]);
        CHECK(mc777_world_get_block_raw(world, pos) == 0);
        mc_error_clear(&error);
        CHECK(mc777_world_set_block_state(world, pos, (int32_t)(100U + i), &error));
    }
    for (size_t i = 0; i < count; i++) {
        Mc777BlockPos pos = at(kBorderPositions[i][0], kBorderPositions[i][1],
            kBorderPositions[i][2]);
        CHECK(mc777_world_get_block_raw(world, pos) == (int32_t)(100U + i));
        CHECK(mc777_world_get_block_state(world, pos) == (int32_t)(100U + i));
    }
    CHECK(mc777_world_get_block_raw(world, at(-2, -64, -1)) == 0);
    CHECK(mc777_world_get_block_raw(world, at(-1, -63, -1)) == 0);
    /* outside the build height and outside ChunkPos.isValid */
    CHECK(mc777_world_get_block_raw(world, at(0, -65, 0)) == -1);
    CHECK(mc777_world_get_block_raw(world, at(0, 320, 0)) == -1);
    CHECK(mc777_world_get_block_state(world, at(0, 320, 0)) == 18649);
    CHECK(mc777_world_get_block_raw(world, at(33552992, 0, 0)) == -1);
    CHECK(mc777_world_get_block_raw(world, at(0, 0, -33552977)) == -1);
    mc_error_clear(&error);
    CHECK(!mc777_world_set_block_state(world, at(0, 320, 0), 1, &error)
        && error.code == MC_ERROR_INVALID_ARGUMENT);
    mc_error_clear(&error);
    CHECK(!mc777_world_set_block_state(world, at(33552992, 0, 0), 1, &error)
        && error.code == MC_ERROR_INVALID_ARGUMENT);
    mc_error_clear(&error);
    CHECK(!mc777_world_set_block_state(world, at(0, 0, 0), 35723, &error)
        && error.code == MC_ERROR_INVALID_ARGUMENT);
    mc_error_clear(&error);
    CHECK(!mc777_world_set_block_state(world, at(0, 0, 0), -1, &error));

    /* one section through the PalettedContainer configurations a section
     * grows through: 4-bit linear (up to 16 entries), 5..8-bit hash map (up
     * to 256), 16-bit global; i * 7919 % 35723 is distinct for every i and
     * air only for i == 0 */
    Mc777WorldSection *section = NULL;
    static const struct { uint32_t after; uint8_t kind; } kinds[] = {
        {1U, MC777_PALETTE_LINEAR}, {15U, MC777_PALETTE_LINEAR}, {16U, MC777_PALETTE_HASHMAP},
        {255U, MC777_PALETTE_HASHMAP}, {256U, MC777_PALETTE_GLOBAL}, {4095U, MC777_PALETTE_GLOBAL},
    };
    size_t next_kind = 0U;
    for (uint32_t i = 0; i < 4096U; i++) {
        int32_t state = (int32_t)((i * 7919U) % 35723U);
        Mc777BlockPos pos = at(64 + (int32_t)(i & 15U), -32 + (int32_t)(i >> 8),
            -80 + (int32_t)((i >> 4) & 15U));
        if (!mc777_world_set_block_state(world, pos, state, &error)) {
            CHECK(false);
            break;
        }
        if (next_kind < sizeof(kinds) / sizeof(kinds[0]) && kinds[next_kind].after == i) {
            section = section_of(world, 4, -2, -5);
            CHECK(section != NULL && section->states.kind == kinds[next_kind].kind);
            next_kind++;
        }
    }
    CHECK(next_kind == sizeof(kinds) / sizeof(kinds[0]));
    bool all = true;
    for (uint32_t i = 0; i < 4096U; i++) {
        int32_t state = (int32_t)((i * 7919U) % 35723U);
        Mc777BlockPos pos = at(64 + (int32_t)(i & 15U), -32 + (int32_t)(i >> 8),
            -80 + (int32_t)((i >> 4) & 15U));
        if (mc777_world_get_block_raw(world, pos) != state) all = false;
    }
    CHECK(all);
    section = section_of(world, 4, -2, -5);
    /* (0 * 7919) % 35723 is air, every other state is not */
    CHECK(section != NULL && section->non_empty_block_count == 4095);
    for (uint32_t i = 0; i < 4096U; i++) {
        Mc777BlockPos pos = at(64 + (int32_t)(i & 15U), -32 + (int32_t)(i >> 8),
            -80 + (int32_t)((i >> 4) & 15U));
        if (!mc777_world_set_block_state(world, pos, 0, &error)) all = false;
    }
    CHECK(all);
    CHECK(section != NULL && section->non_empty_block_count == 0);
    CHECK(mc777_world_get_block_raw(world, at(70, -30, -70)) == 0);
    /* LevelChunk.setBlockState: an air state in a section that has only air
     * changes nothing */
    CHECK(mc777_world_set_block_state(world, at(70, -30, -70), 18650, &error));
    CHECK(mc777_world_get_block_raw(world, at(70, -30, -70)) == 0);
    /* cave_air and void_air count as air (BlockState.isAir) */
    CHECK(mc777_world_set_block_state(world, at(71, -30, -70), 1, &error));
    CHECK(mc777_world_set_block_state(world, at(70, -30, -70), 18650, &error));
    CHECK(mc777_world_set_block_state(world, at(72, -30, -70), 18649, &error));
    CHECK(section != NULL && section->non_empty_block_count == 1);
    CHECK(mc777_world_get_block_raw(world, at(70, -30, -70)) == 18650);
    CHECK(mc777_world_get_block_raw(world, at(72, -30, -70)) == 18649);
    free_world(world);
}

static void test_session_world(void)
{
    McError error;
    McWorld *world = new_world(false);
    CHECK(world != NULL);
    if (world == NULL) return;
    CHECK(!mc777_world_has_chunk(world, 0, 0));
    CHECK(mc777_world_get_block_raw(world, at(1, 2, 3)) == -1);
    CHECK(mc777_world_get_block_state(world, at(1, 2, 3)) == 18649);
    mc_error_clear(&error);
    CHECK(!mc777_world_set_block_state(world, at(1, 2, 3), 1, &error)
        && error.code == MC_ERROR_INVALID_STATE);
    /* block updates for unloaded columns are ignored like Level.setBlock */
    unsigned char body[64];
    size_t size = build_block_update(body, sizeof(body), 1, 2, 3, 1);
    CHECK(apply(world, PKT_BLOCK_UPDATE, body, size, &error) && error.code == MC_ERROR_NONE);
    CHECK(mc777_world_get_block_raw(world, at(1, 2, 3)) == -1);
    free_world(world);
}

static void test_reference_chunk(void)
{
    static unsigned char chunk[CHUNK_PACKET_SIZE + 64U];
    McError error;
    size_t size = build_reference_chunk(chunk, sizeof(chunk));
    CHECK(size == CHUNK_PACKET_SIZE);
    CHECK(fnv1a(chunk, size) == CHUNK_PACKET_FNV);
    McWorld *world = new_world(false);
    CHECK(world != NULL);
    if (world == NULL) return;
    CHECK(apply(world, PKT_LEVEL_CHUNK, chunk, size, &error) && error.code == MC_ERROR_NONE);
    CHECK(mc777_world_has_chunk(world, -1, -2));
    CHECK(!mc777_world_has_chunk(world, -1, -1));
    size_t samples = sizeof(kChunkSamples) / sizeof(kChunkSamples[0]);
    size_t matched = 0U;
    for (size_t i = 0; i < samples; i++) {
        int32_t state = mc777_world_get_block_raw(world,
            at(kChunkSamples[i][0], kChunkSamples[i][1], kChunkSamples[i][2]));
        if (state == kChunkSamples[i][3]) {
            matched++;
        } else {
            fprintf(stderr, "  sample %d,%d,%d = %d, expected %d\n", kChunkSamples[i][0],
                kChunkSamples[i][1], kChunkSamples[i][2], state, kChunkSamples[i][3]);
        }
    }
    CHECK(matched == samples);
    /* single value, linear, hash map, global and the stone in the water section */
    CHECK(mc777_world_get_block_raw(world, at(-16, -64, -32)) == 1);
    CHECK(mc777_world_get_block_raw(world, at(-16, -48, -32)) == 1);
    CHECK(mc777_world_get_block_raw(world, at(-9, -48, -32)) == 15180);
    CHECK(mc777_world_get_block_raw(world, at(-11, -32, -32)) == 2);
    CHECK(mc777_world_get_block_raw(world, at(-13, -16, -32)) == 111);
    CHECK(mc777_world_get_block_raw(world, at(-1, 0, -17)) == 89);
    CHECK(mc777_world_get_block_raw(world, at(-13, 5, -25)) == 1);
    CHECK(mc777_world_get_block_raw(world, at(-1, 47, -17)) == 1);
    CHECK(mc777_world_get_block_raw(world, at(-2, 47, -17)) == 0);
    /* LevelChunkSection counts as sent */
    bool loaded = false;
    CHECK(mc777_world_section_has_fluid(world, -1, -1, -2, &loaded) && loaded);
    CHECK(mc777_world_section_has_fluid(world, -1, 0, -2, &loaded));
    CHECK(!mc777_world_section_has_fluid(world, -1, 1, -2, &loaded));
    Mc777WorldSection *section = section_of(world, -1, -2, -2);
    CHECK(section != NULL && section->non_empty_block_count == 820);
    CHECK(section != NULL && section->states.kind == MC777_PALETTE_HASHMAP
        && section->states.bits == 5U);
    section = section_of(world, -1, -4, -2);
    CHECK(section != NULL && section->states.kind == MC777_PALETTE_SINGLE);
    section = section_of(world, -1, -3, -2);
    CHECK(section != NULL && section->states.kind == MC777_PALETTE_LINEAR);
    section = section_of(world, -1, -1, -2);
    CHECK(section != NULL && section->states.kind == MC777_PALETTE_GLOBAL
        && section->fluid_count == 499);
    /* the real section_blocks_update of section (-1, 4, -2) */
    CHECK(apply_hex(world, PKT_SECTION_BLOCKS_UPDATE, kPkt_section_update));
    CHECK(mc777_world_get_block_raw(world, at(-16, 64, -32)) == 1);
    CHECK(mc777_world_get_block_raw(world, at(-1, 79, -17)) == 8666);
    CHECK(mc777_world_get_block_raw(world, at(-8, 70, -20)) == 661);
    section = section_of(world, -1, 4, -2);
    CHECK(section != NULL && section->non_empty_block_count == 3);
    /* a second chunk packet for the same column replaces it */
    CHECK(apply(world, PKT_LEVEL_CHUNK, chunk, size, &error));
    CHECK(mc777_world_get_block_raw(world, at(-1, 79, -17)) == 0);
    /* the real forget_level_chunk of (-1, -2) */
    CHECK(apply_hex(world, PKT_FORGET_LEVEL_CHUNK, kPkt_forget));
    CHECK(!mc777_world_has_chunk(world, -1, -2));
    CHECK(mc777_world_get_block_raw(world, at(-16, -64, -32)) == -1);
    CHECK(mc777_world_get_block_state(world, at(-16, -64, -32)) == 18649);
    /* forgetting an unknown column is harmless */
    CHECK(apply_hex(world, PKT_FORGET_LEVEL_CHUNK, kPkt_forget));
    free_world(world);
}

static void test_block_packets(void)
{
    McError error;
    unsigned char body[64];
    McWorld *world = new_world(true);
    CHECK(world != NULL);
    if (world == NULL) return;
    /* the real block_update: oak_fence at (-5, 70, -20) */
    CHECK(apply_hex(world, PKT_BLOCK_UPDATE, kPkt_block_update));
    CHECK(mc777_world_get_block_raw(world, at(-5, 70, -20)) == 8666);
    size_t size = build_block_update(body, sizeof(body), -5, 70, -20, 0);
    CHECK(apply(world, PKT_BLOCK_UPDATE, body, size, &error));
    CHECK(mc777_world_get_block_raw(world, at(-5, 70, -20)) == 0);
    size = build_block_update(body, sizeof(body), -33554432, -2048, 33554431, 1);
    CHECK(apply(world, PKT_BLOCK_UPDATE, body, size, &error) && error.code == MC_ERROR_NONE);
    size = build_block_update(body, sizeof(body), 9, 400, 9, 1);
    CHECK(apply(world, PKT_BLOCK_UPDATE, body, size, &error));
    CHECK(mc777_world_get_block_raw(world, at(9, 319, 9)) == 0);
    /* a state id outside Block.BLOCK_STATE_REGISTRY fails without changes */
    size = build_block_update(body, sizeof(body), 1, 1, 1, 35723);
    CHECK(!apply(world, PKT_BLOCK_UPDATE, body, size, &error));
    CHECK(error.code != MC_ERROR_NONE && error.packet_id == PKT_BLOCK_UPDATE
        && error.protocol == 777 && error.direction == MC_PACKET_CLIENTBOUND);
    CHECK(mc777_world_get_block_raw(world, at(1, 1, 1)) == 0);
    size = build_block_update(body, sizeof(body), 1, 1, 1, -5);
    CHECK(!apply(world, PKT_BLOCK_UPDATE, body, size, &error));
    /* truncated and trailing bodies */
    size = build_block_update(body, sizeof(body), 1, 1, 1, 1);
    CHECK(!apply(world, PKT_BLOCK_UPDATE, body, size - 1U, &error));
    body[size] = 0;
    CHECK(!apply(world, PKT_BLOCK_UPDATE, body, size + 1U, &error));
    CHECK(mc777_world_get_block_raw(world, at(1, 1, 1)) == 0);
    /* section_blocks_update with a bad second entry applies nothing */
    {
        McPacket packet;
        mc_packet_init(&packet, body, sizeof(body));
        mc_packet_i64(&packet, 0);                 /* SectionPos (0, 0, 0) */
        mc_packet_varint(&packet, 2);
        mc_packet_varlong(&packet, (int64_t)((1ULL << 12) | 0x123U));
        mc_packet_varlong(&packet, (int64_t)((35723ULL << 12) | 0x001U));
        CHECK(!apply(world, PKT_SECTION_BLOCKS_UPDATE, body, packet.length, &error));
        CHECK(error.packet_id == PKT_SECTION_BLOCKS_UPDATE);
        CHECK(mc777_world_get_block_raw(world, at(1, 3, 2)) == 0);
        mc_packet_init(&packet, body, sizeof(body));
        mc_packet_i64(&packet, 0);
        mc_packet_varint(&packet, 3);
        mc_packet_varlong(&packet, (int64_t)((1ULL << 12) | 0x123U));
        CHECK(!apply(world, PKT_SECTION_BLOCKS_UPDATE, body, packet.length, &error));
        mc_packet_init(&packet, body, sizeof(body));
        mc_packet_i64(&packet, 0);
        mc_packet_varint(&packet, -1);
        CHECK(!apply(world, PKT_SECTION_BLOCKS_UPDATE, body, packet.length, &error));
        CHECK(mc777_world_get_block_raw(world, at(1, 3, 2)) == 0);
    }
    /* set_time: game time, then the clock updates */
    {
        McPacket packet;
        mc_packet_init(&packet, body, sizeof(body));
        mc_packet_i64(&packet, 123456789012LL);
        mc_packet_varint(&packet, 0);
        CHECK(apply(world, PKT_SET_TIME, body, packet.length, &error));
        CHECK(world->game_time == 123456789012LL);
        mc777_world_tick(world);
        CHECK(world->game_time == 123456789013LL);
    }
    /* unknown ids are ignored; bad arguments are refused */
    CHECK(apply(world, 4000, body, 3U, &error) && error.code == MC_ERROR_NONE);
    CHECK(!apply(world, PKT_BLOCK_UPDATE, NULL, 3U, &error)
        && error.code == MC_ERROR_INVALID_ARGUMENT);
    CHECK(!mc_world_apply_packet(world, -1, body, 1U, &error)
        && error.code == MC_ERROR_INVALID_ARGUMENT);
    CHECK(!mc_world_apply_packet(world, PKT_BLOCK_UPDATE, body, 2U, &error)
        && error.code != MC_ERROR_NONE);
    free_world(world);
}

typedef void (*SectionWriter)(McPacket *);

static void test_palette_errors(void)
{
    static unsigned char chunk[24576];
    static const SectionWriter bad[] = {
        section_single_bad, section_single_negative, section_linear_bad,
        section_linear_bad_index, section_hashmap_bad, section_global_bad,
    };
    McError error;
    McWorld *world = new_world(false);
    CHECK(world != NULL);
    if (world == NULL) return;
    size_t size = build_chunk(chunk, sizeof(chunk), 3, 4, section_single_glass);
    CHECK(apply(world, PKT_LEVEL_CHUNK, chunk, size, &error));
    CHECK(mc777_world_get_block_raw(world, at(48, -64, 64)) == 661);
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        /* a failing packet for a loaded and for an unloaded column */
        for (int target = 0; target < 2; target++) {
            int32_t chunk_x = target == 0 ? 3 : 5;
            size = build_chunk(chunk, sizeof(chunk), chunk_x, 4, bad[i]);
            CHECK(size != 0U);
            bool ok = apply(world, PKT_LEVEL_CHUNK, chunk, size, &error);
            CHECK(!ok);
            CHECK(error.code == MC_ERROR_INVALID_PACKET_BODY);
            CHECK(error.packet_id == PKT_LEVEL_CHUNK && error.protocol == 777
                && error.state == MC_STATE_PLAY && error.direction == MC_PACKET_CLIENTBOUND);
        }
        CHECK(mc777_world_get_block_raw(world, at(48, -64, 64)) == 661);
        CHECK(!mc777_world_has_chunk(world, 5, 4));
    }
    /* the public wrapper reports the same failure */
    size = build_chunk(chunk, sizeof(chunk), 3, 4, section_global_bad);
    CHECK(!mc_world_apply_packet(world, PKT_LEVEL_CHUNK, chunk, size, &error)
        && error.code == MC_ERROR_INVALID_PACKET_BODY);
    /* the highest valid id in a 16-bit global container is accepted */
    size = build_chunk(chunk, sizeof(chunk), 6, 4, section_global_ok);
    CHECK(apply(world, PKT_LEVEL_CHUNK, chunk, size, &error) && error.code == MC_ERROR_NONE);
    CHECK(mc777_world_get_block_raw(world, at(96, -64, 64)) == 35722);
    CHECK(mc777_world_get_block_raw(world, at(111, -49, 79)) == 35722 - 4095);
    /* truncated chunk bodies fail at every length without changes */
    size = build_chunk(chunk, sizeof(chunk), 3, 4, section_air);
    bool all_failed = true;
    for (size_t cut = 0; cut < size; cut += (cut < 64U ? 1U : 97U)) {
        if (apply(world, PKT_LEVEL_CHUNK, chunk, cut, &error)) all_failed = false;
    }
    CHECK(all_failed);
    CHECK(mc777_world_get_block_raw(world, at(48, -64, 64)) == 661);
    /* trailing bytes after the light data */
    chunk[size] = 0;
    CHECK(!apply(world, PKT_LEVEL_CHUNK, chunk, size + 1U, &error));
    /* an all-air chunk then replaces the glass */
    CHECK(apply(world, PKT_LEVEL_CHUNK, chunk, size, &error));
    CHECK(mc777_world_get_block_raw(world, at(48, -64, 64)) == 0);
    free_world(world);
}

static void test_public_blocks(void)
{
    if (!need_math("public mc_world_* blocks")) return;
    McError error;
    McWorld *world = mc_world_create(-64, 384, &error);
    CHECK(world != NULL);
    if (world == NULL) return;
    size_t count = sizeof(kBorderPositions) / sizeof(kBorderPositions[0]);
    for (size_t i = 0; i < count; i++) {
        CHECK(mc_world_set_block(world, kBorderPositions[i][0], kBorderPositions[i][1],
            kBorderPositions[i][2], (int32_t)(200U + i), &error));
    }
    for (size_t i = 0; i < count; i++) {
        CHECK(mc_world_get_block(world, kBorderPositions[i][0], kBorderPositions[i][1],
            kBorderPositions[i][2]) == (int32_t)(200U + i));
    }
    CHECK(mc_world_get_block(world, 0, 320, 0) == -1);
    CHECK(!mc_world_set_block(world, 0, -65, 0, 1, &error)
        && error.code == MC_ERROR_INVALID_ARGUMENT);
    CHECK(!mc_world_set_block(world, 0, 0, 0, 35723, &error));
    CHECK(mc_world_get_block(NULL, 0, 0, 0) == -1);
    mc_world_destroy(world);
}

/* ---- world border ---- */

static const BorderExpect *border_expect(const char *name)
{
    for (size_t i = 0; i < sizeof(kBorderExpect) / sizeof(kBorderExpect[0]); i++) {
        if (strcmp(kBorderExpect[i].name, name) == 0) return &kBorderExpect[i];
    }
    return NULL;
}

static void check_border(const McWorld *world, const char *name, int line)
{
    const BorderExpect *expect = border_expect(name);
    if (expect == NULL) {
        check_true(false, line, name);
        return;
    }
    check_double(mc777_border_size(world), expect->size, line, name);
    check_double(mc777_border_min_x(world), expect->min_x, line, name);
    check_double(mc777_border_max_x(world), expect->max_x, line, name);
    check_double(mc777_border_min_z(world), expect->min_z, line, name);
    check_double(mc777_border_max_z(world), expect->max_z, line, name);
    check_true(world->border.moving == expect->moving, line, name);
    check_true(!expect->moving || world->border.lerp_progress == expect->lerp_time, line, name);
}

static void test_border(void)
{
    if (!need_math("world border")) return;
    McWorld *world = new_world(true);
    CHECK(world != NULL);
    if (world == NULL) return;
    check_border(world, "default", __LINE__);
    mc777_border_set(world, 10.5, -20.25, 100.0);
    check_border(world, "static", __LINE__);
    {
        static const double within[4][6] = {
            {-39.5, 0, -70.25, -39.0, 1, -70.0}, {-39.6, 0, -70.25, -39.0, 1, -70.0},
            {59.0, 0, 29.0, 60.5, 1, 29.75}, {59.0, 0, 29.0, 60.50001, 1, 29.75},
        };
        CHECK(mc777_border_is_within_bounds_aabb(world, aabb6(within[0])));
        CHECK(!mc777_border_is_within_bounds_aabb(world, aabb6(within[1])));
        CHECK(mc777_border_is_within_bounds_aabb(world, aabb6(within[2])));
        CHECK(!mc777_border_is_within_bounds_aabb(world, aabb6(within[3])));
        CHECK_D(mc777_border_distance_to_border(world, 0.0, 0.0), kBorderDistance[0]);
        CHECK_D(mc777_border_distance_to_border(world, 59.0, -20.0), kBorderDistance[1]);
        CHECK_D(mc777_border_distance_to_border(world, 100.0, 100.0), kBorderDistance[2]);
        static const double near[6] = {58.7, 64, -20.3, 59.3, 65.8, -19.7};
        CHECK(mc777_border_close_at(world, 59.0, -20.0, aabb6(near)));
        CHECK(!mc777_border_close_at(world, 0.0, 0.0, aabb6(near)));
        CHECK(mc777_border_close_at(world, 61.0, -20.0, aabb6(near)));
        CHECK(mc777_border_is_within_bounds_xz(world, 0.0, 0.0));
        CHECK(!mc777_border_is_within_bounds_xz(world, 60.5, 0.0));
    }
    mc777_border_lerp_size_between(world, 100.0, 50.0, 10, 0);
    static const char *const lerp_names[] = {
        "lerp0", "lerp1", "lerp2", "lerp3", "lerp4", "lerp5", "lerp6", "lerp7", "lerp8",
        "lerp9", "lerp10", "lerp11",
    };
    for (size_t t = 0; t < 12U; t++) {
        check_border(world, lerp_names[t], __LINE__);
        mc777_border_tick(world);
    }
    mc777_border_lerp_size_between(world, 20.0, 30.0, 0, 5);
    check_border(world, "lerp_zero0", __LINE__);
    mc777_border_tick(world);
    check_border(world, "lerp_zero1", __LINE__);
    mc777_border_lerp_size_between(world, 20.0, 30.0, -4, 5);
    check_border(world, "lerp_neg0", __LINE__);
    mc777_border_tick(world);
    check_border(world, "lerp_neg1", __LINE__);
    mc777_border_set(world, 30.0, 0.0, 100.0);
    mc777_border_set_absolute_max_size(&world->border, 40);
    check_border(world, "absmax", __LINE__);
    mc777_border_lerp_size_between(world, 100.0, 60.0, 4, 0);
    mc777_border_tick(world);
    check_border(world, "moving_absmax", __LINE__);
    {
        /* getCollisionShape: everything outside x [-20, 40], z [-40, 40] */
        Mc777Shape border;
        Mc777Shape probe;
        CHECK(mc777_border_collision_shape(world, &border));
        static const double inside[6] = {-19.5, 0.0, -39.5, 39.5, 1.0, 39.5};
        static const double crossing[6] = {39.5, 0.0, 0.0, 40.5, 1.0, 1.0};
        static const double below[6] = {0.0, -40.0, -40.5, 1.0, -39.0, -39.5};
        mc777_shapes_create(aabb6(inside), &probe);
        CHECK(!mc777_shapes_join_is_not_empty(&border, &probe, MC777_OP_AND));
        mc777_shapes_create(aabb6(crossing), &probe);
        CHECK(mc777_shapes_join_is_not_empty(&border, &probe, MC777_OP_AND));
        mc777_shapes_create(aabb6(below), &probe);
        CHECK(mc777_shapes_join_is_not_empty(&border, &probe, MC777_OP_AND));
        /* noBorderCollision for a source near the edge */
        CHECK(!mc777_world_no_border_collision_at(world, 39.6, 0.5, aabb6(crossing)));
        CHECK(mc777_world_no_border_collision_at(world, 0.0, 0.0, aabb6(inside)));
    }
    free_world(world);

    /* the real border packets in client order */
    world = new_world(true);
    CHECK(world != NULL);
    if (world == NULL) return;
    CHECK(apply_hex(world, PKT_INITIALIZE_BORDER, kPkt_border_init));
    check_border(world, "after_init", __LINE__);
    CHECK(world->border.warning_blocks == 7 && world->border.warning_time == 20);
    CHECK(world->border.absolute_max_size == 29999984);
    mc777_world_tick(world);
    mc777_world_tick(world);
    check_border(world, "after_init_tick2", __LINE__);
    CHECK(apply_hex(world, PKT_SET_BORDER_CENTER, kPkt_border_center));
    check_border(world, "after_center", __LINE__);
    CHECK(apply_hex(world, PKT_SET_BORDER_SIZE, kPkt_border_size));
    check_border(world, "after_size", __LINE__);
    CHECK(apply_hex(world, PKT_SET_BORDER_LERP_SIZE, kPkt_border_lerp));
    mc777_world_tick(world);
    check_border(world, "after_lerp_tick1", __LINE__);
    CHECK(apply_hex(world, PKT_SET_BORDER_WARNING_DELAY, kPkt_border_delay));
    CHECK(apply_hex(world, PKT_SET_BORDER_WARNING_DISTANCE, kPkt_border_dist));
    CHECK(world->border.warning_time == 15 && world->border.warning_blocks == 5);
    {
        McError error;
        unsigned char body[16];
        size_t size = hex_decode(kPkt_border_center, body, sizeof(body));
        CHECK(!apply(world, PKT_SET_BORDER_CENTER, body, size - 1U, &error)
            && error.packet_id == PKT_SET_BORDER_CENTER);
        check_border(world, "after_lerp_tick1", __LINE__);
    }
    mc_world_set_border(world, 10.5, -20.25, 100.0);
    check_border(world, "static", __LINE__);
    free_world(world);
}

/* ---- collision getters (MATH + GENERATED) ---- */

#define STATE_STONE 1
#define STATE_WATER 89
#define STATE_GLASS 661
#define STATE_OAK_FENCE 8666
#define STATE_OAK_SLAB 15180
#define STATE_SHULKER_BOX 16849
#define STATE_BAMBOO 18636
#define STATE_SCAFFOLD_D1_BOTTOM 24066
#define STATE_SCAFFOLD_D0 24080
#define STATE_POWDER_SNOW 30519

static McWorld *collision_world(void)
{
    static const int32_t blocks[][4] = {
        {0, 64, 0, STATE_STONE}, {1, 64, 0, STATE_OAK_SLAB}, {2, 64, 0, STATE_OAK_FENCE},
        {3, 64, 0, STATE_SCAFFOLD_D0}, {4, 64, 0, STATE_SCAFFOLD_D1_BOTTOM},
        {5, 64, 0, STATE_WATER}, {6, 64, 0, STATE_BAMBOO}, {7, 64, 0, STATE_POWDER_SNOW},
        {-1, 64, -1, STATE_STONE}, {2, 64, 1, STATE_STONE}, {1, 65, 0, STATE_OAK_SLAB},
        {0, 65, 2, STATE_GLASS}, {17, 64, 0, STATE_STONE}, {-30, -64, 5, STATE_STONE},
        {20, 80, 20, STATE_SHULKER_BOX},
    };
    McError error;
    McWorld *world = new_world(true);
    if (world == NULL) return NULL;
    for (size_t i = 0; i < sizeof(blocks) / sizeof(blocks[0]); i++) {
        if (!mc777_world_set_block_state(world, at(blocks[i][0], blocks[i][1], blocks[i][2]),
                blocks[i][3], &error)) {
            free_world(world);
            return NULL;
        }
    }
    unsigned char body[16];
    size_t size = build_forget(body, sizeof(body), 1, 0);
    if (!apply(world, PKT_FORGET_LEVEL_CHUNK, body, size, &error)) {
        free_world(world);
        return NULL;
    }
    return world;
}

static Mc777CollisionContext context_for(CtxKind kind)
{
    Mc777CollisionContext context = mc777_collision_context_empty();
    switch (kind) {
    case CTX_ABOVE65:
        context.is_entity = true;
        context.entity_bottom = 65.0;
        break;
    case CTX_BOTTOM64_5:
        context.is_entity = true;
        context.entity_bottom = 64.5;
        break;
    case CTX_BELOW64:
        context.is_entity = true;
        context.entity_bottom = 63.9;
        break;
    case CTX_DESCENDING65:
        context.is_entity = true;
        context.descending = true;
        context.entity_bottom = 65.0;
        break;
    case CTX_WITH_POSITION65:
        context = mc777_collision_context_with_position(NULL, 65.0);
        break;
    case CTX_FLUID:
        context.always_collide_with_fluid = true;
        break;
    default:
        break;
    }
    return context;
}

typedef struct {
    size_t count;
    Mc777BlockPos pos[16];
    Mc777Aabb bounds[16];
} CollectedShapes;

static bool collect_shape(void *userdata, Mc777BlockPos pos, const Mc777Shape *shape)
{
    CollectedShapes *collected = userdata;
    if (collected->count < 16U) {
        collected->pos[collected->count] = pos;
        collected->bounds[collected->count] = mc777_shape_bounds(shape);
    }
    collected->count++;
    return true;
}

typedef struct {
    size_t count;
    StepEntry entries[32];
    size_t stop_after;
} CollectedSteps;

static bool collect_step(void *userdata, Mc777BlockPos pos, int32_t step)
{
    CollectedSteps *collected = userdata;
    if (collected->count < 32U) {
        StepEntry entry = {pos.x, pos.y, pos.z, step};
        collected->entries[collected->count] = entry;
    }
    collected->count++;
    return collected->stop_after == 0U || collected->count < collected->stop_after;
}

static void test_collisions(void)
{
    if (!need_physics("block collisions")) return;
    McWorld *world = collision_world();
    CHECK(world != NULL);
    if (world == NULL) return;
    for (size_t c = 0; c < sizeof(kCollCases) / sizeof(kCollCases[0]); c++) {
        const CollCase *test = &kCollCases[c];
        Mc777CollisionContext context = context_for(test->ctx);
        CollectedShapes collected;
        memset(&collected, 0, sizeof(collected));
        mc777_world_for_each_block_collision(world, &context, aabb6(test->box), false,
            collect_shape, &collected);
        bool same = collected.count == test->count;
        for (size_t i = 0; same && i < test->count; i++) {
            const CollEntry *entry = &test->entries[i];
            Mc777Aabb b = collected.bounds[i];
            same = collected.pos[i].x == entry->x && collected.pos[i].y == entry->y
                && collected.pos[i].z == entry->z && b.min_x == entry->b[0]
                && b.min_y == entry->b[1] && b.min_z == entry->b[2] && b.max_x == entry->b[3]
                && b.max_y == entry->b[4] && b.max_z == entry->b[5];
        }
        if (!same) {
            fprintf(stderr, "  collisions %s: %zu shapes, expected %zu\n", test->name,
                collected.count, test->count);
            for (size_t i = 0; i < collected.count && i < 16U; i++) {
                Mc777Aabb b = collected.bounds[i];
                fprintf(stderr, "    %d,%d,%d [%.17g %.17g %.17g %.17g %.17g %.17g]\n",
                    collected.pos[i].x, collected.pos[i].y, collected.pos[i].z, b.min_x,
                    b.min_y, b.min_z, b.max_x, b.max_y, b.max_z);
            }
        }
        check_true(same, __LINE__, test->name);
        /* getBlockCollisions returns the same shapes */
        Mc777ShapeList list;
        memset(&list, 0, sizeof(list));
        CHECK(mc777_world_get_block_collisions(world, &context, aabb6(test->box), &list));
        CHECK(list.count == test->count && !list.failed);
        mc777_shape_list_free(&list);
    }
    /* a visitor that stops ends the iteration */
    {
        Mc777CollisionContext context = mc777_collision_context_empty();
        CHECK(!mc777_world_for_each_block_collision(world, &context,
            aabb6(kCollCases[0].box), false, mc777_world_stop_at_shape, &(bool){false}));
    }
    static const double stone_box[6] = {-0.2, 64.2, -0.2, 0.3, 65.5, 0.3};
    static const double air_box[6] = {10.2, 80.2, 10.2, 10.8, 81.8, 10.8};
    static const double shulker_box[6] = {20.2, 80.2, 20.2, 20.8, 81.8, 20.8};
    static const double beside_box[6] = {21.0, 80.2, 20.2, 21.6, 81.8, 20.8};
    static const double glass_box[6] = {0.2, 65.2, 2.2, 0.8, 65.8, 2.8};
    CHECK(!mc777_world_no_collision(world, NULL, aabb6(stone_box), false));
    CHECK(mc777_world_no_collision(world, NULL, aabb6(air_box), false));
    CHECK(mc777_world_collides_with_suffocating_block(world, NULL, aabb6(shulker_box)));
    CHECK(!mc777_world_collides_with_suffocating_block(world, NULL, aabb6(beside_box)));
    CHECK(!mc777_world_collides_with_suffocating_block(world, NULL, aabb6(glass_box)));
    CHECK(!mc777_world_collides_with_suffocating_block(world, NULL, aabb6(air_box)));
    {
        McLocalPlayer player;
        memset(&player, 0, sizeof(player));
        player.entity.position = mc777_vec3(0.95, 65.0, 0.4);
        static const double support_box[6] = {0.65, 64.999999, 0.1, 1.25, 65.0, 0.7};
        Mc777BlockPos support = at(0, 0, 0);
        CHECK(mc777_world_find_supporting_block(world, &player, aabb6(support_box), &support));
        CHECK(support.x == 0 && support.y == 64 && support.z == 0);
    }
    free_world(world);
}

static void test_clip(void)
{
    if (!need_physics("clip")) return;
    McWorld *world = collision_world();
    CHECK(world != NULL);
    if (world == NULL) return;
    /* the fluid case needs FluidState.getShape from the FLUID slot */
    bool fluid = mc777_fluid_is_same(MC777_FLUID_WATER, MC777_FLUID_WATER)
        || skip_group("clip with ClipContext.Fluid.ANY", "FLUID slot is a stub");
    for (size_t i = 0; i < sizeof(kClipCases) / sizeof(kClipCases[0]); i++) {
        const ClipCase *test = &kClipCases[i];
        if (test->fluid != MC777_CLIP_FLUID_NONE && !fluid) continue;
        Mc777ClipContext context;
        memset(&context, 0, sizeof(context));
        context.from = test->from;
        context.to = test->to;
        context.block = MC777_CLIP_BLOCK_COLLIDER;
        context.fluid = test->fluid;
        context.collision = mc777_collision_context_empty();
        Mc777BlockHitResult hit;
        memset(&hit, 0, sizeof(hit));
        CHECK(mc777_world_clip(world, &context, &hit));
        check_true(hit.miss == test->miss, __LINE__, "clip miss");
        check_vec3(hit.location, test->location, __LINE__);
        check_true(hit.direction == test->direction, __LINE__, "clip direction");
        check_true(hit.pos.x == test->pos[0] && hit.pos.y == test->pos[1]
            && hit.pos.z == test->pos[2], __LINE__, "clip pos");
        check_true(hit.inside == test->inside, __LINE__, "clip inside");
        if (hit.miss != test->miss || hit.direction != test->direction) {
            fprintf(stderr, "  clip case %zu: miss %d dir %d pos %d,%d,%d\n", i, (int)hit.miss,
                (int)hit.direction, hit.pos.x, hit.pos.y, hit.pos.z);
        }
    }
    free_world(world);
}

static void test_steps(void)
{
    if (!need_math("forEachBlockIntersectedBetween")) return;
    for (size_t i = 0; i < sizeof(kStepCases) / sizeof(kStepCases[0]); i++) {
        const StepCase *test = &kStepCases[i];
        CollectedSteps collected;
        memset(&collected, 0, sizeof(collected));
        bool result = mc777_world_for_each_block_intersected_between(test->from, test->to,
            aabb6(test->box), collect_step, &collected);
        bool same = result == test->result && collected.count == test->count;
        for (size_t k = 0; same && k < test->count; k++) {
            same = memcmp(&collected.entries[k], &test->entries[k], sizeof(StepEntry)) == 0;
        }
        if (!same) {
            fprintf(stderr, "  steps case %zu:", i);
            for (size_t k = 0; k < collected.count && k < 32U; k++) {
                fprintf(stderr, " %d,%d,%d@%d", collected.entries[k].x, collected.entries[k].y,
                    collected.entries[k].z, collected.entries[k].step);
            }
            fprintf(stderr, "\n");
        }
        check_true(same, __LINE__, "forEachBlockIntersectedBetween");
    }
    /* a visitor returning false stops the walk and the result is false */
    {
        const StepCase *test = &kStepCases[1];
        CollectedSteps collected;
        memset(&collected, 0, sizeof(collected));
        collected.stop_after = 3U;
        CHECK(!mc777_world_for_each_block_intersected_between(test->from, test->to,
            aabb6(test->box), collect_step, &collected));
        CHECK(collected.count == 3U);
    }
}

/* ---- tracked entities (MATH + GENERATED) ---- */

static Mc777TrackedEntity *entity_by_id(McWorld *world, int32_t id)
{
    for (size_t i = 0; i < world->entity_count; i++) {
        if (world->entities[i].entity_id == id) return &world->entities[i];
    }
    return NULL;
}

static size_t entity_shapes(McWorld *world, Mc777Aabb box, Mc777Aabb *first)
{
    Mc777ShapeList list;
    memset(&list, 0, sizeof(list));
    CHECK(mc777_world_get_entity_collisions(world, NULL, box, &list));
    size_t count = list.count;
    if (count > 0U && first != NULL) *first = mc777_shape_bounds(&list.items[0]);
    mc777_shape_list_free(&list);
    return count;
}

static void test_boat(void)
{
    if (!need_physics("boat tracking")) return;
    McWorld *world = new_world(true);
    CHECK(world != NULL);
    if (world == NULL) return;
    CHECK(apply_hex(world, PKT_ADD_ENTITY, kPkt_add_boat));
    CHECK(world->entity_count == 1U);
    Mc777TrackedEntity *boat = entity_by_id(world, 100);
    CHECK(boat != NULL);
    if (boat == NULL) {
        free_world(world);
        return;
    }
    CHECK(boat->kind == MC777_ENTITY_KIND_BOAT && boat->alive);
    check_box(boat->bb, kBoatBox0, __LINE__);
    CHECK_F(boat->y_rot, 0x42b40000U);
    /* getEntityCollisions sees the boat box */
    {
        static const double around[6] = {1.0, 63.0, -3.0, 2.0, 65.0, -2.0};
        static const double away[6] = {10.0, 63.0, -3.0, 11.0, 65.0, -2.0};
        static const double touching[6] = {2.1875, 63.0, -3.0, 3.0, 65.0, -2.0};
        Mc777Aabb first = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
        CHECK(entity_shapes(world, aabb6(around), &first) == 1U);
        check_box(first, kBoatBox0, __LINE__);
        CHECK(entity_shapes(world, aabb6(away), NULL) == 0U);
        /* the query box is inflated by 1.0E-7 before the intersection test */
        CHECK(entity_shapes(world, aabb6(touching), NULL) == 1U);
        CHECK(!mc777_world_no_collision(world, NULL, aabb6(around), false));
    }
    /* move_entity_pos: interpolation towards the decoded position */
    CHECK(apply_hex(world, PKT_MOVE_ENTITY_POS, kPkt_move_pos));
    boat = entity_by_id(world, 100);
    check_vec3(boat->lerp_target, kBoatTarget1, __LINE__);
    CHECK(boat->lerp_steps == 3);
    check_box(boat->bb, kBoatBox0, __LINE__);
    /* an unloaded chunk stops ticking the boat (EntitySection TRACKED) */
    {
        McError error;
        unsigned char body[16];
        static unsigned char chunk[24576];
        size_t size = build_forget(body, sizeof(body), 0, -1);
        CHECK(apply(world, PKT_FORGET_LEVEL_CHUNK, body, size, &error));
        mc777_world_tick(world);
        boat = entity_by_id(world, 100);
        check_box(boat->bb, kBoatBox0, __LINE__);
        CHECK(entity_shapes(world, boat->bb, NULL) == 1U);
        size = build_chunk(chunk, sizeof(chunk), 0, -1, section_air);
        CHECK(apply(world, PKT_LEVEL_CHUNK, chunk, size, &error));
    }
    for (int t = 0; t < 3; t++) {
        mc777_world_tick(world);
        boat = entity_by_id(world, 100);
        check_vec3(boat->position, kBoatTicks[t], __LINE__);
        check_box(boat->bb, kBoatTicks[t] + 3, __LINE__);
    }
    CHECK(boat->lerp_steps == 0);
    /* entity_position_sync (linear path) interpolates again */
    {
        static const uint64_t target[3] = {
            0x4024000000000000ULL, 0x4050000000000000ULL, 0x4024000000000000ULL,
        };
        CHECK_D(mc777_vec3_distance_to_sqr(boat->position, mc777_vec3(10.0, 64.0, 10.0)),
            kBoatSyncDistance);
        CHECK(apply_hex(world, PKT_ENTITY_POSITION_SYNC, kPkt_sync_linear));
        boat = entity_by_id(world, 100);
        check_vec3(boat->lerp_target, target, __LINE__);
    }
    for (int t = 3; t < 6; t++) {
        mc777_world_tick(world);
        boat = entity_by_id(world, 100);
        check_vec3(boat->position, kBoatTicks[t], __LINE__);
        check_box(boat->bb, kBoatTicks[t] + 3, __LINE__);
    }
    /* move_entity_pos with two steps: the path ends at the second step */
    CHECK(apply_hex(world, PKT_MOVE_ENTITY_POS, kPkt_move_pos_stepped));
    boat = entity_by_id(world, 100);
    check_vec3(boat->lerp_target, kBoatStepped + 3, __LINE__);
    /* teleport_entity farther than 64 blocks: setPos without interpolation */
    CHECK(apply_hex(world, PKT_TELEPORT_ENTITY, kPkt_teleport_far));
    boat = entity_by_id(world, 100);
    check_box(boat->bb, kBoatFar, __LINE__);
    /* a pig is not collidable and is not tracked */
    CHECK(apply_hex(world, PKT_ADD_ENTITY, kPkt_add_pig));
    CHECK(world->entity_count == 1U);
    /* remove_entities (100, 999) */
    CHECK(apply_hex(world, PKT_REMOVE_ENTITIES, kPkt_remove));
    CHECK(world->entity_count == 0U);
    CHECK(entity_shapes(world, aabb6((const double[6]){199.0, 63.0, 199.0, 201.0, 65.0, 201.0}),
        NULL) == 0U);
    /* a boat below min_y - 64 is discarded by its tick */
    {
        McError error;
        unsigned char body[128];
        size_t size = hex_decode(kPkt_add_boat, body, sizeof(body));
        CHECK(apply(world, PKT_ADD_ENTITY, body, size, &error));
        boat = entity_by_id(world, 100);
        CHECK(boat != NULL);
        McPacket packet;
        mc_packet_init(&packet, body, sizeof(body));
        mc_packet_varint(&packet, 100);
        mc_packet_double(&packet, 0.5);
        mc_packet_double(&packet, -200.0);
        mc_packet_double(&packet, 0.5);
        for (int k = 0; k < 3; k++) mc_packet_double(&packet, 0.0);
        mc_packet_float(&packet, 0.0F);
        mc_packet_float(&packet, 0.0F);
        mc_packet_i32(&packet, 0);
        mc_packet_bool(&packet, false);
        CHECK(apply(world, PKT_TELEPORT_ENTITY, body, packet.length, &error));
        mc777_world_tick(world);
        CHECK(world->entity_count == 0U);
    }
    free_world(world);
}

static void test_shulker(void)
{
    if (!need_physics("shulker tracking")) return;
    McWorld *world = new_world(true);
    CHECK(world != NULL);
    if (world == NULL) return;
    CHECK(apply_hex(world, PKT_ADD_ENTITY, kPkt_add_shulker));
    Mc777TrackedEntity *shulker = entity_by_id(world, 101);
    CHECK(shulker != NULL);
    if (shulker == NULL) {
        free_world(world);
        return;
    }
    CHECK(shulker->kind == MC777_ENTITY_KIND_SHULKER);
    check_vec3(shulker->position, kShulkerPos, __LINE__);
    check_box(shulker->bb, kShulkerBox0, __LINE__);
    /* DATA_PEEK_ID 30: currentPeekAmount moves by 0.05 per tick */
    CHECK(apply_hex(world, PKT_SET_ENTITY_DATA, kPkt_data_peek));
    size_t ticks = sizeof(kShulkerTicks) / sizeof(kShulkerTicks[0]);
    for (size_t t = 0; t < ticks; t++) {
        mc777_world_tick(world);
        shulker = entity_by_id(world, 101);
        size_t index = (size_t)(shulker - world->entities);
        float peek = world->chunks->extras[index].current_peek;
        CHECK_F(peek, kShulkerTicks[t].peek);
        CHECK_F(mc777_world_shulker_physical_peek(peek), kShulkerTicks[t].phys);
        check_box(shulker->bb, kShulkerTicks[t].box, __LINE__);
        Mc777Aabb first = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
        CHECK(entity_shapes(world, shulker->bb, &first) == 1U);
        check_box(first, kShulkerTicks[t].box, __LINE__);
    }
    /* the target is reached: further ticks keep the box */
    mc777_world_tick(world);
    shulker = entity_by_id(world, 101);
    check_box(shulker->bb, kShulkerTicks[ticks - 1U].box, __LINE__);
    /* DATA_ATTACH_FACE_ID north: the box opens towards south */
    CHECK(apply_hex(world, PKT_SET_ENTITY_DATA, kPkt_data_face));
    shulker = entity_by_id(world, 101);
    CHECK(shulker->attach_face == MC777_DIRECTION_NORTH);
    check_box(shulker->bb, kShulkerNorthBox, __LINE__);
    /* relative teleport: Shulker.setPos snaps to the block grid and closes */
    CHECK(apply_hex(world, PKT_TELEPORT_ENTITY, kPkt_teleport_rel));
    shulker = entity_by_id(world, 101);
    check_vec3(shulker->position, kShulkerMovedPos, __LINE__);
    check_box(shulker->bb, kShulkerMovedBox, __LINE__);
    CHECK(shulker->peek == 0U);
    /* DATA_HEALTH_ID 0: a dead shulker no longer collides and stays tracked */
    CHECK(entity_shapes(world, shulker->bb, NULL) == 1U);
    CHECK(apply_hex(world, PKT_SET_ENTITY_DATA, kPkt_data_dead));
    shulker = entity_by_id(world, 101);
    CHECK(!shulker->alive);
    CHECK(entity_shapes(world, shulker->bb, NULL) == 0U);
    mc777_world_tick(world);
    CHECK(world->entity_count == 1U);
    /* entity data for an unknown entity is ignored */
    {
        McError error;
        unsigned char body[16];
        size_t size = hex_decode(kPkt_data_peek, body, sizeof(body));
        body[0] = 0x66;
        CHECK(apply(world, PKT_SET_ENTITY_DATA, body, size, &error) && error.code == MC_ERROR_NONE);
    }
    /* a second add_entity with the same id replaces the shulker */
    CHECK(apply_hex(world, PKT_ADD_ENTITY, kPkt_add_shulker));
    CHECK(world->entity_count == 1U);
    shulker = entity_by_id(world, 101);
    CHECK(shulker != NULL && shulker->alive);
    check_box(shulker->bb, kShulkerBox0, __LINE__);
    free_world(world);
}

static void test_entity_packet_errors(void)
{
    McError error;
    unsigned char body[256];
    McWorld *world = new_world(true);
    CHECK(world != NULL);
    if (world == NULL) return;
    static const struct { int32_t id; const char *hex; } packets[] = {
        {PKT_ADD_ENTITY, kPkt_add_boat}, {PKT_MOVE_ENTITY_POS, kPkt_move_pos},
        {PKT_MOVE_ENTITY_POS, kPkt_move_pos_stepped}, {55, kPkt_move_pos_rot},
        {57, kPkt_move_rot}, {PKT_ENTITY_POSITION_SYNC, kPkt_sync_linear},
        {PKT_ENTITY_POSITION_SYNC, kPkt_sync_stepped}, {PKT_TELEPORT_ENTITY, kPkt_teleport_far},
        {PKT_REMOVE_ENTITIES, kPkt_remove},
    };
    for (size_t i = 0; i < sizeof(packets) / sizeof(packets[0]); i++) {
        size_t size = hex_decode(packets[i].hex, body, sizeof(body));
        /* applied to boat 100 (tracked once GENERATED-777 knows oak_boat) */
        CHECK(apply(world, packets[i].id, body, size, &error) && error.code == MC_ERROR_NONE);
        /* every truncation fails */
        bool all_failed = true;
        for (size_t cut = 0; cut < size; cut++) {
            if (apply(world, packets[i].id, body, cut, &error)) all_failed = false;
        }
        check_true(all_failed, __LINE__, packets[i].hex);
        body[size] = 0;
        check_true(!apply(world, packets[i].id, body, size + 1U, &error), __LINE__, packets[i].hex);
    }
    free_world(world);
}

int main(void)
{
    const char *require = getenv("MC_WORLD_REQUIRE_PHYSICS");
    g_require_physics = require != NULL && strcmp(require, "1") == 0;
    test_create();
    test_set_get();
    test_session_world();
    test_reference_chunk();
    test_block_packets();
    test_palette_errors();
    test_public_blocks();
    test_border();
    test_collisions();
    test_clip();
    test_steps();
    test_boat();
    test_shulker();
    test_entity_packet_errors();
    if (g_failures != 0) {
        fprintf(stderr, "FAIL medium world: %d of %d checks failed\n", g_failures, g_checks);
        return 1;
    }
    printf("PASS medium world (%d checks)\n", g_checks);
    return 0;
}
