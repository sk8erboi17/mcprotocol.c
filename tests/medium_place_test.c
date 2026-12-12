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
    const int32_t swings = mc_local_player_swing_count(f.player);
    check(use_on(&f, &hit), "place stone");
    check(mc_world_get_block(f.world, 2, 65, 0) == 1, "stone is placed");
    /* BlockItem.place is InteractionResult.SUCCESS: Minecraft.startUseItem swings the hand */
    check(mc_local_player_swing_count(f.player) == swings + 1, "the placing hand swings");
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
    const int32_t swings = mc_local_player_swing_count(f.player);
    check(use_on(&f, &under), "click under the player");
    check(mc_local_player_swing_count(f.player) == swings, "a failed placement does not swing");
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
        "minecraft:oak_sign", "minecraft:white_bed", "minecraft:oak_fence_gate", "minecraft:redstone"
    };
    for (size_t i = 0U; i < sizeof(refused) / sizeof(refused[0]); i++) {
        give(&f, MC777_HAND_MAIN, refused[i], 1);
        check(!use_on(&f, &hit) && last_error.code == MC_ERROR_INVALID_STATE, refused[i]);
        check(sent_count == 0U, "no packet before a refusal");
        check(mc_world_get_block(f.world, 2, 65, 0) == MC777_STATE_AIR, "the world is untouched");
    }
    fixture_close(&f);
}

/* a block_update packet for one position and state */
static bool block_update(Fixture *f, int32_t x, int32_t y, int32_t z, int32_t state)
{
    McError error;
    mc_error_clear(&error);
    McPacket packet;
    unsigned char storage[16];
    mc_packet_init(&packet, storage, sizeof(storage));
    return mc_packet_i64(&packet, mc777_block_pos_as_long((Mc777BlockPos){x, y, z}))
        && mc_packet_varint(&packet, state)
        && mc_local_player_apply_packet(f->player, 8, storage, packet.length, &error);
}

static bool side_is(const Fixture *f, int32_t x, int32_t y, int32_t z, int32_t name, int32_t value)
{
    return mc777_pl_get(mc_world_get_block(f->world, x, y, z), name) == value;
}

/* fences, bars and walls: the placed state reads the neighbours, and the neighbours that connect
 * to the new block change with it (Level.setBlock's updateNeighbourShapes on a client level) */
static void test_connecting_blocks(void)
{
    Fixture f;
    McError error;
    mc_error_clear(&error);
    check(fixture_open(&f), "fixture");
    check(mc777_pl_connect_self_check(),
        "the connection rule answers as Mojang's updateShape did for every state and side");
    for (int x = -3; x <= 6; x++) {
        for (int z = -4; z <= 3; z++) {
            check(mc_world_set_block(f.world, x, 64, z, 1, &error), "floor");
        }
    }
    set_mode(&f, MC_GAME_MODE_SURVIVAL);
    place_player(&f, 0.5, 65.0, 0.5, 0.0F, 0.0F);

    /* a fence with stone to its east and south */
    check(mc_world_set_block(f.world, 3, 65, 0, 1, &error)
        && mc_world_set_block(f.world, 2, 65, 1, 1, &error), "stone beside the fence");
    give(&f, MC777_HAND_MAIN, "minecraft:oak_fence", 4);
    const Mc777GmHit first = make_hit(2, 64, 0, MC777_DIRECTION_UP, 2.5, 65.0, 0.5);
    check(use_on(&f, &first), "place a fence");
    const int32_t fence = mc_world_get_block(f.world, 2, 65, 0);
    check(mc777_pl_family(fence) == (int32_t)MC777_PL_FAM_FENCE, "the fence is placed");
    check(side_is(&f, 2, 65, 0, MC777_PN_EAST, MC777_PV_TRUE)
        && side_is(&f, 2, 65, 0, MC777_PN_SOUTH, MC777_PV_TRUE)
        && side_is(&f, 2, 65, 0, MC777_PN_NORTH, MC777_PV_FALSE)
        && side_is(&f, 2, 65, 0, MC777_PN_WEST, MC777_PV_FALSE)
        && side_is(&f, 2, 65, 0, MC777_PN_WATERLOGGED, MC777_PV_FALSE),
        "the fence connects to the blocks beside it and to nothing else");
    check(held_count(&f, MC777_HAND_MAIN) == 3 && sent_count == 1U, "one fence, one packet");
    /* the server agrees */
    check(block_update(&f, 2, 65, 0, fence), "block_update fence");
    const unsigned char ack_one[] = {1};
    check(mc_local_player_apply_packet(f.player, 4, ack_one, sizeof(ack_one), &error), "ack");

    /* a second fence to its west: it connects east, and the first one grows a west side */
    const Mc777GmHit second = make_hit(1, 64, 0, MC777_DIRECTION_UP, 1.5, 65.0, 0.5);
    check(use_on(&f, &second), "place a fence beside a fence");
    const int32_t fence_two = mc_world_get_block(f.world, 1, 65, 0);
    const int32_t fence_one = mc_world_get_block(f.world, 2, 65, 0);
    check(side_is(&f, 1, 65, 0, MC777_PN_EAST, MC777_PV_TRUE)
        && side_is(&f, 1, 65, 0, MC777_PN_WEST, MC777_PV_FALSE), "the new fence connects to the old one");
    check(fence_one != fence && side_is(&f, 2, 65, 0, MC777_PN_WEST, MC777_PV_TRUE)
        && side_is(&f, 2, 65, 0, MC777_PN_EAST, MC777_PV_TRUE), "the old fence connects to the new one");
    check(mc_world_is_predicting_block(f.world, 1, 65, 0)
        && mc_world_is_predicting_block(f.world, 2, 65, 0), "both changes wait for the ack");
    check(sent_count == 1U && held_count(&f, MC777_HAND_MAIN) == 2, "still one packet and one item");
    /* the server refuses: nothing comes but the ack, and both blocks go back */
    const unsigned char ack_two[] = {2};
    check(mc_local_player_apply_packet(f.player, 4, ack_two, sizeof(ack_two), &error), "ack");
    check(mc_world_get_block(f.world, 1, 65, 0) == MC777_STATE_AIR
        && mc_world_get_block(f.world, 2, 65, 0) == fence, "the refused placement and its neighbour are rolled back");
    (void)fence_two;

    /* a wall between two blocks: low sides north and south, no post */
    check(mc_world_set_block(f.world, 2, 65, -3, 1, &error)
        && mc_world_set_block(f.world, 2, 65, -1, 1, &error), "stone north and south of the wall");
    give(&f, MC777_HAND_MAIN, "minecraft:cobblestone_wall", 2);
    const Mc777GmHit wall_hit = make_hit(2, 64, -2, MC777_DIRECTION_UP, 2.5, 65.0, -1.5);
    check(use_on(&f, &wall_hit), "place a wall");
    check(mc777_pl_family(mc_world_get_block(f.world, 2, 65, -2)) == (int32_t)MC777_PL_FAM_WALL
        && side_is(&f, 2, 65, -2, MC777_PN_NORTH, MC777_PV_LOW)
        && side_is(&f, 2, 65, -2, MC777_PN_SOUTH, MC777_PV_LOW)
        && side_is(&f, 2, 65, -2, MC777_PN_EAST, MC777_PV_NONE)
        && side_is(&f, 2, 65, -2, MC777_PN_WEST, MC777_PV_NONE)
        && side_is(&f, 2, 65, -2, MC777_PN_UP, MC777_PV_FALSE), "a straight wall has low sides and no post");
    /* a block on top of it: the sides it covers become tall */
    give(&f, MC777_HAND_MAIN, "minecraft:stone", 2);
    const Mc777GmHit on_wall = make_hit(2, 65, -2, MC777_DIRECTION_UP, 2.5, 66.0, -1.5);
    check(use_on(&f, &on_wall), "place stone on the wall");
    check(mc_world_get_block(f.world, 2, 66, -2) == 1
        && side_is(&f, 2, 65, -2, MC777_PN_NORTH, MC777_PV_TALL)
        && side_is(&f, 2, 65, -2, MC777_PN_SOUTH, MC777_PV_TALL)
        && side_is(&f, 2, 65, -2, MC777_PN_UP, MC777_PV_FALSE), "the wall under a block has tall sides");

    /* bars beside a wall and a block */
    check(mc_world_set_block(f.world, 5, 65, 2, 1, &error), "stone east of the bars");
    give(&f, MC777_HAND_MAIN, "minecraft:iron_bars", 1);
    const Mc777GmHit bars_hit = make_hit(4, 64, 2, MC777_DIRECTION_UP, 4.5, 65.0, 2.5);
    check(use_on(&f, &bars_hit), "place bars");
    check(mc777_pl_family(mc_world_get_block(f.world, 4, 65, 2)) == (int32_t)MC777_PL_FAM_BARS
        && side_is(&f, 4, 65, 2, MC777_PN_EAST, MC777_PV_TRUE)
        && side_is(&f, 4, 65, 2, MC777_PN_WEST, MC777_PV_FALSE), "the bars attach to the block");
    fixture_close(&f);
}

