/* Physics trace replay (trace format v1).
 *
 * Traces live in tests/fixtures/physics/o1 (Mojang code run headless, O1)
 * and tests/fixtures/physics/o2 (the real client, O2), one
 * <scenario>.trace file each; the format is specified in
 * docs/superpowers/plans/2026-12-08-medium-physics.md. Every trace is
 * parsed, replayed against MEDIUM and compared bit for bit: O1 traces
 * through mc_local_player_tick_move, O2 traces through mc_local_player_tick
 * with the serverbound packets captured through McPacketOutFn.
 *
 * Details the plan leaves open, fixed here:
 * - blank lines and lines starting with '#' are ignored, and a token
 *   starting with '#' ends the line;
 * - an empty packet payload is written as '-';
 * - setup directives (everything between "world" and the first tick) are
 *   applied in file order, so "start" normally comes last;
 * - flags (state) and abilities flags accept hexadecimal, the abilities
 *   flags also decimal;
 * - "server n" lines are accepted in o1 traces too (O1 sets up the boat,
 *   the elytra and the fall-flying flag with real 777 clientbound packets);
 *   "send" lines stay o2 only;
 * - the recorder annotation "#@ between n send <id> <hex>" (a packet the
 *   client sent while handling the server packets before tick n, such as
 *   accept_teleportation) is an expected send of tick n, ahead of the
 *   tick's own sends: MEDIUM queues those answers and sends them first in
 *   the next mc_local_player_tick;
 * - the recorder annotation "#@ use n 1", right after tick n, holds the use
 *   key (McPlayerInput.use) during tick n (o2 only);
 * - the setup annotations "#@ setup-packet <id> <hex>" (a clientbound 777
 *   packet applied with mc_local_player_apply_packet and
 *   mc_inventory_apply_packet, such as the container_set_content of the
 *   start inventory) and
 *   "#@ prediction-sequence n" (mc_world_set_prediction_sequence: the
 *   recording client level's sequence, which the use_item sends carry) are
 *   setup directives, applied in file order with the others. Other "#@"
 *   annotations are ignored;
 * - both oracles' player has entity id 1 (O1: the oracle's player, O2: the
 *   first entity of the fresh local server), so the replay logs the player
 *   in with entity id 1 (a 777 login packet) before the setup directives;
 * - the player has an McInventory (mc_inventory_create): every clientbound
 *   packet goes to the player, then to the inventory, as an McSession does,
 *   and mc_local_player_tick runs the inventory's MultiPlayerGameMode.tick
 *   and the use key.
 *
 * MC_TRACE_FILTER=<substring> limits the scenarios run (matched against
 * "<source>/<scenario>"); MC_TRACE_DIR overrides tests/fixtures/physics.
 * A missing or empty o1/ or o2/ directory fails, and so does a run
 * that replays no trace; MC_TRACE_EXPECT=<n> also fails unless exactly n
 * traces were replayed (the Makefile passes the committed count). */

#define _POSIX_C_SOURCE 200809L

#include "api.h"

#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP physics traces (MEDIUM unavailable on this target)");
    return 0;
}

#else

#define TRACE_MAX_TOKENS 16
#define TRACE_MAX_FILE_SIZE (256U * 1024U * 1024U)
#define TRACE_MAX_FILL_VOLUME (16LL * 1024LL * 1024LL)
#define TRACE_NAME_SIZE 128

typedef enum {
    SETUP_FILL,
    SETUP_BLOCK,
    SETUP_BORDER,
    SETUP_GAMEMODE,
    SETUP_ABILITIES,
    SETUP_ATTRIBUTE,
    SETUP_EFFECT,
    SETUP_OPTION,
    SETUP_PACKET,
    SETUP_SEQUENCE,
    SETUP_START
} SetupKind;

typedef struct {
    SetupKind kind;
    int line;
    int32_t ints[7];
    double doubles[3];
    float floats[2];
    char name[TRACE_NAME_SIZE];
    McPlayerState start;
    unsigned char *payload;          /* SETUP_PACKET */
    size_t size;
} SetupOp;

typedef struct {
    int32_t n;
    int line;
    McPlayerMoveInput move;
    McPlayerInput keys;
} TickLine;

typedef struct {
    int32_t n;
    int line;
    McPlayerState state;
} StateLine;

typedef struct {
    int32_t n;
    int line;
    int32_t packet_id;
    unsigned char *payload;
    size_t size;
} PacketLine;

typedef struct {
    char scenario[TRACE_NAME_SIZE];
    int source;
    int32_t min_y;
    int32_t height;
    SetupOp *setup;
    size_t setup_count, setup_capacity;
    TickLine *ticks;
    size_t tick_count, tick_capacity;
    StateLine *states;
    size_t state_count, state_capacity;
    PacketLine *server;
    size_t server_count, server_capacity;
    PacketLine *sends;
    size_t send_count, send_capacity;
} Trace;

typedef struct {
    PacketLine *items;
    size_t count, capacity;
    bool failed;
} Capture;

static bool grow(void **items, size_t *capacity, size_t count, size_t size)
{
    if (count < *capacity) return true;
    size_t next = *capacity == 0U ? 16U : *capacity * 2U;
    if (next > SIZE_MAX / size) return false;
    void *grown = realloc(*items, next * size);
    if (grown == NULL) return false;
    *items = grown;
    *capacity = next;
    return true;
}

static void free_packets(PacketLine *items, size_t count)
{
    for (size_t i = 0; i < count; i++) free(items[i].payload);
}

static void trace_free(Trace *trace)
{
    for (size_t i = 0; i < trace->setup_count; i++) {
        free(trace->setup[i].payload);
    }
    free(trace->setup);
    free(trace->ticks);
    free(trace->states);
    free_packets(trace->server, trace->server_count);
    free(trace->server);
    free_packets(trace->sends, trace->send_count);
    free(trace->sends);
    memset(trace, 0, sizeof(*trace));
}

static int hex_digit(char c, bool lowercase_only)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (!lowercase_only && c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool parse_hex_bits(const char *text, size_t digits, uint64_t *out)
{
    if (strlen(text) != digits) return false;
    uint64_t value = 0U;
    for (size_t i = 0; i < digits; i++) {
        const int digit = hex_digit(text[i], true);
        if (digit < 0) return false;
        value = (value << 4) | (uint64_t)digit;
    }
    *out = value;
    return true;
}

static bool parse_double_bits(const char *text, double *out)
{
    uint64_t bits;
    if (!parse_hex_bits(text, 16U, &bits)) return false;
    memcpy(out, &bits, sizeof(*out));
    return true;
}

static bool parse_float_bits(const char *text, float *out)
{
    uint64_t bits;
    if (!parse_hex_bits(text, 8U, &bits)) return false;
    const uint32_t narrow = (uint32_t)bits;
    memcpy(out, &narrow, sizeof(*out));
    return true;
}

static bool parse_i32(const char *text, int32_t *out)
{
    if (*text == '\0') return false;
    char *end = NULL;
    const long long value = strtoll(text, &end, 10);
    if (end == NULL || *end != '\0' || value < INT32_MIN || value > INT32_MAX) {
        return false;
    }
    *out = (int32_t)value;
    return true;
}

static bool parse_u32_hex(const char *text, uint32_t *out)
{
    size_t length = strlen(text);
    if (length == 0U || length > 8U) return false;
    uint32_t value = 0U;
    for (size_t i = 0; i < length; i++) {
        const int digit = hex_digit(text[i], false);
        if (digit < 0) return false;
        value = (value << 4) | (uint32_t)digit;
    }
    *out = value;
    return true;
}

static bool parse_flag_byte(const char *text, int32_t *out)
{
    uint32_t value;
    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        if (!parse_u32_hex(text + 2, &value)) return false;
    } else {
        int32_t decimal;
        if (!parse_i32(text, &decimal) || decimal < 0) return false;
        value = (uint32_t)decimal;
    }
    if (value > 0xFFU) return false;
    *out = (int32_t)value;
    return true;
}

static bool parse_bool01(const char *text, bool *out)
{
    if (strcmp(text, "0") == 0) {
        *out = false;
        return true;
    }
    if (strcmp(text, "1") == 0) {
        *out = true;
        return true;
    }
    return false;
}

