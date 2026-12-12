/* Online-mode login: the library's Encryption Request hook (api.c) and the
 * optional account module (auth/mc_auth.c).
 *
 * - Minecraft's server hash against the three published digests.
 * - The key exchange against a server written here on OpenSSL alone (its own
 *   RSA key, PKCS#1 decryption and AES-128/CFB8), over the library's raw
 *   server, in the four wire layouts: 1.7 (short arrays), 1.8 (VarInt
 *   arrays), 1.19.2 (the "has verify token" flag) and 26.3 (the
 *   shouldAuthenticate flag). The server checks the verify token, the
 *   secret and the hash the client reported to the session server, and both
 *   directions of the cipher.
 * - The sign-in chain against canned HTTPS answers: the request bodies and
 *   headers, the pending and slow_down polls, the refresh, the failures.
 * - The account file and its mode.
 *
 * No request leaves the machine. */
#define _POSIX_C_SOURCE 200809L

#include "api.h"
#include "auth/mc_auth.h"

#include <openssl/evp.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static int checks, failures;

static void check(bool condition, const char *what)
{
    checks++;
    if (!condition) {
        failures++;
        fprintf(stderr, "FAIL %s\n", what);
    }
}

static const McUuid PROFILE = {{
    0x06U, 0x9aU, 0x79U, 0xf4U, 0x44U, 0xe9U, 0x47U, 0x26U,
    0xa5U, 0xbeU, 0xfcU, 0xa9U, 0x0eU, 0x38U, 0xaaU, 0xf5U,
}};

/* ---- the server hash ---- */

static void test_server_hash(void)
{
    static const struct {
        const char *name;
        const char *hash;
    } vectors[] = {
        {"Notch", "4ed1f46bbe04bc756bcb17c0c7ce3e4632f06a48"},
        {"jeb_", "-7c9d5b0044c130109a5d7b5fb5c317c02b4e28c1"},
        {"simon", "88e16a1019277b15d58faf0541e11910eb756f6"},
    };
    for (size_t i = 0U; i < sizeof(vectors) / sizeof(vectors[0]); i++) {
        char hash[MC_AUTH_HASH_SIZE];
        check(mc_auth_server_hash(vectors[i].name, NULL, 0U, NULL, 0U, hash) == 0
            && strcmp(hash, vectors[i].hash) == 0, vectors[i].name);
        /* the same bytes split over the three inputs */
        const size_t size = strlen(vectors[i].name);
        char id[2] = {vectors[i].name[0], '\0'};
        check(mc_auth_server_hash(id, (const unsigned char *)vectors[i].name + 1, 1U,
                (const unsigned char *)vectors[i].name + 2, size - 2U, hash) == 0
            && strcmp(hash, vectors[i].hash) == 0, "the hash covers id, secret and key in order");
    }
}

/* ---- the key exchange ---- */

typedef struct {
    int protocol;
    bool login_start;
    bool profile_ok;                 /* Login Start carries the account's UUID (1.20.2+) */
    bool key;
    unsigned char key_payload[1200];
    size_t key_size;
    bool plugin_response;
    int32_t plugin_transaction;
} ServerSeen;

static void server_packet(void *userdata, McState state, int32_t packet_id,
    const unsigned char *payload, size_t payload_size)
{
    ServerSeen *seen = userdata;
    if (state != MC_STATE_LOGIN) return;
    if (packet_id == 0x00) {
        McReader reader;
        McBytes name = {0};
        McUuid id = {{0U}};
        mc_reader_init(&reader, payload, payload_size);
        seen->profile_ok = seen->protocol < 764
            || (mc_reader_string_bounded(&reader, 16U, &name) && mc_reader_uuid(&reader, &id)
                && memcmp(id.bytes, PROFILE.bytes, sizeof(PROFILE.bytes)) == 0);
        seen->login_start = true;
    } else if (packet_id == 0x01 && payload_size <= sizeof(seen->key_payload)) {
        memcpy(seen->key_payload, payload, payload_size);
        seen->key_size = payload_size;
        seen->key = true;
    } else if (packet_id == 0x02 && seen->protocol >= 393) {
        McReader reader;
        mc_reader_init(&reader, payload, payload_size);
        seen->plugin_response = mc_reader_varint(&reader, &seen->plugin_transaction);
    }
}

