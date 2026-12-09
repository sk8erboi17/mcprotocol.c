/* MEDIUM world interaction tests, phase 2 (block placement and use on a block).
 *
 * The generated tables (block families, property layout, items, the client
 * result of using a block, the neighbour reaction masks) come from Mojang 26.3
 * code run by tools/place_extractor. The O1 test replays
 * tests/fixtures/world/place.trace, recorded by tools/place_oracle from
 * MultiPlayerGameMode.performUseItemOn, BlockItem.place and
 * getStateForPlacement on a client-side Level: a case the C port models must
 * give the world, the item count and the packet of the recording exactly; a
 * case it does not model must be refused with MC_ERROR_INVALID_STATE before
 * any packet. The behaviour tests check the use_item_on packet byte for byte
 * and the prediction rollback.
 *
 * The test includes api.c to reach the static internals (single translation
 * unit, see the Makefile). */
#include "api.c"

#include <stdio.h>
#include <stdlib.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP medium place (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures = 0;
static int checks = 0;

static void check(bool condition, const char *what)
{
    checks++;
    if (!condition) {
        fprintf(stderr, "FAIL medium place: %s\n", what);
        failures++;
    }
}

typedef struct {
    int32_t id;
    unsigned char data[64];
    size_t size;
} SentPacket;

static SentPacket sent[16];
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

static bool fixture_open(Fixture *f)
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
    f->player->local.has_client_loaded = true;
    f->inventory->enabled_features = MC777_FEATURE_VANILLA;
    return true;
}

static void fixture_close(Fixture *f)
{
    mc_inventory_destroy(f->inventory);
    mc_local_player_destroy(f->player);
    mc_world_destroy(f->world);
}

static void place_player(Fixture *f, double x, double y, double z, float yaw, float pitch)
{
    McPlayerState state;
    memset(&state, 0, sizeof(state));
    state.x = x;
    state.y = y;
    state.z = z;
    state.yaw = yaw;
    state.pitch = pitch;
    mc_local_player_reset(f->player, &state);
}

static void set_mode(Fixture *f, int32_t mode)
{
    f->player->player.game_mode = mode;
    f->player->player.abilities.instabuild = mode == MC_GAME_MODE_CREATIVE;
    f->player->player.abilities.may_build = mode != MC_GAME_MODE_ADVENTURE
        && mode != MC_GAME_MODE_SPECTATOR;
}

static void give(Fixture *f, int32_t hand, const char *key, int32_t count)
{
    McError error;
    mc_error_clear(&error);
    McItemStack stack;
    mc_item_stack_init(&stack);
    const int32_t slot = mc777_gm_hand_slot(f->inventory, hand);
    if (key == NULL) {
        mc777_stack_clear(&f->inventory->items[slot]);
        return;
    }
    const int32_t item = mc777_item_by_key(key);
    check(item > 0 && mc_item_stack_set(&stack, item, count, NULL, 0U, &error)
        && mc777_inv_set_item(f->inventory, slot, &stack, &error), "give an item");
    mc_item_stack_clear(&stack);
}

static int32_t held_count(Fixture *f, int32_t hand)
{
    const McItemStack *held = mc777_gm_item_in_hand(f->inventory, hand);
    return held == NULL || mc777_stack_is_empty(held) ? 0 : held->count;
}

/* the default state of a block by its item or block key */
static int32_t default_state(const char *item_key)
{
    const int32_t item = mc777_item_by_key(item_key);
    if (item <= 0 || item >= MC777_PL_ITEM_COUNT) return -1;
    const int32_t block = (int32_t)mc777_gen_place_item_block[item];
    return block < 0 ? -1 : (int32_t)mc777_gen_place_block_default[block];
}

static Mc777GmHit make_hit(int32_t x, int32_t y, int32_t z, int32_t face, double hx, double hy,
    double hz)
{
    Mc777GmHit hit;
    memset(&hit, 0, sizeof(hit));
    hit.type = MC777_GM_HIT_BLOCK;
    hit.pos.x = x;
    hit.pos.y = y;
    hit.pos.z = z;
    hit.direction = face;
    hit.x = hx;
    hit.y = hy;
    hit.z = hz;
    return hit;
}

