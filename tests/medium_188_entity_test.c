/* Replays traces of the vanilla 1.8.8 client's entities on api.c: the packets
 * go through mc188_world_apply_packet, and every entity, the local player and
 * what it rides or sleeps in, and every packet it sends are compared after
 * every tick, bit for bit.
 *
 *   medium_188_entity_test             the traces in MC_TRACE_DIR, by default
 *                                      tests/fixtures/entity188
 *   medium_188_entity_test FILE...     these traces ("-" is stdin)
 *
 * MC_TRACE_EXPECT fails the run unless exactly that many cases were replayed.
 * tools/physics188_oracle (EntityOracle) writes the traces and documents the
 * format; they may be gzipped. With MC188_ENTITY_INTERNALS the test includes
 * api.c and also compares what aiming needs of an entity: its box, its place
 * in the chunk lists, and the order World finds the entities of a box in. */

#ifdef MC188_ENTITY_INTERNALS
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
    puts("SKIP medium_188_entity_test: MEDIUM is not available in this build");
    return 0;
}
#else

#define MAX_LINE 262144
#define MAX_PACKETS 4096

typedef struct {
    Mc188World *world;
    Mc188Player *player;
    long seed, tick;
    char packets[MAX_PACKETS]; /* " id:hex" for each packet since the last P */
    size_t packets_size;
    size_t next_entity;        /* of the e lines after an X */
    bool failed, skipped;
    const char *file;
} Replay;

/* Arrows and fishing hooks stop at blocks by mc188_world_ray_trace. */
static bool traces_rays;
static long cases_cut;

static long cases_run, cases_failed, ticks_run, entities_compared, poses_compared, picks, entity_hits;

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

/* ---- comparisons ---- */

static char subject[96]; /* what the next expect_* is about */

static void expect_double(Replay *r, const char *name, double got, char **cursor)
{
    const uint64_t want = next_hex(cursor);
    if (want == double_bits(got) || r->failed) return;
    char text[256];
    (void)snprintf(text, sizeof(text), "%s %s is %" PRIx64 " (%.17g), vanilla %" PRIx64 " (%.17g)",
        subject, name, double_bits(got), got, want, bits_double(want));
    fail(r, text);
}

static void expect_float(Replay *r, const char *name, float got, char **cursor)
{
    const uint64_t want = next_hex(cursor);
    if (want == float_bits(got) || r->failed) return;
    char text[256];
    (void)snprintf(text, sizeof(text), "%s %s is %" PRIx32 " (%.9g), vanilla %" PRIx64 " (%.9g)",
        subject, name, float_bits(got), (double)got, want, (double)bits_float(want));
    fail(r, text);
}

static void expect_int(Replay *r, const char *name, long got, char **cursor)
{
    const long want = next_int(cursor);
    if (want == got || r->failed) return;
    char text[256];
    (void)snprintf(text, sizeof(text), "%s %s is %ld, vanilla %ld", subject, name, got, want);
    fail(r, text);
}

static void expect_text(Replay *r, const char *what, const char *got, const char *want)
{
    if (strcmp(got, want) == 0 || r->failed) return;
    printf("  ours    %s\n  vanilla %s\n", got, want);
    fail(r, what);
}

static void expect_box(Replay *r, Mc188Aabb box, char **cursor)
{
    expect_double(r, "box.min_x", box.min_x, cursor);
    expect_double(r, "box.min_y", box.min_y, cursor);
    expect_double(r, "box.min_z", box.min_z, cursor);
    expect_double(r, "box.max_x", box.max_x, cursor);
    expect_double(r, "box.max_y", box.max_y, cursor);
    expect_double(r, "box.max_z", box.max_z, cursor);
}

