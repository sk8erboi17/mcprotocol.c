/* MEDIUM for protocol 47 (1.8.8): the public API and the facts anyone can check
 * by hand. The bit for bit comparison with the vanilla client is
 * medium_188_trace_test.c; this file covers speeds, the jump, argument errors
 * and the version registry that serves 1.8.8 and 26.3 side by side. */

#include "api.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#if !MC_MEDIUM_AVAILABLE
int main(void)
{
    puts("SKIP medium 188 (MEDIUM unavailable on this target)");
    return 0;
}
#else

#define STONE (1 << 4)

static int failures = 0;
static int checks = 0;

static void check(bool condition, const char *what)
{
    checks++;
    if (!condition) {
        failures++;
        fprintf(stderr, "FAIL medium 188: %s\n", what);
    }
}

typedef struct {
    Mc188World *world;
    Mc188Player *player;
    int32_t packet_ids[64];
    size_t packet_count;
    unsigned char last[64];
    size_t last_size;
} Game;

static void capture(void *userdata, int32_t packet_id, const unsigned char *payload, size_t size)
{
    Game *g = userdata;
    if (g->packet_count < 64U) g->packet_ids[g->packet_count++] = packet_id;
    g->last_size = size < sizeof(g->last) ? size : sizeof(g->last);
    memcpy(g->last, payload, g->last_size);
}

/* A player at (0, y, 0) over a stone floor whose top is y = 1. */
static Game start(double y)
{
    Game g;
    memset(&g, 0, sizeof(g));
    McError error;
    g.world = mc188_world_create(&error);
    check(g.world != NULL, "world_create");
    for (int32_t x = -32; x <= 32; x++) {
        for (int32_t z = -32; z <= 32; z++) {
            check(mc188_world_set_block(g.world, x, 0, z, STONE, &error), "set_block");
        }
    }
    g.player = mc188_player_create(g.world, &error);
    check(g.player != NULL, "player_create");
    Mc188State s;
    memset(&s, 0, sizeof(s));
    s.y = y;
    s.on_ground = y <= 1.0;
    mc188_player_reset(g.player, &s);
    return g;
}

static void stop(Game *g)
{
    mc188_player_destroy(g->player);
    mc188_world_destroy(g->world);
}

static void tick(Game *g, const Mc188Input *in, int count)
{
    McError error;
    for (int i = 0; i < count; i++) {
        check(mc188_player_tick(g->player, in, capture, g, &error), "tick");
    }
}

static Mc188State state(const Game *g)
{
    Mc188State s;
    mc188_player_state(g->player, &s);
    return s;
}

static double speed(bool sprint)
{
    Game g = start(1.0);
    Mc188Input in;
    memset(&in, 0, sizeof(in));
    in.forward = true;
    in.sprint = sprint;
    tick(&g, &in, 30);
    const double from = state(&g).z;
    tick(&g, &in, 20);
    const double per_tick = (state(&g).z - from) / 20.0;
    stop(&g);
    return per_tick;
}

static void test_movement(void)
{
    check(fabs(speed(true) - 0.2806) < 0.001, "sprinting is 5.61 blocks per second");
    check(fabs(speed(false) - 0.2159) < 0.001, "walking is 4.32 blocks per second");

    Mc188Input in;
    memset(&in, 0, sizeof(in));
    in.jump = true;
    Game g = start(1.0);
    tick(&g, &in, 1);
    Mc188State s = state(&g);
    check(fabs(s.y - 1.42) < 1e-6 && fabs(s.motion_y - (0.42 - 0.08) * 0.98) < 1e-6,
        "a jump rises 0.42 in its first tick");
    stop(&g);

    in.jump = false;
    g = start(5.0);
    tick(&g, &in, 80);
    s = state(&g);
    check(s.on_ground && s.y == 1.0 && s.fall_distance == 0.0F, "a drop ends on the floor");
    stop(&g);
}

static void test_packets(void)
{
    Game g = start(1.0);
    mc188_player_set_entity_id(g.player, 300);
    Mc188Input in;
    memset(&in, 0, sizeof(in));
    tick(&g, &in, 2);
    check(g.packet_count == 2U && g.packet_ids[0] == 0x04 && g.packet_ids[1] == 0x03,
        "a standing player sends its position once, then onGround");
    in.sneak = true;
    g.packet_count = 0U;
    tick(&g, &in, 1);
    check(g.packet_count == 2U && g.packet_ids[0] == 0x0B, "sneaking sends C0B before the move");
    g.packet_count = 0U;
    mc188_player_teleport(g.player, 3.0, 2.0, 1.0, 90.0F, 0.0F, 0, capture, &g);
    check(g.packet_count == 1U && g.packet_ids[0] == 0x06 && g.last_size == 33U && g.last[32] == 0,
        "S08 is answered with C06, not on the ground");
    stop(&g);
}

