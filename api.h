#ifndef MC_PROTOCOL_API_H
#define MC_PROTOCOL_API_H

#include <float.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MC_PROTOCOL_API_VERSION 8
#define MC_DEFAULT_PORT 25565U
#define MC_UUID_STRING_SIZE 37U
#define MC_HANDSHAKE_HOST_SIZE 256U
#define MC_DEFAULT_MAX_STRING_BYTES (1024U * 1024U)
#define MC_DEFAULT_MAX_FRAME_SIZE (16U * 1024U * 1024U)
#define MC_DEFAULT_MAX_DECOMPRESSED_SIZE (16U * 1024U * 1024U)
#define MC_DEFAULT_MAX_STREAM_BUFFERED_SIZE (64U * 1024U * 1024U)
#define MC_DEFAULT_MAX_STREAM_OUTPUT_SIZE (32U * 1024U * 1024U)
#define MC_MAX_PACKET_ARRAY_COUNT (1024U * 1024U)
#define MC_MAX_NBT_DEPTH 64U /* strict reader and component codecs */
#define MC_VANILLA_MAX_NBT_DEPTH 512U /* open NBT lists and compounds */
#define MC_MAX_NBT_COLLECTION_COUNT (1024U * 1024U)
#define MC_MAX_ITEM_COMPONENT_COUNT 256U
#define MC_MAX_CONTAINER_SLOTS 4096U
#define MC_MAX_ENTITY_METADATA_ENTRIES 256U
#define MC_MAX_PROFILE_PROPERTY_COUNT 1024U
#define MC_MAX_ATTRIBUTE_COUNT 1024U
#define MC_MAX_ATTRIBUTE_MODIFIER_COUNT 1024U
#define MC_MAX_CLOCK_UPDATE_COUNT 1024U
#define MC_MAX_CHUNK_SECTIONS 1024U
#define MC_MAX_CHUNK_BLOCK_ENTITIES 65536U
#define MC_MAX_CHUNK_LIGHT_ARRAYS 1024U
/* Largest 1.7/1.8 (protocols 4, 5 and 47) column payload: 16 sections of
 * 12288 bytes (block data, light and, for 1.7, add arrays) plus 256 biomes. */
#define MC_MAX_LEGACY_CHUNK_DATA_SIZE 196864U
/* Generous bound on map_chunk_bulk columns; Vanilla sends only a handful. */
#define MC_MAX_CHUNK_BULK_COLUMNS 1024U
#define MC_ERROR_OFFSET_UNKNOWN SIZE_MAX

/* mcprotocol.c deliberately exposes the protocol rather than a game bot. The
 * client takes care of connection state, framing and mandatory protocol
 * replies; application packets remain visible to the caller through the raw
 * callback and can be built without allocations with McPacket.
 *
 * A client is driven by the thread calling mc_client_connect(),
 * mc_client_poll() or mc_client_run(). Callbacks run synchronously on that same
 * thread. mc_client_disconnect() is the sole operation intended to interrupt a
 * running client from another thread. */

/* ===================================================== * LOW LEVEL
 *
 * Everything from here to the MEDIUM LEVEL banner is the LOW level: wire
 * framing, codecs, typed packets, replay and the client lifecycle for every
 * supported release. LOW never simulates the game; MEDIUM below builds on it.
 * ============================================================ */

/* ===================================================== * PUBLIC TYPES
 * ============================================================ */

typedef struct McClient McClient;
typedef struct McServer McServer;
typedef struct McStreamDecoder McStreamDecoder;

typedef enum {
    MC_STATE_UNKNOWN = -1,
    MC_STATE_DISCONNECTED = 0,
    MC_STATE_LOGIN,
    MC_STATE_CONFIGURATION,
    MC_STATE_PLAY,
    MC_STATE_STATUS
} McState;

typedef enum {
    MC_BACKEND_NONE = 0,
    MC_BACKEND_IO_URING,
    MC_BACKEND_KQUEUE,
    MC_BACKEND_EPOLL,
    MC_BACKEND_POLL
} McBackend;

typedef enum {
    MC_PACKET_DIRECTION_UNKNOWN = -1,
    MC_PACKET_SERVERBOUND = 0,
    MC_PACKET_CLIENTBOUND
} McPacketDirection;


/* ===================================================== * ERROR MODEL / DECODE POLICY
 * ============================================================ */

/* Error codes are stable machine-readable identifiers. Diagnostic strings may
 * change and must not be used as test or control-flow identifiers. */
typedef enum {
    MC_ERROR_NONE = 0,
    MC_ERROR_INVALID_ARGUMENT,
    MC_ERROR_UNSUPPORTED_PROTOCOL,
    MC_ERROR_INVALID_STATE,
    MC_ERROR_INVALID_DIRECTION,
    MC_ERROR_UNKNOWN_PACKET,
    MC_ERROR_PARTIAL_INPUT,
    MC_ERROR_VARINT_OVERFLOW,
    MC_ERROR_VARINT_NON_CANONICAL,
    MC_ERROR_FRAME_TOO_LARGE,
    MC_ERROR_BUFFER_LIMIT,
    MC_ERROR_DECOMPRESSED_TOO_LARGE,
    MC_ERROR_COMPRESSION_HEADER,
    MC_ERROR_COMPRESSION_THRESHOLD,
    MC_ERROR_ZLIB,
    MC_ERROR_TRAILING_BYTES,
    MC_ERROR_INVALID_BOOLEAN,
    MC_ERROR_STRING_TOO_LARGE,
    MC_ERROR_NBT_DEPTH,
    MC_ERROR_NBT_LENGTH,
    MC_ERROR_INVALID_LENGTH,
    MC_ERROR_INTEGER_OVERFLOW,
    MC_ERROR_INVALID_PACKET_BODY,
    MC_ERROR_OUT_OF_MEMORY,
    MC_ERROR_IO,
    MC_ERROR_TIMEOUT,
    MC_ERROR_INTERNAL,
    /* MEDIUM only: this build of api.c fuses floating-point a * b + c into
     * a multiply-add, so MEDIUM cannot compute as Java does (see
     * mc_medium_build_error). */
    MC_ERROR_FP_CONTRACTION
} McErrorCode;

typedef struct {
    McErrorCode code;
    size_t offset;
    int protocol;
    McState state;
    McPacketDirection direction;
    int32_t packet_id;
} McError;

typedef enum {
    MC_DECODE_VANILLA_COMPAT = 0,
    MC_DECODE_STRICT = 1
} McDecodeMode;

void mc_error_clear(McError *error);
const char *mc_error_name(McErrorCode code);

typedef struct {
    McState state;
    McPacketDirection direction;
    int32_t id;
    const char *name;
} McPacketInfo;

typedef struct {
    void (*on_state)(void *userdata, McState previous, McState current);
    /* Payload excludes the VarInt packet ID. It becomes invalid as soon as the
     * callback returns, so copy it when it must outlive the call. */
    void (*on_packet)(void *userdata, McState state, int32_t packet_id,
        const unsigned char *payload, size_t payload_size);
} McCallbacks;

/* Minecraft online-mode encrypts the entire framed TCP stream. A transform is
 * stateful and operates in place; return zero on success. Supplying callbacks
 * lets applications use their preferred crypto provider without making it a
 * mandatory dependency of this two-file library. */
typedef int (*McStreamTransform)(void *userdata, unsigned char *data,
    size_t size);

typedef struct {
    McStreamTransform encrypt;
    McStreamTransform decrypt;
    void *userdata;
} McStreamTransforms;

/* Online-mode login. A server in online mode answers Login Start with an
 * Encryption Request (ClientboundHelloPacket). The handler receives it and
 * fills the response the way ClientHandshakePacketListenerImpl.handleHello
 * does: a fresh 16-byte secret and the verify token, each encrypted with the
 * server's RSA key (PKCS#1 v1.5), and the AES-128/CFB8 transforms keyed by
 * that secret (the IV is the secret). When should_authenticate is set it
 * also tells the session server that this profile joins, with the signed
 * hex SHA-1 of server_id, the secret and the public key. The login then
 * sends the Encryption Response, installs the transforms and goes on. The
 * handler returns zero on success and writes the reason to error otherwise.
 * Crypto, HTTP and credentials stay in the application: auth/mc_auth.c is
 * one implementation on OpenSSL and libcurl. */
#define MC_ENCRYPTION_MAX 512U      /* an RSA key of up to 4096 bits */
typedef struct {
    const char *server_id;             /* NUL-terminated, at most 20 characters */
    const unsigned char *public_key;   /* X.509 SubjectPublicKeyInfo, DER */
    size_t public_key_size;
    const unsigned char *verify_token;
    size_t verify_token_size;
    bool should_authenticate;          /* false only when a 1.20.5+ server says so */
} McEncryptionRequest;

typedef struct {
    unsigned char encrypted_secret[MC_ENCRYPTION_MAX];
    size_t encrypted_secret_size;
    unsigned char encrypted_token[MC_ENCRYPTION_MAX];
    size_t encrypted_token_size;
    McStreamTransforms transforms;     /* both directions required */
} McEncryptionResponse;

typedef int (*McEncryptionHandler)(void *userdata,
    const McEncryptionRequest *request, McEncryptionResponse *response,
    char *error, size_t error_size);

typedef struct {
    uint64_t sent_bytes;
    uint64_t received_bytes;
} McTraffic;

typedef struct {
    int32_t packet_id;
    const void *payload;
    size_t payload_size;
} McOutboundPacket;

typedef struct {
    size_t json_size;
    uint64_t latency_ms;
} McStatus;

typedef struct {
    int protocol;
    unsigned char host[MC_HANDSHAKE_HOST_SIZE];
    size_t host_size;
    uint16_t port;
    McState next_state;
    /* The handshake intention (ClientIntention): 1 STATUS, 2 LOGIN,
     * 3 TRANSFER. */
    int32_t intention;
} McHandshake;


/* ===================================================== * PROTOCOL PROFILES / PACKET REGISTRY
 * ============================================================ */

/* The returned protocol array and all catalog names are immutable and live for
 * the lifetime of the process. McPacketInfo itself is copied into caller-owned
 * storage. Unknown protocols, states, directions, IDs and names fail without
 * modifying library state. */
typedef enum {
    MC_PROTOCOL_FEATURE_COMPRESSION = 1U << 0,
    MC_PROTOCOL_FEATURE_LOGIN_KEY = 1U << 1,
    MC_PROTOCOL_FEATURE_OPTIONAL_UUID = 1U << 2,
    MC_PROTOCOL_FEATURE_REQUIRED_UUID = 1U << 3,
    MC_PROTOCOL_FEATURE_CONFIGURATION = 1U << 4,
    MC_PROTOCOL_FEATURE_POSITION_DELTA = 1U << 5,
    MC_PROTOCOL_FEATURE_KEEP_ALIVE_I64 = 1U << 6,
    MC_PROTOCOL_FEATURE_CHAT_LAST_SEEN = 1U << 7,
    MC_PROTOCOL_FEATURE_CHAT_ACKNOWLEDGED = 1U << 8
} McProtocolFeature;

typedef enum {
    MC_AUTOMATIC_KEEP_ALIVE = 1U << 0,
    MC_AUTOMATIC_TELEPORT = 1U << 1,
    MC_AUTOMATIC_PLAYER_LOADED = 1U << 2,
    MC_AUTOMATIC_CHUNK_BATCH = 1U << 3,
    MC_AUTOMATIC_ALL = (1U << 4) - 1U
} McAutomaticReply;

const int *mc_supported_protocols(size_t *count);
bool mc_protocol_supported(int protocol);
/* Canonical names select the newest stable release sharing a protocol number,
 * for example 47 -> "1.8.9" and 776 -> "26.2". */
const char *mc_protocol_name(int protocol);
int mc_protocol_by_name(const char *release_name);
/* Feature bits describe wire-shape changes shared by several packets. For
 * example, KEEP_ALIVE_I64 selects an i64 rather than VarInt payload and the
 * UUID bits select the Login Start suffix. A supported old protocol can
 * legitimately return zero; use mc_protocol_supported() to detect unknowns. */
uint32_t mc_protocol_features(int protocol);
size_t mc_packet_count(int protocol);
bool mc_packet_at(int protocol, size_t index, McPacketInfo *packet);
const char *mc_packet_name(int protocol, McState state,
    McPacketDirection direction, int32_t id);
int32_t mc_packet_id(int protocol, McState state,
    McPacketDirection direction, const char *name);


/* ===================================================== * READER / WRITER CODEC
 * ============================================================ */

/* McPacket writes a packet body into storage supplied by the caller. Writers
 * use Minecraft network byte order and VarInt/String encodings. Failure is
 * sticky: once capacity or input validation fails, every later write fails and
 * the packet cannot accidentally be sent as a valid truncated body. */
typedef struct {
    unsigned char *data;
    size_t length;
    size_t capacity;
    bool failed;
} McPacket;

/* McBytes is a borrowed, non-NUL-terminated view into an input packet. */
typedef struct {
    const unsigned char *data;
    size_t size;
} McBytes;

/* McReader decodes one packet body without allocation. Like McPacket, failure
 * is sticky so a complete schema can be read linearly and checked once. Views
 * returned by mc_reader_bytes() and mc_reader_string() borrow input storage. */
typedef struct {
    const unsigned char *data;
    size_t size;
    size_t offset;
    bool failed;
    /* Initialized by mc_reader_init()/mc_reader_init_mode(). Direct aggregate
     * initialization is not supported because future additive policy fields
     * may be appended here. */
    McDecodeMode mode;
    McError *error;
} McReader;

typedef enum {
    MC_NBT_END = 0,
    MC_NBT_BYTE = 1,
    MC_NBT_SHORT = 2,
    MC_NBT_INT = 3,
    MC_NBT_LONG = 4,
    MC_NBT_FLOAT = 5,
    MC_NBT_DOUBLE = 6,
    MC_NBT_BYTE_ARRAY = 7,
    MC_NBT_STRING = 8,
    MC_NBT_LIST = 9,
    MC_NBT_COMPOUND = 10,
    MC_NBT_INT_ARRAY = 11,
    MC_NBT_LONG_ARRAY = 12
} McNbtType;

typedef struct {
    int32_t x;
    int32_t y;
    int32_t z;
} McPosition;

typedef struct {
    double x;
    double y;
    double z;
    float yaw;
    float pitch;
    bool on_ground;
} McPlayerPosition;

/* Decoded clientbound position/correction. `position.y` is normalized to
 * feet Y for 1.7 even though that wire family carries stance/eye Y. The
 * velocity delta fields and 9-bit relative flags are present only from
 * 1.21.2; older families leave them zero. Teleport IDs start in 1.9 and the
 * dismount flag exists only from 1.17 through 1.19.4. */
typedef struct {
    McPlayerPosition position;
    double delta_x;
    double delta_y;
    double delta_z;
    uint32_t relative_flags;
    int32_t teleport_id;
    bool has_velocity_delta;
    bool has_teleport_id;
    bool dismount_vehicle;
} McClientboundPlayerPosition;

/* Normalized clientbound Respawn body. String/NBT fields are borrowed from
 * the reader input and become invalid with that packet buffer. Legacy
 * dimensions expose legacy_dimension; 1.16--1.18 expose dimension_nbt;
 * registry-based modern layouts expose dimension_type_id. */
typedef struct {
    int32_t legacy_dimension;
    int32_t dimension_type_id;
    McBytes dimension_identifier;
    McBytes dimension_nbt;
    McBytes world_name;
    McBytes level_type;
    McBytes last_death_dimension;
    McPosition last_death_position;
    int64_t hashed_seed;
    int32_t portal_cooldown;
    int32_t sea_level;
    uint8_t difficulty;
    uint8_t game_mode;
    int8_t previous_game_mode;
    /* 1.19.3+ exposes the two KEEP_* bits directly. Older copy-data
     * booleans are normalized to either zero or both bits set. */
    uint8_t keep_data_mask;
    bool has_legacy_dimension;
    bool has_dimension_type_id;
    bool has_dimension_identifier;
    bool has_dimension_nbt;
    bool has_world_name;
    bool has_level_type;
    bool has_hashed_seed;
    bool has_difficulty;
    bool has_previous_game_mode;
    bool debug;
    bool flat;
    bool has_last_death_location;
    bool has_portal_cooldown;
    bool has_sea_level;
} McClientboundRespawn;

typedef struct {
    const char *locale;
    int8_t view_distance;
    int32_t chat_mode;
    bool chat_colors;
    uint8_t skin_parts;
    uint8_t difficulty;
    bool show_cape;
    int32_t main_hand;
    /* This is the raw wire boolean. Mojang renamed it from
     * disableTextFiltering to enableTextFiltering at the 1.18 boundary. */
    bool text_filtering;
    bool server_listing;
    int32_t particle_status;
} McClientInformation;

typedef enum {
    MC_ENTITY_ACTION_START_SNEAKING = 0,
    MC_ENTITY_ACTION_STOP_SNEAKING,
    MC_ENTITY_ACTION_LEAVE_BED,
    MC_ENTITY_ACTION_START_SPRINTING,
    MC_ENTITY_ACTION_STOP_SPRINTING,
    MC_ENTITY_ACTION_START_HORSE_JUMP,
    MC_ENTITY_ACTION_STOP_HORSE_JUMP,
    MC_ENTITY_ACTION_OPEN_VEHICLE_INVENTORY,
    MC_ENTITY_ACTION_START_ELYTRA_FLYING
} McEntityActionKind;

typedef struct {
    int32_t entity_id;
    McEntityActionKind action;
    int32_t jump_boost;
} McEntityAction;

typedef enum {
    MC_PLAYER_INPUT_FORWARD = 1U << 0,
    MC_PLAYER_INPUT_BACKWARD = 1U << 1,
    MC_PLAYER_INPUT_LEFT = 1U << 2,
    MC_PLAYER_INPUT_RIGHT = 1U << 3,
    MC_PLAYER_INPUT_JUMP = 1U << 4,
    MC_PLAYER_INPUT_SHIFT = 1U << 5,
    MC_PLAYER_INPUT_SPRINT = 1U << 6
} McPlayerInputFlag;

typedef struct {
    uint8_t flags;
    float flying_speed;
    float walking_speed;
} McPlayerAbilities;

typedef struct {
    int32_t status;
    McPosition location;
    int8_t face;
    int32_t sequence;
} McBlockDig;

typedef struct {
    McPosition location;
    int32_t direction;
    int32_t hand;
    int32_t held_item_id;
    int32_t held_item_count;
    int32_t held_item_damage;
    /* Optional complete, uncompressed named-root NBT for the client-reported
     * held stack embedded by 1.7/1.8 block_place packets. It is gzip-compressed
     * for 1.7 and written directly for 1.8. */
    McBytes held_item_nbt;
    float cursor_x;
    float cursor_y;
    float cursor_z;
    bool inside_block;
    bool world_border_hit;
    int32_t sequence;
    /* Decoders preserve the 1.7 gzip member as a borrowed wire slice instead
     * of allocating an inflated copy. Encoders continue to accept uncompressed
     * named-root NBT and therefore require this flag to be false. */
    bool held_item_nbt_compressed;
} McBlockPlace;

typedef struct {
    int32_t hand;
    int32_t held_item_id;
    int32_t held_item_count;
    int32_t held_item_damage;
    /* Used only by the legacy block_place sentinel representation. */
    McBytes held_item_nbt;
    int32_t sequence;
    float yaw;
    float pitch;
    bool held_item_nbt_compressed;
} McUseItem;

typedef struct {
    int32_t window_id;
    int32_t state_id;
    int16_t slot;
    int8_t mouse_button;
    int16_t action_number;
    int32_t mode;
} McEmptyWindowClick;

typedef struct {
    int32_t window_id;
    int32_t state_id;
    int16_t slot;
    int8_t mouse_button;
    int16_t action_number;
    int32_t mode;
    /* Client-predicted clicked stack used through 1.16.5. Modern changed-slot
     * claims remain deliberately empty and require clicked_item_count == 0. */
    int32_t clicked_item_id;
    int32_t clicked_item_count;
} McWindowClick;

typedef struct {
    unsigned char bytes[16];
} McUuid;

/* Normalized clientbound player/entity spawn. Protocols through 1.20.4 use
 * the dedicated named-player body; newer releases use the generic entity
 * spawn and expose entity_type. Borrowed views point into the packet body.
 * velocity_wire preserves either the three signed shorts or the 26.1+
 * low-precision vector exactly as received. */
typedef struct {
    int32_t entity_id;
    int32_t entity_type;
    int32_t data;
    int32_t held_item_id;
    McUuid profile_id;
    McBytes legacy_profile_id;
    McBytes player_name;
    McBytes properties;
    McBytes metadata;
    McBytes velocity_wire;
    uint32_t property_count;
    uint32_t metadata_entry_count;
    double x;
    double y;
    double z;
    double velocity_x;
    double velocity_y;
    double velocity_z;
    uint8_t yaw_raw;
    uint8_t pitch_raw;
    float yaw;
    float pitch;
    bool named_player;
    bool has_binary_profile_id;
    bool has_player_name;
    bool has_properties;
    bool has_metadata;
    bool has_entity_type;
    bool has_held_item;
    bool has_velocity;
    bool low_precision_velocity;
    /* The head yaw byte of the generic spawn (1.19 and newer): where a
     * living entity's head points, as yaw_raw. */
    uint8_t head_yaw_raw;
    float head_yaw;
    bool has_head_yaw;
} McClientboundEntitySpawn;

/* Normalized Spawn Living Entity projection used through 1.18.2. The two
 * pre-1.9 releases use fixed-point positions and no UUID; entity type widens
 * from u8 to VarInt in 1.11, and inline metadata disappears in 1.15. */
typedef struct {
    int32_t entity_id;
    int32_t entity_type;
    McUuid entity_uuid;
    McBytes metadata;
    McBytes velocity_wire;
    double x;
    double y;
    double z;
    double velocity_x;
    double velocity_y;
    double velocity_z;
    uint32_t metadata_entry_count;
    uint8_t yaw_raw;
    uint8_t pitch_raw;
    uint8_t head_yaw_raw;
    float yaw;
    float pitch;
    float head_yaw;
    bool has_entity_uuid;
    bool fixed_point_position;
    bool varint_entity_type;
    bool has_metadata;
} McClientboundLivingEntitySpawn;

/* Normalized object/generic entity spawn. Through 1.8 this is the historical
 * Spawn Object body with fixed-point coordinates and conditional velocity;
 * later releases add UUIDs, doubles, registry entity types and eventually the
 * low-precision velocity vector. velocity_wire borrows the exact encoded
 * velocity bytes from the packet body. */
typedef struct {
    int32_t entity_id;
    int32_t entity_type;
    int32_t data;
    McUuid entity_uuid;
    McBytes velocity_wire;
    double x;
    double y;
    double z;
    double velocity_x;
    double velocity_y;
    double velocity_z;
    uint8_t yaw_raw;
    uint8_t pitch_raw;
    uint8_t head_yaw_raw;
    float yaw;
    float pitch;
    float head_yaw;
    bool has_entity_uuid;
    bool has_head_yaw;
    bool has_velocity;
    bool low_precision_velocity;
} McClientboundObjectSpawn;

/* Normalized world-particle projection. Legacy 1.7 uses a borrowed particle
 * name and float coordinates; subsequent layouts expose a numeric registry
 * ID, add long-distance/always-show flags, promote coordinates to doubles and
 * eventually move the particle value after the common fields. particle_data
 * borrows the validated particle-specific suffix, excluding its ID/name. */
typedef struct {
    McBytes particle_name;
    McBytes particle_data;
    int32_t particle_id;
    double x;
    double y;
    double z;
    float offset_x;
    float offset_y;
    float offset_z;
    float speed;
    int32_t count;
    bool long_distance;
    bool always_show;
    bool named_particle;
    bool has_long_distance;
    bool has_always_show;
    bool double_precision_position;
    bool particle_after_common_fields;
    /* Protocol 777+: maximum speed per axis (speed is the X axis), the count
     * becomes a VarInt and a randomization mode (0 default) follows it. */
    float speed_y;
    float speed_z;
    int32_t randomization;
    bool has_axis_speed;
} McClientboundWorldParticles;

/* Block Event uses signed i32/i16/i32 coordinates on 1.7 and release-aware
 * packed positions thereafter. The two event bytes remain unsigned; block_id
 * is the release's BLOCK registry ID, including the pre-1.13 12-bit mask. */
typedef struct {
    McPosition position;
    int32_t block_id;
    uint8_t action;
    uint8_t parameter;
} McClientboundBlockEvent;

/* Borrowed encoded entity-ID list from entity_destroy. The decoder validates
 * every ID and count before publishing this view; use the iterator to consume
 * the release-specific fixed-i32 or VarInt representation without allocation. */
typedef struct {
    uint32_t entity_count;
    McBytes entity_ids;
    bool fixed_i32_ids;
} McClientboundRemoveEntities;

typedef struct {
    McReader reader;
    uint32_t remaining;
    bool fixed_i32_ids;
} McEntityIdIterator;

typedef struct {
    int32_t entity_id;
    uint8_t status;
} McClientboundEntityStatus;

/* Normalized Player Info fields. The wire action is a single enum through
 * 1.19.2 and a release-dependent bit set from 1.19.3 onward; these flags keep
 * callers independent of both representations. */
typedef enum {
    MC_PLAYER_INFO_ADD_PLAYER = UINT32_C(1) << 0U,
    MC_PLAYER_INFO_INITIALIZE_CHAT = UINT32_C(1) << 1U,
    MC_PLAYER_INFO_UPDATE_GAME_MODE = UINT32_C(1) << 2U,
    MC_PLAYER_INFO_UPDATE_LISTED = UINT32_C(1) << 3U,
    MC_PLAYER_INFO_UPDATE_LATENCY = UINT32_C(1) << 4U,
    MC_PLAYER_INFO_UPDATE_DISPLAY_NAME = UINT32_C(1) << 5U,
    MC_PLAYER_INFO_UPDATE_LIST_ORDER = UINT32_C(1) << 6U,
    MC_PLAYER_INFO_UPDATE_HAT = UINT32_C(1) << 7U,
    MC_PLAYER_INFO_REMOVE_PLAYER = UINT32_C(1) << 8U,
} McPlayerInfoField;

/* Borrowed, already-validated Player Info entry sequence. Protocols 4 and 5
 * carry one name-based entry; 47-760 carry one action plus UUID entries;
 * 761+ carry a field mask plus UUID entries. */
typedef struct {
    uint32_t entry_count;
    uint32_t fields;
    int32_t legacy_action;
    McBytes entries;
    bool legacy_name_layout;
    bool field_mask_layout;
    bool vanilla_compat;
} McClientboundPlayerInfo;

typedef struct {
    McReader reader;
    int protocol;
    uint32_t remaining;
    uint32_t fields;
    int32_t legacy_action;
    bool legacy_name_layout;
    bool field_mask_layout;
} McPlayerInfoIterator;

/* Views borrow strings and encoded substructures from the packet body. */
typedef struct {
    McUuid profile_id;
    McBytes player_name;
    McBytes properties;
    McBytes chat_session;
    McBytes display_name;
    uint32_t fields;
    uint32_t property_count;
    int32_t game_mode;
    int32_t latency;
    int32_t list_order;
    bool listed;
    bool show_hat;
    bool has_profile_id;
    bool has_player_name;
    bool has_chat_session;
    bool has_display_name;
    bool display_name_is_nbt;
} McPlayerInfoEntry;

/* Dedicated UUID removal packet introduced with the field-mask Player Info
 * layout. The validated UUID sequence remains allocation-free. */
typedef struct {
    uint32_t profile_count;
    McBytes profile_ids;
} McClientboundPlayerRemove;

/* Normalized system-delivered chat component. Historical releases carry the
 * component through the clientbound `chat` packet; 1.19+ uses the dedicated
 * `system_chat` packet. `content` is a borrowed encoded JSON string payload
 * through 1.20.2 and a complete anonymous network-NBT value afterward. */