static McError last_error;

/* Minecraft.startUseItem with a block target, outside the tick */
static bool use_on(Fixture *f, const Mc777GmHit *hit)
{
    mc_error_clear(&last_error);
    sent_count = 0U;
    f->inventory->carried_index = f->inventory->selected;
    if (!mc777_inv_action_begin(f->inventory, capture, NULL, &last_error)) return false;
    const bool ok = mc777_gm_start_use_item_at(f->inventory, hit, &last_error);
    return mc777_inv_action_end(f->inventory, ok, &last_error);
}

static void test_tables(void)
{
    const int32_t stairs_item = mc777_item_by_key("minecraft:oak_stairs");
    const int32_t torch_item = mc777_item_by_key("minecraft:torch");
    const int32_t bucket_item = mc777_item_by_key("minecraft:water_bucket");
    check(stairs_item > 0 && mc777_gen_place_item_kind[stairs_item] == MC777_PL_KIND_BLOCK,
        "oak stairs are a BlockItem");
    check(torch_item > 0 && mc777_gen_place_item_kind[torch_item] == MC777_PL_KIND_STANDING_WALL
        && mc777_gen_place_item_wall[torch_item] >= 0, "the torch is a StandingAndWallBlockItem");
    check(bucket_item > 0 && mc777_gen_place_item_kind[bucket_item] != MC777_PL_KIND_BLOCK,
        "a bucket is not a block item");
    const int32_t stairs = default_state("minecraft:oak_stairs");
    check(stairs >= 0 && mc777_pl_family(stairs) == (int32_t)MC777_PL_FAM_STAIRS, "stairs family");
    const int32_t flipped = mc777_pl_set(stairs, MC777_PN_HALF, MC777_PV_TOP);
    check(flipped >= 0 && flipped != stairs && mc777_pl_get(flipped, MC777_PN_HALF) == MC777_PV_TOP
        && mc777_pl_get(stairs, MC777_PN_HALF) == MC777_PV_BOTTOM, "set and get a property");
    check(mc777_pl_set(stairs, MC777_PN_AXIS, MC777_PV_X) == -1, "no such property");
    const int32_t door = default_state("minecraft:oak_door");
    check(door >= 0 && mc777_pl_get(mc777_pl_cycle(door, MC777_PN_OPEN), MC777_PN_OPEN)
        != mc777_pl_get(door, MC777_PN_OPEN), "cycle toggles a boolean property");
    check(mc777_pl_signature(1) != 0U && mc777_pl_signature(1) <= MC777_PL_SIGNATURE_COUNT,
        "stone has a measured signature");
}

