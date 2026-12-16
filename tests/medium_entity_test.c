/* MEDIUM entity layer tests, sub-project 4 phase 3 (entities, interaction, attacks).
 *
 * Replays tests/fixtures/world/entity.trace, produced by tools/entity_oracle
 * from Mojang's 26.3 code (ProjectileUtil.getEntityHitResult, the stepped
 * interpolation of LivingEntity, Player.getAttackStrengthScale, Entity.push,
 * EntitySelector.pushableBy, Player.interactOn), and checks behaviour that
 * needs no oracle (the packets sent for attack and interact, team and
 * player_info handling).
 *
 * The test includes api.c to reach the static internals (single translation
 * unit, see the Makefile). */
#include "api.c"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP medium entity (MEDIUM unavailable on this target)");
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
        fprintf(stderr, "FAIL medium entity: %s\n", what);
        failures++;
    }
}

typedef struct {
    int32_t id;
    unsigned char data[64];
    size_t size;
} SentPacket;

static SentPacket sent[64];
static size_t sent_count = 0U;

static void capture(void *userdata, int32_t packet_id,
    const unsigned char *payload, size_t size)
{
    (void)userdata;
    if (sent_count < sizeof(sent) / sizeof(sent[0])) {
        SentPacket *packet = &sent[sent_count];
        packet->id = packet_id;
        packet->size = size < sizeof(packet->data) ? size : sizeof(packet->data);
        if (packet->size != 0U) memcpy(packet->data, payload, packet->size);
    }
    sent_count++;
}

static size_t count_sent(int32_t packet_id)
{
    size_t n = 0U;
    for (size_t i = 0U; i < sent_count && i < sizeof(sent) / sizeof(sent[0]); i++) {
        if (sent[i].id == packet_id) n++;
    }
    return n;
}

static const SentPacket *nth_sent(int32_t packet_id, size_t nth)
{
    for (size_t i = 0U; i < sent_count && i < sizeof(sent) / sizeof(sent[0]); i++) {
        if (sent[i].id == packet_id && nth-- == 0U) return &sent[i];
    }
    return NULL;
}

typedef struct {
    McWorld *world;
    McLocalPlayer *player;
    McInventory *inventory;
} Fixture;

/* a stone floor at y = 64 under a player standing on it at (0.5, 65, 0.5), looking along +z */
static bool fixture_open(Fixture *f, bool creative)
{
    McError error;
    mc_error_clear(&error);
    memset(f, 0, sizeof(*f));
    f->world = mc_world_create(-64, 384, &error);
    if (f->world == NULL) return false;
    f->player = mc_local_player_create(f->world, &error);
    if (f->player == NULL) return false;
    f->inventory = mc_inventory_create(f->player, &error);
    if (f->inventory == NULL) return false;
    for (int x = -6; x <= 6; x++) {
        for (int z = -6; z <= 6; z++) {
            if (!mc_world_set_block(f->world, x, 64, z, 1, &error)) return false;
        }
    }
    McPlayerState state;
    memset(&state, 0, sizeof(state));
    state.x = 0.5;
    state.y = 65.0;
    state.z = 0.5;
    state.yaw = 0.0F;
    state.pitch = 0.0F;
    state.flags = MC_PLAYER_FLAG_ON_GROUND;
    mc_local_player_reset(f->player, &state);
    f->player->player.game_mode = creative ? MC_GAME_MODE_CREATIVE : MC_GAME_MODE_SURVIVAL;
    f->player->player.abilities.instabuild = creative;
    f->player->local.has_client_loaded = true;
    f->inventory->enabled_features = MC777_FEATURE_VANILLA;
    sent_count = 0U;
    return true;
}

static void fixture_close(Fixture *f)
{
    mc_inventory_destroy(f->inventory);
    mc_local_player_destroy(f->player);
    mc_world_destroy(f->world);
}

static McError last_error;

static bool tick(Fixture *f, bool attack, bool use)
{
    McPlayerInput input;
    McError *error = &last_error;
    memset(&input, 0, sizeof(input));
    mc_error_clear(error);
    input.yaw = 0.0F;
    input.pitch = 0.0F;
    input.attack = attack;
    input.use = use;
    return mc_local_player_tick(f->player, &input, capture, NULL, error);
}

/* ---- helpers to put entities into the world (clientbound add_entity) ---- */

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
    mc_packet_u8(&packet, 0U);  /* movement (LpVec3 zero) */
    mc_packet_u8(&packet, 0U);
    mc_packet_u8(&packet, 0U);
    mc_packet_u8(&packet, 0U);
    mc_packet_varint(&packet, 0);
    return mc_world_apply_packet(world, TEST_CB_ADD_ENTITY, body, packet.length, &error);
}

static McWorld *bare_world(void)
{
    McError error;
    mc_error_clear(&error);
    return mc_world_create(-64, 384, &error);
}