typedef struct {
    McBytes content;
    McUuid sender;
    int32_t chat_type;
    uint8_t position;
    bool overlay;
    bool content_is_nbt;
    bool has_sender;
    bool has_chat_type;
    bool has_position;
    bool has_overlay;
} McClientboundSystemChat;

typedef struct {
    McReader reader;
    uint32_t remaining;
} McUuidIterator;

/* Normalized relative entity movement. Deltas are exposed both exactly as
 * signed wire integers and in block units (1/32 through 1.8, 1/4096 later). */
typedef struct {
    int32_t entity_id;
    int32_t delta_x_raw;
    int32_t delta_y_raw;
    int32_t delta_z_raw;
    double delta_x;
    double delta_y;
    double delta_z;
    uint8_t yaw_raw;
    uint8_t pitch_raw;
    float yaw;
    float pitch;
    bool on_ground;
    bool has_position;
    bool has_rotation;
    bool has_on_ground;
    /* Protocol 777+: number of stepped deltas summed into delta_* (0 = linear). */
    uint32_t step_count;
} McClientboundEntityMovement;

typedef struct {
    int32_t type_id;
    McBytes data;
} McItemComponentPatch;

/* Canonical equipment slots. Legacy wire slots are normalized into this
 * ordering: their slot 1 (boots) becomes MC_EQUIPMENT_FEET rather than being
 * confused with the off hand introduced in 1.9. */
typedef enum {
    MC_EQUIPMENT_MAIN_HAND = 0,
    MC_EQUIPMENT_OFF_HAND,
    MC_EQUIPMENT_FEET,
    MC_EQUIPMENT_LEGS,
    MC_EQUIPMENT_CHEST,
    MC_EQUIPMENT_HEAD,
    MC_EQUIPMENT_BODY,
    MC_EQUIPMENT_SADDLE,
    MC_EQUIPMENT_SLOT_COUNT
} McEquipmentSlot;

#define MC_ENTITY_EQUIPMENT_MAX_ENTRIES 8U

typedef struct {
    McEquipmentSlot slot;
    int32_t item_id;
    int32_t count;
} McEntityEquipmentEntry;

typedef struct {
    int32_t entity_id;
    size_t entry_count;
    McEntityEquipmentEntry entries[MC_ENTITY_EQUIPMENT_MAX_ENTRIES];
} McEntityEquipment;

/* Normalized clientbound inventory-slot update. Releases through 1.21.1 use
 * ContainerSetSlot (window/state/menu slot); 1.21.2+ may instead address the
 * player's logical inventory directly. */
typedef struct {
    int32_t window_id;
    int32_t state_id;
    int32_t slot;
    int32_t item_id;
    int32_t count;
    bool direct_player_inventory;
} McInventorySlotUpdate;

/* A bounded, normalized view of clientbound open_window/open_screen. Legacy
 * protocols expose either a numeric or namespaced menu type plus an explicit
 * top-inventory size; registry-era protocols expose a numeric menu type. The
 * title is returned as a borrowed encoded string/NBT slice so callers do not
 * need to duplicate release-specific framing merely to identify the menu. */
typedef struct {
    int32_t window_id;
    int32_t menu_type;
    int32_t slot_count;
    int32_t entity_id;
    McBytes named_menu_type;
    McBytes encoded_title;
    bool registry_menu_type;
    bool title_is_nbt;
    bool has_entity_id;
} McContainerOpen;

/* Clientbound craft_progress_bar/container_set_data: an unsigned byte menu
 * ID through 1.21.1, VarInt from 1.21.2, and two signed short data fields. */
typedef struct {
    int32_t window_id;
    int16_t property;
    int16_t value;
} McContainerData;

#define MC_CONTAINER_CONTENT_MAX_SLOTS 128U

typedef struct {
    int32_t item_id;
    int32_t count;
} McContainerItem;

/* Normalized clientbound window_items/container_set_content. The fixed bound
 * covers every Vanilla menu while keeping parsing allocation-free and safe for
 * packet callbacks. Items with metadata/components intentionally fail the
 * plain-item decoder instead of being accepted lossily. */
typedef struct {
    int32_t window_id;
    int32_t state_id;
    size_t slot_count;
    McContainerItem slots[MC_CONTAINER_CONTENT_MAX_SLOTS];
    McContainerItem carried;
    bool has_state_id;
    bool has_carried;
} McContainerContent;

/* Normalized result of the one-entry metadata projection used to publish
 * player hand-use state. Pre-1.9 stores active use in shared entity flag 0x10
 * and cannot represent the off hand; newer releases use LivingEntity bits
 * 0x01/0x02 at a release-specific metadata index. */
typedef struct {
    int32_t entity_id;
    uint8_t metadata_index;
    uint8_t raw_flags;
    bool active;
    bool off_hand;
    bool uses_living_flags;
} McEntityHandUseMetadata;

/* Borrowed, allocation-free views of the four clientbound scoreboard packet
 * families. String and component slices point into the packet body and remain
 * valid only while that storage lives. action is 0=set/add, 1=remove and 2=
 * update where the selected release supports it. */
typedef struct {
    McBytes objective_name;
    McBytes display_name;
    McBytes render_type_name;
    McBytes number_format_component;
    int32_t render_type;
    int32_t number_format;
    uint8_t action;
    bool has_display_name;
    bool display_name_is_nbt;
    bool render_type_is_registry_id;
    bool has_number_format;
    bool has_number_format_component;
} McScoreboardObjective;

typedef struct {
    McBytes objective_name;
    int32_t slot;
} McScoreboardDisplay;

typedef struct {
    McBytes entry_name;
    McBytes objective_name;
    McBytes display_name;
    McBytes number_format_component;
    int32_t value;
    int32_t number_format;
    uint8_t action;
    bool has_objective_name;
    bool has_value;
    bool has_display_name;
    bool has_number_format;
    bool has_number_format_component;
} McScoreboardScore;

typedef struct {
    McBytes entry_name;
    McBytes objective_name;
    bool has_objective_name;
} McScoreboardReset;

/* ===================================================== * TYPED PACKET FAMILIES
 * ============================================================ */

/* Family values are stable across wire packet-ID renumbering. UNKNOWN means
 * catalog-only coverage; it never implies that a packet body was decoded. */
typedef enum {
    MC_FAMILY_UNKNOWN = 0,
    MC_FAMILY_PLAYER_MOVEMENT,
    MC_FAMILY_PLAYER_INPUT,
    MC_FAMILY_ENTITY_ACTION,
    MC_FAMILY_ABILITIES,
    MC_FAMILY_VEHICLE_MOVE,
    MC_FAMILY_STEER_VEHICLE,
    MC_FAMILY_USE_ENTITY,
    MC_FAMILY_ATTACK,
    MC_FAMILY_ARM_ANIMATION,
    MC_FAMILY_BLOCK_DIG,
    MC_FAMILY_BLOCK_PLACE,
    MC_FAMILY_USE_ITEM,
    MC_FAMILY_HELD_ITEM_SLOT,
    MC_FAMILY_TELEPORT_CONFIRM,
    MC_FAMILY_WINDOW_CLICK,
    MC_FAMILY_SET_CREATIVE_SLOT,
    MC_FAMILY_CLIENT_COMMAND,
    MC_FAMILY_CLOSE_WINDOW,
    MC_FAMILY_SERVER_POSITION,
    MC_FAMILY_ENTITY_VELOCITY,
    MC_FAMILY_EXPLOSION,
    MC_FAMILY_ENTITY_EFFECT,
    MC_FAMILY_REMOVE_ENTITY_EFFECT,
    MC_FAMILY_UPDATE_ATTRIBUTES,
    MC_FAMILY_RELATIVE_ENTITY_MOVE,
    MC_FAMILY_ENTITY_MOVE_LOOK,
    MC_FAMILY_ENTITY_TELEPORT,
    MC_FAMILY_ENTITY_HEAD_ROTATION,
    MC_FAMILY_ENTITY_METADATA,
    MC_FAMILY_ATTACH_ENTITY,
    MC_FAMILY_SET_PASSENGERS,
    MC_FAMILY_BLOCK_CHANGE,
    MC_FAMILY_MULTI_BLOCK_CHANGE,
    MC_FAMILY_MAP_CHUNK,
    MC_FAMILY_UNLOAD_CHUNK,
    MC_FAMILY_SET_SLOT,
    MC_FAMILY_WINDOW_ITEMS,
    MC_FAMILY_RESPAWN,
    MC_FAMILY_GAME_STATE_CHANGE,
    /* Appended to preserve the stable numeric values of existing families. */
    MC_FAMILY_JOIN_GAME,
    MC_FAMILY_UPDATE_TIME
} McPacketFamily;

enum {
    MC_MOVE_HAS_POSITION = 1U << 0,
    MC_MOVE_HAS_ROTATION = 1U << 1,
    MC_MOVE_HAS_ON_GROUND = 1U << 2,
    MC_MOVE_HAS_TELEPORT_ID = 1U << 3,
    MC_MOVE_HAS_DELTA = 1U << 4,
    MC_MOVE_HAS_STANCE_Y = 1U << 5,
    MC_MOVE_HAS_HORIZONTAL_COLLISION = 1U << 6
};

typedef struct {
    double x;
    double y;
    double z;
    double wire_y;
    float yaw;
    float pitch;
    bool on_ground;
    bool horizontal_collision;
    bool wire_y_is_stance;
    uint32_t presence;
    uint32_t raw_flags;
} McPlayerMovementPacket;

typedef struct {
    float sideways;
    float forward;
    uint8_t flags;
    bool bitset;
} McPlayerInputPacket;

typedef struct {
    double x;
    double y;
    double z;
    float yaw;
    float pitch;
    bool on_ground;
    uint32_t presence;
} McVehicleMovePacket;

enum {
    MC_USE_ENTITY_HAS_TARGET = 1U << 0,
    MC_USE_ENTITY_HAS_HAND = 1U << 1,
    MC_USE_ENTITY_HAS_SNEAKING = 1U << 2
};

typedef struct {
    int32_t entity_id;
    int32_t action;
    float target_x;
    float target_y;
    float target_z;
    int32_t hand;
    bool sneaking;
    uint32_t presence;
} McUseEntityPacket;

typedef struct {
    int32_t entity_id;
    int32_t hand;
} McArmAnimationPacket;

typedef struct {
    int32_t slot;
} McHeldItemSlotPacket;

typedef struct {
    int32_t teleport_id;
    /* Protocol 777+ echoes the absolute position the client accepted. */
    double x;
    double y;
    double z;
    float yaw;
    float pitch;
    bool has_position;
} McTeleportConfirmPacket;

typedef struct {
    int32_t action;
} McClientCommandPacket;

typedef struct {
    int32_t window_id;
} McCloseWindowPacket;

typedef struct {
    int32_t entity_id;
    int16_t velocity_x_raw;
    int16_t velocity_y_raw;
    int16_t velocity_z_raw;
    double velocity_x;
    double velocity_y;
    double velocity_z;
    /* Protocol 773+ replaces the three signed shorts with Mojang's bounded
     * low-precision vector. These fields preserve that complete wire form. */
    uint64_t velocity_packed;
    uint64_t velocity_scale;
    McBytes velocity_wire;
    bool low_precision_encoding;
} McEntityVelocityPacket;

typedef struct {
    int32_t entity_id;
    int16_t delta_x_raw;
    int16_t delta_y_raw;
    int16_t delta_z_raw;
    double delta_x;
    double delta_y;
    double delta_z;
    uint8_t yaw_raw;
    uint8_t pitch_raw;
    float yaw;
    float pitch;
    bool on_ground;
    uint32_t presence;
    /* Protocol 777+: stepped deltas summed into delta_* (0 = linear). The
     * int16 raw fields saturate if the sum exceeds one wire short. */
    uint32_t step_count;
} McEntityMovePacket;

typedef struct {
    int32_t entity_id;
    double x;
    double y;
    double z;
    double delta_x;
    double delta_y;
    double delta_z;
    uint8_t yaw_raw;
    uint8_t pitch_raw;
    float yaw;
    float pitch;
    bool on_ground;
    uint32_t presence;
    /* Protocol 777+ sync_entity_position: 0 = linear path, otherwise the
     * number of stepped points; x/y/z hold the final point. */
    uint32_t step_count;
    /* Protocol 768+ entity_teleport: the Relative set as sent (bit 0 x,
     * 1 y, 2 z, 3 yaw, 4 pitch, 5-7 delta x/y/z, 8 rotate delta). */
    uint32_t relative_flags;
} McEntityTeleportPacket;

typedef struct {
    int32_t entity_id;
    uint8_t yaw_raw;
    float yaw;
} McEntityHeadRotationPacket;

typedef struct {
    McPosition position;
    int32_t state_id;
} McBlockChangePacket;

typedef enum {
    MC_ITEM_WIRE_FULL = 0,
    MC_ITEM_WIRE_UNTRUSTED,
    MC_ITEM_WIRE_HASHED
} McItemWireKind;

/* Borrowed view of one complete ItemStack/Slot. `encoded` contains precisely
 * the bytes consumed for the item. NBT and component sub-views point inside
 * it and remain valid for the lifetime of the packet payload. */
typedef struct {
    bool present;
    bool nbt_compressed;
    bool component_values_length_prefixed;
    McItemWireKind wire_kind;
    int32_t item_id;
    int32_t count;
    int32_t damage;
    uint32_t added_component_count;
    uint32_t removed_component_count;
    McBytes nbt;
    McBytes components;
    McBytes encoded;
} McItemStackView;

/* One borrowed patch entry. Removed entries have no value bytes. `data`
 * excludes the type ID and any UNTRUSTED length prefix; it uses the selected
 * release's component codec and remains valid only with the original item. */
typedef struct {
    int32_t type_id;
    McBytes data;
    bool removed;
} McItemComponentView;

typedef struct {
    McReader reader;
    int protocol;
    uint32_t remaining_added;
    uint32_t remaining_removed;
    bool values_length_prefixed;
} McItemComponentIterator;

typedef struct {
    int32_t window_id;
    int32_t state_id;
    int16_t slot;
    int8_t mouse_button;
    int16_t action_number;
    int32_t mode;
    uint32_t changed_slot_count;
    McBytes changed_slots;
    McItemStackView carried_item;
    bool has_state_id;
    bool has_action_number;
    bool hashed_slots;
} McWindowClickPacket;

typedef struct {
    int16_t slot;
    McItemStackView item;
} McSetCreativeSlotPacket;

typedef struct {
    int32_t window_id;
    int32_t state_id;
    int16_t slot;
    McItemStackView item;
    bool has_state_id;
} McSetSlotPacket;

typedef struct {
    int32_t window_id;
    int32_t state_id;
    uint32_t item_count;
    McBytes items;
    McItemStackView carried_item;
    McItemWireKind item_wire_kind;
    bool has_state_id;
    bool has_carried_item;
} McWindowItemsPacket;

typedef struct {
    McReader reader;
    int protocol;
    McItemWireKind wire_kind;
    uint32_t remaining;
} McItemIterator;

typedef enum {
    MC_MULTI_BLOCK_RECORD_LEGACY_1_7 = 0,
    MC_MULTI_BLOCK_RECORD_CHUNK,
    MC_MULTI_BLOCK_RECORD_SECTION_VARLONG,
    MC_MULTI_BLOCK_RECORD_SECTION_VARINT
} McMultiBlockRecordFormat;

typedef struct {
    int32_t chunk_x;
    int32_t chunk_z;
    int32_t section_y;
    uint32_t record_count;
    McBytes records;
    McMultiBlockRecordFormat format;
    bool suppress_light_updates;
    bool has_light_update_flag;
} McMultiBlockChangePacket;

typedef struct {
    McReader reader;
    McMultiBlockChangePacket packet;
    uint32_t remaining;
} McBlockChangeIterator;

typedef struct {
    McPosition position;
    int32_t state_id;
    uint64_t raw_record;
} McBlockChangeRecord;


/* ===================================================== * TIER B BOUNDED PACKET ENVELOPES
 * ============================================================ */

typedef struct {
    double x;
    double y;
    double z;
    float radius;
    uint32_t affected_block_count;
    McBytes affected_blocks;
    double motion_x;
    double motion_y;
    double motion_z;
    McBytes effects;
    bool has_motion;
} McExplosionPacket;

typedef struct {
    int32_t entity_id;
    int32_t effect_id;
    int32_t amplifier;
    int32_t duration;
    uint8_t flags;
    McBytes factor_data;
    bool has_factor_data;
} McEntityEffectPacket;

typedef struct {
    int32_t entity_id;
    int32_t effect_id;
} McRemoveEntityEffectPacket;

typedef struct {
    int32_t entity_id;
    uint32_t attribute_count;
    uint32_t modifier_count;
    McBytes attributes;
} McUpdateAttributesPacket;

typedef struct {
    McBytes key;
    int32_t registry_key;
    double base_value;
    uint32_t modifier_count;
    McBytes modifiers;
    bool registry_keyed;
} McAttributeView;

typedef struct {
    McReader reader;
    int protocol;
    uint32_t remaining;
    uint32_t remaining_modifiers;
} McAttributeIterator;

typedef struct {
    int32_t entity_id;
    uint32_t entry_count;
    McBytes entries;
    bool terminated;
    bool vanilla_compat;
} McEntityMetadataPacket;

typedef struct {
    uint8_t index;
    int32_t serializer;
    McBytes value;
} McEntityMetadataEntry;

typedef struct {
    McReader reader;
    int protocol;
    uint32_t remaining;
} McEntityMetadataIterator;

typedef struct {
    int32_t entity_id;
    int32_t vehicle_id;
    bool leash;
    bool has_leash;
} McAttachEntityPacket;

typedef struct {
    int32_t entity_id;
    uint32_t passenger_count;
    McBytes passengers;
} McPassengersPacket;

typedef struct {
    int32_t chunk_x;
    int32_t chunk_z;
} McUnloadChunkPacket;

/* Normalized clientbound Join Game/Login body. Borrowed byte views point into
 * the packet payload. world_names contains the encoded string entries after
 * the bounded count; registry_codec and dimension retain the complete NBT or
 * string representation selected by that release. */
typedef struct {
    int32_t entity_id;
    int32_t dimension_id;
    int32_t maximum_players;
    int32_t view_distance;
    int32_t simulation_distance;
    int32_t portal_cooldown;
    int32_t sea_level;
    int64_t hashed_seed;
    int8_t previous_game_mode;
    uint8_t game_mode;
    uint8_t difficulty;
    uint32_t world_count;
    McBytes world_names;
    McBytes registry_codec;
    McBytes dimension;
    McBytes world_name;
    McBytes level_type;
    McBytes death_location;
    bool hardcore;
    bool reduced_debug;
    bool show_respawn_screen;
    bool limited_crafting;
    bool debug;
    bool flat;
    bool enforces_secure_chat;
    bool has_dimension_id;
    bool has_registry_codec;
    bool has_dimension_data;
    bool dimension_is_nbt;
    bool has_world_name;
    bool has_level_type;
    bool has_hashed_seed;
    bool has_previous_game_mode;
    bool has_view_distance;
    bool has_simulation_distance;
    bool has_death_location;
    bool has_portal_cooldown;
    bool has_sea_level;
    bool has_enforces_secure_chat;
    /* Protocol 776 (26.2) inserts this release-local field immediately before
     * enforcesSecureChat. Appended here to preserve prior member offsets. */
    bool online_mode;
    bool has_online_mode;
} McJoinGamePacket;

typedef struct {
    int32_t dimension_id;
    McBytes dimension;
    McBytes world_name;
    int64_t hashed_seed;
    int32_t game_mode;
    int32_t previous_game_mode;
    int32_t portal_cooldown;
    int32_t sea_level;
    uint32_t raw_flags;
    McBytes death_location;
    bool has_dimension_id;
    bool has_dimension_data;
    bool has_world_name;
    bool has_hashed_seed;
    bool has_previous_game_mode;
    bool has_death_location;
    bool has_portal_cooldown;
    bool has_sea_level;
} McRespawnPacket;

typedef struct {
    uint8_t reason;
    float value;
} McGameStateChangePacket;

/* Normalized clientbound world-clock update. Through 1.21.1 the packet has
 * age/time_of_day only; 1.21.2-1.21.11 adds tick_day_time; 26.1+ replaces the
 * single day-time value with a bounded list of named clocks. clock_updates is
 * borrowed from the packet body and can be consumed with the iterator below. */
typedef struct {
    int64_t age;
    int64_t time_of_day;
    uint32_t clock_update_count;
    McBytes clock_updates;
    bool tick_day_time;
    bool has_time_of_day;
    bool has_tick_day_time;
    bool has_clock_updates;
} McTimeUpdatePacket;

typedef struct {
    int32_t id;
    int64_t total_ticks;
    float partial_tick;
    float rate;
} McClockUpdate;

typedef struct {
    McReader reader;
    uint32_t remaining;
} McClockUpdateIterator;

typedef enum {
    MC_CHUNK_HEIGHTMAP_NONE = 0,
    MC_CHUNK_HEIGHTMAP_NAMED_NBT,
    MC_CHUNK_HEIGHTMAP_ANONYMOUS_NBT,
    MC_CHUNK_HEIGHTMAP_REGISTRY
} McChunkHeightmapFormat;

typedef struct {
    int32_t chunk_x;
    int32_t chunk_z;
    uint64_t section_mask;
    uint32_t section_mask_word_count;
    uint32_t biome_count;
    uint32_t block_entity_count;
    uint32_t sky_light_count;
    uint32_t block_light_count;
    McBytes heightmaps;
    McBytes biomes;
    McBytes chunk_data;
    McBytes block_entities;
    McBytes light_data;
    McChunkHeightmapFormat heightmap_format;
    bool ground_up;
    /* For 1.7 (protocols 4 and 5) this historically reports
     * add_section_mask != 0; use add_section_mask for the mask itself. */
    bool ignore_old_data;
    bool trust_edges;
    bool has_trust_edges;
    /* 1.7 (protocols 4 and 5) add bitmask: sections whose high block-ID
     * nibble array follows the light arrays. Zero for every other protocol. */
    uint16_t add_section_mask;
} McChunkEnvelope;

/* Section storage layout reported by McChunkSectionView.format. */
typedef enum {
    /* 1.9+ palette container (block_bits_per_entry, palettes, long data). */
    MC_CHUNK_SECTION_PALETTE = 0,
    /* 1.8 (protocol 47): 4096 little-endian u16 values, (id << 4) | meta. */
    MC_CHUNK_SECTION_LEGACY_U16,
    /* 1.7 (protocols 4 and 5): 4096 low block-ID bytes, 2048 metadata
     * nibbles and, for add-mask sections, 2048 high block-ID nibbles. */
    MC_CHUNK_SECTION_LEGACY_NIBBLE
} McChunkSectionFormat;

/* Neither 1.7 nor 1.8 map_chunk carries a sky-light flag: Vanilla clients use
 * the current dimension (overworld only). AUTO infers it from the exact data
 * size, which is unambiguous whenever at least one section is present. */
typedef enum {
    MC_CHUNK_SKY_LIGHT_AUTO = 0,
    MC_CHUNK_SKY_LIGHT_ABSENT,
    MC_CHUNK_SKY_LIGHT_PRESENT
} McChunkSkyLight;

typedef struct {
    uint16_t non_air_block_count;
    uint8_t block_bits_per_entry;
    uint8_t biome_bits_per_entry;
    uint32_t block_palette_count;
    uint32_t biome_palette_count;
    uint32_t block_long_count;
    uint32_t biome_long_count;
    McBytes block_palette;
    McBytes biome_palette;
    McBytes block_data;
    McBytes biome_data;
    McBytes encoded;
    /* Protocols 775+ insert the section-local fluid-state count after the
     * non-air block count. Older releases leave this absent and zero. */
    uint16_t fluid_count;
    bool has_fluid_count;
    /* Section-local light arrays were embedded in chunk data through 1.13.2.
     * Later releases project lighting through a separate/combined packet. */
    McBytes block_light;
    McBytes sky_light;
    bool has_non_air_block_count;
    bool has_block_light;
    bool has_sky_light;
    /* False for the continuous pre-1.16 bit stream, true for padded values. */
    bool block_storage_padded;
    /* Legacy (1.7/1.8) sections are fixed arrays, not palettes: the palette
     * and long-array fields above stay zero, and encoded is empty because the
     * arrays of one legacy section are not contiguous on the wire. section_y
     * is the section's bit in the primary bitmask (blocks y = 16 * section_y
     * + local y) and is meaningful only for legacy formats. block_light and
     * sky_light keep their meaning: borrowed 2048-byte nibble arrays. */
    McChunkSectionFormat format;
    uint32_t section_y;
    /* 47: 8192 bytes of little-endian u16. 4/5: 4096 low block-ID bytes. */
    McBytes legacy_blocks;
    /* 4/5 only: 2048 bytes of metadata nibbles. */
    McBytes legacy_metadata;
    /* 4/5 add-mask sections only: 2048 bytes of high block-ID nibbles. */
    McBytes legacy_add;
    bool has_legacy_add;
} McChunkSectionView;

typedef struct {
    McReader reader;
    int protocol;
    uint32_t remaining;
    /* Legacy (1.7/1.8) iteration state, zero for palette iteration. */
    McBytes legacy_data;
    uint32_t legacy_section_mask;
    uint32_t legacy_add_mask;
    uint32_t legacy_section_count;
    uint32_t legacy_next_section;
    bool legacy;
    bool legacy_sky_light;
} McChunkSectionIterator;

/* map_chunk_bulk exists only in 1.7 (protocols 4 and 5) and 1.8 (47). Every
 * column is ground-up and the packet carries an explicit sky-light flag. */
typedef struct {
    uint32_t column_count;
    bool sky_light;
    /* Borrowed per-column metadata: x:i32, z:i32, primary mask:u16 and, for
     * 1.7, add mask:u16 (10 or 12 bytes per column). */
    McBytes columns;
    /* 1.8: borrowed concatenated column data. 1.7: the zlib stream. */
    McBytes chunk_data;
    /* Exact concatenated column-data size implied by the metadata. For 1.7
     * it is also the caller-owned scratch size mc_chunk_bulk_iterator_init
     * needs, and the reader rejects values above
     * MC_DEFAULT_MAX_DECOMPRESSED_SIZE. */
    size_t data_size;
} McChunkBulkPacket;

typedef struct {
    int32_t chunk_x;
    int32_t chunk_z;
    uint16_t section_mask;
    uint16_t add_section_mask;
    /* This column's (inflated, for 1.7) data, ending with 256 biome bytes. */
    McBytes data;
} McChunkBulkColumn;

typedef struct {
    McReader columns;
    McBytes data;
    size_t data_offset;
    int protocol;
    uint32_t remaining;
    bool sky_light;
} McChunkBulkIterator;


/* ===================================================== * CANONICAL PACKET IR
 * ============================================================ */

/* Canonical values normalize equivalent wire families while raw_payload,
 * packet_id, presence and raw_flags preserve the information required for
 * diagnostics and deterministic replay. No canonical decoder performs game
 * simulation, collision checks or plausibility repair. */
typedef struct {
    int protocol;
    McState state;
    McPacketDirection direction;
    int32_t packet_id;
    McPacketFamily family;
    McBytes raw_payload;
} McCanonicalHeader;

typedef struct {
    int protocol;
    int32_t packet_id;
    McPacketDirection direction;
    McPacketFamily family;
    int32_t entity_id;
    double x;
    double y;
    double z;
    double wire_y;
    float yaw;
    float pitch;
    double delta_x;
    double delta_y;
    double delta_z;
    int32_t teleport_id;
    uint32_t relative_flags;
    uint32_t presence;
    uint32_t raw_flags;
    bool on_ground;
    bool horizontal_collision;
    bool wire_y_is_stance;
} McCanonicalMovement;

