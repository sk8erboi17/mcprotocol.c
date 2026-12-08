/* MEDIUM local player tests (Task 10): LocalPlayer client layer, packets
 * and McSession. The test includes api.c to reach the static internals;
 * the defines below rename every public symbol of that copy so it links
 * next to the api.c the Makefile adds. Regenerate them when
 * tests/public_symbols.txt changes:
 *   grep -v '^#' tests/public_symbols.txt | awk '{print "#define " $1 " t10_" $1}'
 */
#define mc776_play_serverbound_block_dig_decode t10_mc776_play_serverbound_block_dig_decode
#define mc776_play_serverbound_block_dig_encode t10_mc776_play_serverbound_block_dig_encode
#define mc776_play_serverbound_use_item_decode t10_mc776_play_serverbound_use_item_decode
#define mc776_play_serverbound_use_item_encode t10_mc776_play_serverbound_use_item_encode
#define mc_attribute_iterator_next t10_mc_attribute_iterator_next
#define mc_backend_name t10_mc_backend_name
#define mc_block_change_iterator_next t10_mc_block_change_iterator_next
#define mc_canonical_header_init t10_mc_canonical_header_init
#define mc_chunk_section_block_state t10_mc_chunk_section_block_state
#define mc_chunk_section_iterator_init t10_mc_chunk_section_iterator_init
#define mc_chunk_section_iterator_next t10_mc_chunk_section_iterator_next
#define mc_client_attack_entity t10_mc_client_attack_entity
#define mc_client_backend t10_mc_client_backend
#define mc_client_click_container_button t10_mc_client_click_container_button
#define mc_client_click_window t10_mc_client_click_window
#define mc_client_close_window t10_mc_client_close_window
#define mc_client_connect t10_mc_client_connect
#define mc_client_connect_profile t10_mc_client_connect_profile
#define mc_client_create t10_mc_client_create
#define mc_client_destroy t10_mc_client_destroy
#define mc_client_dig_block t10_mc_client_dig_block
#define mc_client_disconnect t10_mc_client_disconnect
#define mc_client_open t10_mc_client_open
#define mc_client_place_block t10_mc_client_place_block
#define mc_client_poll t10_mc_client_poll
#define mc_client_protocol t10_mc_client_protocol
#define mc_client_request_respawn t10_mc_client_request_respawn
#define mc_client_run t10_mc_client_run
#define mc_client_select_hotbar_slot t10_mc_client_select_hotbar_slot
#define mc_client_send t10_mc_client_send
#define mc_client_send_batch t10_mc_client_send_batch
#define mc_client_send_client_information t10_mc_client_send_client_information
#define mc_client_send_command t10_mc_client_send_command
#define mc_client_send_entity_action t10_mc_client_send_entity_action
#define mc_client_send_named t10_mc_client_send_named
#define mc_client_send_player_abilities t10_mc_client_send_player_abilities
#define mc_client_send_player_input t10_mc_client_send_player_input
#define mc_client_send_player_position t10_mc_client_send_player_position
#define mc_client_set_automatic_replies t10_mc_client_set_automatic_replies
#define mc_client_set_backend t10_mc_client_set_backend
#define mc_client_set_compression t10_mc_client_set_compression
#define mc_client_set_local_address t10_mc_client_set_local_address
#define mc_client_set_creative_slot t10_mc_client_set_creative_slot
#define mc_client_set_creative_slot_damage t10_mc_client_set_creative_slot_damage
#define mc_client_set_read_timeout t10_mc_client_set_read_timeout
#define mc_client_set_state t10_mc_client_set_state
#define mc_client_set_stream_transforms t10_mc_client_set_stream_transforms
#define mc_client_shutdown_write t10_mc_client_shutdown_write
#define mc_client_state t10_mc_client_state
#define mc_client_swing_arm t10_mc_client_swing_arm
#define mc_client_traffic t10_mc_client_traffic
#define mc_client_use_item t10_mc_client_use_item
#define mc_client_wait t10_mc_client_wait
#define mc_client_wait_closed t10_mc_client_wait_closed
#define mc_decode_canonical_action t10_mc_decode_canonical_action
#define mc_decode_canonical_block_change t10_mc_decode_canonical_block_change
#define mc_decode_canonical_inventory t10_mc_decode_canonical_inventory
#define mc_decode_canonical_movement t10_mc_decode_canonical_movement
#define mc_decode_packet t10_mc_decode_packet
#define mc_entity_id_iterator_next t10_mc_entity_id_iterator_next
#define mc_entity_metadata_iterator t10_mc_entity_metadata_iterator
#define mc_entity_metadata_iterator_next t10_mc_entity_metadata_iterator_next
#define mc_entity_equipment_slot_supported t10_mc_entity_equipment_slot_supported
#define mc_error_clear t10_mc_error_clear
#define mc_error_name t10_mc_error_name
#define mc_item_component_iterator_next t10_mc_item_component_iterator_next
#define mc_item_components_iterator t10_mc_item_components_iterator
#define mc_item_iterator_next t10_mc_item_iterator_next
#define mc_local_player_add_effect t10_mc_local_player_add_effect
#define mc_local_player_apply_packet t10_mc_local_player_apply_packet
#define mc_local_player_create t10_mc_local_player_create
#define mc_local_player_destroy t10_mc_local_player_destroy
#define mc_local_player_reset t10_mc_local_player_reset
#define mc_local_player_set_abilities t10_mc_local_player_set_abilities
#define mc_local_player_set_attribute_base t10_mc_local_player_set_attribute_base
#define mc_local_player_set_game_mode t10_mc_local_player_set_game_mode
#define mc_local_player_set_option t10_mc_local_player_set_option
#define mc_local_player_state t10_mc_local_player_state
#define mc_local_player_tick t10_mc_local_player_tick
#define mc_local_player_tick_move t10_mc_local_player_tick_move
#define mc_multi_block_change_iterator t10_mc_multi_block_change_iterator
#define mc_offline_uuid t10_mc_offline_uuid
#define mc_packet_arm_animation t10_mc_packet_arm_animation
#define mc_packet_at t10_mc_packet_at
#define mc_packet_attack_entity t10_mc_packet_attack_entity
#define mc_packet_block_dig t10_mc_packet_block_dig
#define mc_packet_block_place t10_mc_packet_block_place
#define mc_packet_bool t10_mc_packet_bool
#define mc_packet_buffer_i32 t10_mc_packet_buffer_i32
#define mc_packet_buffer_varint t10_mc_packet_buffer_varint
#define mc_packet_bytes t10_mc_packet_bytes
#define mc_packet_client_information t10_mc_packet_client_information
#define mc_packet_close_window t10_mc_packet_close_window
#define mc_packet_command t10_mc_packet_command
#define mc_packet_container_button t10_mc_packet_container_button
#define mc_packet_count t10_mc_packet_count
#define mc_packet_decoded_size t10_mc_packet_decoded_size
#define mc_packet_double t10_mc_packet_double
#define mc_packet_empty_window_click t10_mc_packet_empty_window_click
#define mc_packet_entity_action t10_mc_packet_entity_action
#define mc_packet_family t10_mc_packet_family
#define mc_packet_family_name t10_mc_packet_family_name
#define mc_packet_float t10_mc_packet_float
#define mc_packet_held_item_slot t10_mc_packet_held_item_slot
#define mc_packet_i16 t10_mc_packet_i16
#define mc_packet_i32 t10_mc_packet_i32
#define mc_packet_i64 t10_mc_packet_i64
#define mc_packet_i8 t10_mc_packet_i8
#define mc_packet_id t10_mc_packet_id
#define mc_packet_init t10_mc_packet_init
#define mc_packet_name t10_mc_packet_name
#define mc_packet_nbt t10_mc_packet_nbt
#define mc_packet_plain_item t10_mc_packet_plain_item
#define mc_packet_player_abilities t10_mc_packet_player_abilities
#define mc_packet_player_input t10_mc_packet_player_input
#define mc_packet_player_position t10_mc_packet_player_position
#define mc_packet_position t10_mc_packet_position
#define mc_packet_respawn_request t10_mc_packet_respawn_request
#define mc_packet_set_creative_slot t10_mc_packet_set_creative_slot
#define mc_packet_set_creative_slot_damage t10_mc_packet_set_creative_slot_damage
#define mc_packet_string t10_mc_packet_string
#define mc_packet_string_n t10_mc_packet_string_n
#define mc_packet_u16 t10_mc_packet_u16
#define mc_packet_u32 t10_mc_packet_u32
#define mc_packet_u64 t10_mc_packet_u64
#define mc_packet_u8 t10_mc_packet_u8
#define mc_packet_untrusted_component_item t10_mc_packet_untrusted_component_item
#define mc_packet_use_item t10_mc_packet_use_item
#define mc_packet_uuid t10_mc_packet_uuid
#define mc_packet_varint t10_mc_packet_varint
#define mc_packet_varlong t10_mc_packet_varlong
#define mc_packet_window_click t10_mc_packet_window_click
#define mc_protocol_by_name t10_mc_protocol_by_name
#define mc_protocol_features t10_mc_protocol_features
#define mc_protocol_name t10_mc_protocol_name
#define mc_protocol_supported t10_mc_protocol_supported
#define mc_reader_block_change t10_mc_reader_block_change
#define mc_reader_clientbound_block_event t10_mc_reader_clientbound_block_event
#define mc_reader_bool t10_mc_reader_bool
#define mc_reader_buffer_i32 t10_mc_reader_buffer_i32
#define mc_reader_buffer_varint t10_mc_reader_buffer_varint
#define mc_reader_bytes t10_mc_reader_bytes
#define mc_reader_clientbound_entity_spawn t10_mc_reader_clientbound_entity_spawn
#define mc_reader_clientbound_object_spawn t10_mc_reader_clientbound_object_spawn
#define mc_reader_clientbound_world_particles t10_mc_reader_clientbound_world_particles
#define mc_reader_clientbound_entity_status t10_mc_reader_clientbound_entity_status
#define mc_reader_clientbound_entity_look t10_mc_reader_clientbound_entity_look
#define mc_reader_clientbound_entity_move t10_mc_reader_clientbound_entity_move
#define mc_reader_clientbound_entity_move_look t10_mc_reader_clientbound_entity_move_look
#define mc_reader_clientbound_join_game t10_mc_reader_clientbound_join_game
#define mc_reader_clientbound_living_entity_spawn t10_mc_reader_clientbound_living_entity_spawn
#define mc_reader_clientbound_player_info t10_mc_reader_clientbound_player_info
#define mc_reader_clientbound_player_remove t10_mc_reader_clientbound_player_remove
#define mc_reader_clientbound_player_position t10_mc_reader_clientbound_player_position
#define mc_reader_clientbound_remove_entities t10_mc_reader_clientbound_remove_entities
#define mc_reader_clientbound_respawn t10_mc_reader_clientbound_respawn
#define mc_reader_clientbound_system_chat t10_mc_reader_clientbound_system_chat
#define mc_reader_clientbound_time_update t10_mc_reader_clientbound_time_update
#define mc_reader_container_content t10_mc_reader_container_content
#define mc_reader_container_data t10_mc_reader_container_data
#define mc_reader_container_open t10_mc_reader_container_open
#define mc_reader_double t10_mc_reader_double
#define mc_reader_entity_equipment t10_mc_reader_entity_equipment
#define mc_reader_entity_hand_use_metadata t10_mc_reader_entity_hand_use_metadata
#define mc_reader_finish t10_mc_reader_finish
#define mc_reader_float t10_mc_reader_float
#define mc_reader_i16 t10_mc_reader_i16
#define mc_reader_i32 t10_mc_reader_i32
#define mc_reader_i64 t10_mc_reader_i64
#define mc_reader_i8 t10_mc_reader_i8
#define mc_reader_init t10_mc_reader_init
#define mc_reader_init_mode t10_mc_reader_init_mode
#define mc_reader_inventory_slot_update t10_mc_reader_inventory_slot_update
#define mc_reader_item_stack t10_mc_reader_item_stack
#define mc_reader_nbt t10_mc_reader_nbt
#define mc_reader_nbt_name t10_mc_reader_nbt_name
#define mc_reader_nbt_value t10_mc_reader_nbt_value
#define mc_reader_plain_item t10_mc_reader_plain_item
#define mc_reader_position t10_mc_reader_position
#define mc_reader_remaining t10_mc_reader_remaining
#define mc_reader_scoreboard_display t10_mc_reader_scoreboard_display
#define mc_reader_scoreboard_objective t10_mc_reader_scoreboard_objective
#define mc_reader_scoreboard_reset t10_mc_reader_scoreboard_reset
#define mc_reader_scoreboard_score t10_mc_reader_scoreboard_score
#define mc_reader_skip t10_mc_reader_skip
#define mc_reader_string t10_mc_reader_string
#define mc_reader_string_bounded t10_mc_reader_string_bounded
#define mc_reader_u16 t10_mc_reader_u16
#define mc_reader_u32 t10_mc_reader_u32
#define mc_reader_u64 t10_mc_reader_u64
#define mc_reader_u8 t10_mc_reader_u8
#define mc_reader_uuid t10_mc_reader_uuid
#define mc_player_info_iterator t10_mc_player_info_iterator
#define mc_player_info_iterator_next t10_mc_player_info_iterator_next
#define mc_player_remove_iterator t10_mc_player_remove_iterator
#define mc_session_client t10_mc_session_client
#define mc_session_connect t10_mc_session_connect
#define mc_session_create t10_mc_session_create
#define mc_session_destroy t10_mc_session_destroy
#define mc_session_player t10_mc_session_player
#define mc_session_poll t10_mc_session_poll
#define mc_session_set_callbacks t10_mc_session_set_callbacks
#define mc_session_tick t10_mc_session_tick
#define mc_session_world t10_mc_session_world
#define mc_uuid_iterator_next t10_mc_uuid_iterator_next
#define mc_reader_varint t10_mc_reader_varint
#define mc_reader_varlong t10_mc_reader_varlong
#define mc_remove_entities_iterator t10_mc_remove_entities_iterator
#define mc_replay_reader_finish t10_mc_replay_reader_finish
#define mc_replay_reader_init t10_mc_replay_reader_init
#define mc_replay_reader_next t10_mc_replay_reader_next
#define mc_server_accept t10_mc_server_accept
#define mc_server_create t10_mc_server_create
#define mc_server_destroy t10_mc_server_destroy
#define mc_server_port t10_mc_server_port
#define mc_status_ping t10_mc_status_ping
#define mc_status_ping_nonce t10_mc_status_ping_nonce
#define mc_stream_decoder_buffered_size t10_mc_stream_decoder_buffered_size
#define mc_stream_decoder_config_init t10_mc_stream_decoder_config_init
#define mc_stream_decoder_create t10_mc_stream_decoder_create
#define mc_stream_decoder_destroy t10_mc_stream_decoder_destroy
#define mc_stream_decoder_feed t10_mc_stream_decoder_feed
#define mc_stream_decoder_finish t10_mc_stream_decoder_finish
#define mc_stream_decoder_reset t10_mc_stream_decoder_reset
#define mc_stream_decoder_retained_size t10_mc_stream_decoder_retained_size
#define mc_stream_decoder_set_compression t10_mc_stream_decoder_set_compression
#define mc_supported_protocols t10_mc_supported_protocols
#define mc_time_update_iterator t10_mc_time_update_iterator
#define mc_time_update_iterator_next t10_mc_time_update_iterator_next
#define mc_update_attributes_iterator t10_mc_update_attributes_iterator
#define mc_uuid_format t10_mc_uuid_format
#define mc_uuid_parse t10_mc_uuid_parse
#define mc_window_items_iterator t10_mc_window_items_iterator
#define mc_world_apply_packet t10_mc_world_apply_packet
#define mc_world_create t10_mc_world_create
#define mc_world_destroy t10_mc_world_destroy
#define mc_world_get_block t10_mc_world_get_block
#define mc_world_set_block t10_mc_world_set_block
#define mc_world_set_border t10_mc_world_set_border
#define mc_world_set_prediction_sequence t10_mc_world_set_prediction_sequence
#include "../api.c"

