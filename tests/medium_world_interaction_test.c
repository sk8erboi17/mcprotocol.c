/* MEDIUM world interaction tests, phase 1 (aim and block breaking).
 *
 * The generated tables (hardness, the replacement block of a fluid, the
 * neighbour reaction masks and the interaction shapes) come from Mojang 26.3
 * code run by tools/world_extractor; the expected float values below were
 * computed with float32 arithmetic in the order of Player.getDestroySpeed
 * and BlockBehaviour.getDestroyProgress. The behaviour tests drive the
 * public mc_local_player_tick / mc_local_player_apply_packet path and check
 * the serverbound packets byte for byte against MultiPlayerGameMode.
 *
 * The test includes api.c to reach the static internals (single translation
 * unit, see the Makefile). */
#include "api.c"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP medium world interaction (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures = 0;
static int checks = 0;

static void check(bool condition, const char *what)
{
    checks++;
    if (!condition) {
        fprintf(stderr, "FAIL medium world interaction: %s\n", what);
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

/* a stone floor at y = 64 under a player standing on it at (0.5, 65, 0.5) */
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
    for (int x = -3; x <= 3; x++) {
        for (int z = -3; z <= 3; z++) {
            if (!mc_world_set_block(f->world, x, 64, z, 1, &error)) return false;
        }
    }
    McPlayerState state;
    memset(&state, 0, sizeof(state));
    state.x = 0.5;
    state.y = 65.0;
    state.z = 0.5;
    state.pitch = 90.0F;
    state.flags = MC_PLAYER_FLAG_ON_GROUND;
    mc_local_player_reset(f->player, &state);
    f->player->player.game_mode = creative ? MC_GAME_MODE_CREATIVE : MC_GAME_MODE_SURVIVAL;
    f->player->player.abilities.instabuild = creative;
    f->player->local.has_client_loaded = true;
    f->inventory->enabled_features = MC777_FEATURE_VANILLA;
    if (creative) {
        /* the server's block_interaction_range modifier for creative (+0.5 relative to 4.5 survival) is
         * not simulated: the range attribute stays its default 4.5 */
    }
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

static bool tick(Fixture *f, bool attack)
{
    McPlayerInput input;
    McError *error = &last_error;
    memset(&input, 0, sizeof(input));
    mc_error_clear(error);
    input.yaw = 0.0F;
    input.pitch = 90.0F;
    input.attack = attack;
    return mc_local_player_tick(f->player, &input, capture, NULL, error);
}

/* the stack of an item with a DataComponents.TOOL patch: one rule for block id 1
 * (stone), speed 8.0F, correct_for_drops, default speed 1.0F */
static void give_tool(Fixture *f)
{
    static const unsigned char patch[] = {
        0x01, 0x00, 0x1c, 0x01, 0x02, 0x01, 0x01, 0x41, 0x00, 0x00, 0x00, 0x01, 0x01,
        0x3f, 0x80, 0x00, 0x00, 0x01, 0x01
    };
    McItemStack stack;
    McError error;
    mc_error_clear(&error);
    mc_item_stack_init(&stack);
    check(mc_item_stack_set(&stack, mc777_item_by_key("minecraft:stick"), 1, patch,
              sizeof(patch), &error)
        && mc777_inv_set_item(f->inventory, 0, &stack, &error), "tool stack");
    mc_item_stack_clear(&stack);
}

static void test_tables(void)
{
    const Mc777BlockPhys *stone = mc777_block_phys(1);
    const Mc777BlockPhys *bedrock = mc777_block_phys(88);
    const Mc777BlockPhys *obsidian = mc777_block_phys(4925);
    check(stone != NULL && mc777_gen_world_hardness[stone->block_id] == 1.5F, "stone hardness");
    check(bedrock != NULL && mc777_gen_world_hardness[bedrock->block_id] == -1.0F, "bedrock hardness");
    check(obsidian != NULL && mc777_gen_world_hardness[obsidian->block_id] == 50.0F, "obsidian hardness");
    check((mc777_wi_block_flags(stone) & MC777_WI_FLAG_REQUIRES_TOOL) != 0U, "stone needs a tool");
    check(mc777_wi_update_mask(1) == 0U && mc777_wi_update_mask(10) == 0U,
        "stone and dirt do not react to neighbours");
    check(mc777_wi_legacy_block(1) == MC777_STATE_AIR, "stone leaves air");
    check(mc777_wi_legacy_block(MC777_GEN_WORLD_WATER_FIRST_STATE) == MC777_GEN_WORLD_WATER_FIRST_STATE,
        "water source stays water");
}

static void test_pick(void)
{
    Fixture f;
    check(fixture_open(&f, false), "fixture");
    McBlockTarget target;
    McError error;
    mc_error_clear(&error);
    check(mc_local_player_pick(f.player, &target, &error), "pick");
    check(target.hit && target.x == 0 && target.y == 64 && target.z == 0
        && target.face == MC777_DIRECTION_UP, "looking straight down hits the top of the floor");
    check(target.hit_y > 64.999999 && target.hit_y < 65.000001
        && target.hit_x == 0.5 && target.hit_z > 0.4999999 && target.hit_z < 0.5000001, "hit location");
    f.player->entity.x_rot = -90.0F;
    check(mc_local_player_pick(f.player, &target, &error) && !target.hit, "looking up misses");
    fixture_close(&f);
}

static void test_progress(void)
{
    Fixture f;
    float progress = 0.0F;
    McError error;
    mc_error_clear(&error);
    check(fixture_open(&f, false), "fixture");
    check(mc777_wi_destroy_progress(f.inventory, 1, &progress, &error)
        && progress == 0.006666666828095913F, "bare hand on stone: 1/1.5/100");
    give_tool(&f);
    check(mc777_wi_destroy_progress(f.inventory, 1, &progress, &error)
        && progress == 0.17777778208255768F, "tool rule speed 8 on stone: 8/1.5/30");
    f.player->entity.on_ground = false;
    check(mc777_wi_destroy_progress(f.inventory, 1, &progress, &error)
        && progress == 0.035555556416511536F, "airborne divides the speed by five");
    fixture_close(&f);
}

static void test_creative_break_and_prediction(void)
{
    Fixture f;
    check(fixture_open(&f, true), "fixture");
    check(tick(&f, true), "creative attack tick");
    check(mc_world_get_block(f.world, 0, 64, 0) == MC777_STATE_AIR, "the block is broken at once");
    check(mc_world_is_predicting_block(f.world, 0, 64, 0), "the broken block is retained");
    const SentPacket *start = nth_sent(41, 0U);
    check(start != NULL && start->size == 11U && start->data[0] == 0
        && start->data[9] == 1 && start->data[10] == 1, "START_DESTROY_BLOCK face up, sequence 1");
    if (start != NULL && start->size == 11U) {
        /* BlockPos(0, 64, 0).asLong() = 64 */
        static const unsigned char pos[8] = {0, 0, 0, 0, 0, 0, 0, 64};
        check(memcmp(start->data + 1, pos, 8) == 0, "the position of the start packet");
    }
    check(count_sent(46) == 1U, "one punch");
    /* the server confirms the break, then acknowledges */
    McError error;
    mc_error_clear(&error);
    const unsigned char update[] = {0, 0, 0, 0, 0, 0, 0, 64, 0};
    check(mc_local_player_apply_packet(f.player, 8, update, sizeof(update), &error),
        "block_update air");
    check(mc_world_is_predicting_block(f.world, 0, 64, 0), "still retained until the ack");
    const unsigned char ack[] = {1};
    check(mc_local_player_apply_packet(f.player, 4, ack, sizeof(ack), &error), "ack");
    check(!mc_world_is_predicting_block(f.world, 0, 64, 0)
        && mc_world_get_block(f.world, 0, 64, 0) == MC777_STATE_AIR, "confirmed break stays");
    fixture_close(&f);

    /* the server refuses: block_update puts stone back, the ack rolls back */
    check(fixture_open(&f, true), "fixture");
    check(tick(&f, true), "creative attack tick");
    const unsigned char restore[] = {0, 0, 0, 0, 0, 0, 0, 64, 1};
    check(mc_local_player_apply_packet(f.player, 8, restore, sizeof(restore), &error),
        "block_update stone");
    check(mc_world_get_block(f.world, 0, 64, 0) == MC777_STATE_AIR, "kept predicted until the ack");
    check(mc_local_player_apply_packet(f.player, 4, ack, sizeof(ack), &error), "ack");
    check(mc_world_get_block(f.world, 0, 64, 0) == 1, "rolled back to stone");
    fixture_close(&f);
}

static void test_survival_break(void)
{
    Fixture f;
    check(fixture_open(&f, false), "fixture");
    give_tool(&f);
    /* settle the player's ground contact first: the first tick of a reset player is airborne */
    check(tick(&f, false) && tick(&f, false), "settling ticks");
    sent_count = 0U;
    for (int t = 1; t <= 5; t++) {
        sent_count = 0U;
        check(tick(&f, true), "survival attack tick");
        check(mc_world_get_block(f.world, 0, 64, 0) == 1, "block stands while breaking");
        if (t == 1) {
            const SentPacket *start = nth_sent(41, 0U);
            check(start != NULL && start->data[0] == 0 && start->data[10] == 1,
                "START_DESTROY_BLOCK with sequence 1");
        }
    }
    McBreakState state;
    check(mc_inventory_break_state(f.inventory, &state) && state.destroying
        && state.progress > 0.88F && state.progress < 0.89F, "progress after five ticks");
    sent_count = 0U;
    check(tick(&f, true), "sixth tick");
    check(mc_world_get_block(f.world, 0, 64, 0) == MC777_STATE_AIR, "broken on the sixth tick");
    const SentPacket *stop = nth_sent(41, 0U);
    check(stop != NULL && stop->data[0] == 3 && stop->data[10] == 2,
        "STOP_DESTROY_BLOCK with the next sequence");
    check(mc_inventory_break_state(f.inventory, &state) && !state.destroying && state.delay == 5,
        "destroy delay after a break");
    fixture_close(&f);
}

static void test_refusals(void)
{
    Fixture f;
    McError error;
    check(fixture_open(&f, true), "fixture");
    /* TntBlock.playerWillDestroy is not modelled: the break is sent and not predicted, the
     * server's block updates apply it */
    const int32_t tnt = 3834; /* tnt: TntBlock.playerWillDestroy */
    mc_error_clear(&error);
    check(mc_world_set_block(f.world, 0, 64, 0, tnt, &error), "tnt");
    sent_count = 0U;
    check(tick(&f, true), "breaking an unsafe class is sent, not refused");
    check(count_sent(41) == 1U, "the destroy packet is sent");
    check(mc_world_get_block(f.world, 0, 64, 0) == tnt, "nothing is predicted for an unmodelled class");
    /* a game master block (command block) needs permissions the player has not: refused */
    int32_t command = -1;
    for (int32_t sid = 1; sid < MC777_BLOCK_STATE_COUNT && command < 0; sid++) {
        const Mc777BlockPhys *phys = mc777_block_phys(sid);
        if (phys != NULL && strcmp(mc777_gen_block_names[phys->block_id], "minecraft:command_block") == 0) {
            command = sid;
        }
    }
    fixture_close(&f);
    check(fixture_open(&f, false), "survival fixture");
    check(command > 0 && mc_world_set_block(f.world, 0, 64, 0, command, &error), "command block");
    sent_count = 0U;
    check(!tick(&f, true) && last_error.code == MC_ERROR_INVALID_STATE,
        "breaking a game master block is refused with MC_ERROR_INVALID_STATE");
    check(count_sent(41) == 0U, "no packet before the refusal");
    fixture_close(&f);
}

/* ---- O1 oracle: tests/fixtures/world/destroy.trace (tools/world_oracle) ----
 * Mojang's Player.getDestroySpeed and BlockStateBase.getDestroyProgress over a
 * matrix of blocks, tools, effects, attributes and ground contact; every float
 * is compared bit for bit. */

static int hex_digit(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

typedef struct {
    char name[32];
    unsigned char *patch;
    size_t size;
} OracleTool;

static void test_oracle_progress(void)
{
    FILE *file = fopen("tests/fixtures/world/destroy.trace", "r");
    check(file != NULL, "tests/fixtures/world/destroy.trace is present");
    if (file == NULL) return;
    Fixture f;
    check(fixture_open(&f, false), "oracle fixture");
    OracleTool tools[32];
    size_t tool_count = 0U;
    static char line[16384];
    size_t compared = 0U, mismatched = 0U;
    McError error;
    while (fgets(line, sizeof(line), file) != NULL) {
        if (strncmp(line, "tool ", 5) == 0 && tool_count < 32U) {
            OracleTool *tool = &tools[tool_count++];
            char *hex = strchr(line + 5, ' ');
            if (hex == NULL) { tool_count--; continue; }
            *hex++ = '\0';
            snprintf(tool->name, sizeof(tool->name), "%s", line + 5);
            const size_t length = strcspn(hex, "\r\n");
            tool->patch = NULL;
            tool->size = 0U;
            if (length >= 2U && hex[0] != '-') {
                tool->size = length / 2U;
                tool->patch = malloc(tool->size);
                for (size_t i = 0U; tool->patch != NULL && i < tool->size; i++) {
                    tool->patch[i] = (unsigned char)(hex_digit(hex[2U * i]) * 16
                        + hex_digit(hex[2U * i + 1U]));
                }
            }
            continue;
        }
        if (strncmp(line, "progress ", 9) != 0) continue;
        int state = 0, haste = 0, fatigue = 0, ground = 0;
        char tool_name[48], efficiency[48], break_speed[48];
        unsigned bits = 0U;
        if (sscanf(line + 9, "%d %47s %47s %d %d %d %47s %x", &state, tool_name, efficiency,
                &haste, &fatigue, &ground, break_speed, &bits) != 8) {
            check(false, "oracle line parses");
            continue;
        }
        const OracleTool *tool = NULL;
        for (size_t i = 0U; i < tool_count; i++) {
            if (strcmp(tools[i].name, tool_name) == 0) tool = &tools[i];
        }
        McItemStack stack;
        mc_error_clear(&error);
        mc_item_stack_init(&stack);
        if (tool != NULL) {
            if (!mc_item_stack_set(&stack, mc777_item_by_key("minecraft:stick"), 1,
                    tool->patch, tool->size, &error)) {
                check(false, "oracle tool stack");
                continue;
            }
        }
        check(mc777_inv_set_item(f.inventory, 0, &stack, &error), "oracle slot");
        mc_item_stack_clear(&stack);
        (void)mc_local_player_set_attribute_base(f.player, "minecraft:mining_efficiency",
            strtod(efficiency, NULL));
        (void)mc_local_player_set_attribute_base(f.player, "minecraft:block_break_speed",
            strtod(break_speed, NULL));
        mc777_living_remove_effect(f.player, MC777_EFFECT_HASTE);
        mc777_living_remove_effect(f.player, MC777_EFFECT_MINING_FATIGUE);
        if (haste >= 0) (void)mc_local_player_add_effect(f.player, "minecraft:haste", haste, 1000);
        if (fatigue >= 0) {
            (void)mc_local_player_add_effect(f.player, "minecraft:mining_fatigue", fatigue, 1000);
        }
        f.player->entity.on_ground = ground != 0;
        float progress = 0.0F;
        const bool ok = mc777_wi_destroy_progress(f.inventory, state, &progress, &error);
        unsigned actual = 0U;
        memcpy(&actual, &progress, sizeof(actual));
        compared++;
        if (!ok || actual != bits) {
            if (mismatched++ < 5U) fprintf(stderr, "oracle mismatch (got %08x): %s", actual, line);
        }
    }
    fclose(file);
    for (size_t i = 0U; i < tool_count; i++) free(tools[i].patch);
    check(compared > 3000U, "the oracle fixture has the expected size");
    check(mismatched == 0U, "destroy progress equals Mojang's for every oracle case");
    fixture_close(&f);
}

int main(void)
{
    test_tables();
    test_pick();
    test_progress();
    test_creative_break_and_prediction();
    test_survival_break();
    test_refusals();
    test_oracle_progress();
    if (failures != 0) {
        fprintf(stderr, "medium world interaction: %d of %d checks failed\n", failures, checks);
        return 1;
    }
    printf("PASS medium world interaction (%d checks)\n", checks);
    return 0;
}

#endif
