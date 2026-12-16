/* Replays the rays and picks of the vanilla 1.8.8 client on api.c: hits,
 * outlined boxes and the block bounds they leave behind, bit for bit.
 *
 *   medium_188_aim_test              the three traces in tests/fixtures/aim188
 *   medium_188_aim_test FILE...      these traces ("-" is stdin)
 *
 * MC_TRACE_EXPECT fails the run unless exactly that many cases were replayed.
 * tools/physics188_oracle/src/AimOracle.java writes the traces and documents
 * the format; they may be gzipped. */

#include "api.c"

#include <inttypes.h>
#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE
int main(void)
{
    puts("SKIP medium_188_aim_test: MEDIUM is not available in this build");
    return 0;
}
#else

#define MAX_LINE 65536
#define MAX_ENTITIES 512

/* What EntityRenderer.getMouseOver asks of an entity. The entities of 47-ENTITY
 * themselves are aimed at in medium_188_entity_test. */
typedef struct {
    int32_t id;
    Mc188Aabb box;  /* getEntityBoundingBox */
    float border;   /* getCollisionBorderSize */
    bool collides;  /* canBeCollidedWith, and not a player in spectator mode */
    bool vehicle;   /* the ridingEntity of the player that looks */
    uint8_t part;   /* 0, or 1.. for the getParts of the entity before it */
    int32_t chunk_x, chunk_y, chunk_z; /* Entity.chunkCoordX..Z */
    uint64_t order; /* grows with every Chunk.addEntity; parts repeat it */
} PickEntity;

typedef struct {
    Mc188World *world;
    Mc188Player *player;
    PickEntity entities[MAX_ENTITIES]; /* the N line, then in the order of the search */
    size_t entity_count;
    int32_t hashed[256];
    size_t hashed_count;
    long seed, line;
    bool failed;
    const char *file;
} Replay;

static long cases_run, cases_failed, rays, picks, outlines, entity_hits, checks;

/* ---- a line is a keyword and numbers ---- */

static uint64_t next_hex(char **cursor)
{
    return strtoull(*cursor, cursor, 16);
}

static int32_t next_int(char **cursor)
{
    return (int32_t)strtol(*cursor, cursor, 10);
}