enum {
    MC_ACTION_HAS_ENTITY = 1U << 0,
    MC_ACTION_HAS_ACTION = 1U << 1,
    MC_ACTION_HAS_HAND = 1U << 2,
    MC_ACTION_HAS_POSITION = 1U << 3,
    MC_ACTION_HAS_TARGET = 1U << 4,
    MC_ACTION_HAS_SEQUENCE = 1U << 5,
    MC_ACTION_HAS_SLOT = 1U << 6,
    MC_ACTION_HAS_FLAGS = 1U << 7,
    MC_ACTION_HAS_SPEEDS = 1U << 8,
    MC_ACTION_HAS_BOOLEAN = 1U << 9
};

typedef struct {
    int protocol;
    int32_t packet_id;
    McPacketDirection direction;
    McPacketFamily family;
    int32_t entity_id;
    int32_t action;
    int32_t hand;
    int32_t sequence;
    int32_t slot;
    McPosition position;
    float target_x;
    float target_y;
    float target_z;
    float sideways;
    float forward;
    float flying_speed;
    float walking_speed;
    uint32_t presence;
    uint32_t raw_flags;
    bool boolean_value;
} McCanonicalAction;

typedef struct {
    int protocol;
    int32_t packet_id;
    McPacketDirection direction;
    McPacketFamily family;
    int32_t window_id;
    int32_t state_id;
    int16_t slot;
    int8_t mouse_button;
    int16_t action_number;
    int32_t mode;
    uint32_t item_count;
    uint32_t changed_slot_count;
    McItemStackView item;
    McBytes items;
    McBytes changed_slots;
    uint32_t presence;
} McCanonicalInventory;

typedef struct {
    int protocol;
    int32_t packet_id;
    McPacketDirection direction;
    McPacketFamily family;
    McPosition position;
    int32_t state_id;
    uint32_t record_count;
    McBytes records;
    McMultiBlockRecordFormat record_format;
    bool suppress_light_updates;
} McCanonicalBlockChange;


/* ===================================================== * DETERMINISTIC REPLAY FORMAT
 * ============================================================ */

#define MC_REPLAY_MAGIC_SIZE 4U
#define MC_REPLAY_FORMAT_VERSION 1U

typedef struct {
    McPacketDirection direction;
    McState state;
    uint64_t delta_time_ns;
    int32_t packet_id;
    McBytes payload;
} McReplayRecord;

typedef struct {
    McReader reader;
    int protocol;
    uint32_t record_count;
    uint32_t record_index;
    McError *error;
} McReplayReader;

McPacketFamily mc_packet_family(int protocol, McState state,
    McPacketDirection direction, int32_t packet_id);
const char *mc_packet_family_name(McPacketFamily family);
/* Catalog/family tables are immutable. Readers, writers, typed decoders,
 * canonical decoders and replay readers are thread-safe when each invocation
 * uses separate caller-owned storage; the library has no mutable global
 * decode cache. */
/* Returns the family-specific caller-owned output size, or zero for
 * catalog-only and envelope families without a typed decoder. */
size_t mc_packet_decoded_size(McPacketFamily family);
/* Pure exact-consumption dispatcher. output must be at least
 * mc_packet_decoded_size(*family); no allocation or socket access occurs. */
int mc_decode_packet(int protocol, McState state,
    McPacketDirection direction, int32_t packet_id,
    const void *payload, size_t payload_size, McDecodeMode mode,
    void *output, size_t output_size, McPacketFamily *family,
    McError *error);

/* Standalone item and borrowed iterator APIs use the same bounded codecs as
 * the typed dispatcher. Item/component counts are capped by the public limits
 * above and every accepted item is consumed exactly. */
bool mc_reader_item_stack(McReader *reader, int protocol,
    McItemWireKind wire_kind, McItemStackView *item);
bool mc_window_items_iterator(const McWindowItemsPacket *packet,
    int protocol, McItemIterator *iterator);
bool mc_item_iterator_next(McItemIterator *iterator, McItemStackView *item);
/* Component patches start at protocol 766. FULL values are validated with
 * the release codec; UNTRUSTED values retain the decoder's bounded opaque
 * value envelope (770+). Legacy NBT and HASHED items are not component values.
 * Entries preserve wire order: additions first, removals second. Exhaustion
 * returns false; reader.failed distinguishes invalid input. Output is unchanged
 * on failure. No allocation occurs. */
bool mc_item_components_iterator(const McItemStackView *item,
    int protocol, McItemComponentIterator *iterator);
bool mc_item_component_iterator_next(McItemComponentIterator *iterator,
    McItemComponentView *component);
/* Iterates the already-validated borrowed attribute envelope. Keys are strings
 * through 1.20.4 and registry IDs from 1.20.5 onward. Modifier bytes remain a
 * borrowed exact view; their count and complete wire form are validated. */
bool mc_update_attributes_iterator(const McUpdateAttributesPacket *packet,
    int protocol, McAttributeIterator *iterator);
bool mc_attribute_iterator_next(McAttributeIterator *iterator,
    McAttributeView *attribute);
/* Iterates the already-validated borrowed entity-metadata envelope. Each value
 * is returned as its exact encoded byte view so callers can select the public
 * primitive/item/NBT reader matching the exposed serializer without copying.
 * Legacy packed headers are normalized to separate index and serializer. */
bool mc_entity_metadata_iterator(const McEntityMetadataPacket *packet,
    int protocol, McEntityMetadataIterator *iterator);
bool mc_entity_metadata_iterator_next(McEntityMetadataIterator *iterator,
    McEntityMetadataEntry *entry);
bool mc_multi_block_change_iterator(const McMultiBlockChangePacket *packet,
    McBlockChangeIterator *iterator);
bool mc_block_change_iterator_next(McBlockChangeIterator *iterator,
    McBlockChangeRecord *record);
bool mc_canonical_header_init(McCanonicalHeader *header, int protocol,
    McState state, McPacketDirection direction, int32_t packet_id,
    const void *payload, size_t payload_size, McError *error);
/* Catalog-only packets are valid headers with MC_FAMILY_UNKNOWN and retain
 * their complete raw payload; family-specific canonical decoders reject them. */
bool mc_decode_canonical_movement(const McCanonicalHeader *header,
    McCanonicalMovement *value, McDecodeMode mode, McError *error);
bool mc_decode_canonical_action(const McCanonicalHeader *header,
    McCanonicalAction *value, McDecodeMode mode, McError *error);
bool mc_decode_canonical_inventory(const McCanonicalHeader *header,
    McCanonicalInventory *value, McDecodeMode mode, McError *error);
bool mc_decode_canonical_block_change(const McCanonicalHeader *header,
    McCanonicalBlockChange *value, McDecodeMode mode, McError *error);
/* Trace layout: "MCTR", u16 version, u16 flags, i32 protocol, u32 count,
 * followed by direction:u8, state:u8, delta_ns:u64, packet_id:i32,
 * payload_size:u32 and payload bytes. Integers use network byte order. */
bool mc_replay_reader_init(McReplayReader *reader, const void *data,
    size_t size, McError *error);
bool mc_replay_reader_next(McReplayReader *reader, McReplayRecord *record);
bool mc_replay_reader_finish(McReplayReader *reader);
/* Palette-based (1.9+) section views are initialized with the section count
 * supplied by the caller/profile. Legacy biome tails remain available through
 * the iterator reader after the requested sections. Through 1.13.2 every
 * section is read with its sky-light array (overworld layout). No 4096-entry
 * array is materialized. Protocols 4, 5 and 47 are rejected here; use
 * mc_chunk_section_iterator_init_legacy for them. */
bool mc_chunk_section_iterator_init(const McChunkEnvelope *chunk, int protocol,
    uint32_t section_count, McChunkSectionIterator *iterator);
/* Bytes of caller-owned scratch mc_chunk_section_iterator_init_legacy needs:
 * 0 for 1.8 (protocol 47), whose sections borrow chunk_data directly, and for
 * 1.7 (protocols 4 and 5) the exact inflated size implied by section_mask,
 * add_section_mask, ground_up and sky_light (the larger, sky-light size for
 * AUTO). Never exceeds MC_MAX_LEGACY_CHUNK_DATA_SIZE. Fails for masks wider
 * than 16 bits, a 1.7 add bit outside the primary mask, a non-zero 1.8 add
 * mask or any other protocol. */
bool mc_chunk_legacy_scratch_size(const McChunkEnvelope *chunk, int protocol,
    McChunkSkyLight sky_light, size_t *size);
/* Iterates the sections of a decoded 1.7/1.8 map_chunk envelope in primary
 * bitmask order. Vanilla groups the arrays by kind across all sent sections:
 * 1.8: all u16 block arrays, all block light, all sky light, then biomes;
 * 1.7 (after inflating): all block-ID arrays, all metadata, all block light,
 * all sky light, the add arrays of add-mask sections, then biomes. The data
 * must have exactly that size: truncated, oversized or trailing data fails.
 * 1.7 inflates into scratch (see mc_chunk_legacy_scratch_size); views borrow
 * scratch, so keep it alive and unchanged while using them. 1.8 views borrow
 * chunk_data and ignore scratch. iterator->reader is positioned at the
 * 256-byte biome tail (empty without ground-up). The error is optional. */
bool mc_chunk_section_iterator_init_legacy(const McChunkEnvelope *chunk,
    int protocol, McChunkSkyLight sky_light, void *scratch,
    size_t scratch_size, McChunkSectionIterator *iterator, McError *error);
bool mc_chunk_section_iterator_next(McChunkSectionIterator *iterator,
    McChunkSectionView *section);
/* block_index is (y << 8) | (z << 4) | x within the section. Palette sections
 * return the release's global state ID. Legacy sections return the 1.8 wire
 * normalization (block_id << 4) | metadata, the same value
 * mc_reader_block_change returns; 1.7 block IDs include the add nibble. */
bool mc_chunk_section_block_state(const McChunkSectionView *section,
    uint32_t block_index, int32_t *state_id);
/* Decodes a complete 1.7/1.8 map_chunk_bulk body without its packet ID. The
 * column count is bounded by MC_MAX_CHUNK_BULK_COLUMNS, 1.7 add masks must be
 * subsets of their primary masks, 1.8 data must match the metadata exactly
 * and the 1.7 zlib stream must inflate to exactly data_size bytes (validated
 * through a bounded stack window). Callers may require mc_reader_finish. */
bool mc_reader_map_chunk_bulk(McReader *reader, int protocol,
    McChunkBulkPacket *value);
/* 1.7 inflates into caller-owned scratch of at least packet->data_size bytes;
 * 1.8 borrows packet->chunk_data and ignores scratch. The error is optional. */
bool mc_chunk_bulk_iterator_init(const McChunkBulkPacket *packet,
    int protocol, void *scratch, size_t scratch_size,
    McChunkBulkIterator *iterator, McError *error);
/* Yields one column. When sections is non-NULL it is initialized exactly as
 * mc_chunk_section_iterator_init_legacy would for that ground-up column. */
bool mc_chunk_bulk_iterator_next(McChunkBulkIterator *iterator,
    McChunkBulkColumn *column, McChunkSectionIterator *sections);

void mc_packet_init(McPacket *packet, void *storage, size_t capacity);
bool mc_packet_bytes(McPacket *packet, const void *data, size_t size);
bool mc_packet_bool(McPacket *packet, bool value);
bool mc_packet_i8(McPacket *packet, int8_t value);
bool mc_packet_u8(McPacket *packet, uint8_t value);
bool mc_packet_i16(McPacket *packet, int16_t value);
bool mc_packet_u16(McPacket *packet, uint16_t value);
bool mc_packet_i32(McPacket *packet, int32_t value);
bool mc_packet_u32(McPacket *packet, uint32_t value);
bool mc_packet_i64(McPacket *packet, int64_t value);
bool mc_packet_u64(McPacket *packet, uint64_t value);
bool mc_packet_float(McPacket *packet, float value);
bool mc_packet_double(McPacket *packet, double value);
bool mc_packet_varint(McPacket *packet, int32_t value);
bool mc_packet_varlong(McPacket *packet, int64_t value);
bool mc_packet_buffer_i32(McPacket *packet, const McBytes *value);
bool mc_packet_buffer_varint(McPacket *packet, const McBytes *value);
bool mc_packet_string_n(McPacket *packet, const char *value, size_t size);
bool mc_packet_string(McPacket *packet, const char *value);
bool mc_packet_position(McPacket *packet, int protocol, McPosition value);
bool mc_packet_uuid(McPacket *packet, const McUuid *value);
/* Validates and appends one complete encoded NBT value. named_root selects
 * the legacy named-root network form; modern components use false. */
bool mc_packet_nbt(McPacket *packet, bool named_root, const McBytes *encoded);
/* Encodes a metadata-free Slot/ItemStack value. count=0 writes the empty-item
 * sentinel for the selected release; non-empty stacks require item_id > 0. */
bool mc_packet_plain_item(McPacket *packet, int protocol,
    int32_t item_id, int32_t count);
/* Builds a release-aware creative inventory mutation. The slot is the
 * canonical player-inventory slot and the item is metadata-free. */
bool mc_packet_set_creative_slot(McPacket *packet, int protocol,
    int16_t slot, int32_t item_id, int32_t count);
/* Builds a creative mutation for a metadata-free stack while preserving the
 * legacy numeric damage/data field through protocol 340. Flattened releases
 * require damage=0. This is required for historical spawn eggs, durability
 * and other pre-flattening data-value items. */
bool mc_packet_set_creative_slot_damage(McPacket *packet, int protocol,
    int16_t slot, int32_t item_id, int32_t count, int32_t damage);
/* Selects one hotbar slot. The body is a signed big-endian short in every
 * supported release; Vanilla accepts only indices 0 through 8. */
bool mc_packet_held_item_slot(McPacket *packet, int protocol, int16_t slot);
/* Builds a release-aware inventory click with no changed-slot claims and an
 * empty carried/clicked item. state_id is used from 1.17.1 onward;
 * action_number is used through 1.16.5. */
bool mc_packet_empty_window_click(McPacket *packet, int protocol,
    const McEmptyWindowClick *value);
/* Builds a release-aware inventory click whose legacy client-predicted stack
 * may be non-empty. From 1.17 onward the changed-slot and carried-item claims
 * are deliberately empty, so clicked_item_count must be zero. */
bool mc_packet_window_click(McPacket *packet, int protocol,
    const McWindowClick *value);
/* Builds one container-menu button click. Window IDs become unsigned in
 * 1.21.1 and VarInt in 1.21.3; button IDs become VarInt in 1.21.1. */
bool mc_packet_container_button(McPacket *packet, int protocol,
    int32_t window_id, int32_t button_id);
/* Builds a release-aware close-window body. Container IDs use one unsigned
 * byte through 1.21.1 and VarInt from 1.21.3 onward. */
bool mc_packet_close_window(McPacket *packet, int protocol, int32_t window_id);
/* Encodes a serverbound UntrustedSlot item with raw, length-prefixed added
 * component payloads and removed component type IDs (1.21.5+). */
bool mc_packet_untrusted_component_item(McPacket *packet, int protocol,
    int32_t item_id, int32_t count,
    const McItemComponentPatch *added, size_t added_count,
    const int32_t *removed, size_t removed_count);
/* Builds the release-aware Client Information/Settings body. The packet is
 * sent in PLAY through 1.20.1 and in CONFIGURATION from 1.20.2 onward. */
bool mc_packet_client_information(McPacket *packet, int protocol,
    const McClientInformation *value);
/* Builds the canonical player-command action and translates the 1.7 offset
 * and 1.21.6 removal of sneak actions from entity_action. */
bool mc_packet_entity_action(McPacket *packet, int protocol,
    const McEntityAction *value);
/* Builds the bitset-based Player Input packet introduced in 1.21.2. */
bool mc_packet_player_input(McPacket *packet, int protocol, uint8_t flags);
/* Builds one main/off-hand swing. entity_id is used only by 1.7; 1.8 has an
 * empty body and 1.9+ encodes hand as a VarInt. */
bool mc_packet_arm_animation(McPacket *packet, int protocol,
    int32_t entity_id, int32_t hand);
/* Builds the body of the serverbound position_look packet, including the
 * stance field used only by 1.7. Packet ID/framing remain mc_client_send's job. */
bool mc_packet_player_position(McPacket *packet, int protocol,
    const McPlayerPosition *value);
/* Builds the release-aware serverbound abilities body. Through 1.15.2 it
 * contains flags plus both speed floats; 1.16+ contains flags only. */
bool mc_packet_player_abilities(McPacket *packet, int protocol,
    const McPlayerAbilities *value);
/* Builds the release-aware serverbound block_dig body. The sequence is
 * encoded from 1.19 onward and ignored by older releases. */
bool mc_packet_block_dig(McPacket *packet, int protocol,
    const McBlockDig *value);
/* Builds block_place/use_item_on bodies across the legacy embedded-stack,
 * byte-cursor, hand-first, sequence and world-border-hit boundaries. The
 * legacy held stack may include damage and named-root NBT; modern protocols
 * ignore those client-reported fields. */
bool mc_packet_block_place(McPacket *packet, int protocol,
    const McBlockPlace *value);
/* Builds a use-item action. 1.7/1.8 use the block_place sentinel and its
 * reported held stack; newer releases add sequence and then rotation. */
bool mc_packet_use_item(McPacket *packet, int protocol,
    const McUseItem *value);
/* Builds a primary attack against one entity. Legacy use_entity packets use
 * action 1 and add the sneaking flag from 1.16; 26.1+ has a dedicated body. */
bool mc_packet_attack_entity(McPacket *packet, int protocol, int32_t entity_id);
/* Builds client_command's perform-respawn action for the selected release. */
bool mc_packet_respawn_request(McPacket *packet, int protocol);
/* Builds the body used to execute a command for the selected release. The
 * command may include one leading slash. timestamp_ms and salt are used only
 * by signed-chat-era protocols; offline callers may pass salt zero. */
bool mc_packet_command(McPacket *packet, int protocol, const char *command,
    int64_t timestamp_ms, int64_t salt);

void mc_reader_init(McReader *reader, const void *data, size_t size);
/* The structured error is optional and borrowed for the reader lifetime. It is
 * cleared by initialization. Strict mode additionally requires canonical
 * VarInt/VarLong encodings and boolean bytes 0 or 1. */
void mc_reader_init_mode(McReader *reader, const void *data, size_t size,
    McDecodeMode mode, McError *error);
size_t mc_reader_remaining(const McReader *reader);
/* Succeeds only for a healthy, exactly consumed reader. A remaining byte is a
 * stable MC_ERROR_TRAILING_BYTES failure at the first trailing offset. */
bool mc_reader_finish(McReader *reader);
bool mc_reader_bytes(McReader *reader, size_t size, McBytes *value);
bool mc_reader_skip(McReader *reader, size_t size);
bool mc_reader_bool(McReader *reader, bool *value);
bool mc_reader_i8(McReader *reader, int8_t *value);
bool mc_reader_u8(McReader *reader, uint8_t *value);
bool mc_reader_i16(McReader *reader, int16_t *value);
bool mc_reader_u16(McReader *reader, uint16_t *value);
bool mc_reader_i32(McReader *reader, int32_t *value);
bool mc_reader_u32(McReader *reader, uint32_t *value);
bool mc_reader_i64(McReader *reader, int64_t *value);
bool mc_reader_u64(McReader *reader, uint64_t *value);
bool mc_reader_float(McReader *reader, float *value);
bool mc_reader_double(McReader *reader, double *value);
bool mc_reader_varint(McReader *reader, int32_t *value);
bool mc_reader_varlong(McReader *reader, int64_t *value);
bool mc_reader_buffer_i32(McReader *reader, McBytes *value);
bool mc_reader_buffer_varint(McReader *reader, McBytes *value);
bool mc_reader_string(McReader *reader, McBytes *value);
bool mc_reader_string_bounded(McReader *reader, size_t max_size,
    McBytes *value);
bool mc_reader_position(McReader *reader, int protocol, McPosition *value);
/* Decodes the release-aware clientbound position packet body (without packet
 * ID). The caller may require mc_reader_remaining(reader) == 0 to reject a
 * body with trailing fields. */
bool mc_reader_clientbound_player_position(McReader *reader, int protocol,
    McClientboundPlayerPosition *value);
/* Decodes and validates one complete release-aware Join Game/Login body
 * (without its packet ID). All arrays and NBT values are bounded by the public
 * reader limits and the caller may require mc_reader_remaining(reader) == 0. */
bool mc_reader_clientbound_join_game(McReader *reader, int protocol,
    McJoinGamePacket *value);
/* Decodes and validates one complete release-aware Respawn body (without its
 * packet ID). The caller may require mc_reader_remaining(reader) == 0. */
bool mc_reader_clientbound_respawn(McReader *reader, int protocol,
    McClientboundRespawn *value);
/* Decodes the dedicated named-player spawn through 1.20.4 and the generic
 * entity spawn used by later releases. Packet IDs are excluded. */
bool mc_reader_clientbound_entity_spawn(McReader *reader, int protocol,
    McClientboundEntitySpawn *value);
/* Decodes the dedicated living-entity spawn packet present through protocol
 * 758. Later releases use the generic entity-spawn decoder instead. */
bool mc_reader_clientbound_living_entity_spawn(McReader *reader, int protocol,
    McClientboundLivingEntitySpawn *value);
/* Decodes Spawn Object/generic entity spawn independently from the dedicated
 * named-player packet used by historical releases. Packet IDs are excluded. */
bool mc_reader_clientbound_object_spawn(McReader *reader, int protocol,
    McClientboundObjectSpawn *value);
/* Decodes one complete world_particles body across every supported release.
 * Particle-specific payload is validated and returned as a borrowed slice. */
bool mc_reader_clientbound_world_particles(McReader *reader, int protocol,
    McClientboundWorldParticles *value);
/* Decodes one block_action body without its packet ID. Output is published
 * only on success; use mc_reader_finish to require exact body consumption. */
bool mc_reader_clientbound_block_event(McReader *reader, int protocol,
    McClientboundBlockEvent *value);
/* Decodes one complete entity_destroy body and validates its bounded ID list.
 * Protocol 755 carries one uncounted ID; all layouts normalize to a count. */
bool mc_reader_clientbound_remove_entities(McReader *reader, int protocol,
    McClientboundRemoveEntities *value);
bool mc_remove_entities_iterator(const McClientboundRemoveEntities *packet,
    McEntityIdIterator *iterator);
bool mc_entity_id_iterator_next(McEntityIdIterator *iterator,
    int32_t *entity_id);
/* Entity status is stable as i32 entity ID plus one unsigned status byte. */
bool mc_reader_clientbound_entity_status(McReader *reader, int protocol,
    McClientboundEntityStatus *value);
/* Decodes and validates Player Info/Update bodies. Use the iterator to obtain
 * names and normalized fields without allocating. */
bool mc_reader_clientbound_player_info(McReader *reader, int protocol,
    McClientboundPlayerInfo *value);
bool mc_player_info_iterator(const McClientboundPlayerInfo *packet,
    int protocol, McPlayerInfoIterator *iterator);
bool mc_player_info_iterator_next(McPlayerInfoIterator *iterator,
    McPlayerInfoEntry *entry);
/* Decodes the dedicated 1.19.3+ player_remove UUID list. */
bool mc_reader_clientbound_player_remove(McReader *reader, int protocol,
    McClientboundPlayerRemove *value);
bool mc_player_remove_iterator(const McClientboundPlayerRemove *packet,
    McUuidIterator *iterator);
bool mc_uuid_iterator_next(McUuidIterator *iterator, McUuid *profile_id);
/* Decodes the system-delivered chat body selected by the release. It does not
 * interpret component semantics; callers may inspect the borrowed JSON/NBT
 * value with the public primitive readers. */
bool mc_reader_clientbound_system_chat(McReader *reader, int protocol,
    McClientboundSystemChat *value);
/* Decodes the release-aware clientbound update_time body. The clock iterator
 * is available only for the 26.1+ clock-map representation. */
bool mc_reader_clientbound_time_update(McReader *reader, int protocol,
    McTimeUpdatePacket *value);
bool mc_time_update_iterator(const McTimeUpdatePacket *packet,
    McClockUpdateIterator *iterator);
bool mc_time_update_iterator_next(McClockUpdateIterator *iterator,
    McClockUpdate *clock);
/* Decodes the three clientbound relative movement body variants. */
bool mc_reader_clientbound_entity_move(McReader *reader, int protocol,
    McClientboundEntityMovement *value);
bool mc_reader_clientbound_entity_move_look(McReader *reader, int protocol,
    McClientboundEntityMovement *value);
bool mc_reader_clientbound_entity_look(McReader *reader, int protocol,
    McClientboundEntityMovement *value);
/* Decodes one complete clientbound block_change body. Protocols 1.7.x use
 * x:i32/y:u8/z:i32 plus separate block-id/metadata fields; their returned
 * state_id is (block_id << 4) | metadata. 1.8+ returns the wire state ID. */
bool mc_reader_block_change(McReader *reader, int protocol,
    McPosition *position, int32_t *state_id);
bool mc_reader_uuid(McReader *reader, McUuid *value);
/* Reads one item and reports only its id and count (0/0 when empty). From
 * 1.20.5 (766) the item may carry data components; they are validated and
 * consumed. Before that, NBT-bearing and damaged items fail. Use
 * mc_reader_item_stack for the components themselves. */
bool mc_reader_plain_item(McReader *reader, int protocol,
    int32_t *item_id, int32_t *count);
/* Decodes either clientbound set_slot/container_set_slot or the dedicated
 * set_player_inventory body used from 1.21.2. Packet IDs are excluded. */
bool mc_reader_inventory_slot_update(McReader *reader, int protocol,
    bool direct_player_inventory, McInventorySlotUpdate *value);
/* Decodes a complete release-aware open_window/open_screen body. The packet ID
 * is excluded. encoded_title and named_menu_type borrow from reader storage. */
bool mc_reader_container_open(McReader *reader, int protocol,
    McContainerOpen *value);
/* Decodes one release-aware container data body without its packet ID.
 * Output is unchanged on failure; mc_reader_finish enforces exact consumption. */
bool mc_reader_container_data(McReader *reader, int protocol,
    McContainerData *value);
/* Decodes one bounded release-aware window_items/container_set_content body.
 * The packet ID is excluded; callers may require zero bytes remaining. */
bool mc_reader_container_content(McReader *reader, int protocol,
    McContainerContent *value);
/* Reports whether the canonical equipment slot exists in the selected
 * release. Off hand starts in 1.9, body armor in 1.20.5 and saddle in 1.21.5. */
bool mc_entity_equipment_slot_supported(int protocol, McEquipmentSlot slot);
/* Decodes one clientbound entity_equipment/set_equipment body without packet
 * ID. The 1.16+ continuation-bit list is bounded, rejects duplicate slots and
 * is normalized to the canonical slot enum above. From 1.20.5 (766) an item
 * may carry data components (a filled map's map_id, damage, enchantments...):
 * they are validated with the release codec and consumed, only the item id
 * and count are reported. Before 1.20.5 items must be metadata-free. */
bool mc_reader_entity_equipment(McReader *reader, int protocol,
    McEntityEquipment *value);
/* Decodes the one-entry clientbound entity_metadata body used for player
 * hand-use projection. The packet ID is excluded; unexpected index,
 * serializer, missing terminator or a second entry before the terminator is
 * rejected. The caller may require mc_reader_remaining(reader) == 0 to reject
 * bytes following the complete metadata list. */
bool mc_reader_entity_hand_use_metadata(McReader *reader, int protocol,
    McEntityHandUseMetadata *value);
/* Decodes the complete release-aware bodies of the clientbound scoreboard
 * packets, excluding their packet IDs. Legacy score removals are represented
 * by McScoreboardScore.action=1; 1.20.3+ uses McScoreboardReset instead. */
bool mc_reader_scoreboard_objective(McReader *reader, int protocol,
    McScoreboardObjective *value);
bool mc_reader_scoreboard_display(McReader *reader, int protocol,
    McScoreboardDisplay *value);
bool mc_reader_scoreboard_score(McReader *reader, int protocol,
    McScoreboardScore *value);
bool mc_reader_scoreboard_reset(McReader *reader, int protocol,
    McScoreboardReset *value);

