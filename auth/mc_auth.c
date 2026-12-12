/* mc_auth: online-mode accounts for mcprotocol.c. See mc_auth.h.
 *
 * The request chain is the one the vanilla launcher and client run:
 *   Microsoft OAuth 2.0 (device code, tenant "consumers")
 *   -> Xbox Live user token -> XSTS token for rp://api.minecraftservices.com/
 *   -> api.minecraftservices.com login_with_xbox -> minecraft/profile,
 * and, per connection, sessionserver.mojang.com join followed by the key
 * exchange of ClientHandshakePacketListenerImpl.handleHello (26.3):
 * Crypt.generateSecretKey (AES, 128 bits), Crypt.digestData (SHA-1 of the
 * ISO-8859-1 server id, the secret and the encoded public key),
 * Crypt.encryptUsingKey (RSA, PKCS#1 v1.5) and AES/CFB8/NoPadding with the
 * secret as key and IV in both directions. */
#define _POSIX_C_SOURCE 200809L

#include "mc_auth.h"

#include <curl/curl.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define MS_DEVICE_URL "https://login.microsoftonline.com/consumers/oauth2/v2.0/devicecode"
#define MS_TOKEN_URL "https://login.microsoftonline.com/consumers/oauth2/v2.0/token"
#define MS_SCOPE "XboxLive.signin%20offline_access"
#define XBL_URL "https://user.auth.xboxlive.com/user/authenticate"
#define XSTS_URL "https://xsts.auth.xboxlive.com/xsts/authorize"
#define MC_LOGIN_URL "https://api.minecraftservices.com/authentication/login_with_xbox"
#define MC_PROFILE_URL "https://api.minecraftservices.com/minecraft/profile"
#define MC_JOIN_URL "https://sessionserver.mojang.com/session/minecraft/join"
#define FORM "application/x-www-form-urlencoded"
#define JSON "application/json"
#define RESPONSE_MAX ((size_t)1U << 20)

#if defined(__GNUC__) || defined(__clang__)
static void fail(char *error, size_t size, const char *format, ...)
    __attribute__((format(printf, 3, 4)));
#endif
static void fail(char *error, size_t size, const char *format, ...)
{
    if (error == NULL || size == 0U) return;
    va_list arguments;
    va_start(arguments, format);
    (void)vsnprintf(error, size, format, arguments);
    va_end(arguments);
}

/* ---- a reader for the small JSON objects these services answer with ---- */

static const char *json_ws(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    return p;
}

/* past the string that starts at the quote p; NULL when it does not end */
static const char *json_string_end(const char *p)
{
    if (*p != '"') return NULL;
    for (p++; *p != '\0'; p++) {
        if (*p == '\\') {
            if (p[1] == '\0') return NULL;
            p++;
        } else if (*p == '"') {
            return p + 1;
        }
    }
    return NULL;
}

/* past the value at p; NULL when it is malformed */
static const char *json_skip(const char *p, int depth)
{
    p = json_ws(p);
    if (depth > 32) return NULL;
    if (*p == '"') return json_string_end(p);
    if (*p == '{' || *p == '[') {
        const bool object = *p == '{';
        const char close = object ? '}' : ']';
        p = json_ws(p + 1);
        if (*p == close) return p + 1;
        for (;;) {
            if (object) {
                p = json_string_end(json_ws(p));
                if (p == NULL) return NULL;
                p = json_ws(p);
                if (*p != ':') return NULL;
                p++;
            }
            p = json_skip(p, depth + 1);
            if (p == NULL) return NULL;
            p = json_ws(p);
            if (*p == close) return p + 1;
            if (*p != ',') return NULL;
            p++;
        }
    }
    const char *start = p;
    while (*p != '\0' && strchr("+-.0123456789eEtrufalsn", *p) != NULL) p++;
    return p == start ? NULL : p;
}

/* the value of key in the object at p; NULL when absent or p is no object */
static const char *json_member(const char *p, const char *key)
{
    if (p == NULL) return NULL;
    p = json_ws(p);
    if (*p != '{') return NULL;
    p = json_ws(p + 1);
    const size_t key_size = strlen(key);
    while (*p == '"') {
        const char *end = json_string_end(p);
        if (end == NULL) return NULL;
        const bool match = (size_t)(end - p) == key_size + 2U
            && memcmp(p + 1, key, key_size) == 0;
        p = json_ws(end);
        if (*p != ':') return NULL;
        p = json_ws(p + 1);
        if (match) return p;
        p = json_skip(p, 0);
        if (p == NULL) return NULL;
        p = json_ws(p);
        if (*p != ',') return NULL;
        p = json_ws(p + 1);
    }
    return NULL;
}