/* BuiltInRegistries.ENTITY_TYPE ids (schema/derived/777-entity.json) */
static int32_t type_id(const char *name)
{
    if (strcmp(name, "minecraft:pig") == 0) return 101;
    if (strcmp(name, "minecraft:sheep") == 0) return 114;
    if (strcmp(name, "minecraft:villager") == 0) return 143;
    return -1;
}

/* ---- the oracle trace ---- */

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

typedef struct {
    McWorld *world;
    size_t index;
    int32_t type;
    int steps_left;
} LerpState;

static int replayed = 0;

static void replay_hit(char *line)
{
    int type, baby;
    char s[6][20], res[2][20], loc[3][20];
    int hovered;
    if (sscanf(line, "hit %d %d %19s %19s %19s %19s %19s %19s %d %19s %19s %19s", &type, &baby,
            s[0], s[1], s[2], s[3], s[4], s[5], &hovered, loc[0], loc[1], loc[2]) != 12) {
        check(false, "hit line parses");
        return;
    }
    (void)res;
    McWorld *world = bare_world();
    check(world != NULL && add_entity(world, 7, type, 0.0, 64.0, 0.0), "hit: entity added");
    if (world == NULL || world->entity_count == 0U) {
        if (world != NULL) mc_world_destroy(world);
        return;
    }
    if (baby != 0) {
        world->entities[0].is_baby = true;
        mc777_ent_refresh_dimensions(world, 0U);
    }
    const Mc777Vec3 from = mc777_vec3(bits_double(s[0]), bits_double(s[1]), bits_double(s[2]));
    const Mc777Vec3 to = mc777_vec3(bits_double(s[3]), bits_double(s[4]), bits_double(s[5]));
    const Mc777Aabb box = mc777_aabb_inflate_all(
        mc777_aabb(mc777_java_min(from.x, to.x), mc777_java_min(from.y, to.y), mc777_java_min(from.z, to.z),
            mc777_java_max(from.x, to.x), mc777_java_max(from.y, to.y), mc777_java_max(from.z, to.z)), 1.0);
    Mc777Vec3 at = from;
    bool oom = false;
    const size_t hit = mc777_ent_entity_hit(world, from, to, box,
        mc777_vec3_distance_to_sqr(from, to), &at, &oom);
    check(!oom, "hit: no oom");
    check((hit != SIZE_MAX) == (hovered != 0), "hit: hovered matches the oracle");
    if (hit != SIZE_MAX && hovered != 0) {
        check(same_double(at.x, bits_double(loc[0])) && same_double(at.y, bits_double(loc[1]))
            && same_double(at.z, bits_double(loc[2])), "hit: location bits match the oracle");
    }
    replayed++;
    mc_world_destroy(world);
}

static void replay_strength(char *line)
{
    char speed[20], partial[20], scale[20], delay[20];
    int ticker;
    if (sscanf(line, "strength %19s %d %19s %19s %19s", speed, &ticker, partial, scale, delay) != 5) {
        check(false, "strength line parses");
        return;
    }
    Fixture f;
    check(fixture_open(&f, false), "fixture");
    mc777_attribute_set_base(f.player, MC777_ATTR_ATTACK_SPEED, bits_double(speed));
    f.player->local.ent.attack_strength_ticker = ticker;
    check(same_float(mc777_ent_attack_delay(f.player), bits_float(delay)), "strength: delay bits");
    check(same_float(mc777_ent_attack_strength(f.player, bits_float(partial)), bits_float(scale)),
        "strength: scale bits");
    replayed++;
    fixture_close(&f);
}

static void replay_push(char *line)
{
    int type;
    char ox[20], oz[20], px[20], pz[20], ex[20], ez[20];
    if (sscanf(line, "push %d %19s %19s %19s %19s %19s %19s", &type, ox, oz, px, pz, ex, ez) != 7) {
        check(false, "push line parses");
        return;
    }
    Fixture f;
    check(fixture_open(&f, false), "fixture");
    f.player->entity.position = mc777_vec3(0.0, 64.0, 0.0);
    f.player->entity.delta_movement = mc777_vec3(0.0, 0.0, 0.0);
    check(add_entity(f.world, 7, type, bits_double(ox), 64.0, bits_double(oz)), "push: entity");
    mc777_ent_push_pair(f.world, 0U, f.player);
    check(same_double(f.player->entity.delta_movement.x, bits_double(px))
        && same_double(f.player->entity.delta_movement.z, bits_double(pz)), "push: player delta bits");
    check(same_double(f.world->entities[0].delta_movement.x, bits_double(ex))
        && same_double(f.world->entities[0].delta_movement.z, bits_double(ez)), "push: entity delta bits");
    replayed++;
    fixture_close(&f);
}

