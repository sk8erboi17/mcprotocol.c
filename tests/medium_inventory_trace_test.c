/* Inventory trace replay (trace format "mcinv 1").
 *
 * Traces live in tests/fixtures/inventory/oracle (Mojang menus run
 * headless) and tests/fixtures/inventory/client (the real 26.3 client), one
 * <scenario>.trace file each; the format is specified in
 * docs/superpowers/plans/2026-12-08-medium-inventory-light.md. Each trace
 * is parsed completely, then replayed against the public inventory API:
 * setup lines build the world, player and inventory state, action lines
 * call the mc_inventory_* function they name with the serverbound packets
 * captured through McPacketOutFn, and the lines after an action state what
 * must hold afterwards (packets sent, slots, carried stack, state id). The
 * first mismatch of a trace is reported and the trace counts as failed.
 *
 * Packets compare byte for byte, except container_click: the HashedPatchMap
 * of every HashedStack in it is compared with its added entries and
 * removed types sorted by component type id, because vanilla writes them
 * from an IdentityHashMap / identity set (any order is valid). changedSlots
 * keeps its order (Int2ObjectOpenHashMap iteration is deterministic).
 *
 * MC_TRACE_FILTER=<substring> limits the scenarios run (matched against
 * "<source>/<scenario>"); MC_TRACE_DIR overrides tests/fixtures/inventory.
 * A missing or empty oracle/ or client/ directory fails, and so does a run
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
    puts("SKIP inventory traces (MEDIUM unavailable on this target)");
    return 0;
}

#else

#define TRACE_MAX_TOKENS 16
#define TRACE_MAX_FILE_SIZE (64U * 1024U * 1024U)
#define TRACE_NAME_SIZE 128
#define CONTAINER_CLICK_ID 18
#define HASHED_PATCH_MAX 256U
#define CHANGED_SLOTS_MAX 128U

/* ---- byte helpers ---- */

typedef struct {
    unsigned char *data;
    size_t size, capacity;
    bool failed;
} Buf;

static bool grow(void **items, size_t *capacity, size_t count, size_t size)
{
    if (count < *capacity) return true;
    size_t next = *capacity == 0U ? 16U : *capacity * 2U;
    while (next <= count) next *= 2U;
    if (next > SIZE_MAX / size) return false;
    void *grown = realloc(*items, next * size);
    if (grown == NULL) return false;
    *items = grown;
    *capacity = next;
    return true;
}

static void buf_bytes(Buf *buf, const unsigned char *data, size_t size)
{
    if (buf->failed || size == 0U) return;
    if (!grow((void **)&buf->data, &buf->capacity, buf->size + size, 1U)) {
        buf->failed = true;
        return;
    }
    memcpy(buf->data + buf->size, data, size);
    buf->size += size;
}

static void buf_u8(Buf *buf, unsigned value)
{
    const unsigned char byte = (unsigned char)value;
    buf_bytes(buf, &byte, 1U);
}

static void buf_varint(Buf *buf, int32_t value)
{
    uint32_t bits = (uint32_t)value;
    do {
        unsigned byte = bits & 0x7FU;
        bits >>= 7;
        if (bits != 0U) byte |= 0x80U;
        buf_u8(buf, byte);
    } while (bits != 0U);
}

static void buf_i16(Buf *buf, int32_t value)
{
    const uint16_t bits = (uint16_t)(int16_t)value;
    buf_u8(buf, (unsigned)(bits >> 8));
    buf_u8(buf, (unsigned)(bits & 0xFFU));
}

typedef struct {
    const unsigned char *data;
    size_t size, offset;
    bool failed;
} Cursor;

static unsigned cursor_u8(Cursor *cursor)
{
    if (cursor->failed || cursor->offset >= cursor->size) {
        cursor->failed = true;
        return 0U;
    }
    return cursor->data[cursor->offset++];
}

static int32_t cursor_varint(Cursor *cursor)
{
    uint32_t value = 0U;
    for (unsigned shift = 0U; shift < 35U; shift += 7U) {
        const unsigned byte = cursor_u8(cursor);
        if (cursor->failed) return 0;
        value |= (uint32_t)(byte & 0x7FU) << shift;
        if ((byte & 0x80U) == 0U) return (int32_t)value;
    }
    cursor->failed = true;
    return 0;
}

static void cursor_copy(Cursor *cursor, size_t size, Buf *out)
{
    if (cursor->failed || cursor->size - cursor->offset < size) {
        cursor->failed = true;
        return;
    }
    buf_bytes(out, cursor->data + cursor->offset, size);
    cursor->offset += size;
}

/* ---- container_click canonical form ---- */

typedef struct {
    int32_t type;
    unsigned char hash[4];
} HashEntry;

static int compare_hash_entries(const void *left, const void *right)
{
    const HashEntry *a = left;
    const HashEntry *b = right;
    return a->type < b->type ? -1 : a->type > b->type ? 1 : 0;
}

static int compare_ints(const void *left, const void *right)
{
    const int32_t *a = left;
    const int32_t *b = right;
    return *a < *b ? -1 : *a > *b ? 1 : 0;
}

/* HashedStack: optional(item varint, count varint, added map, removed set) */
static void canonical_hashed_stack(Cursor *cursor, Buf *out)
{
    const unsigned present = cursor_u8(cursor);
    if (cursor->failed || present > 1U) {
        cursor->failed = true;
        return;
    }
    buf_u8(out, present);
    if (present == 0U) return;
    buf_varint(out, cursor_varint(cursor));
    buf_varint(out, cursor_varint(cursor));
    const int32_t added = cursor_varint(cursor);
    if (cursor->failed || added < 0 || (uint32_t)added > HASHED_PATCH_MAX) {
        cursor->failed = true;
        return;
    }
    HashEntry entries[HASHED_PATCH_MAX];
    for (int32_t i = 0; i < added; i++) {
        entries[i].type = cursor_varint(cursor);
        for (size_t b = 0; b < 4U; b++) {
            entries[i].hash[b] = (unsigned char)cursor_u8(cursor);
        }
    }
    const int32_t removed = cursor_varint(cursor);
    if (cursor->failed || removed < 0 || (uint32_t)removed > HASHED_PATCH_MAX) {
        cursor->failed = true;
        return;
    }
    int32_t types[HASHED_PATCH_MAX];
    for (int32_t i = 0; i < removed; i++) types[i] = cursor_varint(cursor);
    if (cursor->failed) return;
    qsort(entries, (size_t)added, sizeof(entries[0]), compare_hash_entries);
    qsort(types, (size_t)removed, sizeof(types[0]), compare_ints);
    buf_varint(out, added);
    for (int32_t i = 0; i < added; i++) {
        buf_varint(out, entries[i].type);
        buf_bytes(out, entries[i].hash, 4U);
    }
    buf_varint(out, removed);
    for (int32_t i = 0; i < removed; i++) buf_varint(out, types[i]);
}

