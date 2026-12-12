/* MEDIUM remote-entity tests: the client side Entity.tick of dropped items and projectiles.
 *
 * Replays tests/fixtures/world/remote.trace, produced by tools/remote_oracle from
 * Mojang's 26.3 classes (ItemEntity, AbstractArrow, ThrowableProjectile,
 * AbstractHurtingProjectile, PrimedTnt, FallingBlockEntity) run exactly as
 * ClientLevel.tickNonPassenger does, and compares position, motion, rotation
 * and onGround bit for bit after every tick. Includes api.c (single
 * translation unit, see the Makefile). */
#include "api.c"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP medium remote (MEDIUM unavailable on this target)");
    return 0;
}

#else

#define TEST_CB_ADD_ENTITY 1

static int failures = 0;
static int checks = 0;

static void check(bool condition, const char *what)
{
    checks++;
    if (!condition) {
        fprintf(stderr, "FAIL medium remote: %s\n", what);
        failures++;
    }
}

static double bits_double(const char *hex)
{
    uint64_t bits = strtoull(hex, NULL, 16);
    double value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static float bits_float(const char *hex)
{
    uint32_t bits = (uint32_t)strtoul(hex, NULL, 16);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static bool same_double(double a, double b)
{
    uint64_t x, y;
    memcpy(&x, &a, sizeof(x));
    memcpy(&y, &b, sizeof(y));
    return x == y;
}

static bool same_float(float a, float b)
{
    uint32_t x, y;
    memcpy(&x, &a, sizeof(x));
    memcpy(&y, &b, sizeof(y));
    return x == y;
}

static bool add_entity(McWorld *world, int32_t id, int32_t type, double x, double y, double z)
{
    unsigned char body[96];
    McPacket packet;
    McError error;
    mc_error_clear(&error);
    mc_packet_init(&packet, body, sizeof(body));
    mc_packet_varint(&packet, id);
    for (int i = 0; i < 16; i++) mc_packet_u8(&packet, (uint8_t)(0x10 + i));
    mc_packet_varint(&packet, type);
    mc_packet_double(&packet, x);
    mc_packet_double(&packet, y);
    mc_packet_double(&packet, z);
    for (int i = 0; i < 4; i++) mc_packet_u8(&packet, 0U);
    mc_packet_varint(&packet, 0);
    return mc_world_apply_packet(world, TEST_CB_ADD_ENTITY, body, packet.length, &error);
}

static int cases = 0;
static long tick_checks = 0;

static void replay_case(FILE *file, const char *name)
{
    McError error;
    mc_error_clear(&error);
    McWorld *world = mc_world_create(-64, 384, &error);
    check(world != NULL, "world created");
    if (world == NULL) return;
    char line[1024];
    bool added = false;
    int tick_no = 0;
    bool case_ok = true;
    while (fgets(line, sizeof(line), file) != NULL) {
        if (strncmp(line, "end", 3) == 0) break;
        if (strncmp(line, "fill ", 5) == 0) {
            int c[7];
            if (sscanf(line, "fill %d %d %d %d %d %d %d", &c[0], &c[1], &c[2], &c[3], &c[4], &c[5], &c[6]) != 7) {
                check(false, "fill parses");
                break;
            }
            for (int x = c[0]; x <= c[3]; x++) {
                for (int y = c[1]; y <= c[4]; y++) {
                    for (int z = c[2]; z <= c[5]; z++) {
                        if (!mc_world_set_block(world, x, y, z, c[6], &error)) check(false, "set_block");
                    }
                }
            }
        } else if (strncmp(line, "entity ", 7) == 0) {
            int type, id, ground;
            char v[9][20];
            if (sscanf(line, "entity %d %d %19s %19s %19s %19s %19s %19s %19s %19s %d", &type, &id, v[0], v[1],
                    v[2], v[3], v[4], v[5], v[6], v[7], &ground) != 11) {
                check(false, "entity parses");
                break;
            }
            added = add_entity(world, id, type, bits_double(v[0]), bits_double(v[1]), bits_double(v[2]));
            check(added && world->entity_count == 1U, "entity added");
            if (!added) break;
            Mc777TrackedEntity *entity = &world->entities[0];
            world->chunks->extras[0].ticking = true;
            entity->delta_movement = mc777_vec3(bits_double(v[3]), bits_double(v[4]), bits_double(v[5]));
            entity->y_rot = bits_float(v[6]);
            entity->x_rot = bits_float(v[7]);
            world->chunks->extras[0].y_rot_o = entity->y_rot;
            world->chunks->extras[0].x_rot_o = entity->x_rot;
            mc777_rent_set_on_ground(world, 0U, ground != 0);
        } else if (strncmp(line, "sync ", 5) == 0) {
            char x[20], y[20], z[20];
            int ground;
            if (sscanf(line, "sync %19s %19s %19s %d", x, y, z, &ground) != 4) {
                check(false, "sync parses");
                break;
            }
            mc777_world_entity_set_pos(world, 0U, bits_double(x), bits_double(y), bits_double(z));
            mc777_rent_set_on_ground(world, 0U, ground != 0);
        } else if (strncmp(line, "motion ", 7) == 0) {
            char x[20], y[20], z[20];
            if (sscanf(line, "motion %19s %19s %19s", x, y, z) != 3) {
                check(false, "motion parses");
                break;
            }
            world->entities[0].delta_movement = mc777_vec3(bits_double(x), bits_double(y), bits_double(z));
            if (world->chunks->extras[0].rent.cls == (uint8_t)MC777_RENT_ARROW) {
                world->chunks->extras[0].rent.in_ground = false;
            }
        } else if (strncmp(line, "tick ", 5) == 0) {
            char v[8][20];
            int ground;
            if (sscanf(line, "tick %19s %19s %19s %19s %19s %19s %19s %19s %d", v[0], v[1], v[2], v[3], v[4],
                    v[5], v[6], v[7], &ground) != 9) {
                check(false, "tick parses");
                break;
            }
            mc777_world_tick(world);
            tick_no++;
            const Mc777TrackedEntity *entity = &world->entities[0];
            const Mc777Rent *rent = &world->chunks->extras[0].rent;
            const bool ok = same_double(entity->position.x, bits_double(v[0]))
                && same_double(entity->position.y, bits_double(v[1]))
                && same_double(entity->position.z, bits_double(v[2]))
                && same_double(entity->delta_movement.x, bits_double(v[3]))
                && same_double(entity->delta_movement.y, bits_double(v[4]))
                && same_double(entity->delta_movement.z, bits_double(v[5]))
                && same_float(entity->y_rot, bits_float(v[6])) && same_float(entity->x_rot, bits_float(v[7]))
                && rent->on_ground == (ground != 0);
            if (!ok && case_ok) {
                fprintf(stderr, "  %s tick %d: got pos %.17g %.17g %.17g delta %.17g %.17g %.17g rot %.9g %.9g g%d\n"
                    "      want pos %.17g %.17g %.17g delta %.17g %.17g %.17g rot %.9g %.9g g%d\n",
                    name, tick_no, entity->position.x, entity->position.y, entity->position.z,
                    entity->delta_movement.x, entity->delta_movement.y, entity->delta_movement.z,
                    (double)entity->y_rot, (double)entity->x_rot, rent->on_ground ? 1 : 0,
                    bits_double(v[0]), bits_double(v[1]), bits_double(v[2]), bits_double(v[3]),
                    bits_double(v[4]), bits_double(v[5]), (double)bits_float(v[6]), (double)bits_float(v[7]), ground);
            }
            if (!ok) case_ok = false;
            tick_checks++;
        }
    }
    check(case_ok, name);
    cases++;
    mc_world_destroy(world);
}

/* ---- tick order ---- */

/* The world tick as it was first written: every step searches all entities
 * for the pending one with the lowest tick_seq. mc777_world_tick sorts the
 * pending entities once; it must tick the same entities in the same order,
 * also when a tick removes an entity and the last one moves into its slot. */
static void reference_world_tick(McWorld *world)
{
    struct Mc777ChunkStore *store = world->chunks;
    for (size_t i = 0; i < world->entity_count; i++) {
        store->extras[i].tick_pending = store->extras[i].ticking;
    }
    for (;;) {
        size_t best = SIZE_MAX;
        for (size_t i = 0; i < world->entity_count; i++) {
            if (store->extras[i].tick_pending
                && (best == SIZE_MAX || store->extras[i].tick_seq < store->extras[best].tick_seq)) {
                best = i;
            }
        }
        if (best == SIZE_MAX) break;
        store->extras[best].tick_pending = false;
        Mc777TrackedEntity *entity = &world->entities[best];
        if (entity->type_id == MC777_TYPE_ITEM && entity->vehicle_id != -1) {
            size_t parent = mc777_world_entity_find(world, entity->vehicle_id);
            if (parent != SIZE_MAX && world->entities[parent].type_id == MC777_TYPE_ARMOR_STAND)
                entity->delta_movement = mc777_vec3(0, 0, 0);
        }
        mc777_world_tick_entity(world, best);
    }
    for (size_t i = 0; i < world->entity_count; i++) {
        const Mc777TrackedEntity *item = &world->entities[i];
        if (item->type_id != MC777_TYPE_ITEM || item->vehicle_id == -1) continue;
        size_t parent = mc777_world_entity_find(world, item->vehicle_id);
        if (parent == SIZE_MAX || world->entities[parent].type_id != MC777_TYPE_ARMOR_STAND) continue;
        const Mc777TrackedEntity *stand = &world->entities[parent];
        mc777_world_entity_set_pos(world, i, stand->position.x,
            stand->position.y + (double)stand->dimensions.height, stand->position.z);
    }
    mc777_border_tick(world);
    world->game_time = (int64_t)((uint64_t)world->game_time + 1U);
}

/* the first entity type the world tracks as a boat, -1 when none */
static int32_t find_boat_type(void)
{
    McError error;
    mc_error_clear(&error);
    McWorld *world = mc_world_create(-64, 384, &error);
    int32_t found = -1;
    if (world == NULL) return -1;
    for (int32_t type = 0; type < 256 && found < 0; type++) {
        if (!add_entity(world, 5000 + type, type, 0.5, 70.0, 0.5)) continue;
        size_t index = mc777_world_entity_find(world, 5000 + type);
        if (index != SIZE_MAX && world->entities[index].kind == (uint8_t)MC777_ENTITY_KIND_BOAT) found = type;
    }
    mc_world_destroy(world);
    return found;
}

#define ORDER_ENTITIES 48

/* ORDER_ENTITIES ticking entities whose tick order is a permutation of their
 * indices. Every fifth one is a boat and every tenth starts below the world,
 * where its first tick discards it. The others are items just above a
 * section boundary: the first tick drops each one into the section below,
 * which numbers it (section_seq) in the order the entities were ticked. */
static McWorld *order_world(int32_t boat_type, uint32_t seed)
{
    McError error;
    mc_error_clear(&error);
    McWorld *world = mc_world_create(-64, 384, &error);
    if (world == NULL) return NULL;
    uint64_t order[ORDER_ENTITIES];
    for (int i = 0; i < ORDER_ENTITIES; i++) order[i] = (uint64_t)i;
    for (int i = ORDER_ENTITIES - 1; i > 0; i--) {
        seed = seed * 1664525U + 1013904223U;
        int j = (int)((seed >> 8) % (uint32_t)(i + 1));
        uint64_t t = order[i]; order[i] = order[j]; order[j] = t;
    }
    for (int i = 0; i < ORDER_ENTITIES; i++) {
        const bool boat = i % 5 == 0;
        const double y = boat && i % 10 == 0 ? -200.0 : 80.01 + (double)(i % 3) * 16.0;
        if (!add_entity(world, 100 + i, boat ? boat_type : (int32_t)MC777_TYPE_ITEM,
                (double)i * 3.0 + 0.5, y, 0.5)) {
            mc_world_destroy(world);
            return NULL;
        }
        world->chunks->extras[i].ticking = true;
        world->chunks->extras[i].tick_seq = order[i];
    }
    world->chunks->next_tick_seq = (uint64_t)ORDER_ENTITIES;
    return world;
}

static bool order_worlds_equal(const McWorld *a, const McWorld *b)
{
    if (a->entity_count != b->entity_count || a->game_time != b->game_time) return false;
    for (size_t i = 0; i < a->entity_count; i++) {
        const Mc777TrackedEntity *x = &a->entities[i], *y = &b->entities[i];
        const Mc777WorldEntityExtra *ex = &a->chunks->extras[i], *ey = &b->chunks->extras[i];
        if (x->entity_id != y->entity_id || x->type_id != y->type_id
            || !same_double(x->position.x, y->position.x)
            || !same_double(x->position.y, y->position.y)
            || !same_double(x->position.z, y->position.z)
            || !same_double(x->delta_movement.x, y->delta_movement.x)
            || !same_double(x->delta_movement.y, y->delta_movement.y)
            || !same_double(x->delta_movement.z, y->delta_movement.z)
            || ex->tick_count != ey->tick_count || ex->tick_seq != ey->tick_seq
            || ex->section_key != ey->section_key || ex->section_seq != ey->section_seq
            || ex->ticking != ey->ticking || ex->tick_pending != ey->tick_pending) {
            return false;
        }
    }
    return true;
}

static void test_tick_order(void)
{
    const int32_t boat_type = find_boat_type();
    check(boat_type >= 0, "a boat entity type exists");
    if (boat_type < 0) return;
    for (uint32_t seed = 1U; seed <= 24U; seed++) {
        McWorld *reference = order_world(boat_type, seed);
        McWorld *sorted = order_world(boat_type, seed);
        check(reference != NULL && sorted != NULL, "tick order worlds created");
        if (reference != NULL && sorted != NULL) {
            bool same = order_worlds_equal(reference, sorted);
            size_t removed = 0U;
            const uint64_t sections_before = reference->chunks->next_section_seq;
            for (int tick = 0; tick < 6 && same; tick++) {
                if (tick == 2 || tick == 4) {
                    /* sink one more boat: this tick discards it in the middle of the list */
                    const int32_t id = 100 + (tick == 2 ? 5 : 35);
                    size_t i = mc777_world_entity_find(reference, id);
                    size_t j = mc777_world_entity_find(sorted, id);
                    same = i != SIZE_MAX && i == j;
                    if (same) {
                        mc777_world_entity_set_pos(reference, i, 0.5, -200.0, 0.5);
                        mc777_world_entity_set_pos(sorted, j, 0.5, -200.0, 0.5);
                    }
                }
                const size_t before = reference->entity_count;
                reference_world_tick(reference);
                mc777_world_tick(sorted);
                removed += before - reference->entity_count;
                same = same && order_worlds_equal(reference, sorted);
            }
            check(same, "sorted tick order matches the per-step search");
            /* the order is observable only if the items changed section */
            check(reference->chunks->next_section_seq - sections_before >= 30U,
                "the items crossed a section boundary while ticking");
            /* five boats start below the world and two more are sunk */
            check(removed == 7U, "ticks discarded the boats below the world");
        }
        if (reference != NULL) mc_world_destroy(reference);
        if (sorted != NULL) mc_world_destroy(sorted);
    }
}

int main(void)
{
    FILE *file = fopen("tests/fixtures/world/remote.trace", "r");
    if (file == NULL) {
        fprintf(stderr, "FAIL medium remote: cannot open tests/fixtures/world/remote.trace\n");
        return 1;
    }
    char line[1024];
    while (fgets(line, sizeof(line), file) != NULL) {
        if (strncmp(line, "case ", 5) == 0) {
            char name[96];
            snprintf(name, sizeof(name), "%.95s", line + 5);
            name[strcspn(name, "\n")] = '\0';
            replay_case(file, name);
        }
    }
    fclose(file);
    test_tick_order();
    printf("medium remote oracle: %d cases, %ld ticks\n", cases, tick_checks);
    if (failures != 0) {
        fprintf(stderr, "medium remote: %d of %d checks FAILED\n", failures, checks);
        return 1;
    }
    printf("medium remote: %d checks passed\n", checks);
    return 0;
}

#endif