/* the first element of the array at p; NULL when empty or p is no array */
static const char *json_first(const char *p)
{
    if (p == NULL) return NULL;
    p = json_ws(p);
    if (*p != '[') return NULL;
    p = json_ws(p + 1);
    return *p == ']' ? NULL : p;
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* the string at p, unescaped, into out; false when it is no string or does not fit */
static bool json_text(const char *p, char *out, size_t size)
{
    if (p == NULL || size == 0U) return false;
    p = json_ws(p);
    if (*p != '"') return false;
    size_t n = 0U;
    for (p++; *p != '"'; p++) {
        unsigned int c = (unsigned char)*p;
        if (c == 0U) return false;
        if (c == '\\') {
            p++;
            switch (*p) {
            case 'n': c = '\n'; break;
            case 't': c = '\t'; break;
            case 'r': c = '\r'; break;
            case 'b': c = '\b'; break;
            case 'f': c = '\f'; break;
            case 'u': {
                c = 0U;
                for (int i = 1; i <= 4; i++) {
                    const int digit = hex_digit(p[i]);
                    if (digit < 0) return false;
                    c = (c << 4) | (unsigned int)digit;
                }
                p += 4;
                break;
            }
            case '\0': return false;
            default: c = (unsigned char)*p; break;
            }
        }
        if (c < 0x80U) {
            if (n + 1U >= size) return false;
            out[n++] = (char)c;
        } else if (c < 0x800U) {
            if (n + 2U >= size) return false;
            out[n++] = (char)(0xc0U | (c >> 6));
            out[n++] = (char)(0x80U | (c & 0x3fU));
        } else {
            if (n + 3U >= size) return false;
            out[n++] = (char)(0xe0U | (c >> 12));
            out[n++] = (char)(0x80U | ((c >> 6) & 0x3fU));
            out[n++] = (char)(0x80U | (c & 0x3fU));
        }
    }
    out[n] = '\0';
    return true;
}

static bool json_integer(const char *p, int64_t *value)
{
    if (p == NULL) return false;
    p = json_ws(p);
    char *end = NULL;
    errno = 0;
    const long long parsed = strtoll(p, &end, 10);
    if (end == p || errno != 0) return false;
    *value = (int64_t)parsed;
    return true;
}

/* text with the characters JSON escapes, appended to out; false when it does not fit */
static bool json_append(char *out, size_t size, size_t *length, const char *text)
{
    for (; *text != '\0'; text++) {
        const unsigned char c = (unsigned char)*text;
        if (c == '"' || c == '\\') {
            if (*length + 2U >= size) return false;
            out[(*length)++] = '\\';
            out[(*length)++] = (char)c;
        } else if (c < 0x20U) {
            if (*length + 6U >= size) return false;
            *length += (size_t)snprintf(out + *length, size - *length, "\\u%04x", c);
        } else {
            if (*length + 1U >= size) return false;
            out[(*length)++] = (char)c;
        }
    }
    out[*length] = '\0';
    return true;
}

/* text as an x-www-form-urlencoded value, appended to out */
static bool form_append(char *out, size_t size, size_t *length, const char *text)
{
    for (; *text != '\0'; text++) {
        const unsigned char c = (unsigned char)*text;
        const bool plain = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z')
            || (c >= 'A' && c <= 'Z') || c == '-' || c == '_' || c == '.' || c == '~';
        if (*length + (plain ? 1U : 3U) >= size) return false;
        if (plain) {
            out[(*length)++] = (char)c;
        } else {
            *length += (size_t)snprintf(out + *length, size - *length, "%%%02X", c);
        }
    }
    out[*length] = '\0';
    return true;
}

static bool literal_append(char *out, size_t size, size_t *length, const char *text)
{
    const size_t add = strlen(text);
    if (*length + add >= size) return false;
    memcpy(out + *length, text, add + 1U);
    *length += add;
    return true;
}

/* ---- HTTPS ---- */

typedef struct {
    char *data;
    size_t size;
} Body;

static size_t body_write(char *contents, size_t size, size_t count, void *userdata)
{
    Body *body = userdata;
    const size_t add = size * count;
    if (body->size + add > RESPONSE_MAX) return 0U;
    char *grown = realloc(body->data, body->size + add + 1U);
    if (grown == NULL) return 0U;
    memcpy(grown + body->size, contents, add);
    body->data = grown;
    body->size += add;
    grown[body->size] = '\0';
    return add;
}

static int https_request(void *userdata, const char *url, const char *content_type,
    const char *bearer, const char *post, long *status, char **response,
    char *error, size_t error_size)
{
    (void)userdata;
    *response = NULL;
    *status = 0;
    if (strncmp(url, "https://", 8U) != 0) {
        fail(error, error_size, "refusing a request that is not HTTPS");
        return -1;
    }
    CURL *curl = curl_easy_init();
    char *header = malloc(MC_AUTH_TOKEN_MAX + 64U);
    if (curl == NULL || header == NULL) {
        if (curl != NULL) curl_easy_cleanup(curl);
        free(header);
        fail(error, error_size, "out of memory");
        return -1;
    }
    struct curl_slist *headers = curl_slist_append(NULL, "Accept: application/json");
    if (content_type != NULL) {
        (void)snprintf(header, MC_AUTH_TOKEN_MAX + 64U, "Content-Type: %s", content_type);
        headers = curl_slist_append(headers, header);
    }
    if (bearer != NULL) {
        (void)snprintf(header, MC_AUTH_TOKEN_MAX + 64U, "Authorization: Bearer %s", bearer);
        headers = curl_slist_append(headers, header);
    }
    OPENSSL_cleanse(header, MC_AUTH_TOKEN_MAX + 64U);
    free(header);
    Body body = {NULL, 0U};
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, body_write);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void *)&body);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "mc_auth/1.0");
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    if (post != NULL) {
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, post);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)strlen(post));
    }
    const CURLcode code = curl_easy_perform(curl);
    if (code == CURLE_OK) curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, status);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    if (code != CURLE_OK) {
        free(body.data);
        fail(error, error_size, "%s", curl_easy_strerror(code));
        return -1;
    }
    if (body.data == NULL) body.data = calloc(1U, 1U);
    if (body.data == NULL) {
        fail(error, error_size, "out of memory");
        return -1;
    }
    *response = body.data;
    return 0;
}