static void test_place_stone(void)
{
    Fixture f;
    McError error;
    mc_error_clear(&error);
    check(fixture_open(&f), "fixture");
    for (int x = -3; x <= 3; x++) {
        for (int z = -3; z <= 3; z++) {
            check(mc_world_set_block(f.world, x, 64, z, 1, &error), "floor");
        }
    }
    set_mode(&f, MC_GAME_MODE_SURVIVAL);
    place_player(&f, 0.5, 65.0, 0.5, 0.0F, 0.0F);
    give(&f, MC777_HAND_MAIN, "minecraft:stone", 3);
    /* click the top of the floor at (2, 64, 0): the block goes to (2, 65, 0) */
    const Mc777GmHit hit = make_hit(2, 64, 0, MC777_DIRECTION_UP, 2.25, 65.0, 0.75);
    check(use_on(&f, &hit), "place stone");
    check(mc_world_get_block(f.world, 2, 65, 0) == 1, "stone is placed");
    check(held_count(&f, MC777_HAND_MAIN) == 2, "one stone is consumed in survival");
    check(mc_world_is_predicting_block(f.world, 2, 65, 0), "the placed block waits for the ack");
    const SentPacket *packet = nth_sent(MC777_GM_SB_USE_ITEM_ON, 0U);
    check(packet != NULL && sent_count == 1U, "one use_item_on packet");
    if (packet != NULL) {
        /* hand 0, BlockPos(2, 64, 0).asLong(), face up, 0.25 1.0 0.75, inside false, border false, sequence 1 */
        static const unsigned char expected[] = {
            0x00, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x01,
            0x3e, 0x80, 0x00, 0x00, 0x3f, 0x80, 0x00, 0x00, 0x3f, 0x40, 0x00, 0x00,
            0x00, 0x00, 0x01
        };
        /* BlockPos.asLong: x (26 bits) << 38 | z (26 bits) << 12 | y (12 bits) */
        const int64_t as_long = mc777_block_pos_as_long(hit.pos);
        unsigned char longs[8];
        for (int i = 0; i < 8; i++) longs[i] = (unsigned char)((uint64_t)as_long >> (56 - 8 * i));
        check(packet->size == sizeof(expected), "use_item_on length");
        check(packet->size == sizeof(expected) && packet->data[0] == expected[0]
            && memcmp(packet->data + 1, longs, 8) == 0
            && memcmp(packet->data + 9, expected + 9, sizeof(expected) - 9) == 0,
            "use_item_on bytes");
    }
    /* the server accepts: block_update with stone, then the ack; the block stays */
    unsigned char accept[9];
    const int64_t placed_pos = mc777_block_pos_as_long((Mc777BlockPos){2, 65, 0});
    for (int i = 0; i < 8; i++) accept[i] = (unsigned char)((uint64_t)placed_pos >> (56 - 8 * i));
    accept[8] = 1;
    check(mc_local_player_apply_packet(f.player, 8, accept, sizeof(accept), &error), "block_update stone");
    const unsigned char ack[] = {1};
    check(mc_local_player_apply_packet(f.player, 4, ack, sizeof(ack), &error), "ack");
    check(!mc_world_is_predicting_block(f.world, 2, 65, 0)
        && mc_world_get_block(f.world, 2, 65, 0) == 1, "the confirmed block stays");
    fixture_close(&f);
}

static void test_rollback(void)
{
    Fixture f;
    McError error;
    mc_error_clear(&error);
    check(fixture_open(&f), "fixture");
    check(mc_world_set_block(f.world, 2, 64, 0, 1, &error), "floor");
    set_mode(&f, MC_GAME_MODE_CREATIVE);
    place_player(&f, 0.5, 65.0, 0.5, 0.0F, 0.0F);
    give(&f, MC777_HAND_MAIN, "minecraft:stone", 1);
    const Mc777GmHit hit = make_hit(2, 64, 0, MC777_DIRECTION_UP, 2.5, 65.0, 0.5);
    check(use_on(&f, &hit), "place stone in creative");
    check(mc_world_get_block(f.world, 2, 65, 0) == 1 && held_count(&f, MC777_HAND_MAIN) == 1,
        "creative keeps the item");
    /* the server refuses: block_update puts air back, the ack keeps the server's state */
    /* BlockPos(2, 65, 0).asLong() = (2 << 38) | 65 */
    unsigned char update[9];
    const int64_t pos = mc777_block_pos_as_long((Mc777BlockPos){2, 65, 0});
    for (int i = 0; i < 8; i++) update[i] = (unsigned char)((uint64_t)pos >> (56 - 8 * i));
    update[8] = 0;
    check(mc_local_player_apply_packet(f.player, 8, update, sizeof(update), &error), "block_update air");
    check(mc_world_get_block(f.world, 2, 65, 0) == 1, "predicted state kept until the ack");
    const unsigned char ack[] = {1};
    check(mc_local_player_apply_packet(f.player, 4, ack, sizeof(ack), &error), "ack");
    check(mc_world_get_block(f.world, 2, 65, 0) == MC777_STATE_AIR, "rolled back to air");
    check(!mc_world_is_predicting_block(f.world, 2, 65, 0), "no longer predicted");
    fixture_close(&f);
}