static bool parse_payload(const char *text, unsigned char **payload,
    size_t *size)
{
    *payload = NULL;
    *size = 0U;
    if (strcmp(text, "-") == 0) return true;
    const size_t length = strlen(text);
    if (length == 0U || (length % 2U) != 0U) return false;
    unsigned char *bytes = malloc(length / 2U);
    if (bytes == NULL) return false;
    for (size_t i = 0; i < length / 2U; i++) {
        const int high = hex_digit(text[2U * i], false);
        const int low = hex_digit(text[2U * i + 1U], false);
        if (high < 0 || low < 0) {
            free(bytes);
            return false;
        }
        bytes[i] = (unsigned char)((high << 4) | low);
    }
    *payload = bytes;
    *size = length / 2U;
    return true;
}

static bool copy_name(char *destination, const char *source)
{
    const size_t length = strlen(source);
    if (length == 0U || length >= TRACE_NAME_SIZE) return false;
    memcpy(destination, source, length + 1U);
    return true;
}

static size_t tokenize(char *line, char **tokens)
{
    size_t count = 0;
    char *cursor = line;
    while (*cursor != '\0') {
        while (*cursor == ' ' || *cursor == '\t') cursor++;
        if (*cursor == '\0' || *cursor == '#') break;
        if (count == TRACE_MAX_TOKENS) return TRACE_MAX_TOKENS + 1U;
        tokens[count++] = cursor;
        while (*cursor != '\0' && *cursor != ' ' && *cursor != '\t') cursor++;
        if (*cursor != '\0') *cursor++ = '\0';
    }
    return count;
}

typedef enum { PHASE_HEADER, PHASE_SETUP, PHASE_TICKS, PHASE_END } ParsePhase;

static bool parse_error(char *message, size_t message_size, int line,
    const char *what)
{
    snprintf(message, message_size, "line %d: %s", line, what);
    return false;
}

static bool add_setup(Trace *trace, const SetupOp *op)
{
    if (!grow((void **)&trace->setup, &trace->setup_capacity,
            trace->setup_count, sizeof(*trace->setup))) {
        return false;
    }
    trace->setup[trace->setup_count++] = *op;
    return true;
}

static bool parse_state_tokens(char **tokens, McPlayerState *state)
{
    memset(state, 0, sizeof(*state));
    return parse_double_bits(tokens[0], &state->x)
        && parse_double_bits(tokens[1], &state->y)
        && parse_double_bits(tokens[2], &state->z)
        && parse_double_bits(tokens[3], &state->motion_x)
        && parse_double_bits(tokens[4], &state->motion_y)
        && parse_double_bits(tokens[5], &state->motion_z)
        && parse_float_bits(tokens[6], &state->yaw)
        && parse_float_bits(tokens[7], &state->pitch)
        && parse_double_bits(tokens[8], &state->fall_distance)
        && parse_i32(tokens[9], &state->pose)
        && parse_u32_hex(tokens[10], &state->flags);
}

static bool parse_packet_line(char **tokens, int line, int32_t n,
    PacketLine *packet)
{
    memset(packet, 0, sizeof(*packet));
    packet->n = n;
    packet->line = line;
    return parse_i32(tokens[0], &packet->packet_id) && packet->packet_id >= 0
        && parse_payload(tokens[1], &packet->payload, &packet->size);
}

