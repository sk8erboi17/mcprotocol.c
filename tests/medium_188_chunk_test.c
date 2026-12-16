/* Replays traces of the vanilla 1.8.8 client's world on api.c: chunk packets,
 * block changes, explosions and world ticks, comparing after each of them the
 * blocks, both lights, the biomes, the block entities, the clocks, the weather,
 * the border and the cracks.
 *
 *   medium_188_chunk_test              the traces in tests/fixtures/chunk188
 *   medium_188_chunk_test FILE...      these traces ("-" is stdin)
 *
 * MC_TRACE_EXPECT fails the run unless exactly that many cases were replayed.
 * tools/physics188_oracle/src/ChunkOracle.java writes the traces and documents
 * the format; they may be gzipped. */

#include "api.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <zlib.h>

#if !MC_MEDIUM_AVAILABLE
int main(void)
{
    puts("SKIP medium_188_chunk_test: MEDIUM is not available in this build");
    return 0;
}
#else

#define SIZE 5
#define SECTIONS (SIZE * SIZE * 16)

typedef struct {
    Mc188World *world;
    Mc188Player *player;
    long seed, step;
    int32_t base_x, base_z;
    uint64_t expected[SECTIONS], found[SECTIONS], revisions[SECTIONS];
    uint64_t biomes[SIZE * SIZE];
    bool told[SECTIONS], biome_told[SIZE * SIZE];
    bool failed;
    const char *file;
} Replay;

static long cases_run, cases_failed, steps_run, sections_compared;
static unsigned char *payload;
static size_t payload_capacity;

static void fail(Replay *r, const char *what)
{
    if (!r->failed) {
        printf("FAIL %s case %ld step %ld: %s\n", r->file, r->seed, r->step, what);
        cases_failed++;
    }
    r->failed = true;
}

static uint64_t mix(uint64_t hash, uint64_t value)
{
    return (hash ^ value) * UINT64_C(0x100000001B3);
}

static uint64_t section_hash(const Replay *r, int32_t cx, int32_t cy, int32_t cz, FILE *dump)
{
    uint64_t hash = UINT64_C(0xCBF29CE484222325);
    for (int32_t i = 0; i < 4096; i++) {
        const int32_t x = cx * 16 + (i & 15), y = cy * 16 + (i >> 8), z = cz * 16 + (i >> 4 & 15);
        const int32_t state = mc188_world_get_block(r->world, x, y, z);
        const int32_t block = mc188_world_light(r->world, x, y, z, false);
        const int32_t sky = mc188_world_light(r->world, x, y, z, true);
        hash = mix(hash, (uint64_t)(uint32_t)(state << 8 | block << 4 | sky));
        if (dump != NULL) fprintf(dump, "%d %d %d %d %d %d\n", x, y, z, state, block, sky);
    }
    return hash;
}

static void compare(Replay *r)
{
    for (int32_t i = 0; i < SECTIONS && !r->failed; i++) {
        const int32_t x = r->base_x + i / 16 % SIZE, z = r->base_z + i / 16 / SIZE;
        const uint64_t revision = mc188_world_section_revision(r->world, x, i % 16, z);
        /* An unchanged revision has to mean unchanged contents, so the hash is
         * taken again only now and then. */
        if (r->told[i] || revision != r->revisions[i] || r->step % 64 == 0
            || (revision == 0U && r->step % 16 == 0)) {
            r->found[i] = section_hash(r, x, i % 16, z, NULL);
            sections_compared++;
        }
        if (r->told[i] && revision == r->revisions[i] && revision != 0U
            && r->found[i] == r->expected[i]) {
            fail(r, "a section changed and its revision did not");
        }
        r->revisions[i] = revision;
        r->told[i] = false;
        if (r->found[i] != r->expected[i]) {
            char what[160];
            (void)snprintf(what, sizeof(what), "section %d %d %d is %016" PRIx64
                ", expected %016" PRIx64 " (revision %" PRIu64 ")", x, i % 16, z, r->found[i],
                r->expected[i], revision);
            fail(r, what);
            const char *path = getenv("MC_TRACE_DUMP");
            FILE *dump = path == NULL ? NULL : fopen(path, "w");
            if (dump != NULL) {
                (void)section_hash(r, x, i % 16, z, dump);
                (void)fclose(dump);
            }
        }
    }
    for (int32_t i = 0; i < SIZE * SIZE; i++) {
        if (!r->biome_told[i] && r->step % 64 != 0) continue;
        r->biome_told[i] = false;
        const int32_t x = (r->base_x + i % SIZE) * 16, z = (r->base_z + i / SIZE) * 16;
        uint64_t hash = UINT64_C(0xCBF29CE484222325);
        for (int32_t cell = 0; cell < 256; cell++) {
            hash = mix(hash, (uint64_t)mc188_world_biome(r->world, x + (cell & 15), z + (cell >> 4)));
        }
        if (hash != r->biomes[i]) fail(r, "biomes differ");
    }
}

