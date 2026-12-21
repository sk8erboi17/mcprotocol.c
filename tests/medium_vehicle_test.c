/* MEDIUM vehicle tests: riding, and the boat the local player steers.
 *
 * Replays tests/fixtures/world/vehicle.trace, produced by tools/vehicle_oracle
 * from Mojang's 26.3 classes (AbstractBoat.tick with the local player aboard,
 * Entity.rideTick, Entity.positionRider, start and stop riding) in the order a
 * ClientLevel ticks a vehicle and its rider, and compares the vehicle
 * (position, motion, rotation, onGround, AbstractBoat.Status, paddle flags)
 * and the rider (position, motion, rotation, onGround) bit for bit after
 * every tick, and the push a boat gives a player on foot beside it. The
 * `attach` lines check the passenger attachment table.
 * Includes api.c (single translation unit, see the Makefile). */
#include "api.c"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP medium vehicle (MEDIUM unavailable on this target)");
    return 0;
}

#else

#define TEST_CB_ADD_ENTITY 1
#define TEST_CB_REMOVE_ENTITIES 78
#define TEST_CB_SET_PASSENGERS 109
#define TEST_PLAYER_ID 1

static int failures = 0;
static int checks = 0;

static void check(bool condition, const char *what)
{
    checks++;
    if (!condition) {
        failures++;
        fprintf(stderr, "FAIL medium vehicle: %s\n", what);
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
    return x == y || (a == 0.0 && b == 0.0);
}

static bool same_float(float a, float b)
{
    uint32_t x, y;
    memcpy(&x, &a, sizeof(x));
    memcpy(&y, &b, sizeof(y));
    return x == y || (a == 0.0F && b == 0.0F);
}

/* the packets the client sent during one tick */
typedef struct {
    int paddle_packets, move_vehicle_packets, other_packets;
    bool paddle_left, paddle_right;
    double vehicle_x, vehicle_y, vehicle_z;
    float vehicle_y_rot, vehicle_x_rot;
    bool vehicle_on_ground;
} Sent;

static void sink(void *userdata, int32_t packet_id, const unsigned char *payload, size_t size)
{
    Sent *sent = userdata;
    McReader reader;
    mc_reader_init(&reader, payload, size);
    if (packet_id == MC777_VEH_SB_PADDLE_BOAT) {
        sent->paddle_packets++;
        (void)mc_reader_bool(&reader, &sent->paddle_left);
        (void)mc_reader_bool(&reader, &sent->paddle_right);
    } else if (packet_id == MC777_VEH_SB_MOVE_VEHICLE) {
        sent->move_vehicle_packets++;
        (void)mc_reader_double(&reader, &sent->vehicle_x);
        (void)mc_reader_double(&reader, &sent->vehicle_y);
        (void)mc_reader_double(&reader, &sent->vehicle_z);
        (void)mc_reader_float(&reader, &sent->vehicle_y_rot);
        (void)mc_reader_float(&reader, &sent->vehicle_x_rot);
        (void)mc_reader_bool(&reader, &sent->vehicle_on_ground);
    } else {
        sent->other_packets++;
    }
}

static bool add_entity(McLocalPlayer *player, int32_t id, int32_t type, double x, double y, double z)
{
    unsigned char body[96];
    McPacket packet;
    McError error;
    mc_error_clear(&error);
    mc_packet_init(&packet, body, sizeof(body));
    mc_packet_varint(&packet, id);
    for (int i = 0; i < 16; i++) mc_packet_u8(&packet, (uint8_t)(0x10 + i + id));
    mc_packet_varint(&packet, type);
    mc_packet_double(&packet, x);
    mc_packet_double(&packet, y);
    mc_packet_double(&packet, z);
    for (int i = 0; i < 4; i++) mc_packet_u8(&packet, 0U);
    mc_packet_varint(&packet, 0);
    return mc_local_player_apply_packet(player, TEST_CB_ADD_ENTITY, body, packet.length, &error);
}

static int cases = 0;
static long tick_checks = 0;
static long attach_checks = 0;

typedef struct {
    McWorld *world;
    McLocalPlayer *player;
    int32_t vehicle_id;
    bool left, right, up, down;
    Sent sent;
} Scene;

static size_t vehicle_index(const Scene *scene)
{
    return mc777_world_entity_find(scene->world, scene->vehicle_id);
}

/* the rider columns of a tick line */
static bool rider_matches(const Scene *scene, char v[][20], int ground, const char *name, const char *kind,
    int tick_no, bool report)
{
    const Mc777EntityFields *e = &scene->player->entity;
    const bool ok = same_double(e->position.x, bits_double(v[0])) && same_double(e->position.y, bits_double(v[1]))
        && same_double(e->position.z, bits_double(v[2])) && same_double(e->delta_movement.x, bits_double(v[3]))
        && same_double(e->delta_movement.y, bits_double(v[4])) && same_double(e->delta_movement.z, bits_double(v[5]))
        && same_float(e->y_rot, bits_float(v[6])) && same_float(e->x_rot, bits_float(v[7]))
        && e->on_ground == (ground != 0);
    if (!ok && report) {
        fprintf(stderr, "  %s %s %d rider: got pos %.17g %.17g %.17g delta %.17g %.17g %.17g rot %.9g %.9g g%d\n"
            "      want pos %.17g %.17g %.17g delta %.17g %.17g %.17g rot %.9g %.9g g%d\n",
            name, kind, tick_no, e->position.x, e->position.y, e->position.z, e->delta_movement.x,
            e->delta_movement.y, e->delta_movement.z, (double)e->y_rot, (double)e->x_rot, e->on_ground ? 1 : 0,
            bits_double(v[0]), bits_double(v[1]), bits_double(v[2]), bits_double(v[3]), bits_double(v[4]),
            bits_double(v[5]), (double)bits_float(v[6]), (double)bits_float(v[7]), ground);
    }
    return ok;
}

static void replay_case(FILE *file, const char *name)
{
    McError error;
    mc_error_clear(&error);
    Scene scene;
    memset(&scene, 0, sizeof(scene));
    scene.vehicle_id = -1;
    scene.world = mc_world_create(-64, 384, &error);
    check(scene.world != NULL, "world created");
    if (scene.world == NULL) return;
    scene.player = mc_local_player_create(scene.world, &error);
    check(scene.player != NULL, "player created");
    if (scene.player == NULL) {
        mc_world_destroy(scene.world);
        return;
    }
    /* tools/physics_oracle's OraclePlayer: a plain Player, entity id 1, that is the local player */
    scene.player->sim = (uint8_t)MC777_SIM_PLAYER;
    scene.player->entity.id = TEST_PLAYER_ID;
    char line[2048];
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
                        if (!mc_world_set_block(scene.world, x, y, z, c[6], &error)) check(false, "set_block");
                    }
                }
            }
        } else if (strncmp(line, "vehicle ", 8) == 0 || strncmp(line, "other ", 6) == 0) {
            const bool is_vehicle = line[0] == 'v';
            int type, id;
            char v[4][20];
            if (sscanf(line + (is_vehicle ? 8 : 6), "%d %d %19s %19s %19s %19s", &type, &id, v[0], v[1], v[2],
                    v[3]) != 6) {
                check(false, "entity parses");
                break;
            }
            const bool added = add_entity(scene.player, id, type, bits_double(v[0]), bits_double(v[1]),
                bits_double(v[2]));
            const size_t index = mc777_world_entity_find(scene.world, id);
            check(added && index != SIZE_MAX, "entity added");
            if (index == SIZE_MAX) break;
            Mc777TrackedEntity *entity = &scene.world->entities[index];
            mc777_world_entity_set_rot(entity, bits_float(v[3]), 0.0F);
            scene.world->chunks->extras[index].y_rot_o = entity->y_rot;
            scene.world->chunks->extras[index].x_rot_o = entity->x_rot;
            /* the oracle only ticks the vehicle */
            scene.world->chunks->extras[index].ticking = is_vehicle;
            if (is_vehicle) scene.vehicle_id = id;
        } else if (strncmp(line, "head ", 5) == 0) {
            int id = 0;
            char v[2][20];
            if (sscanf(line, "head %d %19s %19s", &id, v[0], v[1]) != 3) {
                check(false, "head parses");
                break;
            }
            const size_t index = mc777_world_entity_find(scene.world, id);
            check(index != SIZE_MAX, "head of a known entity");
            if (index == SIZE_MAX) break;
            scene.world->chunks->extras[index].y_head_rot = bits_float(v[0]);
            scene.world->chunks->extras[index].y_head_rot_o = bits_float(v[0]);
            mc777_world_entity_set_x_rot(&scene.world->entities[index], bits_float(v[1]));
            scene.world->chunks->extras[index].x_rot_o = bits_float(v[1]);
        } else if (strncmp(line, "player ", 7) == 0) {
            char v[5][20];
            if (sscanf(line, "player %19s %19s %19s %19s %19s", v[0], v[1], v[2], v[3], v[4]) != 5) {
                check(false, "player parses");
                break;
            }
            mc777_entity_set_pos(scene.player, mc777_vec3(bits_double(v[0]), bits_double(v[1]), bits_double(v[2])));
            mc777_entity_set_y_rot(scene.player, bits_float(v[3]));
            mc777_entity_set_x_rot(scene.player, bits_float(v[4]));
            mc777_entity_set_old_pos_and_rot(scene.player);
        } else if (strncmp(line, "mount ", 6) == 0) {
            unsigned char body[64];
            McPacket packet;
            int consumed = 0, vehicle = 0, count = 0;
            if (sscanf(line, "mount %d %d%n", &vehicle, &count, &consumed) != 2) {
                check(false, "mount parses");
                break;
            }
            mc_packet_init(&packet, body, sizeof(body));
            mc_packet_varint(&packet, vehicle);
            mc_packet_varint(&packet, count);
            const char *at = line + consumed;
            for (int i = 0; i < count; i++) {
                int id = 0, used = 0;
                if (sscanf(at, "%d%n", &id, &used) != 1) {
                    check(false, "mount id parses");
                    break;
                }
                at += used;
                mc_packet_varint(&packet, id);
            }
            scene.player->local.out = sink;
            scene.player->local.out_userdata = &scene.sent;
            check(mc_local_player_apply_packet(scene.player, TEST_CB_SET_PASSENGERS, body, packet.length, &error),
                "set_passengers applies");
        } else if (strncmp(line, "look ", 5) == 0) {
            char v[2][20];
            if (sscanf(line, "look %19s %19s", v[0], v[1]) != 2) {
                check(false, "look parses");
                break;
            }
            mc777_entity_set_y_rot(scene.player, bits_float(v[0]));
            mc777_entity_set_x_rot(scene.player, bits_float(v[1]));
            mc777_veh_on_player_turned(scene.player);
        } else if (strncmp(line, "keys ", 5) == 0) {
            int k[4];
            if (sscanf(line, "keys %d %d %d %d", &k[0], &k[1], &k[2], &k[3]) != 4) {
                check(false, "keys parses");
                break;
            }
            scene.left = k[0] != 0;
            scene.right = k[1] != 0;
            scene.up = k[2] != 0;
            scene.down = k[3] != 0;
        } else if (strncmp(line, "tick V ", 7) == 0 || strncmp(line, "ftick V ", 8) == 0) {
            /* ftick: the player is on foot and ticks after the vehicle (ClientLevel.tickNonPassenger) */
            const bool on_foot = line[0] == 'f';
            char v[7][20], p[10][20];
            int ground, status, paddle_left, paddle_right, rider_ground;
            if (sscanf(line + (on_foot ? 1 : 0), "tick V %19s %19s %19s %19s %19s %19s %19s %d %d %d %d P %19s %19s %19s %19s %19s "
                    "%19s %19s %19s %d %19s %19s", v[0], v[1], v[2], v[3], v[4], v[5], v[6], &ground, &status,
                    &paddle_left, &paddle_right, p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], &rider_ground,
                    p[8], p[9]) != 22) {
                check(false, "tick parses");
                break;
            }
            const size_t before = vehicle_index(&scene);
            const bool was_authoritative = before != SIZE_MAX
                && mc777_veh_tracked_authoritative(scene.world, before);
            memset(&scene.sent, 0, sizeof(scene.sent));
            scene.player->local.out = sink;
            scene.player->local.out_userdata = &scene.sent;
            scene.world->push_target = scene.player;
            mc777_world_tick(scene.world);
            scene.world->push_target = NULL;
            if (on_foot) {
                if (scene.player->entity.is_passenger && case_ok) {
                    fprintf(stderr, "  %s: the player on foot rides\n", name);
                    case_ok = false;
                }
                mc777_entity_common_tick(scene.player);
                mc777_entity_tick(scene.player);
            }
            /* the tail of LocalPlayer.rideTick, by hand as in the oracle */
            const size_t boat = mc777_veh_controlled_boat(scene.player);
            if (boat != SIZE_MAX) {
                mc777_veh_boat_set_input(scene.world, boat, scene.left, scene.right, scene.up, scene.down);
            }
            tick_no++;
            const size_t index = vehicle_index(&scene);
            bool ok = index != SIZE_MAX;
            if (ok) {
                const Mc777TrackedEntity *entity = &scene.world->entities[index];
                const Mc777Rent *rent = &scene.world->chunks->extras[index].rent;
                bool local = false;
                const bool controller = mc777_veh_first_passenger_is_player(scene.world, scene.vehicle_id, &local);
                const int got_status = entity->kind == (uint8_t)MC777_ENTITY_KIND_BOAT
                    ? (int)rent->boat_status - 1 : -1;
                const bool got_left = rent->boat_paddle_left && controller;
                const bool got_right = rent->boat_paddle_right && controller;
                ok = same_double(entity->position.x, bits_double(v[0]))
                    && same_double(entity->position.y, bits_double(v[1]))
                    && same_double(entity->position.z, bits_double(v[2]))
                    && same_double(entity->delta_movement.x, bits_double(v[3]))
                    && same_double(entity->delta_movement.y, bits_double(v[4]))
                    && same_double(entity->delta_movement.z, bits_double(v[5]))
                    && same_float(entity->y_rot, bits_float(v[6])) && rent->on_ground == (ground != 0)
                    && got_status == status && got_left == (paddle_left != 0) && got_right == (paddle_right != 0);
                if (!ok && case_ok) {
                    fprintf(stderr, "  %s tick %d vehicle: got pos %.17g %.17g %.17g delta %.17g %.17g %.17g rot %.9g "
                        "g%d status %d paddles %d%d\n      want pos %.17g %.17g %.17g delta %.17g %.17g %.17g rot %.9g "
                        "g%d status %d paddles %d%d\n", name, tick_no, entity->position.x, entity->position.y,
                        entity->position.z, entity->delta_movement.x, entity->delta_movement.y,
                        entity->delta_movement.z, (double)entity->y_rot, rent->on_ground ? 1 : 0, got_status,
                        got_left ? 1 : 0, got_right ? 1 : 0, bits_double(v[0]), bits_double(v[1]), bits_double(v[2]),
                        bits_double(v[3]), bits_double(v[4]), bits_double(v[5]), (double)bits_float(v[6]), ground,
                        status, paddle_left, paddle_right);
                }
                /* AbstractBoat.tick reports the paddles of the boat the player steers, once a tick */
                const bool packets_ok = was_authoritative
                    ? scene.sent.paddle_packets == 1 && scene.sent.paddle_left == (paddle_left != 0)
                        && scene.sent.paddle_right == (paddle_right != 0)
                    : scene.sent.paddle_packets == 0;
                if (!packets_ok && case_ok) {
                    fprintf(stderr, "  %s tick %d: %d paddle packets (%d%d), authoritative %d\n", name, tick_no,
                        scene.sent.paddle_packets, scene.sent.paddle_left ? 1 : 0, scene.sent.paddle_right ? 1 : 0,
                        was_authoritative ? 1 : 0);
                }
                ok = ok && packets_ok && scene.sent.move_vehicle_packets == 0 && scene.sent.other_packets == 0;
            } else if (case_ok) {
                fprintf(stderr, "  %s tick %d: the vehicle is gone\n", name, tick_no);
            }
            if (!rider_matches(&scene, p, rider_ground, name, on_foot ? "ftick" : "tick", tick_no, case_ok && ok)) {
                ok = false;
            }
            if (!ok) case_ok = false;
            tick_checks++;
        } else if (strncmp(line, "rtick ", 6) == 0 || strncmp(line, "ptick ", 6) == 0) {
            const bool riding = line[0] == 'r';
            char p[8][20];
            int rider_ground;
            if (sscanf(line + 6, "%19s %19s %19s %19s %19s %19s %19s %19s %d", p[0], p[1], p[2], p[3], p[4], p[5],
                    p[6], p[7], &rider_ground) != 9) {
                check(false, "rider tick parses");
                break;
            }
            if (riding != scene.player->entity.is_passenger && case_ok) {
                fprintf(stderr, "  %s: the player %s\n", name, riding ? "does not ride" : "still rides");
                case_ok = false;
            }
            if (riding) {
                /* a vehicle the client does not tick here: ClientLevel.tickPassenger alone */
                mc777_veh_tick_rider(scene.player);
            } else {
                /* ClientLevel.tickNonPassenger */
                mc777_entity_common_tick(scene.player);
                mc777_entity_tick(scene.player);
            }
            tick_no++;
            if (!rider_matches(&scene, p, rider_ground, name, riding ? "rtick" : "ptick", tick_no, case_ok)) {
                case_ok = false;
            }
            tick_checks++;
        } else if (strncmp(line, "remove ", 7) == 0) {
            unsigned char body[16];
            McPacket packet;
            int id = 0;
            if (sscanf(line, "remove %d", &id) != 1) {
                check(false, "remove parses");
                break;
            }
            mc_packet_init(&packet, body, sizeof(body));
            mc_packet_varint(&packet, 1);
            mc_packet_varint(&packet, id);
            const bool rode = scene.player->entity.is_passenger;
            check(mc_local_player_apply_packet(scene.player, TEST_CB_REMOVE_ENTITIES, body, packet.length, &error),
                "remove_entities applies");
            check(!scene.player->entity.is_passenger && scene.player->entity.vehicle_id == -1,
                "the rider of a removed vehicle stops riding");
            check(scene.player->local.has_removed_vehicle == rode
                && (!rode || scene.player->local.removed_vehicle_id == id), "the removed vehicle is remembered");
        }
    }
    check(case_ok, name);
    cases++;
    mc_local_player_destroy(scene.player);
    mc_world_destroy(scene.world);
}