/* Parses one v1 trace held in text (modified in place). */
static bool trace_parse(char *text, Trace *trace, char *message,
    size_t message_size)
{
    memset(trace, 0, sizeof(*trace));
    ParsePhase phase = PHASE_HEADER;
    bool have_magic = false, have_protocol = false, have_world = false;
    bool have_start = false;
    int line_number = 0;
    char *cursor = text;
    while (*cursor != '\0') {
        char *line = cursor;
        char *newline = strchr(cursor, '\n');
        if (newline != NULL) {
            *newline = '\0';
            cursor = newline + 1;
        } else {
            cursor += strlen(cursor);
        }
        line_number++;
        size_t length = strlen(line);
        if (length > 0U && line[length - 1U] == '\r') line[length - 1U] = '\0';
        /* The annotations the replay uses ("#@ between n send <id> <hex>",
         * "#@ use n 1", "#@ setup-packet <id> <hex>",
         * "#@ prediction-sequence n") are parsed as the token list after
         * "#@ "; the others are comments. */
        static const char *const used_annotations[] = {
            "between ", "use ", "setup-packet ", "prediction-sequence "
        };
        bool annotation = false;
        if (strncmp(line, "#@ ", 3U) == 0) {
            for (size_t i = 0; i < sizeof(used_annotations)
                    / sizeof(used_annotations[0]); i++) {
                if (strncmp(line + 3, used_annotations[i],
                        strlen(used_annotations[i])) == 0) {
                    annotation = true;
                }
            }
        }
        char *tokens[TRACE_MAX_TOKENS];
        const size_t count = tokenize(annotation ? line + 3 : line, tokens);
        if (count == 0U) continue;
        if (count > TRACE_MAX_TOKENS) {
            return parse_error(message, message_size, line_number,
                "too many tokens");
        }
        const char *word = tokens[0];
        const bool between = annotation && strcmp(word, "between") == 0;
        if (phase == PHASE_END) {
            return parse_error(message, message_size, line_number,
                "content after end");
        }
        if (!have_magic) {
            if (count != 2U || strcmp(word, "mcphys") != 0
                || strcmp(tokens[1], "1") != 0) {
                return parse_error(message, message_size, line_number,
                    "expected 'mcphys 1'");
            }
            have_magic = true;
            continue;
        }
        if (strcmp(word, "scenario") == 0 || strcmp(word, "source") == 0
            || strcmp(word, "protocol") == 0) {
            if (phase != PHASE_HEADER || count != 2U) {
                return parse_error(message, message_size, line_number,
                    "misplaced or malformed header");
            }
            if (word[1] == 'c') {
                if (trace->scenario[0] != '\0'
                    || !copy_name(trace->scenario, tokens[1])) {
                    return parse_error(message, message_size, line_number,
                        "bad scenario");
                }
            } else if (word[1] == 'o') {
                if (trace->source != 0) {
                    return parse_error(message, message_size, line_number,
                        "duplicate source");
                }
                if (strcmp(tokens[1], "o1") == 0) trace->source = 1;
                else if (strcmp(tokens[1], "o2") == 0) trace->source = 2;
                else {
                    return parse_error(message, message_size, line_number,
                        "source must be o1 or o2");
                }
            } else {
                int32_t protocol;
                if (have_protocol || !parse_i32(tokens[1], &protocol)
                    || protocol != MC_MEDIUM_PROTOCOL) {
                    return parse_error(message, message_size, line_number,
                        "protocol must be 777");
                }
                have_protocol = true;
            }
            continue;
        }
        if (strcmp(word, "world") == 0) {
            if (phase != PHASE_HEADER || count != 3U
                || !parse_i32(tokens[1], &trace->min_y)
                || !parse_i32(tokens[2], &trace->height)) {
                return parse_error(message, message_size, line_number,
                    "bad world line");
            }
            if (trace->scenario[0] == '\0' || trace->source == 0
                || !have_protocol) {
                return parse_error(message, message_size, line_number,
                    "scenario, source and protocol must precede world");
            }
            have_world = true;
            phase = PHASE_SETUP;
            continue;
        }
        if (strcmp(word, "end") == 0) {
            if (count != 1U || phase == PHASE_HEADER) {
                return parse_error(message, message_size, line_number,
                    "misplaced end");
            }
            phase = PHASE_END;
            continue;
        }
        if (phase == PHASE_HEADER) {
            return parse_error(message, message_size, line_number,
                "expected header or world line");
        }
        SetupOp op;
        memset(&op, 0, sizeof(op));
        op.line = line_number;
        bool is_setup = true;
        bool ok = true;
        if (strcmp(word, "fill") == 0) {
            op.kind = SETUP_FILL;
            ok = count == 8U;
            for (size_t i = 0; ok && i < 7U; i++) {
                ok = parse_i32(tokens[i + 1U], &op.ints[i]);
            }
        } else if (strcmp(word, "block") == 0) {
            op.kind = SETUP_BLOCK;
            ok = count == 5U;
            for (size_t i = 0; ok && i < 4U; i++) {
                ok = parse_i32(tokens[i + 1U], &op.ints[i]);
            }
        } else if (strcmp(word, "border") == 0) {
            op.kind = SETUP_BORDER;
            ok = count == 4U && parse_double_bits(tokens[1], &op.doubles[0])
                && parse_double_bits(tokens[2], &op.doubles[1])
                && parse_double_bits(tokens[3], &op.doubles[2]);
        } else if (strcmp(word, "gamemode") == 0) {
            op.kind = SETUP_GAMEMODE;
            ok = count == 2U && parse_i32(tokens[1], &op.ints[0])
                && op.ints[0] >= 0 && op.ints[0] <= 3;
        } else if (strcmp(word, "abilities") == 0) {
            op.kind = SETUP_ABILITIES;
            ok = count == 4U && parse_flag_byte(tokens[1], &op.ints[0])
                && parse_float_bits(tokens[2], &op.floats[0])
                && parse_float_bits(tokens[3], &op.floats[1]);
        } else if (strcmp(word, "attribute") == 0) {
            op.kind = SETUP_ATTRIBUTE;
            ok = count == 3U && copy_name(op.name, tokens[1])
                && parse_double_bits(tokens[2], &op.doubles[0]);
        } else if (strcmp(word, "effect") == 0) {
            op.kind = SETUP_EFFECT;
            ok = count == 4U && copy_name(op.name, tokens[1])
                && parse_i32(tokens[2], &op.ints[0])
                && parse_i32(tokens[3], &op.ints[1]);
        } else if (strcmp(word, "option") == 0) {
            op.kind = SETUP_OPTION;
            ok = count == 3U && trace->source == 2
                && copy_name(op.name, tokens[1]);
            if (ok) {
                if (strcmp(tokens[2], "true") == 0) op.ints[0] = 1;
                else if (strcmp(tokens[2], "false") == 0) op.ints[0] = 0;
                else ok = parse_i32(tokens[2], &op.ints[0]);
            }
        } else if (annotation && strcmp(word, "setup-packet") == 0) {
            op.kind = SETUP_PACKET;
            ok = (count == 2U || count == 3U)
                && parse_i32(tokens[1], &op.ints[0]) && op.ints[0] >= 0
                && parse_payload(count == 3U ? tokens[2] : "-", &op.payload,
                    &op.size);
        } else if (annotation && strcmp(word, "prediction-sequence") == 0) {
            op.kind = SETUP_SEQUENCE;
            ok = count == 2U && parse_i32(tokens[1], &op.ints[0]);
        } else if (strcmp(word, "start") == 0) {
            op.kind = SETUP_START;
            bool on_ground = false;
            ok = count == 10U && !have_start
                && parse_double_bits(tokens[1], &op.start.x)
                && parse_double_bits(tokens[2], &op.start.y)
                && parse_double_bits(tokens[3], &op.start.z)
                && parse_double_bits(tokens[4], &op.start.motion_x)
                && parse_double_bits(tokens[5], &op.start.motion_y)
                && parse_double_bits(tokens[6], &op.start.motion_z)
                && parse_float_bits(tokens[7], &op.start.yaw)
                && parse_float_bits(tokens[8], &op.start.pitch)
                && parse_bool01(tokens[9], &on_ground);
            op.start.pose = MC_POSE_STANDING;
            op.start.flags = on_ground ? MC_PLAYER_FLAG_ON_GROUND : 0U;
            have_start = have_start || ok;
        } else {
            is_setup = false;
        }
        if (is_setup) {
            if (!ok) {
                free(op.payload);
                return parse_error(message, message_size, line_number,
                    "malformed setup directive");
            }
            if (phase != PHASE_SETUP) {
                free(op.payload);
                return parse_error(message, message_size, line_number,
                    "setup directive after the first tick");
            }
            if (!add_setup(trace, &op)) {
                free(op.payload);
                return parse_error(message, message_size, line_number,
                    "out of memory");
            }
            continue;
        }
        int32_t n = 0;
        if (count < 2U || !parse_i32(tokens[1], &n) || n < 1) {
            return parse_error(message, message_size, line_number,
                "bad tick number");
        }
        if (strcmp(word, "tick") == 0) {
            TickLine tick;
            memset(&tick, 0, sizeof(tick));
            tick.n = n;
            tick.line = line_number;
            if (!have_start) {
                return parse_error(message, message_size, line_number,
                    "tick before start");
            }
            if ((size_t)n != trace->tick_count + 1U) {
                return parse_error(message, message_size, line_number,
                    "ticks must be numbered 1, 2, 3, ...");
            }
            if (trace->source == 1) {
                ok = count == 10U && strcmp(tokens[2], "move") == 0
                    && parse_float_bits(tokens[3], &tick.move.xxa)
                    && parse_float_bits(tokens[4], &tick.move.zza)
                    && parse_bool01(tokens[5], &tick.move.jumping)
                    && parse_bool01(tokens[6], &tick.move.sprinting)
                    && parse_bool01(tokens[7], &tick.move.shift_key_down)
                    && parse_float_bits(tokens[8], &tick.move.yaw)
                    && parse_float_bits(tokens[9], &tick.move.pitch);
            } else {
                ok = count == 6U && strcmp(tokens[2], "keys") == 0
                    && strlen(tokens[3]) == 7U;
                bool *keys[7] = {
                    &tick.keys.forward, &tick.keys.backward, &tick.keys.left,
                    &tick.keys.right, &tick.keys.jump, &tick.keys.shift,
                    &tick.keys.sprint
                };
                for (size_t i = 0; ok && i < 7U; i++) {
                    const char key[2] = { tokens[3][i], '\0' };
                    ok = parse_bool01(key, keys[i]);
                }
                ok = ok && parse_float_bits(tokens[4], &tick.keys.yaw)
                    && parse_float_bits(tokens[5], &tick.keys.pitch);
            }
            if (!ok) {
                return parse_error(message, message_size, line_number,
                    trace->source == 1 ? "malformed o1 tick (tick n move ...)"
                                       : "malformed o2 tick (tick n keys ...)");
            }
            if (!grow((void **)&trace->ticks, &trace->tick_capacity,
                    trace->tick_count, sizeof(*trace->ticks))) {
                return parse_error(message, message_size, line_number,
                    "out of memory");
            }
            trace->ticks[trace->tick_count++] = tick;
            phase = PHASE_TICKS;
            continue;
        }
        if (strcmp(word, "state") == 0) {
            StateLine state;
            memset(&state, 0, sizeof(state));
            state.n = n;
            state.line = line_number;
            if (count != 13U || !parse_state_tokens(tokens + 2, &state.state)) {
                return parse_error(message, message_size, line_number,
                    "malformed state line");
            }
            if ((size_t)n > trace->tick_count
                || (trace->state_count > 0U
                    && trace->states[trace->state_count - 1U].n >= n)) {
                return parse_error(message, message_size, line_number,
                    "state must follow its tick, once per tick");
            }
            if (!grow((void **)&trace->states, &trace->state_capacity,
                    trace->state_count, sizeof(*trace->states))) {
                return parse_error(message, message_size, line_number,
                    "out of memory");
            }
            trace->states[trace->state_count++] = state;
            continue;
        }
        if (annotation && strcmp(word, "use") == 0) {
            bool held = false;
            if (trace->source != 2 || count != 3U
                || !parse_bool01(tokens[2], &held)) {
                return parse_error(message, message_size, line_number,
                    "malformed #@ use line (o2 only: #@ use n 0|1)");
            }
            if ((size_t)n != trace->tick_count || n < 1) {
                return parse_error(message, message_size, line_number,
                    "#@ use n must follow tick n");
            }
            trace->ticks[n - 1].keys.use = held;
            continue;
        }
        if (between) {
            PacketLine packet;
            if (trace->source != 2 || phase == PHASE_HEADER) {
                return parse_error(message, message_size, line_number,
                    "#@ between lines are o2 only");
            }
            if (count < 4U || count > 5U || strcmp(tokens[2], "send") != 0) {
                return parse_error(message, message_size, line_number,
                    "malformed #@ between line");
            }
            char empty[] = "-";
            char *packet_tokens[2] = { tokens[3], count == 5U ? tokens[4] : empty };
            if (!parse_packet_line(packet_tokens, line_number, n, &packet)) {
                return parse_error(message, message_size, line_number,
                    "malformed packet id or payload");
            }
            /* sent before tick n, after the sends of tick n - 1 */
            if ((size_t)n != trace->tick_count + 1U) {
                free(packet.payload);
                return parse_error(message, message_size, line_number,
                    "#@ between n must come right before tick n");
            }
            if (!grow((void **)&trace->sends, &trace->send_capacity,
                    trace->send_count, sizeof(*trace->sends))) {
                free(packet.payload);
                return parse_error(message, message_size, line_number,
                    "out of memory");
            }
            trace->sends[trace->send_count++] = packet;
            continue;
        }
        if (strcmp(word, "server") == 0 || strcmp(word, "send") == 0) {
            const bool server = strcmp(word, "server") == 0;
            PacketLine packet;
            if (!server && trace->source != 2) {
                return parse_error(message, message_size, line_number,
                    "send lines are o2 only");
            }
            if (count < 3U || count > 4U) {
                return parse_error(message, message_size, line_number,
                    "malformed packet line");
            }
            char empty[] = "-";
            char *packet_tokens[2] = { tokens[2], count == 4U ? tokens[3] : empty };
            if (!parse_packet_line(packet_tokens, line_number, n, &packet)) {
                return parse_error(message, message_size, line_number,
                    "malformed packet id or payload");
            }
            /* server n precedes tick n; send n follows it. */
            const bool placed = server ? (size_t)n == trace->tick_count + 1U
                                       : (size_t)n == trace->tick_count;
            if (!placed) {
                free(packet.payload);
                return parse_error(message, message_size, line_number,
                    server ? "server n must come right before tick n"
                           : "send n must come after tick n, before tick n+1");
            }
            PacketLine **items = server ? &trace->server : &trace->sends;
            size_t *items_count = server ? &trace->server_count
                                         : &trace->send_count;
            size_t *items_capacity = server ? &trace->server_capacity
                                            : &trace->send_capacity;
            if (!grow((void **)items, items_capacity, *items_count,
                    sizeof(**items))) {
                free(packet.payload);
                return parse_error(message, message_size, line_number,
                    "out of memory");
            }
            (*items)[(*items_count)++] = packet;
            continue;
        }
        return parse_error(message, message_size, line_number,
            "unknown directive");
    }
    if (!have_magic || !have_world || phase != PHASE_END) {
        return parse_error(message, message_size, line_number,
            "incomplete trace (missing header, world or end)");
    }
    if (!have_start) {
        return parse_error(message, message_size, line_number,
            "missing start");
    }
    for (size_t i = 0; i < trace->server_count; i++) {
        if ((size_t)trace->server[i].n > trace->tick_count) {
            return parse_error(message, message_size, trace->server[i].line,
                "server packet after the last tick");
        }
    }
    return true;
}