typedef struct {
    EVP_CIPHER_CTX *encrypt, *decrypt;
} ServerCipher;

static int server_encrypt(void *userdata, unsigned char *data, size_t size)
{
    ServerCipher *cipher = userdata;
    int produced = 0;
    return EVP_EncryptUpdate(cipher->encrypt, data, &produced, data, (int)size) == 1
        && (size_t)produced == size ? 0 : -1;
}

static int server_decrypt(void *userdata, unsigned char *data, size_t size)
{
    ServerCipher *cipher = userdata;
    int produced = 0;
    return EVP_DecryptUpdate(cipher->decrypt, data, &produced, data, (int)size) == 1
        && (size_t)produced == size ? 0 : -1;
}

static bool read_array(McReader *reader, int protocol, McBytes *value)
{
    if (protocol >= 47) return mc_reader_buffer_varint(reader, value);
    int16_t size = 0;
    return mc_reader_i16(reader, &size) && size >= 0
        && mc_reader_bytes(reader, (size_t)size, value);
}

static bool rsa_decrypt(EVP_PKEY *key, McBytes in, unsigned char *out, size_t *out_size)
{
    EVP_PKEY_CTX *context = EVP_PKEY_CTX_new(key, NULL);
    const bool ok = context != NULL && EVP_PKEY_decrypt_init(context) == 1
        && EVP_PKEY_CTX_set_rsa_padding(context, RSA_PKCS1_PADDING) == 1
        && EVP_PKEY_decrypt(context, out, out_size, in.data, in.size) == 1;
    EVP_PKEY_CTX_free(context);
    return ok;
}

static const unsigned char VERIFY_TOKEN[4] = {0x13U, 0x57U, 0x9bU, 0xdfU};
#define SERVER_ID "s3rv3r"

/* The server half, in the child: 0 when everything the client sent was
 * right. The LOGIN disconnect it ends with carries the hash it computed. */
