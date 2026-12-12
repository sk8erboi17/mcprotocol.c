/* mc_login: sign a Microsoft account in and join an online-mode server with
 * the headless MEDIUM session (auth/mc_auth.c on top of api.c).
 *
 *   mc_login signin    [--client-id ID] [--account FILE]
 *   mc_login refresh   [--client-id ID] [--account FILE]
 *   mc_login join      HOST[:PORT] [--account FILE] [--client-id ID] [--seconds N]
 *   mc_login handshake HOST[:PORT] [--name NAME]
 *
 * signin runs the device code flow: it prints the page and the code to type
 * there, waits, and writes the account file (mode 0600, by default
 * ~/.config/mcprotocol/account.json). The client id is the application's own
 * Microsoft Entra ID registration (--client-id or MC_AUTH_CLIENT_ID).
 * join logs the account into a 26.3 server (refreshing an expired token when
 * a client id is given) and reports where the player stands.
 * handshake needs no account: it answers the server's Encryption Request
 * without telling the session server, to check the key exchange and the
 * cipher. An online-mode server answers with an encrypted refusal
 * (multiplayer.disconnect.unverified_username), which is the expected end.
 *
 * No token is ever printed. */
#define _POSIX_C_SOURCE 200809L

#include "api.h"
#include "auth/mc_auth.h"

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static int64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static const char *option(int argc, char **argv, const char *name, const char *fallback)
{
    for (int i = 2; i + 1 < argc; i++) {
        if (strcmp(argv[i], name) == 0) return argv[i + 1];
    }
    return fallback;
}

/* ~/.config/mcprotocol/account.json, the directory created 0700 */
static bool default_account_path(char *path, size_t size)
{
    const char *config = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");
    char directory[512];
    if (config != NULL && config[0] != '\0') {
        (void)snprintf(directory, sizeof(directory), "%s/mcprotocol", config);
    } else if (home != NULL && home[0] != '\0') {
        (void)snprintf(directory, sizeof(directory), "%s/.config", home);
        (void)mkdir(directory, 0700);
        (void)snprintf(directory, sizeof(directory), "%s/.config/mcprotocol", home);
    } else {
        return false;
    }
    if (mkdir(directory, 0700) != 0 && errno != EEXIST) return false;
    return (size_t)snprintf(path, size, "%s/account.json", directory) < size;
}

static bool split_host(const char *text, char *host, size_t size, uint16_t *port)
{
    const char *colon = strrchr(text, ':');
    const size_t length = colon != NULL ? (size_t)(colon - text) : strlen(text);
    if (length == 0U || length >= size) return false;
    memcpy(host, text, length);
    host[length] = '\0';
    *port = 25565U;
    if (colon != NULL) {
        const long value = strtol(colon + 1, NULL, 10);
        if (value <= 0 || value > 65535) return false;
        *port = (uint16_t)value;
    }
    return true;
}

static int signin(const char *client_id, const char *path)
{
    char error[512] = "";
    McAuthDeviceCode code;
    static McAuthAccount account;
    if (mc_auth_device_begin(client_id, &code, error, sizeof(error)) != 0) {
        fprintf(stderr, "mc_login: %s\n", error);
        return 1;
    }
    printf("Open %s and enter the code %s\n", code.verification_uri, code.user_code);
    fflush(stdout);
    const int64_t deadline = now_ms() + (int64_t)code.expires_in * 1000;
    for (;;) {
        (void)sleep((unsigned int)code.interval);
        const int signed_in = mc_auth_device_poll(client_id, &code, &account, error,
            sizeof(error));
        if (signed_in == 1) break;
        if (signed_in < 0 || now_ms() > deadline) {
            fprintf(stderr, "mc_login: %s\n", signed_in < 0 ? error : "the code expired");
            return 1;
        }
    }
    if (mc_auth_save(&account, path, error, sizeof(error)) != 0) {
        fprintf(stderr, "mc_login: %s\n", error);
        return 1;
    }
    char id[MC_UUID_STRING_SIZE];
    mc_uuid_format(&account.profile_id, id);
    printf("Signed in as %s (%s); account written to %s\n", account.username, id, path);
    return 0;
}

