#define _POSIX_C_SOURCE 200809L

#include "api.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* Session-management test (CoralMC-style lobby): the library client must
 * survive the packets a proxy sends between servers without an application:
 * ping, store_cookie/cookie_request, the PLAY -> CONFIGURATION -> PLAY swap
 * (start_configuration, known packs echo, registry data) and the transfer
 * packet, then reconnect with the TRANSFER handshake intention and an intact
 * cookie jar.
 *
 * The parent runs a real McClient over a real TCP connection; the forked
 * children are mock servers built on mc_server_accept, exactly as in
 * connect_profile_test. Protocol 777 (26.3). */

static const McUuid PROFILE_ID = {{
    0x21U, 0x43U, 0x65U, 0x87U, 0xa9U, 0xcbU, 0xedU, 0x0fU,
    0x10U, 0x32U, 0x54U, 0x76U, 0x98U, 0xbaU, 0xdcU, 0xfeU,
}};

/* A configuration keepalive id above 2^31, echoed byte for byte. */
static const unsigned char KEEP_ALIVE[] = {
    0x00U, 0x00U, 0x00U, 0x00U, 0x80U, 0x03U, 0x5aU, 0x8cU,
};

/* The known-pack list the swap sends: varint 1 + ("minecraft",
 * "oracle_pack", "1.0.0"). On 776+ the client echoes it back verbatim. */
static const unsigned char KNOWN_PACK_LIST[] = {
    0x01U,
    0x09U, 0x6dU, 0x65U, 0x63U, 0x72U, 0x61U, 0x66U, 0x74U,
    0x0bU, 0x6fU, 0x72U, 0x61U, 0x63U, 0x6cU, 0x65U, 0x5fU,
    0x70U, 0x61U, 0x63U, 0x6bU,
    0x05U, 0x31U, 0x2eU, 0x30U, 0x2eU, 0x30U,
};

/* NbtIo.writeAnyTag of an empty CompoundTag: type 10 + TAG_End. */
static const unsigned char EMPTY_COMPOUND[] = {0x0aU, 0x00U};

static int poll_until(McClient *peer, const bool *complete, char *error,
    size_t error_size)
{
    for (unsigned int attempt = 0U; attempt < 4U && !*complete; ++attempt) {
        if (mc_client_poll(peer, 5000U, error, error_size) <= 0) return -1;
    }
    return *complete ? 0 : -1;
}

/* ServerboundCookieResponsePacket: Identifier + boolean + optional
 * byteArray. Returns the parse success; *matched reports whether the key
 * (and, when present, the payload) is the expected one; *present receives
 * the nullable flag when it is non-NULL. */
static bool cookie_response_matches(const unsigned char *payload,
    size_t payload_size, const char *key, const unsigned char *expected_data,
    size_t expected_size, bool *matched, bool *present)
{
    McReader reader;
    McBytes decoded_key = {0};
    McBytes data = {0};
    bool has_payload = false;
    int32_t size = -1;

    *matched = false;
    if (present != NULL) *present = false;
    mc_reader_init_mode(&reader, payload, payload_size, MC_DECODE_STRICT, NULL);
    if (!mc_reader_string_bounded(&reader, 64U, &decoded_key)) return false;
    if (!mc_reader_bool(&reader, &has_payload)) return false;
    if (has_payload) {
        if (!mc_reader_varint(&reader, &size) || size < 0) return false;
        if (!mc_reader_bytes(&reader, (size_t)size, &data)) return false;
    }
    if (!mc_reader_finish(&reader)) return false;
    if (present != NULL) *present = has_payload;
    *matched = decoded_key.size == strlen(key)
        && memcmp(decoded_key.data, key, decoded_key.size) == 0
        && (!has_payload || (expected_data != NULL
            && data.size == expected_size
            && memcmp(data.data, expected_data, expected_size) == 0));
    return true;
}

typedef struct SessionOneObservation {
    int protocol;
    bool valid;
    bool login_start;
    bool login_cookie_answered;
    bool custom_query_answered;
    bool login_acknowledged;
    bool cfg_settings;
    unsigned int cfg_finish_count;
    bool cfg_finish_seen;
    bool cfg_finish_two;
    bool play_pong;
    bool play_cookie;
    bool play_ack;
    bool cfg_keepalive;
    bool cfg_pong;
    bool cfg_cookie;
    bool cfg_known_packs;
} SessionOneObservation;