/* ---- replay ---- */

static void capture_packet(void *userdata, int32_t packet_id,
    const unsigned char *payload, size_t size)
{
    Capture *capture = userdata;
    if (capture->failed) return;
    if (!grow((void **)&capture->items, &capture->capacity, capture->count,
            sizeof(*capture->items))) {
        capture->failed = true;
        return;
    }
    PacketLine *packet = &capture->items[capture->count];
    memset(packet, 0, sizeof(*packet));
    packet->packet_id = packet_id;
    if (size > 0U) {
        packet->payload = malloc(size);
        if (packet->payload == NULL || payload == NULL) {
            free(packet->payload);
            capture->failed = true;
            return;
        }
        memcpy(packet->payload, payload, size);
    }
    packet->size = size;
    capture->count++;
}

static void capture_reset(Capture *capture)
{
    free_packets(capture->items, capture->count);
    capture->count = 0U;
    capture->failed = false;
}

static uint64_t double_bits(double value)
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static uint32_t float_bits(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static void hex_preview(const unsigned char *data, size_t size, char *out,
    size_t out_size)
{
    static const char digits[] = "0123456789abcdef";
    size_t used = 0U;
    if (size == 0U) {
        snprintf(out, out_size, "-");
        return;
    }
    for (size_t i = 0; i < size && used + 3U < out_size; i++) {
        if (i == 48U) {
            if (used + 4U < out_size) {
                memcpy(out + used, "...", 3U);
                used += 3U;
            }
            break;
        }
        out[used++] = digits[data[i] >> 4];
        out[used++] = digits[data[i] & 0x0FU];
    }
    out[used] = '\0';
}

/* Reports the first differing field, in McPlayerState order. */
static bool compare_state(const McPlayerState *expected,
    const McPlayerState *actual, int32_t tick, char *message,
    size_t message_size)
{
    const struct {
        const char *name;
        double expected, actual;
    } doubles[] = {
        { "x", expected->x, actual->x },
        { "y", expected->y, actual->y },
        { "z", expected->z, actual->z },
        { "motion_x", expected->motion_x, actual->motion_x },
        { "motion_y", expected->motion_y, actual->motion_y },
        { "motion_z", expected->motion_z, actual->motion_z },
    };
    for (size_t i = 0; i < sizeof(doubles) / sizeof(doubles[0]); i++) {
        if (double_bits(doubles[i].expected) != double_bits(doubles[i].actual)) {
            snprintf(message, message_size,
                "tick %d field %s: expected %016llx (%.17g), got %016llx (%.17g)",
                (int)tick, doubles[i].name,
                (unsigned long long)double_bits(doubles[i].expected),
                doubles[i].expected,
                (unsigned long long)double_bits(doubles[i].actual),
                doubles[i].actual);
            return false;
        }
    }
    const struct {
        const char *name;
        float expected, actual;
    } floats[] = {
        { "yaw", expected->yaw, actual->yaw },
        { "pitch", expected->pitch, actual->pitch },
    };
    for (size_t i = 0; i < sizeof(floats) / sizeof(floats[0]); i++) {
        if (float_bits(floats[i].expected) != float_bits(floats[i].actual)) {
            snprintf(message, message_size,
                "tick %d field %s: expected %08lx (%.9g), got %08lx (%.9g)",
                (int)tick, floats[i].name,
                (unsigned long)float_bits(floats[i].expected),
                (double)floats[i].expected,
                (unsigned long)float_bits(floats[i].actual),
                (double)floats[i].actual);
            return false;
        }
    }
    if (double_bits(expected->fall_distance)
        != double_bits(actual->fall_distance)) {
        snprintf(message, message_size,
            "tick %d field fall_distance: expected %016llx (%.17g), got %016llx (%.17g)",
            (int)tick, (unsigned long long)double_bits(expected->fall_distance),
            expected->fall_distance,
            (unsigned long long)double_bits(actual->fall_distance),
            actual->fall_distance);
        return false;
    }
    if (expected->pose != actual->pose) {
        snprintf(message, message_size, "tick %d field pose: expected %d, got %d",
            (int)tick, (int)expected->pose, (int)actual->pose);
        return false;
    }
    if (expected->flags != actual->flags) {
        snprintf(message, message_size,
            "tick %d field flags: expected %x, got %x (differing bits %x)",
            (int)tick, (unsigned)expected->flags, (unsigned)actual->flags,
            (unsigned)(expected->flags ^ actual->flags));
        return false;
    }
    return true;
}

static bool compare_sends(const Trace *trace, size_t *send_index,
    int32_t tick, const Capture *capture, char *message, size_t message_size)
{
    size_t expected_count = 0U;
    while (*send_index + expected_count < trace->send_count
        && trace->sends[*send_index + expected_count].n == tick) {
        expected_count++;
    }
    const PacketLine *expected = trace->sends + *send_index;
    *send_index += expected_count;
    if (capture->failed) {
        snprintf(message, message_size,
            "tick %d: out of memory capturing packets", (int)tick);
        return false;
    }
    const size_t common = expected_count < capture->count ? expected_count
                                                          : capture->count;
    for (size_t i = 0; i < common; i++) {
        const PacketLine *want = &expected[i];
        const PacketLine *got = &capture->items[i];
        if (want->packet_id != got->packet_id || want->size != got->size
            || (want->size > 0U
                && memcmp(want->payload, got->payload, want->size) != 0)) {
            char want_hex[112], got_hex[112];
            hex_preview(want->payload, want->size, want_hex, sizeof(want_hex));
            hex_preview(got->payload, got->size, got_hex, sizeof(got_hex));
            snprintf(message, message_size,
                "tick %d field send[%zu]: expected id 0x%02x %s, got id 0x%02x %s",
                (int)tick, i, (unsigned)want->packet_id, want_hex,
                (unsigned)got->packet_id, got_hex);
            return false;
        }
    }
    if (expected_count != capture->count) {
        snprintf(message, message_size,
            "tick %d field send count: expected %zu packets, got %zu",
            (int)tick, expected_count, capture->count);
        return false;
    }
    return true;
}

/* one clientbound packet to the player, then to its inventory (McSession order) */
static bool apply_both(McLocalPlayer *player, McInventory *inventory,
    int32_t packet_id, const unsigned char *payload, size_t size,
    McError *error)
{
    return mc_local_player_apply_packet(player, packet_id, payload, size, error)
        && mc_inventory_apply_packet(inventory, packet_id, payload, size,
            error);
}

static bool apply_setup(const Trace *trace, McWorld *world,
    McLocalPlayer *player, McInventory *inventory, char *message,
    size_t message_size)
{
    McError error;
    for (size_t i = 0; i < trace->setup_count; i++) {
        const SetupOp *op = &trace->setup[i];
        switch (op->kind) {
        case SETUP_FILL: {
            const int32_t x0 = op->ints[0] < op->ints[3] ? op->ints[0] : op->ints[3];
            const int32_t x1 = op->ints[0] < op->ints[3] ? op->ints[3] : op->ints[0];
            const int32_t y0 = op->ints[1] < op->ints[4] ? op->ints[1] : op->ints[4];
            const int32_t y1 = op->ints[1] < op->ints[4] ? op->ints[4] : op->ints[1];
            const int32_t z0 = op->ints[2] < op->ints[5] ? op->ints[2] : op->ints[5];
            const int32_t z1 = op->ints[2] < op->ints[5] ? op->ints[5] : op->ints[2];
            const long long volume = ((long long)x1 - x0 + 1)
                * ((long long)y1 - y0 + 1) * ((long long)z1 - z0 + 1);
            if (volume > TRACE_MAX_FILL_VOLUME) {
                snprintf(message, message_size, "line %d: fill too large",
                    op->line);
                return false;
            }
            for (int32_t y = y0; y <= y1; y++) {
                for (int32_t z = z0; z <= z1; z++) {
                    for (int32_t x = x0; x <= x1; x++) {
                        if (!mc_world_set_block(world, x, y, z, op->ints[6],
                                &error)) {
                            snprintf(message, message_size,
                                "line %d: fill rejected at %d %d %d (%s)",
                                op->line, (int)x, (int)y, (int)z,
                                mc_error_name(error.code));
                            return false;
                        }
                    }
                }
            }
            break;
        }
        case SETUP_BLOCK:
            if (!mc_world_set_block(world, op->ints[0], op->ints[1],
                    op->ints[2], op->ints[3], &error)) {
                snprintf(message, message_size, "line %d: block rejected (%s)",
                    op->line, mc_error_name(error.code));
                return false;
            }
            break;
        case SETUP_BORDER:
            mc_world_set_border(world, op->doubles[0], op->doubles[1],
                op->doubles[2]);
            break;
        case SETUP_GAMEMODE:
            mc_local_player_set_game_mode(player, op->ints[0]);
            break;
        case SETUP_ABILITIES:
            mc_local_player_set_abilities(player, (uint8_t)op->ints[0],
                op->floats[0], op->floats[1]);
            break;
        case SETUP_ATTRIBUTE:
            if (!mc_local_player_set_attribute_base(player, op->name,
                    op->doubles[0])) {
                snprintf(message, message_size,
                    "line %d: attribute %s rejected", op->line, op->name);
                return false;
            }
            break;
        case SETUP_EFFECT:
            if (!mc_local_player_add_effect(player, op->name, op->ints[0],
                    op->ints[1])) {
                snprintf(message, message_size, "line %d: effect %s rejected",
                    op->line, op->name);
                return false;
            }
            break;
        case SETUP_OPTION:
            if (!mc_local_player_set_option(player, op->name, op->ints[0])) {
                snprintf(message, message_size, "line %d: option %s rejected",
                    op->line, op->name);
                return false;
            }
            break;
        case SETUP_PACKET:
            if (!apply_both(player, inventory, op->ints[0], op->payload,
                    op->size, &error)) {
                snprintf(message, message_size,
                    "line %d: setup packet 0x%02x rejected (%s)", op->line,
                    (unsigned)op->ints[0], mc_error_name(error.code));
                return false;
            }
            break;
        case SETUP_SEQUENCE:
            mc_world_set_prediction_sequence(world, op->ints[0]);
            break;
        case SETUP_START:
            mc_local_player_reset(player, &op->start);
            break;
        }
    }
    return true;
}

/* Both oracles' player is entity 1; see the header comment. */
#define TRACE_PLAYER_ENTITY_ID 1
#define TRACE_LOGIN_PACKET_ID 50   /* 777 clientbound login (play) */

typedef struct {
    unsigned char bytes[128];
    size_t size;
} LoginBytes;

static void login_put(LoginBytes *out, const void *data, size_t size)
{
    if (out->size + size > sizeof(out->bytes)) return;
    memcpy(out->bytes + out->size, data, size);
    out->size += size;
}

static void login_u8(LoginBytes *out, unsigned value)
{
    const unsigned char byte = (unsigned char)value;
    login_put(out, &byte, 1U);
}

static void login_varint(LoginBytes *out, int32_t value)
{
    uint32_t bits = (uint32_t)value;
    do {
        unsigned char byte = (unsigned char)(bits & 0x7FU);
        bits >>= 7;
        if (bits != 0U) byte |= 0x80U;
        login_put(out, &byte, 1U);
    } while (bits != 0U);
}

static void login_string(LoginBytes *out, const char *text)
{
    const size_t length = strlen(text);
    login_varint(out, (int32_t)length);
    login_put(out, text, length);
}

/* ClientboundLoginPacket for the overworld, survival, with the given id */
static bool trace_login(McLocalPlayer *player, McInventory *inventory,
    int32_t entity_id, McError *error)
{
    LoginBytes body;
    memset(&body, 0, sizeof(body));
    const uint32_t id = (uint32_t)entity_id;
    const unsigned char id_bytes[4] = { (unsigned char)(id >> 24),
        (unsigned char)(id >> 16), (unsigned char)(id >> 8),
        (unsigned char)id };
    login_put(&body, id_bytes, sizeof(id_bytes));
    login_u8(&body, 0U);                       /* hardcore */
    login_varint(&body, 1);                    /* levels */
    login_string(&body, "minecraft:overworld");
    login_varint(&body, 20);                   /* max players */
    login_varint(&body, 10);                   /* chunk radius */
    login_varint(&body, 10);                   /* simulation distance */
    login_u8(&body, 0U);                       /* reduced debug info */
    login_u8(&body, 1U);                       /* show death screen */
    login_u8(&body, 0U);                       /* limited crafting */
    login_varint(&body, 0);                    /* dimension type */
    login_string(&body, "minecraft:overworld");
    static const unsigned char seed[8] = { 0 };
    login_put(&body, seed, sizeof(seed));
    login_varint(&body, 0);                    /* game mode */
    login_varint(&body, -1);                   /* previous game mode */
    login_u8(&body, 0U);                       /* debug */
    login_u8(&body, 1U);                       /* flat */
    login_u8(&body, 0U);                       /* no last death location */
    login_varint(&body, 0);                    /* portal cooldown */
    login_varint(&body, 63);                   /* sea level */
    login_u8(&body, 0U);                       /* online mode */
    login_u8(&body, 0U);                       /* enforces secure chat */
    return apply_both(player, inventory, TRACE_LOGIN_PACKET_ID, body.bytes,
        body.size, error);
}

static bool trace_replay(const Trace *trace, char *message,
    size_t message_size)
{
    McError error;
    bool ok = false;
    Capture capture;
    memset(&capture, 0, sizeof(capture));
    McLocalPlayer *player = NULL;
    McInventory *inventory = NULL;
    McWorld *world = mc_world_create(trace->min_y, trace->height, &error);
    if (world == NULL) {
        snprintf(message, message_size, "mc_world_create failed (%s)",
            mc_error_name(error.code));
        goto done;
    }
    player = mc_local_player_create(world, &error);
    if (player == NULL) {
        snprintf(message, message_size, "mc_local_player_create failed (%s)",
            mc_error_name(error.code));
        goto done;
    }
    inventory = mc_inventory_create(player, &error);
    if (inventory == NULL) {
        snprintf(message, message_size, "mc_inventory_create failed (%s)",
            mc_error_name(error.code));
        goto done;
    }
    if (!trace_login(player, inventory, TRACE_PLAYER_ENTITY_ID, &error)) {
        snprintf(message, message_size, "login as entity %d failed (%s)",
            TRACE_PLAYER_ENTITY_ID, mc_error_name(error.code));
        goto done;
    }
    if (!apply_setup(trace, world, player, inventory, message, message_size)) {
        goto done;
    }
    size_t state_index = 0U, server_index = 0U, send_index = 0U;
    for (size_t i = 0; i < trace->tick_count; i++) {
        const TickLine *tick = &trace->ticks[i];
        while (server_index < trace->server_count
            && trace->server[server_index].n == tick->n) {
            const PacketLine *packet = &trace->server[server_index++];
            if (!apply_both(player, inventory, packet->packet_id,
                    packet->payload, packet->size, &error)) {
                snprintf(message, message_size,
                    "tick %d: server packet 0x%02x (line %d) rejected (%s)",
                    (int)tick->n, (unsigned)packet->packet_id, packet->line,
                    mc_error_name(error.code));
                goto done;
            }
        }
        if (trace->source == 1) {
            if (!mc_local_player_tick_move(player, &tick->move, &error)) {
                snprintf(message, message_size,
                    "tick %d: mc_local_player_tick_move failed (%s)",
                    (int)tick->n, mc_error_name(error.code));
                goto done;
            }
        } else {
            capture_reset(&capture);
            if (!mc_local_player_tick(player, &tick->keys, capture_packet,
                    &capture, &error)) {
                snprintf(message, message_size,
                    "tick %d: mc_local_player_tick failed (%s)",
                    (int)tick->n, mc_error_name(error.code));
                goto done;
            }
        }
        if (state_index < trace->state_count
            && trace->states[state_index].n == tick->n) {
            McPlayerState actual;
            mc_local_player_state(player, &actual);
            if (!compare_state(&trace->states[state_index].state, &actual,
                    tick->n, message, message_size)) {
                goto done;
            }
            state_index++;
        }
        if (trace->source == 2 && !compare_sends(trace, &send_index, tick->n,
                &capture, message, message_size)) {
            goto done;
        }
    }
    ok = true;
done:
    capture_reset(&capture);
    free(capture.items);
    mc_inventory_destroy(inventory);
    mc_local_player_destroy(player);
    mc_world_destroy(world);
    return ok;
}

/* ---- parser self-test on inline traces ---- */

static char *duplicate(const char *text)
{
    const size_t length = strlen(text);
    char *copy = malloc(length + 1U);
    if (copy != NULL) memcpy(copy, text, length + 1U);
    return copy;
}

static int self_failures = 0;

static void self_check(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "FAIL trace parser self-test: %s\n", what);
        self_failures++;
    }
}