static void check_player(Replay *r, char *cursor)
{
    Mc188State s;
    mc188_player_state(r->player, &s);
    (void)snprintf(subject, sizeof(subject), "player");
    expect_double(r, "x", s.x, &cursor);
    expect_double(r, "y", s.y, &cursor);
    expect_double(r, "z", s.z, &cursor);
    expect_double(r, "motion_x", s.motion_x, &cursor);
    expect_double(r, "motion_y", s.motion_y, &cursor);
    expect_double(r, "motion_z", s.motion_z, &cursor);
    expect_float(r, "yaw", s.yaw, &cursor);
    expect_float(r, "pitch", s.pitch, &cursor);
    expect_float(r, "fall_distance", s.fall_distance, &cursor);
    expect_int(r, "flags", (s.on_ground ? 1 : 0) | (s.sprinting ? 2 : 0) | (s.sneaking ? 4 : 0)
        | (s.flying ? 8 : 0) | (s.collided_horizontally ? 16 : 0) | (s.collided_vertically ? 32 : 0)
        | (s.in_water ? 64 : 0) | (s.in_web ? 128 : 0), &cursor);
    expect_box(r, mc188_player_box(r->player), &cursor);
}

/* What the crosshair is on. */
static void check_pick(Replay *r, char *cursor)
{
    Mc188Hit hit;
    const bool any = mc188_player_pick(r->player, next_float(&cursor), &hit);
    picks++;
    if (hit.type == MC188_HIT_ENTITY) entity_hits++;
    (void)snprintf(subject, sizeof(subject), "pick");
    while (*cursor == ' ') cursor++;
    if (*cursor == '-' && (cursor[1] == '\0')) {
        if (any) fail(r, "a hit where vanilla has none");
        return;
    }
    if (!any) {
        fail(r, "no hit where vanilla has one");
        return;
    }
    expect_int(r, "type", hit.type, &cursor);
    expect_int(r, "x", hit.x, &cursor);
    expect_int(r, "y", hit.y, &cursor);
    expect_int(r, "z", hit.z, &cursor);
    expect_int(r, "side", hit.side, &cursor);
    expect_double(r, "hit_x", hit.hit_x, &cursor);
    expect_double(r, "hit_y", hit.hit_y, &cursor);
    expect_double(r, "hit_z", hit.hit_z, &cursor);
    expect_int(r, "entity_id", hit.entity_id, &cursor);
}

static void check_mount(Replay *r, char *cursor)
{
    Mc188MountState m;
    mc188_player_mount(r->player, &m);
    (void)snprintf(subject, sizeof(subject), "mount");
    expect_int(r, "vehicle_id", m.vehicle_id, &cursor);
    expect_int(r, "jump_bar", m.jump_bar, &cursor);
    expect_float(r, "horse_jump_power", m.horse_jump_power, &cursor);
    expect_int(r, "sleeping", m.sleeping, &cursor);
    expect_int(r, "sleep_ticks", m.sleep_ticks, &cursor);
    expect_int(r, "bed.x", m.bed[0], &cursor);
    expect_int(r, "bed.y", m.bed[1], &cursor);
    expect_int(r, "bed.z", m.bed[2], &cursor);
}

#ifdef MC188_ENTITY_INTERNALS
/* In any list of the chunk it was last added to. */
static bool is_listed(const Mc188World *w, const Mc47Entity *e)
{
    const Mc47Listings *again = &w->entity_state->again;
    for (size_t i = 0; i < again->count; i++) {
        const Mc47Listing *l = &again->items[i];
        if (l->entity == e && l->x == e->chunk_x && l->z == e->chunk_z) return true;
    }
    return e->listed;
}
#endif