#include <sys/wait.h>

/* Expected values marked "oracle" were produced by running the Mojang 26.3
 * classes (LocalPlayer, PositionMoveRotation, LpVec3, the serverbound packet
 * STREAM_CODECs) on the client classpath; see the Task 10 report. Checks
 * that need another slot's implementation are gated on a probe of that slot
 * and print SKIP while it is still a stub. */

#define CHECK(cond) \
    do { \
        if (!(cond)) { \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            exit(1); \
        } \
    } while (0)

static int t10_skipped;

static void t10_skip(const char *what)
{
    printf("SKIP %s (needs another slot)\n", what);
    t10_skipped++;
}

/* ---- byte helpers (independent of the library encoder) ---- */

typedef struct {
    unsigned char bytes[512];
    size_t size;
} T10Bytes;

static void t10_put_u8(T10Bytes *out, unsigned value)
{
    CHECK(out->size < sizeof(out->bytes));
    out->bytes[out->size++] = (unsigned char)value;
}

static void t10_put_be(T10Bytes *out, uint64_t value, unsigned width)
{
    for (unsigned i = width; i > 0U; i--) {
        t10_put_u8(out, (unsigned)((value >> (8U * (i - 1U))) & 0xFFU));
    }
}

static void t10_put_double(T10Bytes *out, double value)
{
    uint64_t bits = 0U;
    memcpy(&bits, &value, sizeof(bits));
    t10_put_be(out, bits, 8U);
}

static void t10_put_float(T10Bytes *out, float value)
{
    uint32_t bits = 0U;
    memcpy(&bits, &value, sizeof(bits));
    t10_put_be(out, bits, 4U);
}

static void t10_put_varint(T10Bytes *out, int32_t value)
{
    uint32_t bits = (uint32_t)value;
    do {
        unsigned byte = bits & 0x7FU;
        bits >>= 7U;
        if (bits != 0U) byte |= 0x80U;
        t10_put_u8(out, byte);
    } while (bits != 0U);
}

static void t10_put_string(T10Bytes *out, const char *text)
{
    const size_t size = strlen(text);
    t10_put_varint(out, (int32_t)size);
    for (size_t i = 0; i < size; i++) t10_put_u8(out, (unsigned char)text[i]);
}

static void t10_put_nbt_name(T10Bytes *out, const char *name)
{
    const size_t size = strlen(name);
    t10_put_be(out, size, 2U);
    for (size_t i = 0; i < size; i++) t10_put_u8(out, (unsigned char)name[i]);
}

static void t10_put_hex(T10Bytes *out, const char *hex)
{
    for (size_t i = 0; hex[i] != '\0'; i += 2U) {
        unsigned value = 0U;
        for (size_t j = 0; j < 2U; j++) {
            const char c = hex[i + j];
            CHECK(c != '\0');
            value = value * 16U + (unsigned)(c <= '9' ? c - '0' : c - 'a' + 10);
        }
        t10_put_u8(out, value);
    }
}