/* NBT functions validate the complete encoded value and optionally return a
 * borrowed slice (encoded may be NULL when only validation/skipping matters).
 * Network NBT before 1.20.2 normally has a named root; newer packet schemas
 * often use an anonymous root. mc_reader_nbt_value() starts after the tag type
 * and is useful while walking selected fields in a compound. */
bool mc_reader_nbt_name(McReader *reader, McBytes *name);
bool mc_reader_nbt_value(McReader *reader, McNbtType type, McBytes *encoded);
bool mc_reader_nbt(McReader *reader, bool named_root, McBytes *encoded);


/* MC_GENERATED_PUBLIC_BEGIN */
/* Generated by tools/schema_compiler.py from minecraft-data.
 * Protocol 776; protocol.json sha256 c9daf09fbedf465516b4c08c70d374a13ec1c369df70bf945b1817bb181b68fc.
 * Do not edit inside the generated markers. */

#define MC776_HANDSHAKING_SERVERBOUND_SET_PROTOCOL 0
#define MC776_HANDSHAKING_SERVERBOUND_LEGACY_SERVER_LIST_PING 254
#define MC776_STATUS_SERVERBOUND_PING_START 0
#define MC776_STATUS_SERVERBOUND_PING 1
#define MC776_STATUS_CLIENTBOUND_SERVER_INFO 0
#define MC776_STATUS_CLIENTBOUND_PING 1
#define MC776_LOGIN_SERVERBOUND_LOGIN_START 0
#define MC776_LOGIN_SERVERBOUND_ENCRYPTION_BEGIN 1
#define MC776_LOGIN_SERVERBOUND_LOGIN_PLUGIN_RESPONSE 2
#define MC776_LOGIN_SERVERBOUND_LOGIN_ACKNOWLEDGED 3
#define MC776_LOGIN_SERVERBOUND_COOKIE_RESPONSE 4
#define MC776_LOGIN_CLIENTBOUND_DISCONNECT 0
#define MC776_LOGIN_CLIENTBOUND_ENCRYPTION_BEGIN 1
#define MC776_LOGIN_CLIENTBOUND_SUCCESS 2
#define MC776_LOGIN_CLIENTBOUND_COMPRESS 3
#define MC776_LOGIN_CLIENTBOUND_LOGIN_PLUGIN_REQUEST 4
#define MC776_LOGIN_CLIENTBOUND_COOKIE_REQUEST 5
#define MC776_CONFIGURATION_SERVERBOUND_SETTINGS 0
#define MC776_CONFIGURATION_SERVERBOUND_COOKIE_RESPONSE 1
#define MC776_CONFIGURATION_SERVERBOUND_CUSTOM_PAYLOAD 2
#define MC776_CONFIGURATION_SERVERBOUND_FINISH_CONFIGURATION 3
#define MC776_CONFIGURATION_SERVERBOUND_KEEP_ALIVE 4
#define MC776_CONFIGURATION_SERVERBOUND_PONG 5
#define MC776_CONFIGURATION_SERVERBOUND_RESOURCE_PACK_RECEIVE 6
#define MC776_CONFIGURATION_SERVERBOUND_SELECT_KNOWN_PACKS 7
#define MC776_CONFIGURATION_SERVERBOUND_CUSTOM_CLICK_ACTION 8
#define MC776_CONFIGURATION_SERVERBOUND_ACCEPT_CODE_OF_CONDUCT 9
#define MC776_CONFIGURATION_CLIENTBOUND_COOKIE_REQUEST 0
#define MC776_CONFIGURATION_CLIENTBOUND_CUSTOM_PAYLOAD 1
#define MC776_CONFIGURATION_CLIENTBOUND_DISCONNECT 2
#define MC776_CONFIGURATION_CLIENTBOUND_FINISH_CONFIGURATION 3
#define MC776_CONFIGURATION_CLIENTBOUND_KEEP_ALIVE 4
#define MC776_CONFIGURATION_CLIENTBOUND_PING 5
#define MC776_CONFIGURATION_CLIENTBOUND_RESET_CHAT 6
#define MC776_CONFIGURATION_CLIENTBOUND_REGISTRY_DATA 7
#define MC776_CONFIGURATION_CLIENTBOUND_REMOVE_RESOURCE_PACK 8
#define MC776_CONFIGURATION_CLIENTBOUND_ADD_RESOURCE_PACK 9
#define MC776_CONFIGURATION_CLIENTBOUND_STORE_COOKIE 10
#define MC776_CONFIGURATION_CLIENTBOUND_TRANSFER 11
#define MC776_CONFIGURATION_CLIENTBOUND_FEATURE_FLAGS 12
#define MC776_CONFIGURATION_CLIENTBOUND_TAGS 13
#define MC776_CONFIGURATION_CLIENTBOUND_SELECT_KNOWN_PACKS 14
#define MC776_CONFIGURATION_CLIENTBOUND_CUSTOM_REPORT_DETAILS 15
#define MC776_CONFIGURATION_CLIENTBOUND_SERVER_LINKS 16
#define MC776_CONFIGURATION_CLIENTBOUND_CLEAR_DIALOG 17
#define MC776_CONFIGURATION_CLIENTBOUND_SHOW_DIALOG 18
#define MC776_CONFIGURATION_CLIENTBOUND_CODE_OF_CONDUCT 19
#define MC776_PLAY_SERVERBOUND_TELEPORT_CONFIRM 0
#define MC776_PLAY_SERVERBOUND_ATTACK 1
#define MC776_PLAY_SERVERBOUND_QUERY_BLOCK_NBT 2
#define MC776_PLAY_SERVERBOUND_SELECT_BUNDLE_ITEM 3
#define MC776_PLAY_SERVERBOUND_SET_DIFFICULTY 4
#define MC776_PLAY_SERVERBOUND_CHANGE_GAMEMODE 5
#define MC776_PLAY_SERVERBOUND_MESSAGE_ACKNOWLEDGEMENT 6
#define MC776_PLAY_SERVERBOUND_CHAT_COMMAND 7
#define MC776_PLAY_SERVERBOUND_CHAT_COMMAND_SIGNED 8
#define MC776_PLAY_SERVERBOUND_CHAT_MESSAGE 9
#define MC776_PLAY_SERVERBOUND_CHAT_SESSION_UPDATE 10
#define MC776_PLAY_SERVERBOUND_CHUNK_BATCH_RECEIVED 11
#define MC776_PLAY_SERVERBOUND_CLIENT_COMMAND 12
#define MC776_PLAY_SERVERBOUND_TICK_END 13
#define MC776_PLAY_SERVERBOUND_SETTINGS 14
#define MC776_PLAY_SERVERBOUND_TAB_COMPLETE 15
#define MC776_PLAY_SERVERBOUND_CONFIGURATION_ACKNOWLEDGED 16
#define MC776_PLAY_SERVERBOUND_ENCHANT_ITEM 17
#define MC776_PLAY_SERVERBOUND_WINDOW_CLICK 18
#define MC776_PLAY_SERVERBOUND_CLOSE_WINDOW 19
#define MC776_PLAY_SERVERBOUND_SET_SLOT_STATE 20
#define MC776_PLAY_SERVERBOUND_COOKIE_RESPONSE 21
#define MC776_PLAY_SERVERBOUND_CUSTOM_PAYLOAD 22
#define MC776_PLAY_SERVERBOUND_DEBUG_SUBSCRIPTION_REQUEST 23
#define MC776_PLAY_SERVERBOUND_EDIT_BOOK 24
#define MC776_PLAY_SERVERBOUND_QUERY_ENTITY_NBT 25
#define MC776_PLAY_SERVERBOUND_USE_ENTITY 26
#define MC776_PLAY_SERVERBOUND_GENERATE_STRUCTURE 27
#define MC776_PLAY_SERVERBOUND_KEEP_ALIVE 28
#define MC776_PLAY_SERVERBOUND_LOCK_DIFFICULTY 29
#define MC776_PLAY_SERVERBOUND_POSITION 30
#define MC776_PLAY_SERVERBOUND_POSITION_LOOK 31
#define MC776_PLAY_SERVERBOUND_LOOK 32
#define MC776_PLAY_SERVERBOUND_FLYING 33
#define MC776_PLAY_SERVERBOUND_VEHICLE_MOVE 34
#define MC776_PLAY_SERVERBOUND_STEER_BOAT 35
#define MC776_PLAY_SERVERBOUND_PICK_ITEM_FROM_BLOCK 36
#define MC776_PLAY_SERVERBOUND_PICK_ITEM_FROM_ENTITY 37
#define MC776_PLAY_SERVERBOUND_PING_REQUEST 38
#define MC776_PLAY_SERVERBOUND_CRAFT_RECIPE_REQUEST 39
#define MC776_PLAY_SERVERBOUND_ABILITIES 40
#define MC776_PLAY_SERVERBOUND_BLOCK_DIG 41
#define MC776_PLAY_SERVERBOUND_ENTITY_ACTION 42
#define MC776_PLAY_SERVERBOUND_PLAYER_INPUT 43
#define MC776_PLAY_SERVERBOUND_PLAYER_LOADED 44
#define MC776_PLAY_SERVERBOUND_PONG 45
#define MC776_PLAY_SERVERBOUND_RECIPE_BOOK 46
#define MC776_PLAY_SERVERBOUND_DISPLAYED_RECIPE 47
#define MC776_PLAY_SERVERBOUND_NAME_ITEM 48
#define MC776_PLAY_SERVERBOUND_RESOURCE_PACK_RECEIVE 49
#define MC776_PLAY_SERVERBOUND_ADVANCEMENT_TAB 50
#define MC776_PLAY_SERVERBOUND_SELECT_TRADE 51
#define MC776_PLAY_SERVERBOUND_SET_BEACON_EFFECT 52
#define MC776_PLAY_SERVERBOUND_HELD_ITEM_SLOT 53
#define MC776_PLAY_SERVERBOUND_UPDATE_COMMAND_BLOCK 54
#define MC776_PLAY_SERVERBOUND_UPDATE_COMMAND_BLOCK_MINECART 55
#define MC776_PLAY_SERVERBOUND_SET_CREATIVE_SLOT 56
#define MC776_PLAY_SERVERBOUND_SET_GAME_RULE 57
#define MC776_PLAY_SERVERBOUND_UPDATE_JIGSAW_BLOCK 58
#define MC776_PLAY_SERVERBOUND_UPDATE_STRUCTURE_BLOCK 59
#define MC776_PLAY_SERVERBOUND_SET_TEST_BLOCK 60
#define MC776_PLAY_SERVERBOUND_UPDATE_SIGN 61
#define MC776_PLAY_SERVERBOUND_SPECTATOR_ACTION 62
#define MC776_PLAY_SERVERBOUND_ARM_ANIMATION 63
#define MC776_PLAY_SERVERBOUND_SPECTATE 64
#define MC776_PLAY_SERVERBOUND_TEST_INSTANCE_BLOCK_ACTION 65
#define MC776_PLAY_SERVERBOUND_BLOCK_PLACE 66
#define MC776_PLAY_SERVERBOUND_USE_ITEM 67
#define MC776_PLAY_SERVERBOUND_CUSTOM_CLICK_ACTION 68
#define MC776_PLAY_CLIENTBOUND_BUNDLE_DELIMITER 0
#define MC776_PLAY_CLIENTBOUND_SPAWN_ENTITY 1
#define MC776_PLAY_CLIENTBOUND_ANIMATION 2
#define MC776_PLAY_CLIENTBOUND_STATISTICS 3
#define MC776_PLAY_CLIENTBOUND_ACKNOWLEDGE_PLAYER_DIGGING 4
#define MC776_PLAY_CLIENTBOUND_BLOCK_BREAK_ANIMATION 5
#define MC776_PLAY_CLIENTBOUND_TILE_ENTITY_DATA 6
#define MC776_PLAY_CLIENTBOUND_BLOCK_ACTION 7
#define MC776_PLAY_CLIENTBOUND_BLOCK_CHANGE 8
#define MC776_PLAY_CLIENTBOUND_BOSS_BAR 9
#define MC776_PLAY_CLIENTBOUND_DIFFICULTY 10
#define MC776_PLAY_CLIENTBOUND_CHUNK_BATCH_FINISHED 11
#define MC776_PLAY_CLIENTBOUND_CHUNK_BATCH_START 12
#define MC776_PLAY_CLIENTBOUND_CHUNK_BIOMES 13
#define MC776_PLAY_CLIENTBOUND_CLEAR_TITLES 14
#define MC776_PLAY_CLIENTBOUND_TAB_COMPLETE 15
#define MC776_PLAY_CLIENTBOUND_DECLARE_COMMANDS 16
#define MC776_PLAY_CLIENTBOUND_CLOSE_WINDOW 17
#define MC776_PLAY_CLIENTBOUND_WINDOW_ITEMS 18
#define MC776_PLAY_CLIENTBOUND_CRAFT_PROGRESS_BAR 19
#define MC776_PLAY_CLIENTBOUND_SET_SLOT 20
#define MC776_PLAY_CLIENTBOUND_COOKIE_REQUEST 21
#define MC776_PLAY_CLIENTBOUND_SET_COOLDOWN 22
#define MC776_PLAY_CLIENTBOUND_CHAT_SUGGESTIONS 23
#define MC776_PLAY_CLIENTBOUND_CUSTOM_PAYLOAD 24
#define MC776_PLAY_CLIENTBOUND_DAMAGE_EVENT 25
#define MC776_PLAY_CLIENTBOUND_DEBUG_BLOCK_VALUE 26
#define MC776_PLAY_CLIENTBOUND_DEBUG_CHUNK_VALUE 27
#define MC776_PLAY_CLIENTBOUND_DEBUG_ENTITY_VALUE 28
#define MC776_PLAY_CLIENTBOUND_DEBUG_EVENT 29
#define MC776_PLAY_CLIENTBOUND_DEBUG_SAMPLE 30
#define MC776_PLAY_CLIENTBOUND_HIDE_MESSAGE 31
#define MC776_PLAY_CLIENTBOUND_KICK_DISCONNECT 32
#define MC776_PLAY_CLIENTBOUND_PROFILELESS_CHAT 33
#define MC776_PLAY_CLIENTBOUND_ENTITY_STATUS 34
#define MC776_PLAY_CLIENTBOUND_SYNC_ENTITY_POSITION 35
#define MC776_PLAY_CLIENTBOUND_EXPLOSION 36
#define MC776_PLAY_CLIENTBOUND_UNLOAD_CHUNK 37
#define MC776_PLAY_CLIENTBOUND_GAME_STATE_CHANGE 38
#define MC776_PLAY_CLIENTBOUND_GAME_RULE_VALUES 39
#define MC776_PLAY_CLIENTBOUND_GAME_TEST_HIGHLIGHT_POS 40
#define MC776_PLAY_CLIENTBOUND_OPEN_HORSE_WINDOW 41
#define MC776_PLAY_CLIENTBOUND_HURT_ANIMATION 42
#define MC776_PLAY_CLIENTBOUND_INITIALIZE_WORLD_BORDER 43
#define MC776_PLAY_CLIENTBOUND_KEEP_ALIVE 44
#define MC776_PLAY_CLIENTBOUND_MAP_CHUNK 45
#define MC776_PLAY_CLIENTBOUND_WORLD_EVENT 46
#define MC776_PLAY_CLIENTBOUND_WORLD_PARTICLES 47
#define MC776_PLAY_CLIENTBOUND_UPDATE_LIGHT 48
#define MC776_PLAY_CLIENTBOUND_LOGIN 49
#define MC776_PLAY_CLIENTBOUND_LOW_DISK_SPACE_WARNING 50
#define MC776_PLAY_CLIENTBOUND_MAP 51
#define MC776_PLAY_CLIENTBOUND_TRADE_LIST 52
#define MC776_PLAY_CLIENTBOUND_REL_ENTITY_MOVE 53
#define MC776_PLAY_CLIENTBOUND_ENTITY_MOVE_LOOK 54
#define MC776_PLAY_CLIENTBOUND_MOVE_MINECART 55
#define MC776_PLAY_CLIENTBOUND_ENTITY_LOOK 56
#define MC776_PLAY_CLIENTBOUND_VEHICLE_MOVE 57
#define MC776_PLAY_CLIENTBOUND_OPEN_BOOK 58
#define MC776_PLAY_CLIENTBOUND_OPEN_WINDOW 59
#define MC776_PLAY_CLIENTBOUND_OPEN_SIGN_ENTITY 60
#define MC776_PLAY_CLIENTBOUND_PING 61
#define MC776_PLAY_CLIENTBOUND_PING_RESPONSE 62
#define MC776_PLAY_CLIENTBOUND_CRAFT_RECIPE_RESPONSE 63
#define MC776_PLAY_CLIENTBOUND_ABILITIES 64
#define MC776_PLAY_CLIENTBOUND_PLAYER_CHAT 65
#define MC776_PLAY_CLIENTBOUND_END_COMBAT_EVENT 66
#define MC776_PLAY_CLIENTBOUND_ENTER_COMBAT_EVENT 67
#define MC776_PLAY_CLIENTBOUND_DEATH_COMBAT_EVENT 68
#define MC776_PLAY_CLIENTBOUND_PLAYER_REMOVE 69
#define MC776_PLAY_CLIENTBOUND_PLAYER_INFO 70
#define MC776_PLAY_CLIENTBOUND_FACE_PLAYER 71
#define MC776_PLAY_CLIENTBOUND_POSITION 72
#define MC776_PLAY_CLIENTBOUND_PLAYER_ROTATION 73
#define MC776_PLAY_CLIENTBOUND_RECIPE_BOOK_ADD 74
#define MC776_PLAY_CLIENTBOUND_RECIPE_BOOK_REMOVE 75
#define MC776_PLAY_CLIENTBOUND_RECIPE_BOOK_SETTINGS 76
#define MC776_PLAY_CLIENTBOUND_ENTITY_DESTROY 77
#define MC776_PLAY_CLIENTBOUND_REMOVE_ENTITY_EFFECT 78
#define MC776_PLAY_CLIENTBOUND_RESET_SCORE 79
#define MC776_PLAY_CLIENTBOUND_REMOVE_RESOURCE_PACK 80
#define MC776_PLAY_CLIENTBOUND_ADD_RESOURCE_PACK 81
#define MC776_PLAY_CLIENTBOUND_RESPAWN 82
#define MC776_PLAY_CLIENTBOUND_ENTITY_HEAD_ROTATION 83
#define MC776_PLAY_CLIENTBOUND_MULTI_BLOCK_CHANGE 84
#define MC776_PLAY_CLIENTBOUND_SELECT_ADVANCEMENT_TAB 85
#define MC776_PLAY_CLIENTBOUND_SERVER_DATA 86
#define MC776_PLAY_CLIENTBOUND_ACTION_BAR 87
#define MC776_PLAY_CLIENTBOUND_WORLD_BORDER_CENTER 88
#define MC776_PLAY_CLIENTBOUND_WORLD_BORDER_LERP_SIZE 89
#define MC776_PLAY_CLIENTBOUND_WORLD_BORDER_SIZE 90
#define MC776_PLAY_CLIENTBOUND_WORLD_BORDER_WARNING_DELAY 91
#define MC776_PLAY_CLIENTBOUND_WORLD_BORDER_WARNING_REACH 92
#define MC776_PLAY_CLIENTBOUND_CAMERA 93
#define MC776_PLAY_CLIENTBOUND_UPDATE_VIEW_POSITION 94
#define MC776_PLAY_CLIENTBOUND_UPDATE_VIEW_DISTANCE 95
#define MC776_PLAY_CLIENTBOUND_SET_CURSOR_ITEM 96
#define MC776_PLAY_CLIENTBOUND_SPAWN_POSITION 97
#define MC776_PLAY_CLIENTBOUND_SCOREBOARD_DISPLAY_OBJECTIVE 98
#define MC776_PLAY_CLIENTBOUND_ENTITY_METADATA 99
#define MC776_PLAY_CLIENTBOUND_ATTACH_ENTITY 100
#define MC776_PLAY_CLIENTBOUND_ENTITY_VELOCITY 101
#define MC776_PLAY_CLIENTBOUND_ENTITY_EQUIPMENT 102
#define MC776_PLAY_CLIENTBOUND_EXPERIENCE 103
#define MC776_PLAY_CLIENTBOUND_UPDATE_HEALTH 104
#define MC776_PLAY_CLIENTBOUND_HELD_ITEM_SLOT 105
#define MC776_PLAY_CLIENTBOUND_SCOREBOARD_OBJECTIVE 106
#define MC776_PLAY_CLIENTBOUND_SET_PASSENGERS 107
#define MC776_PLAY_CLIENTBOUND_SET_PLAYER_INVENTORY 108
#define MC776_PLAY_CLIENTBOUND_TEAMS 109
#define MC776_PLAY_CLIENTBOUND_SCOREBOARD_SCORE 110
#define MC776_PLAY_CLIENTBOUND_SIMULATION_DISTANCE 111
#define MC776_PLAY_CLIENTBOUND_SET_TITLE_SUBTITLE 112
#define MC776_PLAY_CLIENTBOUND_UPDATE_TIME 113
#define MC776_PLAY_CLIENTBOUND_SET_TITLE_TEXT 114
#define MC776_PLAY_CLIENTBOUND_SET_TITLE_TIME 115
#define MC776_PLAY_CLIENTBOUND_ENTITY_SOUND_EFFECT 116
#define MC776_PLAY_CLIENTBOUND_SOUND_EFFECT 117
#define MC776_PLAY_CLIENTBOUND_START_CONFIGURATION 118
#define MC776_PLAY_CLIENTBOUND_STOP_SOUND 119
#define MC776_PLAY_CLIENTBOUND_STORE_COOKIE 120
#define MC776_PLAY_CLIENTBOUND_SYSTEM_CHAT 121
#define MC776_PLAY_CLIENTBOUND_PLAYERLIST_HEADER 122
#define MC776_PLAY_CLIENTBOUND_NBT_QUERY_RESPONSE 123
#define MC776_PLAY_CLIENTBOUND_COLLECT 124
#define MC776_PLAY_CLIENTBOUND_ENTITY_TELEPORT 125
#define MC776_PLAY_CLIENTBOUND_TEST_INSTANCE_BLOCK_STATUS 126
#define MC776_PLAY_CLIENTBOUND_SET_TICKING_STATE 127
#define MC776_PLAY_CLIENTBOUND_STEP_TICK 128
#define MC776_PLAY_CLIENTBOUND_TRANSFER 129
#define MC776_PLAY_CLIENTBOUND_ADVANCEMENTS 130
#define MC776_PLAY_CLIENTBOUND_ENTITY_UPDATE_ATTRIBUTES 131
#define MC776_PLAY_CLIENTBOUND_ENTITY_EFFECT 132
#define MC776_PLAY_CLIENTBOUND_DECLARE_RECIPES 133
#define MC776_PLAY_CLIENTBOUND_TAGS 134
#define MC776_PLAY_CLIENTBOUND_SET_PROJECTILE_POWER 135
#define MC776_PLAY_CLIENTBOUND_CUSTOM_REPORT_DETAILS 136
#define MC776_PLAY_CLIENTBOUND_SERVER_LINKS 137
#define MC776_PLAY_CLIENTBOUND_TRACKED_WAYPOINT 138
#define MC776_PLAY_CLIENTBOUND_CLEAR_DIALOG 139
#define MC776_PLAY_CLIENTBOUND_SHOW_DIALOG 140

typedef struct Mc776PlayServerboundUseItem {
    int32_t hand;
    int32_t sequence;
    struct {
        float x;
        float y;
    } rotation;
} Mc776PlayServerboundUseItem;

bool mc776_play_serverbound_use_item_encode(McPacket *packet, const Mc776PlayServerboundUseItem *value);
bool mc776_play_serverbound_use_item_decode(McReader *reader, Mc776PlayServerboundUseItem *value);

typedef struct Mc776PlayServerboundBlockDig {
    int32_t status;
    McPosition location;
    int8_t face;
    int32_t sequence;
} Mc776PlayServerboundBlockDig;

bool mc776_play_serverbound_block_dig_encode(McPacket *packet, const Mc776PlayServerboundBlockDig *value);
bool mc776_play_serverbound_block_dig_decode(McReader *reader, Mc776PlayServerboundBlockDig *value);
/* MC_GENERATED_PUBLIC_END */


/* ===================================================== * INCREMENTAL STREAM FRAMING
 * ============================================================ */

typedef struct {
    size_t max_frame_size;
    size_t max_decompressed_size;
    size_t max_buffered_size;
    size_t max_output_size;
    McDecodeMode mode;
} McStreamDecoderConfig;

typedef struct {
    int32_t packet_id;
    McBytes payload;
    bool compressed;
} McDecodedFrame;

/* Static catalogs and pure readers are thread-safe. An McStreamDecoder is
 * single-owner unless the caller provides external synchronization. Frame
 * payloads borrow decoder storage and remain valid only until the next feed,
 * reset or destroy call. */
void mc_stream_decoder_config_init(McStreamDecoderConfig *config);
McStreamDecoder *mc_stream_decoder_create(
    const McStreamDecoderConfig *config, McError *error);
void mc_stream_decoder_destroy(McStreamDecoder *decoder);
/* Reset discards partial input, retained output and the compression setting. */
void mc_stream_decoder_reset(McStreamDecoder *decoder);
/* Compression may change only between frames; -1 disables it and values >= 0
 * enable the Minecraft compression envelope at the supplied threshold. */
int mc_stream_decoder_set_compression(McStreamDecoder *decoder, int threshold,
    McError *error);
/* Appends one arbitrary TCP chunk and extracts up to frame_capacity complete
 * frames. Complete excess frames remain buffered and can be drained by a
 * later zero-size feed. A successful partial feed returns zero frames. */
int mc_stream_decoder_feed(McStreamDecoder *decoder, const void *data,
    size_t size, McDecodedFrame *frames, size_t frame_capacity,
    size_t *frame_count, McError *error);
/* Call at EOF. It fails with MC_ERROR_PARTIAL_INPUT when buffered bytes do not
 * form a complete frame; complete buffered frames must first be drained. */
int mc_stream_decoder_finish(McStreamDecoder *decoder, McError *error);
/* Observability helpers for tests and capacity monitoring. Retained size is
 * buffer capacity plus decompression/output capacity, not live payload size. */
size_t mc_stream_decoder_buffered_size(const McStreamDecoder *decoder);
size_t mc_stream_decoder_retained_size(const McStreamDecoder *decoder);


/* ===================================================== * AUTH / UUID HELPERS
 * ============================================================ */

/* Parse accepts canonical dashed UUIDs and compact 32-hex-digit UUIDs. Format
 * writes lowercase canonical text and always needs MC_UUID_STRING_SIZE bytes. */
bool mc_uuid_parse(const char *text, McUuid *uuid);
void mc_uuid_format(const McUuid *uuid, char text[MC_UUID_STRING_SIZE]);
bool mc_offline_uuid(const char *username, McUuid *uuid);


/* ===================================================== * CLIENT LIFECYCLE
 * ============================================================ */

/* Creation validates the protocol but opens no socket. The callbacks and
 * userdata pointer are borrowed until destroy; their targets must therefore
 * outlive the client. Errors are written only when error is non-NULL and
 * error_size is non-zero. */
McClient *mc_client_create(int protocol, const McCallbacks *callbacks,
    void *userdata, char *error, size_t error_size);
void mc_client_destroy(McClient *client);

/* Selects the numeric IPv4 or IPv6 source address used by subsequent outbound
 * connects. This is useful for multi-source load and admission tests without
 * exposing the socket descriptor. It must be configured before connecting;
 * port selection remains owned by the operating system. */
int mc_client_set_local_address(McClient *client, const char *address,
    char *error, size_t error_size);

/* A raw server validates the initial handshake and returns a normal McClient
 * representing the accepted peer. Named sends on that object resolve the
 * clientbound catalog; received callbacks contain serverbound packet IDs. */