static bool apply_test_team(McWorld *world, const char *name, int rule, const char *first, const char *second)
{
    unsigned char storage[192];
    const unsigned char empty[] = {MC_NBT_STRING, 0, 0};
    McPacket packet;
    McError error = {0};
    mc_packet_init(&packet, storage, sizeof(storage));
    mc_packet_string(&packet, name); mc_packet_u8(&packet, 0);
    for (int i = 0; i < 3; i++) mc_packet_bytes(&packet, empty, sizeof(empty));
    mc_packet_varint(&packet, 0); mc_packet_varint(&packet, rule);
    mc_packet_bool(&packet, false); mc_packet_u8(&packet, 0);
    mc_packet_varint(&packet, second ? 2 : 1);
    mc_packet_string(&packet, first);
    if (second) mc_packet_string(&packet, second);
    return !packet.failed && mc_world_apply_packet(world, 111, storage, packet.length, &error);
}

static void replay_team(char *line)
{
    char own[8], theirs[8];
    int same, expected;
    if (sscanf(line, "team %7s %7s %d %d", own, theirs, &same, &expected) != 4) {
        check(false, "team line parses");
        return;
    }
    Fixture f;
    check(fixture_open(&f, false), "fixture");
    check(mc_local_player_set_name(f.player, "PhysBot1"), "team: name");
    check(add_entity(f.world, 7, type_id("minecraft:pig"), 0.5, 65.0, 0.5), "team: pig");
    char entity_name[40];
    mc777_ent_uuid_string(f.world->entities[0].uuid, entity_name);
    bool has_own = own[0] != '-', has_theirs = theirs[0] != '-';
    if (has_own) check(apply_test_team(f.world, "oracleA", atoi(own), entity_name,
        has_theirs && same ? "PhysBot1" : NULL), "team: apply entity team");
    if (has_theirs && !(has_own && same))
        check(apply_test_team(f.world, "oracleB", atoi(theirs), "PhysBot1", NULL), "team: apply player team");
    check(mc777_ent_pushable_by(f.world, 0U, f.player) == (expected != 0),
        "team: pushableBy matches the oracle");
    replayed++;
    fixture_close(&f);
}

static void replay_interact(char *line)
{
    int type, baby, sneak, item, code;
    if (sscanf(line, "interact %d %d %d %d %d", &type, &baby, &sneak, &item, &code) != 5) {
        check(false, "interact line parses");
        return;
    }
    const uint8_t mine = mc777_ent_interact_code(type, baby, sneak, item);
    if (mine == 0xFFU || (mine & (MC777_ENT_INTERACT_UNMODELLED | MC777_ENT_INTERACT_ORACLE_FAILED)) != 0U) {
        return;  /* refused by MEDIUM: nothing to compare */
    }
    const int expected = code & (int)(MC777_ENT_INTERACT_RESULT_MASK | MC777_ENT_INTERACT_SHRINK);
    check((int)(mine & (MC777_ENT_INTERACT_RESULT_MASK | MC777_ENT_INTERACT_SHRINK)) == expected,
        "interact: code matches the oracle");
    replayed++;
}