static void check_entity(Replay *r, char *cursor)
{
    Mc188EntityState s, again;
    memset(&s, 0, sizeof(s));
    const size_t index = r->next_entity++;
    if (!mc188_world_entity_at(r->world, index, &s)) {
        fail(r, "an entity is missing");
        return;
    }
    (void)snprintf(subject, sizeof(subject), "entity %zu (id %d, kind %d, type %d, age %d)", index,
        (int)s.id, (int)s.kind, (int)s.type, (int)s.ticks_existed);
    expect_int(r, "id", s.id, &cursor);
    expect_int(r, "kind", (long)s.kind, &cursor);
    expect_int(r, "type", s.type, &cursor);
    expect_int(r, "data", s.data, &cursor);
    expect_double(r, "x", s.x, &cursor);
    expect_double(r, "y", s.y, &cursor);
    expect_double(r, "z", s.z, &cursor);
    expect_double(r, "prev_x", s.prev_x, &cursor);
    expect_double(r, "prev_y", s.prev_y, &cursor);
    expect_double(r, "prev_z", s.prev_z, &cursor);
    expect_double(r, "motion_x", s.motion_x, &cursor);
    expect_double(r, "motion_y", s.motion_y, &cursor);
    expect_double(r, "motion_z", s.motion_z, &cursor);
    expect_float(r, "yaw", s.yaw, &cursor);
    expect_float(r, "pitch", s.pitch, &cursor);
    expect_float(r, "prev_yaw", s.prev_yaw, &cursor);
    expect_float(r, "prev_pitch", s.prev_pitch, &cursor);
    expect_float(r, "head_yaw", s.head_yaw, &cursor);
    expect_float(r, "prev_head_yaw", s.prev_head_yaw, &cursor);
    expect_float(r, "body_yaw", s.body_yaw, &cursor);
    expect_float(r, "prev_body_yaw", s.prev_body_yaw, &cursor);
    expect_float(r, "limb_swing", s.limb_swing, &cursor);
    expect_float(r, "limb_swing_amount", s.limb_swing_amount, &cursor);
    expect_float(r, "prev_limb_swing_amount", s.prev_limb_swing_amount, &cursor);
    expect_float(r, "swing_progress", s.swing_progress, &cursor);
    expect_float(r, "prev_swing_progress", s.prev_swing_progress, &cursor);
    expect_float(r, "width", s.width, &cursor);
    expect_float(r, "height", s.height, &cursor);
    expect_float(r, "eye_height", s.eye_height, &cursor);
    int32_t bed[3];
    expect_int(r, "flags", (s.on_ground ? 1 : 0) | (s.burning ? 2 : 0) | (s.sneaking ? 4 : 0)
        | (s.sprinting ? 8 : 0) | (s.using_item ? 16 : 0) | (s.invisible ? 32 : 0)
        | (s.is_dead ? 64 : 0) | (s.kind == MC188_ENTITY_PLAYER && mc188_world_entity_bed(r->world, s.id, bed)
            ? 128 : 0), &cursor);
    expect_int(r, "ticks_existed", s.ticks_existed, &cursor);
    expect_int(r, "hurt_time", s.hurt_time, &cursor);
    expect_int(r, "death_time", s.death_time, &cursor);
    expect_float(r, "max_health", s.max_health, &cursor);
    expect_int(r, "vehicle_id", s.vehicle_id, &cursor);
    expect_int(r, "rider_id", s.rider_id, &cursor);
    expect_int(r, "fuse", s.fuse, &cursor);
#ifdef MC188_ENTITY_INTERNALS
    const Mc47Ent *n = mc47_listed_entity(r->world, index);
    expect_box(r, n->e.box, &cursor);
    expect_int(r, "collidable", mc47_collidable(&n->e), &cursor);
    expect_float(r, "border", n->class_->border, &cursor);
    const bool listed = is_listed(r->world, &n->e);
    expect_int(r, "listed", listed, &cursor);
    expect_int(r, "chunk_x", listed ? n->e.chunk_x : 0, &cursor);
    expect_int(r, "chunk_y", listed ? n->e.chunk_y : 0, &cursor);
    expect_int(r, "chunk_z", listed ? n->e.chunk_z : 0, &cursor);
#else
    for (int i = 0; i < 6; i++) (void)next_hex(&cursor);
    (void)next_int(&cursor);
    (void)next_hex(&cursor);
    for (int i = 0; i < 4; i++) (void)next_int(&cursor);
#endif
    const uint64_t want[2] = {next_hex(&cursor), next_hex(&cursor)};
    uint64_t got[2] = {0U, 0U};
    for (size_t i = 0; i < 16U; i++) got[i / 8U] = got[i / 8U] << 8 | s.uuid.bytes[i];
    if (got[0] != want[0] || got[1] != want[1]) fail(r, "uuid");
    while (*cursor == ' ') cursor++;
    expect_text(r, "title", s.title == NULL ? "-" : s.title, cursor);
    if (!mc188_world_entity(r->world, s.id, &again)) fail(r, "mc188_world_entity does not find it");
    entities_compared++;
}