static McAuthTransport transport = https_request;
static void *transport_userdata;

void mc_auth_set_transport(McAuthTransport function, void *userdata)
{
    transport = function != NULL ? function : https_request;
    transport_userdata = function != NULL ? userdata : NULL;
}

static int request(const char *url, const char *content_type, const char *bearer,
    const char *post, long *status, char **response, char *error, size_t error_size)
{
    return transport(transport_userdata, url, content_type, bearer, post, status,
        response, error, error_size);
}

/* the service's own words for a failure, into error */
static void service_error(const char *what, long status, const char *response,
    char *error, size_t error_size)
{
    char text[256];
    if (json_text(json_member(response, "error_description"), text, sizeof(text))
        || json_text(json_member(response, "errorMessage"), text, sizeof(text))
        || json_text(json_member(response, "Message"), text, sizeof(text))
        || json_text(json_member(response, "error"), text, sizeof(text))) {
        /* Microsoft appends trace ids on further lines */
        char *line = strpbrk(text, "\r\n");
        if (line != NULL) *line = '\0';
        fail(error, error_size, "%s: HTTP %ld: %s", what, status, text);
    } else {
        fail(error, error_size, "%s: HTTP %ld", what, status);
    }
}

/* ---- Microsoft, Xbox Live, Minecraft services ---- */

static bool hex_uuid(const char *text, McUuid *uuid)
{
    size_t n = 0U;
    for (; *text != '\0'; text++) {
        if (*text == '-') continue;
        const int high = hex_digit(text[0]);
        const int low = high < 0 ? -1 : hex_digit(text[1]);
        if (low < 0 || n >= sizeof(uuid->bytes)) return false;
        uuid->bytes[n++] = (unsigned char)((high << 4) | low);
        text++;
    }
    return n == sizeof(uuid->bytes);
}

static void uuid_hex(const McUuid *uuid, char out[33])
{
    for (size_t i = 0U; i < sizeof(uuid->bytes); i++) {
        (void)snprintf(out + i * 2U, 3U, "%02x", uuid->bytes[i]);
    }
}