McServer *mc_server_create(const char *bind_host, uint16_t port, int backlog,
    char *error, size_t error_size);
void mc_server_destroy(McServer *server);
uint16_t mc_server_port(const McServer *server);
int mc_server_accept(McServer *server, unsigned int timeout_ms,
    const McCallbacks *callbacks, void *userdata, McClient **accepted,
    McHandshake *handshake, char *error, size_t error_size);

/* Opens TCP, sends the handshake and stops in LOGIN or STATUS without sending
 * a Login Start/Status Request. This is the entry point for custom login,
 * authentication and protocol probing. */
int mc_client_open(McClient *client, const char *host, uint16_t port,
    McState next_state, char *error, size_t error_size);

/* Performs an offline-mode login and returns only after PLAY is reached,
 * including the CONFIGURATION exchange required by modern versions. */
int mc_client_connect(McClient *client, const char *host, uint16_t port,
    const char *username, char *error, size_t error_size);
/* Performs the same complete offline login while preserving a caller-owned
 * profile UUID on releases that carry one. configuration_information may be
 * NULL to use the conservative defaults used by mc_client_connect(). */
int mc_client_connect_profile(McClient *client, const char *host, uint16_t port,
    const char *username, const McUuid *profile_id,
    const McClientInformation *configuration_information,
    char *error, size_t error_size);

/* Performs the server-list status handshake, copies the response JSON with a
 * terminating NUL and verifies a ping/pong nonce. timeout_ms applies to each
 * response packet; port=0 selects MC_DEFAULT_PORT. */
int mc_status_ping(int protocol, const char *host, uint16_t port,
    unsigned int timeout_ms, char *json, size_t json_capacity,
    McStatus *status, char *error, size_t error_size);
/* Equivalent status exchange with a caller-selected i64 ping nonce. Useful
 * for exact black-box contracts that must prove the echoed value itself. */
int mc_status_ping_nonce(int protocol, const char *host, uint16_t port,
    unsigned int timeout_ms, int64_t nonce, char *json, size_t json_capacity,
    McStatus *status, char *error, size_t error_size);

/* Sends one serverbound body. The library adds the packet ID, framing and the
 * negotiated compression envelope. The numeric form is useful for generated
 * or application-specific packets; the named form resolves the ID in the
 * client's current protocol state. */
int mc_client_send(McClient *client, int32_t packet_id,
    const void *payload, size_t payload_size, char *error, size_t error_size);
int mc_client_send_named(McClient *client, const char *packet_name,
    const void *payload, size_t payload_size, char *error, size_t error_size);
/* Sends one offline command using the correct legacy, signed-chat-era or
 * modern unsigned command packet. The command may include one leading slash. */
int mc_client_send_command(McClient *client, const char *command,
    char *error, size_t error_size);
/* The brand the client announces to the server (BrandPayload on
 * minecraft:brand, MC|Brand before 1.13). Mojang's client sends "vanilla"
 * right after login_acknowledged, followed by its Client Information, and
 * mc_client_connect() sends both in that order on every protocol with a
 * CONFIGURATION state. On older protocols Mojang's client sends them when it
 * joins: call mc_client_send_client_information() and mc_client_send_brand()
 * after the login. mc_client_set_brand() takes 1..MC_CLIENT_BRAND_MAX bytes
 * and must run before the connect; NULL restores MC_CLIENT_DEFAULT_BRAND.
 * Both return 0, or -1 on a brand out of range or a client not in PLAY or
 * CONFIGURATION. */
#define MC_CLIENT_DEFAULT_BRAND "mcprotocol.c"
#define MC_CLIENT_BRAND_MAX 64
int mc_client_set_brand(McClient *client, const char *brand);
int mc_client_send_brand(McClient *client, char *error, size_t error_size);
/* Sends Client Information in the client's current PLAY or CONFIGURATION
 * state. mc_client_connect() already sends a conservative default right
 * after login_acknowledged while completing modern CONFIGURATION. */
int mc_client_send_client_information(McClient *client,
    const McClientInformation *information, char *error, size_t error_size);
/* Sends one release-aware player command while in PLAY. */
int mc_client_send_entity_action(McClient *client,
    const McEntityAction *action, char *error, size_t error_size);
/* Sends one 1.21.2+ Player Input bitset while in PLAY. */
int mc_client_send_player_input(McClient *client, uint8_t flags,
    char *error, size_t error_size);
/* Sends one release-aware arm swing while in PLAY. */
int mc_client_swing_arm(McClient *client, int32_t entity_id, int32_t hand,
    char *error, size_t error_size);
/* Sends one release-aware player position/look update while in PLAY. */
int mc_client_send_player_position(McClient *client,
    const McPlayerPosition *position, char *error, size_t error_size);
/* Sends the serverbound abilities state while the client is in PLAY. */
int mc_client_send_player_abilities(McClient *client,
    const McPlayerAbilities *abilities, char *error, size_t error_size);
/* Sends one release-aware block_dig action while the client is in PLAY. */
int mc_client_dig_block(McClient *client, const McBlockDig *dig,
    char *error, size_t error_size);
/* Sends one release-aware block placement while the client is in PLAY. */
int mc_client_place_block(McClient *client, const McBlockPlace *place,
    char *error, size_t error_size);
/* Uses the held item without targeting a block while in PLAY. */
int mc_client_use_item(McClient *client, const McUseItem *use,
    char *error, size_t error_size);
/* Closes one inventory menu while the client is in PLAY. */
int mc_client_close_window(McClient *client, int32_t window_id,
    char *error, size_t error_size);
/* Writes one metadata-free stack into a creative player-inventory slot. */
int mc_client_set_creative_slot(McClient *client, int16_t slot,
    int32_t item_id, int32_t count, char *error, size_t error_size);
/* Sends the damage-aware creative mutation described by
 * mc_packet_set_creative_slot_damage(). */
int mc_client_set_creative_slot_damage(McClient *client, int16_t slot,
    int32_t item_id, int32_t count, int32_t damage,
    char *error, size_t error_size);
/* Selects one of the nine player hotbar slots while in PLAY. */
int mc_client_select_hotbar_slot(McClient *client, int16_t slot,
    char *error, size_t error_size);
/* Sends a release-aware inventory click while in PLAY. */
int mc_client_click_window(McClient *client, const McWindowClick *click,
    char *error, size_t error_size);
/* Activates one button/recipe in the current container menu. */
int mc_client_click_container_button(McClient *client,
    int32_t window_id, int32_t button_id, char *error, size_t error_size);
/* Sends one primary entity attack while the client is in PLAY. */
int mc_client_attack_entity(McClient *client, int32_t entity_id,
    char *error, size_t error_size);
/* Requests respawn through the release-aware client_command packet. */
int mc_client_request_respawn(McClient *client,
    char *error, size_t error_size);
/* Encodes every packet with the current compression settings and writes the
 * resulting frames contiguously. This preserves packet order while avoiding a
 * send syscall per packet. A zero-length batch is a successful no-op. */
int mc_client_send_batch(McClient *client, const McOutboundPacket *packets,
    size_t count, char *error, size_t error_size);

/* Poll processes at most one inbound packet: 1 means a packet was processed,
 * 0 is a timeout or requested stop, and -1 is an error. timeout_ms bounds the
 * whole call. The bytes that have arrived are taken into the client's buffer;
 * a packet that is not whole yet (a frame split across TCP segments, as the
 * chunk bursts of a remote server are) is neither waited for past the timeout
 * nor lost: a later poll processes it. A poll with timeout 0 therefore never
 * waits for the network, whatever is in flight. Run repeats that work until
 * disconnect is requested. */
int mc_client_poll(McClient *client, unsigned int timeout_ms,
    char *error, size_t error_size);
int mc_client_run(McClient *client, char *error, size_t error_size);
/* Wait checks socket readability without consuming a packet: 1 says that
 * bytes are waiting or a whole packet is buffered, not that the next poll
 * returns a packet (the bytes may be a part of one). */
int mc_client_wait(McClient *client, unsigned int timeout_ms,
    char *error, size_t error_size);
/* Half-closes outbound traffic, then observes peer EOF without consuming
 * application packets. wait_closed returns 1 for EOF, 0 for timeout or
 * pending unread data, and -1 for invalid state or socket failure. */
int mc_client_shutdown_write(McClient *client,
    char *error, size_t error_size);
int mc_client_wait_closed(McClient *client, unsigned int timeout_ms,
    char *error, size_t error_size);
void mc_client_disconnect(McClient *client);

/* Transfer support (ClientPacketListener.handleTransfer): when the server
 * sends a transfer packet the library stores the target, answers nothing
 * (the server closes the connection), marks the next handshake with the
 * TRANSFER intent (3) and disconnects. The application reconnects to the
 * target with mc_client_open while the McClient (and its cookie jar) lives
 * on. mc_client_transfer_clear drops the pending target once handled. */
bool mc_client_transfer_pending(const McClient *client);
int mc_client_transfer_target(const McClient *client, char *host,
    size_t host_size, uint16_t *port);
void mc_client_transfer_clear(McClient *client);


/* ===================================================== * NETWORK BACKENDS / CLIENT INSPECTION
 * ============================================================ */

/* Set the backend before connect. MC_BACKEND_NONE preserves automatic native
 * selection; an unavailable explicit backend is rejected instead of silently
 * changing the caller's requested execution model. */
int mc_client_set_backend(McClient *client, McBackend backend,
    char *error, size_t error_size);
/* Automatic replies are enabled by default. Set a subset (or zero for a raw
 * protocol client) before connect when the application owns those packets. */
int mc_client_set_automatic_replies(McClient *client, uint32_t replies,
    char *error, size_t error_size);
/* Raw sessions may update protocol state and compression after the matching
 * server packet. Stream transforms are normally installed immediately after
 * sending Encryption Response. Passing NULL removes both transforms. */
int mc_client_set_state(McClient *client, McState state,
    char *error, size_t error_size);
int mc_client_set_compression(McClient *client, int threshold,
    char *error, size_t error_size);
/* Sets the longest time a partially received frame may go without a new byte
 * (30000 ms by default): past it the connection is closed with "Timeout
 * durante la ricezione del frame". The reads of connect, login and
 * configuration wait that long; mc_client_poll keeps its own timeout and
 * notices this one across calls, and in the middle of a long one. An idle
 * connection, with no frame held in part, is not affected. */
int mc_client_set_read_timeout(McClient *client, unsigned int timeout_ms,
    char *error, size_t error_size);
int mc_client_set_stream_transforms(McClient *client,
    const McStreamTransforms *transforms, char *error, size_t error_size);
/* Online-mode login for mc_client_connect, mc_client_connect_profile and a
 * session's connect and transfers: the handler answers the server's
 * Encryption Request (see McEncryptionHandler), and profile_id, when not
 * NULL, replaces the offline UUID mc_client_connect derives from the
 * username (the account's profile). Set before connecting; the setting
 * stays for later connections of this client. A NULL handler removes both:
 * an Encryption Request then fails the login, as before. */
int mc_client_set_encryption_handler(McClient *client,
    McEncryptionHandler handler, void *userdata, const McUuid *profile_id,
    char *error, size_t error_size);
const char *mc_backend_name(McBackend backend);

/* Inspection functions do not transfer ownership. Traffic counters include
 * Minecraft framing bytes and are cumulative for the client object. */
int mc_client_protocol(const McClient *client);
McState mc_client_state(const McClient *client);
McBackend mc_client_backend(const McClient *client);
void mc_client_traffic(const McClient *client, McTraffic *traffic);

/* ===================================================== * MEDIUM LEVEL - protocol 777 (26.3)
 *
 * A bit-exact port of the vanilla 26.3 local player physics (LocalPlayer ->
 * Player -> LivingEntity -> Entity, VoxelShape collision, fluids) over a
 * world owned by the library. This section speaks exactly one protocol,
 * MC_MEDIUM_PROTOCOL. The 1.8.8 player physics (protocol 47) have their own
 * section further down; every other release stays LOW only.
 *
 * Bit-exact results need IEEE binary32/binary64 arithmetic without excess
 * precision or contraction, so MEDIUM exists only when FLT_EVAL_METHOD == 0
 * and the compiler is not in fast-math mode. Elsewhere (32-bit x87 builds,
 * -ffast-math) MC_MEDIUM_AVAILABLE is 0, the declarations below are absent
 * and the LOW level builds unchanged. Define MC_DISABLE_MEDIUM to leave
 * MEDIUM out on purpose, or MC_REQUIRE_MEDIUM to make its absence a build
 * error.
 *
 * Contraction of a * b + c into a fused multiply-add cannot be seen by the
 * preprocessor. api.c turns it off with pragmas, but clang ignores them
 * under -ffp-contract=fast, and GCC contracts under -ffp-contract=fast or
 * in GNU modes. So every MEDIUM constructor first runs a runtime probe
 * (mc_medium_build_error) and refuses with MC_ERROR_FP_CONTRACTION when the
 * build contracts. Compile api.c with -ffp-contract=off to be safe.
 * ============================================================ */

#if !defined(MC_DISABLE_MEDIUM) && defined(FLT_EVAL_METHOD) \
    && FLT_EVAL_METHOD == 0 && !defined(__FAST_MATH__) \
    && !(defined(__FINITE_MATH_ONLY__) && __FINITE_MATH_ONLY__ != 0)
#define MC_MEDIUM_AVAILABLE 1
#else
#define MC_MEDIUM_AVAILABLE 0
#endif

#if defined(MC_REQUIRE_MEDIUM) && !MC_MEDIUM_AVAILABLE
#error "MC_REQUIRE_MEDIUM: MEDIUM needs FLT_EVAL_METHOD == 0 and no fast-math"
#endif

#if MC_MEDIUM_AVAILABLE

#define MC_MEDIUM_PROTOCOL 777

typedef struct McWorld McWorld;
typedef struct McLocalPlayer McLocalPlayer;
typedef struct McSession McSession;

/* Keys held during one client tick (LocalPlayer level, KeyboardInput):
 * forward/backward/left/right are the movement keys, jump the jump key,
 * shift the sneak key and sprint the sprint key. yaw and pitch are the
 * rotation the camera applies before the tick, in degrees. use is the use
 * key (right mouse button): pressing it is a click, holding it repeats the
 * use every 4 ticks and keeps an item in use (shield, trident) until it is
 * released. The use key acts on the held item as if no block or entity were
 * targeted. */
typedef struct {
    bool forward, backward, left, right, jump, shift, sprint;
    float yaw, pitch;
    bool use;
    /* attack is the attack key (left mouse button): pressing it is a click
     * (Minecraft.startAttack: starts breaking the targeted block), holding
     * it keeps breaking (Minecraft.continueAttack). It needs the inventory
     * attached to the player (mc_inventory_create); without one a held attack
     * key fails with MC_ERROR_INVALID_STATE. */
    bool attack;
} McPlayerInput;

/* Direct Player-level input (the O1 oracle level): the values LivingEntity
 * reads as xxa/zza/jumping, plus the sprint and shift-key-down flags. */
typedef struct {
    float xxa, zza;
    bool jumping, sprinting, shift_key_down;
    float yaw, pitch;
} McPlayerMoveInput;

#define MC_PLAYER_FLAG_ON_GROUND (1U << 0)
#define MC_PLAYER_FLAG_HORIZONTAL_COLLISION (1U << 1)
#define MC_PLAYER_FLAG_VERTICAL_COLLISION (1U << 2)
#define MC_PLAYER_FLAG_MINOR_HORIZONTAL_COLLISION (1U << 3)
#define MC_PLAYER_FLAG_SPRINTING (1U << 4)
#define MC_PLAYER_FLAG_CROUCHING (1U << 5)
#define MC_PLAYER_FLAG_SWIMMING (1U << 6)
#define MC_PLAYER_FLAG_FALL_FLYING (1U << 7)
#define MC_PLAYER_FLAG_IN_WATER (1U << 8)
#define MC_PLAYER_FLAG_IN_LAVA (1U << 9)
#define MC_PLAYER_FLAG_UNDER_WATER (1U << 10)
#define MC_PLAYER_FLAG_FLYING (1U << 11)

/* Mojang Pose ordinals (net.minecraft.world.entity.Pose). */
#define MC_POSE_STANDING 0
#define MC_POSE_FALL_FLYING 1
#define MC_POSE_SLEEPING 2
#define MC_POSE_SWIMMING 3
#define MC_POSE_SPIN_ATTACK 4
#define MC_POSE_CROUCHING 5
#define MC_POSE_DYING 7

/* Abilities flags, as in the clientbound player_abilities packet. */
#define MC_ABILITY_INVULNERABLE 0x01U
#define MC_ABILITY_FLYING 0x02U
#define MC_ABILITY_MAY_FLY 0x04U
#define MC_ABILITY_INSTABUILD 0x08U

/* GameType ids. */
#define MC_GAME_MODE_SURVIVAL 0
#define MC_GAME_MODE_CREATIVE 1
#define MC_GAME_MODE_ADVENTURE 2
#define MC_GAME_MODE_SPECTATOR 3

/* Physics snapshot. Positions and motion are blocks and blocks per tick,
 * fall_distance is Entity.fallDistance, pose a Pose ordinal and flags a
 * mask of MC_PLAYER_FLAG_* values. */
typedef struct {
    double x, y, z, motion_x, motion_y, motion_z, fall_distance;
    float yaw, pitch;
    int32_t pose;
    uint32_t flags;
} McPlayerState;

/* Receives each serverbound PLAY packet a tick produces, in send order.
 * packet_id is the protocol 777 PLAY serverbound id and payload the packet
 * body without the id; the buffer is valid only during the call. */
typedef void (*McPacketOutFn)(void *userdata, int32_t packet_id,
    const unsigned char *payload, size_t size);

/* Floating-point build check. Returns NULL when this build of api.c
 * computes MEDIUM bit for bit as Java does; otherwise a static message
 * naming the cause (a compiler that contracts a * b + c into a fused
 * multiply-add). mc_world_create, mc_local_player_create and
 * mc_session_create run the same check and fail with
 * MC_ERROR_FP_CONTRACTION (mc_session_create: with this message). */
const char *mc_medium_build_error(void);

/* World. Block state ids are 26.3 ids (0 <= id < 35723). A world from
 * mc_world_create is a standalone arena: every column starts loaded and
 * filled with air. The world of an McSession starts with every column
 * unloaded. In both, chunk packets load columns and forget_level_chunk
 * unloads them. mc_world_get_block returns -1 for an unloaded column or a y
 * outside the build height. mc_world_apply_packet consumes protocol 777
 * PLAY clientbound world packets (chunks, block changes, world border,
 * collidable entities); ids it does not use are accepted and ignored, and a
 * malformed payload fails without changing the world. */
McWorld *mc_world_create(int32_t min_y, int32_t height, McError *error);
void mc_world_destroy(McWorld *world);
bool mc_world_set_block(McWorld *world, int32_t x, int32_t y, int32_t z,
    int32_t state_id, McError *error);
int32_t mc_world_get_block(const McWorld *world, int32_t x, int32_t y,
    int32_t z);
bool mc_world_apply_packet(McWorld *world, int32_t packet_id,
    const unsigned char *payload, size_t size, McError *error);
void mc_world_set_border(McWorld *world, double center_x, double center_z,
    double size);
/* The level's block-state prediction sequence: every use_item and
 * use_item_on a player in this world sends carries the next value. A new
 * world starts at 0, as a new client level does (an McSession's world
 * restarts at each login and dimension change); set it when the simulation
 * takes over a connection whose level already used some. */
void mc_world_set_prediction_sequence(McWorld *world, int32_t sequence);

/* The block under the crosshair (Minecraft.hitResult for a block or a miss):
 * hit is false for a miss, then x/y/z/face are the nearest direction's
 * block and hit_* the end of the ray. face is the Direction ordinal (0 down,
 * 1 up, 2 north, 3 south, 4 west, 5 east). Entities are not targeted. */
typedef struct {
    bool hit;
    int32_t x, y, z;
    int32_t face;
    double hit_x, hit_y, hit_z;
    bool inside;
} McBlockTarget;

/* MultiPlayerGameMode's block breaking state. */
typedef struct {
    bool destroying;                 /* isDestroying */
    int32_t x, y, z;                 /* destroyBlockPos */
    float progress;                  /* destroyProgress */
    int32_t delay;                   /* destroyDelay */
} McBreakState;

/* Minecraft.pick(1.0F) for blocks from the player's current state (eye, rotation,
 * Player block/entity interaction range attributes, outline shapes, no fluids).
 * Fails with MC_ERROR_INVALID_STATE when the held item has an ATTACK_RANGE
 * component. */
bool mc_local_player_pick(McLocalPlayer *player, McBlockTarget *target,
    McError *error);

/* Camera.getMaxZoom's level.clip from one point to another: ClipContext
 * Block.VISUAL, Fluid.NONE, the local player as the context entity. hit->hit
 * is false for a miss, then hit_x/y/z is the end of the segment. */
bool mc_local_player_clip_visual(McLocalPlayer *player, const double from[3],
    const double to[3], McBlockTarget *hit, McError *error);

/* The entity under the crosshair (Minecraft.hitResult of type ENTITY, from
 * LocalPlayer.raycastHitResult: ProjectileUtil.getEntityHitResult over the
 * tracked entities with their bounding boxes, pick radius and block occlusion,
 * filtered by the entity interaction range). hit is false when the target is a
 * block or a miss; x/y/z is the hit point. Fails like mc_local_player_pick. */
typedef struct {
    bool hit;
    int32_t entity_id;
    int32_t type_id;                 /* BuiltInRegistries.ENTITY_TYPE id */
    double x, y, z;
} McEntityTarget;

bool mc_local_player_pick_entity(McLocalPlayer *player, McEntityTarget *target,
    McError *error);

/* Player.getAttackStrengthScale(partial): the attack cooldown scale 0..1 from
 * the ticks since the last attack and the ATTACK_SPEED attribute. */
float mc_local_player_attack_strength(McLocalPlayer *player, float partial);

/* Player.getItemSwapScale(partial): the ticks since the held item changed over the attack delay,
 * 0..1; it drives the lowering of the item in the first person hand (an attack does not reset it). */
float mc_local_player_item_swap_scale(McLocalPlayer *player, float partial);

/* Player.getCurrentItemAttackStrengthDelay: 1 / ATTACK_SPEED * 20 ticks. */
float mc_local_player_attack_delay(McLocalPlayer *player);

/* Number of times the client swung its arm (LocalPlayer.swing calls): an
 * attack or mining, a predicted entity interaction, a dropped item, an item
 * use that succeeds with a predicted swing (thrown items, equipment swaps,
 * fishing rod, map, written book, firework while gliding, buckets and
 * bottles, plus one more when the filled result does not fit and is
 * dropped), a placed block and a block's own use where Mojang's result
 * swings on the client (chest, door, lever). */
int32_t mc_local_player_swing_count(const McLocalPlayer *player);

/* The Scoreboard name (GameProfile name) of the local player; the team
 * collision rules of ClientboundSetPlayerTeamPacket look it up. Without a
 * name the local player belongs to no team. name is at most 47 bytes. */
bool mc_local_player_set_name(McLocalPlayer *player, const char *name);

/* SetCamera points at an entity in this level. While attached, the view
 * follows its interpolated feet and view angles. The renderer smooths eye
 * height across camera changes. False means the local player's view. */
typedef struct {
    int32_t entity_id, type_id;
    double x, y, z;
    float eye_height, yaw, pitch;
} McCameraView;

bool mc_world_camera_view(const McWorld *world, float partial_tick, McCameraView *view);

/* A client-side entity other than the local player, as the client holds it. */
typedef struct {
    int32_t entity_id;
    int32_t type_id;                 /* BuiltInRegistries.ENTITY_TYPE id */
    double x, y, z;                  /* Entity.position */
    double delta_x, delta_y, delta_z;
    float y_rot, x_rot;
    double min_x, min_y, min_z, max_x, max_y, max_z; /* Entity.getBoundingBox */
    float width, height;             /* EntityDimensions */
    float health;                    /* LivingEntity DATA_HEALTH_ID */
    uint8_t pose;                    /* Pose ordinal */
    bool baby;
    bool alive;
    bool interpolating;              /* a stepped interpolation is in progress */
    bool on_ground;                  /* Entity.onGround (the real state of a predicted entity, else a block collision under the feet) */
    int32_t equipment_item[8];       /* set_equipment item ids per McEquipmentSlot, 0 empty */
    double xo, yo, zo;               /* Entity.xo/yo/zo: the position before the last tick (render interpolation) */
    float y_rot_o, x_rot_o;          /* Entity.yRotO/xRotO */
    int32_t tick_count;              /* Entity.tickCount */
    bool predicted;                  /* the client runs this entity's Entity.tick (items, projectiles, TNT, falling blocks) */
    bool passenger;                  /* currently riding another tracked entity */
} McEntityState;

bool mc_world_entity_state(const McWorld *world, int32_t entity_id,
    McEntityState *state);
/* Effective scale and glowing team color (0..15, -1 when not glowing). */
bool mc_world_entity_appearance(const McWorld *world, int32_t entity_id,
    float *scale, int32_t *glow_color);
size_t mc_world_entity_count(const McWorld *world);
/* Number of direct riders, including the local player. */
uint32_t mc_world_entity_passenger_count(const McWorld *world, int32_t vehicle_id);

/* True while a predicted block change at x/y/z waits for block_changed_ack
 * (BlockStatePredictionHandler.serverVerifiedStates). */
bool mc_world_is_predicting_block(const McWorld *world, int32_t x, int32_t y,
    int32_t z);

/* Local player. The world must outlive the player. reset places the player
 * at the given state and clears transient movement state; attributes,
 * effects, abilities, game mode and options are kept. apply_packet consumes
 * protocol 777 PLAY clientbound packets: player packets update the player,
 * world packets are forwarded to its world, unrelated ids are ignored.
 * tick runs one LocalPlayer client tick (Minecraft.tick order) and passes
 * every serverbound packet to out; tick_move runs one Player.tick with
 * the given Player-level input and sends nothing. The player's hands,
 * armor, selected slot, item cooldowns and MultiPlayerGameMode are those of
 * the McInventory created for it (mc_inventory_create), which reads the
 * inventory packets; apply_packet ignores them. tick runs
 * MultiPlayerGameMode.tick and the use key through that inventory, with
 * the same paths and refusals as mc_inventory_use_item and
 * mc_inventory_release_use_item: a refused use does nothing, the rest of
 * the tick still runs and tick then fails with MC_ERROR_INVALID_STATE.
 * Without an inventory the hands are empty. set_attribute_base and
 * add_effect take namespaced ids ("minecraft:gravity", "minecraft:speed")
 * and return false for ids MEDIUM does not model. set_option takes a client
 * option name as in options.txt (autoJump, toggleCrouch, toggleSprint,
 * sprintWindow); booleans are 0 or 1. */
McLocalPlayer *mc_local_player_create(McWorld *world, McError *error);
void mc_local_player_destroy(McLocalPlayer *player);
void mc_local_player_reset(McLocalPlayer *player, const McPlayerState *state);
bool mc_local_player_apply_packet(McLocalPlayer *player, int32_t packet_id,
    const unsigned char *payload, size_t size, McError *error);
bool mc_local_player_set_attribute_base(McLocalPlayer *player,
    const char *attribute_id, double base);
bool mc_local_player_add_effect(McLocalPlayer *player, const char *effect_id,
    int32_t amplifier, int32_t duration);
void mc_local_player_set_abilities(McLocalPlayer *player, uint8_t flags,
    float fly_speed, float walk_speed);
void mc_local_player_set_game_mode(McLocalPlayer *player, int32_t game_mode);
bool mc_local_player_set_option(McLocalPlayer *player, const char *name,
    int32_t value);
/* Record mouse transitions between ticks. Pass the current held state in the
 * next McPlayerInput as usual. */
void mc_local_player_set_mouse_buttons(McLocalPlayer *player, bool attack, bool use);
/* Losing input focus also discards presses waiting for a tick. */
void mc_local_player_clear_mouse_buttons(McLocalPlayer *player);
bool mc_local_player_tick(McLocalPlayer *player, const McPlayerInput *input,
    McPacketOutFn out, void *userdata, McError *error);