static void test_obstruction_and_modes(void)
{
    Fixture f;
    McError error;
    mc_error_clear(&error);
    check(fixture_open(&f), "fixture");
    check(mc_world_set_block(f.world, 0, 64, 0, 1, &error), "floor");
    set_mode(&f, MC_GAME_MODE_SURVIVAL);
    place_player(&f, 0.5, 65.0, 0.5, 0.0F, 0.0F);
    give(&f, MC777_HAND_MAIN, "minecraft:stone", 2);
    /* the block would be inside the player: InteractionResult.FAIL, packet sent, nothing consumed */
    const Mc777GmHit under = make_hit(0, 64, 0, MC777_DIRECTION_UP, 0.5, 65.0, 0.5);
    check(use_on(&f, &under), "click under the player");
    check(mc_world_get_block(f.world, 0, 65, 0) == MC777_STATE_AIR, "obstructed by the player");
    check(held_count(&f, MC777_HAND_MAIN) == 2, "nothing consumed");
    check(nth_sent(MC777_GM_SB_USE_ITEM_ON, 0U) != NULL, "the packet is still sent");
    /* a spectator does not obstruct (Entity.isSpectator filters it), but cannot place either */
    set_mode(&f, MC_GAME_MODE_SPECTATOR);
    check(use_on(&f, &under), "spectator click");
    check(mc_world_get_block(f.world, 0, 65, 0) == MC777_STATE_AIR, "a spectator does not place");
    /* adventure: no CAN_PLACE_ON predicate, so ItemStack.useOn passes */
    set_mode(&f, MC_GAME_MODE_ADVENTURE);
    place_player(&f, 3.5, 65.0, 3.5, 0.0F, 0.0F);
    check(use_on(&f, &under), "adventure click");
    check(mc_world_get_block(f.world, 0, 65, 0) == MC777_STATE_AIR && held_count(&f, MC777_HAND_MAIN) == 2,
        "adventure does not place");
    /* placing on the side of a block replaces nothing when the neighbour is full */
    set_mode(&f, MC_GAME_MODE_SURVIVAL);
    check(mc_world_set_block(f.world, 0, 65, 0, 1, &error), "block");
    const Mc777GmHit full = make_hit(0, 64, 0, MC777_DIRECTION_UP, 0.5, 65.0, 0.5);
    check(use_on(&f, &full), "click the top of a block under a block");
    check(held_count(&f, MC777_HAND_MAIN) == 2, "the position above is not replaceable: FAIL");
    fixture_close(&f);
}

