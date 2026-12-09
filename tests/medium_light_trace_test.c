/* Light trace replay (trace format "mclight 1").
 *
 * Traces live in tests/fixtures/light/oracle (Mojang LevelLightEngine run
 * headless) and tests/fixtures/light/client (the real 26.3 client), one
 * <scenario>.trace file each; the format is specified in
 * docs/superpowers/plans/2026-12-08-medium-inventory-light.md. Each trace
 * is parsed completely, then replayed against the public world API: the
 * world is created and lit, setup blocks and packets are applied, "begin"
 * runs one light update, and the steps change blocks, apply packets, run
 * light updates (ClientLevel.update) and check sky and block light at
 * listed positions. The first mismatch of a trace is reported and the trace
 * counts as failed.
 *
 * MC_TRACE_FILTER=<substring> limits the scenarios run (matched against
 * "<source>/<scenario>"); MC_TRACE_DIR overrides tests/fixtures/light.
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
    puts("SKIP light traces (MEDIUM unavailable on this target)");
    return 0;
}

#else

#define TRACE_MAX_TOKENS 16
#define TRACE_MAX_FILE_SIZE (64U * 1024U * 1024U)
#define TRACE_MAX_FILL_VOLUME (16LL * 1024LL * 1024LL)
#define TRACE_NAME_SIZE 128

typedef enum {
    OP_FILL, OP_SET, OP_PACKET, OP_BEGIN, OP_UPDATE, OP_EXPECT, OP_END
} OpKind;

typedef struct {
    OpKind kind;
    int line;
    int32_t ints[7];
    unsigned char *payload;
    size_t size;
} Op;

typedef struct {
    char scenario[TRACE_NAME_SIZE];
    char source[TRACE_NAME_SIZE];
    int32_t min_y, height;
    bool sky;
    Op *ops;
    size_t count, capacity;
} Trace;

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

static void trace_free(Trace *trace)
{
    for (size_t i = 0; i < trace->count; i++) free(trace->ops[i].payload);
    free(trace->ops);
    memset(trace, 0, sizeof(*trace));
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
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
        const int high = hex_digit(text[2U * i]);
        const int low = hex_digit(text[2U * i + 1U]);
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

static bool parse_ints(char **tokens, size_t count, int32_t *out)
{
    for (size_t i = 0; i < count; i++) {
        if (!parse_i32(tokens[i], &out[i])) return false;
    }
    return true;
}

typedef enum { PHASE_HEADER, PHASE_SETUP, PHASE_STEPS, PHASE_END } ParsePhase;

static bool trace_parse(char *text, Trace *trace, char *message,
    size_t message_size)
{
    memset(trace, 0, sizeof(*trace));
    ParsePhase phase = PHASE_HEADER;
    int header_lines = 0;
    int line_number = 0;
    char *line = text;
    while (line != NULL) {
        char *next = strchr(line, '\n');
        if (next != NULL) *next++ = '\0';
        line_number++;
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
                if (count != 2U || strcmp(tokens[0], "mclight") != 0
                    || strcmp(tokens[1], "1") != 0) {
                    return parse_error(message, message_size, line_number,
                        "expected 'mclight 1'");
                }
            } else if (header_lines == 1) {
                if (count != 2U || strcmp(tokens[0], "scenario") != 0
                    || !copy_name(trace->scenario, tokens[1])) {
                    return parse_error(message, message_size, line_number,
                        "expected 'scenario <name>'");
                }
            } else if (header_lines == 2) {
                if (count != 2U || strcmp(tokens[0], "source") != 0
                    || (strcmp(tokens[1], "oracle") != 0
                        && strcmp(tokens[1], "client") != 0)) {
                    return parse_error(message, message_size, line_number,
                        "expected 'source oracle|client'");
                }
                copy_name(trace->source, tokens[1]);
            } else {
                int32_t sky = 0;
                if (count != 4U || strcmp(tokens[0], "world") != 0
                    || !parse_i32(tokens[1], &trace->min_y)
                    || !parse_i32(tokens[2], &trace->height)
                    || !parse_i32(tokens[3], &sky) || sky < 0 || sky > 1) {
                    return parse_error(message, message_size, line_number,
                        "expected 'world <min_y> <height> <sky 0|1>'");
                }
                trace->sky = sky == 1;
                phase = PHASE_SETUP;
            }
            header_lines++;
            continue;
        }
        Op op;
        memset(&op, 0, sizeof(op));
        op.line = line_number;
        const char *name = tokens[0];
        if (strcmp(name, "fill") == 0) {
            op.kind = OP_FILL;
            if (count != 8U || !parse_ints(tokens + 1, 7U, op.ints)) {
                return parse_error(message, message_size, line_number,
                    "expected 'fill x0 y0 z0 x1 y1 z1 state'");
            }
            const long long volume
                = ((long long)op.ints[3] - op.ints[0] + 1)
                * ((long long)op.ints[4] - op.ints[1] + 1)
                * ((long long)op.ints[5] - op.ints[2] + 1);
            if (op.ints[3] < op.ints[0] || op.ints[4] < op.ints[1]
                || op.ints[5] < op.ints[2] || volume > TRACE_MAX_FILL_VOLUME) {
                return parse_error(message, message_size, line_number,
                    "fill box empty or too large");
            }
        } else if (strcmp(name, "set") == 0) {
            op.kind = OP_SET;
            if (count != 5U || !parse_ints(tokens + 1, 4U, op.ints)) {
                return parse_error(message, message_size, line_number,
                    "expected 'set x y z state'");
            }
        } else if (strcmp(name, "packet") == 0) {
            op.kind = OP_PACKET;
            if (count != 3U || !parse_i32(tokens[1], &op.ints[0])
                || op.ints[0] < 0
                || !parse_payload(tokens[2], &op.payload, &op.size)) {
                return parse_error(message, message_size, line_number,
                    "expected 'packet <id> <hex>'");
            }
        } else if (strcmp(name, "begin") == 0) {
            op.kind = OP_BEGIN;
            if (count != 1U || phase != PHASE_SETUP) {
                return parse_error(message, message_size, line_number,
                    "unexpected begin");
            }
        } else if (strcmp(name, "update") == 0) {
            op.kind = OP_UPDATE;
            if (count != 1U) {
                return parse_error(message, message_size, line_number,
                    "expected 'update'");
            }
        } else if (strcmp(name, "expect") == 0) {
            op.kind = OP_EXPECT;
            if (count != 6U || !parse_ints(tokens + 1, 5U, op.ints)
                || op.ints[3] < 0 || op.ints[3] > 15 || op.ints[4] < 0
                || op.ints[4] > 15) {
                return parse_error(message, message_size, line_number,
                    "expected 'expect x y z sky block' (levels 0-15)");
            }
        } else if (strcmp(name, "end") == 0) {
            op.kind = OP_END;
            if (count != 1U) {
                return parse_error(message, message_size, line_number,
                    "expected 'end'");
            }
        } else {
            return parse_error(message, message_size, line_number,
                "unknown directive");
        }
        if (phase == PHASE_SETUP && (op.kind == OP_UPDATE
                || op.kind == OP_EXPECT || op.kind == OP_END)) {
            free(op.payload);
            return parse_error(message, message_size, line_number,
                "step directive before begin");
        }
        if (!grow((void **)&trace->ops, &trace->capacity, trace->count,
                sizeof(*trace->ops))) {
            free(op.payload);
            return parse_error(message, message_size, line_number,
                "out of memory");
        }
        trace->ops[trace->count++] = op;
        if (op.kind == OP_BEGIN) phase = PHASE_STEPS;
        if (op.kind == OP_END) phase = PHASE_END;
    }
    if (phase != PHASE_END) {
        return parse_error(message, message_size, line_number,
            phase == PHASE_STEPS ? "missing end"
            : phase == PHASE_SETUP ? "missing begin" : "incomplete header");
    }
    return true;
}

static bool mismatch(char *message, size_t message_size, int line,
    const char *what)
{
    snprintf(message, message_size, "line %d: %s", line, what);
    return false;
}

static bool run_op(McWorld *world, const Op *op, char *message,
    size_t message_size)
{
    char detail[256];
    McError error;
    mc_error_clear(&error);
    switch (op->kind) {
    case OP_FILL:
        for (int32_t y = op->ints[1]; y <= op->ints[4]; y++) {
            for (int32_t z = op->ints[2]; z <= op->ints[5]; z++) {
                for (int32_t x = op->ints[0]; x <= op->ints[3]; x++) {
                    if (!mc_world_set_block(world, x, y, z, op->ints[6],
                            &error)) {
                        snprintf(detail, sizeof(detail),
                            "fill rejected at %d %d %d (%s)", (int)x, (int)y,
                            (int)z, mc_error_name(error.code));
                        return mismatch(message, message_size, op->line,
                            detail);
                    }
                }
            }
        }
        return true;
    case OP_SET:
        if (!mc_world_set_block(world, op->ints[0], op->ints[1], op->ints[2],
                op->ints[3], &error)) {
            snprintf(detail, sizeof(detail), "set rejected (%s)",
                mc_error_name(error.code));
            return mismatch(message, message_size, op->line, detail);
        }
        return true;
    case OP_PACKET:
        if (!mc_world_apply_packet(world, op->ints[0], op->payload, op->size,
                &error)) {
            snprintf(detail, sizeof(detail), "packet %d rejected (%s)",
                (int)op->ints[0], mc_error_name(error.code));
            return mismatch(message, message_size, op->line, detail);
        }
        return true;
    case OP_BEGIN:
    case OP_UPDATE:
        if (!mc_world_light_update(world, &error)) {
            snprintf(detail, sizeof(detail), "light update failed (%s)",
                mc_error_name(error.code));
            return mismatch(message, message_size, op->line, detail);
        }
        return true;
    case OP_EXPECT: {
        int32_t sky = -1, block = -1;
        if (!mc_world_light(world, op->ints[0], op->ints[1], op->ints[2], &sky,
                &block)) {
            return mismatch(message, message_size, op->line,
                "mc_world_light failed");
        }
        if (sky != op->ints[3] || block != op->ints[4]) {
            snprintf(detail, sizeof(detail),
                "light at %d %d %d: expected sky %d block %d, got sky %d "
                "block %d", (int)op->ints[0], (int)op->ints[1],
                (int)op->ints[2], (int)op->ints[3], (int)op->ints[4], (int)sky,
                (int)block);
            return mismatch(message, message_size, op->line, detail);
        }
        return true;
    }
    case OP_END:
    default:
        return true;
    }
}

static bool trace_replay(const Trace *trace, char *message,
    size_t message_size)
{
    McError error;
    McWorld *world = mc_world_create(trace->min_y, trace->height, &error);
    if (world == NULL) {
        snprintf(message, message_size, "mc_world_create failed (%s)",
            mc_error_name(error.code));
        return false;
    }
    bool ok = mc_world_set_sky_light(world, trace->sky, &error);
    if (!ok) {
        snprintf(message, message_size, "mc_world_set_sky_light failed (%s)",
            mc_error_name(error.code));
    }
    for (size_t i = 0; ok && i < trace->count; i++) {
        ok = run_op(world, &trace->ops[i], message, message_size);
    }
    mc_world_destroy(world);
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
        fprintf(stderr, "FAIL light trace self-test: %s\n", what);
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
    "mclight 1\n"
    "scenario self_test\n"
    "source oracle\n"
    "world -64 384 1\n"
    "fill -8 -64 -8 7 -61 7 1   # stone floor\n"
    "set 0 -60 0 4389\n"
    "packet 38 0000000000000000\n"
    "begin\n"
    "expect 0 -59 0 15 14\n"
    "set 0 -60 0 0\n"
    "update\n"
    "expect 0 -59 0 15 0\n"
    "packet 49 -\n"
    "end\n";

#define HEADER "mclight 1\nscenario bad\nsource client\nworld -64 384 1\n"

static const char *const rejected_traces[] = {
    "mclight 2\nscenario bad\nsource client\nworld -64 384 1\nbegin\nend\n",
    "mclight 1\nscenario bad\nsource client\nbegin\nend\n",
    "mclight 1\nscenario bad\nsource client\nworld -64 384 2\nbegin\nend\n",
    "mclight 1\nscenario bad\nsource nowhere\nworld -64 384 1\nbegin\nend\n",
    HEADER "begin\n",
    HEADER "update\nbegin\nend\n",
    HEADER "expect 0 0 0 15 0\nbegin\nend\n",
    HEADER "begin\nbegin\nend\n",
    HEADER "begin\nexpect 0 0 0 16 0\nend\n",
    HEADER "begin\nexpect 0 0 0 15\nend\n",
    HEADER "fill 0 0 0 -1 0 0 1\nbegin\nend\n",
    HEADER "fill 0 0 0 4095 4095 4095 1\nbegin\nend\n",
    HEADER "packet 49 abc\nbegin\nend\n",
    HEADER "glow 0 0 0\nbegin\nend\n",
    HEADER "begin\nend\nupdate\n",
};

static void self_test(void)
{
    char message[256];
    Trace trace;
    const bool ok = parse_inline(self_test_trace, &trace, message,
        sizeof(message));
    self_check(ok, ok ? "accepted trace" : message);
    if (ok) {
        self_check(strcmp(trace.scenario, "self_test") == 0, "scenario name");
        self_check(trace.min_y == -64 && trace.height == 384 && trace.sky,
            "world line");
        self_check(trace.count == 10U, "operation count");
        self_check(trace.ops[0].kind == OP_FILL && trace.ops[0].ints[6] == 1,
            "fill operands");
        self_check(trace.ops[2].kind == OP_PACKET && trace.ops[2].size == 8U,
            "packet payload");
        self_check(trace.ops[4].kind == OP_EXPECT && trace.ops[4].ints[3] == 15
                && trace.ops[4].ints[4] == 14,
            "expect operands");
        self_check(trace.ops[8].kind == OP_PACKET && trace.ops[8].size == 0U,
            "empty payload");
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
        fprintf(stderr, "FAIL light traces (parser self-test)\n");
        return 1;
    }
    const char *root = getenv("MC_TRACE_DIR");
    if (root == NULL || root[0] == '\0') root = "tests/fixtures/light";
    const char *filter = getenv("MC_TRACE_FILTER");
    if (filter != NULL && filter[0] == '\0') filter = NULL;
    Totals totals = { 0U, 0U, 0U };
    run_directory(root, "oracle", filter, &totals);
    run_directory(root, "client", filter, &totals);
    if (totals.missing != 0U || totals.run == 0U) {
        printf("FAIL light traces (%zu fixture directories missing or empty, "
            "%zu traces replayed)\n", totals.missing, totals.run);
        return 1;
    }
    if (totals.failed != 0U) {
        printf("FAIL light traces (%zu of %zu failed)\n", totals.failed,
            totals.run);
        return 1;
    }
    /* MC_TRACE_EXPECT=<n>: the Makefile's count of committed traces */
    const char *expect = getenv("MC_TRACE_EXPECT");
    if (expect != NULL && expect[0] != '\0') {
        char *end = NULL;
        const unsigned long long expected = strtoull(expect, &end, 10);
        if (end == expect || *end != '\0' || expected != (unsigned long long)totals.run) {
            printf("FAIL light traces (%zu replayed, MC_TRACE_EXPECT=%s)\n",
                totals.run, expect);
            return 1;
        }
    }
    printf("PASS light traces (%zu)\n", totals.run);
    return 0;
}

#endif /* MC_MEDIUM_AVAILABLE */
