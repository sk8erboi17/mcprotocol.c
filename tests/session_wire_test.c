#define _POSIX_C_SOURCE 200809L

/* Internal test: it calls the static session-management parsers and reads the
 * McClient cookie jar and transfer fields the public API keeps opaque. */
#include "api.c"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Differential wire test of the session-management formats (differential vs
 * the Java oracle): tests/fixtures/session/wire.txt holds one line per
 * packet, the bytes Mojang's 26.3 STREAM_CODEC produces for a fixed input
 * (tools/session_oracle/SessionOracle.java, protocol 777, host 127.0.0.1,
 * port 25599; `make session-oracle-check` re-runs it and compares).
 *
 * Encode direction: every fixture line is rebuilt with the same writer
 * primitives the library uses for that packet (the mc_client_open handshake,
 * the cookie_respond answer, the login plugin response builder, the
 * known_packs_respond echo), and the bytes must match the oracle exactly.
 * Decode direction: the clientbound lines are fed to the library's real
 * strict parsers (registry_data_accept, cookie_store_read, handle_transfer,
 * the plugin-request parse of the login loop) and must be accepted with the
 * expected fields. The socket-bound answers themselves are exercised
 * end to end by session_test and session_transfer_test. */

#define FIXTURE_PATH "tests/fixtures/session/wire.txt"
#define ORACLE_PROTOCOL 777
#define ORACLE_HOST "127.0.0.1"
#define ORACLE_PORT 25599
#define ORACLE_TRANSFER_PORT 25598   /* the oracle's PORT - 1 */

#define MAX_LINES 64

typedef struct FixtureLine {
    char name[64];
    unsigned char data[512];
    size_t size;
} FixtureLine;

static FixtureLine fixture_lines[MAX_LINES];
static size_t fixture_count = 0U;

static void fail_exit(void)
{
    fputc('\n', stderr);
    exit(EXIT_FAILURE);
}

#define FAIL(...) do { \
    fprintf(stderr, "FAIL session wire: "); \
    fprintf(stderr, __VA_ARGS__); \
    fail_exit(); \
} while (0)

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void load_fixture(void)
{
    FILE *file = fopen(FIXTURE_PATH, "r");
    if (file == NULL) {
        fprintf(stderr, "FAIL session wire: cannot open " FIXTURE_PATH "\n");
        exit(EXIT_FAILURE);
    }
    char line[2048];
    while (fgets(line, sizeof(line), file) != NULL) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        if (fixture_count >= MAX_LINES) {
            fprintf(stderr, "FAIL session wire: too many fixture lines\n");
            exit(EXIT_FAILURE);
        }
        FixtureLine *entry = &fixture_lines[fixture_count];
        size_t index = 0U;
        while (line[index] != '\0' && line[index] != ' ' && line[index] != '\t'
                && line[index] != '\n' && line[index] != '\r') {
            if (index + 1U >= sizeof(entry->name)) {
                fprintf(stderr, "FAIL session wire: fixture name too long\n");
                exit(EXIT_FAILURE);
            }
            entry->name[index] = line[index];
            ++index;
        }
        entry->name[index] = '\0';
        entry->size = 0U;
        int high = -1;
        for (; line[index] != '\0'; ++index) {
            if (line[index] == ' ' || line[index] == '\t'
                    || line[index] == '\n' || line[index] == '\r') continue;
            const int digit = hex_digit(line[index]);
            if (digit < 0) {
                fprintf(stderr, "FAIL session wire: bad byte in %s\n",
                    entry->name);
                exit(EXIT_FAILURE);
            }
            if (high < 0) {
                high = digit;
            } else {
                if (entry->size >= sizeof(entry->data)) {
                    fprintf(stderr, "FAIL session wire: %s too long\n",
                        entry->name);
                    exit(EXIT_FAILURE);
                }
                entry->data[entry->size] =
                    (unsigned char)((high << 4) | digit);
                ++entry->size;
                high = -1;
            }
        }
        if (high >= 0) {
            fprintf(stderr, "FAIL session wire: odd hex in %s\n",
                entry->name);
            exit(EXIT_FAILURE);
        }
        ++fixture_count;
    }
    fclose(file);
    if (fixture_count == 0U) {
        fprintf(stderr, "FAIL session wire: empty fixture\n");
        exit(EXIT_FAILURE);
    }
}