int mc_auth_minecraft_login(const char *microsoft_access_token, McAuthAccount *account,
    char *error, size_t error_size)
{
    if (microsoft_access_token == NULL || microsoft_access_token[0] == '\0'
        || account == NULL) {
        fail(error, error_size, "invalid arguments");
        return -1;
    }
    const size_t size = 3U * MC_AUTH_TOKEN_MAX;
    char *body = malloc(size);
    char *xbl = malloc(MC_AUTH_TOKEN_MAX);
    char *xsts = malloc(MC_AUTH_TOKEN_MAX);
    char *response = NULL;
    char user_hash[128];
    long status = 0;
    int result = -1;
    if (body == NULL || xbl == NULL || xsts == NULL) {
        fail(error, error_size, "out of memory");
        goto done;
    }
    /* Xbox Live: the user token of the Microsoft sign-in */
    size_t length = 0U;
    if (!literal_append(body, size, &length,
            "{\"Properties\":{\"AuthMethod\":\"RPS\",\"SiteName\":\"user.auth.xboxlive.com\","
            "\"RpsTicket\":\"d=")
        || !json_append(body, size, &length, microsoft_access_token)
        || !literal_append(body, size, &length,
            "\"},\"RelyingParty\":\"http://auth.xboxlive.com\",\"TokenType\":\"JWT\"}")) {
        fail(error, error_size, "the Microsoft access token is too long");
        goto done;
    }
    if (request(XBL_URL, JSON, NULL, body, &status, &response, error, error_size) != 0) {
        goto done;
    }
    if (status != 200 || !json_text(json_member(response, "Token"), xbl, MC_AUTH_TOKEN_MAX)) {
        service_error("Xbox Live sign-in", status, response, error, error_size);
        goto done;
    }
    free(response);
    response = NULL;
    /* XSTS: the token Minecraft services accept */
    length = 0U;
    if (!literal_append(body, size, &length,
            "{\"Properties\":{\"SandboxId\":\"RETAIL\",\"UserTokens\":[\"")
        || !json_append(body, size, &length, xbl)
        || !literal_append(body, size, &length,
            "\"]},\"RelyingParty\":\"rp://api.minecraftservices.com/\",\"TokenType\":\"JWT\"}")) {
        fail(error, error_size, "the Xbox Live token is too long");
        goto done;
    }
    if (request(XSTS_URL, JSON, NULL, body, &status, &response, error, error_size) != 0) {
        goto done;
    }
    if (status == 401) {
        int64_t code = 0;
        (void)json_integer(json_member(response, "XErr"), &code);
        const char *reason = code == INT64_C(2148916227) ? "the account is banned from Xbox Live"
            : code == INT64_C(2148916233) ? "the Microsoft account has no Xbox profile yet (sign in to minecraft.net once)"
            : code == INT64_C(2148916235) ? "Xbox Live is not available in the account's country"
            : code == INT64_C(2148916236) || code == INT64_C(2148916237) ? "the account needs adult verification on xbox.com"
            : code == INT64_C(2148916238) ? "a child account has to be added to a family by an adult"
            : "Xbox Live refused the account";
        fail(error, error_size, "XSTS authorization: %s (XErr %lld)", reason, (long long)code);
        goto done;
    }
    if (status != 200 || !json_text(json_member(response, "Token"), xsts, MC_AUTH_TOKEN_MAX)
        || !json_text(json_member(json_first(json_member(json_member(response,
                "DisplayClaims"), "xui")), "uhs"), user_hash, sizeof(user_hash))) {
        service_error("XSTS authorization", status, response, error, error_size);
        goto done;
    }
    free(response);
    response = NULL;
    /* Minecraft services: the access token */
    length = 0U;
    if (!literal_append(body, size, &length, "{\"identityToken\":\"XBL3.0 x=")
        || !json_append(body, size, &length, user_hash)
        || !literal_append(body, size, &length, ";")
        || !json_append(body, size, &length, xsts)
        || !literal_append(body, size, &length, "\"}")) {
        fail(error, error_size, "the XSTS token is too long");
        goto done;
    }
    if (request(MC_LOGIN_URL, JSON, NULL, body, &status, &response, error, error_size) != 0) {
        goto done;
    }
    int64_t expires_in = 0;
    if (status == 403) {
        fail(error, error_size, "Minecraft sign-in: HTTP 403: this application's client id "
            "is not approved for the Minecraft API yet (https://aka.ms/mce-reviewappid)");
        goto done;
    }
    if (status != 200
        || !json_text(json_member(response, "access_token"), account->access_token,
            sizeof(account->access_token))
        || !json_integer(json_member(response, "expires_in"), &expires_in)) {
        service_error("Minecraft sign-in", status, response, error, error_size);
        goto done;
    }
    account->expires_at = (int64_t)time(NULL) + expires_in;
    free(response);
    response = NULL;
    /* the Java Edition profile: name and UUID */
    if (request(MC_PROFILE_URL, NULL, account->access_token, NULL, &status, &response,
            error, error_size) != 0) {
        goto done;
    }
    char id[64];
    if (status == 404) {
        fail(error, error_size, "the account has no Minecraft: Java Edition profile "
            "(the game is not owned, or the launcher was never opened with it)");
        goto done;
    }
    if (status != 200 || !json_text(json_member(response, "id"), id, sizeof(id))
        || !hex_uuid(id, &account->profile_id)
        || !json_text(json_member(response, "name"), account->username,
            sizeof(account->username))) {
        service_error("Minecraft profile", status, response, error, error_size);
        goto done;
    }
    result = 0;

done:
    if (body != NULL) OPENSSL_cleanse(body, size);
    if (xbl != NULL) OPENSSL_cleanse(xbl, MC_AUTH_TOKEN_MAX);
    if (xsts != NULL) OPENSSL_cleanse(xsts, MC_AUTH_TOKEN_MAX);
    free(body);
    free(xbl);
    free(xsts);
    free(response);
    return result;
}