static void observe_session_one(void *userdata, McState state,
    int32_t packet_id, const unsigned char *payload, size_t payload_size)
{
    SessionOneObservation *observation = userdata;
    const char *name = observation == NULL ? NULL : mc_packet_name(
        observation->protocol, state, MC_PACKET_SERVERBOUND, packet_id);
    if (observation == NULL || name == NULL || !observation->valid) return;

    if (state == MC_STATE_LOGIN) {
        if (strcmp(name, "login_start") == 0) {
            observation->login_start = true;
        } else if (strcmp(name, "cookie_response") == 0) {
            bool matched = false;
            bool present = true;
            observation->valid = cookie_response_matches(payload,
                payload_size, "login|k", NULL, 0U, &matched, &present);
            /* The jar is empty during login: the answer is absent. */
            observation->login_cookie_answered =
                observation->valid && matched && !present;
        } else if (strcmp(name, "login_plugin_response") == 0) {
            /* 26.3 custom query answer: VarInt transaction id + null
             * payload (boolean false). */
            McReader reader;
            int32_t transaction_id = -1;
            bool present = true;
            mc_reader_init_mode(&reader, payload, payload_size,
                MC_DECODE_STRICT, NULL);
            observation->valid = mc_reader_varint(&reader, &transaction_id)
                && transaction_id == 7
                && mc_reader_bool(&reader, &present) && !present
                && mc_reader_finish(&reader);
            observation->custom_query_answered = observation->valid;
        } else if (strcmp(name, "login_acknowledged") == 0) {
            /* The client's first CONFIGURATION finish_configuration, seen
             * while the peer is still in LOGIN, exactly as in
             * connect_profile_test. */
            observation->valid = payload_size == 0U;
            observation->login_acknowledged = observation->valid;
        }
    } else if (state == MC_STATE_CONFIGURATION) {
        if (strcmp(name, "settings") == 0) {
            observation->cfg_settings = payload_size > 0U;
            observation->valid = observation->cfg_settings;
        } else if (strcmp(name, "finish_configuration") == 0) {
            observation->valid = payload_size == 0U;
            if (observation->valid) {
                observation->cfg_finish_count += 1U;
                observation->cfg_finish_seen = true;
                if (observation->cfg_finish_count >= 2U) {
                    observation->cfg_finish_two = true;
                }
            }
        } else if (strcmp(name, "keep_alive") == 0) {
            observation->valid = payload_size == sizeof(KEEP_ALIVE)
                && memcmp(payload, KEEP_ALIVE, sizeof(KEEP_ALIVE)) == 0;
            observation->cfg_keepalive = observation->valid;
        } else if (strcmp(name, "select_known_packs") == 0) {
            /* 776+ full selection: the client echoes the server list
             * verbatim (ClientConfigurationPacketListenerImpl). */
            observation->valid = payload_size == sizeof(KNOWN_PACK_LIST)
                && memcmp(payload, KNOWN_PACK_LIST,
                    sizeof(KNOWN_PACK_LIST)) == 0;
            observation->cfg_known_packs = observation->valid;
        } else if (strcmp(name, "pong") == 0) {
            McReader reader;
            int32_t nonce = -1;
            mc_reader_init_mode(&reader, payload, payload_size,
                MC_DECODE_STRICT, NULL);
            observation->valid = mc_reader_i32(&reader, &nonce)
                && nonce == 7 && mc_reader_finish(&reader);
            observation->cfg_pong = observation->valid;
        } else if (strcmp(name, "cookie_response") == 0) {
            bool matched = false;
            bool present = true;
            observation->valid = cookie_response_matches(payload,
                payload_size, "cfg|k", NULL, 0U, &matched, &present);
            /* "cfg|k" was never stored: the answer is absent. */
            observation->cfg_cookie = observation->valid && matched && !present;
        }
    } else if (state == MC_STATE_PLAY) {
        if (strcmp(name, "pong") == 0) {
            McReader reader;
            int32_t nonce = -1;
            mc_reader_init_mode(&reader, payload, payload_size,
                MC_DECODE_STRICT, NULL);
            observation->valid = mc_reader_i32(&reader, &nonce)
                && nonce == 42 && mc_reader_finish(&reader);
            observation->play_pong = observation->valid;
        } else if (strcmp(name, "cookie_response") == 0) {
            bool matched = false;
            bool present = false;
            observation->valid = cookie_response_matches(payload,
                payload_size, "mc|session",
                (const unsigned char *)"abc", 3U, &matched, &present);
            observation->play_cookie = observation->valid && matched && present;
        } else if (strcmp(name, "configuration_acknowledged") == 0) {
            observation->valid = payload_size == 0U;
            observation->play_ack = observation->valid;
        }
        /* Any other serverbound packet (player_loaded and the like) is not
         * part of the scenario and is left unverified. */
    }
}