static int refresh(const char *client_id, const char *path)
{
    char error[512] = "";
    static McAuthAccount account;
    if (mc_auth_load(&account, path, error, sizeof(error)) != 0
        || mc_auth_refresh(client_id, &account, error, sizeof(error)) != 0
        || mc_auth_save(&account, path, error, sizeof(error)) != 0) {
        fprintf(stderr, "mc_login: %s\n", error);
        return 1;
    }
    printf("Refreshed %s; the access token is valid for %lld more minutes\n", account.username,
        (long long)((account.expires_at - (int64_t)time(NULL)) / 60));
    return 0;
}

static int join(const char *target, const char *client_id, const char *path, int seconds)
{
    char error[512] = "", host[256];
    uint16_t port = 0U;
    static McAuthAccount account;
    if (!split_host(target, host, sizeof(host), &port)) {
        fprintf(stderr, "mc_login: bad server address\n");
        return 2;
    }
    if (mc_auth_load(&account, path, error, sizeof(error)) != 0) {
        fprintf(stderr, "mc_login: %s (run: mc_login signin)\n", error);
        return 1;
    }
    if (account.expires_at < (int64_t)time(NULL) + 60) {
        if (client_id == NULL || mc_auth_refresh(client_id, &account, error, sizeof(error)) != 0
            || mc_auth_save(&account, path, error, sizeof(error)) != 0) {
            fprintf(stderr, "mc_login: the access token expired and could not be refreshed%s%s\n",
                error[0] != '\0' ? ": " : " (no client id)", error);
            return 1;
        }
    }
    McSession *session = mc_session_create(error, sizeof(error));
    McAuthLogin *login = mc_auth_login_create(&account, error, sizeof(error));
    int result = 1;
    if (session == NULL || login == NULL
        || mc_auth_login_attach(login, mc_session_client(session), error, sizeof(error)) != 0
        || mc_session_connect(session, host, port, account.username, error, sizeof(error)) != 0) {
        fprintf(stderr, "mc_login: %s\n", error);
    } else {
        printf("Joined %s:%u as %s\n", host, (unsigned int)port, account.username);
        int64_t next = now_ms();
        const int64_t end = next + (int64_t)seconds * 1000;
        result = 0;
        while (next < end && result == 0) {
            const int64_t now = now_ms();
            if (now < next) {
                if (mc_session_poll(session, (uint32_t)(next - now), error, sizeof(error)) < 0) {
                    fprintf(stderr, "mc_login: disconnected: %s\n", error);
                    result = 1;
                }
                continue;
            }
            McPlayerInput input;
            memset(&input, 0, sizeof(input));
            if (mc_session_tick(session, &input, error, sizeof(error)) != 0) {
                fprintf(stderr, "mc_login: tick: %s\n", error);
                result = 1;
            }
            next += 50;
        }
        McPlayerState state;
        mc_local_player_state(mc_session_player(session), &state);
        printf("After %d s: position %.2f %.2f %.2f\n", seconds, state.x, state.y, state.z);
    }
    if (session != NULL) mc_session_destroy(session);
    mc_auth_login_destroy(login);
    return result;
}

static char refusal[512];

static void see_refusal(void *userdata, McState state, int32_t packet_id,
    const unsigned char *payload, size_t payload_size)
{
    (void)userdata;
    if (state != MC_STATE_LOGIN || packet_id != 0x00) return;
    McReader reader;
    McBytes reason = {0};
    mc_reader_init(&reader, payload, payload_size);
    if (mc_reader_string(&reader, &reason) && reason.size < sizeof(refusal)) {
        memcpy(refusal, reason.data, reason.size);
        refusal[reason.size] = '\0';
    }
}