static bool parse_inline(const char *text, Trace *trace, char *message,
    size_t message_size)
{
    char *copy = duplicate(text);
    if (copy == NULL) return false;
    const bool ok = trace_parse(copy, trace, message, message_size);
    free(copy);
    return ok;
}

static const char self_test_o2[] =
    "mcphys 1\n"
    "# comment line\n"
    "scenario self_test_o2\n"
    "source o2\n"
    "protocol 777\n"
    "world -64 384\n"
    "fill -2 -1 -2 2 -1 2 1\r\n"
    "block 0 0 1 5474\n"
    "border 0000000000000000 0000000000000000 4059000000000000\n"
    "gamemode 1\n"
    "abilities 0x0d 3d4ccccd 3dcccccd\n"
    "attribute minecraft:gravity 3fb47ae147ae147b\n"
    "effect minecraft:speed 1 200\n"
    "option autoJump true\n"
    "option sprintWindow 7\n"
    "#@ inventory selected=0 (ignored annotation)\n"
    "#@ prediction-sequence 5\n"
    "#@ setup-packet 107 03  # set_held_slot\n"
    "start 3fe0000000000000 0000000000000000 bfe0000000000000 "
    "0000000000000000 bfb3ae7d566cf41f 0000000000000000 42b40000 c1200000 1\n"
    "server 1 46 0a0b0c   # trailing comment\n"
    "tick 1 keys 1010101 42b40000 00000000\n"
    "state 1 3fe0000000000000 0000000000000000 bfe0000000000000 "
    "0000000000000000 0000000000000000 0000000000000000 42b40000 00000000 "
    "0000000000000000 0 803\n"
    "send 1 29 ff00\n"
    "send 1 12 -\n"
    "#@ between 2 send 0 33  # accept_teleportation\n"
    "tick 2 keys 0000000 80000000 3f800000\n"
    "#@ use 2 1\n"
    "send 2 12\n"
    "end\n";

