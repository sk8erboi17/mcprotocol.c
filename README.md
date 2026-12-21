# mcprotocol.c

A compact C11 implementation of the Minecraft Java protocol for clients,
protocol tools and raw servers.

`mcprotocol.c` owns TCP, framing, compression, state, packet catalogs and the
wire codecs. The application decides which packets to send and what their
contents mean.

LOW covers the wire protocol for every supported release. MEDIUM simulates
the vanilla client for [26.3](#medium-level-the-263-local-player) (protocol
777) and [1.8.8](#188-the-client-of-protocol-47) (protocol 47). Both run in
the same [Metal client](#high-level-a-metal-client-prototype-macos) on macOS.
The application still decides what the player does.

Both client ports are works in progress. See
[what is still missing](#what-is-still-missing) for unsupported actions,
rendering differences and gaps in test coverage.

## Features

- 52 protocol revisions from protocol 4 through 777 (Minecraft 1.7–26.3);
- offline client login, raw custom login, server-list status and raw server
  accept/handshake;
- complete versioned packet name/ID catalogs plus allocation-free C readers and
  writers for the important Minecraft wire types;
- stable structured errors, strict/Vanilla-compatible decoding and a pure
  exact-consumption dispatcher for typed packet families;
- normalized allocation-free world-clock decoding across the historical,
  explicit-day-tick and 26.1+ clock-map representations;
- bounded incremental stream framing, canonical cross-version views,
  deterministic replay and borrowed inventory/chunk iterators;
- zlib framing, ordered multi-packet batching and optional external stream
  transforms for online-mode encryption;
- native readiness backends: `io_uring` with `epoll` fallback on Linux,
  `kqueue` on macOS and `poll` elsewhere.

The library has no Node.js, SDL, UI or runtime data-file dependency. Production
code is contained in `api.c` and `api.h`.

## Build

Requirements are a C11 compiler, `make`, `ar` and zlib development headers.
On Debian or Ubuntu:

```sh
sudo apt-get install build-essential zlib1g-dev
```

Build the static library:

```sh
make
```

This creates `libmcprotocol.a`. `make shared` additionally creates
`libmcprotocol.dylib` on macOS or `libmcprotocol.so` on Linux.

The distribution contract is deliberately smaller than the repository. A
consumer may copy only `api.c` and `api.h` and compile directly with zlib:

```sh
cc -O3 -std=c11 app.c api.c -lz -o app
```

## Offline client

`mc_client_connect` is the shortest path to an offline-mode server. It performs
the handshake, Login Start, compression negotiation and modern CONFIGURATION
exchange, then returns in PLAY.

```c
#include "api.h"

#include <stdio.h>

static void packet_received(void *userdata, McState state, int32_t packet_id,
    const unsigned char *payload, size_t payload_size)
{
    int protocol = *(const int *)userdata;
    const char *name = mc_packet_name(protocol, state,
        MC_PACKET_CLIENTBOUND, packet_id);

    printf("%s: %zu bytes\n", name != NULL ? name : "unknown",
        payload_size);
    (void)payload; /* Valid until this callback returns. */
}

int main(void)
{
    int protocol = mc_protocol_by_name("26.2");
    char error[256] = "";
    McCallbacks callbacks = {.on_packet = packet_received};
    McClient *client = mc_client_create(protocol, &callbacks, &protocol,
        error, sizeof(error));

    if (client == NULL
        || mc_client_connect(client, "127.0.0.1", 25565, "CClient",
            error, sizeof(error)) != 0) {
        fprintf(stderr, "%s\n", error);
        mc_client_destroy(client);
        return 1;
    }

    printf("backend: %s\n", mc_backend_name(mc_client_backend(client)));
    while (mc_client_poll(client, 1000U, error, sizeof(error)) >= 0) {
        /* Send application packets or stop when your own condition is met. */
    }
    mc_client_destroy(client);
    return 0;
}
```

Compile it with:

```sh
cc -std=c11 client.c -L. -lmcprotocol -lz -o client
```

`mc_client_poll` processes at most one packet and its timeout bounds the
whole call: the bytes that have arrived are buffered, and a packet that is
not whole yet (a frame split across TCP segments, which is what the chunk
bursts of a remote server look like) is completed by a later poll instead
of being waited for. A poll with timeout 0 never waits for the network, so
a loop of ticks or frames can drain what is whole and go on. A frame that
gets no new byte for the read timeout (`mc_client_set_read_timeout`, 30
seconds by default) ends the connection.

Keep-alive, teleport, player-loaded and chunk-batch acknowledgements are
automatic by default. Teleport IDs are echoed exactly as vanilla does,
including the negative IDs that server plugins use for silent client-only
corrections. During modern CONFIGURATION, `mc_client_connect` also
sends the client's brand and conservative Client Information defaults, in
the order Mojang's client uses right after `login_acknowledged`; older PLAY
clients can send them with `mc_client_send_brand` and
`mc_client_send_client_information`. The brand is `MC_CLIENT_DEFAULT_BRAND`
(`"mcprotocol.c"`; Mojang's client says `"vanilla"`) unless
`mc_client_set_brand` changed it before the connect. Proxies and antibot
plugins commonly refuse a client that never announces a brand. A raw
application can disable all or selected replies before connecting:

```c
mc_client_set_automatic_replies(client, 0U, error, sizeof(error));
```

When a harness or authenticated frontend already owns the profile UUID,
`mc_client_connect_profile` performs the same complete exchange without
replacing that identity. Its optional `McClientInformation` argument also
preserves explicit CONFIGURATION values; passing `NULL` uses the defaults.
`mc_client_set_local_address` selects a numeric IPv4 or IPv6 source address
before connecting, enabling multi-source admission and load tests without
exposing the transport descriptor.

## Finding packets

Packet IDs move between releases. Resolve them from the built-in catalog rather
than embedding numeric constants:

```c
int32_t id = mc_packet_id(776, MC_STATE_PLAY,
    MC_PACKET_SERVERBOUND, "arm_animation");

const char *name = mc_packet_name(776, MC_STATE_PLAY,
    MC_PACKET_CLIENTBOUND, 0x2c);
```

Enumerate every packet available to one protocol:

```c
size_t count = mc_packet_count(776);
for (size_t index = 0; index < count; ++index) {
    McPacketInfo info;
    if (mc_packet_at(776, index, &info)) {
        printf("state=%d direction=%d id=0x%x name=%s\n",
            info.state, info.direction, (unsigned)info.id, info.name);
    }
}
```

`mc_client_send_named` resolves the correct direction automatically: serverbound
for an outbound client and clientbound for a peer returned by
`mc_server_accept`.

Field layouts are version-specific. Their canonical definitions are published
in the [`minecraft-data` protocol schemas](https://github.com/PrismarineJS/minecraft-data/tree/master/data/pc).
The embedded catalog supplies the matching state, direction, name and ID; the
readers and writers below encode the fields without requiring JSON at runtime.

## Field readers and writers

`McPacket` writes into caller-owned storage. `McReader` reads borrowed input
without allocating. Both use sticky failure: after malformed input or exhausted
capacity, later operations fail too, so a truncated body cannot accidentally be
treated as valid.

Available symmetric field codecs are:

| API family | Wire value | Common packet uses |
| --- | --- | --- |
| `bool`, `i8/u8` | One byte | flags, on-ground, hand and small enums |
| `i16/u16`, `i32/u32`, `i64/u64` | Big-endian fixed integers | ports, masks, timestamps and keep-alive values |
| `float`, `double` | Big-endian IEEE 754 | rotation, velocity, coordinates and borders |
| `varint`, `varlong` | Minecraft signed variable integer | packet fields, entity IDs, enums, lengths and sequences |
| `string_n`, `string` | VarInt byte length plus bytes | usernames, chat, commands, identifiers and channels |
| `bytes`, `skip`, `buffer_i32`, `buffer_varint` | Raw or length-prefixed borrowed bytes | bitsets, legacy chunks, signatures and plugin data |
| `uuid` | 16 network bytes | player IDs, profiles and resource packs |
| `position` | Release-aware packed block position | block use, digging and block updates |
| `block_change` | Complete release-aware block-change body | authoritative block-state observations from 1.7 through current |
| `map_chunk_bulk` | 1.7/1.8 bulk column metadata, explicit sky-light flag and exactly sized column data (borrowed for 1.8, validated zlib for 1.7) | iterating legacy bulk columns through the chunk section iterator |
| `clientbound_block_event` | Signed legacy or packed block position, two unsigned event bytes and release BLOCK registry ID | observing chest/shulker lid events across all supported releases |
| `clientbound_player_position` | Release-aware correction body with normalized 1.7 feet Y, teleport/dismount boundaries and modern velocity deltas | observing authoritative movement and teleport responses |
| `clientbound_respawn` | Release-aware dimension identity, world, spawn info, last-death location, portal/sea-level and keep-data fields | observing authoritative respawn and dimension-change projections |
| `clientbound_player_info`, `clientbound_player_remove` | Bounded, allocation-free Player Info field/action normalization and UUID/name iterators | observing TAB add/update/remove across 1.7 through current |
| `clientbound_system_chat` | Borrowed JSON/network-NBT component plus normalized historical position/sender, 1.19 chat type or overlay flag | observing system and command feedback without duplicating release wire envelopes |
| `clientbound_entity_move`, `clientbound_entity_move_look`, `clientbound_entity_look` | Exact signed wire deltas plus normalized block deltas and rotation | observing remote entity tracking without release-specific coordinate math |
| `plain_item` | Release-aware ItemStack reduced to id and count (components validated and consumed from 1.20.5) | equipment, slots and inventory values |
| `inventory_slot_update` | Normalized container-slot or dedicated player-inventory update | observing authoritative main/off-hand inventory reconciliation |
| `container_open` | Bounded legacy/namespaced/registry menu identity and borrowed title | observing release-aware menu creation without allocations |
| `container_data` | Release-aware menu ID with signed property/value shorts | observing furnace progress and other synchronized menu data |
| `container_content` | Bounded metadata-free slot array with state and carried-item fields | inspecting complete Vanilla container snapshots safely |
| `scoreboard_objective`, `scoreboard_display`, `scoreboard_score`, `scoreboard_reset` | Allocation-free normalized clientbound scoreboard views, including legacy removals and modern optional components/number formats | observing sidebar lifecycle and score updates across releases |
| `entity_equipment` | Bounded release-aware equipment body with normalized legacy slots and modern continuation lists | observing main/off-hand, armor, body and saddle projection |
| `entity_hand_use_metadata` | Exact one-entry shared/living flags body with historical index and terminator validation | observing active main/off-hand item-use projection |
| `set_creative_slot` | Release-aware slot plus metadata-free ItemStack | creative player-inventory mutations |
| `held_item_slot` | Validated hotbar index as a big-endian short | selected-slot changes in every release |
| `client_information` | Release-aware locale, view, chat, skin and preference fields | PLAY settings through 1.20.1 and CONFIGURATION settings afterward |
| `entity_action`, `player_input` | Canonical actions and modern input bitsets | sneaking, sprinting and vehicle/player controls across the 1.21.6 enum change |
| `arm_animation` | Release-aware legacy entity swing, empty 1.8 body or modern hand | primary/off-hand animation |
| `nbt`, `nbt_value`, `nbt_name` | Validated borrowed NBT | registries, item metadata and block entities |
| `player_position` | Release-aware serverbound position/look body | publishing movement observations |
| `player_abilities` | Release-aware flags and legacy speed floats | client flying/ability state |
| `block_place` | Release-aware use-on-block body, including optional 1.7/1.8 reported damage and named-root NBT | placement and container activation |
| `use_item` | Legacy block-place sentinel or modern hand/sequence/rotation body | consuming or activating the held item without a block target |
| `window_click` / `empty_window_click` | Release-aware click with a legacy predicted stack or empty changed/carried slots | crafting, inventory moves and outside drops |
| `container_button` | Release-aware menu ID plus button/recipe ID | enchantment and stonecutter selections |
| `close_window` | Release-aware container ID body across the 1.21.3 VarInt boundary | closing inventory and workstation menus |
| `attack_entity` | Release-aware primary entity attack | legacy use-entity and dedicated modern attack |
| `respawn_request` | Release-aware perform-respawn action | client command after death |

## Generated packet schemas

`tools/schema_compiler.py` turns pinned `minecraft-data` schemas into
deterministic packet-ID constants, C structs, body codecs and complete bounded
modern Slot-component validators in the marked regions of `api.h` and `api.c`.
It rejects unsupported schema nodes instead of guessing or emitting an opaque
remainder. Both `anonymousNbt` and `anonOptionalNbt` map to
the validated borrowed-NBT codec; the latter preserves the root `END` marker
used for an absent value. Because the pinned `minecraft-data` checkout
currently inherits 26.2 protocol data from 26.1, the reviewed wire-only delta
is explicit in `schema/overlays/776.json`; it cannot become gameplay state.
The same overlay carries `component_schema_corrections`: a component schema
that minecraft-data gets wrong for a release (1.21.11 `attribute_modifiers`,
whose display belongs to every entry) is replaced by the vanilla codec only
while the shipped schema still matches the recorded one exactly, and the
report names each corrected component. The reviewed 26.1/26.2 corrections
also use direct instrument/material/song holders and ItemStackTemplate's
item-ID/count/patch ordering. `component_registry_insertions` gives 776 its
own sulfur-cube entry at 78 and shifts the remaining IDs; it refuses an
upstream registry that no longer matches the recorded insertion point.
A ProtoDef `switch` without a
`default` reads nothing for the values it does not list.
The embedded catalog covers protocol 776, the source-compiled Slot validators
cover every component wire profile from protocol 766 through 776, and the
schema-compiled typed slice includes the 26.2 `use_item` and `block_dig`
packets. Family-based codecs cover the declared cross-version Tier A/Tier B
surface without adding another production source file.

Protocol 777 (26.3) has no minecraft-data schema yet. Its packet tables and
hand-written codec branches follow the cited delta in
`schema/derived/26.3-wire-delta.md`, first derived from ViaVersion
5.12.0/PacketEvents 2.14.0 and re-verified against ViaVersion
5.12.3/PacketEvents 2.15.0 (its §H lists every relevant change). Its Slot
validator is compiled by the same `ComponentValidatorCompiler` from
`schema/derived/777-protocol.json` and lives just after the generated region,
so the 776 manifest hashes stay meaningful. The same evidence corrected the
776 particle IDs (26.2 inserted seven particles). The re-verification also made
two 777-only corrections: chunk sections accept the 16-bit direct block-state
palette (26.3 has 35723 block states; 26.2 stays at 15 bits), and the
`consumable` animation accepts the 12-value 1.21.11+ list (5 `trident`,
11 `spear`). Both 776 and 777 fully validate `sulfur_cube_content`, including
its nested ItemStackTemplate patch; there is no opaque item-component tail.

With `minecraft-data` checked out next to this repository at the revision used by CI:

```sh
git -C ../minecraft-data checkout b0ea64dbe0a6962e2880392df2cebc685a71cc94
make generate
make generate-check
make test
```

Override `MINECRAFT_DATA_ROOT` or `SCHEMA_PROTOCOL_JSON` when the data checkout
is elsewhere. `make generate` replaces only `MC_GENERATED_PUBLIC_*` and
`MC_GENERATED_PRIVATE_*`; manual code outside those markers is byte-preserved.
The JSON file under `generated/` is an integrity report only. No generated C or
header is needed by the build, and downstream users need neither Python nor
JSON at build/runtime.

For downstream multi-release suites, the same compiler accepts a pinned profile
manifest and generates deterministic packet IDs, flat typed structs and codecs:

```sh
python3 tools/schema_compiler.py \
  --minecraft-data ../minecraft-data \
  --manifest ../consumer/schema_manifest.json \
  --output ../consumer/generated
```

Add `--check` to reject missing, changed, or unexpected managed outputs. A
manifest may use source-validated field overrides, integer constants, and the
`single_attribute_no_modifiers`, `scoreboard_objective`, `scoreboard_score`,
`scoreboard_reset`, `plain_item_slot`, `plain_item_contents`,
`plain_window_items`, `empty_window_click`, `source_validated_minecart_steps`,
`source_validated_minecart_metadata`, `source_validated_primed_tnt_metadata`,
`direct_sound_event`, and `chunk_envelope` projections for
schema-checked conditional packets. Both minecart projections require a
non-empty `source_validation` explanation. The step projection checks the known
`minecraft-data` envelope while following Vanilla's actual
`MinecartStep.STREAM_CODEC`: six doubles, two signed rotation bytes, and one
float per step. Its allocation-free 65-step limit covers Perry's bounded 64
rail iterations plus the optional rail-alignment step. The metadata projection
requires an explicit `metadata_layout` of `block_state_and_flag` or
`optional_block_state`; it emits only the source-validated minecart accessors
8 through 13 and rejects unrelated or duplicate metadata entries. The
primed-TNT projection derives the fuse accessor boundary (5, 6, 7 or 8)
from the selected protocol, requires `fuse` through 1.20.2 and
`fuse_and_block_state` from 1.20.3 onward, and rejects unrelated or duplicate
metadata entries. The direct-sound projection validates the modern
`Holder<SoundEvent>` envelope, emits the self-contained direct-holder branch,
and rejects registered holder IDs because resolving those requires the
recipient's registry map. The chunk
projection covers 1.13 through the current schema while exposing section data,
heightmaps and validated light data without interpreting release-specific block
palettes, and deliberately accepts only an empty block-entity array. Plain-item
manifest projections remain metadata-free. Runtime typed inventory codecs
instead validate NBT and every component value before publishing a borrowed
`McItemStackView`; they never accept an unchecked opaque component tail.
`mc_item_components_iterator` exposes bounded borrowed patch entries for
protocols 766 through 777 without allocating or copying. Each entry preserves
its release-specific type ID and exact value bytes, excluding the type and
UNTRUSTED length prefix; removals are explicit empty-value entries. FULL values
reuse the release validators. UNTRUSTED values keep the bounded opaque payload
contract of the item decoder. Legacy NBT and HASHED items are rejected rather
than interpreted as values. See `schema/derived/item-component-iteration.tsv`
for the archived client/server framing comparison.

### Send a command or chat packet

The body for protocol 47 `chat` is one string:

```c
unsigned char storage[256];
McPacket body;
mc_packet_init(&body, storage, sizeof(storage));

if (!mc_packet_string(&body, "/list")
    || mc_client_send_named(client, "chat", body.data, body.length,
        error, sizeof(error)) != 0) {
    fprintf(stderr, "%s\n", body.failed ? "body too large" : error);
}
```

Modern command packets contain additional timestamp, salt, signature and
acknowledgement fields. Build those in the exact order documented for the
selected release; the transport adds the ID, compression envelope and frame.

Offline command clients can use the release-aware helper instead. It accepts
the command with or without a leading slash and selects the legacy chat,
signed-chat-era command or modern unsigned command body automatically:

```c
if (mc_client_send_command(client, "/list", error, sizeof(error)) != 0) {
    fprintf(stderr, "%s\n", error);
}
```

`mc_packet_command` exposes the same body builder when the application needs
to batch or inspect the packet. Its explicit timestamp and salt make codec
tests deterministic.

### Send movement

The helper handles the extra stance double used by protocols 4 and 5. The
automatic teleport reply also converts their clientbound eye/stance Y back to
feet Y before producing the source-validated serverbound order `feet, stance`.
The inherited `minecraft-data` 1.7 field labels reverse those two names; the
canonical `PacketPlayInPosition` source and server admission semantics decide
the reviewed correction:

```c
unsigned char storage[64];
McPacket body;
McPlayerPosition position = {
    .x = 12.5, .y = 64.0, .z = -8.25,
    .yaw = 90.0f, .pitch = 0.0f, .on_ground = true
};

mc_packet_init(&body, storage, sizeof(storage));
if (mc_packet_player_position(&body, mc_client_protocol(client), &position)) {
    mc_client_send_named(client, "position_look", body.data, body.length,
        error, sizeof(error));
}
```

### Send client abilities

The high-level helper resolves both the release-specific packet ID and body:
protocols through 1.15.2 send both speed floats after the flags, while 1.16+
sends only the flags byte.

```c
McPlayerAbilities abilities = {
    .flags = 0x0d,
    .flying_speed = 0.05f,
    .walking_speed = 0.1f
};

if (mc_client_send_player_abilities(client, &abilities,
        error, sizeof(error)) != 0) {
    fprintf(stderr, "%s\n", error);
}
```

### Decode a callback payload

```c
McReader body;
int64_t token;
mc_reader_init(&body, payload, payload_size);

if (!mc_reader_i64(&body, &token)
    || mc_reader_remaining(&body) != 0U) {
    /* Malformed keep-alive body. */
}
```

Views returned as `McBytes` point into the callback payload and must not outlive
the callback unless copied by the application.

For packet-driven tests, strict mode returns stable error codes and rejects
non-canonical VarInts, boolean bytes other than `0/1`, and trailing bytes:

```c
McError decode_error;
McReader strict;
mc_reader_init_mode(&strict, payload, payload_size,
    MC_DECODE_STRICT, &decode_error);

if (!mc_reader_i64(&strict, &token) || !mc_reader_finish(&strict)) {
    fprintf(stderr, "%s at byte %zu\n",
        mc_error_name(decode_error.code), decode_error.offset);
}
```

`mc_reader_init` retains the existing Vanilla-compatible behavior and has no
structured error sink. `mc_reader_string_bounded` lets a schema choose a
tighter byte limit than `MC_DEFAULT_MAX_STRING_BYTES`.

## Incremental stream framing

`McStreamDecoder` extracts packet IDs and borrowed payloads from arbitrary TCP
chunks without a socket. It retains partial frames, emits multiple coalesced
frames, enforces configured memory limits, and validates the complete zlib
stream before publishing a compressed packet.

```c
McStreamDecoderConfig config;
McError frame_error;
McDecodedFrame frames[16];
size_t frame_count = 0;

mc_stream_decoder_config_init(&config);
config.mode = MC_DECODE_STRICT;
McStreamDecoder *stream = mc_stream_decoder_create(&config, &frame_error);

if (stream == NULL || mc_stream_decoder_feed(stream, tcp_bytes, tcp_size,
        frames, 16U, &frame_count, &frame_error) != 0) {
    /* frame_error.code and frame_error.offset are stable test inputs. */
}

for (size_t index = 0; index < frame_count; ++index) {
    /* frames[index].payload is valid until the next feed/reset/destroy. */
}
mc_stream_decoder_destroy(stream);
```

Set compression between frames with
`mc_stream_decoder_set_compression(stream, threshold, &frame_error)`. Pass
`-1` to disable it. At EOF, `mc_stream_decoder_finish` reports
`MC_ERROR_PARTIAL_INPUT` if an incomplete frame remains buffered.

## Typed packets, canonical views and replay

`mc_packet_family` maps moving wire IDs onto stable `McPacketFamily` values.
`mc_decode_packet` decodes an already-extracted body without sockets or heap
allocation and requires exact consumption in both modes:

```c
McPlayerMovementPacket movement;
McPacketFamily family = MC_FAMILY_UNKNOWN;
McError decode_error;

int32_t id = mc_packet_id(protocol, MC_STATE_PLAY,
    MC_PACKET_SERVERBOUND, "position_look");
if (mc_decode_packet(protocol, MC_STATE_PLAY, MC_PACKET_SERVERBOUND,
        id, payload, payload_size, MC_DECODE_STRICT,
        &movement, sizeof(movement), &family, &decode_error) != 0) {
    fprintf(stderr, "%s at byte %zu\n",
        mc_error_name(decode_error.code), decode_error.offset);
}
```

Typed families cover movement, actions, combat, block interaction, inventory,
entity movement and the bounded Tier B envelopes declared in `api.h` across
all 52 supported protocols. Inventory items, metadata, chunk sections and
large lists are borrowed views or iterators; normal packet decode does not
allocate.

Chunk sections are read after the `map_chunk` envelope decode, for every
supported protocol. From 1.9, `mc_chunk_section_iterator_init` walks palette
sections for a caller-supplied section count. 1.7 and 1.8 columns use
`mc_chunk_section_iterator_init_legacy`. Vanilla groups their fixed arrays by
kind across the sections of the primary bitmask. For 1.8 that is all
little-endian u16 block arrays, then all block light, then all sky light,
then biomes. For 1.7 the order is block IDs, metadata, block light, sky
light, the add arrays of add-mask sections, then biomes. The data must have
exactly that size.

1.8 views borrow the packet. A 1.7 column is inflated into caller-owned
scratch whose size `mc_chunk_legacy_scratch_size` reports before anything is
inflated, at most `MC_MAX_LEGACY_CHUNK_DATA_SIZE` (196,864 bytes). Neither
release sends a sky-light flag in `map_chunk`. Pass the dimension's layout,
or `MC_CHUNK_SKY_LIGHT_AUTO` to infer it from the exact data size; the
inference is unambiguous.

`mc_chunk_section_block_state` returns the release's global state ID for
palette sections and `(block_id << 4) | metadata` for legacy sections, the
same normalization `mc_reader_block_change` uses. 1.7 block IDs include the
add nibble. `map_chunk_bulk` (1.7/1.8 only) is decoded by
`mc_reader_map_chunk_bulk`. `mc_chunk_bulk_iterator_*` then yields each
column with a ready section iterator; 1.7 bulk data is inflated into
caller-owned scratch of at least `data_size` bytes, a size the reader computes
from the column metadata.

Through 1.13.2 the palette iterator still assumes the overworld layout, with
a sky-light array in every section. `make coverage-matrix` checks all of this
per protocol: it decodes a chunk (and, through 1.8, a bulk packet) and reads
back a known block state.

`McCanonicalHeader` retains protocol, direction, packet ID, family and the
complete raw payload. Family-specific canonical decoders normalize movement,
actions, inventory and block changes while preserving presence bits, raw flags
and historical wire distinctions. They do not simulate gameplay.

The `MCTR` replay reader consumes a versioned, network-byte-order binary trace
with bounded record counts and payload lengths. Test harnesses can replay
packet sequences without network timing or JSON; the runtime still depends
only on zlib.

## Batch sends

`mc_client_send_batch` encodes each packet with the current compression settings,
preserves order and writes all resulting frames contiguously. This avoids one
send syscall per packet without changing packet boundaries.

```c
McOutboundPacket packets[] = {
    {.packet_id = first_id, .payload = first.data,
        .payload_size = first.length},
    {.packet_id = second_id, .payload = second.data,
        .payload_size = second.length}
};

mc_client_send_batch(client, packets,
    sizeof(packets) / sizeof(packets[0]), error, sizeof(error));
```

A successful empty batch is a no-op. A failed batch may already have written a
prefix to TCP, like any stream write; reconnect before retrying it blindly.

## Status and raw login

Server-list status validates the JSON response and ping/pong nonce:

```c
char json[8192];
McStatus status;

if (mc_status_ping(776, "example.org", 25565, 5000U,
        json, sizeof(json), &status, error, sizeof(error)) == 0) {
    printf("%zu JSON bytes, %llu ms\n", status.json_size,
        (unsigned long long)status.latency_ms);
}
```

Use `mc_status_ping_nonce` when a test or protocol probe must choose and verify
the exact signed 64-bit nonce instead of letting the library generate it.

For custom authentication, call `mc_client_open(..., MC_STATE_LOGIN, ...)`.
It sends only the handshake. The application can then send Login Start, poll
LOGIN packets, install compression with `mc_client_set_compression`, transition
state with `mc_client_set_state`, and install a stateful encrypt/decrypt pair
with `mc_client_set_stream_transforms`.

Minecraft online-mode uses AES-CFB8 over the complete framed TCP stream. The
transform callbacks operate in place on exactly those bytes, so an application
can use OpenSSL, CommonCrypto or another audited provider. `api.c` itself
stays free of dependencies: it holds no cryptography, no HTTP and no
credentials. What it offers is the hook: with
`mc_client_set_encryption_handler`, `mc_client_connect` (and a session's
connect and transfers) hands the server's Encryption Request to the
application's handler, sends the answer it returns, installs the stream
transforms it returns and goes on with the login, with the account's profile
UUID in Login Start.

### Online-mode accounts (optional module)

`auth/mc_auth.c` implements that handler and the account behind it, as a
separate module on OpenSSL 3 or newer (libcrypto) and libcurl. It is not part of
`make all` or `make test`:

```sh
make auth        # build/mc_login
make test-auth   # tests/auth_test: key exchange, cipher, server hash, token files
make test-high-account  # macOS AppKit sign-in, simulated services and encrypted loopback peer
```

The sign-in is Microsoft's device code flow followed by Xbox Live, XSTS,
`login_with_xbox` and the profile request; the session join is the
`session/minecraft/join` request with the hash of the server id, the shared
secret and the server's public key. Two things have to come from the person
who runs it, and the module does not replace them:

- an application (client) id of your own: an app registration in Microsoft
  Entra for personal accounts (the `consumers` tenant) with public client
  flows allowed, approved by Mojang for the Minecraft services through
  <https://aka.ms/mce-reviewappid>. Another program's id is not to be used;
- the sign-in itself, in a browser, with the account that owns the game.

```sh
export MC_AUTH_CLIENT_ID=<your application id>
build/mc_login signin                 # prints the code and the address to open
build/mc_login join play.example.org  # logs in to an online-mode server
build/mc_login handshake 127.0.0.1    # no account: checks the key exchange only
```

The account (refresh token, Minecraft token, profile) is kept in
`~/.config/mcprotocol/account.json` with mode 0600; tokens are never printed.
In an application:

```c
McAuthAccount account;
mc_auth_load(&account, path, error, sizeof(error));
mc_auth_refresh(client_id, &account, error, sizeof(error));   /* when expired */
McAuthLogin *login = mc_auth_login_create(&account, error, sizeof(error));
mc_auth_login_attach(login, client, error, sizeof(error));    /* before connecting */
/* for a session: mc_auth_login_attach(login, mc_session_client(session), ...) */
```

Checked: `tests/auth_test` runs the whole login against a local server of
this library for every supported protocol with a stand-in for the session
server (`mc_auth_set_transport`), and `mc_login handshake` against a vanilla
26.3 server with `online-mode=true` gets as far as the server's encrypted
answer to an unverified user, which proves the RSA exchange and the cipher in
both directions. A sign-in with a real account has not been run by the
project's checks: it needs the two things above.

## Raw server

`mc_server_create` listens on a requested address and port. Port zero selects an
ephemeral port observable through `mc_server_port`. `mc_server_accept` validates
the first handshake, rejects unsupported protocols and returns a connected
`McClient` in STATUS or LOGIN:

```c
McServer *server = mc_server_create("0.0.0.0", 25565, 128,
    error, sizeof(error));
McClient *peer = NULL;
McHandshake handshake;

int accepted = mc_server_accept(server, 1000U, &callbacks, userdata,
    &peer, &handshake, error, sizeof(error));
if (accepted == 1) {
    printf("protocol %d (%s)\n", handshake.protocol,
        mc_protocol_name(handshake.protocol));
    /* Poll serverbound packets and send clientbound packets through peer. */
}
```

The server API is deliberately raw: the application supplies status JSON,
login policy, configuration registries and PLAY packets. Framing, compression,
catalog direction, encryption transforms and timeout handling are shared with
the client implementation.

## API overview

The complete declarations and ownership rules are in `api.h`.

```text
mc_supported_protocols         enumerate numeric protocol revisions
mc_protocol_name/by_name       map protocol IDs and canonical release names
mc_protocol_features           inspect release wire-shape feature bits
mc_packet_count/at             enumerate packet catalog entries
mc_packet_id/name              resolve packet names and IDs

mc_packet_*                    build caller-owned packet bodies
mc_reader_*                    decode borrowed packet bodies
mc_error_name                  stable structured decode error identifier
mc_packet_family/decode_packet exact typed dispatch without allocation
mc_decode_canonical_*          family-specific cross-version projections
mc_reader_item_stack and bounded borrowed inventory/chunk iterators
mc_chunk_section_*/bulk_*      palette and 1.7/1.8 chunk sections and bulk columns
mc_replay_reader_*             deterministic bounded binary-trace replay
mc_stream_decoder_*            pure incremental framing and decompression
mc_uuid_* / mc_offline_uuid    UUID conversion and offline player UUIDs

mc_client_create/destroy       allocate or release a client/peer
mc_client_connect              complete offline login through PLAY
mc_client_connect_profile      preserve explicit profile/configuration values
mc_client_set_local_address    select a numeric source address before connect
mc_client_open                 raw LOGIN or STATUS handshake
mc_client_send/send_named      send one numeric or named packet
mc_client_send_batch           frame and send multiple ordered packets
mc_client_wait/poll/run        readiness, one-packet and continuous drivers
mc_client_set_*                backend, state, compression, replies and crypto
mc_client_shutdown_write       half-close outbound traffic while retaining reads
mc_client_wait_closed          observe peer EOF without consuming packet data
mc_client_disconnect           interrupt and close a connection
mc_client_traffic              cumulative on-wire byte counters

mc_status_ping                 server-list JSON plus verified ping/pong
mc_status_ping_nonce           status exchange with caller-selected nonce
mc_server_create/destroy       raw listener lifecycle
mc_server_accept               accept and validate one client handshake
```

Callbacks are synchronous on the polling thread. One thread should own one
client, while separate clients can run independently on separate threads.
`mc_client_disconnect` may interrupt a blocked client from another thread.

## Backends

Automatic selection is the default. Linux tries `io_uring`; if the kernel,
container policy or seccomp profile rejects it, the client registers with
`epoll`. macOS uses `kqueue`. Other POSIX systems use `poll`.

An explicit backend can be selected before connecting:

```c
mc_client_set_backend(client, MC_BACKEND_EPOLL, error, sizeof(error));
```

Explicit selection never silently changes backend: initialization or runtime
failure is returned to the caller. Automatic mode retains safe fallbacks. The
active backend is available through `mc_client_backend` and
`mc_backend_name`.

## MEDIUM level: the 26.3 local player

MEDIUM builds on LOW. The [1.8.8 client](#188-the-client-of-protocol-47)
has its own types and functions in `api.h`. The 26.3 client uses the
following objects.

- `McWorld` is the client's copy of the level. It holds the 26.3 chunk
  sections (palette and packed bits, as in vanilla), block changes, the
  world border, the block-state prediction sequence, and the entities the
  player can collide with (boats, shulkers).
- `McLocalPlayer` is a C port of Mojang's `LocalPlayer`, `Player`,
  `LivingEntity` and `Entity` movement code. It covers:
  - collision with `VoxelShape`s, stepping up, stopping at edges while
    sneaking;
  - friction and block effects: ice, soul sand, honey, slime, cobweb,
    sweet berries, powder snow, beds, scaffolding, ladders and vines;
  - water and lava (flow, swimming, bubble columns, waterlogged blocks);
  - effects and attributes;
  - creative and spectator flight, elytra and firework rockets, riptide,
    and the slowdown while an item is in use.

  Above that it ports the client layer: keyboard input; the sprint, sneak
  and auto-jump rules; `moveTowardsClosestSpace`; the client options
  (`autoJump`, `toggleCrouch`, `toggleSprint`, `sprintWindow`, with the
  vanilla defaults); and every serverbound packet vanilla sends in a tick
  (`player_input`, `player_command`, `move_player_*`, `use_item`,
  `client_tick_end`, ...).
- `McInventory` is the player's `Inventory` with armor and offhand, the
  `InventoryMenu` and every server menu (container logic, not screens),
  the carried stack, `ItemCooldowns` and `MultiPlayerGameMode`: clicks,
  screen buttons and the hand keys, with the vanilla `container_click`
  bytes. A player has at most one; its hands and armor are what the
  physics reads, and a player without one has empty hands.
- Each `McWorld` also keeps the client light engine (`LevelLightEngine`):
  block changes, chunk and light packets relight it, and `mc_world_light`
  reads block and sky light.
- `McSession` is an `McClient` on protocol 777. It feeds every packet to
  its world, player and inventory, answers teleports and sends what they
  produce.

### What it guarantees

Give MEDIUM the same world, the same start state and the same input for each
tick as the vanilla 26.3 client. It then computes the same values, bit for
bit: position and motion (`double`), rotation (`float`), fall distance, pose
and the movement flags. It also sends the same serverbound packets, with the
same bytes, in the same order. Two kinds of reference traces, committed
under `tests/fixtures/physics/`, show this:

- **O1, 45 traces.** Mojang's own 26.3 `Player` code produced them, run
  headless by `tools/physics_oracle`.
- **O2, 16 traces.** The unmodified 26.3 client recorded them, through a
  small Fabric mod in `tools/physics_recorder`.

`make test-medium-traces` replays all 61 traces and compares every field
and every packet of every tick exactly. It needs no Java. `make
live-physics` plays the same scenarios against a real vanilla 26.3 server
and checks three things: the server never corrects the player, it never
logs "moved wrongly" or "moved too quickly", and where an O2 trace exists,
the live states equal the recorded ones.

The live comparison with O2 holds while the server's own packets reach the
bot on the same client ticks as they reached the recording client. Some of
those packets land on a tick that depends on how the server's 50 ms clock
lines up with the client's. Examples are the end of a glide, the server's
answer to an item use, and the block placed by a console command. When
those ticks differ and the states part, the bot plays the scenario again,
up to five times. Before each new attempt it shifts its tick clock against
the server's and moves each console command so that the command's first
packet can arrive on the recorded tick. A firework rocket's flight time is
random on the server, so the bot sets the rocket's `LifeTime` to the
recorded one.

These traces cover the local player. [Vehicles](#vehicles-and-riding-medium)
and [other entities](#entities-attacks-and-interaction-medium) have separate
tests. The 26.3 simulation still lacks movement caused by pistons and shulker
box lids. Protocols other than 777 and 47 have LOW support only.

### 1.8.8: the client of protocol 47

`Mc188World` and `Mc188Player` are a C port of what the vanilla 1.8.8 client
runs for its own player every tick (`EntityPlayerSP.onUpdate` down to
`Entity.moveEntity`), with the serverbound packets it sends. They live in
`api.c` beside the 26.3 code and share nothing with it but the math helpers:
one program can run both. `mc_physics_by_name("1.8.8")` and
`mc_physics_by_name("26.3")` return the same small interface for either.

The port keeps the client's quirks, because servers and anticheats see them:
the mutable block bounds that anvils and chests share, the order in which a
Java `HashSet` sums attribute modifiers, a player that stops for good when the
chunk it stands in is unloaded.

`tools/physics188_oracle` is the proof. It runs Mojang's own 1.8.8 client
classes without a window: a real `WorldClient`, `EntityPlayerSP` and
`NetHandlerPlayClient`. It plays random worlds, keys and server packets
(teleports, velocity, explosions, effects, attributes, abilities, chunk
loading, world borders, boats, death) and records every tick.
`make physics188-fuzz` replays them on `api.c` and compares position, motion,
rotation, bounding box, fall distance, flags and packet bytes, bit for bit:
20,000 cases of 200 ticks by default. `make test-medium-traces` replays 40
committed cases and needs no Java.

`Mc188Session` is the connection: an `McClient` on protocol 47 whose packets
update a world (terrain, light, biomes, border, time) and the player before
they reach the callbacks, and whose tick is the client's `runTick`. The same
oracle feeds random packets to the vanilla handlers and, through a real
`NetworkManager`, plays a scripted server on 127.0.0.1;
`make session188-fuzz` compares the world, the player and every frame sent.

The rest of the client's tick is there too, each part with its own random
cases against the vanilla classes:

- moving pistons (`mc188_world_moving_blocks`, `make piston188-fuzz`) and
  everything they push, entities of the server included
  (`make entity188-fuzz`);
- every entity of the world, riding, boats, horses, leashes and beds
  (`mc188_world_entity_at`, `mc188_player_mount`, `make entity188-fuzz`);
- what the crosshair points at (`mc188_player_pick`, `make aim188-fuzz`);
- the player's inventory and every window, creative included
  (`mc188_player_window_click`), and the two mouse buttons: breaking,
  placing, using items and entities (`mc188_player_update_controller`, then
  `mc188_player_handle_input`; a session calls both);
- what a renderer draws of the player (`mc188_player_view`): the arm's swing,
  the body, the legs, the bobbing and leaning of the view, the cape, the colour
  of a portal, the zoom of a bow or of speed, the item in the hand;
- the screen that is up (`mc188_player_screen`): the windows, the inventory,
  the game over screen and the bed's follow from the packets, and the
  application says when its chat or its menu is (`mc188_player_show_screen`).
  A click on a book or a command block asks for one
  (`mc188_player_screen_request`);
- the sign editor (`MC188_SCREEN_SIGN`), which the server opens with S36: the
  sign and its four lines (`mc188_player_sign`), and what is typed
  (`mc188_player_set_sign_line`). However the screen goes, C12 takes the lines
  to the server.

`make inventory188-fuzz` proves the last four: it runs the real
`Minecraft.runTick` with random keys, clicks and packets, and compares the
packets, the world, the stacks, the entities and that view after every tick.

The oracle starts every operation of both sides from the same random seed:
vanilla's own seeds come from the clock. `mc188_world_set_seed` and
`mc188_player_set_random_seed` are there for that.

See [1.8.8 limitations](#minecraft-188) for the remaining differences
between the library, the Metal client and vanilla.

### Using a session

The application drives the clock, 20 ticks per second, as the vanilla
client does. The library creates no thread. Each tick has two steps. First,
poll until the 50 ms boundary: arriving packets update the world and the
player. Then call `mc_session_tick` once with the keys held during that
tick and the camera rotation.

```c
#define _POSIX_C_SOURCE 200809L
#include "api.h"

#include <stdio.h>
#include <time.h>

static long long now_ms(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

int main(void)
{
    char error[256] = "";
    McSession *session = mc_session_create(error, sizeof(error));
    if (session == NULL
        || mc_session_connect(session, "127.0.0.1", 25565, "CClient",
            error, sizeof(error)) != 0) {
        fprintf(stderr, "%s\n", error);
        mc_session_destroy(session);
        return 1;
    }
    long long next = now_ms();
    for (int tick = 0; tick < 200; tick++) {
        /* Minecraft.runTick: handle the packets that arrived, then tick. */
        next += 50;
        for (long long now = now_ms(); now < next; now = now_ms()) {
            if (mc_session_poll(session, (uint32_t)(next - now), error,
                    sizeof(error)) < 0) {
                goto done;
            }
        }
        McPlayerState state;
        mc_local_player_state(mc_session_player(session), &state);
        McPlayerInput input = {0};
        input.forward = tick >= 40;        /* walk after two seconds */
        input.sprint = tick >= 60;         /* then sprint */
        input.yaw = state.yaw;             /* keep the camera still */
        input.pitch = state.pitch;
        if (mc_session_tick(session, &input, error, sizeof(error)) != 0) {
            break;
        }
    }
done:
    mc_session_destroy(session);
    return 0;
}
```

The example reads the rotation after polling, so the rotation of a server
teleport is kept. `mc_session_set_callbacks` lets the application see every
received packet (chat, entities, kicks) right after the session has applied
it. `mc_session_client` returns the underlying `McClient` for anything
else, such as `mc_client_send_client_information` to ask for a larger view
distance than LOW's default of 2 chunks.

### Inventory, containers, offhand and light

`mc_session_inventory` returns the session player's `McInventory`. The
session feeds it every packet, so it always holds the player's 43
`Inventory` slots (hotbar, main, armor, offhand, body, saddle), the open
menu and the carried stack. Its actions do locally what the vanilla client
does and send the same packets; with `out == NULL` they go through the
session client. Call them between two `mc_session_tick` calls, where the
vanilla client handles the mouse and the keys.

```c
McInventory *inventory = mc_session_inventory(session);
McError error;
McMenuInfo menu;
mc_inventory_menu(inventory, &menu);
if (menu.menu_type == MC_MENU_GENERIC_3X3) {           /* a dispenser is open */
    /* shift click dispenser slot 0 into the player's inventory */
    mc_inventory_click(inventory, menu.container_id, 0, 0,
        MC_CONTAINER_INPUT_QUICK_MOVE, NULL, NULL, &error);
    /* the swap-offhand key over dispenser slot 4 */
    mc_inventory_click(inventory, menu.container_id, 4,
        MC_SWAP_BUTTON_OFFHAND, MC_CONTAINER_INPUT_SWAP, NULL, NULL, &error);
    mc_inventory_close(inventory, NULL, NULL, &error);
} else if (menu.container_id == 0) {                   /* no menu open */
    mc_inventory_swap_offhand(inventory, NULL, NULL, &error);  /* the F key */
}
const McItemStack *offhand =
    mc_inventory_item(inventory, MC_INVENTORY_SLOT_OFFHAND);
int32_t sky = 0, block = 0;
mc_world_light(mc_session_world(session), 0, -60, 0, &sky, &block);
```

A click runs the menu's own logic (`AbstractContainerMenu.clicked`, the
`quickMoveStack` of each of the 25 menus) and sends one `container_click`
with the slots it changed and the carried stack as `HashedStack`s, the same
bytes as the vanilla client. The server checks those values and resends a
slot only where the client predicted wrong, so a correct client gets back
only what the server computes itself: a crafting or anvil result, a smelted
item, the book taken from a lectern. `mc_inventory_click_button`, `_close`,
`_select_trade`, `_rename_item`, `_set_beacon` and `_set_slot_state` are the
screen buttons; `_select_hotbar`, `_swap_offhand`, `_drop`, `_use_item`,
`_release_use_item`, `_pick_block` and `_pick_entity` are the keys.

`mc_inventory_use_item` (and the use key of `mc_local_player_tick`) models
the use key with nothing targeted for these items:
- food, drinks and other consumables. One that takes time goes in use and
  is finished when the server says so (entity event 9,
  `LivingEntity.completeUsingItem`): the client then runs
  `Consumable.onConsume` itself (the food and saturation of
  `FoodData.eat`, the effects of a suspicious stew and of an ominous
  bottle with `MobEffectInstance.update` and its hidden effects, one item
  less outside creative mode), the `use_remainder` (the bowl or the bottle
  in an emptied hand) and the `use_cooldown`. If the hand holds another
  stack by then the use is released instead, as in vanilla. One without a
  duration (`consume_seconds` 0) does all of that at once;
- equippables that swap into their slot, alone or from a stack (one item
  goes on, what was worn goes to the inventory, or is dropped with a hand
  swing when there is no room);
- shields and other `blocks_attacks` items, and `kinetic_weapon` items;
- bows, crossbows, tridents and the spyglass;
- buckets and glass bottles, with `BucketItem.use` and `BottleItem.use`:
  the item's own ray from the eye, the water or lava set in the level (or
  the block made waterlogged on the server only, as Mojang does), a source,
  powder snow or a waterlogged block taken, and the filled result handed
  out as `ItemUtils.createFilledResult` does (the hand, else
  `Inventory.add`, else a drop with its swing; creative keeps the stack);
  the server's acknowledgement puts the level back unless it confirms;
- thrown items (snowballs, eggs, ender pearls, bottles o' enchanting,
  splash and lingering potions, wind charges);
- firework rockets while gliding;
- fishing rods, empty maps, written and writable books (a success that
  changes nothing on the client: the hook and the filled map are the
  server's, the book screens are the application's), the carrot and warped
  fungus on a stick (a pass on the
  client), and knowledge books (one is consumed; without recipes the use
  then fails and the off hand is tried);
- the eye of ender (a pass when looking at an end portal frame, else the
  item goes in use until the key is released; the eye entity is the
  server's) and goat horns (the item goes in use for the instrument's
  duration and its cooldown starts; a horn without an instrument fails);
- spawn eggs, with `SpawnEggItem.use` and `useOn`: a pass when the egg's
  own ray from the eye (water and lava sources count) misses, a fail
  without an entity type that can spawn (the stack's `entity_data` type,
  the enabled features, and a type that is not allowed in peaceful on a
  peaceful level), else the client's success that changes nothing (the mob
  is the server's) with the stack's `use_cooldown`. The level's difficulty
  is tracked for this: `NORMAL` after a login, set by `change_difficulty`,
  kept by a respawn into another dimension;
- boats and rafts, with `BoatItem.use`: a pass when the ray (any fluid
  counts) misses or a pickable tracked entity's box, grown by its pick
  radius, holds the eye; a fail when the boat's box (1.375 wide, 0.5625
  high, at the hit location) collides with a block, with the player's own
  box, with a tracked entity that can be collided with or pushed, or with
  the world border; else a success that changes nothing (the boat is the
  server's);
- lily pads and frogspawn, with `PlaceOnWaterBlockItem.use`: the block goes
  above the block the ray ends at (sources count). As in Mojang's code a ray
  that misses is a fail and not a pass, and a player that may not build
  places all the same. What supports the block is the server's
  `supports_lily_pad` and `supports_frogspawn` block and fluid tags
  (`update_tags`); the level gets the block, one item is consumed, and the
  server's acknowledgement puts the level back unless it confirms. A click
  on a block passes on to this use, as `useOn` does.

Any other `Item.use` is refused with `MC_ERROR_INVALID_STATE` before a
packet leaves:
- a bucket where the result is not modelled: a block without `mayBuild`
  (the stack's adventure predicates), a change next to a block that may
  react to it (the reaction table of the placement section; a state it does
  not measure, such as fences, walls, panes, signs and chests, counts as
  reacting), water into a candle or campfire (their `placeLiquid` changes
  the block on the client), and a level whose `water_evaporates` attribute
  comes from a biome or a timeline instead of the dimension;
- a boat onto a happy ghast that is not pushable (it stands in a climbable
  block): whether the two collide is a state of the ghast the library does
  not track;
- a lily pad or frogspawn with a `use_remainder` outside creative mode,
  with a `block_state`, `block_entity_data`, `consumable` or block
  transformer component, or next to a block that reacts to it (a kelp plant
  under it grows a head of a random age);
- bundles (the use that drops their contents);
- a riptide trident out of water;
- a goat horn whose instrument is a registry entry of another data pack
  (the registry data is not kept; the vanilla horns are known).

The server's entity events for the local player are applied
(`entity_status`): 9 finishes the item in use as described above, 55
swaps the two hands, 22 and 23 set the reduced debug info flag, and 24 to
28 set the permission level `mc_local_player_permission_level` returns (0
none to 4 owner; 0 again after every login).

`mc_local_player_swing_count` counts the hand swings the client predicts
(`InteractionResult.SUCCESS`): attacks and mining, entity interactions,
dropped items, thrown items, equipment swaps, the instant uses above, placed
blocks and a block's own use (chest, door, lever: the generated table of
block uses records whether Mojang's result swings on the client or leaves
the swing to the server).

Checks for buckets and bottles (`tests/medium_gamemode_test.c`, tables
generated from Mojang's classes by `tools/unit_oracle/gamemode`): 62 scenes
compare the result, the three block states, every inventory slot, the
swings, the cooldown and the rollback on the server's acknowledgement; a
sweep uses a water bucket, a lava bucket and an empty bucket on 1894 block
states and an empty bucket on water over 1286 floors, and every use is
either exactly Mojang's or refused before anything is sent (water bucket
1850 exact and 44 refused, lava bucket 1786 and 108, empty bucket 1611 and
283, floors 1222 and 64; no mismatch).

Checks for spawn eggs, boats and lily pads (same test, same generator): 31
egg scenes for `use` and `useOn` over the difficulties, the entity type of
all 88 eggs and the peaceful rule of all 161 entity types; 48 boat scenes
(entities in the box, beside it, above it and around the eye, a vine under
them, a scaffolding, the world border) and all 22 boat items; 26 lily pad
and frogspawn scenes, each run again on a level without tags. Three checks
are read from Mojang's code and not measured: a disabled feature set, a
spectator in the boat's box, and the refused happy ghast. Of 50 single
faults injected into this code the tests detect 49; the last one cannot
change a result (a spectator is neither pushable nor solid). The level's
difficulty across login, `change_difficulty` and respawn is checked in
`tests/medium_local_player_test.c`.

A menu opens when the server sends `open_screen`. MEDIUM does not aim at
blocks or entities yet, so the application sends the `use_item_on` on a
chest, furnace or dispenser (`mc_client_place_block` on
`mc_session_client(session)`) or the `interact` on a villager itself. A
`use_item_on` carries a prediction sequence: pass the one it used to
`mc_world_set_prediction_sequence`, so the next `use_item` carries the
following one.

`mc_session_tick` ends with the client light update, so after each tick
`mc_world_light` returns the sky and block light the vanilla client has at
that position, including the light the client recomputes itself after a
block change.

The vanilla client runs that light update once per rendered frame, not
once per tick: `Minecraft.runTick` runs the due ticks and then
`ClientLevel.update` (`pollLightUpdates`, then `runLightUpdates`). Each
`pollLightUpdates` call runs at most `max(10, queued / 10)` of the queued
light-data tasks of chunk and `light_update` packets (all of them once 1000
or more are queued). MEDIUM has no frames and runs the update once per
`mc_session_tick`, as if the client rendered one frame per tick. When many
chunks arrive at once, its queue therefore drains more slowly than on a
client at 60 frames per second. The light at a position only differs while
that queue is not empty. To follow a frame rate, call
`mc_world_light_update(mc_session_world(session), &error)` once for every
frame that runs no tick, between `mc_session_tick` calls. A frame that runs
a tick needs nothing more, because `mc_session_tick` ends with the update,
as `runTick` does.

`make live-inventory` checks all of this against a vanilla 26.3 server
(see [Regenerating data and traces](#regenerating-data-and-traces)).

### Simulating without a server

`McWorld` and `McLocalPlayer` also work without a network. This is how the
trace tests run.

```c
McError error;
McWorld *world = mc_world_create(-64, 384, &error);       /* overworld */
McLocalPlayer *player = mc_local_player_create(world, &error);
mc_world_set_block(world, 0, -61, 0, 1, &error);          /* 1 = minecraft:stone */
McPlayerState start = {.x = 0.5, .y = -60.0, .z = 0.5,
    .motion_y = -0.0784000015258789,                      /* standing still */
    .flags = MC_PLAYER_FLAG_ON_GROUND};
mc_local_player_reset(player, &start);
McPlayerInput input = {.forward = true};
mc_local_player_tick(player, &input, on_serverbound_packet, NULL, &error);
mc_local_player_state(player, &start);
```

`mc_local_player_tick` runs one client tick, with input applied as in
`LocalPlayer`. `mc_local_player_tick_move` runs one `Player.tick` from
Player-level input (`xxa`, `zza`, jumping, sprinting), the level that O1
checks. Packets update the player and its world:
`mc_local_player_apply_packet` and `mc_world_apply_packet` take protocol 777
PLAY payloads; the inventory packets go to `mc_inventory_apply_packet` of
the player's `McInventory` (`mc_inventory_create`). The setters cover game
mode, abilities, attributes, effects and client options. The inventory and
light have their own traces under `tests/fixtures/inventory/` and
`tests/fixtures/light/` (`make test-medium-inventory-traces`).

```text
mc_medium_build_error               NULL, or why this build cannot run MEDIUM
mc_world_create/destroy             standalone world (every column loaded, air)
mc_world_set_block/get_block        26.3 block state ids (0 <= id < 35723)
mc_world_apply_packet               chunks, block changes, border, entities
mc_world_set_border                 world border centre and size
mc_world_set_prediction_sequence    sequence the next use_item carries
mc_local_player_create/destroy      player in a world (the world outlives it)
mc_local_player_reset               place the player, clear transient state
mc_local_player_apply_packet        player packets; world packets forwarded
mc_local_player_set_*               attribute base, abilities, game mode, option
mc_local_player_add_effect          minecraft:speed, minecraft:jump_boost, ...
mc_local_player_tick                one LocalPlayer client tick, packets out
mc_local_player_tick_move           one Player.tick from Player-level input
mc_local_player_state               McPlayerState snapshot
mc_inventory_create/destroy         the player's inventory (one per player)
mc_inventory_apply_packet           container, slot, cursor, cooldown packets
mc_inventory_click/close/...        clicks, screen actions, hand keys
mc_world_light/light_update         client light of the world
mc_session_create/destroy           McClient + McWorld + McLocalPlayer + McInventory
mc_session_connect/poll/tick        connect, feed packets, run one tick
mc_session_set_callbacks            observe every packet after MEDIUM
mc_session_client/world/player      the owned objects
mc_session_inventory                the session player's inventory
```

### Floating-point build requirements

Java rounds every `float` and `double` operation on its own and never fuses
operations. MEDIUM matches it only when C does the same:

- **No excess precision.** `FLT_EVAL_METHOD` must be `0`. This holds on
  x86-64 (SSE2) and arm64. On 32-bit x87 builds `MC_MEDIUM_AVAILABLE` is
  `0`: the MEDIUM declarations disappear and LOW still builds.
  `MC_REQUIRE_MEDIUM` turns that case into a build error.
  `MC_DISABLE_MEDIUM` leaves MEDIUM out on purpose.
- **No fast-math.** Do not use `-ffast-math`, `-Ofast` or
  `-ffinite-math-only`. With them MEDIUM is compiled out, and `api.c`
  stops with `#error` if it is forced on.
- **No contraction into FMA.** Compile `api.c` with `-ffp-contract=off`.
  `api.c` sets `#pragma STDC FP_CONTRACT OFF` and `#pragma clang fp
  contract(off)` for clang, and `#pragma GCC optimize ("fp-contract=off")`
  for GCC in GNU mode, but the pragmas do not cover every flag: clang
  ignores them under `-ffp-contract=fast`, where 6 of the 61 traces differ
  in the last bit on arm64. For GCC, ISO modes (`-std=c11`, which the
  Makefile uses) imply `-ffp-contract=off` unless a flag says otherwise;
  GNU modes (`-std=gnu11`, or no `-std` at all) default to
  `-ffp-contract=fast`.

  Because a flag can defeat the pragmas, MEDIUM also checks at run time.
  `mc_world_create`, `mc_local_player_create` and `mc_session_create` first
  run a small probe: products that are exact when fused but round to 1 on
  their own. If the build fuses them, the constructor fails with
  `MC_ERROR_FP_CONTRACTION` (`mc_session_create` writes the reason into its
  error buffer), so a contracting build cannot run MEDIUM unnoticed.
  `mc_medium_build_error()` runs the same probe and returns the reason, or
  `NULL`. A target without fused multiply-add instructions (x86-64 without
  `-mfma`) cannot contract, so there `-ffp-contract=fast` is harmless. `make
  test-medium-fp-contract` builds once as usual (MEDIUM must run) and once
  with `-ffp-contract=fast` (MEDIUM must refuse where the target has FMA).
  With any other compiler, make sure it does not contract, then confirm with
  `make test-medium-traces`.

MEDIUM calls no libm function: `api.c` and `api.h` with `-lz` stay the
whole build. `Mth.sin` and `Mth.cos` use Mojang's 65,536-entry table.
`make test-exports` fails when the object file imports a math-library
function (a stray `fmodf` links on macOS, where the system library carries
libm, and breaks the Linux build).

`java.lang.Math.sin` and `Math.cos` are not exactly specified, and the
client's JVM (HotSpot) runs them through a platform stub. MEDIUM reproduces
the **HotSpot aarch64 stub**, the one macOS and Linux arm64 clients run: it
matched the 26.3 launcher's runtime (OpenJDK 25.0.1, macOS arm64) bit for
bit on 11 million arguments. The x86-64 HotSpot stub is a different
algorithm and can differ in the last bit. Vanilla uses `Math.cos` for the
elytra lift, and fills Mojang's `Mth` sine table and the cosine table of
`Mth.atan2` with `Math.sin` and `Math.cos` when the class loads. So MEDIUM
is proven bit-exact against arm64 clients; with an x86-64 client a value
that goes through `Math.sin` or `Math.cos` can differ in the last bit.
`Math.asin`, `Math.acos`, `Math.atan` and `Math.atan2` have no HotSpot stub
and follow fdlibm (`StrictMath`) on every platform. The `Math` code in
`api.c` is derived from fdlibm and keeps its permission notice.

### Aim and block breaking (MEDIUM)

`mc_local_player_pick` returns the block under the crosshair the way
`Minecraft.pick` does (eye position, `block_interaction_range`, outline
shapes, fluid handling of `ClipContext`). Setting `McPlayerInput.attack`
runs `Minecraft.startAttack` and `continueAttack` with `MultiPlayerGameMode`
(`startDestroyBlock`, `continueDestroyBlock`, destroy progress with tool,
efficiency, haste, mining fatigue, water and ground, destroy delay) and sends
`player_action` START, ABORT and STOP with the shared prediction sequence.
The break is predicted; `block_changed_ack` and block updates confirm it or
roll it back (`mc_world_is_predicting_block`, `mc_inventory_break_state`).
It needs the player's `McInventory`. Without one an attack key makes the tick
fail with `MC_ERROR_INVALID_STATE`.

`MultiPlayerGameMode.destroyBlock` sets the block to its fluid's block with
`Level.setBlock(pos, state, 11)`, and on a client level that runs the
neighbours' `updateShape` too. The prediction holds those changes with the
broken block, in the level's order: a fence, bars, pane or wall beside it
lets go, the wall under it loses or gains its post, a stair that made a
corner with it is straight again, a fence gate that stood in a wall is out
of it. All of them wait for the same acknowledgement and go back together
when the server refuses. A block that would pop off (a torch on the broken
block) stays until the server's update removes it, as on a vanilla client
(`Block.updateOrDestroy` leaves it alone there).

The first hit attacks the block (`BlockState.attack`) in the same prediction
that starts the mining: a redstone ore lights up, as `RedStoneOreBlock` sets
`lit` on a client level too. Vanilla attacks only while `destroyProgress` is
0, so an ore the crosshair moves onto from a block that was being mined is
not lit, and neither is one a creative player breaks. A block whose
`playerWillDestroy` works on the server only is predicted like any other:
doors, double plants and beds lose the half that was hit (the other half
stays until the server's update), TNT, fire, beehives, decorated pots,
shulker boxes, tripwire and a creaking heart turn into air.

Sent without being predicted (the block stays as it is until the server's
block updates arrive, so digging never sticks): a moving piston
(`MovingPistonBlock.destroy` removes the piston base), redstone wire (it
reaches the wires diagonally over and under it), and a break or an attack
beside a neighbour that reacts in a way MEDIUM does not model (redstone
wire, fire, vines, tripwire, and any other state the generated reaction
table says may change or did not measure). A
command, structure or jigsaw block
(`GameMasterBlock`) is broken only by a creative player whose permission
level is 2 or more (`Player.canUseGameMasterBlocks`); otherwise the break
is sent and nothing is predicted, as in vanilla.

Refused with `MC_ERROR_INVALID_STATE` before any packet is sent: adventure
mode with a `can_break` component, a held item with a `piercing_weapon` or
`minimum_attack_charge` component, and a `tool` component that cannot be
decoded. Entities are handled by the next section. `Item.isEnabled` and the
swing animation are not modelled, and a refusal at STOP time after START was
sent leaves the server mid-break.
Checks: the oracle trace compares destroy progress bit for bit with Mojang's
code; a second trace (`tests/fixtures/world/break.trace`, 2626 breaks and
274 attacks) runs `MultiPlayerGameMode.destroyBlock` and `BlockState.attack`
on Mojang's client level over fences, walls, stairs, gates, the other
blocks of the placement scenes and the blocks with a `playerWillDestroy` or
`attack` of their own (doors, beds, double plants, TNT, fire, hives, pots,
shulker boxes, tripwire, redstone ore, creaking heart, dragon egg, note
block) in three game modes. It records every block the level sets, also
those that send the renderer nothing, and `tests/medium_place_test.c`
requires every case to be exactly Mojang's blocks in Mojang's order or not
predicted at all (2223 exact, 324 of them with several block changes, 677
left to the server, 0 mismatches; 21 of the 31 attacks that light an ore
are predicted); `make live-world` breaks blocks on a local vanilla server. No O2
(real client) recording exists for breaking: the recorder needs a desktop
session.

### Entities, attacks and interaction (MEDIUM)

Every entity the server adds (all 161 entity types, not only boats and
shulkers) is tracked with its bounding box. Dimensions come from the types'
`EntityDimensions` (adult and baby, per pose), read from Mojang's code by
`tools/entity_extractor`; the synched data that changes them (pose, baby) is
applied from `set_entity_data`. `move_entity_*`, `entity_position_sync` and
`teleport_entity` follow 26.3's interpolation: boats use the linear handler
of three steps, living entities the stepped handler (steps per
`EntityType.updateInterval`, the `VecDelta` path of the packet, rotation
lerp), shulkers and other types the no-op handler. `set_equipment`,
`set_passengers`, `rotate_head`, `update_attributes` (scale),
`player_info_update/remove` and `set_player_team` are applied; the team
collision rule decides whether an entity pushes the player.

`mc_local_player_pick_entity` returns the entity under the crosshair the way
`LocalPlayer.pick` does: the block clip bounds the search, then
`ProjectileUtil.getEntityHitResult` over the entities' boxes inflated by their
pick radius, with `canBePickedFromInside`, and `filterHitResult` against
`entity_interaction_range`. An entity in front of the block it hides replaces
the block target (`mc_local_player_pick` then reports a miss). With
`McPlayerInput.attack` the client sends `attack` (the entity id), resets the
attack cooldown (`mc_local_player_attack_strength`, the ATTACK_SPEED attribute
and the 26.3 delay formula), swings and sends `punch`; a miss or a block hit
resets the cooldown too. In creative the destroy delay is 5. In spectator
mode the client sends `spectator_action` with the entity. No damage, knockback
or health is predicted: those are the server's. With `McPlayerInput.use` the
client sends `interact` (entity id, hand, hit location relative to the entity,
sneak) for each hand until one returns a success, then falls through to the
held item's use as in `startUseItem`. The result of `Player.interactOn`
(pass, success with predicted swing, server-only swing, no swing, and whether
the held stack shrinks) is a table generated by running Mojang's code over
every entity type, baby flag, sneak flag and item
(`schema/derived/777-entity.json`). A pushing entity moves the player with
`Entity.push` in the tick order of `ClientLevel`, in the team collision rules
of `EntitySelector.pushableBy`.

Refused with `MC_ERROR_INVALID_STATE` before any packet is sent: use on an
entity of a type whose interaction depends on client state MEDIUM does not
track, namely types that can be sheared or tamed (sheep, bogged, cat, horse,
donkey, mule, skeleton horse, zombie horse, llama, trader llama, parrot,
zombie nautilus), a saddled mount (the saddle slot is read from
`set_equipment`) and an entity whose generated code is flagged unmodelled
(an interaction that changes passengers, the held item, other than the
shrink, or the player's vehicle, or needs more than the oracle level).

Not modelled: pushing by minecarts and other non-living entities that are
not boats (living entities and boats push the player here); the interpolation of display
entities, experience orbs, minecarts and fishing hooks (they snap to the
packet's position); more than 32 steps in one move packet (the earliest are
dropped); the client tick rate (always 1.0); scale attribute modifiers (only
the base value); marker armor stands and the trapdoor-over-ladder rule for
climbable blocks; mob AI, damage and knockback prediction; and the swing
animation itself (`mc_local_player_swing_count` counts swings, there is no
arm animation state). Riding has its own section below.

Checks: `tests/fixtures/world/entity.trace` is produced by
`tools/entity_oracle` from Mojang's code (80 hit tests, 264 interpolation
ticks, 126 attack-strength values, 24 pushes, 29 team rules, 480 interaction
results; doubles and floats compared bit for bit) and replayed by
`tests/medium_entity_test.c`. `make live-entity` joins a local vanilla server,
aims at, attacks (fist, iron sword, weak second hit, kill), uses and gets
pushed by NoAI villagers, and checks the server's health and log. No O2
(real client) recording exists for entities: the recorder needs a desktop
session.
### Vehicles and riding (MEDIUM)

`set_passengers` puts the local player on a vehicle the way
`ClientPacketListener.handleSetEntityPassengersPacket` does: `Entity.startRiding`
with its refusals, the seat order, the yaw of a boat taken on boarding, the
head direction of a horse (`AbstractHorse.addPassenger`).
`mc_local_player_vehicle` tells which entity carries the player. A rider's
tick runs from its vehicle (`Entity.rideTick`): no movement of its own, then
`Entity.positionRider` puts it on the seat, which is the passenger attachment
point of the vehicle's type (all 161 types, read from Mojang's code) minus
the player's own vehicle attachment. Each tick the client reports its
rotation (`move_player_rot`) instead of a position.

A boat or raft whose first passenger is the local player is simulated by the
client, as in `AbstractBoat`: its status (in water, under water, under
flowing water, on land, in air), buoyancy, the friction of the blocks under
it, `controlBoat` from the movement keys of `McPlayerInput`, collisions
(`canVehicleCollide`: other boats, shulkers and pushable entities), the
bounce on slime, and the rider's rotation limit of 105 degrees either side
of the bow. Per tick it sends `paddle_boat`, then the rotation,
then `vehicle_move`, in vanilla's order; a clientbound `vehicle_move` snaps
the boat and is answered. `McPlayerInput.yaw` stays the camera's wish while
riding a boat: read the yaw back with `mc_local_player_state` before the next
tick, because the boat limits it and turns the rider along. While a paddle
key is held the hands are busy (`LocalPlayer.handsBusy`): attack and use
clicks do nothing. A boat nobody steers is the server's: it follows the
packets, stands still in between, and pushes a player who stands beside it
(`AbstractBoat.push`).

When the vehicle is removed the rider stops riding and falls from rest; the
teleport of a vehicle that was just removed moves the player
(`removedPlayerVehicleId`). A `player_position` teleport does not move a
rider and is still confirmed.

Not modelled: steering a living mount (saddled horse, pig, strider, camel,
happy ghast, nautilus: the player sits on it and reports its rotation and
keys, but the client does not move the mount); seat changes that come from a
mount's animation state (a rearing horse, a sitting camel, a walking strider,
a slime's size) and the rotation a minecart with experimental movement gives
its rider; passengers other than the local player are not moved to their
seats (they keep following the server's packets); the body rotation of the
rider. Dismounting is the server's decision: the sneak key goes out in
`player_input` as always.

Checks: `tests/fixtures/world/vehicle.trace` is produced by
`tools/vehicle_oracle` from Mojang's code (`AbstractBoat.tick` with the
player aboard, `Entity.rideTick`, start and stop riding, the push of a
player on foot) and replayed bit for bit by `tests/medium_vehicle_test.c`:
boats and rafts falling, landing, on ice, slime, honey and soul sand, in
still and flowing water, under water, against walls, slabs, a pig and
another boat, with one and two riders, removed in the air and on land, seven
passive rides (minecart, pig, horse, strider, chest minecart, donkey, armor
stand), and the passenger attachment points of every entity type. The same
test checks the packets of whole client ticks (order, paddle flags,
`vehicle_move` contents) and the authority rules of `entity_position_sync`,
`vehicle_move` and `teleport_entity`. `tests/session_transfer_test.c` checks
that a level rebuilt by a new login still carries its player in a boat.

### Block placement and use on a block (MEDIUM)

Setting `McPlayerInput.use` (or a use click) now runs
`Minecraft.startUseItem` on the block under the crosshair
(`mc_local_player_pick`), as `MultiPlayerGameMode.useItemOn` and
`performUseItemOn` do: the world border check, the block's own use
(`useItemOn`, then `useWithoutItem` for the main hand, suppressed by sneaking
with an item in a hand), then `ItemStack.useOn` and `BlockItem.place`. The
client computes the placement position and the predicted state
(`getStateForPlacement`), checks replaceable blocks, `canSurvive`,
obstruction by the player and by tracked boats, shulkers, happy ghasts and
other players, the world height and border, and adventure mode, then sends
`use_item_on` with the shared prediction sequence. The block is predicted,
the item is consumed in survival, and `block_changed_ack` or a block update
confirms or rolls it back. A `FAIL` result ends the tick's use but still
sends the packet, as vanilla does.

A command, structure, jigsaw or test block (`GameMasterBlock`) takes the
click itself for a creative player whose permission level is 2 or more: the
packet is sent, the hand swings and the item in the hand is not placed (the
edit screen vanilla opens is the application's). For any other player the
click passes on to the item, as in vanilla. The items of these blocks
(`GameMasterBlockItem`) fail for a player without that permission: the
packet is sent and nothing is placed. With it they are placed like any
block item, where the block's placement is modelled (command blocks and
the test instance block; placing a structure, jigsaw or test block is still
refused).

Placement families: plain blocks, pillars (logs, bone block, hay, basalt),
slabs (top, bottom, merging into a double slab), stairs (facing, half, shape
from the neighbours), face attached blocks (lever, buttons, grindstone),
horizontally facing blocks (furnaces, loom, stonecutter, carved pumpkin,
glazed terracotta), blocks that face the look direction (dispenser, dropper,
piston, sticky piston, barrel and command blocks away from it, the observer
along it: `BlockPlaceContext.getNearestLookingDirection`), wall torches and
standing torches (also soul, redstone and copper torches), fences, bars and
glass panes (each side connects to the neighbour there), walls (the sides,
low or tall under a block that covers them, and the post), and the blocks
that only need the right block below them: saplings, flowers, short grass
and the other plants whose `canSurvive` is `VegetationBlock`'s, wool
carpets and pressure plates. Toggling a door, trapdoor or fence gate is predicted
including the partner half of a door.

A placement also changes the neighbours whose `updateShape` gives them
another state, as `Level.setBlock` does on a client level: a fence, bars or
wall block beside the new block connects to it or lets go, a wall under it
grows tall sides or loses its post, and the walls under that one follow; a
stair beside the new block takes its corner shape or loses it
(`StairBlock.getStairsShape`), and a fence gate with a wall on the axis it
spans is lowered into it (`IN_WALL`).
Every one of those blocks is part of the prediction: it waits for the same
acknowledgement and goes back with it when the server refuses. The side
rule (`FenceBlock.connectsTo`, `IronBarsBlock.attachsTo`,
`WallBlock.connectsTo`) is checked for every block state and side against
what Mojang's `updateShape` answered at extraction time.

Refused with `MC_ERROR_INVALID_STATE` before any packet is sent:

- placement of every block outside those families: doors, beds, fence
  gates, trapdoors, rails, redstone components, double high plants, crops
  and mushrooms (their survival reads the light), signs, banners,
  heads, chests and other block entities, anything the generated table
  marks `NOT_VANILLA` (a lily pad or frogspawn is not placed by its click
  on a block: that click passes and the item's own use places it, see the
  gamemode region above);
- a placement or toggle whose changed block makes a neighbour other than
  a fence, bars, wall, stairs or fence gate block react (redstone wire,
  fire, vines, a chest joining): the generated reaction table is
  sampled (5 states per reactive block over 4 backgrounds), and an unmeasured
  state is refused as well; so is a bucket or a toggled door beside a fence,
  bars or wall block that would change with it;
- using a block that has its own use (chest, furnace menu, button, lever,
  bed, cake, ...) with a non-empty item in a hand, unless the table knows the
  result is a plain toggle with an empty hand;
- items with a `useOn` override that is not a block item: bone meal, flint
  and steel, fire charge, minecarts, bottles on a
  block, hoes, axes, shovels (the `BLOCK_TRANSFORMER` component), dyes, sign and
  armor stand items and end crystal (the eye of ender
  is modelled: a pass on any block but an end portal frame without its eye,
  where the client answers with a success and the server sets the eye; so
  are spawn eggs: a fail without an entity type that can spawn, else the
  client's success, and the mob or the spawner's new entity is the
  server's);
- stacks with a `BLOCK_STATE`, `BLOCK_ENTITY_DATA` or `CONSUMABLE` component,
  and a block with a `use_remainder` outside creative mode (the remainder is
  handed out through the inventory);
- adventure mode with a `can_place_on` component.

A successful placement, spawn egg or eye of ender on a frame starts the
stack's `use_cooldown`, as `ItemStack.useOn` does after an item success.

The `Item.use` half of these items (the use that follows a pass of the
block step, or a click on nothing) is described with the gamemode region
above: the eye of ender, goat horn, written book, buckets, glass bottles,
boats, spawn eggs, lily pads, frogspawn, writable books and instant
consumables are modelled there; bundles are still refused.

Not modelled: block entity data, mobs other than boats, shulkers, happy
ghasts and players as obstacles, entities under the crosshair (not
targeted) and sounds. Checks: the oracle trace
(`tests/fixtures/world/place.trace`, 3893 cases) is compared by
`tests/medium_place_test.c`: every case is either exactly equal to Mojang's
`performUseItemOn` result, swing included, or refused (2946 exact, 939
refused, 8 skipped for a Mojang exception, 0 mismatches), and where several
blocks change the changes come in Mojang's order; `make live-place` places and uses blocks
on a local vanilla server (port 25570) and checks the server console for
`moved wrongly`, exceptions and kicks. No O2 (real client) recording exists
for placement: the recorder needs a desktop session.

### Client state: chat, tab list, scoreboard, boss bars, advancements, recipes, maps (MEDIUM)

`McClientState` holds the non-physical state the vanilla 26.3 client keeps. The
session owns one (`mc_session_state`) and feeds it every CONFIGURATION and PLAY
packet; a standalone state is fed with `mc_client_state_apply_packet` (the
trace tests do that). It is read through plain getters (`mc_client_state_*`)
and acts through the same `McPacketOutFn` sink as the other layers. The clock
of the time dependent parts is injected (`mc_client_state_set_time_ms`; the
session uses its monotonic clock), and `mc_session_tick` runs `Hud.tick`.

| Area | What is kept and done |
| --- | --- |
| Chat | system chat (overlay goes to the action bar), player chat and profileless chat as lines of `ChatComponent` (the last 100), decorated by the chat type of `registry_data`; the message signature cache (128 entries), the last-seen tracker (20 entries, offset, checksum, `chat_ack` once more than 64 are pending), `delete_chat`, `reset_chat`; sending messages (`chat`), commands (`chat_command`, or `chat_command_signed` with no argument signatures when the command has a message argument) and the chat box input (`mc_client_state_send_chat_input`, `mc_session_send_chat`) |
| Commands | `declare_commands` tree (all 62 argument parsers' payloads), a Brigadier-like walk that decides valid and signable (`mc_client_state_command_parse`), `tab_complete` and its `command_suggestions` reply, `custom_chat_completions` |
| Hud | action bar (60 ticks), title, subtitle and timing (10 / 70 / 20 defaults), `clear_titles` |
| Player list | `player_info_update` / `player_info_remove`, game mode, latency, listed, display name, hat, list order; header and footer; the rows in `PlayerTabOverlay` order (list order, spectators last, team name, name ignoring case, at most 80) with the team prefix and suffix in the shown name |
| Scoreboard | objectives (render type, number formats), scores (display, number format), `reset_score`, display slots 0 to 18; teams are the entity layer's (`mc_client_state_team_*` reads `McWorld`, which now also keeps display name, prefix, suffix, colour, visibility and options) |
| Boss bars | all operations; `mc_client_state_boss_bar_progress` is `LerpingBossEvent.getProgress` (100 ms lerp) at the injected clock |
| Advancements | `update_advancements` (tree, reset, removal with children, progress), the done state, `select_advancement_tab`, and the `seen_advancements` send (`mc_client_state_open_advancement_tab`) |
| Recipes, statistics | `recipe_book_add` / `remove` / `settings`, `update_recipes` (property sets, stonecutter option count), `recipe_book` and `recipe_book_seen` sends; `award_stats` and `client_command` REQUEST_STATS |
| Maps | `map_item_data` patches, decorations, scale and locked, with the vanilla rule that only the first packet of a map sets scale and locked |
| Server links, resource packs | `server_links` (invalid URLs dropped), `resource_pack_push` / `pop`, a pending list, and `mc_client_state_resource_pack_respond` |

Explicit refusals (an error with `MC_ERROR_INVALID_STATE` and a readable reason
in `mc_client_state_refusal`, nothing sent):

- **Signing.** The library holds no Mojang profile key, so it sends what the
  vanilla client sends without one: chat messages with no signature, and
  signed commands with an empty argument signature list. Received signed
  chat is shown unsigned, as a client without a key does (`ACCEPT_UNSIGNED`):
  the signatures are never kept, so the last-seen bit set stays empty and only
  its offset moves.
- **Secure chat.** When the login packet says the server enforces secure chat,
  `chat` and every command with a message argument are refused. (Commands
  without a signable argument still go out.)
- **Resource packs.** The library downloads nothing. The application answers
  `ACCEPTED`, `DOWNLOADED` and `SUCCESSFULLY_LOADED` only for a pack it really
  loaded; a push with a URL that is not http or https is answered with
  `INVALID_URL` by the state itself.

Not modelled: translating language keys beyond the vanilla chat types and a
short built-in list (an unknown key prints as the key), component styles and
click or hover events, `direct` chat types in the registry holder, the
advancement and recipe icons beyond the item id, the recipe book search trees,
collections and categories, recipe displays beyond their raw encoded form,
the stonecutter option contents, map textures and the map item's own state,
toast, narration and sound output, `Hud` rendering and the boss bar overlay
drawing. `declare_commands` parsing is an approximation of Brigadier: the
argument parsers decide only what the signable test needs (word, phrase and
greedy strings, numbers, booleans, coordinates, the four game modes, entity
selectors as one token, braces and brackets balanced); a command the real
parsers would reject for a reason this walk does not see is treated as valid.
The client's own permission level is not known to the layer: entity selectors
are accepted as an operator's client does.

Checks: `tools/state_oracle` runs Mojang's 26.3 classes headless (the real
packet codecs, `ChatListener`-less chat handling, the scoreboard, advancement
tree and progress, `ClientRecipeBook`, `StatsCounter`, `MapItemSavedData`, the
real server command tree of an operator) and writes twelve traces
(`tests/fixtures/state/*.trace`, format `mcstate 1`, documented in
`tools/state_oracle/README.md`). `tests/medium_state_test.c` replays them
through the public API and compares every dump line and every packet the
actions send; it also checks the hud timers and the boss bar lerp by hand.
The oracle's resource pack list is its own model (the real class needs a
`Minecraft` instance), and `ClientAdvancements.update` is re-implemented there
on the real `AdvancementTree` and `AdvancementProgress`.
`make live-state` runs two bots against a local vanilla server (port 25572)
and checks chat, commands, tab completion, the tab list, scoreboard, teams,
boss bars, titles, advancements, statistics and a map through console
commands, and that `console.log` has no exception, kick or `moved wrongly`.
Server links and resource pack prompts cannot be provoked on a vanilla server
without a plugin: they are covered by the traces only. Known limit found by
the live run: the LOW `entity_equipment` decoder fails on a filled map in
another player's hand, so an observer bot is disconnected by the entity
layer; the bot therefore disconnects the observer before the map scenario.

### What is still missing

#### Minecraft 1.8.8

The library handles movement, windows, item use and entity state. Some of
that state still has no corresponding screen or effect in the Metal client.

| Area | Remaining work |
| --- | --- |
| Connection | The Metal client rejects `--premium` and declines server resource packs. |
| Screens | Creative inventory tabs, the player preview, and controls for anvils, enchanting tables, villagers and beacons are missing. The library reports requests for books and command blocks through `mc188_player_screen_request`, but the client never opens those screens. |
| Spectator mode | The teleport menu is missing. The renderer does not switch the camera to the server's `view_entity`. |
| Entities | Fishing lines and mobs inside spawners (including minecarts) are missing. Other players' bows always show the last draw stage. The renderer ignores `entityShadows`. The library does not expose arrow shake or the initial angle of a floating item. |
| World | Lightning, the visible world border, map contents and banner patterns are missing. Translucent blocks still need sorting within each section. |
| Effects | There is no sound playback. The renderer draws digging particles only. The library advances the random sequence for some other effects. |
| Gameplay | Thorns on another player's armour is missing. Untouched sign lines retain the incoming JSON spelling, while vanilla serializes them again. |

**Known rendering difference.** With seed 51 the frame test compares 283,559
quads and reports one mismatch. A shadow under the Giant has opacity 0.44
instead of vanilla's 0.18. The terrain comparison passes all 440 sections.
To reproduce it with the [1.8.8 reference](#regenerating-data-and-traces)
and extracted assets in `assets188/assets/minecraft/`, run

```sh
make render188-oracle-check RENDER188_ORACLE="51 440 25"
```

**Verification still needed.** The frame test does not compare face culling,
the alpha cutoff or depth writes. Check the dragon's wings and death effect,
the enchanting table book, and frame rate on screen. The packet and physics
tests still need cases for piston lighting, sign editing via S36 in the
session test and boats crossing chunk boundaries in the aiming test.
Live checks on a vanilla server should cover terrain, containers, items,
mobs, pistons and sleeping in third person. The renderer's section scan
(`-[High188 scan]`) still needs profiling.

#### Minecraft 26.3

For unsupported block actions, MEDIUM either returns
`MC_ERROR_INVALID_STATE` before sending a packet or waits for the server's
update without predicting the result. The committed traces distinguish
these outcomes from simulation errors.

| Recorded interaction | Exact matches | Refused | Left to server | Skipped after a reference exception |
| --- | ---: | ---: | ---: | ---: |
| Use on a block or place a block | 2,946 | 939 | 0 | 8 |
| Break a block or hit it first | 2,223 | 0 | 677 | 0 |

Run `make tests/medium_place_test && ./tests/medium_place_test` to replay
both sets. These counts describe the recorded cases. They do not measure
how often each outcome occurs during normal play.

Use of an item on a block:

- Axes, hoes and shovels. In 26.3 they work through the `block_transformer`
  component (stripping a log, scraping or unwaxing copper, making a path,
  tilling): none of it is ported, and with one of these tools in the hand a
  right click on any block without a use of its own is refused, not only the
  ones that would transform.
- A block item that also carries a `block_transformer` component and cannot
  be placed answers with the failure; vanilla tries the transformer first.
- Bone meal, flint and steel, fire charge, lead, dyes, minecarts, bottles on
  a block, sign and armor stand items, end crystals.
- Stacks with a `block_state`, `block_entity_data` or `consumable` component,
  a `use_remainder` outside creative mode, adventure mode with
  `can_place_on`.

Block placement:

- Doors, beds, fence gates, trapdoors, rails, double high plants, crops,
  mushrooms, signs, banners, heads, candles, chests and every other block
  with a block entity; the structure, jigsaw and test blocks when the player
  may place them.
- Redstone: there is no signal evaluation (`hasNeighborSignal`), so nothing
  whose placed state reads power is placed, and redstone wire, repeaters,
  comparators and most redstone torch placements are refused.
- A placement, toggle or bucket beside a neighbour that reacts in a way the
  engine does not compute: redstone wire, fire, vines, tripwire, a chest
  that joins. Fences, bars, walls, stairs and fence gates are computed.
- A block with its own use (chest, furnace, button, lever, bed, cake)
  clicked with an item in a hand, unless the result is a plain toggle.

Block breaking:

- A moving piston, redstone wire, and a break or first hit beside a
  neighbour whose reaction is not computed are sent without a prediction:
  677 of the 2900 recorded cases (2626 breaks and 274 first hits), 10 of
  the 31 hits that light a redstone ore among them.
- Adventure mode with `can_break`, and a held item with a `piercing_weapon`
  or `minimum_attack_charge` component, are refused.

Items, entities and vehicles:

- Bundles, a riptide trident out of water, a lily pad or frogspawn next to
  a block that reacts to it or with a `use_remainder`.
- Steering a living mount (horse, pig, strider, camel, happy ghast,
  nautilus): the player sits on it and reports keys and rotation, the mount
  is not moved. Passengers other than the local player are not put on their
  seats.
- Entities under the crosshair are not targeted by a use on a block, mobs
  other than boats, shulkers, happy ghasts and players are not obstacles for
  a placement, and sounds are not produced.
- Remote projectile prediction omits hits on entities, clipping at the world
  border and the return of a trident. Fishing hooks and experience orbs
  follow server updates.

**Metal client.** Server resource packs can supply assets, but their core
shaders do not run. A custom text shader that selects one frame of an
animated glyph may therefore show the whole strip. Capes, elytra and some
[player poses](#f5-camera-and-the-player-model) are missing. In first person,
maps appear as ordinary items. The spyglass scope, charged crossbow pose
and spear animations are missing. Several block entities, including
chests and shulker boxes, use simplified geometry.

#### Protocol negotiation (LOW)

On protocol 776 and later, the reply to `select_known_packs` repeats the
server's full list. Vanilla selects the packs it has locally, including
`minecraft:core` and its built-in feature packs at the matching version.
Protocols 766 to 775 send an empty selection.

### Regenerating data and traces

Nothing from Minecraft is committed, neither jars nor decompiled code. The
tools read a reference tree next to the checkout,
`../mcprotocol-ref/26.3/`. It holds `client.jar`, `server.jar` and
`classpath.txt` (the client jar and its libraries). The tools need Java 25.
The 1.8.8 tools read `../mcprotocol-ref/1.8.8/`, which
`tools/physics188_ref/setup.sh` prepares from Mojang's own `client.jar`
(SHA-1 checked) with MCP names, and use Java 8 when it is installed.

| What | How | Check without Java |
| --- | --- | --- |
| Block physics table (`schema/derived/777-block-physics.json` and the `GENERATED-777` region of `api.c`) | `tools/physics_extractor/run.sh` | `make generate-check` |
| O1 traces (`tests/fixtures/physics/o1/`) | `tools/physics_oracle/run.sh [names]`; `--check` runs everything twice and compares with the committed files | `make test-medium-traces` |
| O2 traces (`tests/fixtures/physics/o2/`) | `python3 tools/physics_recorder/recorder.py fetch`, then `build`, then `record [names]`. This needs a desktop session, because the real client opens a window. | `make test-medium-traces` |
| Item and light data (`schema/derived/777-items-light.json` and the `GENERATED-777-ITEMS` and `GENERATED-777-LIGHT` regions of `api.c`) | `tools/medium_extractor/run.sh`; `--check` compares the Mojang values that `tests/medium_itemdata_test.c` expects | `make generate-check` |
| Inventory and light oracle traces (`tests/fixtures/{inventory,light}/oracle/`) | `tools/inventory_oracle/run.sh`: Mojang menus and light engine run headless, twice; the traces are written only when both runs agree byte for byte | `make test-medium-inventory-traces` |
| Inventory and light client traces (`tests/fixtures/{inventory,light}/client/`) | `python3 tools/physics_recorder/recorder.py inv-record [names]` (real client, local server on port 25568; needs a desktop session) | `make test-medium-inventory-traces` |
| Expected values of the MEDIUM unit tests (the regions between the GENERATED markers of `tests/medium_inventory_test.c`, `medium_menus_test.c`, `medium_menus_b_test.c`, `medium_hash_test.c`, `medium_light_test.c`, `medium_gamemode_test.c`) | `tools/unit_oracle/<inventory, menus_a, menus_b, hash, light, gamemode>/run.sh`; `--check` compares byte for byte, `--write` rewrites the region | `make test-medium-inventory` |
| Live check | `make live-physics`, or `make live-physics LIVE_ARGS="--only ice,sprint_key"` | — |
| Live inventory and light check | `make live-inventory`, or `make live-inventory LIVE_ARGS="--only chest_shift_click,light_torch_mid"` | — |
| World interaction data (`schema/derived/777-world.json` and the `GENERATED-777-WORLD` region of `api.c`: hardness, tool flags, interaction shapes, neighbour-update masks) | `tools/world_extractor/run.sh` (about 5 to 8 minutes; it measures Mojang's `Level.setBlock` on the real client class) | `make generate-check` |
| Block breaking oracle (`tests/fixtures/world/destroy.trace`, `mcworld 1`: `getDestroySpeed` and `getDestroyProgress` over blocks, tools, haste, fatigue, efficiency, ground) | `tools/world_oracle/run.sh`; `--check` runs it twice and compares | `make test-medium` (`tests/medium_world_interaction_test.c`); `make world-oracle-check` needs Java |
| Live aim and break check | `make live-world` (local vanilla server, port 25569) | — |
| Entity data (`schema/derived/777-entity.json` and the `MC_GENERATED_ENTITY` region of `api.c`: flags, pick radius, dimensions, baby data, interaction table) | `tools/entity_extractor/run.sh`, then `python3 tools/entity_gen.py --api-source api.c` | `make generate-check` |
| Entity oracle (`tests/fixtures/world/entity.trace`, `mcworld 1`: hit tests, stepped interpolation, attack strength, push, team rules, interaction codes) | `tools/entity_oracle/run.sh`; `--check` runs it twice and compares | `make test-medium` (`tests/medium_entity_test.c`); `make entity-oracle-check` needs Java |
| Live entity check | `make live-entity` (local vanilla server, port 25571) | — |
| Vehicle oracle (`tests/fixtures/world/vehicle.trace`: boats with the player aboard, riding, passenger attachment points) | `tools/vehicle_oracle/run.sh`; `--check` runs it twice and compares with the committed file (`make vehicle-oracle-check`) | `make test-medium` (`tests/medium_vehicle_test.c` replays it) |
| Placement data (`schema/derived/777-place.json` and the `GENERATED-777-PLACE` region of `api.c`: families, properties, item classes, use results, neighbour reaction masks, support and connection sets, wall shapes) | `tools/place_extractor/run.sh` (several minutes) | `make generate-check` |
| Placement and break oracle (`tests/fixtures/world/place.trace`, `mcworld 1` kind `place`; `tests/fixtures/world/break.trace`, kind `break`) | `tools/place_oracle/run.sh` writes both; `make place-oracle-check` runs it twice and compares (needs Java) | `make test-medium` (`tests/medium_place_test.c`) |
| Live placement check | `make live-place` (local vanilla server, port 25570) | — |
| State oracle (`tests/fixtures/state/*.trace`, `mcstate 1`: chat, tab list, scoreboard, teams, boss bars, advancements, recipes, stats, maps, commands) | `tools/state_oracle/run.sh`; `make state-oracle-check` compares (needs Java) | `make test-medium` (`tests/medium_state_test.c`) |
| 1.8.8 block table (`schema/derived/188-block-physics.json` and the `GENERATED-47` region of `api.c`) | `tools/physics188_extractor/run.sh` | `make generate-check` |
| 1.8.8 client traces (`tests/fixtures/physics188/`) | `tools/physics188_oracle/fixture.sh`; `make physics188-oracle-check` compares, `make physics188-fuzz` runs new random cases | `make test-medium-traces` |
| 1.8.8 light table (`schema/derived/188-light.json` and the `GENERATED-47-LIGHT` region of `api.c`) | `tools/physics188_extractor/light.sh` | `make generate-check` |
| 1.8.8 packet traces (`tests/fixtures/{chunk,player,session}188/`) | `tools/physics188_oracle/session.sh fixture`; `make physics188-oracle-check` compares, `make session188-fuzz` runs new random cases | `make test-medium-traces` |
| 1.8.8 piston, entity and aim traces (`tests/fixtures/{piston,entity,aim}188/`) | `tools/physics188_oracle/pistons.sh fixture`, `entity_fixture.sh` and `aim.sh fixture`; `make piston188-oracle-check`, `entity188-oracle-check` and `aim188-oracle-check` compare | `make test-medium-traces` |
| 1.8.8 item table (`schema/derived/188-items.json` and the `GENERATED-47-ITEM` region of `api.c`) | `tools/items188_extractor/run.sh` | `make generate-check` |
| 1.8.8 window and hand traces (`tests/fixtures/inventory188/`) | `tools/physics188_oracle/inventory.sh fixture`; `make inventory188-oracle-check` compares, `make inventory188-fuzz` runs new random cases | `make test-medium-traces` |
| Live state check | `make live-state` (local vanilla server, port 25572, two bots) | — |

`make live-physics` builds `tools/live/physics_live.c`, a bot on
`McSession`. It starts a fresh local vanilla 26.3 server with
`tools/live/local_server.py` (port 25567, offline, flat world), runs every
O2 scenario at the coordinates where it was recorded and every O1 scenario
on its own arena, then stops the server. Running the vanilla server means
accepting the Minecraft EULA; `local_server.py` writes `eula=true` into its
own work directory.

`make live-inventory` builds `tools/live/inventory_live.c`, also a bot on
`McSession`, and starts its own fresh server (port 25568, work directory
`tools/live/.work/inventory-live`, so it can run next to `live-physics`).
It replays the 48 real-client recordings of the inventory catalog
(`tests/fixtures/inventory/client/`) at their recorded coordinates: the
recording's setup commands go to the server console, the bot sends the
recorded `use_item_on` or `interact` that opens the menu, and every click,
button and key goes through the MEDIUM API on the recorded tick. A scenario
passes when:

- every `container_set_content`, `container_set_slot`, `set_cursor_item`
  and `set_player_inventory` the server sends after the menu opened is one
  the real client also received (a server-computed result), never a
  correction of the bot's prediction;
- the bot is not kicked and every action returns what it returned in the
  recording;
- the swap-offhand key and the SWAP click with button 40 really swap the
  item with the offhand.

It also reports whether each action sent the real client's packets and left
the real client's state. Then it places and breaks torches (once under a
roof) and compares `mc_world_light` over a 31x31x16 box with the light
arrays of the chunks the server sends to a second connection.
`--self-check` sends every `container_click` with a wrong state id: the
server must then resync after each click, and every scenario that clicks
must fail, except the injected menus below.

No vanilla block or entity opens `generic_9x1`, `generic_9x2`,
`generic_9x4` or `generic_9x5`. For the `generic_9x*_injected` recordings,
the recorder therefore hands the real client an `open_screen` and a
`container_set_content` it builds itself. It encodes them with the client's
own codec and writes them as `packet` lines after a `#@ client inject`
line. The server never opened that menu and ignores its clicks, because the
container id does not match. These recordings therefore show what the
real client predicts and sends, not what a server answers. `inventory_live`
applies the same two packets to the bot's inventory at the same point and
checks the predictions and sends.

## HIGH level: a Metal client (prototype, macOS)

The Metal client in `render.m` uses `McSession` for 26.3 (default) and
`Mc188Session` for 1.8.8. The renderer is separate from the library and has
its own tests on macOS.

    make high-data      # once for 26.3, using the server jar
    make high
    build/high --connect 127.0.0.1:25565 --name Bot --assets /path/to/assets
    build/high --version 1.8.8 --connect 127.0.0.1:25565 --name Bot --assets188 ./assets188 --jar188 ../mcprotocol-ref/1.8.8/client.jar

For 1.8.8, extract the client assets under `assets188/assets/minecraft/`.
The jar supplies extra textures and language data. Use `--scene blocks,rain`
to try an offline scene. See [1.8.8 limitations](#minecraft-188) before
connecting to a server.

**Microsoft sign-in (26.3 only).** HIGH links the [online-mode account module](#online-mode-accounts-optional-module)
and needs OpenSSL 3 or newer and libcurl. Run `build/high --name Bot` and choose
**Premium** in the server list. Enter this client's approved Microsoft Entra
application ID or set `MC_AUTH_CLIENT_ID` before launch. The app must support
personal Microsoft accounts and public client flows. Use **Apri Microsoft**
and confirm the device code in the browser with the account that owns Java
Edition. The client uses the verified Minecraft name and UUID.

Sign-in replaces the single saved profile shared with `build/mc_login`. Access
and refresh tokens are stored in `~/.config/mcprotocol/account.json` (mode
0600), with the public application ID in `client-id` alongside it.
`XDG_CONFIG_HOME` overrides `~/.config`. Choose **Premium** and the saved
profile or launch with `--premium` to reuse it. Expired tokens are refreshed
before connecting. A missing or invalid profile stops a Premium connection.
**Account → Torna offline** restores the original `--name` and keeps the
saved profile. Without `--premium`, a fresh launch starts offline.

Mojang assets are never committed: `--assets DIR` (or `./assets`, or
`$MC_ASSETS`) must hold `minecraft/{blockstates,models,textures}` extracted from
the 26.3 client and `reports/blocks.json` (made by `make high-data`). The Unifont
data (`font/unifont.zip`, `unifont_jp.zip`, `unifont_pua.zip` and the real
`font/include/unifont.json`, `unifont_pua.json`) is not in `client.jar`: `make high-fonts`
(`tools/fetch_unifont_assets.sh [ASSETS_DIR]`) copies it from the official launcher
asset store on this machine (`~/Library/Application Support/minecraft/assets`, read
only, newest index that lists it; nothing is downloaded). Without it HIGH draws only
the bitmap fonts and the missing-glyph box for the rest. Click the
window to capture the mouse; WASD, Space, Shift (sneak), Ctrl (sprint), left and
right click (attack/use), Esc releases the mouse, Cmd-Q quits. F3 toggles the
debug screen (also while the mouse is free; on a laptop keyboard it may need
Fn). The sidebar follows the active scoreboard objective, including team
overrides, styled names and number formats. It shows up to 15 visible rows.

Third-person players use the active hand and equipment reported by the
server. Bow and crossbow draw stages advance at 20 game ticks per second.
The renderer also shows blocking, trident, spyglass, horn, brush, eating and
drinking poses. A spyglass follows the head while in use.

The window uses the saved `enableVsync` and `maxFps` settings in `options.txt`.
A frame limit of 260 means unlimited. Use `--vsync` to force display
synchronization or `--fullscreen` to start in native full screen. A worker
waits for the next Metal drawable so the main thread can handle input.
At most one request is outstanding. Windowed mode with VSync off uses two
drawables. Native full screen and VSync use three. F3 reports rendered frames
per second, which can exceed the physical refresh rate.

Dev flags:
`--stats` (one line per second: fps, CPU and GPU ms, mesh ms per section),
`--screenshot out.png --frames N` (offscreen, no window; with `--stats` it prints
a summary of the N measured frames), `--f3` (or `--debug`: start with the debug
screen on, so a `--screenshot` shows it), `--distance CHUNKS`, `--yaw`, `--pitch`, `--perspective 0|1|2`.

The F3 screen is a 2D pass after the 3D scene (orthographic, alpha blended) in
the real vanilla font: `minecraft/font/include/default.json` names the ASCII
bitmap page (`textures/font/ascii.png`), each glyph is as wide as its last lit
pixel column plus one pixel of spacing, the space advances 4, and a character
the page lacks is drawn as `?`. Text has the vanilla shadow (one pixel right and
down, a quarter of the brightness) and each non-empty line a translucent grey
strip, laid out like DebugScreenOverlay (9 pixel lines from y = 2). The GUI scale
is the vanilla auto one, `floor(min(w/320, h/240))` of the drawable size in
pixels, at least 1. Left column: version, fps, `C:` sections drawn/meshed, `E:`
entities drawn/tracked, `XYZ` (`%.3f / %.5f / %.3f`), `Block`, `Chunk` (position
in the section, then the section), `Facing` with yaw and pitch, `Client Light`
from `mc_world_light`, and `Targeted Block` (id and state properties) or
`Targeted Entity` (type and entity id; the registry names are not exposed by the
API) when the pick hits. Right column, real data only: the Metal device name,
the CPU brand string, resident memory of the process, the drawable size and GUI
scale, CPU/GPU frame times (moving average of the same samples as `--stats`),
and the section, vertex, draw and mesh queue counters.

Controls and the HUD: 1-9 and the scroll wheel select the hotbar slot, left click
attacks and breaks (the block shows its destroy stage texture, stage =
floor(progress * 10)), right click uses, `E` opens the inventory (also opened by
the server for chests, crafting tables, furnaces, hoppers, dispensers: the menu
types of `McMenuInfo`), Esc closes it, `Q` over a slot drops, number keys swap
with the hotbar, shift-click moves, double click collects, and the carried stack
follows the cursor. The HUD is drawn like `Gui.java` at the GUI scale
`floor(min(w/320, h/240))`: hotbar with the off-hand slot, item icons from
`items/*.json` and the models (iso cubes for blocks, extruded sprites, tints),
counts, hearts (absorption, poison, wither, frozen, hardcore), food (hunger),
armor, air, xp bar and level, the crosshair sprite and the targeted-block
outline; hidden in creative/spectator where the game hides it. All text goes
through `hud_draw_text`. Dropped items (`minecraft:item`) are drawn with their
model, bobbing and spinning (ground display transform); the stack comes from the
entity data, with a paper sprite while it is unknown.

First person hands (region `HUD HANDS` of `render.m`): a port of
`FirstPersonHandsAndItems` (20 Hz height/swap state, swing state, partial tick
interpolation) and `FirstPersonHandsAndItemsRenderer` for both hands: equip,
swing, eating and drinking, bow, trident, crossbow loading, shield and blocking
poses, brush, bundle, spin attack, `display.firstperson_*` transforms (left hand
flipped like `ItemTransform.apply`), the camera lag rotation (`xBob`/`yBob`), the
real arm and sleeve cubes of the 26.3 player model with the same default skin
and arm width as F5 (`--skin alex:slim` overrides the arm, `--left-handed`
switches hands), the 70 degree hand projection
with near plane clipping, entity lighting with the world lights and the
lightmap at the eye. The transforms are checked against Mojang's code:
`tools/hands_oracle/run.sh` runs the real `FirstPersonHandsAndItemsRenderer`
(Java 25 and `../mcprotocol-ref/26.3/classpath.txt`, nothing of it is
committed) for 42 scenarios into `tests/fixtures/hands/hands.txt`, and
`tests/high_hud_test.c` compares every matrix within 2e-4.

Dropped items (region `HUD` of `render.m`): `ItemEntityRenderer` ported 1:1: the
bob and spin from a per-entity age (ticks since the entity was added) and
`ItemEntity.bobOffs`, the lift `-modelBoundingBox.minY + 1/16`, the copies of a
stack (`getRenderedAmount`: 1, 2, 3, 4 or 5 copies, the random seeded with the item
id, the 3D offsets for a model deeper than 1/16 and the layout along z for a flat
one), the light at the entity, the blob shadow (radius 0.15, strength 0.75) and
`ItemPickupParticle` (3 ticks, time squared, the frozen render state), with the
stack of the item entity shrinking by the amount of `take_item_entity`.
`tools/item_oracle/run.sh` runs the real classes into `tests/fixtures/item/item.txt`
and `tests/high_item_test.c` compares the numbers.

**Headless recording.** With `--connect` or `--scene`, use `--live PREFIX`
for numbered PNG files or `--live-raw PATH` for raw RGBA frames in a file
or FIFO. The default rate is 20 fps. Set `--live-fps N` to change it and
`--live-max S` to stop after S seconds. Otherwise recording continues until
SIGINT or SIGTERM. On 26.3, `--auto-close` closes server-opened containers.

Dev flags: `--size WxH`, `--fov DEG`, `--hotbar N`, `--inventory`,
`--mouse X,Y` (hover and tooltip), `--hold wasdjkclr` (l/r hold attack/use),
`--sign "a|b|c|d"` (1.8.8 without a window: the lines of a placed sign),
`--no-hud`, `--fake-menu chest|bigchest|furnace|crafting|dispenser|hopper`,
`--tick N --partial F` (pin the hand animation: the swing at tick N, or with
`--use eat|drink|bow|block|brush|trident|crossbow` that use animation with N
ticks used), `--skin`, `--left-handed`, `--wait S`, `--screen fonttest` (a sheet of
text in every font style, for screenshots). `make test-high` runs the
mesher, text (F3: glyph metrics, text-to-quads, F3 lines), font, HUD and player model unit tests (`tests/high_mesh_test.c`, `tests/high_text_test.c`, `tests/high_font_test.c`, `tests/high_hud_test.c`, `tests/high_model_test.c`
include `render.m` with `RENDER_NO_METAL`, so they need no GPU; the HUD tests
need the assets for the model checks).

On macOS, `make test-high-render` renders fixed-tick scenes offscreen with
Metal and the local assets. It simulates contention for the chunk mesher
and compares pixels for dropped items, pickups, the first-person arm and
F1. It also checks player name visibility after a passenger disappears.
Set `HIGH_RENDER_OUT` to an existing directory to keep the PNGs.

Fonts (region `text` of `render.m`, `HFont`): the font is built from `font/default.json` of
the assets like vanilla's `FontManager`: `reference` providers (include files), the `uniform`
and `jp` filter conditions (the game defaults, both off), `space`, `bitmap` (own height and
ascent, the glyph advance from the opaque columns) and `unihex` providers. The Unifont zips are
read lazily (11 ms, only when a code point is not in the bitmap fonts), each `.hex` line is
8x16 or 16x16 (24 and 32 bit rows parse too), `size_overrides` and the width/2+1 advance are
`UnihexProvider`'s, with its shadow and bold offset of 0.5. A glyph is baked into a 16x16 tile of
a pool in the HUD atlas the first time it is drawn and only that tile is uploaded; a code point
that no provider has is vanilla's 5x8 missing glyph box. Widths (`hud_text_width`,
`hc_text_width`, the word wrap) use the real float advances, bold included.
`tests/high_font_test.c` checks the hex parser, UTF-8 (and modified UTF-8) decoding, the zip
reader, the fallback order and filters, and compares every glyph of the main Unifont provider
(114432 of them: advance, width, columns, a hash of the rows) with the real `UnihexProvider`
through `tools/font_oracle` (`tests/fixtures/font/unihex.txt`, numbers only). Approximate: the
`font` field of a text style (`uniform`, `alt`, `illageralt`) is not applied (the default font
is used), there is no UI for the two font options, a `.hex` line that is invalid is skipped (the
Java loader fails the whole file), glyphs wider than 16 pixels are not drawn, and the
obfuscated style picks from all glyphs of the same advance with a hash, not Java's random.

First-person swings use the main hand and a fixed six-tick duration, even
with haste or mining fatigue. The hand renderer subdivides large faces for
perspective and uses painter order for visibility. Walking bob, durability
bars and front lighting for flat items in hand are incomplete. See the
[26.3 limitations](#minecraft-263) for other outstanding differences.

**Block audit.** `build/high --connect H:P --audit REPORT.txt` connects, waits for
the chunks around the player and writes a report with, for every distinct block state
of the loaded world, whether it resolved a model, how many quads the mesher emits for it
alone in a cell of air, whether a texture fell back to the missing texture (the vanilla
magenta and black checkerboard, so a defect is visible and not a hole), whether a
`#variable` was unresolved, and whether it was skipped on purpose. The same core
(`hm_audit`, pure C) runs on all 35723 states of the table in `make test-high`, which
fails on any state with a problem. Animated textures (`.mcmeta`) are listed in the
report and play in the client: the atlas keeps the first frame, and the render thread runs the
vanilla animation state (frametime, per-frame times, interpolation) once per 20 Hz game tick and
rewrites the cells of every sprite whose frame changed, on all mip levels (fire, water, lava, magma,
sea lantern, prismarine, command blocks, kelp, lanterns, GUI sprites).

Blocks that vanilla draws with a block entity renderer have no geometry in the chunk
mesh (the blockstate model is only a particle texture). They are drawn here as a
stand-in: a cuboid of the particle texture with the outline of the vanilla shape.
Stand-ins: chests (also trapped, ender, the copper chests and double chests), shulker
boxes, banners (standing and wall), skulls and heads (standing and wall), the decorated
pot, the conduit, the copper golem statues, and the end portal and end gateway (black).
Nothing is drawn on purpose for air, `barrier`, `light`, `structure_void`,
`moving_piston`, the `bubble_column` block (its water is drawn, the bubbles are
particles), the wall states with no post and no side (they never occur), and the top
half of a pitcher crop at its first age. `tools/live/high_museum.py` builds a block
museum on a local vanilla server to look at all of it with `--screenshot`.

### F5 camera and the player model

F5 cycles the camera like vanilla `CameraType`: first person, third person back,
third person front. The third-person camera sits 4 blocks behind (or in front of,
view flipped) the eye along the look vector and is pulled in by the eight 0.1
corner clips of `Camera.getMaxZoom` (`mc_local_player_clip_visual`, Block.VISUAL:
glass, panes and bars are see-through, snow layers and fences use their visual
shape). The eye height eases like `Camera.eyeHeight`, and the position is
interpolated with the partial tick. The crosshair stays, mouse look is unchanged,
and the local player's own body is drawn in third person (never in first person).
The first-person hands are drawn only in first person; the HUD, the F3 screen
and the crosshair work in all three views.
`--perspective 0|1|2` picks the starting camera, also for `--screenshot`.

Every tracked player (and the local one in third person) is drawn with the real
`PlayerModel` layout: head, hat, body, jacket, arms, sleeves, legs and pants as
cuboids with the vanilla UV mapping, wide or slim, from
`textures/entity/player/{wide,slim}/*.png` in the assets (the skins live in the
block atlas). The local player uses the authenticated UUID when signed in
and the offline UUID otherwise. Players get `DefaultPlayerSkin` from the UUID hash. There is
no skin server lookup, so every player wears one of the 18 default skins, and the
skin parts mask (`set_entity_data`) decides which overlay layers show. The
animation is ported from the real classes and runs at 20 Hz with the partial
tick: `HumanoidModel.setupAnim` (walk swing, sneak, riding, swimming, crawling,
fall flying head, item/bow/crossbow/block/spyglass/horn/brush arm poses, attack
swing, arm sway), `WalkAnimationState`, `LivingEntity` body and head turn,
`SwingState` (swing_animation), swim amount, the `LivingEntityRenderer` and
`AvatarRenderer` transforms and the entity light. Both hands render equipped
items. Player riding poses follow MEDIUM's current mount state so a removed
or replaced vehicle releases the rider without a separate passenger update.

`tools/model_oracle` runs the real 26.3 classes (numbers only, nothing of Mojang's
code is copied) and writes `tests/fixtures/model/model.trace`: the model parts and
cuboid polygons, seven animation scenarios (walk, sprint with turns, backpedal,
swing, head turn, swim, sneak) at three partial ticks, 1500 random
`AvatarRenderState` poses, 344 third-person camera cases against a block scene
and the default skin of 65 UUIDs. `tests/high_model_test.c` compares the C port to
it (animation exact to the last float bit, camera to 1e-6);
`sh tools/model_oracle/run.sh --check` verifies the fixture is current.

Remaining gaps include capes and elytra, the sleeping pose (the player is
hidden while in bed), frozen shaking and mount seat offsets.

## Verification

The local verification gates are:

```sh
make test
make test-amalgamation
make test-exports
make generate-check
make test-sanitize
make fuzz-smoke
make coverage
make benchmark-codec
make check
make live-physics      # MEDIUM on a local vanilla 26.3 server; not in `make test`
make live-inventory    # MEDIUM inventory and light on a local server; not in `make test`
```

`make test` includes five groups of MEDIUM checks. `test-medium` runs the
per-area unit tests: math, world, block data, movement, fluids and the local
player. Every MEDIUM slot is implemented, so `test-medium` sets the
`MC_*_REQUIRE_PHYSICS` switches and a test that finds a slot still a stub
fails instead of skipping. `test-medium-traces` replays the 61 O1/O2
physics traces and the 40 committed cases of the 1.8.8 client bit for bit. `test-medium-fp-contract` checks that a build
that contracts into FMA is refused. `test-medium-inventory` runs the unit
tests of item data, component hashes, inventory, menus, the hand keys and
light. `test-medium-inventory-traces` replays the 112 inventory traces
(64 from Mojang menus run headless, 48 from the real client) and the 20
light traces (10 + 10). `make test-sanitize` also runs, under ASan and
UBSan, the physics, inventory and light unit tests and the physics,
inventory and light trace replays. It fails on any SKIP and when a replay
does not cover every committed trace.

The amalgamation test copies only `api.c` and `api.h` to an isolated temporary
directory and compiles a consumer with zlib. The export test compares every
global definition in `api.o` with a reviewed allowlist. `generate-check`
performs a full read-only regeneration when the configured minecraft-data
checkout exists; an offline checkout still verifies the committed generated
byte hashes and overlay hash.

`make test` is split into unit, codec, stream, typed-packet, bounded-envelope,
canonical, golden, replay, property and generator tests. The golden harness
checks every truncated prefix and strict trailing data for 165 packet/version
fixtures. `make test-differential` independently decodes and re-encodes that
same corpus with `node-minecraft-protocol`; Node.js is tooling-only and is not
part of `make test` or the library. Eight libFuzzer targets compile as exactly
`target.c + api.c`, and the coverage target emits both LLVM source coverage and
a 52-protocol family matrix whose chunk columns are executed round-trip
probes.

The public API has been exercised against Perry using all 51 supported
revisions for session/login, movement correction, inventory translation and
chunk lifecycle. Additional tests cover status, raw encrypted streams, raw
server handshakes, compressed batches, malformed codecs, partial-frame
timeouts, UUIDs, NBT, positions and ItemStack wire families under ASan/UBSan.

Packet catalogs available in the local Prismarine oracle were compared over
7,615 `(protocol, state, direction, ID, name)` entries with zero differences.
Perry remains private and is not needed to build or use this repository.

## Benchmark

`make benchmark-codec` runs allocation-free codec workloads for VarInt,
movement, position/look, attack, NBT, framing, compressed framing and canonical
normalization, plus simulated 1/32/256-stream, burst and mixed-corpus loads. It
records ns/op, packets/s, bytes/s, instrumented `api.c` allocations/op,
retained buffer capacity and peak process RSS in
`benchmark/codec_results.json`; a matching checked-in environment applies
the calibrated 5% primitive and 10% complex-path regression gates. The default
run uses two discarded warm-ups, nine measured repetitions and medians over one
million operations per workload.

The reproducible benchmark compares this library with
`minecraft-protocol` 1.68.0 on protocol 47 offline workloads inspired by
multi-client test traffic. It contains no Perry source or fixture.

![Protocol client benchmark](benchmark/results.png)

| Workload | Work per run | mcprotocol.c | minecraft-protocol | Speedup |
| --- | ---: | ---: | ---: | ---: |
| Sequential offline login | 32 sessions | 13.694 ms | 619.948 ms | 45.27× |
| Keep-alive stream | 10,000 echoes | 236.425 ms | 487.420 ms | 2.06× |
| 32 concurrent streams | 8,192 echoes | 120.766 ms | 883.755 ms | 7.32× |

The checked-in run uses two discarded warm-ups and seven measured repetitions.
The chart reports median operations per second with interquartile-range error
bars; higher is better. Both implementations connect to the same loopback mock
server, which validates every handshake, username and keep-alive token. Client
order alternates on each repetition, and every sample is retained in
`benchmark/results.json`.

Reproduce the run with Node.js/npm and Python/Matplotlib installed:

```sh
make benchmark
```

The benchmark runner, mock server, C/Node drivers, dependency lock and plotting
script are all in `benchmark/`. Results apply only to the published workloads
and hardware; protocol validation failure aborts a run instead of producing a
timing.

## License

MIT. See `LICENSE`.