static int run_session_one(McServer *server, uint16_t transfer_port)
{
    SessionOneObservation observation = {.protocol = 777, .valid = true};
    const McCallbacks callbacks = {.on_packet = observe_session_one};
    McClient *peer = NULL;
    McHandshake handshake = {0};
    char error[256] = {0};

    if (mc_server_accept(server, 5000U, &callbacks, &observation, &peer,
            &handshake, error, sizeof(error)) != 1
        || handshake.protocol != 777
        || handshake.next_state != MC_STATE_LOGIN) {
        fprintf(stderr, "session one accept failed: %s\n", error);
        if (peer != NULL) mc_client_destroy(peer);
        return EXIT_FAILURE;
    }
    if (poll_until(peer, &observation.login_start, error, sizeof(error)) != 0) {
        fprintf(stderr, "session one login failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }

    unsigned char storage[128];
    McPacket packet;
    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_string(&packet, "login|k")
        || mc_client_send_named(peer, "cookie_request", packet.data,
            packet.length, error, sizeof(error)) != 0
        || poll_until(peer, &observation.login_cookie_answered,
            error, sizeof(error)) != 0) {
        fprintf(stderr, "session one login cookie failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }

    /* ClientboundCustomQueryPacket: VarInt transaction id, Identifier and a
     * discarded payload; the client must answer with the id and null. */
    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_varint(&packet, 7)
        || !mc_packet_string(&packet, "mc|negotiate")
        || !mc_packet_u8(&packet, 0x01U)
        || !mc_packet_u8(&packet, 0x02U)
        || mc_client_send_named(peer, "login_plugin_request", packet.data,
            packet.length, error, sizeof(error)) != 0
        || poll_until(peer, &observation.custom_query_answered,
            error, sizeof(error)) != 0) {
        fprintf(stderr, "session one custom query failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }

    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_uuid(&packet, &PROFILE_ID)
        || !mc_packet_string(&packet, "SessionClient")
        || !mc_packet_varint(&packet, 0)
        || mc_client_send_named(peer, "success", packet.data, packet.length,
            error, sizeof(error)) != 0
        || poll_until(peer, &observation.login_acknowledged,
            error, sizeof(error)) != 0
        || mc_client_set_state(peer, MC_STATE_CONFIGURATION,
            error, sizeof(error)) != 0
        || mc_client_send_named(peer, "finish_configuration", NULL, 0U,
            error, sizeof(error)) != 0) {
        fprintf(stderr, "session one configuration start failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }
    if (poll_until(peer, &observation.cfg_settings, error, sizeof(error)) != 0
        || poll_until(peer, &observation.cfg_finish_seen,
            error, sizeof(error)) != 0
        || mc_client_set_state(peer, MC_STATE_PLAY,
            error, sizeof(error)) != 0) {
        fprintf(stderr, "session one configuration failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }

    /* PLAY: ping answered with pong, cookies answered from the jar,
     * start_configuration acknowledged, the swap closed, transfer taken. */
    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_i32(&packet, 42)
        || mc_client_send_named(peer, "ping", packet.data, packet.length,
            error, sizeof(error)) != 0
        || poll_until(peer, &observation.play_pong, error, sizeof(error)) != 0) {
        fprintf(stderr, "session one play ping failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }
    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_string(&packet, "mc|session")
        || !mc_packet_varint(&packet, 3)
        || !mc_packet_bytes(&packet, (const unsigned char *)"abc", 3U)
        || mc_client_send_named(peer, "store_cookie", packet.data,
            packet.length, error, sizeof(error)) != 0) {
        fprintf(stderr, "session one play cookie store failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }
    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_string(&packet, "mc|session")
        || mc_client_send_named(peer, "cookie_request", packet.data,
            packet.length, error, sizeof(error)) != 0
        || poll_until(peer, &observation.play_cookie, error, sizeof(error)) != 0
        || mc_client_send_named(peer, "start_configuration", NULL, 0U,
            error, sizeof(error)) != 0
        || poll_until(peer, &observation.play_ack, error, sizeof(error)) != 0
        || mc_client_set_state(peer, MC_STATE_CONFIGURATION,
            error, sizeof(error)) != 0
        || mc_client_send_named(peer, "keep_alive", KEEP_ALIVE,
            sizeof(KEEP_ALIVE), error, sizeof(error)) != 0
        || poll_until(peer, &observation.cfg_keepalive, error,
            sizeof(error)) != 0) {
        fprintf(stderr, "session one configuration swap failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }

    /* ClientboundSelectKnownPacks: the concrete list, echoed back verbatim
     * on 776+ (handle_reconfiguration -> known_packs_respond). */
    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_bytes(&packet, KNOWN_PACK_LIST, sizeof(KNOWN_PACK_LIST))
        || mc_client_send_named(peer, "select_known_packs", packet.data,
            packet.length, error, sizeof(error)) != 0
        || poll_until(peer, &observation.cfg_known_packs, error,
            sizeof(error)) != 0) {
        fprintf(stderr, "session one known packs failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }

    /* ClientboundRegistryDataPacket: two entries, one without contents and
     * one with an empty compound. The client validates the body and stays
     * silent (RegistryDataCollector); a rejection would close the
     * connection, so the poll below must not fail. */
    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_string(&packet, "minecraft:oracle_registry")
        || !mc_packet_varint(&packet, 2)
        || !mc_packet_string(&packet, "minecraft:entry_a")
        || !mc_packet_u8(&packet, 0U)
        || !mc_packet_string(&packet, "minecraft:entry_b")
        || !mc_packet_u8(&packet, 1U)
        || !mc_packet_bytes(&packet, EMPTY_COMPOUND,
            sizeof(EMPTY_COMPOUND))
        || mc_client_send_named(peer, "registry_data", packet.data,
            packet.length, error, sizeof(error)) != 0
        || mc_client_poll(peer, 100U, error, sizeof(error)) < 0) {
        fprintf(stderr, "session one registry data failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }

    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_i32(&packet, 7)
        || mc_client_send_named(peer, "ping", packet.data, packet.length,
            error, sizeof(error)) != 0
        || poll_until(peer, &observation.cfg_pong, error, sizeof(error)) != 0) {
        fprintf(stderr, "session one configuration ping failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }
    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_string(&packet, "cfg|k")
        || mc_client_send_named(peer, "cookie_request", packet.data,
            packet.length, error, sizeof(error)) != 0
        || poll_until(peer, &observation.cfg_cookie, error, sizeof(error)) != 0
        || mc_client_send_named(peer, "finish_configuration", NULL, 0U,
            error, sizeof(error)) != 0) {
        fprintf(stderr, "session one configuration exchange failed: %s\n",
            error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }
    {
        if (poll_until(peer, &observation.cfg_finish_two, error,
                sizeof(error)) != 0
            || mc_client_set_state(peer, MC_STATE_PLAY,
                error, sizeof(error)) != 0) {
            fprintf(stderr, "session one swap finish failed: %s\n", error);
            mc_client_destroy(peer);
            return EXIT_FAILURE;
        }
    }

    /* ClientboundTransferPacket: Identifier host + VarInt port. The client
     * stores the target and closes the connection; the peer sees EOF. */
    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_string(&packet, "127.0.0.1")
        || !mc_packet_varint(&packet, (int32_t)transfer_port)
        || mc_client_send_named(peer, "transfer", packet.data,
            packet.length, error, sizeof(error)) != 0) {
        fprintf(stderr, "session one transfer send failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }
    bool closed = false;
    for (int attempt = 0; attempt < 200 && !closed; ++attempt) {
        if (mc_client_poll(peer, 25U, error, sizeof(error)) < 0) closed = true;
    }

    const bool ok = observation.valid && closed
        && observation.login_cookie_answered
        && observation.custom_query_answered
        && observation.play_pong && observation.play_cookie
        && observation.play_ack && observation.cfg_keepalive
        && observation.cfg_known_packs
        && observation.cfg_pong && observation.cfg_cookie
        && observation.cfg_settings && observation.cfg_finish_count >= 2U;
    mc_client_destroy(peer);
    if (!ok) fprintf(stderr, "session one observations incomplete\n");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}

typedef struct SessionTwoObservation {
    int protocol;
    bool valid;
    bool login_acknowledged;
    bool cookie_present;
    bool cfg_settings;
    bool cfg_finish;
} SessionTwoObservation;

static void observe_session_two(void *userdata, McState state,
    int32_t packet_id, const unsigned char *payload, size_t payload_size)
{
    SessionTwoObservation *observation = userdata;
    const char *name = observation == NULL ? NULL : mc_packet_name(
        observation->protocol, state, MC_PACKET_SERVERBOUND, packet_id);
    if (observation == NULL || name == NULL || !observation->valid) return;

    if (state == MC_STATE_LOGIN) {
        if (strcmp(name, "login_acknowledged") == 0) {
            observation->valid = payload_size == 0U;
            observation->login_acknowledged = observation->valid;
        }
    } else if (state == MC_STATE_CONFIGURATION) {
        if (strcmp(name, "cookie_response") == 0) {
            bool matched = false;
            bool present = false;
            observation->valid = cookie_response_matches(payload,
                payload_size, "mc|session",
                (const unsigned char *)"abc", 3U, &matched, &present);
            /* The jar stored in PLAY survived the transfer reconnect. */
            observation->cookie_present = observation->valid && matched
                && present;
        } else if (strcmp(name, "settings") == 0) {
            observation->cfg_settings = payload_size > 0U;
            observation->valid = observation->cfg_settings;
        } else if (strcmp(name, "finish_configuration") == 0) {
            observation->valid = payload_size == 0U;
            observation->cfg_finish = observation->valid;
        }
    }
}

static int run_session_two(McServer *server)
{
    SessionTwoObservation observation = {.protocol = 777, .valid = true};
    const McCallbacks callbacks = {.on_packet = observe_session_two};
    McClient *peer = NULL;
    McHandshake handshake = {0};
    char error[256] = {0};

    if (mc_server_accept(server, 5000U, &callbacks, &observation, &peer,
            &handshake, error, sizeof(error)) != 1
        || handshake.protocol != 777
        || handshake.next_state != MC_STATE_LOGIN
        /* The reconnect after a transfer carries intention 3 (TRANSFER). */
        || handshake.intention != 3) {
        fprintf(stderr, "session two accept failed: %s\n", error);
        if (peer != NULL) mc_client_destroy(peer);
        return EXIT_FAILURE;
    }

    unsigned char storage[128];
    McPacket packet;
    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_uuid(&packet, &PROFILE_ID)
        || !mc_packet_string(&packet, "SessionClient")
        || !mc_packet_varint(&packet, 0)
        || mc_client_send_named(peer, "success", packet.data, packet.length,
            error, sizeof(error)) != 0
        || poll_until(peer, &observation.login_acknowledged,
            error, sizeof(error)) != 0
        || mc_client_set_state(peer, MC_STATE_CONFIGURATION,
            error, sizeof(error)) != 0) {
        fprintf(stderr, "session two success failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }
    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_string(&packet, "mc|session")
        || mc_client_send_named(peer, "cookie_request", packet.data,
            packet.length, error, sizeof(error)) != 0
        || poll_until(peer, &observation.cookie_present, error,
            sizeof(error)) != 0) {
        fprintf(stderr, "session two cookie failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }
    if (mc_client_send_named(peer, "finish_configuration", NULL, 0U,
            error, sizeof(error)) != 0
        || poll_until(peer, &observation.cfg_settings, error,
            sizeof(error)) != 0
        || poll_until(peer, &observation.cfg_finish, error,
            sizeof(error)) != 0
        || mc_client_set_state(peer, MC_STATE_PLAY, error,
            sizeof(error)) != 0) {
        fprintf(stderr, "session two configuration failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }

    /* Keep serving while the parent finishes its checks. */
    for (int attempt = 0; attempt < 40; ++attempt) {
        if (mc_client_poll(peer, 25U, error, sizeof(error)) < 0) break;
    }
    const bool ok = observation.valid && observation.login_acknowledged
        && observation.cookie_present && observation.cfg_settings
        && observation.cfg_finish;
    mc_client_destroy(peer);
    if (!ok) fprintf(stderr, "session two observations incomplete\n");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}

int main(void)
{
    char error[256] = {0};
    McServer *server_one = mc_server_create("127.0.0.1", 0U, 1, error,
        sizeof(error));
    assert(server_one != NULL);
    const uint16_t port_one = mc_server_port(server_one);
    assert(port_one != 0U);
    McServer *server_two = mc_server_create("127.0.0.1", 0U, 1, error,
        sizeof(error));
    assert(server_two != NULL);
    const uint16_t port_two = mc_server_port(server_two);
    assert(port_two != 0U);

    const pid_t child_one = fork();
    assert(child_one >= 0);
    if (child_one == 0) {
        const int result = run_session_one(server_one, port_two);
        mc_server_destroy(server_one);
        _exit(result);
    }
    const pid_t child_two = fork();
    assert(child_two >= 0);
    if (child_two == 0) {
        const int result = run_session_two(server_two);
        mc_server_destroy(server_two);
        _exit(result);
    }

    const McClientInformation information = {
        .locale = "it_it",
        .view_distance = 2,
        .chat_mode = 0,
        .chat_colors = true,
        .skin_parts = UINT8_C(0x7f),
        .main_hand = 1,
        .text_filtering = false,
        .server_listing = false,
        .particle_status = 0,
    };
    McClient *client = mc_client_create(777, NULL, NULL, error,
        sizeof(error));
    assert(client != NULL);
    assert(mc_client_connect_profile(client, "127.0.0.1", port_one,
        "SessionClient", &PROFILE_ID, &information, error,
        sizeof(error)) == 0);
    assert(mc_client_state(client) == MC_STATE_PLAY);

    /* The lobby drives ping, cookies, the configuration swap and finally
     * the transfer; poll the client until it has seen the transfer. */
    bool transferred = false;
    for (int attempt = 0; attempt < 800 && !transferred; ++attempt) {
        transferred = mc_client_transfer_pending(client);
        if (transferred) break;
        if (mc_client_poll(client, 25U, error, sizeof(error)) < 0) {
            fprintf(stderr, "session poll failed: %s\n", error);
            break;
        }
    }
    if (!transferred) {
        fprintf(stderr, "transfer never received: %s\n", error);
        mc_client_destroy(client);
        mc_server_destroy(server_one);
        mc_server_destroy(server_two);
        return EXIT_FAILURE;
    }

    char host[64] = {0};
    uint16_t target_port = 0U;
    assert(mc_client_transfer_target(client, host, sizeof(host),
        &target_port) == 0);
    assert(strcmp(host, "127.0.0.1") == 0);
    assert(target_port == port_two);
    /* A buffer that cannot hold the target fails without touching it. */
    char tiny[4] = {0};
    assert(mc_client_transfer_target(client, tiny, sizeof(tiny),
        &target_port) != 0);
    mc_client_transfer_clear(client);
    assert(!mc_client_transfer_pending(client));

    /* Reconnect to the transfer target on the same McClient: the handshake
     * carries intention 3 and the cookie jar stored in PLAY survives. */
    assert(mc_client_connect_profile(client, "127.0.0.1", port_two,
        "SessionClient", &PROFILE_ID, &information, error,
        sizeof(error)) == 0);
    assert(mc_client_state(client) == MC_STATE_PLAY);
    mc_client_destroy(client);
    mc_server_destroy(server_one);
    mc_server_destroy(server_two);

    int status = 0;
    assert(waitpid(child_one, &status, 0) == child_one);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == EXIT_SUCCESS);
    assert(waitpid(child_two, &status, 0) == child_two);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == EXIT_SUCCESS);

    puts("PASS session management: login cookies, custom query, ping, "
         "cookie jar, configuration swap with known packs and registry "
         "data, transfer and reconnect");
    return EXIT_SUCCESS;
}