static int serve(McServer *server, int protocol, bool should_authenticate, bool account)
{
    char error[256];
    ServerSeen seen;
    memset(&seen, 0, sizeof(seen));
    seen.protocol = protocol;
    const McCallbacks callbacks = {.on_packet = server_packet};
    McClient *peer = NULL;
    McHandshake handshake;
    if (mc_server_accept(server, 5000U, &callbacks, &seen, &peer, &handshake, error,
            sizeof(error)) != 1 || handshake.protocol != protocol
        || handshake.next_state != MC_STATE_LOGIN) {
        return 10;
    }
    EVP_PKEY *key = EVP_RSA_gen(1024);
    unsigned char *der = NULL;
    const int der_size = key == NULL ? -1 : i2d_PUBKEY(key, &der);
    int result = 0;
    for (int i = 0; i < 100 && !seen.login_start; i++) {
        if (mc_client_poll(peer, 50U, error, sizeof(error)) < 0) break;
    }
    if (!seen.login_start || der_size <= 0) result = 11;
    if (result == 0 && account && !seen.profile_ok) result = 21;
    unsigned char storage[1024];
    McPacket request;
    mc_packet_init(&request, storage, sizeof(storage));
    mc_packet_string(&request, SERVER_ID);
    if (protocol >= 47) {
        mc_packet_varint(&request, der_size);
        mc_packet_bytes(&request, der, (size_t)der_size);
        mc_packet_varint(&request, (int32_t)sizeof(VERIFY_TOKEN));
    } else {
        mc_packet_i16(&request, (int16_t)der_size);
        mc_packet_bytes(&request, der, (size_t)der_size);
        mc_packet_i16(&request, (int16_t)sizeof(VERIFY_TOKEN));
    }
    mc_packet_bytes(&request, VERIFY_TOKEN, sizeof(VERIFY_TOKEN));
    if (protocol >= 766) mc_packet_u8(&request, should_authenticate ? 1U : 0U);
    if (result == 0 && mc_client_send(peer, 0x01, request.data, request.length, error,
            sizeof(error)) != 0) {
        result = 12;
    }
    for (int i = 0; result == 0 && i < 100 && !seen.key; i++) {
        if (mc_client_poll(peer, 50U, error, sizeof(error)) < 0) break;
    }
    if (result == 0 && !seen.key) result = 13;
    unsigned char secret[256], token[256];
    size_t secret_size = sizeof(secret), token_size = sizeof(token);
    if (result == 0) {
        McReader reader;
        McBytes encrypted_secret = {0}, encrypted_token = {0};
        bool has_token = true;
        mc_reader_init(&reader, seen.key_payload, seen.key_size);
        if (!read_array(&reader, protocol, &encrypted_secret)
            || ((protocol == 759 || protocol == 760) && (!mc_reader_bool(&reader, &has_token)
                || !has_token))
            || !read_array(&reader, protocol, &encrypted_token)
            || !mc_reader_finish(&reader)) {
            result = 14;
        } else if (!rsa_decrypt(key, encrypted_secret, secret, &secret_size)
            || !rsa_decrypt(key, encrypted_token, token, &token_size)) {
            result = 15;
        } else if (secret_size != 16U || token_size != sizeof(VERIFY_TOKEN)
            || memcmp(token, VERIFY_TOKEN, sizeof(VERIFY_TOKEN)) != 0) {
            result = 16;
        }
    }
    ServerCipher cipher = {EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_new()};
    char hash[MC_AUTH_HASH_SIZE] = "";
    if (result == 0) {
        const McStreamTransforms transforms = {server_encrypt, server_decrypt, &cipher};
        if (EVP_EncryptInit_ex(cipher.encrypt, EVP_aes_128_cfb8(), NULL, secret, secret) != 1
            || EVP_DecryptInit_ex(cipher.decrypt, EVP_aes_128_cfb8(), NULL, secret, secret) != 1
            || mc_client_set_stream_transforms(peer, &transforms, error, sizeof(error)) != 0
            || mc_auth_server_hash(SERVER_ID, secret, secret_size, der, (size_t)der_size,
                hash) != 0) {
            result = 17;
        }
    }
    /* the client's half of the cipher: its answer to a custom query (1.13+) */
    if (result == 0 && protocol >= 393) {
        unsigned char query[32];
        McPacket packet;
        mc_packet_init(&packet, query, sizeof(query));
        mc_packet_varint(&packet, 77);
        mc_packet_string(&packet, "test:ping");
        if (mc_client_send(peer, 0x04, packet.data, packet.length, error, sizeof(error)) != 0) {
            result = 18;
        }
        for (int i = 0; result == 0 && i < 100 && !seen.plugin_response; i++) {
            if (mc_client_poll(peer, 50U, error, sizeof(error)) < 0) break;
        }
        if (result == 0 && (!seen.plugin_response || seen.plugin_transaction != 77)) result = 19;
    }
    /* the server's half: a disconnect whose reason is the hash */
    if (result == 0) {
        char reason[96];
        unsigned char body[128];
        McPacket packet;
        (void)snprintf(reason, sizeof(reason), "{\"text\":\"%s\"}", hash);
        mc_packet_init(&packet, body, sizeof(body));
        mc_packet_string(&packet, reason);
        if (mc_client_send(peer, 0x00, packet.data, packet.length, error, sizeof(error)) != 0) {
            result = 20;
        }
    }
    EVP_CIPHER_CTX_free(cipher.encrypt);
    EVP_CIPHER_CTX_free(cipher.decrypt);
    OPENSSL_free(der);
    EVP_PKEY_free(key);
    mc_client_destroy(peer);
    return result;
}

typedef struct {
    char disconnect[128];
    int joins;
    char joined_hash[MC_AUTH_HASH_SIZE];
    bool right_account;
    bool refuse;
} ClientSeen;

static void client_packet(void *userdata, McState state, int32_t packet_id,
    const unsigned char *payload, size_t payload_size)
{
    ClientSeen *seen = userdata;
    if (state != MC_STATE_LOGIN || packet_id != 0x00) return;
    McReader reader;
    McBytes reason = {0};
    mc_reader_init(&reader, payload, payload_size);
    if (mc_reader_string(&reader, &reason) && reason.size < sizeof(seen->disconnect)) {
        memcpy(seen->disconnect, reason.data, reason.size);
        seen->disconnect[reason.size] = '\0';
    }
}

