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
            snprintf(name, sizeof(name), "%s", line + 5);
            name[strcspn(name, "\n")] = '\0';
            replay_case(file, name);
        }
    }
    fclose(file);
    printf("medium remote oracle: %d cases, %ld ticks\n", cases, tick_checks);
    if (failures != 0) {
        fprintf(stderr, "medium remote: %d of %d checks FAILED\n", failures, checks);
        return 1;
    }
    printf("medium remote: %d checks passed\n", checks);
    return 0;
}

#endif