int mc_auth_device_begin(const char *client_id, McAuthDeviceCode *code, char *error,
    size_t error_size)
{
    if (client_id == NULL || client_id[0] == '\0' || code == NULL) {
        fail(error, error_size, "a client id is required");
        return -1;
    }
    memset(code, 0, sizeof(*code));
    char body[512];
    size_t length = 0U;
    if (!literal_append(body, sizeof(body), &length, "client_id=")
        || !form_append(body, sizeof(body), &length, client_id)
        || !literal_append(body, sizeof(body), &length, "&scope=" MS_SCOPE)) {
        fail(error, error_size, "the client id is too long");
        return -1;
    }
    long status = 0;
    char *response = NULL;
    if (request(MS_DEVICE_URL, FORM, NULL, body, &status, &response, error, error_size) != 0) {
        return -1;
    }
    int64_t interval = 5, expires_in = 900;
    const bool complete = status == 200
        && json_text(json_member(response, "device_code"), code->device_code,
            sizeof(code->device_code))
        && json_text(json_member(response, "user_code"), code->user_code,
            sizeof(code->user_code))
        && json_text(json_member(response, "verification_uri"), code->verification_uri,
            sizeof(code->verification_uri));
    if (!complete) {
        service_error("Microsoft device code", status, response, error, error_size);
        free(response);
        return -1;
    }
    (void)json_text(json_member(response, "message"), code->message, sizeof(code->message));
    (void)json_integer(json_member(response, "interval"), &interval);
    (void)json_integer(json_member(response, "expires_in"), &expires_in);
    code->interval = interval < 1 || interval > 60 ? 5 : (int)interval;
    code->expires_in = expires_in < 1 || expires_in > 3600 ? 900 : (int)expires_in;
    free(response);
    return 0;
}

/* The token endpoint's answer to a device code or a refresh token: 1 with
 * the account filled, 0 while the user has not finished, -1 on failure. */
static int microsoft_token(const char *body, McAuthDeviceCode *code, McAuthAccount *account,
    char *error, size_t error_size)
{
    long status = 0;
    char *response = NULL;
    if (request(MS_TOKEN_URL, FORM, NULL, body, &status, &response, error, error_size) != 0) {
        return -1;
    }
    char *microsoft = malloc(MC_AUTH_TOKEN_MAX);
    int result = -1;
    if (microsoft == NULL) {
        fail(error, error_size, "out of memory");
    } else if (status == 200
        && json_text(json_member(response, "access_token"), microsoft, MC_AUTH_TOKEN_MAX)) {
        char *refresh = malloc(MC_AUTH_TOKEN_MAX);
        const bool rotated = refresh != NULL
            && json_text(json_member(response, "refresh_token"), refresh, MC_AUTH_TOKEN_MAX);
        if (mc_auth_minecraft_login(microsoft, account, error, error_size) == 0) {
            if (rotated) memcpy(account->refresh_token, refresh, MC_AUTH_TOKEN_MAX);
            result = 1;
        }
        if (refresh != NULL) OPENSSL_cleanse(refresh, MC_AUTH_TOKEN_MAX);
        free(refresh);
    } else {
        char reason[64];
        reason[0] = '\0';
        (void)json_text(json_member(response, "error"), reason, sizeof(reason));
        if (code != NULL && strcmp(reason, "authorization_pending") == 0) {
            result = 0;
        } else if (code != NULL && strcmp(reason, "slow_down") == 0) {
            code->interval += 5;
            result = 0;
        } else {
            service_error("Microsoft sign-in", status, response, error, error_size);
        }
    }
    if (microsoft != NULL) OPENSSL_cleanse(microsoft, MC_AUTH_TOKEN_MAX);
    free(microsoft);
    free(response);
    return result;
}

int mc_auth_device_poll(const char *client_id, McAuthDeviceCode *code, McAuthAccount *account,
    char *error, size_t error_size)
{
    if (client_id == NULL || code == NULL || code->device_code[0] == '\0' || account == NULL) {
        fail(error, error_size, "invalid arguments");
        return -1;
    }
    const size_t size = MC_AUTH_TOKEN_MAX * 3U + 512U;
    char *body = malloc(size);
    size_t length = 0U;
    if (body == NULL
        || !literal_append(body, size, &length,
            "grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Adevice_code&client_id=")
        || !form_append(body, size, &length, client_id)
        || !literal_append(body, size, &length, "&device_code=")
        || !form_append(body, size, &length, code->device_code)) {
        free(body);
        fail(error, error_size, "out of memory");
        return -1;
    }
    const int result = microsoft_token(body, code, account, error, error_size);
    OPENSSL_cleanse(body, size);
    free(body);
    return result;
}