/* Two fences side by side that are not connected: a state a server can send (a plugin, the debug
 * stick). A block beside the first makes it connect to the block; the second then connects to the
 * first, and the first, changed once already, to the second. Level.setBlock goes on from the states
 * it has just set, so the first fence changes twice and ends with both sides. */
static void test_neighbours_changing_twice(void)
{
    Fixture f;
    McError error;
    mc_error_clear(&error);
    check(fixture_open(&f), "fixture");
    for (int x = -3; x <= 6; x++) {
        for (int z = -2; z <= 2; z++) {
            check(mc_world_set_block(f.world, x, 64, z, 1, &error), "floor");
        }
    }
    set_mode(&f, MC_GAME_MODE_SURVIVAL);
    place_player(&f, 0.5, 65.0, 2.5, 0.0F, 0.0F);
    const int32_t loose = default_state("minecraft:oak_fence");
    check(loose > 0 && mc777_pl_get(loose, MC777_PN_EAST) == MC777_PV_FALSE
        && mc777_pl_get(loose, MC777_PN_WEST) == MC777_PV_FALSE, "a fence without sides");
    check(mc_world_set_block(f.world, 2, 65, 0, loose, &error)
        && mc_world_set_block(f.world, 1, 65, 0, loose, &error), "two fences that do not connect");
    give(&f, MC777_HAND_MAIN, "minecraft:stone", 1);
    const Mc777GmHit hit = make_hit(3, 64, 0, MC777_DIRECTION_UP, 3.5, 65.0, 0.5);
    check(use_on(&f, &hit), "place stone beside the first fence");
    check(mc_world_get_block(f.world, 3, 65, 0) == 1, "the stone is placed");
    check(side_is(&f, 2, 65, 0, MC777_PN_EAST, MC777_PV_TRUE)
        && side_is(&f, 2, 65, 0, MC777_PN_WEST, MC777_PV_TRUE), "the first fence connects to the stone and to the second fence");
    check(side_is(&f, 1, 65, 0, MC777_PN_EAST, MC777_PV_TRUE)
        && side_is(&f, 1, 65, 0, MC777_PN_WEST, MC777_PV_FALSE), "the second fence connects to the first");
    check(mc_world_is_predicting_block(f.world, 3, 65, 0) && mc_world_is_predicting_block(f.world, 2, 65, 0)
        && mc_world_is_predicting_block(f.world, 1, 65, 0), "the three blocks wait for the ack");
    /* the server refuses: all three go back to what the server had */
    const unsigned char ack[] = {1};
    check(mc_local_player_apply_packet(f.player, 4, ack, sizeof(ack), &error), "ack");
    check(mc_world_get_block(f.world, 3, 65, 0) == MC777_STATE_AIR
        && mc_world_get_block(f.world, 2, 65, 0) == loose
        && mc_world_get_block(f.world, 1, 65, 0) == loose, "the refused placement leaves the fences as the server had them");
    fixture_close(&f);
}

/* Stairs and fence gates are neighbours that change with a placement: a stair turns into a corner
 * when a stair across it is placed where it faces (StairBlock.updateShape, getStairsShape), a gate
 * lowers when a wall is placed on the axis it spans (FenceGateBlock.updateShape, IN_WALL). */