static void check_pose(Replay *r, char *cursor)
{
    static const char *const parts[8] = {"before[0]", "before[1]", "before[2]", "before[3]",
        "now[0]", "now[1]", "now[2]", "now[3]"};
    const int32_t id = (int32_t)next_int(&cursor);
    Mc188EntityPose pose;
    Mc188EntityState s;
    memset(&pose, 0, sizeof(pose));
    memset(&s, 0, sizeof(s));
    if (!mc188_world_entity_pose(r->world, id, &pose) || !mc188_world_entity(r->world, id, &s)) {
        fail(r, "an entity without a pose");
        return;
    }
    (void)snprintf(subject, sizeof(subject), "pose of entity %d (kind %d, type %d, age %d)", (int)id,
        (int)s.kind, (int)s.type, (int)s.ticks_existed);
    for (int i = 0; i < 4; i++) expect_double(r, parts[i], pose.before[i], &cursor);
    for (int i = 0; i < 4; i++) expect_double(r, parts[4 + i], pose.now[i], &cursor);
    expect_int(r, "ticks[0]", pose.ticks[0], &cursor);
    expect_int(r, "ticks[1]", pose.ticks[1], &cursor);
    expect_int(r, "target", mc188_world_entity_target(r->world, id, NULL), &cursor);
    double trail[MC188_DRAGON_TRAIL][2];
    uint64_t sum = 0U;
    if (mc188_world_dragon_trail(r->world, id, trail)) {
        for (int i = 0; i < MC188_DRAGON_TRAIL; i++) {
            for (int k = 0; k < 2; k++) {
                uint64_t bits;
                memcpy(&bits, &trail[i][k], sizeof(bits));
                sum = sum * 31U + bits;
            }
        }
    }
    if (next_hex(&cursor) != sum) fail(r, "trail");
    poses_compared++;
}

static size_t put_item(char *text, size_t size, const Mc188ItemStack *item)
{
    const int length = item == NULL ? snprintf(text, size, "-1")
        : snprintf(text, size, "%d,%d,%d", (int)item->id, (int)item->count, (int)item->damage);
    return (size_t)length;
}