static const char self_test_o1[] =
    "mcphys 1\n"
    "scenario self_test_o1\n"
    "source o1\n"
    "protocol 777\n"
    "world 0 256\n"
    "start 0000000000000000 4050000000000000 0000000000000000 "
    "0000000000000000 0000000000000000 0000000000000000 00000000 00000000 0\n"
    "server 1 101 01000080ff\n"
    "tick 1 move 3f7ae148 00000000 1 0 1 c2b40000 3f000000\n"
    "state 1 0000000000000000 4050000000000000 0000000000000000 "
    "0000000000000000 bfb47ae147ae147b 0000000000000000 c2b40000 3f000000 "
    "0000000000000000 5 0\n"
    "end\n";

static void self_test(void)
{
    char message[256];
    Trace trace;
    bool ok = parse_inline(self_test_o2, &trace, message, sizeof(message));
    self_check(ok, ok ? "o2 parses" : message);
    if (ok) {
        self_check(strcmp(trace.scenario, "self_test_o2") == 0, "o2 scenario");
        self_check(trace.source == 2, "o2 source");
        self_check(trace.min_y == -64 && trace.height == 384, "o2 world");
        self_check(trace.setup_count == 12U, "o2 setup count");
        self_check(trace.setup[0].kind == SETUP_FILL
            && trace.setup[0].ints[0] == -2 && trace.setup[0].ints[4] == -1
            && trace.setup[0].ints[6] == 1, "o2 fill");
        self_check(trace.setup[1].kind == SETUP_BLOCK
            && trace.setup[1].ints[3] == 5474, "o2 block");
        self_check(trace.setup[2].kind == SETUP_BORDER
            && trace.setup[2].doubles[2] == 100.0, "o2 border size");
        self_check(trace.setup[4].kind == SETUP_ABILITIES
            && trace.setup[4].ints[0] == 0x0d
            && trace.setup[4].floats[0] == 0.05F
            && trace.setup[4].floats[1] == 0.1F, "o2 abilities");
        self_check(trace.setup[5].kind == SETUP_ATTRIBUTE
            && strcmp(trace.setup[5].name, "minecraft:gravity") == 0
            && trace.setup[5].doubles[0] == 0.08, "o2 attribute");
        self_check(trace.setup[6].kind == SETUP_EFFECT
            && trace.setup[6].ints[0] == 1 && trace.setup[6].ints[1] == 200,
            "o2 effect");
        self_check(trace.setup[7].kind == SETUP_OPTION
            && trace.setup[7].ints[0] == 1 && trace.setup[8].ints[0] == 7,
            "o2 options");
        self_check(trace.setup[9].kind == SETUP_SEQUENCE
            && trace.setup[9].ints[0] == 5, "o2 prediction sequence");
        self_check(trace.setup[10].kind == SETUP_PACKET
            && trace.setup[10].ints[0] == 107 && trace.setup[10].size == 1U
            && trace.setup[10].payload[0] == 0x03, "o2 setup packet");
        const McPlayerState *start = &trace.setup[11].start;
        self_check(trace.setup[11].kind == SETUP_START && start->x == 0.5
            && start->y == 0.0 && start->z == -0.5
            && double_bits(start->motion_y) == 0xbfb3ae7d566cf41fULL
            && start->yaw == 90.0F && start->pitch == -10.0F
            && start->flags == MC_PLAYER_FLAG_ON_GROUND
            && start->pose == MC_POSE_STANDING, "o2 start");
        self_check(trace.tick_count == 2U && trace.ticks[0].keys.forward
            && !trace.ticks[0].keys.backward && trace.ticks[0].keys.left
            && !trace.ticks[0].keys.right && trace.ticks[0].keys.jump
            && !trace.ticks[0].keys.shift && trace.ticks[0].keys.sprint
            && trace.ticks[0].keys.yaw == 90.0F, "o2 keys");
        self_check(double_bits((double)trace.ticks[1].keys.yaw) == double_bits(-0.0)
            && trace.ticks[1].keys.pitch == 1.0F, "o2 negative zero yaw");
        self_check(!trace.ticks[0].keys.use && trace.ticks[1].keys.use,
            "o2 #@ use holds the use key of its tick");
        self_check(trace.state_count == 1U && trace.states[0].state.x == 0.5
            && trace.states[0].state.flags == 0x803U, "o2 state");
        self_check(trace.server_count == 1U && trace.server[0].n == 1
            && trace.server[0].packet_id == 46 && trace.server[0].size == 3U
            && trace.server[0].payload[2] == 0x0c, "o2 server packet");
        self_check(trace.send_count == 4U && trace.sends[0].packet_id == 29
            && trace.sends[0].size == 2U && trace.sends[0].payload[0] == 0xff
            && trace.sends[1].size == 0U && trace.sends[2].n == 2
            && trace.sends[2].packet_id == 0 && trace.sends[2].size == 1U
            && trace.sends[2].payload[0] == 0x33 && trace.sends[3].n == 2
            && trace.sends[3].packet_id == 12 && trace.sends[3].size == 0U,
            "o2 sends with a #@ between packet first");
        trace_free(&trace);
    }
    ok = parse_inline(self_test_o1, &trace, message, sizeof(message));
    self_check(ok, ok ? "o1 parses" : message);
    if (ok) {
        self_check(trace.source == 1 && trace.setup_count == 1U
            && trace.setup[0].kind == SETUP_START
            && trace.setup[0].start.y == 64.0
            && trace.setup[0].start.flags == 0U
            && trace.setup[0].start.pose == MC_POSE_STANDING, "o1 start");
        self_check(trace.tick_count == 1U && trace.ticks[0].move.xxa == 0.98F
            && trace.ticks[0].move.jumping && !trace.ticks[0].move.sprinting
            && trace.ticks[0].move.shift_key_down
            && trace.ticks[0].move.yaw == -90.0F
            && trace.ticks[0].move.pitch == 0.5F, "o1 move");
        self_check(trace.state_count == 1U
            && trace.states[0].state.motion_y == -0.08
            && trace.states[0].state.pose == MC_POSE_CROUCHING, "o1 state");
        self_check(trace.server_count == 1U && trace.server[0].n == 1
            && trace.server[0].packet_id == 101 && trace.server[0].size == 5U,
            "o1 server packet");
        trace_free(&trace);
    }
    static const char *const rejected[] = {
        "mcphys 2\nend\n",
        "mcphys 1\nscenario a\nsource o1\nprotocol 777\nworld 0 256\n"
        "start 0000000000000000 0000000000000000 0000000000000000 "
        "0000000000000000 0000000000000000 0000000000000000 00000000 "
        "00000000 0\n",
        "mcphys 1\nscenario a\nsource o1\nprotocol 776\nworld 0 256\nend\n",
        "mcphys 1\nscenario a\nsource o1\nprotocol 777\nworld 0 256\n"
        "start 3FE0000000000000 0000000000000000 0000000000000000 "
        "0000000000000000 0000000000000000 0000000000000000 00000000 "
        "00000000 0\nend\n",
        "mcphys 1\nscenario a\nsource o1\nprotocol 777\nworld 0 256\n"
        "start 0000000000000000 0000000000000000 0000000000000000 "
        "0000000000000000 0000000000000000 0000000000000000 00000000 "
        "00000000 0\ntick 2 move 00000000 00000000 0 0 0 00000000 "
        "00000000\nend\n",
        "mcphys 1\nscenario a\nsource o1\nprotocol 777\nworld 0 256\n"
        "start 0000000000000000 0000000000000000 0000000000000000 "
        "0000000000000000 0000000000000000 0000000000000000 00000000 "
        "00000000 0\ntick 1 move 00000000 00000000 0 0 0 00000000 "
        "00000000\nsend 1 12 -\nend\n",
        "mcphys 1\nscenario a\nsource o2\nprotocol 777\nworld 0 256\n"
        "start 0000000000000000 0000000000000000 0000000000000000 "
        "0000000000000000 0000000000000000 0000000000000000 00000000 "
        "00000000 0\ntick 1 keys 10101 00000000 00000000\nend\n",
        "mcphys 1\nscenario a\nsource o2\nprotocol 777\nworld 0 256\n"
        "start 0000000000000000 0000000000000000 0000000000000000 "
        "0000000000000000 0000000000000000 0000000000000000 00000000 "
        "00000000 0\ntick 1 keys 0000000 00000000 00000000\n"
        "send 1 12 abc\nend\n",
        "mcphys 1\nscenario a\nsource o2\nprotocol 777\nworld 0 256\n"
        "start 0000000000000000 0000000000000000 0000000000000000 "
        "0000000000000000 0000000000000000 0000000000000000 00000000 "
        "00000000 0\ntick 1 keys 0000000 00000000 00000000\n"
        "fill 0 0 0 1 1 1 1\nend\n",
        "mcphys 1\nscenario a\nsource o2\nprotocol 777\nworld 0 256\n"
        "start 0000000000000000 0000000000000000 0000000000000000 "
        "0000000000000000 0000000000000000 0000000000000000 00000000 "
        "00000000 0\nserver 2 46 -\ntick 1 keys 0000000 00000000 "
        "00000000\nend\n",
        "mcphys 1\nscenario a\nsource o1\nprotocol 777\nworld 0 256\n"
        "start 0000000000000000 0000000000000000 0000000000000000 "
        "0000000000000000 0000000000000000 0000000000000000 00000000 "
        "00000000 0\nend\nend\n",
        "mcphys 1\nscenario a\nsource o1\nprotocol 777\nworld 0 256\n"
        "start 0000000000000000 0000000000000000 0000000000000000 "
        "0000000000000000 0000000000000000 0000000000000000 00000000 "
        "00000000 0\n#@ between 1 send 0 33\ntick 1 move 00000000 00000000 "
        "0 0 0 00000000 00000000\nend\n",
        "mcphys 1\nscenario a\nsource o2\nprotocol 777\nworld 0 256\n"
        "start 0000000000000000 0000000000000000 0000000000000000 "
        "0000000000000000 0000000000000000 0000000000000000 00000000 "
        "00000000 0\n#@ between 2 send 0 33\ntick 1 keys 0000000 00000000 "
        "00000000\nend\n",
        "mcphys 1\nscenario a\nsource o2\nprotocol 777\nworld 0 256\n"
        "start 0000000000000000 0000000000000000 0000000000000000 "
        "0000000000000000 0000000000000000 0000000000000000 00000000 "
        "00000000 0\n#@ use 1 1\ntick 1 keys 0000000 00000000 "
        "00000000\nend\n",
        "mcphys 1\nscenario a\nsource o1\nprotocol 777\nworld 0 256\n"
        "start 0000000000000000 0000000000000000 0000000000000000 "
        "0000000000000000 0000000000000000 0000000000000000 00000000 "
        "00000000 0\ntick 1 move 00000000 00000000 0 0 0 00000000 "
        "00000000\n#@ use 1 1\nend\n",
        "mcphys 1\nscenario a\nsource o2\nprotocol 777\nworld 0 256\n"
        "start 0000000000000000 0000000000000000 0000000000000000 "
        "0000000000000000 0000000000000000 0000000000000000 00000000 "
        "00000000 0\ntick 1 keys 0000000 00000000 00000000\n"
        "#@ setup-packet 107 03\nend\n",
        "mcphys 1\nscenario a\nsource o2\nprotocol 777\nworld 0 256\n"
        "#@ setup-packet 107 0\n"
        "start 0000000000000000 0000000000000000 0000000000000000 "
        "0000000000000000 0000000000000000 0000000000000000 00000000 "
        "00000000 0\nend\n",
        "mcphys 1\nscenario a\nsource o2\nprotocol 777\nworld 0 256\n"
        "#@ prediction-sequence x\n"
        "start 0000000000000000 0000000000000000 0000000000000000 "
        "0000000000000000 0000000000000000 0000000000000000 00000000 "
        "00000000 0\nend\n",
    };
    for (size_t i = 0; i < sizeof(rejected) / sizeof(rejected[0]); i++) {
        Trace bad;
        const bool parsed = parse_inline(rejected[i], &bad, message,
            sizeof(message));
        trace_free(&bad);
        if (parsed) {
            char what[64];
            snprintf(what, sizeof(what), "malformed trace %zu was accepted", i);
            self_check(false, what);
        }
    }

    /* Comparators: bit equality, first differing field reported. */
    McPlayerState expected_state, actual_state;
    memset(&expected_state, 0, sizeof(expected_state));
    expected_state.y = 64.0;
    expected_state.motion_y = -0.08;
    expected_state.flags = MC_PLAYER_FLAG_ON_GROUND;
    actual_state = expected_state;
    self_check(compare_state(&expected_state, &actual_state, 3, message,
        sizeof(message)), "equal states compare equal");
    actual_state.motion_y = -0.0784;
    actual_state.pitch = 1.0F;
    self_check(!compare_state(&expected_state, &actual_state, 3, message,
        sizeof(message)) && strstr(message, "tick 3 field motion_y") != NULL,
        "first differing state field reported");
    actual_state = expected_state;
    actual_state.yaw = -0.0F;
    self_check(!compare_state(&expected_state, &actual_state, 3, message,
        sizeof(message)) && strstr(message, "field yaw") != NULL,
        "signed zero differs");
    ok = parse_inline(self_test_o2, &trace, message, sizeof(message));
    if (ok) {
        Capture capture;
        memset(&capture, 0, sizeof(capture));
        const unsigned char move_payload[] = { 0xff, 0x00 };
        capture_packet(&capture, 29, move_payload, sizeof(move_payload));
        capture_packet(&capture, 12, NULL, 0U);
        size_t send_index = 0U;
        self_check(compare_sends(&trace, &send_index, 1, &capture, message,
            sizeof(message)) && send_index == 2U, "matching sends compare equal");
        capture_reset(&capture);
        send_index = 2U;
        self_check(!compare_sends(&trace, &send_index, 2, &capture, message,
            sizeof(message)) && strstr(message, "send count") != NULL,
            "missing send reported");
        capture_reset(&capture);
        capture_packet(&capture, 29, move_payload, 1U);
        capture_packet(&capture, 12, NULL, 0U);
        send_index = 0U;
        self_check(!compare_sends(&trace, &send_index, 1, &capture, message,
            sizeof(message)) && strstr(message, "field send[0]") != NULL,
            "differing send payload reported");
        capture_reset(&capture);
        free(capture.items);
        trace_free(&trace);
    } else {
        self_check(false, "o2 reparse");
    }
}