static void test_stairs_and_gates_beside(void)
{
    Fixture f;
    McError error;
    mc_error_clear(&error);
    check(fixture_open(&f), "fixture");
    for (int x = -3; x <= 6; x++) {
        for (int z = -4; z <= 4; z++) {
            check(mc_world_set_block(f.world, x, 64, z, 1, &error), "floor");
        }
    }
    set_mode(&f, MC_GAME_MODE_SURVIVAL);
    /* yaw 0: the player looks south, the stairs it places face south */
    place_player(&f, 0.5, 65.0, -2.5, 0.0F, 0.0F);
    const int32_t stairs = default_state("minecraft:oak_stairs");
    const int32_t east = mc777_pl_set(stairs, MC777_PN_FACING, MC777_PV_EAST);
    check(stairs > 0 && east > 0 && mc777_pl_get(east, MC777_PN_SHAPE) == MC777_PV_STRAIGHT
        && mc777_pl_get(east, MC777_PN_HALF) == MC777_PV_BOTTOM, "a straight stair facing east");
    check(mc_world_set_block(f.world, 2, 65, 0, east, &error), "the stair that is there");
    give(&f, MC777_HAND_MAIN, "minecraft:oak_stairs", 2);
    /* a block under the stair's neighbour first: nothing beside the stair changes */
    const Mc777GmHit behind = make_hit(3, 64, 0, MC777_DIRECTION_UP, 3.5, 65.0, 0.5);
    check(use_on(&f, &behind), "place a stair where the first one faces");
    const int32_t placed = mc_world_get_block(f.world, 3, 65, 0);
    check(mc777_pl_is_stairs(placed) && mc777_pl_get(placed, MC777_PN_FACING) == MC777_PV_SOUTH
        && mc777_pl_get(placed, MC777_PN_SHAPE) == MC777_PV_STRAIGHT, "the new stair faces south and is straight");
    /* behindFacing (south) is not east.getCounterClockWise() (north): OUTER_RIGHT */
    check(mc_world_get_block(f.world, 2, 65, 0) == mc777_pl_set(east, MC777_PN_SHAPE, MC777_PV_OUTER_RIGHT),
        "the first stair turns into an outer corner");
    check(mc_world_is_predicting_block(f.world, 3, 65, 0) && mc_world_is_predicting_block(f.world, 2, 65, 0),
        "both wait for the ack");
    /* the server refuses: both go back */
    const unsigned char ack[] = {1};
    check(mc_local_player_apply_packet(f.player, 4, ack, sizeof(ack), &error), "ack");
    check(mc_world_get_block(f.world, 3, 65, 0) == MC777_STATE_AIR && mc_world_get_block(f.world, 2, 65, 0) == east,
        "the refused stair leaves the first one straight");
    /* a stair of the other half does not make a corner; a block over or under a stair changes nothing */
    const int32_t top = mc777_pl_set(east, MC777_PN_HALF, MC777_PV_TOP);
    check(top > 0 && mc_world_set_block(f.world, 2, 65, 0, top, &error), "the same stair, upside down");
    check(use_on(&f, &behind), "a bottom stair where a top stair faces");
    check(mc777_pl_is_stairs(mc_world_get_block(f.world, 3, 65, 0)) && mc_world_get_block(f.world, 2, 65, 0) == top,
        "stairs of different halves stay straight");
    check(!mc_world_is_predicting_block(f.world, 2, 65, 0), "and only the placed one is predicted");
    give(&f, MC777_HAND_MAIN, "minecraft:stone", 4);
    const Mc777GmHit over = make_hit(3, 65, 0, MC777_DIRECTION_UP, 3.5, 66.0, 0.5);
    check(use_on(&f, &over) && mc_world_get_block(f.world, 3, 66, 0) == 1
        && mc777_pl_get(mc_world_get_block(f.world, 3, 65, 0), MC777_PN_SHAPE) == MC777_PV_STRAIGHT
        && !mc_world_is_predicting_block(f.world, 2, 65, 0), "a block over a stair does not change it");

    /* a gate facing north spans west-east: a wall to its east lowers it */
    const int32_t gate = default_state("minecraft:oak_fence_gate");
    check(gate > 0 && mc777_pl_get(gate, MC777_PN_FACING) == MC777_PV_NORTH
        && mc777_pl_get(gate, MC777_PN_IN_WALL) == MC777_PV_FALSE, "a gate facing north, not in a wall");
    check(mc_world_set_block(f.world, 2, 65, 2, gate, &error), "the gate");
    give(&f, MC777_HAND_MAIN, "minecraft:cobblestone_wall", 4);
    const Mc777GmHit gate_east = make_hit(3, 64, 2, MC777_DIRECTION_UP, 3.5, 65.0, 2.5);
    check(use_on(&f, &gate_east), "place a wall east of the gate");
    check(mc777_pl_family(mc_world_get_block(f.world, 3, 65, 2)) == MC777_PL_FAM_WALL
        && mc777_pl_get(mc_world_get_block(f.world, 3, 65, 2), MC777_PN_WEST) != MC777_PV_NONE,
        "the wall connects to the gate");
    check(mc_world_get_block(f.world, 2, 65, 2) == mc777_pl_set(gate, MC777_PN_IN_WALL, MC777_PV_TRUE)
        && mc_world_is_predicting_block(f.world, 2, 65, 2), "the gate is in a wall now");
    /* stone on the gate's other side: the wall on the first side still counts */
    give(&f, MC777_HAND_MAIN, "minecraft:stone", 4);
    const Mc777GmHit gate_west = make_hit(1, 64, 2, MC777_DIRECTION_UP, 1.5, 65.0, 2.5);
    check(use_on(&f, &gate_west) && mc_world_get_block(f.world, 1, 65, 2) == 1, "stone west of the gate");
    check(mc777_pl_get(mc_world_get_block(f.world, 2, 65, 2), MC777_PN_IN_WALL) == MC777_PV_TRUE,
        "the gate stays in the wall");
    /* a wall in front of a gate is not on its axis */
    check(mc_world_set_block(f.world, 2, 65, -3, gate, &error), "a second gate");
    give(&f, MC777_HAND_MAIN, "minecraft:cobblestone_wall", 4);
    const Mc777GmHit gate_front = make_hit(2, 64, -2, MC777_DIRECTION_UP, 2.5, 65.0, -1.5);
    check(use_on(&f, &gate_front) && mc777_pl_family(mc_world_get_block(f.world, 2, 65, -2)) == MC777_PL_FAM_WALL,
        "a wall south of the second gate");
    check(mc_world_get_block(f.world, 2, 65, -3) == gate && !mc_world_is_predicting_block(f.world, 2, 65, -3),
        "a wall in front of a gate leaves it as it is");
    fixture_close(&f);
}

static size_t count_sent(int32_t packet_id)
{
    size_t count = 0U;
    for (size_t i = 0U; i < sent_count && i < sizeof(sent) / sizeof(sent[0]); i++) {
        if (sent[i].id == packet_id) count++;
    }
    return count;
}

/* one client tick, the player looking straight down, the attack key held or not
 * (Minecraft.startAttack / continueAttack) */