static double next_double(char **cursor)
{
    const uint64_t bits = next_hex(cursor);
    double value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static float next_float(char **cursor)
{
    const uint32_t bits = (uint32_t)next_hex(cursor);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static Mc188Aabb next_box(char **cursor)
{
    Mc188Aabb box;
    box.min_x = next_double(cursor);
    box.min_y = next_double(cursor);
    box.min_z = next_double(cursor);
    box.max_x = next_double(cursor);
    box.max_y = next_double(cursor);
    box.max_z = next_double(cursor);
    return box;
}

static uint64_t double_bits(double value)
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static void fail(Replay *r, const char *what)
{
    if (!r->failed) {
        printf("FAIL %s case %ld line %ld: %s\n", r->file, r->seed, r->line, what);
        cases_failed++;
    }
    r->failed = true;
}

/* ---- comparisons ---- */

static void check_int(Replay *r, const char *what, int64_t got, int64_t want)
{
    checks++;
    if (got == want) return;
    char text[160];
    (void)snprintf(text, sizeof(text), "%s is %" PRId64 ", vanilla %" PRId64, what, got, want);
    fail(r, text);
}

static void check_double(Replay *r, const char *what, double got, double want)
{
    checks++;
    if (double_bits(got) == double_bits(want) || (got != got && want != want)) return;
    char text[160];
    (void)snprintf(text, sizeof(text), "%s is %.17g, vanilla %.17g", what, got, want);
    fail(r, text);
}

static bool next_is_null(char **cursor)
{
    while (**cursor == ' ') ++*cursor;
    if (**cursor != '-' || ((*cursor)[1] != ' ' && (*cursor)[1] != '\0')) return false;
    ++*cursor;
    return true;
}

static void check_hit(Replay *r, char **cursor, bool any, const Mc188Hit *hit)
{
    if (next_is_null(cursor)) {
        check_int(r, "a hit", any, 0);
        check_int(r, "the type of no hit", hit->type, MC188_HIT_MISS);
        return;
    }
    check_int(r, "a hit", any, 1);
    check_int(r, "type", hit->type, next_int(cursor));
    check_int(r, "x", hit->x, next_int(cursor));
    check_int(r, "y", hit->y, next_int(cursor));
    check_int(r, "z", hit->z, next_int(cursor));
    check_int(r, "side", hit->side, next_int(cursor));
    check_double(r, "hit_x", hit->hit_x, next_double(cursor));
    check_double(r, "hit_y", hit->hit_y, next_double(cursor));
    check_double(r, "hit_z", hit->hit_z, next_double(cursor));
    check_int(r, "entity_id", hit->entity_id, next_int(cursor));
}

static uint64_t hash_bounds(uint64_t hash, const double bounds[6])
{
    for (size_t i = 0; i < 6U; i++) hash = (hash ^ double_bits(bounds[i])) * 0x100000001B3U;
    return hash;
}

static void check_bounds(Replay *r, char **cursor)
{
    uint64_t hash = 0xCBF29CE484222325U;
    for (size_t i = 0; i < r->hashed_count; i++) {
        hash = hash_bounds(hash, r->world->bounds[r->hashed[i]]);
    }
    checks++;
    if (hash != next_hex(cursor)) fail(r, "the block bounds differ afterwards");
}

/* ---- records ---- */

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
    r->failed = false;
    r->hashed_count = 0U;
    McError error;
    r->world = mc188_world_create(&error);
    r->player = r->world == NULL ? NULL : mc188_player_create(r->world, &error);
    cases_run++;
    if (r->player == NULL) {
        fail(r, mc_error_name(error.code));
        return;
    }
    r->entity_count = 0U;
    mc188_world_set_bounds_mode(r->world, MC188_BOUNDS_SHARED);
    mc188_player_set_entity_id(r->player, 4711);
}

static void fill_row(Replay *r, char *cursor)
{
    McError error;
    int32_t x = next_int(&cursor);
    const int32_t y = next_int(&cursor), z = next_int(&cursor);
    while (*cursor == ' ') {
        const int32_t state = next_int(&cursor);
        if (x >= -30000000 && x < 30000000 && z >= -30000000 && z < 30000000
            && !mc188_world_set_block(r->world, x, y, z, state, &error)) {
            fail(r, "set_block");
        }
        x++;
    }
}

static void read_boats(Replay *r, char *cursor)
{
    static Mc188Aabb boxes[MAX_ENTITIES];
    McError error;
    const int32_t count = next_int(&cursor);
    for (int32_t i = 0; i < count && i < MAX_ENTITIES; i++) boxes[i] = next_box(&cursor);
    if (count > MAX_ENTITIES
        || !mc188_world_set_solid_entities(r->world, boxes, (size_t)count, &error)) {
        fail(r, "set_solid_entities");
    }
}

/* The order in which World.getEntitiesInAABBexcluding meets them. */
static int pick_order(const void *left, const void *right)
{
    const PickEntity *a = left, *b = right;
    if (a->chunk_x != b->chunk_x) return a->chunk_x < b->chunk_x ? -1 : 1;
    if (a->chunk_z != b->chunk_z) return a->chunk_z < b->chunk_z ? -1 : 1;
    if (a->chunk_y != b->chunk_y) return a->chunk_y < b->chunk_y ? -1 : 1;
    if (a->order != b->order) return a->order < b->order ? -1 : 1;
    return (int)a->part - (int)b->part;
}

static void read_entities(Replay *r, char *cursor)
{
    const int32_t count = next_int(&cursor);
    if (count > MAX_ENTITIES) {
        fail(r, "too many entities");
        return;
    }
    for (int32_t i = 0; i < count; i++) {
        PickEntity *e = &r->entities[i];
        e->id = next_int(&cursor);
        e->box = next_box(&cursor);
        e->border = next_float(&cursor);
        e->collides = next_int(&cursor) != 0;
        e->vehicle = next_int(&cursor) != 0;
        e->part = (uint8_t)next_int(&cursor);
        e->chunk_x = next_int(&cursor);
        e->chunk_y = next_int(&cursor);
        e->chunk_z = next_int(&cursor);
        e->order = (uint64_t)next_int(&cursor);
    }
    r->entity_count = (size_t)count;
    if (count > 1) qsort(r->entities, (size_t)count, sizeof(*r->entities), pick_order);
}

static int32_t section_of(double y)
{
    const int32_t section = mc47_floor(y / 16.0);
    return section < 0 ? 0 : section > 15 ? 15 : section;
}

/* mc188_player_pick among the entities of the N line. */
static bool pick(Replay *r, float partial_tick, Mc188Hit *hit)
{
    if (r->entity_count == 0U) return mc188_player_pick(r->player, partial_tick, hit);
    Mc47MouseOver aim;
    mc47_aim_begin(r->player, partial_tick, &aim);
    const Mc188Aabb *a = &aim.area;
    const int32_t x0 = mc47_floor((a->min_x - 2.0) / 16.0), x1 = mc47_floor((a->max_x + 2.0) / 16.0);
    const int32_t z0 = mc47_floor((a->min_z - 2.0) / 16.0), z1 = mc47_floor((a->max_z + 2.0) / 16.0);
    const int32_t y0 = section_of(a->min_y - 2.0), y1 = section_of(a->max_y + 2.0);
    bool whole_inside = false;
    for (size_t i = 0; i < r->entity_count; i++) {
        const PickEntity *e = &r->entities[i];
        const bool inside = e->chunk_x >= x0 && e->chunk_x <= x1 && e->chunk_z >= z0
            && e->chunk_z <= z1 && e->chunk_y >= y0 && e->chunk_y <= y1
            && mc47_aabb_intersects(&e->box, a);
        if (e->part == 0) whole_inside = inside;
        if (inside && whole_inside && e->collides) {
            mc47_aim_entity(&aim, e->id, &e->box, e->border, e->vehicle);
        }
    }
    return mc47_aim_end(&aim, hit);
}

static void trace_ray(Replay *r, char *cursor)
{
    const int32_t flags = next_int(&cursor);
    double from[3], to[3];
    for (size_t i = 0; i < 3U; i++) from[i] = next_double(&cursor);
    for (size_t i = 0; i < 3U; i++) to[i] = next_double(&cursor);
    Mc188Hit hit;
    const bool any = mc188_world_ray_trace(r->world, from, to, (flags & 1) != 0,
        (flags & 2) != 0, (flags & 4) != 0, &hit);
    rays++;
    check_hit(r, &cursor, any, &hit);
    check_bounds(r, &cursor);
}

static void outline(Replay *r, char *cursor)
{
    const int32_t x = next_int(&cursor), y = next_int(&cursor), z = next_int(&cursor);
    double box[6];
    const bool any = mc188_world_selection_box(r->world, x, y, z, box);
    outlines++;
    check_bounds(r, &cursor);
    const bool null = next_is_null(&cursor);
    check_int(r, "an outline", any, !null);
    for (size_t i = 0; i < 6U && !null && any; i++) {
        check_double(r, "outline", box[i], next_double(&cursor));
    }
}

static void tick(Replay *r, char *cursor)
{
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
    McError error;
    if (!mc188_player_tick(r->player, &in, NULL, NULL, &error)) fail(r, "tick");
}

static void run_line(Replay *r, char *line)
{
    char *cursor = line;
    while (*cursor != '\0' && *cursor != ' ') cursor++;
    const size_t length = (size_t)(cursor - line);
    if (length == 4U && memcmp(line, "case", 4U) == 0) {
        open_case(r, strtol(cursor, NULL, 10));
        return;
    }
    if (r->failed || r->player == NULL) return;
    McError error;
    if (length == 2U && memcmp(line, "gm", 2U) == 0) {
        const int32_t mode = next_int(&cursor);
        mc188_player_set_game_mode(r->player, mode);
        mc188_player_set_spectator(r->player, mode == 3);
        return;
    }
    if (length == 2U && memcmp(line, "tp", 2U) == 0) {
        const double x = next_double(&cursor), y = next_double(&cursor), z = next_double(&cursor);
        const float yaw = next_float(&cursor), pitch = next_float(&cursor);
        mc188_player_teleport(r->player, x, y, z, yaw, pitch, (uint8_t)next_int(&cursor), NULL, NULL);
        return;
    }
    switch (length == 1U ? line[0] : '\0') {
    case 'L': {
        const int32_t x = next_int(&cursor), z = next_int(&cursor);
        if (!mc188_world_set_chunk_loaded(r->world, x, z, next_int(&cursor) != 0, &error)) {
            fail(r, "set_chunk_loaded");
        }
        break;
    }
    case 'F': fill_row(r, cursor); break;
    case 'W': {
        const double x = next_double(&cursor), z = next_double(&cursor);
        mc188_world_set_border(r->world, x, z, next_double(&cursor));
        break;
    }
    case 'H':
        for (r->hashed_count = 0U; *cursor == ' ' && r->hashed_count < 256U; r->hashed_count++) {
            r->hashed[r->hashed_count] = next_int(&cursor) & 255;
        }
        break;
    case 'R': trace_ray(r, cursor); break;
    case 'O': outline(r, cursor); break;
    case 'T': {
        const int32_t x = next_int(&cursor), y = next_int(&cursor);
        mc188_world_touch_block_bounds(r->world, x, y, next_int(&cursor));
        break;
    }
    case 'A': {
        uint64_t hash = 0xCBF29CE484222325U;
        for (int32_t id = 0; id < 256; id++) {
            if (mc47_blocks[id].metas != 0U) hash = hash_bounds(hash, r->world->bounds[id]);
        }
        checks++;
        if (hash != next_hex(&cursor)) fail(r, "the bounds of a block differ at the end");
        break;
    }
    case 'J': {
        Mc188State s;
        memset(&s, 0, sizeof(s));
        s.x = next_double(&cursor);
        s.y = next_double(&cursor);
        s.z = next_double(&cursor);
        mc188_player_reset(r->player, &s);
        break;
    }
    case 'h': {
        const float health = next_float(&cursor);
        mc188_player_set_health(r->player, health, next_int(&cursor));
        break;
    }
    case 'I': tick(r, cursor); break;
    case 'S': {
        Mc188State s;
        mc188_player_state(r->player, &s);
        check_double(r, "player x", s.x, next_double(&cursor));
        check_double(r, "player y", s.y, next_double(&cursor));
        check_double(r, "player z", s.z, next_double(&cursor));
        check_double(r, "player motion_x", s.motion_x, next_double(&cursor));
        check_double(r, "player motion_y", s.motion_y, next_double(&cursor));
        check_double(r, "player motion_z", s.motion_z, next_double(&cursor));
        break;
    }
    case 'a': {
        const float yaw = next_float(&cursor);
        mc188_player_look(r->player, yaw, next_float(&cursor));
        break;
    }
    case 'E': read_boats(r, cursor); break;
    case 'N': read_entities(r, cursor); break;
    case 'K': {
        Mc188Hit hit;
        const bool any = pick(r, next_float(&cursor), &hit);
        picks++;
        if (hit.type == MC188_HIT_ENTITY) entity_hits++;
        check_hit(r, &cursor, any, &hit);
        check_bounds(r, &cursor);
        break;
    }
    default: fail(r, "unknown record"); break;
    }
}

static bool replay(const char *path)
{
    static char line[MAX_LINE];
    static Replay r;
    gzFile file = strcmp(path, "-") == 0 ? gzdopen(0, "rb") : gzopen(path, "rb");
    if (file == NULL) {
        printf("FAIL %s: cannot open\n", path);
        return false;
    }
    memset(&r, 0, sizeof(r));
    r.file = path;
    bool ended = false;
    while (gzgets(file, line, MAX_LINE) != NULL) {
        line[strcspn(line, "\r\n")] = '\0';
        if (r.line++ == 0) {
            if (strcmp(line, "mc188aim 1") != 0) break;
        } else if (strcmp(line, "end") == 0) {
            ended = true;
        } else {
            run_line(&r, line);
        }
    }
    close_case(&r);
    (void)gzclose(file);
    if (!ended) printf("FAIL %s: not a complete mc188aim trace\n", path);
    return ended;
}

int main(int argc, char **argv)
{
    bool ok = true;
    if (argc > 1) {
        for (int i = 1; i < argc; i++) ok = replay(argv[i]) && ok;
    } else {
        ok = replay("tests/fixtures/aim188/states.trace.gz") && ok;
        ok = replay("tests/fixtures/aim188/worlds.trace.gz") && ok;
        ok = replay("tests/fixtures/aim188/pick.trace.gz") && ok;
    }
    const char *expect = getenv("MC_TRACE_EXPECT");
    if (expect != NULL && *expect != '\0' && strtol(expect, NULL, 10) != cases_run) {
        printf("FAIL expected %s cases, replayed %ld\n", expect, cases_run);
        ok = false;
    }
    printf("%s medium_188_aim_test: %ld of %ld cases, %ld rays, %ld picks (%ld on entities), "
        "%ld outlines, %ld values\n", ok && cases_failed == 0 ? "PASS" : "FAIL",
        cases_run - cases_failed, cases_run, rays, picks, entity_hits, outlines, checks);
    return ok && cases_failed == 0 ? 0 : 1;
}

#endif