bool mc_local_player_tick_move(McLocalPlayer *player,
    const McPlayerMoveInput *input, McError *error);
void mc_local_player_state(const McLocalPlayer *player, McPlayerState *state);
/* Riding (Entity.getVehicle): true and the vehicle's entity id while the
 * server has the player ride an entity (set_passengers). A rider does not
 * walk: its tick runs from the vehicle (Entity.rideTick) and puts it on the
 * vehicle's seat. A boat or raft whose first passenger is the local player
 * is simulated by the client as in AbstractBoat: the movement keys of
 * McPlayerInput paddle it, and each tick reports paddle_boat, the rotation
 * and vehicle_move. While the player rides a boat the yaw of McPlayerInput is
 * still the camera's wish, but the boat limits it to 105 degrees either side
 * of its bow and turns the rider with it: read the yaw back with
 * mc_local_player_state before the next tick. Other vehicles (minecart,
 * horse, pig, strider, camel, happy ghast) are followed, not steered: the
 * rider sits on the seat where the server puts the vehicle. Passengers
 * other than the local player are not moved to their seats. */
bool mc_local_player_vehicle(const McLocalPlayer *player, int32_t *entity_id);
/* The permission level the server granted this player (LocalPlayer.permissions,
 * set by entity events 24 to 28): 0 none, 1 moderator, 2 game master, 3
 * admin, 4 owner; 0 after every login. A creative player with level 2 or
 * more may break command, structure and jigsaw blocks
 * (Player.canUseGameMasterBlocks); without it the break is sent and nothing
 * is predicted, as in vanilla. */
int mc_local_player_permission_level(const McLocalPlayer *player);

/* HUD read-outs of the local player (presentation state the physics does not
 * read): health and absorption in half-heart units as the server sent them,
 * food and saturation (FoodData), air supply ticks (DATA_AIR_SUPPLY_ID, 300
 * at full), experience (set_experience), ticks frozen, the GameType id,
 * hardcore flag of the login packet, and a mask of the active mob effects by
 * MOB_EFFECT registry id (bit n for ids below 32: 9 regeneration, 16 hunger,
 * 18 poison, 19 wither, 21 absorption). */
typedef struct {
    float health, max_health, absorption, saturation, xp_progress;
    int32_t food, air_supply, max_air, xp_level, xp_total, ticks_frozen, game_mode;
    uint32_t effects;
    bool hardcore;
    uint8_t armor; /* floor of the effective armor attribute */
} McPlayerVitals;
void mc_local_player_vitals(const McLocalPlayer *player, McPlayerVitals *vitals);
/* Active use (0 main hand, 1 off hand) and the remaining duration in ticks. */
bool mc_local_player_item_use(const McLocalPlayer *player, int32_t *hand, int32_t *remaining);

/* The registry key of an item id ("minecraft:stone"), or NULL when out of
 * range. The string is static. */
const char *mc_item_key(int32_t item_id);

/* Session: an McClient on protocol 777 that feeds every PLAY packet to its
 * world, local player and inventory (mc_session_inventory) and sends what
 * they produce. Return values follow the LOW client: connect returns 0 or
 * -1, poll returns 1 after one packet, 0 on timeout and -1 on error, tick
 * returns 0 or -1. As mc_client_poll, a poll with timeout 0 never waits for
 * the network: a loop of ticks or frames can drain the packets that are
 * whole and go on. The client, world, player and inventory stay owned by
 * the session. */
McSession *mc_session_create(char *error, size_t error_size);
int mc_session_connect(McSession *session, const char *host, uint16_t port,
    const char *username, char *error, size_t error_size);
int mc_session_poll(McSession *session, uint32_t timeout_ms, char *error,
    size_t error_size);
int mc_session_tick(McSession *session, const McPlayerInput *input,
    char *error, size_t error_size);
McClient *mc_session_client(McSession *session);
McWorld *mc_session_world(McSession *session);
/* The world address stays the same across level changes. This counter starts
 * at zero and advances before the packet callback on each play login and
 * each dimension change. A respawn in the same level preserves it. */
uint64_t mc_session_level_revision(const McSession *session);
McLocalPlayer *mc_session_player(McSession *session);
/* Application callbacks for the session client. on_packet sees every
 * received packet, in every state, right after the session applied it to
 * its world, player and inventory (so mc_local_player_state already
 * reflects it);
 * on_state sees each connection state change. The payload is valid only
 * during the call. The callbacks may read the world and the player
 * (mc_local_player_state, mc_world_get_block) but must not poll, tick,
 * send through or destroy the session. NULL removes them. */
void mc_session_set_callbacks(McSession *session, const McCallbacks *callbacks,
    void *userdata);
void mc_session_destroy(McSession *session);

/* ------------------------------------------------------------
 * MEDIUM: inventory, containers, offhand, light
 *
 * The client side of the 26.3 inventory: the player Inventory, the
 * InventoryMenu and the menu the server opened, clicks applied as the
 * vanilla client applies them (same local result, same container_click
 * bytes), the hand keys (hotbar, swap offhand, drop, use, pick) and the
 * client light engine. Like the rest of MEDIUM it speaks protocol 777 only.
 * ------------------------------------------------------------ */

/* An owned item stack. components holds the stack's DataComponentPatch
 * exactly as the protocol 777 PLAY stream codec writes it: VarInt added
 * count, VarInt removed count, each added entry (VarInt type id, then the
 * value), then each removed type id. An empty patch is NULL/0. The empty
 * stack is item_id 0 (minecraft:air) or count <= 0; its components are
 * NULL/0. Stacks returned by the getters below are borrowed from the
 * inventory and valid until the next call that changes it. Stacks a caller
 * fills with mc_item_stack_set/copy/read own their bytes until
 * mc_item_stack_clear. */
typedef struct {
    int32_t item_id;
    int32_t count;
    unsigned char *components;
    size_t components_size;
} McItemStack;

/* init: the empty stack, owning nothing. set: copies the patch, which must
 * be a valid 777 patch for the item. copy: deep copy into dst (dst must be
 * initialized; its old bytes are released). clear: releases the bytes and
 * leaves the empty stack. read: ItemStack.OPTIONAL_STREAM_CODEC.decode from
 * reader into an initialized stack; write: its encode. max_stack_size is
 * ItemStack.getMaxStackSize, same_item_same_components and matches are the
 * ItemStack methods of the same name (component values compare as Java
 * equals, not as bytes). */
void mc_item_stack_init(McItemStack *stack);
bool mc_item_stack_set(McItemStack *stack, int32_t item_id, int32_t count,
    const unsigned char *components, size_t components_size, McError *error);
bool mc_item_stack_copy(McItemStack *dst, const McItemStack *src,
    McError *error);
void mc_item_stack_clear(McItemStack *stack);
bool mc_item_stack_is_empty(const McItemStack *stack);
bool mc_item_stack_read(McItemStack *stack, McReader *reader, McError *error);
bool mc_item_stack_write(const McItemStack *stack, McPacket *packet);
/* Effective 777 stream value from the stack's patch or item prototype.
 * The borrowed bytes are valid until the stack is modified or released. */
bool mc_item_stack_component(const McItemStack *stack, int32_t type, McBytes *value);
int32_t mc_item_stack_max_stack_size(const McItemStack *stack);
bool mc_item_stack_same_item_same_components(const McItemStack *a,
    const McItemStack *b);
bool mc_item_stack_matches(const McItemStack *a, const McItemStack *b);

/* Player Inventory slots (net.minecraft.world.entity.player.Inventory):
 * 0-8 hotbar, 9-35 main, then Inventory.EQUIPMENT_SLOT_MAPPING. */
#define MC_INVENTORY_HOTBAR_SIZE 9
#define MC_INVENTORY_MAIN_SIZE 36
#define MC_INVENTORY_SLOT_FEET 36
#define MC_INVENTORY_SLOT_LEGS 37
#define MC_INVENTORY_SLOT_CHEST 38
#define MC_INVENTORY_SLOT_HEAD 39
#define MC_INVENTORY_SLOT_OFFHAND 40
#define MC_INVENTORY_SLOT_BODY 41
#define MC_INVENTORY_SLOT_SADDLE 42
#define MC_INVENTORY_SIZE 43

/* InventoryMenu (container id 0) slots: 0 craft result, 1-4 craft grid,
 * 5-8 head/chest/legs/feet, 9-35 main, 36-44 hotbar, 45 offhand. */
#define MC_CONTAINER_ID_INVENTORY 0
#define MC_INVENTORY_MENU_SLOT_RESULT 0
#define MC_INVENTORY_MENU_SLOT_OFFHAND 45
#define MC_INVENTORY_MENU_SIZE 46

/* ContainerInput ids (the click type of container_click). */
#define MC_CONTAINER_INPUT_PICKUP 0
#define MC_CONTAINER_INPUT_QUICK_MOVE 1
#define MC_CONTAINER_INPUT_SWAP 2
#define MC_CONTAINER_INPUT_CLONE 3
#define MC_CONTAINER_INPUT_THROW 4
#define MC_CONTAINER_INPUT_QUICK_CRAFT 5
#define MC_CONTAINER_INPUT_PICKUP_ALL 6

/* AbstractContainerMenu.SLOT_CLICKED_OUTSIDE, and the SWAP button that
 * names the offhand instead of a hotbar slot (0-8). */
#define MC_SLOT_CLICKED_OUTSIDE (-999)
#define MC_SWAP_BUTTON_OFFHAND 40

/* Menu types: the minecraft:menu registry ids of 26.3, plus the menus that
 * have no registry id. */
#define MC_MENU_INVENTORY (-1)        /* InventoryMenu: no other menu open */
#define MC_MENU_HORSE (-2)            /* HorseInventoryMenu (mount_screen_open) */
#define MC_MENU_NAUTILUS (-3)         /* NautilusInventoryMenu (mount_screen_open) */
#define MC_MENU_GENERIC_9X1 0
#define MC_MENU_GENERIC_9X2 1
#define MC_MENU_GENERIC_9X3 2
#define MC_MENU_GENERIC_9X4 3
#define MC_MENU_GENERIC_9X5 4
#define MC_MENU_GENERIC_9X6 5
#define MC_MENU_GENERIC_3X3 6         /* dispenser, dropper */
#define MC_MENU_CRAFTER_3X3 7
#define MC_MENU_ANVIL 8
#define MC_MENU_BEACON 9
#define MC_MENU_BLAST_FURNACE 10
#define MC_MENU_BREWING_STAND 11
#define MC_MENU_CRAFTING 12
#define MC_MENU_ENCHANTMENT 13
#define MC_MENU_FURNACE 14
#define MC_MENU_GRINDSTONE 15
#define MC_MENU_HOPPER 16
#define MC_MENU_LECTERN 17
#define MC_MENU_LOOM 18
#define MC_MENU_MERCHANT 19
#define MC_MENU_SHULKER_BOX 20
#define MC_MENU_SMITHING 21
#define MC_MENU_SMOKER 22
#define MC_MENU_CARTOGRAPHY_TABLE 23
#define MC_MENU_STONECUTTER 24

/* The player's containerMenu: the open menu, or the InventoryMenu (id 0,
 * MC_MENU_INVENTORY) when none is open. state_id is the menu's stateId,
 * slot_count its slots (player inventory slots included) and data_count its
 * ContainerData properties (container_set_data). */
typedef struct {
    int32_t container_id;
    int32_t menu_type;
    int32_t state_id;
    int32_t slot_count;
    int32_t data_count;
} McMenuInfo;

typedef struct McInventory McInventory;

/* Block breaking state of the inventory's MultiPlayerGameMode. */
bool mc_inventory_break_state(const McInventory *inventory, McBreakState *state);

/* Inventory of one local player: Inventory, InventoryMenu, the open menu,
 * the carried stack, ItemCooldowns and the MultiPlayerGameMode state the
 * hand keys use. A player has at most one inventory (a second create fails
 * with MC_ERROR_INVALID_STATE until the first is destroyed). The player
 * (and its world) must outlive the inventory; the inventory reads the
 * player's game mode, abilities and rotation, and keeps the player's hand
 * and armor items, which the physics reads, in step with its slots. The
 * use_item sequence numbers are the world's
 * (mc_world_set_prediction_sequence).
 *
 * apply_packet consumes protocol 777 PLAY clientbound packets (container
 * contents, slots, data, open/close, cursor, held slot, player inventory,
 * cooldowns, merchant offers, recipes, tags, login and respawn, and
 * add_entity, set_entity_data and remove_entities for the mounts whose
 * menus mount_screen_open opens); ids it does not use are accepted and
 * ignored, and a malformed payload fails without changing the inventory.
 * Feed every PLAY packet to both the player and the inventory: as in
 * vanilla, mount_screen_open opens nothing for an entity id no add_entity
 * announced (MC_MENU_HORSE for an AbstractHorse, MC_MENU_NAUTILUS for an
 * AbstractNautilus). apply_configuration_packet consumes CONFIGURATION
 * clientbound packets (registry_data, update_tags, update_enabled_features):
 * the item component hashes name dynamic registry entries by key.
 *
 * Getters: item returns Inventory.getItem(slot) (0 <= slot <
 * MC_INVENTORY_SIZE); slot returns a slot of container_id (0 for the
 * InventoryMenu, or the open menu's id); carried is the menu's carried
 * stack. They return NULL for a slot or container that does not exist. */
McInventory *mc_inventory_create(McLocalPlayer *player, McError *error);
void mc_inventory_destroy(McInventory *inventory);
bool mc_inventory_apply_packet(McInventory *inventory, int32_t packet_id,
    const unsigned char *payload, size_t size, McError *error);
bool mc_inventory_apply_configuration_packet(McInventory *inventory,
    int32_t packet_id, const unsigned char *payload, size_t size,
    McError *error);
const McItemStack *mc_inventory_item(const McInventory *inventory,
    int32_t slot);
int32_t mc_inventory_selected_slot(const McInventory *inventory);
void mc_inventory_menu(const McInventory *inventory, McMenuInfo *info);
const McItemStack *mc_inventory_slot(const McInventory *inventory,
    int32_t container_id, int32_t slot);
const McItemStack *mc_inventory_carried(const McInventory *inventory);
bool mc_inventory_data(const McInventory *inventory, int32_t index,
    int32_t *value);

/* Actions. Each one does what the vanilla client does locally and passes
 * the serverbound packets it sends to out, in send order. out may be NULL
 * only for the inventory of an McSession (the packets then go through the
 * session client). Invalid arguments fail with MC_ERROR_INVALID_ARGUMENT
 * before anything is sent or changed; a click on a container that is not
 * the containerMenu is ignored as the client ignores it (true, nothing
 * sent).
 *
 * click: MultiPlayerGameMode.handleContainerInput. container_id must be the
 * containerMenu's id, input a MC_CONTAINER_INPUT_* id; the click runs
 * AbstractContainerMenu.clicked and sends one container_click with the
 * changed slots and the carried stack as HashedStack values.
 * click_button: the screen button paths (enchantment, stonecutter, loom,
 * lectern, beacon and others): clickMenuButton, then container_button_click.
 * close: LocalPlayer.closeContainer (container_close, then the client-side
 * close; id 0 when only the player inventory screen is open).
 * select_trade, rename_item, set_beacon and set_slot_state are the merchant,
 * anvil, beacon and crafter screen actions. tick is MultiPlayerGameMode.tick
 * (set_carried_item when the selected slot changed), which
 * mc_local_player_tick also runs at the start of its tick; call it once at
 * the start of each client tick only when the player is not ticked with
 * mc_local_player_tick.
 *
 * Hand keys (Minecraft.handleKeybinds, no menu but the InventoryMenu open):
 * select_hotbar is a hotbar key (the slot is sent by the next tick),
 * swap_offhand the swap key (player_action SWAP_ITEM_WITH_OFFHAND), drop the
 * drop key (DROP_ITEM, or DROP_ALL_ITEMS when full_stack), use_item the use
 * key with nothing targeted (MAIN_HAND, then OFF_HAND, as
 * Minecraft.startUseItem), release_use_item the release of the use key while
 * an item is in use, pick_block and pick_entity the pick key (no local
 * prediction). creative_set_slot is
 * MultiPlayerGameMode.handleCreativeModeItemAdd (slot -1 is
 * handleCreativeModeItemDrop): it needs creative mode and no container menu
 * open, sets the InventoryMenu slot locally first, as the creative screens
 * do, and sends set_creative_mode_slot only with infinite materials and the
 * item's features enabled. */
bool mc_inventory_click(McInventory *inventory, int32_t container_id,
    int32_t slot, int32_t button, int32_t input, McPacketOutFn out,
    void *userdata, McError *error);
bool mc_inventory_click_button(McInventory *inventory, int32_t container_id,
    int32_t button, McPacketOutFn out, void *userdata, McError *error);
bool mc_inventory_close(McInventory *inventory, McPacketOutFn out,
    void *userdata, McError *error);
bool mc_inventory_select_trade(McInventory *inventory, int32_t index,
    McPacketOutFn out, void *userdata, McError *error);
bool mc_inventory_rename_item(McInventory *inventory, const char *name,
    McPacketOutFn out, void *userdata, McError *error);
bool mc_inventory_set_beacon(McInventory *inventory, int32_t primary_effect,
    int32_t secondary_effect, McPacketOutFn out, void *userdata,
    McError *error);
bool mc_inventory_set_slot_state(McInventory *inventory, int32_t slot,
    bool enabled, McPacketOutFn out, void *userdata, McError *error);
bool mc_inventory_tick(McInventory *inventory, McPacketOutFn out,
    void *userdata, McError *error);
bool mc_inventory_select_hotbar(McInventory *inventory, int32_t slot,
    McError *error);
bool mc_inventory_swap_offhand(McInventory *inventory, McPacketOutFn out,
    void *userdata, McError *error);
bool mc_inventory_drop(McInventory *inventory, bool full_stack,
    McPacketOutFn out, void *userdata, McError *error);
bool mc_inventory_use_item(McInventory *inventory, McPacketOutFn out,
    void *userdata, McError *error);
bool mc_inventory_release_use_item(McInventory *inventory, McPacketOutFn out,
    void *userdata, McError *error);
bool mc_inventory_pick_block(McInventory *inventory, int32_t x, int32_t y,
    int32_t z, bool include_data, McPacketOutFn out, void *userdata,
    McError *error);
bool mc_inventory_pick_entity(McInventory *inventory, int32_t entity_id,
    bool include_data, McPacketOutFn out, void *userdata, McError *error);
bool mc_inventory_creative_set_slot(McInventory *inventory, int32_t slot,
    const McItemStack *stack, McPacketOutFn out, void *userdata,
    McError *error);

/* The HashOps CRC32C hash the client sends for one data component value
 * (type is the minecraft:data_component_type id, value its 777 stream codec
 * bytes), as HashedPatchMap builds it for container_click. Registry
 * entries hash by key, so dynamic registries must have been received. */
bool mc_inventory_component_hash(const McInventory *inventory,
    int32_t component_type, const unsigned char *value, size_t size,
    int32_t *hash, McError *error);

/* Light: the client LevelLightEngine of the world. mc_world_light stores
 * the sky and block light (0-15) at a position, as
 * LevelLightEngine.getLayerListener(...).getLightValue; sky is 0 in a
 * dimension without sky light. It returns false for a NULL world or a y
 * outside the light sections. Light data from chunk and light_update
 * packets and the checks of block changes are queued; mc_world_light_update
 * runs the light part of ClientLevel.update (pollLightUpdates, then
 * runLightUpdates), which the client runs once per frame: call it at least
 * once per client tick. A world from mc_world_create starts lit as an
 * all-air world with sky light; mc_world_set_sky_light sets
 * DimensionType.hasSkyLight for it and relights. The world of an McSession
 * follows the dimension type of its level. */
bool mc_world_light(const McWorld *world, int32_t x, int32_t y, int32_t z,
    int32_t *sky, int32_t *block);
/* Level.getHeight(Heightmap.Types.MOTION_BLOCKING, x, z) for the block
 * column (x, z): one above the highest block that blocks motion or holds a
 * fluid, the world's minimum y for an empty or an unloaded column. */
int32_t mc_world_motion_blocking_height(const McWorld *world, int32_t x,
    int32_t z);
/* Entity.collideBoundingBox of an entity-less box (a client particle): box is minX minY minZ maxX maxY
 * maxZ, move the wanted movement, out the movement the block collision shapes allow. */
bool mc_world_collide_box(const McWorld *world, const double box[6], const double move[3],
    double out[3]);
/* BlockState.getShape (the outline shape, without the block offset) of a 26.3 block state as its
 * VoxelShape.forAllBoxes boxes (minX minY minZ maxX maxY maxZ in the block): up to capacity boxes are
 * written, the number written is returned (0 for an empty shape or a state without physics). */
size_t mc_block_state_outline_boxes(int32_t state_id, double boxes[][6], size_t capacity);
bool mc_world_light_update(McWorld *world, McError *error);
bool mc_world_set_sky_light(McWorld *world, bool has_sky_light,
    McError *error);

/* The inventory of the session's local player (owned by the session). The
 * session feeds it every CONFIGURATION and PLAY packet and its sends go
 * through the session client (pass out == NULL to its actions);
 * mc_session_tick runs its MultiPlayerGameMode.tick and the use key, then
 * the light part of ClientLevel.update. */
McInventory *mc_session_inventory(McSession *session);

/* ------------------------------------------------------------
 * MEDIUM: client state (chat, titles, tab list, scoreboard, boss bars,
 * advancements, recipes, statistics, maps)
 *
 * The non-physical state the vanilla 26.3 client keeps, built from the
 * clientbound packets, plus the client-side actions that go with it. One
 * McClientState belongs to one connection: the session owns one
 * (mc_session_state) and feeds it every CONFIGURATION and PLAY packet; a
 * standalone state is fed with mc_client_state_apply_packet, which is how
 * the trace tests run.
 *
 * Text components are flattened to plain UTF-8 (text, extra, translate with
 * the built-in en_us strings of the vanilla chat types and a few common keys,
 * unknown keys print as the key); styles are dropped. Strings returned by the
 * getters belong to the state and stay valid until the next call that applies
 * a packet or destroys the state. Index getters return false past the end.
 *
 * Refused, with MC_ERROR_INVALID_STATE and a reason in
 * mc_client_state_refusal: signing (the library holds no Mojang profile key,
 * so it sends what the vanilla client sends without one: no signature), and
 * sending chat when the server enforces secure chat. Not modelled:
 * translating arbitrary language keys, styles and click/hover events,
 * advancement and recipe icons beyond the item id, the recipe book search
 * trees and collections, map textures.
 * ------------------------------------------------------------ */

typedef struct McClientState McClientState;

McClientState *mc_client_state_create(McError *error);
void mc_client_state_destroy(McClientState *state);
/* The sink for serverbound packets the state's actions produce (chat,
 * commands, chat acknowledgements, advancement tab, stats request, resource
 * pack answers, recipe book packets). PLAY ids; resource pack answers use the
 * CONFIGURATION id while the last applied packet was a CONFIGURATION one.
 * NULL discards (the action still updates the state). */
void mc_client_state_set_sender(McClientState *state, McPacketOutFn out,
    void *userdata);
/* The clock (milliseconds, any monotonic origin) time-dependent state uses,
 * as Util.getMillis in the client: boss bar progress lerps. Set it before
 * applying a packet and before reading mc_client_state_boss_bar_progress. */
void mc_client_state_set_time_ms(McClientState *state, int64_t now_ms);
/* The level whose teams the state reports (mc_client_state_team_*). The
 * session sets its own world; the state does not own it. */
void mc_client_state_set_world(McClientState *state, McWorld *world);
/* Applies one clientbound packet of the given connection state (packets the
 * state does not track are ignored). A false return means the body was
 * malformed (error filled). */
bool mc_client_state_apply_packet(McClientState *state, McState connection_state,
    int32_t packet_id, const unsigned char *payload, size_t size,
    McError *error);
/* Hud.tick: advances the action bar and title timers one client tick. The
 * session does this inside mc_session_tick. */
void mc_client_state_tick(McClientState *state);
/* A readable reason for the last refused action, or "". */
const char *mc_client_state_refusal(const McClientState *state);
/* Canonical text of one part of the state, used by the trace tests. Section
 * names: chat, hud, tab, scoreboard, teams, boss, advancements, recipes,
 * stats, maps, commands, misc. Returns the length needed (excluding NUL);
 * the text is truncated to size. */
size_t mc_client_state_dump(const McClientState *state, const char *section,
    char *out, size_t size);
McClientState *mc_session_state(McSession *session);

/* Chat. The history keeps the last 100 lines as ChatComponent.allMessages. */
typedef enum {
    MC_CHAT_LINE_SYSTEM = 0,       /* system_chat, not overlay */
    MC_CHAT_LINE_PLAYER = 1,       /* player_chat */
    MC_CHAT_LINE_DISGUISED = 2     /* profileless_chat */
} McChatLineKind;

typedef struct {
    int32_t kind;                  /* McChatLineKind */
    uint64_t serial;               /* grows by one per line ever added */
    const char *text;              /* the displayed line (decorated) */
    const char *content;           /* the message without chat decoration */
    const char *sender;            /* sender name text, "" for system */
    const char *chat_type;         /* "minecraft:chat", ... or "" */
    McUuid sender_id;
    int32_t global_index;          /* player chat: the server's counter */
    int32_t index;                 /* player chat: the sender's index */
    int64_t timestamp_ms;          /* player chat: signed time stamp */
    int64_t salt;
    const unsigned char *signature; /* 256 bytes, or NULL when unsigned */
    bool has_sender_id;
    bool deleted;                  /* removed by delete_chat */
} McChatLine;

size_t mc_client_state_chat_count(const McClientState *state);
bool mc_client_state_chat_line(const McClientState *state, size_t index,
    McChatLine *line);

/* Sends a chat message as ClientPacketListener.sendChat: the time stamp and
 * salt are the caller's (the session wrapper reads the clock and a random
 * salt), the signature is absent and the last-seen update is generated from
 * the messages the state has processed. chat_ack is sent when more than 64
 * messages are pending. */
bool mc_client_state_send_chat(McClientState *state, const char *message,
    int64_t epoch_ms, int64_t salt, McError *error);
/* ClientPacketListener.sendCommand: chat_command when the parsed command has
 * no signable (message) argument, chat_command_signed with an empty
 * argument signature list otherwise. command has no leading slash. */
bool mc_client_state_send_command(McClientState *state, const char *command,
    int64_t epoch_ms, int64_t salt, McError *error);
/* The chat screen's input: "/x" is a command, anything else a message;
 * disallowed characters are dropped as the edit box does, an empty result is
 * not sent (returns true). */
bool mc_client_state_send_chat_input(McClientState *state, const char *input,
    int64_t epoch_ms, int64_t salt, McError *error);
/* The same with the system clock and a random salt, through the session. */
bool mc_session_send_chat(McSession *session, const char *input, char *error,
    size_t error_size);

/* Action bar and titles (Hud). title/subtitle are NULL when not shown. */
typedef struct {
    const char *title;
    const char *subtitle;
    int32_t ticks_left;            /* titleTime */
    int32_t fade_in, stay, fade_out;
} McTitleState;

bool mc_client_state_overlay(const McClientState *state, const char **text,
    int32_t *ticks_left);
void mc_client_state_title(const McClientState *state, McTitleState *title);

/* Player list. All players the server announced, in announcement order. */
typedef struct {
    McUuid id;
    const char *name;
    const char *display_name;      /* NULL when none */
    int32_t game_mode;             /* 0 survival .. 3 spectator */
    int32_t latency;
    int32_t list_order;
    bool listed;
    bool show_hat;
    bool has_chat_session;
} McPlayerEntry;

size_t mc_client_state_player_count(const McClientState *state);
bool mc_client_state_player_at(const McClientState *state, size_t index,
    McPlayerEntry *entry);