static int joins_skipped;

static int skip_join(void *userdata, const McAuthAccount *account, const char *server_hash,
    char *error, size_t error_size)
{
    (void)userdata;
    (void)account;
    (void)error;
    (void)error_size;
    joins_skipped++;
    printf("Server hash %s (the session server is not told)\n", server_hash);
    return 0;
}

static int handshake(const char *target, const char *name)
{
    char error[512] = "", host[256];
    uint16_t port = 0U;
    static McAuthAccount account;
    if (!split_host(target, host, sizeof(host), &port)) {
        fprintf(stderr, "mc_login: bad server address\n");
        return 2;
    }
    (void)snprintf(account.username, sizeof(account.username), "%s", name);
    if (!mc_offline_uuid(account.username, &account.profile_id)) {
        fprintf(stderr, "mc_login: bad name\n");
        return 2;
    }
    const McCallbacks callbacks = {.on_packet = see_refusal};
    McClient *client = mc_client_create(777, &callbacks, NULL, error, sizeof(error));
    McAuthLogin *login = mc_auth_login_create(&account, error, sizeof(error));
    int result = 1;
    if (client == NULL || login == NULL) {
        fprintf(stderr, "mc_login: %s\n", error);
    } else {
        mc_auth_login_set_join(login, skip_join, NULL);
        if (mc_auth_login_attach(login, client, error, sizeof(error)) != 0) {
            fprintf(stderr, "mc_login: %s\n", error);
        } else if (mc_client_connect(client, host, port, account.username, error,
                sizeof(error)) == 0) {
            printf("Logged in without an Encryption Request or without authentication: "
                "the server is not in online mode\n");
            result = joins_skipped == 0 ? 0 : 1;
        } else if (refusal[0] != '\0') {
            /* readable only if both directions of the cipher are right */
            printf("The server's encrypted answer: %s\n", refusal);
            result = joins_skipped == 1 ? 0 : 1;
        } else {
            fprintf(stderr, "mc_login: %s\n", error);
        }
    }
    if (client != NULL) mc_client_destroy(client);
    mc_auth_login_destroy(login);
    return result;
}

int main(int argc, char **argv)
{
    char path_storage[600];
    if (argc < 2) {
        fprintf(stderr, "usage: mc_login signin|refresh [--client-id ID] [--account FILE]\n"
            "       mc_login join HOST[:PORT] [--account FILE] [--client-id ID] [--seconds N]\n"
            "       mc_login handshake HOST[:PORT] [--name NAME]\n");
        return 2;
    }
    const char *client_id = option(argc, argv, "--client-id", getenv("MC_AUTH_CLIENT_ID"));
    const char *path = option(argc, argv, "--account", NULL);
    if (path == NULL) {
        if (!default_account_path(path_storage, sizeof(path_storage))) {
            fprintf(stderr, "mc_login: no home directory; pass --account FILE\n");
            return 2;
        }
        path = path_storage;
    }
    if (strcmp(argv[1], "signin") == 0 || strcmp(argv[1], "refresh") == 0) {
        if (client_id == NULL || client_id[0] == '\0') {
            fprintf(stderr, "mc_login: a client id is required (--client-id or MC_AUTH_CLIENT_ID): "
                "your own Microsoft Entra ID app registration, see the README\n");
            return 2;
        }
        return strcmp(argv[1], "signin") == 0 ? signin(client_id, path) : refresh(client_id, path);
    }
    if (strcmp(argv[1], "join") == 0 && argc >= 3) {
        return join(argv[2], client_id, path, atoi(option(argc, argv, "--seconds", "5")));
    }
    if (strcmp(argv[1], "handshake") == 0 && argc >= 3) {
        return handshake(argv[2], option(argc, argv, "--name", "Handshake"));
    }
    fprintf(stderr, "mc_login: unknown command\n");
    return 2;
}