/* lerp: a script of moves and ticks on one entity */
static void replay_lerp(FILE *file, char *first)
{
    int type;
    char kind[32];
    if (sscanf(first, "lerp %d %31s", &type, kind) != 2) {
        check(false, "lerp header parses");
        return;
    }
    McWorld *world = bare_world();
    check(world != NULL && add_entity(world, 7, type, 0.0, 64.0, 0.0), "lerp: entity added");
    if (world == NULL || world->entity_count == 0U) {
        if (world != NULL) mc_world_destroy(world);
        return;
    }
    world->chunks->extras[0].ticking = true;
    world->entities[0].position = mc777_vec3(0.0, 64.0, 0.0);
    char line[1024];
    int tick_no = 0;
    while (fgets(line, sizeof(line), file) != NULL) {
        if (strncmp(line, "end", 3) == 0) break;
        if (strncmp(line, "move ", 5) == 0) {
            char x[20], y[20], z[20], yr[20], xr[20];
            int has_rot;
            if (sscanf(line, "move %19s %19s %19s %19s %19s %d", x, y, z, yr, xr, &has_rot) != 6) {
                check(false, "lerp: move parses");
                break;
            }
            const Mc777Vec3 end = mc777_vec3(bits_double(x), bits_double(y), bits_double(z));
            world->move_path.count = 0U;
            mc777_world_entity_move_or_interpolate_to(world, 0U, &end, bits_float(yr), bits_float(xr),
                has_rot != 0);
        } else if (strncmp(line, "steps ", 6) == 0) {
            char yr[20], xr[20];
            int n = 0, consumed = 0;
            if (sscanf(line, "steps %19s %19s %d%n", yr, xr, &n, &consumed) != 3 || n < 1 || n > 32) {
                check(false, "lerp: steps parses");
                break;
            }
            const char *cursor = line + consumed;
            Mc777Vec3 end = mc777_vec3(0.0, 0.0, 0.0);
            world->move_path.count = 0U;
            for (int i = 0; i < n; i++) {
                char x[20], y[20], z[20];
                int ticks = 0, used = 0;
                if (sscanf(cursor, " %19s %19s %19s %d%n", x, y, z, &ticks, &used) != 4) {
                    check(false, "lerp: step parses");
                    break;
                }
                cursor += used;
                end = mc777_vec3(bits_double(x), bits_double(y), bits_double(z));
                world->move_path.position[world->move_path.count] = end;
                world->move_path.ticks[world->move_path.count] = ticks;
                world->move_path.count++;
            }
            mc777_world_entity_move_or_interpolate_to(world, 0U, &end, bits_float(yr), bits_float(xr), true);
            world->move_path.count = 0U;
        } else if (strncmp(line, "tick ", 5) == 0) {
            char x[20], y[20], z[20], yr[20], xr[20];
            if (sscanf(line, "tick %19s %19s %19s %19s %19s", x, y, z, yr, xr) != 5) {
                check(false, "lerp: tick parses");
                break;
            }
            mc777_world_tick(world);
            tick_no++;
            const Mc777TrackedEntity *entity = &world->entities[0];
            const bool position_ok = same_double(entity->position.x, bits_double(x))
                && same_double(entity->position.y, bits_double(y))
                && same_double(entity->position.z, bits_double(z));
            const bool rotation_ok = same_float(entity->y_rot, bits_float(yr))
                && same_float(entity->x_rot, bits_float(xr));
            if (!position_ok || !rotation_ok) {
                fprintf(stderr, "  lerp type %d (%s) tick %d: got %.17g %.17g %.17g %.9g %.9g\n", type,
                    kind, tick_no, entity->position.x, entity->position.y, entity->position.z,
                    (double)entity->y_rot, (double)entity->x_rot);
            }
            check(position_ok, "lerp: position bits match the oracle");
            check(rotation_ok, "lerp: rotation bits match the oracle");
            replayed++;
        }
    }
    mc_world_destroy(world);
}

static void test_oracle_trace(void)
{
    FILE *file = fopen("tests/fixtures/world/entity.trace", "r");
    check(file != NULL, "tests/fixtures/world/entity.trace is present");
    if (file == NULL) return;
    char line[1024];
    int hits = 0, lerp_ticks = 0, strengths = 0, pushes = 0, teams = 0, interacts = 0;
    while (fgets(line, sizeof(line), file) != NULL) {
        const int before = replayed;
        if (strncmp(line, "hit ", 4) == 0) {
            replay_hit(line);
            hits += replayed - before;
        } else if (strncmp(line, "lerp ", 5) == 0) {
            replay_lerp(file, line);
            lerp_ticks += replayed - before;
        } else if (strncmp(line, "strength ", 9) == 0) {
            replay_strength(line);
            strengths += replayed - before;
        } else if (strncmp(line, "push ", 5) == 0) {
            replay_push(line);
            pushes += replayed - before;
        } else if (strncmp(line, "team ", 5) == 0) {
            replay_team(line);
            teams += replayed - before;
        } else if (strncmp(line, "interact ", 9) == 0) {
            replay_interact(line);
            interacts += replayed - before;
        }
    }
    fclose(file);
    check(hits >= 60, "hit cases replayed");
    check(lerp_ticks >= 100, "lerp ticks replayed");
    check(strengths >= 100, "strength cases replayed");
    check(pushes >= 20, "push cases replayed");
    check(teams >= 25, "team cases replayed");
    check(interacts >= 200, "interact cases compared");
    printf("medium entity oracle: %d hit, %d lerp ticks, %d strength, %d push, %d team, %d interact\n",
        hits, lerp_ticks, strengths, pushes, teams, interacts);
}

/* ---- behaviour: aim, attack, interact ---- */

