/* MEDIUM travel tests (Task 8, TRAVEL slot).
 *
 * Every physics case runs whole Player ticks through the public API
 * (world blocks, mc_local_player_reset, the attribute, effect, ability and
 * game mode setters, mc_local_player_tick_move and mc_local_player_state) and
 * compares the McPlayerState after each tick bit for bit with the state
 * the real 26.3 Player computed for the same setup and input. The expected
 * values were produced by running the Mojang classes (Player.commonTick and
 * Player.tick on a client-side Level with the vanilla tags bound) and are
 * stored as IEEE bit patterns; no Mojang code is part of this file.
 *
 * Cases: free fall, air control and sprint air speed, ground friction on
 * stone and ice, sprint jump with jump boost, ladder climbing (sneak hold,
 * climb on collision, capped slide), cobweb slowdown, elytra glide (lift and
 * dive), levitation, slow falling, both together, creative flight,
 * spectator, crouching pose, attribute bases (gravity, movement speed, jump
 * strength, friction and air drag modifiers) and a client-side effect that
 * keeps working at duration 0.
 *
 * MEDIUM is assembled from slots owned by several tasks. Until the slots
 * this file depends on (block storage, attribute and effect names,
 * collision, entity movement) are implemented, the physics cases are
 * reported as SKIP; the API checks that need only the TRAVEL slot always
 * run. MC_TRAVEL_REQUIRE_PHYSICS=1 turns that SKIP into a failure. */

#include "api.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP medium travel (MEDIUM unavailable on this target)");
    return 0;
}

#else

/* 26.3 block state ids (Block.getId) */
#define STATE_STONE 1
#define STATE_ICE 8597
#define STATE_COBWEB 2362
#define STATE_LADDER_NORTH 7308   /* minecraft:ladder[facing=north] */

typedef struct {
    uint32_t xxa, zza;           /* float bits */
    bool jumping, sprinting, shift_key_down;
    uint32_t yaw, pitch;         /* float bits */
} TickInput;

typedef struct {
    uint64_t x, y, z, motion_x, motion_y, motion_z; /* double bits */
    uint32_t yaw, pitch;                            /* float bits */
    uint64_t fall_distance;                         /* double bits */
    int32_t pose;
    uint32_t flags;
} ExpectedState;

typedef struct {
    TickInput input;
    ExpectedState state;         /* McPlayerState after the tick */
} TravelTick;

typedef struct {
    const char *name;
    void (*setup)(McWorld *world, McLocalPlayer *player);
    double x, y, z, motion_x, motion_y, motion_z;
    float yaw, pitch;
    uint32_t start_flags;
    const TravelTick *ticks;
    size_t tick_count;
} TravelScenario;

static int failures;
static int checks;

static void check(bool ok, const char *what)
{
    checks++;
    if (!ok) {
        failures++;
        fprintf(stderr, "FAIL medium travel: %s\n", what);
    }
}