/* ServerboundContainerClickPacket: container id, state id, slot (short),
 * button (byte), ContainerInput, changedSlots (short -> HashedStack),
 * carried HashedStack. Writes the canonical bytes; false if malformed. */
static bool canonical_container_click(const unsigned char *data, size_t size,
    Buf *out)
{
    Cursor cursor = { data, size, 0U, false };
    buf_varint(out, cursor_varint(&cursor));
    buf_varint(out, cursor_varint(&cursor));
    cursor_copy(&cursor, 3U, out);
    buf_varint(out, cursor_varint(&cursor));
    const int32_t changed = cursor_varint(&cursor);
    if (cursor.failed || changed < 0 || (uint32_t)changed > CHANGED_SLOTS_MAX) {
        return false;
    }
    buf_varint(out, changed);
    for (int32_t i = 0; i < changed && !cursor.failed; i++) {
        cursor_copy(&cursor, 2U, out);
        canonical_hashed_stack(&cursor, out);
    }
    canonical_hashed_stack(&cursor, out);
    return !cursor.failed && cursor.offset == cursor.size && !out->failed;
}

/* ---- trace model ---- */

typedef enum {
    /* setup only */
    OP_WORLD, OP_PLAYER, OP_BLOCK, OP_BEGIN,
    /* setup or steps */
    OP_GAMEMODE, OP_ABILITIES, OP_PACKET, OP_CPACKET, OP_INV, OP_OPEN,
    OP_SLOT, OP_CURSOR, OP_DATA, OP_HELD,
    /* actions */
    OP_TICK, OP_CLICK, OP_BUTTON, OP_CLOSE, OP_TRADE, OP_RENAME, OP_BEACON,
    OP_SLOT_STATE, OP_HOTBAR, OP_SWAP_OFFHAND, OP_DROP, OP_USE, OP_RELEASE,
    OP_PICK_BLOCK, OP_PICK_ENTITY, OP_CREATIVE,
    /* expectations */
    OP_SEND, OP_RESULT, OP_EXPECT_ITEM, OP_EXPECT_SLOT, OP_EXPECT_CARRIED,
    OP_EXPECT_MENU, OP_EXPECT_SELECTED, OP_EXPECT_DATA, OP_EXPECT_HASH,
    OP_END
} OpKind;

typedef enum { WHERE_SETUP, WHERE_BOTH, WHERE_ACTION, WHERE_EXPECT } OpWhere;

/* Token patterns: i int32, x flag byte (decimal or 0x hex), b 0/1,
 * d double bits (16 hex digits), f float bits (8 hex digits), h hex bytes
 * or '-', s stack (item id, count, patch hex or '-'). */
typedef struct {
    const char *name;
    OpKind kind;
    OpWhere where;
    const char *pattern;
} OpSpec;

static const OpSpec op_specs[] = {
    { "world", OP_WORLD, WHERE_SETUP, "ii" },
    { "player", OP_PLAYER, WHERE_SETUP, "dddff" },
    { "block", OP_BLOCK, WHERE_SETUP, "iiii" },
    { "begin", OP_BEGIN, WHERE_SETUP, "" },
    { "gamemode", OP_GAMEMODE, WHERE_BOTH, "i" },
    { "abilities", OP_ABILITIES, WHERE_BOTH, "xff" },
    { "packet", OP_PACKET, WHERE_BOTH, "ih" },
    { "cpacket", OP_CPACKET, WHERE_BOTH, "ih" },
    { "inv", OP_INV, WHERE_BOTH, "is" },
    { "open", OP_OPEN, WHERE_BOTH, "ii" },
    { "slot", OP_SLOT, WHERE_BOTH, "iiis" },
    { "cursor", OP_CURSOR, WHERE_BOTH, "s" },
    { "data", OP_DATA, WHERE_BOTH, "iii" },
    { "held", OP_HELD, WHERE_BOTH, "i" },
    { "tick", OP_TICK, WHERE_ACTION, "" },
    { "click", OP_CLICK, WHERE_ACTION, "iiii" },
    { "button", OP_BUTTON, WHERE_ACTION, "ii" },
    { "close", OP_CLOSE, WHERE_ACTION, "" },
    { "trade", OP_TRADE, WHERE_ACTION, "i" },
    { "rename", OP_RENAME, WHERE_ACTION, "h" },
    { "beacon", OP_BEACON, WHERE_ACTION, "ii" },
    { "slot_state", OP_SLOT_STATE, WHERE_ACTION, "ib" },
    { "hotbar", OP_HOTBAR, WHERE_ACTION, "i" },
    { "swap_offhand", OP_SWAP_OFFHAND, WHERE_ACTION, "" },
    { "drop", OP_DROP, WHERE_ACTION, "b" },
    { "use", OP_USE, WHERE_ACTION, "" },
    { "release", OP_RELEASE, WHERE_ACTION, "" },
    { "pick_block", OP_PICK_BLOCK, WHERE_ACTION, "iiib" },
    { "pick_entity", OP_PICK_ENTITY, WHERE_ACTION, "ib" },
    { "creative", OP_CREATIVE, WHERE_ACTION, "is" },
    { "send", OP_SEND, WHERE_EXPECT, "ih" },
    { "result", OP_RESULT, WHERE_EXPECT, "b" },
    { "expect_item", OP_EXPECT_ITEM, WHERE_EXPECT, "is" },
    { "expect_slot", OP_EXPECT_SLOT, WHERE_EXPECT, "iis" },
    { "expect_carried", OP_EXPECT_CARRIED, WHERE_EXPECT, "s" },
    { "expect_menu", OP_EXPECT_MENU, WHERE_EXPECT, "iii" },
    { "expect_selected", OP_EXPECT_SELECTED, WHERE_EXPECT, "i" },
    { "expect_data", OP_EXPECT_DATA, WHERE_EXPECT, "ii" },
    { "expect_hash", OP_EXPECT_HASH, WHERE_EXPECT, "ihi" },
    { "end", OP_END, WHERE_EXPECT, "" },
};

typedef struct {
    int32_t item_id, count;
    unsigned char *patch;
    size_t patch_size;
} StackSpec;