bool mc_client_state_player_by_id(const McClientState *state, const McUuid *id,
    McPlayerEntry *entry);
/* The tab list rows in display order: listed players sorted as
 * PlayerTabOverlay (list order descending, spectators last, team name, name
 * ignoring case), at most 80. Returns the row count. */
size_t mc_client_state_tab_list(const McClientState *state, McUuid *ids,
    size_t capacity);
/* The name a row shows (display name, or the team prefix, name and suffix),
 * NUL-terminated into out. */
bool mc_client_state_tab_name(const McClientState *state, const McUuid *id,
    char *out, size_t size);
/* Original network text for a player list row, borrowed until the next state update.
 * An explicit display name replaces all team formatting. */
typedef struct {
    McBytes display, prefix, suffix;
    int32_t team_color;            /* -1 when unset */
} McTabStyle;
bool mc_client_state_tab_style(const McClientState *state, const McUuid *id, McTabStyle *style);
/* World name tags use the profile name and team, even when TAB has its own display name. */
typedef struct {
    const char *team;
    McBytes prefix, suffix;
    int32_t color, visibility;
    bool see_friendly_invisibles;
} McNameTagStyle;
bool mc_client_state_name_tag_style(const McClientState *state, const char *name, McNameTagStyle *style);
/* Header and footer; NULL when empty (an empty text clears them). */
void mc_client_state_tab_header_footer(const McClientState *state,
    const char **header, const char **footer);

/* Scoreboard. Display slots follow DisplaySlot ids: 0 list, 1 sidebar,
 * 2 below_name, 3..18 the team sidebars. */
typedef struct {
    const char *name;
    const char *display_name;
    int32_t render_type;           /* 0 integer, 1 hearts */
    int32_t number_format;         /* -1 default, 0 blank, 1 styled, 2 fixed */
    const char *number_format_text; /* fixed format text or NULL */
} McObjectiveInfo;

typedef struct {
    const char *owner;
    const char *objective;
    int32_t value;
    const char *display;           /* NULL when none */
    int32_t number_format;         /* -1 none, 0 blank, 1 styled, 2 fixed */
    const char *number_format_text;
} McScoreInfo;

typedef struct {
    const char *name;
    const char *display_name;
    const char *prefix;
    const char *suffix;
    int32_t color;                 /* ChatFormatting id, -1 none */
    int32_t collision_rule;        /* 0 always, 1 never, 2 push other, 3 push own */
    int32_t nametag_visibility;    /* 0 always, 1 never, 2 hide other, 3 hide own */
    uint8_t options;               /* 1 friendly fire, 2 see friendly invisibles */
    size_t member_count;
} McTeamInfo;

size_t mc_client_state_objective_count(const McClientState *state);
bool mc_client_state_objective_at(const McClientState *state, size_t index,
    McObjectiveInfo *info);
/* Scores of one objective, or of all when objective is NULL. */
size_t mc_client_state_score_count(const McClientState *state,
    const char *objective);
bool mc_client_state_score_at(const McClientState *state,
    const char *objective, size_t index, McScoreInfo *info);
bool mc_client_state_score(const McClientState *state, const char *owner,
    const char *objective, McScoreInfo *info);
/* Original NBT components for styled HUD text. A NULL owner selects the
 * objective itself. Borrowed until the next scoreboard update or reset. */
typedef struct {
    McBytes display;
    McBytes number_format;
} McScoreboardStyle;
bool mc_client_state_score_style(const McClientState *state, const char *owner,
    const char *objective, McScoreboardStyle *style);
/* Objective name shown in a slot, or NULL. */
const char *mc_client_state_display_slot(const McClientState *state,
    int32_t slot);
/* Teams of the attached world (mc_client_state_set_world). */
size_t mc_client_state_team_count(const McClientState *state);
bool mc_client_state_team_at(const McClientState *state, size_t index,
    McTeamInfo *info);
const char *mc_client_state_team_member(const McClientState *state,
    size_t team_index, size_t member_index);
const char *mc_client_state_team_of(const McClientState *state,
    const char *player_name);

/* Boss bars, in the order they were added (BossHealthOverlay.events). */
typedef struct {
    McUuid id;
    const char *name;
    float progress;                /* the target the bar lerps to */
    int32_t color;                 /* 0 pink, 1 blue, 2 red, 3 green, 4 yellow, 5 purple, 6 white */
    int32_t overlay;               /* 0 progress, 1 notched_6, 2 notched_10, 3 notched_12, 4 notched_20 */
    bool darken_screen, play_music, create_world_fog;
} McBossBar;

size_t mc_client_state_boss_bar_count(const McClientState *state);
bool mc_client_state_boss_bar_at(const McClientState *state, size_t index,
    McBossBar *bar);
/* Borrowed network NBT, valid until the bar is replaced, renamed or removed. */
McBytes mc_client_state_boss_bar_name_component(const McClientState *state,
    size_t index);
/* LerpingBossEvent.getProgress at the state's clock (100 ms lerp). */
float mc_client_state_boss_bar_progress(const McClientState *state,
    size_t index);

/* Advancements. */
typedef struct {
    const char *id;
    const char *parent;            /* NULL for a root */
    const char *title;             /* NULL when the advancement has no display */
    const char *description;
    const char *background;        /* NULL unless a root with a background */
    int32_t icon_item_id;          /* registry id, -1 without display */
    int32_t frame;                 /* 0 task, 1 challenge, 2 goal */
    float x, y;
    size_t criteria_done;
    size_t criteria_total;
    bool has_display;
    bool show_toast, hidden;
    bool done;
} McAdvancementInfo;

size_t mc_client_state_advancement_count(const McClientState *state);
bool mc_client_state_advancement_at(const McClientState *state, size_t index,
    McAdvancementInfo *info);
bool mc_client_state_advancement(const McClientState *state, const char *id,
    McAdvancementInfo *info);
const char *mc_client_state_selected_advancement_tab(const McClientState *state);
/* ClientAdvancements.setSelectedTab(tab, true): selects locally and sends
 * seen_advancements OPENED_TAB; NULL sends CLOSED_SCREEN. */
bool mc_client_state_open_advancement_tab(McClientState *state, const char *id,
    McError *error);

/* Recipes and the recipe book. */
typedef struct {
    int32_t display_id;
    int32_t category;              /* recipe_book_category registry id */
    int32_t group;                 /* -1 none */
    bool highlighted;
    McBytes display;               /* the encoded RecipeDisplay, borrowed */
} McRecipeBookEntry;

typedef struct {
    bool open[4], filtering[4];    /* crafting, furnace, blast furnace, smoker */
} McRecipeBookSettings;

size_t mc_client_state_recipe_book_count(const McClientState *state);
bool mc_client_state_recipe_book_at(const McClientState *state, size_t index,
    McRecipeBookEntry *entry);
void mc_client_state_recipe_book_settings(const McClientState *state,
    McRecipeBookSettings *settings);
/* update_recipes: the recipe property sets (smithing, furnace, brewing...) and
 * the stonecutter options. Item ids are registry ids. */
size_t mc_client_state_property_set_count(const McClientState *state);
const char *mc_client_state_property_set_at(const McClientState *state,
    size_t index, size_t *item_count, const int32_t **item_ids);
size_t mc_client_state_stonecutter_option_count(const McClientState *state);
/* recipe_book (settings) and displayed_recipe sends. */
bool mc_client_state_recipe_book_set_settings(McClientState *state, int32_t book,
    bool open, bool filtering, McError *error);
bool mc_client_state_recipe_book_seen(McClientState *state, int32_t display_id,
    McError *error);

/* Statistics (award_stats). type: 0 mined, 1 crafted, 2 used, 3 broken,
 * 4 picked_up, 5 dropped, 6 killed, 7 killed_by, 8 custom; value is the id in
 * the type's built-in registry. */
size_t mc_client_state_stat_count(const McClientState *state);
bool mc_client_state_stat_at(const McClientState *state, size_t index,
    int32_t *type, int32_t *value_id, int32_t *amount);
bool mc_client_state_stat(const McClientState *state, int32_t type,
    int32_t value_id, int32_t *amount);
/* client_command REQUEST_STATS. */
bool mc_client_state_request_stats(McClientState *state, McError *error);

/* Maps (map_item_data). Colors are 128 x 128 map color bytes, x + y * 128. */
typedef struct {
    const unsigned char *colors;   /* 16384 bytes */
    size_t decoration_count;
    int32_t scale;
    bool locked;
} McMapData;

typedef struct {
    int32_t type;                  /* map_decoration_type registry id */
    int32_t x, y, rotation;
    const char *name;              /* NULL when none */
} McMapDecoration;

bool mc_client_state_map(const McClientState *state, int32_t map_id,
    McMapData *map);
/* Borrowed map pixels and their revision within this play session. Only changed pixel data increments it. */
const unsigned char *mc_client_state_map_pixels(const McClientState *state, int32_t map_id,
    uint64_t *revision);
bool mc_client_state_map_decoration(const McClientState *state, int32_t map_id,
    size_t index, McMapDecoration *decoration);
size_t mc_client_state_map_count(const McClientState *state);
bool mc_client_state_map_id_at(const McClientState *state, size_t index,
    int32_t *map_id);

/* Commands and suggestions. */
bool mc_client_state_has_commands(const McClientState *state);
/* declare_commands: nodes (root included) and the literals under the root. */
size_t mc_client_state_command_node_count(const McClientState *state);
size_t mc_client_state_command_root_count(const McClientState *state);
const char *mc_client_state_command_root_at(const McClientState *state,
    size_t index);
/* Whether the command (no leading slash) parses against the tree to an
 * executable node, and whether it has a signable (message) argument. */
bool mc_client_state_command_parse(const McClientState *state,
    const char *command, bool *valid, bool *signable);
/* command_suggestions (the tab_complete reply) and custom chat completions. */
typedef struct {
    int32_t id;
    int32_t start, length;
    size_t count;
} McSuggestionsInfo;

bool mc_client_state_suggestions(const McClientState *state,
    McSuggestionsInfo *info);
const char *mc_client_state_suggestion_at(const McClientState *state,
    size_t index);
/* tab_complete request; returns the transaction id. */
bool mc_client_state_request_suggestions(McClientState *state, const char *text,
    int32_t *id, McError *error);
size_t mc_client_state_chat_completion_count(const McClientState *state);
const char *mc_client_state_chat_completion_at(const McClientState *state,
    size_t index);

/* Server links and resource packs. */
typedef struct {
    const char *label;             /* known type name or the component text */
    const char *url;
    int32_t known_type;            /* 0..9, or -1 for a custom label */
} McServerLink;

size_t mc_client_state_server_link_count(const McClientState *state);
bool mc_client_state_server_link_at(const McClientState *state, size_t index,
    McServerLink *link);

typedef struct {
    McUuid id;
    const char *url;
    const char *hash;
    const char *prompt;            /* NULL when none */
    bool required;
} McResourcePack;

size_t mc_client_state_resource_pack_count(const McClientState *state);
bool mc_client_state_resource_pack_at(const McClientState *state, size_t index,
    McResourcePack *pack);
/* ServerboundResourcePackPacket actions. The library downloads nothing: the
 * application answers ACCEPTED/DOWNLOADED/SUCCESSFULLY_LOADED only for a pack
 * it really loaded. A terminal action removes the pack from the pending list. */
typedef enum {
    MC_RESOURCE_PACK_SUCCESSFULLY_LOADED = 0,
    MC_RESOURCE_PACK_DECLINED = 1,
    MC_RESOURCE_PACK_FAILED_DOWNLOAD = 2,
    MC_RESOURCE_PACK_ACCEPTED = 3,
    MC_RESOURCE_PACK_DOWNLOADED = 4,
    MC_RESOURCE_PACK_INVALID_URL = 5,
    MC_RESOURCE_PACK_FAILED_RELOAD = 6,
    MC_RESOURCE_PACK_DISCARDED = 7
} McResourcePackAction;

bool mc_client_state_resource_pack_respond(McClientState *state,
    const McUuid *id, int32_t action, McError *error);
/* Whether the server enforces secure chat (login packet). */
bool mc_client_state_enforces_secure_chat(const McClientState *state);

/* ===================================================== * MEDIUM LEVEL - protocol 47 (1.8.8)
 *
 * A bit-exact port of what the vanilla 1.8.8 client runs for its own player
 * every tick: EntityPlayerSP.onUpdate down to Entity.moveEntity, with the
 * World and Block queries it reads (collision boxes that depend on the
 * neighbours, liquids and their current, webs, slime, soul sand, ladders, the
 * world border, unloaded chunks). It shares the floating-point requirements
 * and the runtime probe of the 26.3 section above.
 *
 * A world and its players belong to one thread at a time.
 * ============================================================ */

#define MC188_PROTOCOL 47

typedef struct Mc188World Mc188World;
typedef struct Mc188Player Mc188Player;

typedef struct {
    double min_x, min_y, min_z;
    double max_x, max_y, max_z;
} Mc188Aabb;

/* Worlds. A new world is all air with every chunk loaded. A block state is
 * the raw 1.8.8 value, block id << 4 | metadata; get_block returns what the
 * client reads, so 0 outside 0..255, in an unloaded chunk and for a value
 * that is not a registered state (all unloaded chunks are one blank chunk: a
 * block that a piston pushes into one shows in each of them, as in the client).
 * set_block is the block change of S22 and S23: it fails outside the world, in
 * an unloaded chunk and for a value over 16 bits.
 *
 * After the first set_chunk_loaded call only the chunks marked loaded are: a
 * player over an unloaded one floats down at -0.1 per tick, as in the client.
 * Loading or unloading a chunk empties it, as S21 does before its data. The
 * client drops a player when the chunk it last ticked in is unloaded: it
 * stands still and sends nothing until it is reset (a respawn), or until the
 * session puts it back, which it tries every 30 ticks.
 *
 * set_border takes the border as it is this tick. The difficulty (S01, S07,
 * S41; NORMAL, 2, at first) matters when it is 0, PEACEFUL: the client feeds
 * itself. set_solid_entities copies the boxes of the boats, the only entities
 * that are solid in 1.8.8 (leave out the one the player rides). A boat
 * destroyed by S13 is still solid in the next tick: the player moves before
 * the client drops it. */
Mc188World *mc188_world_create(McError *error);
void mc188_world_destroy(Mc188World *world);
int32_t mc188_world_get_block(const Mc188World *world, int32_t x, int32_t y,
    int32_t z);
bool mc188_world_set_block(Mc188World *world, int32_t x, int32_t y, int32_t z,
    int32_t state, McError *error);
bool mc188_world_set_chunk_loaded(Mc188World *world, int32_t chunk_x,
    int32_t chunk_z, bool loaded, McError *error);
void mc188_world_set_difficulty(Mc188World *world, int32_t difficulty);
/* BiomeGenBase ids by z << 4 | x of a chunk no packet brought; false when it is
 * not loaded. Rain reads them. */
bool mc188_world_set_chunk_biomes(Mc188World *world, int32_t chunk_x,
    int32_t chunk_z, const uint8_t biomes[256]);
void mc188_world_set_border(Mc188World *world, double center_x,
    double center_z, double diameter);
bool mc188_world_set_solid_entities(Mc188World *world, const Mc188Aabb *boxes,
    size_t count, McError *error);

/* 1.8.8 keeps one set of mutable bounds per block type, and anvils and chests
 * collide with whatever bounds were computed last for their type, at any
 * position: looking at a block, or drawing it, recomputes them. FRESH (the
 * default) computes them for the block being collided with, which is what a
 * client gets while one orientation is in sight. SHARED is the literal
 * behaviour: they start as the block's constructor leaves them and change
 * when a ray trace, a pick or a selection box meets the block, or
 * touch_block_bounds (Block.setBlockBoundsBasedOnState) is called. */
typedef enum {
    MC188_BOUNDS_FRESH = 0,
    MC188_BOUNDS_SHARED = 1
} Mc188BoundsMode;

void mc188_world_set_bounds_mode(Mc188World *world, Mc188BoundsMode mode);
void mc188_world_touch_block_bounds(Mc188World *world, int32_t x, int32_t y,
    int32_t z);

/* The keys held this tick and where the mouse left the view (degrees, not
 * wrapped). sprint is the sprint key; double-tapping forward works too. */
typedef struct {
    bool forward, backward, left, right, jump, sneak, sprint;
    float yaw;
    float pitch;
    bool using_item; /* EntityPlayer.isUsingItem: eating, blocking, a bow */
} Mc188Input;

/* Positions are blocks, motion is blocks per tick. */
typedef struct {
    double x, y, z;
    double motion_x, motion_y, motion_z;
    float yaw, pitch;
    float fall_distance;
    bool on_ground;
    bool sprinting;
    bool sneaking;
    bool flying;
    bool collided_horizontally;
    bool collided_vertically;
    bool in_water;
    bool in_web;
} Mc188State;

/* The player of a world, which outlives it. reset snaps it to a state (a
 * spawn) and restarts every timer; attributes, effects and abilities other
 * than flying are kept.
 *
 * tick is EntityPlayerSP.onUpdate: one 50 ms tick from the keys to the
 * packets. The serverbound PLAY packets go to out in send order (0x03 to
 * 0x06 movement, 0x0B entity action, 0x13 abilities); out may be NULL. It
 * fails only for invalid arguments or when memory runs out, and then the
 * state is not the vanilla one. */
Mc188Player *mc188_player_create(Mc188World *world, McError *error);
void mc188_player_destroy(Mc188Player *player);
void mc188_player_reset(Mc188Player *player, const Mc188State *state);
void mc188_player_state(const Mc188Player *player, Mc188State *state);
Mc188Aabb mc188_player_box(const Mc188Player *player);
bool mc188_player_tick(Mc188Player *player, const Mc188Input *input,
    McPacketOutFn out, void *userdata, McError *error);

/* What the server changes on the client's player.
 *
 * set_entity_id: the id of Join Game, sent in entity actions.
 * teleport: S08PacketPlayerPosLook. flags 1 x, 2 y, 4 z, 8 yaw, 16 pitch are
 *   relative; an absolute axis stops the motion on it. Answers with a 0x06
 *   packet that carries the resulting position and on_ground false.
 * velocity: S12PacketEntityVelocity, in 1/8000 block per tick.
 * explosion: the motion of S27PacketExplosion, added to the player's.
 * set_abilities: S39PacketPlayerAbilities (flags 1 invulnerable, 2 flying,
 *   4 allow flying, 8 creative).
 * set_health: S06PacketUpdateHealth. At 0 health the keys are not read, and
 *   after 20 ticks the client stops ticking the player.
 * set_effects: the effects that act on the client's movement: the Jump Boost
 *   amplifier or -1 for none, and Blindness. Speed and Slowness arrive as
 *   attribute modifiers.
 * set_entity_flags: the entity flags of S1CPacketEntityMetadata; only the
 *   sprinting bit (8) acts on the client's own player.
 * set_depth_strider: the highest Depth Strider level worn.
 * set_spectator: the spectator game mode. */
void mc188_player_set_entity_id(Mc188Player *player, int32_t entity_id);
void mc188_player_teleport(Mc188Player *player, double x, double y, double z,
    float yaw, float pitch, uint8_t flags, McPacketOutFn out, void *userdata);
void mc188_player_velocity(Mc188Player *player, int16_t x, int16_t y,
    int16_t z);
void mc188_player_explosion(Mc188Player *player, float x, float y, float z);
void mc188_player_set_abilities(Mc188Player *player, uint8_t flags,
    float fly_speed, float walk_speed);
void mc188_player_set_health(Mc188Player *player, float health, int32_t food);
void mc188_player_set_effects(Mc188Player *player,
    int32_t jump_boost_amplifier, bool blindness);
void mc188_player_set_entity_flags(Mc188Player *player, uint8_t flags);
void mc188_player_set_depth_strider(Mc188Player *player, int32_t level);
void mc188_player_set_spectator(Mc188Player *player, bool spectator);

/* S20PacketEntityProperties for generic.movementSpeed: the base and the
 * modifiers replace what the client had, its own sprint modifier included.
 * Fails, changing nothing, for more than MC188_MAX_MODIFIERS, an operation
 * over 2 or a repeated UUID. */
#define MC188_MAX_MODIFIERS 32

typedef struct {
    uint64_t uuid_msb, uuid_lsb;
    double amount;
    uint8_t operation; /* 0 add, 1 add multiplied base, 2 multiply total */
} Mc188Modifier;

bool mc188_player_set_speed_attribute(Mc188Player *player, double base,
    const Mc188Modifier *modifiers, size_t count);

/* EntityPlayer.attackTargetEntityWithCurrentItem, as far as it moves the
 * attacker: hitting while sprinting, or with Knockback, multiplies the
 * horizontal motion by 0.6 and stops the sprint. The client applies it only
 * when the target's attackEntityFrom returns true on its side: other players,
 * boats, minecarts, end crystals and fireballs, never mobs. */
void mc188_player_attack(Mc188Player *player, bool target_accepts,
    int32_t knockback_level);

/* ---- 1.8.8 items ---------------------------------------------------------
 *
 * ItemStack as the 1.8.8 wire carries it. id -1 is the empty slot. nbt is the
 * named root tag, owned by the stack, NULL without one. read and write are
 * PacketBuffer.readItemStackFromBuffer and writeItemStackToBuffer. */
typedef struct {
    int32_t id;
    int32_t count;
    int32_t damage; /* the metadata of a block item */
    unsigned char *nbt;
    size_t nbt_size;
} Mc188ItemStack;

void mc188_item_stack_init(Mc188ItemStack *stack);
void mc188_item_stack_clear(Mc188ItemStack *stack);
bool mc188_item_stack_copy(Mc188ItemStack *to, const Mc188ItemStack *from,
    McError *error);
bool mc188_item_stack_read(Mc188ItemStack *stack, McReader *reader,
    McError *error);
bool mc188_item_stack_write(const Mc188ItemStack *stack, McPacket *packet);

/* ---- 1.8.8 world: packets, light, biomes ---------------------------------
 *
 * Feeds one clientbound PLAY packet to the world: blocks, chunks, light,
 * border, time, block events, block entities and every entity other than the
 * local player. Ids the world does not use are accepted and ignored. */
bool mc188_world_apply_packet(Mc188World *world, int32_t packet_id,
    const unsigned char *payload, size_t size, McError *error);
/* World.getLightFor, 0..15. */
int32_t mc188_world_light(const Mc188World *world, int32_t x, int32_t y,
    int32_t z, bool sky);
int32_t mc188_world_biome(const Mc188World *world, int32_t x, int32_t z);
/* Changes whenever the blocks or the light of a 16x16x16 section do, for a
 * renderer's mesh cache; 0 in an unloaded chunk. A chunk that comes back never
 * repeats a value. Only the section itself counts: a mesh that also reads the
 * blocks or the light next to it has to watch those sections too. */
uint64_t mc188_world_section_revision(const Mc188World *world, int32_t section_x,
    int32_t section_y, int32_t section_z);
/* The NBT a packet gave the block entity at a position, or false: what S35
 * carried, or for a sign Text1 to Text4 with the JSON lines of S33. Borrowed
 * until the next packet. A flower pot without any holds the plant of its
 * block's metadata (BlockFlowerPot.createNewTileEntity). */
bool mc188_world_block_entity(const Mc188World *world, int32_t x, int32_t y,
    int32_t z, McBytes *nbt);

/* World.getWorldInfo. Rain and thunder are never interpolated in 1.8.8: the
 * value of S2B is both the previous and the current one. thunder is the raw
 * strength; World.getThunderStrength multiplies it by the rain. */
typedef struct {
    int32_t dimension; /* -1, 0, 1 */
    bool has_sky, flat, hardcore;
    int32_t difficulty;
    int64_t age, time_of_day;
    bool daylight_cycle;
    float rain, thunder;
    int32_t spawn_x, spawn_y, spawn_z;
} Mc188WorldInfo;

void mc188_world_info(const Mc188World *world, Mc188WorldInfo *info);

/* WorldBorder as it is now: its sides, and while it moves (S44) the diameter
 * it goes to, the milliseconds left and the speed in blocks per millisecond. */
typedef struct {
    double min_x, min_z, max_x, max_z;
    double diameter, target_diameter, speed;
    int64_t remaining;
    int32_t warning_time, warning_distance;
} Mc188Border;

void mc188_world_border(const Mc188World *world, Mc188Border *border);

/* The cracks other players make (S25): stage 0..9. Those not renewed for 400
 * ticks go away. The local player's are in mc188_player_break_state. */
typedef struct {
    int32_t breaker_id;
    int32_t x, y, z;
    int32_t stage;
} Mc188BlockBreak;

size_t mc188_world_block_break_count(const Mc188World *world);
bool mc188_world_block_break(const Mc188World *world, size_t index,
    Mc188BlockBreak *progress);

/* The client keeps repairing light around the players within its render
 * distance, 2..32 chunks (12 at first). */
void mc188_world_set_view_distance(Mc188World *world, int32_t chunks);
/* For replays: the time the border moves by, in milliseconds (negative for the
 * system clock, the default), and the seed of World.rand, which picks the
 * block near a player that has its light checked each tick. */
void mc188_world_set_clock(Mc188World *world, int64_t milliseconds);
void mc188_world_set_random_seed(Mc188World *world, int64_t seed);

/* World.updateEntities and WorldClient.tick: one tick of every entity in the
 * client's list order, the local player among them, then of the block
 * entities (moving pistons). player may be NULL. mc188_player_tick is the
 * player's part alone. */
bool mc188_world_tick(Mc188World *world, Mc188Player *player,
    const Mc188Input *input, McPacketOutFn out, void *userdata, McError *error);

/* World.addBlockEvent (S24): what the client does for a piston, a note block,
 * a chest lid. Only pistons change a world: from then on the blocks they move
 * are piston_extension (36), push the player, and are put down by the third
 * mc188_world_tick. */
bool mc188_world_block_event(Mc188World *world, int32_t x, int32_t y,
    int32_t z, int32_t block_id, uint8_t data1, uint8_t data2, McError *error);

/* TileEntityPiston: a block on the move, at the position it goes to. It is
 * drawn (progress - 1) blocks along side when extending and (1 - progress)
 * when not, progress being prev_progress + (progress - prev_progress) *
 * partial_tick. head: the piston base itself, drawn still while its head comes
 * back. */
typedef struct {
    int32_t x, y, z;
    int32_t state;
    int32_t side; /* where the piston faces, as in Mc188Hit */
    bool extending;
    bool head;
    float prev_progress, progress;
} Mc188MovingBlock;

/* The number of moving blocks, in the order they tick; the first capacity of
 * them go to blocks, which may be NULL. */
size_t mc188_world_moving_blocks(const Mc188World *world, Mc188MovingBlock *blocks,
    size_t capacity);

/* ---- 1.8.8 entities ------------------------------------------------------ */
typedef enum {
    MC188_ENTITY_PLAYER = 0, /* S0C */
    MC188_ENTITY_MOB,        /* S0F; type is the mob id */
    MC188_ENTITY_OBJECT,     /* S0E; type is the object id */
    MC188_ENTITY_XP_ORB,     /* S11; data is the value */
    MC188_ENTITY_PAINTING,   /* S10; data is the side, title the name */
    MC188_ENTITY_LIGHTNING   /* S2C */
} Mc188EntityKind;

/* An entity after its last tick. prev_* are the values one tick earlier: a
 * renderer draws prev + (value - prev) * partial_tick. */