static void test_aim_and_attack(void)
{
    Fixture f;
    McEntityTarget target;
    McError error;
    mc_error_clear(&error);
    check(fixture_open(&f, false), "fixture");
    /* a villager (tall enough for the eye height) 2.5 blocks ahead, south (+z) */
    check(add_entity(f.world, 21, type_id("minecraft:villager"), 0.5, 65.0, 3.0), "villager added");
    check(mc_local_player_pick_entity(f.player, &target, &error), "pick entity");
    check(target.hit && target.entity_id == 21, "the villager is under the crosshair");
    /* the cooldown starts full after login ticks */
    for (int i = 0; i < 25; i++) check(tick(&f, false, false), "idle tick");
    check(mc_local_player_attack_strength(f.player, 0.0F) == 1.0F, "cooldown is full");
    sent_count = 0U;
    check(tick(&f, true, false), "attack tick");
    check(count_sent(MC777_ENT_SB_ATTACK) == 1U, "one attack packet");
    const SentPacket *attack = nth_sent(MC777_ENT_SB_ATTACK, 0U);
    check(attack != NULL && attack->size == 1U && attack->data[0] == 21U, "attack packet carries the entity id");
    check(count_sent(MC777_WI_SB_PUNCH) >= 1U, "the arm swings (punch packet)");
    check(mc_local_player_attack_strength(f.player, 0.0F) < 0.25F, "cooldown reset by the attack (one Player.tick later)");
    check(mc_local_player_swing_count(f.player) >= 1, "swing counted");
    fixture_close(&f);
    /* a miss resets the cooldown too */
    check(fixture_open(&f, false), "fixture");
    for (int i = 0; i < 25; i++) check(tick(&f, false, false), "idle tick");
    sent_count = 0U;
    check(tick(&f, true, false), "miss tick");
    check(count_sent(MC777_ENT_SB_ATTACK) == 0U, "no attack packet on a miss");
    check(mc_local_player_attack_strength(f.player, 0.0F) < 0.25F, "a miss resets the cooldown");
    fixture_close(&f);
}

static void test_interact(void)
{
    Fixture f;
    McError error;
    mc_error_clear(&error);
    check(fixture_open(&f, false), "fixture");
    check(add_entity(f.world, 31, type_id("minecraft:villager"), 0.5, 65.0, 2.5), "villager added");
    sent_count = 0U;
    /* an empty hand on a villager: the interact packet goes out */
    check(tick(&f, false, true), "use tick");
    check(count_sent(MC777_ENT_SB_INTERACT) >= 1U, "interact packet sent");
    const SentPacket *interact = nth_sent(MC777_ENT_SB_INTERACT, 0U);
    check(interact != NULL && interact->data[0] == 31U, "interact packet entity id");
    fixture_close(&f);
    /* a cat can be tamed: the client state is not tracked, refused before any packet */
    check(fixture_open(&f, false), "fixture");
    check(add_entity(f.world, 32, 21, 0.5, 66.2, 2.5), "cat added");
    sent_count = 0U;
    check(!tick(&f, false, true) && last_error.code == MC_ERROR_INVALID_STATE, "a cat interaction is refused");
    check(count_sent(MC777_ENT_SB_INTERACT) == 0U, "no packet before the refusal");
    fixture_close(&f);
}

static void test_push(void)
{
    Fixture f;
    check(fixture_open(&f, false), "fixture");
    /* a pig overlapping the player pushes it (ClientLevel.getPushableEntities) */
    check(add_entity(f.world, 41, type_id("minecraft:pig"), 0.8, 65.0, 0.5), "pig added");
    f.world->chunks->extras[0].ticking = true;
    check(tick(&f, false, false), "tick");
    check(f.player->entity.delta_movement.x != 0.0 || f.player->entity.position.x != 0.5,
        "the player was pushed away from the pig");
    fixture_close(&f);
}

/* ---- set_equipment of a player holding items with data components ---- */

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static int32_t entity_type_by_key(const char *key)
{
    for (int32_t i = 0; i < 161; i++) {
        if (strcmp(mc777_gen_inv_reg_entity_type[i], key) == 0) return i;
    }
    return -1;
}

/* A player another client sees holds a filled map (map_id, and map_id with the
 * post-processing flag), a damaged named sword and a damaged chestplate. The
 * packets are what the vanilla 26.3 codecs write (tools/component_oracle); the
 * session must apply them, not treat them as a decode error, and keep the item
 * ids. */