static int record_join(void *userdata, const McAuthAccount *account, const char *server_hash,
    char *error, size_t error_size)
{
    ClientSeen *seen = userdata;
    seen->joins++;
    (void)snprintf(seen->joined_hash, sizeof(seen->joined_hash), "%s", server_hash);
    seen->right_account = strcmp(account->access_token, "minecraft-token") == 0
        && memcmp(account->profile_id.bytes, PROFILE.bytes, sizeof(PROFILE.bytes)) == 0;
    if (seen->refuse) {
        (void)snprintf(error, error_size, "session server said no");
        return -1;
    }
    return 0;
}

static void exchange(int protocol, bool should_authenticate, bool refuse_join)
{
    char what[160], error[256] = "";
    McServer *server = mc_server_create("127.0.0.1", 0U, 4, error, sizeof(error));
    (void)snprintf(what, sizeof(what), "protocol %d: the test server listens", protocol);
    check(server != NULL, what);
    if (server == NULL) return;
    const uint16_t port = mc_server_port(server);
    const pid_t child = fork();
    if (child == 0) {
        const int result = serve(server, protocol, should_authenticate, true);
        mc_server_destroy(server);
        _exit(result);
    }
    McAuthAccount account;
    memset(&account, 0, sizeof(account));
    (void)snprintf(account.username, sizeof(account.username), "OnlineClient");
    (void)snprintf(account.access_token, sizeof(account.access_token), "minecraft-token");
    account.profile_id = PROFILE;
    ClientSeen seen;
    memset(&seen, 0, sizeof(seen));
    seen.refuse = refuse_join;
    const McCallbacks callbacks = {.on_packet = client_packet};
    McClient *client = mc_client_create(protocol, &callbacks, &seen, error, sizeof(error));
    McAuthLogin *login = mc_auth_login_create(&account, error, sizeof(error));
    mc_auth_login_set_join(login, record_join, &seen);
    (void)snprintf(what, sizeof(what), "protocol %d: the login attaches", protocol);
    check(client != NULL && login != NULL
        && mc_auth_login_attach(login, client, error, sizeof(error)) == 0, what);
    const int connected = mc_client_connect(client, "127.0.0.1", port, account.username, error,
        sizeof(error));
    int status = 0;
    (void)waitpid(child, &status, 0);
    const int served = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    if (refuse_join) {
        /* the join failed: no Encryption Response, the reason reaches the caller */
        (void)snprintf(what, sizeof(what), "protocol %d: a refused join fails the login", protocol);
        check(connected != 0 && strstr(error, "session server said no") != NULL
            && seen.joins == 1 && served == 13, what);
    } else {
        char expected[160];
        (void)snprintf(what, sizeof(what), "protocol %d: the server read the secret, the token "
            "and the client's cipher (server step %d)", protocol, served);
        check(served == 0, what);
        /* the disconnect came through the server's cipher and carries its hash */
        (void)snprintf(expected, sizeof(expected), "{\"text\":\"%s\"}", seen.joined_hash);
        (void)snprintf(what, sizeof(what), "protocol %d: the join happened %s with the server's hash",
            protocol, should_authenticate ? "once" : "never");
        if (should_authenticate) {
            check(connected != 0 && seen.joins == 1 && seen.right_account
                && seen.joined_hash[0] != '\0' && strcmp(seen.disconnect, expected) == 0, what);
        } else {
            check(connected != 0 && seen.joins == 0
                && strncmp(seen.disconnect, "{\"text\":\"", 9U) == 0
                && strlen(seen.disconnect) > 30U, what);
        }
    }
    mc_client_destroy(client);
    mc_auth_login_destroy(login);
    mc_server_destroy(server);
}