static uint64_t t10_dbits(double value)
{
    uint64_t bits = 0U;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static uint32_t t10_fbits(float value)
{
    uint32_t bits = 0U;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

/* ---- packet capture ---- */

typedef struct {
    int32_t id;
    size_t size;
    unsigned char bytes[64];
} T10Packet;

typedef struct {
    T10Packet packets[64];
    size_t count;
} T10Capture;

static void t10_capture(void *userdata, int32_t packet_id,
    const unsigned char *payload, size_t size)
{
    T10Capture *capture = userdata;
    CHECK(capture->count < 64U);
    CHECK(size <= sizeof(capture->packets[0].bytes));
    T10Packet *packet = &capture->packets[capture->count++];
    packet->id = packet_id;
    packet->size = size;
    if (size != 0U) memcpy(packet->bytes, payload, size);
}

static bool t10_packet_is(const T10Packet *packet, int32_t id,
    const T10Bytes *expected)
{
    if (packet->id != id || packet->size != expected->size
        || memcmp(packet->bytes, expected->bytes, expected->size) != 0) {
        fprintf(stderr, "packet %d (%zu bytes):", (int)packet->id, packet->size);
        for (size_t i = 0; i < packet->size; i++) {
            fprintf(stderr, " %02x", packet->bytes[i]);
        }
        fprintf(stderr, "\nexpected %d (%zu bytes):", (int)id, expected->size);
        for (size_t i = 0; i < expected->size; i++) {
            fprintf(stderr, " %02x", expected->bytes[i]);
        }
        fprintf(stderr, "\n");
        return false;
    }
    return true;
}

static bool t10_packet_hex(const T10Packet *packet, int32_t id, const char *hex)
{
    T10Bytes expected = {{0}, 0U};
    t10_put_hex(&expected, hex);
    return t10_packet_is(packet, id, &expected);
}

static size_t t10_count_id(const T10Capture *capture, int32_t id)
{
    size_t count = 0U;
    for (size_t i = 0; i < capture->count; i++) {
        if (capture->packets[i].id == id) count++;
    }
    return count;
}

/* ---- fixtures ---- */

static McWorld *t10_world(bool loaded)
{
    McWorld *world = calloc(1U, sizeof(*world));
    CHECK(world != NULL);
    world->min_y = -64;
    world->height = 384;
    world->columns_loaded_by_default = loaded;
    McError error;
    mc_error_clear(&error);
    CHECK(mc777_world_init(world, -64, 384, loaded, &error));
    return world;
}

static void t10_world_free(McWorld *world)
{
    mc777_world_free(world);
    free(world);
}

static McLocalPlayer *t10_player(McWorld *world)
{
    McError error;
    mc_error_clear(&error);
    McLocalPlayer *player = mc_local_player_create(world, &error);
    CHECK(player != NULL);
    return player;
}

static void t10_player_free(McLocalPlayer *player)
{
    mc777_lp_side_purge(player);
    mc_local_player_destroy(player);
}

/* places the player and makes the client bookkeeping agree with it */
static void t10_place(McLocalPlayer *player, double x, double y, double z,
    float y_rot, float x_rot, bool on_ground, bool horizontal_collision)
{
    player->entity.position = mc777_lp_vec3(x, y, z);
    player->entity.y_rot = y_rot;
    player->entity.x_rot = x_rot;
    player->entity.on_ground = on_ground;
    player->entity.horizontal_collision = horizontal_collision;
    player->local.x_last = x;
    player->local.y_last = y;
    player->local.z_last = z;
    player->local.y_rot_last = y_rot;
    player->local.x_rot_last = x_rot;
    player->local.last_on_ground = on_ground;
    player->local.last_horizontal_collision = horizontal_collision;
    player->local.position_reminder = 0;
}

/* ---- probes of the other slots ---- */

static bool t10_math_live(void)
{
    return mc777_mth_clampf(5.0F, 0.0F, 1.0F) == 1.0F
        && mc777_java_sqrt(4.0) == 2.0 && mc777_mth_cos(0.0) == 1.0F
        && mc777_vec2_length(mc777_vec2(3.0F, 4.0F)) == 5.0F
        && mc777_vec3(1.0, 2.0, 3.0).z == 3.0
        && mc777_vec3_x_rot(mc777_vec3(0.0, 1.0, 0.0), 0.0F).y == 1.0
        && mc777_java_to_radians(180.0) > 3.14;
}

static bool t10_move_live(void)
{
    McWorld *world = t10_world(true);
    McLocalPlayer *player = t10_player(world);
    mc777_entity_set_pos(player, mc777_lp_vec3(1.0, 2.0, 3.0));
    mc777_entity_set_delta_movement(player, mc777_lp_vec3(0.25, 0.5, 0.75));
    mc777_entity_set_y_rot(player, 12.0F);
    const bool live = player->entity.position.z == 3.0
        && player->entity.delta_movement.z == 0.75
        && player->entity.y_rot == 12.0F;
    t10_player_free(player);
    t10_world_free(world);
    return live;
}

static bool t10_world_live(void)
{
    McWorld *world = t10_world(true);
    McError error;
    mc_error_clear(&error);
    const bool live = mc777_world_apply_packet(world, 0x7FFF, NULL, 0U, &error)
        && mc777_world_has_chunk_at(world, mc777_block_pos(0, 0, 0));
    t10_world_free(world);
    return live;
}

/* ---- clientbound packet builders ---- */

static void t10_position_packet(T10Bytes *out, int32_t teleport_id, double x,
    double y, double z, double dx, double dy, double dz, float y_rot,
    float x_rot, uint32_t relatives)
{
    out->size = 0U;
    t10_put_varint(out, teleport_id);
    t10_put_double(out, x);
    t10_put_double(out, y);
    t10_put_double(out, z);
    t10_put_double(out, dx);
    t10_put_double(out, dy);
    t10_put_double(out, dz);
    t10_put_float(out, y_rot);
    t10_put_float(out, x_rot);
    t10_put_be(out, relatives, 4U);
}

static void t10_spawn_info(T10Bytes *out, int32_t dimension_type,
    const char *dimension, int32_t game_mode)
{
    t10_put_varint(out, dimension_type);
    t10_put_string(out, dimension);
    t10_put_be(out, 0x0123456789ABCDEFULL, 8U); /* seed */
    t10_put_varint(out, game_mode);
    t10_put_varint(out, 0);                     /* no previous game mode */
    t10_put_u8(out, 0U);                        /* debug */
    t10_put_u8(out, 1U);                        /* flat */
    t10_put_u8(out, 1U);                        /* last death location */
    t10_put_string(out, "minecraft:overworld");
    t10_put_be(out, 0x0000000400000041ULL, 8U);
    t10_put_varint(out, 0);                     /* portal cooldown */
    t10_put_varint(out, 63);                    /* sea level */
}

static void t10_login_packet(T10Bytes *out, int32_t entity_id,
    int32_t dimension_type, const char *dimension, int32_t game_mode)
{
    out->size = 0U;
    t10_put_be(out, (uint32_t)entity_id, 4U);
    t10_put_u8(out, 0U);                        /* hardcore */
    t10_put_varint(out, 2);
    t10_put_string(out, "minecraft:overworld");
    t10_put_string(out, dimension);
    t10_put_varint(out, 20);
    t10_put_varint(out, 8);
    t10_put_varint(out, 6);
    t10_put_u8(out, 0U);
    t10_put_u8(out, 1U);
    t10_put_u8(out, 0U);
    t10_spawn_info(out, dimension_type, dimension, game_mode);
    t10_put_u8(out, 0U);                        /* online mode */
    t10_put_u8(out, 0U);                        /* secure chat */
}

static bool t10_apply(McLocalPlayer *player, int32_t id, const T10Bytes *body,
    McError *error)
{
    mc_error_clear(error);
    return mc_local_player_apply_packet(player, id, body->bytes, body->size,
        error);
}

static bool t10_tick(McLocalPlayer *player, T10Capture *capture)
{
    McPlayerInput input;
    memset(&input, 0, sizeof(input));
    input.yaw = player->entity.y_rot;
    input.pitch = player->entity.x_rot;
    capture->count = 0U;
    McError error;
    mc_error_clear(&error);
    return mc_local_player_tick(player, &input, t10_capture, capture, &error);
}

/* ---- tests ---- */

/* LocalPlayer.sendPosition: idle, move, rotate, both, status-only, reminder */
static void t10_test_send_position(void)
{
    McWorld *world = t10_world(true);
    McLocalPlayer *player = t10_player(world);
    T10Capture capture;
    memset(&capture, 0, sizeof(capture));
    player->local.out = t10_capture;
    player->local.out_userdata = &capture;
    t10_place(player, 10.5, 64.0, -3.25, 45.0F, 10.0F, true, false);

    mc777_local_player_send_position(player);                 /* idle */
    CHECK(capture.count == 0U && player->local.position_reminder == 1);

    player->entity.position.x = 10.75;                        /* move */
    mc777_local_player_send_position(player);
    CHECK(capture.count == 1U);
    CHECK(t10_packet_hex(&capture.packets[0], 30,
        "40258000000000004050000000000000c00a00000000000001")); /* oracle */
    CHECK(player->local.position_reminder == 0 && player->local.x_last == 10.75);

    player->entity.y_rot = 50.0F;                             /* rotate */
    mc777_local_player_send_position(player);
    CHECK(capture.count == 2U);
    CHECK(t10_packet_hex(&capture.packets[1], 32, "424800004120000001"));

    player->entity.position.z = -3.0;                         /* both */
    player->entity.x_rot = -5.0F;
    mc777_local_player_send_position(player);
    CHECK(capture.count == 3U);
    CHECK(t10_packet_hex(&capture.packets[2], 31,
        "40258000000000004050000000000000c00800000000000042480000c0a0000001"));

    player->entity.on_ground = false;                         /* status only */
    mc777_local_player_send_position(player);
    CHECK(capture.count == 4U);
    CHECK(t10_packet_hex(&capture.packets[3], 33, "00"));
    player->entity.horizontal_collision = true;
    mc777_local_player_send_position(player);
    CHECK(capture.count == 5U);
    CHECK(t10_packet_hex(&capture.packets[4], 33, "02"));

    player->entity.position.y = 64.0 + 1.0E-4;                /* below 2.0E-4 */
    mc777_local_player_send_position(player);
    CHECK(capture.count == 5U && player->local.position_reminder == 3);
    for (int32_t reminder = 4; reminder < 20; reminder++) {
        mc777_local_player_send_position(player);
        CHECK(capture.count == 5U && player->local.position_reminder == reminder);
    }
    mc777_local_player_send_position(player);                 /* reminder 20 */
    CHECK(capture.count == 6U);
    CHECK(t10_packet_hex(&capture.packets[5], 30,
        "402580000000000040500001a36e2eb2c00800000000000002"));
    CHECK(player->local.position_reminder == 0);

    /* sendIsSprintingIfNeeded goes first; autoJumpEnabled follows the option */
    player->entity.id = 300;
    player->local.was_sprinting = true;
    player->local.options.auto_jump = true;
    player->local.auto_jump_enabled = false;
    mc777_local_player_send_position(player);
    CHECK(capture.count == 7U);
    CHECK(t10_packet_hex(&capture.packets[6], 42, "ac020200"));
    CHECK(!player->local.was_sprinting && player->local.auto_jump_enabled);

    player->local.out = NULL;
    t10_player_free(player);
    t10_world_free(world);
    puts("ok send_position");
}

/* LocalPlayer.sendChanges: player_input only on change, nothing before load */
static void t10_test_send_changes(void)
{
    McWorld *world = t10_world(true);
    McLocalPlayer *player = t10_player(world);
    T10Capture capture;
    memset(&capture, 0, sizeof(capture));
    player->local.out = t10_capture;
    player->local.out_userdata = &capture;
    t10_place(player, 0.5, 64.0, 0.5, 0.0F, 0.0F, true, false);
    CHECK(player->local.has_client_loaded);
    player->local.key_presses.forward = true;
    player->local.key_presses.jump = true;
    mc777_lp_send_changes(player);
    CHECK(capture.count == 1U && t10_packet_hex(&capture.packets[0], 43, "11"));
    mc777_lp_send_changes(player);
    CHECK(capture.count == 1U);
    memset(&player->local.key_presses, 1, sizeof(player->local.key_presses));
    player->local.key_presses.forward = true;
    player->local.key_presses.backward = true;
    player->local.key_presses.left = true;
    player->local.key_presses.right = true;
    player->local.key_presses.jump = true;
    player->local.key_presses.shift = true;
    player->local.key_presses.sprint = true;
    mc777_lp_send_changes(player);
    CHECK(capture.count == 2U && t10_packet_hex(&capture.packets[1], 43, "7f"));
    player->local.has_client_loaded = false;
    memset(&player->local.key_presses, 0, sizeof(player->local.key_presses));
    player->entity.position.x = 9.0;
    mc777_lp_send_changes(player);
    CHECK(capture.count == 2U);

    /* LocalPlayer.onUpdateAbilities */
    player->player.abilities.flying = true;
    mc777_lp_on_update_abilities(player);
    CHECK(capture.count == 3U && t10_packet_hex(&capture.packets[2], 40, "02"));
    player->player.abilities.flying = false;
    mc777_lp_on_update_abilities(player);
    CHECK(capture.count == 4U && t10_packet_hex(&capture.packets[3], 40, "00"));

    player->local.out = NULL;
    t10_player_free(player);
    t10_world_free(world);
    puts("ok send_changes");
}

/* player_position between ticks: exactly one confirm, first packet of the
 * next tick, client_tick_end last; relative flags; queue limits */
static void t10_test_teleport(bool math_live, bool move_live)
{
    McWorld *world = t10_world(true);
    McLocalPlayer *player = t10_player(world);
    player->entity.id = 77;
    t10_place(player, 0.5, 64.0, 0.5, 0.0F, 0.0F, true, false);
    T10Capture *capture = calloc(1U, sizeof(*capture));
    CHECK(capture != NULL);
    McError error;
    T10Bytes body = {{0}, 0U};

    t10_position_packet(&body, 7, 1.5, 70.0, -2.5, 0.0, 0.0, 0.0, 90.0F, 10.0F, 0U);
    CHECK(t10_apply(player, 73, &body, &error));
    T10Bytes confirm = {{0}, 0U};
    t10_put_varint(&confirm, 7);
    t10_put_double(&confirm, player->entity.position.x);
    t10_put_double(&confirm, player->entity.position.y);
    t10_put_double(&confirm, player->entity.position.z);
    t10_put_float(&confirm, player->entity.y_rot);
    t10_put_float(&confirm, player->entity.x_rot);
    if (math_live && move_live) {
        T10Bytes oracle = {{0}, 0U};
        t10_put_hex(&oracle,
            "073ff80000000000004051800000000000c00400000000000042b4000041200000");
        CHECK(confirm.size == oracle.size
            && memcmp(confirm.bytes, oracle.bytes, oracle.size) == 0);
    } else {
        t10_skip("teleport target values");
    }
    CHECK(t10_tick(player, capture));
    CHECK(capture->count >= 2U);
    CHECK(t10_packet_is(&capture->packets[0], 0, &confirm));
    CHECK(t10_count_id(capture, 0) == 1U);
    CHECK(capture->packets[capture->count - 1U].id == 13
        && capture->packets[capture->count - 1U].size == 0U);
    CHECK(t10_tick(player, capture));
    CHECK(t10_count_id(capture, 0) == 0U);
    CHECK(capture->packets[capture->count - 1U].id == 13);

    /* several answers between two ticks keep their order */
    t10_position_packet(&body, 8, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0F, 0.0F,
        0x1FU);
    CHECK(t10_apply(player, 73, &body, &error));
    body.size = 0U;
    t10_put_float(&body, 30.0F);
    t10_put_u8(&body, 0U);
    t10_put_float(&body, 5.0F);
    t10_put_u8(&body, 0U);
    CHECK(t10_apply(player, 74, &body, &error));
    T10Bytes rot = {{0}, 0U};
    t10_put_float(&rot, player->entity.y_rot);
    t10_put_float(&rot, player->entity.x_rot);
    t10_put_u8(&rot, 0U);
    CHECK(player->entity.y_rot_o == player->entity.y_rot);
    t10_position_packet(&body, 9, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0F, 0.0F,
        0x1FU);
    CHECK(t10_apply(player, 73, &body, &error));
    CHECK(t10_tick(player, capture));
    CHECK(capture->count >= 4U);
    CHECK(capture->packets[0].id == 0 && capture->packets[0].bytes[0] == 8U);
    CHECK(t10_packet_is(&capture->packets[1], 32, &rot));
    CHECK(capture->packets[2].id == 0 && capture->packets[2].bytes[0] == 9U);
    CHECK(t10_count_id(capture, 0) == 2U);

    /* a body with a trailing byte is rejected before it changes anything */
    t10_position_packet(&body, 10, 3.0, 3.0, 3.0, 0.0, 0.0, 0.0, 0.0F, 0.0F, 0U);
    t10_put_u8(&body, 0U);
    CHECK(!t10_apply(player, 73, &body, &error));
    CHECK(error.code == MC_ERROR_TRAILING_BYTES);
    body.size -= 2U;
    CHECK(!t10_apply(player, 73, &body, &error));
    CHECK(error.code == MC_ERROR_INVALID_PACKET_BODY);
    CHECK(t10_tick(player, capture));
    CHECK(t10_count_id(capture, 0) == 0U);

    /* the queue between two ticks holds 16 answers */
    for (int32_t i = 0; i < 16; i++) {
        t10_position_packet(&body, 100 + i, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0,
            0.0F, 0.0F, 0x1FU);
        CHECK(t10_apply(player, 73, &body, &error));
    }
    t10_position_packet(&body, 116, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0F, 0.0F,
        0x1FU);
    CHECK(!t10_apply(player, 73, &body, &error));
    CHECK(error.code == MC_ERROR_BUFFER_LIMIT);
    CHECK(t10_tick(player, capture));
    CHECK(t10_count_id(capture, 0) == 16U);
    for (size_t i = 0; i < 16U; i++) {
        CHECK(capture->packets[i].id == 0
            && capture->packets[i].bytes[0] == (unsigned char)(100U + i));
    }

    /* a tick without a sink drops what was queued */
    CHECK(t10_apply(player, 73, &body, &error));
    McPlayerInput input;
    memset(&input, 0, sizeof(input));
    mc_error_clear(&error);
    CHECK(mc_local_player_tick(player, &input, NULL, NULL, &error));
    CHECK(t10_tick(player, capture));
    CHECK(t10_count_id(capture, 0) == 0U);
    CHECK(!mc_local_player_tick(NULL, &input, NULL, NULL, &error));

    free(capture);
    t10_player_free(player);
    t10_world_free(world);
    puts("ok teleport");
}

/* PositionMoveRotation.calculateAbsolute with relative flags (oracle) */
static void t10_test_calculate_absolute(bool math_live)
{
    Mc777Vec3 position, delta;
    float y_rot = 0.0F, x_rot = 0.0F;
    const Mc777Vec3 source = mc777_lp_vec3(10.5, 64.0, -3.25);
    const Mc777Vec3 source_delta = mc777_lp_vec3(0.1, -0.0784000015258789, 0.2);
    const Mc777Vec3 change = mc777_lp_vec3(1.0, 2.0, -0.5);
    const Mc777Vec3 change_delta = mc777_lp_vec3(0.0, 0.5, 0.25);
    mc777_lp_calculate_absolute(source, source_delta, 45.0F, 10.0F, change,
        change_delta, 90.0F, -100.0F,
        MC777_RELATIVE_X | MC777_RELATIVE_Z | MC777_RELATIVE_Y_ROT
            | MC777_RELATIVE_X_ROT | MC777_RELATIVE_DELTA_Y,
        &position, &delta, &y_rot, &x_rot);
    CHECK(t10_dbits(position.x) == 0x4027000000000000ULL);
    CHECK(t10_dbits(position.y) == 0x4000000000000000ULL);
    CHECK(t10_dbits(position.z) == 0xc00e000000000000ULL);
    CHECK(t10_dbits(delta.x) == 0x0000000000000000ULL);
    CHECK(t10_dbits(delta.y) == 0x3fdafb7e8f5c28f6ULL);
    CHECK(t10_dbits(delta.z) == 0x3fd0000000000000ULL);
    CHECK(t10_fbits(y_rot) == 0x43070000U);
    if (!math_live) {
        t10_skip("calculateAbsolute x rotation clamp and ROTATE_DELTA");
        puts("ok calculate_absolute (partial)");
        return;
    }
    CHECK(t10_fbits(x_rot) == 0xc2b40000U);
    mc777_lp_calculate_absolute(source, source_delta, 45.0F, 10.0F, change,
        change_delta, 90.0F, -100.0F,
        MC777_RELATIVE_X | MC777_RELATIVE_Y | MC777_RELATIVE_Z
            | MC777_RELATIVE_ROTATE_DELTA | MC777_RELATIVE_DELTA_X
            | MC777_RELATIVE_DELTA_Y | MC777_RELATIVE_DELTA_Z,
        &position, &delta, &y_rot, &x_rot);
    CHECK(t10_dbits(position.x) == 0x4027000000000000ULL);
    CHECK(t10_dbits(position.y) == 0x4050800000000000ULL);
    CHECK(t10_dbits(position.z) == 0xc00e000000000000ULL);
    CHECK(t10_dbits(delta.x) == 0x3fa4d1687fbd047aULL);
    CHECK(t10_dbits(delta.y) == 0x3fe6bd053093d1aeULL);
    CHECK(t10_dbits(delta.z) == 0x3fd672b695d8adcaULL);
    CHECK(t10_fbits(y_rot) == 0x42b40000U && t10_fbits(x_rot) == 0xc2b40000U);
    puts("ok calculate_absolute");
}

static void t10_check_lp(const char *hex, uint64_t x, uint64_t y, uint64_t z)
{
    T10Bytes bytes = {{0}, 0U};
    t10_put_hex(&bytes, hex);
    McReader reader;
    mc_reader_init(&reader, bytes.bytes, bytes.size);
    Mc777Vec3 value;
    CHECK(mc777_lp_read_lp_vec3(&reader, &value));
    CHECK(mc_reader_remaining(&reader) == 0U);
    CHECK(t10_dbits(value.x) == x && t10_dbits(value.y) == y
        && t10_dbits(value.z) == z);
}

/* LpVec3.read (oracle) and velocity packets with NaN or huge values */
static void t10_test_velocity(bool move_live, bool world_live)
{
    t10_check_lp("00", 0U, 0U, 0U);
    t10_check_lp("f97f8ffe8002", 0x3fd0004001000400ULL, 0xbfdfff7ffdfff800ULL,
        0x3fc0004001000400ULL);
    t10_check_lp("f3ff4000ffff", 0x4008000000000000ULL, 0U, 0xbff7ff9ffe7ffa00ULL);
    t10_check_lp("ff297ffe0003ffffffff0f", 0x4202a04a81255c95ULL,
        0xc20ffffffff80000ULL, 0U);
    t10_check_lp("f9ff7ffffff9", 0U, 0x3ff0000000000000ULL, 0U);
    t10_check_lp("ffffffffffffffffffff0f", 0x420ffffffff80000ULL,
        0x420ffffffff80000ULL, 0x420ffffffff80000ULL);
    {
        T10Bytes bytes = {{0}, 0U};
        t10_put_hex(&bytes, "f97f8ffe80");
        McReader reader;
        mc_reader_init(&reader, bytes.bytes, bytes.size);
        Mc777Vec3 value;
        CHECK(!mc777_lp_read_lp_vec3(&reader, &value));
    }

    McWorld *world = t10_world(true);
    McLocalPlayer *player = t10_player(world);
    player->entity.id = 42;
    McError error;
    T10Bytes body = {{0}, 0U};
    t10_put_varint(&body, 42);
    t10_put_hex(&body, "ffffffffffffffffffff0f");
    CHECK(t10_apply(player, 103, &body, &error));
    if (move_live) {
        CHECK(t10_dbits(player->entity.delta_movement.x) == 0x420ffffffff80000ULL);
    } else {
        t10_skip("set_entity_motion stored value");
    }
    body.size = 0U;
    t10_put_varint(&body, 42);
    t10_put_hex(&body, "ffffffffffffffffffff0f00");
    CHECK(!t10_apply(player, 103, &body, &error));
    CHECK(error.code == MC_ERROR_TRAILING_BYTES);

    /* NaN delta in a teleport: Entity.setDeltaMovement keeps a finite value */
    const Mc777Vec3 before = player->entity.delta_movement;
    t10_position_packet(&body, 5, 0.0, 0.0, 0.0, (double)NAN, 0.0, 0.0, 0.0F, 0.0F,
        0x07U | 0x18U);
    CHECK(t10_apply(player, 73, &body, &error));
    CHECK(isfinite(player->entity.delta_movement.x));
    /* NaN knockback: Entity.push ignores it */
    body.size = 0U;
    t10_put_double(&body, 0.0);
    t10_put_double(&body, 64.0);
    t10_put_double(&body, 0.0);
    t10_put_float(&body, 4.0F);
    t10_put_be(&body, 0U, 4U);
    t10_put_u8(&body, 1U);
    t10_put_double(&body, (double)NAN);
    t10_put_double(&body, 0.5);
    t10_put_double(&body, 0.0);
    t10_put_hex(&body, "0102030405");               /* particles, sound, ... */
    const Mc777Vec3 before_push = player->entity.delta_movement;
    CHECK(t10_apply(player, 36, &body, &error));
    CHECK(t10_dbits(player->entity.delta_movement.x) == t10_dbits(before_push.x)
        && t10_dbits(player->entity.delta_movement.y) == t10_dbits(before_push.y));
    /* huge finite knockback is applied as is */
    body.size = 0U;
    t10_put_double(&body, 0.0);
    t10_put_double(&body, 64.0);
    t10_put_double(&body, 0.0);
    t10_put_float(&body, 4.0F);
    t10_put_be(&body, 0U, 4U);
    t10_put_u8(&body, 1U);
    t10_put_double(&body, 1.0E300);
    t10_put_double(&body, 0.0);
    t10_put_double(&body, 0.0);
    CHECK(t10_apply(player, 36, &body, &error));
    if (move_live) {
        CHECK(player->entity.delta_movement.x == before.x + 1.0E300);
    }
    body.size = 10U;
    CHECK(!t10_apply(player, 36, &body, &error));
    CHECK(error.code == MC_ERROR_INVALID_PACKET_BODY);

    /* another entity's motion goes to the world */
    body.size = 0U;
    t10_put_varint(&body, 43);
    t10_put_hex(&body, "00");
    if (world_live) {
        CHECK(t10_apply(player, 103, &body, &error));
    } else {
        t10_skip("forwarding to the world");
    }
    t10_player_free(player);
    t10_world_free(world);
    puts("ok velocity packets");
}

/* login, LevelLoadTracker and player_loaded with the player in an unloaded chunk */
static void t10_test_unloaded_chunk(bool travel_live, bool world_live)
{
    McWorld *world = t10_world(false);
    McLocalPlayer *player = t10_player(world);
    CHECK(mc_local_player_set_option(player, "autoJump", 1));
    T10Capture *capture = calloc(1U, sizeof(*capture));
    CHECK(capture != NULL);
    McError error;
    T10Bytes body = {{0}, 0U};
    t10_login_packet(&body, 1234, 0, "minecraft:overworld", 0);
    CHECK(t10_apply(player, 50, &body, &error));
    CHECK(player->entity.id == 1234 && !player->local.has_client_loaded);
    CHECK(mc777_lp_load_stage(player) == MC777_LOAD_WAITING_FOR_SERVER);
    CHECK(player->local.options.auto_jump);
    /* WaitingForServer never times out: only client_tick_end */
    for (int i = 0; i < 700; i++) {
        CHECK(t10_tick(player, capture));
        CHECK(capture->count == 1U && capture->packets[0].id == 13);
    }
    /* a new login restarts the tracker */
    CHECK(t10_apply(player, 50, &body, &error));
    for (int i = 0; i < 5; i++) {
        CHECK(t10_tick(player, capture));
        CHECK(capture->count == 1U && capture->packets[0].id == 13);
    }
    body.size = 0U;
    t10_put_u8(&body, 13U);
    t10_put_float(&body, 0.0F);
    CHECK(t10_apply(player, 39, &body, &error));
    CHECK(mc777_lp_load_stage(player) == MC777_LOAD_WAITING_FOR_PLAYER_CHUNK);
    int loaded_tick = 0;
    for (int tick = 6; tick <= 700; tick++) {
        CHECK(t10_tick(player, capture));
        CHECK(capture->count >= 1U);
        CHECK(capture->packets[capture->count - 1U].id == 13);
        for (size_t i = 0; i < capture->count; i++) {
            const int32_t id = capture->packets[i].id;
            if (id == 44) {
                CHECK(loaded_tick == 0 && capture->packets[i].size == 0U);
                loaded_tick = tick;
            }
            if ((id >= 30 && id <= 33) || id == 43) CHECK(loaded_tick != 0);
        }
    }
    CHECK(loaded_tick != 0 && player->local.has_client_loaded);
    CHECK(mc777_lp_load_stage(player) == MC777_LOAD_NONE);
    /* alive, not a spectator, camera inside the build height of an
     * unloaded column: only the 30 s timeout lets the player in */
    if (travel_live && world_live) {
        CHECK(loaded_tick == 601);
    } else {
        t10_skip("player_loaded timeout tick");
    }

    /* respawn: keeps the id, the options and (KEEP_ENTITY_DATA) lastSentInput */
    player->local.last_sent_input.forward = true;
    body.size = 0U;
    t10_spawn_info(&body, 0, "minecraft:overworld", 0);
    t10_put_u8(&body, 2U);
    CHECK(t10_apply(player, 84, &body, &error));
    CHECK(player->entity.id == 1234 && !player->local.has_client_loaded);
    CHECK(player->local.last_sent_input.forward && player->local.options.auto_jump);
    CHECK(mc777_lp_load_stage(player) == MC777_LOAD_WAITING_FOR_SERVER);
    body.size = 0U;
    t10_spawn_info(&body, 0, "minecraft:overworld", 0);
    t10_put_u8(&body, 0U);
    CHECK(t10_apply(player, 84, &body, &error));
    CHECK(!player->local.last_sent_input.forward);
    t10_put_u8(&body, 0U);
    CHECK(!t10_apply(player, 84, &body, &error));
    CHECK(error.code == MC_ERROR_TRAILING_BYTES);
    CHECK(t10_tick(player, capture));
    CHECK(capture->count == 1U && capture->packets[0].id == 13);

    free(capture);
    t10_player_free(player);
    t10_world_free(world);
    puts("ok unloaded chunk and level loading");
}

/* FireworkRocketEntity.tick for a rocket attached to the player */
static void t10_test_fireworks(bool world_live)
{
    Mc777TrackedEntity rockets[2];
    memset(rockets, 0, sizeof(rockets));
    rockets[0].entity_id = 99;
    rockets[0].kind = (uint8_t)MC777_ENTITY_KIND_FIREWORK_ROCKET;
    rockets[0].alive = true;
    rockets[0].attached_entity_id = 5;
    rockets[0].life = 3;
    rockets[1] = rockets[0];
    rockets[1].entity_id = 100;
    rockets[1].attached_entity_id = -1;
    for (int loaded = 0; loaded < 2; loaded++) {
        McWorld *world = t10_world(loaded != 0);
        McLocalPlayer *player = t10_player(world);
        player->entity.id = 5;
        Mc777TrackedEntity *saved = world->entities;
        const size_t saved_count = world->entity_count;
        world->entities = rockets;
        world->entity_count = 2U;
        rockets[0].life = 3;
        rockets[1].life = 3;
        mc777_lp_tick_attached_fireworks(player);
        world->entities = saved;
        world->entity_count = saved_count;
        CHECK(rockets[1].life == 3);
        if (loaded == 0) {
            CHECK(rockets[0].life == 3);
        } else if (world_live) {
            CHECK(rockets[0].life == 4);
        } else {
            t10_skip("attached rocket in a loaded chunk");
        }
        t10_player_free(player);
        t10_world_free(world);
    }
    puts("ok fireworks");
}

/* runs one client tick with the given use key state */
static bool t10_tick_use(McLocalPlayer *player, T10Capture *capture, bool use)
{
    McPlayerInput input;
    memset(&input, 0, sizeof(input));
    input.yaw = player->entity.y_rot;
    input.pitch = player->entity.x_rot;
    input.use = use;
    capture->count = 0U;
    McError error;
    mc_error_clear(&error);
    return mc_local_player_tick(player, &input, t10_capture, capture, &error);
}

static bool t10_apply_hex(McLocalPlayer *player, int32_t id, const char *hex)
{
    T10Bytes body = {{0}, 0U};
    t10_put_hex(&body, hex);
    McError error;
    return t10_apply(player, id, &body, &error);
}

/* Inventory packets, MultiPlayerGameMode.useItem/releaseUsingItem and the
 * use key (payloads encoded with the 26.3 codecs) */
static void t10_test_inventory_and_use(void)
{
    McWorld *world = t10_world(true);
    McLocalPlayer *player = t10_player(world);
    T10Capture capture;
    memset(&capture, 0, sizeof(capture));
    t10_place(player, 0.5, 64.0, 0.5, 0.0F, 0.0F, true, false);
    player->entity.no_gravity = true;
    player->entity.id = 7;

    /* set_player_inventory(40, shield): the offhand */
    CHECK(t10_apply_hex(player, 110, "2801a60b0000"));
    const Mc777ItemStack *offhand = &player->living.equipment[MC777_SLOT_OFFHAND];
    CHECK(offhand->item_id == 1446 && offhand->count == 1 && offhand->blocks_attacks
        && offhand->max_damage == 336 && offhand->equippable_slot == MC777_SLOT_OFFHAND);

    /* container_set_slot(0, 0, 36, trident with riptide 3): hotbar 0 */
    CHECK(t10_apply_hex(player, 20, "0000002401cb0b01000d012003"));
    CHECK(player->player.inventory[0].item_id == 1483
        && player->player.inventory[0].spin_attack_strength == 3.0F
        && player->living.equipment[MC777_SLOT_MAINHAND].item_id == 1483);
    /* another container is decoded and ignored; a bad item fails the packet */
    CHECK(t10_apply_hex(player, 20, "0300002401a60b0000"));
    CHECK(player->player.inventory[0].item_id == 1483);
    CHECK(!t10_apply_hex(player, 20, "00000024019f8d060000"));
    CHECK(!t10_apply_hex(player, 20, "0000002401a60b000000"));
    CHECK(player->player.inventory[0].item_id == 1483);
    /* container_set_slot(0, 0, 6, elytra with damage 431): chest */
    CHECK(t10_apply_hex(player, 20, "0000000601ce07010003af03"));
    CHECK(player->living.equipment[MC777_SLOT_CHEST].glider
        && player->living.equipment[MC777_SLOT_CHEST].damage == 431);

    /* set_held_slot: 9 is not a hotbar slot, 3 is (an empty hand) */
    CHECK(t10_apply_hex(player, 107, "09"));
    CHECK(player->player.selected_slot == 0);
    CHECK(t10_apply_hex(player, 107, "03"));
    CHECK(player->player.selected_slot == 3
        && player->living.equipment[MC777_SLOT_MAINHAND].item_id == 0);

    /* a press: ensureHasSentCarriedItem, then the empty main hand passes and
     * the shield in the offhand starts (use_item OFF_HAND, sequence 1) */
    CHECK(t10_tick_use(player, &capture, true));
    CHECK(capture.count >= 3U);
    CHECK(t10_packet_hex(&capture.packets[0], 54, "0003"));
    CHECK(t10_packet_hex(&capture.packets[1], 67, "01010000000000000000"));
    CHECK(capture.packets[capture.count - 1U].id == 13);
    CHECK(player->local.started_using_item && player->local.using_item_hand == 1
        && player->living.use_item.item_id == 1446
        && player->living.use_item_remaining == 71999
        && player->local.right_click_delay == 4 && world->prediction_sequence == 1);

    /* held: nothing new while the shield is in use */
    CHECK(t10_tick_use(player, &capture, true));
    CHECK(t10_count_id(&capture, 67) == 0U && t10_count_id(&capture, 54) == 0U);
    CHECK(player->living.use_item_remaining == 71998);

    /* released: RELEASE_USE_ITEM, then LivingEntity.releaseUsingItem */
    CHECK(t10_tick_use(player, &capture, false));
    CHECK(t10_packet_hex(&capture.packets[0], 41, "0600000000000000000000"));
    CHECK(!player->local.started_using_item && player->living.use_item.item_id == 0);

    /* the server's living flags start the use of its hand (getUseDuration) */
    CHECK(t10_apply_hex(player, 101, "07080003ff"));
    CHECK(player->local.started_using_item && player->local.using_item_hand == 1
        && player->living.use_item_remaining == 72000);
    CHECK(t10_apply_hex(player, 101, "07080000ff"));
    CHECK(!player->local.started_using_item && player->living.use_item.item_id == 0);

    /* a riptide trident out of water fails; the offhand shield then starts */
    CHECK(t10_apply_hex(player, 107, "00"));
    CHECK(t10_tick_use(player, &capture, false));
    CHECK(t10_packet_hex(&capture.packets[0], 54, "0000"));
    for (int i = 0; i < 3; i++) CHECK(t10_tick_use(player, &capture, false));
    CHECK(player->local.right_click_delay == 0);
    CHECK(t10_tick_use(player, &capture, true));
    CHECK(t10_packet_hex(&capture.packets[0], 67, "00020000000000000000"));
    CHECK(t10_packet_hex(&capture.packets[1], 67, "01030000000000000000"));
    CHECK(player->local.started_using_item && player->local.using_item_hand == 1);

    /* a registry where riptide has another id: the same enchantment is not riptide */
    player->local.riptide_enchantment_id = 5;
    CHECK(t10_apply_hex(player, 20, "0000002401cb0b01000d012003"));
    CHECK(player->player.inventory[0].spin_attack_strength == 0.0F);

    t10_player_free(player);
    t10_world_free(world);

    /* the session takes the id of minecraft:riptide from the registry data */
    char error[256] = {0};
    McSession *session = mc_session_create(error, sizeof(error));
    CHECK(session != NULL);
    T10Bytes registry = {{0}, 0U};
    t10_put_string(&registry, "minecraft:enchantment");
    t10_put_varint(&registry, 3);
    t10_put_string(&registry, "minecraft:aqua_affinity");
    t10_put_u8(&registry, 0U);
    t10_put_string(&registry, "minecraft:riptide");
    t10_put_u8(&registry, 1U);
    t10_put_hex(&registry, "0a010001610000");        /* {a: 0b} */
    t10_put_string(&registry, "minecraft:sharpness");
    t10_put_u8(&registry, 0U);
    mc777_session_on_registry_data(session, registry.bytes, registry.size);
    CHECK(mc_session_player(session)->local.riptide_enchantment_id == 1);
    registry.size = 0U;
    t10_put_string(&registry, "minecraft:enchantment");
    t10_put_varint(&registry, 1);
    t10_put_string(&registry, "minecraft:sharpness");
    t10_put_u8(&registry, 0U);
    mc777_session_on_registry_data(session, registry.bytes, registry.size);
    CHECK(mc_session_player(session)->local.riptide_enchantment_id == -1);
    mc_session_destroy(session);
    puts("ok inventory and use");
}

/* Options defaults, set_option and ToggleKeyMapping */
static void t10_test_options(void)
{
    McWorld *world = t10_world(true);
    McLocalPlayer *player = t10_player(world);
    const Mc777Options *options = &player->local.options;
    CHECK(!options->auto_jump && !options->toggle_crouch && !options->toggle_sprint
        && options->sprint_window == 7 && player->local.auto_jump_enabled);
    CHECK(mc_local_player_set_option(player, "sprintWindow", 10));
    CHECK(options->sprint_window == 10);
    CHECK(!mc_local_player_set_option(player, "sprintWindow", 11));
    CHECK(!mc_local_player_set_option(player, "sprintWindow", -1));
    CHECK(!mc_local_player_set_option(player, "toggleCrouch", 2));
    CHECK(!mc_local_player_set_option(player, "fov", 1));
    CHECK(mc_local_player_set_option(player, "toggleCrouch", 1));
    CHECK(mc_local_player_set_option(player, "toggleSprint", 0));
    CHECK(mc_local_player_set_option(player, "autoJump", 1) && options->auto_jump);

    McPlayerInput input;
    memset(&input, 0, sizeof(input));
    const bool sequence[] = {true, true, false, false, true, false};
    const bool toggled[] = {true, true, true, true, false, false};
    for (size_t i = 0; i < sizeof(sequence) / sizeof(sequence[0]); i++) {
        input.shift = sequence[i];
        input.sprint = sequence[i];
        mc777_lp_update_keyboard(player, &input);
        CHECK(mc777_lp_keyboard.shift == toggled[i]);
        CHECK(mc777_lp_keyboard.sprint == sequence[i]);
    }
    /* options and toggle state survive a reset */
    McPlayerState state;
    memset(&state, 0, sizeof(state));
    mc_local_player_reset(player, &state);
    CHECK(options->auto_jump && options->toggle_crouch && options->sprint_window == 10);
    CHECK(player->local.auto_jump_enabled);

    /* KeyboardInput.calculateImpulse */
    CHECK(mc777_lp_calculate_impulse(true, false) == 1.0F);
    CHECK(mc777_lp_calculate_impulse(false, true) == -1.0F);
    CHECK(mc777_lp_calculate_impulse(true, true) == 0.0F);
    t10_player_free(player);
    t10_world_free(world);
    puts("ok options and toggles");
}

/* LocalPlayer.modifyInput / modifyInputSpeedForSquareMovement and
 * isHorizontalCollisionMinor (oracle) */
static void t10_test_input_math(bool math_live)
{
    if (!math_live) {
        t10_skip("square movement and minor collision");
        return;
    }
    static const float inputs[4][2] = {{1, 1}, {1, -1}, {0, 1}, {-1, 0}};
    static const uint32_t expected[4][6] = {
        {0x3f3504f3U, 0x3f3504f3U, 0x3f3504f2U, 0x3f3504f2U, 0x3e96872cU, 0x3e96872cU},
        {0x3f3504f3U, 0xbf3504f3U, 0x3f3504f2U, 0xbf3504f2U, 0x3e96872cU, 0xbe96872cU},
        {0x00000000U, 0x3f800000U, 0x00000000U, 0x3f7ae148U, 0x00000000U, 0x3e96872cU},
        {0xbf800000U, 0x00000000U, 0xbf7ae148U, 0x00000000U, 0xbe96872cU, 0x00000000U},
    };
    for (size_t i = 0; i < 4U; i++) {
        const Mc777Vec2 normalized = mc777_vec2_normalized(
            mc777_vec2(inputs[i][0], inputs[i][1]));
        CHECK(t10_fbits(normalized.x) == expected[i][0]
            && t10_fbits(normalized.y) == expected[i][1]);
        const Mc777Vec2 scaled = mc777_vec2_scale(normalized, 0.98F);
        const Mc777Vec2 out = mc777_lp_modify_input_speed_for_square_movement(scaled);
        CHECK(t10_fbits(out.x) == expected[i][2] && t10_fbits(out.y) == expected[i][3]);
        const Mc777Vec2 sneak = mc777_lp_modify_input_speed_for_square_movement(
            mc777_vec2_scale(scaled, (float)0.3));
        CHECK(t10_fbits(sneak.x) == expected[i][4] && t10_fbits(sneak.y) == expected[i][5]);
    }
    McWorld *world = t10_world(true);
    McLocalPlayer *player = t10_player(world);
    player->entity.y_rot = 30.0F;
    player->living.xxa = 0.0F;
    player->living.zza = 0.98F;
    CHECK(mc777_local_player_is_horizontal_collision_minor(player,
        mc777_lp_vec3(-0.05, 0.0, 0.09)));
    CHECK(!mc777_local_player_is_horizontal_collision_minor(player,
        mc777_lp_vec3(0.09, 0.0, 0.05)));
    player->living.zza = 0.0F;
    CHECK(!mc777_local_player_is_horizontal_collision_minor(player,
        mc777_lp_vec3(-0.05, 0.0, 0.09)));
    t10_player_free(player);
    t10_world_free(world);
    puts("ok input math");
}

/* own set_entity_data, update_attributes and mob effects */
static void t10_test_entity_packets(void)
{
    McWorld *world = t10_world(true);
    McLocalPlayer *player = t10_player(world);
    player->entity.id = 9;
    McError error;
    T10Bytes body = {{0}, 0U};
    t10_put_varint(&body, 9);
    t10_put_hex(&body, "000008");                  /* shared flags: sprinting */
    t10_put_hex(&body, "050801");                  /* no gravity */
    t10_put_hex(&body, "07018c01");                /* ticks frozen 140 */
    t10_put_hex(&body, "0e0b01");                  /* sleeping pos */
    t10_put_be(&body, 0x0000000400000041ULL, 8U);
    t10_put_hex(&body, "0903");                    /* health 7.5 */
    t10_put_float(&body, 7.5F);
    t10_put_hex(&body, "020600");                  /* empty custom name */
    t10_put_hex(&body, "0a11");                    /* particles: not decoded */
    t10_put_hex(&body, "0103");
    CHECK(t10_apply(player, 101, &body, &error));
    CHECK(player->entity.shared_flags == 8U && player->entity.no_gravity);
    CHECK(player->entity.ticks_frozen == 140 && player->player.sleeping);
    CHECK(player->living.health == 7.5F);

    /* DATA_LIVING_ENTITY_FLAGS drives startUsingItem / stopUsingItem */
    player->living.equipment[MC777_SLOT_MAINHAND].item_id = 5;
    player->living.equipment[MC777_SLOT_MAINHAND].count = 1;
    player->living.equipment[MC777_SLOT_MAINHAND].use_speed_multiplier = 0.2F;
    body.size = 0U;
    t10_put_varint(&body, 9);
    t10_put_hex(&body, "080001ff");
    CHECK(t10_apply(player, 101, &body, &error));
    CHECK(player->local.started_using_item && player->living.use_item.item_id == 5);
    CHECK(mc777_lp_is_slow_due_to_using_item(player));
    CHECK(mc777_lp_item_use_speed_multiplier(player) == 0.2F);
    body.size = 0U;
    t10_put_varint(&body, 9);
    t10_put_hex(&body, "080000ff");
    CHECK(t10_apply(player, 101, &body, &error));
    CHECK(!player->local.started_using_item && player->living.use_item.item_id == 0);
    CHECK(mc777_lp_item_use_speed_multiplier(player) == 0.2F);

    /* update_attributes: decoded completely before it is applied */
    body.size = 0U;
    t10_put_varint(&body, 9);
    t10_put_varint(&body, 2);
    t10_put_varint(&body, 9999);                   /* not modelled: skipped */
    t10_put_double(&body, 1.0);
    t10_put_varint(&body, 1);
    t10_put_string(&body, "t10:boost");
    t10_put_double(&body, 0.5);
    t10_put_varint(&body, 2);
    t10_put_varint(&body, 9998);
    t10_put_double(&body, 2.0);
    t10_put_varint(&body, 0);
    CHECK(t10_apply(player, 134, &body, &error));
    t10_put_u8(&body, 0U);
    CHECK(!t10_apply(player, 134, &body, &error));
    CHECK(error.code == MC_ERROR_TRAILING_BYTES);
    body.size = 0U;
    t10_put_varint(&body, 9);
    t10_put_varint(&body, 1);
    t10_put_varint(&body, 9999);
    t10_put_double(&body, 1.0);
    t10_put_varint(&body, 1);
    t10_put_string(&body, "Bad:Id");
    t10_put_double(&body, 0.5);
    t10_put_varint(&body, 0);
    CHECK(!t10_apply(player, 134, &body, &error));
    CHECK(error.code == MC_ERROR_INVALID_PACKET_BODY);

    /* Identifier rules of modifier ids */
    static const struct {
        const char *text;
        const char *stored;
    } identifiers[] = {
        {"speed", "minecraft:speed"},
        {":speed", "minecraft:speed"},
        {"t10:a/b.c-d_e", "t10:a/b.c-d_e"},
        {"a/b:c", NULL},
        {"a:b:c", NULL},
        {"A:b", NULL},
    };
    for (size_t i = 0; i < sizeof(identifiers) / sizeof(identifiers[0]); i++) {
        body.size = 0U;
        t10_put_string(&body, identifiers[i].text);
        McReader reader;
        mc_reader_init(&reader, body.bytes, body.size);
        char stored[MC777_MODIFIER_ID_SIZE];
        bool fits = false;
        const bool valid = mc777_lp_read_identifier(&reader, stored,
            sizeof(stored), &fits);
        CHECK(valid == (identifiers[i].stored != NULL));
        if (valid) CHECK(fits && strcmp(stored, identifiers[i].stored) == 0);
    }

    /* effects for the player; another entity's effect goes to the world */
    body.size = 0U;
    t10_put_varint(&body, 9);
    t10_put_varint(&body, 7777);
    t10_put_varint(&body, 1);
    t10_put_varint(&body, 200);
    t10_put_u8(&body, 6U);
    CHECK(t10_apply(player, 135, &body, &error));
    body.size = 0U;
    t10_put_varint(&body, 9);
    t10_put_varint(&body, 7777);
    CHECK(t10_apply(player, 79, &body, &error));
    t10_put_u8(&body, 0U);
    CHECK(!t10_apply(player, 79, &body, &error));
    t10_player_free(player);
    t10_world_free(world);
    puts("ok entity packets");
}

/* ---- McSession against a local mock server ---- */

typedef struct {
    bool login_start, login_acknowledged, configured;
    int32_t ids[32];
    size_t count;
    unsigned char confirm[64];
    size_t confirm_size;
    unsigned char rot[16];
    size_t rot_size;
    int tick_ends;
} T10ServerLog;

static void t10_server_observe(void *userdata, McState state, int32_t packet_id,
    const unsigned char *payload, size_t size)
{
    T10ServerLog *log = userdata;
    if (state == MC_STATE_LOGIN && packet_id == 0) {
        log->login_start = true;
    } else if (state == MC_STATE_LOGIN && packet_id == 3) {
        log->login_acknowledged = true;
    } else if (state == MC_STATE_CONFIGURATION && packet_id == 3) {
        log->configured = true;
    } else if (state == MC_STATE_PLAY) {
        if (log->count < 32U) log->ids[log->count++] = packet_id;
        if (packet_id == 0 && log->confirm_size == 0U
            && size <= sizeof(log->confirm)) {
            memcpy(log->confirm, payload, size);
            log->confirm_size = size;
        }
        if (packet_id == 32 && log->rot_size == 0U && size <= sizeof(log->rot)) {
            memcpy(log->rot, payload, size);
            log->rot_size = size;
        }
        if (packet_id == 13) log->tick_ends++;
    }
}

static bool t10_server_wait(McClient *peer, const bool *flag)
{
    char error[256];
    for (int attempt = 0; attempt < 20 && !*flag; attempt++) {
        if (mc_client_poll(peer, 500U, error, sizeof(error)) < 0) return false;
    }
    return *flag;
}

static bool t10_server_send(McClient *peer, int32_t id, const T10Bytes *body)
{
    char error[256];
    return mc_client_send(peer, id, body->bytes, body->size, error,
        sizeof(error)) == 0;
}

static int t10_run_server(McServer *server, int fd)
{
    T10ServerLog log;
    memset(&log, 0, sizeof(log));
    McCallbacks callbacks;
    memset(&callbacks, 0, sizeof(callbacks));
    callbacks.on_packet = t10_server_observe;
    McClient *peer = NULL;
    McHandshake handshake;
    memset(&handshake, 0, sizeof(handshake));
    char error[256] = {0};
    if (mc_server_accept(server, 5000U, &callbacks, &log, &peer, &handshake,
            error, sizeof(error)) != 1
        || handshake.protocol != 777 || !t10_server_wait(peer, &log.login_start)) {
        fprintf(stderr, "mock server login failed: %s\n", error);
        if (peer != NULL) mc_client_destroy(peer);
        return 1;
    }
    T10Bytes body = {{0}, 0U};
    for (int i = 0; i < 16; i++) t10_put_u8(&body, (unsigned)(0x10 + i));
    t10_put_string(&body, "T10Bot");
    t10_put_varint(&body, 0);
    bool ok = mc_client_send_named(peer, "success", body.bytes, body.size,
                  error, sizeof(error)) == 0
        && t10_server_wait(peer, &log.login_acknowledged)
        && mc_client_set_state(peer, MC_STATE_CONFIGURATION, error,
               sizeof(error)) == 0;
    /* registry_data: dimension types, the second one with data */
    body.size = 0U;
    t10_put_string(&body, "minecraft:dimension_type");
    t10_put_varint(&body, 2);
    t10_put_string(&body, "minecraft:overworld");
    t10_put_u8(&body, 0U);
    t10_put_string(&body, "t10:test_dim");
    t10_put_u8(&body, 1U);
    t10_put_u8(&body, 10U);                         /* anonymous compound */
    t10_put_u8(&body, 1U);
    t10_put_nbt_name(&body, "has_skylight");
    t10_put_u8(&body, 1U);
    t10_put_u8(&body, 3U);
    t10_put_nbt_name(&body, "min_y");
    t10_put_be(&body, (uint32_t)-32, 4U);
    t10_put_u8(&body, 3U);
    t10_put_nbt_name(&body, "height");
    t10_put_be(&body, 128U, 4U);
    t10_put_u8(&body, 10U);
    t10_put_nbt_name(&body, "attributes");
    t10_put_u8(&body, 5U);
    t10_put_nbt_name(&body, "minecraft:visual/fog_start");
    t10_put_float(&body, 1.0F);
    t10_put_u8(&body, 1U);
    t10_put_nbt_name(&body, "minecraft:gameplay/fast_lava");
    t10_put_u8(&body, 1U);
    t10_put_u8(&body, 0U);
    t10_put_u8(&body, 0U);
    ok = ok && t10_server_send(peer, 7, &body)
        && mc_client_send_named(peer, "finish_configuration", NULL, 0U, error,
               sizeof(error)) == 0
        && t10_server_wait(peer, &log.configured)
        && mc_client_set_state(peer, MC_STATE_PLAY, error, sizeof(error)) == 0;
    t10_login_packet(&body, 1234, 1, "t10:test_dim", 1);
    ok = ok && t10_server_send(peer, 50, &body);
    t10_position_packet(&body, 7, 0.5, 10.0, -4.0, 0.0, 0.0, 0.0, 90.0F, 10.0F, 0U);
    ok = ok && t10_server_send(peer, 73, &body);
    body.size = 0U;
    t10_put_float(&body, 30.0F);
    t10_put_u8(&body, 0U);
    t10_put_float(&body, 5.0F);
    t10_put_u8(&body, 0U);
    ok = ok && t10_server_send(peer, 74, &body);
    body.size = 0U;
    t10_put_u8(&body, 13U);
    t10_put_float(&body, 0.0F);
    ok = ok && t10_server_send(peer, 39, &body);
    for (int attempt = 0; ok && attempt < 100 && log.tick_ends < 3; attempt++) {
        if (mc_client_poll(peer, 100U, error, sizeof(error)) < 0) ok = false;
    }
    if (!ok) fprintf(stderr, "mock server failed: %s\n", error);
    const ssize_t written = write(fd, &log, sizeof(log));
    mc_client_destroy(peer);
    return ok && written == (ssize_t)sizeof(log) ? 0 : 1;
}

typedef struct {                     /* mc_session_set_callbacks observer */
    McSession *session;
    int32_t play_ids[16];
    size_t play_count;
    int states;
    bool reached_play;
    bool position_applied;           /* player state already moved at 73 */
} T10SessionObserver;

static void t10_session_observe_packet(void *userdata, McState state,
    int32_t packet_id, const unsigned char *payload, size_t size)
{
    T10SessionObserver *observer = userdata;
    (void)payload;
    (void)size;
    if (state != MC_STATE_PLAY) return;
    if (observer->play_count < 16U) {
        observer->play_ids[observer->play_count++] = packet_id;
    }
    if (packet_id == 73) {
        McPlayerState current;
        mc_local_player_state(mc_session_player(observer->session), &current);
        observer->position_applied = current.x == 0.5 && current.y == 10.0
            && current.z == -4.0;
    }
}

static void t10_session_observe_state(void *userdata, McState previous,
    McState current)
{
    T10SessionObserver *observer = userdata;
    (void)previous;
    observer->states++;
    if (current == MC_STATE_PLAY) observer->reached_play = true;
}

static void t10_test_session(bool move_live)
{
    char error[256] = {0};
    McServer *server = mc_server_create("127.0.0.1", 0U, 1, error, sizeof(error));
    CHECK(server != NULL);
    const uint16_t port = mc_server_port(server);
    int fds[2];
    CHECK(pipe(fds) == 0);
    const pid_t child = fork();
    CHECK(child >= 0);
    if (child == 0) {
        (void)close(fds[0]);
        const int result = t10_run_server(server, fds[1]);
        (void)close(fds[1]);
        mc_server_destroy(server);
        _exit(result);
    }
    (void)close(fds[1]);

    McSession *session = mc_session_create(error, sizeof(error));
    CHECK(session != NULL);
    CHECK(mc_session_client(session) != NULL && mc_session_world(session) != NULL);
    McLocalPlayer *player = mc_session_player(session);
    CHECK(player != NULL);
    T10SessionObserver observer;
    memset(&observer, 0, sizeof(observer));
    observer.session = session;
    McCallbacks observe;
    memset(&observe, 0, sizeof(observe));
    observe.on_packet = t10_session_observe_packet;
    observe.on_state = t10_session_observe_state;
    mc_session_set_callbacks(session, &observe, &observer);
    McPlayerInput input;
    memset(&input, 0, sizeof(input));
    CHECK(mc_session_tick(session, &input, error, sizeof(error)) == -1);
    CHECK(mc_session_connect(session, "127.0.0.1", port, "T10Bot", error,
        sizeof(error)) == 0);
    /* no level yet: Minecraft.tick sends nothing */
    CHECK(mc_session_tick(session, &input, error, sizeof(error)) == 0);
    CHECK(mc_session_poll(session, 5000U, error, sizeof(error)) == 1); /* login */
    const McWorld *world = mc_session_world(session);
    CHECK(player->entity.id == 1234);
    CHECK(world->min_y == -32 && world->height == 128 && world->fast_lava);
    CHECK(!world->columns_loaded_by_default);
    CHECK(mc_session_poll(session, 5000U, error, sizeof(error)) == 1); /* position */
    T10Bytes confirm = {{0}, 0U};
    t10_put_varint(&confirm, 7);
    t10_put_double(&confirm, player->entity.position.x);
    t10_put_double(&confirm, player->entity.position.y);
    t10_put_double(&confirm, player->entity.position.z);
    t10_put_float(&confirm, player->entity.y_rot);
    t10_put_float(&confirm, player->entity.x_rot);
    if (move_live) {
        CHECK(player->entity.position.x == 0.5 && player->entity.position.y == 10.0
            && player->entity.y_rot == 90.0F);
    }
    CHECK(mc_session_poll(session, 5000U, error, sizeof(error)) == 1); /* rotation */
    T10Bytes rot = {{0}, 0U};
    t10_put_float(&rot, player->entity.y_rot);
    t10_put_float(&rot, player->entity.x_rot);
    t10_put_u8(&rot, 0U);
    CHECK(mc_session_poll(session, 5000U, error, sizeof(error)) == 1); /* game_event */
    /* the application callbacks saw the PLAY packets in order, after the
     * session applied them, and the state changes up to PLAY */
    CHECK(observer.reached_play && observer.states >= 3);
    CHECK(observer.play_count == 4U && observer.play_ids[0] == 50
        && observer.play_ids[1] == 73 && observer.play_ids[2] == 74
        && observer.play_ids[3] == 39);
    if (move_live) CHECK(observer.position_applied);
    for (int i = 0; i < 3; i++) {
        input.yaw = player->entity.y_rot;
        input.pitch = player->entity.x_rot;
        CHECK(mc_session_tick(session, &input, error, sizeof(error)) == 0);
    }
    T10ServerLog log;
    memset(&log, 0, sizeof(log));
    size_t received = 0U;
    while (received < sizeof(log)) {
        const ssize_t got = read(fds[0], (unsigned char *)&log + received,
            sizeof(log) - received);
        CHECK(got > 0);
        received += (size_t)got;
    }
    (void)close(fds[0]);
    int status = 0;
    CHECK(waitpid(child, &status, 0) == child);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    mc_session_destroy(session);
    mc_server_destroy(server);

    /* exactly one accept_teleportation, sent right after the packet, before
     * the rotation reply and the ticks; every tick ends with client_tick_end */
    CHECK(log.count >= 5U && log.ids[0] == 0 && log.ids[1] == 32);
    size_t confirms = 0U;
    bool loaded = false;
    for (size_t i = 0; i < log.count; i++) {
        if (log.ids[i] == 0) confirms++;
        if (log.ids[i] == 44) loaded = true;
        /* after the rotation reply, movement and input wait for player_loaded */
        if (i >= 2U && ((log.ids[i] >= 30 && log.ids[i] <= 33) || log.ids[i] == 43)) {
            CHECK(loaded);
        }
    }
    CHECK(confirms == 1U && log.tick_ends == 3 && log.ids[log.count - 1U] == 13);
    CHECK(log.confirm_size == confirm.size
        && memcmp(log.confirm, confirm.bytes, confirm.size) == 0);
    CHECK(log.rot_size == rot.size && memcmp(log.rot, rot.bytes, rot.size) == 0);
    puts("ok session");
}

int main(void)
{
    const bool math_live = t10_math_live();
    const bool move_live = t10_move_live();
    const bool world_live = t10_world_live();
    McWorld *probe_world = t10_world(true);
    McLocalPlayer *probe = t10_player(probe_world);
    const bool travel_live = mc777_living_is_alive(probe)
        && !mc777_player_is_spectator(probe);
    t10_player_free(probe);
    t10_world_free(probe_world);
    printf("slots: math %s, move %s, world %s, travel %s\n",
        math_live ? "live" : "stub", move_live ? "live" : "stub",
        world_live ? "live" : "stub", travel_live ? "live" : "stub");

    t10_test_send_position();
    t10_test_send_changes();
    t10_test_teleport(math_live, move_live);
    t10_test_calculate_absolute(math_live);
    t10_test_velocity(move_live, world_live);
    t10_test_unloaded_chunk(travel_live, world_live);
    t10_test_fireworks(world_live);
    t10_test_inventory_and_use();
    t10_test_options();
    t10_test_input_math(math_live);
    t10_test_entity_packets();
    t10_test_session(move_live);
    printf("PASS medium local player (%d checks skipped until their slots land)\n",
        t10_skipped);
    return 0;
}