typedef struct {
    int32_t id;
    Mc188EntityKind kind;
    int32_t type;
    int32_t data;
    McUuid uuid;        /* players */
    const char *title;  /* paintings, or NULL */
    double x, y, z, prev_x, prev_y, prev_z;
    double motion_x, motion_y, motion_z;
    float yaw, pitch, prev_yaw, prev_pitch;
    float head_yaw, prev_head_yaw, body_yaw, prev_body_yaw;
    float limb_swing, limb_swing_amount, prev_limb_swing_amount;
    float swing_progress, prev_swing_progress;
    float width, height, eye_height;
    bool on_ground, burning, sneaking, sprinting, using_item, invisible;
    int32_t ticks_existed, hurt_time;
    int32_t death_time; /* deathTime; of an ender dragon its deathTicks */
    float max_health;   /* 0 for what is no EntityLivingBase; metadata 6 is the health */
    int32_t vehicle_id, rider_id; /* -1 for none */
    int32_t leash_id; /* EntityLiving.getLeashedToEntity, or -1 */
    int32_t fuse; /* of primed TNT and of a lit minecart with TNT, otherwise -1 */
    bool is_dead;
} Mc188EntityState;

size_t mc188_world_entity_count(const Mc188World *world);
/* In the client's list order, without the local player. */
bool mc188_world_entity_at(const Mc188World *world, size_t index,
    Mc188EntityState *state);
bool mc188_world_entity(const Mc188World *world, int32_t entity_id,
    Mc188EntityState *state);

/* One DataWatcher entry. type: 0 byte, 1 short, 2 int (integer), 3 float
 * (number), 4 string, 5 item, 6 block position (integers), 7 rotation
 * (numbers). Borrowed until the next packet. */
typedef struct {
    int32_t type;
    int32_t integer, integers[3];
    float number, numbers[3];
    McBytes string;
    const Mc188ItemStack *item;
} Mc188Metadata;

bool mc188_world_entity_metadata(const Mc188World *world, int32_t entity_id,
    int32_t index, Mc188Metadata *value);
/* slot 0 held item, 1 boots, 2 leggings, 3 chestplate, 4 helmet (S04); NULL
 * when empty. */
const Mc188ItemStack *mc188_world_entity_equipment(const Mc188World *world,
    int32_t entity_id, int32_t slot);
/* What the client animates of an entity by itself, before and after the last
 * tick (a renderer draws before + (now - before) * partial_tick), with the
 * counters that go with it. By class, 0 where nothing is said:
 *   player         the point its cape follows: x, y, z
 *   chicken        the turn of its wings, how far they open
 *   slime, magma cube   how much it is squeezed
 *   creeper        ticks since it was lit, 0..30
 *   wolf           how far it tilts its head, how long it has been shaking;
 *                  ticks 0: its fur is wet
 *   horse          how far its head is down, how far it rears, how open its
 *                  mouth is; ticks 0: since it began to wag its tail, 0 when still
 *   squid          pitch, yaw, the point of its stroke (0..2 pi), the angle of
 *                  its tentacles
 *   guardian       its tail, how far its spikes are out; ticks 0: of its beam
 *   wither         pitch of the head on its right and on its left, their yaw
 *   ender dragon   the beat of its wings
 *   sheep          ticks 0: left of the grass it eats, from 40
 *   iron golem     ticks 0: left of its blow, from 10; ticks 1: of the rose
 *   rabbit         ticks 0: of its jump; ticks 1: how many it takes, 0 for none */
typedef struct {
    double before[4], now[4];
    int32_t ticks[2];
} Mc188EntityPose;

bool mc188_world_entity_pose(const Mc188World *world, int32_t entity_id,
    Mc188EntityPose *pose);
/* EntityDragon.ringBuffer: the yaw and the height an ender dragon had as many
 * of its ticks ago. Its neck and its tail follow them. */
#define MC188_DRAGON_TRAIL 32
bool mc188_world_dragon_trail(const Mc188World *world, int32_t entity_id,
    double trail[MC188_DRAGON_TRAIL][2]);
/* Whom a guardian aims its beam at, whose a fishing hook is, or the crystal
 * that heals an ender dragon; -1 for none. target, which may be NULL, is its
 * state, kept even once it has left the world; zeros for the local player. */
int32_t mc188_world_entity_target(const Mc188World *world, int32_t entity_id,
    Mc188EntityState *target);
/* The bed another player sleeps in (S0A), or false. */
bool mc188_world_entity_bed(const Mc188World *world, int32_t entity_id,
    int32_t bed[3]);
/* Restarts Math.random and the java.util.Random of every entity, the ones
 * that spawn later included. The vanilla client seeds them from the clock. */
void mc188_world_set_seed(Mc188World *world, int64_t seed);

/* What the local player rides or sleeps in. A bed leaves it awake with
 * sleep_ticks over 0 while the screen fades in again. */
typedef struct {
    int32_t vehicle_id;     /* -1 for none */
    bool jump_bar;          /* on a saddled horse: jump charges its leap */
    float horse_jump_power; /* 0..1, the bar */
    bool sleeping;
    int32_t sleep_ticks;    /* 0..100 */
    int32_t bed[3];
} Mc188MountState;

void mc188_player_mount(const Mc188Player *player, Mc188MountState *state);
/* The "Leave Bed" button: C0B STOP_SLEEPING. The server answers with S0B. */
void mc188_player_leave_bed(Mc188Player *player, McPacketOutFn out,
    void *userdata);

/* ---- 1.8.8 aim ------------------------------------------------------------ */
typedef enum {
    MC188_HIT_MISS = 0,
    MC188_HIT_BLOCK,
    MC188_HIT_ENTITY
} Mc188HitType;

/* MovingObjectPosition. side: 0 down, 1 up, 2 north, 3 south, 4 west, 5 east.
 * A field that is null in vanilla holds -1, or 0 for a position: an entity has
 * no block and no side, an entity too far away to hit is a MISS without a
 * side. */
typedef struct {
    Mc188HitType type;
    int32_t x, y, z;
    int32_t side;
    double hit_x, hit_y, hit_z;
    int32_t entity_id;
} Mc188Hit;

/* World.rayTraceBlocks. False when it returns null; hit is then a MISS without
 * a side. Block bounds change as MC188_BOUNDS_SHARED says. */
bool mc188_world_ray_trace(Mc188World *world, const double from[3],
    const double to[3], bool stop_on_liquid, bool ignore_without_box,
    bool return_last_uncollidable, Mc188Hit *hit);
/* EntityRenderer.getMouseOver: Minecraft.objectMouseOver, false when it is null.
 * partial_tick is 1 in the pick of Minecraft.runTick. The ray starts between
 * the last two ticks; it follows the pitch of mc188_player_look at once, and
 * the yaw only from the next tick, as the 1.8.8 client does (getLook reads
 * rotationYawHead). A box of mc188_world_set_solid_entities has entity_id -1. */
bool mc188_player_pick(Mc188Player *player, float partial_tick, Mc188Hit *hit);
/* Entity.setAngles: the mouse left the view at these angles, between ticks. The
 * next tick takes its own from the input. */
void mc188_player_look(Mc188Player *player, float yaw, float pitch);
/* PlayerControllerMP.setGameType, as far as the reach: 0 survival, 1 creative,
 * 2 adventure, 3 spectator. */
void mc188_player_set_game_mode(Mc188Player *player, int32_t game_mode);
/* The box the client outlines around the aimed block: RenderGlobal's
 * drawSelectionBox before it grows it by 0.002F and moves it to the camera.
 * box is min x, y, z, max x, y, z. False where it draws nothing: air, or
 * outside the world border. */
bool mc188_world_selection_box(Mc188World *world, int32_t x, int32_t y,
    int32_t z, double box[6]);

/* ---- 1.8.8 player: packets, inventory ------------------------------------- */

/* Feeds one clientbound PLAY packet to the local player: position, velocity,
 * explosion, abilities, health, effects, attributes, metadata, game mode. The
 * answers go to out. Ids the player does not use are accepted and ignored.
 *
 * Give S01, S07 and S27 to mc188_world_apply_packet first: the player spawns in
 * the world they leave. S07, and the first S01, make a new player as vanilla
 * does: attributes, effects, abilities, experience and inventory start over, the
 * metadata is kept. A later S01 keeps the player but, unlike vanilla's, in the
 * new world: there it goes on colliding with the world it left until an S07.
 * Both bring GuiDownloadTerrain, which the first S08 closes.
 *
 * A packet finds the player looking where the mouse left the view: say it with
 * mc188_player_look first. S08 turns him: take yaw and pitch from
 * mc188_player_state before the next tick, or its input turns him back. */
bool mc188_player_apply_packet(Mc188Player *player, int32_t packet_id,
    const unsigned char *payload, size_t size, McPacketOutFn out,
    void *userdata, McError *error);
/* The profile id of Login Success; NULL for none. S38 carries the game mode
 * that decides EntityPlayer.isSpectator under it: no clipping, no ladders. It
 * also tells the player's own pets. */
void mc188_player_set_uuid(Mc188Player *player, const McUuid *uuid);

/* The packets' side of the player. The three timers count down in the tick;
 * hearts blink while hurt_resistant_time / 3 is odd. */
typedef struct {
    int32_t entity_id;
    int32_t game_mode; /* PlayerControllerMP.currentGameType, -1 for NOT_SET */
    bool spectator;    /* EntityPlayer.isSpectator */
    bool invulnerable, flying, allow_flying, creative;
    float fly_speed, walk_speed;
    float health, max_health, absorption;
    int32_t food;
    float saturation;
    int32_t armor, air; /* air: 300 is full, bubbles show below */
    float xp_progress;
    int32_t xp_level, xp_total;
    int32_t hurt_time, hurt_resistant_time, death_time;
    uint8_t flags;      /* entity flags: 1 burning, 8 sprinting, 32 invisible */
    uint8_t skin_parts;
    int32_t arrows, score, potion_color;
    bool potion_ambient, reduced_debug;
    int32_t view_entity; /* whose eyes the client looks through (S43) */
} Mc188PlayerInfo;

void mc188_player_info(const Mc188Player *player, Mc188PlayerInfo *info);

/* SharedMonsterAttributes the player has (S20), modifiers applied. */
typedef enum {
    MC188_MAX_HEALTH = 0,
    MC188_KNOCKBACK_RESISTANCE,
    MC188_MOVEMENT_SPEED,
    MC188_ATTACK_DAMAGE,
    MC188_ATTRIBUTES
} Mc188Attribute;

double mc188_player_attribute(const Mc188Player *player, Mc188Attribute attribute);

/* PotionEffect, from S1D. id is Potion.id, 1..23: 3 haste, 4 mining fatigue,
 * 16 night vision. An effect stays, at duration 0, until S1E takes it away.
 * endless is a duration of 32767, shown as **:**. */
#define MC188_EFFECT_IDS 23
typedef struct {
    int32_t id;
    int32_t amplifier; /* -128..127, 0 is level I */
    int32_t duration;  /* ticks */
    bool particles, endless;
} Mc188Effect;

/* False when the effect is not active. */
bool mc188_player_effect(const Mc188Player *player, int32_t id,
    Mc188Effect *effect);
/* In the order the inventory screen lists them. */
size_t mc188_player_effect_count(const Mc188Player *player);
bool mc188_player_effect_at(const Mc188Player *player, size_t index,
    Mc188Effect *effect);

/* InventoryPlayer, owned by the player: slots 0..8 hotbar, 9..35 main,
 * 36..39 boots, leggings, chestplate, helmet. Slots are NULL when empty. The
 * worn boots feed Depth Strider, the held item everything it acts on: until a
 * slot is first set, by this call or by the server, Depth Strider is what
 * mc188_player_set_depth_strider says. Stacks handed out here and below are
 * the player's own: read them before the next call on the player. */
#define MC188_INVENTORY_SLOTS 40
const Mc188ItemStack *mc188_player_inventory_slot(const Mc188Player *player,
    int32_t slot);
bool mc188_player_set_inventory_slot(Mc188Player *player, int32_t slot,
    const Mc188ItemStack *stack, McError *error);
int32_t mc188_player_selected_slot(const Mc188Player *player);
void mc188_player_set_selected_slot(Mc188Player *player, int32_t slot);
const Mc188ItemStack *mc188_player_held_item(const Mc188Player *player);
/* ItemStack.animationsToGo: ticks left, from 5, of the pop of a hotbar item
 * that just arrived. */
int32_t mc188_player_slot_animation(const Mc188Player *player, int32_t slot);
/* Entity.rand of the player, seeded from the clock in vanilla: Unbreaking,
 * Respiration and dropped items draw from it. */
void mc188_player_set_random_seed(Mc188Player *player, int64_t seed);

/* The open container. Window 0 is the player's own inventory, always there.
 * type is the S2D string ("minecraft:chest", "EntityHorse", ...), title its
 * chat JSON; both are borrowed until the window changes. */
typedef struct {
    int32_t window_id;
    const char *type;
    const char *title;
    int32_t slot_count; /* the container's slots, then the player's 36 */
    int32_t entity_id;  /* the horse, or -1 */
} Mc188WindowInfo;

void mc188_player_window(const Mc188Player *player, Mc188WindowInfo *info);

/* Minecraft.currentScreen. The game over screen and the bed's are there
 * whenever nothing else is and the player is dead or asleep. */
typedef enum {
    MC188_SCREEN_NONE = 0, /* the game has the keys and the mouse */
    MC188_SCREEN_LOADING,  /* "Downloading terrain" */
    MC188_SCREEN_WINDOW,   /* the one the server opened */
    MC188_SCREEN_INVENTORY,
    MC188_SCREEN_CREATIVE,
    MC188_SCREEN_CHAT,     /* these two are the application's own */
    MC188_SCREEN_MENU,
    MC188_SCREEN_GAME_OVER,
    MC188_SCREEN_BED,
    MC188_SCREEN_SIGN      /* the editor the server opens for a new sign */
} Mc188Screen;

Mc188Screen mc188_player_screen(const Mc188Player *player);
/* The application shows a screen of its own: CHAT, or MENU for what a portal
 * leaves open (a menu, a book). NONE when it is gone, which does nothing if a
 * window took its place meanwhile; NONE is also the Done button of the sign
 * editor. The hands and the keys rest
 * behind it, but what is being eaten or blocked with stays in use.
 * INVALID_STATE while another screen is up. */
bool mc188_player_show_screen(Mc188Player *player, Mc188Screen screen,
    McPacketOutFn out, void *userdata, McError *error);
/* GuiEditSign, which S36 brings up: the place of the sign and its four lines as
 * chat JSON, borrowed until one is set or the screen goes; false without it.
 * The server's own changes to that sign wait meanwhile. However the screen goes
 * (show_screen NONE, a window, another dimension), C12 takes the lines to the
 * server. */
bool mc188_player_sign(const Mc188Player *player, int32_t position[3],
    const char *lines[4]);
/* A line becomes this plain UTF-8 text, in the world too. The screen of the
 * client takes no more than 90 pixels of its font, and no section sign. */
bool mc188_player_set_sign_line(Mc188Player *player, int32_t line,
    const char *text, McError *error);
/* NULL when empty. */
const Mc188ItemStack *mc188_player_window_slot(const Mc188Player *player,
    int32_t slot);
const Mc188ItemStack *mc188_player_carried_item(const Mc188Player *player);
/* S31: furnace and brewing progress, enchantment levels, beacon effects. 0 of
 * an anvil is its cost, which the client computes. */
int32_t mc188_player_window_property(const Mc188Player *player, int32_t index);
/* PlayerControllerMP.windowClick: predicts Container.slotClick and sends C0E.
 * slot -999 is outside the window; mode 0..6 as on the wire. Crafting grids,
 * anvils and villagers show their result at once, as in the client. In the
 * creative inventory (open_inventory) it is GuiContainerCreative's click, which
 * sends C10 instead; slot 45 is its bin. */
bool mc188_player_window_click(Mc188Player *player, int32_t slot,
    int32_t button, int32_t mode, McPacketOutFn out, void *userdata,
    McError *error);
/* EntityPlayerSP.closeScreen: C0D, then window 0. */
bool mc188_player_close_window(Mc188Player *player, McPacketOutFn out,
    void *userdata, McError *error);
/* The inventory key: C16, then the player's own inventory is the screen. In
 * creative that is the creative inventory, which keeps the server's copy up to
 * date with C10; on a horse the key only sends C0B. Nothing happens while a
 * window is open. */
bool mc188_player_open_inventory(Mc188Player *player, McPacketOutFn out,
    void *userdata, McError *error);
/* A click on an item of the creative inventory's tabs, NULL for an empty
 * cell: mode 0 takes one or lets go, 1 takes a stack, 2 puts it in hotbar slot
 * button, 3 picks it, 4 drops it. INVALID_STATE without that screen. */
bool mc188_player_creative_take(Mc188Player *player,
    const Mc188ItemStack *stack, int32_t button, int32_t mode,
    McPacketOutFn out, void *userdata, McError *error);
/* The buttons of the windows that have some; INVALID_STATE in another window.
 * rename_item: the text of the anvil's field, cut to 30 characters, "" for the
 *   item's own name (MC|ItemName). Placing an item does it by itself.
 * enchant: option 0..2, when the client thinks it can be paid (C11).
 * select_trade: the offer of a villager that is shown (MC|TrSel).
 * choose_beacon: confirms two potion ids (MC|Beacon) and leaves the screen
 *   without a C0D, as the client does. */
bool mc188_player_rename_item(Mc188Player *player, const char *name,
    McPacketOutFn out, void *userdata, McError *error);
bool mc188_player_enchant(Mc188Player *player, int32_t option,
    McPacketOutFn out, void *userdata, McError *error);
bool mc188_player_select_trade(Mc188Player *player, int32_t index,
    McPacketOutFn out, void *userdata, McError *error);
bool mc188_player_choose_beacon(Mc188Player *player, int32_t primary,
    int32_t secondary, McPacketOutFn out, void *userdata, McError *error);

/* ---- 1.8.8 hands: PlayerControllerMP and the input of Minecraft.runTick ---- */

/* One tick of input. The held states are keys; the counts are how many times
 * a key or button went down since the last tick, as KeyBinding.isPressed
 * counts them. hotbar is a slot 0..8 chosen this tick or -1. */
typedef struct {
    Mc188Input keys;
    bool attack, use;
    int32_t attack_presses, use_presses, pick_presses;
    int32_t drop_presses;
    bool drop_whole_stack;
    int32_t hotbar;
} Mc188SessionInput;

/* PlayerControllerMP.updateController: sends C09 when the slot changed. */
bool mc188_player_update_controller(Mc188Player *player, McPacketOutFn out,
    void *userdata, McError *error);
/* The key and mouse part of Minecraft.runTick: hotbar keys, dropping, the
 * clicks (clickMouse, rightClickMouse, middleClickMouse), the held buttons
 * (sendClickBlockToController, onStoppedUsingItem) and their two timers. hit
 * is this tick's objectMouseOver.
 *
 * Two things a client changes besides the world and the stacks: a right click
 * on a horse turns the player the way the horse looks, which the tick after it
 * keeps whatever its input says, so read the view back from mc188_player_state;
 * and a book, or a command block in creative mode, brings up a screen of the
 * application's own (mc188_player_screen_request). That one counts as closed
 * within the tick: the keys still to come are dropped, as they are when a screen
 * opens, and attack has to be pressed again. To keep it up, show it.
 *
 * Behind a window, the loading screen, the game over screen and the bed's the
 * hands do nothing. mc188_session_tick lets go of the movement keys there too. */
bool mc188_player_handle_input(Mc188Player *player,
    const Mc188SessionInput *input, const Mc188Hit *hit, McPacketOutFn out,
    void *userdata, McError *error);
/* What the last handle_input asked the application to show: the writable book in
 * the hand, or a command block, of the world or of a minecart (entity_id, or
 * -1). */
typedef enum {
    MC188_REQUEST_NONE = 0,
    MC188_REQUEST_BOOK,
    MC188_REQUEST_COMMAND_BLOCK
} Mc188ScreenRequest;

Mc188ScreenRequest mc188_player_screen_request(const Mc188Player *player,
    int32_t position[3], int32_t *entity_id);
/* The block being broken and its crack stage 0..9; false without one. */
bool mc188_player_break_state(const Mc188Player *player, int32_t position[3],
    int32_t *stage);
/* PlayerControllerMP.curBlockDamageMP: the block breaks at 1. */
float mc188_player_break_progress(const Mc188Player *player);
/* EntityPlayer.getItemInUse and getItemInUseCount: the stack being eaten,
 * drunk, drawn or blocked with, NULL without one. The count starts at
 * getMaxItemUseDuration and goes on below 0 until the server ends it. */
const Mc188ItemStack *mc188_player_item_in_use(const Mc188Player *player,
    int32_t *ticks_left);
/* FoodStats.getFoodLevel: a bitten cake counts before the server's S06. */
int32_t mc188_player_food(const Mc188Player *player);

/* What a renderer draws of the local player, besides where he is. prev_* are
 * the values one tick earlier: draw prev + (value - prev) * partial_tick. The
 * last three are EntityRenderer's and ItemRenderer's: handle_input moves them,
 * the tick all the rest. fov is that of the eyes one looks through (S43). */
typedef struct {
    float swing_progress, prev_swing_progress; /* below prev: add 1 */
    float body_yaw, prev_body_yaw;             /* renderYawOffset */
    float head_yaw, prev_head_yaw;
    float limb_swing, limb_swing_amount, prev_limb_swing_amount;
    float walked, prev_walked; /* distanceWalkedModified: the view bobs with it */
    float camera_yaw, prev_camera_yaw, camera_pitch, prev_camera_pitch;
    float arm_yaw, prev_arm_yaw, arm_pitch, prev_arm_pitch; /* renderArmYaw */
    float portal, prev_portal;   /* timeInPortal: 0..1, of a portal or of nausea */
    double cape[3], prev_cape[3]; /* chasingPosX..Z */
    float fov, prev_fov;         /* fovModifierHand: the angle is multiplied by it */
    float equipped, prev_equipped; /* equippedProgress: 0 is below the screen */
    const Mc188ItemStack *in_hand; /* itemToRender, or NULL */
} Mc188PlayerView;

void mc188_player_view(const Mc188Player *player, Mc188PlayerView *view);

/* ---- 1.8.8 session --------------------------------------------------------
 *
 * An McClient on protocol 47 that feeds every PLAY packet to its world,
 * player and inventory and sends what they produce: the 1.8.8 McSession, with
 * the same return values.
 *
 * Poll until it returns 0, then tick, 20 times a second: Minecraft.runTick, the
 * aim first, then the hands, the player and the rest of the world. Packets (S08)
 * and ticks (a vehicle, a click on a horse) can turn the player: give the view
 * to mc188_player_look before the poll and start the next input from the yaw
 * and pitch of mc188_player_state. Behind a screen the mouse turns nothing. Ask
 * for a respawn with mc_client_request_respawn. */
typedef struct Mc188Session Mc188Session;

typedef struct {
    int32_t entity_id;
    int32_t game_mode; /* 0 survival, 1 creative, 2 adventure, 3 spectator */
    int32_t dimension; /* -1, 0, 1 */
    int32_t difficulty;
    bool hardcore;
    int64_t world_age, time_of_day;
    float rain, prev_rain, thunder, prev_thunder;
    int32_t spawn_x, spawn_y, spawn_z;
    float health, max_health, absorption;
    int32_t food;
    float saturation;
    int32_t armor, air;
    float xp_progress;
    int32_t xp_level, xp_total;
} Mc188SessionInfo;

Mc188Session *mc188_session_create(char *error, size_t error_size);
void mc188_session_destroy(Mc188Session *session);
/* Returns in PLAY, before the S01. A session connects again after
 * mc_client_disconnect(). */
int mc188_session_connect(Mc188Session *session, const char *host,
    uint16_t port, const char *username, char *error, size_t error_size);
int mc188_session_poll(Mc188Session *session, uint32_t timeout_ms, char *error,
    size_t error_size);
int mc188_session_tick(Mc188Session *session, const Mc188SessionInput *input,
    char *error, size_t error_size);
McClient *mc188_session_client(Mc188Session *session);
Mc188World *mc188_session_world(Mc188Session *session);
Mc188Player *mc188_session_player(Mc188Session *session);
/* Counts logins and dimension changes: the world is another one. */
uint64_t mc188_session_level_revision(const Mc188Session *session);
void mc188_session_info(const Mc188Session *session, Mc188SessionInfo *info);
/* on_packet sees each packet after the world and the player had it: chat,
 * titles, the tab list, scoreboards, maps and statistics are the
 * application's. */
void mc188_session_set_callbacks(Mc188Session *session,
    const McCallbacks *callbacks, void *userdata);
/* The "Downloading terrain" screen: from a login or a dimension change to the
 * first S08. The tick reads no input meanwhile, nor at 0 health. */
bool mc188_session_loading(const Mc188Session *session);
/* C15PacketClientSettings, sent after each login and by this call in PLAY; the
 * view distance reaches the world too. At first: en_US, 12 chunks, full chat
 * with colors, every skin part. */
int mc188_session_set_client_information(Mc188Session *session,
    const McClientInformation *information, char *error, size_t error_size);

/* S48: what the server list entry says about resource packs. PROMPT, the
 * default, sends nothing until the application answers. ENABLED accepts at
 * once, DISABLED declines. After an acceptance the application downloads the
 * pack and reports LOADED or FAILED. The status goes out with the hash of the
 * last S48; it fails without one. */
typedef enum {
    MC188_PACKS_PROMPT = 0,
    MC188_PACKS_ENABLED,
    MC188_PACKS_DISABLED
} Mc188ResourcePacks;

typedef enum {
    MC188_PACK_LOADED = 0,
    MC188_PACK_DECLINED,
    MC188_PACK_FAILED,
    MC188_PACK_ACCEPTED
} Mc188ResourcePackStatus;

void mc188_session_set_resource_packs(Mc188Session *session,
    Mc188ResourcePacks policy);
int mc188_session_resource_pack_status(Mc188Session *session,
    Mc188ResourcePackStatus status, char *error, size_t error_size);

/* ===================================================== * PHYSICS BY VERSION
 *
 * One selector, the version name, picks a protocol and its movement backend,
 * so an application ticks either without branching:
 *
 *   const McPhysics *physics = mc_physics_by_name("1.8.8");  protocol 47
 *   const McPhysics *physics = mc_physics_by_name("26.3");   protocol 777
 *
 * A backend covers the local player's movement only; the connection stays in
 * McClient or McSession. Lookups return NULL for an unknown version.
 * ============================================================ */

typedef struct McPhysicsPlayer McPhysicsPlayer;
typedef struct McPhysicsWorld McPhysicsWorld;

/* 1.8.8 ignores attack and reads use as "using an item"; 26.3 reads sneak as
 * its shift key. */
typedef struct {
    bool forward, backward, left, right, jump, sneak, sprint;
    float yaw, pitch;
    bool use, attack;
} McPhysicsInput;

/* pose and flags are 26.3 only (0 for 1.8.8). */
typedef struct {
    double x, y, z;
    double motion_x, motion_y, motion_z;
    double fall_distance;
    float yaw, pitch;
    bool on_ground, sprinting, sneaking;
    bool collided_horizontally, collided_vertically;
    int32_t pose;
    uint32_t flags;
} McPhysicsState;

typedef struct {
    const char *name;
    int protocol;
    McPhysicsWorld *(*world_create)(McError *error);
    void (*world_destroy)(McPhysicsWorld *world);
    bool (*world_set_block)(McPhysicsWorld *world, int32_t x, int32_t y,
        int32_t z, int32_t state, McError *error);
    int32_t (*world_get_block)(const McPhysicsWorld *world, int32_t x,
        int32_t y, int32_t z);
    McPhysicsPlayer *(*player_create)(McPhysicsWorld *world, McError *error);
    void (*player_destroy)(McPhysicsPlayer *player);
    void (*player_reset)(McPhysicsPlayer *player, const McPhysicsState *state);
    void (*player_state)(const McPhysicsPlayer *player, McPhysicsState *state);
    bool (*player_tick)(McPhysicsPlayer *player, const McPhysicsInput *input,
        McPacketOutFn out, void *userdata, McError *error);
} McPhysics;

const McPhysics *mc_physics_by_name(const char *name);
const McPhysics *mc_physics_by_protocol(int protocol);

#endif /* MC_MEDIUM_AVAILABLE */

/* ===================================================== * HIGH LEVEL - reserved
 * ============================================================ */

#ifdef __cplusplus
}
#endif

#endif