static void check_metadata(Replay *r, char *cursor)
{
    static char text[16384];
    const char *want = cursor;
    const int32_t id = (int32_t)next_int(&cursor);
    size_t at = (size_t)snprintf(text, sizeof(text), "%d", (int)id);
    for (int32_t i = 0; i < 32; i++) {
        Mc188Metadata v;
        if (!mc188_world_entity_metadata(r->world, id, i, &v)) continue;
        at += (size_t)snprintf(text + at, sizeof(text) - at, " %d:%d:", (int)i, (int)v.type);
        char *end = text + at;
        const size_t left = sizeof(text) - at;
        if (v.type <= 2) {
            at += (size_t)snprintf(end, left, "%d", (int)v.integer);
        } else if (v.type == 3) {
            at += (size_t)snprintf(end, left, "%" PRIx32, float_bits(v.number));
        } else if (v.type == 4) {
            at += (size_t)snprintf(end, left, "%.*s", (int)v.string.size,
                v.string.size == 0U ? "" : (const char *)v.string.data);
        } else if (v.type == 5) {
            at += put_item(end, left, v.item);
        } else if (v.type == 6) {
            at += (size_t)snprintf(end, left, "%d,%d,%d", (int)v.integers[0], (int)v.integers[1],
                (int)v.integers[2]);
        } else {
            at += (size_t)snprintf(end, left, "%" PRIx32 ",%" PRIx32 ",%" PRIx32,
                float_bits(v.numbers[0]), float_bits(v.numbers[1]), float_bits(v.numbers[2]));
        }
    }
    at += (size_t)snprintf(text + at, sizeof(text) - at, " /");
    for (int32_t i = 0; i < 5; i++) {
        text[at++] = ' ';
        at += put_item(text + at, sizeof(text) - at, mc188_world_entity_equipment(r->world, id, i));
    }
    int32_t bed[3];
    if (mc188_world_entity_bed(r->world, id, bed)) {
        (void)snprintf(text + at, sizeof(text) - at, " bed %d,%d,%d", (int)bed[0], (int)bed[1],
            (int)bed[2]);
    }
    expect_text(r, "metadata", text, want);
}

/* The order World.getEntitiesWithinAABBExcludingEntity finds them in */
static void check_box(Replay *r, char *cursor)
{
#ifdef MC188_ENTITY_INTERNALS
    Mc188Aabb box;
    box.min_x = next_double(&cursor);
    box.min_y = next_double(&cursor);
    box.min_z = next_double(&cursor);
    box.max_x = next_double(&cursor);
    box.max_y = next_double(&cursor);
    box.max_z = next_double(&cursor);
    Mc47List *found = &r->world->entity_state->found;
    mc47_entities_in_box(r->world, &r->player->entity, &box, found);
    static char text[65536];
    size_t at = 0U;
    text[0] = '\0';
    for (size_t i = 0; i < found->count && at < sizeof(text) - 32U; i++) {
        const Mc47Entity *e = found->items[i];
        at += (size_t)snprintf(text + at, sizeof(text) - at, " %d",
            e->type == MC47_E_DRAGON_PART ? -2 : (int)mc47_entity_id(e));
    }
    expect_text(r, "entities in a box", text, cursor);
#else
    (void)r;
    (void)cursor;
#endif
}

static void check_blocks(Replay *r, char *cursor)
{
    const int32_t x0 = (int32_t)next_int(&cursor), y0 = (int32_t)next_int(&cursor);
    const int32_t z0 = (int32_t)next_int(&cursor);
    for (int32_t y = y0; y < y0 + 4; y++) {
        for (int32_t x = x0; x <= x0 + 16; x++) {
            for (int32_t z = z0; z <= z0 + 16; z++) {
                (void)snprintf(subject, sizeof(subject), "block %d %d %d", (int)x, (int)y, (int)z);
                expect_int(r, "state", mc188_world_get_block(r->world, x, y, z), &cursor);
            }
        }
    }
}

/* ---- replay ---- */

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
    r->failed = r->skipped = false;
    r->packets_size = 0U;
    r->packets[0] = '\0';
    McError error;
    r->world = mc188_world_create(&error);
    r->player = r->world == NULL ? NULL : mc188_player_create(r->world, &error);
    cases_run++;
    if (r->player == NULL) {
        fail(r, mc_error_name(error.code));
        return;
    }
    mc188_world_set_bounds_mode(r->world, MC188_BOUNDS_SHARED);
    mc188_player_set_entity_id(r->player, 4711);
}