int mc_auth_refresh(const char *client_id, McAuthAccount *account, char *error,
    size_t error_size)
{
    if (client_id == NULL || account == NULL || account->refresh_token[0] == '\0') {
        fail(error, error_size, "the account has no refresh token: sign in again");
        return -1;
    }
    const size_t size = MC_AUTH_TOKEN_MAX * 3U + 512U;
    char *body = malloc(size);
    size_t length = 0U;
    if (body == NULL
        || !literal_append(body, size, &length, "grant_type=refresh_token&client_id=")
        || !form_append(body, size, &length, client_id)
        || !literal_append(body, size, &length, "&scope=" MS_SCOPE "&refresh_token=")
        || !form_append(body, size, &length, account->refresh_token)) {
        free(body);
        fail(error, error_size, "out of memory");
        return -1;
    }
    const int result = microsoft_token(body, NULL, account, error, error_size);
    OPENSSL_cleanse(body, size);
    free(body);
    return result == 1 ? 0 : -1;
}

/* ---- the account file ---- */

int mc_auth_save(const McAuthAccount *account, const char *path, char *error,
    size_t error_size)
{
    if (account == NULL || path == NULL) {
        fail(error, error_size, "invalid arguments");
        return -1;
    }
    const size_t size = MC_AUTH_TOKEN_MAX * 4U + 512U;
    char *text = malloc(size);
    char id[33];
    char number[32];
    size_t length = 0U;
    uuid_hex(&account->profile_id, id);
    (void)snprintf(number, sizeof(number), "%lld", (long long)account->expires_at);
    if (text == NULL
        || !literal_append(text, size, &length, "{\"username\":\"")
        || !json_append(text, size, &length, account->username)
        || !literal_append(text, size, &length, "\",\"profile_id\":\"")
        || !literal_append(text, size, &length, id)
        || !literal_append(text, size, &length, "\",\"expires_at\":")
        || !literal_append(text, size, &length, number)
        || !literal_append(text, size, &length, ",\"access_token\":\"")
        || !json_append(text, size, &length, account->access_token)
        || !literal_append(text, size, &length, "\",\"refresh_token\":\"")
        || !json_append(text, size, &length, account->refresh_token)
        || !literal_append(text, size, &length, "\"}\n")) {
        free(text);
        fail(error, error_size, "out of memory");
        return -1;
    }
    int result = -1;
    const int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0 || fchmod(fd, 0600) != 0) {
        fail(error, error_size, "%s: %s", path, strerror(errno));
    } else {
        size_t written = 0U;
        while (written < length) {
            const ssize_t n = write(fd, text + written, length - written);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            written += (size_t)n;
        }
        if (written == length) {
            result = 0;
        } else {
            fail(error, error_size, "%s: %s", path, strerror(errno));
        }
    }
    if (fd >= 0) (void)close(fd);
    OPENSSL_cleanse(text, size);
    free(text);
    return result;
}

int mc_auth_load(McAuthAccount *account, const char *path, char *error, size_t error_size)
{
    if (account == NULL || path == NULL) {
        fail(error, error_size, "invalid arguments");
        return -1;
    }
    memset(account, 0, sizeof(*account));
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        fail(error, error_size, "%s: %s", path, strerror(errno));
        return -1;
    }
    const size_t size = MC_AUTH_TOKEN_MAX * 4U + 512U;
    char *text = malloc(size);
    int result = -1;
    if (text == NULL) {
        fail(error, error_size, "out of memory");
    } else {
        const size_t length = fread(text, 1U, size - 1U, file);
        text[length] = '\0';
        char id[64];
        if (json_text(json_member(text, "username"), account->username,
                sizeof(account->username))
            && json_text(json_member(text, "profile_id"), id, sizeof(id))
            && hex_uuid(id, &account->profile_id)
            && json_integer(json_member(text, "expires_at"), &account->expires_at)
            && json_text(json_member(text, "access_token"), account->access_token,
                sizeof(account->access_token))
            && json_text(json_member(text, "refresh_token"), account->refresh_token,
                sizeof(account->refresh_token))) {
            result = 0;
        } else {
            memset(account, 0, sizeof(*account));
            fail(error, error_size, "%s: not an account file", path);
        }
        OPENSSL_cleanse(text, size);
    }
    free(text);
    (void)fclose(file);
    return result;
}

/* ---- the online-mode login of one connection ---- */

