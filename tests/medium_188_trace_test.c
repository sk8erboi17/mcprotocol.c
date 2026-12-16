/* Replays traces of the vanilla 1.8.8 client on the protocol 47 physics of
 * api.c and compares every field and every packet of every tick, bit for bit.
 *
 *   medium_188_trace_test              the traces in MC_TRACE_DIR, by default
 *                                      tests/fixtures/physics188
 *   medium_188_trace_test FILE...      these traces ("-" is stdin)
 *
 * MC_TRACE_EXPECT fails the run unless exactly that many cases were replayed.
 * tools/physics188_oracle writes the traces and documents the format; they may
 * be gzipped. */

#include "api.h"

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
    puts("SKIP medium_188_trace_test: MEDIUM is not available in this build");
    return 0;
}
#else

#define MAX_LINE 65536
#define MAX_PACKETS 4096

typedef struct {
    Mc188World *world;
    Mc188Player *player;
    long seed;
    long tick;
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

static uint64_t next_hex(char **cursor)
{
    return strtoull(*cursor, cursor, 16);
}

static long next_int(char **cursor)
{
    return strtol(*cursor, cursor, 10);
}

static double next_double(char **cursor)
{
    return bits_double(next_hex(cursor));
}

static float next_float(char **cursor)
{
    return bits_float(next_hex(cursor));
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

static void check_state(Replay *r, char *cursor)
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
        if (i == 9U || (i >= 6U && i <= 8U)) {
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

static void run_line(Replay *r, char *line)
{
    char *cursor = line;
    while (*cursor != '\0' && *cursor != ' ') cursor++;
    if (*cursor == ' ') *cursor++ = '\0';
    if (strcmp(line, "case") == 0) {
        open_case(r, next_int(&cursor));
        return;
    }
    if (r->failed || r->player == NULL) return;
    McError error;
    if (strcmp(line, "L") == 0) {
        const int32_t x = (int32_t)next_int(&cursor), z = (int32_t)next_int(&cursor);
        if (!mc188_world_set_chunk_loaded(r->world, x, z, next_int(&cursor) != 0, &error)) {
            fail(r, "set_chunk_loaded");
        }
    } else if (strcmp(line, "B") == 0) {
        const int32_t x = (int32_t)next_int(&cursor), y = (int32_t)next_int(&cursor);
        const int32_t z = (int32_t)next_int(&cursor);
        if (!mc188_world_set_block(r->world, x, y, z, (int32_t)next_int(&cursor), &error)) {
            fail(r, "set_block");
        }
    } else if (strcmp(line, "T") == 0) {
        const int32_t x = (int32_t)next_int(&cursor), y = (int32_t)next_int(&cursor);
        mc188_world_touch_block_bounds(r->world, x, y, (int32_t)next_int(&cursor));
    } else if (strcmp(line, "W") == 0) {
        const double x = next_double(&cursor), z = next_double(&cursor);
        mc188_world_set_border(r->world, x, z, next_double(&cursor));
    } else if (strcmp(line, "D") == 0) {
        mc188_world_set_difficulty(r->world, (int32_t)next_int(&cursor));
    } else if (strcmp(line, "E") == 0) {
        Mc188Aabb boxes[16];
        const size_t count = (size_t)next_int(&cursor);
        for (size_t i = 0; i < count && i < 16U; i++) {
            boxes[i].min_x = next_double(&cursor);
            boxes[i].min_y = next_double(&cursor);
            boxes[i].min_z = next_double(&cursor);
            boxes[i].max_x = next_double(&cursor);
            boxes[i].max_y = next_double(&cursor);
            boxes[i].max_z = next_double(&cursor);
        }
        if (count > 16U || !mc188_world_set_solid_entities(r->world, boxes, count, &error)) {
            fail(r, "set_solid_entities");
        }
    } else if (strcmp(line, "J") == 0) {
        Mc188State s;
        memset(&s, 0, sizeof(s));
        s.x = next_double(&cursor);
        s.y = next_double(&cursor);
        s.z = next_double(&cursor);
        mc188_player_reset(r->player, &s);
    } else if (strcmp(line, "tp") == 0) {
        const double x = next_double(&cursor), y = next_double(&cursor), z = next_double(&cursor);
        const float yaw = next_float(&cursor), pitch = next_float(&cursor);
        mc188_player_teleport(r->player, x, y, z, yaw, pitch, (uint8_t)next_int(&cursor), capture, r);
    } else if (strcmp(line, "v") == 0) {
        const int16_t x = (int16_t)next_int(&cursor), y = (int16_t)next_int(&cursor);
        mc188_player_velocity(r->player, x, y, (int16_t)next_int(&cursor));
    } else if (strcmp(line, "x") == 0) {
        const float x = next_float(&cursor), y = next_float(&cursor);
        mc188_player_explosion(r->player, x, y, next_float(&cursor));
    } else if (strcmp(line, "ab") == 0) {
        const uint8_t flags = (uint8_t)next_int(&cursor);
        const float fly = next_float(&cursor);
        mc188_player_set_abilities(r->player, flags, fly, next_float(&cursor));
    } else if (strcmp(line, "h") == 0) {
        const float health = next_float(&cursor);
        mc188_player_set_health(r->player, health, (int32_t)next_int(&cursor));
    } else if (strcmp(line, "ef") == 0) {
        const int32_t jump = (int32_t)next_int(&cursor);
        mc188_player_set_effects(r->player, jump, next_int(&cursor) != 0);
    } else if (strcmp(line, "md") == 0) {
        mc188_player_set_entity_flags(r->player, (uint8_t)next_int(&cursor));
    } else if (strcmp(line, "ds") == 0) {
        mc188_player_set_depth_strider(r->player, (int32_t)next_int(&cursor));
    } else if (strcmp(line, "sp") == 0) {
        mc188_player_set_spectator(r->player, next_int(&cursor) != 0);
    } else if (strcmp(line, "at") == 0) {
        Mc188Modifier modifiers[MC188_MAX_MODIFIERS];
        const double base = next_double(&cursor);
        const size_t count = (size_t)next_int(&cursor);
        for (size_t i = 0; i < count && i < MC188_MAX_MODIFIERS; i++) {
            modifiers[i].uuid_msb = next_hex(&cursor);
            modifiers[i].uuid_lsb = next_hex(&cursor);
            modifiers[i].amount = next_double(&cursor);
            modifiers[i].operation = (uint8_t)next_int(&cursor);
        }
        if (!mc188_player_set_speed_attribute(r->player, base, modifiers, count)) {
            fail(r, "set_speed_attribute");
        }
    } else if (strcmp(line, "hit") == 0) {
        const bool accepts = next_int(&cursor) != 0;
        mc188_player_attack(r->player, accepts, (int32_t)next_int(&cursor));
    } else if (strcmp(line, "I") == 0) {
        Mc188Input in;
        memset(&in, 0, sizeof(in));
        const long keys = next_int(&cursor);
        in.forward = (keys & 1) != 0;
        in.backward = (keys & 2) != 0;
        in.left = (keys & 4) != 0;
        in.right = (keys & 8) != 0;
        in.jump = (keys & 16) != 0;
        in.sneak = (keys & 32) != 0;
        in.sprint = (keys & 64) != 0;
        in.yaw = next_float(&cursor);
        in.pitch = next_float(&cursor);
        in.using_item = next_int(&cursor) != 0;
        r->tick++;
        ticks_run++;
        if (!mc188_player_tick(r->player, &in, capture, r, &error)) fail(r, "tick");
    } else if (strcmp(line, "S") == 0) {
        check_state(r, cursor);
    } else if (strcmp(line, "P") == 0) {
        /* cursor is past the separating space; packets start with one */
        const char *want = cursor;
        const char *got = r->packets_size == 0U ? "" : r->packets + 1;
        if (strcmp(want, got) != 0) {
            printf("  sent    %s\n  vanilla %s\n", got, want);
            fail(r, "packets differ");
        }
        r->packets_size = 0U;
        r->packets[0] = '\0';
    } else if (strcmp(line, "G") == 0) {
        const int32_t x0 = (int32_t)next_int(&cursor), y = (int32_t)next_int(&cursor);
        const int32_t z0 = (int32_t)next_int(&cursor);
        for (int32_t x = x0; x <= x0 + 6; x++) {
            for (int32_t z = z0; z <= z0 + 6; z++) {
                const int32_t got = mc188_world_get_block(r->world, x, y, z);
                const int32_t want = (int32_t)next_int(&cursor);
                if (got == want) continue;
                char text[96];
                (void)snprintf(text, sizeof(text), "block %d %d %d is %d:%d, vanilla %d:%d",
                    (int)x, (int)y, (int)z, (int)(got >> 4), (int)(got & 15), (int)(want >> 4),
                    (int)(want & 15));
                fail(r, text);
            }
        }
    } else {
        fail(r, "unknown record");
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
            header = strcmp(line, "mc188trace 1") == 0;
            if (!header) break;
        } else if (strcmp(line, "end") == 0) {
            ended = true;
        } else {
            run_line(&r, line);
        }
    }
    close_case(&r);
    (void)gzclose(file);
    if (!ended) printf("FAIL %s: not a complete mc188trace\n", path);
    return ended;
}

static int by_name(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

static bool replay_directory(const char *path)
{
    DIR *directory = opendir(path);
    if (directory == NULL) {
        printf("FAIL %s: cannot open\n", path);
        return false;
    }
    char *names[256];
    size_t count = 0U;
    for (struct dirent *entry = readdir(directory); entry != NULL; entry = readdir(directory)) {
        if (strstr(entry->d_name, ".trace") == NULL || count == 256U) continue;
        const size_t size = strlen(path) + strlen(entry->d_name) + 2U;
        names[count] = malloc(size);
        if (names[count] == NULL) abort();
        (void)snprintf(names[count++], size, "%s/%s", path, entry->d_name);
    }
    (void)closedir(directory);
    qsort(names, count, sizeof(names[0]), by_name);
    bool ok = count != 0U;
    if (!ok) printf("FAIL %s: no traces\n", path);
    for (size_t i = 0; i < count; i++) {
        ok = replay(names[i]) && ok;
        free(names[i]);
    }
    return ok;
}

int main(int argc, char **argv)
{
    bool ok = true;
    if (argc > 1) {
        for (int i = 1; i < argc; i++) ok = replay(argv[i]) && ok;
    } else {
        const char *directory = getenv("MC_TRACE_DIR");
        ok = replay_directory(directory == NULL || *directory == '\0'
            ? "tests/fixtures/physics188" : directory);
    }
    const char *expect = getenv("MC_TRACE_EXPECT");
    if (expect != NULL && *expect != '\0' && strtol(expect, NULL, 10) != cases_run) {
        printf("FAIL expected %s cases, replayed %ld\n", expect, cases_run);
        ok = false;
    }
    printf("%s medium_188_trace_test: %ld of %ld cases, %ld ticks\n",
        ok && cases_failed == 0 ? "PASS" : "FAIL", cases_run - cases_failed, cases_run, ticks_run);
    return ok && cases_failed == 0 ? 0 : 1;
}

#endif