static const FixtureLine *fixture_line(const char *name)
{
    for (size_t index = 0U; index < fixture_count; ++index) {
        if (strcmp(fixture_lines[index].name, name) == 0) {
            return &fixture_lines[index];
        }
    }
    FAIL("fixture has no line '%s'", name);
    return NULL;
}

static void dump_bytes(const char *label, const unsigned char *data,
    size_t size)
{
    fprintf(stderr, "%s:", label);
    for (size_t index = 0U; index < size; ++index) {
        fprintf(stderr, " %02x", data[index]);
    }
}

/* the built payload must equal the oracle's bytes for that packet */
static void expect_matches_oracle(const char *name, const McPacket *built)
{
    const FixtureLine *expected = fixture_line(name);
    if (built->length == expected->size
            && memcmp(built->data, expected->data, expected->size) == 0) {
        return;
    }
    dump_bytes("built ", built->data, built->length);
    fputc('\n', stderr);
    dump_bytes("oracle", expected->data, expected->size);
    fputc('\n', stderr);
    FAIL("'%s' differs from the oracle", name);
}

/* ClientIntentionPacket: varint protocol + Identifier host + unsigned short
 * port + varint intention. Same writer calls as mc_client_open. */
static void check_handshake(const char *name, int32_t intention)
{
    unsigned char storage[512];
    McPacket packet;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_varint(&packet, ORACLE_PROTOCOL));
    assert(mc_packet_string(&packet, ORACLE_HOST));
    assert(mc_packet_u16(&packet, (uint16_t)ORACLE_PORT));
    assert(mc_packet_varint(&packet, intention));
    expect_matches_oracle(name, &packet);
}

/* ServerboundCookieResponsePacket: Identifier + writeNullable(byteArray).
 * Absent key: boolean false. Present key, even empty: boolean true + VarInt
 * length + bytes. Same writer calls as cookie_respond. */
static void check_cookie_response(const char *name, const char *key,
    bool present, const unsigned char *data, size_t size)
{
    unsigned char storage[512];
    McPacket packet;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_string(&packet, key));
    if (present) {
        assert(mc_packet_u8(&packet, 1U));
        assert(mc_packet_varint(&packet, (int32_t)size));
        if (size != 0U) assert(mc_packet_bytes(&packet, data, size));
    } else {
        assert(mc_packet_u8(&packet, 0U));
    }
    expect_matches_oracle(name, &packet);
}

/* ServerboundCustomQueryAnswerPacket (null payload): varint transaction id +
 * boolean false. Same writer calls as the login loop's plugin answer. */
static void check_plugin_answer(const char *name, int32_t transaction_id)
{
    unsigned char storage[64];
    McPacket packet;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_varint(&packet, transaction_id));
    assert(mc_packet_u8(&packet, 0U));
    expect_matches_oracle(name, &packet);
}

/* ClientboundStoreCookiePacket: Identifier + byteArray (VarInt length). */
static void check_store_cookie(const char *name, const char *key,
    const unsigned char *data, size_t size)
{
    unsigned char storage[512];
    McPacket packet;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_string(&packet, key));
    assert(mc_packet_varint(&packet, (int32_t)size));
    if (size != 0U) assert(mc_packet_bytes(&packet, data, size));
    expect_matches_oracle(name, &packet);
}

/* ClientboundSelectKnownPacks / ServerboundSelectKnownPacks: list of
 * (namespace, id, version) Identifier triples. */
static void check_known_packs(const char *name)
{
    unsigned char storage[512];
    McPacket packet;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_varint(&packet, 1));
    assert(mc_packet_string(&packet, "minecraft"));
    assert(mc_packet_string(&packet, "oracle_pack"));
    assert(mc_packet_string(&packet, "1.0.0"));
    expect_matches_oracle(name, &packet);
}

/* ClientboundRegistryDataPacket: Identifier registry + list of
 * (Identifier + optional NBT); the NBT is NbtIo.writeAnyTag with an
 * anonymous root (an empty compound is just type 10 + TAG_End). */
static void check_registry_data(const char *name)
{
    static const unsigned char empty_compound[2] = {0x0aU, 0x00U};
    unsigned char storage[512];
    McPacket packet;
    mc_packet_init(&packet, storage, sizeof(storage));
    assert(mc_packet_string(&packet, "minecraft:oracle_registry"));
    assert(mc_packet_varint(&packet, 2));
    assert(mc_packet_string(&packet, "minecraft:entry_a"));
    assert(mc_packet_u8(&packet, 0U));          /* Optional.empty */
    assert(mc_packet_string(&packet, "minecraft:entry_b"));
    assert(mc_packet_u8(&packet, 1U));          /* Optional.of(...) */
    assert(mc_packet_bytes(&packet, empty_compound, sizeof(empty_compound)));
    expect_matches_oracle(name, &packet);
}