/* attach <type id> <name> <height> <count> <x y z>...: Mojang's PASSENGER points of every type */
static void check_attach(const char *line)
{
    int type = 0, count = 0, consumed = 0;
    char type_name[64], height[20];
    if (sscanf(line, "attach %d %63s %19s %d%n", &type, type_name, height, &count, &consumed) != 4 || count < 1) {
        check(false, "attach parses");
        return;
    }
    const char *at = line + consumed;
    bool ok = true;
    Mc777Vec3 last = mc777_vec3(0.0, 0.0, 0.0);
    for (int i = 0; i < count + 2; i++) {
        /* past the list EntityAttachments.getClamped repeats the last point */
        if (i < count) {
            char v[3][20];
            int used = 0;
            if (sscanf(at, "%19s %19s %19s%n", v[0], v[1], v[2], &used) != 3) {
                check(false, "attach point parses");
                return;
            }
            at += used;
            last = mc777_vec3(bits_double(v[0]), bits_double(v[1]), bits_double(v[2]));
        }
        Mc777Vec3 point;
        if (!mc777_veh_type_passenger_point(type, (uint32_t)i, &point)) {
            /* the fallback: (0, height, 0) of the entity's dimensions */
            point = mc777_vec3(0.0, (double)bits_float(height), 0.0);
        }
        if (!same_double(point.x, last.x) || !same_double(point.y, last.y) || !same_double(point.z, last.z)) {
            ok = false;
        }
    }
    const char *registered = type >= 0 && type < 161 ? mc777_gen_inv_reg_entity_type[type] : NULL;
    if (registered == NULL || strncmp(registered, "minecraft:", 10U) != 0 || strcmp(registered + 10, type_name) != 0) {
        ok = false;
    }
    if (!ok) fprintf(stderr, "  passenger attachment of entity type %d (%s) differs\n", type, type_name);
    check(ok, "passenger attachment point");
    attach_checks++;
}