static void test_without_handler(void)
{
    /* an Encryption Request without a handler still fails the login */
    char error[256] = "";
    McServer *server = mc_server_create("127.0.0.1", 0U, 4, error, sizeof(error));
    check(server != NULL, "no handler: the test server listens");
    if (server == NULL) return;
    const uint16_t port = mc_server_port(server);
    const pid_t child = fork();
    if (child == 0) {
        const int result = serve(server, 777, true, false);
        mc_server_destroy(server);
        _exit(result);
    }
    McClient *client = mc_client_create(777, NULL, NULL, error, sizeof(error));
    const int connected = mc_client_connect(client, "127.0.0.1", port, "OfflineClient", error,
        sizeof(error));
    int status = 0;
    (void)waitpid(child, &status, 0);
    check(connected != 0 && strstr(error, "Online-mode") != NULL,
        "no handler: an Encryption Request fails the login");
    check(mc_client_set_encryption_handler(client, NULL, NULL, NULL, error, sizeof(error)) == 0,
        "the handler can be cleared on a disconnected client");
    mc_client_destroy(client);
    mc_server_destroy(server);
}

/* ---- the sign-in chain against canned answers ---- */

typedef struct {
    int step;
    int polls;
    int xsts_status;
    int login_status;
    int profile_status;
    int join_status;
    bool bodies_ok;
    char log[512];
} Canned;

static bool has(const char *text, const char *part)
{
    return text != NULL && strstr(text, part) != NULL;
}