/* ---- block entities ---- */

static bool find_tag(const McBytes *nbt, const char *key, McBytes *value, unsigned char *type)
{
    McReader reader;
    McBytes name;
    uint8_t tag = 0U;
    mc_reader_init(&reader, nbt->data, nbt->size);
    if (!mc_reader_u8(&reader, &tag) || tag != 10U || !mc_reader_nbt_name(&reader, &name)) return false;
    while (mc_reader_u8(&reader, &tag) && tag != 0U) {
        if (!mc_reader_nbt_name(&reader, &name) || !mc_reader_nbt_value(&reader, (McNbtType)tag, value)) {
            return false;
        }
        if (name.size == strlen(key) && memcmp(name.data, key, name.size) == 0) {
            *type = tag;
            return true;
        }
    }
    return false;
}

/* The same text as ChunkOracle.tile. */
static void tile_text(const Replay *r, int32_t x, int32_t y, int32_t z, char *out, size_t capacity)
{
    static const struct {
        int32_t block;
        const char *key;
    } keys[] = {{52, "SpawnRange"}, {137, "SuccessCount"}, {138, "Levels"}, {144, "Rot"},
        {140, "Data"}, {176, "Base"}, {177, "Base"}};
    const int32_t block = mc188_world_get_block(r->world, x, y, z) >> 4;
    McBytes nbt, value;
    unsigned char type = 0U;
    size_t size = 0U;
    (void)snprintf(out, capacity, "0");
    if (!mc188_world_block_entity(r->world, x, y, z, &nbt)) return;
    for (size_t i = 0U; i < sizeof(keys) / sizeof(keys[0]); i++) {
        if (keys[i].block != block || !find_tag(&nbt, keys[i].key, &value, &type)) continue;
        int32_t number = 0;
        for (size_t j = 0U; j < value.size; j++) number = number << 8 | value.data[j];
        if (number > 0) (void)snprintf(out, capacity, "%s=%d", keys[i].key, number);
        return;
    }
    char text[4][256];
    bool empty = true;
    for (int line = 0; line < 4; line++) {
        char key[6] = "Text1";
        key[4] = (char)('1' + line);
        if (!find_tag(&nbt, key, &value, &type) || type != 8U) return;
        empty = empty && value.size == 4U && memcmp(value.data + 2, "\"\"", 2U) == 0;
        size_t used = 0U;
        text[line][0] = '\0';
        for (size_t i = 2U; i < value.size && used + 8U < sizeof(text[line]);) {
            const unsigned char *c = value.data + i;
            unsigned unit = c[0];
            if (c[0] >= 0xE0U) {
                unit = (c[0] & 15U) << 12 | (c[1] & 63U) << 6 | (c[2] & 63U);
                i += 3U;
            } else if (c[0] >= 0xC0U) {
                unit = (c[0] & 31U) << 6 | (c[1] & 63U);
                i += 2U;
            } else {
                i++;
            }
            used += (size_t)snprintf(text[line] + used, sizeof(text[line]) - used, "%x.", unit);
        }
    }
    if (empty) return; /* what a new sign has */
    for (int line = 0; line < 4; line++) {
        size += (size_t)snprintf(out + size, capacity - size, "%s/", text[line]);
    }
}