typedef struct {
    OpKind kind;
    int line;
    int32_t ints[6];
    size_t int_count;
    double doubles[3];
    size_t double_count;
    float floats[4];
    size_t float_count;
    bool flag;
    StackSpec stack;
    unsigned char *bytes;
    size_t size;
} Op;

typedef struct {
    char scenario[TRACE_NAME_SIZE];
    char source[TRACE_NAME_SIZE];
    int32_t min_y, height;
    bool has_sequence;               /* "#@ prediction-sequence n" in the setup */
    int32_t sequence;
    Op *ops;
    size_t count, capacity;
} Trace;

static void trace_free(Trace *trace)
{
    for (size_t i = 0; i < trace->count; i++) {
        free(trace->ops[i].bytes);
        free(trace->ops[i].stack.patch);
    }
    free(trace->ops);
    memset(trace, 0, sizeof(*trace));
}

/* ---- parsing ---- */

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

static bool parse_flag_byte(const char *text, int32_t *out)
{
    uint32_t value = 0U;
    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        const size_t length = strlen(text + 2);
        if (length == 0U || length > 2U) return false;
        for (size_t i = 0; i < length; i++) {
            const int digit = hex_digit(text[2 + i], false);
            if (digit < 0) return false;
            value = (value << 4) | (uint32_t)digit;
        }
    } else {
        int32_t decimal;
        if (!parse_i32(text, &decimal) || decimal < 0 || decimal > 0xFF) {
            return false;
        }
        value = (uint32_t)decimal;
    }
    *out = (int32_t)value;
    return true;
}

static bool parse_bool01(const char *text, bool *out)
{
    if (strcmp(text, "0") == 0 || strcmp(text, "1") == 0) {
        *out = text[0] == '1';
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
        while (*cursor == ' ' || *cursor == '\t' || *cursor == '\r') cursor++;
        if (*cursor == '\0' || *cursor == '#') break;
        if (count == TRACE_MAX_TOKENS) return TRACE_MAX_TOKENS + 1U;
        tokens[count++] = cursor;
        while (*cursor != '\0' && *cursor != ' ' && *cursor != '\t'
            && *cursor != '\r') {
            cursor++;
        }
        if (*cursor != '\0') *cursor++ = '\0';
    }
    return count;
}

static bool parse_error(char *message, size_t message_size, int line,
    const char *what)
{
    snprintf(message, message_size, "line %d: %s", line, what);
    return false;
}

static size_t pattern_tokens(const char *pattern)
{
    size_t count = 0U;
    for (const char *p = pattern; *p != '\0'; p++) count += *p == 's' ? 3U : 1U;
    return count;
}

/* fills op from the tokens after the op name; false on a malformed value */
static bool parse_operands(const OpSpec *spec, char **tokens, Op *op,
    const char **what)
{
    size_t t = 0U;
    for (const char *p = spec->pattern; *p != '\0'; p++) {
        switch (*p) {
        case 'i':
            if (!parse_i32(tokens[t++], &op->ints[op->int_count++])) {
                *what = "bad integer";
                return false;
            }
            break;
        case 'x':
            if (!parse_flag_byte(tokens[t++], &op->ints[op->int_count++])) {
                *what = "bad flag byte";
                return false;
            }
            break;
        case 'b':
            if (!parse_bool01(tokens[t++], &op->flag)) {
                *what = "expected 0 or 1";
                return false;
            }
            break;
        case 'd':
            if (!parse_double_bits(tokens[t++],
                    &op->doubles[op->double_count++])) {
                *what = "bad double bits (16 lowercase hex digits)";
                return false;
            }
            break;
        case 'f':
            if (!parse_float_bits(tokens[t++], &op->floats[op->float_count++])) {
                *what = "bad float bits (8 lowercase hex digits)";
                return false;
            }
            break;
        case 'h':
            if (!parse_payload(tokens[t++], &op->bytes, &op->size)) {
                *what = "bad hex bytes";
                return false;
            }
            break;
        case 's':
            if (!parse_i32(tokens[t], &op->stack.item_id)
                || !parse_i32(tokens[t + 1U], &op->stack.count)
                || op->stack.item_id < 0
                || !parse_payload(tokens[t + 2U], &op->stack.patch,
                    &op->stack.patch_size)) {
                *what = "bad stack (item count patch)";
                return false;
            }
            if (op->stack.patch_size == 2U && op->stack.patch[0] == 0U
                && op->stack.patch[1] == 0U) {
                *what = "an empty patch is written '-'";
                return false;
            }
            if ((op->stack.item_id == 0 || op->stack.count <= 0)
                && (op->stack.item_id != 0 || op->stack.count != 0
                    || op->stack.patch_size != 0U)) {
                *what = "the empty stack is written 0 0 -";
                return false;
            }
            t += 3U;
            break;
        default:
            *what = "internal pattern error";
            return false;
        }
    }
    return true;
}

typedef enum { PHASE_HEADER, PHASE_SETUP, PHASE_STEPS, PHASE_END } ParsePhase;