static int canned(void *userdata, const char *url, const char *content_type, const char *bearer,
    const char *post, long *status, char **response, char *error, size_t error_size)
{
    Canned *c = userdata;
    const char *answer = "{}";
    (void)error;
    (void)error_size;
    *status = 200;
    (void)snprintf(c->log + strlen(c->log), sizeof(c->log) - strlen(c->log), "%s;",
        strrchr(url, '/') + 1);
    if (has(url, "/devicecode")) {
        c->bodies_ok = c->bodies_ok && has(url, "login.microsoftonline.com/consumers/")
            && has(content_type, "x-www-form-urlencoded")
            && strcmp(post, "client_id=my-client%2Fid&scope=XboxLive.signin%20offline_access") == 0;
        answer = "{\"device_code\":\"dev+code/1\",\"user_code\":\"ABCD1234\","
            "\"verification_uri\":\"https://www.microsoft.com/link\",\"expires_in\":900,"
            "\"interval\":3,\"message\":\"open the page\"}";
    } else if (has(url, "/oauth2/v2.0/token")) {
        c->polls++;
        if (has(post, "grant_type=refresh_token")) {
            c->bodies_ok = c->bodies_ok && has(post, "client_id=my-client%2Fid")
                && has(post, "&refresh_token=refresh%2B1")
                && has(post, "&scope=XboxLive.signin%20offline_access");
            answer = "{\"access_token\":\"ms \\\"token\\\"\",\"refresh_token\":\"refresh+2\"}";
        } else {
            c->bodies_ok = c->bodies_ok
                && has(post, "grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Adevice_code")
                && has(post, "&device_code=dev%2Bcode%2F1");
            if (c->polls == 1) {
                *status = 400;
                answer = "{\"error\":\"authorization_pending\",\"error_description\":\"wait\"}";
            } else if (c->polls == 2) {
                *status = 400;
                answer = "{\"error\":\"slow_down\"}";
            } else if (c->polls == 9) {
                *status = 400;
                answer = "{\"error\":\"expired_token\",\"error_description\":\"The code expired.\\r\\nTrace ID: 1\"}";
            } else {
                answer = "{\"token_type\":\"Bearer\",\"access_token\":\"ms \\\"token\\\"\","
                    "\"refresh_token\":\"refresh+1\",\"expires_in\":3600}";
            }
        }
    } else if (has(url, "user.auth.xboxlive.com/user/authenticate")) {
        c->bodies_ok = c->bodies_ok && has(content_type, "application/json")
            && has(post, "\"AuthMethod\":\"RPS\"") && has(post, "\"SiteName\":\"user.auth.xboxlive.com\"")
            && has(post, "\"RpsTicket\":\"d=ms \\\"token\\\"\"")
            && has(post, "\"RelyingParty\":\"http://auth.xboxlive.com\"")
            && has(post, "\"TokenType\":\"JWT\"");
        answer = "{\"IssueInstant\":\"x\",\"Token\":\"xbl-token\",\"DisplayClaims\":{\"xui\":[{\"uhs\":\"1234\"}]}}";
    } else if (has(url, "xsts.auth.xboxlive.com/xsts/authorize")) {
        c->bodies_ok = c->bodies_ok && has(post, "\"SandboxId\":\"RETAIL\"")
            && has(post, "\"UserTokens\":[\"xbl-token\"]")
            && has(post, "\"RelyingParty\":\"rp://api.minecraftservices.com/\"");
        *status = c->xsts_status;
        answer = c->xsts_status == 200
            ? "{ \"Token\" : \"xsts-token\", \"DisplayClaims\" : { \"xui\" : [ { \"uhs\" : \"5678\" } ] } }"
            : "{\"Identity\":\"0\",\"XErr\":2148916238,\"Message\":\"\",\"Redirect\":\"https://start.ui.xboxlive.com/AddChildToFamily\"}";
    } else if (has(url, "api.minecraftservices.com/authentication/login_with_xbox")) {
        c->bodies_ok = c->bodies_ok
            && strcmp(post, "{\"identityToken\":\"XBL3.0 x=5678;xsts-token\"}") == 0;
        *status = c->login_status;
        answer = c->login_status == 200
            ? "{\"username\":\"some-id\",\"roles\":[],\"access_token\":\"minecraft-token\","
              "\"token_type\":\"Bearer\",\"expires_in\":86400}"
            : "{\"path\":\"/authentication/login_with_xbox\",\"errorMessage\":\"Invalid app registration\"}";
    } else if (has(url, "api.minecraftservices.com/minecraft/profile")) {
        c->bodies_ok = c->bodies_ok && post == NULL && bearer != NULL
            && strcmp(bearer, "minecraft-token") == 0;
        *status = c->profile_status;
        answer = c->profile_status == 200
            ? "{\"id\":\"069a79f444e94726a5befca90e38aaf5\",\"name\":\"Notch\",\"skins\":[{\"id\":\"x\","
              "\"state\":\"ACTIVE\",\"url\":\"http://textures.minecraft.net/texture/a\"}],\"capes\":[]}"
            : "{\"path\":\"/minecraft/profile\",\"error\":\"NOT_FOUND\",\"errorMessage\":\"none\"}";
    } else if (has(url, "sessionserver.mojang.com/session/minecraft/join")) {
        c->bodies_ok = c->bodies_ok && strcmp(post, "{\"accessToken\":\"minecraft-token\","
            "\"selectedProfile\":\"069a79f444e94726a5befca90e38aaf5\",\"serverId\":\"-abc123\"}") == 0;
        *status = c->join_status;
        answer = c->join_status == 204 ? ""
            : "{\"error\":\"ForbiddenOperationException\",\"errorMessage\":\"Invalid token\"}";
    } else {
        c->bodies_ok = false;
    }
    *response = malloc(strlen(answer) + 1U);
    if (*response == NULL) return -1;
    memcpy(*response, answer, strlen(answer) + 1U);
    return 0;
}

