/* mc_auth: online-mode accounts for mcprotocol.c.
 *
 * An optional module next to the two-file library. It signs a Microsoft
 * account in (OAuth 2.0 device code flow), trades that sign-in for a
 * Minecraft: Java Edition access token and profile, and answers the
 * Encryption Request of an online-mode server the way the vanilla client
 * does (session server join, RSA key exchange, AES-128/CFB8 stream).
 *
 * It depends on OpenSSL's libcrypto and on libcurl; the library itself
 * (api.c, api.h) stays free of both. Build it into an application with
 *
 *   cc ... app.c api.c auth/mc_auth.c -I. -lz -lm -lcurl -lcrypto
 *
 * The Microsoft sign-in needs the application's own client id: a Microsoft
 * Entra ID app registration for personal accounts with "public client
 * flows" allowed. Mojang reviews new registrations before
 * api.minecraftservices.com accepts them (https://aka.ms/mce-reviewappid).
 *
 * Nothing here prints or logs a token. Functions return 0 on success and -1
 * with a message in error (which may be NULL) unless stated otherwise. */
#ifndef MC_AUTH_H
#define MC_AUTH_H

#include "api.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MC_AUTH_TOKEN_MAX 8192U
#define MC_AUTH_HASH_SIZE 42U     /* '-', 40 hex digits, NUL */

/* A signed-in Minecraft: Java Edition account. */
typedef struct {
    char username[17];                       /* the profile name */
    McUuid profile_id;                       /* the profile UUID */
    char access_token[MC_AUTH_TOKEN_MAX];    /* Minecraft services bearer token */
    int64_t expires_at;                      /* of access_token, Unix seconds */
    char refresh_token[MC_AUTH_TOKEN_MAX];   /* Microsoft refresh token, "" without one */
} McAuthAccount;

/* What the user has to do to sign in: open verification_uri and type
 * user_code there. message is Microsoft's own sentence saying so. */
typedef struct {
    char device_code[MC_AUTH_TOKEN_MAX];
    char user_code[64];
    char verification_uri[256];
    char message[512];
    int interval;                            /* seconds between two polls */
    int expires_in;                          /* seconds the code stays valid */
} McAuthDeviceCode;

/* Starts the device code flow for client_id (tenant "consumers", scope
 * "XboxLive.signin offline_access"). */
int mc_auth_device_begin(const char *client_id, McAuthDeviceCode *code,
    char *error, size_t error_size);

/* Asks whether the user finished signing in. 1: signed in, account is
 * filled (the Xbox Live, XSTS, Minecraft login and profile requests have
 * run). 0: not yet, call again after code->interval seconds (the call adds
 * five seconds to it when Microsoft answers slow_down). -1: failed. */
int mc_auth_device_poll(const char *client_id, McAuthDeviceCode *code,
    McAuthAccount *account, char *error, size_t error_size);

/* A new access token from account->refresh_token, without the user. */
int mc_auth_refresh(const char *client_id, McAuthAccount *account,
    char *error, size_t error_size);

/* The Minecraft half alone: from a Microsoft access token of the scope
 * above to the account (access token, expiry, profile). The refresh token
 * is left as it is. */
int mc_auth_minecraft_login(const char *microsoft_access_token,
    McAuthAccount *account, char *error, size_t error_size);

/* The account as a JSON file readable by its owner only (mode 0600). */
int mc_auth_save(const McAuthAccount *account, const char *path, char *error,
    size_t error_size);
int mc_auth_load(McAuthAccount *account, const char *path, char *error,
    size_t error_size);

/* Minecraft's server hash: the SHA-1 of the server id, the shared secret
 * and the server's public key as a signed hexadecimal number
 * (BigInteger.toString(16): a minus sign for a negative digest, no leading
 * zeros). */
int mc_auth_server_hash(const char *server_id, const unsigned char *secret,
    size_t secret_size, const unsigned char *public_key,
    size_t public_key_size, char out[MC_AUTH_HASH_SIZE]);

/* Tells the session server that the account joins the server with this
 * hash. The default is Mojang's (sessionserver.mojang.com). */
typedef int (*McAuthJoin)(void *userdata, const McAuthAccount *account,
    const char *server_hash, char *error, size_t error_size);
int mc_auth_join(const McAuthAccount *account, const char *server_hash,
    char *error, size_t error_size);

/* Every request above goes through one transport: HTTPS with libcurl
 * unless replaced (a test's canned answers, a proxy). url is always
 * https://; bearer and post are NULL when the request has none; *response
 * is a malloc'd NUL-terminated body the caller frees, *status the HTTP
 * status. NULL restores the default. Not thread safe: set it once, before
 * the first request. */
typedef int (*McAuthTransport)(void *userdata, const char *url,
    const char *content_type, const char *bearer, const char *post,
    long *status, char **response, char *error, size_t error_size);
void mc_auth_set_transport(McAuthTransport function, void *userdata);

/* The online-mode login of one client: the answer to its server's
 * Encryption Request and the stream cipher that follows. Create it for an
 * account, attach it to the client before connecting (a session's client is
 * mc_session_client), and destroy it after the client. The account is
 * copied. One login serves one client, including its reconnects and
 * transfers. */
typedef struct McAuthLogin McAuthLogin;
McAuthLogin *mc_auth_login_create(const McAuthAccount *account, char *error,
    size_t error_size);
int mc_auth_login_attach(McAuthLogin *login, McClient *client, char *error,
    size_t error_size);
/* Replaces the session server call (a test, a private session server).
 * NULL restores mc_auth_join. */
void mc_auth_login_set_join(McAuthLogin *login, McAuthJoin join,
    void *userdata);
void mc_auth_login_destroy(McAuthLogin *login);

#ifdef __cplusplus
}
#endif

#endif