/* ---- clocks, weather, border ---- */

static uint64_t bits(double value)
{
    uint64_t result;
    if (value != value) return UINT64_C(0x7FF8000000000000); /* doubleToLongBits */
    memcpy(&result, &value, sizeof(result));
    return result;
}

static uint32_t float_bits(float value)
{
    uint32_t result;
    memcpy(&result, &value, sizeof(result));
    return result;
}

static int by_breaker(const void *a, const void *b)
{
    const int32_t x = ((const Mc188BlockBreak *)a)->breaker_id;
    const int32_t y = ((const Mc188BlockBreak *)b)->breaker_id;
    return (x > y) - (x < y);
}

static void info_text(const Replay *r, char *out, size_t capacity)
{
    Mc188WorldInfo info;
    Mc188Border border;
    Mc188BlockBreak breaks[16];
    mc188_world_info(r->world, &info);
    mc188_world_border(r->world, &border);
    size_t size = (size_t)snprintf(out, capacity, "%" PRId64 " %" PRId64 " %d %x %x %d %d %d %d "
        "%" PRIx64 " %" PRIx64 " %" PRIx64 " %" PRIx64 " %" PRIx64 " %" PRIx64 " %" PRId64 " %d %d",
        info.age, info.time_of_day, info.daylight_cycle ? 1 : 0, (unsigned)float_bits(info.rain),
        (unsigned)float_bits(info.thunder), info.spawn_x, info.spawn_y, info.spawn_z, info.difficulty,
        bits(border.min_x), bits(border.min_z), bits(border.max_x), bits(border.max_z),
        bits(border.diameter), bits(border.target_diameter), border.remaining, border.warning_time,
        border.warning_distance);
    size_t count = mc188_world_block_break_count(r->world);
    if (count > 16U) count = 16U;
    for (size_t i = 0U; i < count; i++) (void)mc188_world_block_break(r->world, i, &breaks[i]);
    qsort(breaks, count, sizeof(breaks[0]), by_breaker);
    for (size_t i = 0U; i < count; i++) {
        size += (size_t)snprintf(out + size, capacity - size, " %d,%d,%d,%d,%d", breaks[i].breaker_id,
            breaks[i].x, breaks[i].y, breaks[i].z, breaks[i].stage);
    }
}

/* ---- the trace ---- */

static void close_case(Replay *r)
{
    mc188_player_destroy(r->player);
    mc188_world_destroy(r->world);
    r->player = NULL;
    r->world = NULL;
}

static void open_case(Replay *r, char *args)
{
    const char *file = r->file;
    McError error;
    McPacket packet;
    unsigned char data[64];
    close_case(r);
    memset(r, 0, sizeof(*r));
    r->file = file;
    r->seed = strtol(args, &args, 10);
    const long dimension = strtol(args, &args, 10);
    r->base_x = (int32_t)strtol(args, &args, 10);
    r->base_z = (int32_t)strtol(args, &args, 10);
    r->world = mc188_world_create(&error);
    r->player = r->world == NULL ? NULL : mc188_player_create(r->world, &error);
    /* S01: the dimension */
    mc_packet_init(&packet, data, sizeof(data));
    (void)mc_packet_i32(&packet, 1);
    (void)mc_packet_u8(&packet, 0U);
    (void)mc_packet_i8(&packet, (int8_t)dimension);
    (void)mc_packet_u8(&packet, 2U);
    (void)mc_packet_u8(&packet, 20U);
    (void)mc_packet_string(&packet, "default");
    (void)mc_packet_bool(&packet, false);
    if (r->player == NULL
        || !mc188_world_apply_packet(r->world, 0x01, packet.data, packet.length, &error)) {
        fail(r, "cannot create the world");
    }
    cases_run++;
}