static bool tick_down(Fixture *f, bool attack)
{
    McPlayerInput input;
    memset(&input, 0, sizeof(input));
    mc_error_clear(&last_error);
    sent_count = 0U;
    input.pitch = 90.0F;
    input.attack = attack;
    return mc_local_player_tick(f->player, &input, capture, NULL, &last_error);
}

/* a creative player on the block at (2,65,0) with what is around it */
static bool break_fixture(Fixture *f)
{
    McError error;
    mc_error_clear(&error);
    if (!fixture_open(f)) return false;
    for (int x = -1; x <= 5; x++) {
        for (int z = -3; z <= 3; z++) {
            if (!mc_world_set_block(f->world, x, 64, z, 1, &error)) return false;
        }
    }
    set_mode(f, MC_GAME_MODE_CREATIVE);
    place_player(f, 2.5, 66.0, 0.75, 0.0F, 90.0F);
    return true;
}

/* MultiPlayerGameMode.destroyBlock: Level.setBlock(pos, fluid, 11) runs updateNeighbourShapes on
 * the client level too, so the fences, panes, walls, stairs and gates beside a broken block take
 * their new shape in the same prediction and go back with it */
static void test_break_with_neighbours(void)
{
    Fixture f;
    McError error;
    mc_error_clear(&error);
    const int32_t fence = default_state("minecraft:oak_fence");
    const int32_t pane = default_state("minecraft:glass_pane");
    const int32_t wall = default_state("minecraft:cobblestone_wall");
    const int32_t fence_east = mc777_pl_set(fence, MC777_PN_EAST, MC777_PV_TRUE);
    const int32_t fence_west = mc777_pl_set(fence, MC777_PN_WEST, MC777_PV_TRUE);
    const int32_t pane_south = mc777_pl_set(pane, MC777_PN_SOUTH, MC777_PV_TRUE);
    const int32_t wall_north = mc777_pl_set(wall, MC777_PN_NORTH, MC777_PV_LOW);
    check(fence > 0 && pane > 0 && wall > 0 && fence_east > 0 && fence_west > 0 && pane_south > 0 && wall_north > 0
        && fence_east != fence && fence_west != fence && pane_south != pane && wall_north != wall, "the states");
    const unsigned char ack_one[] = {1};
    for (int pass = 0; pass < 2; pass++) {
        check(break_fixture(&f), "fixture");
        check(mc_world_set_block(f.world, 2, 65, 0, 1, &error)
            && mc_world_set_block(f.world, 1, 65, 0, fence_east, &error)
            && mc_world_set_block(f.world, 3, 65, 0, fence_west, &error)
            && mc_world_set_block(f.world, 2, 65, -1, pane_south, &error)
            && mc_world_set_block(f.world, 2, 65, 1, wall_north, &error), "stone with a fence, a pane and a wall on it");
        check(tick_down(&f, true), "attack");
        check(count_sent(MC777_WI_SB_PLAYER_ACTION) == 1U, "the break is sent once");
        check(mc_world_get_block(f.world, 2, 65, 0) == MC777_STATE_AIR, "the stone is broken at once");
        check(mc_world_get_block(f.world, 1, 65, 0) == fence && mc_world_get_block(f.world, 3, 65, 0) == fence,
            "the fences let go");
        check(mc_world_get_block(f.world, 2, 65, -1) == pane && mc_world_get_block(f.world, 2, 65, 1) == wall,
            "the pane and the wall let go");
        check(mc_world_is_predicting_block(f.world, 2, 65, 0) && mc_world_is_predicting_block(f.world, 1, 65, 0)
            && mc_world_is_predicting_block(f.world, 3, 65, 0) && mc_world_is_predicting_block(f.world, 2, 65, -1)
            && mc_world_is_predicting_block(f.world, 2, 65, 1), "all five wait for the ack");
        /* the level's order: the block, then west, east, north, south (BlockBehaviour.UPDATE_SHAPE_ORDER) */
        static const int order[5][2] = {{2, 0}, {1, 0}, {3, 0}, {2, -1}, {2, 1}};
        bool in_order = f.world->pred_count == 5U;
        for (size_t i = 0U; in_order && i < 5U; i++) {
            in_order = f.world->pred[i].pos.x == order[i][0] && f.world->pred[i].pos.y == 65
                && f.world->pred[i].pos.z == order[i][1];
        }
        check(in_order, "five changes in the level's order");
        if (pass == 0) {
            /* the server refuses: the ack alone puts everything back */
            check(mc_local_player_apply_packet(f.player, 4, ack_one, sizeof(ack_one), &error), "ack");
            check(mc_world_get_block(f.world, 2, 65, 0) == 1 && mc_world_get_block(f.world, 1, 65, 0) == fence_east
                && mc_world_get_block(f.world, 3, 65, 0) == fence_west
                && mc_world_get_block(f.world, 2, 65, -1) == pane_south
                && mc_world_get_block(f.world, 2, 65, 1) == wall_north, "a refused break puts the neighbours back too");
        } else {
            /* the server agrees: its updates and the ack leave what was predicted */
            check(block_update(&f, 2, 65, 0, MC777_STATE_AIR) && block_update(&f, 1, 65, 0, fence)
                && block_update(&f, 3, 65, 0, fence) && block_update(&f, 2, 65, -1, pane)
                && block_update(&f, 2, 65, 1, wall), "the server's updates");
            check(mc_local_player_apply_packet(f.player, 4, ack_one, sizeof(ack_one), &error), "ack");
            check(mc_world_get_block(f.world, 2, 65, 0) == MC777_STATE_AIR && mc_world_get_block(f.world, 1, 65, 0) == fence
                && mc_world_get_block(f.world, 3, 65, 0) == fence && mc_world_get_block(f.world, 2, 65, -1) == pane
                && mc_world_get_block(f.world, 2, 65, 1) == wall, "a confirmed break stays");
        }
        check(f.world->pred_count == 0U, "nothing is predicted after the ack");
        fixture_close(&f);
    }

    /* a stair that made a corner with the broken stair is straight again; a gate between a broken
     * wall and nothing is out of the wall */
    const int32_t stairs = default_state("minecraft:oak_stairs");
    const int32_t east = mc777_pl_set(stairs, MC777_PN_FACING, MC777_PV_EAST);
    const int32_t corner = mc777_pl_set(east, MC777_PN_SHAPE, MC777_PV_OUTER_RIGHT);
    const int32_t south = mc777_pl_set(stairs, MC777_PN_FACING, MC777_PV_SOUTH);
    check(break_fixture(&f), "fixture");
    check(east > 0 && corner > 0 && south > 0 && mc_world_set_block(f.world, 1, 65, 0, corner, &error)
        && mc_world_set_block(f.world, 2, 65, 0, south, &error), "two stairs in a corner");
    check(tick_down(&f, true) && mc_world_get_block(f.world, 2, 65, 0) == MC777_STATE_AIR
        && mc_world_get_block(f.world, 1, 65, 0) == east && f.world->pred_count == 2U,
        "the stair beside a broken stair is straight again");
    check(mc_local_player_apply_packet(f.player, 4, ack_one, sizeof(ack_one), &error)
        && mc_world_get_block(f.world, 2, 65, 0) == south && mc_world_get_block(f.world, 1, 65, 0) == corner,
        "and a corner again when the break is refused");
    fixture_close(&f);

    const int32_t gate = default_state("minecraft:oak_fence_gate");
    const int32_t gate_in_wall = mc777_pl_set(gate, MC777_PN_IN_WALL, MC777_PV_TRUE);
    check(break_fixture(&f), "fixture");
    /* the gate faces north and spans west-east: the wall under the player is on its east side */
    check(gate > 0 && gate_in_wall > 0 && mc_world_set_block(f.world, 1, 65, 0, gate_in_wall, &error)
        && mc_world_set_block(f.world, 2, 65, 0, mc777_pl_set(wall, MC777_PN_WEST, MC777_PV_LOW), &error),
        "a gate in a wall");
    place_player(&f, 2.5, 66.5, 0.5, 0.0F, 90.0F);
    check(tick_down(&f, true) && mc_world_get_block(f.world, 2, 65, 0) == MC777_STATE_AIR
        && mc_world_get_block(f.world, 1, 65, 0) == gate && f.world->pred_count == 2U,
        "a gate beside a broken wall is out of the wall");
    fixture_close(&f);
    check(break_fixture(&f), "fixture");
    check(mc_world_set_block(f.world, 1, 65, 0, gate_in_wall, &error)
        && mc_world_set_block(f.world, 2, 65, 0, mc777_pl_set(wall, MC777_PN_WEST, MC777_PV_LOW), &error)
        && mc_world_set_block(f.world, 0, 65, 0, mc777_pl_set(wall, MC777_PN_EAST, MC777_PV_LOW), &error),
        "a gate between two walls");
    place_player(&f, 2.5, 66.5, 0.5, 0.0F, 90.0F);
    check(tick_down(&f, true) && mc_world_get_block(f.world, 2, 65, 0) == MC777_STATE_AIR
        && mc_world_get_block(f.world, 1, 65, 0) == gate_in_wall && f.world->pred_count == 1U,
        "the wall on the other side keeps the gate in the wall");
    fixture_close(&f);

    /* a torch on the broken block: Block.updateOrDestroy leaves a block that would turn into air
     * alone on a client, so the torch stays until the server's update removes it; the fence on the
     * other side lets go in the prediction */
    int32_t wall_torch = -1;
    for (int32_t id = 1; id < 32000 && wall_torch < 0; id++) {
        const char *name = mc777_block_name(id);
        if (name != NULL && strcmp(name, "minecraft:wall_torch") == 0
            && mc777_pl_get(id, MC777_PN_FACING) == MC777_PV_WEST) {
            wall_torch = id;
        }
    }
    check(break_fixture(&f), "fixture");
    check(wall_torch > 0 && mc_world_set_block(f.world, 2, 65, 0, 1, &error)
        && mc_world_set_block(f.world, 1, 65, 0, wall_torch, &error)
        && mc_world_set_block(f.world, 3, 65, 0, fence_west, &error), "stone with a torch and a fence on it");
    check(tick_down(&f, true) && count_sent(MC777_WI_SB_PLAYER_ACTION) == 1U, "attack");
    check(mc_world_get_block(f.world, 2, 65, 0) == MC777_STATE_AIR && mc_world_get_block(f.world, 1, 65, 0) == wall_torch
        && mc_world_get_block(f.world, 3, 65, 0) == fence && f.world->pred_count == 2U,
        "the torch stays for the server to remove, the fence lets go");
    check(block_update(&f, 2, 65, 0, MC777_STATE_AIR) && block_update(&f, 1, 65, 0, MC777_STATE_AIR)
        && block_update(&f, 3, 65, 0, fence)
        && mc_local_player_apply_packet(f.player, 4, ack_one, sizeof(ack_one), &error), "the server's updates and ack");
    check(mc_world_get_block(f.world, 2, 65, 0) == MC777_STATE_AIR && mc_world_get_block(f.world, 1, 65, 0) == MC777_STATE_AIR
        && mc_world_get_block(f.world, 3, 65, 0) == fence && f.world->pred_count == 0U, "the server removes the torch");
    fixture_close(&f);

    /* a neighbour that may do something this engine does not model (redstone wire beside the
     * block): the break is sent, nothing is predicted -- the fence neither -- and the server's
     * updates apply */
    const int32_t wire = default_state("minecraft:redstone");
    check(break_fixture(&f), "fixture");
    check(wire > 0 && mc_world_set_block(f.world, 2, 65, 0, 1, &error)
        && mc_world_set_block(f.world, 1, 65, 0, wire, &error)
        && mc_world_set_block(f.world, 3, 65, 0, fence_west, &error), "stone with redstone wire and a fence beside it");
    check(tick_down(&f, true), "attack");
    check(count_sent(MC777_WI_SB_PLAYER_ACTION) == 1U, "the break is sent");
    check(mc_world_get_block(f.world, 2, 65, 0) == 1 && mc_world_get_block(f.world, 1, 65, 0) == wire
        && mc_world_get_block(f.world, 3, 65, 0) == fence_west && f.world->pred_count == 0U,
        "nothing is predicted, the fence included");
    check(block_update(&f, 2, 65, 0, MC777_STATE_AIR) && block_update(&f, 3, 65, 0, fence)
        && mc_local_player_apply_packet(f.player, 4, ack_one, sizeof(ack_one), &error), "the server's updates and ack");
    check(mc_world_get_block(f.world, 2, 65, 0) == MC777_STATE_AIR && mc_world_get_block(f.world, 1, 65, 0) == wire
        && mc_world_get_block(f.world, 3, 65, 0) == fence, "the server's updates apply");
    fixture_close(&f);

    /* redstone wire reaches the wires diagonally over and under it: left to the server */
    check(break_fixture(&f), "fixture");
    check(mc_world_set_block(f.world, 2, 65, 0, wire, &error), "redstone wire");
    place_player(&f, 2.5, 65.0625, 0.5, 0.0F, 90.0F);
    check(tick_down(&f, true) && count_sent(MC777_WI_SB_PLAYER_ACTION) == 1U
        && mc_world_get_block(f.world, 2, 65, 0) == wire && f.world->pred_count == 0U,
        "broken redstone wire is sent and not predicted");
    fixture_close(&f);

    /* the cascade's own contract: a state that reaches indirect neighbours, replaced or replacing,
     * is not modelled */
    int32_t count = 0;
    Mc777BlockPos positions[MC777_PL_MAX_CHANGES];
    int32_t states[MC777_PL_MAX_CHANGES];
    check(break_fixture(&f), "fixture");
    check(mc_world_set_block(f.world, 2, 65, 0, 1, &error) && mc_world_set_block(f.world, 4, 65, 0, wire, &error),
        "stone, and wire away from it");
    check(mc777_pl_replace_changes(f.inventory, (Mc777BlockPos){2, 65, 0}, MC777_STATE_AIR, &count, positions, states)
        && count == 1 && positions[0].x == 2 && positions[0].y == 65 && positions[0].z == 0
        && states[0] == MC777_STATE_AIR, "stone replaced by air is one change");
    check(!mc777_pl_replace_changes(f.inventory, (Mc777BlockPos){2, 65, 0}, wire, &count, positions, states),
        "wire as the new state is not modelled");
    check(!mc777_pl_replace_changes(f.inventory, (Mc777BlockPos){4, 65, 0}, MC777_STATE_AIR, &count, positions, states),
        "wire as the replaced state is not modelled");
    fixture_close(&f);

    /* Level.setBlock of the state that is there already returns false before anything else: a
     * water block "broken" into its own fluid changes nothing, a stale neighbour included */
    const int32_t water = 89;
    check(break_fixture(&f), "fixture");
    check(strcmp(mc777_block_name(water), "minecraft:water") == 0 && mc_world_set_block(f.world, 2, 65, 0, water, &error)
        && mc_world_set_block(f.world, 1, 65, 0, fence_east, &error), "water with a fence that thinks it connects");
    bool changed = true;
    (void)mc777_wi_start_predicting(f.player);
    check(mc777_wi_destroy_block(f.inventory, (Mc777BlockPos){2, 65, 0}, &changed, &error) && !changed,
        "water into water is no change");
    f.world->predicting = false;
    check(mc_world_get_block(f.world, 2, 65, 0) == water && mc_world_get_block(f.world, 1, 65, 0) == fence_east
        && f.world->pred_count == 0U, "and the neighbours are not asked");
    fixture_close(&f);
}

