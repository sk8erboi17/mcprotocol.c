/* Replays traces of the vanilla 1.8.8 client's pistons on api.c and compares,
 * bit for bit, the player, his packets, the blocks and the moving blocks of
 * every tick.
 *
 *   medium_188_piston_test              the traces in MC_TRACE_DIR, by default
 *                                       tests/fixtures/piston188
 *   medium_188_piston_test FILE...      these traces ("-" is stdin)
 *
 * MC_TRACE_EXPECT fails the run unless exactly that many cases were replayed.
 * tools/physics188_oracle/src/PistonOracle.java writes the traces and documents
 * the format; they may be gzipped.
 *
 * Built with -DMC188_PISTON_INTERNALS (pistons.sh does) it includes api.c and
 * also compares what the public API does not show: the collision boxes and the
 * shared bounds of the moving blocks, and the block entities that have lost
 * their chunk. Only that build replays raw block writes. */

#ifdef MC188_PISTON_INTERNALS
#include "api.c"
#else
#include "api.h"
#endif

#include <dirent.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <zlib.h>

#if !MC_MEDIUM_AVAILABLE
int main(void)
{
    puts("SKIP medium_188_piston_test: MEDIUM is not available in this build");
    return 0;
}
#else

#define MAX_LINE (1 << 20)
#define MAX_PACKETS 4096
#define MAX_MOVING 4096

typedef struct {
    Mc188World *world;
    Mc188Player *player;
    long seed;
    long tick;
    int32_t low[3], size[3]; /* the region compared */
    char packets[MAX_PACKETS]; /* " id:hex" for each packet since the last P */
    size_t packets_size;
    bool failed;
    const char *file;
} Replay;

static long cases_run, cases_failed, ticks_run;