/* ---- fixture discovery ---- */

static int compare_names(const void *left, const void *right)
{
    const char *const *a = left;
    const char *const *b = right;
    return strcmp(*a, *b);
}

static char *read_file(const char *path, char *message, size_t message_size)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        snprintf(message, message_size, "cannot open %.400s", path);
        return NULL;
    }
    char *buffer = NULL;
    size_t length = 0U, capacity = 0U;
    for (;;) {
        if (!grow((void **)&buffer, &capacity, length + 1U, 1U)) break;
        const size_t got = fread(buffer + length, 1U, capacity - length - 1U,
            file);
        length += got;
        if (got == 0U || length > TRACE_MAX_FILE_SIZE) break;
    }
    const bool failed = buffer == NULL || ferror(file) != 0
        || length > TRACE_MAX_FILE_SIZE || memchr(buffer, '\0', length) != NULL;
    fclose(file);
    if (failed) {
        free(buffer);
        snprintf(message, message_size, "cannot read %.400s", path);
        return NULL;
    }
    buffer[length] = '\0';
    return buffer;
}

typedef struct {
    size_t run;
    size_t failed;
    size_t missing;                  /* fixture directories missing or empty */
} Totals;

static void run_directory(const char *root, const char *source,
    const char *filter, Totals *totals)
{
    char directory[1024];
    snprintf(directory, sizeof(directory), "%s/%s", root, source);
    DIR *handle = opendir(directory);
    if (handle == NULL) {
        fprintf(stderr, "FAIL %s: fixture directory missing\n", directory);
        totals->missing++;
        return;
    }
    char **names = NULL;
    size_t count = 0U, capacity = 0U;
    struct dirent *entry;
    while ((entry = readdir(handle)) != NULL) {
        const size_t length = strlen(entry->d_name);
        if (length <= 6U || strcmp(entry->d_name + length - 6U, ".trace") != 0) {
            continue;
        }
        if (!grow((void **)&names, &capacity, count, sizeof(*names))) break;
        names[count] = duplicate(entry->d_name);
        if (names[count] == NULL) break;
        count++;
    }
    closedir(handle);
    if (count == 0U) {
        fprintf(stderr, "FAIL %s: no .trace files\n", directory);
        totals->missing++;
    }
    if (count > 1U) qsort(names, count, sizeof(*names), compare_names);
    for (size_t i = 0; i < count; i++) {
        char stem[TRACE_NAME_SIZE];
        const size_t stem_length = strlen(names[i]) - 6U;
        char label[TRACE_NAME_SIZE + 8];
        if (stem_length >= sizeof(stem)) {
            fprintf(stderr, "FAIL %s/%s: file name too long\n", source, names[i]);
            totals->run++;
            totals->failed++;
            continue;
        }
        memcpy(stem, names[i], stem_length);
        stem[stem_length] = '\0';
        snprintf(label, sizeof(label), "%s/%s", source, stem);
        if (filter != NULL && strstr(label, filter) == NULL) continue;
        totals->run++;
        char path[1400];
        char message[512];
        snprintf(path, sizeof(path), "%s/%s", directory, names[i]);
        char *text = read_file(path, message, sizeof(message));
        Trace trace;
        memset(&trace, 0, sizeof(trace));
        bool ok = text != NULL && trace_parse(text, &trace, message,
            sizeof(message));
        if (ok && strcmp(trace.scenario, stem) != 0) {
            snprintf(message, sizeof(message),
                "scenario '%s' does not match the file name", trace.scenario);
            ok = false;
        }
        if (ok && trace.source != (strcmp(source, "o1") == 0 ? 1 : 2)) {
            snprintf(message, sizeof(message), "source does not match %s/",
                source);
            ok = false;
        }
        if (ok) ok = trace_replay(&trace, message, sizeof(message));
        if (!ok) {
            fprintf(stderr, "FAIL %s: %s\n", label, message);
            totals->failed++;
        }
        trace_free(&trace);
        free(text);
    }
    for (size_t i = 0; i < count; i++) free(names[i]);
    free(names);
}