static double double_from_bits(uint64_t bits)
{
    double value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static float float_from_bits(uint32_t bits)
{
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static uint64_t double_bits(double value)
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static uint32_t float_bits(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

/* ---- expected states, one row per tick (Mojang-computed) ---- */

static const TravelTick TICKS_AIR_IDLE[] = {
    { { 0x00000000U, 0x00000000U, false, false, false, 0x00000000U, 0x00000000U },
      { 0x3fe0000000000000ULL, 0x4059000000000000ULL, 0x3fe0000000000000ULL,
        0x0000000000000000ULL, 0xbfb41205c28f5c29ULL, 0x0000000000000000ULL,
        0x00000000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x0U } },
    { { 0x00000000U, 0x00000000U, false, false, false, 0x00000000U, 0x00000000U },
      { 0x3fe0000000000000ULL, 0x4058fafb7e8f5c29ULL, 0x3fe0000000000000ULL,
        0x0000000000000000ULL, 0xbfc3dea46f587d71ULL, 0x0000000000000000ULL,
        0x00000000U, 0x00000000U, 0x3fb41205c0000000ULL, 0, 0x0U } },
};

static const TravelTick TICKS_AIR_WALK[] = {
    { { 0x3e99999aU, 0x3f7ae148U, false, false, false, 0x41f00000U, 0x41200000U },
      { 0x3fe30e680468b58bULL, 0x40590ccccccccccdULL, 0x3fde0c1c3d1cd687ULL,
        0x3fb63feb0c22c0beULL, 0x3fbe1b08a3d70a3eULL, 0xbf9c6e64e5dde6f4ULL,
        0x41f00000U, 0x41200000U, 0x0000000000000000ULL, 0, 0x0U } },
    { { 0xbf7ae148U, 0x00000000U, false, true, false, 0x41fc0000U, 0xc1440000U },
      { 0x3fe527fa60b871ffULL, 0x405914538ef5c290ULL, 0x3fdb6f7647697fd0ULL,
        0x3fae930b63517690ULL, 0x3fa2ddbdcf4623d8ULL, 0xbfa303c27688aaffULL,
        0x41fc0000U, 0xc1440000U, 0x0000000000000000ULL, 0, 0x10U } },
};

static const TravelTick TICKS_GROUND_SPRINT[] = {
    { { 0x00000000U, 0x3f7ae148U, false, true, false, 0xc2340000U, 0x00000000U },
      { 0x3fe7a0052633eb39ULL, 0x4050000000000000ULL, 0x3fe46cc03463173fULL,
        0x3fc0a73661748c61ULL, 0xbfb41205c28f5c29ULL, 0x3fb353db2729a6c5ULL,
        0xc2340000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x15U } },
    { { 0x00000000U, 0x3f7ae148U, false, true, false, 0xc2340000U, 0x00000000U },
      { 0x3fee9d0b17f82cbeULL, 0x4050000000000000ULL, 0x3fe9aa623411c9bdULL,
        0x3fbe86744f3bcfc3ULL, 0xbfb41205c28f5c29ULL, 0x3fb6e440b67c6e96ULL,
        0xc2340000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x15U } },
};

static const TravelTick TICKS_ICE_WALK[] = {
    { { 0x3f7ae148U, 0x00000000U, false, false, false, 0x42b40000U, 0x00000000U },
      { 0x3fe999999999999aULL, 0x4050000000000000ULL, 0x3fdb02b77cc6296aULL,
        0x3fd11f6026666666ULL, 0xbfb41205c28f5c29ULL, 0xbfb1cc5336a63228ULL,
        0x42b40000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x0U } },
};

static const TravelTick TICKS_JUMP_BOOST[] = {
    { { 0x00000000U, 0x3f7ae148U, true, true, false, 0x41a00000U, 0x00000000U },
      { 0x3fd8e4110946bec0ULL, 0x405027ae14800000ULL, 0x3fe9c4c6a87b7252ULL,
        0xbfaf0d7861d154b2ULL, 0x3fe0ef34deab367bULL, 0x3fc555b20821ef1bULL,
        0x41a00000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x10U } },
    { { 0x00000000U, 0x3f7ae148U, true, true, false, 0x41a00000U, 0x00000000U },
      { 0x3fd4767d6ce2fb05ULL, 0x4050498c7e3d566dULL, 0x3fefda6d50fcbe4aULL,
        0xbfb01e380dda13eeULL, 0x3fdc2c7fd3bfb594ULL, 0x3fc625d98ec98bc3ULL,
        0x41a00000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x10U } },
};

static const TravelTick TICKS_LADDER[] = {
    { { 0x00000000U, 0x00000000U, false, false, true, 0x00000000U, 0x00000000U },
      { 0x3fe4ccccd0000000ULL, 0x4050000000000000ULL, 0x3fe0666660000000ULL,
        0x3fc178d5120c49c0ULL, 0x3fbe1b08a3d70a3eULL, 0x8000000000000000ULL,
        0x00000000U, 0x00000000U, 0x0000000000000000ULL, 5, 0x22U } },
    { { 0x00000000U, 0x3f7ae148U, true, false, false, 0x00000000U, 0x00000000U },
      { 0x3fe92b0214831270ULL, 0x40500786c228f5c3ULL, 0x3fe0666660000000ULL,
        0x3fbfcc8e169f6ab0ULL, 0x3fbe1b08a3d70a3eULL, 0x8000000000000000ULL,
        0x00000000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x2U } },
    { { 0x00000000U, 0x3f7ae148U, false, false, false, 0x00000000U, 0x00000000U },
      { 0x3fed2493d756ffc6ULL, 0x40500f0d8451eb86ULL, 0x3fe0666660000000ULL,
        0x3fbcefe7c14c5a7cULL, 0x3fbe1b08a3d70a3eULL, 0x8000000000000000ULL,
        0x00000000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x2U } },
    { { 0x00000000U, 0x00000000U, false, false, false, 0x00000000U, 0x00000000U },
      { 0x3ff0614867c0458bULL, 0x40501694467ae149ULL, 0x3fe0666660000000ULL,
        0x3fba5531aab6b850ULL, 0x3fa2ddbdcf4623d8ULL, 0x0000000000000000ULL,
        0x00000000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x0U } },
    { { 0x00000000U, 0x00000000U, false, false, false, 0x00000000U, 0x00000000U },
      { 0x3ff2069b826bb110ULL, 0x405018effe34ca0dULL, 0x3fe0666660000000ULL,
        0x3fb7f67c9a22ccf0ULL, 0xbfa5a6e5f683aa60ULL, 0x0000000000000000ULL,
        0x00000000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x0U } },
};

static const TravelTick TICKS_COBWEB[] = {
    { { 0x00000000U, 0x3f7ae148U, false, false, false, 0x00000000U, 0x00000000U },
      { 0x3fe999999999999aULL, 0x4058f33333333333ULL, 0x3fe3d08d4bedf3f9ULL,
        0x3fd178d506666666ULL, 0xbfd18fc50a3d70a4ULL, 0x3fbbc54c5f278555ULL,
        0x00000000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x0U } },
    { { 0x00000000U, 0x3f7ae148U, false, false, false, 0x00000000U, 0x00000000U },
      { 0x3febc8b43a666667ULL, 0x4058f2526958de55ULL, 0x3fe4d60e3515e055ULL,
        0x0000000000000000ULL, 0xbfb41205c28f5c29ULL, 0x0000000000000000ULL,
        0x00000000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x0U } },
    { { 0x00000000U, 0x3f7ae148U, false, false, false, 0x00000000U, 0x00000000U },
      { 0x3febc8b43a666667ULL, 0x4058f2122facc615ULL, 0x3fe4fd64bb449086ULL,
        0x0000000000000000ULL, 0xbfb41205c28f5c29ULL, 0x0000000000000000ULL,
        0x00000000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x0U } },
};

static const TravelTick TICKS_GLIDE[] = {
    { { 0x00000000U, 0x3f7ae148U, false, false, false, 0x42340000U, 0x41a00000U },
      { 0x3fef1bafde36b60eULL, 0x4062b6a6777c43beULL, 0x3fe7b3858a8ce2b5ULL,
        0x3fde375fbc6d6c1dULL, 0xbfd2b311077884dbULL, 0x3fcece162a338ad4ULL,
        0x42340000U, 0x41a00000U, 0x3fd2b31100000000ULL, 1, 0x80U } },
    { { 0x00000000U, 0x3f7ae148U, false, false, false, 0x42340000U, 0xc1f00000U },
      { 0x3ff58cf70524183cULL, 0x4062ae3914ccbb27ULL, 0x3ff003fd2610ebcdULL,
        0x3fd7fc7c5822f4d4ULL, 0xbfd0dac55f112e07ULL, 0x3fd0a8e98329e9cbULL,
        0x42340000U, 0xc1f00000U, 0x3fe1c6eb30000000ULL, 1, 0x80U } },
};

static const TravelTick TICKS_LEVITATION[] = {
    { { 0x00000000U, 0x00000000U, false, false, false, 0x00000000U, 0x00000000U },
      { 0x3fe0000000000000ULL, 0x4058eccccccccccdULL, 0x3fe0000000000000ULL,
        0x0000000000000000ULL, 0xbfca57a78f5c28f5ULL, 0x0000000000000000ULL,
        0x00000000U, 0x00000000U, 0x3fd3333340000000ULL, 0, 0x0U } },
};

static const TravelTick TICKS_SLOW_FALLING[] = {
    { { 0x00000000U, 0x00000000U, false, false, false, 0x00000000U, 0x00000000U },
      { 0x3fe199999999999aULL, 0x4058e00000000000ULL, 0x3fe0000000000000ULL,
        0x3fa74bc6b3333334ULL, 0xbfdffcb92e147ae1ULL, 0x0000000000000000ULL,
        0x00000000U, 0x00000000U, 0x3fe0000000000000ULL, 0, 0x0U } },
};

static const TravelTick TICKS_FLYING[] = {
    { { 0x00000000U, 0x3f7ae148U, false, true, false, 0x41200000U, 0x00000000U },
      { 0x3fe2aa9d1631e109ULL, 0x4059133333333333ULL, 0x3fe306d01bc7cfd0ULL,
        0x3fb3696d6348cca3ULL, 0x3fc70a3d70a3d70aULL, 0x3fb608a364417dbfULL,
        0x41200000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x810U } },
};

static const TravelTick TICKS_ATTRIBUTES[] = {
    { { 0x00000000U, 0x3f7ae148U, false, true, false, 0x00000000U, 0x00000000U },
      { 0x3fe0000000000000ULL, 0x4059000000000000ULL, 0x3fe0cc8eb95d3be5ULL,
        0x0000000000000000ULL, 0xbfa41205c28f5c29ULL, 0x3f9744b70c93767cULL,
        0x00000000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x10U } },
    { { 0x00000000U, 0x3f7ae148U, false, true, false, 0x00000000U, 0x00000000U },
      { 0x3fe0000000000000ULL, 0x4058fd7dbf47ae14ULL, 0x3fe253432b1f137eULL,
        0x0000000000000000ULL, 0xbfb3dea46f587d71ULL, 0x3fa638a9b63fc8c8ULL,
        0x00000000U, 0x00000000U, 0x3fa41205c0000000ULL, 0, 0x10U } },
};

static const TravelTick TICKS_SPECTATOR[] = {
    { { 0x00000000U, 0x3f7ae148U, false, false, false, 0x00000000U, 0x00000000U },
      { 0x3fe3333333333333ULL, 0x4050000000000000ULL, 0x3fe189613ec8beb6ULL,
        0x3fb74bc6b3333334ULL, 0x0000000000000000ULL, 0x3fa65f9c69c15c66ULL,
        0x00000000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x800U } },
};

static const TravelTick TICKS_SNEAK_POSE[] = {
    { { 0x00000000U, 0x3f7ae148U, false, false, true, 0x00000000U, 0x00000000U },
      { 0x3fe0000000000000ULL, 0x4050000000000000ULL, 0x3fe312c27d917d6cULL,
        0x0000000000000000ULL, 0xbfb41205c28f5c29ULL, 0x3faad9223fd8285bULL,
        0x00000000U, 0x00000000U, 0x0000000000000000ULL, 5, 0x20U } },
};

static const TravelTick TICKS_ATTRIBUTES_GROUND[] = {
    { { 0x3f000000U, 0x3f7ae148U, false, true, false, 0x43070000U, 0x00000000U },
      { 0x3fd95289d2b75aeeULL, 0x4050000000000000ULL, 0x3fddd5947a52b080ULL,
        0xbfb27bca3d9fe139ULL, 0xbfb3dd9800000000ULL, 0xbf97fa89e28f3e1dULL,
        0x43070000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x15U } },
    { { 0x3f000000U, 0x3f7ae148U, true, true, false, 0x43070000U, 0x00000000U },
      { 0x3fb3e453be815c9cULL, 0x4050200000000000ULL, 0x3fd11e74301606b8ULL,
        0xbfcc29e36442ed34ULL, 0x3fda12d780000000ULL, 0xbfc199184304f481ULL,
        0x43070000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x10U } },
    { { 0x3f000000U, 0x3f7ae148U, true, true, false, 0x43070000U, 0x00000000U },
      { 0xbfc56222d2e1ccd5ULL, 0x40503a12d7800000ULL, 0x3fbf39f4222bc478ULL,
        0xbfcb198f2956d581ULL, 0x3fd45332c38e2a00ULL, 0xbfc01c42a0fd67a9ULL,
        0x43070000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x10U } },
};

static const TravelTick TICKS_EFFECT_EXPIRY[] = {
    { { 0x00000000U, 0x00000000U, false, false, false, 0x00000000U, 0x00000000U },
      { 0x3fe0000000000000ULL, 0x4050000000000000ULL, 0x3fe0000000000000ULL,
        0x0000000000000000ULL, 0xbfb41205c28f5c29ULL, 0x0000000000000000ULL,
        0x00000000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x5U } },
    { { 0x00000000U, 0x00000000U, true, false, false, 0x00000000U, 0x00000000U },
      { 0x3fe0000000000000ULL, 0x40502e147b000000ULL, 0x3fe0000000000000ULL,
        0x0000000000000000ULL, 0x3fe41205d19ce07bULL, 0x0000000000000000ULL,
        0x00000000U, 0x00000000U, 0x0000000000000000ULL, 0, 0x0U } },
};

static const TravelTick TICKS_LEVITATION_SLOW_FALLING[] = {
    { { 0x00000000U, 0x00000000U, false, false, false, 0x00000000U, 0x00000000U },
      { 0x3fe0000000000000ULL, 0x4058eccccccccccdULL, 0x3fe0000000000000ULL,
        0x0000000000000000ULL, 0xbfca57a78f5c28f5ULL, 0x0000000000000000ULL,
        0x00000000U, 0x00000000U, 0x3fd3333340000000ULL, 0, 0x0U } },
    { { 0x00000000U, 0x00000000U, false, false, false, 0x00000000U, 0x00000000U },
      { 0x3fe0000000000000ULL, 0x4058dfa0f9051eb9ULL, 0x3fe0000000000000ULL,
        0x0000000000000000ULL, 0xbfc0e3a562a86bc6ULL, 0x0000000000000000ULL,
        0x00000000U, 0x00000000U, 0x3fca57a780000000ULL, 0, 0x0U } },
};


/* ---- scenario setups ---- */

static void fill(McWorld *world, int32_t x0, int32_t y0, int32_t z0,
    int32_t x1, int32_t y1, int32_t z1, int32_t state)
{
    for (int32_t x = x0; x <= x1; x++) {
        for (int32_t y = y0; y <= y1; y++) {
            for (int32_t z = z0; z <= z1; z++) {
                McError error;
                if (!mc_world_set_block(world, x, y, z, state, &error)) {
                    check(false, "mc_world_set_block in a scenario setup");
                    return;
                }
            }
        }
    }
}

static void stone_floor(McWorld *world)
{
    fill(world, -3, 63, -3, 3, 63, 3, STATE_STONE);
}

static void attribute(McLocalPlayer *player, const char *id, double base)
{
    check(mc_local_player_set_attribute_base(player, id, base), id);
}

static void effect(McLocalPlayer *player, const char *id, int32_t amplifier,
    int32_t duration)
{
    check(mc_local_player_add_effect(player, id, amplifier, duration), id);
}

static void setup_none(McWorld *world, McLocalPlayer *player)
{
    (void)world;
    (void)player;
}

static void setup_stone(McWorld *world, McLocalPlayer *player)
{
    (void)player;
    stone_floor(world);
}

static void setup_ice(McWorld *world, McLocalPlayer *player)
{
    (void)player;
    fill(world, -3, 63, -3, 3, 63, 3, STATE_ICE);
}

static void setup_jump_boost(McWorld *world, McLocalPlayer *player)
{
    stone_floor(world);
    effect(player, "minecraft:jump_boost", 1, 200);
}

static void setup_ladder(McWorld *world, McLocalPlayer *player)
{
    (void)player;
    fill(world, 0, 63, 0, 0, 66, 0, STATE_LADDER_NORTH);
}

static void setup_cobweb(McWorld *world, McLocalPlayer *player)
{
    (void)player;
    fill(world, 0, 100, 0, 0, 101, 0, STATE_COBWEB);
}

static void setup_levitation(McWorld *world, McLocalPlayer *player)
{
    (void)world;
    effect(player, "minecraft:levitation", 2, 100);
}

static void setup_slow_falling(McWorld *world, McLocalPlayer *player)
{
    (void)world;
    effect(player, "minecraft:slow_falling", 0, 100);
}

static void setup_levitation_slow_falling(McWorld *world, McLocalPlayer *player)
{
    (void)world;
    effect(player, "minecraft:levitation", 2, 100);
    effect(player, "minecraft:slow_falling", 0, 100);
}

static void setup_flying(McWorld *world, McLocalPlayer *player)
{
    (void)world;
    mc_local_player_set_abilities(player, MC_ABILITY_MAY_FLY | MC_ABILITY_FLYING,
        0.05F, 0.1F);
}

static void setup_attributes(McWorld *world, McLocalPlayer *player)
{
    (void)world;
    attribute(player, "minecraft:gravity", 0.04);
    attribute(player, "minecraft:movement_speed", 0.2);
}

static void setup_spectator(McWorld *world, McLocalPlayer *player)
{
    stone_floor(world);
    mc_local_player_set_game_mode(player, MC_GAME_MODE_SPECTATOR);
}

static void setup_attributes_ground(McWorld *world, McLocalPlayer *player)
{
    stone_floor(world);
    attribute(player, "minecraft:movement_speed", 0.2);
    attribute(player, "minecraft:jump_strength", 0.5);
    attribute(player, "minecraft:friction_modifier", 0.5);
    attribute(player, "minecraft:air_drag_modifier", 1.5);
}

static void setup_effect_expiry(McWorld *world, McLocalPlayer *player)
{
    stone_floor(world);
    effect(player, "minecraft:jump_boost", 2, 1);
}

#define TICKS(table) table, sizeof(table) / sizeof((table)[0])
#define ON_GROUND MC_PLAYER_FLAG_ON_GROUND
#define FALL_FLYING MC_PLAYER_FLAG_FALL_FLYING

static const TravelScenario SCENARIOS[] = {
    { "air_idle", setup_none, 0.5, 100.0, 0.5, 0.0, 0.0, 0.0, 0.0F, 0.0F, 0U,
        TICKS(TICKS_AIR_IDLE) },
    { "air_walk", setup_none, 0.5, 100.0, 0.5, 0.1, 0.2, -0.05, 30.0F, 10.0F, 0U,
        TICKS(TICKS_AIR_WALK) },
    { "ground_sprint", setup_stone, 0.5, 64.0, 0.5, 0.15, -0.0784000015258789,
        0.05, -45.0F, 0.0F, ON_GROUND, TICKS(TICKS_GROUND_SPRINT) },
    { "ice_walk", setup_ice, 0.5, 64.0, 0.5, 0.3, 0.0, -0.1, 90.0F, 0.0F,
        ON_GROUND, TICKS(TICKS_ICE_WALK) },
    { "jump_boost", setup_jump_boost, 0.5, 64.0, 0.5, 0.0, -0.0784000015258789,
        0.0, 20.0F, 0.0F, ON_GROUND, TICKS(TICKS_JUMP_BOOST) },
    { "ladder", setup_ladder, 0.5, 64.0, 0.5, 0.3, -0.4, 0.05, 0.0F, 0.0F, 0U,
        TICKS(TICKS_LADDER) },
    { "cobweb", setup_cobweb, 0.5, 100.0, 0.5, 0.3, -0.2, 0.1, 0.0F, 0.0F, 0U,
        TICKS(TICKS_COBWEB) },
    { "glide", setup_none, 0.5, 150.0, 0.5, 0.6, -0.3, 0.2, 45.0F, 20.0F,
        FALL_FLYING, TICKS(TICKS_GLIDE) },
    { "levitation", setup_levitation, 0.5, 100.0, 0.5, 0.0, -0.3, 0.0, 0.0F,
        0.0F, 0U, TICKS(TICKS_LEVITATION) },
    { "slow_falling", setup_slow_falling, 0.5, 100.0, 0.5, 0.05, -0.5, 0.0,
        0.0F, 0.0F, 0U, TICKS(TICKS_SLOW_FALLING) },
    { "flying", setup_flying, 0.5, 100.0, 0.5, 0.1, 0.3, 0.0, 10.0F, 0.0F, 0U,
        TICKS(TICKS_FLYING) },
    { "attributes", setup_attributes, 0.5, 100.0, 0.5, 0.0, 0.0, 0.0, 0.0F, 0.0F,
        0U, TICKS(TICKS_ATTRIBUTES) },
    { "spectator", setup_spectator, 0.5, 64.0, 0.5, 0.1, 0.0, 0.0, 0.0F, 0.0F,
        ON_GROUND, TICKS(TICKS_SPECTATOR) },
    { "sneak_pose", setup_stone, 0.5, 64.0, 0.5, 0.0, 0.0, 0.0, 0.0F, 0.0F,
        ON_GROUND, TICKS(TICKS_SNEAK_POSE) },
    { "attributes_ground", setup_attributes_ground, 0.5, 64.0, 0.5, 0.0,
        -0.0784000015258789, 0.0, 135.0F, 0.0F, ON_GROUND,
        TICKS(TICKS_ATTRIBUTES_GROUND) },
    { "effect_expiry", setup_effect_expiry, 0.5, 64.0, 0.5, 0.0,
        -0.0784000015258789, 0.0, 0.0F, 0.0F, ON_GROUND,
        TICKS(TICKS_EFFECT_EXPIRY) },
    { "levitation_slow_falling", setup_levitation_slow_falling, 0.5, 100.0, 0.5,
        0.0, -0.3, 0.0, 0.0F, 0.0F, 0U, TICKS(TICKS_LEVITATION_SLOW_FALLING) },
};

#define SCENARIO_COUNT (sizeof(SCENARIOS) / sizeof(SCENARIOS[0]))

/* ---- runner ---- */

static bool create(McWorld **world, McLocalPlayer **player)
{
    McError error;
    *world = mc_world_create(-64, 384, &error);
    *player = *world != NULL ? mc_local_player_create(*world, &error) : NULL;
    if (*player == NULL) {
        mc_world_destroy(*world);
        *world = NULL;
        return false;
    }
    return true;
}

static void destroy(McWorld *world, McLocalPlayer *player)
{
    mc_local_player_destroy(player);
    mc_world_destroy(world);
}

static McPlayerState start_state(double x, double y, double z, double mx,
    double my, double mz, float yaw, float pitch, uint32_t flags)
{
    McPlayerState state;
    memset(&state, 0, sizeof(state));
    state.x = x;
    state.y = y;
    state.z = z;
    state.motion_x = mx;
    state.motion_y = my;
    state.motion_z = mz;
    state.yaw = yaw;
    state.pitch = pitch;
    state.pose = MC_POSE_STANDING;
    state.flags = flags;
    return state;
}

static McPlayerMoveInput move_input(const TickInput *input)
{
    McPlayerMoveInput move;
    move.xxa = float_from_bits(input->xxa);
    move.zza = float_from_bits(input->zza);
    move.jumping = input->jumping;
    move.sprinting = input->sprinting;
    move.shift_key_down = input->shift_key_down;
    move.yaw = float_from_bits(input->yaw);
    move.pitch = float_from_bits(input->pitch);
    return move;
}

static bool compare_double(const char *scenario, size_t tick, const char *field,
    uint64_t expected, double actual)
{
    if (double_bits(actual) == expected) return true;
    fprintf(stderr, "FAIL medium travel: %s tick %zu %s: expected %.17g "
        "(%016llx), got %.17g (%016llx)\n", scenario, tick, field,
        double_from_bits(expected), (unsigned long long)expected, actual,
        (unsigned long long)double_bits(actual));
    return false;
}

static bool compare_float(const char *scenario, size_t tick, const char *field,
    uint32_t expected, float actual)
{
    if (float_bits(actual) == expected) return true;
    fprintf(stderr, "FAIL medium travel: %s tick %zu %s: expected %.9g "
        "(%08x), got %.9g (%08x)\n", scenario, tick, field,
        (double)float_from_bits(expected), (unsigned)expected, (double)actual,
        (unsigned)float_bits(actual));
    return false;
}

/* compares every field, so one run reports all differences of a tick */
static bool compare_state(const char *scenario, size_t tick,
    const ExpectedState *expected, const McPlayerState *actual)
{
    bool ok = true;
    ok &= compare_double(scenario, tick, "x", expected->x, actual->x);
    ok &= compare_double(scenario, tick, "y", expected->y, actual->y);
    ok &= compare_double(scenario, tick, "z", expected->z, actual->z);
    ok &= compare_double(scenario, tick, "motion_x", expected->motion_x,
        actual->motion_x);
    ok &= compare_double(scenario, tick, "motion_y", expected->motion_y,
        actual->motion_y);
    ok &= compare_double(scenario, tick, "motion_z", expected->motion_z,
        actual->motion_z);
    ok &= compare_float(scenario, tick, "yaw", expected->yaw, actual->yaw);
    ok &= compare_float(scenario, tick, "pitch", expected->pitch, actual->pitch);
    ok &= compare_double(scenario, tick, "fall_distance",
        expected->fall_distance, actual->fall_distance);
    if (expected->pose != actual->pose) {
        fprintf(stderr, "FAIL medium travel: %s tick %zu pose: expected %d, "
            "got %d\n", scenario, tick, (int)expected->pose, (int)actual->pose);
        ok = false;
    }
    if (expected->flags != actual->flags) {
        fprintf(stderr, "FAIL medium travel: %s tick %zu flags: expected %x, "
            "got %x\n", scenario, tick, (unsigned)expected->flags,
            (unsigned)actual->flags);
        ok = false;
    }
    return ok;
}

static void run_scenario(const TravelScenario *scenario)
{
    McWorld *world;
    McLocalPlayer *player;
    char what[160];
    if (!create(&world, &player)) {
        snprintf(what, sizeof(what), "%s: create", scenario->name);
        check(false, what);
        return;
    }
    scenario->setup(world, player);
    const McPlayerState start = start_state(scenario->x, scenario->y,
        scenario->z, scenario->motion_x, scenario->motion_y,
        scenario->motion_z, scenario->yaw, scenario->pitch,
        scenario->start_flags);
    mc_local_player_reset(player, &start);
    McPlayerState state;
    mc_local_player_state(player, &state);
    snprintf(what, sizeof(what), "%s: state after reset", scenario->name);
    check(double_bits(state.x) == double_bits(start.x)
        && double_bits(state.y) == double_bits(start.y)
        && double_bits(state.z) == double_bits(start.z)
        && double_bits(state.motion_x) == double_bits(start.motion_x)
        && double_bits(state.motion_y) == double_bits(start.motion_y)
        && double_bits(state.motion_z) == double_bits(start.motion_z)
        && (state.flags & ~(uint32_t)MC_PLAYER_FLAG_FLYING) == start.flags,
        what);
    for (size_t i = 0; i < scenario->tick_count; i++) {
        const TravelTick *tick = &scenario->ticks[i];
        const McPlayerMoveInput input = move_input(&tick->input);
        McError error;
        snprintf(what, sizeof(what), "%s tick %zu: mc_local_player_tick_move",
            scenario->name, i + 1U);
        check(mc_local_player_tick_move(player, &input, &error), what);
        mc_local_player_state(player, &state);
        snprintf(what, sizeof(what), "%s tick %zu: state", scenario->name, i + 1U);
        check(compare_state(scenario->name, i + 1U, &tick->state, &state), what);
    }
    destroy(world, player);
}

/* Why the physics cases cannot run yet, or NULL when the slots they need
 * are in place. Only plain stubs are detected; once a dependency works,
 * every difference is a failure. */
static const char *physics_unavailable(void)
{
    McWorld *world;
    McLocalPlayer *player;
    if (!create(&world, &player)) return "mc_local_player_create failed";
    const char *reason = NULL;
    McError error;
    if (!mc_world_set_block(world, 0, 63, 0, STATE_STONE, &error)
        || mc_world_get_block(world, 0, 63, 0) != STATE_STONE) {
        reason = "world blocks are not stored (WORLD slot)";
    } else if (!mc_local_player_set_attribute_base(player, "minecraft:gravity",
                   0.08)
        || !mc_local_player_add_effect(player, "minecraft:speed", 0, 1)) {
        reason = "attribute and effect names are not resolved (GENERATED-777 slot)";
    } else {
        const McPlayerState start = start_state(0.5, 100.0, 0.5, 0.0, 0.0, 0.0,
            0.0F, 0.0F, 0U);
        mc_local_player_reset(player, &start);
        McPlayerState state;
        mc_local_player_state(player, &state);
        if (state.y != 100.0) {
            reason = "reset does not place the player (MOVE slot)";
        } else {
            const McPlayerMoveInput idle = { 0.0F, 0.0F, false, false, false,
                0.0F, 0.0F };
            (void)mc_local_player_tick_move(player, &idle, &error);
            mc_local_player_state(player, &state);
            if (state.motion_y == 0.0) {
                reason = "a falling player does not accelerate (MATH/MOVE slots)";
            }
        }
    }
    destroy(world, player);
    return reason;
}

/* ---- checks that need only the TRAVEL slot and the public wrappers ---- */

static void test_api(void)
{
    McWorld *world;
    McLocalPlayer *player;
    if (!create(&world, &player)) {
        check(false, "mc_local_player_create");
        return;
    }
    McPlayerState state;

    /* ClientPacketListener.handlePlayerAbilities */
    mc_local_player_set_abilities(player, MC_ABILITY_MAY_FLY | MC_ABILITY_FLYING,
        0.05F, 0.1F);
    mc_local_player_state(player, &state);
    check((state.flags & MC_PLAYER_FLAG_FLYING) != 0U, "abilities: flying flag");
    mc_local_player_set_abilities(player, MC_ABILITY_MAY_FLY, 0.05F, 0.1F);
    mc_local_player_state(player, &state);
    check((state.flags & MC_PLAYER_FLAG_FLYING) == 0U, "abilities: flying cleared");

    /* GameType.updatePlayerAbilities */
    mc_local_player_set_game_mode(player, MC_GAME_MODE_SPECTATOR);
    mc_local_player_state(player, &state);
    check((state.flags & MC_PLAYER_FLAG_FLYING) != 0U, "spectator flies");
    mc_local_player_set_game_mode(player, MC_GAME_MODE_CREATIVE);
    mc_local_player_state(player, &state);
    check((state.flags & MC_PLAYER_FLAG_FLYING) != 0U,
        "creative keeps the flying state");
    mc_local_player_set_game_mode(player, MC_GAME_MODE_SURVIVAL);
    mc_local_player_state(player, &state);
    check((state.flags & MC_PLAYER_FLAG_FLYING) == 0U, "survival stops flying");
    mc_local_player_set_abilities(player, MC_ABILITY_FLYING, 0.05F, 0.1F);
    mc_local_player_set_game_mode(player, 99);
    mc_local_player_state(player, &state);
    check((state.flags & MC_PLAYER_FLAG_FLYING) == 0U,
        "an unknown game mode is survival");

    /* reset keeps the abilities */
    mc_local_player_set_abilities(player, MC_ABILITY_MAY_FLY | MC_ABILITY_FLYING,
        0.05F, 0.1F);
    const McPlayerState start = start_state(0.5, 70.0, 0.5, 0.0, 0.0, 0.0, 0.0F,
        0.0F, MC_PLAYER_FLAG_ON_GROUND);
    mc_local_player_reset(player, &start);
    mc_local_player_state(player, &state);
    check((state.flags & MC_PLAYER_FLAG_FLYING) != 0U, "reset keeps abilities");

    check(!mc_local_player_set_attribute_base(player, "minecraft:not_modelled",
        1.0), "an unknown attribute is rejected");
    check(!mc_local_player_add_effect(player, "minecraft:not_modelled", 0, 20),
        "an unknown effect is rejected");
    check(!mc_local_player_set_attribute_base(NULL, "minecraft:gravity", 0.08),
        "a NULL player is rejected");
    check(!mc_local_player_add_effect(player, NULL, 0, 20),
        "a NULL effect id is rejected");

    McError error;
    check(!mc_local_player_tick_move(player, NULL, &error)
        && error.code == MC_ERROR_INVALID_ARGUMENT, "a NULL input is rejected");
    /* ticks must run cleanly whatever the other slots provide */
    mc_local_player_set_abilities(player, 0U, 0.05F, 0.1F);
    const McPlayerMoveInput walk = { 0.0F, 0.98F, true, true, false, 12.5F, 3.0F };
    for (int i = 0; i < 3; i++) {
        (void)mc_local_player_tick_move(player, &walk, &error);
    }
    mc_local_player_state(NULL, &state);
    check(state.x == 0.0 && state.flags == 0U, "the state of a NULL player is zero");
    destroy(world, player);
}

int main(void)
{
    test_api();
    const char *reason = physics_unavailable();
    size_t scenarios_run = 0;
    if (reason == NULL) {
        for (size_t i = 0; i < SCENARIO_COUNT; i++) {
            run_scenario(&SCENARIOS[i]);
            scenarios_run++;
        }
    } else {
        const char *require = getenv("MC_TRAVEL_REQUIRE_PHYSICS");
        if (require != NULL && strcmp(require, "1") == 0) {
            fprintf(stderr, "FAIL medium travel: physics required but %s\n",
                reason);
            failures++;
        } else {
            printf("SKIP medium travel physics (%zu scenarios): %s\n",
                (size_t)SCENARIO_COUNT, reason);
        }
    }
    if (failures != 0) {
        fprintf(stderr, "FAIL medium travel: %d of %d checks failed\n", failures,
            checks);
        return 1;
    }
    printf("PASS medium travel (%d checks, %zu physics scenarios)\n", checks,
        scenarios_run);
    return 0;
}

#endif /* MC_MEDIUM_AVAILABLE */
