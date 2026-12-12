#define _POSIX_C_SOURCE 200809L

/* Internal test: it reads the McWorld fields the public API keeps opaque. */
#include "api.c"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* Automatic transfer test (MEDIUM McSession): when the lobby server sends a
 * transfer packet the session must survive it without any application code:
 * LOW stores the target and disconnects, the session reconnects to the target
 * on the same client (handshake intention 3, cookie jar intact) and the new
 * server's login packet rebuilds the ClientLevel, so the world is re-created
 * with the new dimension's bounds.
 *
 * The parent runs a real McSession; the forked children are the two lobby
 * mocks built on mc_server_accept, exactly as in session_test. Protocol 777
 * (26.3). Lobby A stores a cookie and transfers; lobby B requires intention 3,
 * syncs a dimension_type entry without data (the nether built-in bounds),
 * sends the login packet and asks for the stored cookie. */

#define BOAT_ENTITY_ID 1737547241   /* entity ids are any int, as a proxy's are */

static const McUuid PROFILE_ID = {{
    0x77U, 0x6fU, 0x72U, 0x6bU, 0xa1U, 0xcbU, 0xedU, 0x0fU,
    0x10U, 0x32U, 0x54U, 0x76U, 0x98U, 0xbaU, 0xdcU, 0xfeU,
}};

typedef struct LobbyObservation {
    int protocol;
    bool valid;
    bool login_start;
    bool login_finish;     /* the client's login_acknowledged seen in LOGIN */
    bool cfg_settings;
    bool cfg_finish;        /* the client's finish_configuration seen in CONFIGURATION */
    bool cookie_answered;   /* lobby B: the jar survived the transfer */
    int32_t intention;      /* the handshake intention lobby B accepted */
} LobbyObservation;

static void observe_lobby(void *userdata, McState state,
    int32_t packet_id, const unsigned char *payload, size_t payload_size)
{
    LobbyObservation *observation = userdata;
    const char *name = observation == NULL ? NULL : mc_packet_name(
        observation->protocol, state, MC_PACKET_SERVERBOUND, packet_id);
    if (observation == NULL || name == NULL || !observation->valid) return;

    if (state == MC_STATE_LOGIN) {
        if (strcmp(name, "login_start") == 0) {
            observation->login_start = true;
        } else if (strcmp(name, "login_acknowledged") == 0) {
            /* 26.3 ServerboundLoginAcknowledgedPacket: the empty packet the
             * client sends right after LoginSuccess, before switching to the
             * configuration protocol (ClientHandshakePacketListenerImpl). */
            observation->valid = payload_size == 0U;
            observation->login_finish = observation->valid;
        }
    } else if (state == MC_STATE_CONFIGURATION) {
        if (strcmp(name, "settings") == 0) {
            observation->cfg_settings = payload_size > 0U;
            observation->valid = observation->cfg_settings;
        } else if (strcmp(name, "finish_configuration") == 0) {
            observation->valid = payload_size == 0U;
            observation->cfg_finish = observation->valid;
        }
    } else if (state == MC_STATE_PLAY) {
        if (strcmp(name, "cookie_response") == 0) {
            /* Identifier + boolean + optional byteArray: the jar stored by
             * lobby A survived the transfer (writeNullable of the cookie). */
            McReader reader;
            McBytes key = {0};
            McBytes data = {0};
            bool present = false;
            int32_t size = -1;
            mc_reader_init_mode(&reader, payload, payload_size,
                MC_DECODE_STRICT, NULL);
            observation->valid = mc_reader_string_bounded(&reader, 64U, &key)
                && mc_reader_bool(&reader, &present) && present
                && mc_reader_varint(&reader, &size) && size == 3
                && mc_reader_bytes(&reader, 3U, &data)
                && mc_reader_finish(&reader)
                && key.size == 10U && memcmp(key.data, "mc:session", 10U) == 0
                && data.size == 3U && memcmp(data.data, "abc", 3U) == 0;
            observation->cookie_answered = observation->valid;
        }
        /* Any other serverbound packet is not part of the scenario. */
    }
}

static int poll_until(McClient *peer, const bool *complete, char *error,
    size_t error_size)
{
    for (unsigned int attempt = 0U; attempt < 4U && !*complete; ++attempt) {
        if (mc_client_poll(peer, 5000U, error, error_size) <= 0) return -1;
    }
    return *complete ? 0 : -1;
}