int mc_auth_server_hash(const char *server_id, const unsigned char *secret, size_t secret_size,
    const unsigned char *public_key, size_t public_key_size, char out[MC_AUTH_HASH_SIZE])
{
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int digest_size = 0U;
    EVP_MD_CTX *context = EVP_MD_CTX_new();
    const bool hashed = context != NULL && server_id != NULL
        && EVP_DigestInit_ex(context, EVP_sha1(), NULL) == 1
        && EVP_DigestUpdate(context, server_id, strlen(server_id)) == 1
        && (secret_size == 0U || EVP_DigestUpdate(context, secret, secret_size) == 1)
        && (public_key_size == 0U
            || EVP_DigestUpdate(context, public_key, public_key_size) == 1)
        && EVP_DigestFinal_ex(context, digest, &digest_size) == 1 && digest_size == 20U;
    EVP_MD_CTX_free(context);
    if (!hashed) return -1;
    /* new BigInteger(digest).toString(16): two's complement, big endian */
    const bool negative = (digest[0] & 0x80U) != 0U;
    if (negative) {
        unsigned int carry = 1U;
        for (int i = 19; i >= 0; i--) {
            const unsigned int value = (unsigned int)(unsigned char)~digest[i] + carry;
            digest[i] = (unsigned char)value;
            carry = value >> 8;
        }
    }
    char hex[41];
    for (size_t i = 0U; i < 20U; i++) (void)snprintf(hex + i * 2U, 3U, "%02x", digest[i]);
    const char *digits = hex;
    while (digits[0] == '0' && digits[1] != '\0') digits++;
    (void)snprintf(out, MC_AUTH_HASH_SIZE, "%s%s", negative ? "-" : "", digits);
    return 0;
}

int mc_auth_join(const McAuthAccount *account, const char *server_hash, char *error,
    size_t error_size)
{
    if (account == NULL || server_hash == NULL || account->access_token[0] == '\0') {
        fail(error, error_size, "the account has no access token");
        return -1;
    }
    const size_t size = MC_AUTH_TOKEN_MAX * 2U + 256U;
    char *body = malloc(size);
    char id[33];
    size_t length = 0U;
    uuid_hex(&account->profile_id, id);
    if (body == NULL
        || !literal_append(body, size, &length, "{\"accessToken\":\"")
        || !json_append(body, size, &length, account->access_token)
        || !literal_append(body, size, &length, "\",\"selectedProfile\":\"")
        || !literal_append(body, size, &length, id)
        || !literal_append(body, size, &length, "\",\"serverId\":\"")
        || !json_append(body, size, &length, server_hash)
        || !literal_append(body, size, &length, "\"}")) {
        free(body);
        fail(error, error_size, "out of memory");
        return -1;
    }
    long status = 0;
    char *response = NULL;
    const int sent = request(MC_JOIN_URL, JSON, NULL, body, &status, &response, error,
        error_size);
    OPENSSL_cleanse(body, size);
    free(body);
    if (sent != 0) return -1;
    int result = 0;
    if (status != 204 && status != 200) {
        service_error("session server join", status, response, error, error_size);
        result = -1;
    }
    free(response);
    return result;
}

struct McAuthLogin {
    McAuthAccount account;
    McAuthJoin join;
    void *join_userdata;
    EVP_CIPHER_CTX *encrypt;
    EVP_CIPHER_CTX *decrypt;
};

static int default_join(void *userdata, const McAuthAccount *account, const char *server_hash,
    char *error, size_t error_size)
{
    (void)userdata;
    return mc_auth_join(account, server_hash, error, error_size);
}

static int cipher_update(EVP_CIPHER_CTX *context, bool encrypt, unsigned char *data,
    size_t size)
{
    while (size != 0U) {
        const int chunk = size > (size_t)(INT_MAX / 2) ? INT_MAX / 2 : (int)size;
        int produced = 0;
        const int ok = encrypt
            ? EVP_EncryptUpdate(context, data, &produced, data, chunk)
            : EVP_DecryptUpdate(context, data, &produced, data, chunk);
        if (ok != 1 || produced != chunk) return -1;
        data += chunk;
        size -= (size_t)chunk;
    }
    return 0;
}

static int login_encrypt(void *userdata, unsigned char *data, size_t size)
{
    McAuthLogin *login = userdata;
    return cipher_update(login->encrypt, true, data, size);
}

static int login_decrypt(void *userdata, unsigned char *data, size_t size)
{
    McAuthLogin *login = userdata;
    return cipher_update(login->decrypt, false, data, size);
}