static size_t parse_hex(const char *hex)
{
    const size_t size = strcmp(hex, "-") == 0 ? 0U : strlen(hex) / 2U;
    if (size > payload_capacity) {
        free(payload);
        payload = malloc(size);
        payload_capacity = payload == NULL ? 0U : size;
        if (payload == NULL) return 0U;
    }
    for (size_t i = 0U; i < size; i++) {
        unsigned value = 0U;
        for (int j = 0; j < 2; j++) {
            const char c = hex[i * 2U + (size_t)j];
            value = value << 4 | (unsigned)(c <= '9' ? c - '0' : c - 'a' + 10);
        }
        payload[i] = (unsigned char)value;
    }
    return size;
}

static void replay_line(Replay *r, char *line)
{
    McError error;
    char *args = line + 2;
    char text[2048];
    if (r->world == NULL || r->failed) return;
    switch (line[0]) {
    case 'k':
        mc188_world_set_clock(r->world, strtoll(args, NULL, 10));
        break;
    case 'p': {
        const int32_t id = (int32_t)strtol(args, &args, 10);
        const size_t size = parse_hex(args + 1);
        if (!mc188_world_apply_packet(r->world, id, payload, size, &error)) {
            (void)snprintf(text, sizeof(text), "packet 0x%02x: %s", (unsigned)id, mc_error_name(error.code));
            fail(r, text);
        }
        break;
    }
    case 't': {
        Mc188State state;
        memset(&state, 0, sizeof(state));
        mc188_world_set_random_seed(r->world, strtoll(args, &args, 10));
        state.x = strtod(args, &args);
        state.y = strtod(args, &args);
        state.z = strtod(args, &args);
        mc188_player_reset(r->player, &state);
        if (!mc188_world_tick(r->world, NULL, NULL, NULL, NULL, &error)) fail(r, "tick");
        break;
    }
    case 'd': {
        const int32_t x = (int32_t)strtol(args, &args, 10) - r->base_x;
        const int32_t y = (int32_t)strtol(args, &args, 10);
        const int32_t z = (int32_t)strtol(args, &args, 10) - r->base_z;
        const int32_t i = (z * SIZE + x) * 16 + y;
        r->expected[i] = strtoull(args, NULL, 16);
        r->told[i] = true;
        break;
    }
    case 'b': {
        const int32_t x = (int32_t)strtol(args, &args, 10) - r->base_x;
        const int32_t z = (int32_t)strtol(args, &args, 10) - r->base_z;
        r->biomes[z * SIZE + x] = strtoull(args, NULL, 16);
        r->biome_told[z * SIZE + x] = true;
        break;
    }
    case 'e': {
        const int32_t x = (int32_t)strtol(args, &args, 10);
        const int32_t y = (int32_t)strtol(args, &args, 10);
        const int32_t z = (int32_t)strtol(args, &args, 10);
        tile_text(r, x, y, z, text, sizeof(text));
        if (strcmp(text, args + 1) != 0 && strcmp(args, " ?") != 0) {
            printf("block entity %d %d %d: %s, expected %s\n", x, y, z, text, args + 1);
            fail(r, "block entity");
        }
        break;
    }
    case 'i':
        info_text(r, text, sizeof(text));
        if (strcmp(text, args) != 0) {
            printf("info %s\nexpected %s\n", text, args);
            fail(r, "info");
        }
        break;
    case '.':
        compare(r);
        r->step++;
        steps_run++;
        break;
    default:
        fail(r, "unknown line");
        break;
    }
}

static char *read_line(gzFile file)
{
    static char *line;
    static size_t capacity;
    size_t size = 0U;
    for (;;) {
        if (capacity - size < 65536U) {
            char *bigger = realloc(line, capacity + 1048576U);
            if (bigger == NULL) return NULL;
            line = bigger;
            capacity += 1048576U;
        }
        if (gzgets(file, line + size, (int)(capacity - size > 1048576U ? 1048576U : capacity - size))
            == NULL) {
            return NULL;
        }
        size += strlen(line + size);
        if (size != 0U && line[size - 1U] == '\n') {
            line[size - 1U] = '\0';
            return line;
        }
    }
}