static void test_use_blocks(void)
{
    Fixture f;
    McError error;
    mc_error_clear(&error);
    check(fixture_open(&f), "fixture");
    set_mode(&f, MC_GAME_MODE_SURVIVAL);
    place_player(&f, 0.5, 65.0, 0.5, 0.0F, 0.0F);
    /* an empty hand on a chest: the client consumes the click and the server opens the menu */
    const int32_t chest = default_state("minecraft:chest");
    check(chest >= 0 && mc_world_set_block(f.world, 2, 65, 0, chest, &error), "chest");
    give(&f, MC777_HAND_MAIN, NULL, 0);
    const Mc777GmHit on_chest = make_hit(2, 65, 0, MC777_DIRECTION_UP, 2.5, 66.0, 0.5);
    check(use_on(&f, &on_chest), "open the chest");
    check(nth_sent(MC777_GM_SB_USE_ITEM_ON, 0U) != NULL && sent_count == 1U, "use_item_on sent");
    check(mc_world_get_block(f.world, 2, 65, 0) == chest, "the chest is unchanged");
    /* sneaking with a block in hand suppresses the chest and places against it */
    give(&f, MC777_HAND_MAIN, "minecraft:stone", 1);
    f.player->local.key_presses.shift = true;
    check(use_on(&f, &on_chest), "sneak place on a chest");
    check(mc_world_get_block(f.world, 2, 66, 0) == 1, "stone placed on top of the chest");
    f.player->local.key_presses.shift = false;
    /* a closed door: both halves open */
    const int32_t lower = mc777_pl_set(default_state("minecraft:oak_door"), MC777_PN_HALF, MC777_PV_LOWER);
    const int32_t upper = mc777_pl_set(default_state("minecraft:oak_door"), MC777_PN_HALF, MC777_PV_UPPER);
    check(lower >= 0 && upper >= 0, "door states");
    check(mc_world_set_block(f.world, 4, 65, 0, lower, &error)
        && mc_world_set_block(f.world, 4, 66, 0, upper, &error), "door");
    give(&f, MC777_HAND_MAIN, NULL, 0);
    const Mc777GmHit on_door = make_hit(4, 65, 0, MC777_DIRECTION_NORTH, 4.5, 65.5, 0.0);
    check(use_on(&f, &on_door), "open the door");
    const int32_t open_lower = mc_world_get_block(f.world, 4, 65, 0);
    const int32_t open_upper = mc_world_get_block(f.world, 4, 66, 0);
    check(mc777_pl_get(open_lower, MC777_PN_OPEN) == MC777_PV_TRUE
        && mc777_pl_get(open_upper, MC777_PN_OPEN) == MC777_PV_TRUE, "both halves are open");
    check(mc_world_is_predicting_block(f.world, 4, 65, 0)
        && mc_world_is_predicting_block(f.world, 4, 66, 0), "both halves wait for the ack");
    /* a stone in hand against the door: the door is not sensitive to the item */
    fixture_close(&f);
}

static void test_refusals(void)
{
    Fixture f;
    McError error;
    mc_error_clear(&error);
    check(fixture_open(&f), "fixture");
    check(mc_world_set_block(f.world, 2, 64, 0, 1, &error), "floor");
    set_mode(&f, MC_GAME_MODE_SURVIVAL);
    place_player(&f, 0.5, 65.0, 0.5, 0.0F, 0.0F);
    const Mc777GmHit hit = make_hit(2, 64, 0, MC777_DIRECTION_UP, 2.5, 65.0, 0.5);
    const char *refused[] = {
        "minecraft:bone_meal", "minecraft:iron_hoe", "minecraft:flint_and_steel", "minecraft:oak_door",
        "minecraft:oak_sign", "minecraft:white_bed", "minecraft:oak_fence", "minecraft:oak_sapling"
    };
    for (size_t i = 0U; i < sizeof(refused) / sizeof(refused[0]); i++) {
        give(&f, MC777_HAND_MAIN, refused[i], 1);
        check(!use_on(&f, &hit) && last_error.code == MC_ERROR_INVALID_STATE, refused[i]);
        check(sent_count == 0U, "no packet before a refusal");
        check(mc_world_get_block(f.world, 2, 65, 0) == MC777_STATE_AIR, "the world is untouched");
    }
    fixture_close(&f);
}

/* ---- O1 oracle: tests/fixtures/world/place.trace (tools/place_oracle) ---- */

#define TRACE_R 2
#define TRACE_SIDE (2 * TRACE_R + 1)
#define TRACE_CELLS (TRACE_SIDE * TRACE_SIDE * TRACE_SIDE)

typedef struct {
    int x, y, z, state;
} Cell;