static double bits_double(uint64_t bits)
{
    double value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static uint64_t double_bits(double value)
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static float bits_float(uint64_t bits)
{
    const uint32_t narrow = (uint32_t)bits;
    float value;
    memcpy(&value, &narrow, sizeof(value));
    return value;
}

static uint32_t float_bits(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

/* ---- a line is a keyword and numbers ---- */

static bool number_missing; /* a damaged line must not read as zeros */

static uint64_t next_hex(char **cursor)
{
    const char *start = *cursor;
    const uint64_t value = strtoull(start, cursor, 16);
    if (*cursor == start) number_missing = true;
    return value;
}

static int32_t next_int(char **cursor)
{
    const char *start = *cursor;
    const long value = strtol(start, cursor, 10);
    if (*cursor == start) number_missing = true;
    return (int32_t)value;
}

static double next_double(char **cursor)
{
    return bits_double(next_hex(cursor));
}

static float next_float(char **cursor)
{
    return bits_float(next_hex(cursor));
}

static void next_pos(char **cursor, int32_t pos[3])
{
    for (int i = 0; i < 3; i++) pos[i] = next_int(cursor);
}

static void fail(Replay *r, const char *what)
{
    if (!r->failed) {
        printf("FAIL %s case %ld tick %ld: %s\n", r->file, r->seed, r->tick, what);
        cases_failed++;
    }
    r->failed = true;
}

static void capture(void *userdata, int32_t packet_id, const unsigned char *payload, size_t size)
{
    Replay *r = userdata;
    if (r->packets_size + size * 2U + 16U > sizeof(r->packets)) {
        fail(r, "too many packets");
        return;
    }
    r->packets_size += (size_t)snprintf(r->packets + r->packets_size, 16U, " %x:", (unsigned)packet_id);
    for (size_t i = 0; i < size; i++) {
        r->packets_size += (size_t)snprintf(r->packets + r->packets_size, 3U, "%02x", payload[i]);
    }
}

static void close_case(Replay *r)
{
    mc188_player_destroy(r->player);
    mc188_world_destroy(r->world);
    r->player = NULL;
    r->world = NULL;
}

static void open_case(Replay *r, long seed)
{
    close_case(r);
    r->seed = seed;
    r->tick = 0;
    r->failed = false;
    r->packets_size = 0U;
    r->packets[0] = '\0';
    McError error;
    r->world = mc188_world_create(&error);
    r->player = r->world == NULL ? NULL : mc188_player_create(r->world, &error);
    if (r->player == NULL) {
        fail(r, mc_error_name(error.code));
        return;
    }
    mc188_world_set_bounds_mode(r->world, MC188_BOUNDS_SHARED);
    mc188_player_set_entity_id(r->player, 4711);
    cases_run++;
}

static void check_player(Replay *r, char *cursor)
{
    static const char *const names[] = {
        "x", "y", "z", "motion_x", "motion_y", "motion_z", "yaw", "pitch", "fall_distance", "flags",
        "box.min_x", "box.min_y", "box.min_z", "box.max_x", "box.max_y", "box.max_z"
    };
    Mc188State s;
    mc188_player_state(r->player, &s);
    const Mc188Aabb b = mc188_player_box(r->player);
    const uint64_t flags = (s.on_ground ? 1U : 0U) | (s.sprinting ? 2U : 0U) | (s.sneaking ? 4U : 0U)
        | (s.flying ? 8U : 0U) | (s.collided_horizontally ? 16U : 0U)
        | (s.collided_vertically ? 32U : 0U) | (s.in_water ? 64U : 0U) | (s.in_web ? 128U : 0U);
    const uint64_t got[] = {
        double_bits(s.x), double_bits(s.y), double_bits(s.z), double_bits(s.motion_x),
        double_bits(s.motion_y), double_bits(s.motion_z), float_bits(s.yaw), float_bits(s.pitch),
        float_bits(s.fall_distance), flags, double_bits(b.min_x), double_bits(b.min_y),
        double_bits(b.min_z), double_bits(b.max_x), double_bits(b.max_y), double_bits(b.max_z)
    };
    for (size_t i = 0; i < sizeof(got) / sizeof(got[0]); i++) {
        const uint64_t want = i == 9U ? (uint64_t)next_int(&cursor) : next_hex(&cursor);
        if (want == got[i]) continue;
        char text[160];
        if (i >= 6U && i <= 9U) {
            (void)snprintf(text, sizeof(text), "%s is %" PRIx64 " (%g), vanilla %" PRIx64 " (%g)",
                names[i], got[i], (double)bits_float(got[i]), want, (double)bits_float(want));
        } else {
            (void)snprintf(text, sizeof(text), "%s is %" PRIx64 " (%.17g), vanilla %" PRIx64 " (%.17g)",
                names[i], got[i], bits_double(got[i]), want, bits_double(want));
        }
        fail(r, text);
        return;
    }
}

/* M: World.tickableTileEntities. The public API shows those in a chunk. */
static void check_moving(Replay *r, char *cursor)
{
    static Mc188MovingBlock blocks[MAX_MOVING];
    const size_t count = mc188_world_moving_blocks(r->world, blocks, MAX_MOVING);
    const int32_t total = next_int(&cursor);
    size_t shown = 0;
#ifdef MC188_PISTON_INTERNALS
    if ((size_t)total != r->world->piston_count) fail(r, "number of ticking block entities");
#endif
    for (int32_t i = 0; i < total && !r->failed; i++) {
        int32_t pos[3];
        next_pos(&cursor, pos);
        const int32_t state = next_int(&cursor), side = next_int(&cursor);
        const bool extending = next_int(&cursor) != 0, head = next_int(&cursor) != 0;
        const uint32_t previous = (uint32_t)next_hex(&cursor), progress = (uint32_t)next_hex(&cursor);
        const bool in_chunk = next_int(&cursor) != 0, valid = next_int(&cursor) != 0;
#ifdef MC188_PISTON_INTERNALS
        const struct Mc47Piston *t = &r->world->pistons[i];
        if (t->x != pos[0] || t->y != pos[1] || t->z != pos[2] || t->state != state
            || (int32_t)t->facing != side || t->extending != extending || t->head != head
            || float_bits(t->last_progress) != previous || float_bits(t->progress) != progress
            || t->in_chunk != in_chunk || t->invalid == valid) {
            fail(r, "ticking block entities");
        }
#else
        (void)valid;
#endif
        if (!in_chunk) continue;
        const Mc188MovingBlock *b = &blocks[shown++];
        if (shown > count || b->x != pos[0] || b->y != pos[1] || b->z != pos[2] || b->state != state
            || b->side != side || b->extending != extending || b->head != head
            || float_bits(b->prev_progress) != previous || float_bits(b->progress) != progress) {
            char text[160];
            (void)snprintf(text, sizeof(text), "moving block %d of %d, %d:%d at %d %d %d, differs",
                (int)shown, (int)count, (int)(state >> 4), (int)(state & 15), (int)pos[0], (int)pos[1],
                (int)pos[2]);
            fail(r, text);
        }
    }
    if (shown != count) fail(r, "number of moving blocks");
}

#ifdef MC188_PISTON_INTERNALS
static void check_doubles(Replay *r, const char *what, const int32_t pos[3], const double *got,
    char **cursor)
{
    for (int i = 0; i < 6; i++) {
        const double want = next_double(cursor);
        if (double_bits(want) == double_bits(got[i])) continue;
        char text[160];
        (void)snprintf(text, sizeof(text), "%s at %d %d %d: number %d is %.17g, vanilla %.17g", what,
            (int)pos[0], (int)pos[1], (int)pos[2], i, got[i], want);
        fail(r, text);
    }
}

/* X and Y; the bounds both leave behind are put back, as the oracle does. */
static void check_box(Replay *r, char *cursor, bool bounds)
{
    static double before[256][6];
    Mc188World *w = r->world;
    memcpy(before, w->bounds, sizeof(before));
    int32_t pos[3];
    next_pos(&cursor, pos);
    if (bounds) {
        const Mc47Piston *t = mc47_piston_at(w, pos[0], pos[1], pos[2]);
        mc47_state_bounds(w, MC47_ID_PISTON_MOVING, pos[0], pos[1], pos[2]);
        check_doubles(r, "bounds of the moving block", pos, w->bounds[MC47_ID_PISTON_MOVING], &cursor);
        check_doubles(r, "bounds of the carried block", pos, w->bounds[t == NULL ? 1 : t->state >> 4],
            &cursor);
    } else {
        Mc188Aabb box;
        const bool solid = mc47_collision_box(w, pos[0], pos[1], pos[2], MC47_ID_PISTON_MOVING << 4, &box);
        if (solid != (*cursor == ' ')) fail(r, solid ? "a box vanilla does not have" : "a box is missing");
        else if (solid) {
            const double got[6] = {box.min_x, box.min_y, box.min_z, box.max_x, box.max_y, box.max_z};
            check_doubles(r, "collision box", pos, got, &cursor);
        }
    }
    memcpy(w->bounds, before, sizeof(before));
}
#endif

static void check_region(Replay *r, char *cursor)
{
    uint64_t hash = UINT64_C(0xcbf29ce484222325);
    for (int32_t y = r->low[1]; y < r->low[1] + r->size[1]; y++) {
        for (int32_t z = r->low[2]; z < r->low[2] + r->size[2]; z++) {
            for (int32_t x = r->low[0]; x < r->low[0] + r->size[0]; x++) {
                hash = (hash ^ (uint64_t)mc188_world_get_block(r->world, x, y, z)) * UINT64_C(0x100000001b3);
            }
        }
    }
    if (hash != next_hex(&cursor)) fail(r, "blocks changed that vanilla does not change");
}

static void check_blocks(Replay *r, char *cursor)
{
    while (*cursor == ' ') {
        int32_t pos[3];
        next_pos(&cursor, pos);
        const int32_t want = next_int(&cursor);
        const int32_t got = mc188_world_get_block(r->world, pos[0], pos[1], pos[2]);
        if (got == want) continue;
        char text[96];
        (void)snprintf(text, sizeof(text), "block %d %d %d is %d:%d, vanilla %d:%d", (int)pos[0],
            (int)pos[1], (int)pos[2], (int)(got >> 4), (int)(got & 15), (int)(want >> 4), (int)(want & 15));
        fail(r, text);
    }
}

static void set_block(Replay *r, char *cursor)
{
    McError error;
    int32_t pos[3];
    next_pos(&cursor, pos);
    if (!mc188_world_set_block(r->world, pos[0], pos[1], pos[2], next_int(&cursor), &error)) {
        fail(r, "set_block");
    }
}

static void run_line(Replay *r, char *line)
{
    char *cursor = line;
    while (*cursor != '\0' && *cursor != ' ') cursor++;
    const bool more = *cursor == ' ';
    if (strncmp(line, "case ", 5U) == 0) {
        open_case(r, next_int(&cursor));
        return;
    }
    if (r->failed || r->player == NULL) return;
    /* the cursor stays on the space before the first number */
    char name[8] = {0};
    if ((size_t)(cursor - line) >= sizeof(name)) {
        fail(r, "unknown record");
        return;
    }
    memcpy(name, line, (size_t)(cursor - line));
    McError error;
    int32_t pos[3];
    if (strcmp(name, "A") == 0) {
        next_pos(&cursor, r->low);
        next_pos(&cursor, r->size);
    } else if (strcmp(name, "L") == 0) {
        const int32_t x = next_int(&cursor), z = next_int(&cursor);
        if (!mc188_world_set_chunk_loaded(r->world, x, z, next_int(&cursor) != 0, &error)) {
            fail(r, "set_chunk_loaded");
        }
    } else if (strcmp(name, "B") == 0 || strcmp(name, "c") == 0) {
        set_block(r, cursor);
    } else if (strcmp(name, "R") == 0) {
#ifdef MC188_PISTON_INTERNALS
        next_pos(&cursor, pos);
        if (!mc47_set_block(r->world, pos[0], pos[1], pos[2], next_int(&cursor))) fail(r, "raw block");
#else
        fail(r, "raw writes need MC188_PISTON_INTERNALS");
#endif
    } else if (strcmp(name, "e") == 0) {
        next_pos(&cursor, pos);
        const int32_t block = next_int(&cursor);
        const uint8_t data1 = (uint8_t)next_int(&cursor), data2 = (uint8_t)next_int(&cursor);
        if (!mc188_world_block_event(r->world, pos[0], pos[1], pos[2], block, data1, data2, &error)) {
            fail(r, "block_event");
        }
    } else if (strcmp(name, "T") == 0) {
        next_pos(&cursor, pos);
        mc188_world_touch_block_bounds(r->world, pos[0], pos[1], pos[2]);
    } else if (strcmp(name, "W") == 0) {
        const double x = next_double(&cursor), z = next_double(&cursor);
        mc188_world_set_border(r->world, x, z, next_double(&cursor));
    } else if (strcmp(name, "J") == 0) {
        Mc188State s;
        memset(&s, 0, sizeof(s));
        s.x = next_double(&cursor);
        s.y = next_double(&cursor);
        s.z = next_double(&cursor);
        mc188_player_reset(r->player, &s);
    } else if (strcmp(name, "tp") == 0) {
        const double x = next_double(&cursor), y = next_double(&cursor), z = next_double(&cursor);
        const float yaw = next_float(&cursor), pitch = next_float(&cursor);
        mc188_player_teleport(r->player, x, y, z, yaw, pitch, (uint8_t)next_int(&cursor), capture, r);
    } else if (strcmp(name, "v") == 0) {
        next_pos(&cursor, pos);
        mc188_player_velocity(r->player, (int16_t)pos[0], (int16_t)pos[1], (int16_t)pos[2]);
    } else if (strcmp(name, "ab") == 0) {
        const uint8_t flags = (uint8_t)next_int(&cursor);
        const float fly = next_float(&cursor);
        mc188_player_set_abilities(r->player, flags, fly, next_float(&cursor));
    } else if (strcmp(name, "sp") == 0) {
        mc188_player_set_spectator(r->player, next_int(&cursor) != 0);
    } else if (strcmp(name, "I") == 0) {
        Mc188Input in;
        memset(&in, 0, sizeof(in));
        const int32_t keys = next_int(&cursor);
        in.forward = (keys & 1) != 0;
        in.backward = (keys & 2) != 0;
        in.left = (keys & 4) != 0;
        in.right = (keys & 8) != 0;
        in.jump = (keys & 16) != 0;
        in.sneak = (keys & 32) != 0;
        in.sprint = (keys & 64) != 0;
        in.yaw = next_float(&cursor);
        in.pitch = next_float(&cursor);
        r->tick++;
        ticks_run++;
        if (!mc188_world_tick(r->world, r->player, &in, capture, r, &error)) fail(r, "tick");
    } else if (strcmp(name, "S") == 0) {
        check_player(r, cursor);
    } else if (strcmp(name, "P") == 0) {
        /* both lists start with a space, unless they are empty */
        if (strcmp(cursor, r->packets) != 0) {
            printf("  sent   %s\n  vanilla%s\n", r->packets, cursor);
            fail(r, "packets differ");
        }
        r->packets_size = 0U;
        r->packets[0] = '\0';
    } else if (strcmp(name, "M") == 0) {
        check_moving(r, cursor);
    } else if (strcmp(name, "D") == 0) {
        check_blocks(r, cursor);
    } else if (strcmp(name, "H") == 0) {
        check_region(r, cursor);
    } else if (strcmp(name, "X") == 0 || strcmp(name, "Y") == 0) {
#ifdef MC188_PISTON_INTERNALS
        check_box(r, cursor, name[0] == 'Y');
#endif
    } else {
        fail(r, more ? "unknown record" : "empty record");
    }
}

static bool replay(const char *path)
{
    static char line[MAX_LINE];
    gzFile file = strcmp(path, "-") == 0 ? gzdopen(STDIN_FILENO, "rb") : gzopen(path, "rb");
    if (file == NULL) {
        printf("FAIL %s: cannot open\n", path);
        return false;
    }
    Replay r;
    memset(&r, 0, sizeof(r));
    r.file = path;
    bool header = false, ended = false;
    while (gzgets(file, line, MAX_LINE) != NULL) {
        line[strcspn(line, "\r\n")] = '\0';
        if (!header) {
            header = strcmp(line, "mc188piston 1") == 0;
            if (!header) break;
        } else if (strcmp(line, "end") == 0) {
            ended = true;
        } else {
            run_line(&r, line);
            if (number_missing) fail(&r, "a damaged line");
            number_missing = false;
        }
    }
    close_case(&r);
    (void)gzclose(file);
    if (!ended) printf("FAIL %s: not a complete mc188piston trace\n", path);
    return ended;
}

static bool replay_directory(const char *path)
{
    DIR *directory = opendir(path);
    if (directory == NULL) {
        printf("FAIL %s: cannot open\n", path);
        return false;
    }
    bool ok = true;
    size_t count = 0U;
    for (struct dirent *entry = readdir(directory); entry != NULL; entry = readdir(directory)) {
        if (strstr(entry->d_name, ".trace") == NULL) continue;
        const size_t size = strlen(path) + strlen(entry->d_name) + 2U;
        char *name = malloc(size);
        if (name == NULL) abort();
        (void)snprintf(name, size, "%s/%s", path, entry->d_name);
        ok = replay(name) && ok;
        free(name);
        count++;
    }
    (void)closedir(directory);
    if (count == 0U) printf("FAIL %s: no traces\n", path);
    return ok && count != 0U;
}

/* ---- what no trace shows ---- */

#define CHECK(what) do { \
        if (!(what)) { \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #what); \
            ok = false; \
        } \
    } while (0)

static void ignore(void *userdata, int32_t packet_id, const unsigned char *payload, size_t size)
{
    (void)userdata;
    (void)packet_id;
    (void)payload;
    (void)size;
}

/* A piston at 0 63 0 lifts a block with the player on it; his height after. */
static double lift(Mc188BoundsMode mode, int32_t state)
{
    McError error;
    Mc188World *world = mc188_world_create(&error);
    Mc188Player *player = world == NULL ? NULL : mc188_player_create(world, &error);
    if (player == NULL) abort();
    Mc188State s;
    memset(&s, 0, sizeof(s));
    s.x = 0.5;
    s.y = 65.0;
    s.z = 0.5;
    mc188_world_set_bounds_mode(world, mode);
    bool ok = mc188_world_set_block(world, 0, 63, 0, 33 << 4 | 1, &error)
        && mc188_world_set_block(world, 0, 64, 0, state, &error);
    mc188_player_reset(player, &s);
    ok = ok && mc188_world_block_event(world, 0, 63, 0, 33, 0, 1, &error);
    Mc188Input input;
    memset(&input, 0, sizeof(input));
    for (int i = 0; i < 20 && ok; i++) ok = mc188_world_tick(world, player, &input, ignore, NULL, &error);
    ok = ok && mc188_world_get_block(world, 0, 65, 0) == state
        && mc188_world_moving_blocks(world, NULL, 0U) == 0U;
    mc188_player_state(player, &s);
    mc188_player_destroy(player);
    mc188_world_destroy(world);
    return ok && s.on_ground ? s.y : -1.0;
}

static bool check_api(void)
{
    bool ok = true;
    McError error;
    CHECK(!mc188_world_block_event(NULL, 0, 64, 0, 33, 0, 1, &error)
        && error.code == MC_ERROR_INVALID_ARGUMENT);
    CHECK(mc188_world_moving_blocks(NULL, NULL, 0U) == 0U);

    Mc188World *world = mc188_world_create(&error);
    if (world == NULL) abort();
    CHECK(mc188_world_set_block(world, 0, 64, 0, 33 << 4 | 5, &error));
    CHECK(mc188_world_set_block(world, 1, 64, 0, 16, &error));
    CHECK(mc188_world_block_event(world, 0, 64, 0, 33, 0, 5, &error));
    Mc188MovingBlock blocks[2];
    memset(blocks, 0, sizeof(blocks));
    /* the count is of them all, also when they do not fit */
    CHECK(mc188_world_moving_blocks(world, NULL, 2U) == 2U);
    CHECK(mc188_world_moving_blocks(world, blocks, 1U) == 2U);
    CHECK(blocks[0].x == 2 && blocks[0].state == 16 && blocks[0].side == 5 && blocks[0].extending);
    CHECK(blocks[1].state == 0);
    CHECK(mc188_world_get_block(world, 2, 64, 0) == (36 << 4 | 5));
    /* a block change takes the moving block away, so it never lands */
    CHECK(mc188_world_set_block(world, 2, 64, 0, 0, &error));
    CHECK(mc188_world_moving_blocks(world, blocks, 2U) == 1U && blocks[0].state == (34 << 4 | 5));
    mc188_world_destroy(world);

    /* An upper slab on the move: FRESH gives it its own half. */
    CHECK(lift(MC188_BOUNDS_FRESH, 16) == 66.0);
    CHECK(lift(MC188_BOUNDS_SHARED, 16) == 66.0);
    CHECK(lift(MC188_BOUNDS_FRESH, 44 << 4 | 8) == 66.0);
    return ok;
}

int main(int argc, char **argv)
{
    bool ok = true;
    if (argc > 1) {
        for (int i = 1; i < argc; i++) ok = replay(argv[i]) && ok;
    } else {
        ok = check_api();
        const char *directory = getenv("MC_TRACE_DIR");
        ok = replay_directory(directory == NULL || *directory == '\0'
            ? "tests/fixtures/piston188" : directory) && ok;
    }
    const char *expect = getenv("MC_TRACE_EXPECT");
    if (expect != NULL && *expect != '\0' && strtol(expect, NULL, 10) != cases_run) {
        printf("FAIL expected %s cases, replayed %ld\n", expect, cases_run);
        ok = false;
    }
    printf("%s medium_188_piston_test: %ld of %ld cases, %ld ticks\n",
        ok && cases_failed == 0 ? "PASS" : "FAIL", cases_run - cases_failed, cases_run, ticks_run);
    return ok && cases_failed == 0 ? 0 : 1;
}

#endif