/* A display can carry a seat that carries the local player. Only the root
 * receives position packets. Each subsequent tick must place both riders. */
static void test_nested_seat(void)
{
    McError error;
    mc_error_clear(&error);
    McWorld *world = mc_world_create(-64, 384, &error);
    McLocalPlayer *player = world != NULL ? mc_local_player_create(world, &error) : NULL;
    check(player != NULL, "nested scene created");
    if (player == NULL) {
        if (world != NULL) mc_world_destroy(world);
        return;
    }
    player->sim = (uint8_t)MC777_SIM_PLAYER;
    player->entity.id = TEST_PLAYER_ID;
    int32_t display = -1, donkey = -1;
    for (int32_t type = 0; type < 161; type++) {
        const char *name = mc777_gen_inv_reg_entity_type[type];
        if (strcmp(name, "minecraft:block_display") == 0) display = type;
        if (strcmp(name, "minecraft:donkey") == 0) donkey = type;
    }
    const int32_t seat_id = 8;
    check(display >= 0 && add_entity(player, 7, display, 1.0, 64.0, 2.0), "carrier added");
    check(donkey >= 0 && add_entity(player, seat_id, donkey, 0.0, 0.0, 0.0), "seat added");
    size_t root = mc777_world_entity_find(world, 7);
    size_t seat = mc777_world_entity_find(world, seat_id);
    if (root != SIZE_MAX && seat != SIZE_MAX) {
        world->entities[seat].scale = 0.0625;
        mc777_veh_set_passengers(world, 7, &seat_id, 1);
        mc777_veh_set_passengers(world, seat_id, &player->entity.id, 1);
        mc777_veh_position_rider(player);
        Mc777Vec3 from = player->entity.position;
        check(from.x == 1.0 && from.z == 2.0 && from.y > 63.4 && from.y < 64.0, "nested rider attachment");
        mc777_world_entity_set_pos(world, root, 6.0, 62.0, -3.0);
        mc777_veh_position_rider(player);
        Mc777Vec3 to = player->entity.position;
        check(to.x == 6.0 && to.z == -3.0 && to.y == from.y - 2.0, "nested rider follows moving root");
        mc777_veh_set_passengers(world, 7, NULL, 0);
        mc777_world_entity_set_pos(world, root, 16.0, 65.0, -7.0);
        mc777_veh_position_rider(player);
        check(player->entity.position.x == to.x && player->entity.position.z == to.z,
            "detached seat stops following root");
    }
    mc_local_player_destroy(player);
    mc_world_destroy(world);
}