static bool replay_file(const char *path)
{
    static Replay replay;
    gzFile file = strcmp(path, "-") == 0 ? gzdopen(0, "rb") : gzopen(path, "rb");
    bool ended = false;
    char *line = file == NULL ? NULL : read_line(file);
    if (line == NULL || strcmp(line, "mc188chunk 1") != 0) {
        printf("FAIL %s: not a chunk trace\n", path);
        if (file != NULL) (void)gzclose(file);
        return false;
    }
    memset(&replay, 0, sizeof(replay));
    replay.file = path;
    const long before = cases_run;
    while ((line = read_line(file)) != NULL) {
        if (strncmp(line, "case ", 5U) == 0) open_case(&replay, line + 5);
        else if (strncmp(line, "end ", 4U) == 0) ended = strtol(line + 4, NULL, 10) == cases_run - before;
        else replay_line(&replay, line);
    }
    close_case(&replay);
    (void)gzclose(file);
    if (!ended) printf("FAIL %s: the trace is cut short\n", path);
    return ended;
}

/* Malformed packets fail and change nothing. */
static bool check_errors(void)
{
    McError error;
    Mc188World *world = mc188_world_create(&error);
    static const unsigned char body[64] = {0};
    static const int32_t ids[] = {0x01, 0x03, 0x05, 0x07, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27,
        0x2B, 0x33, 0x35, 0x41, 0x44};
    bool ok = world != NULL;
    for (size_t i = 0U; ok && i < sizeof(ids) / sizeof(ids[0]); i++) {
        ok = !mc188_world_apply_packet(world, ids[i], NULL, 0U, &error) && error.code != MC_ERROR_NONE
            && !mc188_world_apply_packet(world, ids[i], body, sizeof(body), &error);
        if (!ok) printf("FAIL packet 0x%02x accepted a malformed body\n", (unsigned)ids[i]);
    }
    Mc188WorldInfo info;
    mc188_world_info(world, &info);
    ok = ok && info.age == 0 && info.spawn_y == 64 && info.difficulty == 2
        && mc188_world_light(world, 0, 10, 0, true) == 15
        && mc188_world_light(world, 0, 10, 0, false) == 0 && mc188_world_biome(world, 0, 0) == 1
        && mc188_world_section_revision(world, 0, 0, 0) == 0U
        && mc188_world_apply_packet(world, 0x02, body, 3U, &error);
    /* S24 at 0 0 0 with the block 25, then with an id that no block has */
    static const unsigned char event[11] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 25};
    static const unsigned char unknown[12] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 0xC8, 0x01};
    ok = ok && mc188_world_apply_packet(world, 0x24, event, sizeof(event), &error)
        && mc188_world_apply_packet(world, 0x24, unknown, sizeof(unknown), &error);
    mc188_world_destroy(world);
    if (!ok) puts("FAIL packets without a trace");
    return ok;
}

int main(int argc, char **argv)
{
    bool ok = check_errors();
    if (argc < 2) ok = replay_file("tests/fixtures/chunk188/random.trace.gz") && ok;
    for (int i = 1; i < argc; i++) ok = replay_file(argv[i]) && ok;
    const char *expect = getenv("MC_TRACE_EXPECT");
    if (expect != NULL && strtol(expect, NULL, 10) != cases_run) {
        printf("FAIL %ld cases replayed, expected %s\n", cases_run, expect);
        ok = false;
    }
    free(payload);
    ok = ok && cases_failed == 0 && cases_run > 0;
    printf("%s medium_188_chunk_test: %ld of %ld cases, %ld steps, %ld sections compared\n",
        ok ? "PASS" : "FAIL", cases_run - cases_failed, cases_run, steps_run, sections_compared);
    return ok ? 0 : 1;
}

#endif