static float float_from_bits(const char *hex)
{
    uint32_t bits = (uint32_t)strtoul(hex, NULL, 16);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

/* "x,y,z,state" tokens of a before/after line; returns the number parsed */
static size_t parse_cells(const char *line, Cell *cells, size_t capacity)
{
    size_t n = 0U;
    const char *p = strchr(line, ' ');
    while (p != NULL && n < capacity) {
        int used = 0;
        Cell cell;
        if (sscanf(p, " %d,%d,%d,%d%n", &cell.x, &cell.y, &cell.z, &cell.state, &used) != 4) break;
        cells[n++] = cell;
        p += used;
    }
    return n;
}

static void test_oracle_trace(void)
{
    FILE *file = fopen("tests/fixtures/world/place.trace", "r");
    check(file != NULL, "tests/fixtures/world/place.trace is present");
    if (file == NULL) return;
    Fixture f;
    check(fixture_open(&f), "fixture");
    static char line[1 << 17];
    static Cell before[TRACE_CELLS + 8];
    static Cell after[TRACE_CELLS + 8];
    char item[96] = "";
    int count = 0, mode = 0, sneak = 0, offhand = 0;
    double px = 0.0, py = 0.0, pz = 0.0;
    float yaw = 0.0F, pitch = 0.0F;
    int cx = 0, cy = 0, cz = 0, face = 0, inside = 0;
    double hx = 0.0, hy = 0.0, hz = 0.0;
    size_t before_count = 0U, after_count = 0U;
    int expected_left = 0;
    char outcome[24] = "", exception[24] = "";
    int cases = 0, exact = 0, refused = 0, skipped = 0, deep_exact = 0;
    int mismatches = 0;
    int placed = 0;
    while (fgets(line, sizeof(line), file) != NULL) {
        if (strncmp(line, "case ", 5) == 0) {
            int n;
            if (sscanf(line, "case %d %95s %d %d %d %d", &n, item, &count, &mode, &sneak, &offhand) != 6) {
                check(false, "case line");
            }
        } else if (strncmp(line, "player ", 7) == 0) {
            char ybits[16], pbits[16];
            if (sscanf(line, "player %lf %lf %lf %15s %15s", &px, &py, &pz, ybits, pbits) != 5) {
                check(false, "player line");
            }
            yaw = float_from_bits(ybits);
            pitch = float_from_bits(pbits);
        } else if (strncmp(line, "click ", 6) == 0) {
            if (sscanf(line, "click %d %d %d %d %lf %lf %lf %d", &cx, &cy, &cz, &face, &hx, &hy, &hz,
                    &inside) != 8) {
                check(false, "click line");
            }
        } else if (strncmp(line, "before", 6) == 0) {
            before_count = parse_cells(line, before, TRACE_CELLS);
        } else if (strncmp(line, "result ", 7) == 0) {
            if (sscanf(line, "result %23s %d %23s", outcome, &expected_left, exception) != 3) {
                check(false, "result line");
            }
        } else if (strncmp(line, "after", 5) == 0) {
            after_count = parse_cells(line, after, TRACE_CELLS);
            cases++;
            /* ---- replay the case ---- */
            if (strcmp(exception, "-") != 0) {
                skipped++;
                continue;
            }
            const int32_t item_id = mc777_item_by_key(item);
            if (item_id <= 0) {
                check(false, "unknown item in the trace");
                continue;
            }
            /* the cube around the placement position, cleared then filled with `before` */
            const int px0 = cx + mc777_wi_step_x[face];
            const int py0 = cy + mc777_wi_step_y[face];
            const int pz0 = cz + mc777_wi_step_z[face];
            for (int dy = -TRACE_R - 1; dy <= TRACE_R + 1; dy++) {
                for (int dz = -TRACE_R - 1; dz <= TRACE_R + 1; dz++) {
                    for (int dx = -TRACE_R - 1; dx <= TRACE_R + 1; dx++) {
                        (void)mc_world_set_block(f.world, px0 + dx, py0 + dy, pz0 + dz, 0, NULL);
                    }
                }
            }
            for (size_t i = 0U; i < before_count; i++) {
                (void)mc_world_set_block(f.world, before[i].x, before[i].y, before[i].z, before[i].state, NULL);
            }
            f.world->pred_count = 0U;
            f.world->predicting = false;
            mc_world_set_prediction_sequence(f.world, 0);
            set_mode(&f, mode);
            place_player(&f, px, py, pz, yaw, pitch);
            f.player->local.key_presses.shift = sneak != 0;
            give(&f, MC777_HAND_MAIN, NULL, 0);
            give(&f, MC777_HAND_OFF, NULL, 0);
            const int32_t hand = offhand != 0 ? MC777_HAND_OFF : MC777_HAND_MAIN;
            give(&f, hand, item, count);
            const Mc777GmHit hit = make_hit(cx, cy, cz, face, hx, hy, hz);
            Mc777GmHit with_inside = hit;
            with_inside.inside = inside != 0;
            const bool ok = use_on(&f, &with_inside);
            if (!ok) {
                if (last_error.code != MC_ERROR_INVALID_STATE || sent_count != 0U) {
                    fprintf(stderr, "case %d %s: refusal with code %d and %zu packets\n", cases - 1, item,
                        (int)last_error.code, sent_count);
                    check(false, "a refusal is MC_ERROR_INVALID_STATE before any packet");
                }
                refused++;
                if (getenv("MC_PLACE_VERBOSE") != NULL) fprintf(stderr, "refused %s\n", item);
                continue;
            }
            /* expected world: before, patched by after */
            bool same = true;
            for (int dy = -TRACE_R; dy <= TRACE_R && same; dy++) {
                for (int dz = -TRACE_R; dz <= TRACE_R && same; dz++) {
                    for (int dx = -TRACE_R; dx <= TRACE_R && same; dx++) {
                        const int x = px0 + dx, y = py0 + dy, z = pz0 + dz;
                        int expected = 0;
                        for (size_t i = 0U; i < before_count; i++) {
                            if (before[i].x == x && before[i].y == y && before[i].z == z) expected = before[i].state;
                        }
                        for (size_t i = 0U; i < after_count; i++) {
                            if (after[i].x == x && after[i].y == y && after[i].z == z) expected = after[i].state;
                        }
                        const int32_t actual = mc_world_get_block(f.world, x, y, z);
                        if (actual != expected) {
                            if (mismatches < 12) {
                                fprintf(stderr, "case %d %s face %d mode %d sneak %d: cell %d,%d,%d is %d, oracle %d\n",
                                    cases - 1, item, face, mode, sneak, x, y, z, (int)actual, expected);
                            }
                            same = false;
                        }
                    }
                }
            }
            const int32_t left = held_count(&f, hand);
            /* a PASS goes on to Item.use (a snowball is thrown): the oracle does not model that part */
            if (same && left != expected_left && nth_sent(MC777_INV_SB_USE_ITEM, 0U) == NULL) {
                if (mismatches < 12) {
                    fprintf(stderr, "case %d %s: %d items left, oracle %d\n", cases - 1, item, left, expected_left);
                }
                same = false;
            }
            if (same && nth_sent(MC777_GM_SB_USE_ITEM_ON, 0U) == NULL && strcmp(outcome, "fail") != 0) {
                /* the only case without a packet is the clicked block outside the border: not in the trace */
                same = false;
            }
            if (same) {
                exact++;
                if (strcmp(outcome, "success") == 0 && after_count > 0U) placed++;
                if (strcmp(item, "minecraft:oak_stairs") == 0 || strcmp(item, "minecraft:torch") == 0) deep_exact++;
            } else {
                mismatches++;
            }
        }
    }
    fclose(file);
    fixture_close(&f);
    printf("medium place oracle: %d cases, %d exact, %d refused as not modelled, %d skipped (exception), %d mismatches, %d placements\n",
        cases, exact, refused, skipped, mismatches, placed);
    check(cases >= 100, "the trace has cases");
    check(mismatches == 0, "every modelled case equals the oracle");
    check(exact * 2 >= cases - skipped, "at least half of the recorded cases are modelled");
    check(placed >= 100 && deep_exact >= 10, "placements are exercised");
}

int main(void)
{
    test_tables();
    test_place_stone();
    test_rollback();
    test_obstruction_and_modes();
    test_use_blocks();
    test_refusals();
    test_oracle_trace();
    if (failures != 0) {
        fprintf(stderr, "medium place: %d of %d checks failed\n", failures, checks);
        return 1;
    }
    printf("medium place: %d checks passed\n", checks);
    return 0;
}

#endif