static bool trace_parse(char *text, Trace *trace, char *message,
    size_t message_size)
{
    memset(trace, 0, sizeof(*trace));
    trace->min_y = -64;
    trace->height = 384;
    ParsePhase phase = PHASE_HEADER;
    int header_lines = 0;
    bool any_setup = false;
    int line_number = 0;
    char *line = text;
    while (line != NULL) {
        char *next = strchr(line, '\n');
        if (next != NULL) *next++ = '\0';
        line_number++;
        /* the recorder's setup annotation "#@ prediction-sequence <n>" (the
         * recording client level's BlockStatePredictionHandler sequence) */
        static const char sequence_annotation[] = "#@ prediction-sequence ";
        if (strncmp(line, sequence_annotation, sizeof(sequence_annotation) - 1U)
            == 0) {
            char *value = line + sizeof(sequence_annotation) - 1U;
            char *space = strpbrk(value, " \t\r#");
            if (space != NULL) *space = '\0';
            if (phase != PHASE_SETUP || trace->has_sequence
                || !parse_i32(value, &trace->sequence)) {
                return parse_error(message, message_size, line_number,
                    "bad '#@ prediction-sequence <n>' (one, in the setup)");
            }
            trace->has_sequence = true;
            line = next;
            continue;
        }
        char *tokens[TRACE_MAX_TOKENS];
        const size_t count = tokenize(line, tokens);
        line = next;
        if (count == 0U) continue;
        if (count > TRACE_MAX_TOKENS) {
            return parse_error(message, message_size, line_number,
                "too many tokens");
        }
        if (phase == PHASE_END) {
            return parse_error(message, message_size, line_number,
                "content after end");
        }
        if (phase == PHASE_HEADER) {
            if (header_lines == 0) {
                if (count != 2U || strcmp(tokens[0], "mcinv") != 0
                    || strcmp(tokens[1], "1") != 0) {
                    return parse_error(message, message_size, line_number,
                        "expected 'mcinv 1'");
                }
            } else if (header_lines == 1) {
                if (count != 2U || strcmp(tokens[0], "scenario") != 0
                    || !copy_name(trace->scenario, tokens[1])) {
                    return parse_error(message, message_size, line_number,
                        "expected 'scenario <name>'");
                }
            } else {
                if (count != 2U || strcmp(tokens[0], "source") != 0
                    || (strcmp(tokens[1], "oracle") != 0
                        && strcmp(tokens[1], "client") != 0)) {
                    return parse_error(message, message_size, line_number,
                        "expected 'source oracle|client'");
                }
                copy_name(trace->source, tokens[1]);
                phase = PHASE_SETUP;
            }
            header_lines++;
            continue;
        }
        const OpSpec *spec = NULL;
        for (size_t i = 0; i < sizeof(op_specs) / sizeof(op_specs[0]); i++) {
            if (strcmp(tokens[0], op_specs[i].name) == 0) {
                spec = &op_specs[i];
                break;
            }
        }
        if (spec == NULL) {
            return parse_error(message, message_size, line_number,
                "unknown directive");
        }
        if (phase == PHASE_SETUP && (spec->where == WHERE_ACTION
                || spec->where == WHERE_EXPECT)) {
            return parse_error(message, message_size, line_number,
                "action or expectation before begin");
        }
        if (phase == PHASE_STEPS && spec->where == WHERE_SETUP) {
            return parse_error(message, message_size, line_number,
                "setup directive after begin");
        }
        if (count - 1U != pattern_tokens(spec->pattern)) {
            return parse_error(message, message_size, line_number,
                "wrong number of operands");
        }
        if (spec->kind == OP_WORLD && any_setup) {
            return parse_error(message, message_size, line_number,
                "world must be the first setup directive");
        }
        if (!grow((void **)&trace->ops, &trace->capacity, trace->count,
                sizeof(*trace->ops))) {
            return parse_error(message, message_size, line_number,
                "out of memory");
        }
        Op *op = &trace->ops[trace->count++];
        memset(op, 0, sizeof(*op));
        op->kind = spec->kind;
        op->line = line_number;
        const char *what = NULL;
        if (!parse_operands(spec, tokens + 1, op, &what)) {
            return parse_error(message, message_size, line_number, what);
        }
        if (spec->kind == OP_SEND && op->ints[0] == CONTAINER_CLICK_ID) {
            Buf canonical = { NULL, 0U, 0U, false };
            const bool ok = canonical_container_click(op->bytes, op->size,
                &canonical);
            free(canonical.data);
            if (!ok) {
                return parse_error(message, message_size, line_number,
                    "malformed container_click payload");
            }
        }
        if (spec->kind == OP_WORLD) {
            trace->min_y = op->ints[0];
            trace->height = op->ints[1];
        }
        any_setup = true;
        if (spec->kind == OP_BEGIN) phase = PHASE_STEPS;
        if (spec->kind == OP_END) phase = PHASE_END;
    }
    if (phase != PHASE_END) {
        return parse_error(message, message_size, line_number,
            phase == PHASE_STEPS ? "missing end" : "missing begin");
    }
    return true;
}

/* ---- replay ---- */

typedef struct {
    int32_t packet_id;
    unsigned char *payload;
    size_t size;
} Packet;

typedef struct {
    Packet *items;
    size_t count, capacity;
    bool failed;
} Capture;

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
    Packet *packet = &capture->items[capture->count];
    packet->packet_id = packet_id;
    packet->size = size;
    packet->payload = NULL;
    if (size != 0U) {
        packet->payload = malloc(size);
        if (packet->payload == NULL) {
            capture->failed = true;
            return;
        }
        memcpy(packet->payload, payload, size);
    }
    capture->count++;
}

static void capture_reset(Capture *capture)
{
    for (size_t i = 0; i < capture->count; i++) free(capture->items[i].payload);
    capture->count = 0U;
    capture->failed = false;
}

static void hex_preview(const unsigned char *data, size_t size, char *out,
    size_t out_size)
{
    size_t used = 0U;
    out[0] = '\0';
    for (size_t i = 0; i < size && used + 3U < out_size; i++) {
        if (i == 48U) {
            snprintf(out + used, out_size - used, "...");
            return;
        }
        used += (size_t)snprintf(out + used, out_size - used, "%02x", data[i]);
    }
    if (size == 0U) snprintf(out, out_size, "-");
}

static bool mismatch(char *message, size_t message_size, int line,
    const char *what)
{
    snprintf(message, message_size, "line %d: %s", line, what);
    return false;
}

static void encode_stack(Buf *buf, const StackSpec *stack)
{
    if (stack->item_id == 0 || stack->count <= 0) {
        buf_varint(buf, 0);
        return;
    }
    buf_varint(buf, stack->count);
    buf_varint(buf, stack->item_id);
    if (stack->patch_size == 0U) {
        buf_u8(buf, 0U);
        buf_u8(buf, 0U);
    } else {
        buf_bytes(buf, stack->patch, stack->patch_size);
    }
}

/* compares an actual stack with the expected one: same item, count and
 * patch bytes (an empty patch is NULL/0 on both sides) */
static bool stack_equals(const McItemStack *actual, const StackSpec *expected,
    char *detail, size_t detail_size)
{
    const bool expected_empty = expected->item_id == 0 || expected->count <= 0;
    if (actual == NULL) {
        snprintf(detail, detail_size, "slot does not exist");
        return false;
    }
    if (expected_empty || mc_item_stack_is_empty(actual)) {
        if (expected_empty && mc_item_stack_is_empty(actual)) return true;
        snprintf(detail, detail_size, "expected %d x%d, got %d x%d",
            (int)expected->item_id, (int)expected->count, (int)actual->item_id,
            (int)actual->count);
        return false;
    }
    if (actual->item_id != expected->item_id || actual->count != expected->count
        || actual->components_size != expected->patch_size
        || (expected->patch_size != 0U && memcmp(actual->components,
            expected->patch, expected->patch_size) != 0)) {
        char want[128], got[128];
        hex_preview(expected->patch, expected->patch_size, want, sizeof(want));
        hex_preview(actual->components, actual->components_size, got,
            sizeof(got));
        snprintf(detail, detail_size, "expected %d x%d [%s], got %d x%d [%s]",
            (int)expected->item_id, (int)expected->count, want,
            (int)actual->item_id, (int)actual->count, got);
        return false;
    }
    return true;
}