static void test_equipment_with_components(void)
{
    FILE *file = fopen("tests/fixtures/components/equipment.tsv", "r");
    check(file != NULL, "equipment fixture present");
    if (file == NULL) return;
    McWorld *world = bare_world();
    check(world != NULL, "equipment: world");
    const int32_t player_type = entity_type_by_key("minecraft:player");
    check(player_type >= 0, "equipment: player entity type");
    check(world != NULL && add_entity(world, 5, player_type, 0.0, 64.0, 0.0),
        "equipment: player added");
    const int32_t map_item = mc777_item_by_key("minecraft:filled_map");
    const int32_t sword_item = mc777_item_by_key("minecraft:diamond_sword");
    const int32_t chest_item = mc777_item_by_key("minecraft:iron_chestplate");
    check(map_item > 0 && sword_item > 0 && chest_item > 0, "equipment: item ids");
    char line[4096];
    int applied = 0;
    while (world != NULL && fgets(line, sizeof(line), file) != NULL) {
        if (line[0] == '#') continue;
        char name[96];
        char hex[3900];
        int packet_id = 0;
        if (sscanf(line, "%95s %d:%3899s", name, &packet_id, hex) != 3) {
            check(false, "equipment: fixture line");
            continue;
        }
        unsigned char body[1900];
        size_t size = 0U;
        for (const char *h = hex; h[0] != '\0' && h[1] != '\0' && size < sizeof(body); h += 2) {
            body[size++] = (unsigned char)(hex_digit(h[0]) * 16 + hex_digit(h[1]));
        }
        McError error;
        mc_error_clear(&error);
        check(packet_id == MC777_ENT_CB_SET_EQUIPMENT, "equipment: packet id");
        const bool ok = mc_world_apply_packet(world, packet_id, body, size, &error);
        if (!ok) fprintf(stderr, "equipment %s: apply failed (error %d at %zu)\n", name, (int)error.code, error.offset);
        check(ok, name);
        applied++;
        const size_t index = mc777_world_entity_find(world, 5);
        check(index != SIZE_MAX, "equipment: player tracked");
        if (index == SIZE_MAX) continue;
        const int32_t *items = world->entities[index].equipment_item;
        if (strcmp(name, "filled_map_mainhand") == 0) {
            check(items[MC_EQUIPMENT_MAIN_HAND] == map_item, "equipment: filled map in the main hand");
        } else {
            check(items[MC_EQUIPMENT_MAIN_HAND] == sword_item, "equipment: sword in the main hand");
            check(items[MC_EQUIPMENT_OFF_HAND] == map_item, "equipment: filled map in the off hand");
            check(items[MC_EQUIPMENT_CHEST] == chest_item, "equipment: chestplate worn");
        }
    }
    fclose(file);
    check(applied == 2, "equipment: both packets applied");
    mc_world_destroy(world);
}

static void test_kit_input(void)
{
    Fixture f;
    McError error = {0};
    check(fixture_open(&f, false), "kit input fixture");
    unsigned char patch[32];
    McPacket packet;
    mc_packet_init(&packet, patch, sizeof(patch));
    mc_packet_varint(&packet, 1); mc_packet_varint(&packet, 0);
    mc_packet_varint(&packet, MC777_DC_ATTACK_RANGE);
    const float range[] = {0, 3, 0, 4, 0.1F, 1};
    for (size_t i = 0; i < 6; i++) mc_packet_float(&packet, range[i]);
    McItemStack held = {.item_id = MC777_ITEM_ID_IRON_SWORD, .count = 1,
        .components = patch, .components_size = packet.length};
    check(mc777_inv_set_item(f.inventory, 0, &held, &error), "kit sword");
    check(add_entity(f.world, 21, type_id("minecraft:villager"), 0.5, 65.0, 3.0), "sword target");
    mc_local_player_set_mouse_buttons(f.player, true, false);
    mc_local_player_set_mouse_buttons(f.player, false, false);
    check(tick(&f, false, false) && count_sent(MC777_ENT_SB_ATTACK) == 1, "short sword click reaches target");
    check(tick(&f, false, false) && count_sent(MC777_ENT_SB_ATTACK) == 1, "released mouse does not repeat");
    mc_local_player_set_mouse_buttons(f.player, true, false);
    mc_local_player_clear_mouse_buttons(f.player);
    check(tick(&f, false, false) && count_sent(MC777_ENT_SB_ATTACK) == 1, "focus loss clears a pending attack");
    mc777_world_entity_remove_at(f.world, 0);
    held.item_id = MC777_ITEM_ID_GOLDEN_APPLE;
    check(mc777_inv_set_item(f.inventory, 0, &held, &error), "kit apple");
    check(tick(&f, false, true) && count_sent(MC777_INV_SB_USE_ITEM) == 1, "apple use reaches server at full food");
    int32_t hand = -1, remaining = -1;
    check(mc_local_player_item_use(f.player, &hand, &remaining) && hand == 0 && remaining > 0, "kit apple use starts");
    fixture_close(&f);
}