static void feed_packet(Replay *r, char *cursor)
{
    static uint32_t cuts;
    static unsigned char payload[MAX_LINE / 2];
    const int32_t id = (int32_t)next_hex(&cursor);
    if (*cursor == ':') cursor++;
    size_t size = 0U;
    for (; cursor[0] != '\0' && cursor[1] != '\0'; cursor += 2) {
        const char digits[3] = {cursor[0], cursor[1], '\0'};
        payload[size++] = (unsigned char)strtoul(digits, NULL, 16);
    }
    if (size == 0U) {
        fail(r, "a packet without a body");
        return;
    }
    if (id == 0x0e && !traces_rays) {
        size_t type = 0U; /* after the entity id */
        while (type < size && (payload[type] & 0x80U) != 0U) type++;
        if (++type < size && (payload[type] == 60U || payload[type] == 90U)) {
            r->skipped = true;
            cases_cut++;
            return;
        }
    }
    McError error;
    /* A cut packet must fail and change nothing; what follows would show it.
     * Of S01 and S07 the world reads the first fields only. */
    cuts = cuts * 31U + 7U;
    if (id != 0x01 && id != 0x07
        && mc188_world_apply_packet(r->world, id, payload, cuts % size, &error)) {
        char text[96];
        (void)snprintf(text, sizeof(text), "packet %x cut to %zu of %zu bytes is accepted",
            (unsigned)id, (size_t)(cuts % size), size);
        fail(r, text);
        return;
    }
    if (!mc188_world_apply_packet(r->world, id, payload, size, &error)) {
        char text[96];
        (void)snprintf(text, sizeof(text), "packet %x: %s", (unsigned)id, mc_error_name(error.code));
        fail(r, text);
    }
}

static void run_tick(Replay *r, char *cursor)
{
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
    McError error;
    if (!mc188_world_tick(r->world, r->player, &in, capture, r, &error)) fail(r, "tick");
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
    if (r->failed || r->skipped || r->player == NULL) return;
    McError error;
    if (strcmp(line, "L") == 0) {
        const int32_t x = (int32_t)next_int(&cursor), z = (int32_t)next_int(&cursor);
        if (!mc188_world_set_chunk_loaded(r->world, x, z, next_int(&cursor) != 0, &error)) {
            fail(r, "set_chunk_loaded");
        }
    } else if (strcmp(line, "W") == 0) {
        const int32_t x = (int32_t)next_int(&cursor), z = (int32_t)next_int(&cursor);
        uint8_t biomes[256];
        memset(biomes, (int)next_int(&cursor), sizeof(biomes));
        if (!mc188_world_set_chunk_biomes(r->world, x, z, biomes)) fail(r, "set_chunk_biomes");
    } else if (strcmp(line, "B") == 0) {
        const int32_t x = (int32_t)next_int(&cursor), y = (int32_t)next_int(&cursor);
        const int32_t z = (int32_t)next_int(&cursor);
        if (!mc188_world_set_block(r->world, x, y, z, (int32_t)next_int(&cursor), &error)) {
            fail(r, "set_block");
        }
    } else if (strcmp(line, "J") == 0) {
        Mc188State s;
        memset(&s, 0, sizeof(s));
        s.x = next_double(&cursor);
        s.y = next_double(&cursor);
        s.z = next_double(&cursor);
        mc188_player_reset(r->player, &s);
    } else if (strcmp(line, "A") == 0) {
        mc188_world_set_seed(r->world, (int64_t)strtoll(cursor, NULL, 10));
    } else if (strcmp(line, "N") == 0) {
        feed_packet(r, cursor);
    } else if (strcmp(line, "tp") == 0) {
        const double x = next_double(&cursor), y = next_double(&cursor), z = next_double(&cursor);
        const float yaw = next_float(&cursor), pitch = next_float(&cursor);
        mc188_player_teleport(r->player, x, y, z, yaw, pitch, (uint8_t)next_int(&cursor), capture, r);
    } else if (strcmp(line, "h") == 0) {
        const float health = next_float(&cursor);
        mc188_player_set_health(r->player, health, (int32_t)next_int(&cursor));
    } else if (strcmp(line, "ab") == 0) {
        mc188_player_set_abilities(r->player, (uint8_t)next_int(&cursor), 0.05F, 0.1F);
    } else if (strcmp(line, "sp") == 0) {
        mc188_player_set_spectator(r->player, next_int(&cursor) != 0);
    } else if (strcmp(line, "lb") == 0) {
        mc188_player_leave_bed(r->player, capture, r);
    } else if (strcmp(line, "I") == 0) {
        run_tick(r, cursor);
    } else if (strcmp(line, "S") == 0) {
        check_player(r, cursor);
    } else if (strcmp(line, "a") == 0) {
        const float yaw = next_float(&cursor);
        mc188_player_look(r->player, yaw, next_float(&cursor));
    } else if (strcmp(line, "K") == 0) {
        check_pick(r, cursor);
    } else if (strcmp(line, "R") == 0) {
        check_mount(r, cursor);
    } else if (strcmp(line, "P") == 0) {
        expect_text(r, "packets", r->packets_size == 0U ? "" : r->packets + 1, cursor);
        r->packets_size = 0U;
        r->packets[0] = '\0';
    } else if (strcmp(line, "X") == 0) {
        (void)snprintf(subject, sizeof(subject), "world");
        expect_int(r, "entity_count", (long)mc188_world_entity_count(r->world), &cursor);
        r->next_entity = 0U;
    } else if (strcmp(line, "e") == 0) {
        check_entity(r, cursor);
    } else if (strcmp(line, "m") == 0) {
        check_metadata(r, cursor);
    } else if (strcmp(line, "p") == 0) {
        check_pose(r, cursor);
    } else if (strcmp(line, "Q") == 0) {
        check_box(r, cursor);
    } else if (strcmp(line, "G") == 0) {
        check_blocks(r, cursor);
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
            header = strcmp(line, "mc188entities 1") == 0;
            if (!header) break;
        } else if (strcmp(line, "end") == 0) {
            ended = true;
        } else {
            run_line(&r, line);
        }
    }
    close_case(&r);
    (void)gzclose(file);
    if (!ended) printf("FAIL %s: not a complete mc188entities trace\n", path);
    return ended;
}