typedef struct {
    McWorld *world;
    McLocalPlayer *player;
    McInventory *inventory;
    Capture capture;
    size_t consumed;                 /* captured packets matched by send lines */
    bool action_pending;             /* an action ran and its result was not checked */
    bool action_ok;
    int action_line;
    McErrorCode action_error;
} Replay;

static bool apply_packet(Replay *replay, int32_t packet_id,
    const unsigned char *payload, size_t size, int line, char *message,
    size_t message_size)
{
    McError error;
    if (!mc_local_player_apply_packet(replay->player, packet_id, payload, size,
            &error)) {
        char what[160];
        snprintf(what, sizeof(what), "player rejected packet %d (%s)",
            (int)packet_id, mc_error_name(error.code));
        return mismatch(message, message_size, line, what);
    }
    if (!mc_inventory_apply_packet(replay->inventory, packet_id, payload, size,
            &error)) {
        char what[160];
        snprintf(what, sizeof(what), "inventory rejected packet %d (%s)",
            (int)packet_id, mc_error_name(error.code));
        return mismatch(message, message_size, line, what);
    }
    return true;
}

static bool apply_built_packet(Replay *replay, int32_t packet_id, Buf *buf,
    int line, char *message, size_t message_size)
{
    bool ok = !buf->failed;
    if (!ok) {
        mismatch(message, message_size, line, "out of memory");
    } else {
        ok = apply_packet(replay, packet_id, buf->data, buf->size, line,
            message, message_size);
    }
    free(buf->data);
    return ok;
}

/* the previous action: every packet it sent was expected, and it returned
 * what the trace says (true unless a result line says 0) */
static bool settle_action(Replay *replay, int line, char *message,
    size_t message_size)
{
    if (replay->capture.failed) {
        return mismatch(message, message_size, replay->action_line,
            "out of memory capturing packets");
    }
    if (replay->consumed < replay->capture.count) {
        const Packet *extra = &replay->capture.items[replay->consumed];
        char bytes[128], what[256];
        hex_preview(extra->payload, extra->size, bytes, sizeof(bytes));
        snprintf(what, sizeof(what),
            "unexpected packet %d [%s] after the action at line %d",
            (int)extra->packet_id, bytes, replay->action_line);
        return mismatch(message, message_size, line, what);
    }
    if (replay->action_pending && !replay->action_ok) {
        char what[160];
        snprintf(what, sizeof(what), "action failed (%s)",
            mc_error_name(replay->action_error));
        return mismatch(message, message_size, replay->action_line, what);
    }
    replay->action_pending = false;
    capture_reset(&replay->capture);
    replay->consumed = 0U;
    return true;
}

static bool compare_send(Replay *replay, const Op *op, char *message,
    size_t message_size)
{
    if (replay->consumed >= replay->capture.count) {
        char what[96];
        snprintf(what, sizeof(what), "expected packet %d was not sent",
            (int)op->ints[0]);
        return mismatch(message, message_size, op->line, what);
    }
    const Packet *actual = &replay->capture.items[replay->consumed++];
    bool same = actual->packet_id == op->ints[0];
    if (same && op->ints[0] == CONTAINER_CLICK_ID) {
        Buf want = { NULL, 0U, 0U, false }, got = { NULL, 0U, 0U, false };
        const bool ok_want = canonical_container_click(op->bytes, op->size,
            &want);
        const bool ok_got = canonical_container_click(actual->payload,
            actual->size, &got);
        same = ok_want && ok_got && want.size == got.size
            && (want.size == 0U || memcmp(want.data, got.data, want.size) == 0);
        free(want.data);
        free(got.data);
    } else if (same) {
        same = actual->size == op->size
            && (op->size == 0U || memcmp(actual->payload, op->bytes, op->size)
                == 0);
    }
    if (!same) {
        char want[128], got[128], what[320];
        hex_preview(op->bytes, op->size, want, sizeof(want));
        hex_preview(actual->payload, actual->size, got, sizeof(got));
        snprintf(what, sizeof(what), "expected packet %d [%s], got %d [%s]",
            (int)op->ints[0], want, (int)actual->packet_id, got);
        return mismatch(message, message_size, op->line, what);
    }
    return true;
}

static bool run_action(Replay *replay, const Op *op, McError *error)
{
    McInventory *inventory = replay->inventory;
    void *capture = &replay->capture;
    McItemStack stack;
    bool ok = false;
    switch (op->kind) {
    case OP_TICK:
        return mc_inventory_tick(inventory, capture_packet, capture, error);
    case OP_CLICK:
        return mc_inventory_click(inventory, op->ints[0], op->ints[1],
            op->ints[2], op->ints[3], capture_packet, capture, error);
    case OP_BUTTON:
        return mc_inventory_click_button(inventory, op->ints[0], op->ints[1],
            capture_packet, capture, error);
    case OP_CLOSE:
        return mc_inventory_close(inventory, capture_packet, capture, error);
    case OP_TRADE:
        return mc_inventory_select_trade(inventory, op->ints[0],
            capture_packet, capture, error);
    case OP_RENAME: {
        char *name = calloc(op->size + 1U, 1U);
        if (name == NULL) return false;
        if (op->size != 0U) memcpy(name, op->bytes, op->size);
        ok = mc_inventory_rename_item(inventory, name, capture_packet, capture,
            error);
        free(name);
        return ok;
    }
    case OP_BEACON:
        return mc_inventory_set_beacon(inventory, op->ints[0], op->ints[1],
            capture_packet, capture, error);
    case OP_SLOT_STATE:
        return mc_inventory_set_slot_state(inventory, op->ints[0], op->flag,
            capture_packet, capture, error);
    case OP_HOTBAR:
        return mc_inventory_select_hotbar(inventory, op->ints[0], error);
    case OP_SWAP_OFFHAND:
        return mc_inventory_swap_offhand(inventory, capture_packet, capture,
            error);
    case OP_DROP:
        return mc_inventory_drop(inventory, op->flag, capture_packet, capture,
            error);
    case OP_USE:
        return mc_inventory_use_item(inventory, capture_packet, capture, error);
    case OP_RELEASE:
        return mc_inventory_release_use_item(inventory, capture_packet, capture,
            error);
    case OP_PICK_BLOCK:
        return mc_inventory_pick_block(inventory, op->ints[0], op->ints[1],
            op->ints[2], op->flag, capture_packet, capture, error);
    case OP_PICK_ENTITY:
        return mc_inventory_pick_entity(inventory, op->ints[0], op->flag,
            capture_packet, capture, error);
    case OP_CREATIVE:
        mc_item_stack_init(&stack);
        if (op->stack.item_id != 0 && op->stack.count > 0
            && !mc_item_stack_set(&stack, op->stack.item_id, op->stack.count,
                op->stack.patch, op->stack.patch_size, error)) {
            return false;
        }
        ok = mc_inventory_creative_set_slot(inventory, op->ints[0], &stack,
            capture_packet, capture, error);
        mc_item_stack_clear(&stack);
        return ok;
    default:
        mc_error_clear(error);
        return false;
    }
}

