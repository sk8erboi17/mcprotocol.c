/* Plays the server of tools/physics188_oracle/src/SessionOracle.java again (the
 * format is there) to an Mc188Session, over a socket on 127.0.0.1: every byte it
 * sends has to be the one the vanilla 1.8.8 client sent, and its state the same
 * after each batch. Reads a trace, gzipped or not, "-" for stdin. */
#define _POSIX_C_SOURCE 200809L

#include "api.h"

#include <arpa/inet.h>
#include <errno.h>
#include <inttypes.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <zlib.h>

#define BATCH (4 << 20)
#define LINE (BATCH * 2 + 64)
#define TIMEOUT_MS 20000

static char line[LINE];
static unsigned char batch[BATCH];
static long frames, states;

typedef struct {
    Mc188Session *session;
    int packs;
    bool marked; /* the batch is over */
    int ticks;
    unsigned char inputs[256U * 9U];
    long packets;
    bool loading; /* asked in the callback of the last S01 */
    char error[256];
} Client;

static uint64_t double_bits(double value)
{
    uint64_t bits;
    if (value != value) return UINT64_C(0x7ff8000000000000); /* Java's doubleToLongBits */
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static uint32_t float_bits(float value)
{
    uint32_t bits;
    if (value != value) return UINT32_C(0x7fc00000);
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static float read_float(const unsigned char *data)
{
    const uint32_t bits = (uint32_t)data[0] << 24 | (uint32_t)data[1] << 16
        | (uint32_t)data[2] << 8 | (uint32_t)data[3];
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static unsigned int digit(char c)
{
    return (unsigned int)(c <= '9' ? c - '0' : c - 'a' + 10);
}

static size_t decode_hex(const char *text, unsigned char *out, size_t capacity)
{
    size_t size = 0;
    for (; text[0] != '\0' && text[1] != '\0' && size < capacity; text += 2) {
        out[size++] = (unsigned char)(digit(text[0]) << 4 | digit(text[1]));
    }
    return size;
}

static bool next_line(gzFile in)
{
    if (gzgets(in, line, sizeof(line)) == NULL) return false;
    line[strcspn(line, "\n")] = '\0';
    return true;
}

static void on_packet(void *userdata, McState state, int32_t packet_id,
    const unsigned char *payload, size_t size)
{
    static const char name[] = "\6ORACLE";
    Client *client = userdata;
    client->packets++;
    if (state != MC_STATE_PLAY) return;
    if (packet_id == 0x01) client->loading = mc188_session_loading(client->session);
    if (packet_id == 0x48 && client->packs == 1) {
        /* a download that is over at once; there is none of a "level://" */
        if (size > 8U && memcmp(payload + 1, "level://", 8U) != 0) {
            (void)mc188_session_resource_pack_status(client->session, MC188_PACK_LOADED,
                client->error, sizeof(client->error));
        }
    }
    if (packet_id != 0x3F || size < sizeof(name)
        || memcmp(payload, name, sizeof(name) - 1U) != 0) {
        return;
    }
    client->marked = true;
    client->ticks = payload[sizeof(name) - 1U];
    if (size == sizeof(name) + (size_t)client->ticks * 9U) {
        memcpy(client->inputs, payload + sizeof(name), (size_t)client->ticks * 9U);
    } else {
        client->ticks = 0;
    }
}

static bool tick(Client *client)
{
    for (int i = 0; i < client->ticks; i++) {
        const unsigned char *data = client->inputs + (size_t)i * 9U;
        Mc188SessionInput input;
        Mc188State state;
        memset(&input, 0, sizeof(input));
        mc188_player_state(mc188_session_player(client->session), &state);
        input.keys.forward = (data[0] & 1) != 0;
        input.keys.backward = (data[0] & 2) != 0;
        input.keys.left = (data[0] & 4) != 0;
        input.keys.right = (data[0] & 8) != 0;
        input.keys.jump = (data[0] & 16) != 0;
        input.keys.sneak = (data[0] & 32) != 0;
        input.keys.sprint = (data[0] & 64) != 0;
        input.keys.yaw = (data[0] & 128) != 0 ? read_float(data + 1) : state.yaw;
        input.keys.pitch = (data[0] & 128) != 0 ? read_float(data + 5) : state.pitch;
        if (mc188_session_tick(client->session, &input, client->error,
                sizeof(client->error)) != 0) {
            return false;
        }
    }
    return mc_client_send(mc188_session_client(client->session), 0x17,
        (const unsigned char *)"\6ORACLE", 7U, client->error, sizeof(client->error)) == 0;
}

static bool read_exactly(int server, unsigned char *data, size_t size)
{
    for (size_t at = 0; at < size;) {
        struct pollfd ready = {server, POLLIN, 0};
        if (poll(&ready, 1U, TIMEOUT_MS) <= 0) return false;
        const ssize_t n = read(server, data + at, size - at);
        if (n > 0) at += (size_t)n;
        else if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) return false;
    }
    return true;
}

/* One frame of the client against the bytes in hex. The handshake has this run's
 * port. */
static bool check_frame(int server, const char *hex, int port)
{
    static unsigned char expected[1 << 16];
    static unsigned char got[1 << 16];
    const size_t size = decode_hex(hex, expected, sizeof(expected));
    size_t at = 0, length = 0;
    if (port != 0 && size > 3U) {
        expected[size - 3U] = (unsigned char)(port >> 8);
        expected[size - 2U] = (unsigned char)port;
    }
    frames++;
    do { /* the length prefix */
        if (at == 3U || !read_exactly(server, got + at, 1U)) goto differs;
        length |= (size_t)(got[at] & 127U) << (7U * at);
    } while ((got[at++] & 128U) != 0U);
    if (length > sizeof(got) - 3U || !read_exactly(server, got + at, length)) goto differs;
    at += length;
    if (at == size && memcmp(got, expected, size) == 0) return true;
differs:
    fprintf(stderr, "expected < %.300s\nactual   < ", hex);
    for (size_t i = 0; i < at && i < 140U; i++) fprintf(stderr, "%02x", got[i]);
    fprintf(stderr, "\n");
    return false;
}

/* The server's half of a batch, beside the client's calls: the first one waits
 * for the handshake and the login start. */
typedef struct {
    int listener, port;
    int socket;
    char hello[2][512];
    size_t size;
    bool ok;
} Server;

static void *server_main(void *argument)
{
    Server *server = argument;
    server->ok = true;
    if (server->listener >= 0) {
        struct pollfd ready = {server->listener, POLLIN, 0};
        if (poll(&ready, 1U, TIMEOUT_MS) > 0) server->socket = accept(server->listener, NULL, NULL);
        server->ok = server->socket >= 0
            && check_frame(server->socket, server->hello[0], server->port)
            && check_frame(server->socket, server->hello[1], 0);
    }
    for (size_t at = 0; server->ok && at < server->size;) {
        const ssize_t n = write(server->socket, batch + at, server->size - at);
        if (n > 0) at += (size_t)n;
        else if (errno != EINTR) server->ok = false;
    }
    if (!server->ok && server->socket >= 0) (void)shutdown(server->socket, SHUT_RDWR);
    return NULL;
}

/* Runs a batch: the client reads up to its marker, then ticks. */
static bool serve(Client *client, Server *server, bool login)
{
    pthread_t thread;
    bool ok = true;
    client->marked = false;
    if (pthread_create(&thread, NULL, server_main, server) != 0) return false;
    if (login) {
        ok = mc188_session_connect(client->session, "127.0.0.1", (uint16_t)server->port,
            "oracle", client->error, sizeof(client->error)) == 0;
        if (!ok) fprintf(stderr, "connect: %s\n", client->error);
    }
    for (int idle = 0; ok && !client->marked; idle++) {
        const int result = mc188_session_poll(client->session, 100U, client->error,
            sizeof(client->error));
        if (result > 0) idle = 0;
        ok = result >= 0 && idle < TIMEOUT_MS / 100;
    }
    (void)pthread_join(thread, NULL);
    return ok && server->ok && tick(client);
}

static bool check_state(const Client *client)
{
    char actual[2048];
    Mc188State s;
    Mc188SessionInfo i;
    mc188_player_state(mc188_session_player(client->session), &s);
    mc188_session_info(client->session, &i);
    const double wide[6] = {s.x, s.y, s.z, s.motion_x, s.motion_y, s.motion_z};
    size_t n = (size_t)snprintf(actual, sizeof(actual), "s");
    for (int k = 0; k < 6; k++) {
        n += (size_t)snprintf(actual + n, sizeof(actual) - n, " %" PRIx64, double_bits(wide[k]));
    }
    n += (size_t)snprintf(actual + n, sizeof(actual) - n, " %x %x %d %d %d %d %d %" PRId64
        " %" PRId64 " %x %x %x %x", float_bits(s.yaw), float_bits(s.pitch), i.entity_id,
        i.game_mode, i.dimension, i.difficulty, i.hardcore, i.world_age, i.time_of_day,
        float_bits(i.rain), float_bits(i.prev_rain), float_bits(i.thunder),
        float_bits(i.prev_thunder));
    (void)snprintf(actual + n, sizeof(actual) - n,
        " %d %d %d %x %x %x %d %x %d %d %x %d %d %" PRIu64 " %d", i.spawn_x, i.spawn_y,
        i.spawn_z, float_bits(i.health), float_bits(i.max_health), float_bits(i.absorption),
        i.food, float_bits(i.saturation), i.armor, i.air, float_bits(i.xp_progress), i.xp_level,
        i.xp_total, mc188_session_level_revision(client->session),
        mc188_session_loading(client->session));
    states++;
    if (strcmp(actual, line) == 0) return true;
    fprintf(stderr, "expected %s\nactual   %s\n", line, actual);
    return false;
}

static int failed_checks;

static void expect(bool ok, const char *what)
{
    if (ok) return;
    failed_checks++;
    fprintf(stderr, "FAIL %s\n", what);
}

static bool replay(gzFile in, int listener, int port, long *cases, long *failures)
{
    McCallbacks callbacks;
    Client client;
    Server server;
    uint64_t revision = 0;
    long seed = 0;
    int hello = 0;
    bool skip = false, ended = false;
    memset(&client, 0, sizeof(client));
    memset(&server, 0, sizeof(server));
    server.port = port;
    server.socket = -1;
    memset(&callbacks, 0, sizeof(callbacks));
    callbacks.on_packet = on_packet;
    if (!next_line(in) || strcmp(line, "mc188session 1") != 0) {
        fprintf(stderr, "not a session trace\n");
        return false;
    }
    while (!ended && next_line(in)) {
        bool ok = true;
        if (strncmp(line, "case ", 5) == 0) {
            char *end = NULL;
            seed = strtol(line + 5, &end, 10);
            client.packs = (int)strtol(end, &end, 10);
            if (server.socket >= 0) (void)close(server.socket);
            server.socket = -1;
            if (strtol(end, NULL, 10) != 0 || skip || client.session == NULL) {
                mc188_session_destroy(client.session);
                client.session = mc188_session_create(client.error, sizeof(client.error));
                if (client.session == NULL) return false;
                mc188_session_set_callbacks(client.session, &callbacks, &client);
            } else {
                mc_client_disconnect(mc188_session_client(client.session));
            }
            mc188_session_set_resource_packs(client.session,
                client.packs == 1 ? MC188_PACKS_ENABLED : MC188_PACKS_DISABLED);
            revision = mc188_session_level_revision(client.session);
            hello = 0;
            skip = false;
            (*cases)++;
        } else if (strncmp(line, "end ", 4) == 0) {
            ended = strtol(line + 4, NULL, 10) == *cases;
            break;
        } else if (skip) {
            continue;
        } else if (line[0] == '<' && hello < 2) {
            (void)snprintf(server.hello[hello++], sizeof(server.hello[0]), "%.500s", line + 2);
        } else if (line[0] == '<') {
            ok = check_frame(server.socket, line + 2, 0);
        } else if (line[0] == '>') {
            const bool login = server.socket < 0;
            server.listener = login ? listener : -1;
            server.size = decode_hex(line + 2, batch, sizeof(batch));
            ok = serve(&client, &server, login);
            expect(!ok || client.loading, "the terrain screen of a login");
            if (!ok) fprintf(stderr, "%s\n", client.error);
        } else if (line[0] == 's') {
            /* the trace counts the levels of this login */
            char *at = strrchr(line, ' ');
            char *count = at;
            while (count != NULL && count > line && count[-1] != ' ') count--;
            if (count != NULL) {
                char tail[64];
                (void)snprintf(tail, sizeof(tail), "%" PRIu64 "%s",
                    revision + strtoull(count, NULL, 10), at);
                (void)snprintf(count, 64U, "%s", tail);
            }
            ok = check_state(&client);
        }
        if (!ok) {
            fprintf(stderr, "FAIL - case %ld, %ld packets in\n", seed, client.packets);
            (*failures)++;
            skip = true;
        }
    }
    if (server.socket >= 0) (void)close(server.socket);
    if (client.session != NULL && !skip) {
        int result = 0;
        for (int i = 0; i < 1000 && result >= 0; i++) {
            result = mc188_session_poll(client.session, 10U, client.error, sizeof(client.error));
        }
        expect(result < 0, "the server's end of the connection");
    }
    mc188_session_destroy(client.session);
    return ended;
}

static void check_errors(void)
{
    char error[256] = "";
    Mc188SessionInput input;
    Mc188SessionInfo info;
    memset(&input, 0, sizeof(input));
    expect(mc188_session_poll(NULL, 0U, error, sizeof(error)) == -1 && error[0] != '\0', "poll NULL");
    expect(mc188_session_connect(NULL, "127.0.0.1", 1U, "a", error, sizeof(error)) == -1,
        "connect NULL");
    expect(mc188_session_tick(NULL, &input, error, sizeof(error)) == -1, "tick NULL");
    expect(mc188_session_client(NULL) == NULL && mc188_session_world(NULL) == NULL
        && mc188_session_player(NULL) == NULL && mc188_session_level_revision(NULL) == 0U
        && !mc188_session_loading(NULL), "getters of NULL");
    Mc188Session *session = mc188_session_create(error, sizeof(error));
    expect(session != NULL, "create");
    if (session == NULL) return;
    expect(mc188_session_tick(session, &input, error, sizeof(error)) == -1, "tick before PLAY");
    expect(mc188_session_resource_pack_status(session, MC188_PACK_LOADED, error,
        sizeof(error)) == -1, "a pack status without a pack");
    mc188_session_info(session, &info);
    expect(info.health == 20.0F && info.food == 20, "info before a login");
    mc188_session_destroy(session);
    mc188_session_destroy(NULL);
}

static int state_changes;

static void on_state(void *userdata, McState previous, McState current)
{
    (void)userdata;
    if (previous != current) state_changes++;
}

/* Appends a frame without compression, its body in hex. */
static void add_frame(Server *server, const char *hex)
{
    const size_t size = decode_hex(hex, batch + server->size + 1U, 127U);
    batch[server->size] = (unsigned char)size;
    server->size += size + 1U;
}

/* What the application calls between packets, and a packet that is no packet. */
static void check_calls(int listener, int port)
{
    static const char marker[] = "3f064f5241434c4500";
    McCallbacks callbacks;
    McClientInformation settings;
    Mc188SessionInfo info;
    Client client;
    Server server;
    memset(&callbacks, 0, sizeof(callbacks));
    memset(&client, 0, sizeof(client));
    memset(&server, 0, sizeof(server));
    memset(&settings, 0, sizeof(settings));
    callbacks.on_packet = on_packet;
    callbacks.on_state = on_state;
    client.session = mc188_session_create(client.error, sizeof(client.error));
    expect(client.session != NULL, "create for the calls");
    if (client.session == NULL) return;
    mc188_session_set_callbacks(client.session, &callbacks, &client);
    server.listener = listener;
    server.port = port;
    server.socket = -1;
    (void)snprintf(server.hello[0], sizeof(server.hello[0]), "0f002f093132372e302e302e31000002");
    (void)snprintf(server.hello[1], sizeof(server.hello[1]), "0800066f7261636c65");
    /* S02 (login), S01, S48 with the hash "h": nothing answers a PROMPT */
    add_frame(&server, "022430303030303030302d303030302d303030302d303030302d303030303030303030303030066f7261636c65");
    add_frame(&server, "0100000007000002140764656661756c7400");
    add_frame(&server, "4803612f620168");
    add_frame(&server, marker);
    expect(serve(&client, &server, true), "the login of the calls");
    expect(state_changes > 0, "the state callback");
    expect(check_frame(server.socket, "0b1505656e5f55530c00017f", 0)
        && check_frame(server.socket, "1217084d437c4272616e640776616e696c6c61", 0)
        && check_frame(server.socket, "0817064f5241434c45", 0), "C15 and MC|Brand after the S01");

    settings.locale = "it_IT";
    settings.view_distance = 8;
    settings.chat_mode = 1;
    settings.skin_parts = 3U;
    expect(mc188_session_set_client_information(client.session, &settings, client.error,
        sizeof(client.error)) == 0, "new settings");
    expect(check_frame(server.socket, "0b150569745f495408010003", 0), "the C15 of new settings");
    settings.locale = "a locale longer than the sixteen characters of the packet";
    expect(mc188_session_set_client_information(client.session, &settings, client.error,
        sizeof(client.error)) == -1, "settings that do not fit");
    expect(mc188_session_resource_pack_status(client.session, MC188_PACK_ACCEPTED, client.error,
        sizeof(client.error)) == 0, "an accepted pack");
    expect(check_frame(server.socket, "0419016803", 0), "the C19 of an accepted pack");

    /* an S08 cut short, then a good S06 */
    server.listener = -1;
    server.size = 0U;
    add_frame(&server, "084020");
    add_frame(&server, "0640a000000740400000");
    add_frame(&server, marker);
    expect(write(server.socket, batch, server.size) == (ssize_t)server.size, "the bad batch");
    int result = 0;
    for (int i = 0; i < 100 && result == 0; i++) {
        result = mc188_session_poll(client.session, 100U, client.error, sizeof(client.error));
    }
    expect(result < 0 && client.error[0] != '\0', "a malformed S08");
    client.marked = false;
    result = 0;
    for (int i = 0; i < 100 && result >= 0 && !client.marked; i++) {
        result = mc188_session_poll(client.session, 100U, client.error, sizeof(client.error));
    }
    mc188_session_info(client.session, &info);
    expect(client.marked && info.health == 5.0F && info.food == 7, "the packets after a malformed one");
    (void)close(server.socket);
    mc188_session_destroy(client.session);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "tests/fixtures/session188/random.trace.gz";
    const char *expect_cases = getenv("MC_TRACE_EXPECT");
    long cases = 0, failures = 0;
    struct sockaddr_in address;
    socklen_t length = sizeof(address);
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(UINT32_C(0x7F000001)); /* 127.0.0.1 */
    const int listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0 || bind(listener, (struct sockaddr *)&address, sizeof(address)) != 0
        || listen(listener, 1) != 0
        || getsockname(listener, (struct sockaddr *)&address, &length) != 0) {
        perror("medium_188_session_test");
        return 1;
    }
    gzFile in = strcmp(path, "-") == 0 ? gzdopen(0, "rb") : gzopen(path, "rb");
    if (in == NULL) {
        fprintf(stderr, "cannot open %s\n", path);
        return 1;
    }
    const bool complete = replay(in, listener, ntohs(address.sin_port), &cases, &failures);
    gzclose(in);
    check_errors();
    check_calls(listener, ntohs(address.sin_port));
    (void)close(listener);
    if (!complete) fprintf(stderr, "FAIL: the trace is cut short\n");
    const bool ok = complete && failures == 0 && failed_checks == 0 && cases > 0
        && (expect_cases == NULL || strtol(expect_cases, NULL, 10) == cases);
    printf("%s medium_188_session_test: %ld of %ld cases, %ld frames and %ld states compared\n",
        ok ? "PASS" : "FAIL", cases - failures, cases, frames, states);
    return ok ? 0 : 1;
}