static void test_chunks(void)
{
    Game g = start(1.0);
    McError error;
    Mc188Input in;
    memset(&in, 0, sizeof(in));
    for (int32_t x = -1; x <= 0; x++) {
        for (int32_t z = -1; z <= 0; z++) {
            check(mc188_world_set_chunk_loaded(g.world, x, z, true, &error), "set_chunk_loaded");
        }
    }
    check(mc188_world_get_block(g.world, 0, 0, 0) == 0, "a chunk that arrives is empty");
    check(!mc188_world_set_block(g.world, 100, 0, 0, STONE, &error)
        && error.code == MC_ERROR_INVALID_ARGUMENT, "no blocks in an unloaded chunk");
    stop(&g);

    /* The client loses a player whose chunk is unloaded. */
    g = start(5.0);
    check(mc188_world_set_chunk_loaded(g.world, 0, 0, true, &error), "load");
    const Mc188State origin = state(&g);
    mc188_player_reset(g.player, &origin);
    tick(&g, &in, 2);
    check(mc188_world_set_chunk_loaded(g.world, 0, 0, false, &error), "unload");
    const Mc188State before = state(&g);
    g.packet_count = 0U;
    tick(&g, &in, 5);
    check(state(&g).y == before.y && g.packet_count == 0U, "an unloaded player stands still");
    mc188_player_reset(g.player, &before);
    tick(&g, &in, 2);
    check(g.packet_count != 0U, "a reset brings it back");
    stop(&g);
}

static void test_arguments(void)
{
    McError error;
    Game g = start(1.0);
    Mc188Input in;
    memset(&in, 0, sizeof(in));
    check(!mc188_world_set_block(g.world, 0, 256, 0, STONE, &error)
        && error.code == MC_ERROR_INVALID_ARGUMENT, "set_block above the world");
    check(!mc188_world_set_block(g.world, 0, 1, 0, 1 << 16, &error), "set_block over 16 bits");
    check(mc188_world_get_block(g.world, 0, -1, 0) == 0, "get_block below the world");
    check(mc188_player_create(NULL, &error) == NULL, "player_create without a world");
    check(!mc188_player_tick(NULL, &in, NULL, NULL, &error)
        && !mc188_player_tick(g.player, NULL, NULL, NULL, &error), "tick without arguments");
    check(mc188_player_tick(g.player, &in, NULL, NULL, NULL), "tick without out and error");

    Mc188Modifier twice[2];
    memset(twice, 0, sizeof(twice));
    check(!mc188_player_set_speed_attribute(g.player, 0.1, twice, 2U), "a modifier UUID twice");
    twice[0].operation = 3U;
    check(!mc188_player_set_speed_attribute(g.player, 0.1, twice, 1U), "modifier operation 3");
    check(mc188_player_set_speed_attribute(g.player, 0.1, NULL, 0U), "no modifiers");

    mc188_world_destroy(g.world); /* before its player */
    check(!mc188_player_tick(g.player, &in, NULL, NULL, &error), "tick after the world is gone");
    mc188_player_destroy(g.player);
    mc188_player_destroy(NULL);
    mc188_world_destroy(NULL);
}

/* Both versions through the same calls. */
static void test_registry(void)
{
    check(mc_physics_by_name("nope") == NULL && mc_physics_by_name(NULL) == NULL
        && mc_physics_by_protocol(0) == NULL, "unknown versions");
    static const struct { const char *name; int protocol; } versions[] = {
        {"1.8.8", 47}, {"26.3", 777}
    };
    for (size_t i = 0; i < sizeof(versions) / sizeof(versions[0]); i++) {
        const McPhysics *physics = mc_physics_by_name(versions[i].name);
        check(physics != NULL && physics->protocol == versions[i].protocol
            && physics == mc_physics_by_protocol(versions[i].protocol), versions[i].name);
        if (physics == NULL) continue;
        McError error;
        McPhysicsWorld *world = physics->world_create(&error);
        McPhysicsPlayer *player = world == NULL ? NULL : physics->player_create(world, &error);
        check(player != NULL, "a backend creates its world and player");
        if (player == NULL) continue;
        const int32_t stone = versions[i].protocol == 47 ? STONE : 1;
        for (int32_t x = -4; x <= 4; x++) {
            for (int32_t z = -4; z <= 20; z++) {
                check(physics->world_set_block(world, x, 10, z, stone, &error), "set_block");
            }
        }
        check(physics->world_get_block(world, 0, 10, 0) == stone, "get_block");
        McPhysicsState s;
        memset(&s, 0, sizeof(s));
        s.x = s.z = 0.5;
        s.y = 13.0;
        physics->player_reset(player, &s);
        McPhysicsInput in;
        memset(&in, 0, sizeof(in));
        for (int t = 0; t < 30; t++) {
            check(physics->player_tick(player, &in, NULL, NULL, &error), "tick");
        }
        physics->player_state(player, &s);
        check(s.on_ground && s.y == 11.0, "the player lands on the floor");
        in.forward = in.sprint = true;
        for (int t = 0; t < 40; t++) (void)physics->player_tick(player, &in, NULL, NULL, &error);
        physics->player_state(player, &s);
        check(s.sprinting && s.z > 8.0 && s.z < 13.0, "the player sprints ahead");
        physics->player_destroy(player);
        physics->world_destroy(world);
    }
}

int main(void)
{
    test_movement();
    test_packets();
    test_chunks();
    test_arguments();
    test_registry();
    printf("%s medium 188 (%d checks)\n", failures == 0 ? "PASS" : "FAIL", checks);
    return failures == 0 ? 0 : 1;
}

#endif