static bool run_op(Replay *replay, const Op *op, char *message,
    size_t message_size)
{
    char detail[384];
    McError error;
    mc_error_clear(&error);
    Buf buf = { NULL, 0U, 0U, false };
    switch (op->kind) {
    case OP_WORLD:
        return true;
    case OP_PLAYER: {
        McPlayerState state;
        memset(&state, 0, sizeof(state));
        state.x = op->doubles[0];
        state.y = op->doubles[1];
        state.z = op->doubles[2];
        state.yaw = op->floats[0];
        state.pitch = op->floats[1];
        state.pose = MC_POSE_STANDING;
        state.flags = MC_PLAYER_FLAG_ON_GROUND;
        mc_local_player_reset(replay->player, &state);
        return true;
    }
    case OP_BLOCK:
        if (!mc_world_set_block(replay->world, op->ints[0], op->ints[1],
                op->ints[2], op->ints[3], &error)) {
            snprintf(detail, sizeof(detail), "block rejected (%s)",
                mc_error_name(error.code));
            return mismatch(message, message_size, op->line, detail);
        }
        return true;
    case OP_BEGIN:
        return true;
    case OP_GAMEMODE:
        mc_local_player_set_game_mode(replay->player, op->ints[0]);
        return true;
    case OP_ABILITIES:
        mc_local_player_set_abilities(replay->player, (uint8_t)op->ints[0],
            op->floats[0], op->floats[1]);
        return true;
    case OP_PACKET:
        return apply_packet(replay, op->ints[0], op->bytes, op->size, op->line,
            message, message_size);
    case OP_CPACKET:
        if (!mc_inventory_apply_configuration_packet(replay->inventory,
                op->ints[0], op->bytes, op->size, &error)) {
            snprintf(detail, sizeof(detail),
                "inventory rejected configuration packet %d (%s)",
                (int)op->ints[0], mc_error_name(error.code));
            return mismatch(message, message_size, op->line, detail);
        }
        return true;
    case OP_INV: /* set_player_inventory */
        buf_varint(&buf, op->ints[0]);
        encode_stack(&buf, &op->stack);
        return apply_built_packet(replay, 110, &buf, op->line, message,
            message_size);
    case OP_OPEN: /* open_screen with an empty literal title */
        buf_varint(&buf, op->ints[0]);
        buf_varint(&buf, op->ints[1]);
        buf_u8(&buf, 0x08U);
        buf_u8(&buf, 0U);
        buf_u8(&buf, 0U);
        return apply_built_packet(replay, 60, &buf, op->line, message,
            message_size);
    case OP_SLOT: /* container_set_slot */
        buf_varint(&buf, op->ints[0]);
        buf_varint(&buf, op->ints[1]);
        buf_i16(&buf, op->ints[2]);
        encode_stack(&buf, &op->stack);
        return apply_built_packet(replay, 20, &buf, op->line, message,
            message_size);
    case OP_CURSOR: /* set_cursor_item */
        encode_stack(&buf, &op->stack);
        return apply_built_packet(replay, 98, &buf, op->line, message,
            message_size);
    case OP_DATA: /* container_set_data */
        buf_varint(&buf, op->ints[0]);
        buf_i16(&buf, op->ints[1]);
        buf_i16(&buf, op->ints[2]);
        return apply_built_packet(replay, 19, &buf, op->line, message,
            message_size);
    case OP_HELD: /* set_held_slot */
        buf_varint(&buf, op->ints[0]);
        return apply_built_packet(replay, 107, &buf, op->line, message,
            message_size);
    case OP_SEND:
        return compare_send(replay, op, message, message_size);
    case OP_RESULT:
        if (!replay->action_pending) {
            return mismatch(message, message_size, op->line,
                "result without an action");
        }
        replay->action_pending = false;
        if (replay->action_ok != op->flag) {
            snprintf(detail, sizeof(detail), "action returned %d (%s)",
                replay->action_ok ? 1 : 0, mc_error_name(replay->action_error));
            return mismatch(message, message_size, op->line, detail);
        }
        return true;
    case OP_EXPECT_ITEM:
        if (!stack_equals(mc_inventory_item(replay->inventory, op->ints[0]),
                &op->stack, detail, sizeof(detail))) {
            return mismatch(message, message_size, op->line, detail);
        }
        return true;
    case OP_EXPECT_SLOT:
        if (!stack_equals(mc_inventory_slot(replay->inventory, op->ints[0],
                op->ints[1]), &op->stack, detail, sizeof(detail))) {
            return mismatch(message, message_size, op->line, detail);
        }
        return true;
    case OP_EXPECT_CARRIED:
        if (!stack_equals(mc_inventory_carried(replay->inventory), &op->stack,
                detail, sizeof(detail))) {
            return mismatch(message, message_size, op->line, detail);
        }
        return true;
    case OP_EXPECT_MENU: {
        McMenuInfo info;
        mc_inventory_menu(replay->inventory, &info);
        if (info.container_id != op->ints[0] || info.menu_type != op->ints[1]
            || info.state_id != op->ints[2]) {
            snprintf(detail, sizeof(detail),
                "expected menu %d type %d state %d, got %d type %d state %d",
                (int)op->ints[0], (int)op->ints[1], (int)op->ints[2],
                (int)info.container_id, (int)info.menu_type,
                (int)info.state_id);
            return mismatch(message, message_size, op->line, detail);
        }
        return true;
    }
    case OP_EXPECT_SELECTED: {
        const int32_t selected = mc_inventory_selected_slot(replay->inventory);
        if (selected != op->ints[0]) {
            snprintf(detail, sizeof(detail), "expected selected %d, got %d",
                (int)op->ints[0], (int)selected);
            return mismatch(message, message_size, op->line, detail);
        }
        return true;
    }
    case OP_EXPECT_DATA: {
        int32_t value = 0;
        if (!mc_inventory_data(replay->inventory, op->ints[0], &value)
            || value != op->ints[1]) {
            snprintf(detail, sizeof(detail), "expected data %d = %d, got %d",
                (int)op->ints[0], (int)op->ints[1], (int)value);
            return mismatch(message, message_size, op->line, detail);
        }
        return true;
    }
    case OP_EXPECT_HASH: {
        int32_t hash = 0;
        if (!mc_inventory_component_hash(replay->inventory, op->ints[0],
                op->bytes, op->size, &hash, &error)) {
            snprintf(detail, sizeof(detail), "hash of component %d failed (%s)",
                (int)op->ints[0], mc_error_name(error.code));
            return mismatch(message, message_size, op->line, detail);
        }
        if (hash != op->ints[1]) {
            snprintf(detail, sizeof(detail),
                "component %d: expected hash %d, got %d", (int)op->ints[0],
                (int)op->ints[1], (int)hash);
            return mismatch(message, message_size, op->line, detail);
        }
        return true;
    }
    case OP_END:
        return settle_action(replay, op->line, message, message_size);
    default:
        if (!settle_action(replay, op->line, message, message_size)) {
            return false;
        }
        replay->action_ok = run_action(replay, op, &error);
        replay->action_error = error.code;
        replay->action_line = op->line;
        replay->action_pending = true;
        return true;
    }
}