/* a vehicle the player does not steer keeps the server's position; the one it steers ignores it */
static void test_authority_packets(void)
{
    McError error;
    mc_error_clear(&error);
    McWorld *world = mc_world_create(-64, 384, &error);
    McLocalPlayer *player = world != NULL ? mc_local_player_create(world, &error) : NULL;
    check(player != NULL, "authority scene created");
    if (player == NULL) {
        if (world != NULL) mc_world_destroy(world);
        return;
    }
    player->sim = (uint8_t)MC777_SIM_PLAYER;
    player->entity.id = TEST_PLAYER_ID;
    int32_t boat_type = -1;
    for (int32_t type = 0; type < 161; type++) {
        if (strcmp(mc777_gen_inv_reg_entity_type[type], "minecraft:oak_boat") == 0) boat_type = type;
    }
    check(boat_type >= 0, "oak_boat is registered");
    for (int x = -4; x <= 4; x++) {
        for (int z = -4; z <= 4; z++) (void)mc_world_set_block(world, x, 63, z, 1, &error);
    }
    check(add_entity(player, 7, boat_type, 0.5, 64.0, 0.5), "boat added");
    size_t index = mc777_world_entity_find(world, 7);
    check(index != SIZE_MAX && !mc777_veh_tracked_authoritative(world, index), "an empty boat is the server's");
    Sent sent;
    memset(&sent, 0, sizeof(sent));
    player->local.out = sink;
    player->local.out_userdata = &sent;
    /* entity_position_sync (packet 35): PositionPath.Linear, rotation, onGround */
    unsigned char body[64];
    McPacket packet;
    mc_packet_init(&packet, body, sizeof(body));
    mc_packet_varint(&packet, 7);
    mc_packet_varint(&packet, 0);
    mc_packet_double(&packet, 2.5);
    mc_packet_double(&packet, 64.0);
    mc_packet_double(&packet, 0.5);
    mc_packet_float(&packet, 0.0F);
    mc_packet_float(&packet, 0.0F);
    mc_packet_u8(&packet, 1U);
    check(mc_local_player_apply_packet(player, 35, body, packet.length, &error), "position sync applies");
    /* a ticking boat is led there in its three interpolation steps */
    for (int i = 0; i < 4; i++) mc777_world_tick(world);
    index = mc777_world_entity_find(world, 7);
    check(index != SIZE_MAX && same_double(world->entities[index].position.x, 2.5),
        "the server moves a boat nobody steers");
    /* the player boards: the boat is now the client's and the same packet only moves the codec base */
    unsigned char mount[8];
    McPacket mount_packet;
    mc_packet_init(&mount_packet, mount, sizeof(mount));
    mc_packet_varint(&mount_packet, 7);
    mc_packet_varint(&mount_packet, 1);
    mc_packet_varint(&mount_packet, TEST_PLAYER_ID);
    check(mc_local_player_apply_packet(player, TEST_CB_SET_PASSENGERS, mount, mount_packet.length, &error),
        "set_passengers applies");
    int32_t riding = -1;
    check(mc_local_player_vehicle(player, &riding) && riding == 7, "mc_local_player_vehicle names the boat");
    check(mc777_veh_tracked_authoritative(world, index), "the boat the player steers is the client's");
    mc_packet_init(&packet, body, sizeof(body));
    mc_packet_varint(&packet, 7);
    mc_packet_varint(&packet, 0);
    mc_packet_double(&packet, -3.5);
    mc_packet_double(&packet, 64.0);
    mc_packet_double(&packet, 0.5);
    mc_packet_float(&packet, 90.0F);
    mc_packet_float(&packet, 0.0F);
    mc_packet_u8(&packet, 1U);
    check(mc_local_player_apply_packet(player, 35, body, packet.length, &error), "position sync applies again");
    check(same_double(world->entities[index].position.x, 2.5) && same_float(world->entities[index].y_rot, 0.0F),
        "a position sync does not move the boat the player steers");
    check(same_double(world->chunks->extras[index].codec_base.x, -3.5), "it still moves the position codec base");
    /* a clientbound move_vehicle (packet 58) farther than 1e-5 snaps the boat and is answered */
    memset(&sent, 0, sizeof(sent));
    mc_packet_init(&packet, body, sizeof(body));
    mc_packet_double(&packet, 1.25);
    mc_packet_double(&packet, 64.0);
    mc_packet_double(&packet, 0.5);
    mc_packet_float(&packet, 450.0F);
    mc_packet_float(&packet, 0.0F);
    check(mc_local_player_apply_packet(player, MC777_CB_MOVE_VEHICLE, body, packet.length, &error),
        "move_vehicle applies");
    check(same_double(world->entities[index].position.x, 1.25) && same_float(world->entities[index].y_rot, 90.0F),
        "move_vehicle snaps the boat (the rotation modulo 360)");
    check(sent.move_vehicle_packets == 1 && same_double(sent.vehicle_x, 1.25) && same_float(sent.vehicle_y_rot, 90.0F),
        "move_vehicle is answered with the boat's place");
    /* the same place again: no snap, still answered */
    memset(&sent, 0, sizeof(sent));
    check(mc_local_player_apply_packet(player, MC777_CB_MOVE_VEHICLE, body, packet.length, &error),
        "move_vehicle applies twice");
    check(sent.move_vehicle_packets == 1, "an unchanged move_vehicle is answered too");
    /* a teleport of the player does not move a rider, but is confirmed */
    const Mc777Vec3 rider_at = player->entity.position;
    memset(&sent, 0, sizeof(sent));
    mc_packet_init(&packet, body, sizeof(body));
    mc_packet_varint(&packet, 5);
    mc_packet_double(&packet, 100.0);
    mc_packet_double(&packet, 80.0);
    mc_packet_double(&packet, 100.0);
    for (int i = 0; i < 3; i++) mc_packet_double(&packet, 0.0);
    mc_packet_float(&packet, 0.0F);
    mc_packet_float(&packet, 0.0F);
    mc_packet_i32(&packet, 0);
    check(mc_local_player_apply_packet(player, MC777_CB_PLAYER_POSITION, body, packet.length, &error),
        "player_position applies to a rider");
    check(same_double(player->entity.position.x, rider_at.x) && same_double(player->entity.position.y, rider_at.y),
        "a rider is not moved by player_position");
    check(sent.other_packets == 1, "the teleport of a rider is still confirmed");
    /* the boat is removed: its later teleport goes to the player (removedPlayerVehicleId) */
    mc_packet_init(&packet, body, sizeof(body));
    mc_packet_varint(&packet, 1);
    mc_packet_varint(&packet, 7);
    check(mc_local_player_apply_packet(player, TEST_CB_REMOVE_ENTITIES, body, packet.length, &error),
        "remove_entities applies");
    check(!mc_local_player_vehicle(player, &riding), "no vehicle after the removal");
    mc_packet_init(&packet, body, sizeof(body));
    mc_packet_varint(&packet, 7);
    mc_packet_double(&packet, 9.0);
    mc_packet_double(&packet, 70.0);
    mc_packet_double(&packet, -9.0);
    for (int i = 0; i < 3; i++) mc_packet_double(&packet, 0.0);
    mc_packet_float(&packet, 33.0F);
    mc_packet_float(&packet, 0.0F);
    mc_packet_i32(&packet, 0);
    mc_packet_u8(&packet, 0U);
    check(mc_local_player_apply_packet(player, MC777_CB_TELEPORT_ENTITY, body, packet.length, &error),
        "teleport of the removed vehicle applies");
    check(same_double(player->entity.position.x, 9.0) && same_double(player->entity.position.y, 70.0)
        && same_double(player->entity.position.z, -9.0) && same_float(player->entity.y_rot, 33.0F),
        "the teleport of the vehicle the player was taken off moves the player");
    /* an entity with that id appearing again forgets the removed vehicle */
    check(add_entity(player, 7, boat_type, 0.5, 64.0, 0.5), "boat added again");
    check(!player->local.has_removed_vehicle, "a new entity with the id clears the removed vehicle");
    mc_local_player_destroy(player);
    mc_world_destroy(world);
}