/* the empty acknowledgements: finish_configuration and
 * configuration_acknowledged carry no body, like the library's send_frame
 * calls with NULL/0 */
static void check_empty(const char *name)
{
    const FixtureLine *line = fixture_line(name);
    if (line->size != 0U) FAIL("'%s' is not empty in the fixture", name);
}

static void check_encode_direction(void)
{
    check_handshake("handshake_status", 1);
    check_handshake("handshake_login", 2);
    check_handshake("handshake_transfer", 3);

    check_cookie_response("cookie_absent", "mc:absent", false, NULL, 0U);
    check_cookie_response("cookie_empty", "mc:empty", true, NULL, 0U);
    {
        static const unsigned char data[3] = {(unsigned char)'a',
            (unsigned char)'b', (unsigned char)'c'};
        check_cookie_response("cookie_data", "mc:session", true, data, 3U);
    }

    check_plugin_answer("custom_query_answer", 7);

    /* ClientboundPingPacket: a single big-endian int32, echoed by the pong */
    {
        unsigned char storage[64];
        McPacket packet;
        mc_packet_init(&packet, storage, sizeof(storage));
        assert(mc_packet_i32(&packet, 42));
        expect_matches_oracle("ping_cb", &packet);
    }

    {
        unsigned char storage[512];
        McPacket packet;
        mc_packet_init(&packet, storage, sizeof(storage));
        assert(mc_packet_string(&packet, "mc:session"));
        expect_matches_oracle("cookie_request_cb", &packet);
    }
    {
        static const unsigned char data[3] = {(unsigned char)'a',
            (unsigned char)'b', (unsigned char)'c'};
        check_store_cookie("store_cookie_cb", "mc:session", data, 3U);
        check_store_cookie("store_cookie_empty_cb", "mc:empty", NULL, 0U);
    }

    /* ClientboundTransferPacket: Identifier host + VarInt port */
    {
        unsigned char storage[512];
        McPacket packet;
        mc_packet_init(&packet, storage, sizeof(storage));
        assert(mc_packet_string(&packet, ORACLE_HOST));
        assert(mc_packet_varint(&packet, ORACLE_TRANSFER_PORT));
        expect_matches_oracle("transfer_cb", &packet);
    }

    check_known_packs("known_packs_cb");
    check_known_packs("known_packs_sb");
    check_registry_data("registry_data_cb");

    check_empty("finish_configuration_sb");
    check_empty("configuration_acknowledged_sb");
}