/* sends one named clientbound packet or fails */
static bool send_named(McClient *peer, const char *name,
    const unsigned char *data, size_t size, char *error, size_t error_size)
{
    return mc_client_send_named(peer, name, data, size, error,
        error_size) == 0;
}

/* Lobby A: the first server. Logs the session in, stores a cookie in PLAY and
 * sends the transfer packet to the target port; the client disconnects. */
static int run_lobby_one(McServer *server, uint16_t transfer_port)
{
    LobbyObservation observation = {.protocol = 777, .valid = true};
    const McCallbacks callbacks = {.on_packet = observe_lobby};
    McClient *peer = NULL;
    McHandshake handshake = {0};
    char error[256] = {0};
    unsigned char storage[256];
    McPacket packet;

    if (mc_server_accept(server, 5000U, &callbacks, &observation, &peer,
            &handshake, error, sizeof(error)) != 1
        || handshake.protocol != 777
        || handshake.next_state != MC_STATE_LOGIN) {
        fprintf(stderr, "lobby one accept failed: %s\n", error);
        if (peer != NULL) mc_client_destroy(peer);
        return EXIT_FAILURE;
    }
    if (poll_until(peer, &observation.login_start, error, sizeof(error)) != 0) {
        fprintf(stderr, "lobby one login failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }

    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_uuid(&packet, &PROFILE_ID)
        || !mc_packet_string(&packet, "TransferClient")
        || !mc_packet_varint(&packet, 0)
        || !send_named(peer, "success", packet.data, packet.length,
            error, sizeof(error))
        || poll_until(peer, &observation.login_finish, error,
            sizeof(error)) != 0
        || mc_client_set_state(peer, MC_STATE_CONFIGURATION, error,
            sizeof(error)) != 0
        || !send_named(peer, "finish_configuration", NULL, 0U, error,
            sizeof(error))
        || poll_until(peer, &observation.cfg_settings, error,
            sizeof(error)) != 0
        || poll_until(peer, &observation.cfg_finish, error, sizeof(error)) != 0
        || mc_client_set_state(peer, MC_STATE_PLAY, error, sizeof(error)) != 0) {
        fprintf(stderr, "lobby one configuration failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }

    /* ClientboundStoreCookiePacket, then ClientboundTransferPacket: the same
     * host under a different port, as a proxy lobby moves a player. */
    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_string(&packet, "mc:session")
        || !mc_packet_varint(&packet, 3)
        || !mc_packet_bytes(&packet, (const unsigned char *)"abc", 3U)
        || !send_named(peer, "store_cookie", packet.data, packet.length,
            error, sizeof(error))) {
        fprintf(stderr, "lobby one store_cookie failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }
    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_string(&packet, "127.0.0.1")
        || !mc_packet_varint(&packet, (int32_t)transfer_port)
        || !send_named(peer, "transfer", packet.data, packet.length,
            error, sizeof(error))) {
        fprintf(stderr, "lobby one transfer failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }
    /* the client closes the connection after the transfer: the peer sees EOF */
    for (int attempt = 0; attempt < 200; ++attempt) {
        if (mc_client_poll(peer, 25U, error, sizeof(error)) < 0) break;
    }
    const bool ok = observation.valid && observation.login_start
        && observation.login_finish && observation.cfg_settings
        && observation.cfg_finish;
    mc_client_destroy(peer);
    if (!ok) fprintf(stderr, "lobby one observations incomplete\n");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}

/* the ClientboundLoginPacket of a nether login: the session rebuilds the
 * ClientLevel with the built-in nether bounds (0..256) */
static bool send_login_packet(McClient *peer, char *error, size_t error_size)
{
    unsigned char storage[256];
    McPacket packet;
    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_i32(&packet, 1)                       /* entity id */
        || !mc_packet_u8(&packet, 0U)                    /* hardcore */
        || !mc_packet_varint(&packet, 0)                 /* no level keys */
        || !mc_packet_varint(&packet, 20)                /* max players */
        || !mc_packet_varint(&packet, 16)                /* chunk radius */
        || !mc_packet_varint(&packet, 10)                /* simulation distance */
        || !mc_packet_u8(&packet, 0U)                    /* reduced debug */
        || !mc_packet_u8(&packet, 0U)                    /* show death screen */
        || !mc_packet_u8(&packet, 0U)                    /* limited crafting */
        /* CommonPlayerSpawnInfo */
        || !mc_packet_varint(&packet, 0)                 /* dimension type id */
        || !mc_packet_string(&packet, "minecraft:the_nether")
        || !mc_packet_i64(&packet, 12345)                /* seed */
        || !mc_packet_varint(&packet, 0)                 /* game mode */
        || !mc_packet_varint(&packet, 0)                 /* previous game mode */
        || !mc_packet_u8(&packet, 0U)                    /* debug */
        || !mc_packet_u8(&packet, 0U)                    /* flat */
        || !mc_packet_u8(&packet, 0U)                    /* no death location */
        || !mc_packet_varint(&packet, 0)                 /* portal cooldown */
        || !mc_packet_varint(&packet, 63)                /* sea level */
        || !mc_packet_u8(&packet, 1U)                    /* online mode */
        || !mc_packet_u8(&packet, 1U)                    /* secure chat */
        || !send_named(peer, "login", packet.data, packet.length, error,
            error_size)) {
        return false;
    }
    return true;
}

/* Lobby B: the transfer target. Requires intention 3, syncs the nether
 * dimension type without data, sends the nether login packet (the world is
 * rebuilt with the 0..256 bounds) and asks for the stored cookie. */
static int run_lobby_two(McServer *server)
{
    LobbyObservation observation = {.protocol = 777, .valid = true};
    const McCallbacks callbacks = {.on_packet = observe_lobby};
    McClient *peer = NULL;
    McHandshake handshake = {0};
    char error[256] = {0};
    unsigned char storage[256];
    McPacket packet;

    if (mc_server_accept(server, 5000U, &callbacks, &observation, &peer,
            &handshake, error, sizeof(error)) != 1
        || handshake.protocol != 777
        || handshake.next_state != MC_STATE_LOGIN
        /* the reconnect after a transfer carries intention 3 (TRANSFER) */
        || handshake.intention != 3) {
        fprintf(stderr, "lobby two accept failed: %s\n", error);
        if (peer != NULL) mc_client_destroy(peer);
        return EXIT_FAILURE;
    }
    observation.intention = handshake.intention;
    if (poll_until(peer, &observation.login_start, error, sizeof(error)) != 0) {
        fprintf(stderr, "lobby two login failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }

    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_uuid(&packet, &PROFILE_ID)
        || !mc_packet_string(&packet, "TransferClient")
        || !mc_packet_varint(&packet, 0)
        || !send_named(peer, "success", packet.data, packet.length,
            error, sizeof(error))
        || poll_until(peer, &observation.login_finish, error,
            sizeof(error)) != 0
        || mc_client_set_state(peer, MC_STATE_CONFIGURATION, error,
            sizeof(error)) != 0) {
        fprintf(stderr, "lobby two success failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }

    /* ClientboundRegistryDataPacket of minecraft:dimension_type: one entry
     * without NBT, so the session falls back to the built-in nether bounds. */
    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_string(&packet, "minecraft:dimension_type")
        || !mc_packet_varint(&packet, 1)
        || !mc_packet_string(&packet, "minecraft:the_nether")
        || !mc_packet_u8(&packet, 0U)
        || !send_named(peer, "registry_data", packet.data, packet.length,
            error, sizeof(error))) {
        fprintf(stderr, "lobby two registry_data failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }
    if (!send_named(peer, "finish_configuration", NULL, 0U, error,
            sizeof(error))
        || poll_until(peer, &observation.cfg_settings, error,
            sizeof(error)) != 0
        || poll_until(peer, &observation.cfg_finish, error, sizeof(error)) != 0
        || mc_client_set_state(peer, MC_STATE_PLAY, error, sizeof(error)) != 0) {
        fprintf(stderr, "lobby two configuration failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }

    if (!send_login_packet(peer, error, sizeof(error))) {
        fprintf(stderr, "lobby two login packet failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }
    /* A boat and the player in it (ClientboundAddEntityPacket, then
     * ClientboundSetPassengersPacket): the level this login built must still
     * know its local player, or the passenger id means nothing. */
    int32_t boat_type = -1;
    for (int32_t type = 0; type < 161; type++) {
        if (strcmp(mc777_gen_inv_reg_entity_type[type], "minecraft:oak_boat") == 0) {
            boat_type = type;
        }
    }
    static const McUuid boat_uuid = {{ 0xb0U, 0xa7U, 1U, 2U, 3U, 4U, 5U, 6U,
        7U, 8U, 9U, 10U, 11U, 12U, 13U, 14U }};
    mc_packet_init(&packet, storage, sizeof(storage));
    if (boat_type < 0
        || !mc_packet_varint(&packet, BOAT_ENTITY_ID)
        || !mc_packet_uuid(&packet, &boat_uuid)
        || !mc_packet_varint(&packet, boat_type)
        || !mc_packet_double(&packet, 8.5)
        || !mc_packet_double(&packet, 100.0)
        || !mc_packet_double(&packet, 8.5)
        || !mc_packet_u8(&packet, 0U)                    /* LpVec3: no motion */
        || !mc_packet_u8(&packet, 0U)                    /* pitch */
        || !mc_packet_u8(&packet, 0U)                    /* yaw */
        || !mc_packet_u8(&packet, 0U)                    /* head yaw */
        || !mc_packet_varint(&packet, 0)                 /* data */
        || !send_named(peer, "spawn_entity", packet.data, packet.length,
            error, sizeof(error))) {
        fprintf(stderr, "lobby two spawn_entity failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }
    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_varint(&packet, BOAT_ENTITY_ID)
        || !mc_packet_varint(&packet, 1)
        || !mc_packet_varint(&packet, 1)                 /* the login's entity id */
        || !send_named(peer, "set_passengers", packet.data, packet.length,
            error, sizeof(error))) {
        fprintf(stderr, "lobby two set_passengers failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }
    mc_packet_init(&packet, storage, sizeof(storage));
    if (!mc_packet_string(&packet, "mc:session")
        || !send_named(peer, "cookie_request", packet.data, packet.length,
            error, sizeof(error))
        || poll_until(peer, &observation.cookie_answered, error,
            sizeof(error)) != 0) {
        fprintf(stderr, "lobby two cookie failed: %s\n", error);
        mc_client_destroy(peer);
        return EXIT_FAILURE;
    }

    /* keep serving while the parent finishes its checks */
    for (int attempt = 0; attempt < 40; ++attempt) {
        if (mc_client_poll(peer, 25U, error, sizeof(error)) < 0) break;
    }
    const bool ok = observation.valid && observation.intention == 3
        && observation.login_start && observation.login_finish
        && observation.cfg_settings && observation.cfg_finish
        && observation.cookie_answered;
    mc_client_destroy(peer);
    if (!ok) fprintf(stderr, "lobby two observations incomplete\n");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}

typedef enum {
    CHILD_RUNNING = 0,   /* not waited for yet, or still executing */
    CHILD_SUCCESS,       /* exited with EXIT_SUCCESS */
    CHILD_FAILURE        /* exited otherwise, or with a signal */
} ChildState;

/* one non blocking waitpid: the state of a child that may have exited */
static ChildState reap_child(pid_t pid)
{
    int status = 0;
    if (waitpid(pid, &status, WNOHANG) != pid) return CHILD_RUNNING;
    return WIFEXITED(status) && WEXITSTATUS(status) == EXIT_SUCCESS
        ? CHILD_SUCCESS : CHILD_FAILURE;
}

int main(void)
{
    char error[256] = {0};
    McServer *lobby_one = mc_server_create("127.0.0.1", 0U, 1, error,
        sizeof(error));
    assert(lobby_one != NULL);
    const uint16_t port_one = mc_server_port(lobby_one);
    assert(port_one != 0U);
    McServer *lobby_two = mc_server_create("127.0.0.1", 0U, 1, error,
        sizeof(error));
    assert(lobby_two != NULL);
    const uint16_t port_two = mc_server_port(lobby_two);
    assert(port_two != 0U);

    const pid_t child_one = fork();
    assert(child_one >= 0);
    if (child_one == 0) {
        const int result = run_lobby_one(lobby_one, port_two);
        mc_server_destroy(lobby_one);
        _exit(result);
    }
    const pid_t child_two = fork();
    assert(child_two >= 0);
    if (child_two == 0) {
        const int result = run_lobby_two(lobby_two);
        mc_server_destroy(lobby_two);
        _exit(result);
    }

    McSession *session = mc_session_create(error, sizeof(error));
    assert(session != NULL);
    assert(mc_session_connect(session, "127.0.0.1", port_one,
        "TransferClient", error, sizeof(error)) == 0);
    assert(mc_client_state(mc_session_client(session)) == MC_STATE_PLAY);

    /* The transfer arrives during a poll: the session reconnects by itself.
     * Keep polling until both lobbies are done. The lobbies close the
     * connection when their script ends, so a failed poll is only fatal once
     * the children had time to exit: after it, reap them for up to 2 s.
     * The post-transfer state is observed inside the loop, while the
     * connection to the target is still alive. */
    ChildState one = CHILD_RUNNING, two = CHILD_RUNNING;
    int last_result = 0;
    char last_poll_error[256] = {0};
    bool post_transfer_play = false;   /* PLAY on the target, no transfer left */
    bool world_rebuilt = false;        /* nether bounds from the new login */
    bool ticked_after_transfer = false;
    bool level_knows_player = false;   /* the rebuilt level kept minecraft.player */
    bool rides_boat = false;           /* set_passengers reached the local player */
    for (int attempt = 0; attempt < 400
            && !(one == CHILD_SUCCESS && two == CHILD_SUCCESS); ++attempt) {
        char poll_error[256] = {0};
        last_result = mc_session_poll(session, 25U, poll_error,
            sizeof(poll_error));
        snprintf(last_poll_error, sizeof(last_poll_error), "%s", poll_error);
        if (one == CHILD_RUNNING) one = reap_child(child_one);
        if (two == CHILD_RUNNING) two = reap_child(child_two);
        if (one == CHILD_FAILURE || two == CHILD_FAILURE) break;
        if (last_result >= 0
                && mc_client_state(mc_session_client(session)) == MC_STATE_PLAY
                && !mc_client_transfer_pending(mc_session_client(session))) {
            /* the world was rebuilt by the new login: the nether bounds
             * replaced the overworld ones (0..256 instead of -64..384) */
            const McWorld *world = mc_session_world(session);
            if (world != NULL && world->min_y == 0 && world->height == 256) {
                post_transfer_play = true;
                world_rebuilt = true;
                level_knows_player = world->local_player == mc_session_player(session);
                int32_t vehicle = 0;
                if (mc_local_player_vehicle(mc_session_player(session), &vehicle)
                        && vehicle == BOAT_ENTITY_ID) {
                    rides_boat = true;
                }
                if (!ticked_after_transfer) {
                    /* the session still ticks on the new server */
                    const McPlayerInput input = {0};
                    if (mc_session_tick(session, &input, error,
                            sizeof(error)) == 0) {
                        ticked_after_transfer = true;
                    }
                }
            }
        }
        if (last_result < 0
                && !(one == CHILD_SUCCESS && two == CHILD_SUCCESS)) {
            /* the connection closed: the lobbies may be microseconds from
             * exiting, give them up to 2 s before treating it as a failure */
            for (int grace = 0; grace < 400
                    && !(one == CHILD_SUCCESS && two == CHILD_SUCCESS);
                    ++grace) {
                usleep(5000U);
                if (one == CHILD_RUNNING) one = reap_child(child_one);
                if (two == CHILD_RUNNING) two = reap_child(child_two);
                if (one == CHILD_FAILURE || two == CHILD_FAILURE) break;
            }
            break;
        }
    }
    if (one != CHILD_SUCCESS || two != CHILD_SUCCESS) {
        if (one == CHILD_FAILURE || two == CHILD_FAILURE) {
            fprintf(stderr, "lobby child failed (one=%d two=%d)\n",
                (int)one, (int)two);
        } else {
            fprintf(stderr, "session poll failed: %s\n", last_poll_error);
        }
    }
    assert(one == CHILD_SUCCESS && two == CHILD_SUCCESS);

    /* the session reconnected to the target by itself and is in PLAY there,
     * with no transfer pending; the new login rebuilt the world with the
     * nether bounds and the session keeps ticking on the new server */
    assert(post_transfer_play);
    assert(world_rebuilt);
    assert(ticked_after_transfer);
    /* the level the new login built still belongs to the session's player,
     * so the boat the lobby put the player in carries it */
    assert(level_knows_player);
    assert(rides_boat);

    mc_session_destroy(session);
    mc_server_destroy(lobby_one);
    mc_server_destroy(lobby_two);

    puts("PASS session transfer: automatic reconnect with intention 3, "
         "cookie jar intact, world rebuilt by the new login, passenger of a boat");
    return EXIT_SUCCESS;
}