/* the packets of whole client ticks, in order */
typedef struct {
    int32_t ids[32];
    int count;
    bool paddle_left, paddle_right;
    double vehicle_x, vehicle_y, vehicle_z;
    float vehicle_y_rot, rot_yaw, rot_pitch;
    uint8_t rot_flags;
} Order;

static void order_sink(void *userdata, int32_t packet_id, const unsigned char *payload, size_t size)
{
    Order *order = userdata;
    McReader reader;
    mc_reader_init(&reader, payload, size);
    if (order->count < 32) order->ids[order->count++] = packet_id;
    if (packet_id == MC777_VEH_SB_PADDLE_BOAT) {
        (void)mc_reader_bool(&reader, &order->paddle_left);
        (void)mc_reader_bool(&reader, &order->paddle_right);
    } else if (packet_id == MC777_VEH_SB_MOVE_VEHICLE) {
        (void)mc_reader_double(&reader, &order->vehicle_x);
        (void)mc_reader_double(&reader, &order->vehicle_y);
        (void)mc_reader_double(&reader, &order->vehicle_z);
        (void)mc_reader_float(&reader, &order->vehicle_y_rot);
    } else if (packet_id == MC777_SB_MOVE_PLAYER_ROT) {
        (void)mc_reader_float(&reader, &order->rot_yaw);
        (void)mc_reader_float(&reader, &order->rot_pitch);
        (void)mc_reader_u8(&reader, &order->rot_flags);
    }
}