/* Crypt.encryptUsingKey: RSA with PKCS#1 v1.5 padding */
static bool rsa_encrypt(EVP_PKEY *key, const unsigned char *in, size_t in_size,
    unsigned char out[MC_ENCRYPTION_MAX], size_t *out_size)
{
    EVP_PKEY_CTX *context = EVP_PKEY_CTX_new(key, NULL);
    size_t size = MC_ENCRYPTION_MAX;
    const bool ok = context != NULL
        && EVP_PKEY_encrypt_init(context) == 1
        && EVP_PKEY_CTX_set_rsa_padding(context, RSA_PKCS1_PADDING) == 1
        && EVP_PKEY_encrypt(context, out, &size, in, in_size) == 1;
    EVP_PKEY_CTX_free(context);
    *out_size = ok ? size : 0U;
    return ok;
}

static int login_handler(void *userdata, const McEncryptionRequest *request,
    McEncryptionResponse *response, char *error, size_t error_size)
{
    McAuthLogin *login = userdata;
    unsigned char secret[16];
    char hash[MC_AUTH_HASH_SIZE];
    int result = -1;
    const unsigned char *der = request->public_key;
    EVP_PKEY *key = request->public_key_size > (size_t)LONG_MAX ? NULL
        : d2i_PUBKEY(NULL, &der, (long)request->public_key_size);
    EVP_CIPHER_CTX *encrypt = EVP_CIPHER_CTX_new();
    EVP_CIPHER_CTX *decrypt = EVP_CIPHER_CTX_new();
    if (key == NULL || EVP_PKEY_get_base_id(key) != EVP_PKEY_RSA
        || (size_t)EVP_PKEY_get_size(key) > MC_ENCRYPTION_MAX) {
        fail(error, error_size, "the server's public key is not a usable RSA key");
        goto done;
    }
    if (encrypt == NULL || decrypt == NULL || RAND_bytes(secret, (int)sizeof(secret)) != 1) {
        fail(error, error_size, "no random secret");
        goto done;
    }
    if (mc_auth_server_hash(request->server_id, secret, sizeof(secret), request->public_key,
            request->public_key_size, hash) != 0) {
        fail(error, error_size, "the server hash failed");
        goto done;
    }
    if (request->should_authenticate
        && login->join(login->join_userdata, &login->account, hash, error, error_size) != 0) {
        goto done;
    }
    if (!rsa_encrypt(key, secret, sizeof(secret), response->encrypted_secret,
            &response->encrypted_secret_size)
        || !rsa_encrypt(key, request->verify_token, request->verify_token_size,
            response->encrypted_token, &response->encrypted_token_size)) {
        fail(error, error_size, "RSA encryption failed");
        goto done;
    }
    /* Crypt.getCipher: AES/CFB8/NoPadding, the secret is key and IV */
    if (EVP_EncryptInit_ex(encrypt, EVP_aes_128_cfb8(), NULL, secret, secret) != 1
        || EVP_DecryptInit_ex(decrypt, EVP_aes_128_cfb8(), NULL, secret, secret) != 1) {
        fail(error, error_size, "AES-128/CFB8 is not available");
        goto done;
    }
    EVP_CIPHER_CTX_free(login->encrypt);
    EVP_CIPHER_CTX_free(login->decrypt);
    login->encrypt = encrypt;
    login->decrypt = decrypt;
    encrypt = NULL;
    decrypt = NULL;
    response->transforms.encrypt = login_encrypt;
    response->transforms.decrypt = login_decrypt;
    response->transforms.userdata = login;
    result = 0;

done:
    OPENSSL_cleanse(secret, sizeof(secret));
    EVP_CIPHER_CTX_free(encrypt);
    EVP_CIPHER_CTX_free(decrypt);
    EVP_PKEY_free(key);
    return result;
}

McAuthLogin *mc_auth_login_create(const McAuthAccount *account, char *error,
    size_t error_size)
{
    if (account == NULL) {
        fail(error, error_size, "an account is required");
        return NULL;
    }
    McAuthLogin *login = calloc(1U, sizeof(*login));
    if (login == NULL) {
        fail(error, error_size, "out of memory");
        return NULL;
    }
    login->account = *account;
    login->join = default_join;
    return login;
}

int mc_auth_login_attach(McAuthLogin *login, McClient *client, char *error,
    size_t error_size)
{
    if (login == NULL || client == NULL) {
        fail(error, error_size, "invalid arguments");
        return -1;
    }
    return mc_client_set_encryption_handler(client, login_handler, login,
        &login->account.profile_id, error, error_size);
}

void mc_auth_login_set_join(McAuthLogin *login, McAuthJoin join, void *userdata)
{
    if (login == NULL) return;
    login->join = join != NULL ? join : default_join;
    login->join_userdata = join != NULL ? userdata : NULL;
}

void mc_auth_login_destroy(McAuthLogin *login)
{
    if (login == NULL) return;
    EVP_CIPHER_CTX_free(login->encrypt);
    EVP_CIPHER_CTX_free(login->decrypt);
    OPENSSL_cleanse(login, sizeof(*login));
    free(login);
}