static bool trace_replay(const Trace *trace, char *message,
    size_t message_size)
{
    Replay replay;
    memset(&replay, 0, sizeof(replay));
    McError error;
    bool ok = true;
    replay.world = mc_world_create(trace->min_y, trace->height, &error);
    if (replay.world == NULL) {
        snprintf(message, message_size, "mc_world_create failed (%s)",
            mc_error_name(error.code));
        return false;
    }
    /* the recording client level's sequence: the next use_item carries n + 1 */
    if (trace->has_sequence) {
        mc_world_set_prediction_sequence(replay.world, trace->sequence);
    }
    replay.player = mc_local_player_create(replay.world, &error);
    if (replay.player != NULL) {
        replay.inventory = mc_inventory_create(replay.player, &error);
    }
    if (replay.player == NULL || replay.inventory == NULL) {
        snprintf(message, message_size, "%s failed (%s)",
            replay.player == NULL ? "mc_local_player_create"
                                  : "mc_inventory_create",
            mc_error_name(error.code));
        ok = false;
    }
    for (size_t i = 0; ok && i < trace->count; i++) {
        ok = run_op(&replay, &trace->ops[i], message, message_size);
    }
    capture_reset(&replay.capture);
    free(replay.capture.items);
    mc_inventory_destroy(replay.inventory);
    mc_local_player_destroy(replay.player);
    mc_world_destroy(replay.world);
    return ok;
}

/* ---- parser self-test ---- */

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
        fprintf(stderr, "FAIL inventory trace self-test: %s\n", what);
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

static const char self_test_trace[] =
    "mcinv 1\n"
    "scenario self_test\n"
    "source oracle\n"
    "# setup\n"
    "world -64 384\n"
    "player 3fe0000000000000 4050000000000000 3fe0000000000000 00000000 00000000\n"
    "gamemode 1\n"
    "abilities 0x0d 3d4ccccd 3dcccccd\n"
    "#@ prediction-sequence 33\n"
    "block 0 63 0 1\n"
    "cpacket 14 00\n"
    "packet 107 03\n"
    "inv 36 1 64 -\n"
    "inv 40 879 1 010003ff01\n"
    "open 1 2\n"
    "slot 1 3 0 1 32 -   # chest slot 0\n"
    "cursor 0 0 -\n"
    "data 1 0 7\n"
    "held 2\n"
    "begin\n"
    "tick\n"
    "send 54 0002\n"
    "click 1 0 0 0\n"
    "send 18 010300000000010000000101200000\n"
    "expect_slot 1 0 0 0 -\n"
    "expect_carried 1 32 -\n"
    "expect_menu 1 2 3\n"
    "click 1 -999 0 0\n"
    "result 1\n"
    "button 1 0\n"
    "trade 0\n"
    "rename 6869\n"
    "rename -\n"
    "beacon 1 -1\n"
    "slot_state 4 0\n"
    "close\n"
    "hotbar 4\n"
    "expect_selected 4\n"
    "swap_offhand\n"
    "send 41 0700000000000000000000\n"
    "drop 1\n"
    "use\n"
    "release\n"
    "pick_block 0 63 0 1\n"
    "pick_entity 12 0\n"
    "creative 36 1 64 -\n"
    "creative -1 0 0 -\n"
    "packet 20 0102000000\n"
    "expect_item 36 1 64 -\n"
    "expect_data 0 7\n"
    "expect_hash 1 10 12345678\n"
    "result 0\n"
    "end\n";

/* "mcinv 1" header prefix for the rejected cases */
#define HEADER "mcinv 1\nscenario bad\nsource client\n"

static const char *const rejected_traces[] = {
    "mcinv 2\nscenario bad\nsource client\nbegin\nend\n",
    "mcinv 1\nsource client\nbegin\nend\n",
    "mcinv 1\nscenario bad\nsource elsewhere\nbegin\nend\n",
    HEADER "begin\n",
    HEADER "tick\nend\n",
    HEADER "begin\nend\ntick\n",
    HEADER "begin\nplayer 0000000000000000 0000000000000000 0000000000000000 00000000 00000000\nend\n",
    HEADER "begin\nworld -64 384\nend\n",
    HEADER "gamemode 1\nworld -64 384\nbegin\nend\n",
    HEADER "begin\nexplode\nend\n",
    HEADER "begin\nclick 1 0 0\nend\n",
    HEADER "begin\nsend 54 0g\nend\n",
    HEADER "begin\n#@ prediction-sequence 3\nend\n",
    HEADER "#@ prediction-sequence x\nbegin\nend\n",
    HEADER "#@ prediction-sequence 1\n#@ prediction-sequence 2\nbegin\nend\n",
    HEADER "begin\nsend 54 000\nend\n",
    HEADER "begin\nsend 18 00\nend\n",
    HEADER "inv 36 1 64 0000\nbegin\nend\n",
    HEADER "inv 36 0 5 -\nbegin\nend\n",
    HEADER "begin\ndrop 2\nend\n",
    HEADER "player 3FE0000000000000 0000000000000000 0000000000000000 00000000 00000000\nbegin\nend\n",
    HEADER "abilities 0x100 00000000 00000000\nbegin\nend\n",
};