int main(void)
{
    self_test();
    if (self_failures != 0) {
        fprintf(stderr, "FAIL physics traces (parser self-test)\n");
        return 1;
    }
    const char *root = getenv("MC_TRACE_DIR");
    if (root == NULL || root[0] == '\0') root = "tests/fixtures/physics";
    const char *filter = getenv("MC_TRACE_FILTER");
    if (filter != NULL && filter[0] == '\0') filter = NULL;
    Totals totals = { 0U, 0U, 0U };
    run_directory(root, "o1", filter, &totals);
    run_directory(root, "o2", filter, &totals);
    if (totals.missing != 0U || totals.run == 0U) {
        printf("FAIL physics traces (%zu fixture directories missing or empty, "
            "%zu traces replayed)\n", totals.missing, totals.run);
        return 1;
    }
    if (totals.failed != 0U) {
        printf("FAIL physics traces (%zu of %zu failed)\n", totals.failed,
            totals.run);
        return 1;
    }
    /* MC_TRACE_EXPECT=<n>: the Makefile's count of committed traces */
    const char *expect = getenv("MC_TRACE_EXPECT");
    if (expect != NULL && expect[0] != '\0') {
        char *end = NULL;
        const unsigned long long expected = strtoull(expect, &end, 10);
        if (end == expect || *end != '\0' || expected != (unsigned long long)totals.run) {
            printf("FAIL physics traces (%zu replayed, MC_TRACE_EXPECT=%s)\n",
                totals.run, expect);
            return 1;
        }
    }
    printf("PASS physics traces (%zu)\n", totals.run);
    return 0;
}

#endif /* MC_MEDIUM_AVAILABLE */