static void test_mounted_item(void)
{
    McWorld *world = bare_world();
    McError error = {0};
    check(add_entity(world, 11, MC777_TYPE_ITEM, 8.5, 185, 0.5), "item spawned before stand");
    check(add_entity(world, 12, MC777_TYPE_ARMOR_STAND, 8.5, 184.4375, 0.5), "hologram stand");
    unsigned char riders[] = {12, 1, 11};
    check(mc_world_apply_packet(world, 109, riders, sizeof(riders), &error), "mount item");
    check(mc_world_entity_passenger_count(world, 12) == 1U, "stand has one rider");
    const unsigned char flags[] = {0, 1, 16};
    const double heights[] = {(double)1.975F, (double)0.9875F, 0};
    McEntityState item;
    for (size_t i = 0; i < 3; i++) {
        unsigned char data[] = {12, 15, 0, flags[i], 255};
        check(mc_world_apply_packet(world, 101, data, sizeof(data), &error), "stand dimensions");
        for (int j = 0; j < 20; j++) mc777_world_tick(world);
        check(mc_world_entity_state(world, 11, &item) && item.passenger && item.y == 184.4375 + heights[i], "item stays at stand attachment");
    }
    riders[1] = 0;
    check(mc_world_apply_packet(world, 109, riders, 2, &error), "dismount item");
    mc777_world_tick(world);
    check(mc_world_entity_state(world, 11, &item) && !item.passenger && item.y < 184.4375, "detached item falls");
    check(!mc_world_entity_passenger_count(world, 12), "stand has no riders after dismount");
    riders[1] = 1;
    const unsigned char remove[] = {1, 11};
    check(mc_world_apply_packet(world, 109, riders, sizeof(riders), &error) &&
        mc_world_apply_packet(world, 78, remove, sizeof(remove), &error) &&
        !mc_world_entity_passenger_count(world, 12), "rider despawn clears passenger count");
    mc_world_destroy(world);
}

static void test_glowing_scale(void)
{
    McWorld *world = bare_world();
    McError error = {0};
    float scale = 0;
    int32_t color = -2;
    check(add_entity(world, 7, type_id("minecraft:villager"), 0, 64, 0), "appearance: spawn");
    check(mc_world_entity_appearance(world, 7, &scale, &color) && scale == 1 && color == -1, "appearance: defaults");
    unsigned char flags[] = {7, 0, 0, 0x40, 0xff};
    check(mc_world_apply_packet(world, 101, flags, sizeof(flags), &error), "appearance: glowing flag");
    unsigned char data[80];
    McPacket p;
    mc_packet_init(&p, data, sizeof(data));
    mc_packet_varint(&p, 7); mc_packet_varint(&p, 1); mc_packet_varint(&p, 30);
    mc_packet_double(&p, 1.0); mc_packet_varint(&p, 1); mc_packet_string(&p, "test:focus");
    mc_packet_double(&p, 0.5); mc_packet_u8(&p, 2);
    check(mc_world_apply_packet(world, 134, data, p.length, &error), "appearance: scale modifier");
    check(mc_world_entity_appearance(world, 7, &scale, &color) && scale == 1.5F && color == 15, "appearance: enlarged with white outline");
    flags[3] = 0;
    check(mc_world_apply_packet(world, 101, flags, sizeof(flags), &error), "appearance: disable glow");
    check(mc_world_entity_appearance(world, 7, &scale, &color) && scale == 1.5F && color == -1, "appearance: scale persists");
    mc_packet_init(&p, data, sizeof(data));
    mc_packet_varint(&p, 7); mc_packet_varint(&p, 1); mc_packet_varint(&p, 30);
    mc_packet_double(&p, 1.0); mc_packet_varint(&p, 0);
    check(mc_world_apply_packet(world, 134, data, p.length, &error), "appearance: remove scale modifier");
    check(mc_world_entity_appearance(world, 7, &scale, &color) && scale == 1 && color == -1, "appearance: original size restored");
    mc_world_destroy(world);
}

static void test_display_carrier(void)
{
    Fixture f;
    McError error = {0};
    McEntityState bone, parent;
    unsigned char data[96];
    McPacket p;
    const unsigned char mount[] = {7, 1, 8}, duration[] = {7, 10, 1, 3, 255};
    if (!fixture_open(&f, false)) { check(false, "display: fixture"); return; }
    check(add_entity(f.world, 8, MC777_TYPE_ITEM_DISPLAY, 0, 65, 0) &&
          add_entity(f.world, 7, MC777_TYPE_BLOCK_DISPLAY, 0, 65, 0) &&
          mc_world_apply_packet(f.world, 109, mount, sizeof(mount), &error) &&
          mc_world_apply_packet(f.world, 101, duration, sizeof(duration), &error), "display: mounted bone");
    mc_packet_init(&p, data, sizeof(data));
    mc_packet_varint(&p, 7);
    mc_packet_double(&p, 3); mc_packet_double(&p, 65); mc_packet_double(&p, 0);
    for (int i = 0; i < 3; i++) mc_packet_double(&p, 0);
    mc_packet_float(&p, 0); mc_packet_float(&p, 0);
    mc_packet_i32(&p, 0); mc_packet_u8(&p, 0);
    check(mc_world_apply_packet(f.world, 128, data, p.length, &error), "display: move carrier");
    for (int step = 1; step <= 3; step++) {
        mc777_world_tick(f.world);
        check(mc_world_entity_state(f.world, 7, &parent) && parent.x == (double)step &&
              parent.interpolating == (step < 3) && mc_world_entity_state(f.world, 8, &bone) &&
              bone.passenger && bone.x == parent.x && bone.y == parent.y && bone.z == parent.z,
              "display: bone follows interpolated origin");
    }
    const unsigned char remove[] = {1, 7};
    check(mc_world_apply_packet(f.world, 78, remove, sizeof(remove), &error) &&
          mc_world_entity_state(f.world, 8, &bone) && !bone.passenger &&
          add_entity(f.world, 7, MC777_TYPE_ITEM_DISPLAY, 0, 65, 0) &&
          mc_world_apply_packet(f.world, 128, data, p.length, &error) &&
          mc_world_entity_state(f.world, 7, &parent) && parent.x == 3 && !parent.interpolating,
          "display: a reused id has no previous interpolation duration");
    fixture_close(&f);
}