static void check_decode_direction(void)
{
    char error[256];

    /* registry_data_cb into the real acceptor: both entries parse, the
     * optional NBT is consumed, nothing is left over */
    {
        const FixtureLine *line = fixture_line("registry_data_cb");
        McReader body;
        mc_reader_init_mode(&body, line->data, line->size, MC_DECODE_STRICT,
            NULL);
        error[0] = '\0';
        if (registry_data_accept(NULL, &body, error, sizeof(error)) != 0) {
            FAIL("registry_data_accept rejected the oracle bytes: %s", error);
        }
        if (!mc_reader_finish(&body)) {
            FAIL("registry_data_accept did not consume the whole body");
        }
    }

    /* store_cookie_cb and store_cookie_empty_cb into the real jar reader;
     * the stored cookie must round-trip byte for byte */
    {
        McClient *client = mc_client_create(ORACLE_PROTOCOL, NULL, NULL,
            error, sizeof(error));
        if (client == NULL) FAIL("mc_client_create: %s", error);
        const FixtureLine *data = fixture_line("store_cookie_cb");
        McReader body;
        mc_reader_init_mode(&body, data->data, data->size, MC_DECODE_STRICT,
            NULL);
        if (cookie_store_read(client, &body) != 0) {
            FAIL("cookie_store_read rejected store_cookie_cb");
        }
        const FixtureLine *empty = fixture_line("store_cookie_empty_cb");
        mc_reader_init_mode(&body, empty->data, empty->size, MC_DECODE_STRICT,
            NULL);
        if (cookie_store_read(client, &body) != 0) {
            FAIL("cookie_store_read rejected store_cookie_empty_cb");
        }
        if (client->cookie_count != 2U) FAIL("cookie jar has %u entries",
            (unsigned int)client->cookie_count);
        if (client->cookie_count == 2U) {
            const McCookie *session = &client->cookies[0];
            const McCookie *empty_cookie = &client->cookies[1];
            if (session->key_size != 10U
                    || memcmp(session->key, "mc:session", 10U) != 0
                    || session->size != 3U
                    || memcmp(session->data, "abc", 3U) != 0) {
                FAIL("stored cookie does not round-trip");
            }
            if (empty_cookie->key_size != 8U
                    || memcmp(empty_cookie->key, "mc:empty", 8U) != 0
                    || empty_cookie->size != 0U) {
                FAIL("empty cookie did not round-trip");
            }
        }
        mc_client_destroy(client);
    }

    /* transfer_cb into the real handler: the target is remembered for the
     * reconnect and the TRANSFER intent is set for the next handshake */
    {
        McClient *client = mc_client_create(ORACLE_PROTOCOL, NULL, NULL,
            error, sizeof(error));
        if (client == NULL) FAIL("mc_client_create: %s", error);
        const FixtureLine *line = fixture_line("transfer_cb");
        McReader body;
        mc_reader_init_mode(&body, line->data, line->size, MC_DECODE_STRICT,
            NULL);
        error[0] = '\0';
        if (handle_transfer(client, &body, error, sizeof(error)) != 0) {
            FAIL("handle_transfer rejected the oracle bytes: %s", error);
        }
        if (!mc_reader_finish(&body)) FAIL("handle_transfer left bytes");
        if (strcmp(client->transfer_host, ORACLE_HOST) != 0
                || client->transfer_port != (uint16_t)ORACLE_TRANSFER_PORT
                || !client->transfer_pending || !client->transfer_intent) {
            FAIL("transfer target not recorded correctly");
        }
        mc_client_destroy(client);
    }

    /* custom_query_request into the login loop's parse: varint transaction id
     * then the Identifier channel, nothing left over */
    {
        const FixtureLine *line = fixture_line("custom_query_request");
        McReader body;
        int32_t transaction_id = -1;
        McBytes channel = {0};
        mc_reader_init_mode(&body, line->data, line->size, MC_DECODE_STRICT,
            NULL);
        if (!mc_reader_varint(&body, &transaction_id) || transaction_id != 7) {
            FAIL("plugin request transaction id is not 7");
        }
        if (!mc_reader_string(&body, &channel) || channel.size != 12U
                || memcmp(channel.data, "mc:negotiate", 12U) != 0) {
            FAIL("plugin request channel is not mc:negotiate");
        }
        if (!mc_reader_finish(&body)) FAIL("plugin request left bytes");
    }

    /* cookie_request_cb: exactly one Identifier, which is what cookie_respond
     * requires of the request body before answering */
    {
        const FixtureLine *line = fixture_line("cookie_request_cb");
        McReader body;
        McBytes key = {0};
        mc_reader_init_mode(&body, line->data, line->size, MC_DECODE_STRICT,
            NULL);
        if (!mc_reader_string(&body, &key) || key.size != 10U
                || memcmp(key.data, "mc:session", 10U) != 0
                || mc_reader_remaining(&body) != 0U) {
            FAIL("cookie request body is not a single Identifier");
        }
    }

    /* ping_cb: a single int32 the pong echoes unchanged */
    {
        const FixtureLine *line = fixture_line("ping_cb");
        McReader body;
        int32_t id = -1;
        mc_reader_init_mode(&body, line->data, line->size, MC_DECODE_STRICT,
            NULL);
        if (!mc_reader_i32(&body, &id) || id != 42
                || !mc_reader_finish(&body)) {
            FAIL("ping body is not the single int32 42");
        }
    }

    /* On 776+ the client echoes the server's known-pack list verbatim
     * (known_packs_respond copies the body), so the oracle's client list and
     * the client's answer must be the same bytes */
    {
        const FixtureLine *server = fixture_line("known_packs_cb");
        const FixtureLine *echo = fixture_line("known_packs_sb");
        if (server->size != echo->size
                || memcmp(server->data, echo->data, server->size) != 0) {
            FAIL("known-pack echo differs from the server list");
        }
    }
}

int main(void)
{
    load_fixture();
    check_encode_direction();
    check_decode_direction();
    puts("PASS session wire: handshake, cookies, custom query, transfer, "
         "known packs and registry data match the 26.3 oracle byte for byte");
    return EXIT_SUCCESS;
}