static bool order_is(const Order *order, const int32_t *want, int count)
{
    if (order->count != count) return false;
    for (int i = 0; i < count; i++) {
        if (order->ids[i] != want[i]) return false;
    }
    return true;
}

static void print_order(const char *what, const Order *order)
{
    fprintf(stderr, "  %s:", what);
    for (int i = 0; i < order->count; i++) fprintf(stderr, " %d", order->ids[i]);
    fprintf(stderr, "\n");
}

/* a whole client tick of the LocalPlayer in a boat (Minecraft.tick): what goes out, and in which order */
static void test_local_player_boat(void)
{
    McError error;
    mc_error_clear(&error);
    McWorld *world = mc_world_create(-64, 384, &error);
    McLocalPlayer *player = world != NULL ? mc_local_player_create(world, &error) : NULL;
    check(player != NULL, "local player scene created");
    if (player == NULL) {
        if (world != NULL) mc_world_destroy(world);
        return;
    }
    player->entity.id = TEST_PLAYER_ID;
    int32_t boat_type = -1;
    for (int32_t type = 0; type < 161; type++) {
        if (strcmp(mc777_gen_inv_reg_entity_type[type], "minecraft:oak_boat") == 0) boat_type = type;
    }
    for (int x = -8; x <= 8; x++) {
        for (int z = -8; z <= 8; z++) (void)mc_world_set_block(world, x, 63, z, 1, &error);
    }
    McPlayerState start;
    memset(&start, 0, sizeof(start));
    start.x = 2.5;
    start.y = 64.0;
    start.z = 2.5;
    mc_local_player_reset(player, &start);
    check(add_entity(player, 7, boat_type, 0.5, 64.0, 0.5), "boat added");
    McPlayerInput input;
    memset(&input, 0, sizeof(input));
    Order order;
    memset(&order, 0, sizeof(order));
    /* on foot: the position goes out, nothing about a vehicle */
    for (int i = 0; i < 3; i++) {
        memset(&order, 0, sizeof(order));
        check(mc_local_player_tick(player, &input, order_sink, &order, &error), "tick on foot");
    }
    bool vehicle_packets = false;
    for (int i = 0; i < order.count; i++) {
        if (order.ids[i] == MC777_VEH_SB_PADDLE_BOAT || order.ids[i] == MC777_VEH_SB_MOVE_VEHICLE) {
            vehicle_packets = true;
        }
    }
    check(!vehicle_packets && order.count >= 1 && order.ids[order.count - 1] == MC777_SB_CLIENT_TICK_END,
        "no vehicle packets on foot");
    unsigned char mount[8];
    McPacket mount_packet;
    mc_packet_init(&mount_packet, mount, sizeof(mount));
    mc_packet_varint(&mount_packet, 7);
    mc_packet_varint(&mount_packet, 1);
    mc_packet_varint(&mount_packet, TEST_PLAYER_ID);
    check(mc_local_player_apply_packet(player, TEST_CB_SET_PASSENGERS, mount, mount_packet.length, &error),
        "set_passengers applies");
    const size_t index = mc777_world_entity_find(world, 7);
    check(index != SIZE_MAX && player->entity.is_passenger, "the player rides the boat");
    if (index == SIZE_MAX) {
        mc_local_player_destroy(player);
        mc_world_destroy(world);
        return;
    }
    /* first tick aboard, the forward key held: AbstractBoat.tick reports the paddles it had before
     * this tick's LocalPlayer.rideTick, then sendChanges: player_input, the rotation, the vehicle */
    input.forward = true;
    memset(&order, 0, sizeof(order));
    check(mc_local_player_tick(player, &input, order_sink, &order, &error), "first tick aboard");
    static const int32_t first[] = { MC777_VEH_SB_PADDLE_BOAT, MC777_SB_PLAYER_INPUT, MC777_SB_MOVE_PLAYER_ROT,
        MC777_VEH_SB_MOVE_VEHICLE, MC777_SB_CLIENT_TICK_END };
    if (!order_is(&order, first, 5)) print_order("first tick aboard", &order);
    check(order_is(&order, first, 5), "paddle_boat, player_input, rotation, move_vehicle, tick_end");
    check(!order.paddle_left && !order.paddle_right, "the paddles rest until the keys reach the boat");
    check(player->local.hands_busy, "steering keeps the hands busy");
    check(same_double(order.vehicle_x, world->entities[index].position.x)
        && same_double(order.vehicle_y, world->entities[index].position.y)
        && same_double(order.vehicle_z, world->entities[index].position.z)
        && same_float(order.vehicle_y_rot, world->entities[index].y_rot), "move_vehicle carries the boat's place");
    check((order.rot_flags & 1U) == 0U, "a rider is not on the ground");
    /* second tick: both paddles, the boat moves along its bow (yaw 0 is +z), no player_input again */
    const double z_before = world->entities[index].position.z;
    memset(&order, 0, sizeof(order));
    check(mc_local_player_tick(player, &input, order_sink, &order, &error), "second tick aboard");
    static const int32_t second[] = { MC777_VEH_SB_PADDLE_BOAT, MC777_SB_MOVE_PLAYER_ROT, MC777_VEH_SB_MOVE_VEHICLE,
        MC777_SB_CLIENT_TICK_END };
    if (!order_is(&order, second, 4)) print_order("second tick aboard", &order);
    check(order_is(&order, second, 4), "paddle_boat, rotation, move_vehicle, tick_end");
    check(order.paddle_left && order.paddle_right, "the forward key moves both paddles");
    check(world->entities[index].position.z > z_before, "the boat moves forward");
    McPlayerState state;
    mc_local_player_state(player, &state);
    /* Entity.positionRider: the seat of an oak boat is 0.1875 above its feet, the player sits 0.6 lower */
    check(same_double(state.x, world->entities[index].position.x)
        && same_double(state.y, world->entities[index].position.y + (double)(0.5625F / 3.0F) - 0.6)
        && same_double(state.z, world->entities[index].position.z), "the rider sits on the seat");
    /* the camera turns past the boat's limit: AbstractBoat.clampRotation holds it 105 degrees off the bow */
    input.forward = false;
    input.yaw = 170.0F;
    memset(&order, 0, sizeof(order));
    check(mc_local_player_tick(player, &input, order_sink, &order, &error), "tick with the camera turned");
    mc_local_player_state(player, &state);
    check(same_float(state.yaw, world->entities[index].y_rot + 105.0F), "the boat clamps the rider's yaw");
    check(same_float(order.rot_yaw, state.yaw), "the clamped yaw is the one reported");
    check(!player->local.hands_busy, "released keys free the hands");
    /* the left key alone turns the boat to the left: deltaRotation--, and the right paddle moves */
    input.yaw = state.yaw;
    input.left = true;
    for (int i = 0; i < 3; i++) {
        memset(&order, 0, sizeof(order));
        check(mc_local_player_tick(player, &input, order_sink, &order, &error), "tick turning left");
    }
    check(world->entities[index].y_rot < 0.0F, "the left key turns the boat left");
    check(order.paddle_right && !order.paddle_left, "turning left moves the right paddle");
    /* the server takes the player off: the next tick walks again */
    unsigned char body[8];
    McPacket packet;
    mc_packet_init(&packet, body, sizeof(body));
    mc_packet_varint(&packet, 7);
    mc_packet_varint(&packet, 0);
    check(mc_local_player_apply_packet(player, TEST_CB_SET_PASSENGERS, body, packet.length, &error),
        "empty set_passengers applies");
    check(!player->entity.is_passenger && !player->local.hands_busy, "the player left the boat");
    memset(&input, 0, sizeof(input));
    mc_local_player_state(player, &state);
    input.yaw = state.yaw;
    memset(&order, 0, sizeof(order));
    check(mc_local_player_tick(player, &input, order_sink, &order, &error), "tick after leaving");
    vehicle_packets = false;
    bool position = false;
    for (int i = 0; i < order.count; i++) {
        if (order.ids[i] == MC777_VEH_SB_PADDLE_BOAT || order.ids[i] == MC777_VEH_SB_MOVE_VEHICLE) {
            vehicle_packets = true;
        }
        if (order.ids[i] == MC777_SB_MOVE_PLAYER_POS || order.ids[i] == MC777_SB_MOVE_PLAYER_POS_ROT) position = true;
    }
    if (vehicle_packets || !position) print_order("tick after leaving", &order);
    check(!vehicle_packets && position, "on foot again: the position, no vehicle packets");
    mc_local_player_destroy(player);
    mc_world_destroy(world);
}

int main(void)
{
    FILE *file = fopen("tests/fixtures/world/vehicle.trace", "r");
    if (file == NULL) {
        fprintf(stderr, "FAIL medium vehicle: cannot open tests/fixtures/world/vehicle.trace\n");
        return 1;
    }
    char line[2048];
    while (fgets(line, sizeof(line), file) != NULL) {
        if (strncmp(line, "attach ", 7) == 0) {
            check_attach(line);
        } else if (strncmp(line, "case ", 5) == 0) {
            char name[128];
            if (sscanf(line, "case %127s", name) == 1) replay_case(file, name);
        }
    }
    fclose(file);
    check(cases >= 30, "the fixture holds the vehicle cases");
    check(attach_checks >= 150, "the fixture holds the attachment points of every entity type");
    test_nested_seat();
    test_authority_packets();
    test_local_player_boat();
    if (failures != 0) {
        fprintf(stderr, "FAIL medium vehicle: %d of %d checks failed\n", failures, checks);
        return 1;
    }
    printf("PASS medium vehicle (%d cases, %ld ticks, %ld attachment rows, %d checks)\n", cases, tick_checks,
        attach_checks, checks);
    return 0;
}

#endif