static void test_camera(void)
{
    Fixture f;
    McError error = {0};
    McCameraView view;
    unsigned char data[96];
    McPacket p;
    const unsigned char camera[] = {7}, missing[] = {8}, player[] = {42}, head[] = {7, 64};
    const unsigned char remove_other[] = {1, 6}, remove_camera[] = {1, 7};
    if (!fixture_open(&f, false)) { check(false, "camera: fixture"); return; }
    f.player->entity.id = 42;
    check(add_entity(f.world, 6, type_id("minecraft:pig"), 0, 65, 0), "camera: other entity");
    check(add_entity(f.world, 7, MC777_TYPE_ARMOR_STAND, 32, 75.7225, 96), "camera: stand");
    check(!mc_world_camera_view(f.world, 0, &view), "camera: player by default");
    check(mc_local_player_apply_packet(f.player, 95, camera, sizeof(camera), &error) &&
          mc_world_camera_view(f.world, 1, &view) && view.entity_id == 7 &&
          view.eye_height == 1.7775F && view.y == 75.7225, "camera: standing eye height");
    check(mc_local_player_apply_packet(f.player, 95, missing, sizeof(missing), &error) &&
          mc_world_camera_view(f.world, 1, &view) && view.entity_id == 7, "camera: ignore unknown id");
    mc_packet_init(&p, data, sizeof(data));
    mc_packet_varint(&p, 7);
    mc_packet_double(&p, 35); mc_packet_double(&p, 75.7225); mc_packet_double(&p, 96);
    for (int i = 0; i < 3; i++) mc_packet_double(&p, 0);
    mc_packet_float(&p, -60); mc_packet_float(&p, 12);
    mc_packet_i32(&p, 0); mc_packet_u8(&p, 0);
    check(mc_local_player_apply_packet(f.player, 128, data, p.length, &error) &&
          mc_local_player_apply_packet(f.player, 85, head, sizeof(head), &error) &&
          mc_local_player_apply_packet(f.player, 95, camera, sizeof(camera), &error), "camera: repeated bind during pan");
    mc777_world_tick(f.world);
    /* InterpolationData computes progress in float before the double position lerp. */
    const double first_step = 3.0 * (double)(1.0F / 3.0F);
    check(mc_world_camera_view(f.world, 0.5F, &view) && view.x == 32.0 + 0.5 * first_step &&
          view.yaw == 15 && view.pitch == 2, "camera: partial tick uses head yaw, body pitch and feet");
    check(mc_local_player_apply_packet(f.player, 78, remove_other, sizeof(remove_other), &error) &&
          mc_world_camera_view(f.world, 1, &view) && view.entity_id == 7 && view.x == 32.0 + first_step,
          "camera: survives compaction");
    f.player->local.out = capture;
    f.player->local.x_last = -123;
    mc777_local_player_send_position(f.player);
    check(sent_count == 0, "camera: no player position while detached");
    check(mc_local_player_apply_packet(f.player, 95, player, sizeof(player), &error) &&
          !mc_world_camera_view(f.world, 1, &view), "camera: restore to player");
    mc777_local_player_send_position(f.player);
    check(count_sent(MC777_SB_MOVE_PLAYER_POS) == 1, "camera: movement resumes");
    check(mc_local_player_apply_packet(f.player, 95, camera, sizeof(camera), &error) &&
          mc_local_player_apply_packet(f.player, 78, remove_camera, sizeof(remove_camera), &error) &&
          add_entity(f.world, 7, MC777_TYPE_ARMOR_STAND, 0, 65, 0) &&
          !mc_world_camera_view(f.world, 1, &view), "camera: removed camera id can be reused");
    fixture_close(&f);
}

int main(void)
{
    test_oracle_trace();
    test_camera();
    test_display_carrier();
    test_glowing_scale();
    test_mounted_item();
    test_kit_input();
    test_equipment_with_components();
    test_aim_and_attack();
    test_interact();
    test_push();
    if (failures != 0) {
        fprintf(stderr, "FAIL medium entity: %d of %d checks failed\n", failures, checks);
        return 1;
    }
    printf("medium entity: %d checks passed\n", checks);
    return 0;
}

#endif