static void self_test_canonical(void)
{
    /* one changed slot whose HashedPatchMap lists components 5 then 2 and
     * removes 9 then 3; the same click with the entries sorted */
    static const unsigned char unsorted[] = {
        0x01, 0x03, 0x00, 0x00, 0x00, 0x00, 0x01,
        0x00, 0x00, 0x01, 0x01, 0x01, 0x02,
        0x05, 0x11, 0x22, 0x33, 0x44, 0x02, 0x55, 0x66, 0x77, 0x88,
        0x02, 0x09, 0x03,
        0x00
    };
    static const unsigned char sorted[] = {
        0x01, 0x03, 0x00, 0x00, 0x00, 0x00, 0x01,
        0x00, 0x00, 0x01, 0x01, 0x01, 0x02,
        0x02, 0x55, 0x66, 0x77, 0x88, 0x05, 0x11, 0x22, 0x33, 0x44,
        0x02, 0x03, 0x09,
        0x00
    };
    Buf a = { NULL, 0U, 0U, false }, b = { NULL, 0U, 0U, false };
    const bool ok_a = canonical_container_click(unsorted, sizeof(unsorted), &a);
    const bool ok_b = canonical_container_click(sorted, sizeof(sorted), &b);
    self_check(ok_a && ok_b, "canonical container_click parses");
    self_check(ok_a && ok_b && a.size == b.size
            && memcmp(a.data, b.data, a.size) == 0,
        "HashedPatchMap order is canonical");
    self_check(ok_b && b.size == sizeof(sorted)
            && memcmp(b.data, sorted, sizeof(sorted)) == 0,
        "a sorted container_click is its own canonical form");
    free(a.data);
    free(b.data);
    Buf c = { NULL, 0U, 0U, false };
    self_check(!canonical_container_click(sorted, sizeof(sorted) - 1U, &c),
        "truncated container_click rejected");
    free(c.data);
    /* two changed slots: their order is kept */
    static const unsigned char two_slots[] = {
        0x01, 0x03, 0x00, 0x00, 0x00, 0x00, 0x02,
        0x00, 0x05, 0x00, 0x00, 0x01, 0x00,
        0x00
    };
    static const unsigned char two_slots_swapped[] = {
        0x01, 0x03, 0x00, 0x00, 0x00, 0x00, 0x02,
        0x00, 0x01, 0x00, 0x00, 0x05, 0x00,
        0x00
    };
    Buf d = { NULL, 0U, 0U, false }, e = { NULL, 0U, 0U, false };
    const bool ok_d = canonical_container_click(two_slots, sizeof(two_slots),
        &d);
    const bool ok_e = canonical_container_click(two_slots_swapped,
        sizeof(two_slots_swapped), &e);
    self_check(ok_d && ok_e && (d.size != e.size
            || memcmp(d.data, e.data, d.size) != 0),
        "changedSlots order is compared as sent");
    free(d.data);
    free(e.data);
}

static void self_test(void)
{
    char message[256];
    Trace trace;
    const bool ok = parse_inline(self_test_trace, &trace, message,
        sizeof(message));
    self_check(ok, ok ? "accepted trace" : message);
    if (ok) {
        self_check(strcmp(trace.scenario, "self_test") == 0, "scenario name");
        self_check(strcmp(trace.source, "oracle") == 0, "source");
        self_check(trace.min_y == -64 && trace.height == 384, "world bounds");
        self_check(trace.has_sequence && trace.sequence == 33,
            "prediction sequence annotation");
        self_check(trace.ops[1].kind == OP_PLAYER
                && trace.ops[1].doubles[1] == 64.0
                && trace.ops[1].floats[0] == 0.0F,
            "player bits");
        self_check(trace.ops[3].kind == OP_ABILITIES
                && trace.ops[3].ints[0] == 0x0d,
            "abilities flags");
        self_check(trace.ops[8].kind == OP_INV
                && trace.ops[8].stack.item_id == 879
                && trace.ops[8].stack.patch_size == 5U,
            "stack with a patch");
        self_check(trace.ops[trace.count - 1U].kind == OP_END, "end");
        size_t sends = 0U;
        for (size_t i = 0; i < trace.count; i++) {
            sends += trace.ops[i].kind == OP_SEND ? 1U : 0U;
        }
        self_check(sends == 3U, "send lines");
    }
    trace_free(&trace);
    for (size_t i = 0; i < sizeof(rejected_traces) / sizeof(rejected_traces[0]);
         i++) {
        const bool rejected = !parse_inline(rejected_traces[i], &trace, message,
            sizeof(message));
        trace_free(&trace);
        if (!rejected) {
            char what[64];
            snprintf(what, sizeof(what), "rejected trace %zu was accepted", i);
            self_check(false, what);
        }
    }
    self_test_canonical();
}

/* ---- directory runner ---- */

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
        char label[TRACE_NAME_SIZE + 16];
        const size_t stem_length = strlen(names[i]) - 6U;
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
        if (ok && strcmp(trace.source, source) != 0) {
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
        fprintf(stderr, "FAIL inventory traces (parser self-test)\n");
        return 1;
    }
    const char *root = getenv("MC_TRACE_DIR");
    if (root == NULL || root[0] == '\0') root = "tests/fixtures/inventory";
    const char *filter = getenv("MC_TRACE_FILTER");
    if (filter != NULL && filter[0] == '\0') filter = NULL;
    Totals totals = { 0U, 0U, 0U };
    run_directory(root, "oracle", filter, &totals);
    run_directory(root, "client", filter, &totals);
    if (totals.missing != 0U || totals.run == 0U) {
        printf("FAIL inventory traces (%zu fixture directories missing or empty, "
            "%zu traces replayed)\n", totals.missing, totals.run);
        return 1;
    }
    if (totals.failed != 0U) {
        printf("FAIL inventory traces (%zu of %zu failed)\n", totals.failed,
            totals.run);
        return 1;
    }
    /* MC_TRACE_EXPECT=<n>: the Makefile's count of committed traces */
    const char *expect = getenv("MC_TRACE_EXPECT");
    if (expect != NULL && expect[0] != '\0') {
        char *end = NULL;
        const unsigned long long expected = strtoull(expect, &end, 10);
        if (end == expect || *end != '\0' || expected != (unsigned long long)totals.run) {
            printf("FAIL inventory traces (%zu replayed, MC_TRACE_EXPECT=%s)\n",
                totals.run, expect);
            return 1;
        }
    }
    printf("PASS inventory traces (%zu)\n", totals.run);
    return 0;
}

#endif /* MC_MEDIUM_AVAILABLE */