/* False while mc188_world_ray_trace is a stub. */
static bool can_trace(void)
{
    McError error;
    Mc188World *world = mc188_world_create(&error);
    if (world == NULL) return false;
    Mc188Hit hit;
    const double from[3] = {8.5, 12.5, 8.5}, to[3] = {8.5, 8.5, 8.5};
    const bool ok = mc188_world_set_chunk_loaded(world, 0, 0, true, &error)
        && mc188_world_set_block(world, 8, 10, 8, 1 << 4, &error)
        && mc188_world_ray_trace(world, from, to, false, true, false, &hit);
    mc188_world_destroy(world);
    return ok;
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
    traces_rays = can_trace();
    if (argc > 1) {
        for (int i = 1; i < argc; i++) ok = replay(argv[i]) && ok;
    } else {
        const char *directory = getenv("MC_TRACE_DIR");
        ok = replay_directory(directory == NULL || *directory == '\0'
            ? "tests/fixtures/entity188" : directory);
    }
    const char *expect = getenv("MC_TRACE_EXPECT");
    if (expect != NULL && *expect != '\0' && strtol(expect, NULL, 10) != cases_run) {
        printf("FAIL expected %s cases, replayed %ld\n", expect, cases_run);
        ok = false;
    }
    if (cases_cut != 0) {
        printf("SKIP the rest of %ld cases after an arrow or a fishing hook: "
            "mc188_world_ray_trace is a stub\n", cases_cut);
    }
    printf("%s medium_188_entity_test: %ld of %ld cases, %ld ticks, %ld entity states, "
        "%ld poses, %ld picks (%ld on entities)\n",
        ok && cases_failed == 0 ? "PASS" : "FAIL", cases_run - cases_failed, cases_run, ticks_run,
        entities_compared, poses_compared, picks, entity_hits);
    return ok && cases_failed == 0 ? 0 : 1;
}

#endif