static void test_sign_in(void)
{
    Canned c = {.xsts_status = 200, .login_status = 200, .profile_status = 200,
        .join_status = 204, .bodies_ok = true};
    char error[256] = "";
    mc_auth_set_transport(canned, &c);
    McAuthDeviceCode code;
    check(mc_auth_device_begin("my-client/id", &code, error, sizeof(error)) == 0
        && strcmp(code.user_code, "ABCD1234") == 0
        && strcmp(code.verification_uri, "https://www.microsoft.com/link") == 0
        && strcmp(code.device_code, "dev+code/1") == 0 && code.interval == 3
        && code.expires_in == 900 && strcmp(code.message, "open the page") == 0,
        "the device code request");
    McAuthAccount account;
    memset(&account, 0, sizeof(account));
    check(mc_auth_device_poll("my-client/id", &code, &account, error, sizeof(error)) == 0
        && code.interval == 3, "authorization_pending: poll again");
    check(mc_auth_device_poll("my-client/id", &code, &account, error, sizeof(error)) == 0
        && code.interval == 8, "slow_down: poll again, five seconds later");
    check(mc_auth_device_poll("my-client/id", &code, &account, error, sizeof(error)) == 1,
        "the sign-in completes");
    check(strcmp(account.username, "Notch") == 0
        && memcmp(account.profile_id.bytes, PROFILE.bytes, sizeof(PROFILE.bytes)) == 0
        && strcmp(account.access_token, "minecraft-token") == 0
        && strcmp(account.refresh_token, "refresh+1") == 0 && account.expires_at > 86000,
        "the account: profile, access token, expiry and refresh token");
    check(strcmp(c.log, "devicecode;token;token;token;authenticate;authorize;login_with_xbox;profile;") == 0,
        "the requests, in order");
    check(mc_auth_refresh("my-client/id", &account, error, sizeof(error)) == 0
        && strcmp(account.refresh_token, "refresh+2") == 0, "a refresh keeps the rotated refresh token");
    check(mc_auth_join(&account, "-abc123", error, sizeof(error)) == 0, "the join request");
    check(c.bodies_ok, "every request had the documented URL, headers and body");

    /* the account file */
    char path[] = "/tmp/mc-auth-test-XXXXXX";
    const int fd = mkstemp(path);
    if (fd >= 0) (void)close(fd);
    McAuthAccount loaded;
    struct stat info;
    check(fd >= 0 && mc_auth_save(&account, path, error, sizeof(error)) == 0
        && stat(path, &info) == 0 && (info.st_mode & 0777) == 0600, "the account file is 0600");
    check(mc_auth_load(&loaded, path, error, sizeof(error)) == 0
        && memcmp(&loaded, &account, sizeof(account)) == 0, "the account file reads back");
    (void)unlink(path);
    check(mc_auth_load(&loaded, path, error, sizeof(error)) != 0, "a missing account file fails");

    /* failures, each with the service's reason */
    c.join_status = 403;
    check(mc_auth_join(&account, "-abc123", error, sizeof(error)) != 0
        && has(error, "HTTP 403") && has(error, "Invalid token"), "a refused join");
    c.polls = 8;
    check(mc_auth_device_poll("my-client/id", &code, &account, error, sizeof(error)) == -1
        && has(error, "The code expired.") && !has(error, "Trace"), "an expired device code");
    c.polls = 2;
    c.xsts_status = 401;
    check(mc_auth_device_poll("my-client/id", &code, &account, error, sizeof(error)) == -1
        && has(error, "2148916238") && has(error, "family"), "XSTS: a child account");
    c.xsts_status = 200;
    c.login_status = 403;
    check(mc_auth_device_poll("my-client/id", &code, &account, error, sizeof(error)) == -1
        && has(error, "aka.ms/mce-reviewappid"), "Minecraft API: an unapproved client id");
    c.login_status = 200;
    c.profile_status = 404;
    check(mc_auth_device_poll("my-client/id", &code, &account, error, sizeof(error)) == -1
        && has(error, "Java Edition profile"), "an account without the game");
    account.refresh_token[0] = '\0';
    check(mc_auth_refresh("my-client/id", &account, error, sizeof(error)) != 0,
        "no refresh token: sign in again");
    check(mc_auth_device_begin("", &code, error, sizeof(error)) != 0, "a client id is required");
    mc_auth_set_transport(NULL, NULL);
}

int main(void)
{
    test_server_hash();
    exchange(5, true, false);       /* 1.7.10: short arrays */
    exchange(47, true, false);      /* 1.8: VarInt arrays */
    exchange(760, true, false);     /* 1.19.2: the "has verify token" flag */
    exchange(777, true, false);     /* 26.3: shouldAuthenticate */
    exchange(777, false, false);    /* 26.3: a server that does not authenticate */
    exchange(777, true, true);      /* the session server refuses */
    test_without_handler();
    test_sign_in();
    if (failures != 0) {
        fprintf(stderr, "auth: %d of %d checks failed\n", failures, checks);
        return 1;
    }
    printf("PASS auth (%d checks)\n", checks);
    return 0;
}