/* plants, carpets and pressure plates: the default state, where the block below supports it */
static void test_on_support(void)
{
    Fixture f;
    McError error;
    mc_error_clear(&error);
    check(fixture_open(&f), "fixture");
    const int32_t dirt = default_state("minecraft:dirt");
    check(dirt > 0 && mc_world_set_block(f.world, 2, 64, 0, 1, &error)
        && mc_world_set_block(f.world, 2, 64, 2, dirt, &error)
        && mc_world_set_block(f.world, 3, 66, -2, 1, &error), "stone, dirt and a block in the air");
    set_mode(&f, MC_GAME_MODE_SURVIVAL);
    place_player(&f, 0.5, 65.0, 0.5, 0.0F, 0.0F);
    give(&f, MC777_HAND_MAIN, "minecraft:oak_sapling", 2);
    const Mc777GmHit on_stone = make_hit(2, 64, 0, MC777_DIRECTION_UP, 2.5, 65.0, 0.5);
    const int32_t swings = mc_local_player_swing_count(f.player);
    check(use_on(&f, &on_stone), "a sapling on stone");
    check(mc_world_get_block(f.world, 2, 65, 0) == MC777_STATE_AIR && held_count(&f, MC777_HAND_MAIN) == 2
        && mc_local_player_swing_count(f.player) == swings && sent_count == 1U,
        "stone does not support a sapling: FAIL, the packet is sent, nothing is placed");
    const Mc777GmHit on_dirt = make_hit(2, 64, 2, MC777_DIRECTION_UP, 2.5, 65.0, 2.5);
    check(use_on(&f, &on_dirt), "a sapling on dirt");
    check(mc_world_get_block(f.world, 2, 65, 2) == default_state("minecraft:oak_sapling")
        && held_count(&f, MC777_HAND_MAIN) == 1 && mc_local_player_swing_count(f.player) == swings + 1,
        "dirt supports a sapling");
    give(&f, MC777_HAND_MAIN, "minecraft:white_carpet", 2);
    check(use_on(&f, &on_stone), "a carpet on stone");
    check(mc_world_get_block(f.world, 2, 65, 0) == default_state("minecraft:white_carpet"),
        "a carpet lies on any block");
    /* against the side of a block in the air: nothing but air below */
    const Mc777GmHit in_air = make_hit(3, 66, -2, MC777_DIRECTION_WEST, 3.0, 66.5, -1.5);
    check(use_on(&f, &in_air), "a carpet over air");
    check(mc_world_get_block(f.world, 2, 66, -2) == MC777_STATE_AIR && held_count(&f, MC777_HAND_MAIN) == 1,
        "air does not support a carpet");
    give(&f, MC777_HAND_MAIN, "minecraft:stone_pressure_plate", 1);
    check(use_on(&f, &in_air), "a pressure plate over air");
    check(mc_world_get_block(f.world, 2, 66, -2) == MC777_STATE_AIR, "air does not support a pressure plate");
    const Mc777GmHit on_block = make_hit(3, 66, -2, MC777_DIRECTION_UP, 3.5, 67.0, -1.5);
    check(use_on(&f, &on_block), "a pressure plate on stone");
    check(mc_world_get_block(f.world, 3, 67, -2) == default_state("minecraft:stone_pressure_plate"),
        "stone supports a pressure plate");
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
    static Cell changes[64];
    size_t change_count = 0U;
    int ordered = 0;
    char item[96] = "";
    int count = 0, mode = 0, sneak = 0, offhand = 0;
    double px = 0.0, py = 0.0, pz = 0.0;
    float yaw = 0.0F, pitch = 0.0F;
    int cx = 0, cy = 0, cz = 0, face = 0, inside = 0;
    double hx = 0.0, hy = 0.0, hz = 0.0;
    size_t before_count = 0U, after_count = 0U;
    int expected_left = 0;
    char outcome[24] = "", exception[24] = "";
    int expected_swing = 0;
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
            if (sscanf(line, "result %23s %d %23s %d", outcome, &expected_left, exception, &expected_swing) != 4) {
                check(false, "result line");
            }
        } else if (strncmp(line, "changes", 7) == 0) {
            change_count = parse_cells(line, changes, 64U);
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
            const int32_t swings_before = mc_local_player_swing_count(f.player);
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
            /* the swing of the block step: a Success whose source is PREDICTED (a PASS goes on to Item.use) */
            if (same && strcmp(outcome, "pass") != 0
                && mc_local_player_swing_count(f.player) - swings_before != expected_swing) {
                if (mismatches < 12) {
                    fprintf(stderr, "case %d %s face %d mode %d sneak %d: %d swings, oracle %d\n", cases - 1, item, face,
                        mode, sneak, (int)(mc_local_player_swing_count(f.player) - swings_before), expected_swing);
                }
                same = false;
            }
            if (same && nth_sent(MC777_GM_SB_USE_ITEM_ON, 0U) == NULL && strcmp(outcome, "fail") != 0) {
                /* the only case without a packet is the clicked block outside the border: not in the trace */
                same = false;
            }
            /* the order of the block changes: Mojang's level reports every change as it makes it, and the
             * prediction list holds the positions in the order this engine changed them */
            if (same) {
                static Cell first[64];
                size_t first_count = 0U;
                for (size_t i = 0U; i < change_count; i++) {
                    bool seen = false;
                    for (size_t j = 0U; j < first_count; j++) {
                        if (first[j].x == changes[i].x && first[j].y == changes[i].y && first[j].z == changes[i].z) seen = true;
                    }
                    if (!seen) first[first_count++] = changes[i];
                }
                bool in_order = first_count == f.world->pred_count;
                for (size_t i = 0U; in_order && i < first_count; i++) {
                    const Mc777BlockPos pos = f.world->pred[i].pos;
                    in_order = pos.x == first[i].x && pos.y == first[i].y && pos.z == first[i].z;
                }
                if (!in_order) {
                    if (mismatches < 12) {
                        fprintf(stderr, "case %d %s: %zu block changes in another order than the oracle's %zu:", cases - 1, item,
                            f.world->pred_count, first_count);
                        for (size_t i = 0U; i < f.world->pred_count; i++) {
                            fprintf(stderr, " %d,%d,%d", (int)f.world->pred[i].pos.x, (int)f.world->pred[i].pos.y,
                                (int)f.world->pred[i].pos.z);
                        }
                        fprintf(stderr, " |");
                        for (size_t i = 0U; i < first_count; i++) fprintf(stderr, " %d,%d,%d", first[i].x, first[i].y, first[i].z);
                        fprintf(stderr, "\n");
                    }
                    same = false;
                } else if (first_count > 1U) {
                    ordered++;
                }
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
    printf("medium place oracle: %d cases, %d exact, %d refused as not modelled, %d skipped (exception), %d mismatches, %d placements, %d with several block changes\n",
        cases, exact, refused, skipped, mismatches, placed, ordered);
    check(cases >= 100, "the trace has cases");
    check(mismatches == 0, "every modelled case equals the oracle");
    check(exact * 2 >= cases - skipped, "at least half of the recorded cases are modelled");
    check(placed >= 100 && deep_exact >= 10, "placements are exercised");
    check(ordered >= 50, "clicks that change several blocks are exercised, in the oracle's order");
}

/* ---- O1 oracle: tests/fixtures/world/break.trace (tools/place_oracle) ----
 *
 * MultiPlayerGameMode.destroyBlock on Mojang's client level: the block becomes its fluid's block
 * and the neighbours that take another shape change with it. Each case must be exactly equal --
 * the blocks and the order the level changes them in -- or not predicted at all (the world is left
 * as it was for the server's block updates): a neighbour that does something this engine does not
 * model, a block whose destroy does more. The second half of the trace breaks the blocks with a
 * playerWillDestroy, destroy or attack of their own as they stand in a world (both halves of a
 * door, a double plant, a bed, fire on its fuel...), and its `attack` records run
 * BlockState.attack alone, the first step of a survival startDestroyBlock. */
static void test_break_trace(void)
{
    FILE *file = fopen("tests/fixtures/world/break.trace", "r");
    check(file != NULL, "tests/fixtures/world/break.trace is present");
    if (file == NULL) return;
    Fixture f;
    check(fixture_open(&f), "fixture");
    static char line[1 << 17];
    static Cell before[TRACE_CELLS + 8];
    static Cell after[TRACE_CELLS + 8];
    static Cell changes[64];
    size_t before_count = 0U, after_count = 0U, change_count = 0U;
    char item[96] = "", exception[24] = "";
    int mode = 0, tx = 0, ty = 0, tz = 0, expected_changed = 0;
    int cases = 0, exact = 0, exact_changed = 0, unpredicted = 0, refused = 0, skipped = 0, mismatches = 0;
    int several = 0, broken = 0, attacks = 0, lit = 0, lit_exact = 0;
    bool is_attack = false;
    while (fgets(line, sizeof(line), file) != NULL) {
        if (strncmp(line, "break ", 6) == 0) {
            int n;
            is_attack = false;
            if (sscanf(line, "break %d %d %95s", &n, &mode, item) != 3) check(false, "break line");
        } else if (strncmp(line, "attack ", 7) == 0) {
            int n;
            is_attack = true;
            if (sscanf(line, "attack %d %d %95s", &n, &mode, item) != 3) check(false, "attack line");
        } else if (strncmp(line, "target ", 7) == 0) {
            if (sscanf(line, "target %d %d %d", &tx, &ty, &tz) != 3) check(false, "target line");
        } else if (strncmp(line, "before", 6) == 0) {
            before_count = parse_cells(line, before, TRACE_CELLS);
        } else if (strncmp(line, "result ", 7) == 0) {
            if (sscanf(line, "result %d %23s", &expected_changed, exception) != 2) check(false, "result line");
        } else if (strncmp(line, "changes", 7) == 0) {
            change_count = parse_cells(line, changes, 64U);
        } else if (strncmp(line, "after", 5) == 0) {
            after_count = parse_cells(line, after, TRACE_CELLS);
            cases++;
            if (strcmp(exception, "-") != 0) {
                skipped++;
                continue;
            }
            if (expected_changed != 0) broken++;
            if (is_attack) {
                attacks++;
                if (after_count != 0U) lit++;
            }
            for (int dy = -TRACE_R - 1; dy <= TRACE_R + 1; dy++) {
                for (int dz = -TRACE_R - 1; dz <= TRACE_R + 1; dz++) {
                    for (int dx = -TRACE_R - 1; dx <= TRACE_R + 1; dx++) {
                        (void)mc_world_set_block(f.world, tx + dx, ty + dy, tz + dz, 0, NULL);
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
            place_player(&f, (double)tx + 0.5, (double)ty + 3.0, (double)tz + 3.5, 180.0F, 45.0F);
            give(&f, MC777_HAND_MAIN, NULL, 0);
            give(&f, MC777_HAND_OFF, NULL, 0);
            if (strcmp(item, "-") != 0) give(&f, MC777_HAND_MAIN, item, 1);
            /* MultiPlayerGameMode.startPrediction around destroyBlock */
            McError error;
            mc_error_clear(&error);
            bool changed = false;
            (void)mc777_wi_start_predicting(f.player);
            const Mc777BlockPos target = {tx, ty, tz};
            const bool ok = is_attack
                ? mc777_wi_attack_block(f.inventory, target, mc777_world_get_block_state(f.world, target), &error)
                : mc777_wi_destroy_block(f.inventory, target, &changed, &error);
            f.world->predicting = false;
            if (!ok) {
                if (error.code != MC_ERROR_INVALID_STATE) {
                    fprintf(stderr, "break %d: refusal with code %d\n", cases - 1, (int)error.code);
                    check(false, "a refused break is MC_ERROR_INVALID_STATE");
                }
                refused++;
                continue;
            }
            bool same = true, untouched = true;
            for (int dy = -TRACE_R; dy <= TRACE_R; dy++) {
                for (int dz = -TRACE_R; dz <= TRACE_R; dz++) {
                    for (int dx = -TRACE_R; dx <= TRACE_R; dx++) {
                        const int x = tx + dx, y = ty + dy, z = tz + dz;
                        int was = 0, expected;
                        for (size_t i = 0U; i < before_count; i++) {
                            if (before[i].x == x && before[i].y == y && before[i].z == z) was = before[i].state;
                        }
                        expected = was;
                        for (size_t i = 0U; i < after_count; i++) {
                            if (after[i].x == x && after[i].y == y && after[i].z == z) expected = after[i].state;
                        }
                        const int32_t actual = mc_world_get_block(f.world, x, y, z);
                        if (actual != expected) {
                            if (getenv("MC_PLACE_VERBOSE") != NULL) {
                                fprintf(stderr, "  break %d: cell %d,%d,%d was %d (%s), is %d, oracle %d\n", cases - 1,
                                    x - tx, y - ty, z - tz, was, mc777_block_name(was), (int)actual, expected);
                            }
                            same = false;
                        }
                        if (actual != was) untouched = false;
                    }
                }
            }
            if (!same && untouched && !changed && f.world->pred_count == 0U) {
                /* left to the server */
                unpredicted++;
                if (getenv("MC_PLACE_VERBOSE") != NULL) {
                    fprintf(stderr, "not predicted: %s of %s\n", is_attack ? "attack" : "break",
                        mc777_block_name(mc_world_get_block(f.world, tx, ty, tz)));
                }
                continue;
            }
            if (same && (changed ? 1 : 0) != expected_changed) {
                if (mismatches < 12) {
                    fprintf(stderr, "break %d: destroyBlock is %d, oracle %d\n", cases - 1, changed ? 1 : 0, expected_changed);
                }
                same = false;
            }
            if (same) {
                /* the order of the block changes, as in the placement trace */
                static Cell first[64];
                size_t first_count = 0U;
                for (size_t i = 0U; i < change_count; i++) {
                    bool seen = false;
                    for (size_t j = 0U; j < first_count; j++) {
                        if (first[j].x == changes[i].x && first[j].y == changes[i].y && first[j].z == changes[i].z) seen = true;
                    }
                    if (!seen) first[first_count++] = changes[i];
                }
                bool in_order = first_count == f.world->pred_count;
                for (size_t i = 0U; in_order && i < first_count; i++) {
                    const Mc777BlockPos pos = f.world->pred[i].pos;
                    in_order = pos.x == first[i].x && pos.y == first[i].y && pos.z == first[i].z;
                }
                if (!in_order) {
                    if (mismatches < 12) {
                        fprintf(stderr, "break %d: %zu block changes in another order than the oracle's %zu\n", cases - 1,
                            f.world->pred_count, first_count);
                    }
                    same = false;
                } else if (first_count > 1U) {
                    several++;
                }
            } else if (mismatches < 12) {
                fprintf(stderr, "break %d (mode %d, %s): the blocks differ from the oracle's\n", cases - 1, mode, item);
            }
            if (same) {
                exact++;
                if (expected_changed != 0) exact_changed++;
                if (is_attack && after_count != 0U) lit_exact++;
            } else {
                mismatches++;
            }
        }
    }
    fclose(file);
    fixture_close(&f);
    printf("medium break oracle: %d cases, %d exact (%d of the %d that break the block, %d with several block changes), "
        "%d left to the server, %d refused, %d skipped (exception), %d mismatches; %d attacks, %d of the %d that light "
        "an ore predicted\n",
        cases, exact, exact_changed, broken, several, unpredicted, refused, skipped, mismatches, attacks, lit_exact, lit);
    check(cases >= 1000, "the break trace has cases");
    check(attacks >= 100 && lit >= 20 && lit_exact * 2 >= lit, "attacks that light an ore are exercised and predicted");
    check(mismatches == 0, "every predicted break equals the oracle");
    check(broken >= 500 && exact_changed * 2 >= broken, "at least half of the blocks Mojang breaks are predicted");
    check(exact - exact_changed >= 100, "breaks that Mojang refuses are exercised");
    check(several >= 50, "breaks that change several blocks are exercised, in the oracle's order");
}

int main(void)
{
    test_tables();
    test_place_stone();
    test_rollback();
    test_obstruction_and_modes();
    test_use_blocks();
    test_refusals();
    test_connecting_blocks();
    test_neighbours_changing_twice();
    test_stairs_and_gates_beside();
    test_break_with_neighbours();
    test_on_support();
    test_oracle_trace();
    test_break_trace();
    if (failures != 0) {
        fprintf(stderr, "medium place: %d of %d checks failed\n", failures, checks);
        return 1;
    }
    printf("medium place: %d checks passed\n", checks);
    return 0;
}

#endif
